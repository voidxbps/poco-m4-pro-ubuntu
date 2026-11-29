#!/usr/bin/env python3
"""Minimal ext4 (extent-based) reader: extract files by path."""
import struct, sys

class Ext4:
    def __init__(self, path):
        self.f = open(path, 'rb')
        self.f.seek(1024)
        sb = self.f.read(1024)
        self.logbs = struct.unpack_from('<I', sb, 24)[0]
        self.bs = 1024 << self.logbs
        self.ipg = struct.unpack_from('<I', sb, 40)[0]
        self.inodes = struct.unpack_from('<I', sb, 0)[0]
        self.first_data = struct.unpack_from('<I', sb, 20)[0]
        self.inode_size = struct.unpack_from('<H', sb, 88)[0]
        self.bpg = struct.unpack_from('<I', sb, 32)[0]
        self.gdt = (self.first_data + 1) * self.bs
        self.gd_size = struct.unpack_from('<H', sb, 254)[0] or 32
        print('ext4 bs=%d ipg=%d inode_size=%d' % (self.bs, self.ipg, self.inode_size), file=sys.stderr)

    def block(self, n):
        self.f.seek(n * self.bs)
        return self.f.read(self.bs)

    def inode(self, num):
        if num == 0: return None
        g = (num - 1) // self.ipg
        idx = (num - 1) % self.ipg
        self.f.seek(self.gdt + g * self.gd_size)
        gd = self.f.read(self.gd_size)
        itbl = struct.unpack_from('<I', gd, 8)[0]
        self.f.seek(itbl * self.bs + idx * self.inode_size)
        raw = self.f.read(self.inode_size)
        size = struct.unpack_from('<I', raw, 4)[0]
        flags = struct.unpack_from('<I', raw, 32)[0]
        return raw, size, flags

    def extents(self, inode, maxlogical):
        raw, size, flags = inode
        mapping = {}
        hdr = raw[40:100]
        def parse_block(data, depth):
            magic, n, mx, dep = struct.unpack_from('<HHHH', data, 0)
            if magic != 0xF30A or n > 4 or depth > 2: return
            for i in range(n):
                e = data[12 + i*12:12 + (i+1)*12]
                if depth == 0:
                    eb, elen, ehi, elo = struct.unpack_from('<IHHI', e, 0)
                    phys = elo | (ehi << 32)
                    for k in range(elen):
                        mapping[eb + k] = phys + k
                else:
                    eb, leaf_lo, leaf_hi, _ = struct.unpack_from('<IIHH', e, 0)
                    parse_block(self.block(leaf_lo | (leaf_hi << 32)), depth - 1)
        parse_block(hdr, struct.unpack_from('<H', hdr, 6)[0])
        return mapping

    def read_file(self, inode):
        raw, size, flags = inode
        mp = self.extents(inode, size)
        out = bytearray()
        nblocks = (size + self.bs - 1) // self.bs
        for b in range(nblocks):
            p = mp.get(b)
            out.extend(self.block(p) if p is not None else b'\0'*self.bs)
        return bytes(out[:size])

    def dirents(self, inode):
        data = self.read_file(inode)
        out = []
        pos = 0
        while pos + 8 <= len(data):
            ino, rec_len, name_len, ftype = struct.unpack_from('<IHBB', data, pos)
            if ino == 0 or rec_len < 8: break
            name = data[pos+8:pos+8+name_len].decode(errors='replace')
            out.append((name, ino, ftype))
            pos += rec_len
        return out

    def lookup(self, path):
        cur = self.inode(2)
        for part in [p for p in path.split('/') if p]:
            ent = dict((n, i) for n, i, t in self.dirents(cur)).get(part)
            if ent is None: raise KeyError(path)
            cur = self.inode(ent)
        return cur

def main():
    img, outdir = sys.argv[1:3]
    fs = Ext4(img)
    paths = ['lib/modules/wmt_drv.ko', 'lib/modules/wmt_chrdev_wifi.ko',
             'lib/modules/wlan_drv_gen4m.ko', 'lib/modules/connfem.ko',
             'firmware/WMT_SOC.cfg', 'firmware/WMT.cfg']
    import os
    os.makedirs(outdir, exist_ok=True)
    for p in paths:
        try:
            data = fs.read_file(fs.lookup(p))
            out = os.path.join(outdir, os.path.basename(p))
            open(out, 'wb').write(data)
            print('extracted', p, len(data), '->', out)
        except Exception as e:
            print('FAILED', p, e, file=sys.stderr)

main()
