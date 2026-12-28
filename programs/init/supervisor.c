/* supervisor.c — see supervisor.h.
 *
 * It never waits for a service. What it has asked is written in a list, and
 * when an answer comes, finished() goes on from there. */
#include "supervisor.h"
#include "../../abi/blocks.h"
#include "../../lib/program/bundle.h"
#include "../../runtimes/quickjs/js.h"

enum { SERVICES = 24, SOURCE = 60 << 10, INFO = 32 << 10, JS_PAGES = 4096 };
enum { SECOND = 1000 };

/* one process that serves, or is going to */
struct instance {
    i64 process, control; /* 0: there is none */
    char *source, *info;
    u32 source_bytes, info_bytes;
};
static struct service {
    char name[24]; /* empty: this place is free */
    i64 public;
    u32 version, failures;
    u64 failed_at; /* the first of these failures */
    struct instance now, next;
    /* Somebody has installed this version, and it is not in the store yet. */
    int unsaved;
    int has_kept; /* the next one has got its settings from the store */
    /* The store has a version, but another one was just coming. */
    int look_again;
    u64 wanted_by; /* the request to which the end of an installation answers */
    /* the state that the old one has handed over */
    char state[INFO];
    u32 state_bytes;
    char texts[2][SOURCE + INFO]; /* of now and next */
    char why[200]; /* why nobody serves */
} services[SERVICES];

static u64 bundle_bytes;
static i64 system_;
static struct client { /* who may ask us */
    i64 process;
    u32 number;
    int may_change;
} http;
static i64 usb; /* the driver, if it is ours */
static u64 usb_begun;
static struct {
    i64 process, desk; /* desk: the endpoint at which it hears us */
    int works; /* it has a card. Without, all else goes on */
} store;
static void begin_store(void);
static i64 card_signal = PROGRAM_NET_INTERRUPT;
static i64 driver_signal; /* the other way, or 0: the monitor looks by itself */
static void begin_usb(void);

/* ---- answers ---- */
static char message[MESSAGE];

static void answer(u64 request, const char *text, u32 bytes, const char *more) {
    if (!request) return;
    struct text t = { message, sizeof message, 0 };
    put(&t, "%s", more);
    bytes = MIN(bytes, (u32)(sizeof message - t.length));
    memcpy(message + t.length, text, bytes);
    reply(request, message, t.length + bytes);
}
static void refuse(u64 request, const char *why) {
    answer(request, why, (u32)strlen(why), "-");
}

/* ---- what we have asked services ---- */
enum step { LOADED, COMPARED, STOPPED, STARTED, PASSED_ON,
            /* and the store */
            OPENED, KEPT, SETTINGS, INSTALLED, SOURCE_CAME, SAVED };
static struct work {
    i64 request; /* 0: this place is free */
    enum step step;
    struct service *service;
    u64 for_request; /* PASSED_ON: whose answer it is */
    int is_json;     /* it has no + in front */
} work[REQUESTS_EACH];

/* ms: how long it may take, or 0: there is no limit */
static int tell(i64 endpoint, enum step step, struct service *s,
                u64 for_request, const char *line, const char *text, u32 bytes,
                u32 ms) {
    struct text t = { message, sizeof message, 0 };
    put(&t, "%s", line);
    for (u32 i = 0; i < COUNT(work) && t.length + bytes <= MESSAGE; i++) {
        if (work[i].request) continue;
        memcpy(message + t.length, text, bytes);
        i64 r = send(endpoint, message, t.length + bytes,
                     ms ? now() + ms * (u64)MS : FOR_EVER, MESSAGE);
        if (r < 0) return 0;
        work[i] = (struct work){ r, step, s, for_request, !*line };
        return 1;
    }
    return 0;
}

/* ---- instances ---- */
static void end_instance(struct instance *i) {
    if (i->process) process_stop(i->process), handle_close(i->process);
    if (i->control) handle_close(i->control);
    i->process = i->control = 0;
}

