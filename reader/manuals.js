// manuals.js — registers and instructions of the processors: what each is for,
// and the place in the manual that describes it. text.js makes links of them.
//
// To add one, open the manual and check the address first. Intel's are pages of
// the PDF 325462-093. Arm's pages answer 404 if the address is wrong.
const INTEL =
    'https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=',
  ARM = 'https://developer.arm.com/documentation/',
  REG = ARM + 'ddi0601/2025-09/AArch64-Registers/',
  EXT = ARM + 'ddi0601/2025-09/External-Registers/',
  INS = ARM + 'ddi0602/2025-09/Base-Instructions/';

const REGISTERS = {
  CR0: [
    INTEL + 3219,
    'Switches basic functions of the processor on, among them page tables (bit 31) and read-only pages for the kernel, too (bit 16).',
  ],
  CR2: [INTEL + 3219, 'After a page fault: the address that was used.'],
  CR3: [
    INTEL + 3219,
    'The physical address of the first page table. Writing it also removes old translations from the TLB.',
  ],
  CR4: [INTEL + 3220, 'Switches later additions to the processor on.'],
  EFER: [
    INTEL + 3215,
    'Switches 64-bit mode on (bit 8), and allows bit 63 in page tables: no instructions may run there (bit 11).',
  ],
  GDT: [
    INTEL + 3250,
    'A table of segments. In 64-bit mode it still says whether code belongs to the kernel or to a program, and where the TSS is.',
  ],
  IDT: [
    INTEL + 3370,
    'A table with the function that the processor calls for each exception and interrupt.',
  ],
  TSS: [
    INTEL + 3461,
    'In 64-bit mode: the addresses of the stacks that the processor changes to for an exception or interrupt.',
  ],
  TTBR0_EL1: [
    REG + 'TTBR0-EL1--Translation-Table-Base-Register-0--EL1-',
    'The physical address of the first page table for addresses that begin with zeros.',
  ],
  TTBR1_EL1: [
    REG + 'TTBR1-EL1--Translation-Table-Base-Register-1--EL1-',
    'The physical address of the first page table for addresses that begin with ones.',
  ],
  TCR_EL1: [
    REG + 'TCR-EL1--Translation-Control-Register--EL1-',
    'Says how addresses are translated: how long they are, and how large a page is.',
  ],
  MAIR_EL1: [
    REG + 'MAIR-EL1--Memory-Attribute-Indirection-Register--EL1-',
    'A list of eight kinds of memory, with or without cache. An entry of a page table has a number in this list.',
  ],
  SCTLR_EL1: [
    REG + 'SCTLR-EL1--System-Control-Register--EL1-',
    'Switches page tables, caches and other basic functions on.',
  ],
  VBAR_EL1: [
    REG + 'VBAR-EL1--Vector-Base-Address-Register--EL1-',
    'The address of the code that the processor continues with after an exception or interrupt.',
  ],
  ESR_EL1: [
    REG + 'ESR-EL1--Exception-Syndrome-Register--EL1-',
    'After an exception: what kind it was, and details about it.',
  ],
  FAR_EL1: [
    REG + 'FAR-EL1--Fault-Address-Register--EL1-',
    'After a page fault: the address that was used.',
  ],
  ELR_EL1: [
    REG + 'ELR-EL1--Exception-Link-Register--EL1-',
    'After an exception: the address where the interrupted code continues.',
  ],
  SPSR_EL1: [
    REG + 'SPSR-EL1--Saved-Program-Status-Register--EL1-',
    'After an exception: the state of the processor before it.',
  ],
  SP_EL0: [REG + 'SP-EL0--Stack-Pointer--EL0-', 'The stack of a program.'],
  SP_EL1: [REG + 'SP-EL1--Stack-Pointer--EL1-', 'The stack of the kernel.'],
  MPIDR_EL1: [
    REG + 'MPIDR-EL1--Multiprocessor-Affinity-Register',
    'Says which processor this is.',
  ],
  TPIDR_EL1: [
    REG + 'TPIDR-EL1--EL1-Software-Thread-ID-Register',
    'A place for a number that only the kernel can read. The processor does not use it.',
  ],
  TPIDRRO_EL0: [
    REG + 'TPIDRRO-EL0--EL0-Read-Only-Software-Thread-ID-Register',
    'A place for a number that programs can read, but not change. The processor does not use it.',
  ],
  CTR_EL0: [
    REG + 'CTR-EL0--Cache-Type-Register',
    'Says how the caches work, for example how long their lines are.',
  ],
  CPACR_EL1: [
    REG + 'CPACR-EL1--Architectural-Feature-Access-Control-Register',
    'Says who may use the registers for fractions and vectors: nobody, the kernel, or programs as well.',
  ],
  CNTFRQ_EL0: [
    REG + 'CNTFRQ-EL0--Counter-timer-Frequency-Register',
    'How often per second the counter of the timer counts.',
  ],
  CNTVCT_EL0: [
    REG + 'CNTVCT-EL0--Counter-timer-Virtual-Count-Register',
    'The counter of the timer.',
  ],
  CNTKCTL_EL1: [
    REG + 'CNTKCTL-EL1--Counter-timer-Kernel-Control-Register',
    'Says which parts of the timer programs may use.',
  ],
  MDSCR_EL1: [
    REG + 'MDSCR-EL1--Monitor-Debug-System-Control-Register',
    'Switches functions for debugging on, for example single steps.',
  ],
  DAIF: [
    REG + 'DAIF--Interrupt-Mask-Bits',
    'Four bits that hold back debug exceptions, system errors and the two kinds of interrupts.',
  ],
  ICC_IAR1_EL1: [
    REG + 'ICC-IAR1-EL1--Interrupt-Controller-Interrupt-Acknowledge-Register-1',
    'Reading it accepts an interrupt, and gives its number.',
  ],
  ICC_EOIR1_EL1: [
    REG + 'ICC-EOIR1-EL1--Interrupt-Controller-End-Of-Interrupt-Register-1',
    'Writing the number of an interrupt here says that we have dealt with it.',
  ],
  GICR_TYPER: [
    EXT + 'GICR-TYPER--Redistributor-Type-Register',
    'Says which processor this part of the interrupt controller belongs to.',
  ],
};
const INSTRUCTIONS = {
  cld: [INTEL + 845, 'Copying instructions go upwards in memory from now on.'],
  cli: [INTEL + 852, 'Holds interrupts back.'],
  sti: [INTEL + 1963, 'Allows interrupts again.'],
  hlt: [INTEL + 1143, 'Stops the processor until the next interrupt.'],
  pause: [INTEL + 1515, 'A short rest in a loop that waits for something.'],
  int3: [INTEL + 1171, 'Causes a breakpoint exception.'],
  iretq: [INTEL + 1194, 'Goes back to the code that was interrupted.'],
  invlpg: [INTEL + 1189, 'Removes the translation of one page from the TLB.'],
  lgdt: [INTEL + 1257, 'Tells the processor where the GDT is.'],
  lidt: [INTEL + 1257, 'Tells the processor where the IDT is.'],
  ltr: [INTEL + 1280, 'Tells the processor which entry of the GDT has the TSS.'],
  cpuid: [INTEL + 907, 'Asks the processor what it is and what it can do.'],
  rdmsr: [INTEL + 1833, 'Reads one of the many registers that have a number.'],
  wrmsr: [INTEL + 2841, 'Writes one of the many registers that have a number.'],
  rdtsc: [INTEL + 1850, 'Reads the counter that serves as a clock.'],
  brk: [INS + 'BRK--Breakpoint-instruction-', 'Causes a breakpoint exception.'],
  svc: [INS + 'SVC--Supervisor-call-', 'A program calls the kernel.'],
  hvc: [INS + 'HVC--Hypervisor-call-', 'A kernel calls the hypervisor.'],
  eret: [
    INS + 'ERET--Exception-return-',
    'Goes back to the code that was interrupted, or into a program.',
  ],
  wfi: [
    INS + 'WFI--Wait-for-interrupt-',
    'Stops the processor until the next interrupt.',
  ],
  wfe: [
    INS + 'WFE--Wait-for-event-',
    'Stops the processor until an interrupt, or until another processor sends an event.',
  ],
  dsb: [
    INS + 'DSB--Data-synchronization-barrier-',
    'Waits until all earlier accesses to memory are complete.',
  ],
  isb: [
    INS + 'ISB--Instruction-synchronization-barrier-',
    'The instructions after it are read again, with all changes to registers in effect.',
  ],
  tlbi: [
    INS + 'TLBI--TLB-invalidate-operation--an-alias-of-SYS-',
    'Removes translations from the TLB.',
  ],
};

const own = (o, k) => (Object.hasOwn(o, k) ? k : '');
// CR3, TTBR1_EL1 or ttbr1_el1, and TTBR1 for short
export const register = w =>
  w === w.toUpperCase()
    ? own(REGISTERS, w) || own(REGISTERS, w + '_EL1')
    : /_el\d$/.test(w)
      ? own(REGISTERS, w.toUpperCase())
      : '';
export const instruction = w => own(INSTRUCTIONS, w);
// { url, what, from } for a name that one of these two gave
export function manual(name) {
  const [url, what] = REGISTERS[name] || INSTRUCTIONS[name];
  return {
    url,
    what,
    from: url.startsWith(INTEL)
      ? 'Intel manual, page ' + url.slice(INTEL.length)
      : 'Arm reference',
  };
}
