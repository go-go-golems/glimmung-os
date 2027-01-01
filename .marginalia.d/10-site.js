// The site itself: its name, its first page, and which files are source
import { site } from 'marginalia';
import { inThisText } from './lib/processors.js';

export default site('Glimmung OS')
  .lead('Each lab adds one ability to an operating system that begins as an ' +
    'empty folder. The text is on one side, the source it talks about on the ' +
    'other.')
  .guide('handbook/README.md')
  .data('reader/private')
  .source(s => s
    .first('boot', 'arch', 'nucleus', 'monitor', 'lib', 'programs',
      'services', 'runtimes', 'abi', 'js')
    .apart('tools', 'tests')
    .choose(inThisText))
  .facet('x86')
  .facet('arm', 'Arm')
  .earlier('devloop', '~/code/wesen/2026-12-24--f12-os/book/kern/devloop')
  .glossary('reader/glossary.yaml')
  .compileCommands('out/compile_commands.json')
  // dated: they name files as they were then
  .check(c => c.without('reports/**'));
