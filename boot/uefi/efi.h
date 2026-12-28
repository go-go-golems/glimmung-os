/* efi.h — the parts of the UEFI firmware's interface that we use, from the
 * UEFI specification 2.10. Its functions follow Microsoft's calling convention,
 * also when a kernel calls them that was compiled for another one.
 *
 * Functions we never call are void pointers: only their place counts. */
#pragma once
#include "../../arch/cpu.h"
#include "../../lib/base/base.h"

#define EFI FIRMWARE_CALL
typedef unsigned short wide; /* the firmware's text has 16 bits a character */
typedef u64 efi_status;
#define EFI_FAILED(n) (1ull << 63 | (n))
#define EFI_INVALID_PARAMETER EFI_FAILED(2)
#define EFI_NOT_FOUND EFI_FAILED(14)

struct guid {
    u32 a;
    u16 b, c;
    u8 d[8];
};

struct efi_header {
    u64 signature;
    u32 revision, size, crc, unused;
};

/* section 12.4 */
struct efi_text_output {
    void *reset;
    EFI efi_status (*write)(struct efi_text_output *, const wide *);
};

/* section 8: these stay callable after the firmware is gone otherwise */
enum { VARIABLE_KEPT = 1, VARIABLE_BOOT = 2, VARIABLE_RUNTIME = 4 };
enum { RESET_COLD, RESET_WARM, RESET_OFF };
struct efi_time {
    u16 year;
    u8 month, day, hour, minute, second, unused;
    u32 nanosecond;
    short zone; /* minutes from UTC, or 2047: it is not known */
    u8 summer, unused2;
};
struct efi_runtime {
    struct efi_header header;
    EFI efi_status (*get_time)(struct efi_time *, void *capabilities);
    void *set_time, *get_wakeup, *set_wakeup, *set_virtual_map,
        *convert_pointer;
    EFI efi_status (*get_variable)(const wide *name, const struct guid *,
                                   u32 *attributes, u64 *bytes, void *data);
    void *next_variable;
    EFI efi_status (*set_variable)(const wide *name, const struct guid *,
                                   u32 attributes, u64 bytes, const void *data);
    void *next_count;
    EFI void (*reset)(u32 kind, efi_status, u64 bytes, const void *data);
};

/* section 7 */
struct efi_boot {
    struct efi_header header;
    void *raise_priority, *restore_priority;
    EFI efi_status (*allocate_pages)(u32 how, u32 type, u64 pages, u64 *memory);
    void *free_pages;
    EFI efi_status (*memory_map)(u64 *bytes, void *map, u64 *key, u64 *stride,
                                 u32 *version);
    void *allocate, *free;
    void *create_event, *set_timer, *wait_for_event, *signal_event,
        *close_event, *check_event;
    void *install_protocol, *reinstall_protocol, *uninstall_protocol;
    EFI efi_status (*handle_protocol)(void *handle, const struct guid *,
                                      void **interface);
    void *reserved, *notify_protocol, *locate_handle, *locate_path,
        *install_table;
    void *load_image, *start_image, *exit, *unload_image;
    EFI efi_status (*exit_boot_services)(void *image, u64 key);
    void *next_count;
    EFI efi_status (*stall)(u64 microseconds);
    EFI efi_status (*set_watchdog)(u64 seconds, u64 code, u64 bytes,
                                   const wide *);
};

struct efi_table {
    struct guid id;
    void *table;
};

struct efi_system {
    struct efi_header header;
    wide *vendor;
    u32 revision;
    void *input_handle, *input, *output_handle;
    struct efi_text_output *output;
    void *error_handle, *error;
    struct efi_runtime *runtime;
    struct efi_boot *boot;
    u64 table_count;
    struct efi_table *tables;
};

/* sections 9.1 and 13.4 */
struct efi_loaded_image {
    u32 revision;
    void *parent;
    struct efi_system *system;
    void *device;
};
#define LOADED_IMAGE_ID \
    { 0x5b1b31a1, 0x9562, 0x11d2, \
      { 0x8e, 0x3f, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

struct efi_file {
    u64 revision;
    EFI efi_status (*open)(struct efi_file *, struct efi_file **, const wide *,
                           u64 mode, u64 attributes);
    EFI efi_status (*close)(struct efi_file *);
    EFI efi_status (*delete)(struct efi_file *);
    EFI efi_status (*read)(struct efi_file *, u64 *bytes, void *);
    EFI efi_status (*write)(struct efi_file *, u64 *bytes, const void *);
    void *get_position;
    EFI efi_status (*set_position)(struct efi_file *, u64);
};
#define FILE_READ 1ull
#define FILE_WRITE 2ull
#define FILE_CREATE (1ull << 63)

struct efi_volume {
    u64 revision;
    EFI efi_status (*open)(struct efi_volume *, struct efi_file **root);
};
#define VOLUME_ID \
    { 0x964e5b22, 0x6459, 0x11d2, \
      { 0x8e, 0x39, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b } }

#define ACPI_ID \
    { 0x8868e871, 0xe4f1, 0x11d3, \
      { 0xbc, 0x22, 0, 0x80, 0xc7, 0x3c, 0x88, 0x81 } }
