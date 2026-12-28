/* sql.h — two answers for routes.c: a question in SQL, and the whole file. */
#pragma once
#include "../../lib/net/http.h"

/* The body is one statement. held: whether the nucleus stands still. */
void sql_ask(const struct request *q, struct answer *a, int held);
void sql_file(const struct request *q, struct answer *a);
