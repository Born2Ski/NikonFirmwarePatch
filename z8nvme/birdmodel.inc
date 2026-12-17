/* HN46 "Bird model from card" (RAW extras row): Birds mode runs a bird network read from X:\Z8BIRD.BIN instead of the
 * stock one.
 *
 * At every power-on the stock loader (0x40c9a8cc) copies the nine IPU networks from flash into a DRAM pool; the IPU runs
 * from that copy. This unit replaces only the bird network's copy (ID 744), only when the row is switched On, and puts the
 * stock bytes back when it is switched Off. Flash is never written and the choice is not saved: after a power-on the
 * stock network is always active and the row reads Off. Nothing here runs before the row is used: there is no hook
 * outside the RAW extras page.
 *
 * On = all of this, in this order; any failure leaves (or puts back) the stock network and the row stays Off:
 *   1. find the copy as the loader does (pool + offset + region sizes) and check ranges, ID 744, "loaded";
 *   2. header equal to flash, payload CRC32 equal to the stock network's (else the stock network is restored first);
 *   3. read the file once: Z8M1 header and its CRC32, length, payload CRC32; every byte outside the weights equal to the
 *      stock command stream; every weight a finite half-precision number;
 *   4. read it again and copy it in 64 KB steps, each one while holding the IPU service's own lock and only when all 16 of
 *      its job slots are free (no job queued or running); clean the data cache;
 *   5. CRC32 of the copy in memory.
 * Every use writes one line to X:\Z8BIRD.TXT (result, addresses, CRCs, times). */
#define BM_POOL 0xa02e90120ul            /* pool base */
#define BM_INFO 0xa02e901a0ul            /* pool structure; +0x80 = offset of the networks */
#define BM_ROWS 0xa02813258ul            /* regions, 24 bytes: flash start, flash end, size in the pool */
#define BM_IDS 0xa02813330ul             /* 20 bytes: ID, 0, 3, index, loaded */
#define BM_K 6u                          /* row of ID 744 */
#define BM_FLASH 0x42310000ul
#define BM_HDR 0xb0u
#define BM_LEN 1543726u
#define BM_STOCK 0xD6A044D5u
#define BM_LOCK 0xa02e8d3f0ul            /* the IPU service's list lock */
#define BM_FREE 0xa02e8d450ul            /* its list of free job slots (16) */
#define BM_STEP 0x10000u
#define LOCK ((u32 (*)(u64))0x40d2c674ul)
#define UNLOCK ((u32 (*)(u64))0x40d2c660ul)
#define LIST_COUNT ((u32 (*)(u64))0x40c7a988ul)
#define FLUSH ((u32 (*)(u64, u32))0x40d2b9c8ul)          /* clean and invalidate, as the stock loader after its copy */
#define F_EXISTS ((int (*)(const char *))0x402db1acul)
#define F_OPEN ((int (*)(const char *, u32, u32))0x402daa4cul)
#define F_CLOSE ((int (*)(int))0x402daaacul)
#define F_READ ((int (*)(int, void *, u32, u32 *))0x402dab4cul)
#define F_WRITE ((int (*)(int, u64, u32, u32 *))0x402dabb8ul)
#define F_CLEAN ((void (*)(const void *, u32))0x40d2b8b8ul)

typedef struct {
    u32 magic, on, busy, uses, hash, crc_before, crc_file, crc_after, slots, drive, ms_check, ms_swap, txt, seg, weights, left;
    u64 at;
} bm_t;
_Static_assert(sizeof(bm_t) <= 0x800u && sizeof(st_t) <= 0x800u, "HN46 state");
#define BM_MAGIC 0x36344e48u             /* "HN46" */
#define BM ((volatile bm_t *)ALIAS(0x40A1A800ul))
#define BM_BUF ((u8 *)ALIAS(0x40A20000ul))               /* 64 KB file buffer (the HN36 test log's area, unused here) */
#define BM_TAB ((volatile u32 *)ALIAS(0x40A30000ul))     /* CRC table, 1 KB */
#define BM_TXT ((char *)ALIAS(0x40A30400ul))             /* report text */
#define BM_TXT_MAX 0x2000u

enum { BM_OK, BM_ADDRESS, BM_HEADER, BM_UNUSED, BM_NO_FILE, BM_READ, BM_FILE_HEADER, BM_FILE_LENGTH, BM_COMMANDS, BM_WEIGHT,
       BM_FILE_CRC, BM_IPU_BUSY, BM_VERIFY, BM_RESTORE };

