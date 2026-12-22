#!/bin/bash
# Build wl.ko for OpenWrt 25.12 using the community port's build.sh.
# The port's build.sh assumes a prepared W/include tree; stage the SDK
# headers and the toolchain's compiler headers first.
#
#   ./scripts/build-wl.sh <openwrt-tree> <port-repo> <gpl-main> [work-dir]
set -euo pipefail

if [ "$#" -lt 3 ]; then
	echo "usage: $0 <openwrt-tree> <port-repo> <gpl-main> [work-dir]" >&2
	exit 2
fi

OPENWRT=$(realpath "$1")
PORT=$(realpath "$2")
GPL=$(realpath "$3")
W=${4:-"$PWD/build/wl"}

[ -f "$OPENWRT/rules.mk" ] || { echo "not an OpenWrt tree: $OPENWRT" >&2; exit 1; }
[ -f "$PORT/wl/build.sh" ] || { echo "port wl/build.sh not found: $PORT" >&2; exit 1; }
[ -d "$GPL/src/include" ] || { echo "GPL main directory not found: $GPL" >&2; exit 1; }

mkdir -p "$W/include" "$W/shared/bcmwifi"
cp -rn "$GPL"/src/include/. "$W/include"/ 2>/dev/null || true
rm -rf "$W/include/proto" "$W/include/devctrl_if"
cp -a "$GPL"/components/shared/proto "$W/include/"
cp -a "$GPL"/components/shared/devctrl_if "$W/include/"
cp -a "$GPL"/src/shared/bcmwifi/. "$W/shared/bcmwifi/"

TC=$(ls -d "$OPENWRT"/staging_dir/toolchain-* 2>/dev/null | head -1 || true)
[ -n "$TC" ] || { echo "OpenWrt toolchain not built yet; run the first 'make' in the OpenWrt tree" >&2; exit 1; }
GINC=$(ls -d "$TC"/lib/gcc/*/*/include 2>/dev/null | head -1 || true)
[ -n "$GINC" ] || { echo "GCC include directory not found under $TC" >&2; exit 1; }
cp -rn "$GINC"/*.h "$W/include"/ 2>/dev/null || true

cd "$PORT/wl"
set +e
GPL="$GPL" OPENWRT="$OPENWRT" W="$W" bash build.sh clean
rc=$?
set -e
if [ ! -s "$W/wl.ko" ]; then
	echo "wl.ko was not produced (port build.sh exit $rc)" >&2
	exit 1
fi
[ "$rc" -eq 0 ] || echo "note: port build.sh exited $rc after producing wl.ko"
echo "Built $W/wl.ko ($(stat -c%s "$W/wl.ko") bytes)"
