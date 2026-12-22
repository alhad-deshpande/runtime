// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

#include "AsmMacros_Shared.h"

// Object* RhpNew(MethodTable* pMT)
//
// Allocate non-array object, slow path.
ALLOC_HELPER_OBJECT RhpNew

// Object* RhpNewMaybeFrozen(MethodTable* pMT)
//
// Allocate non-array object, may be on frozen heap.
NESTED_ENTRY RhpNewMaybeFrozen, _TEXT, NoHandler
    PUSH_COOP_PINVOKE_FRAME RhpNewMaybeFrozen
    li    %r4, 0                    // numElements
    mr    %r5, %r1                  // pTransitionBlock
    // Object* RhpGcAllocMaybeFrozen(MethodTable* pMT, intptr_t numElements, TransitionBlock* pTransitionBlock)
    bl    C_FUNC(RhpGcAllocMaybeFrozen)
    nop
    POP_COOP_PINVOKE_FRAME
NESTED_END RhpNewMaybeFrozen, _TEXT

// Object* RhpNewArrayMaybeFrozen(MethodTable* pMT, INT_PTR size)
//
// Allocate array object, may be on frozen heap.
NESTED_ENTRY RhpNewArrayMaybeFrozen, _TEXT, NoHandler
    PUSH_COOP_PINVOKE_FRAME RhpNewArrayMaybeFrozen
    mr    %r5, %r1                  // pTransitionBlock (numElements is already in r4)
    bl    C_FUNC(RhpGcAllocMaybeFrozen)
    nop
    POP_COOP_PINVOKE_FRAME
NESTED_END RhpNewArrayMaybeFrozen, _TEXT
