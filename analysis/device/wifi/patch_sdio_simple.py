#!/usr/bin/env python3
"""In-place patch of fleur boot.img DTB: make msdc1 an SDIO host for Wi-Fi.

- host_function (1 byte) 1 (MSDC_SD) -> 2 (MSDC_SDIO)
- 'no-sdio' property name renamed to 'xo-sdio' (same length)
No FDT sizes change, so boot image layout/AVB stays valid.

Usage: patch_sdio_simple.py <img> [out]
"""
import struct, sys

img = sys.argv[1]
d = bytearray(open(img, 'rb').read())
offs = [i for i in range(0, len(d)-40, 4) if struct.unpack_from('>I', d, i)[0] == 0xD00DFEED]
o = max(offs, key=lambda x: struct.unpack_from('>I', d, x+4)[0])
total, ostr, sstr, rsv, ver, last, cpu, szstr, szstruct = struct.unpack_from('>IIIIIIIII', d, o+4)
sb_start, strings_start = o+ostr, o+sstr
print('FDT', hex(o), 'total', hex(total))

def nameoff(s):
    p = d[strings_start:strings_start+szstr].find(s + b'\0')
    assert p >= 0, s
    return p

no = nameoff(b'host_function')
sb = bytes(d[sb_start:sb_start+szstruct])
pat = struct.pack('>III', 3, 1, no)   # FDT_PROP, len=1, nameoff
hits = []
i = 0
while True:
    i = sb.find(pat, i)
    if i < 0: break
    hits.append(i)
    i += 1
print('host_function(len=1) props:', [(hex(h), sb[h+12]) for h in hits])

if len(sys.argv) > 2:
    changed = 0
    for h in hits:
        if sb[h+12] == 1:
            d[sb_start+h+12] = 2
            changed += 1
    assert changed == 1, 'expected exactly one msdc1 host_function=1'
    print('patched host_function 1 -> 2')
    no2 = nameoff(b'no-sdio')
    p = strings_start + no2
    assert bytes(d[p:p+8]) == b'no-sdio\0'
    # rename every occurrence in the strings block (msdc0 + msdc1)
    cnt = 0
    q = strings_start
    end = strings_start + szstr
    while True:
        q = d.find(b'no-sdio\0', q, end)
        if q < 0: break
        d[q:q+7] = b'xo-sdio'
        cnt += 1
        q += 7
    print('renamed', cnt, 'no-sdio properties')
    open(sys.argv[2], 'wb').write(d)
    print('wrote', sys.argv[2], 'size', len(d))
