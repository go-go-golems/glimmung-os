#!/bin/sh
# qemu.sh — start what tools/aarch64/build.py has built, in QEMU's machine "virt".
#
#   tools/aarch64/qemu.sh [key=value ...]     the same words as for tools/qemu.sh
#
# The simulator ends when the log says "end of run", or what UNTIL says instead, or
# after WAIT seconds (20). The log is shown and stays in out/run/NAME/serial.txt.
# NAME is $RUN or "arm". Runs with different names can go on at the same time.
# PROCESSORS is 1 to 4. MORE has further options for the simulator.
#
# UEFI=1 starts as a real computer does: the firmware, then our loader from a disk
# with out/arm64/card, and MEMORY is 1024 MiB unless it is set. After a crash the
# machine restarts and goes on. The firmware's variables stay in that folder from
# one run to the next. network=on gives it a USB network adapter, and so
# does monitor=on, where PORT leads to the monitor. DISK=FILE is a
# card in a USB reader: CARD=out/arm64/card tools/make-card FILE. With KEEP=1 it
# runs until WAIT is over, and tools/ask-qemu can look into it. CPU names the
# processor to simulate, also on a computer that has one of that kind.
#
# If no simulator for Arm is installed, the one of tools/aarch64/get-qemu.sh is
# taken.
set -eu
cd "$(dirname "$0")/../.."
PATH=$PATH:$PWD/out/arm-sim/usr/bin
run=out/run/${RUN:-arm}
log=$run/serial.txt
sim=$PWD/out/arm-sim
mkdir -p "$run"
: >"$log"
accel="tcg -cpu ${CPU:-cortex-a72}"
[ "$(uname -m)" = aarch64 ] && [ -w /dev/kvm ] && [ -z "${CPU:-}" ] &&
    accel="kvm -cpu host"
start="-kernel out/arm64/Image -initrd out/arm64/programs.bin"
machine=virt,gic-version=3
memory=256
if [ -n "${UEFI:-}" ]; then
    memory=${MEMORY:-1024}
    : >"$run/glimmung.cfg"
    for line; do echo "$line" >>"$run/glimmung.cfg"; done
    rm -f "$run/web-address" "$run/address"
    # Only a timer, every 100 ms. The main loop of QEMU 10.2.1 can sleep through the
    # order to reset, until something else wakes it: 12 of 50 restarts on a
    # computer with an Arm processor, and none of 50 with this. With a network the
    # filter below does it.
    devices="-netdev user,id=quiet,restrict=on
        -object filter-buffer,id=awake,netdev=quiet,interval=100000"
    case " $* " in *" network=on "* | *" monitor=on "*)
        # two free ports: to the monitor, and to the services of the nucleus
        ports=$(python3 -c 'import socket
s = [socket.create_server(("127.0.0.1", 0)) for i in range(2)]
print(*(x.getsockname()[1] for x in s))')
        port=${PORT:-${ports% *}} web=${ports#* }
        echo "127.0.0.1:$web" >"$run/web-address"
        echo "127.0.0.1:$port" >"$run/address"
        echo "key=$(cat out/key)" >>"$run/glimmung.cfg"
        echo "web_key=$(cat out/web-key)" >>"$run/glimmung.cfg"
        # an IOMMU, and behind it a USB controller, as in tools/qemu.sh. The monitor
        # needs none, and gets one with iommu=on
        case " $* " in *" network=on "* | *" iommu=on "*)
            machine=$machine,iommu=smmuv3
            MORE="-global arm-smmuv3.stage=2 ${MORE:-}" ;;
        esac
        devices="-device qemu-xhci,id=usb
            -netdev user,id=net,restrict=on,hostfwd=tcp:127.0.0.1:$port-:80,hostfwd=tcp:127.0.0.1:$web-:8080
            -object filter-buffer,id=awake,netdev=net,interval=1000
            ${BEHIND_HUB:+-device usb-hub,bus=usb.0,port=1}
            -device usb-net,id=adapter,netdev=net,bus=usb.0${BEHIND_HUB:+,port=1.3}" ;;
    esac
    rm -f "$run/card.img" "$run/crashes.txt"
    if [ -n "${DISK:-}" ]; then # as in tools/qemu.sh
        fat=$DISK@@1M
        mcopy -o -i "$fat" "$run/glimmung.cfg" ::
        drive="-drive if=none,id=card,format=raw,file=$DISK
            -device usb-storage,id=reader,drive=card,removable=on,bootindex=1,bus=usb.0,port=4"
        case $devices in *qemu-xhci*) ;; *)
            devices="$devices -device qemu-xhci,id=usb" ;;
        esac
    else
        fat=$run/card.img
        truncate -s 64M "$fat"
        mformat -i "$fat" -F ::
        mcopy -s -i "$fat" out/arm64/card/* "$run/glimmung.cfg" ::
        drive="-drive if=none,id=card,format=raw,file=$fat
            -device virtio-blk-device,drive=card,bootindex=1"
    fi
    firmware=/usr/share/AAVMF
    [ -e $firmware/AAVMF_CODE.no-secboot.fd ] ||
        firmware=$sim/usr/share/AAVMF
    [ -e "$run/arm-variables.fd" ] ||
        cp --sparse=always "$firmware/AAVMF_VARS.fd" "$run/arm-variables.fd"
    start="-drive if=pflash,format=raw,unit=0,readonly=on,file=$firmware/AAVMF_CODE.no-secboot.fd
        -drive if=pflash,format=raw,unit=1,file=$run/arm-variables.fd
        $devices $drive"
fi
# without quotes: the options are words
[ -n "${UEFI:-}" ] && append= || append="-append"
qemu-system-aarch64 -machine $machine -accel $accel \
    -m "$memory" -smp "${PROCESSORS:-1}" -display none -nodefaults -nic none \
    -monitor unix:"$run/monitor",server=on,wait=off -serial "file:$log" \
    $start $append ${append:+"$*"} \
    ${MORE:-} </dev/null 2>"$run/qemu.txt" &
machine=$!
# KILL, because a guest that faults in a loop keeps this simulator from hearing TERM
trap 'kill -9 $machine 2>/dev/null || true; wait $machine 2>/dev/null || true' EXIT
trap 'exit 1' INT TERM # and by that the line above
tries=$((${WAIT:-20} * 20)) good=1
until="${UNTIL:-end of run}"
[ -z "${UEFI:-}" ] || until="$until|Nothing is started"
while [ $tries -gt 0 ]; do
    if [ -z "${KEEP:-}" ] && grep -aqE "$until" "$log"; then
        good=0
        break
    fi
    kill -0 $machine 2>/dev/null || break
    sleep 0.05
    tries=$((tries - 1))
done
sleep 0.05 # the rest of the line
kill -9 $machine 2>/dev/null || true
wait $machine 2>/dev/null || true
if [ -n "${UEFI:-}" ]; then # without the firmware's own lines and its colours
    sed -i 's/\x1b\[[0-9;=?]*[A-Za-z]//g; s/\r//g; /^BdsDxe: /d' "$log"
    sed -n '/^loader:/,$p' "$log"
    mcopy -n -i "$fat" ::crashes.txt "$run/crashes.txt" 2>/dev/null || true
else
    cat "$log"
fi
cat "$run/qemu.txt"
[ $good = 0 ] || [ -n "${KEEP:-}" ] ||
    echo "qemu.sh: the log does not say \"$until\""
exit $good
