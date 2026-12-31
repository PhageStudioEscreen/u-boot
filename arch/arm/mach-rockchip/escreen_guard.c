// SPDX-License-Identifier: GPL-2.0+
/* EScreen 1.91 storage checks. Integrity, not publisher authentication.
 * Run before the Rockchip resource loader selects a DTB. No eMMC writes. */
#include <common.h>
#include <boot_rkimg.h>
#include <image.h>
#include <malloc.h>
#include <u-boot/sha256.h>
#include <asm/arch/fit.h>

#define SECTORS_MB 2048U
#define READ_BYTES (64 * 1024U)
#define HEADER_BYTES 4096U

static int escreen_component(struct blk_desc *dev, const disk_partition_t *part,
			     void *buf, const void *fit, int conf, const char *prop,
			     const char *name, u32 *next)
{
	char path[64];
	const char *ref, *algo;
	const u8 *expected;
	const fdt32_t *field;
	int node, hash, len;
	u32 size, pos, blocks, remaining;
	u8 actual[SHA256_SUM_LEN];
	sha256_context ctx = {0};

	ref = fdt_getprop(fit, conf, prop, &len);
	if (!ref || len != strlen(name) + 1 || memcmp(ref, name, len))
		return -EINVAL;
	snprintf(path, sizeof(path), "/images/%s", name);
	node = fdt_path_offset(fit, path);
	if (node < 0 || fdt_getprop(fit, node, "data", NULL))
		return -EINVAL;
	field = fdt_getprop(fit, node, "data-position", &len);
	if (!field || len != 4)
		return -EINVAL;
	pos = fdt32_to_cpu(*field);
	field = fdt_getprop(fit, node, "data-size", &len);
	if (!field || len != 4)
		return -EINVAL;
	size = fdt32_to_cpu(*field);
	if (!size || (pos % RK_BLK_SIZE) || pos < *next ||
	    pos >= part->size * RK_BLK_SIZE ||
	    size > part->size * RK_BLK_SIZE - pos)
		return -EINVAL;
	*next = pos + size;

	hash = fdt_subnode_offset(fit, node, "hash");
	if (hash < 0 || fdt_getprop(fit, hash, "uboot-ignore", NULL))
		return -EINVAL;
	algo = fdt_getprop(fit, hash, "algo", &len);
	if (!algo || len != sizeof("sha256") || memcmp(algo, "sha256", len))
		return -EINVAL;
	expected = fdt_getprop(fit, hash, "value", &len);
	if (!expected || len != SHA256_SUM_LEN)
		return -EINVAL;
	/* Fixed-size streaming keeps the extra heap bounded on the 1.91. */
	sha256_starts(&ctx);
	for (remaining = size; remaining;) {
		u32 bytes = remaining > READ_BYTES ? READ_BYTES : remaining;

		blocks = DIV_ROUND_UP(bytes, RK_BLK_SIZE);
		if (blk_dread(dev, part->start + pos / RK_BLK_SIZE,
			      blocks, buf) != blocks)
			return -EIO;
		sha256_update(&ctx, buf, bytes);
		remaining -= bytes;
		pos += bytes;
	}
	sha256_finish(&ctx, actual);
	return memcmp(actual, expected, sizeof(actual)) ? -EBADMSG : 0;
}

/* New layout only. misc+16KiB is the existing Rockchip boot request.
 * A clean boot additionally requires two matching, fully written seals
 * at 1 and 2 MiB. Clearing either seal before touching rootfs keeps a
 * cold boot in Recovery even if the request sector is erased. */
static bool escreen_clean(struct blk_desc *dev, const disk_partition_t *misc,
			  const void *fit, u8 *buf)
{
	u8 seal[RK_BLK_SIZE] = {0};
	sha256_context ctx = {0};
	int i;

	if (blk_dread(dev, misc->start + BCB_MESSAGE_BLK_OFFSET, 1, buf) != 1 ||
	    memcmp(buf, seal, sizeof(((struct bootloader_message *)0)->command)))
		return false;
	memcpy(seal, "PGSOK001", 8);
	sha256_starts(&ctx);
	sha256_update(&ctx, fit, fdt_totalsize(fit));
	sha256_finish(&ctx, seal + 8);
	for (i = 1; i <= 2; ++i) {
		if (blk_dread(dev, misc->start + i * SECTORS_MB, 1, buf) != 1 ||
		    memcmp(buf, seal, sizeof(seal)))
			return false;
	}
	return true;
}

