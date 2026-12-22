// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "unixasmmacros.inc"

LEAF_ENTRY DBG_DebugBreak, _TEXT
	// Build a real frame (LR saved at 16(caller sp)) so that debuggers can unwind past
	// the assert that called us; a bare "bl abort" overwrites LR and truncates the backtrace.
	mflr %r0
	std %r0, 16(%r1)
	stdu %r1, -32(%r1)
	.cfi_def_cfa_offset 32
	.cfi_offset 65, 16
	bl abort
	nop
LEAF_END_MARKED DBG_DebugBreak, _TEXT

