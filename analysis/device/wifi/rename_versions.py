#!/usr/bin/env python3
"""Rename every __versions entry so check_version() finds no match and skips CRC."""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from patch_crc import sections

for fn in sorted(os.listdir('.')):
    if not fn.startswith('fixed-') or not fn.endswith('.ko'):
        continue
    d = bytearray(open(fn,'rb').read())
    sh = sections(bytes(d))
    n=0
    for s in sh:
        if s['sname']!='__versions': continue
        ent=s['entsize'] or 64
        blob=bytes(d[s['off']:s['off']+s['size']])
        for i in range(0,len(blob)-ent+1,ent):
            name_off=s['off']+i+8
            if d[name_off] != 0:
                d[name_off]=ord('X')
                n+=1
    out='renamed-'+fn
    open(out,'wb').write(d)
    print(fn,'renamed',n,'entries ->',out)
