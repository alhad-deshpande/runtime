// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
//
// FILE: profiler.cpp
//

#include "common.h"

#ifdef PROFILING_SUPPORTED
#include "asmconstants.h"
#include "proftoeeinterfaceimpl.h"

// Offset of the stack-passed arguments relative to the stack pointer of the profiled method:
// 32 bytes of linkage area followed by the 64 bytes of the parameter save area which shadows r3-r10.
#define PROFILE_STACK_ARGS_OFFSET (32 + 64)

// A single precision value held in a floating-point register is kept in the double precision format.
static UINT32 SingleFromFPRegister(UINT64 regValue)
{
    LIMITED_METHOD_CONTRACT;

    double d;
    memcpy(&d, &regValue, sizeof(d));

    float f = (float)d;

    UINT32 bits;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

/*
 * ProfileGetIPFromPlatformSpecificHandle
 *
 * This routine takes the platformSpecificHandle and retrieves from it the
 * IP value.
 *
 * Parameters:
 *    handle - the platformSpecificHandle passed to ProfileEnter/Leave/Tailcall
 *
 * Returns:
 *    The IP value stored in the handle.
 */
UINT_PTR ProfileGetIPFromPlatformSpecificHandle(void *handle)
{
    LIMITED_METHOD_CONTRACT;

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(handle);
    return (UINT_PTR)pData->Pc;
}


/*
 * ProfileSetFunctionIDInPlatformSpecificHandle
 *
 * This routine takes the platformSpecificHandle and functionID, and assign
 * functionID to functionID field of platformSpecificHandle.
 *
 * Parameters:
 *    pPlatformSpecificHandle - the platformSpecificHandle passed to ProfileEnter/Leave/Tailcall
 *    functionID - the FunctionID to be assigned
 *
 * Returns:
 *    None
 */
void ProfileSetFunctionIDInPlatformSpecificHandle(void * pPlatformSpecificHandle, FunctionID functionID)
{
    LIMITED_METHOD_CONTRACT;

    _ASSERTE(pPlatformSpecificHandle != nullptr);
    _ASSERTE(functionID != 0);

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(pPlatformSpecificHandle);
    pData->functionId = functionID;
}

/*
 * ProfileArgIterator::ProfileArgIterator
 *
 * Constructor. Initializes for arg iteration.
 *
 * Parameters:
 *    pMetaSig - The signature of the method we are going iterate over
 *    platformSpecificHandle - the value passed to ProfileEnter/Leave/Tailcall
 *
 * Returns:
 *    None.
 */
ProfileArgIterator::ProfileArgIterator(MetaSig * pSig, void * platformSpecificHandle) :
    m_argIterator(pSig), m_bufferPos(0)
{
    WRAPPER_NO_CONTRACT;

    _ASSERTE(pSig != nullptr);
    _ASSERTE(platformSpecificHandle != nullptr);

    m_handle = platformSpecificHandle;

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(platformSpecificHandle);
    ZeroMemory(pData->buffer, PROFILE_PLATFORM_SPECIFIC_DATA_BUFFER_SIZE);

    // Get the hidden arg if there is one
    MethodDesc* pMD = FunctionIdToMethodDesc(pData->functionId);

    if ((pData->hiddenArg == nullptr) && (pMD->RequiresInstArg() || pMD->AcquiresInstMethodTableFromThis()))
    {
        if ((pData->flags & PROFILE_ENTER) != 0)
        {
            if (pMD->AcquiresInstMethodTableFromThis())
            {
                pData->hiddenArg = GetThis();
            }
            else
            {
                // The generic instantiation parameter comes after the optional "this" pointer
                // and the optional return buffer pointer.
                int idxHiddenArg = 0;

                if (m_argIterator.HasThis())
                {
                    idxHiddenArg++;
                }

                if (m_argIterator.HasRetBuffArg())
                {
                    idxHiddenArg++;
                }

                pData->hiddenArg = (void*)((INT_PTR*)&pData->argumentRegisters)[idxHiddenArg];
            }
        }
        else
        {
            EECodeInfo codeInfo((PCODE)pData->Pc);

            pData->hiddenArg = EECodeManager::GetExactGenericsToken((TADDR)(pData->probeSp), (TADDR)(pData->Fp), &codeInfo);
        }
    }
}

/*
 * ProfileArgIterator::~ProfileArgIterator
 *
 * Destructor, releases all resources.
 *
 */
ProfileArgIterator::~ProfileArgIterator()
{
    LIMITED_METHOD_CONTRACT;

    m_handle = nullptr;
}

/*
 * ProfileArgIterator::CopyStructFromFPRegs
 *
 * A float (or an HFA of floats) is kept in floating-point register(s) in the double precision
 * format, one register per field. Copy the fields to a temporary buffer in memory so they are
 * laid out contiguously as single precision values.
 */
LPVOID ProfileArgIterator::CopyStructFromFPRegs(int firstFPReg, int numFPRegs, int hfaFieldSize)
{
    WRAPPER_NO_CONTRACT;

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(m_handle);

    _ASSERTE(hfaFieldSize == 4);
    _ASSERTE(firstFPReg + numFPRegs <= NUM_FLOAT_ARGUMENT_REGISTERS);
    _ASSERTE(m_bufferPos + numFPRegs * sizeof(UINT32) <= PROFILE_PLATFORM_SPECIFIC_DATA_BUFFER_SIZE);

    UINT32* pDest = (UINT32*)&pData->buffer[m_bufferPos];

    for (int i = 0; i < numFPRegs; ++i)
    {
        pDest[i] = SingleFromFPRegister(pData->floatArgumentRegisters.d[firstFPReg + i]);
    }

    m_bufferPos += numFPRegs * sizeof(UINT32);

    return pDest;
}

/*
 * ProfileArgIterator::GetNextArgAddr
 *
 * After initialization, this method is called repeatedly until it
 * returns NULL to get the address of each arg.  Note: this address
 * could be anywhere on the stack.
 *
 * Returns:
 *    Address of the argument, or NULL if iteration is complete.
 */
LPVOID ProfileArgIterator::GetNextArgAddr()
{
    WRAPPER_NO_CONTRACT;

    _ASSERTE(m_handle != nullptr);

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(m_handle);

    if ((pData->flags & (PROFILE_LEAVE | PROFILE_TAILCALL)) != 0)
    {
        _ASSERTE(!"GetNextArgAddr() - arguments are not available in leave and tailcall probes");
        return nullptr;
    }

    int argOffset = m_argIterator.GetNextOffset();

    if (argOffset == TransitionBlock::InvalidOffset)
    {
        return nullptr;
    }

    if (TransitionBlock::IsFloatArgumentRegisterOffset(argOffset))
    {
        ArgLocDesc argLocDesc;
        m_argIterator.GetArgLoc(argOffset, &argLocDesc);

        TypeHandle thArg;
        CorElementType argType = m_argIterator.GetArgType(&thArg);

        bool isSingle = (argType == ELEMENT_TYPE_R4) ||
                        ((argType == ELEMENT_TYPE_VALUETYPE) && !thArg.IsNull() && thArg.IsHFA() &&
                         (thArg.GetHFAType() == CORINFO_HFA_ELEM_FLOAT));

        if (isSingle)
        {
            return CopyStructFromFPRegs(argLocDesc.m_idxFloatReg, argLocDesc.m_cFloatReg, 4);
        }

        return (LPBYTE)&pData->floatArgumentRegisters.d[argLocDesc.m_idxFloatReg];
    }

    if (TransitionBlock::IsArgumentRegisterOffset(argOffset))
    {
        return (LPBYTE)&pData->argumentRegisters + (argOffset - TransitionBlock::GetOffsetOfArgumentRegisters());
    }

    _ASSERTE(TransitionBlock::IsStackArgumentOffset(argOffset));

    return (LPBYTE)pData->profiledSp + PROFILE_STACK_ARGS_OFFSET + (argOffset - TransitionBlock::GetOffsetOfArgs());
}

/*
 * ProfileArgIterator::GetHiddenArgValue
 *
 * Called after initialization, any number of times, to retrieve any
 * hidden argument, so that resolution for Generics can be done.
 *
 * Parameters:
 *    None.
 *
 * Returns:
 *    Value of the hidden parameter, or NULL if none exists.
 */
LPVOID ProfileArgIterator::GetHiddenArgValue(void)
{
    LIMITED_METHOD_CONTRACT;

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(m_handle);

    return pData->hiddenArg;
}

/*
 * ProfileArgIterator::GetThis
 *
 * Called after initialization, any number of times, to retrieve any
 * 'this' pointer.
 *
 * Parameters:
 *    None.
 *
 * Returns:
 *    Address of the 'this', or NULL if none exists.
 */
LPVOID ProfileArgIterator::GetThis(void)
{
    CONTRACTL
    {
        NOTHROW;
        GC_NOTRIGGER;
    }
    CONTRACTL_END;

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = (PROFILE_PLATFORM_SPECIFIC_DATA*)m_handle;
    MethodDesc* pMD = FunctionIdToMethodDesc(pData->functionId);

    // We guarantee to return the correct "this" pointer in the enter probe.
    // For the leave and tailcall probes, we only return a valid "this" pointer if it is the generics token.
    if (pData->hiddenArg != nullptr)
    {
        if (pMD->AcquiresInstMethodTableFromThis())
        {
            return pData->hiddenArg;
        }
    }

    if ((pData->flags & PROFILE_ENTER) != 0)
    {
        if (m_argIterator.HasThis())
        {
            return (LPVOID)pData->argumentRegisters.R3;
        }
    }

    return nullptr;
}

/*
 * ProfileArgIterator::GetReturnBufferAddr
 *
 * Called after initialization, any number of times, to retrieve the
 * address of the return buffer.  NULL indicates no return value.
 *
 * Parameters:
 *    None.
 *
 * Returns:
 *    Address of the return buffer, or NULL if none exists.
 */
LPVOID ProfileArgIterator::GetReturnBufferAddr(void)
{
    CONTRACTL
    {
        NOTHROW;
        GC_NOTRIGGER;
    }
    CONTRACTL_END;

    PROFILE_PLATFORM_SPECIFIC_DATA* pData = reinterpret_cast<PROFILE_PLATFORM_SPECIFIC_DATA*>(m_handle);

    if ((pData->flags & PROFILE_TAILCALL) != 0)
    {
        _ASSERTE(!"GetReturnBufferAddr() - return buffer address is not available in tailcall probe");
        return nullptr;
    }

    if (m_argIterator.HasRetBuffArg())
    {
        if ((pData->flags & PROFILE_ENTER) != 0)
        {
            // The return buffer pointer follows the optional "this" pointer.
            return (LPVOID)((INT_PTR*)&pData->argumentRegisters)[m_argIterator.HasThis() ? 1 : 0];
        }
        else
        {
            // The JIT returns the return buffer address in r3 when the profiler leave hook is needed.
            _ASSERTE((pData->flags & PROFILE_LEAVE) != 0);
            return (LPVOID)pData->argumentRegisters.R3;
        }
    }

    UINT fpReturnSize = m_argIterator.GetFPReturnSize();

    if (fpReturnSize != 0)
    {
        if (fpReturnSize == sizeof(float))
        {
            // The float is returned in f1 in the double precision format.
            *(UINT32*)pData->buffer = SingleFromFPRegister(pData->floatArgumentRegisters.d[0]);
            return pData->buffer;
        }

        return &pData->floatArgumentRegisters.d[0];
    }

    if (!m_argIterator.GetSig()->IsReturnTypeVoid())
    {
        return &pData->argumentRegisters.R3;
    }

    return nullptr;
}

#undef PROFILE_ENTER
#undef PROFILE_LEAVE
#undef PROFILE_TAILCALL

#endif // PROFILING_SUPPORTED
