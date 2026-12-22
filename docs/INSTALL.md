# Installing OpenWrt on the TP-Link Archer C1200 v2

Read [HARDWARE.md](HARDWARE.md) first, especially the flash layout. **Back up
all MTD partitions before writing anything to flash.** If a write is
interrupted or CFE stops booting, recovery requires a 3.3 V USB-serial adapter
on J3 (115200 8N1), see the community port docs:
<https://github.com/Vygis1/archer-c1200-v2-openwrt/blob/511e3a7/docs/FLASH.md>.

The resulting image is:

```
openwrt/bin/targets/bcm53xx/generic/openwrt-bcm53xx-generic-tplink_archer-c1200-v2-squashfs.trx
```

## Option A: upgrade from an already running compatible OpenWrt build

This preserves compatible settings in `/etc/config`. Back up the current
configuration first.

```sh
# on the computer
ssh -T root@192.168.1.1 'sysupgrade -b -' > c1200-backup.tar.gz
tar -tzf c1200-backup.tar.gz

scp openwrt-bcm53xx-generic-tplink_archer-c1200-v2-squashfs.trx root@192.168.1.1:/tmp/fw.trx
ssh root@192.168.1.1 'sha256sum /tmp/fw.trx; sysupgrade -T /tmp/fw.trx'
ssh root@192.168.1.1 'sysupgrade /tmp/fw.trx'
```

Wait for the reboot. The LAN address is whatever is configured in
`/etc/config/network` (OpenWrt default `192.168.1.1`). Check the running build
and radios:

```sh
ssh root@192.168.1.1 'ubus call system board; cat /proc/fastpath; ubus call network.wireless status'
```

If the router is running stock TP-Link firmware, use Option B or the serial
CFE method described by the community port.

## Option B: bounded MTD write on stock TP-Link firmware (advanced)

For an already authorized stock root shell, the firmware region can be written
without touching the TP-Link data region (`0xf00000–0xff0000`). This is not a
first-install method by itself; use the serial/CFE method for normal first
installation. See [STOCK-FLASH.md](STOCK-FLASH.md).

Summary:

1. Back up `/dev/mtd0` through `/dev/mtd5` and copy the dumps off the router.
   Check their sizes and hashes.
2. Upload the TRX and the static flasher compiled from `tools/flash_mtd2.c`.
3. Run the flasher against `/dev/mtd1` (stock `linux` starts at flash
   `0x080000`), erasing/writing only the first `0xe80000` bytes:

   ```sh
   /tmp/flash_mtd2 /dev/mtd1 /tmp/fw.trx 0 0xE80000 0x10000
   ```

   It erases `0x080000–0xf00000`, writes the image at `0x080000`, reads it back
   and verifies every byte. It does not touch `0xf00000–0xff0000`.
4. Verify the protected regions match the backups:
   - flash `0x000000–0x080000`: `/dev/mtd0`
   - flash `0xf00000–0xff0000`: `/dev/mtd1` offset `0xe80000`, length `0xf0000`
   - flash `0xff0000–0x1000000`: `/dev/mtd5`

   On the tested stock system the commands were:

   ```sh
   dd if=/dev/mtd0 bs=65536 2>/dev/null | md5sum
   dd if=/dev/mtd1 bs=65536 skip=232 count=15 2>/dev/null | md5sum
   dd if=/dev/mtd5 bs=65536 2>/dev/null | md5sum
   ```

   Compare the before/after values; they must be identical.
5. `sync` and reboot (`/sbin/reboot`; on stock firmware `PATH` may not include
   `/sbin`). The first boot formats the JFFS2 overlay and takes roughly a
   minute.

## Serial CFE / RAM-boot path

The community port documents the serial console and TFTP RAM-boot method in
`docs/FLASH.md`. It requires a 3.3 V USB-serial adapter on J3 (GND, RX, TX; do
not connect VCC) and a TFTP server on the isolated LAN. The port's build
produces an initramfs image when configured for it; this repository's
`build.sh` builds the squashfs TRX used for sysupgrade.

CFE notes from the port docs:

- Press `Ctrl+C` while powering on to get the `CFE>` prompt.
- `save` hangs CFE; `boot -z` does not work with OpenWrt's LZMA zImage. Use
  `boot -raw`.
- CFE requires the TP-Link metadata blocks at `0xf00000–0xff0000` to remain
  intact.

## After first boot

1. Connect to LAN. OpenWrt defaults to `192.168.1.1/24` unless you changed
   `/etc/config/network`.
2. Log in via LuCI (`http://192.168.1.1`) or SSH. Set a root password.
3. Configure Wi-Fi. If you copied `examples/wireless` into `overlay/etc/config/wireless`
   before building, change the placeholder SSID/key first. Otherwise configure
   via LuCI → Network → Wireless, or use UCI. Keep
   `option multicast_to_unicast '0'` on the 5 GHz AP interface.

Example UCI commands (change SSID/key/country):

```sh
uci set wireless.radio0.country='DE'
uci set wireless.radio1.country='DE'
uci set wireless.default_radio0.ssid='OpenWrt'
uci set wireless.default_radio0.key='your-wifi-password'
uci set wireless.default_radio1.ssid='OpenWrt-5G'
uci set wireless.default_radio1.key='your-wifi-password'
uci commit wireless
wifi reload
```

Check status:

```sh
ubus call network.wireless status
ubus call iwinfo info '{"device":"eth2"}'   # 5 GHz
ubus call iwinfo info '{"device":"eth3"}'   # 2.4 GHz
cat /proc/fastpath
ls /sys/class/leds
```

The build helper `scripts/build-wl.sh` proves the wl stack loads on this
kernel; `wl-guard` disables the wl radios on the next boot if a radio
experiment prevents the box from staying up for 150 seconds.
