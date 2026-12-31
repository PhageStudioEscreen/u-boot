# EScreen 1.91 eMMC boot guard

Enabled in the 1.91 fragment by `CONFIG_ESCREEN_BOOT_GUARD`. The selector runs before loading the kernel device tree from the Rockchip resource. Both resource lookup and normal FIT loading use the same decision. Normal startup checks the ext4 superblock magic and the external FIT's FDT, kernel and resource; the recovery target must also have a ramdisk. Each payload must have an in-bounds, block-aligned, non-overlapping extent and an explicit SHA-256 hash. The existing FIT hash verifier now also reports failure rather than logging a mismatch and continuing. The automatic command does not try Android after a FIT failure. An unusable set goes to USB rescue.

These are **corruption checks**, not a signature chain. The main ext4 filesystem stays writable. Its superblock check cannot certify contents, file consistency or that userspace starts. A hash stored alongside the image is not a publisher identity. Verify signed releases separately.

| Layout | Decision |
| --- | --- |
| Existing 4 partitions, boot at 8 MiB (12 MiB), rootfs at 20 MiB (1536 MiB), userdata at 1556 MiB | No misc required. A bad normal image or an explicit recovery request without a recovery partition goes to USB rescue. |
| Proposed 6 partitions, boot at 8 MiB (32 MiB), rootfs at 40 MiB (1376 or 1536 MiB), then recovery (128 MiB), misc (12 MiB), userdata | Accept main only with a readable idle BCB, both matching completion seals and valid main checks. Otherwise use the independently checked recovery image. If that cannot be verified, stop normal boot and request USB rescue. |

## Completion record agreement for the candidate layout

The Rockchip non-Android boot-control message starts at 16 KiB within misc. Its 32-byte command field must be zero for normal boot. Two separate 512-byte completion sectors at 1 MiB and 2 MiB within misc must each equal: ASCII `PGSOK001` (8 bytes), SHA-256 of the exact external boot FIT header (the first fdt_totalsize bytes of the stored FIT), then 472 zero bytes. Both records are required. Neither one alone nor an erased partition permits normal boot.

A future installer must prepare and verify rescue media and backup first; persist a recovery request and invalidate the completion records **before** modifying the main partitions. Verify the invalidation by readback. Only after the signed bundle, both installed partitions, and the required data migration inputs have been checked may it publish and read back both seals, clearing the recovery request last. Keep trial boot, health confirmation and boot-attempt limits distinct from the write-completion record. No installer or on-device migration is provided by this change. Do not write misc on the four-partition layout.

The MUTE-key Loader path remains available. RockUSB after an early boot failure may not report a serial number: re-identify the board by its original physical USB path and verified partition data; never guess among devices.