static void bm_init(void) {
    if (BM->magic == BM_MAGIC) return;
    for (u32 i = 0; i < sizeof(bm_t) / 4; i++) ((volatile u32 *)BM)[i] = 0;
    BM->magic = BM_MAGIC;
}
static u32 bm_ms(u64 t0) { return (u32)((cnt() - t0) * 1000u / cntfrq()); }
static void bm_table(void) {
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (u32 k = 0; k < 8; k++) c = c & 1u ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        BM_TAB[i] = c;
    }
}
/* Running CRC32, start and end with ~. Memory is read 8 bytes at a time: the model pool is slow to read from the CPU
 * (b6 on the camera: ~630 ms per copy + CRC with single-byte reads). */
static u32 bm_crc(u32 c, const volatile u8 *p, u32 n) {
    for (; n && ((u64)p & 7u); n--) c = BM_TAB[(c ^ *p++) & 0xffu] ^ (c >> 8);
    for (; n >= 8u; n -= 8u, p += 8) {
        u64 v = *(const volatile u64 *)p ^ c;
        for (u32 k = 0; k < 8u; k++) v = BM_TAB[v & 0xffu] ^ (v >> 8);
        c = (u32)v;
    }
    while (n--) c = BM_TAB[(c ^ *p++) & 0xffu] ^ (c >> 8);
    return c;
}
static u32 bm_crc_of(u64 at) { return ~bm_crc(~0u, (const volatile u8 *)at, BM_LEN); }

static u64 bm_find(void) {                                /* header address of the bird network in the pool, 0 = not as expected */
    u64 pool = R64(BM_POOL), info = R64(BM_INFO), at;
    if (pool < 0xa00000000ul || pool > 0xa08000000ul || (pool & 0xfffu) || info != pool + 0x7e0000ul) return 0;
    if (R32(BM_IDS + 20u * BM_K) != 744u || R32(BM_IDS + 20u * BM_K + 12) != BM_K || R32(BM_IDS + 20u * BM_K + 16) != 1u) return 0;
    if (R64(BM_ROWS + 24u * BM_K) != BM_FLASH || R64(BM_ROWS + 24u * BM_K + 8) != BM_FLASH + 0x180000ul) return 0;
    at = pool + R32(info + 0x80);
    for (u32 k = 0; k < BM_K; k++) at += R32(BM_ROWS + 24u * k + 16);
    if ((at & 63u) || at < info || at + 0x180000ul > pool + 0x1390000ul) return 0;
    return at;
}
static u32 bm_hash(u64 at) {                              /* 1,500 words spread over the payload */
    u32 h = 0;
    for (u32 o = 0; o + 4 <= BM_LEN; o += 1028) h = (h << 5 | h >> 27) ^ R32(at + BM_HDR + o);
    return h;
}

/* The bird network's command stream: length of the command at p (weights excluded), *w = weight bytes that follow. */
static u32 bm_command(const volatile u8 *p, u32 *w) {
    u32 op = p[0] | (u32)p[1] << 8, m = op >> 8;
    *w = 0;
    if ((m & 0xf8u) == 0xa0u) { if (op & 0x80u) return 0; *w = 512u + (op & 0x200u ? 32u : 0u); return 6; }
    if (m == 0x44u) return op & 0x80u ? 2 : 16;
    if (m == 0x00u || m == 0x40u || m == 0x70u) return 2;
    if (m == 0x4cu) return 4;
    if (m == 0x20u || m == 0x22u || (m >= 0x30u && m <= 0x33u)) return 12;
    if (m == 0x68u || m == 0x69u) return 6;
    return 0;
}
/* Compares n payload bytes at offset o with the stock payload s (all offsets even). */
static u32 bm_compare(const volatile u8 *f, const volatile u8 *s, u32 o, u32 n) {
    while (n) {
        if (!BM->left) {
            if (BM->weights) { BM->left = BM->weights; BM->weights = 0; BM->seg = 1; }
            else { u32 w, c = bm_command(s + o, &w); if (!c) return BM_COMMANDS; BM->left = c; BM->weights = w; BM->seg = 0; }
        }
        u32 k = BM->left < n ? BM->left : n;
        for (u32 i = 0; i < k; i += 2) {
            u32 v = f[i] | (u32)f[i + 1] << 8;
            if (BM->seg ? (v & 0x7c00u) == 0x7c00u : v != (s[o + i] | (u32)s[o + i + 1] << 8)) return BM->seg ? BM_WEIGHT : BM_COMMANDS;
        }
        f += k; o += k; n -= k; BM->left -= k;
    }
    return BM_OK;
}

