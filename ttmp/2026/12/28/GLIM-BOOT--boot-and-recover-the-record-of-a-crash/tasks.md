# Tasks

## TODO

- [x] Start: build script, QEMU script, loader and a nucleus that prints its build ID on the serial port
- [x] Memory: boot record, free frames, and a workstation test that catches a missing reservation
- [x] Fault: handlers for every exception, and a planted fault whose address names its line
- [x] Record: store the crash, reset, and have the loader print it on the next boot
- [x] Card: tools/make-card prepares a boot and a debug partition, and refuses disks that are not removable
- [ ] Laptop: the same files boot from the card, crash, and report it after the reset
