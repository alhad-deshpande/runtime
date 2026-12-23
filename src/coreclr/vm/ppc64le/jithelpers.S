// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "unixasmmacros.inc"
#include "asmconstants.h"

// Mark start of the code region that we patch at runtime
LEAF_ENTRY JIT_PatchedCodeStart, _TEXT
    blr
    nop
LEAF_END JIT_PatchedCodeStart, _TEXT

// There is an even more optimized version of these helpers possible which takes
// advantage of knowledge of which way the ephemeral heap is growing to only do 1/2
// that check (this is more significant in the JIT_WriteBarrier case).
//
// Additionally we can look into providing helpers which will take the src/dest from
// specific registers (like x86) which _could_ (??) make for easier register allocation
// for the JIT64, however it might lead to having to have some nasty code that treats
// these guys really special like... :(.
//
// Version that does the move, checks whether or not it's in the GC and whether or not
// it needs to have it's card updated
//
// void JIT_CheckedWriteBarrier(Object** dst, Object* src)
// On entry:
//   r3  : the destination address (LHS of the assignment)
//   r4  : the object reference (RHS of the assignment)
//
// On exit:
//   r3  : trashed (incremented by 8 to implement JIT_ByRefWriteBarrier contract)
//   r5  : trashed
//   r6  : trashed
//   r7  : trashed
//
LEAF_ENTRY JIT_CheckedWriteBarrier, _TEXT
	// ELFv2 ABI: called from JIT'd code with r12 = function address; establish our TOC.
	addis %r2, %r12, (.TOC.-JIT_CheckedWriteBarrier)@ha
	addi  %r2, %r2,  (.TOC.-JIT_CheckedWriteBarrier)@l
LOCAL_LABEL(JIT_CheckedWriteBarrier_LocalEntry):
	// Local entry point for intra-DSO calls where r2 is already correct.
	// Check if destination is in the GC heap
	// Load g_lowest_address
	addis %r5, %r2, g_lowest_address@toc@ha
	ld %r5, g_lowest_address@toc@l(%r5)
	cmpld %r3, %r5
	blt LOCAL_LABEL(NotInHeap)
	
	// Load g_highest_address
	addis %r5, %r2, g_highest_address@toc@ha
	ld %r5, g_highest_address@toc@l(%r5)
	cmpld %r3, %r5
	bge LOCAL_LABEL(NotInHeap)
	
	// In heap, call JIT_WriteBarrier (r2 already correct, use local entry)
	b LOCAL_LABEL(JIT_WriteBarrier_LocalEntry)

LOCAL_LABEL(NotInHeap):
	// Not in heap, just do the store.
	// Record the return address for the hardware-exception unwind (see JIT_WriteBarrier).
	mflr %r12
	std %r12, -8(%r1)
	.global C_FUNC(RhpCheckedAssignRefAVLocation)
C_FUNC(RhpCheckedAssignRefAVLocation):
	std %r4, 0(%r3)
	addi %r3, %r3, 8
	blr
LEAF_END_MARKED JIT_CheckedWriteBarrier, _TEXT

// This is used by the mechanism to hold either the JIT_WriteBarrier_PreGrow
// or JIT_WriteBarrier_PostGrow code (depending on the state of the GC). It _WILL_
// change at runtime as the GC changes. Initially it should simply be a copy of the
// larger of the two functions (JIT_WriteBarrier_PostGrow) to ensure we have created
// enough space to copy that code in.
//
// void JIT_WriteBarrier(Object** dst, Object* src)
// On entry:
//   r3  : the destination address (LHS of the assignment)
//   r4  : the object reference (RHS of the assignment)
//
// On exit:
//   r3  : trashed (incremented by 8 to implement JIT_ByRefWriteBarrier contract)
//   r5  : trashed
//   r6  : trashed
//   r7  : trashed
//
LEAF_ENTRY JIT_WriteBarrier, _TEXT
	// ELFv2 ABI: called from JIT'd code with r12 = function address; establish our TOC.
	addis %r2, %r12, (.TOC.-JIT_WriteBarrier)@ha
	addi  %r2, %r2,  (.TOC.-JIT_WriteBarrier)@l
LOCAL_LABEL(JIT_WriteBarrier_LocalEntry):
	// Local entry point for intra-DSO calls where r2 is already correct.
	// Save the return address in the red zone (r12 is free here: it is in the helper kill set
	// and only needed above for the TOC setup). The store below can fault on a null dst; the
	// hardware-exception unwind reads this slot at [SP - 8] to find the managed caller.
	mflr %r12
	std %r12, -8(%r1)

	// PPC64 is weakly ordered: release semantics. All earlier stores (e.g. the
	// initialization of the object being published) must be visible before the
	// reference store below (ARM64 uses stlr here).
	hwsync

	// Store the value
	.global C_FUNC(RhpAssignRefAVLocation)
