// host.js — runs one service. It is the first text that the program js
// evaluates, and it stays in charge: it hears what init says at the control
// endpoint (programs/init/supervisor.h) and answers everybody else's calls. The
// service itself is a description in the words of grammar.js, with functions in
// it.
(function (native) {
  'use strict';
  // init grants them in this order before it starts us
  const CONTROL = 257, PUBLIC = 258, SYSTEM = 259;
  const NO_LIMIT = Infinity, PATIENCE = 2000, ROOM = 65536;
  const TIME = 0, REQUEST = 1, ENDPOINT = 3; // what native.wait() reports
  const REFUSED = { '-9': 'nobody took the question in time', '-10':
    'the service has ended or was too slow. What it did is unknown' };
  const plain = message => Object.assign(new Error(message), { stack: '' });
  const sentence = e => String(e?.message ?? e).split('\n')[0];

  native.evaluate(native.file('grammar.js'), 'grammar.js');
  const make = native.evaluate(native.file('describe.js'), 'describe.js');
  let words, node, functions, state, source;
  let serves = false;

  // ---- settings: variables with { until: 'changed' }
  // ------------------------- The store keeps them. A call is answered after
  // its changes are safe.
  const seen = new Map(), touched = new Set(); // what each was, who has changed
  let last = { text: '{}', done: Promise.resolve() }; // what was sent last
  const settings = () => Object.fromEntries(
    (node.settings ?? []).map(k => [k, state[k]]));
  function look() {
    for (const [k, v] of Object.entries(settings())) {
      const text = JSON.stringify(v);
      if (seen.has(k) && seen.get(k) !== text) touched.add(k);
      seen.set(k, text);
    }
  }
  function keep() {
    look();
    const text = JSON.stringify(settings());
    // The same text again: it is safe when the first one is.
    if (text !== last.text) {
      const mine = last = { text, done: init(`keep\n${text}`).catch(() => {
        // Without a store nothing is kept, and the list of services says so.
        // When it opens, orders.settings goes on from there.
        if (last === mine) last = { text: '', done: Promise.resolve() };
      }) };
    }
    return last.done;
  }
  // What the store has. Only somebody's change since we began is newer.
  function take(kept) {
    look();
    for (const k of node.settings ?? [])
      if (k in kept && !touched.has(k)) state[k] = kept[k];
    for (const k of node.settings ?? []) seen.set(k, JSON.stringify(state[k]));
  }

  // ---- asking others
  // ---------------------------------------------------------
  const waiting = new Map(); // number of a request -> what to do with its answer
  function question(handle, text, ms) {
    return new Promise((yes, no) => {
      const request = native.send(handle, text, ms, ROOM);
      if (request < 0) no(plain(`the question was refused (${request})`));
      else waiting.set(request, { yes, no });
    });
  }
  function settle(request) {
    const answer = native.collect(request), w = waiting.get(request);
    waiting.delete(request);
    if (!w) return;
    if (typeof answer === 'string') w.yes(answer);
    else w.no(plain(REFUSED[answer] ?? `no answer (${answer})`));
  }
  async function init(line) {
    const answer = await question(SYSTEM, line, 10000);
    if (answer[0] !== '+') throw plain(answer.slice(1));
    return answer.slice(1);
  }
  const handles = new Map();
  async function ask(service, call, args, ms = 10000) {
    if (!handles.has(service))
      handles.set(service, Number(await init(`find ${service}\n`)));
    const text = JSON.stringify({ call, args });
    const answer = JSON.parse(await question(handles.get(service), text, ms));
    if ('error' in answer) throw plain(`${service}.${call}: ${answer.error}`);
    return answer.value;
  }
  // the library of another service: a function for each of its calls
  async function use(service) {
    const info = JSON.parse(await init(`info ${service}\n`));
    return Object.freeze(Object.fromEntries((info.calls ?? []).map(c =>
      [c.name, (...args) => ask(service, c.name, args)])));
  }

  // ---- the description
  // -------------------------------------------------------
  function load(name, text) {
    source = `${name}.js`;
    words = grammar({ file: source });
    for (const w of ['service', 'fragment'])
      Object.defineProperty(globalThis, w, { value: words[w], writable: true });
    native.limit(PATIENCE);
    native.evaluate(text, source);
    const all = words.done();
    if (all.services.length !== 1 || all.services[0].name !== name)
      throw plain(`this text has to describe one service with the name ${name}`);
    [node] = all.services;
    functions = all.call;
    return JSON.stringify(node);
  }
  function compare(before) {
    const now = new Map((node.calls ?? []).map(c => [c.name, c]));
    for (const old of before.calls ?? []) {
      const c = now.get(old.name);
      if (!c) throw plain(`the call ${old.name} is missing, and others use it`);
      const [a, b] = [old, c].map(x => JSON.stringify(x.takes ?? {}));
      if (a !== b) throw plain(`the call ${old.name} takes something else now`);
    }
  }

  // ---- calls
  // -----------------------------------------------------------------
  function check(shape, value, what) {
    const wrong = shape && words.misfit(words.shape(shape), value, what);
    if (wrong) throw plain(wrong);
  }
  const scope = more => ({ name: node.name, state, use, ask,
    log: (...x) => native.print(x.join(' ')), now: native.now,
    ...Object.fromEntries((node.calls ?? []).map(c =>
      [c.name, (...args) => answer(c, args)])), ...more });
  async function answer(c, args) {
    const names = Object.keys(c.takes ?? {});
    if (!Array.isArray(args) || args.length > names.length)
      throw plain(`${c.name} takes ${names.length} arguments`);
    const given = Object.fromEntries(
      names.map((n, i) => [n, args[i] ?? undefined]));
    for (const n of names) check(c.takes[n], given[n], n);
    const run = (c.wraps ?? []).reduceRight(
      (next, w) => functions(w)(next), functions(c.run));
    native.limit(PATIENCE);
    const value = await run(scope(given));
    check(c.returns, value, `the answer of ${c.name}`);
    return value;
  }
  async function called(text) {
    const { call, args = [] } = JSON.parse(text);
    const c = (node.calls ?? []).find(x => x.name === call);
    if (!c) throw plain(`${node.name} has no call "${call}"`);
    try {
      return (await answer(c, args)) ?? null;
    } finally {
      await keep();
    }
  }

  // A line inside of the service. Its value is that of its last expression.
  async function line(text) {
    const names = scope({}), keys = Object.keys(names).join(', ');
    const build = body => native.evaluate(
      `(async ({ ${keys} }) => { ${body} })`, 'line');
    const cut = Math.max(text.trimEnd().replace(/;$/, '').lastIndexOf(';'),
      text.trimEnd().lastIndexOf('\n')) + 1;
    let f, first;
    for (const body of [`return (${text}\n)`,
      `${text.slice(0, cut)}\nreturn (${text.slice(cut).replace(/;\s*$/, '')}\n)`,
      text])
      try {
        f = build(body);
        break;
      } catch (e) {
        first ??= e;
        if (e.name !== 'SyntaxError') throw e;
        if (body === text) throw e;
      }
    native.limit(PATIENCE);
    return (await f(names)) ?? null;
  }

  // ---- what init says
  // --------------------------------------------------------
  const orders = {
    load,
    compare: (_, text) => (compare(JSON.parse(text)), ''),
    async start(_, text) {
      const [before, kept] = text.split('\n');
      state = JSON.parse(before) ?? {};
      // What the version before has handed over is the newest. What is new in
      // this one comes from the store, or else from the description.
      const first = JSON.parse(JSON.stringify(node.state ?? {}));
      for (const [k, v] of Object.entries(first))
        if (state[k] === undefined || state[k] === null) state[k] = v;
        else if (JSON.stringify(state[k]) !== JSON.stringify(v)) touched.add(k);
      take(kept ? JSON.parse(kept) : {});
      last.text = kept ? '' : JSON.stringify(settings());
      native.limit(PATIENCE);
      if (node.start) await functions(node.start)(scope({}));
      serves = true;
      if (kept) await keep();
      return '';
    },
    async stop() {
      serves = false;
      native.limit(PATIENCE);
      if (node.stop) await functions(node.stop)(scope({}));
      return JSON.stringify(state);
    },
    async settings(_, text) {
      take(JSON.parse(text));
      last.text = '';
      await keep();
      return '';
    },
    async eval(_, text) {
      try {
        return JSON.stringify(await line(text));
      } finally {
        await keep();
      }
    },
    make(what) {
      const live = node.doc?.live ? functions(node.doc.live)(scope({})) : '';
      const texts = { 'import/src': () => make.importSource(node),
        'import/doc': () => make.importDoc(node, words),
        'eval/doc': () => make.evalDoc(node), docs: () => make.docs(node, live) };
      if (!texts[what]) throw plain(`"${what}" cannot be made`);
      return texts[what]();
    },
  };
  async function ordered(text) {
    const end = text.indexOf('\n'),
      [verb, name = ''] = text.slice(0, end).split(' ');
    if (!Object.hasOwn(orders, verb)) throw plain(`"${verb}" is not known`);
    return orders[verb](name, text.slice(end + 1));
  }

  // ---- the loop
  // --------------------------------------------------------------
  function message(from) {
    const got = native.take(from);
    if (!Array.isArray(got)) return; // it is empty, or not ours at the moment
    const [text, request] = got;
    const say = s => {
      if (s.length > ROOM / 2 && native.reply(request, s) < 0)
        native.reply(request, from === CONTROL ? '-the answer is too long'
          : '{"error":"the answer is too long"}');
      else if (s.length <= ROOM / 2) native.reply(request, s);
    };
    if (from === CONTROL)
      ordered(text).then(s => say('+' + (s ?? '')), e => say('-' + sentence(e)));
    else
      called(text).then(value => say(JSON.stringify({ value })),
        e => say(JSON.stringify({ error: sentence(e) })));
  }
  function turn(wait) {
    const [kind, which] = native.wait(wait);
    native.limit(NO_LIMIT);
    if (kind === ENDPOINT) message(which);
    if (kind === REQUEST) settle(which);
    return kind !== TIME;
  }
  if (native.once) return turn; // tests/host.mjs calls it by itself
  for (;;) turn(Infinity);
})(native);
