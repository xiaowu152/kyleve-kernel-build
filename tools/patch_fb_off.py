#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
把 kona_fb_init() 里的 g_display_enabled = 1 改成 0，让内核真正自己初始化 DSI/AXIPV。
"""
import sys, re, io

FB = "kernel/drivers/video/broadcom/kona_fb.c"


def main():
    try:
        src = io.open(FB, encoding="utf-8", errors="replace").read()
    except IOError:
        print("FATAL: cannot open %s" % FB)
        return 1

    marker = "static int __init kona_fb_init(void)"
    idx = src.find(marker)
    if idx < 0:
        print("FATAL: kona_fb_init not found")
        return 1

    pat = re.compile(r"g_display_enabled\s*=\s*1\s*;")
    m = pat.search(src, idx)
    if not m:
        print("FATAL: no 'g_display_enabled = 1;' inside kona_fb_init")
        return 1

    repl = ('g_display_enabled = 0;\n'
            '\tprintk("[DBG] kona_fb_init force g_display_enabled=%d\\n", g_display_enabled);')
    src2 = src[:m.start()] + repl + src[m.end():]

    io.open(FB, "w", encoding="utf-8").write(src2)
    print("OK: patched %s (offset %d)" % (FB, m.start()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