static bool escreen_verify(struct blk_desc *dev, const disk_partition_t *part,
			   const disk_partition_t *misc, bool recovery)
{
	void *fit = memalign(ARCH_DMA_MINALIGN, HEADER_BYTES);
	void *buf = memalign(ARCH_DMA_MINALIGN, READ_BYTES);
	const char *ref;
	int conf, len;
	u32 next;
	bool ok = false;

	if (!fit || !buf || blk_dread(dev, part->start, 8, fit) != 8 ||
	    fdt_check_header(fit) || fdt_totalsize(fit) >= HEADER_BYTES)
		goto out;
	next = fdt_totalsize(fit);
	if (next < sizeof(struct fdt_header) || next % RK_BLK_SIZE)
		goto out;
	conf = fdt_path_offset(fit, "/configurations");
	if (conf < 0)
		goto out;
	ref = fdt_getprop(fit, conf, "default", &len);
	if (!ref || len != sizeof("conf") || memcmp(ref, "conf", len))
		goto out;
	conf = fdt_path_offset(fit, "/configurations/conf");
	if (conf < 0 || (!!fdt_getprop(fit, conf, "ramdisk", NULL) != recovery))
		goto out;
	if (misc && !escreen_clean(dev, misc, fit, buf))
		goto out;
	if (escreen_component(dev, part, buf, fit, conf, "fdt", "fdt", &next) ||
	    escreen_component(dev, part, buf, fit, conf, "kernel", "kernel", &next) ||
	    (recovery && escreen_component(dev, part, buf, fit, conf, "ramdisk", "ramdisk", &next)) ||
	    escreen_component(dev, part, buf, fit, conf, "multi", "resource", &next))
		goto out;
	ok = true;
out:
	free(buf);
	free(fit);
	return ok;
}

static bool escreen_root(struct blk_desc *dev, const disk_partition_t *root)
{
	u8 *sb = memalign(ARCH_DMA_MINALIGN, RK_BLK_SIZE);
	bool ok;

	if (!sb)
		return false;
	/* Writable ext4 changes every run: check the superblock, not a stale
	 * whole-partition digest. This cannot detect every damaged file. */
	ok = blk_dread(dev, root->start + 2, 1, sb) == 1 &&
	     sb[56] == 0x53 && sb[57] == 0xef;
	free(sb);
	return ok;
}

static bool region(struct blk_desc *dev, disk_partition_t *part,
		   const char *label, unsigned int start, unsigned int mib)
{
	return part_get_info_by_name(dev, label, part) >= 0 &&
	       part->start == start * SECTORS_MB && part->size == mib * SECTORS_MB;
}

const char *escreen_boot_target(struct blk_desc *dev, bool recovery)
{
	static const char *choice;
	disk_partition_t boot, root, rescue, misc, data;
	bool legacy, modern;
	unsigned int root_mb;

	/* Both early resource discovery and boot_fit must use the same image. */
	if (choice)
		return choice;
	if (dev->blksz != RK_BLK_SIZE)
		return NULL;
	legacy = region(dev, &boot, PART_BOOT, 8, 12) &&
		 region(dev, &root, PART_ROOTFS, 20, 1536) &&
		 part_get_info_by_name(dev, PART_USERDATA, &data) >= 0 &&
		 data.start == 1556 * SECTORS_MB;
	if (legacy) {
		if (!recovery && escreen_root(dev, &root) &&
		    escreen_verify(dev, &boot, NULL, false))
			choice = PART_BOOT;
	} else {
		if (!region(dev, &boot, PART_BOOT, 8, 32))
			return NULL;
		root_mb = region(dev, &root, PART_ROOTFS, 40, 1536) ? 1536 : 1376;
		if (!region(dev, &rescue, PART_RECOVERY, 40 + root_mb, 128))
			return NULL;
		modern = region(dev, &root, PART_ROOTFS, 40, root_mb) &&
			 region(dev, &misc, PART_MISC, 168 + root_mb, 12) &&
			 part_get_info_by_name(dev, PART_USERDATA, &data) >= 0 &&
			 data.start == (180 + root_mb) * SECTORS_MB;
		if (!recovery && modern && escreen_root(dev, &root) &&
		    escreen_verify(dev, &boot, &misc, false))
			choice = PART_BOOT;
		else if (escreen_verify(dev, &rescue, NULL, true))
			choice = PART_RECOVERY;
	}
	printf("EScreen: checked boot target: %s\n", choice ? choice : "USB rescue");
	return choice;
}
