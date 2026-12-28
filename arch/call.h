/* call.h — how a program asks the nucleus for something (abi/calls.h), from both
 * sides. In the program: call_nucleus(). In the nucleus, with the registers of
 * the program: call_number(), call_value() and call_answer(). */
#pragma once
#if defined(__x86_64__)
#include "x86_64/call.h"
#elif defined(__aarch64__)
#include "aarch64/call.h"
#else
#error "there is no arch/ folder for this processor"
#endif
