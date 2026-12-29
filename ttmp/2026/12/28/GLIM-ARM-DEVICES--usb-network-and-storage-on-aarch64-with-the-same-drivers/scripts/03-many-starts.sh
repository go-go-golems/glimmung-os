#!/bin/sh
# 03-many-starts.sh IMAGE SECONDS CORES — start the Arm system from copies of a card,
# eight at a time, until the time is over. It counts those whose USB driver does not
# bring the network within 9 seconds, and asks what their processors do.
image=$1 end=$(($(date +%s) + $2)) cores=$3
one() {
    n=0
    while [ "$(date +%s)" -lt "$end" ]; do
        n=$((n + 1)) name=many-$1-$n
        rm -rf "out/run/$name"
        cp --sparse=always "$image" "out/$name.img"
        UEFI=1 KEEP=1 DISK=out/$name.img WAIT=14 RUN=$name PROCESSORS=3 \
            taskset -c "$cores" tools/aarch64/qemu.sh network=on >/dev/null 2>&1 &
        machine=$!
        for i in $(seq 90); do
            grep -aq "the network is there" "out/run/$name/serial.txt" \
                2>/dev/null && break
            sleep 0.1
        done
        if grep -aq "the network is there" "out/run/$name/serial.txt"; then
            echo good
            kill $machine
            wait $machine 2>/dev/null
            rm -rf "out/run/$name"
        else
            echo "SILENT $name"
            RUN=$name UNTIL=. tools/ask-qemu "info registers -a" \
                >"out/run/$name/registers.txt" 2>&1
            kill $machine
            wait $machine 2>/dev/null
        fi
        rm -f "out/$name.img"
    done
}
for k in 1 2 3 4 5 6 7 8; do one $k & done | sort | uniq -c
