// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.

/*XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
XX                                                                           XX
XX                             emitppc64le.cpp                               XX
XX                                                                           XX
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
*/

#include "jitpch.h"
#ifdef _MSC_VER
#pragma hdrstop
#endif

#if defined(TARGET_POWERPC64)

/*****************************************************************************/
/*****************************************************************************/

#include "instr.h"
#include "emit.h"
#include "codegen.h"

/*****************************************************************************/

const instruction emitJumpKindInstructions[] = {
	    INS_nop,

#define JMP_SMALL(en, rev, ins) INS_##ins,
#include "emitjmps.h"
};

const emitJumpKind emitReverseJumpKinds[] = {
	    EJ_NONE,

#define JMP_SMALL(en, rev, ins) EJ_##rev,
#include "emitjmps.h"
};

/*****************************************************************************
 * Look up the instruction for a jump kind
 */

/*static*/ instruction emitter::emitJumpKindToIns(emitJumpKind jumpKind)
{
	assert(jumpKind < EJ_COUNT);
	return emitJumpKindInstructions[jumpKind];
}

/*****************************************************************************
 * Look up the jump kind for an instruction. It better be a conditional
 * branch instruction with a jump kind!
 */

/*static*/ emitJumpKind emitter::emitInsToJumpKind(instruction ins)
{
    switch (ins)
    {
        case INS_b:
            return EJ_jmp;
        case INS_beq:
            return EJ_eq;
        case INS_bne:
            return EJ_ne;
	case INS_blt:
	    return EJ_lt;
	case INS_bge:
	    return EJ_ge;
	case INS_bgt:
	    return EJ_gt;
	case INS_ble:
	    return EJ_le;
        default:
            unreached();
    }
}

/*****************************************************************************
 * Reverse the conditional jump
 */

/*static*/ emitJumpKind emitter::emitReverseJumpKind(emitJumpKind jumpKind)
{
    assert(jumpKind < EJ_COUNT);
    return emitReverseJumpKinds[jumpKind];
}


/*****************************************************************************
 *
 *  Return the allocated size (in bytes) of the given instruction descriptor.
 */

// Classify an INS_addi instrDesc by the flags stamped during allocation.
/*static*/ emitter::addiInsDscKind emitter::addiClassifyInsDsc(const instrDesc* id)
{
    assert(id->idIns() == INS_addi);

    if (id->idIsSmallDsc())
        return ADDI_DSC_SMALL;

    if (id->idIsLclVarPair())
        return id->idIsLargeCns() ? ADDI_DSC_LCLVAR_PAIR_CNS : ADDI_DSC_LCLVAR_PAIR;

    if (id->idIsLargeCns())
        return ADDI_DSC_CNS;

    // Neither small nor lclVarPair nor largeCns.
    // emitIns_R_L uses emitNewInstrJmp() which never sets idIsLargeCns().
    // emitIns_R_I / emitIns_R_R_I use emitNewInstrSmall or emitNewInstrCns,
    // so they always land in ADDI_DSC_SMALL or ADDI_DSC_CNS above.
    //
    // IF_RI_1C = short emitIns_R_L (3-insn: bcl/mflr/addi, ±32KB)
    // IF_RI_1E = long  emitIns_R_L (4-insn: bcl/mflr/addis/addi, full 32-bit range)
    if (id->idInsFmt() == IF_RI_1C)
        return ADDI_DSC_JMP;
    if (id->idInsFmt() == IF_RI_1E)
        return ADDI_DSC_JMP_LONG;
    return ADDI_DSC_PLAIN;
}

size_t emitter::emitSizeOfInsDsc(instrDesc* id) const
{
    // First check if the small descriptor flag is set
    if (emitIsSmallInsDsc(id))
        return SMALL_IDSC_SIZE;

    // Check if this is a jump instruction
    if (id->idIns() == INS_b || id->idIns() == INS_beq || id->idIns() == INS_bne ||
        id->idIns() == INS_blt || id->idIns() == INS_bge || id->idIns() == INS_bgt || id->idIns() == INS_ble)
    {
        return sizeof(instrDescJmp);
    }

    // INS_addi is emitted by four different functions that each call a different
    // allocator, so the descriptor subtype cannot be inferred from the opcode alone.
    // addiClassifyInsDsc() reads the flags stamped by the allocator to identify the
    // concrete type; the switch below maps each kind to its sizeof().
    if (id->idIns() == INS_addi)
    {
        switch (addiClassifyInsDsc(id))
        {
            case ADDI_DSC_SMALL:           return SMALL_IDSC_SIZE;           // instrDesc (small)
            case ADDI_DSC_LCLVAR_PAIR:     return sizeof(instrDescLclVarPair);
            case ADDI_DSC_LCLVAR_PAIR_CNS: return sizeof(instrDescLclVarPairCns);
            case ADDI_DSC_CNS:             return sizeof(instrDescCns);
            case ADDI_DSC_JMP:             return sizeof(instrDescJmp); // short  (IF_RI_1C)
            case ADDI_DSC_JMP_LONG:        return sizeof(instrDescJmp); // long   (IF_RI_1E)
            case ADDI_DSC_PLAIN:           return sizeof(instrDesc);
            default:                       unreached();
        }
    }

    // Check if this is a call instruction
    bool isCallIns = (id->idIns() == INS_bl) || (id->idIns() == INS_blr) ||
                     (id->idIns() == INS_bctrl) || (id->idIns() == INS_bctr);
    
    if (isCallIns)
    {
        if (id->idIsLargeCall())
        {
            /* Must be a "fat" call descriptor */
            return sizeof(instrDescCGCA);
        }
        else
        {
            assert(!id->idIsLargeDsp());
            assert(!id->idIsLargeCns());
            return sizeof(instrDesc);
        }
    }

    // Handle other descriptor types based on flags
    if (id->idIsLargeCns())
    {
        if (id->idIsLclVarPair())
        {
            return sizeof(instrDescLclVarPairCns);
        }
        else if (id->idIsLargeDsp())
        {
            return sizeof(instrDescCnsDsp);
        }
        else
        {
            return sizeof(instrDescCns);
        }
    }
    else
    {
        if (id->idIsLclVarPair())
        {
            return sizeof(instrDescLclVarPair);
        }
        else if (id->idIsLargeDsp())
        {
            return sizeof(instrDescDsp);
        }
        else
        {
            // For regular descriptors without large constants or displacements,
            // return the standard instrDesc size
            return sizeof(instrDesc);
        }
    }
}

#ifdef DEBUG
/*****************************************************************************
 *
 *  The following is called for each recorded instruction -- use for debugging.
 */
void emitter::emitInsSanityCheck(instrDesc* id)
{
   // _ASSERTE(!"NYI"); // will diabsle it now, not to assert for BLR
}
#endif // DEBUG

//------------------------------------------------------------------------
// emitInsMayWriteToGCReg: Returns true if the instruction writes its result to the
//    general purpose register in idReg1() (which might therefore hold a GC pointer).
//
// Notes:
//    This is an allow-list: stores, compares, branches, SPR moves, barriers and
//    floating-point instructions never write a GC-capable register.
//    This may return false positives.
//
bool emitter::emitInsMayWriteToGCReg(instruction ins)
{
    switch (ins)
    {
        // Moves, immediates and address computation
        case INS_mov:
        case INS_mflr:
        case INS_li:
        case INS_lis:
        case INS_addi:
        case INS_ori:
        case INS_oris:
        case INS_andi:
        case INS_xori:
        case INS_xoris:

        // Loads
        case INS_lbz:
        case INS_lhz:
        case INS_lha:
        case INS_lwz:
        case INS_lwa:
        case INS_ld:
        case INS_lbzx:
        case INS_lhzx:
        case INS_lhax:
        case INS_lwzx:
        case INS_lwax:
        case INS_ldx:

        // Shifts and rotates
        case INS_sldi:
        case INS_srdi:
        case INS_sld:
        case INS_srd:
        case INS_srad:
        case INS_slw:
        case INS_srw:
        case INS_sraw:
        case INS_sradi:
        case INS_slwi:
        case INS_srwi:
        case INS_srawi:
        case INS_rotrd:
        case INS_rotrw:
        case INS_rldcl:
        case INS_rlwnm:

        // Sign extension, arithmetic and logical
        case INS_extsb:
        case INS_extsh:
        case INS_extsw:
        case INS_neg:
        case INS_add:
        case INS_subf:
        case INS_mulld:
        case INS_mullw:
        case INS_mulhdu:
        case INS_mulhd:
        case INS_mulhwu:
        case INS_mulhw:
        case INS_divd:
        case INS_divdu:
        case INS_divw:
        case INS_divwu:
        case INS_and_ins:
        case INS_or_ins:
        case INS_xor_ins:
        case INS_nor:
        case INS_nand:
        case INS_andc:
        case INS_orc:
        case INS_cntlzw:
        case INS_cntlzd:
        case INS_brw:
        case INS_brd:
            return true;

        default:
            return false;
    }
}
//------------------------------------------------------------------------
// emitInsWritesToLclVarStackLoc: Returns true if the instruction stores a general
//    purpose register to a local variable stack location.
//

bool emitter::emitInsWritesToLclVarStackLoc(instrDesc* id)
{
   if (!id->idIsLclVar())
       return false;

   // This list is related to the list of instructions used to store local vars in emitIn
   // We don't accept writing to float local vars.
   switch (id->idIns())
   {
       case INS_stb:
       case INS_sth:
       case INS_stw:
       case INS_std:
           return true;
       default:
           return false;
   }
}

#if 0
bool emitter::emitInsWritesToLclVarStackLocPair(instrDesc* id)
{
	    _ASSERTE(!"NYI");
}

bool emitter::emitInsMayWriteMultipleRegs(instrDesc* id)
{
	    _ASSERTE(!"NYI");
}
#endif

//------------------------------------------------------------------------
// emitRegName: Returns a general-purpose register name or SIMD and floating-point scalar register name.
//
// Arguments:
//    reg - A general-purpose register or SIMD and floating-point register.
//    size - A register size.
//    varName - unused parameter.
//
// Return value:
//    A string that represents a general-purpose register name or SIMD and floating-point scalar register name.
//
const char* emitter::emitRegName(regNumber reg, emitAttr size, bool varName) const
{
   // _ASSERTE(!"NYI");
   return "r?"; //TODO:JK, only for BLR will be changed
}

/*****************************************************************************
*
*  Returns the canonical access size (EA_1BYTE / EA_2BYTE / EA_4BYTE / EA_8BYTE)
*  implied by a PPC64LE load/store instruction, or EA_UNKNOWN when the instruction
*  does not have a fixed access width (e.g. INS_lea, INS_addi).
*
*  Used to normalise the emitAttr passed by callers that supply emitActualTypeSize
*  (which may be larger than the true access width for small types like TYP_BOOL).
*/
static emitAttr ppc64leInsAccessSize(instruction ins)
{
    switch (ins)
    {
        case INS_lbz:
        case INS_stb:
            return EA_1BYTE;
        case INS_lhz:
        case INS_lha:
        case INS_sth:
            return EA_2BYTE;
        case INS_lwz:
        case INS_lwa:
        case INS_stw:
        case INS_lfs:
        case INS_stfs:
            return EA_4BYTE;
        case INS_ld:
        case INS_std:
        case INS_lfd:
        case INS_stfd:
            return EA_8BYTE;
        default:
            return EA_UNKNOWN;
    }
}

/*****************************************************************************
*
*  Normalise attr (and the derived size) to the access width implied by ins,
*  preserving any GC/BYREF flags carried in attr.
*/
static void ppc64leNormalizeAttr(instruction ins, emitAttr& attr, emitAttr& size)
{
    emitAttr insSize = ppc64leInsAccessSize(ins);
    if (insSize != EA_UNKNOWN)
    {
        // Replace only the size bits; keep GC/BYREF flags from the original attr.
        attr = EA_SET_FLG(insSize, (unsigned)attr & ~(unsigned)EA_SIZE_MASK);
        size = insSize;
    }
}

/*****************************************************************************
*
*  Load a 32-bit signed frame offset into REG_R12, then add baseReg, for
*  displacements that don't fit in a 16-bit immediate.
*
*  Uses the same 5-instruction sequence as the general 64-bit constant loader
*  (treating the sign-extended 32-bit offset as a 64-bit value):
*    lis  R12, imm@highest   (bits 63:48 — always 0x0000 or 0xFFFF for sign-ext)
*    ori  R12, R12, imm@higher (bits 47:32 — ditto)
*    sldi R12, R12, 32
*    oris R12, R12, imm@h    (bits 31:16)
*    ori  R12, R12, imm@l    (bits 15:0)
*  followed by:
*    add  R12, baseReg, R12
*
*  Returns REG_R12 for use as the base of a follow-up load/store.
*  R12 is a caller-saved volatile register that is never a base-register
*  (frame base is always R1/SP or R31/FP) and the surrounding instrDesc
*  sequence is atomic from the register-allocator's perspective.
*/
regNumber emitter::emitBuildLargeAddr(ssize_t imm, regNumber baseReg)
{
    const regNumber scratchReg = REG_R12;

    // Treat as unsigned so right-shifts fill with 0, not sign bits.
    // For a sign-extended 32-bit offset:
    //   bits 63:32 are all 0s (positive) or all 1s (negative).
    const uint64_t uimm = static_cast<uint64_t>(imm);

    // lis R12, imm@highest  (bits 63:48)
    emitIns_R_I(INS_lis,  EA_PTRSIZE, scratchReg, (ssize_t)((uimm >> 48) & 0xFFFF));
    // ori R12, R12, imm@higher  (bits 47:32)
    emitIns_R_I(INS_ori,  EA_PTRSIZE, scratchReg, (ssize_t)((uimm >> 32) & 0xFFFF));
    // sldi R12, R12, 32
    emitIns_R_I(INS_sldi, EA_PTRSIZE, scratchReg, 32);
    // oris R12, R12, imm@h  (bits 31:16)
    emitIns_R_I(INS_oris, EA_PTRSIZE, scratchReg, (ssize_t)((uimm >> 16) & 0xFFFF));
    // ori R12, R12, imm@l  (bits 15:0)
    emitIns_R_I(INS_ori,  EA_PTRSIZE, scratchReg, (ssize_t)(uimm & 0xFFFF));

    // add R12, baseReg, R12
    emitIns_R_R_R(INS_add, EA_PTRSIZE, scratchReg, baseReg, scratchReg);

    return scratchReg;
}

