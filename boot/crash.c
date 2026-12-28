/* crash.c — see crash.h */
#include "crash.h"
#include "bootinfo.h"

static u32 checksum(const struct crash *c) {
    struct crash copy = *c;
    copy.checksum = 0;
    return crc32(&copy, sizeof copy);
}

void crash_seal(struct crash *c) { c->checksum = checksum(c); }

int crash_is_whole(const struct crash *c) {
    return c->magic == CRASH_MAGIC && c->version == CRASH_VERSION &&
           c->checksum == checksum(c);
}

static const char *const names[] = {
    [0] = "division error",
    [1] = "debug exception",
    [2] = "non-maskable interrupt",
    [3] = "breakpoint",
    [4] = "overflow",
    [5] = "bound exceeded",
    [6] = "invalid instruction",
    [7] = "no floating-point unit",
    [8] = "double fault",
    [10] = "invalid task state segment",
    [11] = "segment not present",
    [12] = "stack segment fault",
    [13] = "general protection fault",
    [14] = "page fault",
    [16] = "floating-point error",
    [17] = "alignment check",
    [18] = "machine check",
    [19] = "SIMD floating-point error",
    [20] = "virtualization exception",
    [21] = "control protection exception",
};

static const char *name_of(u64 vector) {
    if (vector < COUNT(names) && names[vector]) return names[vector];
    return vector < 32 ? "unknown exception" : "interrupt nobody asked for";
}

void crash_text(struct text *out, const struct crash *c, const char *who) {
    const struct trap *t = &c->registers;
    put(out, "%s: %s at %llx", who, name_of(t->vector), t->rip);
    if (t->vector == TRAP_PAGE_FAULT)
        put(out, ": %s %llx, %s",
            t->error & PAGE_RUN     ? "running"
            : t->error & PAGE_WRITE ? "writing to"
                                    : "reading",
            c->fault_address,
            t->error & PAGE_WAS_PRESENT ? "which this page does not allow"
                                        : "where nothing is mapped");
    else if (t->vector == TRAP_DOUBLE_FAULT &&
             c->fault_address / PAGE == STACK_TOP / PAGE - STACK_PAGES - 1)
        put(out, ": the stack is full");
    else if (t->error)
        put(out, ", error code %llx", t->error);
    put(out, "\n%s: called from", who);
    for (int i = 0; i < CRASH_CALLERS && c->callers[i]; i++)
        put(out, " %llx", c->callers[i]);
    const struct {
        const char *name;
        u64 value;
    } r[] = {
        { "rax", t->rax }, { "rbx", t->rbx }, { "rcx", t->rcx },
        { "rdx", t->rdx }, { "rsi", t->rsi }, { "rdi", t->rdi },
        { "rbp", t->rbp }, { "rsp", t->rsp }, { "r8 ", t->r8 },
        { "r9 ", t->r9 },  { "r10", t->r10 }, { "r11", t->r11 },
        { "r12", t->r12 }, { "r13", t->r13 }, { "r14", t->r14 },
        { "r15", t->r15 },
    };
    for (size_t i = 0; i < COUNT(r); i++) {
        if (i % 4 == 0) put(out, "\n%s:", who);
        put(out, " %s %016llx", r[i].name, r[i].value);
    }
    put(out, "\n");
}
