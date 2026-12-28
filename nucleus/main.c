/* main.c — the nucleus, from its first instruction in C. */
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/serial.h"
#include "../boot/bootinfo.h"
#include "build_id.h"
#include "log.h"

_Noreturn void kernel_main(u64 record) {
    const struct boot_info *boot = (const void *)record;
    serial_start();
    log("nucleus: build %s\n", build_name());
    if (boot->magic != BOOT_MAGIC || boot->version != BOOT_VERSION ||
        boot->size != sizeof *boot) {
        log("nucleus: this is not a boot record I can read\n");
        stop_here();
    }
    log("nucleus: boot %llu, %u processors\n", boot->boot_number,
        boot->processor_count);
    log("nucleus: end of run\n");
    stop_here();
}
