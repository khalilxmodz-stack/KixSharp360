#pragma once
#include "m68kconf.h"

/* The X68000 base machine is a 68000, not a 68010/020. Enable the
   exception behavior which software relies on for this processor. */
#undef M68K_EMULATE_TRACE
#define M68K_EMULATE_TRACE M68K_OPT_ON

#undef M68K_EMULATE_RESET
#define M68K_EMULATE_RESET M68K_OPT_ON

#undef M68K_EMULATE_PREFETCH
#define M68K_EMULATE_PREFETCH M68K_OPT_ON

#undef M68K_EMULATE_ADDRESS_ERROR
#define M68K_EMULATE_ADDRESS_ERROR M68K_OPT_ON

#undef M68K_INSTRUCTION_HOOK
#define M68K_INSTRUCTION_HOOK M68K_OPT_ON
