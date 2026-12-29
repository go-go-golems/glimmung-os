/* hold.h — see ../hold.h. The signal is the non-maskable interrupt. */
#pragma once
#include "apic.h"
#include "cpu.h"

static inline int hold_ready(void) { return 1; }
static inline void hold_signal(u32 processor) { send_nmi(processor); }
/* Nobody asks for it here: others stop a processor by INIT, whatever it does. */
_Noreturn static inline void processor_leave(void) { stop_here(); }
