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
