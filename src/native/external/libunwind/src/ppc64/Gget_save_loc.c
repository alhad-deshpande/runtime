/* libunwind - a platform-independent unwind library
   This file is part of libunwind. MIT license (see other libunwind sources). */

#include "unwind_i.h"

int
unw_get_save_loc (unw_cursor_t *cursor, int reg, unw_save_loc_t *sloc)
{
  struct cursor *c = (struct cursor *) cursor;
  dwarf_loc_t loc;

  switch (reg)
    {
    case UNW_PPC64_R0:  case UNW_PPC64_R1:  case UNW_PPC64_R2:  case UNW_PPC64_R3:
    case UNW_PPC64_R4:  case UNW_PPC64_R5:  case UNW_PPC64_R6:  case UNW_PPC64_R7:
    case UNW_PPC64_R8:  case UNW_PPC64_R9:  case UNW_PPC64_R10: case UNW_PPC64_R11:
    case UNW_PPC64_R12: case UNW_PPC64_R13: case UNW_PPC64_R14: case UNW_PPC64_R15:
    case UNW_PPC64_R16: case UNW_PPC64_R17: case UNW_PPC64_R18: case UNW_PPC64_R19:
    case UNW_PPC64_R20: case UNW_PPC64_R21: case UNW_PPC64_R22: case UNW_PPC64_R23:
    case UNW_PPC64_R24: case UNW_PPC64_R25: case UNW_PPC64_R26: case UNW_PPC64_R27:
    case UNW_PPC64_R28: case UNW_PPC64_R29: case UNW_PPC64_R30: case UNW_PPC64_R31:
    case UNW_PPC64_LR:
    case UNW_PPC64_CTR:
    case UNW_PPC64_NIP:
      loc = c->dwarf.loc[reg];
      break;

    default:
      loc = DWARF_NULL_LOC;     /* default to "not saved" */
      break;
    }

  memset (sloc, 0, sizeof (*sloc));

  if (DWARF_IS_NULL_LOC (loc))
    {
      sloc->type = UNW_SLT_NONE;
      return 0;
    }

#if !defined(UNW_LOCAL_ONLY)
  if (DWARF_IS_REG_LOC (loc))
    {
      sloc->type = UNW_SLT_REG;
      sloc->u.regnum = DWARF_GET_REG_LOC (loc);
    }
  else
#endif
    {
      sloc->type = UNW_SLT_MEMORY;
      sloc->u.addr = DWARF_GET_MEM_LOC (loc);
    }
  return 0;
}