static const char *begin_instance(struct service *s, struct instance *i) {
    u64 entry;
    i->process = prepare_with("js", JS_PAGES, JS_STACK_PAGES, &entry);
    if (i->process < 0) {
        i->process = 0;
        return "there is no JavaScript here, or no memory for it";
    }
    i->control = endpoint_create();
    if (i->control < 0) i->control = 0;
    if (!i->control || grant(i->process, i->control, MAY_TAKE) < 0 ||
        grant(i->process, s->public, MAY_TAKE) < 0 ||
        grant(i->process, system_, MAY_SEND) < 0 ||
        memory_lend(i->process, PROGRAM_BUNDLE, (void *)PROGRAM_BUNDLE,
                    ROUND_UP(bundle_bytes, PAGE)) ||
        endpoint_bind(i->control, i->process) ||
        process_start(i->process, entry, PROGRAM_STACK_TOP - 8, bundle_bytes))
        return "it could not be started";
    return 0;
}

static void forget(struct service *s) {
    end_instance(&s->next);
    end_instance(&s->now);
    handle_close(s->public);
    s->name[0] = 0;
    s->version = s->failures = 0;
    s->unsaved = s->look_again = 0;
}

/* The new one is not going to serve. The old one goes on, if there is one. */
static void give_up(struct service *s, const char *why, u32 bytes) {
    bytes = MIN(bytes, sizeof s->why - 1);
    char sentence[200];
    memcpy(sentence, why, bytes);
    sentence[bytes] = 0;
    say("service %s: %s", s->name, sentence);
    end_instance(&s->next);
    int asked_for = s->wanted_by != 0;
    answer(s->wanted_by, sentence, bytes, "-");
    s->wanted_by = 0;
    if (s->now.process) {
        endpoint_bind(s->public, s->now.process);
        return;
    }
    memcpy(s->why, sentence, sizeof sentence);
    if (asked_for && !s->version) forget(s); /* it has never been there */
}
static void give_up_text(struct service *s, const char *why) {
    give_up(s, why, (u32)strlen(why));
}

/* a line for the store about this service */
static int tell_store(enum step step, struct service *s, u64 for_request,
                      const char *verb, const char *name, const char *text,
                      u32 bytes) {
    char line[60];
    struct text t = { line, sizeof line, 0 };
    put(&t, "%s %s\n", verb, name);
    return store.works && tell(store.desk, step, s, for_request, line, text,
                               bytes, 15 * SECOND);
}

/* kept: its settings from the store as JSON, or nothing */
static void start_with(struct service *s, const char *kept, u32 bytes) {
    static char both[INFO + MESSAGE];
    u32 n = s->state_bytes;
    memcpy(both, n ? s->state : "null", n ? n : 4);
    if (!n) n = 4;
    both[n++] = '\n';
    if (n + bytes > MESSAGE - 100) bytes = 0;
    memcpy(both + n, kept, bytes);
    s->has_kept = bytes != 0;
    if (!tell(s->next.control, STARTED, s, 0, "start\n", both, n + bytes,
              5 * SECOND))
        give_up_text(s, "it could not be asked to start");
}
static void start_next(struct service *s) {
    if (!tell_store(KEPT, s, 0, "kept", s->name, "", 0)) start_with(s, "", 0);
}
static void stop_now(struct service *s) {
    s->state_bytes = 0;
    if (!s->now.process) {
        start_next(s);
        return;
    }
    endpoint_bind(s->public, 0); /* from here on requests wait */
    if (!tell(s->now.control, STOPPED, s, 0, "stop\n", "", 0, SECOND))
        start_next(s);
}

static struct service *find(const char *name) {
    for (u32 i = 0; i < SERVICES; i++)
        if (*services[i].name && same_text(services[i].name, name))
            return &services[i];
    return 0;
}

static void install(const char *name, const char *source, u32 bytes,
                    u64 request) {
    struct service *s = find(name);
    if (bytes > SOURCE - 100) {
        refuse(request, "the source is too long");
        return;
    }
    for (u32 i = 0; i < SERVICES && !s; i++) {
        if (*services[i].name) continue;
        s = &services[i];
        s->public = endpoint_create();
        if (s->public < 0) break;
        memcpy(s->name, name, MIN(strlen(name), sizeof s->name - 1));
    }
    if (!s || s->public < 0) {
        refuse(request, "there are too many services");
        return;
    }
    if (s->next.process) {
        refuse(request, "another version is just being installed");
        return;
    }
    s->wanted_by = request;
    char *room = s->texts[s->now.source == s->texts[0]];
    memcpy(room, source, bytes);
    s->next = (struct instance){ .source = room, .source_bytes = bytes,
                                 .info = room + SOURCE };
    const char *wrong = begin_instance(s, &s->next);
    char line[40];
    struct text t = { line, sizeof line, 0 };
    put(&t, "load %s\n", name);
    if (!wrong && !tell(s->next.control, LOADED, s, 0, line, room, bytes,
                        10 * SECOND))
        wrong = "it could not be asked for its description";
    if (wrong) give_up_text(s, wrong);
}

