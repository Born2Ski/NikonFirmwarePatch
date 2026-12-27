/* HN49 Turbo RAW for C20 (step 20.2, C20_TURBO_RAW.md): in RAW-only C20 bursts with Turbo RAW On only the first, every 5th and
 * the last photo are developed. The others keep their complete RAW data and get gray images: no preparation, development and
 * second-pass job, no full-size JPEG encode. Nikon's own encoders, NEF builder and writer run unchanged on the gray images.
 *
 * Order per photo (R = photo record): preparation step 0x40EA99C8 -> development step 0x40EA9FFC -> buffers 0x40EAAC34 ->
 * second pass 0x40EAAFC0 -> reduced images 0x40EAB768 -> small JPEGs -> full-size JPEG 0x40EAF398 -> write. The decision is made
 * once, at the preparation job's call; the pre-capture unit's development hook (table +0x64) and ct_pass2 look it up by R.
 * The steps run only for photos, never at start-up; with Turbo RAW Off or outside C20 the first hook reads settings and goes on
 * to the stock job. */
#define CT_AT ALIAS(0x40A1FD00ul)                /* behind the C20 state, cleared by a cold boot */
#define CT_N 32u
#define CT_EVERY 5u                              /* user 2026-12-16: the first, every 5th and the last */
#define CT_TAIL 5u                               /* developed photos after the release: up to 2 decided late + 3 taken after it */
#define CT_REL 750000u                           /* 0.5 s in hn_now ticks, see ct_released */
#define CT_GAP 450000u                           /* 0.3 s in hn_now ticks: a new burst */
typedef struct { u64 r; u32 state, m; } ct_e;    /* state: 0 free, 1 real, 2 skipped; m: HN55, see ct_file */
typedef struct { u32 magic, head, since, after, t_last, n, n_skip, n_odd; ct_e e[CT_N]; } ct_t;
_Static_assert(sizeof(ct_t) <= 0x300u && sizeof(c20_t) <= 0xD00u, "HN49 state behind the C20 state");
#define CT ((volatile ct_t *)CT_AT)
#define CT_MAGIC 0x39344e48u
#define CT_PREP ((u32 (*)(u32, u64))0x40E87C54ul)
#define CT_PASS2 ((u64 (*)(u64, u64, u64, u64, u64, u64, u64, u64))0x40EAAFC0ul)
#define CT_PRED ((u32 (*)(u64))0x40EA6370ul)
#define CT_FREE ((void (*)(u64))0x410486A8ul)
#define CT_XLATE ((u64 (*)(u64))0x41186718ul)     /* CPU address of an image buffer (as Nikon's border fill 0x40E7E304 uses it) */
static void w8(u64 a, u32 v) { *(volatile u8 *)a = (u8)v; }
static void w32(u64 a, u32 v) { *(volatile u32 *)a = v; }
static void w64(u64 a, u64 v) { *(volatile u64 *)a = v; }
static volatile ct_e *ct_find(u64 r) {           /* the newest decision for this record */
    if (CT->magic != CT_MAGIC) return 0;
    for (u32 k = 1; k <= CT_N; k++) {
        volatile ct_e *e = &CT->e[(CT->head - k) % CT_N];
        if (e->r == r && e->state) return e;
    }
    return 0;
}
/* HN55 (v19.5, V195_PLAN.md): the decision by the photo record M = R+0x790, which the writer has as J+8. m = M's low word, bit 0 =
 * skipped (M is aligned). It outlives state (used once) until 32 later photos or until M serves a photo that is not HN49's. */
static volatile ct_e *ct_by_m(u32 m) {
    if (CT->magic != CT_MAGIC || !m) return 0;
    for (u32 k = 1; k <= CT_N; k++) {
        volatile ct_e *e = &CT->e[(CT->head - k) % CT_N];
        if ((e->m & ~1u) == m) return e;
    }
    return 0;
}
static void ct_forget(u32 m) { volatile ct_e *e; while ((e = ct_by_m(m))) e->m = 0; }
/* Photos only: RAW only in Image quality (setting and this photo's own file types), Turbo RAW On, C20 chosen. */
static int ct_wanted(u64 r) {
    u64 m = R64(r + 0x790);
    if (!m || R32(m) == 3u || R32(m + 0x294) != 1u) return 0;   /* M+0: 3 a C-mode frame (HN18..HN21); +0x294: 1 RAW only, 3 JPEG */
    if ((c20_byte() & 0x81u) != 0x81u) return 0;
    if (!c20_on(HN_DS_GET(0x06000108u, HN_DS_FILE, 1), HN_DS_GET(C20_KIND, HN_DS_FILE, 1))) return 0;
    return HN_DS_GET(0x06000604u, HN_DS_FILE, 1) == 1u;
}
/* 1 = the pre-capture (HN42) recorded a release of the full press less than 0.5 s ago. HN42 keeps a photo exposed (photo-done - 75 ms)
 * before a release, and this decision comes 9..60 ms after photo-done, so the last kept photo is always decided 84..135 ms after the
 * last release at most: real. Counting photos alone (CT_TAIL) fails when a second short press follows within the pre-release time: the
 * photos between the two presses are kept and use up the count (q8 test: one pre-capture burst ended RRRRR-). Edges of an earlier
 * power-on session lie in the future or far back: no match. */
