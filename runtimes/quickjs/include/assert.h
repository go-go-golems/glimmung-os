/* assert.h — the engine's checks of itself stay on: they cost little, and a
 * damaged engine should end and not answer. */
#pragma once
_Noreturn void failed_check(const char *what, const char *file, int line);
#define assert(x) ((x) ? (void)0 : failed_check(#x, __FILE__, __LINE__))
