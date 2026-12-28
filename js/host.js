// host.js — runs one service. It is the first text that the program js evaluates,
// and it stays in charge: it hears what init says at the control endpoint
// (programs/init/supervisor.h) and answers everybody else's calls. The service
// itself is a description in the words of grammar.js, with functions in it.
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

  // ---- asking others ---------------------------------------------------------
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

  // ---- the description -------------------------------------------------------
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

  // ---- calls -----------------------------------------------------------------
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
    return (await answer(c, args)) ?? null;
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

  // ---- what init says --------------------------------------------------------
  const orders = {
    load,
    compare: (_, text) => (compare(JSON.parse(text)), ''),
    async start(_, text) {
      state = JSON.parse(text) ?? JSON.parse(JSON.stringify(node.state ?? {}));
      /* a state that is new in this version */
      for (const [k, v] of Object.entries(node.state ?? {})) state[k] ??= v;
      native.limit(PATIENCE);
      if (node.start) await functions(node.start)(scope({}));
      serves = true;
      return '';
    },
    async stop() {
      serves = false;
      native.limit(PATIENCE);
      if (node.stop) await functions(node.stop)(scope({}));
      return JSON.stringify(state);
    },
    eval: async (_, text) => JSON.stringify(await line(text)),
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

  // ---- the loop --------------------------------------------------------------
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
