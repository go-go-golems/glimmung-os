/* device.c — see device.h */
#include "device.h"
#include "../../arch/cpu.h"
#include "../../arch/device.h"
#include "../../arch/paging.h"
#include "../../lib/kernel/log.h"
#include "interrupt.h"
#include "iommu.h"

/* where a field is in the configuration registers (PCI, section 6.1) */
enum { MAKER = 0x00, COMMAND = 0x04, KIND = 0x08, HEADER = 0x0e, BASE = 0x10,
       ABILITIES = 0x34 };
enum { ANSWERS = 1 << 1, USES_MEMORY = 1 << 2, NO_OLD_INTERRUPTS = 1 << 10 };

static struct device {
    struct object object;
    volatile u8 *configuration;
    struct process *driver; /* 0: nobody has got memory for it */
    struct domain domain;
    u16 number;
    /* how it causes interrupts (see find_messages), or 0: it does not */
    volatile u32 *messages;
    int in_table;
    int lost; /* nobody knows what it still does */
} devices[DEVICES];
static const struct boot_info *boot;

static u32 read(volatile u8 *c, u32 field) {
    return device_read(c + field);
}
static void command(struct device *d, u32 bits) {
    device_write16(d->configuration + COMMAND, (u16)bits);
    (void)read(d->configuration, COMMAND); /* and it has arrived there */
}

static u16 number_of(const struct kept_device *k) {
    return (u16)(k->bus << 8 | k->device << 3 | k->function);
}
static int is_kept(u32 number) {
    for (u32 i = 0; i < boot->kept_device_count; i++) {
        const struct kept_device *k = &boot->kept_devices[i];
        if (number_of(k) == number) return 1;
    }
    return 0;
}

/* After a crash the devices of the nucleus before us can still be at work.
 * While the unit is off they would reach our memory. So they stop first. The
 * display goes on: it only reads the picture. A bridge that stops also stops
 * what is behind it. */
static void all_quiet(void) {
    enum { DISPLAY = 3, BRIDGE = 6 };
    int behind = 0;
    for (u32 i = 0; i < boot->kept_device_count; i++)
        behind |= boot->kept_devices[i].bus;
    for (u32 n = 0; n < 256; n++) {
        volatile u8 *c = (volatile u8 *)(DIRECT + boot->pci + n * PAGE);
        u32 class = read(c, KIND) >> 24;
        if ((u16)read(c, MAKER) == 0xffff || is_kept(n) || class == DISPLAY ||
            (class == BRIDGE && behind))
            continue;
        device_write16(c + COMMAND, (u16)(read(c, COMMAND) & ~USES_MEMORY));
        (void)read(c, COMMAND);
    }
}

static const char *limit_devices(void) {
    if (!space_show_kernel(boot->iommu, boot->iommu, iommu_bytes))
        return "the registers of the IOMMU cannot be shown";
    all_quiet();
    const char *wrong = iommu_start((void *)(DIRECT + boot->iommu));
    for (u32 i = 0; !wrong && i < boot->kept_device_count; i++) {
        const struct kept_device *k = &boot->kept_devices[i];
        if (!iommu_let_pass(number_of(k)))
            wrong = "the monitor would lose its device";
    }
    return wrong ? wrong : iommu_on();
}

void devices_start(const struct boot_info *b) {
    const char *wrong = "there is no IOMMU";
    boot = b;
    if (b->iommu && b->pci)
        wrong = space_show_kernel(b->pci, b->pci, 256 * PAGE)
                    ? limit_devices()
                    : "the PCI registers cannot be shown";
    if (wrong) log("nucleus: no program gets a device: %s\n", wrong);
}

