#!/bin/sh
# 01-design-review.sh DOCUMENT TO — DeepSeek looks for mistakes in a design before
# it is built.
timeout 600 pi -p --model lunaroute/deepseek-4.1-flash --no-session --no-tools \
    --no-context-files \
    'You have no tools and no files. The complete design is above. Answer in prose.
     You know UEFI, AArch64, GICv3, SMMUv3 and small kernels well. Find what will
     not work as described: wrong facts about the hardware or the firmware, missing
     steps, wrong order, steps that cannot be tested as claimed. For each: quote the
     sentence, say what happens instead, and what to do. Separate certain from
     needs checking. Then list, as a newcomer to this project, at most five places
     where you had to guess what is meant. No praise.' <"$1" >"$2"
wc -c "$2"
