/* start.c — see start.h */
#include "start.h"
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/processor.h"
#include "../../arch/x86_64/serial.h"
#include "build_id.h"
#include "faults.h"
#include "log.h"
#include "stop.h"

_Noreturn void refuse(const char *why) {
    log("%s: %s. I stop here.\n", kernel_name, why);
    log("%s: end of run\n", kernel_name);
    stop_here();
}

const struct boot_info *kernel_start(u64 record) {
    const struct boot_info *boot = (const void *)(DIRECT + record);
    int readable = boot->magic == BOOT_MAGIC &&
                   boot->version == BOOT_VERSION && boot->size == sizeof *boot;
    /* the usual address, if the record cannot say it */
    serial_start(readable ? boot->serial_port : 0x3f8);
    log("%s: build %s\n", kernel_name, build_name());
    if (!readable) refuse("this is not a boot record I can read");
    faults_start(boot);
    processor_start(boot->tables, 0);
    stop_ready(boot);
    return boot;
}
