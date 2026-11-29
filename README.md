# kyleve 内核重编（GT-S7562C / GT-S7392 / hawaii_ss_kyleve / BCM21664）

这台机器的内核源码已确认就是当年给 kyleve 编 CM11 的那份：

- 源码：`https://github.com/opensource591/kernel_samsung_kyleve`（3.4.5，README 写明 "cm11 kernel for kylevess and kyleve"，credits: fbli_41 / wulsic）
- 屏驱动：`drivers/video/broadcom/lcd/hx8369_dsi.c`、`hx8369.h`
- 板级：`arch/arm/mach-hawaii/board-hawaii_ss_kyleve.c` 第 407 行注册 "HX8369"，480x800 / 60fps / 2 lanes
- 配置：`arch/arm/configs/cyanogenmod_kylevess_defconfig`（`CONFIG_LCD_HX8369_SUPPORT=y`，编译时切到 KYLEVE 板）

本机只有 2 核且被限速，编不动整棵树，所以编译放在 GitHub Actions 上跑。

## 流水线做什么

1. clone 上面的内核源码
2. clone AOSP `arm-eabi-4.8`（同代工具链）
3. 宿主 GCC 兼容补丁（`HOSTCFLAGS += -fcommon`，修 dtc 的 `yylloc` 重定义）
4. 把 config 从 kylevess 切到 kyleve（`MACH_HAWAII_SS_KYLEVE` + `_REV00`，关掉 KYLEVESS，关掉 DEBUG_INFO）
5. `make zImage`
6. 用 `bootimg_tool.py` 把新 zImage 分别合进原厂 ramdisk / CM12.1 ramdisk，产出两个 boot.img
7. 发布 Release，产物直接给下载链接

## 产物

| 文件 | 内核 | ramdisk | 用途 |
|---|---|---|---|
| `boot_kyleve_stock.img` | 新编（kyleve 配置，HX8369） | 原厂 4.1.2 | **先刷这个**：系统仍是官方 4.1.2，只换内核，用来验证能不能点亮、稳不稳 |
| `boot_kyleve_cm.img` | 新编（同上） | CM12.1 | 内核确认没问题后，再配 CM12.1 系统测白线 |
| `zImage` | 新编 | — | 备用，想自己合别的 ramdisk 用 |

顺序别反。任何一步黑屏/白线，Odin 刷回官方 4.1.2 即可救回。

## 输入来源

两个原始 boot.img 不放在仓库里，流水线从 CDN 取，并做 md5 校验：

- `stock_boot.img`：原厂 4.1.2，md5 `e57279658a90b9d1d8dd44f24d2a3624`
- `cm_boot.img`：CM12.1 kyleve，md5 `21d71cbf43984fff8245bae5e1591b25`

## bootimg_tool.py

纯 Python 的 boot.img（header v0）拆/合工具，已在原厂镜像上做过往返验证：拆出 kernel 4,798,352 B / ramdisk 336,489 B，重新合回去除 id 区 40 字节外逐字节一致。
