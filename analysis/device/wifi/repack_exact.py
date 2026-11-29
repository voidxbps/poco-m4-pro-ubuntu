#!/usr/bin/env python3
import struct, sys
orig, kern, ram, out = sys.argv[1:5]
d = open(orig, 'rb').read()
ksize, kaddr, rsize, raddr, ssize, saddr, tags, page = struct.unpack_from('<8I', d, 8)
hk = open(kern, 'rb').read()
hr = open(ram, 'rb').read()
def align(x,p): return (x+p-1)//p*p
old_ko = page
old_ro = old_ko + align(ksize,page)
tail = d[old_ro + rsize:]
hdr = bytearray(d[:page])
struct.pack_into('<I', hdr, 8, len(hk))
struct.pack_into('<I', hdr, 16, len(hr))
img = bytearray(hdr)
img += hk + b'\0' * (align(len(hk),page) - len(hk))
img += hr
img += tail
open(out,'wb').write(img)
print(f'ksize {ksize}->{len(hk)}, rsize {rsize}->{len(hr)}, tail {len(tail)}, total {len(img)}')
