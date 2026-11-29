#!/usr/bin/env python3
"""Add vcn33_bt/wifi supply properties to the consys node in fleur boot.img DTB.

Safely rebuilds the FDT (correct header fields) and rewrites the image keeping
its total size identical by consuming equal bytes from the zero padding after
the DTB.
"""
import struct, sys

img = sys.argv[1]
dst = sys.argv[2]
d = bytearray(open(img, 'rb').read())
OFF = 0x2d53040
(h_magic, h_total, h_ostr, h_sstr, h_rsv, h_ver, h_last, h_cpu,
 h_szstr, h_szstruct) = struct.unpack_from('>IIIIIIIIII', d, OFF)
assert h_magic == 0xD00DFEED
old_total = h_total
struct_blk = bytearray(d[OFF+h_ostr:OFF+h_ostr+h_szstruct])
strings_blk = bytearray(d[OFF+h_sstr:OFF+h_sstr+h_szstr])

def sget(noff):
    end = strings_blk.find(b'\0', noff)
    assert end >= 0
    return bytes(strings_blk[noff:end])

# --- parse, tracking node paths and insertion points ---
stack = []
i = 0
consys_end = None
reg_phandles = {}
while i < len(struct_blk):
    tag = struct.unpack_from('>I', struct_blk, i)[0]
    i += 4
    if tag == 1:  # BEGIN_NODE: tag then NUL-terminated name (no length field)
        nend = struct_blk.find(b'\0', i)
        name = bytes(struct_blk[i:nend]).decode(errors='replace')
        i = nend + 1
        i = (i + 3) & ~3
        stack.append(name)
    elif tag == 2:  # END_NODE
        path = '/'.join(stack)
        if path == '/consys@18002000':
            consys_end = i - 4  # position of this END_NODE token
        if stack: stack.pop()
    elif tag == 3:  # PROP
        ln = struct.unpack_from('>I', struct_blk, i)[0]
        noff = struct.unpack_from('>I', struct_blk, i+4)[0]
        i += 8
        val = bytes(struct_blk[i:i+ln])
        i += (ln + 3) & ~3
        nm = sget(noff)
        if nm == b'regulator-name':
            rn = val.rstrip(b'\0').decode(errors='replace')
            # phandle is a sibling property; collect by node path later
            reg_phandles.setdefault(('_node', '/'.join(stack)), {})['name'] = rn
        if nm == b'phandle':
            pv = struct.unpack_from('>I', val, 0)[0]
            reg_phandles.setdefault(('_node', '/'.join(stack)), {})['phandle'] = pv
    elif tag == 9:  # END
        break
    elif tag == 4:  # NOP
        pass
    else:
        raise RuntimeError('bad tag %d at %d' % (tag, i))

assert consys_end is not None, 'consys node not found'
ph = {}
for (_tagname, path), info in reg_phandles.items():
    if 'name' in info and 'phandle' in info:
        ph[info['name']] = info['phandle']
print('regulator phandles:', {k: hex(v) for k, v in ph.items()})
need = ('vcn33_bt', 'vcn33_wifi', 'vcn28', 'vcn18')
for n in need:
    assert n in ph, 'missing regulator %s' % n

# --- build new property tokens, appending names to strings block ---
def add_prop(name, value):
    global strings_blk
    noff = len(strings_blk)
    strings_blk += name + b'\0'
    pad = (4 - (len(value) % 4)) % 4
    tok = struct.pack('>III', 3, len(value), noff) + value + b'\0'*pad
    return tok

newprops = b''
for n in need:
    newprops += add_prop((n + '-supply').encode(), struct.pack('>I', ph[n]))

new_struct = struct_blk[:consys_end] + newprops + struct_blk[consys_end:]
shift = len(newprops) + (len(strings_blk) - h_szstr)

# --- assemble new FDT ---
new_fdt = bytearray()
new_fdt += struct.pack('>IIIIIIIIII', 0xD00DFEED,
                       h_total + shift, h_ostr,
                       h_ostr + len(new_struct),   # strings start after struct (4-byte aligned)
                       h_rsv, h_ver, h_last, h_cpu,
                       len(strings_blk), len(new_struct))
assert len(new_fdt) % 4 == 0
# reserve map sits between header and struct block in original
rsv = d[OFF+40:OFF+h_ostr]
new_fdt += rsv
new_fdt += new_struct
new_fdt += strings_blk
assert len(new_fdt) == h_total + shift, (len(new_fdt), h_total+shift)

out = bytearray(d[:OFF]) + new_fdt + bytearray(d[OFF+h_total+shift:])
assert len(out) == len(d), (len(out), len(d))
open(dst, 'wb').write(out)
print('wrote', dst, 'fdt +%d bytes, image size unchanged %d' % (shift, len(out)))
