# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

#include "unixasmmacros.inc"
#include "asmconstants.h"

# EXTERN_C void ProfileEnterNaked(FunctionIDOrClientID functionIDOrClientID, size_t profiledRsp);
# <NOTE>
#
# </NOTE>
NESTED_ENTRY ProfileEnterNaked, _TEXT, NoHandler
# NOT YET IMPLEMENTED
    bl abort
    nop
NESTED_END ProfileEnterNaked, _TEXT

# EXTERN_C void ProfileLeaveNaked(FunctionIDOrClientID functionIDOrClientID, size_t profiledRsp);
# <NOTE>
#
# </NOTE>
NESTED_ENTRY ProfileLeaveNaked, _TEXT, NoHandler
# NOT YET IMPLEMENTED
    bl abort
    nop
NESTED_END ProfileLeaveNaked, _TEXT

# EXTERN_C void ProfileTailcallNaked(FunctionIDOrClientID functionIDOrClientID, size_t profiledRsp);
# <NOTE>
#
# </NOTE>
NESTED_ENTRY ProfileTailcallNaked, _TEXT, NoHandler
# NOT YET IMPLEMENTED
    bl abort
    nop
NESTED_END ProfileTailcallNaked, _TEXT


LEAF_ENTRY JIT_ProfilerEnterLeaveTailcallStub, _TEXT
    # NOT YET IMPLEMENTED
    bl abort
    nop
LEAF_END JIT_ProfilerEnterLeaveTailcallStub, _TEXT

LEAF_ENTRY JIT_GetDynamicNonGCStaticBase_SingleAppDomain, _TEXT
    # NOT YET IMPLEMENTED
    bl abort
    nop
LEAF_END JIT_GetDynamicNonGCStaticBase_SingleAppDomain, _TEXT


LEAF_ENTRY JIT_GetDynamicGCStaticBase_SingleAppDomain, _TEXT
    # NOT YET IMPLEMENTED
    bl abort
    nop
LEAF_END JIT_GetDynamicGCStaticBase_SingleAppDomain, _TEXT

