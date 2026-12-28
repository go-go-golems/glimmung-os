// Run only against the trusted F12 checkout. No HTTP server is needed.
import { readFileSync } from "node:fs"
import { join } from "node:path"
import { runInThisContext } from "node:vm"
import assert from "node:assert/strict"

const root = process.argv[2]
const load = file => runInThisContext(
  readFileSync(join(root, "book/kern/devloop/js", file), "utf8"),
  { filename: file })
load("grammar.js")
const make = load("describe.js")
const words = grammar({ file: "counter.js" })
const { service, done } = words
service("counter")
  .doc({ text: "Count completed jobs." })
  .state({ value: 40 })
  .call("increment", {
    doc: "Add amount and return the new count.",
    takes: { amount: "number" },
    returns: "number",
    run: ({ state, amount }) => {
      state.value += amount
      return state.value
    }
  })

const { services: [n], call } = done()
const src = make.importSource(n)
const doc = make.importDoc(n, words)
const scope = make.evalDoc(n)
assert.match(doc, /increment\(amount: number\): Promise<number>/)
assert.match(scope, /variables: value/)
console.log("js/import/src\n" + src)
console.log("js/import/doc\n" + doc)
console.log("js/eval/doc\n" + scope)
for (const lang of make.languages()) {
  const client = make.libraryFor(lang, n, words)
  assert.match(client, /increment/i)
  console.log(lang, "client contains increment")
}
// Exercise the generated client and the original lambda in one process.
// This fixture stands in for transport. It is not an RPC implementation.
const module = await import("data:text/javascript," + encodeURIComponent(src))
const state = { ...n.state }
const client = module.default({
  async ask(name, args) {
    assert.equal(name, "increment")
    assert.deepEqual(args, [1])
    return call(n.calls[0].run)({ state, amount: args[0] })
  }
})
const result = await client.increment(1)
assert.equal(result, 41)
console.log("local result", result)

{
  const { fragment, service, done } = grammar({ file: "jobs.js" })
  const counts = fragment("counts", {
    call: {
      count(c, key) {
        c.returns("number").run(({ state }) => state[key])
      }
    }
  })

  service("jobs")
    .use(counts)
    .doc({ text: "Follow a batch of jobs." })
    .doc(({ state }) => state.done + " completed.")
    .state({ done: 40 })
    .state({ target: 50 }, { until: "changed" })
    .setting("target", s => s
      .doc({ text: "Desired completion percentage." })
      .label("Goal")
      .range(0, 100, 1)
      .unit("%"))
    .call("target", {
      takes: { target: "number" },
      run: ({ state, target }) => {
        if (!Number.isInteger(target) || target < 0 || target > 100)
          throw Error("Expected a whole percentage")
        state.target = target
      }
    })
    .call("read", c => c
      .doc({ text: "Number completed." })
      .count("done"))

  const { services: [jobs], call } = done()
  const read = call(jobs.calls.find(c => c.name === "read").run)
  const live = call(jobs.doc.live)
  const ctx = { state: { ...jobs.state } }
  assert.equal(read(ctx), 40)
  assert.equal(live(ctx), "40 completed.")
  ctx.state.done++
  assert.equal(live(ctx), "41 completed.")
  console.log("fragment read", read(ctx), "live doc", live(ctx))
  assert.deepEqual(jobs.controls[0].range, [0, 100, 1])
  const set = call(jobs.calls.find(c => c.name === "target").run)
  set({ ...ctx, target: 75 })
  assert.equal(ctx.state.target, 75)
  assert.throws(() => set({ ...ctx, target: 101 }), /whole percentage/)
  console.log("setting", JSON.stringify(jobs.controls))
  const broken = grammar({ file: "missing.js" })
  broken.service("bad").state({ target: 50 })
    .setting("target", s => s.range(0, 100, 1))
  assert.throws(() => broken.done(), /there is no call "target"/)
  console.log("missing setter detected")
}

const plan = [
  { name: "report", needs: ["recorder", "jobs"] },
  { name: "jobs", needs: ["clock"] },
  { name: "recorder", needs: ["clock"] },
  { name: "clock", needs: [] }
]
const ordered = words.order(plan, item => item.needs).map(x => x.name)
assert.equal(ordered[0], "clock")
assert.equal(ordered.at(-1), "report")
console.log("startup order", ordered.join(" "))
plan[3].needs.push("report")
assert.throws(() => words.order(plan, x => x.needs), /wait for each other/)
console.log("startup cycle detected")
