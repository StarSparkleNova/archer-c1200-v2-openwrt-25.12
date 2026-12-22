# Bounded MTD write on stock TP-Link firmware (advanced)

This page documents the bounded flash-write method for an already authorized
**root shell** on stock firmware. It is not an installation method for stock
firmware by itself. The normal first-install method is the serial/CFE RAM-boot
procedure in the community port:

<https://github.com/Vygis1/archer-c1200-v2-openwrt/blob/511e3a7/docs/FLASH.md>

Use that method unless you already have root access to the stock system and
understand the flash layout in [HARDWARE.md](HARDWARE.md). Recovery from a bad
write requires a 3.3 V USB-serial adapter on J3 (115200 8N1).

## 1. Back up the router

From the stock root shell, dump all MTD partitions and copy them off the
router:

```sh
mkdir -p /tmp/mtdbak
for i in 0 1 2 3 4 5; do
    dd if=/dev/mtd$i of=/tmp/mtdbak/mtd$i.bin bs=4096 2>/dev/null
done
cat /proc/mtd > /tmp/mtdbak/proc_mtd.txt
chmod -R a+rX /tmp/mtdbak
```

Copy `/tmp/mtdbak/mtd*.bin` to another machine and verify their sizes and
SHA-256 sums. Record the MD5 of the protected regions so you can compare them
after flashing:

```sh
dd if=/dev/mtd0 bs=65536 2>/dev/null | md5sum
dd if=/dev/mtd1 bs=65536 skip=232 count=15 2>/dev/null | md5sum
dd if=/dev/mtd5 bs=65536 2>/dev/null | md5sum
```

- `/dev/mtd0` is flash `0x000000–0x080000` (bootloader).
- `/dev/mtd1` starts at flash `0x080000`; `skip=232` (`0xE80000` bytes) covers
  flash `0xF00000–0xFF0000` (TP-Link metadata).
- `/dev/mtd5` is flash `0xFF0000–0x1000000` (Broadcom NVRAM/calibration).

## 2. Build and upload the flasher and image

Build the static ARM flasher:

```sh
arm-linux-gnu-gcc -O2 -Wall -Wextra -nostdlib -ffreestanding \
  -fno-stack-protector -fno-builtin -march=armv7-a -mfloat-abi=soft \
  -Wl,-e,_start -Wl,--build-id=none \
  -o flash_mtd2 tools/flash_mtd2.c
file flash_mtd2    # ELF 32-bit LSB executable, ARM, EABI5, statically linked
```

Any ARM EABI5 cross GCC that supports `-nostdlib -ffreestanding` should work
(the source uses raw Linux syscalls and no libc).

Upload the flasher and the built TRX to `/tmp` on the router and compare the
size and checksum with the local files:

```sh
wc -c /tmp/fw.trx
md5sum /tmp/fw.trx
```

## 3. Flash the bounded range

Run the flasher from the stock root shell:

```sh
/tmp/flash_mtd2 /dev/mtd1 /tmp/fw.trx 0 0xE80000 0x10000
```

It erases flash `0x080000–0xF00000`, writes the image at `0x080000`, reads it
back and verifies every byte. It does not touch `0xF00000–0xFF0000`.

Expected output:

```
erasing...
writing...
verifying...
VERIFY OK
```

Verify the protected regions again with the same three `md5sum` commands from
step 1. The values before and after flashing must be identical. If any hash
changed, stop and do not reboot.

Then synchronize and reboot. On stock firmware the shell `PATH` may not include
`/sbin`, so use `/sbin/reboot`:

```sh
sync
/sbin/reboot
```

The first OpenWrt boot formats the JFFS2 overlay and can take about a minute.
The LAN address defaults to `192.168.1.1` unless your image changes it.

## 4. Recovery notes

- Keep the full MTD backups off the router.
- If CFE stops booting with `invalid partition-index-file para id` or
  `factory boot check integer flag`, the blocks at `0xFB0000` and `0xF10000`
  are wrong; the community port's `recovery/mkblocks.sh` and CFE TFTP
  instructions describe restoring them over serial.
- Do not use stock `mtd` against the `linux` partition: it spans
  `0x080000–0xff0000` and would erase the TP-Link metadata.
