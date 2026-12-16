// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "AsmMacros_Shared.h"

LEAF_ENTRY RhpGcPoll, _TEXT
	// ELFv2 ABI: called from JIT'd code with r12 = function address; establish our TOC.
	addis %r2, %r12, (.TOC.-RhpGcPoll)@ha
	addi  %r2, %r2,  (.TOC.-RhpGcPoll)@l
	// g_TrapReturningThreads is an int32 variable: @toc@ha/@toc@l address the variable itself,
	// so load its value directly (a pointer-sized ld here would read the value, not an address).
	addis %r12, %r2, g_TrapReturningThreads@toc@ha
	lwz   %r12, g_TrapReturningThreads@toc@l(%r12)
	cmpwi %r12, 0
	bne   LOCAL_LABEL(RhpGcPoll_RarePath)
	blr
LOCAL_LABEL(RhpGcPoll_RarePath):
	TAILCALL_GC_POLL_RARE
LEAF_END RhpGcPoll, _TEXT
