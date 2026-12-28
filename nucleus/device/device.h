/* device.h — a PCI device in the hands of one program. The program sees the
 * registers, and the device sees only memory that the program got for it. */
#pragma once
#include "../execution/process.h"

/* Before any program runs. */
void devices_start(const struct boot_info *boot);

/* These are the calls of abi/calls.h. */
i64 device_open(struct process *p, u32 kind);
i64 device_registers(struct process *p, struct object *device, u64 at);
i64 device_memory(struct process *p, struct object *device, u64 at, u64 bytes);
i64 device_interrupt(struct process *p, struct object *device);

/* The process has got one of these devices, and is ending. Afterwards the
 * device cannot reach its pages any more. 0: that is not certain, so the pages
 * must stay where they are for ever. */
int devices_release(struct process *p);
/* the last handle is closed */
void device_unused(struct object *o);
/* Says in the log if a device has tried something that it may not. */
void devices_look(void);
