// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

/*XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
XX                                                                           XX
XX                    Register Requirements for POWERPC64                    XX
XX                                                                           XX
XX  This encapsulates all the logic for setting register requirements for    XX
XX  the POWERPC64 architecture.                                              XX
XX                                                                           XX
XX                                                                           XX
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
*/

#include "jitpch.h"
#ifdef _MSC_VER
#pragma hdrstop
#endif

#ifdef TARGET_POWERPC64

#include "jit.h"
#include "sideeffects.h"
#include "lower.h"

//------------------------------------------------------------------------
// getNextConsecutiveRefPosition: Get the next subsequent RefPosition.
//
// Arguments:
//    refPosition   - The RefPosition for which we need to find the next RefPosition.
//
// Return Value:
//    The next RefPosition or nullptr if there is not one.
//
RefPosition* LinearScan::getNextConsecutiveRefPosition(RefPosition* refPosition)
{
	    _ASSERTE(!"NYI");
}

//------------------------------------------------------------------------
// assignConsecutiveRegisters: For subsequent RefPositions, set the register
//   requirement to be the consecutive register(s) of the register that is assigned to
//   the firstRefPosition.
//   If one of the subsequent RefPosition is RefTypeUpperVectorRestore, sets the
//   registerAssignment to not include any of the consecutive registers that are being
//   assigned to the RefTypeUse RefPositions.
//
// Arguments:
//    firstRefPosition  - First RefPosition of the series of consecutive registers.
//    firstRegAssigned  - Register assigned to the first RefPosition.
//
//  Note:
//      This method will set the registerAssignment of subsequent RefPositions with consecutive registers.
//      Some of the registers could be busy, and they will be spilled. We would end up with busy registers if
//      we did not find free consecutive registers.
//
void LinearScan::assignConsecutiveRegisters(RefPosition* firstRefPosition, regNumber firstRegAssigned)
{
	    _ASSERTE(!"NYI");
}

//------------------------------------------------------------------------
// canAssignNextConsecutiveRegisters: Starting with `firstRegAssigned`, check if next
//   consecutive registers are free or are already assigned to the subsequent RefPositions.
//
// Arguments:
//    firstRefPosition  - First RefPosition of the series of consecutive registers.
//    firstRegAssigned  - Register assigned to the first RefPosition.
//
//  Returns:
//      True if all the consecutive registers starting from `firstRegAssigned` are assignable.
//      Even if one of them is busy, returns false.
//
bool LinearScan::canAssignNextConsecutiveRegisters(RefPosition* firstRefPosition, regNumber firstRegAssigned)
{
	    _ASSERTE(!"NYI");
}

//------------------------------------------------------------------------
// filterConsecutiveCandidates: Given `candidates`, check if `registersNeeded` consecutive
//   registers are available in it, and if yes, returns first bit set of every possible series.
//
// Arguments:
//    candidates                - Set of available candidates.
//    registersNeeded           - Number of consecutive registers needed.
//    allConsecutiveCandidates  - Mask returned containing all bits set for possible consecutive register candidates.
//
//  Returns:
//      From `candidates`, the mask of series of consecutive registers of `registersNeeded` size with just the first-bit
//      set.
//
SingleTypeRegSet LinearScan::filterConsecutiveCandidates(SingleTypeRegSet  floatCandidates,
		                                                         unsigned int      registersNeeded,
									                                                          SingleTypeRegSet* allConsecutiveCandidates)
{
	    _ASSERTE(!"NYI");
}
//------------------------------------------------------------------------
// BuildDefForHfaLclFld: Build a def for GT_LCL_FLD accessing an HFA struct parameter,
//   using ABI passing information to determine the correct register allocation.
//
// Arguments:
//    lclFld - The GT_LCL_FLD node
//
// Returns:
//    true if this was an HFA field and a def was built, false otherwise
//
bool LinearScan::BuildDefForHfaLclFld(GenTreeLclFld* lclFld)
{
    unsigned varNum = lclFld->GetLclNum();
    LclVarDsc* varDsc = m_compiler->lvaGetDesc(varNum);
    
    // Check if this is an HFA struct parameter with ABI info
    if (!varDsc->lvIsParam || !varTypeIsStruct(varDsc))
    {
        return false;
    }
    
    // Get class handle to check if it's an HFA
    CORINFO_CLASS_HANDLE classHnd = varDsc->lvClassHnd;
    if (classHnd == NO_CLASS_HANDLE)
    {
        ClassLayout* layout = varDsc->GetLayout();
        if (layout != nullptr)
        {
            classHnd = layout->GetClassHandle();
        }
    }
    
    var_types hfaType = TYP_UNDEF;
    unsigned numFields = 0;
    if (classHnd == NO_CLASS_HANDLE ||
        !IsPpc64leHfaLikeStruct(m_compiler, classHnd, &hfaType, &numFields))
    {
        return false;
    }

    // Only handle this node as an HFA field access when its declared type matches the
    // HFA element type.  A GT_LCL_FLD<TYP_LONG> on an HFA local is a type-mismatched
    // reinterpret (e.g. *(StructWithFourLongs*)&hfaLocal).  Its interval must be
    // allocated to an integer register, not a float register.  Returning false here
    // lets the caller fall through to the normal BuildDef(tree) path.
    if (lclFld->TypeGet() != hfaType)
    {
        return false;
    }

    JITDUMP("[PPC64LE HFA DEBUG] BuildDefForHfaLclFld - V%02u is HFA struct (type=%s, fields=%u)\n",
           varNum, varTypeName(hfaType), numFields);
    
    // This is an HFA struct - check ABI passing information
    const ABIPassingInformation& abiInfo = m_compiler->lvaGetParameterABIInfo(varNum);
    unsigned fieldOffset = lclFld->GetLclOffs();
    unsigned fieldSize = (hfaType == TYP_FLOAT) ? 4 : 8;
    
    // Find which segment this field offset belongs to
    for (unsigned i = 0; i < abiInfo.NumSegments; i++)
    {
        const ABIPassingSegment& segment = abiInfo.Segment(i);
        if (segment.Offset == fieldOffset && segment.Size == fieldSize)
        {
            if (segment.IsPassedInRegister())
            {
                // Field is passed in a register - use fixed register allocation
                regNumber reg = segment.GetRegister();
                SingleTypeRegSet regMask = (SingleTypeRegSet)segment.GetRegisterMask();
                BuildDef(lclFld, regMask);
                JITDUMP("[PPC64LE LSRA] LCL_FLD V%02u+%u: HFA field in fixed register %s\n",
                       varNum, fieldOffset, getRegName(reg));
            }
            else
            {
                // Field is on stack - use normal allocation
                BuildDef(lclFld);
                JITDUMP("[PPC64LE LSRA] LCL_FLD V%02u+%u: HFA field on stack at offset %u\n",
                       varNum, fieldOffset, segment.GetStackOffset());
            }
            return true;
        }
    }
    
    return false;
}


//------------------------------------------------------------------------
// filterConsecutiveCandidatesForSpill: Amoung the selected consecutiveCandidates,
//   check if there are any ranges that would require fewer registers to spill
//   and returns such mask. The return result would always be a subset of
//   consecutiveCandidates.
//
// Arguments:
//    consecutiveCandidates   - Consecutive candidates to filter  on.
//    registersNeeded         - Number of registers needed.
//
//  Returns:
//      Filtered candidates that needs fewer spilling.
//
SingleTypeRegSet LinearScan::filterConsecutiveCandidatesForSpill(SingleTypeRegSet consecutiveCandidates,
		                                                                 unsigned int     registersNeeded)
{
	    _ASSERTE(!"NYI");
}

