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
# Returns:
#   r3 = filter result
#
NESTED_ENTRY CallEHFilterFunclet, _TEXT, NoHandler

    # Preserve this helper's LR and TOC in its caller linkage area.
    mflr    %r0
    std     %r0, 16(%r1)
    std     %r2, 24(%r1)

    # 32-byte linkage area + saved r31, rounded to 16 bytes.
    stdu    %r1, -48(%r1)
    .cfi_def_cfa_offset 48
    .cfi_offset 65, 16
    .cfi_offset 2, 24
    .cfi_offset 31, -16

    # Save this helper's frame pointer before replacing it with the parent's.
    std     %r31, 32(%r1)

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

    # Restore helper state.
    ld      %r31, 32(%r1)
    addi    %r1, %r1, 48
    ld      %r2, 24(%r1)
    ld      %r0, 16(%r1)
    mtlr    %r0
    blr

NESTED_END CallEHFilterFunclet, _TEXT