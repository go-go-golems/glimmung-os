/* main.c — the loader. The firmware starts it from the boot partition. It
 * reads the nucleus, puts it into memory, writes down what a kernel has to
 * know (bootinfo.h), leaves the firmware and jumps. */
#include "../../arch/x86_64/cpu.h"
#include "../image.h"
#include "efi.h"

static struct efi_system *efi;
/* 1 after the first attempt to leave: from then on the firmware may only be
 * asked for its memory map (UEFI 2.10, section 7.4.6) */
static int leaving;

static void say(const char *format, ...) {
    if (leaving) return;
    char line[200];
    wide out[2 * sizeof line];
    struct text t = { line, sizeof line, 0 };
    va_list args;
    va_start(args, format);
    put_list(&t, format, args);
    va_end(args);
    size_t n = 0;
    for (size_t i = 0; i < t.length; i++) {
        if (line[i] == '\n') out[n++] = '\r';
        out[n++] = (u8)line[i];
    }
    out[n] = 0;
    efi->output->write(efi->output, out);
}

_Noreturn static void give_up(const char *why) {
    say("loader: %s. Nothing is started.\n", why);
    stop_here();
}

static u64 pages(u64 n) {
    u64 memory;
    if (efi->boot->allocate_pages(0, 2 /* loader data */, n, &memory))
        give_up("the firmware has no memory left");
    memset((void *)memory, 0, n * PAGE);
    return memory;
}

/* ---- files on the partition that the loader came from ---- */
static struct efi_file *open_root(void *image) {
    const struct guid loaded_id = LOADED_IMAGE_ID, volume_id = VOLUME_ID;
    struct efi_loaded_image *loaded;
    struct efi_volume *volume;
    struct efi_file *root;
    if (efi->boot->handle_protocol(image, &loaded_id, (void **)&loaded) ||
        efi->boot->handle_protocol(loaded->device, &volume_id,
                                   (void **)&volume) ||
        volume->open(volume, &root))
        give_up("the boot partition cannot be opened");
    return root;
}

/* how many bytes of the file are in memory at to now; at most room */
static u64 read_file(struct efi_file *root, const wide *name, void *to,
                     u64 room) {
    struct efi_file *f;
    if (root->open(root, &f, name, FILE_READ, 0)) return 0;
    u64 bytes = room;
    if (f->read(f, &bytes, to)) bytes = 0;
    f->close(f);
    return bytes;
}

/* ---- the memory map ---- */
enum { MAP_PAGES = 16 };

static u64 read_map(struct boot_info *boot) {
    u64 key;
    u32 version;
    boot->map_bytes = MAP_PAGES * PAGE;
    if (efi->boot->memory_map(&boot->map_bytes, (void *)boot->map, &key,
                              &boot->map_stride, &version))
        give_up("the firmware does not tell its memory map");
    return key;
}

/* The two sets of page tables that bootinfo.h describes. */
static void build_tables(struct boot_info *boot, struct region *r,
                         const struct image *image, u64 copied_to, u64 stack) {
    u64 own = take_pages(r, 1), firmware = take_pages(r, 1);
    int ok = own && firmware;
    ok = ok && map_image(r, own, image, copied_to);
    ok = ok && map(r, own, STACK_TOP - STACK_PAGES * PAGE, stack,
                   STACK_PAGES * PAGE, MAP_WRITE | MAP_NO_RUN);
    u64 count = boot->map_bytes / boot->map_stride;
    for (u64 i = 0; ok && i < count;) {
        /* neighbours together, so that large pages fit more often */
        const struct firmware_range *f =
            range_at((void *)boot->map, boot->map_stride, i++);
        if (!is_memory(f->type)) continue;
        u64 start = f->start, end = start + f->pages * PAGE;
        for (; i < count; i++) {
            f = range_at((void *)boot->map, boot->map_stride, i);
            if (!is_memory(f->type) || f->start != end) break;
            end += f->pages * PAGE;
        }
        ok = map(r, own, DIRECT + start, start, end - start,
                 MAP_WRITE | MAP_NO_RUN);
        /* what lies above 4 GiB; the loop below maps everything under it */
        if (ok && end > 1ull << 32) {
            if (start < 1ull << 32) start = 1ull << 32;
            ok = map(r, firmware, start, start, end - start, MAP_WRITE);
        }
    }
    ok = ok && map(r, firmware, 0, 0, 1ull << 32, MAP_WRITE);
    if (!ok) give_up("there is too little room for the page tables");
    /* the kernel's half is the same in both: the upper 256 entries */
    memcpy((u64 *)firmware + 256, (u64 *)own + 256, 256 * sizeof(u64));
    boot->tables = own;
    boot->firmware_tables = firmware;
}

