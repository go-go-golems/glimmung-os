/* main.c — the program "js": the engine, and the object "native" with the few
 * functions through which JavaScript reaches the nucleus. It runs the bundle's
 * file host.js and decides nothing itself.
 *
 * init lends it the bundle at PROGRAM_BUNDLE, and the argument is its size. */
#include "../../lib/program/bundle.h"
#include "../../programs/lib/program.h"
#include "../../vendor/quickjs/quickjs.h"
#include "js.h"

static JSRuntime *engine;
static JSContext *cx;
static u64 bundle_bytes;
static char message[MESSAGE];

/* ---- how long code may run ---- */
enum { GRACE = 100 * MS, PATIENCE = 1000 * MS };
static u64 deadline = FOR_EVER; /* then it is interrupted */
static u64 the_end = FOR_EVER;  /* and then this program ends */

static void limit(u64 ns) {
    deadline = ns == FOR_EVER ? FOR_EVER : now() + ns;
    the_end = ns == FOR_EVER ? FOR_EVER : deadline + PATIENCE;
}
/* The engine asks this after some 10,000 jumps and calls. An interruption ends
 * one piece of code. Whoever reports it needs some time as well, and what that
 * code has left to run later is interrupted again. */
static int enough(JSRuntime *r, void *unused) {
    u64 t = now();
    if (t < deadline) return 0;
    if (t >= the_end) {
        say("the code does not stop, so I do");
        end(1);
    }
    deadline = t + GRACE;
    return 1;
}
/* After each piece of code. The engine looks for objects that only hold each
 * other when memory has grown by half, and that may be more than there is. */
static void tidy(void) {
    if (!memory_was_short()) return;
    JS_RunGC(engine);
    memory_reserve();
}
/* What was promised runs now. */
static void run_jobs(void) {
    int more;
    while ((more = JS_ExecutePendingJob(engine, 0))) {
        /* nobody is there who could catch this one */
        if (more < 0) JS_FreeValue(cx, JS_GetException(cx));
        tidy();
        if (now() >= the_end) enough(engine, 0);
    }
}

/* ---- native ---- */
#define NATIVE(name)                                                          \
    static JSValue native_##name(JSContext *c, JSValueConst this, int count, \
                                 JSValueConst *given)

static u64 length_ns(double ms) {
    return !(ms < 1e12) ? FOR_EVER : ms > 0 ? (u64)(ms * MS) : 0;
}
static u64 until(double ms) {
    u64 ns = length_ns(ms);
    return ns == FOR_EVER ? FOR_EVER : now() + ns;
}

/* A line of the log is short and has no line breaks. */
static void print(const char *s, u64 n) {
    while (n) {
        u64 k = 0;
        while (k < n && k < LOG_LINE && s[k] != '\n') k++;
        call(CALL_LOG, (u64)s, k, 0, 0);
        if (k < n && s[k] == '\n') k++;
        s += k, n -= k;
    }
}
NATIVE(print) {
    size_t n;
    const char *s = JS_ToCStringLen(c, &n, given[0]);
    if (!s) return JS_EXCEPTION;
    print(s, n);
    JS_FreeCString(c, s);
    return JS_UNDEFINED;
}

NATIVE(now) { return JS_NewFloat64(c, (double)now() / MS); }

/* milliseconds since 1970 */
double date_ms(void) { return (double)now_since_1970() / MS; }
/* a service may give up by itself; init starts it again */
NATIVE(end) { end(3); }
NATIVE(date) { return JS_NewFloat64(c, date_ms()); }

static JSValue array(JSContext *c, u32 count, JSValue *parts) {
    JSValue all = JS_NewArray(c);
    for (u32 i = 0; i < count; i++)
        JS_SetPropertyUint32(c, all, i, parts[i]);
    return all;
}

NATIVE(send) {
    int64_t to;
    double ms;
    int32_t room;
    size_t n;
    if (JS_ToInt64(c, &to, given[0]) || JS_ToFloat64(c, &ms, given[2]) ||
        JS_ToInt32(c, &room, given[3]))
        return JS_EXCEPTION;
    const char *s = JS_ToCStringLen(c, &n, given[1]);
    if (!s) return JS_EXCEPTION;
    i64 r = send(to, s, n, until(ms), (u64)(i64)room);
    JS_FreeCString(c, s);
    return JS_NewInt64(c, r);
}
NATIVE(collect) {
    int64_t request;
    if (JS_ToInt64(c, &request, given[0])) return JS_EXCEPTION;
    i64 n = collect(request, message, MESSAGE);
    return n < 0 ? JS_NewInt64(c, n) : JS_NewStringLen(c, message, (size_t)n);
}
NATIVE(take) {
    int64_t from;
    struct taken t;
    if (JS_ToInt64(c, &from, given[0])) return JS_EXCEPTION;
    i64 n = take(from, message, MESSAGE, &t);
    if (n < 0) return JS_NewInt64(c, n);
    JSValue parts[] = { JS_NewStringLen(c, message, (size_t)n),
                        JS_NewInt64(c, (i64)t.request),
                        JS_NewUint32(c, t.client) };
    return array(c, COUNT(parts), parts);
}
NATIVE(reply) {
    int64_t request;
    size_t n;
    if (JS_ToInt64(c, &request, given[0])) return JS_EXCEPTION;
    const char *s = JS_ToCStringLen(c, &n, given[1]);
    if (!s) return JS_EXCEPTION;
    i64 bad = reply((u64)request, s, n);
    JS_FreeCString(c, s);
    return JS_NewInt64(c, bad);
}