/* 1 if the store has been asked */
static int save(struct service *s, u64 request) {
    return tell_store(SAVED, s, request, "install", s->name, s->now.source,
                      s->now.source_bytes);
}

/* ---- an answer of a service ---- */
static void serves_now(struct service *s) {
    char line[80];
    struct text t = { line, sizeof line, 0 };
    endpoint_bind(s->public, s->next.process);
    end_instance(&s->now);
    s->now = s->next;
    s->next = (struct instance){ 0 };
    s->version++;
    s->why[0] = 0;
    s->unsaved |= s->wanted_by != 0;
    /* the store has opened while this one was starting */
    if (!s->has_kept) tell_store(SETTINGS, s, 0, "kept", s->name, "", 0);
    if (s->look_again)
        tell_store(SOURCE_CAME, 0, 0, "source", s->name, "", 0);
    s->look_again = 0;
    put(&t, "%s: version %u serves", s->name, s->version);
    say("service %s", line);
    /* Whoever installs it hears of it when it is safe. */
    if (!s->unsaved || !save(s, s->wanted_by))
        answer(s->wanted_by, line, (u32)t.length, "+");
    s->wanted_by = 0;
}

/* ---- an answer of the store ---- */
static void store_has_opened(void) {
    store.works = 1;
    for (u32 i = 0; i < SERVICES; i++) {
        struct service *s = &services[i];
        if (!*s->name || !s->now.process) continue;
        tell_store(SETTINGS, s, 0, "kept", s->name, "", 0);
        /* somebody has installed it meanwhile, and that is newer */
        if (s->unsaved) save(s, 0);
    }
    tell_store(INSTALLED, 0, 0, "installed", "", "", 0);
}
/* names in lines: each of them takes the place of the one in the bundle */
static void ask_for_sources(char *names, char *end) {
    while (names < end) {
        char *next = names;
        while (next < end && *next != '\n') next++;
        *next = 0;
        tell_store(SOURCE_CAME, 0, 0, "source", names, "", 0);
        names = next + 1;
    }
}
static void source_came(char *name, u32 bytes) {
    char *source = name;
    while (*source && *source != '\n') source++;
    if (!*source) return;
    *source++ = 0;
    u32 n = (u32)(name + bytes - source);
    struct service *s = find(name);
    if (s && (s->next.process || s->unsaved)) {
        s->look_again = !s->unsaved;
        return;
    }
    if (s && s->now.process && s->now.source_bytes == n &&
        !memcmp(s->now.source, source, n))
        return;
    install(name, source, n, 0);
}

static void store_says(const struct work *w, char *text, i64 n) {
    struct service *s = w->service;
    int good = n > 0 && text[0] == '+';
    u32 bytes = n > 0 ? (u32)n - 1 : 0;
    if (n > 0) text[n] = 0;
    text++;
    switch (w->step) {
    case OPENED:
        if (good) store_has_opened();
        return;
    case KEPT:
        if (s->next.process) start_with(s, text, good ? bytes : 0);
        return;
    case SETTINGS:
        if (good && s->now.process)
            tell(s->now.control, PASSED_ON, s, 0, "settings\n", text, bytes,
                 SECOND);
        return;
    case INSTALLED:
        if (good) ask_for_sources(text, text + bytes);
        return;
    case SOURCE_CAME:
        if (good) source_came(text, bytes);
        return;
    case SAVED: {
        char line[80];
        struct text t = { line, sizeof line, 0 };
        if (good) s->unsaved = 0;
        put(&t, "%s: version %u serves%s", s->name, s->version,
            good ? "" : ", but it is not kept");
        answer(w->for_request, line, (u32)t.length, "+");
        return;
    }
    default: return;
    }
}