C_FUNC(RhpAssignRefAVLocation):
	std %r4, 0(%r3)

	// Make the reference store visible before any write watch / card table
	// update below.
	hwsync

#ifdef WRITE_BARRIER_CHECK
	// Update GC Shadow Heap if enabled
	// Check if g_GCShadow is 0
	addis %r5, %r2, g_GCShadow@toc@ha
	ld %r5, g_GCShadow@toc@l(%r5)
	cmpdi %r5, 0
	beq LOCAL_LABEL(ShadowUpdateDisabled)
	
	// Compute shadow address: pShadow = g_GCShadow + (r3 - g_lowest_address)
	addis %r6, %r2, g_lowest_address@toc@ha
	ld %r6, g_lowest_address@toc@l(%r6)
	sub %r6, %r3, %r6
	add %r5, %r5, %r6
	
	// Check if pShadow >= g_GCShadowEnd
	addis %r6, %r2, g_GCShadowEnd@toc@ha
	ld %r6, g_GCShadowEnd@toc@l(%r6)
	cmpld %r5, %r6
	bge LOCAL_LABEL(ShadowUpdateDisabled)
	
	// *pShadow = r4
	std %r4, 0(%r5)
	
	// Memory barrier to ensure shadow write happens before GC heap read
	hwsync
	
	// Check if [r3] == r4
	ld %r7, 0(%r3)
	cmpld %r7, %r4
	beq LOCAL_LABEL(ShadowUpdateDisabled)
	
	// *pShadow = INVALIDGCVALUE (0xcccccccd)
	lis %r7, 0xcccc
	ori %r7, %r7, 0xcccd
	std %r7, 0(%r5)

LOCAL_LABEL(ShadowUpdateDisabled):
#endif

#ifdef FEATURE_USE_SOFTWARE_WRITE_WATCH_FOR_GC_HEAP
	// Update the write watch table if necessary
	addis %r5, %r2, g_sw_ww_enabled_for_gc_heap@toc@ha
	lbz %r5, g_sw_ww_enabled_for_gc_heap@toc@l(%r5)
	cmpdi %r5, 0
	beq LOCAL_LABEL(CheckCardTable)
	
	// Calculate write watch table entry
	srdi %r5, %r3, 12  // SoftwareWriteWatch::AddressToTableByteIndexShift
	addis %r6, %r2, g_sw_ww_table@toc@ha
	ld %r6, g_sw_ww_table@toc@l(%r6)
	add %r5, %r5, %r6
	
	// Check if already marked
	lbz %r6, 0(%r5)
	cmpdi %r6, 0
	bne LOCAL_LABEL(CheckCardTable)
	
	// Mark the entry
	li %r6, 0xFF
	stb %r6, 0(%r5)
#endif

LOCAL_LABEL(CheckCardTable):
	// Check if the reference is in the ephemeral generation
	addis %r5, %r2, g_ephemeral_low@toc@ha
	ld %r5, g_ephemeral_low@toc@l(%r5)
	cmpld %r4, %r5
	blt LOCAL_LABEL(Exit)
	
	addis %r5, %r2, g_ephemeral_high@toc@ha
	ld %r5, g_ephemeral_high@toc@l(%r5)
	cmpld %r4, %r5
	bge LOCAL_LABEL(Exit)
	
	// Update card table
	// Calculate card table entry: pCardByte = g_card_table + (r3 >> 11)
	srdi %r5, %r3, 11
	addis %r6, %r2, g_card_table@toc@ha
	ld %r6, g_card_table@toc@l(%r6)
	add %r5, %r5, %r6
	
	// Check if card is already dirty
	lbz %r6, 0(%r5)
	cmpdi %r6, 0xFF
	beq LOCAL_LABEL(Exit)
	
	// Mark card as dirty
	li %r6, 0xFF
	stb %r6, 0(%r5)

#ifdef FEATURE_MANUALLY_MANAGED_CARD_BUNDLES
	// Update card bundle table
	// Calculate card bundle entry: pCardBundle = g_card_bundle_table + (r3 >> 21)
	srdi %r5, %r3, 21
	addis %r6, %r2, g_card_bundle_table@toc@ha
	ld %r6, g_card_bundle_table@toc@l(%r6)
	add %r5, %r5, %r6
	
	// Check if bundle is already dirty
	lbz %r6, 0(%r5)
	cmpdi %r6, 0xFF
	beq LOCAL_LABEL(Exit)
	
	// Mark bundle as dirty
	li %r6, 0xFF
	stb %r6, 0(%r5)
