/* forbidden.h — see ../forbidden.h */
#pragma once

/* traps: 13, 13 and 14 */
static inline void forbidden_interrupts(void) { __asm__ volatile("cli"); }
static inline void forbidden_device(void) {
    __asm__ volatile("out %al, $0x80");
}
static inline void forbidden_stack(void) {
    __asm__ volatile("mov $16, %rsp; push %rax; push %rax; push %rax");
}