/*****************************************************************************
*
*  Add an instruction referencing a register and a stack-based local variable.
*/
void emitter::emitIns_R_S(instruction ins, emitAttr attr, regNumber reg1, int varx, int offs)
{
    assert(offs >= 0);

    emitAttr size = EA_SIZE(attr);

    // Callers may pass emitActualTypeSize (e.g. EA_4BYTE for TYP_BOOL) while the
    // instruction encodes a specific narrower access width; normalise to match.
    ppc64leNormalizeAttr(ins, attr, size);

    /* Figure out the variable's frame position */
    bool    FPbased;
    int     base = m_compiler->lvaFrameAddress(varx, &FPbased);
    int     disp = base + offs;
    ssize_t imm  = disp;

    // Use frame pointer or stack pointer as base register
    regNumber reg2 = FPbased ? REG_FPBASE : REG_SPBASE;

    // INS_lwa is a DS-form instruction and requires a 4-byte-aligned displacement.
    // When the frame offset is not 4-byte aligned (e.g. a field at [FieldOffset(0x0f)]),
    // fall back to the D-form INS_lwz and follow with extsw to restore sign-extension.
    bool needExtsw = false;
    if (ins == INS_lwa && (imm & 0x3) != 0)
    {
        ins       = INS_lwz;
        needExtsw = true;
    }

    /* Validate the instruction form and operand sizes */
    switch (ins)
    {
        case INS_lbz:
            // Load byte and zero-extend - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_1BYTE);
            break;

        case INS_lhz:
            // Load halfword and zero-extend - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_2BYTE);
            break;

        case INS_lha:
            // Load halfword and sign-extend - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_2BYTE);
            break;

        case INS_lwz:
            // Load word and zero-extend - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_4BYTE);
            break;

        case INS_lwa:
            // Load word and sign-extend - DS-form instruction (must be 4-byte aligned)
            assert(isGeneralRegister(reg1));
            assert(size == EA_4BYTE);
            assert((imm & 0x3) == 0);
            break;

        case INS_ld:
            // Load doubleword - DS-form instruction. DS-form needs a 4-byte aligned
            // displacement; a misaligned one (e.g. a field in a Pack=1 struct) is handled
            // below by materializing the address in a scratch register.
            assert(isGeneralRegister(reg1));
            assert(size == EA_8BYTE);
            break;

        case INS_lfs:
            // Load floating-point single - D-form instruction
            assert(isFloatReg(reg1));
            assert(size == EA_4BYTE);
            break;

        case INS_lfd:
            // Load floating-point double - D-form instruction
            assert(isFloatReg(reg1));
            assert(size == EA_8BYTE);
            break;
	case INS_lea:
	           // Load Effective Address - pseudo-instruction
	           // On PPC64LE, this is implemented as addi (add immediate)
	           // Used for computing addresses: addi targetReg, baseReg, offset
	           assert(isGeneralRegister(reg1));
	           // Size can be EA_4BYTE, EA_8BYTE, or EA_BYREF (EA_PTRSIZE)
	           assert((size == EA_4BYTE) || (size == EA_8BYTE) || (size == EA_BYREF));
	           // Convert INS_lea to INS_addi for actual emission
	           ins = INS_addi;
	           break;

	case INS_addi:
	           // Add immediate - D-form instruction
	           // Used for computing addresses: addi targetReg, baseReg, offset
	           assert(isGeneralRegister(reg1));
	           // Size can be EA_4BYTE or EA_8BYTE (EA_PTRSIZE)
	           assert((size == EA_4BYTE) || (size == EA_8BYTE));
	           break;

	       case INS_stb:
	           // Store byte - D-form instruction
	           assert(isGeneralRegister(reg1));
	           assert(size == EA_1BYTE);
	           break;

	       case INS_sth:
	           // Store halfword - D-form instruction
	           assert(isGeneralRegister(reg1));
	           assert(size == EA_2BYTE);
	           break;

	       case INS_stw:
	           // Store word - D-form instruction
	           assert(isGeneralRegister(reg1));
	           assert(size == EA_4BYTE);
	           break;

	       case INS_std:
	           // Store doubleword - DS-form instruction (must be 4-byte aligned)
	           assert(isGeneralRegister(reg1));
	           assert(size == EA_8BYTE);
	           assert((imm & 0x3) == 0);
	           break;

	       case INS_stfs:
	           // Store floating-point single - D-form instruction
	           assert(isFloatReg(reg1));
	           assert(size == EA_4BYTE);
	           break;

	       case INS_stfd:
	           // Store floating-point double - D-form instruction
	           assert(isFloatReg(reg1));
	           assert(size == EA_8BYTE);
	           break;

	       default:
	           NYI("emitIns_R_S");
	           return;
    }

    // When the displacement doesn't fit in a 16-bit signed immediate, synthesize
    // the full address into REG_R12 (caller-saved scratch) and emit the load with
    // a zero displacement.  REG_R12 is safe here: it is caller-saved, never used
    // as a function argument, and not live across a single-instruction sequence.
    bool fitsInImmediate = (ins == INS_ld || ins == INS_lwa)
                               ? ((imm & 0x3) == 0 && imm >= -32768 && imm <= 32764)
                               : (imm >= -32768 && imm <= 32767);

    if (!fitsInImmediate)
    {
        regNumber scratchReg = emitBuildLargeAddr(imm, reg2);
        emitIns_R_R_I(ins, attr, reg1, scratchReg, 0);
        if (needExtsw)
        {
            emitIns_R_R(INS_extsw, EA_8BYTE, reg1, reg1);
        }
        return;
    }

    // Validate immediate range for the selected instruction form.
    if ((ins == INS_lwa) || (ins == INS_ld))
    {
        // DS-form: displacement must be 4-byte aligned and fit the form-specific range.
        assert(imm >= -32768 && imm <= 32764);
        assert((imm & 0x3) == 0);
    }
    else
    {
        // D-form: 16-bit signed immediate.
        assert(imm >= -32768 && imm <= 32767);
    }

    // Create instruction descriptor for local variable access.
    // We need to store both the immediate offset (imm) and local variable info (varx, offs).
    // Use emitNewInstrLclVarPair which has space for both constant and address union.
    instrDesc* id = emitNewInstrLclVarPair(attr, imm);

    id->idIns(ins);
    id->idInsOpt(INS_OPTS_NONE);

    id->idReg1(reg1);
    id->idReg2(reg2);
    id->idAddr()->iiaLclVar.initLclVarAddr(varx, offs);
    id->idSetIsLclVar();

#ifdef DEBUG
    id->idDebugOnlyInfo()->idVarRefOffs = emitVarRefOffs;
#endif

    dispIns(id);
    appendToCurIG(id);

    // Emit extsw to sign-extend the 32-bit value to 64 bits when we fell back from
    // INS_lwa (DS-form, 4-byte-aligned only) to INS_lwz (D-form, any alignment).
    if (needExtsw)
    {
        emitIns_R_R(INS_extsw, EA_8BYTE, reg1, reg1);
    }
}

/*****************************************************************************
*
*  Add an instruction referencing a stack-based local variable and a register
*/
void emitter::emitIns_S_R(instruction ins, emitAttr attr, regNumber reg1, int varx, int offs)
{
    assert(offs >= 0);
    emitAttr size = EA_SIZE(attr);
    insFormat fmt = IF_NONE;

    // Callers may pass emitActualTypeSize (e.g. EA_4BYTE for TYP_BOOL) while the
    // instruction encodes a specific narrower access width; normalise to match.
    ppc64leNormalizeAttr(ins, attr, size);

    /* Figure out the variable's frame position */
    bool FPbased;
    int base = m_compiler->lvaFrameAddress(varx, &FPbased);
    int disp = base + offs;
    ssize_t imm = disp;

    // Use frame pointer (R31) or stack pointer (R1) as base register
    regNumber reg2 = FPbased ? REG_FPBASE : REG_SPBASE;

    /* Figure out the encoding format of the instruction */
    switch (ins)
    {
        case INS_stb:
            // Store byte - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_1BYTE);
            break;

        case INS_sth:
            // Store halfword - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_2BYTE);
            break;

        case INS_stw:
            // Store word - D-form instruction
            assert(isGeneralRegister(reg1));
            assert(size == EA_4BYTE);
            break;

        case INS_std:
            // Store doubleword - DS-form instruction. DS-form needs a 4-byte aligned
            // displacement; a misaligned one (e.g. a field in a Pack=1 struct) is handled
            // below by materializing the address in a scratch register.
            assert(isGeneralRegister(reg1));
            assert(size == EA_8BYTE);
            break;

        case INS_stfs:
            // Store floating-point single - D-form instruction
            assert(isFloatReg(reg1));
            assert(size == EA_4BYTE);
            break;

        case INS_stfd:
            // Store floating-point double - D-form instruction
            assert(isFloatReg(reg1));
            assert(size == EA_8BYTE);
            break;

        default:
            NYI("emitIns_S_R");
            return;
    }

    // When the displacement doesn't fit in a 16-bit signed immediate, build the full
    // address into REG_R12 and emit the store with a zero displacement.
    bool fitsInImmediate = (ins == INS_std)
                               ? ((imm & 0x3) == 0 && imm >= -32768 && imm <= 32764)
                               : (imm >= -32768 && imm <= 32767);

    if (!fitsInImmediate)
    {
        regNumber scratchReg = emitBuildLargeAddr(imm, reg2);
        emitIns_R_R_I(ins, attr, reg1, scratchReg, 0);
        return;
    }

    // Validate immediate range
    if (ins == INS_std)
    {
        // DS-form: 14-bit signed immediate, must be 4-byte aligned
        assert(imm >= -32768 && imm <= 32764);
        assert((imm & 0x3) == 0);
    }
    else
    {
        // D-form: 16-bit signed immediate
        assert(imm >= -32768 && imm <= 32767);
    }

    // Create instruction descriptor with local variable address
    // Use emitNewInstrLclVarPair which always creates a descriptor with address union
    // This is necessary because we call id->idAddr() below
    instrDesc* id = emitNewInstrLclVarPair(attr, imm);

    id->idIns(ins);
    id->idInsOpt(INS_OPTS_NONE);

    id->idReg1(reg1);
    id->idReg2(reg2);
    id->idAddr()->iiaLclVar.initLclVarAddr(varx, offs);
    id->idSetIsLclVar();

#ifdef DEBUG
    id->idDebugOnlyInfo()->idVarRefOffs = emitVarRefOffs;
#endif

    dispIns(id);
    appendToCurIG(id);
}

bool emitter::IsRedundantMov(instruction ins, emitAttr size, regNumber dst, regNumber src, bool canSkip)
{
    assert((ins == INS_mov) || (ins == INS_fmr));

    if (canSkip && (dst == src))
    {
        // These elisions used to be explicit even when optimizations were disabled
        return true;
    }
    // For PowerPC, a move is redundant if source and destination are the same
    // PowerPC uses 'mr' (move register) for integer and 'fmr' for floating-point
    return (dst == src);
}

//------------------------------------------------------------------------
// IsMovInstruction: Determines whether a give instruction is a move instruction
//
// Arguments:
//    ins       -- The instruction being checked
//
bool emitter::IsMovInstruction(instruction ins)
{
    switch (ins)
    {
        case INS_mov:
        case INS_fmr:
	    {
	        return true;
        }

        default:
        {
            return false;
        }
    }
}

//------------------------------------------------------------------------
// emitIns_Mov: Emits a move instruction
//
// Arguments:
//    ins       -- The instruction being emitted
//    attr      -- The emit attribute
//    dstReg    -- The destination register
//    srcReg    -- The source register
//    canSkip   -- true if the move can be elided when dstReg == srcReg, otherwise false
//    insOpts   -- The instruction options
//
void emitter::emitIns_Mov(
    instruction ins, emitAttr attr, regNumber dstReg, regNumber srcReg, bool canSkip, insOpts opt /* = INS_OPTS_NONE */)
{
    assert(IsMovInstruction(ins));

    emitAttr  size     = EA_SIZE(attr);
    emitAttr  elemsize = EA_UNKNOWN;
    insFormat fmt      = IF_NONE;

    switch (ins)
    {
 case INS_mov:
     assert(insOptsNone(opt));

     if (IsRedundantMov(ins, size, dstReg, srcReg, canSkip))
            {
                // These instructions have no side effect and can be skipped
                return;
            }

            // PowerPC uses 'mr' (move register) which is actually 'or rA, rS, rS'
            // Just call emitIns_R_R to emit the move
            emitIns_R_R(ins, attr, dstReg, srcReg, opt);
     break;

 case INS_fmr:
     assert(insOptsNone(opt));

     if (IsRedundantMov(ins, size, dstReg, srcReg, canSkip))
            {
                // These instructions have no side effect and can be skipped
                return;
            }

            // PowerPC uses 'fmr' (floating move register)
            // Just call emitIns_R_R to emit the move
            emitIns_R_R(ins, attr, dstReg, srcReg, opt);
     break;
     
 default:
     printf("DEBUG: emitIns_Mov - unhandled instruction %d\n", ins);
     assert(!"Unhandled move instruction");
    }
}

/*****************************************************************************
 *
 *  Add a call instruction (direct or indirect).
 *      argSize<0 means that the caller will pop the arguments
 *
 * The other arguments are interpreted depending on callType as shown:
 * Unless otherwise specified, ireg,xreg,xmul,disp should have default values.
 *
 * EC_FUNC_TOKEN       : addr is the method address
 * EC_FUNC_ADDR        : addr is the absolute address of the function
 *
 * If callType is one of these emitCallTypes, addr has to be NULL.
 * EC_INDIR_R          : "call ireg".
 *
 * For ARM xreg, xmul and disp are never used and should always be 0/REG_NA.
 *
 * noSafePoint - force not making this call a safe point in partially interruptible code
 *
 *  Please consult the "debugger team notification" comment in genFnProlog().
 */

/*****************************************************************************
 *
 *  Calculate the branch offset for a bl instruction.
 *  Returns the offset in instruction units (not bytes).
 *  Sets *outOfRange to true and returns 0 if the target exceeds the ±32MB bl limit;
 *  sets *outOfRange to false and returns the offset otherwise.
 */
int emitter::getBranchOffset(BYTE* dst, void* target, bool* outOfRange)
{
    assert(outOfRange != nullptr);

    // Calculate the byte offset from current instruction to target
    ssize_t byteOffset = (ssize_t)target - (ssize_t)dst;

    // Convert to instruction offset (PowerPC instructions are 4 bytes)
    ssize_t instrOffset = byteOffset >> 2;

    // Check if offset fits in 24 bits (signed)
    // Range: -8388608 to 8388607 (0x800000 to 0x7FFFFF)
    if (instrOffset >= -0x800000 && instrOffset <= 0x7FFFFF)
    {
        *outOfRange = false;
        return (int)instrOffset;
    }

    // Offset out of range
    *outOfRange = true;
    return 0;
}

void emitter::emitIns_Call(const EmitCallParams& params)
{
    /* Sanity check the arguments depending on callType */

    assert(params.callType < EC_COUNT);
    assert((params.callType != EC_FUNC_TOKEN) || (params.addr != nullptr && params.ireg == REG_NA));
    assert(params.callType != EC_INDIR_R || (params.addr == nullptr && params.ireg < REG_COUNT));

    // PPC64LE never uses xreg, xmul, disp
    assert(params.xreg == REG_NA && params.xmul == 0 && params.disp == 0);

    // Our stack level should be always greater than the bytes of arguments we push. Just
    // a sanity test.
    assert((unsigned)std::abs(params.argSize) <= codeGen->genStackLevel);

    // Trim out any callee-trashed registers from the live set.
    regMaskTP savedSet  = emitGetGCRegsSavedOrModified(params.methHnd);
    regMaskTP gcrefRegs = params.gcrefRegs & savedSet;
    regMaskTP byrefRegs = params.byrefRegs & savedSet;

#ifdef DEBUG
    if (EMIT_GC_VERBOSE)
    {
        printf("Call: GCvars=%s ", VarSetOps::ToString(m_compiler, params.ptrVars));
        dumpConvertedVarSet(m_compiler, params.ptrVars);
        printf(", gcrefRegs=");
        printRegMaskInt(gcrefRegs);
        emitDispRegSet(gcrefRegs);
        printf(", byrefRegs=");
        printRegMaskInt(byrefRegs);
        emitDispRegSet(byrefRegs);
        printf("\n");
    }
#endif

    /*
        We need to allocate the appropriate instruction descriptor based
        on whether this is a direct/indirect call, and whether we need to
        record an updated set of live GC variables.
     */
    instrDesc* id;

    assert(params.argSize % REGSIZE_BYTES == 0);
    int argCnt = (int)(params.argSize / (int)REGSIZE_BYTES);

    if (params.callType == EC_INDIR_R)
    {
        /* Indirect call, virtual calls */
        id = emitNewInstrCallInd(argCnt, 0 /* disp */, params.ptrVars, gcrefRegs, byrefRegs, params.retSize,
                                 params.secondRetSize, params.hasAsyncRet);
    }
    else
    {
        /* Helper/static/nonvirtual/function calls (direct or through handle),
           and calls to an absolute addr. */

        assert(params.callType == EC_FUNC_TOKEN);

        id = emitNewInstrCallDir(argCnt, params.ptrVars, gcrefRegs, byrefRegs, params.retSize, params.secondRetSize,
                                 params.hasAsyncRet);
    }

    /* Update the emitter's live GC ref sets */

    // If the method returns a GC ref, mark RBM_INTRET appropriately
    if (params.retSize == EA_GCREF)
    {
        gcrefRegs |= RBM_INTRET;
    }
    else if (params.retSize == EA_BYREF)
    {
        byrefRegs |= RBM_INTRET;
    }

    // If is a multi-register return method is called, mark RBM_INTRET_1 appropriately
    if (params.secondRetSize == EA_GCREF)
    {
        gcrefRegs |= RBM_INTRET_1;
    }
    else if (params.secondRetSize == EA_BYREF)
    {
        byrefRegs |= RBM_INTRET_1;
    }

    VarSetOps::Assign(m_compiler, emitThisGCrefVars, params.ptrVars);
    emitThisGCrefRegs = gcrefRegs;
    emitThisByrefRegs = byrefRegs;

    // for the purpose of GC safepointing tail-calls are not real calls
    id->idSetIsNoGC(params.isJump || params.noSafePoint || emitNoGChelper(params.methHnd));

    /* Set the instruction - special case jumping a function */
    instruction ins;

    /* Record the address: method, indirection, or funcptr */

    if (params.callType == EC_INDIR_R)
    {
        /* This is an indirect call (either a virtual call or func ptr call) */

        // PPC64LE uses:
        // - bctr for tail calls (branch to count register)
        // - bctrl for regular calls (branch to count register and link)
        // The target address is loaded into the count register (CTR) before the call
        if (params.isJump)
        {
            ins = INS_bctr; // Branch to count register (tail call)
        }
        else
        {
            ins = INS_bctrl; // Branch to count register and link (regular call)
        }

        id->idIns(ins);
        id->idSetIsCallRegPtr();

        assert(params.xreg == REG_NA);
    }
    else
    {
        /* This is a simple direct call: "call helper/method/addr" */

        assert(params.callType == EC_FUNC_TOKEN);

        assert(params.addr != NULL);

        // PPC64LE uses:
        // - b for tail calls (branch)
        // - bl for regular calls (branch and link)
        if (params.isJump)
        {
            ins = INS_b; // Branch for tail call
        }
        else
        {
            ins = INS_bl; // Branch and link for regular call
        }

        id->idIns(ins);

        id->idAddr()->iiaAddr = (BYTE*)params.addr;

        if (m_compiler->opts.compReloc)
        {
            id->idSetIsDspReloc();
        }
    }

#ifdef DEBUG
    if (EMIT_GC_VERBOSE)
    {
        if (id->idIsLargeCall())
        {
            printf("[%02u] Rec call GC vars = %s\n", id->idDebugOnlyInfo()->idNum,
                   VarSetOps::ToString(m_compiler, ((instrDescCGCA*)id)->idcGCvars));
        }
    }
#endif

    if (m_debugInfoSize > 0)
    {
        INDEBUG(id->idDebugOnlyInfo()->idCallSig = params.sigInfo);
        id->idDebugOnlyInfo()->idMemCookie = (size_t)params.methHnd; // method token
    }

#ifdef LATE_DISASM
    if (params.addr != nullptr)
    {
        codeGen->getDisAssembler().disSetMethod((size_t)params.addr, params.methHnd);
    }
#endif // LATE_DISASM

    appendToCurIG(id);
}

