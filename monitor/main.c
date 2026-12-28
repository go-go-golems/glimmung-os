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
#include "net/http.h"
#include "net/tcp.h"
#include "nucleus.h"
#include "pci.h"
#include "routes.h"
#include "usb/ethernet.h"

const char kernel_name[] = "monitor";

static struct boot_info boot; /* and what we have found out ourselves */
static struct nucleus nucleus;
static struct region memory;

static const char *configured(const char *key, const char *otherwise) {
    static char value[64];
    return setting((const char *)(DIRECT + boot.settings), key, value,
                   sizeof value)
               ? value
               : otherwise;
}

/* ---- the nucleus ---- */

/* its lines have its name in them already */
static void pass_on_log(void) {
    static char text[1024];
    u64 n;
    while ((n = nucleus_log(&nucleus, text, sizeof text))) log_text(text, n);
}

static void watch_nucleus(void) {
    if (!nucleus.boot) return;
    int crashed = nucleus_has_crashed(&nucleus);
    pass_on_log();
    if (crashed)
        log("monitor: the nucleus has crashed. Everything else goes on.\n");
}

/* ---- the network ---- */
static volatile u8 *usb;

/* The controller and everything behind it can be started again and again. So
 * there is one answer to everything that goes wrong there, also to a plug that
 * was pulled out: from the beginning. It uses the same memory each time. */
static void keep_network(void) {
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
        tcp_start(boot.ticks_per_ms);
        log("monitor: the network is there, http://%s/\n",
            configured("address", "10.0.2.15"));
    }
    said = wrong;
}

static void prepare_network(const struct pci_device *controller) {
    const char *wrong = 0;
    if (!net_start(configured("address", "10.0.2.15")))
        wrong = "the address in glimmung.cfg is none";
    for (const char *c = configured("lose", ""); *c >= '0' && *c <= '9'; c++)
        tcp_lose = tcp_lose * 10 + (u32)(*c - '0');
    /* without a key nobody could prove that they may ask */
    if (!http_start(configured("key", ""), &memory)) wrong = "no memory";
    if (!*configured("key", "")) wrong = "glimmung.cfg has no key";
    if (!controller->configuration) wrong = "there is no USB controller";
    if (!wrong) {
        usb = pci_registers(&boot, &memory, controller, USB_REGISTERS);
        if (!usb) wrong = "no memory";
    }
    if (wrong) log("monitor: no network: %s\n", wrong);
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
    if (!routes_start(&boot, &nucleus, &memory))
        refuse("my memory is too small");

    /* what we use ourselves, the nucleus has to leave alone */
    struct pci_device controller = { 0 };
    if (pci_find(&boot, &memory, PCI_USB_CONTROLLER, &controller))
        boot.kept_devices[boot.kept_device_count++] = controller.place;
    else
        controller.configuration = 0;

    const char *wrong = routes_first_nucleus();
    if (wrong) {
        log("monitor: the nucleus does not run: %s\n", wrong);
        log("monitor: end of run\n");
    }
    prepare_network(&controller);
    for (;;) {
        watch_nucleus();
        keep_network();
        if (usb) usb_look();
        net_look();
        tcp_look();
        routes_look();
        relax();
    }
}
