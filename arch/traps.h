/* traps.h — what the processor does when an instruction cannot be completed, or
 * when something from outside interrupts it.
 *
 *   struct trap               the registers of what was interrupted
 *   TRAP_...                  its number in t->vector. Both processors use the
 *                             same ones, so reports and events mean the same
 *   trap_at(t), trap_frame(t), trap_stack(t)   where it was, the chain of its
 *                             callers, and its stack
 *   trap_address(t)           the address that could not be used
 *   trap_text(), trap_registers()   the same for people
 *   trap(t)                   the kernel provides it (lib/kernel/faults.c)
 *   program_stopped(t)        the nucleus provides it
 *   traps_save_to(), program_goes_on(), program_begins()   for programs */
#pragma once
#if defined(__x86_64__)
#include "x86_64/traps.h"
#elif defined(__aarch64__)
#include "aarch64/traps.h"
#else
#error "there is no arch/ folder for this processor"
#endif
