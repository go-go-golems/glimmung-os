/* space.h — the memory that one program can see. Its lower half belongs to the
 * program. The upper half shows the nucleus, is the same in every space, and
 * cannot be used by a program. */
#pragma once
#include "../../boot/bootinfo.h"

struct space {
    u64 tables;      /* the physical address of its first table, 0: none */
    u32 pages, most; /* frames that belong to it, with its tables, and the limit */
};
#define SPACE_END 0x0000800000000000ull /* programs live below */

/* Shows registers of a device to the nucleus, at DIRECT + place. For most of
 * them place is their physical address. Below 512 GiB: above, a part could be
 * missing in spaces that exist already. 0: no room. */
int space_show_kernel(u64 place, u64 physical, u64 bytes);
/* kernel: tables whose upper half every space gets */
void spaces_start(u64 kernel);
int space_start(struct space *s, u32 most);
/* A new page at this address, filled with 0, or 0: there is one already, the
 * limit is reached, or no frame is left. rights: MAP_WRITE, MAP_NO_RUN. The
 * result is where the nucleus sees it. */
void *space_add(struct space *s, u64 address, u64 rights);
/* The same for memory that belongs to somebody else and is only shown to it. It
 * can read it, and with MAP_WRITE also change it. 0: no room for the tables. */
int space_lend(struct space *s, u64 address, u64 physical, u64 bytes,
               u64 rights);
/* New pages that belong to nobody and never go away, lent to this space. */
int space_keep(struct space *s, u64 address, u64 bytes);
/* Lends on what was lent to a space. 0: it was not, or there is no room. */
int space_lend_on(const struct space *from, u64 mine, struct space *to,
                  u64 address, u64 bytes);
/* A frame that counts as one of the program's, but that it does not see: its
 * physical address, or 0. And back. */
u64 space_borrow(struct space *s);
void space_return(struct space *s, u64 frame);
/* All its frames go back. The processor must not be using it. */
void space_end(struct space *s);

/* An address that a program names is only a number. These two follow its own
 * tables and copy what it may use itself. 0: not all of it is there. */
int space_read(const struct space *s, u64 from, void *to, u64 bytes);
int space_write(const struct space *s, u64 to, const void *from, u64 bytes);
