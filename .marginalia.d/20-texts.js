// The texts, in lists. One with about() has a page and a place in the bar.
// The list of files at the left calls them by their titles.

const SHELVES = {
  Overview: 'Where to begin.',
  'Parts of the source': 'What is in a folder, and how it works.',
  Patterns: 'Methods that the source uses: the problem, how it is solved, ' +
    'when to use it and when not.',
};
function shelf({ path }) {
  if (path.startsWith('docs/patterns/')) return 'Patterns';
  return /^(README|handbook)/.test(path) ? 'Overview' : 'Parts of the source';
}
const names = Object.keys(SHELVES);
const asWritten = (a, b) => names.indexOf(a) - names.indexOf(b);

/** @type {import("marginalia").Part} */
export default s => s
  .collection('Labs', c => c
    .one('Lab')
    .files('handbook/[0-9][0-9]-*.md')
    .milestone('lab-')
    .home())
  .collection('Labs on Arm', c => c
    .files('handbook/aarch64/README.md', 'handbook/aarch64/[0-9]*.md',
      'handbook/aarch64/*.md')
    .facet('arm')
    .about('The same nine questions on AArch64, in a simulated machine.'))
  .collection('Guides', c => c
    .files('README.md', 'handbook/README.md', '{arch,nucleus}/README.md',
      '{monitor,lib,tools}/README.md', 'handbook/additional-documents/**/*.md',
      'docs/patterns/*.md')
    .about('How the parts of the source work, and the methods that it uses.')
    .folders(shelf, f => f.about(key => SHELVES[key]).order(asWritten)))
  .collection('Reports', c => c
    .one('Report')
    .files('reports/*.md')
    .about('What the work has shown, told from the end: what we believed, ' +
      'what corrected it, and what we would do again. The originals are in ' +
      'the Obsidian vault.'))
  .sidebar(b => b
    .file('{handbook,reports}/**/[0-9][0-9]-*.md', f => f
      .label(d => d.title && `${d.name.slice(0, 2)} ${short(d.title)}`))
    .file('{README,*/README,{handbook,docs}/**/*}.md', f => f
      .label(d => d.title)));

// "Lab 1: Initial boot", "Lab 1 · The first line" and "GLIMMUNG-OS - How a …":
// the list has the number already, and everything here is Glimmung OS
const short = title => title.replace(/^(Lab \d+( ·|:) |GLIMMUNG-OS - )/, '');
