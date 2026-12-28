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
#include "pci.h"
#include "usb/ethernet.h"

const char kernel_name[] = "monitor";

static struct boot_info boot; /* and what we have found out ourselves */
static struct nucleus nucleus;
static int crash_known; /* of the present nucleus */
static struct region memory;

/* each line of the text with our name in front */
static void say_lines(const struct text *t) {
    for (size_t from = 0, i = 0; i < t->length; i++)
        if (t->at[i] == '\n') {
            log("monitor: ");
            log_text(t->at + from, i + 1 - from);
            from = i + 1;
        }
}

static void start_nucleus(void) {
    const char *wrong =
        nucleus_start(&nucleus, &boot, (const void *)(DIRECT + boot.bundle),
                      boot.bundle_bytes);
    crash_known = 0;
    if (!wrong) {
        log("monitor: the nucleus begins on processor %u\n",
            nucleus.boot->processors[0]);
        return;
    }
    log("monitor: the nucleus does not run: %s\n", wrong);
    log("monitor: end of run\n");
    stop_here();
}

/* the nucleus's lines have its name in them already */
static void pass_on_log(void) {
    static char text[1024];
    u64 n;
    while ((n = nucleus_log(&nucleus, text, sizeof text))) log_text(text, n);
}

static void watch_for_crash(void) {
    static struct crash crash;
    if (crash_known || !nucleus_crashed(&nucleus, &crash)) return;
    crash_known = 1;
    pass_on_log();
    log("monitor: the nucleus has crashed. Everything else goes on.\n");
}

static void look_at_nucleus(void) {
    static char room[4000];
    struct text t = { room, sizeof room, 0 };
    u64 before = ticks();
    u32 silent = nucleus_freeze(&nucleus);
    u64 took = (ticks() - before) * 1000 / boot.ticks_per_ms;
    nucleus_describe(&nucleus, &t);
    nucleus_continue(&nucleus);
    say_lines(&t);
    log("monitor: it was held after %llu us, %u processors did not answer\n",
        took, silent);
}

/* ---- until there is a network, glimmung.cfg says what to do ---- */
static u64 number(const char *key) {
    char value[16];
    u64 n = 0;
    if (setting((const char *)(DIRECT + boot.settings), key, value,
                sizeof value))
        for (const char *c = value; *c >= '0' && *c <= '9'; c++)
            n = n * 10 + (u64)(*c - '0');
    return n;
}

static void do_what_the_settings_say(void) {
    static u64 since, looked;
    static u32 seen;
    if (seen != nucleus.starts) { /* a new nucleus */
        seen = nucleus.starts;
        since = ticks();
        looked = 0;
    }
    u64 ms = (ticks() - since) / boot.ticks_per_ms;
    u64 look_after = number("look_after"), restarts = number("restarts");
    if (look_after && !looked && ms >= look_after) {
        looked = 1;
        look_at_nucleus();
        if (!restarts) log("monitor: end of look\n");
    }
    u64 restart_after = number("restart_after");
    if (nucleus.starts <= restarts && ms >= restart_after &&
        (looked || !look_after)) {
        pass_on_log();
        start_nucleus();
        if (nucleus.starts > restarts)
            log("monitor: that was restart %llu, the last one\n", restarts);
    }
}

/* ---- the network adapter ---- */
static volatile u8 *usb;

/* The controller and everything behind it can be started again and again. So
 * there is one answer to everything that goes wrong there, also to a plug that
 * was pulled out: from the beginning. It uses the same memory each time. */
static void keep_adapter(void) {
    enum { ROOM = 2 << 20, PAUSE = 1000 };
    static u64 room, tried; /* tried or checked */
    static const char *said;
    static int connected;
    if (!usb) return;
    if (!connected || !ethernet_lost()) {
        if (tried && ticks() - tried < PAUSE * boot.ticks_per_ms) return;
        tried = ticks();
        if (connected) ethernet_check();
        if (connected && !ethernet_lost()) return;
    }
    if (connected) log("monitor: the network adapter is gone\n");
    if (!room) room = take_pages(&memory, ROOM / PAGE);
    struct region r = { room, room + (room ? ROOM : 0), DIRECT };
    const char *wrong = usb_controller_start(usb, &r, boot.ticks_per_ms);
    if (!wrong) wrong = ethernet_start();
    tried = ticks();
    connected = !wrong;
    if (wrong && wrong != said) log("monitor: no network: %s\n", wrong);
    if (!wrong) {
        const u8 *a = ethernet_address;
        log("monitor: a network adapter, %02x:%02x:%02x:%02x:%02x:%02x\n", a[0],
            a[1], a[2], a[3], a[4], a[5]);
    }
    said = wrong;
}

/* Nobody answers yet. We only show how each frame begins. */
static void show_frames(void) {
    enum { SHOWN = 42, IN_A_LINE = 14 };
    const u8 *f;
    u32 bytes;
    while ((f = ethernet_receive(&bytes))) {
        log("monitor: a frame of %u bytes", bytes);
        for (u32 i = 0; i < MIN(bytes, SHOWN); i++)
            log("%s%02x", i % IN_A_LINE ? " " : "\nmonitor:   ", f[i]);
        log("\n");
    }
}

_Noreturn void kernel_main(u64 record) {
    boot = *kernel_start(record);
    const struct used_range *own = used_for(&boot, USE_OWN_MEMORY);
    if (!own) refuse("the loader has given me no memory");
    if (!apic_start()) refuse("this processor's APIC is too old");
    look_start(&boot);
    log("monitor: processor %u is mine, and %llu MiB\n", boot.processors[0],
        own->pages * PAGE >> 20);
    memory = (struct region){ own->start, own->start + own->pages * PAGE,
                              DIRECT };

    /* what we use ourselves, the nucleus has to leave alone */
    struct pci_device controller;
    int found = pci_find(&boot, &memory, PCI_USB_CONTROLLER, &controller);
    if (found) boot.kept_devices[boot.kept_device_count++] = controller.place;
    start_nucleus();
    if (found) usb = pci_registers(&boot, &memory, &controller, USB_REGISTERS);
    if (!usb) log("monitor: no network: there is no USB controller\n");
    for (;;) {
        watch_for_crash();
        pass_on_log();
        do_what_the_settings_say();
        keep_adapter();
        if (usb) usb_look();
        show_frames();
        relax();
    }
}
