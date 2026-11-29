#!/usr/bin/env python3
"""Minimal FDT reader: print a node's property u32 value."""
import struct, sys

path, node, prop = sys.argv[1], sys.argv[2], sys.argv[3]
d = open(path, 'rb').read()
# find FDT header
off = None
for i in range(0, len(d) - 40, 4):
    if struct.unpack_from('>I', d, i)[0] == 0xD00DFEED:
        off = i
        break
assert off is not None, 'no FDT'
magic, total, ostr, sstr, rsv, ver, last, cpu, szstr, szstruct = struct.unpack_from('>IIIIIIIIII', d, off)
blob = d[off:off+total]
struct_block = blob[ostr:ostr+szstruct]
strings = blob[sstr:sstr+szstr]
p = 0
stack = []
found = None
while p < len(struct_block):
    tag = struct.unpack_from('>I', struct_block, p)[0]
    p += 4
    if tag == 1:  # BEGIN_NODE
        nlen = struct.unpack_from('>I', struct_block, p)[0]
        p += 4
        name = struct_block[p:p+nlen].rstrip(b'\0').decode(errors='replace')
        p += (nlen + 3) & ~3
        stack.append(name)
    elif tag == 2:  # END_NODE
        stack.pop()
    elif tag == 3:  # PROP
        ln = struct.unpack_from('>I', struct_block, p)[0]
        noff = struct.unpack_from('>I', struct_block, p+4)[0]
        p += 8
        val = struct_block[p:p+ln]
        p += (ln + 3) & ~3
        nm = strings[noff:strings.find(b'\0', noff)].decode(errors='replace')
        if '/'.join(stack) == node and nm == prop:
            found = val
    elif tag == 9:  # NOP
        pass
    elif tag == 10:
        break
    else:
        break
if found is None:
    print('NOT FOUND', node, prop)
else:
    print(' '.join(hex(struct.unpack_from('>I', found, i)[0]) for i in range(0, len(found)-3, 4)))
