#include "arm.h"
#include "nucleus/trials.h"
#include "lib/kernel/log.h"
#include "lib/kernel/events.h"
#include "nucleus/memory/frames.h"

extern u8 pool[], pool_end[];
extern u64 lab_brk(void);
static volatile u32 *console;
static u64 root[512] __attribute__((aligned(PAGE)));
static u64 io[512] __attribute__((aligned(PAGE)));
static u64 ram[512] __attribute__((aligned(PAGE)));
_Static_assert(sizeof(struct event) == 40 &&
               offsetof(struct events, ring) == 8, "update host decoder");

void serial_write(const char *s, size_t n) {
    while (n--) {
        while (console[0x18 / 4] & (1u << 5)) {}
        console[0] = (u8)*s++;
    }
}

static void map_lab(const struct board *board) {
    /* 4 KiB, TTBR0, L1 root, L2 blocks. Enable Normal shareable memory
     * before Glimmung uses atomic read-modify-write instructions. */
    const u64 block = 1ull << 21, af = 1ull << 10;
    const u64 xn = 3ull << 53, sh = 3 << 8;
    root[0] = (u64)io | 3;
    root[1] = (u64)ram | 3;
    io[board->uart >> 21] = (board->uart & -block) | xn | af | 1;
    for (u64 i = 0; i < board->bytes / block; i++)
        ram[i] = (board->ram + i * block) | sh | af | (1 << 2) | 1;
    /* MAIR[0] = Device-nGnRnE, MAIR[1] = Normal WB. 32-bit output PA.
     * All RAM is RWX in this one-privilege-level lab only. */
    u64 tcr = 25 | (1 << 8) | (1 << 10) | (3 << 12) |
              (25 << 16) | (1 << 23) | (2ull << 30);
    u64 sctlr;
    __asm__ volatile(
        "dsb sy; msr mair_el1,%1; msr tcr_el1,%2; msr ttbr0_el1,%3;"
        "isb; tlbi vmalle1; dsb sy; isb; mrs %0,sctlr_el1"
        : "=r"(sctlr) : "r"(0xff00ull), "r"(tcr), "r"(root) : "memory");
    sctlr = (sctlr & ~(1ull << 19)) | 0x1005; /* WXN off, M C I on */
    __asm__ volatile("msr sctlr_el1,%0; isb" :: "r"(sctlr) : "memory");
}

static __attribute__((noreturn,noinline)) void wait_here(void) {
    for (;;) __asm__ volatile("dsb sy; wfe" ::: "memory");
}

static __attribute__((noreturn)) void fail(const char *why) {
    log("FAIL %s\n", why);
    wait_here();
}

static void exercise_allocator(void) {
    u64 first = (u64)pool, end = (u64)pool_end;
    struct firmware_range m = { .type = RANGE_FREE, .start = first,
                                 .pages = (end - first) / PAGE };
    /* Supply only the fields consumed by frames_start(). This fixture
     * does not promise a v4-compatible loader or a UEFI memory map. */
    struct boot_info b = {
        .magic = BOOT_MAGIC, .version = BOOT_VERSION, .size = sizeof b,
        .map = (u64)&m, .map_bytes = sizeof m, .map_stride = sizeof m,
        .used_count = 1,
        .used = {{.start = first, .pages = 1, .use = USE_RECORD}}
    };
    struct frames *f = &the_frames;
    const char *error = frames_start(f, &b, 0);
    if (error) fail(error);
    u64 bitmap = ROUND_UP(ROUND_UP(f->count, 64) / 8, PAGE);
    u64 before = f->free;
    if ((u64)f->taken != first + PAGE || !frame_is_taken(f, first) ||
        before != m.pages - 1 - bitmap / PAGE) fail("reservation");
    for (u64 p = first + PAGE; p < first + PAGE + bitmap; p += PAGE)
        if (!frame_is_taken(f, p)) fail("bitmap");
    event(EVENT_FRAMES, before, f->count);
    u64 p = frame_take(f);
    if (p < first + PAGE + bitmap || p >= end || p % PAGE ||
        !frame_is_taken(f, p) || f->free != before - 1) fail("take");
    if (!frame_give(f, p) || frame_is_taken(f, p) || frame_give(f, p) ||
        f->free != before) fail("give");
    log("frames pool=%llu free=%llu frame=0x%llx double-give=rejected\n",
        m.pages, before, p);
}

void start(const u8 *dt) {
    struct board board = {0};
    if (!read_virt(dt, &board) || (u64)dt < (u64)pool_end ||
        (u64)pool_end > board.ram + board.bytes) wait_here();
    map_lab(&board);
    console = (volatile u32 *)board.uart;
    /* QEMU PL011 uses its character backend. Select 8N1 and enable TX. */
    console[0x30 / 4] = 0;
    console[0x2c / 4] = 3 << 5;
    console[0x30 / 4] = (1 << 8) | 1;
    u64 freq;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(freq));
    log("GLIMMUNG A0 EL1 FDT=0x%llx PL011=0x%llx CNTFRQ=%llu\n",
        (u64)dt, board.uart, freq);
    event(EVENT_START, 1, 0);
    exercise_allocator();
    u64 esr = lab_brk();
    if (((u32)esr >> 26) != 0x3c || (u16)esr != 0x47) fail("BRK");
    event(EVENT_TRAP, (u64)lab_brk, 0x3c);
    log("BRK pc=0x%llx esr=0x%llx ERET=ok\n", (u64)lab_brk, esr);
    if (board.leak || board.tidy) {
        void (*trial)(void) = board.leak ? trial_leak : trial_tidy;
        event(EVENT_TRIAL, (u64)trial, 0);
        trial();
        event(EVENT_END, 0, 0);
        __asm__ volatile("dsb sy" ::: "memory");
        log("OBSERVE %s\n", board.leak ? "leak" : "tidy");
        wait_here();
    }
    if (board.hang) event(EVENT_TRIAL, (u64)wait_here, 0);
    else event(EVENT_END, 0, 0);
    if (the_events.begun != 6) fail("event count");
    for (u64 i = 0; i < 6; i++)
        if (event_number(&the_events.ring[i]) != i + 1) fail("seal");
    __asm__ volatile("dsb sy" ::: "memory");
    if (board.hang) {
        u64 daif;
        __asm__ volatile("mrs %0, daif" : "=r"(daif));
        if ((daif & 0x3c0) != 0x3c0) fail("DAIF");
        log("HANG sealed=6 DAIF=masked\n");
        wait_here();
    }
    log("PASS sealed=6 PSCI=SYSTEM_OFF\n");
    __asm__ volatile("dsb sy; movz x0,#0x8400,lsl #16; movk x0,#8; hvc #0"
                     ::: "x0", "x1", "x2", "x3", "memory");
    fail("PSCI returned");
}
