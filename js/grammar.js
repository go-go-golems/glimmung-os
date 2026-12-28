// grammar.js — how Glimmung's services, tests and register maps are described
// (F12-ROADMAP, guide 03, section 8). It runs in the kernel's QuickJS, where
// host.js uses it, and under node, where the guide's examples are checked: the
// ticket's scripts/03-grammar.js is a link to this file.
//
// Everything here only describes. The result is plain data, and beside it a list
// of the functions, which the data calls "fn 1", "fn 2", and so on.
//   const { service, test, registers, fragment, done } = grammar({ file });
//   ... the text that describes ...
//   const { services, tests, functions } = done();
//
// With grammar({ file, program: true }) the text describes a service that is a
// program of its own, in C for example (user/NAME/service.js, which
// host/describe.mjs reads): the same words, and no functions.
globalThis.grammar = (() => {
  "use strict";

  // ---- misuse: what is wrong, what would be right, and in which line --------
  const place = (l) => /([^\s()]+?):(\d+)(?::\d+)?\)?$/.exec(l.trim());
  const frames = () =>
    new Error("").stack.split("\n").map(place).filter(Boolean);
  const HERE = frames()[0][1];

  // how many letters have to change to get from a to b; two that have changed
  // places count once
  function distance(a, b) {
    const d = Array.from({ length: a.length + 1 }, (_, i) => [i]);
    for (let j = 1; j <= b.length; j++) d[0][j] = j;
    for (let i = 1; i <= a.length; i++)
      for (let j = 1; j <= b.length; j++) {
        const other = a[i - 1] !== b[j - 1];
        d[i][j] = Math.min(
          d[i - 1][j] + 1,
          d[i][j - 1] + 1,
          d[i - 1][j - 1] + other,
        );
        if (i > 1 && j > 1 && a[i - 1] === b[j - 2] && a[i - 2] === b[j - 1])
          d[i][j] = Math.min(d[i][j], d[i - 2][j - 2] + 1);
      }
    return d[a.length][b.length];
  }
  // the name that was probably meant, or undefined
  function near(name, names) {
    const [best] = names
      .map((n) => [distance(name.toLowerCase(), n.toLowerCase()), n])
      .sort((a, b) => a[0] - b[0]);
    if (best && best[0] <= Math.max(1, name.length / 3)) return best[1];
  }
  function unknown(what, name, names) {
    const meant = near(name, names);
    return (
      `${what} has no "${name}".` +
      (meant ? ` Did you mean "${meant}"?` : "") +
      `\n  It has: ${[...names].sort().join(" ")}`
    );
  }

  // ---- notes about a thing, gone when nobody else has the thing -------------
  // QuickJS takes the dead entries out of a WeakMap at each collection, but the
  // table gives their places back only after an entry was deleted by hand
  // (vendor/quickjs/quickjs.c, line 55413: "XXX: call map_try_compact() ?").
  // Without that it only grows, by 40 bytes for each builder that ever was. So
  // one entry comes and goes with each new one (F12-VIDEO, step 21)
  function weak() {
    const map = new WeakMap(),
      nobody = {};
    return {
      get: (key) => map.get(key),
      set(key, value) {
        map.set(nobody, 0);
        map.delete(nobody);
        map.set(key, value);
      },
    };
  }

  // ---- times and shapes -----------------------------------------------------
  const UNITS = { ms: 1, s: 1000, min: 60000, h: 3600000 };
  function ms(time) {
    if (typeof time === "number") return time;
    const m = /^(\d+(?:\.\d+)?) ?(ms|s|min|h)$/.exec(time);
    if (!m)
      throw new Error(
        `"${time}" is not a time. Write "500 ms", "2 s" or "5 min"`,
      );
    return m[1] * UNITS[m[2]];
  }

  // What goes into a call and what comes out: "number, millivolts", "string?",
  // ["number"] for a list, { mv: "number" } for an object with these fields.
  // The first word is the type, a ? means that it may be missing, and what
  // follows the comma is for the reader.
  const TYPES = ["any", "boolean", "bytes", "number", "string"];
  function shape(s) {
    if (Array.isArray(s) && s.length === 1) return { list: shape(s[0]) };
    if (s && typeof s === "object" && !Array.isArray(s))
      return {
        fields: Object.entries(s).map(([name, x]) => [name, shape(x)]),
      };
    const m = typeof s === "string" && /^(\w+)(\??)(?:, (.+))?$/.exec(s);
    if (!m) throw new Error(`${JSON.stringify(s)} does not describe a value`);
    if (!TYPES.includes(m[1]))
      throw new Error(unknown("the list of types", m[1], TYPES));
    return { type: m[1], optional: m[2] === "?", note: m[3] };
  }
  const kindOf = (v) =>
    v === null
      ? "null"
      : v instanceof Uint8Array
        ? "bytes"
        : Array.isArray(v)
          ? "list"
          : typeof v;
  const a = (kind) =>
    kind === "null" || kind === "undefined"
      ? kind
      : `${/^[aeiou]/.test(kind) ? "an" : "a"} ${kind}`;
  // why the value v does not fit the shape s, or ""
  function misfit(s, v, name) {
    const got = kindOf(v);
    const wrong = (want) => `${name} is ${a(got)}, not ${a(want)}`;
    if (s.list) {
      if (got !== "list") return wrong("list");
      for (let i = 0; i < v.length; i++) {
        const w = misfit(s.list, v[i], `${name}[${i}]`);
        if (w) return w;
      }
      return "";
    }
    if (s.fields) {
      if (got !== "object") return wrong("object");
      for (const [k, f] of s.fields) {
        const w = misfit(f, v[k], `${name}.${k}`);
        if (w) return w;
      }
      return "";
    }
    // JSON has no undefined: what is missing in a message arrives as null
    if (s.type === "any" || (s.optional && v == null)) return "";
    return got === s.type ? "" : wrong(s.type);
  }
  // the same as TypeScript, which says it in the shortest exact way
  function typescript(s, indent = "") {
    if (s.list) return `${typescript(s.list, indent)}[]`;
    if (!s.fields) return s.type === "bytes" ? "Uint8Array" : s.type;
    const lines = s.fields.map(
      ([k, f]) =>
        `${indent}  ${k}${f.optional ? "?" : ""}: ` +
        `${typescript(f, indent + "  ")};${f.note ? ` // ${f.note}` : ""}`,
    );
    return `{\n${lines.join("\n")}\n${indent}}`;
  }

  // When a function that is given to a word runs: while the text is read, later
  // in the running service, or each time that somebody reads the document
  const WHEN = {
    now: "call event slot thing panel notice sandbox setting give language needs reg".split(
      " ",
    ),
    later:
      "run wrap start stop every on row bar line rows key text urgent value says levels".split(
        " ",
      ),
    "when read": ["doc", "guide"],
  };

  // How long variables hold: these two, or without a word until the power goes.
  // The second one is for what a person has set
  const HOLD = { "the next kernel": "thisKernel", changed: "settings" };

  // who tells of events without being a service: "usb.came", "net.down"
  const KERNEL = "usb net keys controller services programs surface".split(" ");

  // The keys of the top row with a sign on them, as mediakeys.key calls them
  const SIGNS =
    "mute quieter louder previous play next darker brighter monitor flight print settings".split(
      " ",
    );
  // how a person can change a setting: one of these words belongs to each
  const CONTROLS = ["toggle", "choice", "range", "levels", "page"];

  // ---- what comes first -----------------------------------------------------
  // the list in an order in which each comes after those that it names
  function order(list, before) {
    const out = [],
      left = [...list],
      placed = (name) => out.some((x) => x.name === name);
    while (left.length) {
      const i = left.findIndex((x) => before(x).every(placed));
      if (i < 0)
        throw new Error(
          `these wait for each other: ${left.map((x) => x.name).join(", ")}`,
        );
      out.push(...left.splice(i, 1));
    }
    return out;
  }

  // ---- one text's descriptions ----------------------------------------------
  return function grammar({ file, program = false } = {}) {
    const functions = [],
      top = { service: [], test: [], registers: [] },
      // the words that fragments have added, for each part; a part inherits
      // them from the one that it belongs to
      added = weak();
    let sealed = false;

    // a line at the prompt needs no place: file is ""
    const where = () => {
      if (file === "") return "";
      const f = frames().find((p) => p[1] !== HERE && !/^node:/.test(p[1]));
      return f ? `${file ?? f[1]}:${f[2]}` : "";
    };
    // A node knows where it was written, for errors. That is no part of what it
    // describes, so JSON and Object.keys do not show it
    const placed = (node) =>
      Object.defineProperty(node, "at", { value: where() });
    class Misuse extends Error {
      constructor(text, at = where()) {
        super(at ? `${text}\n  at ${at}` : text);
        this.name = "Misuse";
      }
    }
    const fail = (text) => {
      throw new Misuse(text);
    };
    // the helpers above do not know the line; this adds it
    const lined = (f, ...args) => {
      try {
        return f(...args);
      } catch (e) {
        throw e instanceof Misuse ? e : new Misuse(e.message);
      }
    };
    // a program has its functions in its own code: its description says what
    // others see, and not how it is done
    const keep = (f, what) => {
      if (program && f !== undefined)
        fail(
          `${what} gets no function here: this describes a program, and what ` +
            `it does is written there`,
        );
      if (program) return undefined;
      if (typeof f !== "function") fail(`${what} needs a function`);
      return `fn ${functions.push(f)}`;
    };
    const call = (id) => functions[id.slice(3) - 1];
    // A fragment has a start of its own, such as input.device(), and so has the
    // service that uses it: neither takes the other's place. The starts run in the
    // order in which they were written, the stops the other way round, and one that
    // fails does not keep the other from making its device quiet
    const started = (before, id) =>
      before && id
        ? keep(async (c) => {
            await call(before)(c);
            await call(id)(c);
          }, "start")
        : id;
    const stopped = (before, id) =>
      before && id
        ? keep(async (c) => {
            try {
              await call(id)(c);
            } finally {
              await call(before)(c);
            }
          }, "stop")
        : id;

    // ---- what each kind of thing has: a word, what it does, how -------------
    const DOC = [
      "what it is: a text, an object, or a function that is asked each time",
      (n, d) => {
        n.doc ??= {};
        if (typeof d === "function") n.doc.live = keep(d, "doc");
        else Object.assign(n.doc, typeof d === "string" ? { text: d } : d);
      },
    ];
    // A line of a call without "ask" only reads: js/tests/docs.js runs them all
    const EXAMPLE = [
      "a line that somebody would type for it: await services.battery.read()",
      (n, line) => ((n.doc ??= {}).example = String(line)),
    ];
    const RUN = ["what it does", (n, f) => (n.run = keep(f, "run"))];
    const WRAP = [
      "put a function around what it does",
      (n, f) => (n.wraps = [...(n.wraps ?? []), keep(f, "wrap")]),
    ];
    const LIMIT = [
      "the longest time that it may take",
      (n, t) => (n.limit = lined(ms, t)),
    ];
    const COOL = [
      "no more than so many watts for the processor while it runs",
      (n, how) =>
        (n.wraps = [
          ...(n.wraps ?? []),
          keep((run) => (c) => bench.cool(how).during(() => run(c)), "cool"),
        ]),
    ];
    const NEEDS = [
      "a service by its name, or a device and the name that it gets here",
      (n, name, how) => {
        const node = { name };
        add((n.needs ??= []), node, "something called");
        if (how) configure("device", node, how, n);
        else node.service = name;
      },
    ];
    const add = (list, node, what) => {
      if (list.some((x) => x.name === node.name))
        fail(`there is already ${what} "${node.name}"`);
      list.push(node);
    };
    const within = (kind, list, what) => (n, name, how) => {
      const node = placed({ name });
      add((n[list] ??= []), node, what);
      configure(kind, node, how, n);
    };
    const control = (n, word, how) => {
      const other = CONTROLS.find((k) => k in n);
      if (other) fail(`setting "${n.name}" has ${other}(…) already`);
      n[word] = how;
    };
    const shaped = (field) => (n, s) => {
      lined(shape, s);
      n[field] = s;
    };
    const chosen = (bus) => (n, how) =>
      (n[bus] = typeof how === "function" ? keep(how, bus) : how);
    const labelled = (n, key, label, f) =>
      (n.keys ??= []).push({
        key,
        label: typeof label === "function" ? keep(label, "key") : label,
        run: keep(f, "key"),
      });
    const shown = (field) => (n, label, f) =>
      (n.rows ??= []).push({ label, [field]: keep(f, field) });

    const KINDS = {
      service: {
        doc: DOC,
        example: EXAMPLE,
        guide: [
          "a text for a person: its title and Markdown, or a function that " +
            "makes it when somebody reads it. The folder guides/ does the same",
          (n, title, text) => {
            const own =
              typeof text === "function"
                ? { live: keep(text, "guide") }
                : { text };
            add((n.guides ??= []), { name: title, ...own }, "a guide");
          },
        ],
        version: ["the number of its interface", (n, v) => (n.version = v)],
        needs: NEEDS,
        state: [
          'its variables, until the power goes, { until: "the next kernel" }, or, ' +
            'for a setting, { until: "changed" }',
          (n, s, how = {}) => {
            for (const [k, v] of Object.entries(s)) {
              if (n.state && k in n.state)
                fail(`the state has a "${k}" already`);
              // JSON leaves it out, so what is in it later would not come back
              if (v === undefined)
                fail(
                  `the state's "${k}" begins as undefined, and that cannot be ` +
                    "kept. Write null, or the value that it begins with",
                );
            }
            for (const k of Object.keys(how))
              if (k !== "until") fail(unknown("the state", k, ["until"]));
            const { until } = how,
              list = Object.hasOwn(HOLD, until ?? "") && HOLD[until];
            if (until !== undefined && !list)
              fail(
                `${JSON.stringify(until)} is no end for a state. Write { until: ` +
                  `"the next kernel" }, { until: "changed" } for a setting, or ` +
                  "nothing if it holds until the power goes",
              );
            n.state = { ...n.state, ...JSON.parse(JSON.stringify(s)) };
            if (list) n[list] = [...(n[list] ?? []), ...Object.keys(s)];
          },
        ],
        call: ["what others can ask for", within("call", "calls", "a call")],
        event: [
          "what it tells everybody who listens",
          within("event", "events", "an event"),
        ],
        slot: [
          "functions that a line in eval can put in",
          within("slot", "slots", "a slot"),
        ],
        thing: [
          "what can come and go here; here(name, [ … ]) says what is there now",
          within("thing", "things", "a thing"),
        ],
        setting: [
          "what a person may set: the name of a state, and of the call that " +
            "changes it. The service settings shows it",
          within("setting", "controls", "a setting"),
        ],
        start: [
          "run once, before anybody can ask; several run one after the other",
          (n, f) => (n.start = started(n.start, keep(f, "start"))),
        ],
        stop: [
          "run once before it ends: devices must be quiet. ending: the kernel " +
            "ends too; gone: the need that is not there any more, or undefined. " +
            "Several run in the opposite order of the starts",
          (n, f) => (n.stop = stopped(n.stop, keep(f, "stop"))),
        ],
        copies: [
          "asked before each sleep out of which this kernel comes back itself. " +
            "This program stays in memory then, and does not stop. If the kernel " +
            "does not come back, a fresh one begins with a copy of the state, " +
            "and with what this gives: { key: … }. What has to be saved is saved " +
            "here, too",
          (n, f) => (n.copies = keep(f, "copies")),
        ],
        every: [
          "run a function again and again. The time between two runs may be a " +
            "function, too: it is asked after each run and gives milliseconds",
          (n, t, f) =>
            (n.every ??= []).push({
              ...(typeof t === "function"
                ? { pause: keep(t, "every") }
                : { ms: lined(ms, t) }),
              run: keep(f, "every"),
            }),
        ],
        on: [
          "run a function after another service's event",
          (n, event, f) => (n.on ??= []).push({ event, run: keep(f, "on") }),
        ],
        sandbox: [
          "what a line from outside may use; without it, a line runs inside",
          (n, how) => configure("sandbox", (n.sandbox ??= {}), how, n),
        ],
        panel: [
          "what the laptop's own screen shows of it",
          (n, how) => configure("panel", (n.panel ??= {}), how, n),
        ],
        notice: [
          "a sentence for a person, on every screen as long as there is one",
          (n, how) => configure("notice", (n.notice ??= {}), how, n),
        ],
      },
      call: {
        doc: DOC,
        example: EXAMPLE,
        takes: ["its arguments, in this order", shaped("takes")],
        returns: ["its answer", shaped("returns")],
        limit: LIMIT,
        run: RUN,
        wrap: WRAP,
      },
      event: {
        doc: DOC,
        example: EXAMPLE,
        gives: ["what comes with it", shaped("gives")],
      },
      slot: { doc: DOC, gets: ["what each function gets", shaped("gets")] },
      thing: {
        doc: DOC,
        gives: [
          "what is known of it; at says where it is, and tells two of them apart",
          shaped("gives"),
        ],
      },
      setting: {
        doc: DOC,
        label: ["what a person reads", (n, text) => (n.label = String(text))],
        group: ["its place in the settings", (n, g) => (n.group = String(g))],
        sign: [
          "the picture on the screen when a key has changed it: light, sound, flight",
          (n, s) => (n.sign = String(s)),
        ],
        toggle: ["on or off: true or false", (n) => control(n, "toggle", true)],
        choice: [
          'one of these: { 0: "usual", 1: "small" }, the value and its word',
          (n, all) =>
            control(
              n,
              "choice",
              Object.entries(all).map(([k, label]) => ({
                value: String(Number(k)) === k ? Number(k) : k,
                label,
              })),
            ),
        ],
        range: [
          "a number: from, to, and the size of a step",
          (n, ...of) => {
            const [from, to, step = 1] = of.flat();
            if (!(from < to && step > 0))
              fail(`"${n.name}" needs range(from, to, step), and from < to`);
            control(n, "range", [from, to, step]);
          },
        ],
        levels: [
          "a number out of a list, or out of what a function gives, in their order",
          (n, l) =>
            control(
              n,
              "levels",
              typeof l === "function" ? keep(l, "levels") : l,
            ),
        ],
        page: [
          "too much for one control: the service's own page changes it",
          (n) => control(n, "page", true),
        ],
        unit: ["what stands behind the number", (n, u) => (n.unit = String(u))],
        says: [
          "the value as a person reads it: a function of it",
          (n, f) => (n.says = keep(f, "says")),
        ],
        value: [
          "how it stands now, if no state has its name",
          (n, f) => (n.value = keep(f, "value")),
        ],
        key: [
          "a key of the top row, by its name in mediakeys.key, and what it does",
          (n, key, f) => {
            if (!SIGNS.includes(key)) fail(unknown("the top row", key, SIGNS));
            (n.keys ??= []).push({ key, run: keep(f, "key") });
          },
        ],
      },
      sandbox: {
        doc: DOC,
        give: [
          "a call by its name, or a new function that runs in the service",
          within("call", "gives", "a function"),
        ],
        limit: LIMIT,
      },
      panel: {
        row: ["a line of text", shown("text")],
        bar: ["a bar for a number from 0 to 1", shown("bar")],
        line: ["a small curve of numbers", shown("line")],
        rows: [
          "as many lines as a function gives: [{ label, text }], or with bar or line",
          (n, f) => (n.rows ??= []).push({ rows: keep(f, "rows") }),
        ],
        key: [
          "a key, its label and what it does. The label can be a function: " +
            "without a label, there is no key at that moment",
          labelled,
        ],
      },
      // Nobody has to take a notice back: each time that somebody looks, these
      // functions say what there is to say now
      notice: {
        text: [
          "the sentence, or nothing: then there is no notice",
          (n, f) => (n.text = keep(f, "text")),
        ],
        urgent: [
          "true: it cannot wait, and has another colour",
          (n, f) => (n.urgent = keep(f, "urgent")),
        ],
        key: [
          "a key, its label and what it does. The label can be a function: " +
            "without a label, there is no key at that moment",
          labelled,
        ],
      },
      test: {
        doc: DOC,
        needs: NEEDS,
        after: [
          "tests that must have passed before",
          (n, ...names) => (n.after = [...(n.after ?? []), ...names]),
        ],
        changes: ["what it changes", (n, t) => (n.changes = t)],
        named: [
          "it runs only when somebody asks for it by its name",
          (n) => (n.named = true),
        ],
        cool: COOL,
        limit: LIMIT,
        run: RUN,
        wrap: WRAP,
      },
      device: {
        pci: [
          "by class, vendor or device, or by a function that knows it",
          chosen("pci"),
        ],
        usb: [
          "one on USB, by class, vendor or product, or by a function",
          chosen("usb"),
        ],
        from: [
          "a thing that a service has: its name, and which one, as for usb",
          (n, service, how = {}) => {
            n.from = service;
            n.thing = typeof how === "function" ? keep(how, "from") : how;
          },
        ],
        service: ["by the service's name", (n, name) => (n.service = name)],
      },
      registers: {
        doc: DOC,
        reg: [
          "one register: name, offset, and its fields or a function",
          (n, name, at, how) => {
            const node = { name, at, bits: 32, fields: {} };
            add((n.regs ??= []), node, "a register");
            const table = how && typeof how === "object";
            configure("register", node, table ? { fields: how } : how, n);
          },
        ],
      },
      register: {
        doc: DOC,
        bits: ["its width: 8, 16, 32 or 64", (n, b) => (n.bits = b)],
        field: [
          "one field: name, highest and lowest bit",
          (n, name, high, low = high) => {
            if (high < low || high >= n.bits)
              fail(`${n.name}.${name}: ${high} to ${low} are not bits of it`);
            for (const [other, [h, l]] of Object.entries(n.fields))
              if (low <= h && high >= l)
                fail(`${n.name}: ${name} and ${other} share a bit`);
            n.fields[name] = [high, low];
          },
        ],
        fields: [
          "several at once, as in the manual's table",
          (n, table) => {
            for (const [name, b] of Object.entries(table))
              KINDS.register.field[1](n, name, ...[b].flat());
          },
        ],
        clears: [
          "fields that a written 1 clears, so update() leaves them alone",
          (n, ...names) => (n.clears = names),
        ],
      },
    };

    // host.js runs lines in JavaScript only; a program may know other languages
    if (program) {
      KINDS.language = { doc: DOC };
      KINDS.service.language = [
        "a language besides JavaScript that a line for it can be written in",
        within("language", "languages", "a language"),
      ];
    }

    // a word that ends a description: it uses it, and gives something else
    const ENDS = { registers: { on: (n, m) => bind(n, m) } };
    // A driver can bring a kind of thing of its own, such as the "view" in
    // js/drivers/hid.js. "words" gets what the words here are made with, and gives
    // a table like those in KINDS. With { anew: true } every word gives a new
    // description and leaves this one as it was, so it can be used in several
    // places, a little different in each: the "film" in js/drivers/display.js. A
    // word there replaces what it changes in the node, and never adds to a list.
    // All drivers of a program share the names: another kind of the same name
    // would take the words away from the first one, whose driver then fails. The
    // same kind may come again, from a driver that failed and is asked again
    const ANEW = new Set(),
      TEXTS = new Map();
    function kind(name, words, ends = {}, { anew = false } = {}) {
      if (Object.hasOwn(KINDS, name) && TEXTS.get(name) !== String(words))
        fail(`there is a kind "${name}" already, this one needs another name`);
      TEXTS.set(name, String(words));
      KINDS[name] = {
        doc: DOC,
        ...words({ add, configure, fail }),
      };
      ENDS[name] = ends;
      if (anew) ANEW.add(name);
      return (title) => builder(name, placed({ kind: name, name: title }));
    }
    const nodes = weak();
    function renewed(kind, b, word, args) {
      const node = nodes.get(b),
        copy = (n) => {
          const more = Object.entries(added.get(node)),
            parent = {};
          added.set(
            parent,
            Object.fromEntries(more.map(([k, w]) => [k, { ...w }])),
          );
          return builder(kind, placed(n), parent);
        },
        given = (x, what) =>
          nodes.get(x)?.kind === kind
            ? x
            : fail(`${what} has to give the ${kind} back`);
      if (word === "use")
        return args.reduce((x, f) => {
          if (typeof f === "function")
            return given(f(x), "a function for .use()");
          const y = renewed(kind, x, "doc", [{}]);
          apply(y, [f], added.get(nodes.get(y)));
          return y;
        }, b);
      if (!KINDS[kind][word])
        return given(added.get(node)[kind][word](b, ...args), `.${word}()`);
      const n = { ...node, doc: { ...node.doc } };
      // a part that this word describes has the words of the fragments, too
      added.set(n, added.get(node));
      KINDS[kind][word][1](n, ...args);
      return copy(n);
    }

    // ---- a builder: every word gives the builder back, for the next one -----
    function builder(kind, node, parent) {
      const words = (parent && added.get(parent)) ?? {};
      added.set(node, words);
      const title = node.name ? `${kind} "${node.name}"` : `the ${kind}`;
      const ends = ENDS[kind] ?? {};
      const names = () => [
        ...Object.keys(KINDS[kind]),
        "use",
        ...Object.keys(ends),
        ...Object.keys(words[kind] ?? {}),
      ];
      const b = new Proxy(Object.freeze({}), {
        get(_, word) {
          // "await" looks for this, and must not find it
          if (word === "then") return undefined;
          if (word === Symbol.toPrimitive)
            return () => fail(`${title} is a description, not a value`);
          if (typeof word === "symbol") return undefined;
          if (Object.hasOwn(ends, word))
            return (...args) => lined(ends[word], node, ...args);
          const mine = KINDS[kind][word],
            theirs = words[kind]?.[word];
          if (!mine && !theirs && word !== "use")
            fail(unknown(title, word, names()));
          return (...args) => {
            if (sealed)
              fail(`${title} runs already; .${word}() only describes`);
            if (ANEW.has(kind)) return renewed(kind, b, word, args);
            if (word === "use") apply(b, args, words);
            else if (mine) mine[1](node, ...args);
            else theirs(b, ...args);
            return b;
          };
        },
        set: (_, word) => fail(`write .${word}(…), not .${word} = …`),
        has: (_, word) => names().includes(word),
        ownKeys: () => [],
      });
      nodes.set(b, node);
      return b;
    }

    // an object names words and what they get; a function gets the builder
    function configure(kind, node, how, parent) {
      const b = builder(kind, node, parent);
      if (typeof how === "function") {
        const r = how(b);
        if (r && typeof r === "object" && typeof r.then === "function")
          fail(`the function that describes ${kind} "${node.name}" is async`);
      } else if (how && typeof how === "object")
        for (const [word, x] of Object.entries(how)) b[word](x);
      else if (how !== undefined)
        fail(`${kind} "${node.name}" needs an object or a function`);
      return b;
    }

    // .use(f): f describes a part. .use(fragment): new words from here on
    function apply(b, parts, words) {
      for (const f of parts) {
        if (typeof f === "function") f(b);
        else if (f?.fragment)
          for (const [k, more] of Object.entries(f.kinds)) {
            if (!KINDS[k]) fail(unknown("the grammar", k, Object.keys(KINDS)));
            for (const [w, g] of Object.entries(more)) {
              if (KINDS[k][w] || words[k]?.[w])
                fail(`fragment "${f.fragment}": ${k} has a "${w}" already`);
              (words[k] ??= {})[w] = g;
            }
          }
        else fail(".use() needs a function or a fragment");
      }
    }
    const fragment = (name, kinds) => ({ fragment: name, kinds });

    // ---- registers in use: every access to the device is a visible call -----
    const mask = ([high, low]) => (1n << BigInt(high - low + 1)) - 1n;
    const small = (v) => (v <= 0xffffffffn ? Number(v) : v);
    // an object that does not answer "undefined" to a name it does not have, and
    // what was read from a register is no number: with "& 31" it would be 0
    const strict = (o, title) =>
      new Proxy(o, {
        get(t, k) {
          if (k === Symbol.toPrimitive && "raw" in t)
            return (hint) =>
              hint === "string"
                ? Object.entries(t).reduce(
                    (s, e) => `${s} ${e.join(" ")}`,
                    title,
                  )
                : fail(
                    `${title} is no number: use .raw, or one of its fields: ` +
                      Object.keys(t).join(", "),
                  );
          if (typeof k === "symbol" || k in t || k === "then" || k === "toJSON")
            return t[k];
          return fail(unknown(title, k, Object.keys(t)));
        },
      });
    function bind(map, m) {
      const out = {};
      for (const r of map.regs) {
        const fields = Object.entries(r.fields);
        const load = () => BigInt(m.read(r.at, r.bits));
        const store = (v) => m.write(r.at, r.bits, small(v));
        const taken = (raw) =>
          strict(
            Object.fromEntries([
              ["raw", small(raw)],
              ...fields.map(([k, b]) => [
                k,
                small((raw >> BigInt(b[1])) & mask(b)),
              ]),
            ]),
            r.name,
          );
        const put = (raw, values) => {
          for (const [k, v] of Object.entries(values)) {
            const b =
              r.fields[k] ?? fail(unknown(r.name, k, Object.keys(r.fields)));
            if (BigInt(v) > mask(b))
              fail(`${v} does not fit into ${r.name}.${k}`);
            const at = BigInt(b[1]);
            raw = (raw & ~(mask(b) << at)) | (BigInt(v) << at);
          }
          return raw;
        };
        out[r.name] = strict(
          {
            read: () => taken(load()),
            write: (v) => store(typeof v === "object" ? put(0n, v) : BigInt(v)),
            update(values) {
              let raw = load();
              for (const k of r.clears ?? []) raw = put(raw, { [k]: 0 });
              store(put(raw, values));
            },
            async until(values, time = "1 s") {
              const end = now() + lined(ms, time);
              for (;;) {
                const v = taken(load());
                if (Object.entries(values).every(([k, x]) => v[k] === x))
                  return v;
                if (now() > end)
                  throw new Error(
                    `${r.name} did not become ${JSON.stringify(values)} ` +
                      `in ${time}; it is ${JSON.stringify(v)}`,
                  );
                await sleep(1);
              }
            },
          },
          r.name,
        );
      }
      return strict(out, `"${map.name}"`);
    }

    // ---- the end of the description -----------------------------------------
    // everything that is missing, all of it at once
    function problems() {
      const list = [];
      const lacks = (n, what) => list.push(`${what}\n  at ${n.at}`);
      for (const s of top.service) {
        const needs = (s.needs ?? []).map((n) => n.name),
          taken = [
            "emit",
            "here",
            "log",
            "settled",
            "slots",
            "state",
            ...needs,
          ];
        for (const c of [...(s.calls ?? []), ...(s.slots ?? [])])
          if (taken.includes(c.name))
            lacks(c, `"${c.name}" means something else inside a service`);
        for (const c of s.calls ?? []) {
          if (!c.run && !program)
            lacks(c, `call "${c.name}" says nowhere what it does`);
          for (const k of Object.keys(c.takes ?? {}))
            if (taken.includes(k))
              lacks(c, `call "${c.name}": an argument cannot be named "${k}"`);
        }
        for (const g of s.sandbox?.gives ?? [])
          if (
            !g.run &&
            !program &&
            !(s.calls ?? []).some((c) => c.name === g.name)
          )
            lacks(g, `"${g.name}" for the sandbox is no call and does nothing`);
        for (const c of s.controls ?? []) {
          const own = (s.calls ?? []).some((x) => x.name === c.name);
          if (!CONTROLS.some((k) => k in c))
            lacks(
              c,
              `setting "${c.name}" needs one of: ${CONTROLS.join(", ")}`,
            );
          else if (!c.page && !own)
            lacks(
              c,
              `setting "${c.name}": there is no call "${c.name}" to change it`,
            );
          if (!c.value && !program && !(c.name in (s.state ?? {})))
            lacks(
              c,
              `setting "${c.name}" is no state, and value(…) is missing`,
            );
        }
        if (s.notice && !s.notice.text && !program)
          lacks(s, "its notice needs a text(…), or there is never one");
        for (const t of s.things ?? []) {
          if (!t.gives?.at)
            lacks(
              t,
              `thing "${t.name}" has to say where it is: gives({ at: … })`,
            );
          if (t.gives?.what || t.gives?.ns)
            lacks(t, `thing "${t.name}": "what" and "ns" are added by here()`);
        }
        if (s.things)
          for (const [list, name] of [
            [s.calls, "list"],
            [s.events, "came"],
            [s.events, "gone"],
          ])
            if (list?.some((x) => x.name === name))
              lacks(s, `"${name}" belongs to its things already`);
        for (const n of s.needs ?? [])
          if (!["pci", "usb", "from", "service"].some((k) => k in n))
            lacks(
              s,
              `need "${n.name}" is chosen with pci, usb, from or service`,
            );
        // of a service that has the thing it needs, and of the kernel itself
        const heard = [
          ...needs,
          ...(s.needs ?? []).map((n) => n.from).filter(Boolean),
          ...KERNEL,
          // and its own ones
          s.name,
        ];
        for (const o of s.on ?? [])
          if (!heard.includes(o.event.split(".")[0]))
            lacks(
              s,
              `it listens to "${o.event}", but does not need that service`,
            );
      }
      for (const t of top.test)
        if (!t.run) lacks(t, `test "${t.name}" says nowhere what it does`);
      return list;
    }
    // A service with things has a call and two events for all of them. host.js
    // does what they say
    const FOR_THINGS = {
      list: "What is there now: each thing with its name as `what`.",
      came: "One of its things has come; ns: when, on the kernel's clock.",
      gone: "One of its things has gone; ns: when, on the kernel's clock.",
    };
    function with_things(s) {
      if (!s.things) return;
      const given = { what: "string", at: "any", ns: "number" };
      (s.calls ??= []).push({
        name: "list",
        doc: { text: FOR_THINGS.list },
        returns: ["any"],
      });
      for (const name of ["came", "gone"])
        (s.events ??= []).push({
          name,
          doc: { text: FOR_THINGS[name] },
          gives: given,
        });
    }
    function done() {
      const list = problems();
      if (list.length) throw new Misuse(list.join("\n"), "");
      if (!sealed) top.service.forEach(with_things);
      sealed = true;
      return {
        services: top.service,
        tests: top.test,
        registers: top.registers,
        functions,
        call,
      };
    }
    const begin = (kind) => (name) => {
      const node = placed({ kind, name });
      add(top[kind], node, `a ${kind}`);
      return builder(kind, node);
    };
    return {
      service: begin("service"),
      test: begin("test"),
      registers: begin("registers"),
      fragment,
      kind,
      near,
      unknown,
      done,
      ms,
      Misuse,
      // for documents, completion and coloured text
      words: () =>
        Object.fromEntries(
          Object.entries(KINDS).map(([k, w]) => [
            k,
            Object.fromEntries(
              Object.entries(w).map(([n, [text]]) => [
                n,
                {
                  text,
                  when:
                    Object.keys(WHEN).find((t) => WHEN[t].includes(n)) ?? "",
                },
              ]),
            ),
          ]),
        ),
      shape,
      misfit,
      typescript,
      order,
    };
  };
})();
