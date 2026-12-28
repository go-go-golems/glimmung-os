/* main.c — the loader. The firmware starts it from the boot partition. It
 * reads the nucleus, puts it into memory, writes down what a kernel has to
 * know (bootinfo.h), leaves the firmware and jumps. */
#include "../../arch/x86_64/cpu.h"
#include "../crash.h"
#include "../image.h"
#include "efi.h"

static struct efi_system *efi;
/* 1 after the first attempt to leave: from then on the firmware may only be
 * asked for its memory map (UEFI 2.10, section 7.4.6) */
static int leaving;

static void say_text(const char *text, size_t length) {
    if (leaving) return;
    wide out[102];
    size_t n = 0;
    for (size_t i = 0; i < length; i++) {
        if (text[i] == '\n') out[n++] = '\r';
        out[n++] = (u8)text[i];
        if (n >= COUNT(out) - 2 || i + 1 == length) {
            out[n] = 0;
            efi->output->write(efi->output, out);
            n = 0;
        }
    }
}

static void say(const char *format, ...) {
    char line[200];
    struct text t = { line, sizeof line, 0 };
    va_list args;
    va_start(args, format);
    put_list(&t, format, args);
    va_end(args);
    say_text(line, t.length);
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

/* adds text to the end of a file */
static void append_file(struct efi_file *root, const wide *name,
                        const char *text, u64 bytes) {
    struct efi_file *f;
    if (root->open(root, &f, name, FILE_READ | FILE_WRITE | FILE_CREATE, 0))
        return;
    f->set_position(f, ~0ull); /* the end */
    f->write(f, &bytes, text);
    f->close(f);
}

/* ---- what the runs before this one have left in the firmware ---- */
static const struct guid our_id = GLIMMUNG_ID;
enum { KEPT = VARIABLE_KEPT | VARIABLE_BOOT | VARIABLE_RUNTIME };

static u64 count_boots(void) {
    u64 number = 0, bytes = sizeof number;
    efi->runtime->get_variable(BOOTS_VARIABLE, &our_id, 0, &bytes, &number);
    number++;
    efi->runtime->set_variable(BOOTS_VARIABLE, &our_id, KEPT, sizeof number,
                               &number);
    return number;
}

/* Prints the record of a crash, adds it to a file and only then erases it. How
 * many crashes there were in a row, or 0. */
static u32 report_crash(struct efi_file *root) {
    static struct crash crash;
    static char report[2000];
    u64 bytes = sizeof crash;
    efi_status status = efi->runtime->get_variable(CRASH_VARIABLE, &our_id, 0,
                                                   &bytes, &crash);
    if (status == EFI_NOT_FOUND) return 0;
    struct text t = { report, sizeof report, 0 };
    if (status || bytes != sizeof crash || !crash_is_whole(&crash)) {
        put(&t, "loader: there is a crash record, but it is damaged\n");
        crash.in_a_row = 1;
    } else {
        put(&t, "loader: the run before this one crashed\nloader: build ");
        for (int i = 0; i < 8; i++) put(&t, "%02x", crash.build[i]);
        put(&t, ", boot %llu, %llu ms after it began, crash %u in a row\n",
            crash.boot_number, crash.milliseconds, crash.in_a_row);
        crash_text(&t, &crash, "loader");
        put(&t, "loader: the end of its log was\n");
        /* each line gets a mark, to tell it from this run's log */
        const char *words = crash.last_words;
        for (size_t i = 0; i < sizeof crash.last_words && words[i]; i++)
            put(&t, "%s%c", i == 0 || words[i - 1] == '\n' ? "  | " : "",
                words[i]);
    }
    say_text(report, t.length);
    append_file(root, L"crashes.txt", report, t.length);
    efi->runtime->set_variable(CRASH_VARIABLE, &our_id, KEPT, 0, 0);
    return crash.in_a_row;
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
    u64 boot_number = count_boots();
    u32 crashes = report_crash(root);
    /* Each crash writes into the firmware's flash memory, which wears out. The
     * record is erased, so the next start after this one tries again. */
    if (crashes >= CRASHES_ALLOWED) give_up("it crashed too often in a row");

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
                                .boot_number = boot_number,
                                .crashes_in_a_row = crashes,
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
    if (!build_tables(boot, &tables, &image, copied_to, stack))
        give_up("there is too little room for the page tables");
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