/* One step of the copy while no IPU job is queued or running; waits up to ms for that. */
static u32 bm_copy(u64 to, u64 from, u32 n, u32 ms) {
    u64 t0 = cnt();
    for (;;) {
        u32 ok = 0;
        if (LOCK(BM_LOCK)) {
            BM->slots = LIST_COUNT(BM_FREE);
            if (BM->slots == 16u) {
                u32 i = 0;
                for (; i + 8 <= n; i += 8) *(volatile u64 *)(to + i) = *(const volatile u64 *)(from + i);
                for (; i < n; i++) *(volatile u8 *)(to + i) = *(const volatile u8 *)(from + i);
                FLUSH(to, n);
                ok = 1;
            }
            UNLOCK(BM_LOCK);
        }
        if (ok) return 1;
        if (bm_ms(t0) >= ms) return 0;
        for (u64 t1 = cnt(); cnt() - t1 < cntfrq() / 2000u;) ;
    }
}
static u32 bm_restore(u64 at) {
    for (u32 o = 0; o < BM_LEN; o += BM_STEP) {
        u32 n = BM_LEN - o < BM_STEP ? BM_LEN - o : BM_STEP;
        if (!bm_copy(at + BM_HDR + o, BM_FLASH + BM_HDR + o, n, 1000u)) return BM_IPU_BUSY;
    }
    BM->crc_after = bm_crc_of(at + BM_HDR);
    return BM->crc_after == BM_STOCK ? BM_OK : BM_RESTORE;
}

