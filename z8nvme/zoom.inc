/* HN51 "Zoomed look" (v19.0 beta 3 = 03.12.k5; ZOOM_LOOK.md, ZOOM_LOOK_PLAN.md step 4). Camera-tested as the test builds w8, w9 and
 * "w10" = 03.12.m2 (2026-12-17: enlargement 5.2 ms, 58.5 looks/s, eyes found by zoomed looks only). With Detection 60/s active and the
 * RAW extras row "Zoomed look" On, every second look of the bird network sees a 192 x 128 window of the detector's 384 x 256 picture,
 * enlarged 2x, instead of the whole picture. Nikon's code (3.11):
 *   send   b 0x40fe73c8 at 0x40fea4d4: the animal/bird job sender. x0 = the context (base + 0x29a8: +0x18 picture record, +0x20/+0x28
 *          offsets and +0x30 scale of the box mapping, +0x38 mode, +0x40 lists = base + 0x60, +0x48 extra output), x1 callback, w2 path.
 *          Path 0 (the camera's) reads only +0x18 / +0x38 of x0 and hands record +0x50 (the picture) to the job.
 *   alloc  bl 0x40c9a38c at 0x40fe752c: the job's work area, 0x78ac0 bytes from pool 1 (176 x 16 KB; null when full). Nikon frees it
 *          at the end of the result handler.
 *   res    bl 0x40fe76a8 at 0x40fea228 / 0x40fea288: the result handler appends the boxes to the lists (15 groups x 0x148 bytes, count
 *          at +0x140, at most 10 records of 32 bytes: centre x, y, w, h, +0x10, score, group, class) and copies 0xd0 bytes of the job's
 *          output to [context + 0x48] + 0x100. The controller reads the same lists.
 *   ctrl   bl 0x40feedf4 at 0x40fe9e8c: the subject controller, x0 = its block: +0xd8 mode, +0x11c AF-area code, +0x122..+0x128 AF
 *          area (detector pixels), noted after Nikon's controller ran and used by the next look if it ran after the previous one.
 * A zoomed look: the sender gets a copy of the context whose +0x18 points to a copy of the picture record; the allocation asks for
 * 0xC1000 bytes and the enlarged window goes to data + 0x79000 (the picture is not cached on the camera: each window row is read once
 * with 16-byte loads, each output row written with 16-byte stores), its address into the copy's +0x50 (pool full: Nikon's size, a full
 * look). After the handler the zoomed boxes are mapped back (x = ox + x / 2, w / 2) and the previous full look's boxes that overlap
 * none of them are added (merge c); after a full look the previous zoomed look's boxes are added the same way; the extra output of a
 * zoomed look is replaced by the last full look's. Window: Wide C1 / C2 and 3D-tracking around the AF area, Auto-area around the
 * strongest head (else body) of the look before (else the centre); no zoom when a body over 96 px of the look before lies in the window,
 * in other AF-area or subject modes, or below ~35 looks/s. Guard: an enlargement over 8 ms stops the zoom until it is armed again.
 * Nikon's context, record and picture are never written.
 * Row "Zoomed look" (table +0x4c / +0x50), saved in bit 4 of byte 0xA03D732A6, Off by default. Armed = bit 2 of RT->active: set with
 * Detection 60/s's bit 0 (detrate.inc, the session's first half-press) when the row is On, or when the row goes On while Detection
 * 60/s is active; cleared with bit 0 (session end, Detection 60/s Off). The row going Off stops the zoom at the next look (full looks,
 * boxes unchanged) and the hooks stay armed until the session ends. Not armed, every entry reads one word and goes on to Nikon's
 * function: nothing runs before the session's first half-press, and with the row Off from the next session on Nikon's code is unchanged. */