// emitIns_valid_imm_for_li: Check if immediate fits in li instruction
bool emitter::emitIns_valid_imm_for_li(ssize_t imm)
{
    // li can encode 16-bit signed immediate
    return (imm >= -32768 && imm <= 32767);
}

void emitter::emitIns_R_I(instruction ins,
                          emitAttr    attr,
                          regNumber   reg,
                          ssize_t     imm,
                          insOpts     opt,     /* = INS_OPTS_NONE */
                          insScalableOpts sopt /* = INS_SCALABLE_OPTS_NONE */
                              DEBUGARG(size_t targetHandle /* = 0 */) DEBUGARG(GenTreeFlags gtFlags /* = GTF_EMPTY */))
{
    // Use small descriptor for small constants, otherwise use emitNewInstrCns for large constants
    instrDesc* id;
    if (instrDesc::fitsInSmallCns(imm))
    {
        id = emitNewInstrSmall(attr);
        id->idSmallCns(imm);
    }
    else
    {
        id = emitNewInstrCns(attr, imm);
    }

    id->idIns(ins);
    id->idReg1(reg);
    
    // Set instruction format based on instruction type
    insFormat fmt = IF_NONE;
    switch (ins)
    {
        case INS_li:
            fmt = IF_RI_1A;  // li rD, imm16
            break;
        case INS_lis:
            fmt = IF_RI_1B;  // lis rD, imm16
            break;
        case INS_cmpwi:
        case INS_cmplwi:
        case INS_cmpldi:
            fmt = IF_RRI_1A; // cmp[l][w|d]i crD, rA, imm16
            break;
        case INS_ori:
        case INS_oris:
	case INS_andi:
        case INS_sldi:
	case INS_srdi:
	    // For ori/oris/sldi/srdi with same source and destination: ori rD, rD, imm
            id->idReg2(reg);  // Set both source and destination to same register
            fmt = IF_RI_1D;   // ori/oris/andi/sldi/srdi rD, rA, imm16
            break;
        default:
            fmt = IF_RI_1C;  // Generic register-immediate (addi, etc.)
            break;
    }
    id->idInsFmt(fmt);
    
    appendToCurIG(id);
}



 /*
 *  Add an instruction referencing two registers
 */

void emitter::emitIns_R_R(instruction     ins,
			  emitAttr        attr,
			  regNumber       reg1,
			  regNumber       reg2,
			  insOpts         opt /* = INS_OPTS_NONE */,
			  insScalableOpts sopt /* = INS_SCALABLE_OPTS_NONE */)
{
    // Note: For PPC64LE, we allow move instructions to be handled here
    // emitIns_Mov() will call this function after checking for redundant moves
    
    emitAttr  size     = EA_SIZE(attr);
    emitAttr  elemsize = EA_UNKNOWN;
    insFormat fmt      = IF_NONE;

    switch (ins)
    {
        case INS_mov:
            // Move register - mr rA, rS (actually or rA, rS, rS)
            fmt = IF_RR_1A;  // Will set proper format later
            break;
            
        case INS_fmr:
        case INS_fneg:
            // Floating-point move/negate register - fmr/fneg fD, fB
            assert(isFloatReg(reg1));
            assert(isFloatReg(reg2));
            fmt = IF_RR_1A;
            break;

        case INS_neg:
            // Negate integer register - neg rD, rA
            assert(isGeneralRegister(reg1));
            assert(isGeneralRegister(reg2));
            fmt = IF_RR_1A;
            break;
 
        case INS_frsp:
        case INS_fabs:
        case INS_fsqrt:
        case INS_fsqrts:
        case INS_frim:
        case INS_frip:
        case INS_friz:
        case INS_frin:
            // Floating-point unary operations - fD, fB
            assert(isFloatReg(reg1));
            assert(isFloatReg(reg2));
            fmt = IF_RR_1A;
            break;
            
        case INS_fcfid:
        case INS_fcfids:
        case INS_fcfidu:
        case INS_fcfidus:
            // Floating-point convert from integer doubleword
            // fcfid fD, fB - converts signed integer in FP reg to double
            // fcfids fD, fB - converts signed integer in FP reg to single
            // fcfidu fD, fB - converts unsigned integer in FP reg to double
            // fcfidus fD, fB - converts unsigned integer in FP reg to single
            assert(isFloatReg(reg1));
            assert(isFloatReg(reg2));
            fmt = IF_RR_1A;
            break;
            
        case INS_fctiwz:
        case INS_fctidz:
        case INS_fctiwuz:
        case INS_fctiduz:
            // Floating-point convert to integer word/doubleword with round toward zero
            // fctiwz fD, fB - converts double/single to signed 32-bit int
            // fctidz fD, fB - converts double/single to signed 64-bit int
            // fctiwuz fD, fB - converts double/single to unsigned 32-bit int
            // fctiduz fD, fB - converts double/single to unsigned 64-bit int
            assert(isFloatReg(reg1));
            assert(isFloatReg(reg2));
            fmt = IF_RR_1A;
            break;

        case INS_extsb:
	    // Extend Sign Byte - extsb rA, rS
            // Sign-extends an 8-bit value to 64-bit
	    assert(isGeneralRegister(reg1));
	    assert(isGeneralRegister(reg2));
	    fmt = IF_RR_1A;
	    break;

	case INS_extsh:
	    // Extend Sign Halfword - extsh rA, rS
	    // Sign-extends a 16-bit value to 64-bit
	    assert(isGeneralRegister(reg1));
	    assert(isGeneralRegister(reg2));
	    fmt = IF_RR_1A;
	    break;
		       
        case INS_extsw:
            // Extend Sign Word - extsw rA, rS
            // Sign-extends a 32-bit value to 64-bit
            assert(isGeneralRegister(reg1));
            assert(isGeneralRegister(reg2));
            fmt = IF_RR_1A;
            break;
 
  	case INS_fcmpu:
        case INS_fcmpo:
            // Floating-point comparison - fcmpu/fcmpo crD, fA, fB
            assert(isFloatReg(reg1));
            assert(isFloatReg(reg2));
            fmt = IF_CMP_2A;  // Floating-point comparison format
            break;	    
 	case INS_cmpd:
 	  	case INS_cmpw:
 	      case INS_cmpld:
 	      case INS_cmplw:
 	          // Signed and unsigned comparison instructions (X-form)
 	          fmt = IF_RR_2B;
 	          break;
            
 	default:
     	fmt = IF_RR_2A;
     	break;
    }

    // Create instruction descriptor AFTER the switch (like ARM64 does)
    instrDesc* id = emitNewInstr(attr);
    
    id->idIns(ins);
    
    id->idReg1(reg1);
    id->idReg2(reg2);
    // TODO TARGET_POWERPC64 - Not using Instruction Formats yet
    id->idInsFmt(fmt);
    
    dispIns(id);
    appendToCurIG(id);
}

/*****************************************************************************
 *
 *  Add an instruction referencing two registers and a constant.
 */

void emitter::emitIns_R_R_I(instruction ins,
                            emitAttr    attr,
                            regNumber   reg1,
                            regNumber   reg2,
                            ssize_t     imm,
                            insOpts     opt /* = INS_OPTS_NONE */)
{   
    // Debug: Print when we see negative offsets with r31
    if (reg2 == REG_R31 && imm < 0 && (ins == INS_stw || ins == INS_lwz))
    {
        printf("DEBUG: %s with negative offset %d from r31\n",
               ins == INS_stw ? "stw" : "lwz", (int)imm);
    }
    
    // Validate registers based on instruction type
    if (ins == INS_lfs || ins == INS_lfd || ins == INS_stfs || ins == INS_stfd)
    {
        assert(isFloatReg(reg1));
        assert(isGeneralRegister(reg2));
    }
    else
    {
        assert(isGeneralRegister(reg1));
        assert(isGeneralRegister(reg2));
    }

    // INS_lwa is a DS-form instruction requiring a 4-byte-aligned displacement.
    // When the offset is not aligned, fall back to INS_lwz (D-form) and track that
    // we must emit extsw afterward to restore sign-extension semantics.
    bool needExtsw = false;
    if (ins == INS_lwa && (imm & 0x3) != 0)
    {
        ins       = INS_lwz;
        needExtsw = true;
    }

    // Check if immediate fits in instruction encoding
    bool fitsInImmediate = false;
    
    if (ins == INS_ld || ins == INS_lwa || ins == INS_std)
    {
        // DS-form: 14-bit aligned (must be multiple of 4)
        fitsInImmediate = ((imm & 0x3) == 0) && (imm >= -32768) && (imm <= 32764);
    }
    else if (ins == INS_lwz || ins == INS_lbz || ins == INS_lhz || ins == INS_lha ||
             ins == INS_stw || ins == INS_stb || ins == INS_sth ||
             ins == INS_lfs || ins == INS_lfd || ins == INS_stfs || ins == INS_stfd)
    {
        // D-form load/store: 16-bit signed
        fitsInImmediate = (imm >= -32768) && (imm <= 32767);
    }
    else
    {
        // Other instructions (addi, ori, etc.): 16-bit signed
        fitsInImmediate = (imm >= -32768) && (imm <= 32767);
    }

    // If immediate doesn't fit, use a temporary register
    // IMPORTANT: Only do this for load/store instructions!
    bool isLoadStore = (ins == INS_ld || ins == INS_lwa || ins == INS_std ||
                        ins == INS_lwz || ins == INS_lbz || ins == INS_lhz || ins == INS_lha ||
                        ins == INS_stw || ins == INS_stb || ins == INS_sth ||
                        ins == INS_lfs || ins == INS_lfd || ins == INS_stfs || ins == INS_stfd);
    
    if (!fitsInImmediate && isLoadStore)
    {
        // stdu is an update instruction — the base register (rA) must stay as SP so that
        // SP gets updated.  Large stdu must be handled at the codegen level (genProlog),
        // not here.  Assert so callers don't silently get wrong code.
        assert(ins != INS_stdu);

        regNumber scratchReg = emitBuildLargeAddr(imm, reg2);
        emitIns_R_R_I(ins, attr, reg1, scratchReg, 0);
        if (needExtsw)
        {
            emitIns_R_R(INS_extsw, EA_8BYTE, reg1, reg1);
        }
        return;
    }

    instrDesc* id;
    if (instrDesc::fitsInSmallCns(imm))
    {
        id = emitNewInstrSmall(attr);
        id->idSmallCns(imm);
    }
    else
    {
        id = emitNewInstrCns(attr, imm);
    }

    id->idIns(ins);
    id->idReg1(reg1);
    id->idReg2(reg2);
    
    // Set instruction format based on instruction type
    insFormat fmt = IF_NONE;
    switch (ins)
    {
        case INS_ld:    fmt = IF_LS_2C; break;  // ld  rD, disp(rA)
        case INS_lwa:   fmt = IF_LS_2E; break;  // lwa rD, disp(rA)
        case INS_std:   fmt = IF_LS_2D; break;  // std rS, disp(rA)
        case INS_lwz:   fmt = IF_LS_2A; break;  // lwz rD, disp(rA)
        case INS_stw:   fmt = IF_LS_2B; break;  // stw rS, disp(rA)
        case INS_lfs:   fmt = IF_LS_2G; break;  // lfs fD, disp(rA)
        case INS_lfd:   fmt = IF_LS_2H; break;  // lfd fD, disp(rA)
        case INS_stfs:  fmt = IF_LS_2I; break;  // stfs fS, disp(rA)
        case INS_stfd:  fmt = IF_LS_2J; break;  // stfd fS, disp(rA)
        case INS_addi:  fmt = IF_RI_1C; break;  // addi rD, rA, imm16
        case INS_ori:   fmt = IF_RI_1D; break;  // ori rD, rA, imm16
        case INS_rotrd: fmt = IF_RI_1D; break;  // rotrd rD, rS, imm (rldicl-based)
        case INS_rotrw: fmt = IF_RI_1D; break;  // rotrw rD, rS, imm (rlwinm-based)
        default:        fmt = IF_LS_2A; break;  // Default to lwz format
    }
    
    id->idInsFmt(fmt);
    
    dispIns(id);
    appendToCurIG(id);

    // Emit extsw to sign-extend when we fell back from INS_lwa to INS_lwz.
    if (needExtsw)
    {
        emitIns_R_R(INS_extsw, EA_8BYTE, reg1, reg1);
    }
}


/*****************************************************************************
 *
 *  Add an instruction referencing three registers (R1 = R2 op R3)
 *  Used for arithmetic and floating-point operations
 */

void emitter::emitIns_R_R_R(instruction ins,
                            emitAttr    attr,
                            regNumber   reg1,
                            regNumber   reg2,
                            regNumber   reg3,
                            insOpts     opt /* = INS_OPTS_NONE */)
{
    emitAttr size = EA_SIZE(attr);

    // Validate instruction and register types
    switch (ins)
    {
        // Floating-point arithmetic instructions (A-form)
        case INS_fadds:
        case INS_fadd:
        case INS_fsubs:
        case INS_fsub:
        case INS_fmuls:
        case INS_fmul:
        case INS_fdivs:
        case INS_fdiv:
            assert(isFloatReg(reg1));
            assert(isFloatReg(reg2));
            assert(isFloatReg(reg3));
            assert(size == EA_4BYTE || size == EA_8BYTE);
            break;

        // Integer arithmetic instructions (XO-form)
        case INS_add:
        case INS_subf:
        case INS_mulld:
        case INS_mullw:
        case INS_mulhdu:
        case INS_mulhd:
        case INS_mulhwu:
        case INS_mulhw:
        case INS_divd:
        case INS_divdu:
        case INS_divw:
        case INS_divwu:
            assert(isGeneralRegister(reg1));
            assert(isGeneralRegister(reg2));
            assert(isGeneralRegister(reg3));
            assert(size == EA_4BYTE || size == EA_8BYTE);
            break;
        // Logical/Bitwise instructions (X-form)
        case INS_and_ins:
        case INS_or_ins:
        case INS_xor_ins:
        case INS_nor:
        case INS_nand:
        case INS_andc:
        case INS_orc:
            assert(isGeneralRegister(reg1));
            assert(isGeneralRegister(reg2));
            assert(isGeneralRegister(reg3));
            assert(size == EA_4BYTE || size == EA_8BYTE);
            break;

	// Shift instructions (register-based)
	       case INS_sld:
	       case INS_srd:
	       case INS_srad:
	       case INS_slw:
	       case INS_srw:
	       case INS_sraw:
	       // Register rotate instructions (rldcl / rlwnm)
	       case INS_rldcl:
	       case INS_rlwnm:
	           assert(isGeneralRegister(reg1));
	           assert(isGeneralRegister(reg2));
	           assert(isGeneralRegister(reg3));
	           assert(size == EA_4BYTE || size == EA_8BYTE);
	           break;
	// Indexed Load/Store instructions (X-form) - Phase 4A
        case INS_lbzx:
        case INS_lhzx:
        case INS_lhax:
        case INS_lwzx:
        case INS_lwax:
        case INS_ldx:
        case INS_stbx:
        case INS_sthx:
        case INS_stwx:
        case INS_stdx:
            assert(isGeneralRegister(reg1));  // Data register
            assert(isGeneralRegister(reg2));  // Base address register
            assert(isGeneralRegister(reg3));  // Index register
            assert(size == EA_1BYTE || size == EA_2BYTE || size == EA_4BYTE || size == EA_8BYTE);
            break;

        // Indexed Floating-Point Load/Store (X-form) - Phase 4A
        case INS_lfsx:
        case INS_lfdx:
        case INS_stfsx:
        case INS_stfdx:
            assert(isFloatReg(reg1));         // FP data register
            assert(isGeneralRegister(reg2));  // Base address register
            assert(isGeneralRegister(reg3));  // Index register
            assert(size == EA_4BYTE || size == EA_8BYTE);
            break;

           
        default:
            NYI("emitIns_R_R_R - unsupported instruction");
            return;
    }

    // Create instruction descriptor
    instrDesc* id = emitNewInstr(attr);

    id->idIns(ins);
    id->idReg1(reg1);
    id->idReg2(reg2);
    id->idReg3(reg3);
    id->idInsOpt(opt);
    
    // Set instruction format based on instruction type
    insFormat fmt = IF_NONE;
    switch (ins)
{
    // Floating-point arithmetic (A-form)
    case INS_fadds:
    case INS_fadd:
    case INS_fsubs:
    case INS_fsub:
    case INS_fmuls:
    case INS_fmul:
    case INS_fdivs:
    case INS_fdiv:
        fmt = IF_RR_2A;  // Use RR_2A format for 3-register FP operations
        break;

    // Integer arithmetic (XO-form)
    case INS_add:
    case INS_subf:
    case INS_mulld:
    case INS_mullw:
    case INS_mulhdu:
    case INS_mulhd:
    case INS_mulhwu:
    case INS_mulhw:
    case INS_divd:
    case INS_divdu:
    case INS_divw:
    case INS_divwu:
        fmt = IF_RR_2A;  // Use RR_2A format for 3-register integer operations
        break;

    // Logical/Bitwise (X-form)
    case INS_and_ins:
    case INS_or_ins:
    case INS_xor_ins:
    case INS_nor:
    case INS_nand:
    case INS_andc:
    case INS_orc:
        fmt = IF_RR_2A;  // Use RR_2A format for 3-register logical operations
        break;
    // Shift instructions (X-form)
    case INS_sld:
    case INS_srd:
    case INS_srad:
    case INS_slw:
    case INS_srw:
    case INS_sraw:
    // Register rotate instructions (rldcl / rlwnm)
    case INS_rldcl:
    case INS_rlwnm:
        fmt = IF_RR_2A;
        break;
    // Indexed Load/Store (X-form) - Phase 4A
    case INS_lbzx:
    case INS_lhzx:
    case INS_lhax:
    case INS_lwzx:
    case INS_lwax:
    case INS_ldx:
    case INS_lfsx:
    case INS_lfdx:
    case INS_stbx:
    case INS_sthx:
    case INS_stwx:
    case INS_stdx:
    case INS_stfsx:
    case INS_stfdx:
        fmt = IF_RR_2A;  // Use same format as other 3-register operations
        break;
    default:
        	assert(!"Unexpected instruction in emitIns_R_R_R");
        	break;
	}

    id->idInsFmt(fmt);  // SET THE FORMAT!

    appendToCurIG(id);
}