static void finished(i64 request) {
    static char got[MESSAGE + 1];
    struct work w = { 0 };
    i64 n = collect(request, got, MESSAGE);
    for (u32 i = 0; i < COUNT(work); i++)
        if (work[i].request == request) w = work[i], work[i].request = 0;
    if (!w.request) return;
    if (w.step >= OPENED) {
        store_says(&w, got, n);
        return;
    }
    struct service *s = w.service;
    int good = n > 0 && got[0] == '+';
    u32 bytes = n > 0 ? (u32)n - 1 : 0;
    const char *late = n == UNKNOWN ? "it has not answered in time, or ended"
                                    : "it does not listen";
    if (w.step == PASSED_ON) {
        if (n <= 0)
            refuse(w.for_request, late);
        else
            answer(w.for_request, got, (u32)n, w.is_json ? "+" : "");
        return;
    }
    if (w.step == STOPPED) {
        /* Without an answer, the new one begins as its description says. */
        s->state_bytes = good && bytes <= sizeof s->state ? bytes : 0;
        memcpy(s->state, got + 1, s->state_bytes);
        if (!good) {
            say("service %s: the old version did not hand over its state",
                s->name);
            end_instance(&s->now);
        }
        start_next(s);
        return;
    }
    if (!s->next.process) return; /* it has ended meanwhile */
    if (!good) {
        /* The old one has its state still. It goes on where it was. */
        if (w.step == STARTED && s->now.process)
            tell(s->now.control, PASSED_ON, s, 0, "start\n", s->state,
                 s->state_bytes, SECOND);
        if (n > 0)
            give_up(s, got + 1, bytes);
        else
            give_up_text(s, late);
        return;
    }
    switch (w.step) {
    case LOADED:
        if (bytes > INFO) {
            give_up_text(s, "its description is too long");
            return;
        }
        memcpy(s->next.info, got + 1, bytes);
        s->next.info_bytes = bytes;
        if (!s->now.process ||
            !tell(s->next.control, COMPARED, s, 0, "compare\n", s->now.info,
                  s->now.info_bytes, 5 * SECOND))
            stop_now(s);
        return;
    case COMPARED: stop_now(s); return;
    case STARTED: serves_now(s); return;
    default: return;
    }
}

/* ---- a process has ended by itself ---- */
static void ended(i64 process) {
    enum { MOST = 3, MINUTE = 60 };
    struct process_report r;
    process_ask(process, &r);
    if (process == http.process) {
        say("the HTTP service has ended: %u, %lld", r.state, r.result);
        end(1); /* a machine without it cannot be asked any more */
    }
    if (process == usb) {
        static u32 at_once; /* so often it has ended as soon as it began */
        say("the USB driver has ended (%u with %lld, trap %llu at %llx)",
            r.state, r.result, r.trap, r.at);
        handle_close(usb);
        at_once = now() - usb_begun < 100ull * MS ? at_once + 1 : 0;
        if (at_once < 20)
            begin_usb();
        else
            say("FAILED: it does not work, so there is no network");
        return;
    }
    if (process == store.process) {
        say("the store has ended (%u, trap %llu at %llx) and begins again",
            r.state, r.trap, r.at);
        store.works = 0;
        handle_close(store.process);
        handle_close(store.desk);
        begin_store();
        return;
    }
    for (u32 i = 0; i < SERVICES; i++) {
        struct service *s = &services[i];
        if (!*s->name) continue;
        if (process == s->next.process) {
            give_up_text(s, "it has ended before it could serve");
            return;
        }
        if (process != s->now.process) continue;
        end_instance(&s->now);
        if (now() - s->failed_at > MINUTE * 1000ull * MS) s->failures = 0;
        if (!s->failures++) s->failed_at = now();
        say("service %s has ended (trap %llu at %llx). Its state is lost",
            s->name, r.trap, r.at);
        if (s->failures > MOST || s->next.process) {
            struct text t = { s->why, sizeof s->why, 0 };
            put(&t, "it has failed %u times in a minute", s->failures);
            return;
        }
        static char again[SOURCE];
        u32 bytes = s->now.source_bytes;
        memcpy(again, s->now.source, bytes);
        install(s->name, again, bytes, 0);
        return;
    }
    handle_close(process);
}

/* ---- questions ---- */
static void put_services(struct text *t) {
    put(t, "+[");
    int first = 1;
    for (u32 i = 0; i < SERVICES; i++) {
        const struct service *s = &services[i];
        if (!*s->name) continue;
        /* "why" is a sentence that may have come from a service */
        put(t, "%s\n  {\"name\": \"%s\", \"version\": %u, \"serves\": %s, "
               "\"kept\": %s, \"why\": \"", first ? "" : ",", s->name, s->version,
            s->now.process ? "true" : "false",
            store.works && !s->unsaved ? "true" : "false");
        for (const char *c = s->why; *c; c++)
            put(t, "%c", *c < ' ' || *c > '~' || *c == '"' || *c == '\\' ? '\''
                                                                        : *c);
        put(t, "\"}");
        first = 0;
    }
    put(t, "\n]\n");
}

