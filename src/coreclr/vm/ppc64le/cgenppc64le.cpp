// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
//
// Various helper routines for generating ppc64le assembly code.
//

// Precompiled Header

#include "common.h"

#include "stublink.h"
#include "cgensys.h"
#include "siginfo.hpp"
#include "excep.h"
#include "ecall.h"
#include "dllimport.h"
#include "dllimportcallback.h"
#include "dbginterface.h"
#include "fcall.h"
#include "array.h"
#include "virtualcallstub.h"
#include "jitinterface.h"

void UpdateRegDisplayFromCalleeSavedRegisters(REGDISPLAY * pRD, CalleeSavedRegisters * pRegs)
{
    LIMITED_METHOD_CONTRACT;

    T_CONTEXT * pContext = pRD->pCurrentContext;
#define CALLEE_SAVED_REGISTER(regname) pContext->regname = pRegs->regname;
    ENUM_CALLEE_SAVED_REGISTERS();
#undef CALLEE_SAVED_REGISTER

    KNONVOLATILE_CONTEXT_POINTERS * pContextPointers = pRD->pCurrentContextPointers;
#define CALLEE_SAVED_REGISTER(regname) pContextPointers->regname = (PULONG64)&pRegs->regname;
    ENUM_CALLEE_SAVED_REGISTERS();
#undef CALLEE_SAVED_REGISTER
}

void ClearRegDisplayArgumentAndScratchRegisters(REGDISPLAY * pRD)
{
    LIMITED_METHOD_CONTRACT;

    KNONVOLATILE_CONTEXT_POINTERS * pContextPointers = pRD->pCurrentContextPointers;
//    pContextPointers->R0 = NULL;
//    pContextPointers->R1 = NULL;
//    pContextPointers->R2 = NULL;
//    pContextPointers->R3 = NULL;
//    pContextPointers->R4 = NULL;
//    pContextPointers->R5 = NULL;
}

void TransitionFrame::UpdateRegDisplay_Impl(const PREGDISPLAY pRD, bool updateFloats)
{
    LIMITED_METHOD_CONTRACT;

#ifndef DACCESS_COMPILE
    if (updateFloats)
    {
        UpdateFloatingPointRegisters(pRD, GetSP());
        _ASSERTE(pRD->pCurrentContext->Nip == GetReturnAddress());
    }
#endif // DACCESS_COMPILE

    pRD->IsCallerContextValid = FALSE;

    pRD->pCurrentContext->Nip = GetReturnAddress();
    pRD->pCurrentContext->R1 = GetSP();

    UpdateRegDisplayFromCalleeSavedRegisters(pRD, GetCalleeSavedRegisters());
    ClearRegDisplayArgumentAndScratchRegisters(pRD);

    // On PPC64LE, the stub prolog saves the caller's R31 (the frame pointer of the
    // managed frame that called into the stub) at [old_SP - 8], which is the
    // m_saveFrameAddress field of the TransitionBlock (offset 488).  The
    // m_calleeSavedRegisters.R31 slot (offset 336) holds the stub's own frame
    // pointer (new_SP) and must NOT be used to restore R31 in the resume context.
    //
    // Override the context pointer so UpdateNonvolatileRegisters restores the
    // correct value (the calling managed frame's R31) from m_saveFrameAddress.
    //
    // DAC note: GetTransitionBlock() is a target address; dereference through
    // PTR_TADDR for cross-process safety.
    {
        TADDR saveFrameAddrSlot = GetTransitionBlock() + offsetof(TransitionBlock, m_saveFrameAddress);
        PTR_TADDR pSaveFrameAddr = dac_cast<PTR_TADDR>(saveFrameAddrSlot);
        pRD->pCurrentContext->R31 = (DWORD64)*pSaveFrameAddr;
        pRD->pCurrentContextPointers->R31 = (DWORD64*)pSaveFrameAddr;
    }

    SyncRegDisplayToCurrentContext(pRD);

    LOG((LF_GCROOTS, LL_INFO100000, "STACKWALK    TransitionFrame::UpdateRegDisplay_Impl(ip:%p, sp:%p)\n", (void*)pRD->ControlPC, (void*)pRD->SP));
}

