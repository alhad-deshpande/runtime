// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "AsmMacros_Shared.h"

// The ppc64le allocation helpers have no inline fast path yet: every call builds a TransitionBlock and goes
// through RhpGcAlloc, which allocates from the thread's allocation context and handles all error cases
// (overflow, out of memory, finalizable types).

// Object* RhpNewFast(MethodTable* pMT)
ALLOC_HELPER_OBJECT RhpNewFast

// Object* RhpNewVariableSizeObject(MethodTable* pMT, intptr_t numElements)
ALLOC_HELPER_ARRAY RhpNewVariableSizeObject

// Object* RhpNewArrayFast(MethodTable* pMT, intptr_t size)
ALLOC_HELPER_ARRAY RhpNewArrayFast

// Object* RhpNewPtrArrayFast(MethodTable* pMT, intptr_t size)
ALLOC_HELPER_ARRAY RhpNewPtrArrayFast

// Object* RhNewString(MethodTable* pMT, intptr_t stringLength)
ALLOC_HELPER_ARRAY RhNewString
