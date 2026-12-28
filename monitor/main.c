/* main.c — the monitor: a second, small kernel for development. It runs on the
 * first processor, in memory of its own, and watches the nucleus on the others.
 * It needs nothing from the nucleus, so it still works when that one does not.
 *
 * It has no threads and no interrupts, only the loop at the end. */
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/cpu.h"
#include "../lib/kernel/log.h"
#include "../lib/kernel/start.h"
#include "look.h"
#include "nucleus.h"

const char kernel_name[] = "monitor";

static struct nucleus nucleus;

/* the nucleus's lines have its name in them already */
static void pass_on_log(void) {
    static char text[1024];
    u64 n;
    while ((n = nucleus_log(&nucleus, text, sizeof text))) log_text(text, n);
}

_Noreturn void kernel_main(u64 record) {
    const struct boot_info *boot = kernel_start(record);
    const struct used_range *own = used_for(boot, USE_OWN_MEMORY);
    if (!own) refuse("the loader has given me no memory");
    if (!apic_start()) refuse("this processor's APIC is too old");
    look_start(boot);
    log("monitor: processor %u is mine, and %llu MiB\n", boot->processors[0],
        own->pages * PAGE >> 20);

    const char *wrong =
        nucleus_start(&nucleus, boot, (const void *)(DIRECT + boot->bundle),
                      boot->bundle_bytes);
    if (wrong) {
        log("monitor: the nucleus does not run: %s\n", wrong);
        log("monitor: end of run\n");
    } else
        log("monitor: the nucleus begins on processor %u\n",
            nucleus.boot->processors[0]);

    int crash_known = !!wrong;
    for (;;) {
        static struct crash crash;
        int crashed = !crash_known && nucleus_crashed(&nucleus, &crash);
        if (!wrong) pass_on_log();
        if (crashed) {
            log("monitor: the nucleus has crashed. Everything else goes on.\n");
            crash_known = 1;
        }
        relax();
    }
}