# ------------------------------------------------------------------
# CallEHFunclet
#
# Calls a catch/finally/fault funclet after restoring the managed
# parent frame's nonvolatile GPR state.
#
# PPC64LE ELFv2 arguments:
#   r3 = throwable object (NULL for finally/fault)
#   r4 = funclet entry point
#   r5 = CONTEXT* of the managed parent frame
#   r6 = address where this helper's SP is stored
#
# Returns:
#   r3 = resume PC returned by the funclet
#
NESTED_ENTRY CallEHFunclet, _TEXT, NoHandler

    # Preserve this helper's LR and TOC in its caller linkage area.
    mflr    %r0
    std     %r0, 16(%r1)
    std     %r2, 24(%r1)

    # 32-byte linkage area + 18 saved GPRs (R14-R31).
    stdu    %r1, -176(%r1)

    # CFI so libunwind can unwind through this frame (CFA = r1 + 176).
    # LR and TOC are saved in the caller's linkage area at CFA+16 / CFA+24.
    .cfi_def_cfa_offset 176
    .cfi_offset 65, 16
    .cfi_offset 2, 24
    .cfi_offset 14, -144
    .cfi_offset 15, -136
    .cfi_offset 16, -128
    .cfi_offset 17, -120
    .cfi_offset 18, -112
    .cfi_offset 19, -104
    .cfi_offset 20, -96
    .cfi_offset 21, -88
    .cfi_offset 22, -80
    .cfi_offset 23, -72
    .cfi_offset 24, -64
    .cfi_offset 25, -56
    .cfi_offset 26, -48
    .cfi_offset 27, -40
    .cfi_offset 28, -32
    .cfi_offset 29, -24
    .cfi_offset 30, -16
    .cfi_offset 31, -8

    # Save this helper's nonvolatile GPRs before replacing them with
    # the managed parent values from CONTEXT.
    std     %r14,  32(%r1)
    std     %r15,  40(%r1)
    std     %r16,  48(%r1)
    std     %r17,  56(%r1)
    std     %r18,  64(%r1)
    std     %r19,  72(%r1)
    std     %r20,  80(%r1)
    std     %r21,  88(%r1)
    std     %r22,  96(%r1)
    std     %r23, 104(%r1)
    std     %r24, 112(%r1)
    std     %r25, 120(%r1)
    std     %r26, 128(%r1)
    std     %r27, 136(%r1)
    std     %r28, 144(%r1)
    std     %r29, 152(%r1)
    std     %r30, 160(%r1)
    std     %r31, 168(%r1)

    # CallHandler needs this value while the funclet is active.
    std     %r1, 0(%r6)

    # Point r5 at CONTEXT.R14. R14-R31 are contiguous, 8 bytes each.
    addi    %r5, %r5, OFFSETOF__CONTEXT__R14
    ld      %r14,   0(%r5)
    ld      %r15,   8(%r5)
    ld      %r16,  16(%r5)
    ld      %r17,  24(%r5)
    ld      %r18,  32(%r5)
    ld      %r19,  40(%r5)
    ld      %r20,  48(%r5)
    ld      %r21,  56(%r5)
    ld      %r22,  64(%r5)
    ld      %r23,  72(%r5)
    ld      %r24,  80(%r5)
    ld      %r25,  88(%r5)
    ld      %r26,  96(%r5)
    ld      %r27, 104(%r5)
    ld      %r28, 112(%r5)
    ld      %r29, 120(%r5)
    ld      %r30, 128(%r5)
    ld      %r31, 136(%r5)

    # CONTEXT.R2 is 96 bytes before CONTEXT.R14.
    # Restore the managed parent's TOC value before entering the JIT funclet.
    ld      %r2, -96(%r5)

    # ELFv2 indirect-call convention: put target in r12 and CTR.
    # r3 remains the throwable expected by the JIT catch.
    mr      %r12, %r4
    mtctr   %r12
    bctrl

    # Funclet returns with r1 restored to this helper's SP.
    # Restore this helper's original nonvolatile state.
    ld      %r14,  32(%r1)
    ld      %r15,  40(%r1)
    ld      %r16,  48(%r1)
    ld      %r17,  56(%r1)
    ld      %r18,  64(%r1)
    ld      %r19,  72(%r1)
    ld      %r20,  80(%r1)
    ld      %r21,  88(%r1)
    ld      %r22,  96(%r1)
    ld      %r23, 104(%r1)
    ld      %r24, 112(%r1)
    ld      %r25, 120(%r1)
    ld      %r26, 128(%r1)
    ld      %r27, 136(%r1)
    ld      %r28, 144(%r1)
    ld      %r29, 152(%r1)
    ld      %r30, 160(%r1)
    ld      %r31, 168(%r1)

    addi    %r1, %r1, 176

    ld      %r2, 24(%r1)
    ld      %r0, 16(%r1)
    mtlr    %r0
    blr

NESTED_END CallEHFunclet, _TEXT

