// describe.js — what can be made from a service's description alone, without the
// service (ticket F12-SERVICES, step G2): the library with which others use it,
// and its documents. So all of them can be read while the service hangs.
// "words" is what grammar() returns; only importDoc needs it.
(function () {
  "use strict";
  const params = (c) => Object.keys(c.takes ?? {}).join(", ");

  // a module; "ask" and "listen" are what the loader gives it
  function importSource(n) {
    return [
      `// ${n.name} ${n.version ?? 1}, made from its description`,
      "export default ({ ask, listen }) => ({",
      ...(n.calls ?? []).map(
        (c) =>
          `  ${c.name}: (${params(c)}) => ask("${c.name}", [${params(c)}]),`,
      ),
      ...(n.events ? ["  on: (event, f) => listen(event, f),"] : []),
      "});",
    ].join("\n");
  }

  // The library in another language, for a text in it that asks this service. Its
  // sentences are comments, so it is its own documentation. "?" in a description:
  // this argument may be missing. A further language adds itself here: how a
  // comment begins, how it writes the name of an argument, and the lines of a
  // function that needs these arguments, and takes more if "more" is a name
  const LIBRARY = {
    scheme: {
      mark: ";;",
      argument: (k) => k,
      define: (n, call, need, more) => [
        `(define (${[`${n}-${call}`, ...need].join(" ")}` +
          `${more && ` . ${more}`})`,
        more
          ? `  (apply ask ${[`'${n}`, `'${call}`, ...need].join(" ")} ${more}))`
          : `  (ask ${[`'${n}`, `'${call}`, ...need].join(" ")}))`,
      ],
    },
    // Common Lisp reads names without regard to case, and three short ones are
    // constants
    lisp: {
      mark: ";;",
      argument: (k) =>
        k.replace(/([a-z0-9])([A-Z])/g, "$1-$2").toLowerCase() +
        (/^(t|nil|pi)$/i.test(k) ? "*" : ""),
      define: (n, call, need, more) => {
        const all = [`"${n}"`, `"${call}"`, ...need].join(" ");
        const takes = [...need, ...(more ? [`&rest ${more}`] : [])];
        return [
          `(defun ${n}-${call} (${takes.join(" ")})`,
          more ? `  (apply #'ask ${all} ${more}))` : `  (ask ${all}))`,
        ];
      },
    },
  };
  function libraryFor(language, n, words) {
    if (language === "go") return goPackage(n, words);
    if (!Object.hasOwn(LIBRARY, language)) return undefined;
    const { mark, argument, define } = LIBRARY[language];
    const out = [
      `${mark} ${n.name} ${n.version ?? 1}, made from its description`,
    ];
    for (const c of n.calls ?? []) {
      const names = Object.entries(c.takes ?? {}).map(([k, s]) => ({
        k: argument(k),
        maybe: typeof s === "string" && /^[^,]*\?/.test(s),
      }));
      const need = names.filter((x) => !x.maybe).map((x) => x.k),
        maybe = names.filter((x) => x.maybe).map((x) => x.k),
        rest = maybe.length ? "more" : "";
      if (c.doc?.text) out.push(`${mark} ${c.doc.text.replace(/\s+/g, " ")}`);
      if (rest) out.push(`${mark} There may be more: ${maybe.join(" ")}`);
      out.push(...define(n.name, c.name, need, rest));
    }
    for (const e of n.events ?? [])
      out.push(`${mark} (on ${n.name}.${e.name} …) ${e.doc?.text ?? ""}`);
    return out.join("\n");
  }
  const languages = () => [...Object.keys(LIBRARY), "go"];

  // The library in Go is a package with a function for each call. Go wants types,
  // so an object becomes a struct, and what may be missing a pointer
  const GO = {
    any: "glim.Any",
    boolean: "bool",
    bytes: "[]byte",
    number: "float64",
    string: "string",
  };
  // no names for an argument: Go's own words, and what each function here uses
  const RESERVED = (
    "break case chan const continue default defer else fallthrough for func go " +
    "goto if import interface map package range return select struct switch type " +
    "var bool byte context ctx err error float64 glim string"
  ).split(" ");
  const large = (k) => k[0].toUpperCase() + k.slice(1);
  // a field, made_up: MadeUp. A call keeps its name: glim finds "zone" from Zone
  const camel = (k) => large(k.replace(/_+([a-z0-9])/g, (_, c) => large(c)));
  const small = (k) => (RESERVED.includes(k) ? k + "_" : k);
  const inGo = (k) => /^[a-z][A-Za-z0-9_]*$/.test(k);

  function goPackage(n, words) {
    const out = [],
      taken = new Set((n.calls ?? []).map((c) => large(c.name)));
    const free = (name) => {
      while (taken.has(name)) name += "_";
      taken.add(name);
      return name;
    };
    const say = (text, indent = "") => {
      let line = `${indent}//`;
      for (const word of text.split(/\s+/).filter(Boolean)) {
        if (line.length + word.length > 78 && line !== `${indent}//`) {
          out.push(line);
          line = `${indent}//`;
        }
        line += ` ${word}`;
      }
      out.push(line);
    };
    const odd = (what, k) =>
      `// Go has no name for ${what} ${JSON.stringify(k)}: ` +
      "glim.Ask, and a type of your own";
    // whoever asks may give any value for "any", and gets one as a text of JSON
    function type(s, indent, given) {
      if (s.list) return `[]${type(s.list, indent, given)}`;
      if (s.type === "any" && given) return "any";
      if (!s.fields)
        return (
          (s.optional && !["any", "bytes"].includes(s.type) ? "*" : "") +
          GO[s.type]
        );
      if (!s.fields.length) return "struct{}";
      const more = `${indent}\t`,
        seen = new Set();
      return [
        "struct {",
        ...s.fields.map(([k, f]) => {
          if (!/^[a-z]\w*$/i.test(k) || seen.has(camel(k)))
            return more + odd("the field", k);
          seen.add(camel(k));
          return (
            `${more}${camel(k)} ${type(f, more, given)} \`json:"${k}"\`` +
            (f.note ? ` // ${f.note}` : "")
          );
        }),
        `${indent}}`,
      ].join("\n");
    }
    // an object gets a name, so that a person can write it: ReadAnswer. The same
    // one again keeps the first name
    const known = new Map();
    function named(s, name, what, given) {
      let lists = "";
      for (; s.list; s = s.list) lists += "[]";
      const text = type(s, "", given);
      if (!s.fields) return lists + text;
      if (!known.has(text)) {
        known.set(text, free(name));
        name = known.get(text);
        out.push(`// ${name} is ${what}.`, `type ${name} ${text}`, "");
      }
      return lists + known.get(text);
    }

    for (const c of n.calls ?? []) {
      if (!inGo(c.name)) {
        out.push(odd("the call", c.name), "");
        continue;
      }
      const f = large(c.name),
        args = Object.entries(c.takes ?? {}).map(([k, s]) => [
          small(inGo(k) ? k : k.replace(/\W/g, "_")),
          named(words.shape(s), f + camel(k), `the argument ${k} of ${f}`, true),
        ]),
        answer = c.returns
          ? named(words.shape(c.returns), `${f}Answer`, `what ${f} answers`)
          : "";
      say(`${f}: ${c.doc?.text || "nobody has written what it does."}`);
      if (c.doc?.example)
        out.push(
          "//",
          "// In JavaScript:",
          "//",
          `//\t${c.doc.example.replace(/\s+/g, " ")}`,
        );
      const takes = ["ctx context.Context", ...args.map((a) => a.join(" "))],
        names = args.map(([k]) => `, ${k}`).join(""),
        ask = `(ctx, "${n.name}", "${c.name}"${names})`,
        gives = answer ? `(${answer}, error)` : "error";
      out.push(
        `func ${f}(${takes.join(", ")}) ${gives} {`,
        ...(answer
          ? [`\treturn glim.Ask[${answer}]${ask}`]
          : [`\t_, err := glim.Ask[glim.None]${ask}`, "\treturn err"]),
        "}",
        "",
      );
    }
    // a part of a description, for Use: so the compiler checks the value's type
    for (const e of n.events ?? []) {
      if (!inGo(e.name)) continue;
      const name = free(`On${large(e.name)}`),
        value = e.gives
          ? named(
              words.shape(e.gives),
              `${large(e.name)}Value`,
              `what comes with the event ${e.name}`,
            )
          : "glim.None";
      say(
        `${name}, for Use: f runs after "${n.name}.${e.name}". ` +
          (e.doc?.text ?? ""),
      );
      out.push(
        `func ${name}(f func(*glim.Ctx, ${value}) error) func(*glim.ServiceB) {`,
        `\treturn func(s *glim.ServiceB) { s.On("${n.name}.${e.name}", f) }`,
        "}",
        "",
      );
    }

    const pack = n.name === "main" ? "main_" : small(n.name);
    const body = out.splice(0),
      uses = (what) => body.some((l) => !/^\s*\/\//.test(l) && l.includes(what)),
      imports = [
        ...(uses("context.") ? ['\t"context"', ""] : []),
        ...(uses("glim.") ? ['\t"glimmung.local/glim"'] : []),
      ],
      one = (n.calls ?? []).find((c) => inGo(c.name));
    say(
      `Package ${n.name} asks the service ${n.name}, version ${n.version ?? 1}. ` +
        `Made from its description. ${n.doc?.text ?? ""}`,
    );
    if (one)
      out.push(
        "//",
        "// Whoever uses it names the calls, and asks no others:",
        "//",
        `//\tNeeds("${n.name}", ${pack}.${large(one.name)})`,
      );
    out.push(`package ${pack}`, "");
    if (imports.length) out.push("import (", ...imports, ")", "");
    return [...out, ...body].join("\n").trimEnd();
  }

  function importDoc(n, words) {
    const type = (s) => (s ? words.typescript(words.shape(s)) : "void");
    const out = [`// ${n.name} ${n.version ?? 1}`];
    const about = (x) => x.doc?.text && out.push(`/** ${x.doc.text} */`);
    for (const c of n.calls ?? []) {
      about(c);
      const args = Object.entries(c.takes ?? {}).map(([k, s]) => {
        const x = words.shape(s);
        return `${k}${x.optional ? "?" : ""}: ${words.typescript(x)}`;
      });
      out.push(`${c.name}(${args.join(", ")}): Promise<${type(c.returns)}>;`);
      if (c.doc?.example) out.push(`// ${c.doc.example}`);
    }
    for (const e of n.events ?? []) {
      about(e);
      const value = e.gives ? `${e.name}: ${type(e.gives)}` : "";
      out.push(`on("${e.name}", (${value}) => void);`);
    }
    return out.join("\n");
  }

  function device({ pci, usb }) {
    const how = pci ?? usb,
      kind = usb ? "USB device" : "device";
    if (typeof how !== "object") return `a ${kind}`;
    const said = ([k, v]) => `${k} ${v?.toString(16)}`;
    return `the ${kind} of ${Object.entries(how).map(said).join(", ")}`;
  }

  // "live" is what the service says about itself at this moment, if it answers
  function docs(n, live = "") {
    const { live: _, text, ...more } = n.doc ?? {};
    return [
      `${n.name} ${n.version ?? 1}`,
      ...[text, live].filter(Boolean),
      ...Object.entries(more).map(([k, v]) =>
        typeof v === "object"
          ? [`${k}:`, ...Object.entries(v).map((x) => `  ${x.join("  ")}`)]
          : `${k}: ${v}`,
      ),
    ]
      .flat()
      .join("\n");
  }

  function evalDoc(n) {
    const line = (name, what) => `${name.padEnd(10)} ${what ?? ""}`.trimEnd();
    const calls = (list) =>
      (list ?? []).map((c) => line(`${c.name}()`, c.doc?.text));
    const panel = n.panel ? [line("panel()", "its panel, now")] : [];
    if (n.sandbox) {
      // what the sandbox says about a call counts before what the call says
      const gives = (n.sandbox.gives ?? []).map((g) => ({
        ...(n.calls ?? []).find((c) => c.name === g.name),
        ...g,
      }));
      return [
        `A line runs in a sandbox beside ${n.name} and can use only:`,
        ...calls(gives),
      ].join("\n");
    }
    const until = (k) =>
      n.thisKernel?.includes(k)
        ? `${k} (until the next kernel)`
        : n.settings?.includes(k)
          ? `${k} (a setting)`
          : k;
    const state =
      Object.keys(n.state ?? {})
        .map(until)
        .join(", ") || "none";
    return [
      `A line runs inside ${n.name} and can use:`,
      line("state", `its variables: ${state}`),
      ...calls(n.calls),
      ...calls(n.slots),
      ...(n.needs ?? []).map((x) =>
        line(x.name, x.service ? `the service ${x.service}` : device(x)),
      ),
      ...panel,
      ...(n.panel ? [line('press("r")', "press a key of it")] : []),
    ].join("\n");
  }

  return { importSource, libraryFor, languages, importDoc, docs, evalDoc };
})();