void InlinedCallFrame::UpdateRegDisplay_Impl(const PREGDISPLAY pRD, bool updateFloats)
{
    CONTRACTL
    {
        NOTHROW;
        GC_NOTRIGGER;
#ifdef PROFILING_SUPPORTED
        PRECONDITION(CORProfilerStackSnapshotEnabled() || InlinedCallFrame::FrameHasActiveCall(this));
#endif
        MODE_ANY;
        SUPPORTS_DAC;
    }
    CONTRACTL_END;

    if (!InlinedCallFrame::FrameHasActiveCall(this))
    {
        LOG((LF_CORDB, LL_ERROR, "WARNING: InlinedCallFrame::UpdateRegDisplay called on inactive frame %p\n", this));
        return;
    }

#ifndef DACCESS_COMPILE
    if (updateFloats)
    {
        UpdateFloatingPointRegisters(pRD, dac_cast<TADDR>(GetCallSiteSP()));
    }
#endif // DACCESS_COMPILE

    pRD->IsCallerContextValid = FALSE;

    pRD->pCurrentContext->Nip = *(DWORD64 *)&m_pCallerReturnAddress;
    pRD->pCurrentContext->R1 = *(DWORD64 *)&m_pCallSiteSP;
    pRD->pCurrentContext->R31 = *(DWORD64 *)&m_pCalleeSavedFP;

    ClearRegDisplayArgumentAndScratchRegisters(pRD);

#define CALLEE_SAVED_REGISTER(regname) pRD->pCurrentContextPointers->regname = NULL;
    ENUM_CALLEE_SAVED_REGISTERS();
#undef CALLEE_SAVED_REGISTER

    pRD->pCurrentContextPointers->R31 = (DWORD64 *)&m_pCalleeSavedFP;

    SyncRegDisplayToCurrentContext(pRD);

    LOG((LF_GCROOTS, LL_INFO100000, "STACKWALK    InlinedCallFrame::UpdateRegDisplay_Impl(ip:%p, sp:%p)\n", (void*)pRD->ControlPC, (void*)pRD->SP));
}

void FaultingExceptionFrame::UpdateRegDisplay_Impl(const PREGDISPLAY pRD, bool updateFloats)
{
    LIMITED_METHOD_DAC_CONTRACT;

    memcpy(pRD->pCurrentContext, &m_ctx, sizeof(T_CONTEXT));

    pRD->ControlPC = ::GetIP(&m_ctx);
    pRD->SP = ::GetSP(&m_ctx);

#ifdef DACCESS_COMPILE
    T_CONTEXT *pContext = pRD->pCurrentContext;
#else
    T_CONTEXT *pContext = &m_ctx;
#endif

#define CALLEE_SAVED_REGISTER(regname) pRD->pCurrentContextPointers->regname = (PDWORD64)&pContext->regname;
    ENUM_CALLEE_SAVED_REGISTERS();
#undef CALLEE_SAVED_REGISTER

    ClearRegDisplayArgumentAndScratchRegisters(pRD);

    pRD->IsCallerContextValid = FALSE;

    LOG((LF_GCROOTS, LL_INFO100000, "STACKWALK    FaultingExceptionFrame::UpdateRegDisplay_Impl(pc:%p, sp:%p)\n",
         reinterpret_cast<void*>(pRD->ControlPC), reinterpret_cast<void*>(pRD->SP)));
}

#ifdef FEATURE_HIJACK
TADDR ResumableFrame::GetReturnAddressPtr_Impl(void)
{
    LIMITED_METHOD_DAC_CONTRACT;
    return dac_cast<TADDR>(m_Regs) + offsetof(T_CONTEXT, Nip);
}

