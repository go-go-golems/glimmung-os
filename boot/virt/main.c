/* main.c — what a loader does, for a machine without firmware: find out what there
 * is, write the boot record and build the first page tables. It is a part of the
 * nucleus's file, because QEMU loads only one.
 *
 * It runs at physical addresses. A name of ours gives the right address here,
 * because the compiler counts from the present instruction. A pointer that the
 * linker has filled in would be wrong. */
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/device.h"
#include "../../nucleus/memory/frames.h"
#include "partition.h"

int read_virt(const u8 *tree, struct board *board);
u64 make_tables(void);
extern u8 __stack_bottom[], __stack_top[], tables[];

struct board board;
static struct {
    struct boot_info boot;
    struct firmware_range map;
} handoff __attribute__((section(".handoff"), aligned(PAGE)));
_Static_assert(sizeof handoff <= PAGE - 512, "reserve a larger boot record");
/* A program gets to see the page with the settings, and nothing else in it. */
static char settings[PAGE] __attribute__((section(".handoff"), aligned(PAGE)));

static void reserve(u32 use, u64 begin, u64 end) {
    struct boot_info *b = &handoff.boot;
    b->used[b->used_count++] = (struct used_range){
        .start = begin, .pages = (end - begin + PAGE - 1) / PAGE, .use = use
    };
}

/* There is nobody yet to whom we could complain in the usual way. So one line goes
 * to the port where this machine always has it, and the processor stops. */
_Noreturn static void give_up(const char *why) {
    volatile u32 *port = (volatile u32 *)0x09000000;
    device_write(&port[0x30 / 4], 1 << 8 | 1);
    for (const char *line = "loader: "; *line; line++) device_write(port, (u8)*line);
    for (; *why; why++) device_write(port, (u8)*why);
    device_write(port, '\n');
    for (;;) __asm__ volatile("wfe");
}

/* The words of the command line become lines, as in glimmung.cfg. The trial can
 * get another name here (partition.c). */
static void write_settings(void) {
    /* If the compiler knew this address, it could take it from a constant that the
     * linker has filled in. */
    char *here = settings;
    __asm__("" : "+r"(here));
    struct text t = { here, sizeof settings, 0 };
    if (board.trial[0]) put(&t, "trial=%s\n", board.trial);
    for (const char *w = board.settings; *w;) {
        const char *end = w;
        while (*end && *end != '\n') end++;
        if (memcmp(w, "trial=", 6))
            for (const char *c = w; c < end; c++) put(&t, "%c", *c);
        if (memcmp(w, "trial=", 6)) put(&t, "\n");
        w = *end ? end + 1 : end;
    }
    handoff.boot.settings = (u64)settings;
    handoff.boot.settings_bytes = t.length;
}

u64 prepare(const u8 *tree) {
    struct boot_info *b = &handoff.boot;
    b->loader_started = ticks();
    u64 hz;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    if (hz < 1000) give_up("the counter has no speed");
    if (!read_virt(tree, &board))
        give_up("the device tree describes a machine that I do not know");
    for (char *c = board.settings; *c; c++)
        if (*c == ' ') *c = '\n';
    setting(board.settings, "trial", board.trial, sizeof board.trial);
    if (!partition(&board))
        give_up("two kernels need two processors and their own memory");
    b->magic = BOOT_MAGIC;
    b->version = BOOT_VERSION;
    b->size = sizeof *b;
    b->boot_number = b->start_number = 1;
    b->processor_count = board.cpus;
    for (u32 i = 0; i < board.cpus; i++) b->processors[i] = i;
    b->ticks_per_ms = hz / 1000;
    b->serial_port = (u32)board.uart;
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
    if (board.bundle) {
        b->bundle = board.bundle;
        b->bundle_bytes = board.bundle_end - board.bundle;
        reserve(USE_BUNDLE, board.bundle, board.bundle_end);
    }
    /* These trials damage the record or the tables (map.c). If nobody notices, the
     * one that uses all memory runs, and the test sees that. */
    int damaged = same_text(board.trial, "missing") ||
                  !memcmp(board.trial, "bad", 3);
    reserve(USE_STACK, (u64)__stack_bottom,
            (u64)__stack_top - (same_text(board.trial, "missing") ? PAGE : 0));
    b->tables = make_tables();
    if (damaged) memcpy(board.trial, "memory", 7);
    write_settings();
    b->loader_finished = ticks();
    if (board.kept && !start_peer(b, &board))
        give_up("the monitor does not begin");
    return (u64)b;
}
