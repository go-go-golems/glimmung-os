/* main.c — the loader. The firmware starts it from the boot partition. It
 * reads a kernel, puts it into memory, writes down what a kernel has to know
 * (bootinfo.h), leaves the firmware and jumps. The kernel is the nucleus, or
 * for development the monitor, which then starts the nucleus. */
#include "../../arch/x86_64/cpu.h"
#include "../acpi.h"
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

/* n pages below the address highest. Their contents are random. */
static u64 pages(u64 n, u64 highest) {
    enum { AT_MOST = 1, LOADER_DATA = 2 };
    u64 memory = highest;
    if (efi->boot->allocate_pages(AT_MOST, LOADER_DATA, n, &memory) || !memory)
        give_up("the firmware has no memory left");
    return memory;
}
#define ANYWHERE (~0ull)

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

/* how many bytes of the file have been copied to to, at most room */
static u64 read_file(struct efi_file *root, const wide *name, void *to,
                     u64 room) {
    struct efi_file *f;
    if (root->open(root, &f, name, FILE_READ, 0)) return 0;
    u64 bytes = room;
    if (f->read(f, &bytes, to)) bytes = 0;
    f->close(f);
    return bytes;
}

struct file {
    void *start;
    u64 bytes;
};
static struct file read_kernel(struct efi_file *root, const wide *name,
                               const char *shown) {
    enum { MOST = 16 << 20 }; /* one page more: then it is too large */
    struct file f = { (void *)pages(MOST / PAGE + 1, ANYWHERE), 0 };
    f.bytes = read_file(root, name, f.start, MOST + 1);
    if (f.bytes && f.bytes <= MOST) return f;
    say("loader: %s is %s\n", shown, f.bytes ? "too large" : "missing");
    give_up("there is no kernel to start");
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
        crash.kernel[sizeof crash.kernel - 1] = 0;
        put(&t, "loader: the run before this one crashed\nloader: %s, build ",
            crash.kernel);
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

/* ---- describing the machine ---- */
static u64 read_map(struct boot_info *boot, u64 room) {
    u64 key;
    u32 version;
    boot->map_bytes = room;
    if (efi->boot->memory_map(&boot->map_bytes, (void *)boot->map, &key,
                              &boot->map_stride, &version))
        give_up("the firmware does not tell its memory map");
    return key;
}

static void use(struct boot_info *boot, u64 start, u64 pages, enum use what) {
    boot->used[boot->used_count++] =
        (struct used_range){ .start = start, .pages = pages, .use = what };
}

/* If something else gets the processor in between, a measurement is too long,
 * and so would be every waiting time of both kernels. It is never too short. So
 * the smallest of ten counts. */
static u64 measure_clock(void) {
    enum { TIMES = 10, MILLISECONDS = 2 };
    u64 least = ~0ull;
    for (int i = 0; i < TIMES; i++) {
        u64 before = ticks();
        efi->boot->stall(MILLISECONDS * 1000);
        least = MIN(least, ticks() - before);
    }
    return least / MILLISECONDS;
}

/* Seconds since 1970, or 0: the firmware does not know the time. The clock of a
 * PC says nothing about its zone, and Linux sets it to UTC. */
static u64 read_clock(void) {
    struct efi_time t;
    if (efi->runtime->get_time(&t, 0) || t.year < 1970) return 0;
    /* A year that begins in March ends with the day that not every year has.
     * Its months then have 153 days in five. */
    u64 march = t.month > 2, year = t.year - !march,
        month = march ? t.month - 3u : t.month + 9u;
    u64 days = year * 365 + year / 4 - year / 100 + year / 400 +
               (month * 153 + 2) / 5 + t.day - 1 - 719468;
    return ((days * 24 + t.hour) * 60 + t.minute) * 60 + t.second;
}

static u64 find_acpi(void) {
    const struct guid acpi = ACPI_ID;
    for (u64 i = 0; i < efi->table_count; i++)
        if (!memcmp(&efi->tables[i].id, &acpi, sizeof acpi))
            return (u64)efi->tables[i].table;
    return 0;
}

/* With monitor=on in glimmung.cfg, two kernels share the machine. The monitor
 * gets memory of its own and starts the nucleus by itself. */
static int monitor_wanted(const char *settings, u64 *memory) {
    char value[16];
    if (!setting(settings, "monitor", value, sizeof value) ||
        !same_text(value, "on"))
        return 0;
    u64 mebibytes = 0;
    if (setting(settings, "monitor_memory", value, sizeof value))
        for (const char *c = value; *c >= '0' && *c <= '9'; c++)
            mebibytes = mebibytes * 10 + (u64)(*c - '0');
    *memory = (mebibytes ? mebibytes : 256) << 20;
    return 1;
}

EFI efi_status efi_main(void *self, struct efi_system *system) {
    static u8 settings[PAGE], map[8 * PAGE];
    enum { NEXT_KERNEL = 32 << 20, LOW_END = 0xa0000 };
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

    struct boot_info draft = {
        .boot_number = boot_number,
        .start_number = 1,
        .crashes_in_a_row = crashes,
        .map = (u64)map,
        .firmware_services = (u64)efi->runtime,
        .acpi_root = find_acpi(),
        .settings = (u64)settings,
        .serial_port = 0x3f8,
        .loader_started = started,
        .clock = read_clock(),
        .ticks_per_ms = measure_clock(),
    };
    draft.settings_bytes =
        read_file(root, L"glimmung.cfg", settings, sizeof settings - 1);
    draft.pci = acpi_pci(draft.acpi_root);
    draft.iommu = acpi_iommu(draft.acpi_root);
    draft.processor_count =
        acpi_processors(draft.acpi_root, this_processor(), draft.processors,
                        COUNT(draft.processors));

    /* the kernel that this loader starts */
    u64 memory = 0;
    int monitor = monitor_wanted((char *)settings, &memory);
    const char *name = monitor ? "monitor.elf" : "nucleus.elf";
    struct file file =
        read_kernel(root, monitor ? L"monitor.elf" : L"nucleus.elf", name);
    struct image image;
    const char *wrong = image_check(&image, file.start, file.bytes);
    if (wrong) {
        say("loader: %s, %llu bytes: %s\n", name, file.bytes, wrong);
        give_up("there is no kernel to start");
    }
    struct file programs = read_kernel(root, L"programs.bin", "programs.bin");
    draft.bundle = (u64)programs.start;
    draft.bundle_bytes = programs.bytes;
    if (monitor) {
        struct file nucleus = read_kernel(root, L"nucleus.elf", "nucleus.elf");
        draft.next_kernel = (u64)nucleus.start;
        draft.next_kernel_bytes = nucleus.bytes;
        use(&draft, pages(NEXT_KERNEL / PAGE, ANYWHERE), NEXT_KERNEL / PAGE,
            USE_NEXT_KERNEL);
    } else /* what is left over belongs to the nucleus like all other memory */
        memory = (image.pages + 1024) * PAGE +
                 ROUND_UP(programs.bytes, PAGE);
    use(&draft, pages(START_PAGES, LOW_END), START_PAGES, USE_START_CODE);

    /* Everything that the kernel gets lies together. From here on, allocating
     * more would only change how the map is divided, not where memory is. */
    struct region room = { pages(memory / PAGE, ANYWHERE), 0, 0 };
    room.end = room.next + memory / PAGE * PAGE;
    read_map(&draft, sizeof map);
    u64 begin = room.next, record = place_kernel(&room, &image, &draft);
    if (!record) give_up("there is too little room for the kernel");
    struct boot_info *boot = (void *)record;
    if (monitor)
        use(boot, room.next, (room.end - room.next) / PAGE, USE_OWN_MEMORY);
    say("loader: %s, %llu bytes, goes to %llx and starts at %llx\n", name,
        file.bytes, begin, image.entry);

    /* Leave the firmware. It accepts that only from someone who knows the
     * newest map, and the first attempt can itself change the map. */
    efi_status status;
    int tries = 0;
    u64 map_room = draft.map_bytes + MAP_SPARE;
    do {
        u64 key = read_map(boot, map_room);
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
