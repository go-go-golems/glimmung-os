/* save.h — the history on the memory card. The database in memory stays the one
 * that everybody works with. About once a second its new rows go to the card, in
 * a second database called "kept". */
#pragma once
#include "history.h"

/* From the monitor's loop. starts: how often the USB controller was started. A
 * reader has to be looked for after each start. 0: there is no controller. */
void save_look(u32 starts);
int save_works(void);
/* There are new rows. now: they are worth more than those of any second. */
void save_news(int now);
/* The database in memory is a new one, and knows nothing of the card. */
void save_forget(void);
/* as JSON: how much is on the card, or why nothing is */
void save_describe(struct text *t);