# ------------------------------------------------------------------
# CallEHFilterFunclet
#
# Calls an EH filter funclet.
#
# PPC64LE ELFv2 arguments:
#   r3 = throwable object
#   r4 = CONTEXT* of the frame being filtered
#   r5 = filter funclet entry point
#   r6 = address where this helper's SP is stored
#
# The filter funclet accesses the locals of the frame being filtered through
# the frame pointer (r31), which is loaded from the CONTEXT together with the
# TOC pointer (r2).
#
# JIT funclets do not save the callee-saved registers they use, so this helper
# must preserve r14-r31 for its caller (and describe the save slots with CFI so
# the GC can find and update registers that are live in the filter).
#
# Returns:
#   r3 = filter result
#
NESTED_ENTRY CallEHFilterFunclet, _TEXT, NoHandler

    # Preserve this helper's LR and TOC in its caller linkage area.
    mflr    %r0
    std     %r0, 16(%r1)
    std     %r2, 24(%r1)

    # 32-byte linkage area + 18 saved GPRs (R14-R31).
    stdu    %r1, -176(%r1)

    # CFI so libunwind can unwind through this frame (CFA = r1 + 176).
    .cfi_def_cfa_offset 176
    .cfi_offset 65, 16
    .cfi_offset 2, 24
    .cfi_offset 14, -144
    .cfi_offset 15, -136
    .cfi_offset 16, -128
    .cfi_offset 17, -120
    .cfi_offset 18, -112
    .cfi_offset 19, -104
    .cfi_offset 20, -96
    .cfi_offset 21, -88
    .cfi_offset 22, -80
    .cfi_offset 23, -72
    .cfi_offset 24, -64
    .cfi_offset 25, -56
    .cfi_offset 26, -48
    .cfi_offset 27, -40
    .cfi_offset 28, -32
    .cfi_offset 29, -24
    .cfi_offset 30, -16
    .cfi_offset 31, -8

    # Save this helper's nonvolatile GPRs; the filter funclet may clobber them.
    std     %r14,  32(%r1)
    std     %r15,  40(%r1)
    std     %r16,  48(%r1)
    std     %r17,  56(%r1)
    std     %r18,  64(%r1)
    std     %r19,  72(%r1)
    std     %r20,  80(%r1)
    std     %r21,  88(%r1)
    std     %r22,  96(%r1)
    std     %r23, 104(%r1)
    std     %r24, 112(%r1)
    std     %r25, 120(%r1)
    std     %r26, 128(%r1)
    std     %r27, 136(%r1)
    std     %r28, 144(%r1)
    std     %r29, 152(%r1)
    std     %r30, 160(%r1)
    std     %r31, 168(%r1)

    # Record this helper's SP for the VM.
    std     %r1, 0(%r6)

    # Load the parent's frame pointer and TOC from the CONTEXT.
    ld      %r31, OFFSETOF__CONTEXT__R31(%r4)
    ld      %r2,  OFFSETOF__CONTEXT__R2(%r4)

    # r3 remains throwable.
    # ELFv2 indirect-call target convention.
    mr      %r12, %r5
    mtctr   %r12
    bctrl

    # Restore this helper's original nonvolatile state.
    ld      %r14,  32(%r1)
    ld      %r15,  40(%r1)
    ld      %r16,  48(%r1)
    ld      %r17,  56(%r1)
    ld      %r18,  64(%r1)
    ld      %r19,  72(%r1)
    ld      %r20,  80(%r1)
    ld      %r21,  88(%r1)
    ld      %r22,  96(%r1)
    ld      %r23, 104(%r1)
    ld      %r24, 112(%r1)
    ld      %r25, 120(%r1)
    ld      %r26, 128(%r1)
    ld      %r27, 136(%r1)
    ld      %r28, 144(%r1)
    ld      %r29, 152(%r1)
    ld      %r30, 160(%r1)
    ld      %r31, 168(%r1)

    addi    %r1, %r1, 176
    ld      %r2, 24(%r1)
    ld      %r0, 16(%r1)
    mtlr    %r0
    blr

NESTED_END CallEHFilterFunclet, _TEXT

// ------------------------------------------------------------------
// ThisPtrRetBufPrecodeWorker
//
// In: METHODDESC_REGISTER (%r11) = pointer to ThisPtrRetBufPrecodeData
//     r3 = This pointer
//     r4 = Return buffer pointer
//
LEAF_ENTRY ThisPtrRetBufPrecodeWorker, _TEXT
    ld    %r12, ThisPtrRetBufPrecodeData__Target(METHODDESC_REGISTER)
    mr    %r0, %r3     // Move first arg pointer (this) to temp register
    mr    %r3, %r4     // Move ret buf arg pointer to first arg (r3)
    mr    %r4, %r0     // Move temp register to second arg (r4)
    mtctr %r12
    bctr
LEAF_END ThisPtrRetBufPrecodeWorker, _TEXT

// ------------------------------------------------------------------
// GenerateRedirectedStubWithFrame
//
.macro GenerateRedirectedStubWithFrame stub, target
    NESTED_ENTRY \stub, _TEXT, NoHandler
        mflr  %r0
        std   %r0, 16(%r1)
        std   %r31, -8(%r1)
        stdu  %r1, -(SIZEOF__FaultingExceptionFrame + 32)(%r1)
        .cfi_def_cfa_offset (SIZEOF__FaultingExceptionFrame + 32)
        .cfi_offset 65, 16
        .cfi_offset 31, -8
        mr    %r31, %r1
        .cfi_def_cfa_register 31

        addi  %r3, %r1, 32

        li    %r0, 0
        std   %r0, 0(%r3)
        std   %r0, OFFSETOF__FaultingExceptionFrame__m_fFilterExecuted(%r3)

        bl    C_FUNC(\target)
        nop
        trap
    NESTED_END \stub, _TEXT
.endm

GenerateRedirectedStubWithFrame RedirectForThreadAbort, ThrowControlForThread

