// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

// This file is used to allow sharing of assembly code between NativeAOT and CoreCLR, which have different conventions about how to ensure that constants offsets are accessible

#include "asmconstants.h"
#include "unixasmmacros.inc"

.macro TAILCALL_GC_POLL_RARE
	addis %r12, %r2, g_pPollGC@toc@ha
	ld    %r12, g_pPollGC@toc@l(%r12)
	ld    %r12, 0(%r12)
	mtctr %r12
	bctr
.endm
