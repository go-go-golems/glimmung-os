#!/bin/sh
# qemu.sh — start what tools/build.sh has built in a simulated computer.
#
#   tools/qemu.sh [key=value ...]     the words become lines of glimmung.cfg
#
# The simulator ends when the log says "end of run", or what UNTIL says instead,
# or after WAIT seconds (20). The log is shown and stays in
# out/run/NAME/serial.txt. NAME is $RUN or "main". Runs with different names can
# go on at the same time. The firmware's variables stay in that folder from one
# run to the next.
#
# After a crash the machine restarts and goes on. If it restarts without a crash
# record, this script says so and fails: a kernel that dies silently does not
# write "end of run". A file crashes.txt on the card is copied to that folder.
#
# DISK=FILE starts from a card that tools/make-card has made, in a USB card
# reader as on the laptop. The network adapter is at the same controller.
#
# With monitor=on the machine gets a USB network adapter, and a port of this
# computer leads to it: PORT, or one that is free. tools/glim finds it in
# out/run/NAME/address. BEHIND_HUB=1 puts the adapter behind a hub.
#
# With KEEP=1 the machine stays as it is until the seconds are over, and
# tools/ask-qemu can look into it.
set -eu
cd "$(dirname "$0")/.."
run=out/run/${RUN:-main}
card=${CARD:-out/card}
log=$run/serial.txt
mkdir -p "$run"

: >"$run/glimmung.cfg"
for line; do echo "$line" >>"$run/glimmung.cfg"; done

net="-net none"
usb=
[ -z "${DISK:-}" ] || usb="-device ${CONTROLLER:-qemu-xhci},id=usb"
rm -f "$run/address"
# network=on gives the same adapter to a machine without a monitor. Its driver is a
# program then, and an IOMMU limits what the controller can reach.
machine=q35,smm=on
iommu=
# With iommu=on a machine with a monitor has one, too. The laptop's has tables of four
# levels, which is what aw-bits=48 means. LEVELS=3 gives the other kind.
case " $* " in *" network=on "* | *" iommu=on "*)
    machine=$machine,kernel-irqchip=split
    iommu="-device intel-iommu,aw-bits=48"
    [ "${LEVELS:-4}" = 4 ] || iommu="-device intel-iommu,aw-bits=39" ;;
esac
case " $* " in *" monitor=on "* | *" network=on "*)
    port=${PORT:-$(python3 -c 'import socket
s = socket.create_server(("127.0.0.1", 0)); print(s.getsockname()[1])')}
    web=$(python3 -c 'import socket
s = socket.create_server(("127.0.0.1", 0)); print(s.getsockname()[1])')
    echo "127.0.0.1:$port" >"$run/address"
    echo "127.0.0.1:$web" >"$run/web-address"
    echo "key=$(cat out/key)" >>"$run/glimmung.cfg"
    echo "web_key=$(cat out/web-key)" >>"$run/glimmung.cfg"
    # The filter only has a timer, every 1000 us. The simulator's main loop
    # sleeps while the monitor works, and does not see a new connection until
    # its next timer. Without this one, that takes half a second.
    net="-netdev user,id=net,restrict=on,hostfwd=tcp:127.0.0.1:$port-:80,hostfwd=tcp:127.0.0.1:$web-:8080
        -object filter-buffer,id=awake,netdev=net,interval=1000"
    adapter="-device usb-net,id=adapter,netdev=net,bus=usb.0"
    [ -z "${BEHIND_HUB:-}" ] ||
        adapter="-device usb-hub,bus=usb.0,port=1 $adapter,port=1.3"
    usb="-device ${CONTROLLER:-qemu-xhci},id=usb"
    net="$net $adapter"
    ;;
esac

rm -f "$run/card.img" "$run/crashes.txt" "$log"
if [ -n "${DISK:-}" ]; then
    fat=$DISK@@1M
    drive="-drive if=none,id=card,format=raw,file=$DISK
        -device usb-storage,id=reader,drive=card,removable=on,bootindex=1"
    drive="$drive,bus=usb.0,port=4"
    mcopy -o -i "$fat" "$run/glimmung.cfg" ::
else
    # a FAT partition's contents, made without mounting anything
    fat=$run/card.img
    drive="-drive if=none,id=card,format=raw,file=$fat
        -device ide-hd,drive=card,bootindex=1"
    truncate -s 64M "$fat"
    mformat -i "$fat" -F ::
    mcopy -s -i "$fat" "$card"/* "$run/glimmung.cfg" ::
fi

[ -e "$run/variables.fd" ] ||
    cp "${FIRMWARE:-/usr/share/OVMF}"/OVMF_VARS_4M.fd "$run/variables.fd"

qemu-system-x86_64 -machine $machine -accel kvm -cpu host \
    -smp "${PROCESSORS:-4}" -m "${MEMORY:-512}" -display none \
    -monitor unix:"$run/monitor",server=on,wait=off \
    -global driver=cfi.pflash01,property=secure,value=on \
    -drive if=pflash,format=raw,unit=0,readonly=on,file="${FIRMWARE:-/usr/share/OVMF}/OVMF_CODE_4M.secboot.fd" \
    -drive if=pflash,format=raw,unit=1,file="$run/variables.fd" \
    $iommu $usb $drive $net -serial file:"$log" 2>"$run/qemu.txt" &
qemu=$!
trap 'kill $qemu 2>/dev/null || true' EXIT INT TERM

# how often the loader started something, how often it found a crash record, and
# how often somebody has asked for a restart
count() { cat "$log" 2>/dev/null | grep -ac "$1" || true; }
silent_restart() {
    [ "$(count '^loader: .* starts at')" -gt \
        $(($(count "^loader: the run before this one crashed") +
            $(count "^monitor: somebody asks for a restart") + 1)) ]
}

until="${UNTIL:-end of run}|Nothing is started"
tenths=$((${WAIT:-20} * 10))
while [ $tenths -gt 0 ] && kill -0 $qemu 2>/dev/null; do
    [ -z "${KEEP:-}" ] &&
        grep -aqE "$until" "$log" 2>/dev/null && break
    silent_restart && break
    sleep 0.1
    tenths=$((tenths - 1))
done
silent_restart && silent=1 || silent=
kill $qemu 2>/dev/null || true
wait $qemu 2>/dev/null || true
# without the firmware's own lines and its commands for colours and the cursor
sed -i 's/\x1b\[[0-9;=?]*[A-Za-z]//g; s/\r//g; /^BdsDxe: /d' "$log"
sed -n '/^loader:/,$p' "$log"
mcopy -n -i "$fat" ::crashes.txt "$run/crashes.txt" 2>/dev/null || true
[ -z "$silent" ] ||
    { echo "qemu.sh: the machine restarted without a crash record"; exit 1; }
[ -n "${KEEP:-}" ] || [ $tenths -gt 0 ] || { echo "qemu.sh: no end after ${WAIT:-20} s"; exit 1; }
