#!/bin/sh
# qemu.sh — start what tools/build.sh has built in a simulated computer.
#
#   tools/qemu.sh [key=value ...]     the words become lines of glimmung.cfg
#
# The simulator ends when the log says how the run ended, or when it matches
# UNTIL, or after WAIT seconds (20). The log is shown and stays in
# out/run/NAME/serial.txt. NAME is $RUN or "main". Runs with different names can
# go on at the same time. The firmware's variables stay in that folder from one
# run to the next.
#
# After a crash the machine restarts and goes on. If it restarts without a crash
# record, this script says so and fails: a kernel that dies silently does not
# write "end of run". A file crashes.txt on the card is copied to that folder.
#
# DISK=FILE starts from a card that tools/make-card has made, in a USB card
# reader as on the laptop.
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

rm -f "$run/card.img" "$run/crashes.txt" "$log"
if [ -n "${DISK:-}" ]; then
    fat=$DISK@@1M
    drive="-drive if=none,id=card,format=raw,file=$DISK -device qemu-xhci
        -device usb-storage,drive=card,removable=on,bootindex=1"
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
    cp /usr/share/OVMF/OVMF_VARS_4M.fd "$run/variables.fd"

qemu-system-x86_64 -machine q35,smm=on -accel kvm -cpu host \
    -smp "${PROCESSORS:-4}" -m "${MEMORY:-512}" -display none \
    -monitor unix:"$run/monitor",server=on,wait=off \
    -global driver=cfi.pflash01,property=secure,value=on \
    -drive if=pflash,format=raw,unit=0,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.secboot.fd \
    -drive if=pflash,format=raw,unit=1,file="$run/variables.fd" \
    $drive -net none -serial file:"$log" 2>"$run/qemu.txt" &
qemu=$!
trap 'kill $qemu 2>/dev/null || true' EXIT INT TERM

# how often the loader started something, and how often it found a crash record
count() { cat "$log" 2>/dev/null | grep -ac "$1" || true; }
silent_restart() {
    [ "$(count '^loader: .* starts at')" -gt \
        $(($(count "^loader: the run before this one crashed") + 1)) ]
}

until="${UNTIL:+$UNTIL|}end of run|Nothing is started"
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