//------------------------------------------------------------------------
// getConsecutiveCandidates: Returns the mask of all the consecutive candidates
//   for given RefPosition. For first RefPosition of a series of RefPositions that needs
//   consecutive registers, then returns only the mask such that it satisfies the need
//   of having free consecutive registers. If free consecutive registers are not available
//   it finds such a series that needs fewer registers spilling.
//
// Arguments:
//    allCandidates   - Register assigned to the first RefPosition.
//    refPosition     - Number of registers to check.
//    busyCandidates  - Register mask of free/busy registers.
//
//  Returns:
//      Register mask of free consecutive registers. If there are not enough free registers,
//      or the free registers are not consecutive, then return RBM_NONE. In that case,
//      `busyCandidates` will contain the register mask that can be assigned and will include
//      both free and busy registers.
//
//  Notes:
//      The consecutive registers mask includes just the bits of first registers or
//      (n - k) registers. For example, if we need 3 consecutive registers and
//      allCandidates = 0x1C080D0F00000000, the consecutive register mask returned
//      will be 0x400000300000000.
//
SingleTypeRegSet LinearScan::getConsecutiveCandidates(SingleTypeRegSet  allCandidates,
		                                                      RefPosition*      refPosition,
								                                                            SingleTypeRegSet* busyCandidates)
{
	    _ASSERTE(!"NYI");
}
//------------------------------------------------------------------------
// BuildPutArgSplit: Set the NodeInfo for a GT_PUTARG_SPLIT node
//
// Arguments:
//    argNode - a GT_PUTARG_SPLIT node
//
// Return Value:
//    The number of sources consumed by this node.
//
// Notes:
//    Set the child node(s) to be contained
//
int LinearScan::BuildPutArgSplit(GenTreePutArgSplit* argNode)
{
    int srcCount = 0;
    assert(argNode->gtOper == GT_PUTARG_SPLIT);

    GenTree* src = argNode->gtGetOp1();

    // Registers for split argument corresponds to source
    int dstCount = argNode->gtNumRegs;

    regNumber        argReg  = argNode->GetRegNum();
    SingleTypeRegSet argMask = RBM_NONE;
    for (unsigned i = 0; i < argNode->gtNumRegs; i++)
    {
        regNumber thisArgReg = argNode->GetRegNumByIdx(i);
        argMask |= genSingleTypeRegMask(thisArgReg);
    }

    if (src->OperGet() == GT_FIELD_LIST)
    {
        // Generated code:
        // 1. Consume all of the items in the GT_FIELD_LIST (source)
        // 2. Store to target slot and move to target registers (destination) from source
        //
        unsigned sourceRegCount  = 0;
        unsigned totalFieldCount = 0;

        // To avoid redundant moves, have the argument operand computed in the
        // register in which the argument is passed to the call.

        // Count total fields first
        for (GenTreeFieldList::Use& use : src->AsFieldList()->Uses())
        {
            totalFieldCount++;
        }

        // If we have fields that go to stack (beyond gtNumRegs), we need a temp register
        // to load them from the source local variable
        if (totalFieldCount > argNode->gtNumRegs)
        {
            // Determine if this is an HFA struct by checking the first field type
            GenTreeFieldList::Use* firstUse = src->AsFieldList()->Uses().GetHead();
            if (firstUse != nullptr)
            {
                var_types firstFieldType = firstUse->GetNode()->TypeGet();
                if (varTypeIsFloating(firstFieldType))
                {
                    // Need a float temp register for HFA stack fields
                    buildInternalFloatRegisterDefForNode(argNode);
                }
            }
        }

        for (GenTreeFieldList::Use& use : src->AsFieldList()->Uses())
        {
            GenTree* node = use.GetNode();
            assert(!node->isContained());

            // Consume all the registers, setting the appropriate register mask for the ones that
            // go into registers.
            SingleTypeRegSet sourceMask = RBM_NONE;
            if (sourceRegCount < argNode->gtNumRegs)
            {
                sourceMask = genSingleTypeRegMask(argNode->GetRegNumByIdx(sourceRegCount));
            }
            else
            {
                // For fields that go to the stack, we need to ensure the value stays in a register
                // until PUTARG_SPLIT stores it. Use the internal register we allocated earlier.
                // The register allocator will ensure this register remains live.
                sourceMask = RBM_NONE; // Let LSRA choose, but mark as delayFree below
            }

            // Build the use and get the RefPosition
            RefPosition* useRefPosition = BuildUse(node, sourceMask);

            // Note: Stack-bound fields (sourceRegCount >= gtNumRegs) should NOT be marked delayFree.
            // Marking all stack fields delayFree forces LSRA to keep all field registers alive
            // simultaneously across the PUTARG_SPLIT node, which exhausts all available registers
            // and causes an assertion failure for large structs.

            sourceRegCount++;
        }
        srcCount += sourceRegCount;
        assert(src->isContained());
    }
    else
    {
        // On PPC64LE, HFA-like structs may have type TYP_LONG instead of TYP_STRUCT
        assert((src->TypeIs(TYP_STRUCT) || src->TypeIs(TYP_LONG)) && src->isContained());

        if (src->OperIs(GT_BLK))
        {
            // If the PUTARG_SPLIT clobbers only one register we may need an
            // extra internal register in case there is a conflict between the
            // source address register and target register.
            if (argNode->gtNumRegs == 1)
            {
                // We can use a ld/std sequence so we need an internal register
                buildInternalIntRegisterDefForNode(argNode, allRegs(TYP_INT) & ~argMask);
            }

            // We will generate code that loads from the BLK's address, which must be in a register.
            srcCount = BuildOperandUses(src->AsBlk()->Addr());
        }
        else
        {
            // We will generate all of the code for the GT_PUTARG_SPLIT and LCL_VAR/LCL_FLD as one contained operation.
            assert(src->OperIsLocalRead());
        }
    }
    buildInternalRegisterUses();
    BuildDefs(argNode, dstCount, argMask);

    // Note: For HFA structs, getDefType() in lsra.h returns the correct HFA element type,
    // so BuildDefs creates intervals with the correct register type automatically.

    return srcCount;
}

//------------------------------------------------------------------------
// BuildCast: Set the NodeInfo for a GT_CAST.
//
// Arguments:
//    cast - The GT_CAST node
//
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildCast(GenTreeCast* cast)
{
    GenTree* src = cast->CastOp();

    SingleTypeRegSet candidates = RBM_NONE;

    // For float <-> int casts, we may need specific register types.
    // Note: srcType is only valid when src is not contained; for contained
    // memory operands BuildOperandUses handles the source traversal and the
    // float-path can never apply (memory operands are integral).
    var_types srcType = genActualType(src->TypeGet());
    var_types dstType = cast->TypeGet();

    if (varTypeIsFloating(srcType) && !varTypeIsFloating(dstType))
    {
        // Float/Double to Int cast - source must be in float register.
        // PowerPC64 needs an internal FP register to hold the converted value
        // before transferring to integer register via stack.
        candidates = allRegs(TYP_FLOAT);
        buildInternalFloatRegisterDefForNode(cast);
    }
    else if (!varTypeIsFloating(srcType) && varTypeIsFloating(dstType))
    {
        // Int to Float/Double cast - source must be in int register.
        // PowerPC64 needs an internal FP register to hold the integer value
        // after loading from stack before conversion.
        candidates = allRegs(TYP_INT);
        buildInternalFloatRegisterDefForNode(cast);
    }
#ifdef TARGET_64BIT
    else if (cast->gtOverflow())
    {
        // genIntCastOverflowCheck calls internalRegisters.GetSingle() for
        // CHECK_UINT_RANGE, CHECK_POSITIVE_INT_RANGE and CHECK_INT_RANGE —
        // all of which arise from 64-bit narrowing casts with overflow.
        // Allocate the required internal integer scratch register here so
        // that register allocation and code generation stay consistent.
        const var_types castType = cast->gtCastType;
        const unsigned  srcSize  = genTypeSize(srcType);
        const unsigned  dstSize  = genTypeSize(genActualType(castType));

        if ((srcSize == 8) && (dstSize == 4))
        {
            buildInternalIntRegisterDefForNode(cast);
        }
    }
#endif // TARGET_64BIT

    // BuildOperandUses handles both contained and non-contained sources.
    // A def must always be built for the cast node itself, even when its
    // source is a contained memory operand, so that the parent node can
    // find the cast's RefPosition via defList.removeListNode().
    int srcCount = BuildOperandUses(src, candidates);
    buildInternalRegisterUses();
    BuildDef(cast);

    return srcCount;
}

