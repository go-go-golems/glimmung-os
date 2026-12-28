/* storage.h — a card reader, or any other disk at the USB controller. It has to
 * know the protocol "Bulk-Only Transport", as they all do.
 *
 * We count in blocks of 4096 bytes, whatever the size of the disk's sectors is.
 * Everything here waits until it is done, and the monitor does nothing else
 * meanwhile. */
#pragma once
#include "device.h"

/* Looks for a reader. The controller has to be started and the devices listed
 * before. 0, or why there is none. */
const char *storage_start(void);
/* The controller is going to be started again: nothing works until the next
 * storage_start(). */
void storage_forget(void);
/* Looks whether there is a card in it, and how large that is. 0, or why it
 * cannot be used. */
const char *storage_card(void);
u64 storage_blocks(void);
/* Counts the cards. Another number: it may be another card, or it was away. */
u32 storage_number(void);
u32 storage_sector(void); /* bytes */

/* 1 if it has worked. After a failure nothing works until storage_card() has
 * looked again, because it may be another card now. */
enum { STORAGE_MOST = 64 }; /* blocks at once */
int storage_read(u64 block, u32 n, void *to);
int storage_write(u64 block, u32 n, const void *from);
/* returns when everything that was written is safe */
int storage_flush(void);
