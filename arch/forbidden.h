/* forbidden.h — instructions that a program must not get away with. Each has to
 * end it (programs/trouble.c). */
#pragma once
#if defined(__x86_64__)
#include "x86_64/forbidden.h"
#elif defined(__aarch64__)
#include "aarch64/forbidden.h"
#else
#error "there is no arch/ folder for this processor"
#endif