void ResumableFrame::UpdateRegDisplay_Impl(const PREGDISPLAY pRD, bool updateFloats)
{
    CONTRACTL
    {
        NOTHROW;
        GC_NOTRIGGER;
        MODE_ANY;
        SUPPORTS_DAC;
    }
    CONTRACTL_END;

    CopyMemory(pRD->pCurrentContext, m_Regs, sizeof(T_CONTEXT));

    pRD->ControlPC = m_Regs->Nip;
    pRD->SP = m_Regs->R1;

#define CALLEE_SAVED_REGISTER(regname) pRD->pCurrentContextPointers->regname = (PDWORD64)&m_Regs->regname;
    ENUM_CALLEE_SAVED_REGISTERS();
#undef CALLEE_SAVED_REGISTER

    pRD->IsCallerContextValid = FALSE;

    LOG((LF_GCROOTS, LL_INFO100000, "STACKWALK    ResumableFrame::UpdateRegDisplay_Impl(pc:%p, sp:%p)\n",
         reinterpret_cast<void*>(pRD->ControlPC), reinterpret_cast<void*>(pRD->SP)));
}

// The HijackFrame has to know the registers that are pushed by OnHijackTripThread
void HijackFrame::UpdateRegDisplay_Impl(const PREGDISPLAY pRD, bool updateFloats)
{
    LIMITED_METHOD_CONTRACT;

    pRD->IsCallerContextValid = FALSE;

    pRD->pCurrentContext->Nip = m_ReturnAddress;
    pRD->pCurrentContext->R1 = PTR_TO_MEMBER_TADDR(HijackArgs, m_Args, Nip) + sizeof(void *);

    UpdateRegDisplayFromCalleeSavedRegisters(pRD, &(m_Args->Regs));

    SyncRegDisplayToCurrentContext(pRD);

    LOG((LF_GCROOTS, LL_INFO100000, "STACKWALK    HijackFrame::UpdateRegDisplay_Impl(pc:%p, sp:%p)\n",
         reinterpret_cast<void*>(pRD->ControlPC), reinterpret_cast<void*>(pRD->SP)));
}
#endif // FEATURE_HIJACK

#ifndef DACCESS_COMPILE
#ifdef FEATURE_READYTORUN

PCODE DynamicHelpers::CreateHelper(LoaderAllocator * pAllocator, TADDR arg, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateHelper");
    return NULL;
}

void DynamicHelpers::EmitHelperWithArg(BYTE*& p, size_t rxOffset, LoaderAllocator * pAllocator, TADDR arg, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI EmitHelperWithArg");
}

PCODE DynamicHelpers::CreateHelperWithArg(LoaderAllocator * pAllocator, TADDR arg, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateHelperWithArg");
    return NULL;
}

PCODE DynamicHelpers::CreateHelper(LoaderAllocator * pAllocator, TADDR arg, TADDR arg2, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateHelper");
    return NULL;
}

PCODE DynamicHelpers::CreateHelperArgMove(LoaderAllocator * pAllocator, TADDR arg, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateHelperArgMove");
    return NULL;
}

PCODE DynamicHelpers::CreateReturn(LoaderAllocator * pAllocator)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateReturn");
    return NULL;
}

PCODE DynamicHelpers::CreateReturnConst(LoaderAllocator * pAllocator, TADDR arg)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateReturnConst");
    return NULL;
}

PCODE DynamicHelpers::CreateReturnIndirConst(LoaderAllocator * pAllocator, TADDR arg, INT8 offset)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateReturnIndirConst");
    return NULL;
}

PCODE DynamicHelpers::CreateHelperWithTwoArgs(LoaderAllocator * pAllocator, TADDR arg, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateHelperWithTwoArgs");
    return NULL;
}

PCODE DynamicHelpers::CreateHelperWithTwoArgs(LoaderAllocator * pAllocator, TADDR arg, TADDR arg2, PCODE target)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateHelperWithTwoArgs");
    return NULL;
}

PCODE DynamicHelpers::CreateDictionaryLookupHelper(LoaderAllocator * pAllocator, CORINFO_RUNTIME_LOOKUP * pLookup, DWORD dictionaryIndexAndSlot, Module * pModule)
{
    abort();
    _ASSERTE(!"PPC64LE:NYI CreateDictionaryLookupHelper");
    return NULL;
}

#endif // FEATURE_READYTORUN

#endif // DACCESS_COMPILE
