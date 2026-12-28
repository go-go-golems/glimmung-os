/* cpu.h — single instructions that every kernel and program needs, and no word of
 * C for them.
 *
 * The files in this folder are the only place where the source asks for which
 * processor it is compiled. Each names what both processors provide, and takes
 * the header of the right one. Everything outside of arch/ includes these.
 *
 *   ticks()                   a counter that only grows, at an even speed
 *   ticks_and_processor(&n)   the same, and this processor's number, as it is in
 *                             the boot record
 *   this_processor()          only the number
 *   relax(), wait_ticks(n)    wait for another processor, or for some time
 *   interrupts_off()          ordinary interrupts wait from now on
 *   everybody_sees()          what was written before is visible to processors
 *                             and devices before what is written afterwards
 *   to_memory(address)        this line of the cache goes to memory, for a device
 *                             that does not look into the caches
 *   code_ready(from, bytes)   what was written there can be executed
 *   stop_here()               this processor does nothing any more
 *   ELF_MACHINE, MACHINE_NAME what a program for it says in its file
 *   FIRMWARE_CALL             how the firmware expects to be called */
#pragma once
#if defined(__x86_64__)
#include "x86_64/cpu.h"
#elif defined(__aarch64__)
#include "aarch64/cpu.h"
#else
#error "there is no arch/ folder for this processor"
#endif
