// marginalia run .marginalia.d/test/site.js
// Says what the scripts make of the present texts and names, and fails if a
// link leads nowhere or a command has lost its file.
import { symbols, texts } from 'marginalia';
import { open } from 'marginalia/live';
import { ANCHORS, ROADMAP } from '../40-links.js';
import { COMMANDS } from '../lib/commands.js';
import { numbered } from '../lib/numbers.js';
import { inFolder, inThisText, other, pairs } from '../lib/processors.js';

const m = open(), wrong = [];
const expect = (fits, what) => fits || wrong.push(what);

// every lab and report can be found by its number
const numbers = [['Labs', 'handbook', 9],
  ['Labs on Arm', 'handbook/aarch64', 9],
  ['Reports', 'reports', m.get(texts('Reports')).length]];
for (const [list, folder, last] of numbers) {
  const all = m.get(texts(list));
  for (let n = 1; n <= last; n++)
    expect(all.filter(numbered(folder, n)).length === 1, `${list}: no ${n}`);
  console.log(`${list}: ${all.length} texts, numbers 1 to ${last}`);
}

// the addresses of the milestones are made from their titles
const address = title => title.toLowerCase().replace(/[^\w\s-]/g, '')
  .trim().replace(/\s+/g, '-');
const titles = m.read(ROADMAP).match(/^### M\d\. .*$/gm)
  .map(x => address(x.slice(4)));
for (const [name, anchor] of Object.entries(ANCHORS))
  expect(titles.includes(anchor), `${name}: the roadmap has no #${anchor}`);

// a command begins with settings and careful.sh; the last path is the program
for (const [title, command] of COMMANDS)
  for (const file of command.match(/\b(tools|tests)\/[\w./-]+/g) ?? [])
    expect(m.read(file), `${title}: there is no ${file}`);

// names for both processors
const own = m.get(symbols('{arch,boot,lib,monitor,nucleus,programs}/**'))
  .filter(inFolder);
const twice = pairs(own);
console.log(`${twice.length} names exist for both processors`);
expect(twice.length > 50, 'too few names exist for both processors');
const both = twice.find(p => p.name === 'trap_goes_to');
expect(both, 'trap_goes_to() is not among them');
if (both) {
  // with clang the one for x86-64 comes first, and without it the other one
  const orders = [[both.arm, both.x86], [both.x86, both.arm]];
  const means = text => [...new Set(orders.map(all =>
    inThisText(both.name, all, text).path.split('/')[1]))].join();
  const arm = ['handbook/aarch64/01-the-first-line.md',
    'reports/12-stopping-a-processor-that-only-stops-itself.md',
    'ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/index.md'];
  const x86 = ['README.md', 'arch/README.md', 'monitor/README.md',
    'handbook/01-initial-boot.md', 'docs/patterns/guarded-call.md'];
  for (const [paths, folder] of [[arm, 'aarch64'], [x86, 'x86_64']])
    for (const path of paths)
      expect(means(m.read(path)) === folder, `${path} is not for ${folder}`);
  expect(other(both.x86, own).symbol.path === both.arm.path, 'other()');
}

if (wrong.length)
  throw new Error(`${wrong.length} wrong\n  ${wrong.join('\n  ')}`);
console.log('all fits');
