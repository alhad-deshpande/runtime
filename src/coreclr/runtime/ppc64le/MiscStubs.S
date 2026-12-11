// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "AsmMacros_Shared.h"

LEAF_ENTRY RhpGcPoll, _TEXT
	addis %r12, %r2, g_TrapReturningThreads@toc@ha
	ld    %r12, g_TrapReturningThreads@toc@l(%r12)
	lwz   %r12, 0(%r12)
	cmpwi %r12, 0
	bne   LOCAL_LABEL(RhpGcPoll_RarePath)
	blr
LOCAL_LABEL(RhpGcPoll_RarePath):
	TAILCALL_GC_POLL_RARE
LEAF_END RhpGcPoll, _TEXT