//------------------------------------------------------------------------
// BuildPutArgStk: Set the NodeInfo for a GT_PUTARG_STK node
//
// Arguments:
//    argNode - a GT_PUTARG_STK node
//
// Return Value:
//    The number of sources consumed by this node.
//
// Notes:
//    Set the child node(s) to be contained when we have a multireg arg
//
int LinearScan::BuildPutArgStk(GenTreePutArgStk* argNode)
{
    assert(argNode->gtOper == GT_PUTARG_STK);

    GenTree* src      = argNode->Data();
    int      srcCount = 0;

    // Do we have a TYP_STRUCT argument, if so it must be a multireg pass-by-value struct
    if (src->TypeIs(TYP_STRUCT))
    {
        // We will use store instructions that each write a register sized value

        if (src->OperIs(GT_FIELD_LIST))
        {
            assert(src->isContained());
            // We consume all of the items in the GT_FIELD_LIST
            for (GenTreeFieldList::Use& use : src->AsFieldList()->Uses())
            {
                BuildUse(use.GetNode());
                srcCount++;

#if defined(FEATURE_SIMD)
                if (use.GetType() == TYP_SIMD12)
                {
                    // Vector3 is read/written as two reads/writes: 8 byte and 4 byte.
                    // To assemble the vector properly we would need an additional int register.
                    buildInternalIntRegisterDefForNode(use.GetNode());
                }
#endif // FEATURE_SIMD
            }
        }
        else
        {
            // Check if this is an HFA struct - if so, we need float registers
            bool isHfa = false;
            ClassLayout* layout = nullptr;
            
            if (src->OperIs(GT_LCL_VAR, GT_LCL_FLD))
            {
                LclVarDsc* varDsc = m_compiler->lvaGetDesc(src->AsLclVarCommon()->GetLclNum());
                layout = varDsc->GetLayout();
            }
            else if (src->OperIs(GT_BLK))
            {
                layout = src->AsBlk()->GetLayout();
            }
            
            if (layout != nullptr)
            {
                CORINFO_CLASS_HANDLE structHnd = layout->GetClassHandle();
                if (structHnd != NO_CLASS_HANDLE)
                {
                    var_types hfaType = TYP_UNDEF;
                    unsigned hfaSlots = 0;
                    isHfa = IsPpc64leHfaLikeStruct(m_compiler, structHnd, &hfaType, &hfaSlots);
                }
            }
            
            // We can use a ld/std sequence so we need two internal registers for PPC64LE
            // For HFA structs, use float registers; otherwise use integer registers
            if (isHfa)
            {
                buildInternalFloatRegisterDefForNode(argNode);
                buildInternalFloatRegisterDefForNode(argNode);
            }
            else
            {
                buildInternalIntRegisterDefForNode(argNode);
                buildInternalIntRegisterDefForNode(argNode);
            }

            assert(src->isContained());

            if (src->OperIs(GT_BLK))
            {
                // Build uses for the address to load from.
                //
                srcCount = BuildOperandUses(src->AsBlk()->Addr());
            }
            else
            {
                // No source registers.
                assert(src->OperIs(GT_LCL_VAR, GT_LCL_FLD));
            }
        }
    }
    else
    {
        assert(!src->isContained());
        srcCount = BuildOperandUses(src);
    }
    buildInternalRegisterUses();
    return srcCount;
}

//------------------------------------------------------------------------
/// BuildIndir: Specify register requirements for address expression
//                       of an indirection operation.
//      
// Arguments:
//    indirTree - GT_IND, GT_STOREIND or block GenTree node
//  
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildIndir(GenTreeIndir* indirTree)
{

    // Accept GT_IND, GT_STOREIND, and other indirect operations
    // The function handles them all the same way	
    // struct typed indirs are expected only on rhs of a block copy,
    // but in this case they must be contained.
    assert(indirTree->TypeGet() != TYP_STRUCT);

    GenTree* addr  = indirTree->Addr();
    GenTree* index = nullptr;
    int      cns   = 0;

    int srcCount = BuildIndirUses(indirTree);
    buildInternalRegisterUses();

    if (!indirTree->OperIs(GT_STOREIND, GT_NULLCHECK))
    {
        BuildDef(indirTree);
    }
    return srcCount;
}

//------------------------------------------------------------------------
// BuildSelect: Build RefPositions for a GT_SELECT node.
//
// Arguments:
//    select - The GT_SELECT node
//      
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildSelect(GenTreeOp* select)
{   
	    _ASSERTE(!"NYI");
}

//------------------------------------------------------------------------
// BuildBlockStore: Build the RefPositions for a block store node.
//
// Arguments:
//    blkNode - The block store node of interest
//
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildBlockStore(GenTreeBlk* blkNode)
{
    GenTree* dstAddr = blkNode->Addr();
    GenTree* src     = blkNode->Data();
    unsigned size    = blkNode->Size();

    GenTree* srcAddrOrFill = nullptr;

    SingleTypeRegSet dstAddrRegMask = RBM_NONE;
    SingleTypeRegSet srcRegMask     = RBM_NONE;
    SingleTypeRegSet sizeRegMask    = RBM_NONE;

    if (blkNode->OperIsInitBlkOp())
    {
        if (src->OperIs(GT_INIT_VAL))
        {
            assert(src->isContained());
            src = src->AsUnOp()->gtGetOp1();
        }

        srcAddrOrFill = src;

        switch (blkNode->gtBlkOpKind)
        {
            case GenTreeBlk::BlkOpKindUnroll:
                // For unrolled init, we may need an internal register
                if (dstAddr->isContained())
                {
                    buildInternalIntRegisterDefForNode(blkNode);
                }
                break;

            case GenTreeBlk::BlkOpKindLoop:
                // Needed for offsetReg
                buildInternalIntRegisterDefForNode(blkNode, availableIntRegs);
                break;

            default:
                unreached();
        }
    }
    else
    {
        if (src->OperIs(GT_IND))
        {
            assert(src->isContained());
            srcAddrOrFill = src->AsIndir()->Addr();
        }

        switch (blkNode->gtBlkOpKind)
        {
            case GenTreeBlk::BlkOpKindCpObjUnroll:
            {
                // We don't need to materialize the struct size but we still need
                // a temporary register to perform the sequence of loads and stores.
                // We can't use the special Write Barrier registers, so exclude them from the mask
                SingleTypeRegSet internalIntCandidates =
                    allRegs(TYP_INT) &
                    ~(RBM_WRITE_BARRIER_DST_BYREF | RBM_WRITE_BARRIER_SRC_BYREF).GetRegSetForType(IntRegisterType);
                buildInternalIntRegisterDefForNode(blkNode, internalIntCandidates);

                if (size >= 2 * REGSIZE_BYTES)
                {
                    // We will use multiple load/store to reduce code size
                    // so we need to reserve an extra internal register
                    buildInternalIntRegisterDefForNode(blkNode, internalIntCandidates);
                }

                // If we have a dest address we want it in RBM_WRITE_BARRIER_DST_BYREF.
                dstAddrRegMask = RBM_WRITE_BARRIER_DST_BYREF.GetIntRegSet();

                // If we have a source address we want it in REG_WRITE_BARRIER_SRC_BYREF.
                if (srcAddrOrFill != nullptr)
                {
                    assert(!srcAddrOrFill->isContained());
                    srcRegMask = RBM_WRITE_BARRIER_SRC_BYREF.GetIntRegSet();
                }
            }
            break;

            case GenTreeBlk::BlkOpKindUnroll:
            {
                // Need at least one internal register for loads/stores
                buildInternalIntRegisterDefForNode(blkNode);

                // For larger copies, we may need additional registers
                if (size >= 2 * REGSIZE_BYTES)
                {
                    buildInternalIntRegisterDefForNode(blkNode);
                }
            }
            break;

            default:
                unreached();
        }
    }

    if (sizeRegMask != RBM_NONE)
    {
        // Reserve a temp register for the block size argument.
        buildInternalIntRegisterDefForNode(blkNode, sizeRegMask);
    }

    int useCount = 0;

    if (!dstAddr->isContained())
    {
        useCount++;
        BuildUse(dstAddr, dstAddrRegMask);
    }
    else if (dstAddr->OperIsAddrMode())
    {
        useCount += BuildAddrUses(dstAddr->AsAddrMode()->Base());
    }

    if (srcAddrOrFill != nullptr)
    {
        if (!srcAddrOrFill->isContained())
        {
            useCount++;
            BuildUse(srcAddrOrFill, srcRegMask);
        }
        else if (srcAddrOrFill->OperIsAddrMode())
        {
            useCount += BuildAddrUses(srcAddrOrFill->AsAddrMode()->Base());
        }
    }

    buildInternalRegisterUses();
    regMaskTP killMask = getKillSetForBlockStore(blkNode);
    BuildKills(blkNode, killMask);
    return useCount;
}

