#!/usr/bin/env python3
"""Extract MediaTek WMT ioctl constants from aarch64 disassembly."""
import re, sys
lines = open(sys.argv[1]).read().splitlines()
found = {}
for i, line in enumerate(lines):
    m = re.search(r'mov\s+w(\d+),\s+#0xa0([0-9a-f]{2})\b', line)
    if not m:
        continue
    reg, nr = m.group(1), int(m.group(2), 16)
    val = 0xa000 | nr
    # look ahead for movk of same register in next 4 instructions
    for line2 in lines[i+1:i+5]:
        mk = re.search(r'movk\s+w%s,\s+#0x([0-9a-f]+),\s+lsl #16' % reg, line2)
        if mk:
            val |= int(mk.group(1), 16) << 16
            break
    dirn = (val >> 30) & 3
    size = (val >> 16) & 0x3fff
    cmd = {
        0: '_IO', 1: '_IOW', 2: '_IOR', 3: '_IOWR'
    }[dirn]
    found[hex(val)] = (cmd, 0xA0, nr, size)

for v in sorted(found, key=lambda x: int(x,16)):
    cmd, typ, nr, size = found[v]
    print(f'{v:>12}  {cmd}(0xA0, {nr}, size={size})')
