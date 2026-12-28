/* device.c — see device.h */
#include "device.h"
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/paging.h"
#include "../../lib/kernel/log.h"
#include "iommu.h"

/* where a field is in the configuration registers (PCI, section 6.1) */
enum { MAKER = 0x00, COMMAND = 0x04, KIND = 0x08, HEADER = 0x0e, BASE = 0x10 };
enum { ANSWERS = 1 << 1, USES_MEMORY = 1 << 2, NO_OLD_INTERRUPTS = 1 << 10 };

static struct device {
    struct object object;
    volatile u8 *configuration;
    struct process *driver; /* 0: nobody has got memory for it */
    struct domain domain;
    u16 number;
    int lost; /* nobody knows what it still does */
} devices[DEVICES];
static const struct boot_info *boot;

static u32 read(volatile u8 *c, u32 field) {
    return *(volatile u32 *)(c + field);
}
static void command(struct device *d, u32 bits) {
    *(volatile u16 *)(d->configuration + COMMAND) = (u16)bits;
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
        volatile u16 *command = (volatile u16 *)(c + COMMAND);
        *command = (u16)(*command & ~USES_MEMORY);
        (void)read(c, COMMAND);
    }
}

static const char *limit_devices(void) {
    if (!space_show_kernel(boot->iommu, PAGE))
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
        wrong = space_show_kernel(b->pci, 256 * PAGE)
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
    u32 low = base[0], high = (low & 6) == 4 ? base[1] : 0;
    if (low & 1) return WRONG_STATE; /* it has ports, not memory */
    base[0] = ~0u;
    u64 bytes = (u64)(~(base[0] & ~15u) + 1u);
    base[0] = low;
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

/* The order is what matters: it begins nothing new, then what it has begun
 * comes to its end, and then its pages belong to somebody else. */
int devices_release(struct process *p) {
    int certain = 1;
    for (u32 i = 0; i < DEVICES; i++) {
        struct device *d = &devices[i];
        if (d->driver != p) continue;
        command(d, NO_OLD_INTERRUPTS);
        d->driver = 0;
        if (domain_end(&d->domain)) continue;
        d->lost = 1;
        certain = 0;
        log("nucleus: a device does not let go of its memory. %u pages stay "
            "taken for ever\n", p->space.pages);
    }
    return certain;
}
void device_unused(struct object *o) { o->kind = NOTHING; }

void devices_look(void) {
    static u64 said;
    u16 device;
    u64 address;
    if (!iommu_refused(&device, &address)) return;
    u64 now = ticks();
    if (said && now - said < 1000 * boot->ticks_per_ms) return;
    said = now;
    log("nucleus: device %02x.%u was refused the address %llx\n", device >> 3,
        device & 7, address);
}