void emitter::emitIns_R_AR(instruction ins, emitAttr attr, regNumber ireg, regNumber reg, int offs)
{
    // Load from address: ireg = [reg + offs]
    // This is used for loading from arbitrary memory locations (e.g., incoming parameter area)
    
    emitAttr size = EA_SIZE(attr);
    ssize_t imm = offs;
    insFormat fmt = IF_NONE;

    // INS_lwa is a DS-form instruction requiring a 4-byte-aligned displacement.
    // When the offset is not aligned, fall back to INS_lwz (D-form) and emit extsw after.
    bool needExtsw = false;
    if (ins == INS_lwa && (imm & 0x3) != 0)
    {
        ins       = INS_lwz;
        needExtsw = true;
    }

    /* Validate the instruction form and operand sizes */
    switch (ins)
    {
        case INS_lbz:
            assert(isGeneralRegister(ireg));
            assert(size == EA_1BYTE);
            fmt = IF_LS_2A;
            break;

        case INS_lhz:
            assert(isGeneralRegister(ireg));
            assert(size == EA_2BYTE);
            fmt = IF_LS_2A;
            break;

        case INS_lha:
            assert(isGeneralRegister(ireg));
            assert(size == EA_2BYTE);
            fmt = IF_LS_2A;
            break;

        case INS_lwz:
            assert(isGeneralRegister(ireg));
            assert(size == EA_4BYTE);
            fmt = IF_LS_2A;
            break;

        case INS_lwa:
            assert(isGeneralRegister(ireg));
            assert(size == EA_4BYTE);
            assert((imm & 0x3) == 0);
            fmt = IF_LS_2E;
            break;

        case INS_ld:
            assert(isGeneralRegister(ireg));
            assert(size == EA_8BYTE);
            assert((imm & 0x3) == 0);
            fmt = IF_LS_2C;
            break;

        case INS_lfs:
            assert(isFloatReg(ireg));
            assert(size == EA_4BYTE);
            fmt = IF_LS_2G;
            break;

        case INS_lfd:
            assert(isFloatReg(ireg));
            assert(size == EA_8BYTE);
            fmt = IF_LS_2H;
            break;

        default:
            NYI("emitIns_R_AR - unsupported instruction");
            return;
    }

    // Validate immediate range
    if ((ins == INS_lwa) || (ins == INS_ld))
    {
        // DS-form: displacement must be 4-byte aligned
        assert(imm >= -32768 && imm <= 32764);
        assert((imm & 0x3) == 0);
    }
    else
    {
        // D-form: 16-bit signed immediate
        assert(imm >= -32768 && imm <= 32767);
    }

    // Create instruction descriptor
    instrDesc* id = emitNewInstrCns(attr, imm);

    id->idIns(ins);
    id->idInsOpt(INS_OPTS_NONE);
    id->idReg1(ireg);
    id->idReg2(reg);
    id->idInsFmt(fmt);

    dispIns(id);
    appendToCurIG(id);

    // Emit extsw to sign-extend when we fell back from INS_lwa to INS_lwz.
    if (needExtsw)
    {
        emitIns_R_R(INS_extsw, EA_8BYTE, ireg, ireg);
    }
}

void emitter::emitIns_AR_R(instruction ins, emitAttr attr, regNumber ireg, regNumber reg, int offs)
{
    //TODO POWERPC64 vikas
    _ASSERTE(!"NYI POWERPC64");
}

/*****************************************************************************
 *
 *  Add an instruction with a register and constant data field handle (for PC-relative patching)
 */
void emitter::emitIns_R_C(instruction ins, emitAttr attr, regNumber reg, CORINFO_FIELD_HANDLE fldHnd, int offs)
{
    assert(ins == INS_lis);  // Only lis uses this for now
    assert(offs == 0);
    
    // Use emitNewInstrCns to allocate a large descriptor with idAddrUnion
    instrDesc* id = emitNewInstrCns(attr, 0);
    id->idIns(ins);
    id->idReg1(reg);
    id->idAddr()->iiaFieldHnd = fldHnd;
    id->idSetIsDspReloc();  // Mark for PC-relative relocation
    
    appendToCurIG(id);
}

/*****************************************************************************
 *
 *  Add an instruction with two registers and constant data field handle (for PC-relative patching)
 */
void emitter::emitIns_R_R_C(instruction ins, emitAttr attr, regNumber reg1, regNumber reg2, CORINFO_FIELD_HANDLE fldHnd, int offs)
{
    assert(ins == INS_addi);  // Only addi uses this for now
    assert(offs == 0);
    
    // Use emitNewInstrCns to allocate a large descriptor with idAddrUnion
    instrDesc* id = emitNewInstrCns(attr, 0);
    id->idIns(ins);
    id->idReg1(reg1);
    id->idReg2(reg2);
    id->idAddr()->iiaFieldHnd = fldHnd;
    id->idSetIsDspReloc();  // Mark for PC-relative relocation
    
    appendToCurIG(id);
}

void emitter::emitIns(instruction ins)
{
    instrDesc* id = emitNewInstr(EA_8BYTE);

    id->idIns(ins);
    
    // Set instruction format
    insFormat fmt = IF_NONE;
    switch (ins)
    {
        case INS_nop:
            fmt = IF_SR_1D;  // nop
            break;
        case INS_blr:
            fmt = IF_SR_1C;  // blr
            break;
        case INS_hwsync:
            fmt = IF_SR_1E;  // hwsync
            break;
        case INS_lwsync:
            fmt = IF_SR_1F;  // lwsync
            break;
        case INS_isync:
            fmt = IF_SR_1G;  // isync
            break;
        case INS_bcl:
            fmt = IF_BI_0;  // bcl 20, 31, $+4 (branch conditional)
            break;
        default:
            fmt = IF_NONE;
            break;
    }
    id->idInsFmt(fmt);

    appendToCurIG(id);
}

/*****************************************************************************
 *
 *  Add an instruction with a single immediate value.
 */

void emitter::emitIns_I(instruction ins, emitAttr attr, ssize_t imm)
{
	    _ASSERTE(!"NYI");
}

/*****************************************************************************
 *
 *  Add an instruction referencing a single register.
 */

void emitter::emitIns_R(instruction ins, emitAttr attr, regNumber reg, insOpts opt /* = INS_OPTS_NONE */)
{
    // For now, just create the instruction descriptor
    // We'll implement actual encoding later
    instrDesc* id = emitNewInstr(attr);
    id->idIns(ins);
    id->idReg1(reg);
    
    // Set instruction format based on instruction type
    insFormat fmt = IF_NONE;
    switch (ins)
    {
        case INS_mflr:
            fmt = IF_SR_1A;  // mflr rD
            break;
        case INS_mtlr:
            fmt = IF_SR_1B;  // mtlr rS
            break;
        case INS_blr:
            fmt = IF_SR_1C;  // blr
            break;
        default:
            fmt = IF_NONE;
            break;
    }
    id->idInsFmt(fmt);
    
    appendToCurIG(id);
}

/*****************************************************************************
 *
 *  Add an instruction referencing a register and a label (basic block).
 *  This is used for loading the address of a label into a register,
 *  particularly for EH catch return scenarios.
 *
 *  For PowerPC64, we emit a sequence of instructions to load the label address:
 *    bcl 20, 31, $+4      # Branch and link to next instruction (gets PC into LR)
 *    mflr reg             # Move LR to target register
 *    addi reg, reg, offset # Add offset to reach target label (computed at emit time)
 */

//------------------------------------------------------------------------
// emitIns_R_AI: Emit a PC-relative address load for a relocatable constant.
//
// On PPC64LE, relocatable addresses (method/type/field handles embedded as
// CNS_INT constants) cannot be encoded as plain immediates — they require
// OS-level relocation fixups.  The canonical two-instruction sequence is:
//
//   lis  reg, addr@ha          ; load bits 47:16 (sign-adjusted high part)
//   addi reg, reg, addr@l      ; add low 16 bits
//
// Both instructions are stored as instrDescCns records with idSetIsDspReloc()
// so that the code manager can patch them at load time.
//
// Arguments:
//   ins  - must be INS_lis (the high-part loader)
//   attr - emitAttr (EA_HANDLE_CNS_RELOC or EA_8BYTE with reloc flag set)
//   ireg - destination integer register
//   addr - the relocatable address value
//
void emitter::emitIns_R_AI(instruction  ins,
                            emitAttr     attr,
                            regNumber    ireg,
                            ssize_t      addr
                            DEBUGARG(size_t    targetHandle)
                            DEBUGARG(GenTreeFlags gtFlags))
{
    assert(EA_IS_RELOC(attr));
    assert(genIsValidIntReg(ireg));

    // Instruction 1: lis ireg, addr@ha
    // Stored as a large instrDescCns so the patcher can update the 16-bit
    // immediate field when the final address is known.
    {
        instrDesc* id = emitNewInstrCns(attr, (ssize_t)((uintptr_t)addr >> 16));
        id->idIns(INS_lis);
        id->idReg1(ireg);
        id->idAddr()->iiaAddr = (BYTE*)addr;
        id->idSetIsDspReloc();
#ifdef DEBUG
        id->idDebugOnlyInfo()->idMemCookie = targetHandle;
        id->idDebugOnlyInfo()->idFlags     = gtFlags;
#endif
        appendToCurIG(id);
    }

    // Instruction 2: addi ireg, ireg, addr@l
    {
        instrDesc* id = emitNewInstrCns(attr, (ssize_t)((uintptr_t)addr & 0xffff));
        id->idIns(INS_addi);
        id->idReg1(ireg);
        id->idReg2(ireg);
        id->idAddr()->iiaAddr = (BYTE*)addr;
        id->idSetIsDspReloc();
#ifdef DEBUG
        id->idDebugOnlyInfo()->idMemCookie = targetHandle;
        id->idDebugOnlyInfo()->idFlags     = gtFlags;
#endif
        appendToCurIG(id);
    }
}

void emitter::emitIns_R_L(instruction ins, emitAttr attr, BasicBlock* dst, regNumber reg, bool needLargeRange)
{
    assert(dst->HasFlag(BBF_HAS_LABEL));

    // Step 1: Emit bcl 20, 31, $+4 to get current PC into LR.
    emitIns(INS_bcl);

    // Step 2: Emit mflr to move LR to the target register.
    emitIns_R(INS_mflr, attr, reg);

    if (needLargeRange)
    {
        // Long-range path (IF_RI_1E): bcl / mflr / addis / addi
        // -------------------------------------------------------
        // The target may be more than ±32KB away, so we need a full
        // 32-bit PC-relative adjustment using the PPC64 @ha/@l split.
        //
        // Step 3a: Emit addis placeholder (high part, @ha).
        // The actual immediate is back-patched at output time (emitOutputInstr),
        // which overwrites dstRW-4 when the addi descriptor is processed.
        // We emit it as a plain instrDesc so emitCurIGsize advances by 4
        // before the instrDescJmp records its own byte offset.
        {
            instrDesc* idHi = emitNewInstr(EA_4BYTE);
            idHi->idIns(INS_addis);
            idHi->idReg1(reg);
            idHi->idReg2(reg);
            idHi->idInsFmt(IF_RI_1B);
            appendToCurIG(idHi);
        }

        // Step 3b: Emit addi instrDescJmp with label reference (IF_RI_1E).
        instrDescJmp* id = emitNewInstrJmp();
        id->idOpSize(EA_PTRSIZE);
        id->idIns(INS_addi);
        id->idReg1(reg);
        id->idReg2(reg);
        id->idInsFmt(IF_RI_1E);   // ← long-range marker
        id->idjShort    = false;
        id->idAddr()->iiaBBlabel = dst;
        id->idjKeepLong = m_compiler->fgInDifferentRegions(m_compiler->compCurBB, dst);

#ifdef DEBUG
        if (m_compiler->compCurBB->KindIs(BBJ_EHCATCHRET))
            id->idDebugOnlyInfo()->idCatchRet = true;
#endif

        id->idjIG   = emitCurIG;
        id->idjOffs = emitCurIGsize;
        id->idjNext      = emitCurIGjmpList;
        emitCurIGjmpList = id;
        appendToCurIG(id);
    }
    else
    {
        // Short path (IF_RI_1C): bcl / mflr / addi
        // -----------------------------------------
        // The target is known to be within ±32KB (e.g. the pending call
        // label placed immediately after the following call instruction).
        // A single 16-bit addi immediate is sufficient.

        instrDescJmp* id = emitNewInstrJmp();
        id->idOpSize(EA_PTRSIZE);
        id->idIns(INS_addi);
        id->idReg1(reg);
        id->idReg2(reg);
        id->idInsFmt(IF_RI_1C);   // ← short marker
        id->idjShort    = false;
        id->idAddr()->iiaBBlabel = dst;
        id->idjKeepLong = m_compiler->fgInDifferentRegions(m_compiler->compCurBB, dst);

#ifdef DEBUG
        if (m_compiler->compCurBB->KindIs(BBJ_EHCATCHRET))
            id->idDebugOnlyInfo()->idCatchRet = true;
#endif

        id->idjIG   = emitCurIG;
        id->idjOffs = emitCurIGsize;
        id->idjNext      = emitCurIGjmpList;
        emitCurIGjmpList = id;
        appendToCurIG(id);
    }
}

// clang-format off
/*static*/ const BYTE CodeGenInterface::instInfo[] =
{
	    #define INST(id, nm, info, fmt, e1) info,
	    #include "instrs.h"
};
// clang-format on



//------------------------------------------------------------------------
// emitInsIsCompare: Returns true if the instruction is some kind of compare or test instruction.
//
bool emitter::emitInsIsCompare(instruction ins)
{
    //TODO POWERPC64 vikas JK
    //_ASSERTE(!"NYI POWERPC64");
    return false;
}

//------------------------------------------------------------------------
// emitInsIsLoad: Returns true if the instruction is some kind of load instruction.
//
bool emitter::emitInsIsLoad(instruction ins)
{
    switch (ins)
    {
        case INS_lbz:
        case INS_lhz:
        case INS_lha:
        case INS_lwz:
        case INS_lwa:
        case INS_ld:
        case INS_lfs:
        case INS_lfd:
        case INS_lbzx:
        case INS_lhzx:
        case INS_lhax:
        case INS_lwzx:
        case INS_lwax:
        case INS_ldx:
        case INS_lfsx:
        case INS_lfdx:
            return true;
        default:
            return false;
    }
}