// ------------------------------------------------------------------
// Helper to construct a TransitionBlock and call IL_Throw_Impl / IL_ThrowExact_Impl / IL_Rethrow_Impl
//
NESTED_ENTRY IL_Throw, _TEXT, NoHandler
    std   %r2, 24(%r1)
    addis %r2, %r12, (.TOC.-IL_Throw)@ha
    addi  %r2, %r2, (.TOC.-IL_Throw)@l
    mflr  %r0
    std   %r0, 16(%r1)
    std   %r31, -8(%r1)
    stdu  %r1, -496(%r1)
    .cfi_def_cfa_offset 496
    .cfi_offset 65, 16
    .cfi_offset 31, -8
    mr    %r31, %r1
    .cfi_def_cfa_register 31

    std   %r3, 32(%r1)
    std   %r4, 40(%r1)
    std   %r5, 48(%r1)
    std   %r6, 56(%r1)
    std   %r7, 64(%r1)
    std   %r8, 72(%r1)
    std   %r9, 80(%r1)
    std   %r10, 88(%r1)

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

    // Call IL_Throw_Impl(Object* obj, TransitionBlock* transitionBlock)
    mr    %r4, %r1
    bl    C_FUNC(IL_Throw_Impl)
    nop
    trap
NESTED_END IL_Throw, _TEXT

NESTED_ENTRY IL_ThrowExact, _TEXT, NoHandler
    std   %r2, 24(%r1)
    addis %r2, %r12, (.TOC.-IL_ThrowExact)@ha
    addi  %r2, %r2, (.TOC.-IL_ThrowExact)@l
    mflr  %r0
    std   %r0, 16(%r1)
    std   %r31, -8(%r1)
    stdu  %r1, -496(%r1)
    .cfi_def_cfa_offset 496
    .cfi_offset 65, 16
    .cfi_offset 31, -8
    mr    %r31, %r1
    .cfi_def_cfa_register 31

    std   %r3, 32(%r1)
    std   %r4, 40(%r1)
    std   %r5, 48(%r1)
    std   %r6, 56(%r1)
    std   %r7, 64(%r1)
    std   %r8, 72(%r1)
    std   %r9, 80(%r1)
    std   %r10, 88(%r1)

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

    // Call IL_ThrowExact_Impl(Object* obj, TransitionBlock* transitionBlock)
    mr    %r4, %r1
    bl    C_FUNC(IL_ThrowExact_Impl)
    nop
    trap
NESTED_END IL_ThrowExact, _TEXT

NESTED_ENTRY IL_Rethrow, _TEXT, NoHandler
    std   %r2, 24(%r1)
    addis %r2, %r12, (.TOC.-IL_Rethrow)@ha
    addi  %r2, %r2, (.TOC.-IL_Rethrow)@l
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

    // Call IL_Rethrow_Impl(TransitionBlock* transitionBlock)
    mr    %r3, %r1
    bl    C_FUNC(IL_Rethrow_Impl)
    nop
    trap
NESTED_END IL_Rethrow, _TEXT

#ifdef FEATURE_ON_STACK_REPLACEMENT

