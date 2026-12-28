/* supervisor.h — services: which there are, who serves them, and what takes the
 * place of what. init does this when it has started everything.
 *
 * It hears lines of text at the endpoint "system". The first one says what is
 * wanted, "install counter", and the rest is what belongs to it. An answer
 * begins with + or with -, and after a - comes a sentence that says why not.
 *
 * A service that has changed a setting says "keep" with an object. init adds
 * the name and passes it on to the store (services/store/main.c).
 *
 * A service has two endpoints. One is for everybody, and what is said there is
 * JSON that nobody here reads. The other one is ours alone:
 *
 *   load NAME, and the source     -> + its description as JSON
 *   compare, and the description  -> + if it can take the place of that one
 *     of the version before
 *   start, a line with a state as JSON, and its settings from the store as
 *     an object, or nothing       -> + it is ready
 *   settings, and an object       -> + the store has opened later than us
 *   stop                          -> + its state. It can be started again
 *   eval, and a line              -> + the value as JSON
 *   make WHAT                     -> + a text that is made of the description
 */
#pragma once
#include "../lib/program.h"

/* Does not return. first: whatever is in the bundle under "service:NAME" is
 * installed. */
_Noreturn void supervise(u64 bundle_bytes);
/* init.c: a process from the bundle that has not been started, or a refusal */
i64 prepare_with(const char *name, u64 most_pages, u64 stack_pages, u64 *entry);
