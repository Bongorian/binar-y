#!/bin/bash
# Prepare isolated U-Boot sources and configs for tools/boot_bundle.py.
set -euo pipefail
src="$PWD/.cache/u-boot-brain"
work="$PWD/.cache/quiet17"
mkdir -p "$work"
git -C "$src" archive --prefix=u-boot-brain/ e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6 | tar -x -C "$work"
tree="$work/u-boot-brain"
sed -i -e '2i\/* Modified for binar-y on 2026-12-27: disable video logos and use a serial console. */' \
    -e '/^#define CONFIG_VIDEO_LOGO$/d' -e '/^#define CONFIG_VIDEO_BMP_LOGO$/d' -e 's/=serial,vga/=serial/g' "$tree/include/configs/brain_mx28_common.h"
tar -czf "$work/u-boot-brain.tar.gz" -C "$work" u-boot-brain
export CROSS_COMPILE="${CROSS_COMPILE:-arm-none-eabi-}"
for n in 4 5; do
  obj="$work/config$n"
  make -C "$tree" O="$obj" pwsh${n}_defconfig
  make -C "$tree" O="$obj" -j5 u-boot.bin
  grep -aq 'stdout=serial' "$obj/u-boot.bin"
  ! grep -aq 'serial,vga' "$obj/u-boot.bin" || exit 1
done