//------------------------------------------------------------------------
// emitInsIsStore: Returns true if the instruction is some kind of store instruction.
//
bool emitter::emitInsIsStore(instruction ins)
{
    switch (ins)
    {
        case INS_stb:
        case INS_sth:
        case INS_stw:
        case INS_std:
        case INS_stdu:
        case INS_stfs:
        case INS_stfd:
        case INS_stbx:
        case INS_sthx:
        case INS_stwx:
        case INS_stdx:
        case INS_stfsx:
        case INS_stfdx:
            return true;
        default:
            return false;
    }
}

//------------------------------------------------------------------------
// ins_IndexedFormOf: Map a D-form (displacement) load/store instruction to
//                   its X-form (indexed, base+index) counterpart.
//
static instruction ins_IndexedFormOf(instruction ins)
{
    switch (ins)
    {
        case INS_lbz:  return INS_lbzx;
        case INS_lhz:  return INS_lhzx;
        case INS_lha:  return INS_lhax;
        case INS_lwz:  return INS_lwzx;
        case INS_lwa:  return INS_lwax;
        case INS_ld:   return INS_ldx;
        case INS_lfs:  return INS_lfsx;
        case INS_lfd:  return INS_lfdx;
        case INS_stb:  return INS_stbx;
        case INS_sth:  return INS_sthx;
        case INS_stw:  return INS_stwx;
        case INS_std:  return INS_stdx;
        case INS_stfs: return INS_stfsx;
        case INS_stfd: return INS_stfdx;
        default:
            assert(!"ins_IndexedFormOf: unsupported instruction");
            return ins;
    }
}

//------------------------------------------------------------------------
// emitInsIsLoadOrStore: Returns true if the instruction is a load or store instruction.
//
bool emitter::emitInsIsLoadOrStore(instruction ins)
{
	switch (ins)
    {
        // Load instructions
        case INS_lbz:   // Load Byte and Zero
        case INS_lhz:   // Load Halfword and Zero
        case INS_lha:   // Load Halfword Algebraic
        case INS_lwz:   // Load Word and Zero
        case INS_lwa:   // Load Word Algebraic
        case INS_ld:    // Load Doubleword
        case INS_lfs:   // Load Floating-Point Single
        case INS_lfd:   // Load Floating-Point Double

        // Store instructions
        case INS_stb:   // Store Byte
        case INS_sth:   // Store Halfword
        case INS_stw:   // Store Word
        case INS_std:   // Store Doubleword
        case INS_stdu:  // Store Doubleword with Update
        case INS_stfs:  // Store Floating-Point Single
        case INS_stfd:  // Store Floating-Point Double
            return true;

        default:
            return false;
    }
}
/*****************************************************************************
 *
 *  Record that a jump instruction uses the short encoding
 *
 */
void emitter::emitSetShortJump(instrDescJmp* id)
{
    // All PPC64LE branch instructions are fixed 4 bytes; there is no short/long distinction.
    // This is only called for jumps that branch back a fixed instruction count (prolog loops).
    // Such jumps are placed on emitFixedSizeJumpList (prolog/epilog IGs), which asserts idjShort.
    id->idjShort = true;
}

void emitter::emitInsLoadStoreOp(instruction ins, emitAttr attr, regNumber dataReg, GenTreeIndir* indir)
{
    GenTree* addr = indir->Addr();

    if (addr->isContained())
    {
        assert(addr->OperIs(GT_LCL_ADDR, GT_LEA));

        int   offset = 0;
        DWORD lsl    = 0;

        if (addr->OperGet() == GT_LEA)
        {
            offset = addr->AsAddrMode()->Offset();
            if (addr->AsAddrMode()->gtScale > 0)
            {
                assert(isPow2(addr->AsAddrMode()->gtScale));
                minipal_bit_scan_forward(&lsl, addr->AsAddrMode()->gtScale);
            }
        }

        GenTree* memBase = indir->Base();

        if (indir->HasIndex())
        {
            GenTree* index = indir->Index();

            if (offset != 0)
            {
                regNumber tmpReg = codeGen->internalRegisters.GetSingle(indir);

                emitAttr addType = varTypeIsGC(memBase) ? EA_BYREF : EA_PTRSIZE;

                if (lsl > 0)
                {
                    // tmpReg = base + index*scale
                    emitIns_R_R_I(INS_sldi, addType, tmpReg, index->GetRegNum(), lsl);
                    emitIns_R_R_R(INS_add, addType, tmpReg, memBase->GetRegNum(), tmpReg);
                }
                else
                {
                    // tmpReg = base + index
                    emitIns_R_R_R(INS_add, addType, tmpReg, memBase->GetRegNum(), index->GetRegNum());
                }

                noway_assert(emitInsIsLoad(ins) || (tmpReg != dataReg));

                // load/store dataReg from/to [tmpReg + offset]
                // emitIns_R_R_I handles large offsets internally via its fallback path
                emitIns_R_R_I(ins, attr, dataReg, tmpReg, offset);
            }
            else // offset == 0
            {
                if (lsl > 0)
                {
                    // tmpReg = index << lsl, then indexed load/store: ins dataReg, base, tmpReg
                    regNumber tmpReg  = codeGen->internalRegisters.GetSingle(indir);
                    emitAttr  addType = varTypeIsGC(memBase) ? EA_BYREF : EA_PTRSIZE;
                    emitIns_R_R_I(INS_sldi, addType, tmpReg, index->GetRegNum(), lsl);

                    instruction insX = ins_IndexedFormOf(ins);
                    emitIns_R_R_R(insX, attr, dataReg, memBase->GetRegNum(), tmpReg);
                }
                else
                {
                    // load/store dataReg from/to [base + index]
                    instruction insX = ins_IndexedFormOf(ins);
                    emitIns_R_R_R(insX, attr, dataReg, memBase->GetRegNum(), index->GetRegNum());
                }
            }
        }
        else // no index register
        {
            if (addr->OperIs(GT_LCL_ADDR))
            {
                GenTreeLclVarCommon* varNode = addr->AsLclVarCommon();
                unsigned             lclNum  = varNode->GetLclNum();
                unsigned             lclOffs = varNode->GetLclOffs();
                if (emitInsIsStore(ins))
                {
                    emitIns_S_R(ins, attr, dataReg, lclNum, lclOffs);
                }
                else
                {
                    emitIns_R_S(ins, attr, dataReg, lclNum, lclOffs);
                }
            }
            else
            {
                if ((offset >= -32768) && (offset <= 32764))
                {
                    // Small offset: direct D-form / DS-form instruction
                    emitIns_R_R_I(ins, attr, dataReg, memBase->GetRegNum(), offset);
                }
                else
                {
                    // Large offset: use pre-allocated internal register as scratch so we
                    // never clobber an arbitrary caller-saved register.
                    regNumber tmpReg = codeGen->internalRegisters.GetSingle(indir);

                    // tmpReg = offset@ha (high-adjusted upper 16 bits)
                    ssize_t offHa = (ssize_t)(((offset + 0x8000) >> 16) & 0xFFFF);
                    ssize_t offLo = (ssize_t)(offset & 0xFFFF);
                    emitIns_R_I(INS_lis, EA_PTRSIZE, tmpReg, offHa);
                    if (offLo != 0)
                    {
                        emitIns_R_R_I(INS_ori, EA_PTRSIZE, tmpReg, tmpReg, offLo);
                    }

                    // tmpReg = memBase + tmpReg
                    emitIns_R_R_R(INS_add, EA_PTRSIZE, tmpReg, memBase->GetRegNum(), tmpReg);

                    // load/store dataReg from/to [tmpReg + 0]
                    emitIns_R_R_I(ins, attr, dataReg, tmpReg, 0);
                }
            }
        }
    }
    else // addr is not contained, so it was evaluated into a register
    {
#ifdef DEBUG
        if (addr->OperIs(GT_LCL_ADDR))
        {
            // If the local var is a gcref or byref, the local var better be untracked, because we have
            // no logic here to track local variable lifetime changes, like we do in the contained case
            // above. E.g., for a `std r0,[r1]` for byref `r1` to local `V01`, we won't store the local
            // `V01` and so the emitter can't update the GC lifetime for `V01` if this is a variable birth.
            LclVarDsc* varDsc = m_compiler->lvaGetDesc(addr->AsLclVarCommon());
            assert(!varDsc->lvTracked);
        }
#endif // DEBUG

        // load/store dataReg from/to [addrReg + 0]
        emitIns_R_R_I(ins, attr, dataReg, addr->GetRegNum(), 0);
    }
}

/*****************************************************************************
 *
 *  Output a call (bl / bctrl) or tail call (bctr) instruction and record the
 *  GC information associated with it. The 4-byte instruction is written at 'dst';
 *  returns the number of bytes written.
 */
unsigned emitter::emitOutputCall(BYTE* dst, instrDesc* id)
{
    const unsigned char callInstrSize = sizeof(uint32_t); // 4 bytes
    regMaskTP           gcrefRegs;
    regMaskTP           byrefRegs;

    VARSET_TP GCvars(VarSetOps::UninitVal());

    // Is this a "fat" call descriptor?
    if (id->idIsLargeCall())
    {
        instrDescCGCA* idCall = (instrDescCGCA*)id;
        gcrefRegs             = idCall->idcGcrefRegs;
        byrefRegs             = idCall->idcByrefRegs;
        VarSetOps::Assign(m_compiler, GCvars, idCall->idcGCvars);
    }
    else
    {
        assert(!id->idIsLargeDsp());
        assert(!id->idIsLargeCns());

        gcrefRegs = emitDecodeCallGCregs(id);
        byrefRegs = 0;
        VarSetOps::AssignNoCopy(m_compiler, GCvars, VarSetOps::MakeEmpty(m_compiler));
    }

    /* We update the GC info before the call as the variables cannot be
       used by the call. Killing variables before the call helps with
       boundary conditions if the call is CORINFO_HELP_THROW - see bug 50029.
       If we ever track aliased variables (which could be used by the
       call), we would have to keep them alive past the call. */

    emitUpdateLiveGCvars(GCvars, dst);

#ifdef DEBUG
    // Output any delta in GC variable info, corresponding to the before-call GC var updates done above.
    if (EMIT_GC_VERBOSE || m_compiler->opts.disasmWithGC)
    {
        emitDispGCVarDelta();
    }
#endif // DEBUG

    // Now output the call instruction
    BYTE* dstRW = dst + writeableOffset;
    switch (id->idIns())
    {
        case INS_bctr:
            // bctr - Branch to Count Register (tail call)
            ppc_bcctr(dstRW, 20, 0);
            break;

        case INS_bctrl:
            // bctrl - Branch to Count Register and Link
            ppc_bcctrl(dstRW, 20, 0);
            break;

        case INS_bl:
        {
            // bl - Branch and Link (direct call within +/-32MB)
            void* target = (void*)id->idAddr()->iiaAddr;
            bool  outOfRange;
            int   offset = getBranchOffset(dst, target, &outOfRange);

            // genCallInstruction always emits a trampoline for out-of-range targets,
            // so INS_bl should never be emitted for a target beyond +/-32MB.
            assert(!outOfRange && "bl offset out of range - should use trampoline");

            ppc_bl(dstRW, offset);
            break;
        }

        default:
            unreached();
    }
    dst += callInstrSize;

    // If the method returns a GC ref, mark INTRET (R3) appropriately.
    if (id->idGCref() == GCT_GCREF)
    {
        gcrefRegs |= RBM_INTRET;
    }
    else if (id->idGCref() == GCT_BYREF)
    {
        byrefRegs |= RBM_INTRET;
    }

    // If is a multi-register return method is called, mark INTRET_1 (R4) appropriately
    if (id->idIsLargeCall())
    {
        instrDescCGCA* idCall = (instrDescCGCA*)id;
        if (idCall->idSecondGCref() == GCT_GCREF)
        {
            gcrefRegs |= RBM_INTRET_1;
        }
        else if (idCall->idSecondGCref() == GCT_BYREF)
        {
            byrefRegs |= RBM_INTRET_1;
        }
    }

    // If the GC register set has changed, report the new set.
    if (gcrefRegs != emitThisGCrefRegs)
    {
        emitUpdateLiveGCregs(GCT_GCREF, gcrefRegs, dst);
    }
    // If the Byref register set has changed, report the new set.
    if (byrefRegs != emitThisByrefRegs)
    {
        emitUpdateLiveGCregs(GCT_BYREF, byrefRegs, dst);
    }

    // Some helper calls (and tail calls) are marked as not requiring GC info to be recorded.
    if (!id->idIsNoGC())
    {
        // As on ARM64/AMD64, we don't change the stack pointer to push/pop args, so we're not really
        // doing a "stack pop" here (note that "args" is 0), but we use this mechanism to record the
        // call for GC info purposes.
        emitStackPop(dst, /*isCall*/ true, callInstrSize, /*args*/ 0);

        // Do we need to record a call location for GC purposes?
        if (!emitFullGCinfo)
        {
            emitRecordGCcall(dst, callInstrSize);
        }
    }

    return callInstrSize;
}


/*****************************************************************************
 *
 *  Append the machine code corresponding to the given instruction descriptor
 *  to the code block at '*dp'; the base of the code block is 'bp', and 'ig'
 *  is the instruction group that contains the instruction. Updates '*dp' to
 *  point past the generated code, and returns the size of the instruction
 *  descriptor in bytes.
 */