#endif

LOCAL_LABEL(Exit):
	// Increment destination pointer (for JIT_ByRefWriteBarrier contract)
	addi %r3, %r3, 8
	blr
LEAF_END_MARKED JIT_WriteBarrier, _TEXT

// Mark start of the code region that we patch at runtime
LEAF_ENTRY JIT_PatchedCodeLast, _TEXT
    blr
    nop
LEAF_END JIT_PatchedCodeLast, _TEXT

// JIT_ByRefWriteBarrier has weird semantics, see usage in StubLinkerX86.cpp
//
// Entry:
//   r3 - address of ref-field (assigned to)
//   r4 - address of the data  (source)
//
//   Note: RyuJIT assumes that all volatile registers can be trashed by
//   the CORINFO_HELP_ASSIGN_BYREF helper (i.e. JIT_ByRefWriteBarrier)
//   except r3 and r4. This helper uses and defines r3 and r4, so
//   they remain as live GC refs or byrefs, and are not killed.
//
//   r5 is trashed
//   r6 is trashed
//   r7 is trashed
//
// Exit:
//   r3, r4 are incremented by SIZEOF(LPVOID) = 8
LEAF_ENTRY JIT_ByRefWriteBarrier, _TEXT
	// ELFv2 ABI: called from JIT'd code with r12 = function address; establish our TOC.
	addis %r2, %r12, (.TOC.-JIT_ByRefWriteBarrier)@ha
	addi  %r2, %r2,  (.TOC.-JIT_ByRefWriteBarrier)@l
	// Save the return address in the red zone for the hardware-exception unwind
	// (see JIT_WriteBarrier). r12 is free after the TOC setup.
	mflr %r12
	std %r12, -8(%r1)
	// Load the value from source address
	ld %r5, 0(%r4)
	
	// Check if destination is in the GC heap
	// Load g_lowest_address
	addis %r6, %r2, g_lowest_address@toc@ha
	ld %r6, g_lowest_address@toc@l(%r6)
	cmpld %r3, %r6
	blt LOCAL_LABEL(NotInHeap_ByRef)
	
	// Load g_highest_address
	addis %r6, %r2, g_highest_address@toc@ha
	ld %r6, g_highest_address@toc@l(%r6)
	cmpld %r3, %r6
	bge LOCAL_LABEL(NotInHeap_ByRef)
	
	// In heap — do the store and card-table update inline.
	// r3 = dst, r4 = src address, r5 = value (loaded above), r2 = TOC (set in prolog).
	// r6, r7 are available scratch.  We must NOT use bl because this is a LEAF_ENTRY
	// (LR holds our caller's return address and is never saved/restored here).

	// Release semantics: earlier stores must be visible before the reference store.
	hwsync

	// Store the value
	std %r5, 0(%r3)

	// Order the reference store before the write watch / card table update below.
	hwsync

#ifdef WRITE_BARRIER_CHECK
	// Shadow heap update (same logic as JIT_WriteBarrier)
	addis %r6, %r2, g_GCShadow@toc@ha
	ld %r6, g_GCShadow@toc@l(%r6)
	cmpdi %r6, 0
	beq LOCAL_LABEL(ByRef_ShadowUpdateDisabled)

	addis %r7, %r2, g_lowest_address@toc@ha
	ld %r7, g_lowest_address@toc@l(%r7)
	sub %r7, %r3, %r7
	add %r6, %r6, %r7

	addis %r7, %r2, g_GCShadowEnd@toc@ha
	ld %r7, g_GCShadowEnd@toc@l(%r7)
	cmpld %r6, %r7
	bge LOCAL_LABEL(ByRef_ShadowUpdateDisabled)

	std %r5, 0(%r6)
	hwsync
	ld %r7, 0(%r3)
	cmpld %r7, %r5
	beq LOCAL_LABEL(ByRef_ShadowUpdateDisabled)
	lis %r7, 0xcccc
	ori %r7, %r7, 0xcccd
	std %r7, 0(%r6)
LOCAL_LABEL(ByRef_ShadowUpdateDisabled):
#endif