/* Everything that was begun goes on first, within the limit. The next piece of
 * code gets a new one. */
NATIVE(wait) {
    double ms;
    struct happening h;
    if (JS_ToFloat64(c, &ms, given[0])) return JS_EXCEPTION;
    u64 t = until(ms);
    run_jobs();
    limit(FOR_EVER);
    i64 bad = wait(t, &h);
    if (bad) return JS_NewInt64(c, bad);
    JSValue parts[] = { JS_NewInt32(c, (int)h.kind), JS_NewInt64(c, h.which) };
    return array(c, COUNT(parts), parts);
}
NATIVE(limit) {
    double ms;
    if (JS_ToFloat64(c, &ms, given[0])) return JS_EXCEPTION;
    limit(length_ns(ms));
    return JS_UNDEFINED;
}

/* The value of a text. With true as a third argument the text may use await,
 * and this is a promise for { value }.
 *
 * The engine does not let anybody catch an interruption, so it would end the
 * caller too. Here it becomes an ordinary error. */
NATIVE(evaluate) {
    size_t n;
    const char *text = JS_ToCStringLen(c, &n, given[0]),
               *name = text ? JS_ToCString(c, given[1]) : 0;
    JSValue v = JS_EXCEPTION;
    int async = JS_ToBool(c, given[2]) ? JS_EVAL_FLAG_ASYNC : 0;
    if (name) v = JS_Eval(c, text, n, name, JS_EVAL_TYPE_GLOBAL | async);
    JS_FreeCString(c, text);
    JS_FreeCString(c, name);
    tidy();
    if (!JS_IsException(v)) return v;
    JSValue e = JS_GetException(c);
    /* there was not even memory for the error */
    if (JS_IsNull(e)) return JS_ThrowInternalError(c, "out of memory");
    return JS_Throw(c, e);
}

static const struct bundle_entry *find(const char *name) {
    const struct bundle_entry *e;
    for (u64 i = 0;
         (e = bundle_at((void *)PROGRAM_BUNDLE, bundle_bytes, i)); i++)
        if (same_text(e->name, name)) return e;
    return 0;
}
static JSValue text_of(JSContext *c, const char *name) {
    const struct bundle_entry *e = find(name);
    if (!e) return JS_ThrowReferenceError(c, "the bundle has no %s", name);
    return JS_NewStringLen(c, (const char *)PROGRAM_BUNDLE + e->offset,
                           e->bytes);
}
NATIVE(file) {
    const char *name = JS_ToCString(c, given[0]);
    if (!name) return JS_EXCEPTION;
    JSValue text = text_of(c, name);
    JS_FreeCString(c, name);
    return text;
}

static const JSCFunctionListEntry natives[] = {
    JS_CFUNC_DEF("print", 1, native_print),
    JS_CFUNC_DEF("now", 0, native_now),
    JS_CFUNC_DEF("date", 0, native_date),
    JS_CFUNC_DEF("end", 0, native_end),
    JS_CFUNC_DEF("send", 4, native_send),
    JS_CFUNC_DEF("collect", 1, native_collect),
    JS_CFUNC_DEF("take", 1, native_take),
    JS_CFUNC_DEF("reply", 2, native_reply),
    JS_CFUNC_DEF("wait", 1, native_wait),
    JS_CFUNC_DEF("limit", 1, native_limit),
    JS_CFUNC_DEF("evaluate", 3, native_evaluate),
    JS_CFUNC_DEF("file", 1, native_file),
};

/* the exception that nobody has caught, and where it came from */
static void report(void) {
    JSValue e = JS_GetException(cx), stack = JS_GetPropertyStr(cx, e, "stack");
    const char *what = JS_ToCString(cx, e), *where = JS_ToCString(cx, stack);
    say("the first text has failed:");
    if (what) print(what, strlen(what));
    if (where && JS_IsString(stack)) print(where, strlen(where));
}

i64 program(u64 argument) {
    enum { REST = 32 << 10 }; /* for what the engine calls without looking */
    const char *file = argument & JS_LINES ? "lines.js" : "host.js";
    bundle_bytes = argument & ~JS_LINES;
    engine = JS_NewRuntime();
    cx = engine ? JS_NewContext(engine) : 0;
    if (!cx) {
        say("there is too little memory for the engine");
        return 1;
    }
    memory_reserve();
    JS_SetMaxStackSize(engine, JS_STACK_PAGES * PAGE - REST);
    JS_SetInterruptHandler(engine, enough, 0);
    JS_SetCanBlock(engine, 0);
    JSValue all = JS_GetGlobalObject(cx), native = JS_NewObject(cx);
    JS_SetPropertyFunctionList(cx, native, natives, COUNT(natives));
    JS_SetPropertyStr(cx, all, "native", native);
    JSValue arguments[] = { text_of(cx, file), JS_NewString(cx, file), JS_FALSE };
    JSValue v = JS_IsException(arguments[0])
                    ? JS_EXCEPTION
                    : native_evaluate(cx, all, COUNT(arguments), arguments);
    if (JS_IsException(v)) {
        report();
        return 1;
    }
    run_jobs();
    return 0;
}
