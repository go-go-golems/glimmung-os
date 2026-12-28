# Tasks

## TODO
- [x] Trace boot, scheduling, requests and teardown against devloop <!-- t:qdvq -->
- [x] Test the proposed boundary and write the teaching sequence <!-- t:yydr -->
- [x] Confirm the nucleus scope with Manuel before implementation <!-- t:vmx6 -->
- [ ] M1 · Bootstrap — In QEMU and then on the F12, boot our loader and nucleus, check the memory map, capture a deliberate fault and read it back after a reset, without a display. Ticket GLIM-BOOT. <!-- t:xarw -->
- [ ] M2 · Monitor — From another computer, freeze, inspect and restart a nucleus that has stopped, over USB Ethernet and HTTP, with SQL history that survives power off. Development boots only. Ticket GLIM-MONITOR. <!-- t:m1e7 -->
- [ ] M3 · Nucleus — Isolate and preempt programs, account for pages and CPU time, and replace a service behind a stable endpoint. The same nucleus file runs with and without the monitor. <!-- t:1ylq -->
- [ ] M4 · Programmable OS — Add the native network and HTTP services, evaluate JavaScript, discover, install and replace services live, and keep native inspection available through a runtime fault. <!-- t:ee1s -->
- [ ] M5 · Hardware and persistence — Isolate devices, drive USB Ethernet from a user program, enroll a workstation, hand over between kernels, recover SQLite and installed services on cold boot and exercise power management. <!-- t:ouuk -->
- [ ] M6 · Graphical runtime — Run the shared Blink toolkit on the F12, prove input and presentation, separate Internet pages and retain HTTP control through a UI crash. <!-- t:ht2f -->
- [ ] M7 · Compiler and self-hosting — Compile and run a component on Glimmung, rebuild the system there, boot the result and verify it independently. <!-- t:3opd -->
