/* processor.h — put the processor into the state that a kernel relies on.
 *
 *   processor_start(tables, i)     every register that matters gets a value of
 *                                  ours, whatever was in it before
 *   tables_use(tables)             the tables of a program, or the kernel's own
 *   processor_with_fractions()     and fractions_save(), fractions_load(): the
 *                                  registers for them, FRACTIONS bytes
 *   processor_for_firmware(), processor_reset()   at the end of a crash
 *   processor_begin()              another processor calls a function of ours
 *   send_interrupt(processor, trap)   and is interrupted */
#pragma once
#if defined(__x86_64__)
#include "x86_64/processor.h"
#elif defined(__aarch64__)
#include "aarch64/processor.h"
#else
#error "there is no arch/ folder for this processor"
#endif
