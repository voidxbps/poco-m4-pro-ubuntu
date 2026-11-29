#!/usr/bin/env python3
"""Zero module __versions CRCs so check_version() skips CRC comparison."""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from patch_crc import sections

def main():
    moddir = sys.argv[1]
    for fn in sorted(os.listdir(moddir)):
        if not fn.startswith('fixed-') or not fn.endswith('.ko'):
            continue
        p = os.path.join(moddir, fn)
        d = bytearray(open(p, 'rb').read())
        sh = sections(bytes(d))
        n = 0
        for s in sh:
            if s['sname'] != '__versions':
                continue
            ent = s['entsize'] or 64
            blob = bytes(d[s['off']:s['off']+s['size']])
            for i in range(0, len(blob) - ent + 1, ent):
                struct.pack_into('<Q', d, s['off'] + i, 0)
                n += 1
        out = os.path.join(moddir, 'zero-' + fn)
        open(out, 'wb').write(d)
        print(fn, 'zeroed', n, 'entries')

main()
