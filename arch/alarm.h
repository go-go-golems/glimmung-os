/* alarm.h — one interrupt at a chosen time: alarm_start(), alarm_at(ticks),
 * alarm_taken() and sleep_until_interrupt(). */
#pragma once
#if defined(__x86_64__)
#include "x86_64/alarm.h"
#elif defined(__aarch64__)
#include "aarch64/alarm.h"
#else
#error "there is no arch/ folder for this processor"
#endif