//------------------------------------------------------------------------
// BuildCall: Set the NodeInfo for a call.
//
// Arguments:
//    call - The call node of interest
//
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildCall(GenTreeCall* call)
{
    bool                  hasMultiRegRetVal   = false;
    const ReturnTypeDesc* retTypeDesc         = nullptr;
    SingleTypeRegSet      singleDstCandidates = RBM_NONE;

    int srcCount = 0;
    int dstCount = 0;
    if (call->TypeGet() != TYP_VOID)
    {
        hasMultiRegRetVal = call->HasMultiRegRetVal();
        if (hasMultiRegRetVal)
        {
            // dst count = number of registers in which the value is returned by call
            retTypeDesc = call->GetReturnTypeDesc();
            dstCount    = retTypeDesc->GetReturnRegCount();
        }
        else
        {
            dstCount = 1;
        }
    }

    GenTree*         ctrlExpr           = call->gtControlExpr;
    SingleTypeRegSet ctrlExprCandidates = RBM_NONE;
    if (call->gtCallType == CT_INDIRECT)
    {
        // either gtControlExpr != null or gtCallAddr != null.
        // Both cannot be non-null at the same time.
        assert(ctrlExpr == nullptr);
        assert(call->gtCallAddr != nullptr);
        ctrlExpr = call->gtCallAddr;
    }

    // set reg requirements on call target represented as control sequence.
    if (ctrlExpr != nullptr)
    {
        // we should never see a gtControlExpr whose type is void.
        assert(ctrlExpr->TypeGet() != TYP_VOID);

        // In case of fast tail implemented as jmp, make sure that gtControlExpr is
        // computed into a register.
        if (call->IsFastTailCall())
        {
            // Fast tail call - make sure that call target is always computed in volatile registers
            // that will not be overridden by epilog sequence.
            ctrlExprCandidates = RBM_INT_CALLEE_TRASH.GetIntRegSet();
            assert(ctrlExprCandidates != RBM_NONE);
        }
    }

    RegisterType registerType = call->TypeGet();

    // Set destination candidates for return value of the call.
    if (!hasMultiRegRetVal)
    {
        if (varTypeUsesFloatArgReg(registerType))
        {
            singleDstCandidates = RBM_FLOATRET.GetFloatRegSet();
        }
        else if (registerType == TYP_LONG)
        {
            singleDstCandidates = RBM_LNGRET.GetIntRegSet();
        }
        else
        {
            singleDstCandidates = RBM_INTRET.GetIntRegSet();
        }
    }

    srcCount += BuildCallArgUses(call);

    if (ctrlExpr != nullptr)
    {
        BuildUse(ctrlExpr, ctrlExprCandidates);
        srcCount++;
    }

    buildInternalRegisterUses();

    // Now generate defs and kills.
    regMaskTP killMask = getKillSetForCall(call);
    if (dstCount > 0)
    {
        if (hasMultiRegRetVal)
        {
            assert(retTypeDesc != nullptr);
            regMaskTP multiDstCandidates = retTypeDesc->GetABIReturnRegs(call->GetUnmanagedCallConv());
            assert(genCountBits(multiDstCandidates) > 0);
            BuildCallDefsWithKills(call, dstCount, multiDstCandidates, killMask);
        }
        else
        {
            assert(dstCount == 1);
            BuildDefWithKills(call, dstCount, singleDstCandidates, killMask);
        }
    }
    else
    {
        BuildKills(call, killMask);
    }

    // No args are placed in registers anymore.
    placedArgRegs      = RBM_NONE;
    numPlacedArgLocals = 0;
    return srcCount;
}