static u32 b32(const volatile u8 *p) { return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
/* Reads the file once. copy = 0: all checks; copy = 1: copies the payload to the pool. */
static u32 bm_pass(const char *path, u64 at, u32 copy) {
    u32 got = 0, o = 0, crc = ~0u, want = 0, res = BM_OK;
    u64 stock = at + BM_HDR;
    int fd = F_OPEN(path, 0, 0x20);
    if (fd < 0) return BM_READ;
    BM->seg = BM->weights = BM->left = 0;
    for (u32 first = 1; res == BM_OK && o < BM_LEN; first = 0) {
        u32 ask = first ? BM_STEP : (BM_LEN - o < BM_STEP ? BM_LEN - o : BM_STEP), skip = first ? 64u : 0u, n;
        if (F_READ(fd, BM_BUF, ask, &got) != 0) { res = BM_READ; break; }
        if (got != ask) { res = BM_FILE_LENGTH; break; }
        if (first) {
            const volatile u8 *h = BM_BUF;
            if (b32(h) != 0x314d385au || b32(h + 4) != 1u || b32(h + 0x3c) != ~bm_crc(~0u, h, 0x3c)) { res = BM_FILE_HEADER; break; }
            if (b32(h + 0x10) != BM_LEN) { res = BM_FILE_LENGTH; break; }
            want = b32(h + 0x14);
        }
        n = ask - skip;
        crc = bm_crc(crc, BM_BUF + skip, n);
        if (!copy) res = bm_compare(BM_BUF + skip, (const volatile u8 *)stock, o, n);
        else if (!bm_copy(stock + o, (u64)BM_BUF + skip, n, 200u)) res = BM_IPU_BUSY;
        o += n;
    }
    if (res == BM_OK && !copy && F_READ(fd, BM_BUF, 64u, &got) == 0 && got) res = BM_FILE_LENGTH;      /* longer than it says */
    F_CLOSE(fd);
    if (res == BM_OK && !copy && (BM->left || BM->weights)) res = BM_COMMANDS;
    if (res == BM_OK && ~crc != want) res = BM_FILE_CRC;
    if (!copy) BM->crc_file = ~crc;
    return res;
}

static void bm_path(char *p, u32 drive, u32 text) {
    const char *n = text ? "A:\\Z8BIRD.TXT" : "A:\\Z8BIRD.BIN";
    for (u32 i = 0; i < 14; i++) p[i] = n[i];
    p[0] = (char)drive;
}
static u32 bm_load(u64 at) {
    char p[16];
    u64 t0 = cnt();
    u32 res;
    BM->drive = 0;
    for (u32 d = 'A'; d <= 'B' && !BM->drive; d++) { bm_path(p, d, 0); if (F_EXISTS(p) >= 0) BM->drive = d; }
    if (!BM->drive) return BM_NO_FILE;
    bm_path(p, BM->drive, 0);
    res = bm_pass(p, at, 0);
    BM->ms_check = bm_ms(t0);
    if (res != BM_OK) return res;                                              /* nothing was changed */
    t0 = cnt();
    res = bm_pass(p, at, 1);
    BM->crc_after = bm_crc_of(at + BM_HDR);
    if (res == BM_OK && BM->crc_after != BM->crc_file) res = BM_VERIFY;
    if (res != BM_OK && BM->crc_after != BM_STOCK && bm_restore(at) != BM_OK) res = BM_RESTORE;   /* equal: nothing was copied yet */
    BM->ms_swap = bm_ms(t0);
    return res;
}

static void bm_put(char c) { u32 n = BM->txt; if (n < BM_TXT_MAX) { BM_TXT[n] = c; BM->txt = n + 1; } }
static void bm_str(const char *s) { while (*s) bm_put(*s++); }
static void bm_num(const char *name, u64 v, u32 hex) {
    char b[20]; u32 n = 0;
    bm_str(name);
    do { u32 q = (u32)(hex ? v & 15u : v % 10u); b[n++] = (char)(q < 10 ? '0' + q : 'A' + q - 10); v = hex ? v >> 4 : v / 10u; } while (v && n < 20);
    while (n) bm_put(b[--n]);
}
static void bm_report(u32 want, u32 res) {
    static const char *const why[] = { "OK", "memory layout not as expected", "network header differs", "not used",
        "no Z8BIRD.BIN on a card", "file read error", "file header", "file length", "commands differ from the stock network",
        "weight not finite", "file checksum", "IPU busy", "check after copy failed, stock restored", "RESTORE FAILED: switch the camera off" };
    char p[16]; u32 n = 0; int fd; u32 d = BM->drive;
    if (BM->txt + 400u > BM_TXT_MAX) BM->txt = 0;
    bm_num("#", BM->uses, 0); bm_str(want ? " On: " : " Off: "); bm_num("", res, 0); bm_str(" "); bm_str(why[res < 14 ? res : 13]);
    bm_num("; at ", BM->at, 1); bm_num(" before ", BM->crc_before, 1); bm_num(" file ", BM->crc_file, 1);
    bm_num(" after ", BM->crc_after, 1); bm_num(" slots ", BM->slots, 0); bm_num(" check ms ", BM->ms_check, 0);
    bm_num(" swap ms ", BM->ms_swap, 0); bm_str(BM->on ? " -> card model active\r\n" : " -> stock model active\r\n");
    for (u32 k = 0; k < 2; k++) {                          /* the card of the model file, else the first one that accepts it */
        bm_path(p, d ? d : 'A' + k, 1);
        fd = F_OPEN(p, 0x301, 0x20);
        if (fd < 0) { if (d) break; continue; }
        F_CLEAN(BM_TXT, BM->txt); F_WRITE(fd, (u64)BM_TXT, BM->txt, &n); F_CLOSE(fd);
        break;
    }
}

/* 1 = the card's network is in place (checked in memory, not from a flag alone). */
__attribute__((used)) u32 bird_state(void) {
    u64 at;
    if (BM->magic != BM_MAGIC || !BM->on) return 0;
    at = bm_find();
    if (at && bm_hash(at) == BM->hash) return 1;
    BM->on = 0;                                            /* the stock loader ran again */
    return 0;
}
/* Row toggled: want 1 = On, 0 = Off. Returns the new state. */
__attribute__((used)) u32 bird_set(u32 want) {
    u32 res; u64 at;
    bm_init();
    if (BM->busy) return bird_state();
    BM->busy = 1; BM->uses++;
    BM->crc_before = BM->crc_file = BM->crc_after = BM->ms_check = BM->ms_swap = 0;
    BM->at = at = bm_find();
    bm_table();
    if (!at) res = BM_ADDRESS;
    else {
        res = BM_OK;
        for (u32 i = 0; i < BM_HDR; i += 4) if (R32(at + i) != R32(BM_FLASH + i)) res = BM_HEADER;
        BM->crc_before = bm_crc_of(at + BM_HDR);
        if (res == BM_OK && want) {
            if (BM->crc_before != BM_STOCK) res = bm_restore(at);          /* left by a restore that could not finish */
            if (res == BM_OK && (res = bm_load(at)) == BM_OK) { BM->hash = bm_hash(at); BM->on = 1; }
        } else if (res == BM_OK) {
            u64 t0 = cnt();
            res = bm_restore(at); BM->ms_swap = bm_ms(t0);
            if (res == BM_OK) BM->on = 0;
        }
    }
    bm_report(want, res);
    BM->busy = 0;
    return bird_state();
}
