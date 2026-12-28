/* faults.c — see faults.h.
 *
 * When this code runs, something in the kernel is broken, and we do not know
 * what. So it needs as little as possible: no memory is requested, no list is
 * walked that somebody else maintains, and the record, the text and the stack
 * have their places from the beginning. */
#include "faults.h"
#include "../../arch/x86_64/alarm.h"
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/processor.h"
#include "../../boot/crash.h"
#include "../../boot/uefi/efi.h"
#include "build_id.h"
#include "events.h"
#include "log.h"
#include "start.h"
#include "stop.h"

static const struct boot_info *boot;
struct crash the_crash;
int (*fault_catcher)(struct trap *t);
static __attribute__((aligned(16))) u8 stack[16384];

void faults_start(const struct boot_info *b) { boot = b; }

/* Every function begins by saving the register RBP and then points it at the
 * place where it was saved. So the saved values form a chain through the
 * callers, and beside each lies the address to return to. */
static void find_callers(struct crash *c) {
    const struct trap *t = &c->registers;
    const u64 bottom = STACK_TOP - STACK_PAGES * PAGE;
    int n = 0;
    /* A function that failed at its first instruction has not saved RBP yet.
     * The address to return to is still the last thing on the stack. */
    if (t->vector == TRAP_PAGE_FAULT && t->error & PAGE_RUN &&
        t->rsp >= bottom && t->rsp < STACK_TOP)
        c->callers[n++] = *(const u64 *)t->rsp;
    u64 rbp = t->rbp;
    /* a damaged chain must not lead us out of the stack */
    while (n < CRASH_CALLERS && rbp % 8 == 0 && rbp >= bottom &&
           rbp <= STACK_TOP - 16) {
        const u64 *saved = (const u64 *)rbp;
        c->callers[n++] = saved[1];
        if (saved[0] <= rbp) break;
        rbp = saved[0];
    }
}

static void find_last_words(struct crash *c) {
    u64 n = MIN(the_log.written, sizeof c->last_words - 1);
    for (u64 i = 0; i < n; i++)
        c->last_words[i] =
            the_log.text[(the_log.written - n + i) % sizeof the_log.text];
}

/* Asks the firmware to keep the record, and to restart the machine. */
_Noreturn static void store_and_restart(void) {
    const struct guid id = GLIMMUNG_ID;
    const struct efi_runtime *firmware =
        (const void *)boot->firmware_services;
    if (!firmware) {
        log("%s: the record stays in memory, and I stop\n", kernel_name);
        stop_here();
    }
    processor_for_firmware(boot->firmware_tables);
    efi_status status = firmware->set_variable(
        CRASH_VARIABLE, &id, VARIABLE_KEPT | VARIABLE_BOOT | VARIABLE_RUNTIME,
        sizeof the_crash, &the_crash);
    if (status)
        log("%s: the firmware did not keep the record: %llx\n", kernel_name,
            status);
    else
        log("%s: the record is stored, and the machine restarts\n",
            kernel_name);
    firmware->reset(RESET_COLD, 0, 0, 0);
    processor_reset();
}

void trap(struct trap *t) {
    static int crashed;
    if (t->vector == TRAP_NMI && the_stop.wanted) {
        stop_wait(t);
        return;
    }
    /* The alarm of a kernel that sleeps. It looks at the time by itself. */
    if (t->vector == TRAP_ALARM || t->vector == TRAP_LOOK) {
        alarm_taken();
        return;
    }
    if (t->vector == TRAP_SPURIOUS) return;
    if (t->vector - TRAP_DEVICE < DEVICES && interrupt_while_idle) {
        interrupt_while_idle((u32)t->vector);
        return;
    }
    event(EVENT_TRAP, t->rip, t->vector);
    if (t->vector == TRAP_BREAKPOINT) {
        log("%s: breakpoint before %llx\n", kernel_name, t->rip);
        return;
    }
    if (fault_catcher && fault_catcher(t)) return;
    /* A second fault comes from this file or from the firmware. Storing would
     * lead here again, so all that is left is to restart. Without permission to
     * call the firmware, the machine is not ours to restart. */
    if (crashed++) {
        log("%s: trap %llu at %llx during the report of a crash\n",
            kernel_name, t->vector, t->rip);
        if (!boot->firmware_services) stop_here();
        processor_reset();
    }
    the_crash = (struct crash){
        .magic = CRASH_MAGIC,
        .version = CRASH_VERSION,
        .in_a_row = boot->crashes_in_a_row + 1,
        .boot_number = boot->boot_number,
        .milliseconds = (ticks() - boot->loader_started) / boot->ticks_per_ms,
        .registers = *t,
        .fault_address = read_cr2(),
    };
    memcpy(the_crash.kernel, kernel_name, MIN(strlen(kernel_name), 7));
    memcpy(the_crash.build, build_id(), sizeof the_crash.build);
    find_callers(&the_crash);
    find_last_words(&the_crash);
    crash_seal(&the_crash);

    static char line[1200];
    struct text text = { line, sizeof line, 0 };
    crash_text(&text, &the_crash, kernel_name);
    log_text(line, text.length);
    /* the present stack may be the thing that is broken, or full */
    __asm__ volatile("mov %0, %%rsp\n\t"
                     "xor %%ebp, %%ebp\n\t"
                     "call *%1"
                     ::"r"(stack + sizeof stack), "r"(store_and_restart)
                     : "memory");
    __builtin_unreachable();
}
