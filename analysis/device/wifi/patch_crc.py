#!/usr/bin/env python3
"""Patch module __versions CRCs to match the running kernel's vmlinux."""
import struct, sys

def sections(d):
    assert d[:4] == b'\x7fELF'
    is64 = d[4] == 2
    if not is64:
        raise RuntimeError('only 64-bit ELF supported')
    e_shoff = struct.unpack_from('<Q', d, 0x28)[0]
    e_shentsize = struct.unpack_from('<H', d, 0x3a)[0]
    e_shnum = struct.unpack_from('<H', d, 0x3c)[0]
    e_shstrndx = struct.unpack_from('<H', d, 0x3e)[0]
    sh = []
    for i in range(e_shnum):
        o = e_shoff + i * e_shentsize
        name, typ, flags, addr, off, size, link, info, align, entsize = struct.unpack_from('<IIQQQQIIQQ', d, o)
        sh.append(dict(name=name, typ=typ, off=off, size=size, entsize=entsize))
    strtab = sh[e_shstrndx]
    sd = d[strtab['off']:strtab['off']+strtab['size']]
    for s in sh:
        end = sd.find(b'\0', s['name'])
        s['sname'] = sd[s['name']:end].decode(errors='replace')
    return sh

def versions(d):
    sh = sections(d)
    out = {}
    for s in sh:
        if s['sname'] != '__versions':
            continue
        blob = d[s['off']:s['off']+s['size']]
        ent = s['entsize'] or 64
        for i in range(0, len(blob) - ent + 1, ent):
            e = blob[i:i+ent]
            crc = struct.unpack_from('<Q', e, 0)[0]
            name = e[8:].split(b'\0')[0].decode(errors='replace')
            if name:
                out[name] = (crc, i)
        return out, s
    return out, None

def main():
    vmlinux_path, moddir = sys.argv[1], sys.argv[2]
    import gzip
    raw = open(vmlinux_path, 'rb').read()
    if raw[:2] == b'\x1f\x8b':
        raw = gzip.decompress(raw)
    kv, _ = versions(raw)
    print('kernel __versions entries:', len(kv))
    for key in ['module_layout', 'wmt_drv', 'wlan_drv_gen4m']:
        print(' ', key, hex(kv[key][0]) if key in kv else 'MISSING')
    import os
    for fn in sorted(os.listdir(moddir)):
        if not fn.startswith('fixed-') or not fn.endswith('.ko'):
            continue
        p = os.path.join(moddir, fn)
        d = bytearray(open(p, 'rb').read())
        mv, sec = versions(bytes(d))
        patched = 0
        missing = []
        for name, (crc, off) in mv.items():
            if name in kv:
                struct.pack_into('<Q', d, sec['off'] + off, kv[name][0])
                patched += 1
            else:
                missing.append(name)
        outp = os.path.join(moddir, 'crc-' + fn)
        open(outp, 'wb').write(d)
        print(fn, 'patched', patched, 'of', len(mv), 'missing:', missing[:12])

if __name__ == '__main__':
    main()
