/*
 * SPDX-License-Identifier:     GPL-2.0+
 *
 * Copyright (c) 2024 Rockchip Electronics Co., Ltd
 */

#ifndef __CONFIGS_RK3506_EVB_H
#define __CONFIGS_RK3506_EVB_H

#include <configs/rk3506_common.h>

#ifndef CONFIG_SPL_BUILD

#undef ROCKCHIP_DEVICE_SETTINGS
#define ROCKCHIP_DEVICE_SETTINGS \
		"stdin=serial,usbkbd\0" \
		"stdout=serial,vidconsole\0" \
		"stderr=serial,vidconsole\0"

#define CONFIG_SYS_MMC_ENV_DEV		0

/*
 * Boot device detection with image validation
 *
 * RK3506 has only one MMC controller (SDMMC0), wired to an SD card slot
 * or eMMC depending on the board variant. The common RKIMG_DET_BOOTDEV
 * accepts any mmc0 device (assumed to be eMMC) without checking for a
 * valid Rockchip image, so a blank/formatted SD card would hijack the
 * boot device detection and break the dynamic rootfs bootargs. Require
 * rkimgtest to pass on mmc0.
 */
#undef RKIMG_DET_BOOTDEV
#define RKIMG_DET_BOOTDEV \
	"rkimg_bootdev=" \
	"if mmc dev 0 && rkimgtest mmc 0; then " \
		"setenv devtype mmc; setenv devnum 0;" \
	"elif mtd_blk dev 0; then " \
		"setenv devtype mtd; setenv devnum 0;" \
	"elif mtd_blk dev 1; then " \
		"setenv devtype mtd; setenv devnum 1;" \
	"elif mtd_blk dev 2; then " \
		"setenv devtype mtd; setenv devnum 2;" \
	"elif rknand dev 0; then " \
		"setenv devtype rknand; setenv devnum 0;" \
	"elif rksfc dev 0; then " \
		"setenv devtype spinand; setenv devnum 0;" \
	"elif rksfc dev 1; then " \
		"setenv devtype spinor; setenv devnum 1;" \
	"else;" \
		"setenv devtype ramdisk; setenv devnum 0;" \
	"fi; \0"

/*
 * Bootargs setup based on boot device type
 * - Base bootargs from device tree (without root=)
 * - U-Boot detects boot device and adds root= dynamically
 * - All rootfs parameters are parsed from partition table
 */
#undef CONFIG_EXTRA_ENV_SETTINGS
#define CONFIG_EXTRA_ENV_SETTINGS \
	ENV_MEM_LAYOUT_SETTINGS \
	"partitions=" PARTS_RKIMG \
	ROCKCHIP_DEVICE_SETTINGS \
	RKIMG_DET_BOOTDEV \
	BOOTENV

#undef CONFIG_BOOTCOMMAND
#define CONFIG_BOOTCOMMAND \
	"run rkimg_bootdev; " \
	RKIMG_BOOTCOMMAND

#endif

#endif /* __CONFIGS_RK3506_EVB_H */
