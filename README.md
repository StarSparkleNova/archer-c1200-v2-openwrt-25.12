# OpenWrt 25.12 on the TP-Link Archer C1200 v2 (BCM53573)

Reproducible build and installation notes for running OpenWrt 25.12 on the
TP-Link Archer C1200 v2 (EU), including both wireless radios, working front-panel
LEDs, and the Broadcom NAT fastpath.

This repository contains patches, build scripts and installation instructions.
It does **not** contain Broadcom binaries. The build script downloads/uses
TP-Link's published GPL source drop and stock firmware locally, and extracts the
required `wl` driver object and stock userspace there.

Verified with:

- OpenWrt `25.12-SNAPSHOT` (`r0-819fd80`, commit `819fd807c8fab2a21afd4bc4806e7e89737f6c08`)
- Linux `6.12.122`
- Community port to OpenWrt:
  [Vygis1/archer-c1200-v2-openwrt](https://github.com/Vygis1/archer-c1200-v2-openwrt)
  (tested at commit `511e3a7`)
- 5 GHz: Broadcom `wl` blob, 802.11ac VHT80
- 2.4 GHz: Broadcom `wl` blob (BCM43217), 802.11n HT20
- `kmod-fastpath`: enabled (`/proc/fastpath`)
- Image size: ~9.4 MB, leaving ~5.5 MB JFFS2 overlay
- Front-panel LEDs and buttons mapped from the stock kernel config

The resulting image has `wl.ko`, the stock `wl`/`nas`/`eapd`/`nvram` userspace,
the netifd wl driver and `wifi-scripts` embedded in the squashfs rootfs, so
Wi-Fi survives reboots without a USB stick.

## Repository layout

```
build.sh                      build OpenWrt + wl.ko + final image
config/build.config           OpenWrt .config seed
overlay/                      files copied into OpenWrt's files/ overlay
patches/320-...patch          Archer C1200 v2 DTS with all LEDs (active high)
patches/01_leds.patch         OpenWrt board.d LED trigger setup
scripts/build-wl.sh           builds wl.ko against the OpenWrt 6.12 tree
examples/wireless             example /etc/config/wireless (change SSID/key)
tools/flash_mtd2.c            bounded MTD writer/verifier (static, no libc)
docs/INSTALL.md               installation from stock or OpenWrt
docs/STOCK-FLASH.md           direct stock-root flashing without serial
docs/HARDWARE.md              flash layout, LEDs, MAC notes
```

## 1. Build requirements

A Linux machine with the normal OpenWrt build prerequisites (see the OpenWrt
build-system docs), plus:

- `git`, `bash`, `curl`, `openssl`, `python3`
- `unsquashfs` (`squashfs-tools`) for extracting the stock firmware rootfs
- ~25 GB disk space for the first build
- an OpenWrt cross toolchain (built automatically by the first `make`)

## 2. Get the sources

```sh
# OpenWrt 25.12 (the verified commit)
git clone -b openwrt-25.12 --depth 1 https://github.com/openwrt/openwrt openwrt
cd openwrt
git fetch --depth 1 origin 819fd807c8fab2a21afd4bc4806e7e89737f6c08
git checkout FETCH_HEAD
cd ..

# Community Archer C1200 v2 port (verified commit)
git clone https://github.com/Vygis1/archer-c1200-v2-openwrt port
git -C port checkout 511e3a7

# TP-Link GPL source drop (884 MB)
mkdir -p gpl && cd gpl
curl -fL -o Archer_C1200v2_GPL.tar.gz \
  https://static.tp-link.com/resources/gpl/Archer_C1200v2_GPL.tar.gz
echo '01114eb1b888fa71115ecdca23d9fa74eaa325adcde6282afe6cc7af2e3e4a3b  Archer_C1200v2_GPL.tar.gz' | sha256sum -c
tar xzf Archer_C1200v2_GPL.tar.gz
cd ..
```

Download the stock EU v2 firmware from TP-Link's support page
(Archer C1200 v2 → Firmware → EU, file `Archer_C1200_EU_V2_211219.zip` or a
newer EU v2 image with the same SDK). The tested file is:

- zip SHA-256: `b3f6dbbb810f051fa75855dd925c0eb45225efa1ebdb9d9f743c266b2a1a0093`
- inner `.bin` SHA-256: `ce783acd8eaaf4b7b4d58a3f098902f1d45c6b54b09471f6b08b40d65fe1721c`

Unzip it and note the path to the `.bin` file.

If you want a preconfigured wireless config in the image, copy the example and
edit the SSID/key **before** building:

```sh
cp examples/wireless overlay/etc/config/wireless
$EDITOR overlay/etc/config/wireless
```

If you skip this, configure Wi-Fi after the first boot via LuCI or `uci`.
Keep `option multicast_to_unicast '0'` on the 5 GHz AP interface.

## 3. Build

```sh
./build.sh \
  "$PWD/openwrt" \
  "$PWD/port" \
  "$PWD/gpl/c1200v2_us/boards/model_brcm_bcm470x/sdk/linux-2.6.36-router-9.10.178.50/main" \
  "/path/to/c1200v2-eu-up-ver2-0-3-P1[...]_2021-12-19_19.27.31.bin"
```

The first build takes roughly 30–60 minutes. The script:

1. applies the community port and this repository's LED/DTS patches;
2. copies `overlay/` into the OpenWrt `files/` overlay;
3. enables `kmod-fastpath`, LuCI, and `wifi-scripts` (ucode backend);
4. builds the toolchain/kernel/packages;
5. builds `wl.ko` against the OpenWrt 6.12 kernel tree;
6. extracts the TP-Link stock userspace into `files/usr/lib/wl/`;
7. rebuilds the final squashfs TRX.

Output image:

```
openwrt/bin/targets/bcm53xx/generic/openwrt-bcm53xx-generic-tplink_archer-c1200-v2-squashfs.trx
```

`scripts/build-wl.sh` stages the extra SDK headers and GCC headers needed by
the port's `wl/build.sh`.

## 4. Install

Detailed instructions, including backups, metadata preservation and recovery,
are in [docs/INSTALL.md](docs/INSTALL.md). Read that before flashing.

Short version if you already run a compatible OpenWrt build:

```sh
scp openwrt-bcm53xx-generic-tplink_archer-c1200-v2-squashfs.trx root@192.168.1.1:/tmp/fw.trx
ssh root@192.168.1.1 'sha256sum /tmp/fw.trx; sysupgrade -T /tmp/fw.trx; sysupgrade /tmp/fw.trx'
```

For the first install from stock TP-Link firmware, see
[docs/INSTALL.md](docs/INSTALL.md). The normal first-install and recovery
procedure uses the serial console and CFE/TFTP, documented in the community
port's [FLASH.md](https://github.com/Vygis1/archer-c1200-v2-openwrt/blob/511e3a7/docs/FLASH.md).
An advanced bounded MTD write for an already authorized stock root shell is in
[docs/STOCK-FLASH.md](docs/STOCK-FLASH.md).

## 5. Post-install checks

```sh
ubus call system board
cat /proc/mtd
cat /proc/fastpath
ubus call network.wireless status
ubus call iwinfo info '{"device":"eth2"}'
ubus call iwinfo info '{"device":"eth3"}'
ls /sys/class/leds
```

Expected netdev names from the Broadcom wl driver are `eth2` (5 GHz) and `eth3`
(2.4 GHz). `wifi-scripts` is required for the netifd wl driver integration.

## Known issues and notes

- The ucode `/usr/bin/iwinfo` on OpenWrt 25.12 only enumerates nl80211
  interfaces, so the CLI prints no output for the fullmac wl interfaces. Use
  `ubus call iwinfo info '{"device":"eth2"}'` or LuCI instead.
- `wl-dbg:` messages in the kernel log are from the port's debug logging in
  `compat.c` during association/ioctl setup.
- The stock `linux` MTD partition spans `0x080000–0xff0000`; never write an
  OpenWrt image over that whole partition. The TP-Link metadata at
  `0xf00000–0xff0000` must be preserved.
- Broadcom `wl_apsta.o`, the stock `wl`/`nas`/`eapd`/`nvram` binaries, and
  their uClibc libraries are not redistributed in this repository. Obtain them
  from TP-Link's GPL/firmware downloads as described above.

## Credits and license

The OpenWrt 25.12 device port, kernel patches, `kmod-fastpath`, iwinfo wl
backend and `wl` compatibility shim are from
[Vygis1/archer-c1200-v2-openwrt](https://github.com/Vygis1/archer-c1200-v2-openwrt)
and the OpenWrt project. This repository's additions are GPL-2.0; see
[LICENSE](LICENSE).
