/* layout.c — the monitor reads structures in the memory of the nucleus. It
 * finds the right fields only if both were compiled from the same headers. So
 * each kernel has a number that tools/build.sh computes from these headers, and
 * the monitor compares its own with that in the file of a new nucleus. */
#include "../../boot/bootinfo.h"
#include "../../boot/crash.h"
#include "../../nucleus/execution/process.h"
#include "../../nucleus/ipc/endpoint.h"
#include "../../nucleus/memory/frames.h"
#include "events.h"
#include "layout.h"
#include "log.h"
#include "stop.h"

const u64 the_layout = LAYOUT;
