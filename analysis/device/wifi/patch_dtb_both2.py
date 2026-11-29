#!/usr/bin/env python3
"""Add both compatibles to fleur DTB consys node, updating all FDT header fields."""
import struct, sys

src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
OFF = 47525952
# FDT header v17: magic,total,off_struct,off_strings,off_rsv,version,last_comp,boot_cpu,size_strings,size_struct
hdr = struct.unpack_from('>IIIIIIIIII', d, OFF)
magic, total, ostr, sstr, rsv, ver, last, cpu, szstr, szstruct = hdr
assert magic == 0xD00DFEED
tbl = bytes(d[OFF:OFF+total])
needle = b'mediatek,mt6781-consys'
v = tbl.find(needle, ostr, sstr)
assert v > 0
valstart = v
ln = struct.unpack_from('>I', tbl, valstart-8)[0]
newval = b'mediatek,connectivity-combo\x00mediatek,mt6781-consys\x00'
oldpad = (4 - (ln % 4)) % 4
newpad = (4 - (len(newval) % 4)) % 4
shift = len(newval) - ln + newpad - oldpad
print('shift', shift)
newtbl = bytearray(tbl[:valstart] + newval + b'\0'*newpad + tbl[valstart+ln+oldpad:])
struct.pack_into('>I', newtbl, valstart-8, len(newval))
# update all header fields that shift
struct.pack_into('>IIIIIIIIII', newtbl, 0,
                 0xD00DFEED, total+shift, ostr, sstr+shift, rsv, ver, last, cpu,
                 szstr+shift, szstruct+shift)
d[OFF:OFF+len(newtbl)] = newtbl
open(dst, 'wb').write(d)
print('wrote', dst, 'dtb', total+shift)
