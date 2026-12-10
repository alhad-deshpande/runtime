// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
//*****************************************************************************
// File: primitives.cpp
//
// Platform-specific debugger primitives
//
//*****************************************************************************

#include "primitives.h"

//
// CopyThreadContext() does an intelligent copy from pSrc to pDst,
// respecting the ContextFlags of both contexts.
//
void CORDbgCopyThreadContext(BYTE* pDstBuffer, ULONG32 cbDst, const BYTE* pSrcBuffer, ULONG32 cbSrc)
{
    _ASSERTE(cbDst >= sizeof(DT_CONTEXT));
    _ASSERTE(cbSrc >= sizeof(DT_CONTEXT));

    DT_CONTEXT* pDst = reinterpret_cast<DT_CONTEXT*>(pDstBuffer);
    const DT_CONTEXT* pSrc = reinterpret_cast<const DT_CONTEXT*>(pSrcBuffer);

    DWORD dstFlags = pDst->ContextFlags;
    DWORD srcFlags = pSrc->ContextFlags;
    LOG((LF_CORDB, LL_INFO1000000,
         "CP::CTC: pDst=%p dstFlags=0x%x, pSrc=%p srcFlags=0x%x\n",
         (void*)pDst, dstFlags, (void*)pSrc, srcFlags));

    if ((dstFlags & srcFlags & CONTEXT_CONTROL) == CONTEXT_CONTROL)
    {
        pDst->Nip = pSrc->Nip;
        pDst->Msr = pSrc->Msr;
        pDst->Ctr = pSrc->Ctr;
        pDst->Link = pSrc->Link;
        pDst->Xer = pSrc->Xer;
        pDst->Ccr = pSrc->Ccr;
    }

    if ((dstFlags & srcFlags & CONTEXT_INTEGER) == CONTEXT_INTEGER)
    {
        for (int i = 0; i < 32; i++)
        {
            pDst->Gpr[i] = pSrc->Gpr[i];
        }
    }

    if ((dstFlags & srcFlags & CONTEXT_FLOATING_POINT) == CONTEXT_FLOATING_POINT)
    {
        for (int i = 0; i < 32; i++)
        {
            pDst->Fpr[i] = pSrc->Fpr[i];
        }
        pDst->Fpscr = pSrc->Fpscr;
    }
}
