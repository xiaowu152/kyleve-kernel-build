#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
在 DSI 电源序列关键节点打 pr_err，并在 SCREEN_ON 之后补一次背光（0x51），用于定位黑屏断点。
只加打印 + 点亮背光，不改控制逻辑。
"""
import sys, io

def load(p):
    return io.open(p, encoding="utf-8", errors="replace").read()

def save(p, s):
    io.open(p, "w", encoding="utf-8").write(s)

def ins(src, anchor, text, start=0):
    i = src.find(anchor, start)
    if i < 0:
        raise SystemExit("anchor not found: %r" % anchor[:70])
    j = i + len(anchor)
    return src[:j] + text + src[j:], j

def main():
    p = "kernel/drivers/video/broadcom/dsi/dsi.c"
    s = load(p)

    s, i_pwr = ins(s,
        "case CTRL_PWR_ON:\n\t\tswitch (pPanel->pwrState) {\n",
        "\t\t\tpr_err(\"[DBG] PWR_ON req, pwrState=%d\\n\", pPanel->pwrState);\n")

    s, i_seq = ins(s, "DSI_ExecCmndList(pPanel, info->init_seq);",
        "\n\t\t\tpr_err(\"[DBG] init_seq done\\n\");", i_pwr)

    s, i_pwr2 = ins(s, "DSI_INFO(\"INIT-SEQ\\n\");",
        "\n\t\t\tpr_err(\"[DBG] PWR_ON done, pwrState=%d\\n\", pPanel->pwrState);", i_seq)

    s, i_on = ins(s,
        "case CTRL_SCREEN_ON:\n\t\tswitch (pPanel->pwrState) {\n",
        "\t\t\tpr_err(\"[DBG] SCREEN_ON req, pwrState=%d\\n\", pPanel->pwrState);\n", i_pwr2)

    s, i_on2 = ins(s, "pPanel->pwrState = STATE_SCREEN_ON;",
        "\n\t\t\tbacklight_control(0xFF);\n"
        "\t\t\tpr_err(\"[DBG] SCREEN_ON ok, backlight 255 sent\\n\");", i_on)

    save(p, s)
    print("OK dsi.c")

    p = "kernel/drivers/video/broadcom/kona_fb.c"
    s = load(p)

    s, i_upd = ins(s,
        "ret = fb->display_ops->update(fb->display_hdl, fb->buff1, NULL, NULL);",
        "\n\tpr_err(\"[DBG] kona_fb first update ret=%d\\n\", ret);")
    s, _ = ins(s, "/* Display on after painted blank */",
        "\n\tpr_err(\"[DBG] kona_fb probe about to SCREEN_ON\\n\");", i_upd)
    save(p, s)
    print("OK kona_fb.c")
    return 0

if __name__ == "__main__":
    sys.exit(main())