static u32 ct_released(u32 now) {
    volatile hn_s *Se = HN_CUR; u32 n = Se->e_n;
    if (n > HN_EDGES) n = HN_EDGES;
    while (n--) {
        if (now - Se->e_t[n] >= CT_REL) return 0;
        if (!Se->e_l[n]) return 1u;
    }
    return 0;
}
/* 1 = develop. full: the full press is held at the photo's preparation (~10 ms after the photo, when the next one is already
 * requested): CT_TAIL photos after the release are developed, one of them is the last one (q8: 5; up to 3 more photos follow the
 * release: q7 test, bursts 12 and 16, 2 were too few). q7: "held" is the full-press line
 * itself (0x0D15100C bit 5; 0x834 half + full, 0x814 half, 0x804 released, HN42_PLAN.md): q6 read the EX contact copy, which
 * follows the button 42-110 ms late, so the last photo of a burst could be decided as "held" and stay gray (q6 test, burst 4). Half-press photos of the pre-capture
 * (no full press yet) follow the every-5th rule. */
static u32 ct_rule(u32 now, u32 full, u32 rel) {
    u32 first = CT->n == 0u || now - CT->t_last >= CT_GAP, real = first || CT->since + 1u >= CT_EVERY || rel;
    if (full || first) CT->after = 0;            /* first: a press shorter than the ~10 ms to this decision */
    else if (CT->after < CT_TAIL) { CT->after++; real = 1u; }
    CT->since = real ? 0u : CT->since + 1u;
    CT->t_last = now; CT->n++;
    return real;
}
__attribute__((used)) u32 ct_prep(u32 unit, u64 st, u64 r) {
    volatile ct_e *e; u32 real;
    if (!r) return CT_PREP(unit, st);
    e = ct_find(r);
    if (!ct_wanted(r)) { if (e) e->state = 0; ct_forget((u32)R64(r + 0x790) & ~1u); return CT_PREP(unit, st); }
    if (CT->magic != CT_MAGIC) {
        for (u32 i = 0; i < sizeof(ct_t) / 4; i++) ((volatile u32 *)CT_AT)[i] = 0;
        CT->after = CT_TAIL; CT->magic = CT_MAGIC;
    }
    { u32 now = hn_now(); real = ct_rule(now, R32(LINE_REG) >> 5 & 1u, ct_released(now)); }   /* q7: the line, no lag */
    if (e) e->state = 0;
    { u32 m = (u32)R64(r + 0x790) & ~1u; ct_forget(m);
      e = &CT->e[CT->head % CT_N]; e->r = r; e->m = m | !real; e->state = real ? 1u : 2u; }
    __asm__ volatile("dmb ish" ::: "memory");
    CT->head++;
    if (real) return CT_PREP(unit, st);
    CT->n_skip++;
    return 0;                                    /* the caller marks the preparation done and ignores the result */
}
__asm__(".pushsection .text.ct,\"ax\",%progbits\n"
        ".globl ct_prep_entry\n.type ct_prep_entry,%function\n"
        "ct_prep_entry:\n\tmov x2, x23\n\tb ct_prep\n"       /* x23 = R at 0x40EA9BB8 */
        ".popsection\n");
/* HN55, the writer after a file of photo record M is written (table +0x78): 0 = not a C20 photo, else bit 0, with bit 1 = gray previews,
 * bit 2 = a later photo will be written, bit 3 = the full press is held. */
__attribute__((used)) u32 ct_file(u64 m) {
    volatile hn_t *H = HN; volatile ct_e *e = ct_by_m((u32)m & ~1u); u32 v = 1u;
    if (e) v |= (e->m & 1u) << 1;
    else if (!c20_on(HN_DS_GET(0x06000108u, HN_DS_FILE, 1), HN_DS_GET(C20_KIND, HN_DS_FILE, 1))) return 0;
    if (H->fd_arm == HN_FD_MAG && (int)(H->fd_done - H->fd_seen) > 0 && hn_fd_later()) v |= 4u;
    return v | (R32(LINE_REG) >> 5 & 1u) << 3;
}
__attribute__((used)) u32 ct_skip(u64 r) { volatile ct_e *e = ct_find(r); return e && e->state == 2u; }