NESTED_ENTRY JIT_Patchpoint, _TEXT, NoHandler
 std %r2, 24(%r1)
 addis %r2, %r12, (.TOC.-JIT_Patchpoint)@ha
 addi %r2, %r2, (.TOC.-JIT_Patchpoint)@l
 mflr %r0
 std %r0, 16(%r1)
 std %r31, -8(%r1)
 stdu %r1, -496(%r1)
 .cfi_def_cfa_offset 496
 .cfi_offset 65, 16
 .cfi_offset 31, -8
 mr %r31, %r1
 .cfi_def_cfa_register 31

 std %r3, 32(%r1)
 std %r4, 40(%r1)
 std %r5, 48(%r1)
 std %r6, 56(%r1)
 std %r7, 64(%r1)
 std %r8, 72(%r1)
 std %r9, 80(%r1)
 std %r10, 88(%r1)

 stfd %f1, 96(%r1)
 stfd %f2, 104(%r1)
 stfd %f3, 112(%r1)
 stfd %f4, 120(%r1)
 stfd %f5, 128(%r1)
 stfd %f6, 136(%r1)
 stfd %f7, 144(%r1)
 stfd %f8, 152(%r1)
 stfd %f9, 160(%r1)
 stfd %f10, 168(%r1)
 stfd %f11, 176(%r1)
 stfd %f12, 184(%r1)
 stfd %f13, 192(%r1)

 std %r14, 200(%r1)
 std %r15, 208(%r1)
 std %r16, 216(%r1)
 std %r17, 224(%r1)
 std %r18, 232(%r1)
 std %r19, 240(%r1)
 std %r20, 248(%r1)
 std %r21, 256(%r1)
 std %r22, 264(%r1)
 std %r23, 272(%r1)
 std %r24, 280(%r1)
 std %r25, 288(%r1)
 std %r26, 296(%r1)
 std %r27, 304(%r1)
 std %r28, 312(%r1)
 std %r29, 320(%r1)
 std %r30, 328(%r1)
 std %r31, 336(%r1)

 stfd %f14, 344(%r1)
 stfd %f15, 352(%r1)
 stfd %f16, 360(%r1)
 stfd %f17, 368(%r1)
 stfd %f18, 376(%r1)
 stfd %f19, 384(%r1)
 stfd %f20, 392(%r1)
 stfd %f21, 400(%r1)
 stfd %f22, 408(%r1)
 stfd %f23, 416(%r1)
 stfd %f24, 424(%r1)
 stfd %f25, 432(%r1)
 stfd %f26, 440(%r1)
 stfd %f27, 448(%r1)
 stfd %f28, 456(%r1)
 stfd %f29, 464(%r1)
 stfd %f30, 472(%r1)
 stfd %f31, 480(%r1)

 mr %r3, %r1
 bl C_FUNC(JIT_PatchpointWorkerWorkerWithPolicy)
 mr %r12, %r3

 ld %r3, 32(%r1)
 ld %r4, 40(%r1)
 ld %r5, 48(%r1)
 ld %r6, 56(%r1)
 ld %r7, 64(%r1)
 ld %r8, 72(%r1)
 ld %r9, 80(%r1)
 ld %r10, 88(%r1)

 lfd %f1, 96(%r1)
 lfd %f2, 104(%r1)
 lfd %f3, 112(%r1)
 lfd %f4, 120(%r1)
 lfd %f5, 128(%r1)
 lfd %f6, 136(%r1)
 lfd %f7, 144(%r1)
 lfd %f8, 152(%r1)
 lfd %f9, 160(%r1)
 lfd %f10, 168(%r1)
 lfd %f11, 176(%r1)
 lfd %f12, 184(%r1)
 lfd %f13, 192(%r1)

 ld %r14, 200(%r1)
 ld %r15, 208(%r1)
 ld %r16, 216(%r1)
 ld %r17, 224(%r1)
 ld %r18, 232(%r1)
 ld %r19, 240(%r1)
 ld %r20, 248(%r1)
 ld %r21, 256(%r1)
 ld %r22, 264(%r1)
 ld %r23, 272(%r1)
 ld %r24, 280(%r1)
 ld %r25, 288(%r1)
 ld %r26, 296(%r1)
 ld %r27, 304(%r1)
 ld %r28, 312(%r1)
 ld %r29, 320(%r1)
 ld %r30, 328(%r1)
 ld %r31, 336(%r1)

 lfd %f14, 344(%r1)
 lfd %f15, 352(%r1)
 lfd %f16, 360(%r1)
 lfd %f17, 368(%r1)
 lfd %f18, 376(%r1)
 lfd %f19, 384(%r1)
 lfd %f20, 392(%r1)
 lfd %f21, 400(%r1)
 lfd %f22, 408(%r1)
 lfd %f23, 416(%r1)
 lfd %f24, 424(%r1)
 lfd %f25, 432(%r1)
 lfd %f26, 440(%r1)
 lfd %f27, 448(%r1)
 lfd %f28, 456(%r1)
 lfd %f29, 464(%r1)
 lfd %f30, 472(%r1)
 lfd %f31, 480(%r1)

 addi %r1, %r1, 496
 ld %r0, 16(%r1)
 mtlr %r0
 ld %r31, -8(%r1)
 ld %r2, 24(%r1)
 mr %r3, %r12
 blr
NESTED_END JIT_Patchpoint, _TEXT

LEAF_ENTRY JIT_PatchpointForced, _TEXT
 mr %r4, %r3
 li %r3, 0
 b C_FUNC(JIT_Patchpoint)
LEAF_END JIT_PatchpointForced, _TEXT

#endif // FEATURE_ON_STACK_REPLACEMENT