/* A service of ours, by the number of its process. */
static struct service *service_with(u32 number) {
    struct process_report r;
    for (u32 i = 0; i < SERVICES; i++) {
        struct service *s = &services[i];
        for (int k = 0; *s->name && k < 2; k++) {
            i64 p = k ? s->next.process : s->now.process;
            if (p && !process_ask(p, &r) && r.number == number) return s;
        }
    }
    return 0;
}

static i64 process_with(u32 number, int *may_change) {
    *may_change = 1;
    if (number == http.number) return http.process;
    for (u32 i = 0; i < SERVICES; i++) {
        const struct service *s = &services[i];
        struct process_report r;
        *may_change = same_text(s->name, "shell");
        for (int k = 0; *s->name && k < 2; k++) {
            i64 p = k ? s->next.process : s->now.process;
            if (p && !process_ask(p, &r) && r.number == number) return p;
        }
    }
    *may_change = 0;
    return 0;
}

static void asked(void) {
    static char question[MESSAGE + 1];
    struct taken t;
    i64 n = take(system_, question, MESSAGE, &t);
    if (n < 0) return;
    question[n] = 0;
    /* the first line: a word, and perhaps a name */
    char *line = question, *name = question, *rest;
    while (*name && *name != ' ' && *name != '\n') name++;
    rest = name;
    if (*name == ' ') *name++ = 0;
    for (rest = name; *rest && *rest != '\n'; rest++) {}
    if (*rest) *rest++ = 0;
    u32 bytes = (u32)(question + n - rest);
    int may_change;
    i64 who = process_with(t.client, &may_change);

    if (same_text(line, "list")) {
        struct text text = { message, sizeof message, 0 };
        put_services(&text);
        reply(t.request, message, text.length);
        return;
    }
    if (same_text(line, "install") && may_change) {
        install(name, rest, bytes, t.request);
        return;
    }
    if (same_text(line, "keep")) {
        /* It cannot say who it is. We know it. */
        struct service *s = service_with(t.client);
        if (!s || !tell_store(PASSED_ON, s, t.request, "keep", s->name, rest,
                              bytes))
            refuse(t.request, "nothing is kept");
        return;
    }
    struct service *s = find(name);
    if (!s) {
        refuse(t.request, "there is no such service");
        return;
    }
    if (same_text(line, "source") && may_change)
        answer(t.request, s->now.source, s->now.source_bytes, "+");
    else if (same_text(line, "remove") && may_change) {
        int told = tell_store(PASSED_ON, 0, t.request, "forget", name, "", 0);
        forget(s);
        if (!told) answer(t.request, "", 0, "+");
    } else if (!s->now.process)
        refuse(t.request, *s->why ? s->why : "it does not serve yet");
    else if (same_text(line, "info"))
        answer(t.request, s->now.info, s->now.info_bytes, "+");
    else if (same_text(line, "find")) {
        char number[24];
        struct text text = { number, sizeof number, 0 };
        i64 h = grant(who, s->public, MAY_SEND);
        put(&text, "%lld", h);
        if (h > 0)
            answer(t.request, number, (u32)text.length, "+");
        else
            refuse(t.request, "you have too many handles");
    } else if (same_text(line, "call")) {
        if (!tell(s->public, PASSED_ON, s, t.request, "", rest, bytes,
                  10 * SECOND))
            refuse(t.request, "too much is going on");
    } else if (same_text(line, "make") || (same_text(line, "eval") &&
                                           may_change)) {
        char order[40];
        struct text text = { order, sizeof order, 0 };
        int make = *line == 'm';
        put(&text, make ? "make %s\n" : "eval\n", rest);
        if (!tell(s->now.control, PASSED_ON, s, t.request, order,
                  make ? "" : rest, make ? 0 : bytes, 10 * SECOND))
            refuse(t.request, "too much is going on");
    } else
        refuse(t.request, "this is not known here, or not allowed to you");
}

/* ---- the start ---- */
/* The network card is memory that is shared with http. With a monitor, that one
 * drives it, and the nucleus has shown it to us. Otherwise we make it, and the
 * program usb drives it. It never goes away, so usb can end and begin again. */
