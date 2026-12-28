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

void crash_text(struct text *out, const struct crash *c, const char *who) {
    put(out, "%s: ", who);
    trap_text(out, &c->registers, c->fault_address);
    put(out, "\n%s: called from", who);
    for (int i = 0; i < CRASH_CALLERS && c->callers[i]; i++)
        put(out, " %llx", c->callers[i]);
    trap_registers(out, &c->registers, who);
    put(out, "\n");
}
