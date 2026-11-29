#!/usr/bin/env python3
"""Swap kernel in a header-v0 boot.img while keeping tail (DTB) offset fixed."""
import struct, sys

def align(x, page):
    return (x + page - 1) // page * page

orig_path, kernel_path, ramdisk_path, out_path = sys.argv[1:5]
d = open(orig_path, 'rb').read()
ksize, kaddr, rsize, raddr, ssize, saddr, tags, page = struct.unpack_from('<8I', d, 8)
kern = open(kernel_path, 'rb').read()
ram = open(ramdisk_path, 'rb').read()
old_kalign = align(ksize, page)
new_kalign = align(len(kern), page)
delta = new_kalign - old_kalign
new_rsize = rsize - delta
assert new_rsize > len(ram), (new_rsize, len(ram))

hdr = bytearray(d[:page])
struct.pack_into('<I', hdr, 8, len(kern))
struct.pack_into('<I', hdr, 16, new_rsize)

ko = page
ro = ko + align(ksize, page)
tail = d[ro + rsize:]          # original tail, starts at fixed offset

img = bytearray(hdr)
img += kern + b'\0' * (new_kalign - len(kern))
img += ram + b'\0' * (new_rsize - len(ram))
img += tail
assert len(img) == len(d), (len(img), len(d))
open(out_path, 'wb').write(img)
print(f'kernel {ksize}->{len(kern)} (aligned {old_kalign}->{new_kalign}, delta={delta})')
print(f'ramdisk slot {rsize}->{new_rsize}; tail {len(tail)} at same offset {ro+rsize}')
print(f'wrote {out_path} ({len(img)} bytes)')
