// 02-time-of-an-event.mjs — how long a place takes from one person to the other.
// Run it in the project's folder. It waits 12 s, until the new server has its index of names.
import { spawn } from 'node:child_process';
const env = { ...process.env, READER_PRIVATE: '/tmp/reader-event-test' };
const s = spawn('python3', ['reader/server.py', '--port', '8799'], { env, stdio: 'ignore' });
const U = 'http://127.0.0.1:8799', J = { 'Content-Type': 'application/json' };
for (let i = 0; i < 40; i++) { try { await fetch(U + '/'); break; } catch { await new Promise(r => setTimeout(r, 250)); } }
const A = 'reader=' + 'a'.repeat(32), B = 'reader=' + 'b'.repeat(32);
await fetch(U + '/api/me', { method: 'POST', headers: { ...J, Cookie: B }, body: '{"name":"Bob","colour":3}' });
const r = await fetch(U + '/api/events', { headers: { Cookie: A } }), d = r.body.getReader(), t0 = [];
let t; (async () => { for (;;) { const { value, done } = await d.read(); if (done) return; const x = new TextDecoder().decode(value); if (x.includes('Bob')) { t0.push(performance.now() - t); if (t0.length === 1) console.log(x); } } })().catch(() => {});
await new Promise(r => setTimeout(r, 12000));
for (let i = 0; i < 40; i++) { t = performance.now(); await fetch(U + '/api/here', { method: 'POST', headers: { ...J, Cookie: B }, body: JSON.stringify({ window: '0badcafe', path: 'handbook/02-physical-memory.md', at: '', point: [3, 212 + i], from: [3, 212], to: [3, 240] }) }).then(r => r.ok || console.log(r.status)); await new Promise(r => setTimeout(r, 97)); }
console.log(t0.map(x => x.toFixed(0)).join(" ")); t0.sort((a, b) => a - b); console.log(t0.length, 'events, ms: median', t0[t0.length >> 1].toFixed(1), 'most', t0.at(-1).toFixed(1)); s.kill(); process.exit(0);
