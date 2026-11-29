#!/usr/bin/env python3
"""Decode ioctl command immediates passed in w1 before calls in an aarch64 disassembly."""
import re, sys
lines = open(sys.argv[1]).read().splitlines()
pat_mov = re.compile(r'mov\s+w1,\s+#0x([0-9a-f]+)')
pat_movk = re.compile(r'movk\s+w1,\s+#0x([0-9a-f]+),\s+lsl #16')
calls = [i for i,l in enumerate(lines) if 'bl' in l and 'ioctl' in l]
for ci in calls:
    val = None
    for j in range(ci-1, max(-1, ci-30), -1):
        m = pat_mov.search(lines[j])
        if m:
            val = int(m.group(1),16)
            for k in range(j+1, ci):
                mk = pat_movk.search(lines[k])
                if mk:
                    val |= int(mk.group(1),16)<<16
            break
    if val is not None:
        dirn=(val>>30)&3; size=(val>>16)&0x3fff
        print(lines[ci].split(':')[0].strip(), hex(val), ['_IO','_IOW','_IOR','_IOWR'][dirn], 'nr',val&0xff, 'size',size)
    else:
        print(lines[ci].split(':')[0].strip(),'?')
