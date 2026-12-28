/* forbidden.h — see ../forbidden.h */
#pragma once

/* traps: 13, 13 and 14 */
static inline void forbidden_interrupts(void) {
    __asm__ volatile("msr daifset, #2");
}
/* the alarm of the nucleus */
static inline void forbidden_device(void) {
    __asm__ volatile("msr cntv_ctl_el0, xzr");
}
static inline void forbidden_stack(void) {
    __asm__ volatile("mov x0, #16; mov sp, x0; str x0, [sp]" ::: "x0");
}
