/* processor.h — put the processor into the state that a kernel relies on. */
#pragma once
#include "../../lib/base/base.h"

/* Changes to the page tables at this physical address and sets every control
 * register to a value of ours, whatever was in it before. */
void processor_start(u64 tables);