//------------------------------------------------------------------------
// BuildNode: Build the RefPositions for a node
//
// Arguments:
//    treeNode - the node of interest
//
// Return Value:
//    The number of sources consumed by this node.
//
// Notes:
// Preconditions:
//    LSRA Has been initialized.
//
// Postconditions:
//    RefPositions have been built for all the register defs and uses required
//    for this node.
//
int LinearScan::BuildNode(GenTree* tree)
{
    assert(!tree->isContained());
    int       srcCount;
    int       dstCount;
    regMaskTP killMask      = RBM_NONE;
    bool      isLocalDefUse = false;

    // Reset the build-related members of LinearScan.
    clearBuildState();

    // Set the default dstCount. This may be modified below.
    if (tree->IsValue())
    {
        dstCount = 1;
        if (tree->IsUnusedValue())
        {
            isLocalDefUse = true;
        }
    }
    else
    {
        dstCount = 0;
    }

    switch (tree->OperGet())
    {
        case GT_CNS_DBL:
        {
            // For PPC64LE, we need an internal integer register to transfer
            // the floating-point constant from GPR to FPR via stack
            buildInternalIntRegisterDefForNode(tree);
            buildInternalRegisterUses();
        }
            FALLTHROUGH;

        case GT_CNS_INT:
        {
            srcCount = 0;
            assert(dstCount == 1);
            RefPosition* def               = BuildDef(tree);
            def->getInterval()->isConstant = true;
        }
        break;

	case GT_NULLCHECK:
        case GT_IND:
            assert(dstCount == (tree->OperIs(GT_NULLCHECK) ? 0 : 1));
            srcCount = BuildIndir(tree->AsIndir());

            break;

 case GT_STOREIND:
 {
            assert(dstCount == 0);

            if (m_compiler->codeGen->gcInfo.gcIsWriteBarrierStoreIndNode(tree->AsStoreInd()))
            {
                srcCount = BuildGCWriteBarrier(tree);
                break;
            }

            srcCount = BuildIndir(tree->AsIndir());
            if (!tree->gtGetOp2()->isContained())
            {
                BuildUse(tree->gtGetOp2());
                srcCount++;
            }
 }
        break;

 case GT_LEA:
 {
            GenTreeAddrMode* lea = tree->AsAddrMode();

            GenTree* base  = lea->Base();
            GenTree* index = lea->Index();
            int      cns   = lea->Offset();

            // This LEA is instantiating an address, so we set up the srcCount here.
            srcCount = 0;
            if (base != nullptr)
            {
                srcCount++;
                BuildUse(base);
            }
            if (index != nullptr)
            {
                srcCount++;
                BuildUse(index);
            }
            assert(dstCount == 1);

            // On PPC64LE we may need a single internal register
            // PowerPC doesn't have a direct LEA instruction like x86/x64
            // We need to compute: base + (index * scale) + offset
            // If we have both index and offset, or if offset is large, we need an internal register
            if ((index != nullptr) && (cns != 0))
            {
                // PPC64 needs to compute index contribution separately then add offset
                buildInternalIntRegisterDefForNode(tree);
            }
            else if ((cns != 0) && ((cns < -32768) || (cns > 32767)))
            {
                // This offset can't be contained in the addi instruction (16-bit signed immediate)
                // so we need an internal register
                buildInternalIntRegisterDefForNode(tree);
            }
            buildInternalRegisterUses();
            BuildDef(tree);
 }
        break;

	case GT_EQ:
        case GT_NE:
        case GT_LT:
        case GT_LE:
        case GT_GE:
        case GT_GT:
        case GT_TEST_EQ:
        case GT_TEST_NE:
        case GT_CMP:
        case GT_TEST:
        //case GT_CCMP:
        case GT_JCMP:
        case GT_JTEST:
            srcCount = BuildCmp(tree);
            break;

	case GT_LCL_ADDR:
        case GT_PHYSREG:
        case GT_IL_OFFSET:
        case GT_LABEL:
        case GT_PINVOKE_PROLOG:
        case GT_JCC:
        case GT_SETCC:
        case GT_MEMORYBARRIER:
            srcCount = BuildSimple(tree);
            break;

	case GT_CALL:
            srcCount = BuildCall(tree->AsCall());
            if (tree->AsCall()->HasMultiRegRetVal())
            {
                dstCount = tree->AsCall()->GetReturnTypeDesc()->GetReturnRegCount();
            }
            break;

	case GT_NO_OP:
	       case GT_START_NONGC:
	           srcCount = 0;
	           assert(dstCount == 0);
	           break;

	       case GT_PROF_HOOK:
	           srcCount = 0;
	           assert(dstCount == 0);
	           killMask = getKillSetForProfilerHook();
	           BuildKills(tree, killMask);
	           break;

	case GT_RETURN:
            srcCount = BuildReturn(tree);
            killMask = getKillSetForReturn();
            BuildKills(tree, killMask);
            break;

	case GT_PUTARG_REG:
	           srcCount = BuildPutArgReg(tree->AsUnOp());
	           break;

	case GT_PUTARG_STK:
	           srcCount = BuildPutArgStk(tree->AsPutArgStk());
	           break;

	case GT_PUTARG_SPLIT:
	           srcCount = BuildPutArgSplit(tree->AsPutArgSplit());
	           dstCount = tree->AsPutArgSplit()->gtNumRegs;
	           break;

	case GT_NOP:
            srcCount = 0;
            assert(tree->TypeIs(TYP_VOID));
            assert(dstCount == 0);
            break;

	case GT_LCL_VAR:
	    // We make a final determination about whether a GT_LCL_VAR is a candidate or contained
	    // after liveness. In either case we don't build any uses or defs. Otherwise, this is a
	    // load of a stack-based local into a register and we'll fall through to the general
	    // local case below.
	    if (checkContainedOrCandidateLclVar(tree->AsLclVar()))
	    {
	        return 0;
	    }
	    FALLTHROUGH;

	case GT_LCL_FLD:
	{
	    srcCount = 0;
	    // PPC64LE: For HFA struct parameters, use ABI passing info for register allocation
	    bool handledAsHfa = false;
	    if (tree->OperIs(GT_LCL_FLD))
	    {
	        handledAsHfa = BuildDefForHfaLclFld(tree->AsLclFld());
	    }

	    if (!handledAsHfa)
	    {
	        BuildDef(tree);
	    }
	}
	break;

	case GT_STORE_LCL_VAR:
	    if (tree->IsMultiRegLclVar() && isCandidateMultiRegLclVar(tree->AsLclVar()))
	    {
	        dstCount = m_compiler->lvaGetDesc(tree->AsLclVar())->lvFieldCnt;
	    }
	    FALLTHROUGH;

	case GT_STORE_LCL_FLD:
	    srcCount = BuildStoreLoc(tree->AsLclVarCommon());
	    break;

	case GT_FIELD_LIST:
	    // These should always be contained. We don't correctly allocate or
	    // generate code for a non-contained GT_FIELD_LIST.
	    noway_assert(!"Non-contained GT_FIELD_LIST");
	    srcCount = 0;
	    break;

	case GT_BOX:
	case GT_COMMA:
	case GT_QMARK:
	case GT_COLON:
	    srcCount = 0;
	    assert(dstCount == 0);
	    unreached();
	    break;

	case GT_ARR_ELEM:
	    // These must have been lowered
	    noway_assert(!"We should never see a GT_ARR_ELEM in lowering");
	    srcCount = 0;
	    assert(dstCount == 0);
	    break;

	case GT_BLK:
	    // These should all be eliminated prior to Lowering.
	    assert(!"Non-store block node in Lowering");
	    srcCount = 0;
	    break;

	case GT_INIT_VAL:
	    // Always a passthrough of its child's value.
	    assert(!"INIT_VAL should always be contained");
	    srcCount = 0;
	    break;

	case GT_INTRINSIC:
	{
	    // PowerPC64 math intrinsics all use one float source and produce one float result.
	    // Max/Min have no scalar base-ISA instruction and fall back to managed calls, so
	    // they never reach codegen as GT_INTRINSIC nodes.
	    switch (tree->AsIntrinsic()->gtIntrinsicName)
	    {
	        case NI_System_Math_Abs:
	        case NI_System_Math_Ceiling:
	        case NI_System_Math_Floor:
	        case NI_System_Math_Truncate:
	        case NI_System_Math_Round:
	        case NI_System_Math_Sqrt:
	        {
	            assert(varTypeIsFloating(tree->gtGetOp1()));
	            BuildUse(tree->gtGetOp1());
	            srcCount = 1;
	            assert(dstCount == 1);
	            BuildDef(tree);
	            break;
	        }

	        default:
	            unreached();
	    }
	}
	break;

	case GT_SELECTCC:
	    assert(dstCount == 1);
	    srcCount = BuildSelect(tree->AsOp());
	    break;

	case GT_CMPXCHG:
	{
	    // PowerPC64 lwarx/stwcx. or ldarx/stdcx. loop: addr + data + comparand -> result
	    // All operands must remain live across the store-conditional retry loop.
	    srcCount = tree->AsCmpXchg()->Comparand()->isContained() ? 2 : 3;
	    assert(dstCount == 1);
	    buildInternalIntRegisterDefForNode(tree); // scratch for store-conditional result
	    RefPosition* locationUse = BuildUse(tree->AsCmpXchg()->Addr());
	    setDelayFree(locationUse);
	    RefPosition* valueUse = BuildUse(tree->AsCmpXchg()->Data());
	    setDelayFree(valueUse);
	    if (!tree->AsCmpXchg()->Comparand()->isContained())
	    {
	        RefPosition* comparandUse = BuildUse(tree->AsCmpXchg()->Comparand());
	        setDelayFree(comparandUse);
	    }
	    setInternalRegsDelayFree = true;
	    buildInternalRegisterUses();
	    BuildDef(tree);
	}
	break;

	case GT_LOCKADD:
	case GT_XORR:
	case GT_XAND:
	case GT_XADD:
	case GT_XCHG:
	{
	    // PowerPC64 atomic ops use lwarx/stwcx. or ldarx/stdcx. sequences.
	    // Addr and data must stay live across the retry loop.
	    assert(dstCount == (tree->TypeIs(TYP_VOID) ? 0 : 1));
	    srcCount = tree->gtGetOp2()->isContained() ? 1 : 2;
	    buildInternalIntRegisterDefForNode(tree); // scratch for store-conditional result
	    if (tree->OperGet() != GT_XCHG)
	    {
	        buildInternalIntRegisterDefForNode(tree);
	    }
	    RefPosition* op1Use = BuildUse(tree->gtGetOp1());
	    RefPosition* op2Use = nullptr;
	    if (!tree->gtGetOp2()->isContained())
	    {
	        op2Use = BuildUse(tree->gtGetOp2());
	    }
	    if (dstCount == 1)
	    {
	        setDelayFree(op1Use);
	        if (op2Use != nullptr)
	        {
	            setDelayFree(op2Use);
	        }
	        setInternalRegsDelayFree = true;
	    }
	    buildInternalRegisterUses();
	    if (dstCount == 1)
	    {
	        BuildDef(tree);
	    }
	}
	break;

	             case GT_ADD:
	             case GT_SUB:
	                 if (varTypeIsFloating(tree->TypeGet()))
	                 {
	                     // Overflow operations aren't supported on float/double types.
	                     assert(!tree->gtOverflow());

	                     // No implicit conversions at this stage as the expectation is that
	                     // everything is made explicit by adding casts.
	                     assert(tree->gtGetOp1()->TypeGet() == tree->gtGetOp2()->TypeGet());
	                 }
	                 else if (tree->gtOverflow())
	                 {
	                     // Need a register different from target reg to check for overflow.
	                    buildInternalIntRegisterDefForNode(tree);
	                    setInternalRegsDelayFree = true;
	                 }
	                 FALLTHROUGH;

	             case GT_AND:
	             case GT_AND_NOT:
	             case GT_OR:
	             case GT_XOR:
	             case GT_LSH:
	             case GT_RSH:
	             case GT_RSZ:
	             case GT_ROL:
	             case GT_ROR:
	                 srcCount = BuildBinaryUses(tree->AsOp());
	                 buildInternalRegisterUses();
	                 assert(dstCount == 1);
	                 BuildDef(tree);
	                 break;
              
	         case GT_NEG:
	         case GT_NOT:
	         case GT_BSWAP:
	             // Single-source, single-def: one register in, one register out.
	             // GT_BSWAP (32/64-bit) is handled by genCodeForBswap using brw/brd.
	             srcCount = BuildOperandUses(tree->gtGetOp1(), RBM_NONE);
	             assert(dstCount == 1);
	             BuildDef(tree);
	             break;

	         case GT_BSWAP16:
	             // GT_BSWAP16 emits slwi+srwi+andi+andi+or using one internal scratch
	             // register so the parallel shifts are safe even when targetReg aliases
	             // srcReg.
	             buildInternalIntRegisterDefForNode(tree);
	             srcCount = BuildOperandUses(tree->gtGetOp1(), RBM_NONE);
	             buildInternalRegisterUses();
	             assert(dstCount == 1);
	             BuildDef(tree);
	             break;
              case GT_MUL:
                  if (tree->gtOverflow())
                  {
                      // Need a register different from target reg to check for overflow.
                      buildInternalIntRegisterDefForNode(tree);
                      setInternalRegsDelayFree = true;
                  }
                  FALLTHROUGH;

              case GT_DIV:
              {
                    // GT_DIV may need a temporary register for the signed-overflow
                    // check (MinInt / -1) emitted by genCodeForDivMod.
                    ExceptionSetFlags exceptions = tree->OperExceptions(m_compiler);
                    if ((exceptions & ExceptionSetFlags::ArithmeticException) != ExceptionSetFlags::None)
                    {
                        buildInternalIntRegisterDefForNode(tree);
                    }
                    srcCount = BuildBinaryUses(tree->AsOp());
                    buildInternalRegisterUses();
                    assert(dstCount == 1);
                    BuildDef(tree);
              }
              break;

              case GT_UDIV:
                    // Unsigned division never needs an overflow check; no internal registers.
                    srcCount = BuildBinaryUses(tree->AsOp());
                    buildInternalRegisterUses();
                    assert(dstCount == 1);
                    BuildDef(tree);
                    break;

       case GT_MOD:
              case GT_UMOD:
       {
      // PowerPC64 doesn't have a direct MOD instruction.
      // We compute: remainder = dividend - (quotient * divisor)
      // which always needs a temp register to hold the quotient.
      buildInternalIntRegisterDefForNode(tree);

      // GT_MOD signed-overflow check (MinInt / -1) in genCodeForDivMod
      // also needs a temp register; it uses Extract() so it consumes a
      // separate slot, leaving the quotient temp for genCodeForBinary.
      if (tree->OperIs(GT_MOD))
      {
          ExceptionSetFlags exceptions = tree->OperExceptions(compiler);
          if ((exceptions & ExceptionSetFlags::ArithmeticException) != ExceptionSetFlags::None)
          {
              buildInternalIntRegisterDefForNode(tree);
          }
      }
      srcCount = BuildBinaryUses(tree->AsOp());
      buildInternalRegisterUses();
      assert(dstCount == 1);
      BuildDef(tree);
       }
       break;

	      case GT_MULHI:
              {
                  srcCount = BuildBinaryUses(tree->AsOp());
                  buildInternalRegisterUses();
                  assert(dstCount == 1);
                  BuildDef(tree);
              }
              break;

	      case GT_CAST:
	             {
	       	  assert(dstCount == 1);
	                 srcCount = BuildCast(tree->AsCast());
	      }
	      break;

	      case GT_STORE_BLK:
	          srcCount = BuildBlockStore(tree->AsBlk());
	          break;
	      case GT_CATCH_ARG:
                  srcCount = 0;
                  assert(dstCount == 1);
                  BuildDef(tree, RBM_EXCEPTION_OBJECT.GetIntRegSet());
                  break;

	      case GT_INDEX_ADDR:  
    		  {
         	  	assert(dstCount == 1);
        	  	srcCount = BuildBinaryUses(tree->AsOp());
          
        	  // PowerPC64 may need internal registers for:
        	  // 1. Computing the scaled index (if not power-of-2 or needs widening)
        	  // 2. Large offsets that don't fit in immediate
        	 	 buildInternalIntRegisterDefForNode(tree);
          
        	  // If index needs widening from 32-bit to 64-bit, we may need another temp
        	 	 if (!tree->AsIndexAddr()->Index()->TypeIs(TYP_I_IMPL) &&
        	 	     !(isPow2(tree->AsIndexAddr()->GetElemSize) && (tree->AsIndexAddr()->gtElemSize <= 32768)))
        	 	 {
        	 	     buildInternalIntRegisterDefForNode(tree);
        	 	 }
          
        	 	 buildInternalRegisterUses();
        	 	 BuildDef(tree);
     		 }
		  break;

		      case GT_RETFILT:
		          assert(dstCount == 0);
		          if (tree->TypeGet() == TYP_VOID)
		          {
		              srcCount = 0;
		          }
		          else
		          {
		              assert(tree->TypeGet() == TYP_INT);
		              srcCount = 1;
		              BuildUse(tree->gtGetOp1(), RBM_INTRET.GetIntRegSet());
		          }
		          break;

		      case GT_KEEPALIVE:
		          assert(dstCount == 0);
		          srcCount = BuildOperandUses(tree->gtGetOp1());
		          break;

		      case GT_JMP:
		          srcCount = 0;
		          assert(dstCount == 0);
		          break;

		      case GT_JTRUE:
		          // GT_JTRUE consumes the relop result that set the condition flags.
		          srcCount = 1;
		          assert(dstCount == 0);
		          BuildOperandUses(tree->gtGetOp1(), RBM_NONE);
		          break;

		      case GT_SWITCH:
		          // This should never occur since switch nodes must not be visible at this
		          // point in the JIT.
		          srcCount = 0;
		          noway_assert(!"Switch must be lowered at this point");
		          break;

		      case GT_CKFINITE:
		          srcCount = 1;
		          assert(dstCount == 1);
		          buildInternalIntRegisterDefForNode(tree);
		          BuildUse(tree->gtGetOp1());
		          BuildDef(tree);
		          buildInternalRegisterUses();
		          break;

		      case GT_JMPTABLE:
		          srcCount = 0;
		          assert(dstCount == 1);
		          BuildDef(tree);
		          break;
	
		      case GT_SWITCH_TABLE:
		          buildInternalIntRegisterDefForNode(tree);
		          srcCount = BuildBinaryUses(tree->AsOp());
		          buildInternalRegisterUses();
		          assert(dstCount == 0);
		          break;
	
	       case GT_START_PREEMPTGC:
	           // GT_START_PREEMPTGC kills GC refs in callee-saved registers before the
	           // native call.  It has no operands or result; we only need to record the
	           // kill set so LSRA knows those intervals are no longer live.
	           srcCount = 0;
	           assert(dstCount == 0);
	           BuildKills(tree, RBM_NONE);
	           break;

	       case GT_RETURNTRAP:
	           // GT_RETURNTRAP conditionally calls CORINFO_HELP_STOP_FOR_GC.
	           // It consumes one integer source (the trap flag value) and produces
	           // no result, but it kills all caller-trash registers via the helper call.
	           BuildUse(tree->gtGetOp1());
	           srcCount = 1;
	           assert(dstCount == 0);
	           killMask = m_compiler->compHelperCallKillSet(CORINFO_HELP_STOP_FOR_GC);
	           BuildKills(tree, killMask);
	           break;

	       case GT_LCLHEAP:
	           assert(dstCount == 1);
	           srcCount = BuildLclHeap(tree);
	           break;

	       case GT_BOUNDS_CHECK:
	       {
	           // GT_BOUNDS_CHECK consumes the index and array length, produces no result.
	           // The comparison uses cmplw/cmpld (unsigned 32/64-bit), which operate
	           // directly on register values — no sign-extension temporaries needed.
	           GenTreeBoundsChk* node = tree->AsBoundsChk();
	           assert(dstCount == 0);
	           srcCount = BuildOperandUses(node->GetIndex());
	           srcCount += BuildOperandUses(node->GetArrayLength());
	       }
	       break;

	       case GT_BITCAST:
	       {
	           // GT_BITCAST reinterprets the bit-pattern of its operand in a different
	           // register bank (e.g. int <-> float) without changing the bits.
	           // On PPC64LE this is lowered to a stfd/lfd or mfvsrd/mtvsrd pair,
	           // so LSRA just needs one source and one destination register.
	           // When the node carries a pre-assigned physical register (argReg),
	           // we constrain the def to that register — matching what ARM does.
	           assert(dstCount == 1);
	           regNumber        argReg  = tree->GetRegNum();
	           SingleTypeRegSet argMask = RBM_NONE;
	           if (argReg != REG_COUNT)
	           {
	               argMask = genSingleTypeRegMask(argReg);
	           }
	           if (!tree->gtGetOp1()->isContained())
	           {
	               BuildUse(tree->gtGetOp1());
	               srcCount = 1;
	           }
	           else
	           {
	               srcCount = 0;
	           }
	           BuildDefs(tree, dstCount, argMask);
	       }
	       break;

	       default:
	       {
#ifdef DEBUG
	           printf("LSRA BuildNode: Unhandled operation: %s (oper=%d)\n",
	                  GenTree::OpName(tree->OperGet()), tree->OperGet());
#else
	           printf("LSRA BuildNode: Unhandled operation: oper=%d\n", tree->OperGet());
#endif
#ifdef DEBUG
	           abort();
#else
	           unreached();
#endif
	       }
	   }

	   // We need to be sure that we've set srcCount and dstCount appropriately
	   assert((dstCount < 2) || tree->IsMultiRegNode());
	   assert(isLocalDefUse == (tree->IsValue() && tree->IsUnusedValue()));
	   assert(!tree->IsValue() || (dstCount != 0));
	   assert(dstCount == tree->GetRegisterDstCount(m_compiler));
	   return srcCount;
}

