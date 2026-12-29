"""other-layout.py FROM TO: a copy of a nucleus whose the_layout has one bit
changed, as if it had been built with other headers."""
import shutil, subprocess, sys

file = bytearray(open(sys.argv[1], "rb").read())


def lines(*command):
    # without LLVM, the tools of the computer itself do
    if not shutil.which(command[0]):
        command = (command[0].removeprefix("llvm-"), *command[1:])
    out = subprocess.run(command, capture_output=True, text=True).stdout
    return [line.split() for line in out.splitlines()]


at = next(int(w[0], 16) for w in lines("llvm-nm", sys.argv[1])
          if w[-1] == "the_layout")
for w in lines("llvm-readelf", "-lW", sys.argv[1]):
    if w[:1] == ["LOAD"]:
        offset, start, size = (int(w[i], 16) for i in (1, 2, 4))
        if start <= at < start + size:
            file[offset + at - start] ^= 1
open(sys.argv[2], "wb").write(file)
