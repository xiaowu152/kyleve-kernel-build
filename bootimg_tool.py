#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Android boot.img (header v0) unpack / repack tool.

用法:
  python3 bootimg_tool.py unpack  boot.img  outdir
  python3 bootimg_tool.py pack    outdir    new_boot.img  [kernel_file]
"""
import os
import struct
import sys
import hashlib
import json

MAGIC = b"ANDROID!"
HDR_SIZE_V0 = 1632


def rd_u32(buf, off):
    return struct.unpack("<I", buf[off:off + 4])[0]


def sha1(data):
    return hashlib.sha1(data).digest()


def unpack(img_path, outdir):
    os.makedirs(outdir, exist_ok=True)
    blob = open(img_path, "rb").read()
    if blob[:8] != MAGIC:
        raise SystemExit("not an android boot image: %s" % img_path)
    hdr = blob[:HDR_SIZE_V0]
    fields = dict(
        kernel_size=rd_u32(hdr, 8),
        kernel_addr=rd_u32(hdr, 12),
        ramdisk_size=rd_u32(hdr, 16),
        ramdisk_addr=rd_u32(hdr, 20),
        second_size=rd_u32(hdr, 24),
        second_addr=rd_u32(hdr, 28),
        tags_addr=rd_u32(hdr, 32),
        page_size=rd_u32(hdr, 36),
        dt_size=rd_u32(hdr, 40),
        name=hdr[48:64].decode("utf-8", "ignore").rstrip("\x00"),
        cmdline=hdr[64:576].decode("utf-8", "ignore").rstrip("\x00"),
    )
    ps = fields["page_size"]
    if ps not in (2048, 4096, 8192, 16384):
        raise SystemExit("suspicious page size %d" % ps)

    def pages(n):
        return (n + ps - 1) // ps * ps

    off = ps
    k = blob[off:off + fields["kernel_size"]]
    off += pages(fields["kernel_size"])
    r = blob[off:off + fields["ramdisk_size"]]
    off += pages(fields["ramdisk_size"])
    s = blob[off:off + fields["second_size"]]
    off += pages(fields["second_size"])
    dtlen = fields["dt_size"] if fields["dt_size"] > 2048 else 0
    dt = b""
    if dtlen:
        dt = blob[off:off + dtlen]

    open(os.path.join(outdir, "kernel"), "wb").write(k)
    open(os.path.join(outdir, "ramdisk.gz"), "wb").write(r)
    if fields["second_size"]:
        open(os.path.join(outdir, "second"), "wb").write(s)
    if dt:
        open(os.path.join(outdir, "dt"), "wb").write(dt)
    fields["dt_size"] = len(dt)
    consumed = off + (pages(dtlen) if dtlen else 0)
    if len(blob) > consumed:
        open(os.path.join(outdir, "tail.bin"), "wb").write(blob[consumed:])
        fields["tail_size"] = len(blob) - consumed
    json.dump(fields, open(os.path.join(outdir, "header.json"), "w"), indent=2)
    print("unpacked: kernel=%d ramdisk=%d second=%d dt=%d page=%d"
          % (len(k), len(r), len(s), len(dt), ps))
    print("kernel md5=%s" % hashlib.md5(k).hexdigest())
    print("ramdisk md5=%s" % hashlib.md5(r).hexdigest())
    return fields


def pack(outdir, out_path, kernel_override=None):
    cfg = json.load(open(os.path.join(outdir, "header.json")))
    ps = cfg["page_size"]
    kern = open(kernel_override or os.path.join(outdir, "kernel"), "rb").read()
    ram = open(os.path.join(outdir, "ramdisk.gz"), "rb").read()
    sec = b""
    if os.path.exists(os.path.join(outdir, "second")):
        sec = open(os.path.join(outdir, "second"), "rb").read()
    dt = b""
    if os.path.exists(os.path.join(outdir, "dt")):
        dt = open(os.path.join(outdir, "dt"), "rb").read()

    def pages(n):
        return (n + ps - 1) // ps * ps

    hdr = bytearray(HDR_SIZE_V0)
    hdr[0:8] = MAGIC
    struct.pack_into("<I", hdr, 8, len(kern))
    struct.pack_into("<I", hdr, 12, cfg["kernel_addr"])
    struct.pack_into("<I", hdr, 16, len(ram))
    struct.pack_into("<I", hdr, 20, cfg["ramdisk_addr"])
    struct.pack_into("<I", hdr, 24, len(sec))
    struct.pack_into("<I", hdr, 28, cfg["second_addr"])
    struct.pack_into("<I", hdr, 32, cfg["tags_addr"])
    struct.pack_into("<I", hdr, 36, ps)
    struct.pack_into("<I", hdr, 40, cfg["dt_size"] or 0)
    hdr[48:64] = cfg["name"].encode()[:15].ljust(16, b"\x00")
    hdr[64:576] = cfg["cmdline"].encode()[:511].ljust(512, b"\x00")
    z = b"\x00" * 32
    ids = [(sha1(kern) + b"\x00" * 12), (sha1(ram) + b"\x00" * 12),
           (sha1(sec) + b"\x00" * 12) if sec else z,
           (sha1(dt) + b"\x00" * 12) if dt else z, z, z, z, z]
    for i, h in enumerate(ids):
        hdr[576 + i * 32: 576 + (i + 1) * 32] = h

    out = bytes(hdr) + b"\x00" * (ps - HDR_SIZE_V0)
    out += kern + b"\x00" * (pages(len(kern)) - len(kern))
    out += ram + b"\x00" * (pages(len(ram)) - len(ram))
    if len(sec):
        out += sec + b"\x00" * (pages(len(sec)) - len(sec))
    if len(dt):
        out += dt + b"\x00" * (pages(len(dt)) - len(dt))
    tb = os.path.join(outdir, "tail.bin")
    if os.path.exists(tb):
        out += open(tb, "rb").read()
    open(out_path, "wb").write(out)
    print("packed: %s size=%d md5=%s" % (out_path, len(out), hashlib.md5(out).hexdigest()))


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    cmd = sys.argv[1]
    if cmd == "unpack":
        unpack(sys.argv[2], sys.argv[3])
    elif cmd == "pack":
        pack(sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else None)
    else:
        print(__doc__)
        sys.exit(1)