//------------------------------------------------------------------------
// BuildLclHeap: Set the NodeInfo for a GT_LCLHEAP.
//
// Arguments:
//    tree      - The GT_LCLHEAP node
//
// Return Value:
//    The number of sources consumed by this node.
//
// Notes:
//    PPC64LE always initialises the localloc buffer (compInitMem-independent), so
//    temp-register requirements differ from other architectures:
//
//  Size?          # temp regs   registers
//   0               0           —
//   const != 0      3           regCtr + regSrc + regDst  (setInternalRegsDelayFree)
//   Non-const       4           regCnt + regCtr + regSrc + regDst  (setInternalRegsDelayFree)
//
//  setInternalRegsDelayFree is set in both non-zero cases so LSRA guarantees that
//  no internal register aliases the def (targetReg).  Without this guarantee the
//  zero loop for large constant allocations (regCtr = amount overwrites targetReg)
//  and the non-constant targetReg computation (subf targetReg, regCnt, r31) would
//  silently corrupt the returned buffer pointer.
//
int LinearScan::BuildLclHeap(GenTree* tree)
{
	   int srcCount = 0;

	   // genLclHeap register requirements:
	   //
	   //   Constant size (non-zero):
	   //     3 internal regs — regCtr (loop counter) + regSrc + regDst
	   //
	   //   Non-constant size:
	   //     4 internal regs — regCnt (aligned allocSize) + regCtr + regSrc + regDst
	   //     1 source        — the size operand
	   //
	   // r13 is reserved for TLS in the PPC64LE Linux ABI and must NOT be used.
	   // r0 is the 8-byte copy/zero scratch (not LSRA-allocated).
	   GenTree* size = tree->gtGetOp1();
	   if (size->IsCnsIntOrI())
	   {
	       assert(size->isContained());
	       size_t sizeVal = size->AsIntCon()->IconValue;
	       if (sizeVal != 0)
	       {
	           buildInternalIntRegisterDefForNode(tree); // regCtr (loop counter)
	           buildInternalIntRegisterDefForNode(tree); // regSrc
	           buildInternalIntRegisterDefForNode(tree); // regDst
	           // The large-alloc zero loop sets targetReg first (correct buffer pointer)
	           // then overwrites regCtr with `amount` for the loop counter.  If regCtr
	           // aliases targetReg the result register is corrupted, so prevent aliasing.
	           setInternalRegsDelayFree = true;
	       }
	   }
	   else
	   {
	       srcCount = 1;
	       buildInternalIntRegisterDefForNode(tree); // regCnt (aligned allocSize)
	       buildInternalIntRegisterDefForNode(tree); // regCtr (loop counter)
	       buildInternalIntRegisterDefForNode(tree); // regSrc
	       buildInternalIntRegisterDefForNode(tree); // regDst
	       BuildUse(size);
	       // Step 5 computes targetReg = r31 - 8 - regCnt, then copies regCnt into regCtr.
	       // If any internal register aliases targetReg the computation is silently wrong,
	       // so force LSRA to assign distinct physical registers.
	       setInternalRegsDelayFree = true;
	   }

	   buildInternalRegisterUses();
	   BuildDef(tree);
	   return srcCount;
}

