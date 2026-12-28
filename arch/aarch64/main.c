/* The raw Image starts at EL1. Before the high branch, all addresses
 * computed relative to the PC are physical. Keep this part position-
 * independent and do not use pointers initialized by the linker here. */
#include "arm.h"
#include "partition.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/start.h"
#include "../../nucleus/memory/frames.h"

struct board board;
static struct {
    struct boot_info boot;
    struct firmware_range map;
    char settings[40];
} handoff __attribute__((section(".handoff"), aligned(PAGE)));
_Static_assert(sizeof handoff <= PAGE, "reserve a larger boot record");
_Static_assert(sizeof(struct event) == 40 &&
               offsetof(struct events, ring) == 8, "update host decoder");

static void reserve(u32 use, u64 begin, u64 end) {
    struct boot_info *b = &handoff.boot;
    b->used[b->used_count++] = (struct used_range){
        .start = begin, .pages = (end - begin) / PAGE, .use = use
    };
}

_Noreturn static void park(void) {
    for (;;) __asm__ volatile("wfe");
}

u64 prepare(const u8 *dt) {
    struct boot_info *b = &handoff.boot;
    b->loader_started = ticks();
    u64 freq;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(freq));
    if (freq < 1000 || !read_virt(dt, &board)) park();
    if (!partition(&board)) park();
    b->magic = BOOT_MAGIC;
    b->version = BOOT_VERSION;
    b->size = sizeof *b;
    b->boot_number = b->start_number = 1;
    b->processor_count = board.cpus;
    for (u32 i = 0; i < board.cpus; i++) b->processors[i] = i;
    b->ticks_per_ms = freq / 1000;
    b->serial_port = (u32)board.uart; /* QEMU virt MMIO address below 1 GiB */
    handoff.map = (struct firmware_range){
        .start = board.ram, .pages = board.bytes / PAGE, .type = RANGE_FREE
    };
    b->map = (u64)&handoff.map;
    b->map_bytes = b->map_stride = sizeof handoff.map;
    reserve(USE_IMAGE, LOAD, (u64)&handoff);
    reserve(USE_RECORD, (u64)&handoff, (u64)tables);
    reserve(USE_TABLES, (u64)tables, (u64)__stack_bottom);
    if (board.kept) reserve(USE_KEPT_BACK, board.kept, board.kept + BLOCK);
    reserve(USE_KEPT_BACK, board.dt_block, board.dt_block + BLOCK);
    u64 top = (u64)__stack_top;
    if (same_text(board.trial, "missing")) top -= PAGE;
    reserve(USE_STACK, (u64)__stack_bottom, top);

    /* Invalid-map tests would enter the memory trial if validation failed. */
    if (board.trial[0] && !same_text(board.trial, "normal")) {
        const char *name = board.trial;
        if (same_text(name, "missing") || !memcmp(name, "bad", 3))
            name = "memory";
        memcpy(handoff.settings, "trial=", 6);
        memcpy(handoff.settings + 6, name, strlen(name) + 1);
    }
    b->settings = (u64)handoff.settings;
    b->settings_bytes = strlen(handoff.settings);
    b->tables = make_tables();
    b->loader_finished = ticks();
    if (board.kept && !start_peer(b, &board)) park();
    return (u64)b;
}

/* From here on the low view is gone. */
void serial_write(const char *s, size_t n) {
    static int enabled;
    volatile u32 *uart = (volatile u32 *)(DIRECT + board.uart);
    if (!enabled) {
        uart[0x30 / 4] = 0;
        uart[0x2c / 4] = 3 << 5;
        uart[0x30 / 4] = (1 << 9) | (1 << 8) | 1;
        enabled = 1;
    }
    while (n--) {
        while (uart[0x18 / 4] & (1u << 5)) {}
        uart[0] = (u8)*s++;
    }
}

__attribute__((noinline)) _Noreturn void wait_here(void) {
    for (;;) __asm__ volatile("dsb sy; wfe" ::: "memory");
}

/* Readers may now copy the completed records. A hang never comes here. */
u64 terminal;

_Noreturn void finish_run(void) {
    __atomic_store_n(&terminal, 1, __ATOMIC_RELEASE);
    wait_here();
}

_Noreturn void stop_here(void) {
    if (board.kept || same_text(board.trial, "leak") ||
        same_text(board.trial, "tidy") ||
        same_text(board.trial, "timer") || same_text(board.trial, "smp") ||
        same_text(board.trial, "masked"))
        finish_run();
    __asm__ volatile("dsb sy; movz x0,#0x8400,lsl #16; movk x0,#8; hvc #0"
                     ::: "x0", "x1", "x2", "x3", "memory");
    park();
}

_Noreturn void trial_hang(void) {
    __asm__ volatile("msr daifset, #15" ::: "memory");
    log("trial hang: interrupts masked\n");
    wait_here();
}

void trial_double(void) {
    struct frames *f = &the_frames;
    u64 before = f->free, p = frame_take(f);
    if (!p || !frame_give(f, p) || frame_give(f, p) || f->free != before)
        refuse("bad frame return");
    log("trial double: rejected a second return of 0x%llx\n", p);
}
