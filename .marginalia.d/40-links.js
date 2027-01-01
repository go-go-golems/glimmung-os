// Words in the texts that become links: "lab 5", "Arm lab 5", "report 05" and
// "M2". A name of a ticket is one by the rules in 30-tickets.js.
import { numbered } from './lib/numbers.js';

export const ROADMAP = 'ttmp/2026/12/27/' +
  'GLIM-NUCLEUS--what-belongs-in-the-nucleus/design-doc/' +
  '02-glimmung-os-roadmap-and-implementation-guide.md';

// the titles of section 15 in the roadmap, as addresses
export const ANCHORS = {
  M1: 'm1-bootstrap',
  M2: 'm2-monitor',
  M3: 'm3-nucleus',
  M4: 'm4-programmable-os',
  M5: 'm5-hardware-and-persistence',
  M6: 'm6-graphical-runtime',
  M7: 'm7-compiler-and-self-hosting',
};

// In the texts about Arm, "lab 5" can be either handbook's. Almost all of them
// have links of their own, so they are left out.
const NOT_ARM = ['README.md', '{arch,nucleus,monitor,lib,tools,docs}/**/*.md',
  'handbook/*.md', 'handbook/additional-documents/**', 'reports/**',
  'ttmp/**/GLIM-{NUCLEUS,BOOT,MONITOR,EXEC,LIVE,DEVICES,READER}*/**'];

// On 28 December 2026, M2 and M3 changed places. The diary of GLIM-NUCLEUS,
// its reviews and guide 01 are older, and "M2" means something else there.
const AFTER_THE_CHANGE = ['README.md', 'handbook/**', 'docs/**', ROADMAP,
  'ttmp/2026/12/27/GLIM-NUCLEUS*/{index,tasks}.md', 'ttmp/2026/12/2[89]/**',
  'ttmp/2026/12/3*/**', 'ttmp/2027/**'];

/** @type {import("marginalia").Part} */
export default s => s
  .link('arm-lab', l => l
    .doc('A lab of the handbook for AArch64.')
    .match(/\bArm [Ll]ab (\d)\b/)
    .to((m, repo) => repo.text(numbered('handbook/aarch64', m[1])))
    .must())
  .link('lab', l => l
    .doc('A lab of the handbook. Of "labs 5 to 9", the first one.')
    .match(/\b[Ll]abs? (\d)\b/)
    .within(NOT_ARM)
    .to((m, repo) => repo.text(numbered('handbook', m[1])))
    .must())
  .link('report', l => l
    .match(/\b[Rr]eport (\d\d?)\b/)
    .to((m, repo) => repo.text(numbered('reports', m[1]))))
  .link('milestone', l => l
    .doc({ text: 'A milestone of the roadmap.', see: ROADMAP })
    .match(/\bM[1-7]\b/)
    .within(AFTER_THE_CHANGE)
    .to(m => `/doc/${ROADMAP}#${ANCHORS[m[0]]}`)
    .hint(m => `Milestone ${m[0]}`));
