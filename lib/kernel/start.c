/* start.c — see start.h */
#include "start.h"
#if defined(__aarch64__)
#include "../../arch/aarch64/arm.h"
#else
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/processor.h"
#include "../../arch/x86_64/serial.h"
#include "faults.h"
#include "stop.h"
#endif
#include "build_id.h"
#include "log.h"

_Noreturn void refuse(const char *why) {
    log("%s: %s. I stop here.\n", kernel_name, why);
    log("%s: end of run\n", kernel_name);
    stop_here();
}

const struct boot_info *kernel_start(u64 record) {
    const struct boot_info *boot = (const void *)(DIRECT + record);
    int readable = boot->magic == BOOT_MAGIC &&
                   boot->version == BOOT_VERSION && boot->size == sizeof *boot;
#if defined(__x86_64__)
    /* the usual address, if the record cannot say it */
    serial_start(readable ? boot->serial_port : 0x3f8);
#endif
    log("%s: build %s\n", kernel_name, build_name());
    if (!readable) refuse("this is not a boot record I can read");
#if defined(__x86_64__)
    faults_start(boot);
    processor_start(boot->tables, 0);
    stop_ready(boot);
#endif
    return boot;
}
