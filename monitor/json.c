/* json.c — see json.h */
#include "json.h"

void put_quoted(struct text *t, const char *s) {
    put(t, "\"");
    for (; *s; s++) {
        if (*s == '"' || *s == '\\')
            put(t, "\\%c", *s);
        else if ((u8)*s < 32 || (u8)*s > 126)
            put(t, "\\u%04x", (u32)(u8)*s);
        else
            put(t, "%c", *s);
    }
    put(t, "\"");
}
