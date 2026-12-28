/* crash.c — is a damaged crash record noticed? The firmware may have stored
 * only a part of it when the power went away. */
#include "../boot/crash.h"
#include <stdio.h>

int main(void) {
    struct crash c = { .magic = CRASH_MAGIC, .version = CRASH_VERSION,
                       .boot_number = 7, .last_words = "nucleus: hello\n" };
    crash_seal(&c);
    if (!crash_is_whole(&c)) return puts("a good record is refused"), 1;
    int missed = 0;
    for (size_t bit = 0; bit < sizeof c * 8; bit++) {
        ((u8 *)&c)[bit / 8] ^= 1 << bit % 8;
        missed += crash_is_whole(&c);
        ((u8 *)&c)[bit / 8] ^= 1 << bit % 8;
    }
    printf("%zu bytes; of %zu single wrong bits, %d were not noticed\n",
           sizeof c, sizeof c * 8, missed);
    /* names and numbers that nobody expects must not lead out of the tables */
    char room[3000];
    struct text t = { room, sizeof room, 0 };
    c.registers.vector = ~0ull;
    for (size_t i = 0; i < COUNT(c.callers); i++) c.callers[i] = ~0ull;
    crash_text(&t, &c, "test");
    return missed != 0 || t.length < 100;
}
