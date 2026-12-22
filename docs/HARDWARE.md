# Hardware notes (TP-Link Archer C1200 v2)

SoC: Broadcom BCM53573 / BCM47189 (single-core Cortex-A7 ~900 MHz), 128 MB RAM,
16 MB SPI NOR flash. 5 GHz is the on-SoC BCM43c8 D11 core; 2.4 GHz is a
BCM43217 on PCIe.

## Flash layout

16 MiB NOR, top-level regions as exposed by OpenWrt:

| Start | End | Name | Notes |
|---|---|---|---|
| `0x000000` | `0x040000` | `factory-boot` | bootloader |
| `0x040000` | `0x080000` | `fs-uboot` | CFE backup |
| `0x080000` | `0xf00000` | `firmware` | kernel + rootfs + overlay |
| `0xf00000` | `0xff0000` | `tplink` | TP-Link data, read-only in OpenWrt |
| `0xff0000` | `0x1000000` | `nvram` | Broadcom `FLSH` / radio calibration |

TP-Link data inside `0xf00000–0xff0000`:

| Offset | Partition | Notes |
|---|---|---|
| `0xf00000` | `default-mac` | per-device MAC record (`[len][4 zero][6-byte MAC]`) |
| `0xf00200` | `pin` | |
| `0xf00300` | `device-id` | |
| `0xf00400` | `certificate` | |
| `0xf10000` | `product-info` | |
| `0xf16000` | `soft-version` | |
| `0xf17000` | `extra-para` | contains the factory-boot-check flag at `+1` |
| `0xf18000` | `support-list` | |
| `0xf20000` | `profile` | |
| `0xf23000` | `default-config` | |
| `0xf30000` | `user-config` | |
| `0xf70000` | `qos-db` | |
| `0xfb0000` | `partition-table` | `usb-config` in stock Linux; CFE reads its `nm` records |
| `0xfc0000` | `log` | |
| `0xfe0000` | `radio_bk` | |
| `0xff0000` | `radio` | Broadcom NVRAM (`FLSH` magic, calibration) |

**Never erase or overwrite anything from `0xf00000` onward when installing
OpenWrt.** Stock Linux exposes `0x080000–0xff0000` as one `linux` MTD
partition, so writing to stock `linux` with `mtd` destroys the TP-Link metadata
and CFE will stop booting.

The OpenWrt `firmware` partition is `0x080000–0xf00000`. A full TRX is written
at `0x080000`. OpenWrt's `bcm47xxpart` patch stops the firmware partition at
`0xf00000` and marks the `tplink` region read-only.

## LEDs

All front-panel LEDs are active high on BCM chipcommon GPIOs, matching the stock
kernel configuration (`build/product_configs/c1200v2_us/kernel.config` in the
TP-Link GPL source). The initial community DTS only defined the WPS LED and
used active-low polarity, which left the WPS LED lit when it should be off.

| Function | Linux LED name | GPIO | Suggested trigger |
|---|---|---|---|
| Status/power | `blue:status` | 1 | `default-on` |
| WAN (blue) | `blue:wan` | 3 | `netdev` on `wan` |
| WAN (orange) | `orange:wan` | 4 | `netdev` on `wan` |
| WLAN 2.4 GHz | `blue:wlan_2g` | 5 | `netdev` on `eth3` |
| LAN 4 | `blue:lan4` | 6 | `netdev` on `lan4` |
| LAN 3 | `blue:lan3` | 8 | `netdev` on `lan3` |
| WPS | `blue:wps` | 10 | `none` (off by default) |
| WLAN 5 GHz | `blue:wlan_5g` | 11 | `netdev` on `eth2` |
| USB | `blue:usb_1` | 12 | `usbport` |
| LAN 2 | `blue:lan2` | 13 | `netdev` on `lan2` |
| LAN 1 | `blue:lan1` | 15 | `netdev` on `lan1` |

Buttons: Reset is chipcommon GPIO 7 and WPS/Wi-Fi is GPIO 9 (both active low in
the DTS).

The DTS patch in this repository defines all of the above. `overlay/etc/uci-defaults/98-archer-leds`
configures the OpenWrt triggers.

## Network interfaces / switch

DSA switch (`bcm53xx` / BCM53125-style), port map:

| Label | Switch port |
|---|---|
| WAN | 0 |
| LAN 1 | 1 |
| LAN 2 | 2 |
| LAN 3 | 3 |
| LAN 4 | 4 |
| CPU | 8 |

The WAN port is bridged as `br-wan`/`wan`; LAN ports are bridged as `br-lan`.
The wl driver netdevs are `eth2` (5 GHz) and `eth3` (2.4 GHz).

## MAC addresses

The Broadcom NVRAM block at `0xff0000` may contain generic `et0macaddr` /
`et1macaddr` values (`00:90:4c:...`). The per-device LAN MAC is stored in the
TP-Link `default-mac` record at `0xf00000`, six bytes at offset `+8`. The
Broadcom NVRAM `wl0_hwaddr` and `wl1_hwaddr` hold the 5 GHz and 2.4 GHz MACs.

OpenWrt can be configured to use the real wired MACs in UCI
(`network.@device[0].macaddr` for `br-lan`, `network.@device[1].macaddr` for
`wan`). The `default-mac` record is preserved in the `tplink` MTD partition.

## Wireless

The 5 GHz and 2.4 GHz radios use Broadcom's stock `wl` driver object
(`wl_apsta.o` from the TP-Link GPL drop) through the community port's Linux
6.12 compatibility shim. The driver image is ~7 MB, so the build embeds it and
the stock userspace into the read-only squashfs rootfs; the JFFS2 overlay stays
free.

`wifi-scripts` and its ucode modules are required by the netifd wireless driver
integration. Enable `CONFIG_PACKAGE_wifi-scripts=y` and
`CONFIG_WIFI_SCRIPTS_UCODE=y` in the OpenWrt config. On the 5 GHz AP interface
set `option multicast_to_unicast '0'`.

On OpenWrt 25.12 the ucode `/usr/bin/iwinfo` CLI only enumerates nl80211
interfaces and prints nothing for wl. Use `ubus call iwinfo info '{"device":"eth2"}'`
or `ubus call iwinfo info '{"device":"eth3"}'` instead.