static void ct_clean(u64 a, u64 n) {
    for (u64 p = a & ~63ul; p < a + n; p += 64) __asm__ volatile("dc civac, %0" :: "r"(p) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}
static void ct_fill(u64 a, u32 n) {              /* 0x80 in both planes: Y 128, Cb = Cr 128 */
    u64 p;
    if (!a || !n || n > 0x1000000u) return;
    p = CT_XLATE(a); n &= ~7u;
    for (u32 i = 0; i < n; i += 8) *(volatile u64 *)(p + i) = 0x8080808080808080ul;
    ct_clean(p, n);
}
static void ct_gray(u64 r, u64 ctx) {
    static const u8 at[3] = {0x20, 0x48, 0x70};
    u64 s = R64(r + 0x6a0), y = R64(r + 0x6a8), d, a; u32 w, h, n;
    for (u32 k = 0; k < 3; k++) {                /* +0 format (1 4:2:2, 2 4:2:0), +8/+0xa strides, +0xe lines, +0x18/+0x20 planes */
        d = s + at[k]; h = R32(d + 0xc) >> 16;
        if (!R64(d + 0x18) || !h) continue;
        ct_fill(R64(d + 0x18), (R32(d + 8) & 0xffffu) * h);
        ct_fill(R64(d + 0x20), (R32(d + 8) >> 16) * (R32(d) == 2u ? h / 2u : h));
    }
    w8(s + 0x19, 1); if (!R8(ctx + 0x67ac)) w8(s + 0x18, 1);  /* as the second pass leaves them (HN21): the reducer job
                                                               * (~0.5 ms) then makes the thumbnail from the gray image */
    if (!y || R8(y + 0x1e) || !(a = R64(y + 0x108))) return;
    w = R32(y + 0x104) & 0xffffu; h = R32(y + 0x104) >> 16;
    if (w < 1600u || h < 1000u || w > 8288u || h > 5528u || R32(y + 0xf8) < gray_jpeg_len(w, h)) { CT->n_odd++; return; }
    a = CT_XLATE(a); n = gray_jpeg((u8 *)a, w, h); ct_clean(a, n);
    w32(y + 0x110, n); w8(y + 0x1e, 1);          /* the full-size JPEG for the NEF is there: its step has nothing to do */
}
/* The stock step would process this photo (its entry tests 0x40EAB000..0x40EAB07C; as HN21). */
static int ct_pass2_runs(u64 r) {
    u64 s = R64(r + 0x6a0), m = R64(r + 0x790), x;
    if (!R64(r + 0x688) || !s || !m || R8(s + 0x19) || R8(s + 0x18) || R8(s + 0x1a)) return 0;
    if (R32(m + 0x294) || R32(m + 0x2fc) == 1u || (CT_PRED(r) & 1u)) {
        if (!R8(m + 0x2ce) || R32(m + 0x298) == R32(m + 0x2d0)) return 1;
    }
    x = R64(r + 0x698);
    return x && !R8(x + 0x28);
}
__attribute__((used)) u64 ct_pass2(u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6, u64 a7) {
    u64 r = a0 ? R64(a0 + 0x18) : 0, x8, x0, x9; volatile ct_e *e = r ? ct_find(r) : 0; u32 st = e ? e->state : 0u;
    if (e) e->state = 0;                         /* used once: the record is reused for a later photo */
    if (st != 2u || !ct_pass2_runs(r) || !R64(r + 0x690)) {
        u64 v;
        if (st == 2u) CT->n_odd++;
        v = CT_PASS2(a0, a1, a2, a3, a4, a5, a6, a7);
        return v;
    }
    /* the stock step's buffer hand-over 0x40EAB4B4..0x40EAB570 (as HN21): rotate, mark, free the old image */
    x8 = R64(r + 0x698); x0 = R64(r + 0x688); x9 = R64(r + 0x690);
    if (x8) { w64(r + 0x690, x8); w64(r + 0x698, x0); } else { w64(r + 0x698, x0); w64(r + 0x690, 0); }
    w64(r + 0x688, x9); w8(x9 + 0x28, 1);
    if (x8) w8(x8 + 0x28, 1);
    if (x0) { CT_FREE(x0); w64(r + 0x698, 0); }
    ct_gray(r, a0);
    return 0;
}