#ifdef FEATURE_USE_SOFTWARE_WRITE_WATCH_FOR_GC_HEAP
	addis %r6, %r2, g_sw_ww_enabled_for_gc_heap@toc@ha
	lbz %r6, g_sw_ww_enabled_for_gc_heap@toc@l(%r6)
	cmpdi %r6, 0
	beq LOCAL_LABEL(ByRef_CheckCardTable)

	srdi %r6, %r3, 12
	addis %r7, %r2, g_sw_ww_table@toc@ha
	ld %r7, g_sw_ww_table@toc@l(%r7)
	add %r6, %r6, %r7
	lbz %r7, 0(%r6)
	cmpdi %r7, 0
	bne LOCAL_LABEL(ByRef_CheckCardTable)
	li %r7, 0xFF
	stb %r7, 0(%r6)
#endif

LOCAL_LABEL(ByRef_CheckCardTable):
	// Check if the value is in the ephemeral generation
	addis %r6, %r2, g_ephemeral_low@toc@ha
	ld %r6, g_ephemeral_low@toc@l(%r6)
	cmpld %r5, %r6
	blt LOCAL_LABEL(ByRef_Exit)

	addis %r6, %r2, g_ephemeral_high@toc@ha
	ld %r6, g_ephemeral_high@toc@l(%r6)
	cmpld %r5, %r6
	bge LOCAL_LABEL(ByRef_Exit)

	// Update card table: pCardByte = g_card_table + (dst >> 11)
	srdi %r6, %r3, 11
	addis %r7, %r2, g_card_table@toc@ha
	ld %r7, g_card_table@toc@l(%r7)
	add %r6, %r6, %r7
	lbz %r7, 0(%r6)
	cmpdi %r7, 0xFF
	beq LOCAL_LABEL(ByRef_Exit)
	li %r7, 0xFF
	stb %r7, 0(%r6)

#ifdef FEATURE_MANUALLY_MANAGED_CARD_BUNDLES
	srdi %r6, %r3, 21
	addis %r7, %r2, g_card_bundle_table@toc@ha
	ld %r7, g_card_bundle_table@toc@l(%r7)
	add %r6, %r6, %r7
	lbz %r7, 0(%r6)
	cmpdi %r7, 0xFF
	beq LOCAL_LABEL(ByRef_Exit)
	li %r7, 0xFF
	stb %r7, 0(%r6)
#endif

LOCAL_LABEL(ByRef_Exit):
	// Increment both dst (r3) and src (r4) by 8
	addi %r3, %r3, 8
	addi %r4, %r4, 8
	blr

LOCAL_LABEL(NotInHeap_ByRef):
	// Not in heap, just do the store and increment
	std %r5, 0(%r3)
	addi %r3, %r3, 8
	addi %r4, %r4, 8
	blr
LEAF_END_MARKED JIT_ByRefWriteBarrier, _TEXT

// ------------------------------------------------------------------
// __declspec(naked) void F_CALL_CONV JIT_WriteBarrier_Callable(Object **dst, Object* val)
//.balign 16
LEAF_ENTRY  JIT_WriteBarrier_Callable, _TEXT
	// ELFv2 ABI: establish TOC before jumping — r12 here is JIT_WriteBarrier_Callable,
	// not JIT_WriteBarrier, so we must set r2 from our own anchor before the branch.
	addis %r2, %r12, (.TOC.-JIT_WriteBarrier_Callable)@ha
	addi  %r2, %r2,  (.TOC.-JIT_WriteBarrier_Callable)@l
	// Arguments are already in r3 (dst) and r4 (val)
	// Jump to local entry, skipping JIT_WriteBarrier's redundant TOC-setup.
	b LOCAL_LABEL(JIT_WriteBarrier_LocalEntry)
LEAF_END JIT_WriteBarrier_Callable, _TEXT

// These stubs are entered from JIT'd code with r12 = the stub's own address, so they must establish
// the TOC from their own address and then branch to the local entry point of the real barrier
// (branching to the global entry would recompute r2 from r12 relative to the wrong function).
LEAF_ENTRY RhpAssignRef, _TEXT
	addis %r2, %r12, (.TOC.-RhpAssignRef)@ha
	addi  %r2, %r2,  (.TOC.-RhpAssignRef)@l
	b LOCAL_LABEL(JIT_WriteBarrier_LocalEntry)
LEAF_END RhpAssignRef, _TEXT

LEAF_ENTRY RhpCheckedAssignRef, _TEXT
	addis %r2, %r12, (.TOC.-RhpCheckedAssignRef)@ha
	addi  %r2, %r2,  (.TOC.-RhpCheckedAssignRef)@l
	b LOCAL_LABEL(JIT_CheckedWriteBarrier_LocalEntry)
LEAF_END RhpCheckedAssignRef, _TEXT
