#!/usr/bin/env python3
"""Repack a MediaTek header-v0 boot.img while preserving its exact layout."""
import struct, sys

def align(x, page):
    return (x + page - 1) // page * page

def repack(orig, kernel, ramdisk, out, cmdline=None):
    d = open(orig, 'rb').read()
    assert d[:8] == b'ANDROID!'
    ksize, kaddr, rsize, raddr, ssize, saddr, tags, page = struct.unpack_from('<8I', d, 8)
    oldcmd = d[64:576].rstrip(b'\0')
    if cmdline is None:
        cmdline = oldcmd
    if isinstance(cmdline, str):
        cmdline = cmdline.encode()
    kern = open(kernel, 'rb').read()
    ram = open(ramdisk, 'rb').read()
    assert len(kern) == ksize, (len(kern), ksize)
    assert len(ram) <= rsize, (len(ram), rsize)
    hdr = bytearray(d[:page])
    if cmdline != oldcmd:
        hdr[64:576] = b'\0' * 512
        hdr[64:64+len(cmdline)] = cmdline
    ko = page
    ro = ko + align(ksize, page)
    tail = d[ro + rsize:]
    newram = ram + b'\0' * (rsize - len(ram))
    img = bytearray(hdr) + kern + b'\0' * (align(ksize, page) - ksize)
    img += newram + tail
    assert len(img) == len(d), (len(img), len(d))
    open(out, 'wb').write(img)
    print(f"kernel {len(kern)} (orig {ksize}), ramdisk {len(ram)} -> padded {rsize}, tail {len(tail)}")
    print(f"cmd={cmdline!r} -> {out} ({len(img)} bytes)")

if __name__ == '__main__':
    repack(*sys.argv[1:])