size_t emitter::emitOutputInstr(insGroup* ig, instrDesc* id, BYTE** dp)
{
    BYTE* dst = *dp;
    BYTE* dstRW = dst + writeableOffset;
    
    instruction ins = id->idIns();

    switch (ins)
    {
       case INS_mov:
           // mr rA, rS - Move Register
           ppc_mr(dstRW, id->idReg1(), id->idReg2());
           break;

       case INS_fmr:
           // fmr fD, fB - Floating Move Register
           ppc_fmr(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fneg:
           // fneg fD, fB - Floating Negate
           ppc_fneg(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_neg:
           // neg rD, rA - Negate (two-register form; rB field unused)
           ppc_neg(dstRW, id->idReg1(), id->idReg2());
           break;

       case INS_frsp:
           // frsp fD, fB - Floating Round to Single Precision
           ppc_frsp(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fabs:
           // fabs fD, fB - Floating Absolute Value (works for both float and double)
           ppc_fabs(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fsqrt:
           // fsqrt fD, fB - Floating Square Root (double)
           ppc_fsqrt(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fsqrts:
           // fsqrts fD, fB - Floating Square Root (single)
           ppc_fsqrts(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_frim:
           // frim fD, fB - Floating Round toward -Infinity (floor)
           ppc_frim(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_frip:
           // frip fD, fB - Floating Round toward +Infinity (ceiling)
           ppc_frip(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_friz:
           // friz fD, fB - Floating Round toward Zero (truncate)
           ppc_friz(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_frin:
           // frin fD, fB - Floating Round to Nearest (round)
           ppc_frin(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fcfid:
           // fcfid fD, fB - Floating Convert From Integer Doubleword (signed to double)
           ppc_fcfid(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fcfids:
           // fcfids fD, fB - Floating Convert From Integer Doubleword Single (signed to single)
           ppc_fcfids(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fcfidu:
           // fcfidu fD, fB - Floating Convert From Integer Doubleword Unsigned (unsigned to double)
           ppc_fcfidu(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fcfidus:
           // fcfidus fD, fB - Floating Convert From Integer Doubleword Unsigned Single (unsigned to single)
           ppc_fcfidus(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fctiwz:
           // fctiwz fD, fB - Floating Convert To Integer Word with round toward Zero (to signed 32-bit)
           ppc_fctiwz(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fctidz:
           // fctidz fD, fB - Floating Convert To Integer Doubleword with round toward Zero (to signed 64-bit)
           ppc_fctidz(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fctiwuz:
           // fctiwuz fD, fB - Floating Convert To Integer Word Unsigned with round toward Zero (to unsigned 32-bit)
           ppc_fctiwuz(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fctiduz:
           // fctiduz fD, fB - Floating Convert To Integer Doubleword Unsigned with round toward Zero (to unsigned 64-bit)
           ppc_fctiduz(dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

	case INS_cntlzw:
	    // cntlzw rA, rS - Count Leading Zeros Word (32-bit)
	    // Result is the number of leading zeros in the low 32 bits of rS, placed in rA.
	    ppc_cntlzw(dstRW, id->idReg1(), id->idReg2());
	    break;

	case INS_cntlzd:
	    // cntlzd rA, rS - Count Leading Zeros Doubleword (64-bit)
	    // Result is the number of leading zeros in rS (64-bit), placed in rA.
	    ppc_cntlzd(dstRW, id->idReg1(), id->idReg2());
	    break;

	case INS_brw:
	    // brw rA, rS - Byte-Reverse Word (ISA 3.1)
	    // Reverses the byte order of the low 32 bits of rS, zero-extends into rA.
	    ppc_brw(dstRW, id->idReg1(), id->idReg2());
	    break;

	case INS_brd:
	    // brd rA, rS - Byte-Reverse Doubleword (ISA 3.1)
	    // Reverses the byte order of all 64 bits of rS into rA.
	    ppc_brd(dstRW, id->idReg1(), id->idReg2());
	    break;

	case INS_extsb:
	    // extsb rA, rS - Extend Sign Byte (sign-extend 8-bit to 64-bit)
	    ppc_extsb(dstRW, id->idReg1(), id->idReg2());
	    break;

	case INS_extsh:
	    // extsh rA, rS - Extend Sign Halfword (sign-extend 16-bit to 64-bit)
	    ppc_extsh(dstRW, id->idReg1(), id->idReg2());
	    break;

 	case INS_extsw:
           // extsw rA, rS - Extend Sign Word (sign-extend 32-bit to 64-bit)
           ppc_extsw(dstRW, id->idReg1(), id->idReg2());
           break;

       case INS_movi:
           abort();
           break;

       case INS_nop:
           ppc_nop (dstRW);
           break;

       case INS_trap:
           ppc_trap (dstRW);
           break;

       case INS_blr:
           ppc_blr (dstRW);
           break;

       case INS_hwsync:
           ppc_hwsync (dstRW);
           break;

       case INS_lwsync:
           ppc_lwsync (dstRW);
           break;

       case INS_isync:
           ppc_isync (dstRW);
           break;

       case INS_mflr:
           // mflr rD - Move from Link Register
           ppc_mflr (dstRW, id->idReg1());
           break;

       case INS_mtlr:
           // mtlr rS - Move to Link Register
           ppc_mtlr (dstRW, id->idReg1());
           break;

       case INS_mtctr:
           // mtctr rS - Move to Count Register
           ppc_mtctr (dstRW, id->idReg1());
           break;

       case INS_bctr:

       case INS_bctrl:

       case INS_bl:
           // Calls created by emitIns_Call carry GC liveness information that must be
           // recorded; bare bctr/bctrl emitted via emitIns() (e.g. switch jumps and
           // finally calls) do not.
           if (id->idIsCall())
           {
               dstRW += emitOutputCall(dst, id);
           }
           else if (ins == INS_bctr)
           {
               // bctr - Branch to Count Register (unconditional)
               ppc_bcctr (dstRW, 20, 0);
           }
           else
           {
               assert(ins == INS_bctrl);
               // bctrl - Branch to Count Register and Link
               ppc_bcctrl (dstRW, 20, 0);
           }
           break;
       case INS_addi:
            // addi rD, rA, SIMM
            if (id->idIsDspReloc())
            {
                // PC-relative patching for jump table address or method start
                CORINFO_FIELD_HANDLE fldHnd = id->idAddr()->iiaFieldHnd;
                
                // Get data offset (could be jump table or method start)
                int dataOffs = m_compiler->eeGetJitDataOffs(fldHnd);
                
                // Calculate current code offset
                size_t currentCodeOffset = dst - emitCodeBlock;
                
                // Calculate target offset in final layout
                // At runtime: code section [0..emitTotalCodeSize), data section [emitTotalCodeSize..)
                int64_t targetOffset;
                const unsigned FIRST_BB_SENTINEL = 0x0FFFFFFE;
                const unsigned METHOD_ENTRY_SENTINEL = 0x0FFFFFFD;
                if (dataOffs == -1 || dataOffs == (int)FIRST_BB_SENTINEL)
                {
                    // Special case: -1 or sentinel means fgFirstBB (first basic block)
                    // Jump table offsets are relative to fgFirstBB, not method start
                    insGroup* igFirst = (insGroup*)emitCodeGetCookie(m_compiler->fgFirstBB);
                    targetOffset = igFirst->igOffs;
                }
                else if (dataOffs == (int)METHOD_ENTRY_SENTINEL)
                {
                    // Method entry (start of the prolog) is at offset 0 of the code block.
                    targetOffset = 0;
                }
                else
                {
                    // Normal case: ask the emitter for the address the EE actually allocated for
                    // this data chunk (each chunk is placed at AlignUp(offset, chunk.alignment)).
                    targetOffset = emitDataOffsetToPtr(dataOffs) - emitCodeBlock;
                }
                
                // Calculate offset from bcl PC to target
                // For addi after lis: bcl at (currentCodeOffset - 12)
                // bcl instruction captured PC+4, which is at (currentCodeOffset - 12) + 4 = currentCodeOffset - 8
                int64_t offset = targetOffset - (currentCodeOffset - 8);
                
                // Extract low 16 bits for addi: offset@l
                int16_t offsetLo = (int16_t)(offset & 0xFFFF);
                
                // Use the target register as base (not R0 which would be treated as 0)
                regNumber targetReg = id->idReg1();
                ppc_addi(dstRW, targetReg, targetReg, offsetLo);
            }
            else if (addiClassifyInsDsc(id) == ADDI_DSC_JMP_LONG)
            {
                // Long-range emitIns_R_L path (IF_RI_1E): bcl / mflr / addis / addi.
                // The addis placeholder was emitted 4 bytes before this addi; patch it
                // and emit addi with the correct @ha/@l split for the full 32-bit delta.
                //
                // Layout (addi = current instruction at dst):
                //   bcl   @ addiOffs - 12  →  LR = addiOffs - 8  (bcl return address)
                //   mflr  @ addiOffs - 8
                //   addis @ addiOffs - 4   ← patched here
                //   addi  @ addiOffs       ← current
                instrDescJmp* jmp = (instrDescJmp*)id;

                BasicBlock* tgtBlock = jmp->idAddr()->iiaBBlabel;
                insGroup*   tgtIG    = (insGroup*)emitCodeGetCookie(tgtBlock);
                assert(tgtIG != nullptr);

                size_t  addiOffs = (size_t)(dst - emitCodeBlock);
                int64_t delta    = (int64_t)tgtIG->igOffs - (int64_t)(addiOffs - 8);

                // PPC64 @ha/@l split: addis loads bits[31:16] (sign-adjusted),
                // addi adds sign-extended bits[15:0].
                int16_t offsetHa = (int16_t)((delta + 0x8000) >> 16);
                int16_t offsetLo = (int16_t)(delta & 0xFFFF);

                regNumber targetReg = jmp->idReg1();

                BYTE* addisRW = dstRW - 4;
                ppc_addis(addisRW, targetReg, targetReg, offsetHa);
                ppc_addi (dstRW,   targetReg, targetReg, offsetLo);
            }
            else if (addiClassifyInsDsc(id) == ADDI_DSC_JMP)
            {
                // Short emitIns_R_L path (IF_RI_1C): bcl / mflr / addi.
                // The target is within ±32KB; a single 16-bit addi immediate suffices.
                //
                // Layout (addi = current instruction at dst):
                //   bcl  @ addiOffs - 8  →  LR = addiOffs - 4  (bcl return address)
                //   mflr @ addiOffs - 4
                //   addi @ addiOffs      ← current
                instrDescJmp* jmp = (instrDescJmp*)id;

                BasicBlock* tgtBlock = jmp->idAddr()->iiaBBlabel;
                insGroup*   tgtIG    = (insGroup*)emitCodeGetCookie(tgtBlock);
                assert(tgtIG != nullptr);

                size_t  addiOffs = (size_t)(dst - emitCodeBlock);
                // bcl return address = addiOffs - 4 (bcl is 2 insns back, captures PC+4)
                int64_t delta = (int64_t)tgtIG->igOffs - (int64_t)(addiOffs - 4);

                // Must fit in 16-bit signed immediate.
                assert((delta >= -0x8000) && (delta < 0x8000));

                regNumber targetReg = jmp->idReg1();
                ppc_addi(dstRW, targetReg, targetReg, (int16_t)delta);
            }
            else
            {
                ppc_addi(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
            }
            break;

       case INS_li:
           // li rD, value (pseudo-op: addi rD, 0, value)
           ppc_li (dstRW, id->idReg1(), emitGetInsSC(id));
           break;

       case INS_lis:
            // lis rD, value (pseudo-op: addis rD, 0, value)
            if (id->idIsDspReloc())
            {
                // PC-relative patching for jump table address or method start
                CORINFO_FIELD_HANDLE fldHnd = id->idAddr()->iiaFieldHnd;
                
                // Get data offset (could be jump table or method start)
                int dataOffs = m_compiler->eeGetJitDataOffs(fldHnd);
                
                // Calculate current code offset
                size_t currentCodeOffset = dst - emitCodeBlock;
                
                // Calculate target offset in final layout
                // At runtime: code section [0..emitTotalCodeSize), data section [emitTotalCodeSize..)
                int64_t targetOffset;
                const unsigned FIRST_BB_SENTINEL = 0x0FFFFFFE;
                const unsigned METHOD_ENTRY_SENTINEL = 0x0FFFFFFD;
                if (dataOffs == -1 || dataOffs == (int)FIRST_BB_SENTINEL)
                {
                    // Special case: -1 or sentinel means fgFirstBB (first basic block)
                    // Jump table offsets are relative to fgFirstBB, not method start
                    insGroup* igFirst = (insGroup*)emitCodeGetCookie(m_compiler->fgFirstBB);
                    targetOffset = igFirst->igOffs;
                }
                else if (dataOffs == (int)METHOD_ENTRY_SENTINEL)
                {
                    // Method entry (start of the prolog) is at offset 0 of the code block.
                    targetOffset = 0;
                }
                else
                {
                    // Normal case: ask the emitter for the address the EE actually allocated for
                    // this data chunk (each chunk is placed at AlignUp(offset, chunk.alignment)).
                    targetOffset = emitDataOffsetToPtr(dataOffs) - emitCodeBlock;
                }
                
                // Calculate offset from bcl PC to target
                // bcl instruction captured PC+4, which is at (currentCodeOffset - 8) + 4 = currentCodeOffset - 4
                int64_t offset = targetOffset - (currentCodeOffset - 4);
                
                // Extract high-adjusted 16 bits for lis: offset@ha
                int16_t offsetHa = (int16_t)((offset + 0x8000) >> 16);
                ppc_lis(dstRW, id->idReg1(), offsetHa);
            }
            else
            {
                ppc_lis(dstRW, id->idReg1(), emitGetInsSC(id));
            }
            break;

       case INS_ori:
           // ori rA, rS, UIMM
           ppc_ori (dstRW, id->idReg2(), id->idReg1(), emitGetInsSC(id));
           break;

       case INS_oris:
           // oris rA, rS, UIMM
           ppc_oris (dstRW, id->idReg2(), id->idReg1(), emitGetInsSC(id));
           break;

       case INS_andi:
           // andi. rA, rS, UIMM (AND Immediate with record bit)
           ppc_andi (dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;

       case INS_xori:
           // xori rA, rS, UIMM (XOR Immediate)
           ppc_xori (dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;	   

       case INS_sldi:
           // sldi rA, rS, n (pseudo-op: rldicr)
           ppc_sldi (dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;
       case INS_srdi:
           // srdi rA, rS, n (pseudo-op: rldicl)
           ppc_srdi (dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;
       case INS_rotrd:
           // rotrd rA, rS, n  — rotate right doubleword immediate (rldicl rA, rS, (64-n)&63, 0)
           ppc_rotrd(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;
       case INS_rotrw:
           // rotrw rA, rS, n  — rotate right word immediate (rlwinm rA, rS, (32-n)&31, 0, 31)
           ppc_rotrw(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;
       
        // Register-based shifts
	case INS_sld:
    	   ppc_sld(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

	case INS_srd:
           ppc_srd(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

	case INS_srad:
           ppc_srad(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

        case INS_slw:
    	   ppc_slw(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

	case INS_srw:
    	   ppc_srw(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
    	   break;

	case INS_sraw:
	    	   ppc_sraw(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
	    	   break;

	case INS_rldcl:
	          // rldcl rA, rS, rB, 0  — register-based ROR 64-bit
	          ppc_rldcl(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
	          break;

	case INS_rlwnm:
	          // rlwnm rA, rS, rB, 0, 31  — register-based ROR 32-bit
	          ppc_rlwnm(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
	          break;

	// Immediate-based shifts
	case INS_sradi:
    	   ppc_sradi(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
   	   break;

	case INS_slwi:
   	   ppc_slwi(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
   	   break;

	case INS_srwi:
    	   ppc_srwi(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
   	   break;

	case INS_srawi:
    	   ppc_srawi(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
           break;

       case INS_cmpw:
           // cmpw rA, rB  (signed 32-bit register compare)
           ppc_cmpw (dstRW, 0, id->idReg1(), id->idReg2());
           break;

       case INS_cmpd:
           // cmpd rA, rB  (signed 64-bit register compare)
           ppc_cmpd (dstRW, 0, id->idReg1(), id->idReg2());
           break;

       case INS_cmpwi:
           // cmpwi rA, SIMM  (signed 32-bit immediate compare)
           ppc_cmpwi (dstRW, 0, id->idReg1(), emitGetInsSC(id));
           break;

       case INS_cmpdi:
           // cmpdi rA, SIMM  (signed 64-bit immediate compare)
           ppc_cmpdi (dstRW, 0, id->idReg1(), emitGetInsSC(id));
           break;

       case INS_cmplw:
           // cmplw rA, rB  (unsigned 32-bit register compare)
           ppc_cmplw (dstRW, 0, id->idReg1(), id->idReg2());
           break;

       case INS_cmpld:
           // cmpld rA, rB  (unsigned 64-bit register compare)
           ppc_cmpld (dstRW, 0, id->idReg1(), id->idReg2());
           break;

       case INS_cmplwi:
           // cmplwi rA, UIMM  (unsigned 32-bit immediate compare)
           ppc_cmplwi (dstRW, 0, id->idReg1(), emitGetInsSC(id));
           break;

       case INS_cmpldi:
           // cmpldi rA, UIMM  (unsigned 64-bit immediate compare)
           ppc_cmpldi (dstRW, 0, id->idReg1(), emitGetInsSC(id));
           break;

       case INS_lbz:
           // lbz rD, d(rA) - Load Byte and Zero
           ppc_lbz (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_lhz:
           // lhz rD, d(rA) - Load Halfword and Zero
           ppc_lhz (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_lha:
           // lha rD, d(rA) - Load Halfword Algebraic
           ppc_lha (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_lwz:
           // lwz rD, d(rA) - Load Word and Zero
           ppc_lwz (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_lwa:
           // lwa rD, ds(rA) - Load Word Algebraic
           ppc_lwa (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_ld:
           // ld rD, ds(rA) - Load Doubleword
           ppc_ld (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_lfs:
           // lfs fD, d(rA) - Load Floating-Point Single
           ppc_lfs (dstRW, id->idReg1() - REG_F0, emitGetInsSC(id), id->idReg2());
           break;

       case INS_lfd:
           // lfd fD, d(rA) - Load Floating-Point Double
           ppc_lfd (dstRW, id->idReg1() - REG_F0, emitGetInsSC(id), id->idReg2());
           break;

       case INS_stfs:
           // stfs fS, d(rA) - Store Floating-Point Single
           ppc_stfs (dstRW, id->idReg1() - REG_F0, emitGetInsSC(id), id->idReg2());
           break;

       case INS_stfd:
           // stfd fS, d(rA) - Store Floating-Point Double
           ppc_stfd (dstRW, id->idReg1() - REG_F0, emitGetInsSC(id), id->idReg2());
           break;

       case INS_stb:
           // stb rS, d(rA) - Store Byte
           ppc_stb (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_sth:
           // sth rS, d(rA) - Store Halfword
           ppc_sth (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_stw:
           // stw rS, d(rA) - Store Word
           ppc_stw (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_std:
           // std rS, ds(rA) - Store Doubleword
           ppc_std (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;

       case INS_stdu:
           // stdu rS, ds(rA) - Store Doubleword with Update
           ppc_stdu (dstRW, id->idReg1(), emitGetInsSC(id), id->idReg2());
           break;
       case INS_b:
           // b target - Unconditional Branch (I-form: 24-bit LI field, word offset)
           {
               instrDescJmp* jmp  = (instrDescJmp*)id;
               // idjOffs holds the signed byte distance as a 30-bit unsigned bitfield.
               // Sign-extend to 32 bits, convert bytes→words, then mask to 24 bits so
               // the negative value cannot corrupt the opcode bits in ppc_b.
               int dist   = ((int)(jmp->idjOffs << 2)) >> 2; // sign-extend 30→32
               int li     = (dist / 4) & 0x00FFFFFF;         // 24-bit word offset
               ppc_b(dstRW, li);
           }
           break;

       case INS_beq:
           // beq target - Branch if Equal (B-form: 14-bit BD field, word offset)
           {
               instrDescJmp* jmp = (instrDescJmp*)id;
               int dist = ((int)(jmp->idjOffs << 2)) >> 2;
               int bd   = (dist / 4) & 0x00003FFF;           // 14-bit word offset
               ppc_bc(dstRW, PPC_BR_TRUE, PPC_BR_EQ, bd);
           }
           break;

       case INS_bne:
           // bne target - Branch if Not Equal
           {
               instrDescJmp* jmp = (instrDescJmp*)id;
               int dist = ((int)(jmp->idjOffs << 2)) >> 2;
               int bd   = (dist / 4) & 0x00003FFF;
               ppc_bc(dstRW, PPC_BR_FALSE, PPC_BR_EQ, bd);
           }
           break;

       case INS_blt:
           // blt target - Branch if Less Than
           {
               instrDescJmp* jmp = (instrDescJmp*)id;
               int dist = ((int)(jmp->idjOffs << 2)) >> 2;
               int bd   = (dist / 4) & 0x00003FFF;
               ppc_bc(dstRW, PPC_BR_TRUE, PPC_BR_LT, bd);
           }
           break;

       case INS_bge:
           // bge target - Branch if Greater Than or Equal
           {
               instrDescJmp* jmp = (instrDescJmp*)id;
               int dist = ((int)(jmp->idjOffs << 2)) >> 2;
               int bd   = (dist / 4) & 0x00003FFF;
               ppc_bc(dstRW, PPC_BR_FALSE, PPC_BR_LT, bd);
           }
           break;

       case INS_bgt:
           // bgt target - Branch if Greater Than
           {
               instrDescJmp* jmp = (instrDescJmp*)id;
               int dist = ((int)(jmp->idjOffs << 2)) >> 2;
               int bd   = (dist / 4) & 0x00003FFF;
               ppc_bc(dstRW, PPC_BR_TRUE, PPC_BR_GT, bd);
           }
           break;

       case INS_ble:
           // ble target - Branch if Less Than or Equal
           {
               instrDescJmp* jmp = (instrDescJmp*)id;
               int dist = ((int)(jmp->idjOffs << 2)) >> 2;
               int bd   = (dist / 4) & 0x00003FFF;
               ppc_bc(dstRW, PPC_BR_FALSE, PPC_BR_GT, bd);
           }
           break;

       case INS_bcl:
           // bcl BO, BI, target - Branch Conditional and Link
           // For PC-relative addressing, we use: bcl 20, 31, $+4
           // BO=20 (branch always), BI=31 (ignored), offset=1 (next instruction)
           ppc_bcl (dstRW, 20, 31, 1);
           break;

       case INS_bc_skip:
           // Long-branch trampoline first word: bc <inverted-cond>, $+8
           // BO is stored in idReg1, BI is stored in idReg2; BD is always 2 (word offset = +8 bytes).
           // This skips the unconditional "b target" that follows when the condition is NOT taken.
           ppc_bc(dstRW, (int)id->idReg1(), (int)id->idReg2(), 2);
           break;

       // Floating-point arithmetic instructions
       case INS_fadds:
           // fadds fD, fA, fB - Floating Add Single
           ppc_fadds (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fadd:
           // fadd fD, fA, fB - Floating Add Double
           ppc_fadd (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fsubs:
           // fsubs fD, fA, fB - Floating Subtract Single
           ppc_fsubs (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fsub:
           // fsub fD, fA, fB - Floating Subtract Double
           ppc_fsub (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fmuls:
           // fmuls fD, fA, fC - Floating Multiply Single
           ppc_fmuls (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fmul:
           // fmul fD, fA, fC - Floating Multiply Double
           ppc_fmul (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fdivs:
           // fdivs fD, fA, fB - Floating Divide Single
           ppc_fdivs (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

       case INS_fdiv:
           // fdiv fD, fA, fB - Floating Divide Double
           ppc_fdiv (dstRW, id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
           break;

	case INS_fcmpu:
           // fcmpu cr0, fA, fB - Floating Compare Unordered
           // Result goes to CR0 (crD = 0)
           ppc_fcmpu (dstRW, 0, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       case INS_fcmpo:
           // fcmpo cr0, fA, fB - Floating Compare Ordered
           // Result goes to CR0 (crD = 0)
           ppc_fcmpo (dstRW, 0, id->idReg1() - REG_F0, id->idReg2() - REG_F0);
           break;

       // Integer arithmetic instructions
       case INS_add:
           // add rD, rA, rB - Add
           ppc_add (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_subf:
           // subf rD, rA, rB - Subtract From (rD = rB - rA)
           ppc_subf (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_mulld:
           // mulld rD, rA, rB - Multiply Low Doubleword
           ppc_mulld (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_mullw:
           // mullw rD, rA, rB - Multiply Low Word
           ppc_mullw (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_mulhdu:
           // mulhdu rD, rA, rB - Multiply High Doubleword Unsigned
           // Returns bits [127:64] of rA * rB (both treated as unsigned 64-bit)
           ppc_mulhdu (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_mulhd:
           // mulhd rD, rA, rB - Multiply High Doubleword Signed
           // Returns bits [127:64] of rA * rB (both treated as signed 64-bit)
           ppc_mulhd (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_mulhwu:
           // mulhwu rD, rA, rB - Multiply High Word Unsigned
           // Returns bits [63:32] of rA[31:0] * rB[31:0] (unsigned 32-bit)
           ppc_mulhwu (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_mulhw:
           // mulhw rD, rA, rB - Multiply High Word Signed
           // Returns bits [63:32] of rA[31:0] * rB[31:0] (signed 32-bit)
           ppc_mulhw (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_divd:
           // divd rD, rA, rB - Divide Doubleword
           ppc_divd (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_divdu:
           // divdu rD, rA, rB - Divide Doubleword Unsigned
           ppc_divdu (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_divw:
           // divw rD, rA, rB - Divide Word
           ppc_divw (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_divwu:
           // divwu rD, rA, rB - Divide Word Unsigned
           ppc_divwu (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       // Logical/Bitwise instructions
       case INS_and_ins:
           // and rA, rS, rB - AND
           ppc_and (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_or_ins:
           // or rA, rS, rB - OR
           ppc_or (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_xor_ins:
           // xor rA, rS, rB - XOR
           ppc_xor (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_nor:
           // nor rA, rS, rB - NOR
           ppc_nor (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_nand:
           // nand rA, rS, rB - NAND
           ppc_nand (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_andc:
           // andc rA, rS, rB - AND with Complement
           ppc_andc (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

       case INS_orc:
           // orc rA, rS, rB - OR with Complement
           ppc_orc (dstRW, id->idReg1(), id->idReg2(), id->idReg3());
           break;

        case INS_lbzx:
            ppc_lbzx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_lhzx:
            ppc_lhzx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_lhax:
            ppc_lhax(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_lwzx:
            ppc_lwzx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_lwax:
            ppc_lwax(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_ldx:
            ppc_ldx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_lfsx:
            // FP load indexed: fD is a float reg, rA/rB are integer regs
            ppc_lfsx(dstRW, id->idReg1() - REG_F0, id->idReg2(), id->idReg3());
            break;

        case INS_lfdx:
            // FP load indexed: fD is a float reg, rA/rB are integer regs
            ppc_lfdx(dstRW, id->idReg1() - REG_F0, id->idReg2(), id->idReg3());
            break;

        case INS_stbx:
            ppc_stbx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_sthx:
            ppc_sthx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_stwx:
            ppc_stwx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_stdx:
            ppc_stdx(dstRW, id->idReg1(), id->idReg2(), id->idReg3());
            break;

        case INS_stfsx:
            // FP store indexed: fS is a float reg, rA/rB are integer regs
            ppc_stfsx(dstRW, id->idReg1() - REG_F0, id->idReg2(), id->idReg3());
            break;

        case INS_stfdx:
            // FP store indexed: fS is a float reg, rA/rB are integer regs
            ppc_stfdx(dstRW, id->idReg1() - REG_F0, id->idReg2(), id->idReg3());
            break;

       case INS_addis:
            // addis rD, rA, SIMM  (used as placeholder by emitIns_R_L; patched by INS_addi handler)
            // When emitted as a plain instrDesc (emitIns_R_L step 3), the immediate is 0 here;
            // the INS_addi case in emitOutputInstr overwrites these bytes with the real @ha value.
            ppc_addis(dstRW, id->idReg1(), id->idReg2(), emitGetInsSC(id));
            break;

       default:
            _ASSERTE(!"NYI");

    }

    dst = dstRW - writeableOffset;

   // Determine if any registers now hold GC refs, or whether a register that was overwritten held a GC ref.
   // We assume here that "id->idGCref()" is not GCT_NONE only if the instruction described by "id" writes a
   // GC ref to register "id->idReg1()".  (It may also be set for stores, but we ignore those cases here.)
   if (emitInsMayWriteToGCReg(ins)) // True if "ins" writes to a register that can hold a GC ref.
   {
       // idReg1 is the destination register for all of the instructions accepted above.
       if (id->idGCref() != GCT_NONE)
       {
           emitGCregLiveUpd(id->idGCref(), id->idReg1(), dst);
       }
       else
       {
           emitGCregDeadUpd(id->idReg1(), dst);
       }
   }

   // Now determine if the instruction has written to a (local variable) stack location, and either
   // written a GC ref or overwritten one.
   if (emitInsWritesToLclVarStackLoc(id))
   {
       int      varNum = id->idAddr()->iiaLclVar.lvaVarNum();
       unsigned ofs    = AlignDown(id->idAddr()->iiaLclVar.lvaOffset(), TARGET_POINTER_SIZE);
       bool     FPbased;
       int      adr = m_compiler->lvaFrameAddress(varNum, &FPbased);
       if (id->idGCref() != GCT_NONE)
       {
           emitGCvarLiveUpd(adr + ofs, varNum, id->idGCref(), dst DEBUG_ARG(varNum));
       }
       else
       {
           // If the type of the local is a gc ref type, update the liveness.
           var_types vt;
           if (varNum >= 0)
           {
               // "Regular" (non-spill-temp) local.
               vt = var_types(m_compiler->lvaTable[varNum].lvType);
           }
           else
           {
               TempDsc* tmpDsc = codeGen->regSet.tmpFindNum(varNum);
               vt              = tmpDsc->tdTempType();
           }
           if (vt == TYP_REF || vt == TYP_BYREF)
           {
               emitGCvarDeadUpd(adr + ofs, dst DEBUG_ARG(varNum));
           }
       }
   }
    *dp = dst;
    return emitSizeOfInsDsc(id);
}
#ifdef DEBUG
//------------------------------------------------------------------------
// emitDisInsName: Display the instruction name for the given instruction.
//
const char* emitter::emitDisInsName(code_t code, const BYTE* addr, instrDesc* id)
{
    instruction ins = id->idIns();
    
    switch (ins)
    {
        case INS_li:      return "li      ";
        case INS_lis:     return "lis     ";
        case INS_addis:   return "addis   ";
        case INS_ori:     return "ori     ";
        case INS_addi:    return "addi    ";
        case INS_mov:     return "mr      ";
        case INS_stw:     return "stw     ";
        case INS_lwz:     return "lwz     ";
        case INS_lwa:     return "lwa     ";
        case INS_std:     return "std     ";
        case INS_ld:      return "ld      ";
        case INS_stdu:    return "stdu    ";
        case INS_cmpw:    return "cmpw    ";
        case INS_cmpwi:   return "cmpwi   ";
        case INS_beq:     return "beq     ";
        case INS_bne:     return "bne     ";
        case INS_b:       return "b       ";
        case INS_bl:      return "bl      ";
        case INS_bcl:     return "bcl     ";
        case INS_bc_skip: return "bc_skip ";
        case INS_blr:     return "blr     ";
        case INS_mflr:    return "mflr    ";
        case INS_mtlr:    return "mtlr    ";
        case INS_nop:     return "nop     ";
        case INS_hwsync:  return "hwsync  ";
        case INS_lwsync:  return "lwsync  ";
        case INS_isync:   return "isync   ";
        case INS_sldi:    return "sldi    ";
	case INS_srdi:    return "srdi    ";
        case INS_oris:    return "oris    ";
	case INS_andi:    return "andi   ";
        case INS_extsb:   return "extsb   ";
        case INS_extsh:   return "extsh   ";
        case INS_extsw:   return "extsw   ";
        case INS_mtctr:   return "mtctr   ";
	case INS_bctrl:   return "bctrl   ";
	case INS_blt:     return "blt     ";
	case INS_add:     return "add     ";
	case INS_trap:    return "trap    ";
	case INS_movi:    return "movi    ";
	case INS_push:    return "push    ";
	case INS_pop:     return "pop     ";
	case INS_bctr:    return "bctr    ";
        case INS_sld:     return "sld     ";
	case INS_srd:     return "srd     ";
	case INS_srad:    return "srad    ";
	case INS_slw:     return "slw     ";
	case INS_srw:     return "srw     ";
	case INS_sraw:    return "sraw    ";
	case INS_sradi:   return "sradi   ";
	case INS_slwi:    return "slwi    ";
	case INS_srwi:    return "srwi    ";
	case INS_srawi:   return "srawi   ";
	case INS_rotrd:   return "rotrd   ";
	case INS_rotrw:   return "rotrw   ";
	case INS_rldcl:   return "rldcl   ";
	case INS_rlwnm:   return "rlwnm   ";
	case INS_cmpd:    return "cmpd    ";
	case INS_cmpdi:   return "cmpdi   ";
	case INS_cmplw:   return "cmplw   ";
	case INS_cmpld:   return "cmpld   ";
	case INS_cmplwi:  return "cmplwi  ";
	case INS_cmpldi:  return "cmpldi  ";
	case INS_lbz:     return "lbz     ";
	case INS_lhz:     return "lhz     ";
	case INS_lha:     return "lha     ";
	case INS_lfs:     return "lfs     ";
	case INS_lfd:     return "lfd     ";
        case INS_stfs:    return "stfs    ";
	case INS_stfd:    return "stfd    ";
	case INS_stb:     return "stb     ";
	case INS_sth:     return "sth     ";			
	case INS_bge:     return "bge     ";
	case INS_bgt:     return "bgt     ";
	case INS_ble:     return "ble     ";
	case INS_fadds:   return "fadds   ";
	case INS_fadd:    return "fadd    ";
	case INS_fsubs:   return "fsubs   ";
	case INS_fsub:    return "fsub    ";
	case INS_fmuls:   return "fmuls   ";
	case INS_fmul:    return "fmul    ";
	case INS_fdivs:   return "fdivs   ";
	case INS_fdiv:    return "fdiv    ";
	case INS_fmr:     return "fmr     ";
	case INS_fcmpu:   return "fcmpu   ";
	case INS_fcmpo:   return "fcmpo   ";
	case INS_frsp:    return "frsp    ";
	case INS_fabs:    return "fabs    ";
	case INS_fsqrt:   return "fsqrt   ";
	case INS_fsqrts:  return "fsqrts  ";
	case INS_frim:    return "frim    ";
	case INS_frip:    return "frip    ";
	case INS_friz:    return "friz    ";
	case INS_frin:    return "frin    ";
	case INS_fctiwz:  return "fctiwz  ";
	case INS_fctidz:  return "fctidz  ";
	case INS_fctiwuz: return "fctiwuz ";
	case INS_fctiduz: return "fctiduz ";
	case INS_fcfid:   return "fcfid   ";
	case INS_fcfids:  return "fcfids  ";
	case INS_fcfidu:  return "fcfidu  ";
	case INS_fcfidus: return "fcfidus ";
	case INS_subf:    return "subf    ";
	case INS_mulld:   return "mulld   ";
	case INS_mullw:   return "mullw   ";
	case INS_mulhdu:  return "mulhdu  ";
	case INS_mulhd:   return "mulhd   ";
	case INS_mulhwu:  return "mulhwu  ";
	case INS_mulhw:   return "mulhw   ";
	case INS_divd:    return "divd    ";
	case INS_divdu:   return "divdu   ";
	case INS_divw:    return "divw    ";
	case INS_divwu:   return "divwu   ";
	case INS_and_ins: return "and     ";
	case INS_or_ins:  return "or      ";
	case INS_xor_ins: return "xor     ";
	case INS_nor:     return "nor     ";
	case INS_nand:    return "nand    ";
	case INS_andc:    return "andc    ";
	case INS_orc:     return "orc     ";
	case INS_xori:    return "xori    ";
	case INS_cntlzw:  return "cntlzw  ";
	case INS_cntlzd:  return "cntlzd  ";
	case INS_brw:     return "brw     ";
	case INS_brd:     return "brd     ";
	case INS_xoris:   return "xoris   ";
	case INS_lbzx:   return "lbzx";
        case INS_lhzx:   return "lhzx";
        case INS_lhax:   return "lhax";
        case INS_lwzx:   return "lwzx";
        case INS_lwax:   return "lwax";
        case INS_ldx:    return "ldx";
        case INS_lfsx:   return "lfsx";
        case INS_lfdx:   return "lfdx";
        case INS_stbx:   return "stbx";
        case INS_sthx:   return "sthx";
        case INS_stwx:   return "stwx";
        case INS_stdx:   return "stdx";
        case INS_stfsx:  return "stfsx";
        case INS_stfdx:  return "stfdx";			  
        default:
            return "???     ";
    }
}
#endif // DEBUG

void emitter::emitIns_J(instruction ins, BasicBlock* dst, int instrCount)
{
    insFormat fmt = IF_NONE;

    if (dst != nullptr)
    {
        assert(dst->HasFlag(BBF_HAS_LABEL));
    }
    else
    {
        // When dst is NULL, instrCount must be provided for backward branches
        assert(instrCount != 0);
    }

    /* Figure out the encoding format of the instruction */
    switch (ins)
    {
        case INS_b:
        case INS_bl:
            // Unconditional branch - I-form (24-bit signed offset)
            // INS_b: branch, INS_bl: branch and link
            fmt = IF_NONE; // Will be updated when instruction formats are fully defined
            break;

        case INS_beq:
        case INS_bne:
        case INS_blt:
        case INS_bge:
        case INS_bgt:
        case INS_ble:
            // Conditional branches - B-form (14-bit signed offset)
            // For now, assume these may need to be long jumps
            fmt = IF_NONE; // Will be updated when instruction formats are fully defined
            break;

        default:
            unreached();
            break;
    }

    instrDescJmp* id = emitNewInstrJmp();

    // emitNewInstrJmp() sets the size (incorrectly) to EA_1BYTE
    // Override it to EA_PTRSIZE so the descriptor is not treated as small
    // This allows access to idAddr() which requires a large descriptor
    id->idOpSize(EA_PTRSIZE);

    id->idIns(ins);
    // TODO TARGET_POWERPC64 - Not using Instruction Formats yet
    //id->idInsFmt(fmt);
    id->idjShort = false;

    if (dst != nullptr)
    {
        id->idAddr()->iiaBBlabel = dst;

        // The target needs to be relocated if in different regions
        id->idjKeepLong = m_compiler->fgInDifferentRegions(m_compiler->compCurBB, dst);

#ifdef DEBUG
        if (m_compiler->opts.compLongAddress) // Force long branches
        {
            id->idjKeepLong = true;
        }
#endif // DEBUG
    }
    else
    {
        // Handle backward branch with instruction count (used in prolog for stack probing loop)
        // instrCount is negative, indicating how many instructions to branch back
        id->idAddr()->iiaSetInstrCount(instrCount);
        id->idjKeepLong = false;
        /* This jump must be short */
        emitSetShortJump(id);
        id->idSetIsBound();
    }

    /* Record the jump's IG and offset within it */
    id->idjIG   = emitCurIG;
    id->idjOffs = emitCurIGsize;

    /* Append this jump to this IG's jump list */
    id->idjNext      = emitCurIGjmpList;
    emitCurIGjmpList = id;

#if EMITTER_STATS
    emitTotalIGjmps++;
#endif

    //dispIns(id);
    appendToCurIG(id);
}

/*****************************************************************************
 *
 *  Emit a long conditional branch trampoline.
 *
 *  PowerPC B-form conditional branches only have a 14-bit signed offset (±32KB).
 *  For large methods the target can be farther away.  Instead of patching the
 *  emitter's jump-distance infrastructure (which assumes every instrDesc is
 *  exactly 4 bytes), we expand the conditional branch inline into two 4-byte
 *  instructions at code-generation time:
 *
 *      bc  <inverted-cond>, $+8   ; fall through (not-taken path)
 *      b   <dst>                  ; I-form unconditional, ±32MB range
 *
 *  The first word is emitted via INS_bc_skip (a regular instrDesc whose BO/BI
 *  are stored in idReg1/idReg2 and whose BD is hardcoded to 2 in emitOutputInstr).
 *  The second word uses the existing emitIns_J(INS_b, dst) path.
 */
void emitter::emitIns_J_cond_long(instruction condIns, BasicBlock* dst)
{
    assert(dst != nullptr);
    assert(dst->HasFlag(BBF_HAS_LABEL));

    // Derive the inverted branch's BO and BI from the original condition instruction.
    // PPC bc encoding: BO TRUE=12, BO FALSE=4; BI: EQ=2, LT=0, GT=1.
    int bo, bi;
    switch (condIns)
    {
        case INS_beq: bo = PPC_BR_FALSE; bi = PPC_BR_EQ; break; // inverted: bne
        case INS_bne: bo = PPC_BR_TRUE;  bi = PPC_BR_EQ; break; // inverted: beq
        case INS_blt: bo = PPC_BR_FALSE; bi = PPC_BR_LT; break; // inverted: bge
        case INS_bge: bo = PPC_BR_TRUE;  bi = PPC_BR_LT; break; // inverted: blt
        case INS_bgt: bo = PPC_BR_FALSE; bi = PPC_BR_GT; break; // inverted: ble
        case INS_ble: bo = PPC_BR_TRUE;  bi = PPC_BR_GT; break; // inverted: bgt
        default:
            unreached();
    }

    // Emit the inverted bc $+8 as a plain (non-jump-list) instrDesc.
    // BD=2 is hardcoded in emitOutputInstr for INS_bc_skip.
    instrDesc* id = emitNewInstr(EA_4BYTE);
    id->idIns(INS_bc_skip);
    id->idInsFmt(IF_BI_0);
    id->idReg1((regNumber)bo); // borrow register fields to carry BO
    id->idReg2((regNumber)bi); // and BI
    appendToCurIG(id);

    // Emit the unconditional I-form branch to the real target (±32MB).
    emitIns_J(INS_b, dst);
}

/*****************************************************************************
 *
 *  Display (optionally) the instruction encoding in hex
 */

void emitter::emitDispInsHex(instrDesc* id, BYTE* code, size_t sz)
{
    //_ASSERTE(!"NYI");
}

/*****************************************************************************
 *
 *  Wrapper for emitter::emitDispInsHelp() that handles special large jump
 *  pseudo-instruction.
 */

#ifdef DEBUG
void emitter::emitDispIns(
		    instrDesc* id, bool isNew, bool doffs, bool asmfm, unsigned offset, BYTE* pCode, size_t sz, insGroup* ig)
{
    if (!m_compiler->verbose)
        return;

    code_t code = 0;
    if (pCode != nullptr && sz == 4)
    {
        code = *((code_t*)pCode);
    }


    // Print offset/address
    if (doffs && pCode != nullptr)
    {
        // Print actual code address in hex
        printf("  %08X", (unsigned int)((uintptr_t)pCode & 0xFFFFFFFF));
    }
    else if (doffs)
    {
        // Print offset if we don't have code pointer yet
        printf("  %08X", offset);
    }
    else
    {
        printf("            ");
    }
    if (code != 0)
    {
        printf("  %08X", code);
    }
    else
    {
        printf("          ");
    }

    const char* insName = emitDisInsName(code, pCode, id);
    printf("  %s", insName);

    instruction ins = id->idIns();
    
    switch (ins)
    {
        case INS_li:
        case INS_lis:
            printf("r%d, %d", id->idReg1(), (int)emitGetInsSC(id));
            break;

        case INS_addis:
        case INS_ori:
        case INS_addi:
        case INS_oris:
	case INS_andi:
        case INS_sldi:
	case INS_srdi:
            printf("r%d, r%d, %d", id->idReg1(), id->idReg2(), (int)emitGetInsSC(id));
            break;
            
        case INS_mov:
        case INS_cmpw:
        case INS_cmplw:
        case INS_cmpld:
        case INS_extsb:
        case INS_extsh:
        case INS_extsw:
            printf("r%d, r%d", id->idReg1(), id->idReg2());
            break;
            
        case INS_stw:
        case INS_lwz:
        case INS_lwa:
        case INS_std:
        case INS_ld:
        case INS_stdu:
            printf("r%d, %d(r%d)", id->idReg1(), (int)emitGetInsSC(id), id->idReg2());
            break;
            
        case INS_cmpwi:
        case INS_cmplwi:
        case INS_cmpldi:
            printf("cr0, r%d, %d", id->idReg1(), (int)emitGetInsSC(id));
            break;
            
        case INS_beq:
        case INS_bne:
        case INS_b:
            if (id->idIsBound())
            {
                instrDescJmp* jmp = (instrDescJmp*)id;
                printf("%+d", (int)jmp->idjOffs);
            }
            else
            {
                printf("<unbound>");
            }
            break;
            
        case INS_mflr:
        case INS_mtlr:
            printf("r%d", id->idReg1());
            break;
            
        case INS_fadds:
        case INS_fsubs:
        case INS_fmuls:
        case INS_fdivs:
        case INS_fadd:
        case INS_fsub:
        case INS_fmul:
        case INS_fdiv:
            printf("f%d, f%d, f%d", id->idReg1() - REG_F0, id->idReg2() - REG_F0, id->idReg3() - REG_F0);
            break;
            
        case INS_blr:
        case INS_nop:
        case INS_hwsync:
        case INS_lwsync:
        case INS_isync:
            break;
            
        default:
            printf("???");
            break;
    }
    
    printf("\n");
}
#endif // DEBUG

//------------------------------------------------------------------------
// emitInsSize: Returns the size in bytes of the given instruction descriptor
//
size_t emitter::emitInsSize(instrDesc* id)
{
    instruction ins = id->idIns();
    
    return 4; // All PowerPC instructions are 4 bytes
}

/*****************************************************************************
 *
 *  Bind jump distances for PowerPC64LE
 *  PowerPC has fixed-size instructions (4 bytes each), which simplifies this
 */

void emitter::emitJumpDistBind()
{
#ifdef DEBUG
    if (m_compiler->verbose)
    {
        printf("*************** In emitJumpDistBind() for PowerPC64LE\n");
    }
#endif

    instrDescJmp* jmp;

    // Jumps in prolog/epilog IGs are on emitFixedSizeJumpList rather than emitJumpList.
    // They are always backward branches by a fixed instruction count (see emitIns_J with a null
    // target), so the byte distance is known without any IG offsets.
    for (jmp = emitFixedSizeJumpList; jmp; jmp = jmp->idjNext)
    {
        assert(jmp->idIsBound());
        jmp->idjOffs = (unsigned)(jmp->idAddr()->iiaGetInstrCount() * 4);
    }

    // Walk through all jump instructions
    for (jmp = emitJumpList; jmp; jmp = jmp->idjNext)
    {
        insGroup* jmpIG = jmp->idjIG;
        insGroup* tgtIG;
        
        // Get the target instruction group
        if (jmp->idIsBound())
        {
            // Backward branch - target is already bound
            tgtIG = jmpIG;
        }
        else
        {
            // Forward branch - get target from basic block
            BasicBlock* tgtBlock = jmp->idAddr()->iiaBBlabel;
            tgtIG = (insGroup*)emitCodeGetCookie(tgtBlock);
        }
        
        // Calculate source and destination offsets
        UNATIVE_OFFSET srcOffs = jmpIG->igOffs + jmp->idjOffs;
        UNATIVE_OFFSET dstOffs;
        
        if (jmp->idIsBound())
        {
            // Backward branch using instruction count
            int instrCount = jmp->idAddr()->iiaGetInstrCount();
            dstOffs = srcOffs + (instrCount * 4); // Each instruction is 4 bytes
        }
        else
        {
            dstOffs = tgtIG->igOffs;
        }
        
        // Calculate relative offset (in bytes)
        NATIVE_OFFSET jmpDist;
        
        instruction ins = jmp->idIns();
        
        if (ins == INS_addi && addiClassifyInsDsc(jmp) == ADDI_DSC_JMP_LONG)
        {
            // Long-range emitIns_R_L path (IF_RI_1E): bcl / mflr / addis / addi.
            // srcOffs = byte offset of the addi instruction.
            // addis @ srcOffs-4, mflr @ srcOffs-8, bcl @ srcOffs-12.
            // bcl return address = srcOffs - 8.
            // Validate range only; distance is recomputed in emitOutputInstr
            // from the final dst pointer to avoid 30-bit idjOffs truncation.
            jmpDist = (NATIVE_OFFSET)(dstOffs - (srcOffs - 8));
            assert((jmpDist >= INT32_MIN) && (jmpDist <= INT32_MAX));
            // Do NOT write jmp->idjOffs; emitOutputInstr recomputes from dst.
        }
        else if (ins == INS_addi && addiClassifyInsDsc(jmp) == ADDI_DSC_JMP)
        {
            // Short emitIns_R_L path (IF_RI_1C): bcl / mflr / addi.
            // srcOffs = byte offset of the addi instruction.
            // mflr @ srcOffs-4, bcl @ srcOffs-8.
            // bcl return address = srcOffs - 4.
            // Distance is recomputed in emitOutputInstr; validate 16-bit range.
            jmpDist = (NATIVE_OFFSET)(dstOffs - (srcOffs - 4));
            assert((jmpDist >= -0x8000) && (jmpDist < 0x8000));
            // Do NOT write jmp->idjOffs; emitOutputInstr recomputes from dst.
        }
        else
        {
            // Normal branch instruction
            jmpDist = (NATIVE_OFFSET)(dstOffs - srcOffs);
            
            // PowerPC branches encode offset in instructions (divide by 4)
            // B-form conditional branches: 14-bit signed field (±32KB range)
            // I-form unconditional branch: 24-bit signed field (±32MB range)
            
            // Check if offset is in range
            if (ins == INS_b || ins == INS_bl)
            {
                // I-form: 24-bit signed, word-aligned
                assert((jmpDist >= -0x2000000) && (jmpDist < 0x2000000));
                assert((jmpDist & 3) == 0); // Must be word-aligned
            }
            else
            {
                // B-form conditional: 14-bit signed, word-aligned.
                // After the long-branch trampoline refactor in inst_JMP, forward conditional
                // branches are emitted as two instructions (bc_skip + b), so only backward
                // short-loop uses of emitIns_J with a conditional still reach here.
                // Those are always within a single IG and well within ±32KB.
                assert((jmpDist >= -0x8000) && (jmpDist < 0x8000));
                assert((jmpDist & 3) == 0); // Must be word-aligned
            }

            // Store the distance in the jump descriptor.
            // idjOffs is a 30-bit unsigned bitfield; store the raw signed bits so
            // emitOutputInstr can sign-extend them back to a full NATIVE_OFFSET.
            jmp->idjOffs = (unsigned)jmpDist;
        }
        
#ifdef DEBUG
        if (m_compiler->verbose)
        {
            printf("Jump at offset 0x%04X to offset 0x%04X, distance = %d bytes\n",
                   srcOffs, dstOffs, jmpDist);
        }
#endif
    }
}
/*****************************************************************************
 *
 *  Display a stack frame reference.
 */

void emitter::emitDispFrameRef(int varx, int disp, int offs, bool asmfm)
{
    _ASSERTE(!"NYI");
}

// The callee must call genConsumeReg() for any non-contained srcs
// and genProduceReg() for any non-contained dsts.

regNumber emitter::emitInsBinary(instruction ins, emitAttr attr, GenTree* dst, GenTree* src)
{
     _ASSERTE(!"NYI");
     return REG_NA;
}

// The callee must call genConsumeReg() for any non-contained srcs
// and genProduceReg() for any non-contained dsts.

regNumber emitter::emitInsTernary(instruction ins, emitAttr attr, GenTree* dst, GenTree* src1, GenTree* src2)
{
    _ASSERTE(!"NYI");
    return REG_NA;
}

#if defined(DEBUG) || defined(LATE_DISASM)
#if 0
void emitter::getMemoryOperation(instrDesc* id, unsigned* pMemAccessKind, bool* pIsLocalAccess)
{
    //TODO POWERPC64 vikas
    _ASSERTE(!"NYI POWERPC64");
}
#endif

//----------------------------------------------------------------------------------------
// getInsExecutionCharacteristics:
//    Returns the current instruction execution characteristics
//
// Arguments:
//    id  - The current instruction descriptor to be evaluated
//
// Return Value:
//    A struct containing the current instruction execution characteristics
//
// Notes:
//    The instruction latencies and throughput values returned by this function
//    are from
//
//    The Arm Cortex-A55 Software Optimization Guide:
//    https://static.docs.arm.com/epm128372/20/arm_cortex_a55_software_optimization_guide_v2.pdf
//
emitter::insExecutionCharacteristics emitter::getInsExecutionCharacteristics(instrDesc* id)
{

	insExecutionCharacteristics result;

    // TODO-PPC64LE: support this function.
    	result.insThroughput       = PERFSCORE_THROUGHPUT_ZERO;
    	result.insLatency          = PERFSCORE_LATENCY_ZERO;
    	result.insMemoryAccessKind = PerfScoreMemoryAccessKind::None;

    	return result;
}

#endif // defined(DEBUG) || defined(LATE_DISASM)


#if defined(FEATURE_SIMD)
//-----------------------------------------------------------------------------------
// emitStoreSimd12ToLclOffset: store SIMD12 value from dataReg to varNum+offset.
//
// Arguments:
//     varNum         - the variable on the stack to use as a base;
//     offset         - the offset from the varNum;
//     dataReg        - the src reg with SIMD12 value;
//     tmpRegProvider - a tree to grab a tmp reg from if needed.
//
void emitter::emitStoreSimd12ToLclOffset(unsigned varNum, unsigned offset, regNumber dataReg, GenTree* tmpRegProvider)
{
    _ASSERTE(!"NYI");
}
#endif // FEATURE_SIMD
#endif //TARGET_POWERPC64
