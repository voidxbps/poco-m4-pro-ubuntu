#!/usr/bin/env python3
"""Find aarch64 adrp/add pairs referencing a given file offset in a raw Image."""
import struct, sys, gzip
p, target_hex = sys.argv[1], sys.argv[2]
raw = open(p,'rb').read()
if raw[:2]==b'\x1f\x8b': raw=gzip.decompress(raw)
target=int(target_hex,16)
def s21(v): return v- (1<<21) if v & (1<<20) else v
hits=[]
for i in range(0,len(raw)-8,4):
    w=struct.unpack_from('<I',raw,i)[0]
    if (w & 0x9F000000) != 0x90000000:  # adrp
        continue
    immhi=(w>>5)&0x7ffff
    immlo=(w>>29)&3
    page=(i & ~0xfff)+(s21((immhi<<2)|immlo)<<12)
    rd=w&31
    for j in range(i+4,i+40,4):
        w2=struct.unpack_from('<I',raw,j)[0]
        # add Xd, Xn, #imm  (unsigned 12-bit)
        if (w2 & 0xFFC00C00)==0x91000000 and ((w2>>5)&31)==rd and ((w2>>16)&31)==rd:
            imm=(w2>>10)&0xfff
            if (page+imm)==target:
                hits.append((i,hex(i),j,hex(j),rd))
            break
        # add Xd, Xn, #imm with different rn
        if (w2 & 0xFFC00000)==0x91000000 and ((w2>>5)&31)==rd:
            imm=(w2>>10)&0xfff
            if (page+imm)==target:
                hits.append((i,hex(i),j,hex(j),rd))
            break
print('target',hex(target),'hits',len(hits))
for h in hits[:40]: print(h)
