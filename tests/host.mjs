// host.mjs — js/host.js under node, with a stand-in for the nucleus and for init.
// It checks what a service hears and answers, without a machine.
import { readFileSync } from 'node:fs';
import { createContext, runInContext } from 'node:vm';
import assert from 'node:assert/strict';

const read = f => readFileSync(new URL('../' + f, import.meta.url), 'utf8');
function service(others = {}) {
  let number = 0, turn;
  const queues = { 257: [], 258: [] }, sent = [], answers = new Map(),
    ended = [];
  const box = createContext({ console });
  const native = {
    once: true,
    print: () => {}, now: () => 5, date: () => 5, limit: () => {},
    file: f => read('js/' + f),
    evaluate: (text, filename) => runInContext(text, box, { filename }),
    send(handle, text) {
      const n = ++number;
      ended.push([n, others[handle](text)]);
      return n;
    },
    collect: n => ended.find(e => e[0] === n && (e[2] = true))[1],
    take(h) {
      const m = queues[h].shift();
      return m ? [m.text, m.n, 1] : -8;
    },
    reply: (n, text) => (answers.get(n)(text), 0),
    wait() {
      const e = ended.find(x => !x[2]);
      if (e) return [1, e[0]];
      for (const h of [257, 258]) if (queues[h].length) return [3, h];
      return [0, 0];
    },
  };
  box.native = native;
  turn = runInContext(read('js/host.js'), box, { filename: 'host.js' });
  const to = h => async text => {
    let done;
    answers.set(++number, x => (done = x));
    queues[h].push({ text, n: number });
    for (let i = 0; i < 50 && done === undefined; i++) {
      turn(0);
      await new Promise(go => setImmediate(go));
    }
    return done;
  };
  return { control: to(257), call: async (call, ...args) =>
    JSON.parse(await to(258)(JSON.stringify({ call, args }))) };
}
let good = 0;
const same = (a, b) => (assert.deepEqual(a, b), good++);
const has = (text, what) => (assert.match(text, what), good++);

const c = service(), source = read('services/counter/service.js');
has(await c.control('load counter\n' + source), /^\+\{.*"increment"/);
same(await c.control('start\nnull'), '+');
same(await c.call('increment', 1), { value: 41 });
has((await c.call('increment', 'x')).error, /amount/);
has((await c.call('nothing')).error, /has no call/);
same(await c.control('eval\nstate.value'), '+41');
same(await c.control('eval\nconst a = state.value; a * 2'), '+82');
same(await c.control('eval\nstate.value = 7;\nstate.value + 1;'), '+8');
has(await c.control('eval\nstate.('), /^-/);
has(await c.control('make import/doc'  + '\n'),
  /increment\(amount: number\): Promise<number>/);
has(await c.control('make docs\n'), /The count is 7/);
has(await c.control('make import/src\n'), /ask\("increment"/);
const kept = await c.control('stop\n');
same(kept, '+{"value":7}');

// the next version gets the state, and one without the call is refused
const next = service();
await next.control('load counter\n' + source.replace('value: 40 }',
  'value: 40, more: 1 }'));
const info = (await c.control('load counter\n' + source)).slice(1);
same(await next.control('compare\n' + info), '+');
same(await next.control('start\n' + kept.slice(1)), '+');
same(await next.control('eval\nstate'), '+{"value":7,"more":1}');
const bad = service();
await bad.control('load counter\nservice("counter").call("other", ' +
  '{ run: () => 1 })');
has(await bad.control('compare\n' + info), /^-the call increment is missing/);
has(await service().control('load counter\nservice("else")'), /^-this text has/);
has(await service().control('load counter\nservice("counter").cal("x")'),
  /^-.*call/);

// a service that uses another one
const shell = service({
  259: t => t.startsWith('info') ? '+' + info : '+300',
  300: t => JSON.stringify({ value: JSON.parse(t).args[0] + 40 }),
});
await shell.control('load shell\n' + read('services/shell/service.js'));
await shell.control('start\nnull');
same(await shell.control(
  'eval\nconst c = await use("counter"); await c.increment(1)'), '+41');
console.log(`host: ${good} checks passed`);
