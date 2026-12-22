#!/bin/bash
# Build the OpenWrt 25.12 image for TP-Link Archer C1200 v2 with both radios
# using the Broadcom wl driver and the NAT fastpath.
#
#   ./build.sh <openwrt-tree> <port-repo> <gpl-main> <stock-firmware.bin> [workdir]
#
# Example:
#   ./build.sh ~/openwrt ~/archer-c1200-v2-openwrt \
#       ~/c1200gpl/c1200v2_us/boards/model_brcm_bcm470x/sdk/linux-2.6.36-router-9.10.178.50/main \
#       ~/Archer_C1200_EU_V2_211219/c1200v2-eu-up-ver2-0-3-P1*.bin
set -euo pipefail

if [ "$#" -lt 4 ]; then
	echo "usage: $0 <openwrt-tree> <port-repo> <gpl-main> <stock-firmware.bin> [workdir]" >&2
	exit 2
fi

REPO=$(cd "$(dirname "$0")" && pwd)
OPENWRT=$(realpath "$1")
PORT=$(realpath "$2")
GPL=$(realpath "$3")
STOCK=$(realpath "$4")
WORK=${5:-"$REPO/build"}
JOBS=${JOBS:-$(nproc)}

[ -f "$OPENWRT/rules.mk" ] || { echo "not an OpenWrt tree: $OPENWRT" >&2; exit 1; }
[ -f "$PORT/scripts/apply.sh" ] || { echo "community port not found: $PORT" >&2; exit 1; }
[ -d "$GPL/src/include" ] || { echo "GPL main directory not found: $GPL" >&2; exit 1; }
[ -f "$STOCK" ] || { echo "stock firmware image not found: $STOCK" >&2; exit 1; }
mkdir -p "$WORK"

echo "== apply community port and local patches"
if ! grep -q 'tplink_archer-c1200-v2' "$OPENWRT/target/linux/bcm53xx/image/Makefile"; then
	bash "$PORT/scripts/apply.sh" "$OPENWRT"
fi

cp "$REPO/patches/320-ARM-dts-BCM53573-add-TP-Link-Archer-C1200-v2.patch" \
	"$OPENWRT/target/linux/bcm53xx/patches-6.12/320-ARM-dts-BCM53573-add-TP-Link-Archer-C1200-v2.patch"

if ! grep -q 'tplink,archer-c1200-v2)' "$OPENWRT/target/linux/bcm53xx/base-files/etc/board.d/01_leds"; then
	patch -p1 -d "$OPENWRT" < "$REPO/patches/01_leds.patch"
fi

mkdir -p "$OPENWRT/files"
cp -a "$REPO/overlay/." "$OPENWRT/files/"

echo "== configure OpenWrt"
cat "$REPO/config/build.config" >> "$OPENWRT/.config"
(
	cd "$OPENWRT"
	make defconfig
)

echo "== first build (toolchain, kernel, packages)"
(
	cd "$OPENWRT"
	make -j"$JOBS"
)

echo "== build wl.ko"
"$REPO/scripts/build-wl.sh" "$OPENWRT" "$PORT" "$GPL" "$WORK/wl"

echo "== extract stock userspace"
bash "$PORT/scripts/extract-stock-userspace.sh" "$STOCK" "$WORK/wlut.tgz"
rm -rf "$WORK/wlut"
mkdir -p "$WORK/wlut"
tar -xzf "$WORK/wlut.tgz" -C "$WORK/wlut"

mkdir -p "$OPENWRT/files/usr/lib/wl/bin" "$OPENWRT/files/usr/lib/wl/lib" "$OPENWRT/files/lib"
cp -a "$WORK/wlut/wlut/bin/." "$OPENWRT/files/usr/lib/wl/bin/"
cp -a "$WORK/wlut/wlut/lib/." "$OPENWRT/files/usr/lib/wl/lib/"
cp -a "$WORK/wlut/wlut/lib/ld-uClibc.so.0" "$OPENWRT/files/lib/ld-uClibc.so.0"
cp -a "$WORK/wl/wl.ko" "$OPENWRT/files/usr/lib/wl/wl.ko"
chmod 755 "$OPENWRT/files/usr/lib/wl/bin"/* "$OPENWRT/files/lib/ld-uClibc.so.0"

echo "== final image build"
(
	cd "$OPENWRT"
	make -j"$JOBS"
)

IMG="$OPENWRT/bin/targets/bcm53xx/generic/openwrt-bcm53xx-generic-tplink_archer-c1200-v2-squashfs.trx"
test -f "$IMG"
echo "== image: $IMG ($(stat -c%s "$IMG") bytes)"
sha256sum "$IMG"