/* An argument with the endpoint of a program, and in its upper half the signal
 * for the driver, or 0. */
static u64 with_signal(i64 process, i64 endpoint) {
    i64 s = driver_signal ? grant(process, driver_signal, MAY_SEND) : 0;
    return (u64)endpoint | (u64)MAX(s, 0) << 32;
}

static void begin_store(void) {
    u64 entry;
    enum { PAGES = 4096, STACK = 64 };
    store.process = prepare_with("store", PAGES, STACK, &entry);
    store.desk = endpoint_create();
    i64 h = grant(store.process, store.desk, MAY_TAKE);
    if (h < 0 || grant(store.process, card_signal, MAY_TAKE) < 0 ||
        memory_lend(store.process, PROGRAM_BLOCKS, (void *)PROGRAM_BLOCKS,
                    sizeof(struct block_desk)) ||
        endpoint_bind(store.desk, store.process) ||
        process_start(store.process, entry, PROGRAM_STACK_TOP - 8,
                      with_signal(store.process, h)) ||
        !tell(store.desk, OPENED, 0, 0, "open\n", "", 0, 0))
        say("FAILED: the store does not start");
}

static void begin_usb(void) {
    enum { USB_CONTROLLER = 0x0c0330 };
    static int failures;
    u64 entry;
    usb_begun = now();
    i64 device = call(CALL_DEVICE_OPEN, USB_CONTROLLER, 0, 0, 0);
    if (device < 0) {
        say("there is no USB controller for us (%lld)", device);
        return;
    }
    usb = prepare_with("usb", 2048, PROGRAM_STACK_PAGES, &entry);
    i64 d = grant(usb, device, MAY_TAKE), s = grant(usb, card_signal, MAY_SEND);
    handle_close(device);
    if (usb < 0 || d < 0 || s < 0 ||
        grant(usb, driver_signal, MAY_TAKE) < 0 ||
        memory_lend(usb, PROGRAM_NET, (void *)PROGRAM_NET, SHARED_BYTES) ||
        memory_lend(usb, PROGRAM_SETTINGS, (void *)PROGRAM_SETTINGS, PAGE) ||
        process_start(usb, entry, PROGRAM_STACK_TOP - 8, (u64)s << 32 | (u64)d))
        say("FAILED: the USB driver does not start (%d)", ++failures);
}

static void begin_http(void) {
    u64 entry;
    struct process_report r;
    int ours = !call(CALL_MEMORY_KEEP, PROGRAM_NET, SHARED_BYTES, 0, 0);
    if (ours) {
        card_signal = call(CALL_SIGNAL_CREATE, 0, 0, 0, 0);
        driver_signal = call(CALL_SIGNAL_CREATE, 0, 0, 0, 0);
    }
    http.process = prepare_with("http", 2048, PROGRAM_STACK_PAGES, &entry);
    i64 h = grant(http.process, system_, MAY_SEND);
    if (h < 0 || grant(http.process, card_signal, MAY_TAKE) < 0 ||
        memory_lend(http.process, PROGRAM_NET, (void *)PROGRAM_NET,
                    sizeof(struct net_ring)) ||
        memory_lend(http.process, PROGRAM_SETTINGS, (void *)PROGRAM_SETTINGS,
                    PAGE) ||
        process_start(http.process, entry, PROGRAM_STACK_TOP - 8,
                      with_signal(http.process, h)))
        say("FAILED: the HTTP service does not start");
    process_ask(http.process, &r);
    http.number = r.number;
    if (ours) begin_usb();
}

_Noreturn void supervise(u64 bytes) {
    static const char prefix[] = "service:";
    const u8 *bundle = (const void *)PROGRAM_BUNDLE;
    const struct bundle_entry *e;
    bundle_bytes = bytes;
    system_ = endpoint_create();
    begin_http();
    begin_store();
    for (u64 i = 0; (e = bundle_at(bundle, bytes, i)); i++)
        if (!memcmp(e->name, prefix, sizeof prefix - 1))
            install(e->name + sizeof prefix - 1,
                    (const char *)bundle + e->offset, (u32)e->bytes, 0);
    for (;;) {
        struct happening h;
        if (wait(FOR_EVER, &h)) end(3);
        if (h.kind == REQUEST_HAS_ENDED) finished(h.which);
        if (h.kind == CHILD_HAS_ENDED) ended(h.which);
        if (h.kind == ENDPOINT_HAS) asked();
    }
}
