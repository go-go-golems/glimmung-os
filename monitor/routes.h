/* routes.h — what can be asked of the monitor. The table in routes.c lists it. */
#pragma once
#include "../lib/net/http.h"
#include "nucleus.h"

/* Takes the memory for uploads from r. 0: there is too little. */
int routes_start(const struct boot_info *boot, struct nucleus *nucleus,
                 struct region *r);
/* Starts the nucleus that the loader has brought along. 0, or why not. */
const char *routes_first_nucleus(void);
/* Passes on the nucleus's log, and notices a crash. */
void routes_watch_nucleus(void);
/* Does what has to wait until an answer is on its way. */
void routes_look(void);
