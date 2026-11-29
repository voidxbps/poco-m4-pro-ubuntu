#!/usr/bin/env python3
"""Stream Android sparse image to raw image with low memory use."""
import struct, sys

src, dst = sys.argv[1:3]
fin = open(src, 'rb')
h = fin.read(28)
magic, maj, minr, fhsz, chsz, blk, total_blks, total_chunks, chk = struct.unpack('<IHHHHIIII', h)
assert magic == 0xED26FF3A, hex(magic)
fout = open(dst, 'wb')
pos = fhsz
for i in range(total_chunks):
    fin.seek(pos)
    ch = fin.read(chsz)
    ctype, res, chunk_sz, total_sz = struct.unpack('<HHII', ch[:12])
    n = chunk_sz * blk
    payload = pos + chsz
    if ctype == 0xCAC1:  # raw
        fin.seek(payload)
        remaining = n
        while remaining:
            b = fin.read(min(remaining, 1 << 20))
            if not b: raise SystemExit('unexpected EOF')
            fout.write(b); remaining -= len(b)
    elif ctype == 0xCAC2:  # fill
        fill = (ch[12:16] * (blk // 4 + 1))[:blk]
        remaining = n
        while remaining:
            k = min(remaining, blk)
            fout.write(fill[:k]); remaining -= k
    elif ctype == 0xCAC3:  # don't care
        zero = b'\0' * blk
        remaining = n
        while remaining:
            k = min(remaining, blk)
            fout.write(zero[:k]); remaining -= k
    else:
        raise SystemExit('unknown chunk type %x' % ctype)
    pos += total_sz
fout.close(); fin.close()
print('wrote', dst, 'size', total_blks * blk)
