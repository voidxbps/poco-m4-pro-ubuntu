#!/usr/bin/env python3
"""Read an Android sparse image logically and extract a named logical partition."""
import struct, sys, os

class SparseReader:
    def __init__(self, path):
        self.f = open(path, 'rb')
        h = self.f.read(28)
        magic, maj, minr, fhsz, chsz, blk, total_blks, total_chunks, chk = struct.unpack('<IHHHHIIII', h)
        assert magic == 0xED26FF3A, hex(magic)
        self.blk = blk
        self.size = total_blks * blk
        self.ranges = []  # (logical_start, logical_len, file_start or None, fill_bytes)
        pos = fhsz
        logical = 0
        for i in range(total_chunks):
            self.f.seek(pos)
            ch = self.f.read(chsz)
            ctype, res, chunk_sz, total_sz = struct.unpack('<HHII', ch[:12])
            ln = chunk_sz * blk
            data_off = pos + chsz
            if ctype == 0xCAC1:
                self.ranges.append((logical, ln, data_off, None))
            elif ctype == 0xCAC2:
                self.ranges.append((logical, ln, None, ch[12:16]))
            elif ctype == 0xCAC3:
                self.ranges.append((logical, ln, None, b'\0'*4))
            elif ctype == 0xCAC4:
                self.ranges.append((logical, ln, None, ch[12:16]))
            else:
                raise RuntimeError('unknown chunk type %x' % ctype)
            logical += ln
            pos += total_sz
        print('sparse chunks', total_chunks, 'logical size', self.size, file=sys.stderr)

    def read(self, offset, size):
        out = bytearray()
        # linear scan is fine for our few reads
        for (start, ln, foff, fill) in self.ranges:
            if start + ln <= offset or start >= offset + size:
                continue
            a = max(offset, start)
            b = min(offset + size, start + ln)
            n = b - a
            if foff is not None:
                self.f.seek(foff + (a - start))
                out.extend(self.f.read(n))
            else:
                out.extend((fill * (n // 4 + 1))[:n])
        # pad missing gaps with zeros
        if len(out) < size:
            out.extend(b'\0' * (size - len(out)))
        return bytes(out)

def lp_partitions(sr):
    geom = sr.read(4096, 4096)
    # magic 'gdal' at 0 of geometry block
    meta_off = 12288
    hdr = sr.read(meta_off, 256)
    magic = hdr[0:4]
    print('lp magic', magic, file=sys.stderr)
    # parse from metadata header per liblp
    # struct LpMetadataHeader: uint16_t major_version, minor_version, uint16_t header_size, uint32_t header_checksum,
    # uint32_t tables_size, uint32_t tables_checksum, ... PartitionTable: uint32_t num_partitions, uint32_t first_extent_offset, uint32_t num_extents
    print('lp header hex', hdr[:32].hex(), file=sys.stderr)
    major, minor, hsz, hchk, tables_size, tables_chk = struct.unpack_from('<HHII II'.replace(' ',''), hdr, 4)
    print('lp version', major, minor, 'tables', tables_size, file=sys.stderr)
    tbl = sr.read(meta_off + hsz, tables_size)
    npart, first_ext, nextxt = struct.unpack_from('<III', tbl, 0)
    print('partitions', npart, 'extents', first_ext, nextxt, file=sys.stderr)
    parts = {}
    PART_SIZE = 52
    EXT_SIZE = 12
    for i in range(npart):
        p = tbl[4 + i*PART_SIZE: 4 + (i+1)*PART_SIZE]
        name = p[:36].split(b'\0')[0].decode()
        first_extent, num_extents, flags, slot = struct.unpack_from('<IIII', p, 36)
        parts[name] = (first_extent, num_extents)
    return sr, tbl, parts, EXT_SIZE

def main():
    src, outpart = sys.argv[1:3]
    sr = SparseReader(src)
    sr, tbl, parts, EXT_SIZE = lp_partitions(sr)
    print('partitions:', ', '.join(parts.keys()), file=sys.stderr)
    name = outpart
    fe, ne = parts[name]
    pos = 4 + parts['system'][1]*0  # placeholder
    # extent table starts after partition table
    ext_base = 4 + len(parts)*52
    out = open(name + '.img', 'wb')
    for i in range(fe, fe+ne):
        e = tbl[ext_base + i*EXT_SIZE: ext_base + (i+1)*EXT_SIZE]
        etype, offset, length = struct.unpack('<III', e)
        if etype == 1:  # linear
            data = sr.read(offset*512, length*512)
            out.write(data)
            print('extent', offset, length, file=sys.stderr)
    out.close()
    print('wrote', name+'.img', os.path.getsize(name+'.img'), file=sys.stderr)

main()
