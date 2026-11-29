#!/usr/bin/env python3
"""List FDT node paths matching a filter."""
import struct, sys
path, filt = sys.argv[1], sys.argv[2]
d = open(path, 'rb').read()
idx = int(sys.argv[3]) if len(sys.argv) > 3 else 0
offs = [i for i in range(0, len(d)-40, 4) if struct.unpack_from('>I', d, i)[0] == 0xD00DFEED]
o = offs[idx]
magic, total, ostr, sstr, rsv, ver, last, cpu, szstr, szstruct = struct.unpack_from('>IIIIIIIIII', d, o)
blob = d[o:o+total]
sb = blob[ostr:ostr+szstruct]
p = 0; stack = []
while p < len(sb):
    tag = struct.unpack_from('>I', sb, p)[0]; p += 4
    if tag == 1:
        nl = struct.unpack_from('>I', sb, p)[0]; p += 4
        nm = sb[p:p+nl].rstrip(b'\0').decode(errors='replace'); p += (nl+3)&~3
        stack.append(nm)
        full = '/'.join(stack)
        if filt.lower() in full.lower(): print(full)
    elif tag == 2:
        if stack: stack.pop()
    elif tag == 3:
        ln = struct.unpack_from('>I', sb, p)[0]; p += 8 + ((ln+3)&~3)
    elif tag == 9:
        pass
    else:
        break