i64 device_open(struct process *p, u32 kind) {
    if (!iommu_works()) return NOT_ALLOWED;
    for (u32 n = 0; n < 256; n++) {
        volatile u8 *c = (volatile u8 *)(DIRECT + boot->pci + n * PAGE);
        if ((u16)read(c, MAKER) == 0xffff || read(c, KIND) >> 8 != kind ||
            is_kept(n))
            continue;
        struct device *d = 0;
        for (u32 i = 0; i < DEVICES; i++) {
            if (devices[i].configuration == c) {
                d = &devices[i];
                break;
            }
            if (!d && !devices[i].configuration) d = &devices[i];
        }
        if (!d) return NO_ROOM;
        if (d->lost) return WRONG_STATE;
        d->configuration = c;
        d->number = (u16)n;
        d->object.kind = DEVICE;
        return handle_new(p, &d->object, MAY_TAKE | MAY_MANAGE);
    }
    return NO_SUCH_HANDLE;
}

i64 device_registers(struct process *p, struct object *o, u64 at) {
    struct device *d = (struct device *)o;
    /* how large they are: write ones, and see which bits stay */
    volatile u32 *base = (volatile u32 *)(d->configuration + BASE);
    command(d, 0);
    u32 low = device_read(&base[0]),
        high = (low & 6) == 4 ? device_read(&base[1]) : 0;
    if (low & 1) return WRONG_STATE; /* it has ports, not memory */
    device_write(&base[0], ~0u);
    u64 bytes = (u64)(~(device_read(&base[0]) & ~15u) + 1u);
    device_write(&base[0], low);
    command(d, ANSWERS | NO_OLD_INTERRUPTS);
    bytes = ROUND_UP(bytes, PAGE);
    return space_lend(&p->space, at, ((u64)high << 32 | low) & ~15ull, bytes,
                      MAP_WRITE | MAP_DEVICE)
               ? (i64)bytes
               : NO_ROOM;
}

i64 device_memory(struct process *p, struct object *o, u64 at, u64 bytes) {
    struct device *d = (struct device *)o;
    if (d->driver && d->driver != p) return NOT_ALLOWED;
    if ((at + bytes) >> DOMAIN_BITS) return BAD_ADDRESS;
    if (!d->driver) {
        if (!domain_start(&d->domain, d->number, (u16)(d - devices + 1)))
            return NO_ROOM;
        d->driver = p;
    }
    for (u64 i = 0; i < bytes; i += PAGE) {
        void *page = space_add(&p->space, at + i, MAP_WRITE | MAP_NO_RUN);
        if (!page || !domain_add(&d->domain, at + i, (u64)page - DIRECT))
            return NO_ROOM;
    }
    command(d, ANSWERS | USES_MEMORY | NO_OLD_INTERRUPTS);
    return 0;
}

/* A device has a list of abilities, each with its number and the place of the
 * next one (PCI, section 6.7). Two of them are ways to cause an interrupt,
 * which is to write some bytes to an address. With the older one, MSI, both are
 * written into the configuration registers. With MSI-X they are in a table
 * among the registers that the driver sees. It could change them there. That
 * does not matter: whatever the device writes, the unit only lets it use its
 * own line. */
enum { MSI = 5, MSI_X = 17 };
static volatile u32 *find_ability(volatile u8 *c, u32 which) {
    enum { MOST = 48 };
    u32 at = read(c, ABILITIES) & 0xfc;
    for (u32 i = 0; at && i < MOST; i++) {
        u32 head = read(c, at);
        if ((head & 255) == which) return (volatile u32 *)(c + at);
        at = head >> 8 & 0xfc;
    }
    return 0;
}
static void messages(struct device *d, int on) {
    /* in the upper half of the first word (sections 6.8.1.3 and 6.8.2.3) */
    enum { MSI_ON = 1 << 16, HOW_MANY = 7 << 20 };
    const u32 on_bit = d->in_table ? 1u << 31 : MSI_ON;
    u32 v = device_read(d->messages) & ~(on_bit | (d->in_table ? 1u << 30 : HOW_MANY));
    device_write(d->messages, v | (on ? on_bit : 0));
    (void)device_read(d->messages); /* and it has arrived there */
}

