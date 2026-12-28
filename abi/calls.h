/* calls.h — what a program can ask of the nucleus. Both are compiled with this.
 *
 * A program puts the number of the call and up to five values into registers, and
 * executes an instruction for it. arch/x86_64/call.h and arch/aarch64/call.h say
 * which. Then one register has the result: below 0 it is a refusal. All others
 * stay as they were.
 *
 * A handle is a number that means something only for the program that has it.
 * Times are nanoseconds since the machine was started, and always a point in
 * time, never a length. */
#pragma once
#include "../lib/base/base.h"

enum call {
    CALL_END = 1, /* result: this program is done */
    CALL_LOG,     /* text, bytes: a line for the log, LOG_LINE at most */
    CALL_CLOCK,   /* 0 -> the time, 1 -> the same counted from 1970 */
    CALL_WAIT,    /* until, struct happening * */

    CALL_PROCESS_CREATE,  /* name, bytes, most pages -> handle */
    CALL_MEMORY_ADD,      /* struct memory_order * */
    CALL_PROCESS_START,   /* process, entry, stack, argument */
    CALL_PROCESS_STOP,    /* process: everything it had is given back */
    CALL_PROCESS_ASK,     /* process, struct process_report * */
    CALL_GRANT,           /* process, handle of mine, rights -> its handle */
    CALL_REVOKE,          /* process, its handle */
    CALL_CLOSE,           /* handle of mine */

    CALL_ENDPOINT_CREATE, /* -> handle. The creator is the first receiver */
    CALL_ENDPOINT_BIND,   /* endpoint, process that may take, or 0: nobody */
    CALL_SEND,    /* endpoint, from, bytes, until, room for the answer: the larger
                   * one of both sizes counts as memory of the client
                   * -> number of the request */
    CALL_COLLECT, /* request, to, room -> bytes of the answer */
    CALL_TAKE,    /* endpoint, to, room, struct taken * -> bytes */
    CALL_REPLY,   /* request, from, bytes */

    CALL_MEMORY_MORE, /* address, bytes: new pages for the program itself. If
                       * they are more than its limit allows, it gets none */
    /* The next three are for the first program only. */
    CALL_MEMORY_KEEP,   /* address, bytes: new pages that never go away, so
                         * they can be lent */
    CALL_DEVICE_OPEN,   /* kind, as PCI numbers them -> handle */
    CALL_SIGNAL_CREATE, /* -> handle. It is waited for like an interrupt */

    CALL_SIGNAL,           /* signal: whoever has a handle hears of it */
    CALL_DEVICE_REGISTERS, /* device, address: shows them there -> bytes */
    CALL_DEVICE_MEMORY, /* device, address, bytes: new pages that the device
                         * can reach, too, at the same address. Below 512 GiB */
    CALL_DEVICE_INTERRUPT, /* device -> handle to wait for. After the memory */
    CALL_MEMORY_LEND,   /* process, address there, address here, bytes. Only
                         * memory that was lent to this program and never goes
                         * away */
    CALLS
};

enum refusal {
    NO_SUCH_CALL = -1,
    BAD_ADDRESS = -2, /* the program has no such memory, or may not use it so */
    TOO_LARGE = -3,
    NO_SUCH_HANDLE = -4,
    NOT_ALLOWED = -5, /* the handle does not have this right */
    NO_ROOM = -6,     /* no memory, or a limit is reached */
    NO_SUCH_REQUEST = -7,
    NOT_YET = -8,  /* there is no answer, or nothing to take */
    EXPIRED = -9,  /* nobody has taken the request in time */
    UNKNOWN = -10, /* somebody has taken it. It may have had an effect */
    WRONG_STATE = -11 /* such a process cannot be started or changed any more */
};

enum { LOG_LINE = 200, MESSAGE = 65536, REQUESTS_EACH = 64, HANDLES_EACH = 128 };
#define FOR_EVER (~0ull)

enum right {
    MAY_SEND = 1,
    MAY_TAKE = 2, /* if it is also the receiver at that moment */
    MAY_MANAGE = 4
};

/* What wait() reports. The same thing comes again until it is dealt with. */
struct happening {
    enum { TIME_IS_OVER, REQUEST_HAS_ENDED, CHILD_HAS_ENDED, ENDPOINT_HAS,
           INTERRUPT_CAME /* this one is reported only once */ } kind;
    u32 unused;
    i64 which; /* the request, or the handle */
};

struct taken {
    u64 request;
    u32 client, unused; /* the number of the process that has sent it */
};

struct memory_order {
    i64 process;
    u64 address, bytes; /* the first is a multiple of 4096 */
    u64 from, from_bytes; /* these are copied, the rest is 0 */
    u32 may_write, may_run;
};

struct process_report {
    enum { PROCESS_NEW, PROCESS_RUNS, PROCESS_ENDED, PROCESS_STOPPED,
           PROCESS_FAILED } state;
    u32 number;
    i64 result;               /* if it has ended by itself */
    u64 trap, at, address;    /* if one of its instructions has failed */
    u64 pages, nanoseconds;   /* what it has now, and the time that it had */
};

/* ---- where a program finds things ---- */
#define PROGRAM_END 0x00007ffffffff000ull
#define PROGRAM_STACK_TOP PROGRAM_END
enum { PROGRAM_STACK_PAGES = 16 }; /* and below them nothing is mapped */
/* Only the first program has these. Its argument is the size of the bundle. The
 * settings are lines "key=value", with a 0 at the end. */
#define PROGRAM_BUNDLE 0x0000100000000000ull
#define PROGRAM_SETTINGS (PROGRAM_BUNDLE - PAGE)
/* the network card (ring.h), if there is one, and its interrupt is this handle
 * */
#define PROGRAM_NET 0x0000080000000000ull
enum { PROGRAM_NET_INTERRUPT = 1 << 8 | 1 };
