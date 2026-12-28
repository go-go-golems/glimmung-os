#include "traps.h"
#include "irq.h"
#include "arm.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"

_Static_assert(sizeof(struct trap) == 304 &&
               offsetof(struct trap, sp) == 248 &&
               offsetof(struct trap, pc) == 256 &&
               offsetof(struct trap, vector) == 288, "traps.S offsets");
u8 exception_stacks[2][16384] __attribute__((aligned(PAGE)));
struct trap last_trap[2];
extern u8 lab_brk[];
extern u64 check_brk(void);

void exception(struct trap *f) {
    f->cpu = slot_number();
    last_trap[f->cpu] = *f;
    if (f->vector == 5) {
        handle_irq(f);
        return;
    }
    u32 ec = (u32)f->esr >> 26;
    event(EVENT_TRAP, f->pc, ec);
    if (f->vector == 4 && ec == 0x3c && (u16)f->esr == 0x47 &&
        f->pc == (u64)lab_brk) {
        f->pc += 4;
        return;
    }
    log("fault: cpu=%llu vector=%llu pc=0x%llx sp=0x%llx esr=0x%llx\n",
        f->cpu, f->vector, f->pc, f->sp, f->esr);
    if (f->vector == 4 && (ec == 0x21 || ec == 0x25) &&
        !(f->esr & (1 << 10)))
        log("fault address: 0x%llx\n", f->far);
    log("fault: stopped\n");
    finish_run();
}

void trial_breakpoint(void) {
    if (check_brk() != 0x1357) refuse("breakpoint lost register state");
    log("trial breakpoint: pc=0x%llx esr=0x%llx ERET=ok\n",
        last_trap[0].pc, last_trap[0].esr);
}