/* the first entry of the table of MSI-X, or 0 */
static volatile u32 *first_message(struct device *d) {
    u32 where = device_read(&d->messages[1]);
    volatile u32 *base =
        (volatile u32 *)(d->configuration + BASE) + (where & 7);
    u32 low = device_read(&base[0]);
    u64 high = (low & 6) == 4 ? device_read(&base[1]) : 0;
    u64 at = (high << 32 | (low & ~15u)) + (where & ~7u);
    /* It can be at any address, so it gets a place where the devices of bus 1
     * would be, which we do not look at. */
    u64 place = boot->pci + (256 + (u64)(d - devices)) * PAGE;
    return space_show_kernel(place, at & ~(u64)(PAGE - 1), PAGE)
               ? (volatile u32 *)(DIRECT + place + at % PAGE)
               : 0;
}

/* Line and trap have the number of the device. Trap 0 of the devices is that of
 * the monitor. */
i64 device_interrupt(struct process *p, struct object *o) {
    enum { WIDE = 1 << 23 }; /* MSI: the address has 64 bits */
    struct device *d = (struct device *)o;
    u32 n = (u32)(d - devices), trap = n + 1;
    if (d->driver != p) return NOT_ALLOWED;
    volatile u32 *m = find_ability(d->configuration, MSI);
    d->in_table = !m;
    if (!m) m = find_ability(d->configuration, MSI_X);
    d->messages = m;
    if (!m || trap >= DEVICES ||
        !interrupt_allow(n, d->number, TRAP_DEVICE + trap,
                         boot->processors[0]))
        return NO_ROOM;
    messages(d, 0);
    if (d->in_table) {
        volatile u32 *entry = first_message(d);
        if (!entry) return NO_ROOM;
        device_write(&entry[0], interrupt_address(n));
        device_write(&entry[1], 0);
        device_write(&entry[2], 0);
        device_write(&entry[3], device_read(&entry[3]) & ~1u); /* the others stay masked, as after a reset */
    } else {
        int wide = (device_read(m) & WIDE) != 0;
        device_write(&m[1], interrupt_address(n));
        if (wide) device_write(&m[2], 0);
        device_write16(&m[wide ? 3 : 2], 0);
    }
    messages(d, 1);
    return interrupt_open(p, trap);
}

/* The order is what matters: it begins nothing new, then what it has begun
 * comes to its end, and then its pages belong to somebody else. */
int devices_release(struct process *p) {
    int certain = 1;
    for (u32 i = 0; i < DEVICES; i++) {
        struct device *d = &devices[i];
        if (d->driver != p) continue;
        command(d, NO_OLD_INTERRUPTS);
        if (d->messages) messages(d, 0);
        d->driver = 0;
        int quiet = !d->messages || interrupt_forbid(i);
        d->messages = 0;
        if (domain_end(&d->domain) && quiet) continue;
        d->lost = 1;
        certain = 0;
        log("nucleus: a device does not let go of its memory. %u pages stay "
            "taken for ever\n", p->space.pages);
    }
    return certain;
}
void device_unused(struct object *o) { o->kind = NOTHING; }

/* Reading the unit takes a while, so not each time. */
void devices_look(void) {
    static u64 next, silent_until;
    if (!iommu_works()) return;
    u64 now = ticks(), millisecond = boot->ticks_per_ms;
    struct refused r;
    if (now < next) return;
    next = now + 10 * millisecond;
    if (!iommu_refused(&r) || now < silent_until) return;
    silent_until = now + 1000 * millisecond;
    if (r.interrupt)
        log("nucleus: device %02x:%02x.%u was refused an interrupt, reason %x\n",
            r.device >> 8, r.device >> 3 & 31, r.device & 7, r.reason);
    else
        log("nucleus: device %02x:%02x.%u was refused the address %llx\n",
            r.device >> 8, r.device >> 3 & 31, r.device & 7, r.address);
}
