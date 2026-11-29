#!/usr/bin/env python3
"""In-place patch of fleur boot.img DTB: make msdc1 an SDIO host for Wi-Fi.

No FDT sizes change: host_function 1 -> 2; 'no-sdio' renamed to 'xo-sdio'
(same length, in the strings block).
"""
import struct, sys

src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
OFF = 0x2d53040
magic, total, ostr, sstr, rsv, ver, last, cpu, szstr, szstruct = struct.unpack_from('>IIIIIIIIII', d, OFF)
assert magic == 0xD00DFEED
sb_start = OFF + ostr
strings_start = OFF + sstr
sb = bytes(d[sb_start:sb_start+szstruct])
strings = bytes(d[strings_start:strings_start+szstr])

p = 0
stack = []
target = None
no_sdio_nameoff = None
while p < len(sb):
    tag = struct.unpack_from('>I', sb, p)[0]
    p += 4
    if tag == 1:  # BEGIN_NODE
        nl = struct.unpack_from('>I', sb, p)[0]; p += 4
        name = sb[p:p+nl].rstrip(b'\0').decode(errors='replace'); p += (nl+3)&~3
        stack.append(name)
    elif tag == 2:  # END_NODE
        if stack: stack.pop()
    elif tag == 3:  # PROP
        ln = struct.unpack_from('>I', sb, p)[0]
        noff = struct.unpack_from('>I', sb, p+4)[0]
        p += 8
        val_off = p  # absolute in boot image
        val = sb[p:p+ln]
        p += (ln+3)&~3
        nm = strings[noff:strings.find(b'\0', noff)].decode(errors='replace')
        path = '/'.join(stack)
        if path == '/msdc1@11240000':
            if nm == 'host_function':
                target = (val_off, ln, val)
            if nm == 'no-sdio':
                no_sdio_nameoff = noff
    elif tag == 9:
        pass
    else:
        break

assert target is not None, 'host_function not found'
vo, ln, val = target
print('host_function len', ln, 'val', val.hex(), 'at file offset', hex(sb_start+vo))
assert ln >= 4
struct.pack_into('>I', d, sb_start+vo, 2)
print('patched host_function 1 -> 2')
assert no_sdio_nameoff is not None, 'no-sdio not found'
no = strings_start + no_sdio_nameoff
print('no-sdio at', hex(no), bytes(d[no:no+8]))
assert bytes(d[no:no+8]) == b'no-sdio\0'
d[no:no+7] = b'xo-sdio'
print('patched no-sdio -> xo-sdio')
open(dst, 'wb').write(d)
print('wrote', dst, 'same size', len(d))