#ifdef FEATURE_HW_INTRINSICS

#include "hwintrinsic.h"

//------------------------------------------------------------------------
// BuildHWIntrinsic: Set the NodeInfo for a GT_HWINTRINSIC tree.
//
// Arguments:
//    tree       - The GT_HWINTRINSIC node of interest
//    pDstCount  - OUT parameter - the number of registers defined for the given node
//
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildHWIntrinsic(GenTreeHWIntrinsic* intrinsicTree, int* pDstCount)
{
	assert(pDstCount != nullptr);
    
    // PowerPC64LE: Hardware intrinsics not yet implemented
    // For now, return basic counts to avoid crash
    *pDstCount = intrinsicTree->IsValue() ? 1 : 0;
    
    // Build operands normally
    int srcCount = 0;
    for (GenTree* operand : intrinsicTree->Operands())
    {
        srcCount += BuildOperandUses(operand);
    }
    
    return srcCount;
}

//------------------------------------------------------------------------
//  BuildConsecutiveRegistersForUse: Build ref position(s) for `treeNode` that has a
//  requirement of allocating consecutive registers. It will create the RefTypeUse
//  RefPositions for as many consecutive registers are needed for `treeNode` and in
//  between, it might contain RefTypeUpperVectorRestore RefPositions.
//
//  For the first RefPosition of the series, it sets the `regCount` field equal to
//  the number of subsequent RefPositions (including the first one) involved for this
//  treeNode. For the subsequent RefPositions, it sets the `regCount` to 0. For all
//  the RefPositions created, it sets the `needsConsecutive` flag so it can be used to
//  identify these RefPositions during allocation.
//
//  It also populates a `RefPositionMap` to access the subsequent RefPositions from
//  a given RefPosition. This was preferred rather than adding a field in RefPosition
//  for this purpose.
//
// Arguments:
//    treeNode       - The GT_HWINTRINSIC node of interest
//    rmwNode        - Read-modify-write node.
//
// Return Value:
//    The number of sources consumed by this node.
//
int LinearScan::BuildConsecutiveRegistersForUse(GenTree* treeNode, GenTree* rmwNode)
{
    int       srcCount     = 0;
    Interval* rmwInterval  = nullptr;
    bool      rmwIsLastUse = false;
    
    if (rmwNode != nullptr)
    {
        if (isCandidateLocalRef(rmwNode))
        {
            rmwInterval  = getIntervalForLocalVarNode(rmwNode->AsLclVar());
            rmwIsLastUse = rmwNode->AsLclVar()->IsLastUse(0);
        }
    }
    
    if (treeNode->OperIsFieldList())
    {
        assert(m_compiler->info.compNeedsConsecutiveRegisters);

        unsigned     regCount    = 0;
        RefPosition* firstRefPos = nullptr;
        RefPosition* currRefPos  = nullptr;
        RefPosition* lastRefPos  = nullptr;

        NextConsecutiveRefPositionsMap* refPositionMap = getNextConsecutiveRefPositionsMap();
        
        for (GenTreeFieldList::Use& use : treeNode->AsFieldList()->Uses())
        {
            RefPosition*        restoreRefPos = nullptr;
            RefPositionIterator prevRefPos    = refPositions.backPosition();

            currRefPos = BuildUse(use.GetNode(), RBM_NONE, 0);

            RefPositionIterator tailRefPos = refPositions.backPosition();
            assert(tailRefPos == currRefPos);
            prevRefPos++;
            
            if (prevRefPos != tailRefPos)
            {
                restoreRefPos = prevRefPos;
                assert(restoreRefPos->refType == RefTypeUpperVectorRestore);
            }

            currRefPos->needsConsecutive = true;
            currRefPos->regCount         = 0;
            
#if FEATURE_PARTIAL_SIMD_CALLEE_SAVE
            if (restoreRefPos != nullptr)
            {
                restoreRefPos->needsConsecutive = true;
                restoreRefPos->regCount         = 0;
                
                if (firstRefPos == nullptr)
                {
                    firstRefPos = currRefPos;
                }
                
                refPositionMap->Set(lastRefPos, restoreRefPos, LinearScan::NextConsecutiveRefPositionsMap::Overwrite);
                refPositionMap->Set(restoreRefPos, currRefPos, LinearScan::NextConsecutiveRefPositionsMap::Overwrite);

                if (rmwNode != nullptr)
                {
                    if ((restoreRefPos->getInterval() != rmwInterval) || (!rmwIsLastUse && !restoreRefPos->lastUse))
                    {
                        setDelayFree(restoreRefPos);
                    }
                }
            }
            else
#endif // FEATURE_PARTIAL_SIMD_CALLEE_SAVE
            {
                if (firstRefPos == nullptr)
                {
                    firstRefPos = currRefPos;
                }
                refPositionMap->Set(lastRefPos, currRefPos, LinearScan::NextConsecutiveRefPositionsMap::Overwrite);
            }

            refPositionMap->Set(currRefPos, nullptr);

            lastRefPos = currRefPos;
            regCount++;
            
            if (rmwNode != nullptr)
            {
                if ((currRefPos->getInterval() != rmwInterval) || (!rmwIsLastUse && !currRefPos->lastUse))
                {
                    setDelayFree(currRefPos);
                }
            }
        }

        firstRefPos->regCount = regCount;

#ifdef DEBUG
        currRefPos = firstRefPos;
        while (currRefPos != nullptr)
        {
            currRefPos->minRegCandidateCount = regCount;
            currRefPos                       = getNextConsecutiveRefPosition(currRefPos);
        }
#endif
        srcCount += regCount;
    }
    else
    {
        RefPositionIterator refPositionMark   = refPositions.backPosition();
        int                 refPositionsAdded = BuildOperandUses(treeNode);

        if (rmwNode != nullptr)
        {
            RefPositionIterator iter = refPositionMark;

            for (iter++; iter != refPositions.end(); iter++)
            {
                RefPosition* refPositionAdded = &(*iter);

                if ((refPositionAdded->getInterval() != rmwInterval) || (!rmwIsLastUse && !refPositionAdded->lastUse))
                {
                    setDelayFree(refPositionAdded);
                }
            }
        }

        srcCount += refPositionsAdded;
    }

    return srcCount;
}

