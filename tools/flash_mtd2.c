// SPDX-License-Identifier: GPL-2.0-or-later
/* Freestanding ARM Linux flasher for the stock TP-Link kernel.
 * Erases a byte range of an MTD char device and writes an image at offset 0,
 * then reads it back and verifies it.
 *
 * usage: flash_mtd2 <mtdchar> <image> <erase_off> <erase_len> <block_size>
 * all numeric args accept decimal or 0x hex.
 */
typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned long usize;

#define O_RDONLY 0
#define O_RDWR 2
#define SEEK_SET 0
#define SEEK_END 2

struct erase_info_user {
    u32 start;
    u32 length;
};
#define MEMERASE 0x40084d02UL

static inline long sc1(long n, long a) {
    register long r0 __asm__("r0") = a;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory", "cc");
    return r0;
}
static inline long sc2(long n, long a, long b) {
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r7) : "memory", "cc");
    return r0;
}
static inline long sc3(long n, long a, long b, long c) {
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory", "cc");
    return r0;
}

static long sys_open(const char *p, long flags, long mode) {
    return sc3(5, (long)p, flags, mode);
}
static long sys_read(long fd, void *buf, long n) { return sc3(3, fd, (long)buf, n); }
static long sys_write(long fd, const void *buf, long n) { return sc3(4, fd, (long)buf, n); }
static long sys_close(long fd) { return sc1(6, fd); }
static long sys_lseek(long fd, long off, long whence) { return sc3(19, fd, off, whence); }
static long sys_ioctl(long fd, long req, void *arg) { return sc3(54, fd, req, (long)arg); }
static long sys_fsync(long fd) { return sc1(118, fd); }
static long sys_sync(void) { return sc1(36, 0); }
static void sys_exit(int rc) { sc1(1, rc); for (;;) {} }

void *memset(void *d, int c, usize n) {
    unsigned char *p = (unsigned char *)d;
    while (n--) *p++ = (unsigned char)c;
    return d;
}
void *memcpy(void *d, const void *s, usize n) {
    unsigned char *p = (unsigned char *)d;
    const unsigned char *q = (const unsigned char *)s;
    while (n--) *p++ = *q++;
    return d;
}
void *__aeabi_memcpy(void *d, const void *s, usize n) { return memcpy(d, s, n); }
void *__aeabi_memset(void *d, usize n, int c) { return memset(d, c, n); }

static usize slen(const char *s) { usize n = 0; while (s[n]) n++; return n; }
static int streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static void puts1(const char *s) { sys_write(1, s, (long)slen(s)); }
static void err(const char *s) {
    sys_write(2, "ERR: ", 5);
    sys_write(2, s, (long)slen(s));
    sys_write(2, "\n", 1);
}

static int parse_u64(const char *s, u64 *out) {
    u64 v = 0;
    int base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    if (!*s) return 0;
    for (; *s; s++) {
        unsigned d;
        if (*s >= '0' && *s <= '9') d = (unsigned)(*s - '0');
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = (unsigned)(*s - 'a' + 10);
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = (unsigned)(*s - 'A' + 10);
        else return 0;
        v = v * (u64)base + d;
    }
    *out = v;
    return 1;
}

static unsigned char iobuf[65536];
static unsigned char vbuf[65536];

static int read_full(long fd, void *buf, u64 len) {
    unsigned char *p = (unsigned char *)buf;
    u64 done = 0;
    while (done < len) {
        long r = sys_read(fd, p + done, (long)(len - done));
        if (r < 0) { if (r == -4) continue; return -1; } /* EINTR */
        if (r == 0) return -1;
        done += (u64)r;
    }
    return 0;
}
static int write_full(long fd, const void *buf, u64 len) {
    const unsigned char *p = (const unsigned char *)buf;
    u64 done = 0;
    while (done < len) {
        long r = sys_write(fd, p + done, (long)(len - done));
        if (r < 0) { if (r == -4) continue; return -1; }
        if (r == 0) return -1;
        done += (u64)r;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 6) {
        err("usage: flash_mtd2 <mtdchar> <image> <erase_off> <erase_len> <block_size>");
        return 2;
    }
    const char *dev = argv[1];
    const char *img = argv[2];
    u64 erase_off, erase_len, block;
    if (!parse_u64(argv[3], &erase_off) || !parse_u64(argv[4], &erase_len) ||
        !parse_u64(argv[5], &block) || !block) {
        err("bad numbers");
        return 2;
    }
    if ((block & (block - 1)) || (erase_off & (block - 1)) || (erase_len & (block - 1))) {
        err("offset/length not block aligned");
        return 2;
    }
    /* avoid 64-bit division: check alignment by loop-free repeated subtraction? */
    long ifd = sys_open(img, O_RDONLY, 0);
    if (ifd < 0) { err("open image"); return 1; }
    long isz = sys_lseek(ifd, 0, SEEK_END);
    if (isz <= 0) { err("image size"); return 1; }
    if ((u64)isz > erase_len) { err("image larger than erase range"); return 1; }
    if (sys_lseek(ifd, 0, SEEK_SET) < 0) { err("seek image"); return 1; }

    long mfd = sys_open(dev, O_RDWR, 0);
    if (mfd < 0) { err("open mtd"); return 1; }

    puts1("erasing...\n");
    for (u64 off = erase_off; off < erase_off + erase_len; off += block) {
        struct erase_info_user ei;
        ei.start = (u32)off;
        ei.length = (u32)block;
        long r = sys_ioctl(mfd, MEMERASE, &ei);
        if (r < 0) { err("MEMERASE failed"); return 1; }
    }
    puts1("writing...\n");
    u64 pos = 0;
    u64 total = (u64)isz;
    if (sys_lseek(mfd, 0, SEEK_SET) < 0) { err("seek mtd"); return 1; }
    while (pos < total) {
        u64 want = total - pos;
        if (want > sizeof(iobuf)) want = sizeof(iobuf);
        if (read_full(ifd, iobuf, want) < 0) { err("read image"); return 1; }
        if (write_full(mfd, iobuf, want) < 0) { err("write mtd"); return 1; }
        pos += want;
    }
    sys_fsync(mfd);
    sys_sync();

    puts1("verifying...\n");
    if (sys_lseek(ifd, 0, SEEK_SET) < 0) { err("seek image verify"); return 1; }
    if (sys_lseek(mfd, 0, SEEK_SET) < 0) { err("seek mtd verify"); return 1; }
    pos = 0;
    while (pos < total) {
        u64 want = total - pos;
        if (want > sizeof(iobuf)) want = sizeof(iobuf);
        if (read_full(ifd, iobuf, want) < 0) { err("read image verify"); return 1; }
        if (read_full(mfd, vbuf, want) < 0) { err("read mtd verify"); return 1; }
        for (u64 i = 0; i < want; i++) {
            if (iobuf[i] != vbuf[i]) { err("verify mismatch"); return 1; }
        }
        pos += want;
    }
    puts1("VERIFY OK\n");
    sys_close(mfd);
    sys_close(ifd);
    return 0;
}

__attribute__((naked, noreturn)) void _start(void) {
    __asm__ volatile(
        "mov r0, sp\n"
        "ldr r1, [r0]\n"
        "add r2, r0, #4\n"
        "bic sp, sp, #7\n"
        "mov r0, r1\n"
        "mov r1, r2\n"
        "bl main\n"
        "mov r7, #1\n"
        "svc #0\n"
    );
}
