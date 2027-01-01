// The commands that Ctrl-K offers: what it does, the command, and other words
// by which it is found. Simulators go through careful.sh, as AGENTS.md says.
export const COMMANDS = [
  ['Build everything', 'tools/build.sh', 'compile make'],
  ['Run all tests on uu', 'tools/far.sh tests/run.sh', 'check verify suite'],
  ['Run one test here', 'tools/careful.sh tests/run.sh sql', 'check verify'],
  ['Start a nucleus that hangs, with the monitor',
    'KEEP=1 WAIT=600 PROCESSORS=3 tools/careful.sh tools/qemu.sh ' +
    'monitor=on trial=hang &', 'qemu simulator boot run'],
  ['Open the page of the monitor', 'tools/glim open', 'browser'],
  ['Where does the nucleus stand?', 'tools/glim freeze', 'hold stop hang'],
  ['What did this run do differently?', 'tools/glim differences',
    'history compare sql'],
  ['Build for AArch64', 'python3 tools/aarch64/build.py', 'arm compile'],
  ['Run the Arm tests on n16', 'tools/aarch64/far.sh n16', 'aarch64 check'],
  ['References that lead nowhere', 'marginalia check', 'links broken'],
  ['Wait for comments', 'marginalia comments wait', 'observer answer'],
];