static void use(struct boot_info *boot, u64 start, u64 pages, enum use what) {
    boot->used[boot->used_count++] =
        (struct used_range){ .start = start, .pages = pages, .use = what };
}

static u64 measure_clock(void) {
    enum { MICROSECONDS = 20000 };
    u64 before = ticks();
    efi->boot->stall(MICROSECONDS);
    return (ticks() - before) / (MICROSECONDS / 1000);
}

/* the number of the processor that executes this */
static u32 this_processor(void) { return cpuid(1, 0).b >> 24; }

EFI efi_status efi_main(void *self, struct efi_system *system) {
    u64 started = ticks();
    efi = system;
    efi->boot->set_watchdog(0, 0, 0, 0);
    say("\nloader: Glimmung OS\n");
    struct efi_file *root = open_root(self);

    /* the nucleus's file. One byte more than allowed: then it is too large */
    enum { FILE_ROOM = 4096 };
    void *file = (void *)pages(FILE_ROOM + 1);
    u64 bytes = read_file(root, L"nucleus.elf", file, FILE_ROOM * PAGE + 1);
    if (!bytes) give_up("there is no nucleus.elf");
    if (bytes > FILE_ROOM * PAGE) give_up("nucleus.elf is too large");
    struct image image;
    const char *wrong = image_check(&image, file, bytes);
    if (wrong) {
        say("loader: nucleus.elf, %llu bytes: %s\n", bytes, wrong);
        give_up("there is no kernel to start");
    }

    /* everything that the nucleus gets lies together in one region */
    enum { TABLE_PAGES = 512, RECORD_PAGES = 1 + MAP_PAGES + 1 };
    u64 record = pages(RECORD_PAGES), stack = pages(STACK_PAGES);
    struct region image_room = { pages(image.pages), 0, 0 },
                  tables = { pages(TABLE_PAGES), 0, 0 };
    image_room.end = image_room.next + image.pages * PAGE;
    tables.end = tables.next + TABLE_PAGES * PAGE;

    struct boot_info *boot = (void *)record;
    *boot = (struct boot_info){ .magic = BOOT_MAGIC,
                                .version = BOOT_VERSION,
                                .size = sizeof *boot,
                                .processor_count = 1,
                                .processors = { this_processor() },
                                .map = record + PAGE,
                                .firmware_services = (u64)efi->runtime,
                                .loader_started = started,
                                .ticks_per_ms = measure_clock() };
    boot->settings = record + (1 + MAP_PAGES) * PAGE;
    boot->settings_bytes = read_file(root, L"glimmung.cfg",
                                     (void *)boot->settings, PAGE - 1);
    const struct guid acpi = ACPI_ID;
    for (u64 i = 0; i < efi->table_count; i++)
        if (!memcmp(&efi->tables[i].id, &acpi, sizeof acpi))
            boot->acpi_root = (u64)efi->tables[i].table;

    u64 copied_to = image_copy(&image, &image_room);
    use(boot, copied_to, image.pages, USE_IMAGE);
    use(boot, stack, STACK_PAGES, USE_STACK);
    use(boot, tables.next, TABLE_PAGES, USE_TABLES);
    use(boot, record, RECORD_PAGES, USE_RECORD);
    /* allocating changes how the map is divided, but not where memory is */
    read_map(boot);
    build_tables(boot, &tables, &image, copied_to, stack);
    say("loader: nucleus.elf, %llu bytes, goes to %llx and starts at %llx\n",
        bytes, copied_to, image.entry);

    /* Leave the firmware. It accepts that only from someone who knows the
     * newest map, and the first attempt can itself change the map. */
    efi_status status;
    int tries = 0;
    do {
        u64 key = read_map(boot);
        leaving = 1;
        status = efi->boot->exit_boot_services(self, key);
    } while (status == EFI_INVALID_PARAMETER && ++tries < 4);
    if (status) give_up("the firmware does not let go");

    /* From here on there is no firmware to print with. Bit 11 of this register
     * allows page tables to say "do not run" (SDM volume 3A, 2.2.1). */
    enum { EFER = 0xc0000080 };
    write_msr(EFER, read_msr(EFER) | 1 << 11);
    boot->loader_finished = ticks();
    __asm__ volatile("cli\n\t"
                     "mov %0, %%cr3\n\t"
                     "mov %1, %%rsp\n\t"
                     "jmp *%2"
                     ::"r"(boot->firmware_tables), "r"(STACK_TOP),
                     "r"(image.entry), "D"(record)
                     : "memory");
    __builtin_unreachable();
}