typedef struct {                          /* 0x1000 bytes at ZM_AT (the layout of the test builds; their log fields unused) */
    u32 magic, ver, cap, nrec;            /* 0x000 */
    u32 looks, zooms, res_n, res_bad;     /* 0x010 */
    u32 skip[12];                         /* 0x020 looks by reason (ZM->why) */
    u32 alloc_fail, e_min, e_max, e_n;    /* 0x050 enlargement time (counter ticks) */
    u64 e_sum, t_send;                    /* 0x060 */
    u32 look, kind, prev, pend;           /* 0x070 job in flight: look number, kind (1 full, 2 zoomed); the last look's kind; alloc due */
    u32 ox, oy, why, af;                  /* 0x080 window, reason, AF-area code */
    u64 src, z;                           /* 0x090 picture, enlarged picture */
    u32 flook, zlook, aux_ok, files;      /* 0x0a0 */
    u32 pre[5], fn[5], zn[5], pre_ok;     /* 0x0b0 list counts before the handler; boxes kept per group */
    u32 toggles, freq, e_t;               /* 0x0f0 e_t: the newest enlargement */
    u32 ctl_look, ctl_mode, ctl_af, ctl_r0, ctl_r1;   /* 0x0fc zm2: the newest controller run: look, mode, AF-area code, AF area x0 | y0 << 16, x1 | y1 << 16 */
    u8 q2[0x50];                          /* 0x110 the context copy */
    u8 rec2[0x60];                        /* 0x160 the picture record copy */
    u8 aux[0xd0];                         /* 0x1c0 extra output of the last full look */
    u8 fbox[5][10][32];                   /* 0x290 boxes of the last full look, groups 6, 7, 10, 11, 14 */
    u8 zbox[5][10][32];                   /* 0x8d0 boxes of the last zoomed look, in picture pixels */
    u32 e_rd, e_rd_max, stopped, stop_n, e_lim;   /* 0xf10 zm3: read ticks (newest, most), zoom stopped by the guard, its looks, the limit */
    u8 pad[0x1000 - 0xf24];
} zm_t;
_Static_assert(sizeof(zm_t) == 0x1000u, "HN51 header");
#define ZM16(a) (*(volatile const u16 *)(u64)(a))
#define ZM_AT ALIAS(0x40A33000ul)
#define ZM_SIZE 0x1000u
#define ZM ((volatile zm_t *)ZM_AT)
#define ZM_MAGIC 0x31354e48u              /* 'HN51' */
#define ZM_SAVED 0x10u                    /* bit 4 of RT_BYTE */
#define ZM_ARM 4u                         /* bit 2 of RT->active */
#define ZM_ALLOC ((u64 (*)(u32, u32))0x40c9a38cul)
#define ZM_JOB 0x78ac0u                   /* Nikon's work area */
#define ZM_ZOFF 0x79000u                  /* the enlarged picture behind it */
#define ZM_PIC 0x48000u                   /* 384 x 256 x 3 */
#define ZM_PLANE 98304u
_Static_assert(ZM_AT == 0xa10033000ul && ZM_SIZE == 0x1000u, "HN51 state area");
static const u8 zm_g[5] = { 6, 7, 10, 11, 14 };   /* bird head, body, eyes, whole bird (FIRMWARE_AI_MAP.md 5c) */
static int zm_ram(u64 a, u64 n) { return a + n > a && !(a & 7u) && a >= 0xa00000000ul && a + n <= 0xb00000000ul; }
static void zm_copy(volatile u8 *d, u64 s, u32 n) { for (u32 i = 0; i < n; i += 8) *(volatile u64 *)(d + i) = R64(s + i); }
static void zm_put(u64 d, const volatile u8 *s) { for (u32 i = 0; i < 32u; i += 8) *(volatile u64 *)(d + i) = *(const volatile u64 *)(s + i); }
/* zm3: the 192 bytes at s into d with 16-byte loads (w9 on the camera: the picture is not cached, 0.4 us per read). s's row ends on a
 * 16-byte boundary, so the loads never pass the row's end. */
