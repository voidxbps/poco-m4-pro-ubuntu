#!/usr/bin/env python3
"""Build a minimal Android boot.img (header v4) for fleur without mkbootimg.

Usage: mkboot.py KERNEL Image.gz DTB OUT.img [cmdline]
The initramfs is empty; this image is for structural validation only.
"""
import struct, sys, hashlib

def main():
    kernel, dtb, out = sys.argv[1:4]
    cmdline = sys.argv[4] if len(sys.argv) > 4 else (
        "console=ttyS0,115200n8 root=/dev/ram init=/init "
        "androidboot.slot_suffix=_b"
    )
    k = open(kernel, 'rb').read()
    d = open(dtb, 'rb').read()
    # page size 4096, pad kernel/dtb to page boundary
    page = 4096
    def pad(x): return x + b'\0' * (-len(x) % page)
    kp = pad(k); dp = pad(d)
    # header v4: magic, kernel_size, kernel_addr, ramdisk_size, ramdisk_addr,
    # second_size, second_addr, tags_addr, page_size, header_version,
    # cmdline, id, extra[16]  (+ dtb_size, dtb_addr for v4)
    hdr = bytearray()
    hdr += b'ANDROID!'
    hdr += struct.pack('<IIIIIII', len(k), 0x80008000, 0, 0x81000000, 0, 0, 0x82f00000)
    hdr += struct.pack('<II', page, 4)
    hdr += cmdline.encode() + b'\0'
    hdr += b'\0' * (512 - (len(hdr) - 8) % 512)  # id + extra via 512-byte alignment
    # For v4 the header is 2 KB: pad to 2048
    hdr += b'\0' * (2048 - len(hdr))
    # v4 trailing: dtb_size, dtb_addr
    hdr += struct.pack('<II', len(d), 0x83f00000)
    with open(out, 'wb') as f:
        f.write(hdr); f.write(kp); f.write(dp)
    print('wrote', out, 'size', len(hdr) + len(kp) + len(dp),
          'sha256', hashlib.sha256(open(out,'rb').read()).hexdigest()[:16])

if __name__ == '__main__':
    main()