//------------------------------------------------------------------------
//  BuildConsecutiveRegistersForDef: Build RefTypeDef ref position(s) for
//  `treeNode` that produces `registerCount` consecutive registers.
//
//  For the first RefPosition of the series, it sets the `regCount` field equal to
//  the total number of RefPositions (including the first one) involved for this
//  treeNode. For the subsequent RefPositions, it sets the `regCount` to 0. For all
//  the RefPositions created, it sets the `needsConsecutive` flag so it can be used to
//  identify these RefPositions during allocation.
//
//  It also populates a `RefPositionMap` to access the subsequent RefPositions from
//  a given RefPosition. This was preferred rather than adding a field in RefPosition
//  for this purpose.
//
// Arguments:
//    treeNode       - The GT_HWINTRINSIC node of interest
//    registerCount  - Number of registers the treeNode produces
//
void LinearScan::BuildConsecutiveRegistersForDef(GenTree* treeNode, int registerCount)
{
    assert(registerCount > 1);
    assert(m_compiler->info.compNeedsConsecutiveRegisters);

    RefPosition* currRefPos = nullptr;
    RefPosition* lastRefPos = nullptr;

    NextConsecutiveRefPositionsMap* refPositionMap = getNextConsecutiveRefPositionsMap();
    
    for (int fieldIdx = 0; fieldIdx < registerCount; fieldIdx++)
    {
        currRefPos                   = BuildDef(treeNode, RBM_NONE, fieldIdx);
        currRefPos->needsConsecutive = true;
        currRefPos->regCount         = 0;
        
#ifdef DEBUG
        // Set the minimum register candidates needed for stress to work.
        currRefPos->minRegCandidateCount = registerCount;
#endif
        
        if (fieldIdx == 0)
        {
            // Set `regCount` to actual consecutive registers count for first ref-position.
            // For others, set 0 so we can identify that this is non-first RefPosition.
            currRefPos->regCount = registerCount;
        }

        refPositionMap->Set(lastRefPos, currRefPos, LinearScan::NextConsecutiveRefPositionsMap::Overwrite);
        refPositionMap->Set(currRefPos, nullptr);

        lastRefPos = currRefPos;
    }
}

#ifdef DEBUG
//------------------------------------------------------------------------
// isLiveAtConsecutiveRegistersLoc: Check if the refPosition is live at the location
//    where consecutive registers are needed. This is used during JitStressRegs to
//    not constrain the register requirements for such refpositions, because a lot
//    of registers will be busy. For RefTypeUse, it will just see if the nodeLocation
//    matches with the tracking `consecutiveRegistersLocation`. For Def, it will check
//    the underlying `GenTree*` to see if the tree that produced it had consecutive
//    registers requirement.
//
//
// Arguments:
//    consecutiveRegistersLocation - The most recent location where consecutive
//     registers were needed.
//
// Returns: If the refposition is live at same location which has the requirement of
//    consecutive registers.
//
bool RefPosition::isLiveAtConsecutiveRegistersLoc(LsraLocation consecutiveRegistersLocation)
{
	    _ASSERTE(!"NYI");
}
#endif // DEBUG

//------------------------------------------------------------------------
// getLowVectorOperandAndCandidates: Instructions for certain intrinsics operate on low vector registers
//      depending on the size of the element. The method returns the candidates based on that size and
//      the operand number of the intrinsics that has the restriction.
//
// Arguments:
//    intrin - Intrinsics
//    operandNum (out) - The operand number having the low vector register restriction
//    candidates (out) - The restricted low vector registers
//
void LinearScan::getLowVectorOperandAndCandidates(HWIntrinsic intrin, size_t* operandNum, SingleTypeRegSet* candidates)
{
	    _ASSERTE(!"NYI");
}

#endif // FEATURE_HW_INTRINSICS

#endif //TARGET_POWERPC64
