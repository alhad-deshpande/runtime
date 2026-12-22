// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// This file is used to allow sharing of assembly code between NativeAOT and CoreCLR, which have different conventions about how to ensure that constants offsets are accessible

#include "asmconstants.h"
#include "unixasmmacros.inc"

.macro TAILCALL_GC_POLL_RARE
	// g_pPollGC holds the code address to branch to; @toc@ha/@toc@l address the variable itself,
	// so a single ld yields the target (r12 = target, as ELFv2 requires for the callee's TOC setup).
	addis %r12, %r2, g_pPollGC@toc@ha
	ld    %r12, g_pPollGC@toc@l(%r12)
	mtctr %r12
	bctr
.endm

// Builds a TransitionBlock (see TransitionBlock in vm/callingconvention.h, sizeof == 496) for an allocation helper
// that is called directly from managed code, so that RhpGcAlloc & co. receive a crawlable frame (a NULL
// transition block makes the stack walker fault when the allocation triggers a GC).
// It follows the same layout as IL_Throw / ThePreStub: LR at 16(r1) and TOC at 24(r1) of the caller's frame,
// the callee-saved GPRs r14-r31 at 200..336 and the caller's r31 at 488 (m_saveFrameAddress).
// r12 must hold the address of \Name on entry (ELFv2 global entry convention).
.macro PUSH_COOP_PINVOKE_FRAME Name
    std   %r2, 24(%r1)
    addis %r2, %r12, (.TOC.-\Name)@ha
    addi  %r2, %r2, (.TOC.-\Name)@l
    mflr  %r0
    std   %r0, 16(%r1)
    std   %r31, -8(%r1)
    stdu  %r1, -496(%r1)
    .cfi_def_cfa_offset 496
    .cfi_offset 65, 16
    .cfi_offset 31, -8
    mr    %r31, %r1
    .cfi_def_cfa_register 31

    std   %r14, 200(%r1)
    std   %r15, 208(%r1)
    std   %r16, 216(%r1)
    std   %r17, 224(%r1)
    std   %r18, 232(%r1)
    std   %r19, 240(%r1)
    std   %r20, 248(%r1)
    std   %r21, 256(%r1)
    std   %r22, 264(%r1)
    std   %r23, 272(%r1)
    std   %r24, 280(%r1)
    std   %r25, 288(%r1)
    std   %r26, 296(%r1)
    std   %r27, 304(%r1)
    std   %r28, 312(%r1)
    std   %r29, 320(%r1)
    std   %r30, 328(%r1)
    std   %r31, 336(%r1)
.endm

// Tears down the frame built by PUSH_COOP_PINVOKE_FRAME and returns to the managed caller (result in r3).
// r14-r30 must be reloaded from the TransitionBlock: the GC reports the caller's object references held in
// them through those slots and updates the slots when it relocates an object. r31 is restored from the
// caller's saved copy at -8(old r1) (m_saveFrameAddress), as in ThePreStub.
.macro POP_COOP_PINVOKE_FRAME
    ld    %r14, 200(%r1)
    ld    %r15, 208(%r1)
    ld    %r16, 216(%r1)
    ld    %r17, 224(%r1)
    ld    %r18, 232(%r1)
    ld    %r19, 240(%r1)
    ld    %r20, 248(%r1)
    ld    %r21, 256(%r1)
    ld    %r22, 264(%r1)
    ld    %r23, 272(%r1)
    ld    %r24, 280(%r1)
    ld    %r25, 288(%r1)
    ld    %r26, 296(%r1)
    ld    %r27, 304(%r1)
    ld    %r28, 312(%r1)
    ld    %r29, 320(%r1)
    ld    %r30, 328(%r1)
    addi  %r1, %r1, 496
    .cfi_def_cfa %r1, 0
    ld    %r0, 16(%r1)
    ld    %r2, 24(%r1)
    mtlr  %r0
    ld    %r31, -8(%r1)
    blr
.endm

// Object* Name(MethodTable* pMT): allocate a non-array object.
.macro ALLOC_HELPER_OBJECT Name
NESTED_ENTRY \Name, _TEXT, NoHandler
    PUSH_COOP_PINVOKE_FRAME \Name
    li    %r4, 0                    // uFlags
    li    %r5, 0                    // numElements
    mr    %r6, %r1                  // pTransitionBlock
    // Object* RhpGcAlloc(MethodTable* pMT, uint32_t uFlags, intptr_t numElements, TransitionBlock* pTransitionBlock)
    bl    C_FUNC(RhpGcAlloc)
    nop
    POP_COOP_PINVOKE_FRAME
NESTED_END \Name, _TEXT
.endm

// Object* Name(MethodTable* pMT, intptr_t numElements): allocate an array or string.
.macro ALLOC_HELPER_ARRAY Name
NESTED_ENTRY \Name, _TEXT, NoHandler
    PUSH_COOP_PINVOKE_FRAME \Name
    mr    %r5, %r4                  // numElements
    li    %r4, 0                    // uFlags
    mr    %r6, %r1                  // pTransitionBlock
    bl    C_FUNC(RhpGcAlloc)
    nop
    POP_COOP_PINVOKE_FRAME
NESTED_END \Name, _TEXT
.endm

