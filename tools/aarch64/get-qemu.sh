#!/bin/sh
# get-qemu.sh — QEMU for Arm without being root: Ubuntu's own packages, unpacked into
# out/arm-sim. With "sudo apt install qemu-system-arm" it is not needed. The tools
# in this folder take what is installed first.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p out/arm-sim/packages
cd out/arm-sim/packages
apt-get download qemu-system-arm qemu-system-common qemu-system-data \
    qemu-efi-aarch64 ipxe-qemu
for package in *.deb; do dpkg-deb -x "$package" ..; done
../usr/bin/qemu-system-aarch64 --version | head -1
