/* js.h — what the files of this program share, and what init has to know to
 * start it. */
#pragma once
#include "../../lib/base/base.h"

/* The engine needs about 1 KiB for each call of a JavaScript function in
 * another, and the program stops it before the stack is full. */
enum { JS_STACK_PAGES = 64 };

/* main.c: milliseconds since 1970 */
double date_ms(void);
/* memory.c: was there too little since the last call of the second one? That
 * one sets something aside for the next time. */
int memory_was_short(void);
void memory_reserve(void);
