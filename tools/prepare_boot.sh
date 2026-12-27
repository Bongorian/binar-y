#!/usr/bin/env bash
# Rebuild the boot bundle from pinned upstream sources. Run at repository root.
set -euo pipefail
mkdir -p .cache vendor
checkout() {
    local project="$1" commit="$2" dir=".cache/$1"
    if [[ ! -d "$dir/.git" ]]; then git init -q "$dir"; fi
    if ! git -C "$dir" cat-file -e "$commit^{commit}" 2>/dev/null; then
        git -C "$dir" fetch -q --depth=1 "https://github.com/brain-hackers/$project.git" "$commit"
    fi
    git -C "$dir" checkout -q --detach "$commit"
    git -C "$dir" diff --quiet HEAD
}
fetch() {
    local dst="$1" url="$2"
    if [[ ! -s "$dst" ]]; then
        mkdir -p "$(dirname "$dst")"
        curl --retry 3 --fail --silent --show-error -L "$url" -o "$dst.part"
        mv "$dst.part" "$dst"
    fi
}
checkout u-boot-brain e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6
checkout brainlilo 2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855
fetch .cache/brainlilo-4.1.0.zip https://github.com/brain-hackers/brainlilo/releases/download/4.1.0/brainlilo-4.1.0.zip
for name in exeopener.exe.gz LICENSE; do
    fetch ".cache/buildbrain/image/$name" "https://raw.githubusercontent.com/brain-hackers/buildbrain/2e954a9b4bae780b30e863128d74003260633a7f/image/$name"
done
python3 tests/fetch_dtbs.py
src=.cache/sd-src
linux=https://raw.githubusercontent.com/brain-hackers/linux-brain/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82
for f in arch/arm/boot/dts/{imx28-pwsh{4,5}.dts,imx28{,-brain}.dtsi,{mxs,imx28}-pinfunc.h} \
    include/dt-bindings/{interrupt-controller/irq,gpio/gpio,input/input}.h include/uapi/linux/input-event-codes.h; do
    fetch "$src/upstream/$f" "$linux/$f"
    install -D -m 644 "$src/upstream/$f" "$src/dts/$f"
done
for f in LICENSES/{preferred/{GPL-2.0,MIT},exceptions/Linux-syscall-note}; do
    fetch "$src/upstream/$f" "$linux/$f"
    install -D -m 644 "$src/upstream/$f" "$src/dts/$f"
done
# Expand the kernel symlink and apply the sound label from common-test3.
cp "$src/dts/include/uapi/linux/input-event-codes.h" "$src/dts/include/dt-bindings/input/linux-event-codes.h"
dts="$src/dts/arch/arm/boot/dts"
sed -i -e '2i\// Modified for binar-y on 2026-12-27: add the sound label from common-test3.' \
    -e 's/^\([[:space:]]*\)sound {/\1sound: sound {/' "$dts/imx28-brain.dtsi"
for n in 4 5; do
    cpp -nostdinc -I"$src/dts/include" -undef -D__DTS__ -x assembler-with-cpp "$dts/imx28-pwsh$n.dts" |
        dtc -q -I dts -O dtb -o "$src/$n.dtb"
    cmp "$src/$n.dtb" ".cache/brainux-audio/testing/common-test3/boot/imx28-pwsh$n.dtb"
done
bash tools/quiet_boot.sh
python3 tools/boot_bundle.py
sha256sum vendor/boot.zip >vendor/boot.sha256
