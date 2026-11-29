#!/usr/bin/env python3
"""Patch fleur boot.img DTB compatible to mediatek,connectivity-combo in place."""
import struct, sys

src, dst = sys.argv[1:3]
d = bytearray(open(src, 'rb').read())
OFF = 47525952
magic, total, ostr, sstr, rsv, ver = struct.unpack_from('>IIIIII', d, OFF)
assert magic == 0xD00DFEED
tbl = bytes(d[OFF:OFF+total])
needle = b'mediatek,mt6781-consys'
v = tbl.find(needle)
assert v > 12, 'string not found'
# value begins at the start of the compatible string list
valstart = v
ln = struct.unpack_from('>I', tbl, valstart-8)[0]
nameoff = struct.unpack_from('>I', tbl, valstart-4)[0]
name = tbl[sstr+nameoff:]
name = name[:name.find(b'\0')].decode(errors='replace')
print('prop name', name, 'len', ln, 'value', tbl[valstart:valstart+ln][:80])
assert name == 'compatible'
newval = tbl[valstart:valstart+ln].replace(needle, b'mediatek,connectivity-combo')
oldpad = (4 - (ln % 4)) % 4
newpad = (4 - (len(newval) % 4)) % 4
shift = len(newval) - ln + newpad - oldpad
print('shift', shift)
prefix = tbl[:valstart]
suffix = tbl[valstart+ln+oldpad:]
newtbl = bytearray(prefix + newval + b'\0'*newpad + suffix)
struct.pack_into('>I', newtbl, valstart-8, len(newval))
new_total = total + shift
struct.pack_into('>IIIIII', newtbl, 0, 0xD00DFEED, new_total, ostr, sstr+shift, rsv, ver)
d[OFF:OFF+len(newtbl)] = newtbl
open(dst, 'wb').write(d)
print('wrote', dst, 'dtb size', new_total)
