/* build_id.c — see build_id.h */
#include "build_id.h"

/* arch/x86_64/kernel.ld places it. An ELF note begins with three lengths and
 * the name "GNU", 16 bytes together. */
extern const u8 build_id_note[];

const u8 *build_id(void) { return build_id_note + 16; }

const char *build_name(void) {
    static char name[17];
    struct text t = { name, sizeof name, 0 };
    for (int i = 0; i < 8; i++) put(&t, "%02x", build_id()[i]);
    return name;
}