static void zm_ld(u8 *d, u64 s) {
    u64 a = s & ~15ul, t[26]; u32 o = (u32)(s - a), n = (o + 192u + 15u) / 16u;
    for (u32 i = 0; i < n; i++) __asm__ volatile("ldp %0, %1, [%2]" : "=&r"(t[2 * i]), "=&r"(t[2 * i + 1]) : "r"(a + 16u * i) : "memory");
    for (u32 i = 0; i < 192u; i++) d[i] = ((const u8 *)t)[o + i];
}
/* Enlarge the 192 x 128 window at (ox, oy) of each of the three 384 x 256 planes at src to 384 x 256 at z: bilinear 2x, weights
 * 9/3/3/1 (output pixel 2j uses columns j and j - 1, 2j + 1 columns j and j + 1, rows likewise), edges clamped to the window.
 * zm3: every source row is read once (rows[x % 3] holds rows have - 2 .. have), every output row is built on the stack and written with
 * 16-byte stores. *rd = the ticks spent reading. */
static void zm_enlarge(u64 z, u64 src, u32 ox, u32 oy, u32 *rd) {
    u8 rows[3][192]; u64 ob[48]; u32 ticks = 0;
    for (u32 p = 0; p < 3u; p++) {
        u64 s = src + p * ZM_PLANE + oy * 384u + ox, o = z + p * ZM_PLANE;
        int have = -1;
        for (u32 r = 0; r < 128u; r++)
            for (u64 l = (s + r * 384u) & ~63ul; l < s + r * 384u + 192u; l += 64) __asm__ volatile("dc civac, %0" :: "r"(l) : "memory");
        __asm__ volatile("dsb sy" ::: "memory");
        for (u32 y = 0; y < 256u; y++) {
            u32 k = y >> 1, k2 = y & 1u ? (k < 127u ? k + 1u : 127u) : (k ? k - 1u : 0u), need = k2 > k ? k2 : k;
            while (have < (int)need) { u64 t0 = cnt(); have++; zm_ld(rows[have % 3], s + (u32)have * 384u); ticks += (u32)(cnt() - t0); }
            const u8 *a = rows[k % 3u], *b = rows[k2 % 3u];
            u32 ap = a[0], ac = a[0], bp = b[0], bc = b[0];
            u64 w = 0, out = o + y * 384u;
            for (u32 c = 0; c < 192u; c++) {
                u32 an = a[c < 191u ? c + 1u : 191u], bn = b[c < 191u ? c + 1u : 191u], m = 9u * ac + 3u * bc + 8u;
                u32 e0 = (m + 3u * ap + bp) >> 4, e1 = (m + 3u * an + bn) >> 4;
                w |= (u64)(e0 | e1 << 8) << (16u * (c & 3u));
                if ((c & 3u) == 3u) { ob[c >> 2] = w; w = 0; }
                ap = ac; ac = an; bp = bc; bc = bn;
            }
            for (u32 i = 0; i < 48u; i += 2) __asm__ volatile("stp %0, %1, [%2]" :: "r"(ob[i]), "r"(ob[i + 1]), "r"(out + 8u * i) : "memory");
        }
    }
    for (u64 l = z; l < z + ZM_PIC; l += 64) __asm__ volatile("dc cvac, %0" :: "r"(l) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
    *rd = ticks;
}
/* 0 = a zoomed look (window in ZM->ox / oy, picture in ZM->src), else the reason it is a full look */
static u32 zm_plan(u64 q, u32 path, u64 dt) {
    u64 base = q - 0x29a8u, rec, pic; u32 af, b = R8(RT_BYTE), fresh = ZM->flook + 1u == ZM->look, cfresh = ZM->ctl_look + 1u == ZM->look;
    int cx = 192, cy = 128, best = -1;
    if (ZM->ctl_mode) ZM->af = ZM->ctl_af;                               /* for the log, also with the row Off (the controller ran) */
    if (!(b & 0x80u) || !(b & ZM_SAVED)) return 1;                       /* row Off */
    if (ZM->stopped) return 12;                                          /* zm3: an enlargement took over 8 ms this session */
    if (ZM->prev == 2u) return 2;                                         /* the look before was a zoomed one */
    if (dt > ZM->freq * 29u / 1000u) return 3;                            /* fewer than ~35 looks per second */
    if (path || R32(q + 0x38u) != 5u) return 4;                          /* not Birds, other path */
    if (!cfresh || ZM->ctl_mode != 5u) return 11;                         /* no controller run since the last look, or not Birds there */
    rec = R64(q + 0x18u);
    if (!zm_ram(rec, 0x60u) || ZM16(rec + 0x36u) != 384u || ZM16(rec + 0x38u) != 256u || !zm_ram(pic = R64(rec + 0x50u), ZM_PIC) || (pic & 15u)) return 5;
    if (R64(q + 0x20u) || R64(q + 0x28u) || R64(q + 0x30u) != 1024u) return 6;   /* box mapping not 1:1 */
    if (R64(q + 0x40u) != base + 0x60u || !zm_ram(R64(q + 0x48u) + 0x100u, 0xd0u)) return 7;
    af = ZM->af;
    if (af == 6u) {                       /* Auto-area: the strongest head, else body, of the last full look */
        for (u32 j = 0; j < 2u && best < 0 && fresh; j++)
            for (u32 i = 0; i < ZM->fn[j] && i < 10u; i++) {
                const volatile int *r = (const volatile int *)ZM->fbox[j][i];
                if (r[5] > best) { best = r[5]; cx = r[0]; cy = r[1]; }
            }
    } else if (af == 5u || af == 12u || af == 13u) {                     /* 3D-tracking, Wide-area C1 / C2: the AF area */
        u32 x0 = ZM->ctl_r0 & 0xffffu, y0 = ZM->ctl_r0 >> 16, x1 = ZM->ctl_r1 & 0xffffu, y1 = ZM->ctl_r1 >> 16;
        if (x1 < x0 || y1 < y0 || x1 > 384u || y1 > 256u) return 8;
        cx = (int)(x0 + x1) / 2; cy = (int)(y0 + y1) / 2;
    } else return 8;
    cx = cx < 96 ? 0 : cx > 288 ? 192 : cx - 96; cy = cy < 64 ? 0 : cy > 192 ? 128 : cy - 64;
    for (u32 i = 0; fresh && i < ZM->fn[1] && i < 10u; i++) {            /* a body over 96 px in the window: full looks */
        const volatile int *r = (const volatile int *)ZM->fbox[1][i];
        if ((r[2] > 96 || r[3] > 96) && r[0] >= cx && r[0] < cx + 192 && r[1] >= cy && r[1] < cy + 128) return 9;
    }
    ZM->ox = (u32)cx; ZM->oy = (u32)cy; ZM->src = pic;
    return 0;
}
__attribute__((used)) u64 zm_send(u64 q, u32 path) {
    u64 t = cnt(), dt; u32 why;
    if (ZM->magic != ZM_MAGIC) return q;
    dt = t - ZM->t_send; ZM->t_send = t;
    ZM->looks++; ZM->look++; ZM->kind = 1u; ZM->pend = 0; ZM->af = 0xffu; ZM->ox = ZM->oy = 0; ZM->src = ZM->z = 0;
    ZM->why = why = zm_plan(q, path, dt);
    if (why) { if (why < 12u) ZM->skip[why]++; else ZM->stop_n++; return q; }
    zm_copy(ZM->q2, q, 0x50u); zm_copy(ZM->rec2, R64(q + 0x18u), 0x60u);
    *(volatile u64 *)(ZM->q2 + 0x18) = (u64)ZM->rec2;
    ZM->pend = 1u;
    return (u64)ZM->q2;
}
__attribute__((used)) u64 zm_alloc(u32 size, u32 pool) {
    u64 h, d, t0; u32 e, rd = 0;
    if (ZM->magic != ZM_MAGIC || !ZM->pend) return ZM_ALLOC(size, pool);
    ZM->pend = 0;
    if (size != ZM_JOB || pool != 1u || !(h = ZM_ALLOC(ZM_ZOFF + ZM_PIC, 1u))) { ZM->alloc_fail++; ZM->why = 10u; return ZM_ALLOC(size, pool); }
    d = R64(h + 0x18u);
    if (!zm_ram(d, ZM_ZOFF + ZM_PIC)) { ZM->alloc_fail++; ZM->why = 10u; return h; }   /* bigger than needed: a full look */
    t0 = cnt(); zm_enlarge(d + ZM_ZOFF, ZM->src, ZM->ox, ZM->oy, &rd); e = (u32)(cnt() - t0);
    ZM->e_rd = rd; if (rd > ZM->e_rd_max) ZM->e_rd_max = rd;
    if (e > ZM->e_lim) ZM->stopped = 1u;                                /* zm3 guard: no more zoom this session */
    *(volatile u64 *)(ZM->rec2 + 0x50) = ZM->z = d + ZM_ZOFF;
    ZM->kind = 2u; ZM->zooms++; ZM->e_n++; ZM->e_sum += e; ZM->e_t = e;
    if (e > ZM->e_max) ZM->e_max = e;
    if (!ZM->e_min || e < ZM->e_min) ZM->e_min = e;
    return h;
}
__attribute__((used)) void zm_ctrl(u64 blk) {   /* zm2: after Nikon's controller ran */
    if (ZM->magic != ZM_MAGIC || !zm_ram(blk, 0x130u)) return;
    ZM->ctl_mode = R32(blk + 0xd8u); ZM->ctl_af = R32(blk + 0x11cu) & 0xffu;
    ZM->ctl_r0 = ZM16(blk + 0x122u) | (u32)ZM16(blk + 0x124u) << 16; ZM->ctl_r1 = ZM16(blk + 0x126u) | (u32)ZM16(blk + 0x128u) << 16;
    ZM->ctl_look = ZM->look;
}
__attribute__((used)) void zm_res_pre(u64 ctx) {
    u64 l = R64(ctx + 0x40u);
    ZM->pre_ok = 0;
    if (ZM->magic != ZM_MAGIC || !ZM->kind || !zm_ram(l, 15u * 0x148u)) return;
    for (u32 j = 0; j < 5u; j++) ZM->pre[j] = R32(l + zm_g[j] * 0x148u + 0x140u);
    ZM->pre_ok = 1u;
}
static int zm_over(u64 a, u64 b) {       /* centre boxes: the overlap covers 30 % of the smaller one */
    int ax = (int)R32(a), ay = (int)R32(a + 4u), aw = (int)R32(a + 8u), ah = (int)R32(a + 12u);
    int bx = (int)R32(b), by = (int)R32(b + 4u), bw = (int)R32(b + 8u), bh = (int)R32(b + 12u);
    int ix = (ax + aw / 2 < bx + bw / 2 ? ax + aw / 2 : bx + bw / 2) - (ax - aw / 2 > bx - bw / 2 ? ax - aw / 2 : bx - bw / 2);
    int iy = (ay + ah / 2 < by + bh / 2 ? ay + ah / 2 : by + bh / 2) - (ay - ah / 2 > by - bh / 2 ? ay - ah / 2 : by - bh / 2);
    long sa = (long)aw * ah, sb = (long)bw * bh;
    return ix > 0 && iy > 0 && (long)ix * iy * 10 >= (sa < sb ? sa : sb) * 3;
}
__attribute__((used)) void zm_res(u64 ctx) {
    u32 kind = ZM->kind, look = ZM->look, own[5] = {0}, i;
    u64 l = R64(ctx + 0x40u), aux = R64(ctx + 0x48u) + 0x100u;
    if (ZM->magic != ZM_MAGIC) return;
    ZM->res_n++; ZM->kind = 0;
    if (!kind) return;
    ZM->prev = kind;
    if (!ZM->pre_ok || !zm_ram(l, 15u * 0x148u) || !zm_ram(aux, 0xd0u)) { ZM->res_bad++; ZM->pre_ok = 0; return; }
    ZM->pre_ok = 0;
    for (u32 j = 0; j < 5u; j++) {
        u64 g = l + zm_g[j] * 0x148u; u32 n = R32(g + 0x140u), p = ZM->pre[j], m;
        volatile u8 (*keep)[32] = kind == 2u ? ZM->zbox[j] : ZM->fbox[j];
        volatile u8 (*other)[32] = kind == 2u ? ZM->fbox[j] : ZM->zbox[j];
        u32 on = kind == 2u ? (ZM->flook + 1u == look ? ZM->fn[j] : 0u) : (ZM->zlook + 1u == look ? ZM->zn[j] : 0u);
        if (n > 10u || p > n) { ZM->res_bad++; n = p = 0; }
        own[j] = n - p;
        for (i = p; i < n; i++) {
            u64 r = g + i * 32u;
            if (kind == 2u) {                 /* back to picture pixels */
                W32(r, (R32(r) + 2u * ZM->ox + 1u) >> 1); W32(r + 4u, (R32(r + 4u) + 2u * ZM->oy + 1u) >> 1);
                W32(r + 8u, (R32(r + 8u) + 1u) >> 1); W32(r + 12u, (R32(r + 12u) + 1u) >> 1);
            }
            for (u32 k = 0; k < 32u; k += 8) *(volatile u64 *)(keep[i - p] + k) = R64(r + k);
        }
        if (kind == 2u) ZM->zn[j] = n - p; else ZM->fn[j] = n - p;
        for (m = 0; m < on && m < 10u; m++) {  /* merge c: the other kind's newest boxes that overlap none of this look's */
            u32 hit = 0;
            for (i = p; i < p + own[j] && !hit; i++) hit = (u32)zm_over(g + i * 32u, (u64)other[m]);
            if (!hit && n < 10u) { zm_put(g + n * 32u, other[m]); n++; }
        }
        W32(g + 0x140u, n);
    }
    if (kind == 2u) { ZM->zlook = look; if (ZM->aux_ok) for (i = 0; i < 0xd0u; i += 8) *(volatile u64 *)(aux + i) = *(volatile u64 *)(ZM->aux + i); }
    else { ZM->flook = look; zm_copy(ZM->aux, aux, 0xd0u); ZM->aux_ok = 1u; }
}
/* Not armed: read one word (RT->active), go on to Nikon's function. Armed: the pre-call entries keep x1, x2 and x18 and continue in
 * the stock function with the stock return address (send: with x0 = the context or its copy); alloc and res call the stock function
 * and keep its x0 and x18. */
__asm__(".pushsection .text.zm,\"ax\",%progbits\n"
        ".macro zm_armed\n\tmovz x17, #0x2f00\n\tmovk x17, #0x1003, lsl #16\n\tmovk x17, #0xa, lsl #32\n\tldr w16, [x17]\n.endm\n"
        ".globl zm_send_entry\n.type zm_send_entry,%function\n"
        "zm_send_entry:\n\tzm_armed\n\ttbz w16, #2, 1f\n"
        "\tstp x29, x30, [sp, #-48]!\n\tstp x1, x2, [sp, #16]\n\tstr x18, [sp, #32]\n\tmov w1, w2\n\tbl zm_send\n"
        "\tldp x1, x2, [sp, #16]\n\tldr x18, [sp, #32]\n\tldp x29, x30, [sp], #48\n"
        "1:\tmovz x16, #0x73c8\n\tmovk x16, #0x40fe, lsl #16\n\tbr x16\n"
        ".globl zm_alloc_entry\n.type zm_alloc_entry,%function\n"
        "zm_alloc_entry:\n\tzm_armed\n\ttbz w16, #2, 1f\n"
        "\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl zm_alloc\n\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        "1:\tmovz x16, #0xa38c\n\tmovk x16, #0x40c9, lsl #16\n\tbr x16\n"
        ".globl zm_res_entry\n.type zm_res_entry,%function\n"
        "zm_res_entry:\n\tzm_armed\n\ttbz w16, #2, 1f\n"
        "\tstp x29, x30, [sp, #-48]!\n\tstp x0, x18, [sp, #16]\n\tbl zm_res_pre\n\tldp x0, x18, [sp, #16]\n"
        "\tmovz x16, #0x76a8\n\tmovk x16, #0x40fe, lsl #16\n\tblr x16\n"
        "\tstp x0, x18, [sp, #32]\n\tldr x0, [sp, #16]\n\tbl zm_res\n\tldp x0, x18, [sp, #32]\n\tldp x29, x30, [sp], #48\n\tret\n"
        "1:\tmovz x16, #0x76a8\n\tmovk x16, #0x40fe, lsl #16\n\tbr x16\n"
        ".globl zm_ctrl_entry\n.type zm_ctrl_entry,%function\n"
        "zm_ctrl_entry:\n\tzm_armed\n\ttbz w16, #2, 1f\n"
        "\tstp x29, x30, [sp, #-48]!\n\tstr x0, [sp, #16]\n\tmovz x16, #0xedf4\n\tmovk x16, #0x40fe, lsl #16\n\tblr x16\n"
        "\tstp x0, x18, [sp, #24]\n\tldr x0, [sp, #16]\n\tbl zm_ctrl\n\tldp x0, x18, [sp, #24]\n\tldp x29, x30, [sp], #48\n\tret\n"
        "1:\tmovz x16, #0xedf4\n\tmovk x16, #0x40fe, lsl #16\n\tbr x16\n"
        ".popsection\n");
static void zm_reset(void) {              /* the first arming after a cold start */
    for (u32 i = 0; i < 0x1000u / 8u; i++) ((volatile u64 *)ZM_AT)[i] = 0;
    ZM->ver = 4u; ZM->freq = (u32)cntfrq(); ZM->e_lim = (u32)(cntfrq() * 8u / 1000u);
    __asm__ volatile("dsb sy" ::: "memory");
    ZM->magic = ZM_MAGIC;
}
__attribute__((used)) u32 zm_state(void) { u32 b = R8(RT_BYTE); return (b & 0x80u) && (b & ZM_SAVED) ? 1u : 0u; }
/* Detection 60/s becomes active (rate_set) or the row goes On while it is: ZM_ARM if the row is On. Arming from not armed forgets the
 * job state (jobs sent while not armed are not ours) and the boxes, extra output and controller data of earlier sessions (the look
 * counter goes on, so the first look would otherwise take the last session's); every arming lifts the guard. */
static u32 zm_arm(void) {
    if (!zm_state()) return 0;
    if (ZM->magic != ZM_MAGIC) zm_reset();
    if (!(RT->active & ZM_ARM)) {
        ZM->kind = 0; ZM->pend = 0; ZM->prev = 0; ZM->pre_ok = 0; ZM->aux_ok = 0; ZM->ctl_mode = 0;
        for (u32 j = 0; j < 5u; j++) { ZM->fn[j] = 0; ZM->zn[j] = 0; }
    }
    ZM->stopped = 0;
    __asm__ volatile("dsb sy" ::: "memory");
    return ZM_ARM;
}
/* The row: saved in bit 4. On while Detection 60/s is active arms the hooks at once; Off stops the zoom at the next look (reason 1) and
 * the hooks stay armed until the session ends. */
__attribute__((used)) u32 zm_set(u32 want) {
    u32 b = R8(RT_BYTE), n;
    if (!(b & 0x80u)) n = want ? 0x81u | ZM_SAVED : b;   /* never set: Fast card writes On, Continue On (their defaults) */
    else n = want ? (b | ZM_SAVED) : (b & ~ZM_SAVED);
    if (n != b) *(volatile u8 *)RT_BYTE = (u8)n;
    if (want && (RT->active & 1u)) RT->active |= zm_arm();
    return zm_state();
}
