/* hold.h — a signal that reaches a processor even if it has switched interrupts
 * off. With it, somebody outside of a kernel holds all of its processors (stop.h).
 *
 *   hold_ready()              this processor hears it from now on. 0: it never will
 *   hold_signal(processor)    sends it: trap TRAP_NMI
 *   processor_leave()         this processor switches itself off, for another kernel */
#pragma once
#if defined(__x86_64__)
#include "x86_64/hold.h"
#elif defined(__aarch64__)
#include "aarch64/hold.h"
#else
#error "there is no arch/ folder for this processor"
#endif
