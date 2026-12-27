/* z8nvme, HN29 "Fast card writes" (RAW extras row, own byte 0xA03D732A6): while the pre-capture writer writes a NEF (its markers 1 .. 6), the
 * CFexpress card is written faster, in three ways:
 *   - the slot's bus rate limiter is off (stock 0x110014 or 0x110020 at 0x1407B080/0x14083080 + slot * 0x10000; with it
 *     the card's DMA tops out at ~0.99 GB/s for limit 20);
 *   - root port and card use 512-byte packets (the largest both support; stock 128, ~1.6 GB/s on Gen3 x2 -> ~1.82);
 *   - the NVMe Flush the file system sends after each file is not sent while more frames of the burst are still waiting
 *     (writer marker 7); the burst's last NEF, written with nothing waiting, flushes as usual and covers everything.
 * Between NEFs and for everything else (other shooting, playback, video) the limiter and the packet size are stock again.
 * Measured on a ProGrade 512 GB (test firmwares n6/n7): RAW data 0.99 -> 1.82 GB/s, a NEF's write 42 -> ~21 ms, FX HE*
 * C30 bursts 106 -> 234 frames. Guard: a write that fails or takes over 0.4 s with these settings turns the limiter and
 * packet changes off until the camera restarts.
 *
 * Photo/RAW selections only: the unit lies at 0x40A12000 in the video groups' area. Its state is kept in the writable RAM
 * alias of that area (VA + 0x9CF600000): the loader maps the code window 0x40200000..0x40C00000 read-only.
 * Hook (z8nvme/patcher.py): the NVMe pass-through pointer (Private+0x58, set at 0x40271f48/0x40271f70; stock 0x402778b0).
 * The pre-capture writer calls +0x10 (markers) when the table's magic 'NVMD' at +0x14 is present. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;

#define R8(a) (*(volatile const u8 *)(u64)(a))
#define R32(a) (*(volatile const u32 *)(u64)(a))
#define R64(a) (*(volatile const u64 *)(u64)(a))
#define W32(a,v) (*(volatile u32 *)(u64)(a)=(u32)(v))

#define PASSTHRU ((u32 (*)(u64,u32,u8 *,u64))0x402778b0ul)
#define SLOT0 0xa0280dd98ul        /* CFexpress slot records, 0x4b8 each */
#define SLOT_SIZE 0x4b8ul
#define RL_A 0x1407B080ul          /* bus rate limiter pair of slot 0; slot 1 at +0x10000 */
#define RL_B 0x14083080ul
#define DBI0 0x1A000000ul          /* DesignWare register base of controller i: DBI0 + i*0x400000 */
#define X_BYTE 0xa03d732a6ul       /* HN29 Fast card writes: 0 never set (On), else 0x80 | on (RAW extras row) */
#define ALIAS(va) ((va) - 0x40200000ul + 0xA0F800000ul)
#define S ((st_t *)ALIAS(0x40A1A000ul))

#define M_RL 1u
#define M_MPS 4u
#define M_FD 16u

typedef struct {
    u32 inited, want, applied, phase, more, bad;
    u64 freq;
    u32 rl_stock, rl_state;
    u64 dbi;
    u32 ep_cap, ep_mpss, rc_mpss, ep_devctl0, rc_devctl0, mps_on, mps_probed, fd_skipped;
} st_t;

static inline u64 cnt(void) { u64 v; __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(v) :: "memory"); return v; }
static inline u64 cntfrq(void) { u64 v; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v)); return v; }
static void init(void) {
    if (S->inited == 0x4e565331u) return;
    for (u32 i = 0; i < sizeof(st_t) / 4; i++) ((volatile u32 *)S)[i] = 0;
    S->freq = cntfrq(); S->inited = 0x4e565331u;
}
static u32 fast_on(void) { u32 b = R8(X_BYTE); return (b & 0x80u) ? b & 1u : 1u; }          /* default On */

static u64 slot_rec(u32 *idx) {
    for (u32 s = 0; s < 2; s++) {
        u64 r = SLOT0 + s * SLOT_SIZE, proto = R64(r + 0xa0);
        if (proto && R32(proto - 0x48) == 0x454d564eu) { if (idx) *idx = s; return r; }
    }
    return 0;
}
typedef u32 (*cfgrw_t)(u64, u32, u32, u64, void *);
static u32 cfg_rd(u64 r, u32 off) { u32 v = 0xffffffffu; ((cfgrw_t)R64(r + 0x28 + 0x20))(r + 0x28, 2, off, 1, &v); return v; }
static void cfg_wr(u64 r, u32 off, u32 v) { ((cfgrw_t)R64(r + 0x28 + 0x28))(r + 0x28, 2, off, 1, &v); }
static u64 dbi_of(u64 r) { u64 h = R64(r + 0x88); u32 i = h ? R8(h + 0x27) : 9u; return i < 4 ? DBI0 + 0x400000ul * i : 0; }

static void mps_probe(u64 r) {
    if (S->mps_probed) return;
    S->mps_probed = 1;
    S->dbi = dbi_of(r);
    u32 p = cfg_rd(r, 0x34) & 0xfcu;
    for (u32 k = 0; k < 16 && p >= 0x40; k++) {
        u32 v = cfg_rd(r, p);
        if ((v & 0xffu) == 0x10u) { S->ep_cap = p; break; }
        p = (v >> 8) & 0xfcu;
    }
    if (S->ep_cap) { S->ep_mpss = cfg_rd(r, S->ep_cap + 4) & 7u; S->ep_devctl0 = cfg_rd(r, S->ep_cap + 8) & 0xffffu; }
    if (S->dbi) { S->rc_mpss = R32(S->dbi + 0x74) & 7u; S->rc_devctl0 = R32(S->dbi + 0x78) & 0xffffu; }
}
static void mps_set(u64 r, u32 on) {
    mps_probe(r);
    if (!S->ep_cap || !S->dbi) return;
    if (on) {
        u32 m = S->ep_mpss < S->rc_mpss ? S->ep_mpss : S->rc_mpss;           /* the largest both support, at most 512 B */
        if (m > 2) m = 2;
        if (m < 1) return;
        cfg_wr(r, S->ep_cap + 8, (S->ep_devctl0 & ~0xe0u) | m << 5);          /* the receiver first */
        W32(S->dbi + 0x78, (S->rc_devctl0 & ~0xe0u) | m << 5);
        S->mps_on = 1;
    } else if (S->mps_on) {
        W32(S->dbi + 0x78, S->rc_devctl0);                                    /* the transmitter back first */
        cfg_wr(r, S->ep_cap + 8, S->ep_devctl0);
        S->mps_on = 0;
    }
}
static void rl_set(u64 r, u32 s, u32 off) {
    if (!S->rl_stock) {                       /* as the slot set it: 0x110014 if Identify byte 0xC0D >= 4, else 0x110020 */
        u64 p = R64(r + 0xa0) - 0x48, cd = R64(p + 0x88);
        S->rl_stock = (cd && R8(cd + 0xc0d) >= 4) ? 0x110014u : 0x110020u;
    }
    u32 v = off ? 1u : S->rl_stock;
    W32(RL_A + 0x10000ul * s, v); W32(RL_B + 0x10000ul * s, v);
    S->rl_state = off;
}
/* Between commands only: the pass-through is serialised by the driver. */
static void apply(void) {
    if (S->applied == S->want) return;
    u32 s = 0; u64 r = slot_rec(&s), d = S->applied ^ S->want;
    if (!r) return;
    if (d & M_RL) rl_set(r, s, S->want & M_RL);
    if (d & M_MPS) mps_set(r, S->want & M_MPS);
    S->applied = S->want;
}

__attribute__((used)) u32 nvme_passthru(u64 self, u32 nsid, u8 *pkt, u64 ev) {
    init();
    if (ev || !pkt) return PASSTHRU(self, nsid, pkt, ev);                       /* async: untouched */
    apply();
    u8 *cmd = *(u8 **)(pkt + 0x28), *cpl = *(u8 **)(pkt + 0x30);
    u32 opc = cmd ? cmd[0] : 0xffu, q = pkt[0x24];
    if ((S->applied & M_FD) && opc == 0x00 && q == 1 && S->phase && S->more && cpl) {
        for (u32 i = 0; i < 16; i++) cpl[i] = 0;                                /* Flush reported as done */
        S->fd_skipped++;
        return 0;
    }
    u64 t0 = cnt();
    u32 st = PASSTHRU(self, nsid, pkt, ev);
    if ((S->applied & (M_RL | M_MPS)) && opc == 1 && q == 1 &&
        (st || (cpl && (R32(cpl + 12) >> 17)) || cnt() - t0 > S->freq * 2 / 5)) {
        S->bad |= S->applied & (M_RL | M_MPS);                                  /* guard: off until the camera restarts */
        S->want &= ~S->bad; apply();
    }
    return st;
}

#ifndef HN42
#define HN42 1                          /* 1 = HN42 (v17.0): CH 20 burst from the half-press with a write window */
#endif
#if HN42
static u32 hn_fd_more(void);
#endif
/* Pre-capture writer: 1 NEF begin, 7 more frames waiting (arg), 6 NEF done. v17.1 (HN43): 9 = a CH file, after its
 * mark 1: more = a later photo of this session is already taken (photo-done counted), so this file's flush can wait. */
__attribute__((used)) void nvme_mark(u32 code, u32 arg) {
    init();
    if (code == 1) { S->want = fast_on() ? (M_RL | M_MPS | M_FD) & ~S->bad : 0u; S->more = 0; S->phase = 1; }
    else if (code == 7) S->more = arg;
#if HN42
    else if (code == 9) S->more = hn_fd_more();
#endif
    else if (code == 6) { S->want = 0; S->more = 0; S->phase = 0; }
}

#ifndef RATE_LOG
#define RATE_LOG 0                 /* 1 = HN36 test log (03.12.z1/z2; v2 with CH frames and drive requests: z4); v17.0 twin */
#endif
#ifndef STILL_LOG
#define STILL_LOG 0                /* 1 = log v12 (03.12.t2): 'T' timing of the sensor drive's still block (needs RATE_LOG) */
#endif
#if RATE_LOG
/* HN36 test log (sensor rate in bursts). Entries of 32 bytes in the RAM alias of 0x40A20000..0x40A50000 (zero in the
 * photo/RAW selections, where this unit exists), a ring that keeps the newest entries, saved by the pre-capture writer
 * after a RAW burst's last NEF to X:\Z8RATEnn.BIN: a 64-byte header (+4: entries since the previous save, incl.
 * overwritten ones), then the kept entries oldest first.
 * Times: cntvct_el0 >> 4 (header: counter frequency).
 *   'M' capture-service frame message (handler 0x40f7bcc8) during a C-mode pre-release/burst (sequence flag set and HSFC
 *       sequence state 2 or 3), while the CL/CH 120 fps override is set, or (v2) while a non-C mode (live-view state +0x48
 *       <= 2) runs at rate index 0: a capture state 0xa03bc1ea4, b 1 sequence flag | 2 override | 4 non-C at 120 fps,
 *       c readout mode (live-view state +8; 0xff none); v drive mHz, drive index | index in use (+0x3b4) << 8 | release
 *       mode (+0x48) << 16, message +0x10 (frame time, us), +0x1c, +0x20 (u16) | HSFC sequence state << 16, frame counter
 *   'D' (v2) sensor-drive request (0x41162ed8 -> rate function 0x41174864, hook at 0x41162f70): a drive kind, b rate index,
 *       c request +0 (type); v rate result (mHz), request +4, request +0x28, request +0x2c (fps), request +0x10 (u8) |
 *       request +0x24 (u8) << 8 | readout mode << 16 | capture state << 24, caller of 0x41162ed8 (low 32 bits)
 *   'E' (v3) module event: a handler (0 CaptureStateControlService 0x40fa884c, 1 ContinuousReleaseControl 0x40f95374),
 *       b event >> 16 & 0xff, c capture state; v event id, data +0, +4, +8, +0xc (data = x1 when it is a RAM/code
 *       address, else 0), repeat count (the same event again at the same handler within 100 ms only counts)
 *   'W' (v3) still-image writer call through the pre-capture hook at 0x40ea3638 (all files of the writer 0x40ea340c):
 *       a op, b mode, c status; v J+0 (file id), M+0x2508 (shot), call time (us), M+0x294 (format), J+4 (u8) | capture
 *       state << 8 | release mode (live-view state +0x48) << 16, M (low 32 bits)
 *   'S' photo-frame selector (C modes, one per sensor frame of a sequence): a rate index, b release mode, c 0 photo /
 *       1 not a photo / 2 HN35 no room; v drive mHz, frame counter, sequence state, pending photos, free frames, image area
 *   'R' live-view rate decision, only when it differs from the previous one: a stock result, b result used, c release
 *       mode; v drive mHz, state word 0xa03bb9c60, index in use (+0x3b4), +0x44, sequence flag | override << 8 | +0x388 << 16,
 *       decisions since the previous 'R'
 * v8 (03.12.l4, CH still cycle research, C20_CH_STEP2.md section 19) = v7 without the snapshot (ring ~6,100 entries;
 *   no Z8SNAPnn.BIN) and with the chain that ends in event 0x040d0017 logged:
 *   'E' handlers 2 CL/CH module 0x40f6bf64 (0x0411xxxx front-end events) and 3 front end 0x4102d484 (0x0419xxxx still
 *       module events and others), only in capture state 9, the same event within 2 ms counted only;
 *   'F' still-capture task 0x40f43a84 (event-flag object 0xa03bba448; bit 5 -> event 0x04190005), capture state 9 only:
 *       a capture state; v flag bits, 0xa03bba638, 0xa03bbae4c, x1 (low 32 bits, not read), drive mHz
 *   'J' CaptureService join 0x40f7d150 (bits word 0xa03bc49f4; a finished request 0x400000..0x2000000 posts 0x40f8e904
 *       -> 0x040d0017), every call through one stub per call site: a site 0..13, b busy 0xa03bc433e, c pending
 *       0xa03bc4360; v bits passed, word before, word after, sticky 0xa03bc4818 | 0xa03bc4819 << 8 | capture state << 16,
 *       front-end last frame time 0xa03e22940 (low 32 bits)
 *   header ver 8; RL_D holds 4 recent events for each of the handlers 0..3.
 * v7 (03.12.l3) = v6 with one 0x17100-byte snapshot per save, taken at the first CH per-photo drive request: the
 *   capture-sequence / drive control (0xa03bb9000+0x4000), capture service (0xa03bc0000+0x9000) and front-end
 *   (0xa03e17000+0x2000, 0xa03e1b000+0x8000) globals, plus the still flags and the rate hook's raw live-view pointer;
 *   the ring keeps 3,178 entries; header ver 7.
 * v6 (03.12.l2) = v5 with main RAM accepted up to 0xb00000000 (live-view pointer, block 0x5C when the descriptor's
 *   pointer equals the driver's); header ver 6.
 * v5 (03.12.l1, C20 / CH readout research step 2; C20_CH_STEP2.md):
 *   ARMED ONLY AFTER A HALF-PRESS. Every entry point below returns at once until CaptureStateControlService reports
 *   half-press on (0x0408001a) in the current power-on session; a restart is detected by the counter running backwards
 *   (the log RAM survives a power cycle), and the log disarms 300 s after the last half-press. At start-up the hooks
 *   only read the control block and return (z5 wrote its log there at start-up as well).
 *   'A' armed: a 1, b restarts seen; v arms, snapshot mask, restarts
 *   'X' snapshot taken (Z8SNAPnn.BIN slot): a slot, b drive kind, c rate index; v request type, caller, capture state,
 *       readout mode (live-view +8), reason (1 first request after arming, 2 CH per-photo request, 3 first kind change),
 *       snapshot sequence number
 *   Live-view state pointer: the rate hook's x19 (fixes v3's null pointer).
 *   Files at the save: Z8RATEnn.BIN (as v3, header ver 5), Z8SNAPnn.BIN (control block + 6 snapshot slots of the
 *   sensor driver's state) and once per power-on session Z8ADJ5C.BIN (adjustment-data block 0x5C: the sensor timing
 *   records; per-camera factory data, keep it local). */
#define OPEN ((int (*)(const char *, u32, u32))0x402daa4cul)
#define CLOSE ((int (*)(int))0x402daaacul)
#define WRITE ((int (*)(int, u64, u32, u32 *))0x402dabb8ul)
#define ALLOC ((void *(*)(u32, u32))0x40d2c408ul)
#define FREE ((void (*)(void *))0x40d2c448ul)
#define CLEAN ((void (*)(const void *, u32))0x40d2b8b8ul)
#define R16(a) (*(volatile const u16 *)(u64)(a))
#define G_SEQFLAG 0xa03bb9c80ul    /* high-speed sequence flag (HSFC sequence state 1, 2 or 3) */
#define G_LV120 0xa03bb7eccul      /* 120 fps override of CL/CH bursts */
#define G_LVWORD 0xa03bb9c60ul
#define DRIVE 0xa03bbb590ul        /* sensor drive record: +0 mHz, +0x3c rate index */
#define G_CAPSTATE 0xa03bc1ea4ul
#define G_SEQSTATE 0xa03bc2ab0ul
#define G_FRAMES 0xa03bc2cdcul     /* HSFC sensor-frame counter */
#define G_LVCTX 0xa03bc2b88ul      /* [..]+0x9e0 = live-view state; else [0xa03bc2b90] (as 0x40f7bcc8 reads it) */
#define G_LVCTX2 0xa03bc2b90ul
#define PENDING 0xa03bc5fe8ul      /* photos captured, not yet submitted */
#define FREE_ALL 0xa0292bb90ul     /* min(buffer, card) free frames */
#define G_AREA 0xa03b98570ul       /* shooting settings mirror; +0x3cc photo image area */
/* v5 */
#define EV_HALF_ON 0x0408001au     /* CaptureStateControlService: half-press on */
#define EV_PHOTO_DONE 0x040d0017u  /* CaptureStateControlService: one per still of a burst (z5) */
#define ARM_TICKS 450000000u       /* 300 s at 24 MHz >> 4 */
#define CALL_PHOTO_A 0x40f5f264u   /* return addresses of CH's two per-photo drive requests (z5 log) */
#define CALL_PHOTO_B 0x40f5b990u
/* v7 (l3): one snapshot of the capture / front-end / control globals at the first CH photo request (CH interval
 * search, C20_CH_STEP2.md section 12). All four ranges are main-program globals (data/bss, contiguous with the areas
 * l1/l2 read); they are only read. */
#define SR1 0xa03bb9000ul          /* capture-sequence + drive control: param block 0xa03bba638, flags 0xa03bba7e8 and */
#define SR1_SZ 0x4000u             /*   0xa03bbb9b8, drive record 0xa03bbb590, request 0xa03bbb660, state 0xa03bbb93c */
#define SR2 0xa03bc0000ul          /* capture service (capture state 0xa03bc1ea4, sequence 0xa03bc2ab0, flag 0xa03bc2b84) */
#define SR2_SZ 0x9000u
#define SR3 0xa03e17000ul          /* front end, part A */
#define SR3_SZ 0x2000u
#define SR4 0xa03e1b000ul          /* front end, part B (continuous-capture state 0xa03e1c018..0xa03e1c070) */
#define SR4_SZ 0x8000u
#define G_STILL_A 0xa03bbb9b8ul    /* still request +0x22 source (type 4 when set) */
#define G_STILL_B 0xa03bba7e8ul    /* still request +0x23 source */
#define LV_SZ 0x400u
#define ADJ_DESC 0xa0291c948ul     /* adjustment-data descriptors, 0x30 each: +0 id, +0x10 data, +0x18 size, +0x24 area */
#define ADJ_AREA 0xa0291dab8ul     /* adjustment-data areas, 0x28 each */
#define ADJ_ID 0x5cu
#define ADJ_MAX 0x400000u
#define DRV_TPTR 0xa0496f6a0ul     /* the driver's pointer to block 0x5C */
/* v8 (l4): CaptureService join and still-capture task state, only read */
#define J_BITS 0xa03bc49f4ul       /* join bits word (0x40f7d150) */
#define J_BUSY 0xa03bc433eul       /* job in progress (0x40f8db14 sets, the finisher path clears) */
#define J_PEND 0xa03bc4360ul       /* a job waits in the pending slot 0xa03bc4340 */
#define J_STICKY 0xa03bc4818ul     /* +0 bit 1 arrived, +1 bit 0x400 arrived (cleared by the finisher 0x40f8e904) */
#define FE_LASTFRAME 0xa03e22940ul /* front end: last frame time (the photo timer's deadline base) */
#define ST_PARAM 0xa03bba638ul     /* still task: state selector read at 0x40f43b04 */
#define ST_WORD 0xa03bbae4cul      /* still task: word tested before event 0x04190005 (0x40f46168) */
#define EV_HANDLERS 4u
typedef struct { u32 t; u8 kind, a, b, c; u32 v[6]; } rl_e;
typedef struct { u32 magic, count, saves, cap, last_sig, calls, freq, ver; u64 t0; u32 ev_rr[4], pad[2]; } rl_h;   /* 64 bytes */
typedef struct { u32 ev, idx, t, pad; } rl_d;   /* v3: recent events per handler (4 each), after the entries */
typedef struct {                                 /* v5 control block (0x100 bytes reserved) */
    u32 magic, armed, arm_t, last_t, restarts, arms, expired, adj_done;
    u32 snaps, snap_seq, prev_kind, photo_slots, adj_size, adj_status, pad0, pad1;
    u64 lv, adj_ptr, drv_tptr, lv_raw;              /* v7: lv_raw = the rate hook's x19 as passed (never read) */
} rl_c;
#define RL_AT ALIAS(0x40A20000ul)
#define RL_SIZE 0x30000u
#define SNAP_N 0u                                    /* v8: no snapshot (the l3 interval search is done) */
#define SNAP_SZ 0x17100u                             /* 0x100 meta + SR1..SR4 */
#define SNAP_OFF (RL_SIZE - SNAP_N * SNAP_SZ)
#define CTL_OFF (SNAP_OFF - 0x100u)
#define RL ((volatile rl_h *)RL_AT)
#define RL_E ((volatile rl_e *)(RL_AT + 64u))
#define RL_CAP ((CTL_OFF - 64u - EV_HANDLERS * 4u * 16u) / 32u)
#define RL_D ((volatile rl_d *)(RL_AT + 64u + RL_CAP * 32u))
#define CTL ((volatile rl_c *)(RL_AT + CTL_OFF))
#define SNAP(i) (RL_AT + SNAP_OFF + (u64)(i) * SNAP_SZ)
#define RL_MAGIC 0x31544152u        /* 'RAT1' */
#define CTL_MAGIC 0x5443314cu       /* 'L1CT' */
#define SNAP_MAGIC 0x31504e53u      /* 'SNP1' */
#define ADJ_MAGIC 0x354a4441u       /* 'ADJ5' */
static u32 rl_t(void) { return (u32)(cnt() >> 4); }
/* v6 (l2): main RAM up to 4 GB; l1 used 0xa10000000, which rejected the live-view state and block 0x5C (0xa155d78c0).
 * A pointer passing this check is used only when the stock code itself uses it (rate hook's x19, driver's pointer). */
#define RAM_HI 0xb00000000ul
static int ram_ok(u64 a, u64 n) { return a >= 0xa00000000ul && a + n <= RAM_HI && a + n > a; }
static void rl_init(void) {
    if (RL->magic == RL_MAGIC) return;
    RL->count = 0; RL->saves = 0; RL->cap = RL_CAP; RL->last_sig = 0xffffffffu; RL->calls = 0;
    RL->freq = (u32)cntfrq(); RL->ver = (RATE_LOG && STILL_LOG) ? 13 : 11; for (u32 k = 0; k < EV_HANDLERS * 4u; k++) RL_D[k].ev = 0xffffffffu;
    RL->t0 = cnt() >> 4; RL->magic = RL_MAGIC;
}
/* 1 only while armed in this power-on session; at start-up (not armed) it reads the control block and returns 0. */
static int active(void) {
    volatile rl_c *C = CTL; u32 now;
    if (C->magic != CTL_MAGIC || !C->armed || RL->magic != RL_MAGIC) return 0;
    now = rl_t();
    if (now < C->last_t) { C->armed = 0; C->restarts++; C->adj_done = 0; C->lv = 0; return 0; }   /* new session */
    if (now - C->arm_t > ARM_TICKS) { C->armed = 0; C->expired++; return 0; }
    C->last_t = now;
    return 1;
}
static u32 rl_put(u32 kind, u32 a, u32 b, u32 c, u32 v0, u32 v1, u32 v2, u32 v3, u32 v4, u32 v5) {
    volatile u32 *n = &RL->count; u32 i, tmp, fail; volatile rl_e *e;
    rl_init();
    __asm__ volatile("1:\tldxr %w0, [%3]\n\tadd %w1, %w0, #1\n\tstxr %w2, %w1, [%3]\n\tcbnz %w2, 1b"
                     : "=&r"(i), "=&r"(tmp), "=&r"(fail) : "r"(n) : "memory");
    e = RL_E + i % RL_CAP; e->t = rl_t(); e->kind = (u8)kind; e->a = (u8)a; e->b = (u8)b; e->c = (u8)c;
    e->v[0] = v0; e->v[1] = v1; e->v[2] = v2; e->v[3] = v3; e->v[4] = v4; e->v[5] = v5;
    return i % RL_CAP;
}
static void snap_clear(void) {
    volatile rl_c *C = CTL;
    for (u32 k = 0; k < SNAP_N; k++) *(volatile u32 *)SNAP(k) = 0;
    C->snaps = 0; C->photo_slots = 0; C->prev_kind = 0xffffffffu;
}
static void arm(void) {
    volatile rl_c *C = CTL; u32 now = rl_t();
    rl_init();
    if (C->magic != CTL_MAGIC) {
        for (u32 k = 0; k < sizeof(rl_c) / 4; k++) ((volatile u32 *)C)[k] = 0;
        snap_clear(); C->magic = CTL_MAGIC;
    } else if (C->armed && now < C->last_t) { C->restarts++; C->adj_done = 0; C->lv = 0; }
    C->armed = 1; C->arm_t = now; C->last_t = now; C->arms++;
    rl_put('A', 1, C->restarts, 0, C->arms, C->snaps, C->restarts, 0, 0, 0);
}
static u64 lv_state(void) {
    u64 lv = CTL->magic == CTL_MAGIC ? CTL->lv : 0;
    if (lv) return lv;
    lv = R64(G_LVCTX); if (!lv) lv = R64(G_LVCTX2); return lv ? R64(lv + 0x9e0) : 0;
}
static void copy64(u64 dst, u64 src, u32 n) {
    for (u32 k = 0; k < n; k += 8u) *(volatile u64 *)(dst + k) = *(volatile const u64 *)(src + k);
}
static void snap_take(u32 slot, u32 reason, u32 kind, u32 idx, u32 type, u32 caller) {
    volatile rl_c *C = CTL; u64 s = SNAP(slot), lv = lv_state(); volatile u32 *m = (volatile u32 *)s;
    if (lv && !ram_ok(lv, LV_SZ)) lv = 0;
    m[0] = 0;
    copy64(s + 0x100u, SR1, SR1_SZ);
    copy64(s + 0x100u + SR1_SZ, SR2, SR2_SZ);
    copy64(s + 0x100u + SR1_SZ + SR2_SZ, SR3, SR3_SZ);
    copy64(s + 0x100u + SR1_SZ + SR2_SZ + SR3_SZ, SR4, SR4_SZ);
    m[1] = slot; m[2] = ++C->snap_seq; m[3] = rl_t(); m[4] = kind; m[5] = idx; m[6] = type; m[7] = caller;
    m[8] = R32(G_CAPSTATE); m[9] = R32(G_SEQSTATE); m[10] = lv ? R32(lv + 8) : 0xffu; m[11] = lv ? R32(lv + 0x48) : 0xffu;
    m[12] = (u32)lv; m[13] = (u32)(lv >> 32); m[14] = reason; m[15] = R8(G_SEQFLAG);
    m[16] = R8(G_STILL_A); m[17] = R32(G_STILL_B); m[18] = (u32)C->lv_raw; m[19] = (u32)(C->lv_raw >> 32);
    m[20] = R32(DRIVE); m[21] = R32(DRIVE + 0x3c);
    m[0] = SNAP_MAGIC;
    C->snaps |= 1u << slot;
    rl_put('X', slot, kind, idx, type, caller, m[8], m[10], reason, m[2]);
}
/* v10 (03.12.h3): 'C' whenever the shutter lines, MAIN's copy of the EX contacts or CSC's own line copies change,
 * checked at every sensor frame message (rl_msg) and every CSC event (rl_event) while armed: a source (1 frame, 0 CSC),
 * b new signature, c old signature (bit 0 line half, 1 line full, 2 line request bit 12, 3 EX half, 4 EX full, 5 CSC
 * half copy 0xa03bd055c, 6 CSC full copy 0xa03bd0560); v0 line register 0x0d15100c, v1 EX copy word 0xa0320169c, v2 CSC
 * half copy, v3 CSC full copy, v4 capture state, v5 frame counter. Measures, on the camera, how long after a line edge
 * the EX report (and CSC's copy) follows: the wait the HN42 false-release filter needs. Reads only. */
#define LINE_REG 0x0d15100cul
#define SW_COPY 0xa0320169cul
#define CSC_HALF 0xa03bd055cul
#define CSC_FULL 0xa03bd0560ul
#define CSC_PIN_HALF 0xa03bd0500ul
#define CSC_PIN_FULL 0xa03bd0504ul
static void line_sample(u32 src) {
    volatile rl_c *C = CTL;
    u32 line = R32(LINE_REG), sw = R32(SW_COPY), hc = R32(CSC_HALF), fc = R32(CSC_FULL);
    u32 sig = (line >> 4 & 1u) | (line >> 5 & 1u) << 1 | (line >> 12 & 1u) << 2 | (sw >> 31 & 1u) << 3 |
              (sw >> 30 & 1u) << 4 | (hc & 1u) << 5 | (fc & 1u) << 6;
    if (sig == (C->pad1 & 0xffu) && (C->pad1 >> 8) == 0x5aU) return;
    rl_put('C', src, sig, C->pad1 & 0xffu, line, sw, hc, fc, R32(G_CAPSTATE), R32(G_FRAMES));
    C->pad1 = sig | 0x5a00u;
}
__attribute__((used)) void rl_frame(u64 index, u32 mode, u32 r) {
    if (!active()) return;
    rl_put('S', (u32)index, mode, r, R32(DRIVE), R32(G_FRAMES), R32(G_SEQSTATE), R32(PENDING), R32(FREE_ALL),
           R32(G_AREA + 0x3cc));
}
__attribute__((used)) void rl_rate(u64 st, u32 stock, u32 r) {
    if (!active()) return;
    CTL->lv_raw = st;
    if (ram_ok(st, LV_SZ)) CTL->lv = st;
    u32 mode = R32(st + 0x48), w = R32(G_LVWORD), cur = R32(st + 0x3b4), p44 = R32(st + 0x44);
    u32 fl = R8(G_SEQFLAG) | (u32)R8(G_LV120) << 8 | (R32(st + 0x388) & 0xffu) << 16;
    u32 sig = (stock & 0xfu) | (r & 0xfu) << 4 | (mode & 0xfu) << 8 | (w & 0xfu) << 12 | (cur & 0xfu) << 16 |
              (p44 & 0xfu) << 20 | (fl & 1u) << 24 | (fl >> 8 & 1u) << 25 | (fl >> 16 & 0xfu) << 26;
    RL->calls++; if (sig == RL->last_sig) return;
    rl_put('R', stock, r, mode, R32(DRIVE), w, cur, p44, fl, RL->calls);
    RL->last_sig = sig; RL->calls = 0;
}
__attribute__((used)) void rl_msg(u64 m) {
    if (!active()) return;
    line_sample(1u);                                        /* v10 (h3) */
    u32 f = (u32)R8(G_SEQFLAG) | (u32)R8(G_LV120) << 1, ro = 0xffu, cur = 0xffu, mode = 0xffu; u64 st = lv_state();
    u32 q = R32(G_SEQSTATE);
    if (st) { ro = R32(st + 8); cur = R32(st + 0x3b4); mode = R32(st + 0x48); if (mode <= 2u && cur == 0u) f |= 4u; }
    if (!m || !((f & 1u && (q == 2u || q == 3u)) || f & 6u)) return;
    rl_put('M', R32(G_CAPSTATE), f, ro, R32(DRIVE), (R32(DRIVE + 0x3c) & 0xffu) | (cur & 0xffu) << 8 | (mode & 0xffu) << 16,
           R32(m + 0x10), R32(m + 0x1c), (u32)R16(m + 0x20) | (q & 0xffffu) << 16, R32(G_FRAMES));
}
__attribute__((used)) void rl_drive(u32 kind, u32 idx, u32 w2, u32 w3, u32 w4, u32 res, u64 req, u64 caller) {
    if (!active()) return;
    volatile rl_c *C = CTL; u64 st = lv_state(); u32 ro = st ? R32(st + 8) : 0xffu, cal = (u32)caller, ty = req ? R32(req) : 0xffu;
    rl_put('D', kind, idx, ty, res, req ? R32(req + 4) : 0, w2, w3,
           (w4 & 0xffu) | (req ? (R32(req + 0x24) & 0xffu) << 8 : 0u) | (ro & 0xffu) << 16 | (R32(G_CAPSTATE) & 0xffu) << 24,
           cal);
    if (SNAP_N && !(C->snaps & 1u) && cal == CALL_PHOTO_A) snap_take(0, 2, kind, idx, ty, cal);  /* v7 only (v8: none) */
    C->prev_kind = kind;
}
/* h: 0 CaptureStateControlService, 1 ContinuousReleaseControl, (v8) 2 CL/CH module 0x40f6bf64, 3 front end 0x4102d484,
 * 4 still-capture task 0x40f43a84 (ev = its event-flag bits, d = its x1, logged as 'F'). */
/* v9 (03.12.h2, HN42 phase 1). 'L' at every shutter event CaptureStateControlService receives (0x0408001a..0x0408001e,
 * 0x040800d0..0x040800d4): v0 event, v1 the shutter line register 0x0d15100c (bit 4 half, bit 5 full, bit 12 MAIN's
 * release request; the GPIO interrupt dispatcher 0x40c16358 reads it at 0x40c163d4 on every edge), v2 MAIN's copy of the
 * EX switch report 0xa0320169c bytes 0..3 (byte 3 bit 7 = physical half contact, bit 6 = full; follows the EX contacts in
 * the emulator, runs a/d), v3 the CSC hold word 0xa03bc7fb8 (bit 1 AF activation, bit 0 half-press), v4 the key-handler
 * flags 0xa03222c28 (c28 | c29 << 8 | c2a << 16 | c2b << 24), v5 (v10) CSC's line copies 0xa03bd055c | 0xa03bd0560
 * << 8 | pin numbers 0xa03bd0500 << 16 | 0xa03bd0504 << 24 (v9: the capture state). 'G' whenever the hold word changes at
 * any CSC event: v0 event, v1 old, v2 new. Only reads; the line register is the GPIO level register the stock polling
 * code at 0x40c15ca0 reads all the time. */
#define CSC_HOLD 0xa03bc7fb8ul
#define KEY_FLAGS 0xa03222c28ul
static void line_log(u32 ev) {
    volatile rl_c *C = CTL; u32 hold = R32(CSC_HOLD);
    if (hold != C->pad0) { rl_put('G', 0, 0, 0, ev, C->pad0, hold, 0, 0, 0); C->pad0 = hold; }
    if ((ev >= 0x0408001au && ev <= 0x0408001eu) || (ev >= 0x040800d0u && ev <= 0x040800d4u))
        rl_put('L', 0, ev >> 8 & 0xffu, ev & 0xffu, ev, R32(LINE_REG), R32(SW_COPY), hold, R32(KEY_FLAGS),
               (R32(CSC_HALF) & 0xffu) | (R32(CSC_FULL) & 0xffu) << 8 | (R32(CSC_PIN_HALF) & 0xffu) << 16 |
               (R32(CSC_PIN_FULL) & 0xffu) << 24);     /* v10: v5 = CSC line copies + pin numbers */
}
#if HN42
static void hn_ev(u32 ev);
#endif
__attribute__((used)) void rl_event(u32 h, u32 ev, u64 d) {
    volatile rl_h *H = RL; u32 i, k, now, win, cap;
    if (h == 0u && ev == EV_HALF_ON) arm();
#if HN42
    if (h == 0u) hn_ev(ev);                                 /* v17.0: the same HN42 step as the everyday wrapper */
#endif
    if (!active()) return;
    if (h == 0u) { line_log(ev); line_sample(0u); }        /* v9 (h2) L/G; v10 (h3) C */
    cap = R32(G_CAPSTATE);
    if (h >= 2u && (cap & 0xffu) != 9u) return;           /* v8 hooks: capture state 9 (CH burst) only */
    if (h == 4u) { rl_put('F', cap, 0, 0, ev, R32(ST_PARAM), R32(ST_WORD), (u32)d, R32(DRIVE), 0); return; }
    h &= 3u; now = rl_t(); win = h >= 2u ? 3000u : 150000u;  /* 2 ms (v8 handlers) / 100 ms */
    for (k = h * 4u; k < h * 4u + 4u; k++) {               /* the same event within the window at this handler: count only */
        volatile rl_d *r = RL_D + k;
        if (r->ev == ev && now - r->t < win && (i = r->idx) < RL_CAP && RL_E[i].kind == 'E' && RL_E[i].a == h &&
            RL_E[i].v[0] == ev) { RL_E[i].v[5]++; r->t = now; return; }
    }
    if (!((d >= 0xa00000000ul && d < 0xa10000000ul) || (d >= 0x40160000ul && d < 0x48000000ul))) d = 0;
    i = rl_put('E', h, ev >> 16, R32(G_CAPSTATE), ev, d ? R32(d) : 0, d ? R32(d + 4) : 0, d ? R32(d + 8) : 0,
               d ? R32(d + 12) : 0, 1);
    k = h * 4u + (H->ev_rr[h]++ & 3u);
    RL_D[k].ev = ev; RL_D[k].idx = i; RL_D[k].t = now;
}
static int addr_ok(u64 a) { return (a >= 0xa00000000ul && a < 0xa10000000ul) || (a >= 0x40160000ul && a < 0x48000000ul); }
__attribute__((used)) void rl_write(u64 J, u32 b, u32 dur) {
    if (!active()) return;
    u64 m = addr_ok(J) ? R64(J + 8) : 0, st = lv_state();
    if (!addr_ok(m)) m = 0;
    rl_put('W', b & 0xffu, b >> 8 & 0xffu, b >> 16 & 0xffu, addr_ok(J) ? R32(J) : 0, m ? R32(m + 0x2508) : 0, dur,
           m ? R32(m + 0x294) : 0, (addr_ok(J) ? R8(J + 4) : 0u) | (R32(G_CAPSTATE) & 0xffu) << 8 | (st ? (R32(st + 0x48) & 0xffu) << 16 : 0u),
           (u32)m);
}
/* Module event handlers, registered with their addresses built at 0x40fa8328/0x40fa8330 (x20) and 0x40fac114 (x0)
 * for CaptureStateControlService, 0x40f9530c/0x40f95318 (x1) for ContinuousReleaseControl (z8nvme/patcher.py): these
 * wrappers log (w0 = event, x1 = data) and continue at the handler with x0..x8 and x18 unchanged. */
/* v8: the same wrapper for the CL/CH module's front-end event handler 0x40f6bf64 (address built at 0x40f6bc1c/0x40f6bc20
 * (x19) and 0x40f6bd18/0x40f6bd1c (x20)), the front end's handler 0x4102d484 (0x4102b7d4, 0x4102d1d4, 0x4102d288 (x0),
 * 0x4102d6a4 (x2)) and the still-capture task's event-flag handler 0x40f43a84 (0x40f43704/0x40f4370c, x1). */
__asm__(".pushsection .text.rlev,\"ax\",%progbits\n"
        ".globl rl_ev_clch\n.type rl_ev_clch,%function\n"
        "rl_ev_clch:\n\tmovz x16, #0xbf64\n\tmovk x16, #0x40f6, lsl #16\n\tmov w17, #2\n\tb 1f\n"
        ".globl rl_ev_fe\n.type rl_ev_fe,%function\n"
        "rl_ev_fe:\n\tmovz x16, #0xd484\n\tmovk x16, #0x4102, lsl #16\n\tmov w17, #3\n\tb 1f\n"
        ".globl rl_ev_still\n.type rl_ev_still,%function\n"
        "rl_ev_still:\n\tmovz x16, #0x3a84\n\tmovk x16, #0x40f4, lsl #16\n\tmov w17, #4\n\tb 1f\n"
        ".globl rl_ev_csc\n.type rl_ev_csc,%function\n"
        "rl_ev_csc:\n\tmovz x16, #0x884c\n\tmovk x16, #0x40fa, lsl #16\n\tmov w17, #0\n\tb 1f\n"
        ".globl rl_ev_crc\n.type rl_ev_crc,%function\n"
        "rl_ev_crc:\n\tmovz x16, #0x5374\n\tmovk x16, #0x40f9, lsl #16\n\tmov w17, #1\n"
        "1:\tstp x29, x30, [sp, #-112]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n\tstp x4, x5, [sp, #48]\n"
        "\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tstr x16, [sp, #96]\n"
        "\tmov x2, x1\n\tmov w1, w0\n\tmov w0, w17\n\tbl rl_event\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tldr x16, [sp, #96]\n\tldp x29, x30, [sp], #112\n\tbr x16\n"
        ".popsection\n");
/* v9 (03.12.h2, HN42 phase 1): the three calls of the key handler 0x40d57b50(ctx 0xa028283f8, event, data): 0x40d53b44
 * (bl; input message code 25/26 pressed, x19 = the message), 0x40d53ca4 (b, tail call; released) and 0x40d54284 (bl,
 * inside 0x40d54254: module event broadcasts 0x0408xxxx; in the emulator every shutter event comes this way) go to
 * kl_key_0/1/2. kl_key calls the stock key handler with x0..x2 as received and returns its result; only while the log
 * is armed it reads the flags before and logs 'K' after: a site, b event & 0xff, c ctx+0x6f5; v0 event, v1 data word
 * 0, v2 result, v3 flags before, v4 flags after (c28 | c29 << 8 | c2a << 16 | c2b << 24), v5 c30 before | c30 after
 * << 8 | message code << 16 | pressed << 24 | (message +0x10 == 1) << 31 (site 0 only). Log only: no event changed. */
#define KEY_HANDLER 0x40d57b50ul
typedef u64 (*keyfn_t)(u64, u64, u64);
__attribute__((used)) u64 kl_key(u64 ctx, u64 ev, u64 data, u32 site, u64 msg) {
    u32 f0, c0, m = 0; u64 r;
    if (!active()) return ((keyfn_t)KEY_HANDLER)(ctx, ev, data);
    f0 = R32(KEY_FLAGS); c0 = R8(KEY_FLAGS + 8u);
    r = ((keyfn_t)KEY_HANDLER)(ctx, ev, data);
    if (site == 0u && ram_ok(msg, 0x18))
        m = (R32(msg) & 0xffu) << 16 | (R32(msg + 8) & 0x7fu) << 24 | (R32(msg + 0x10) == 1u ? 0x80000000u : 0u);
    rl_put('K', site, (u32)ev & 0xffu, ram_ok(ctx + 0x6f5, 1) ? R8(ctx + 0x6f5) : 0xffu, (u32)ev,
           ram_ok(data, 4) ? R32(data) : 0xffffffffu, (u32)r, f0, R32(KEY_FLAGS), c0 | (u32)R8(KEY_FLAGS + 8u) << 8 | m);
    return r;
}
__asm__(".pushsection .text.klkey,\"ax\",%progbits\n"
        ".globl kl_key_0\nkl_key_0:\n\tmov w3, #0\n\tmov x4, x19\n\tb kl_common\n"
        ".globl kl_key_1\nkl_key_1:\n\tmov w3, #1\n\tmov x4, xzr\n\tb kl_common\n"
        ".globl kl_key_2\nkl_key_2:\n\tmov w3, #2\n\tmov x4, xzr\n\tb kl_common\n"
        "kl_common:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl kl_key\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".popsection\n");
/* 0x41162ed8 (sensor-drive request) calls the rate function at 0x41162f70 (bl 0x41174864: w0 kind, w1 rate index,
 * w2/w3 request +0x28/+0x2c, w4 request +0x10, x5 out; x19 = request; its caller's lr at [sp + 0x48]). */
__asm__(".pushsection .text.rldrive,\"ax\",%progbits\n"
        ".globl rl_drive_entry\n.type rl_drive_entry,%function\n"
        "rl_drive_entry:\n\tldr x6, [sp, #0x48]\n\tstp x29, x30, [sp, #-96]!\n\tstp x19, x20, [sp, #16]\n"
        "\tstp x18, x6, [sp, #32]\n\tstp x0, x1, [sp, #48]\n\tstp x2, x3, [sp, #64]\n\tstr x4, [sp, #80]\n"
        "\tmovz x16, #0x4864\n\tmovk x16, #0x4117, lsl #16\n\tblr x16\n\tmov w20, w0\n"
        "\tldp x0, x1, [sp, #48]\n\tldp x2, x3, [sp, #64]\n\tldr x4, [sp, #80]\n\tldr x7, [sp, #40]\n"
        "\tmov w5, w20\n\tmov x6, x19\n\tbl rl_drive\n\tmov w0, w20\n"
        "\tldp x19, x20, [sp, #16]\n\tldr x18, [sp, #32]\n\tldp x29, x30, [sp], #96\n\tret\n"
        ".popsection\n");
static void set_name(char *p, const char *name, u64 drive, u32 num) {
    for (u32 k = 0; k < 16; k++) p[k] = name[k];
    p[0] = (char)drive;
    if (num < 100u) { p[9] = (char)('0' + num / 10u); p[10] = (char)('0' + num % 10u); }
}
/* Z8SNAPnn.BIN: the control block (0x100) and all snapshot slots (6 x 0x4400; a slot is valid when it starts 'SNP1'). */
static void snap_save(u64 drive, u32 num) {
    volatile rl_c *C = CTL; char p[16]; int fd; u64 *raw, *b; u32 bytes = 0x100u + SNAP_N * SNAP_SZ, w = 0;
    if (C->magic != CTL_MAGIC || !C->snaps) return;
    raw = (u64 *)ALLOC(bytes + 63u, 0); if (!raw) return;
    b = (u64 *)(((u64)raw + 63) & ~63ul);
    copy64((u64)b, (u64)C, 0x100u);
    copy64((u64)b + 0x100u, SNAP(0), SNAP_N * SNAP_SZ);
    set_name(p, "A:\\Z8SNAP00.BIN", drive, num);
    fd = OPEN(p, 0x301, 0x20);
    if (fd >= 0) { CLEAN(b, bytes); WRITE(fd, (u64)b, bytes, &w); CLOSE(fd); }
    FREE(raw);
    snap_clear();
}
/* Z8ADJ5C.BIN, once per power-on session: a 0x2000 header ('ADJ5', version, block id, size, data address, the driver's
 * pointer, then the descriptor table 0x5d x 0x30 at +0x100 and 64 area records x 0x28 at +0x1300), then the block. */
static void adj_save(u64 drive) {
    volatile rl_c *C = CTL; char p[16]; int fd; u8 *raw; u64 b, d = ADJ_DESC + ADJ_ID * 0x30ul, src, q; u32 n, off, ch, w = 0;
    if (C->magic != CTL_MAGIC || C->adj_done) return;
    C->adj_done = 1; C->adj_status = 1;
    if (R32(d) != ADJ_ID) return;
    src = R64(d + 0x10); n = R32(d + 0x18); q = R64(DRV_TPTR);
    C->adj_ptr = src; C->adj_size = n; C->drv_tptr = q; C->adj_status = 2;
    if (!n || n > ADJ_MAX || (n & 7u)) return;
    /* v6: read only when the descriptor's pointer equals the driver's own pointer (the driver reads through it every
     * frame) and it lies in main RAM; otherwise both are recorded and nothing is read (status 4). */
    if (!q || q != src || !ram_ok(q, n)) { C->adj_status = 4; return; }
    raw = (u8 *)ALLOC(0x10000u + 63u, 0); if (!raw) return;
    b = ((u64)raw + 63) & ~63ul;
    for (off = 0; off < 0x2000u; off += 8u) *(volatile u64 *)(b + off) = 0;
    ((volatile u32 *)b)[0] = ADJ_MAGIC; ((volatile u32 *)b)[1] = 1; ((volatile u32 *)b)[2] = ADJ_ID; ((volatile u32 *)b)[3] = n;
    ((volatile u64 *)b)[2] = src; ((volatile u64 *)b)[3] = C->drv_tptr; ((volatile u64 *)b)[4] = d;
    copy64(b + 0x100u, ADJ_DESC, 0x5du * 0x30u);
    copy64(b + 0x1300u, ADJ_AREA, 64u * 0x28u);
    set_name(p, "A:\\Z8ADJ5C.BIN\0", drive, 100u);
    fd = OPEN(p, 0x301, 0x20);
    if (fd >= 0) {
        CLEAN((const void *)b, 0x2000u); WRITE(fd, b, 0x2000u, &w);
        for (off = 0; off < n; off += ch) {
            ch = n - off > 0x10000u ? 0x10000u : n - off;
            copy64(b, src + off, ch);
            CLEAN((const void *)b, ch); WRITE(fd, b, ch, &w);
        }
        CLOSE(fd); C->adj_status = 3;
    }
    FREE(raw);
}
__attribute__((used)) void rl_save(u64 drive) {
    volatile rl_h *h = RL; char p[16]; int fd; u64 *raw, *b; u32 c, n, k, j, bytes, num, w = 0;
    if (drive < 'A' || drive > 'B' || h->magic != RL_MAGIC) return;
    num = h->saves % 100u;
    if (h->count) {
        c = h->count; n = c > RL_CAP ? RL_CAP : c;
        bytes = 64u + n * 32u;
        raw = (u64 *)ALLOC(bytes + 63u, 0);
        if (raw) {
            b = (u64 *)(((u64)raw + 63) & ~63ul);
            for (k = 0; k < 8u; k++) b[k] = ((volatile const u64 *)RL_AT)[k];
            for (j = 0; j < n; j++) {                                                /* oldest first */
                volatile const u64 *e = (volatile const u64 *)(RL_E + (c > RL_CAP ? (c + j) % RL_CAP : j));
                for (k = 0; k < 4u; k++) b[8u + j * 4u + k] = e[k];
            }
            ((u32 *)b)[1] = c;
            set_name(p, "A:\\Z8RATE00.BIN", drive, num);
            fd = OPEN(p, 0x301, 0x20);                                               /* write, create, truncate */
            if (fd >= 0) { CLEAN(b, bytes); WRITE(fd, (u64)b, bytes, &w); CLOSE(fd); }
            FREE(raw);
        }
        h->saves++; h->count = 0; h->last_sig = 0xffffffffu; h->calls = 0;
        for (k = 0; k < EV_HANDLERS * 4u; k++) RL_D[k].ev = 0xffffffffu;
    }
    snap_save(drive, num);
    adj_save(drive);
}
/* The frame message handler 0x40f7bcc8 is posted (0x40f70320) with its address built at 0x40f6d838 and 0x40f6df54
 * (movz/movk x0, z8nvme/patcher.py); this wrapper logs and continues there with x0..x8 and x18 unchanged. */
__asm__(".pushsection .text.rlmsg,\"ax\",%progbits\n"
        ".globl rl_frame_msg\n.type rl_frame_msg,%function\n"
        "rl_frame_msg:\n\tstp x29, x30, [sp, #-112]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n"
        "\tstp x4, x5, [sp, #48]\n\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tbl rl_msg\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tldp x29, x30, [sp], #112\n"
        "\tmovz x16, #0xbcc8\n\tmovk x16, #0x40f7, lsl #16\n\tbr x16\n"
        ".popsection\n");
#endif

#if RATE_LOG && STILL_LOG
/* v12 (03.12.t2, CH20_TIMING.md 9.7): where the CH still's ~38 ms go. Each hooked call site of the sensor-drive task's
 * still block (event bit 31 of 0x40f54398; runs only during a still, never at start-up) goes to a stub (w17 = site,
 * x16 = stock target, 0 = the site's own blr x8): 'T' entry (b 0), the stock call with x0..x8 and x18 as received, 'T'
 * exit (b 1), its x0 returned. Site 8 is CaptureService's join bit 1 at 0x40f6f7b4 (l4's site 1, the arrival of the
 * front end's 0x0411000f, the CH job's last condition). Logged only while the log is armed.
 * 'T': a site, b 0 entry / 1 exit, c drive state 0xa03bbb93c; v0 us now (cntpct / 24 = the drive's own clock
 * 0x40c7c778), v1 t_base 0xa03bbbba0, v2 deadline 0xa03bbbbf8, v3 duration 0xa03bbbb80, v4 x0 at entry / return value
 * at exit, v5 delay byte 0xa03bbb9d4 | [0xa03bbba4c] << 8 | request kind [0xa03bbb9c0] << 16 | capture state << 24.
 * Site 8: v1..v4 = the 32-byte front-end record CaptureService copied to 0xa03bc26b8 (low words of its 4 qwords),
 * v5 = t_base. Sites: 9 0x40f57fcc first post (start), 0 0x40f58068 wait 0x1000000, 1 0x40f580fc wait 0x100000,
 * 3 0x40f5814c DELAY, 2 0x40f58180 wait flag 2, 4 0x40f581a4 driver still end, 5 0x40f581a8 0x40f5b2a0, 6 0x40f581e0
 * pin switch 0x40f5b228, 7 0x40f581fc post "still finished" (event bit 31 = S's still; t2 showed CH never runs it).
 * v13 (03.12.t3): CH's still path = the drive task's event bit 16 handler 0x40f5673c..0x40f56bbc (CH20_TIMING.md 9.7):
 * branch A (selector [0xa03bbb9c4] <= 1): 10 0x40f567a8 t_base := now, 11 0x40f567d4 DELAY(1), 12 0x40f569a4 driver still
 * start 0x41158598, 13 0x40f569a8 0x40f5b2a0, 14 0x40f56a0c post +2, 15 0x40f56a30 wait 0x100000 (timeout = duration ms),
 * 16 0x40f56acc DELAY(duration), 17 0x40f56ae4 wait flag 2, 18 0x40f56ae8 driver still end, 19 0x40f56aec 0x40f5b2a0;
 * branch B (selector 2): 20 0x40f56874 0x40f602d8, 21 0x40f56934 post +1, 22 0x40f5694c t_base := now, 23 0x40f5699c
 * DELAY(duration), 24 0x40f56b14 wait flag 2, 25 0x40f56b18 driver still end, 30 0x40f56b1c 0x40f5b2a0, 26 0x40f56b50
 * post +0x7d (exposure end); common: 27 0x40f56b54 0x40f64c08, 28 0x40f56b8c pin switch, 29 0x40f56bb8 post still
 * finished. v5 byte 1 = the selector (t2: [0xa03bbba4c]). */
#define DRV_TBASE 0xa03bbbba0ul
#define DRV_DEADLINE 0xa03bbbbf8ul
#define DRV_DUR 0xa03bbbb80ul
#define DRV_STATE 0xa03bbb93cul
#define DRV_DELAYB 0xa03bbb9d4ul
#define DRV_KIND 0xa03bbb9c0ul
#define DRV_SEL 0xa03bbb9c4ul       /* bit-16 path selector: <= 1 branch A, 2 branch B */
#define CLCH_REC 0xa03bc26b8ul
static inline u64 us_now(void) { u64 v; __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v) :: "memory"); return v / 24u; }
__attribute__((used)) void rl_tlog(u32 site, u32 phase, u64 arg) {
    u32 us;
    if (!active()) return;
    us = (u32)us_now();
    if (site == 8u) {
        rl_put('T', site, phase, R32(DRV_STATE) & 0xffu, us, R32(CLCH_REC), R32(CLCH_REC + 8u), R32(CLCH_REC + 0x10u),
               R32(CLCH_REC + 0x18u), (u32)R64(DRV_TBASE));
        return;
    }
    rl_put('T', site, phase, R32(DRV_STATE) & 0xffu, us, (u32)R64(DRV_TBASE), (u32)R64(DRV_DEADLINE), R32(DRV_DUR),
           (u32)arg, R8(DRV_DELAYB) | (R32(DRV_SEL) & 0xffu) << 8 | (R32(DRV_KIND) & 0xffu) << 16 |
           (R32(G_CAPSTATE) & 0xffu) << 24);
}
__asm__(".pushsection .text.rltk,\"ax\",%progbits\n"
        ".globl rl_tk_0\nrl_tk_0:\n\tmovz x16, #0xabe4\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #0\n\tb rl_tk\n"
        ".globl rl_tk_1\nrl_tk_1:\n\tmovz x16, #0xabe4\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #1\n\tb rl_tk\n"
        ".globl rl_tk_2\nrl_tk_2:\n\tmovz x16, #0xabe4\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #2\n\tb rl_tk\n"
        ".globl rl_tk_3\nrl_tk_3:\n\tmovz x16, #0xd654\n\tmovk x16, #0x40d2, lsl #16\n\tmov w17, #3\n\tb rl_tk\n"
        ".globl rl_tk_4\nrl_tk_4:\n\tmovz x16, #0x8648\n\tmovk x16, #0x4115, lsl #16\n\tmov w17, #4\n\tb rl_tk\n"
        ".globl rl_tk_5\nrl_tk_5:\n\tmovz x16, #0xb2a0\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #5\n\tb rl_tk\n"
        ".globl rl_tk_6\nrl_tk_6:\n\tmovz x16, #0xb228\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #6\n\tb rl_tk\n"
        ".globl rl_tk_7\nrl_tk_7:\n\tmov x16, xzr\n\tmov w17, #7\n\tb rl_tk\n"
        ".globl rl_tk_8\nrl_tk_8:\n\tmovz x16, #0xd150\n\tmovk x16, #0x40f7, lsl #16\n\tmov w17, #8\n\tb rl_tk\n"
        ".globl rl_tk_9\nrl_tk_9:\n\tmov x16, xzr\n\tmov w17, #9\n\tb rl_tk\n"
        ".globl rl_tk_10\nrl_tk_10:\n\tmovz x16, #0xc778\n\tmovk x16, #0x40c7, lsl #16\n\tmov w17, #10\n\tb rl_tk\n"
        ".globl rl_tk_11\nrl_tk_11:\n\tmovz x16, #0xd654\n\tmovk x16, #0x40d2, lsl #16\n\tmov w17, #11\n\tb rl_tk\n"
        ".globl rl_tk_12\nrl_tk_12:\n\tmovz x16, #0x8598\n\tmovk x16, #0x4115, lsl #16\n\tmov w17, #12\n\tb rl_tk\n"
        ".globl rl_tk_13\nrl_tk_13:\n\tmovz x16, #0xb2a0\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #13\n\tb rl_tk\n"
        ".globl rl_tk_14\nrl_tk_14:\n\tmov x16, xzr\n\tmov w17, #14\n\tb rl_tk\n"
        ".globl rl_tk_15\nrl_tk_15:\n\tmovz x16, #0xabe4\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #15\n\tb rl_tk\n"
        ".globl rl_tk_16\nrl_tk_16:\n\tmovz x16, #0xd654\n\tmovk x16, #0x40d2, lsl #16\n\tmov w17, #16\n\tb rl_tk\n"
        ".globl rl_tk_17\nrl_tk_17:\n\tmovz x16, #0xabe4\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #17\n\tb rl_tk\n"
        ".globl rl_tk_18\nrl_tk_18:\n\tmovz x16, #0x8648\n\tmovk x16, #0x4115, lsl #16\n\tmov w17, #18\n\tb rl_tk\n"
        ".globl rl_tk_19\nrl_tk_19:\n\tmovz x16, #0xb2a0\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #19\n\tb rl_tk\n"
        ".globl rl_tk_20\nrl_tk_20:\n\tmovz x16, #0x2d8\n\tmovk x16, #0x40f6, lsl #16\n\tmov w17, #20\n\tb rl_tk\n"
        ".globl rl_tk_21\nrl_tk_21:\n\tmov x16, xzr\n\tmov w17, #21\n\tb rl_tk\n"
        ".globl rl_tk_22\nrl_tk_22:\n\tmovz x16, #0xc778\n\tmovk x16, #0x40c7, lsl #16\n\tmov w17, #22\n\tb rl_tk\n"
        ".globl rl_tk_23\nrl_tk_23:\n\tmovz x16, #0xd654\n\tmovk x16, #0x40d2, lsl #16\n\tmov w17, #23\n\tb rl_tk\n"
        ".globl rl_tk_24\nrl_tk_24:\n\tmovz x16, #0xabe4\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #24\n\tb rl_tk\n"
        ".globl rl_tk_25\nrl_tk_25:\n\tmovz x16, #0x8648\n\tmovk x16, #0x4115, lsl #16\n\tmov w17, #25\n\tb rl_tk\n"
        ".globl rl_tk_26\nrl_tk_26:\n\tmov x16, xzr\n\tmov w17, #26\n\tb rl_tk\n"
        ".globl rl_tk_27\nrl_tk_27:\n\tmovz x16, #0x4c08\n\tmovk x16, #0x40f6, lsl #16\n\tmov w17, #27\n\tb rl_tk\n"
        ".globl rl_tk_28\nrl_tk_28:\n\tmovz x16, #0xb228\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #28\n\tb rl_tk\n"
        ".globl rl_tk_29\nrl_tk_29:\n\tmov x16, xzr\n\tmov w17, #29\n\tb rl_tk\n"
        ".globl rl_tk_30\nrl_tk_30:\n\tmovz x16, #0xb2a0\n\tmovk x16, #0x40f5, lsl #16\n\tmov w17, #30\n\tb rl_tk\n"
        ".globl rl_tk\n.type rl_tk,%function\n"
        "rl_tk:\n\tstp x29, x30, [sp, #-128]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n\tstp x4, x5, [sp, #48]\n"
        "\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tstp x19, x20, [sp, #96]\n\tmov w19, w17\n\tmov x20, x16\n"
        "\tmov w0, w19\n\tmov w1, #0\n\tldr x2, [sp, #16]\n\tbl rl_tlog\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tcbz x20, 2f\n\tblr x20\n\tb 3f\n2:\tblr x8\n"
        "3:\tstr x0, [sp, #112]\n\tmov x2, x0\n\tmov w0, w19\n\tmov w1, #1\n\tbl rl_tlog\n"
        "\tldr x0, [sp, #112]\n\tldr x18, [sp, #88]\n\tldp x19, x20, [sp, #96]\n\tldp x29, x30, [sp], #128\n\tret\n"
        ".popsection\n");
#endif

#if HN42
/* v17.0: built with or without the HN36 test log (RATE_LOG; the log-enabled build is the verification twin). Without
 * the log HN_PUT compiles to nothing and the CSC handler goes through hn_ev_csc (below), which before HN42 starts only
 * compares the event number. */
#if RATE_LOG
#define HN_PUT(...) rl_put(__VA_ARGS__)
#else
#define HN_PUT(...) ((void)0)
#endif
static u32 hn_now(void) { return (u32)(cnt() >> 4); }    /* the log's time base (24 MHz >> 4) */
#ifndef LINE_REG
#define LINE_REG 0x0d15100cul
#define SW_COPY 0xa0320169cul
#define CSC_HALF 0xa03bd055cul
#define CSC_FULL 0xa03bd0560ul
#endif
#ifndef EV_HALF_ON
#define EV_HALF_ON 0x0408001au
#endif
#ifndef EV_PHOTO_DONE
#define EV_PHOTO_DONE 0x040d0017u
#endif
/* HN42 phase 2 (03.12.h5) + phase 3 (03.12.h6) + phase 4 (03.12.h7, see below): CH 20 from the half-press (HN42_PLAN.md).
 * CaptureStateControlService's shutter-line callback 0x40fd9350(pin, level) is registered (address built at
 * 0x40fd901c/0x40fd9020, z8nvme/patcher.py) for the shutter lines (half 0x3b, full 0x3c, confirmed on the camera by h3)
 * and other pins; it runs in interrupt context, stores CSC's own line levels (half 0xa03bd055c, full 0xa03bd0560) and
 * posts CSC's handlers (0x40fd57ec only queues). hn_line_entry replaces it.
 * Before HN starts in this session: hn_line compares the pin ARGUMENT with 0x3b / 0x3c and reads one word (HN->state);
 * nothing else runs and every edge goes to the original unchanged.
 * Start (task context, CSC's half-press event 0x0408001a, after the log arms): in CH (DS 0x06000108 == 1, 0x0600010A ==
 * 1) with Pre-release burst 0.3 s (filter on) or 0.5 s (filter off), and only if HN's tick timer can be armed: the
 * original callback gets (full, 1); CSC sees a full press exactly as from the line (emulator E6a, h4 T1-T3).
 * Tick: stock GUI timer service (start 0x403d7084(id, ms, fn), one-shot slots of 32 B at 0xa032b4860, fired ~every
 * 50 ms by the UI loops, also outside live view); slot HN_SLOT 0x2e is never used by stock (all 266 start / 412 cancel
 * sites resolved). The slot's callback field is written before the start (the firing loop null-checks it and may run
 * on another core), the keep byte (+0x18) after it (UI transitions clear the other slots); hn_tick re-arms it while HN
 * is active. Frame messages and CSC events run the same step while the log is armed.
 * Session check (the RAM alias survives the camera's off -> on, a standby wake; CSC re-initialises): the state is HN's
 * only if CSC's full copy is 1 (only HN sets it while active; real full edges are swallowed) and the counter hasn't run
 * backwards since the start / last tick; anything else is left untouched. At the session's first half-press event an
 * old state is cleared (hn_clear).
 * While active: real full edges are swallowed; a half release is held and decided after HN_HOLD (150 ms; the EX contact
 * copy follows a release within 42-110 ms, h3): EX released -> genuine: (full, 0) then (half, 0); EX still pressed ->
 * false release, swallowed, and the half line coming back is swallowed. Filter off: released at once. Stop: 60 s (v17.4;
 * 20 s until v17.3b) after
 * the start (tick), or at an edge when no tick ran for HN_BEAT_MAX (2 s): (full, 0), and (half, 0) if the half line is
 * low. Log 'N': a 1 start (b mode) / 2 real full edge swallowed (b level) / 3 release held / 4 genuine release
 * delivered / 5 false release swallowed / 6 half line back, swallowed / 7 stop (b 0 = time limit, 1 = no tick for 2 s)
 * / 8 released at once (filter off) / 9 old state cleared / 10 not started: timer slot busy; v0 state, v1 ms since
 * start, v2 EX copy, v3 line register, v4 ms since the release was held, v5 ticks.
 * Phase 3 (03.12.h6): the real full press only opens a write window. Its edges (swallowed as before) are recorded with
 * their times (up to HN_EDGES per session). At every photo-done event 0x040d0017 (one per still, in write order, z5) of
 * an HN burst (or up to HN_TAIL after its stop: photos already in flight) the photo's exposure time is taken as
 * photo-done - HN_EXPO (75 ms, h5 camera logs: release start -> first photo done 72-85 ms) and the decision is queued:
 * full press held at that time -> write, else cancel. The pre-capture unit's writer asks hn_gate (table +0x2c, magic
 * 'HN42' at +0x30) before each file of a non-pre-capture job: 1 = cancel (DB_CANCEL, as h3's gate), 0 = write; files of
 * one frame (RAW + JPEG, two cards) share J+8 and the decision (z8). An empty queue, an entry from another counter
 * epoch or older than HN_QMAX means write. Log 'N' 11 photo queued (b 1 = cancel; v1 exposure ms since start, v4
 * queue depth) / 12 writer gate (b 1 = cancel; v1 ms since the photo, v3 mode, v4 depth after, v5 1 = same frame).
 * Phase 4 (03.12.h7): pre-release window. Pre-release burst 0.3 / 0.5 / 1 s = the pre-release time PRE (filter always
 * on; h5's filter-off diagnostic is gone); a frame is written if it was exposed in [full press - PRE, full release) of
 * any full press of its session. The queue keeps each photo's exposure time; the writer decides: inside a window ->
 * write; otherwise it waits (5 ms steps, as z7/z8 on the camera) while a full press could still come in time, i.e.
 * the frame is younger than PRE and its session (half-press) hasn't ended; then cancel (cap 1.5 s). Window edges and
 * the end time are kept per session (last HN_SESS sessions), so frames still queued when a new half-press starts are
 * judged by their own presses. Log 'N' 1 b = PRE in 10 ms; 11 b 0 = inside a window already, 2 = open (decided by
 * the writer); 12 v2 = ms the writer waited. */
#ifndef HN42_ANY_MODE
#define HN42_ANY_MODE 0                 /* emulator-only variant: 1 = active in any release mode, filter on */
#endif
#define LINE_CB_ADDR 0x40fd9350ul
typedef void (*linecb_t)(u64, u64);
#define LINE_CB ((linecb_t)LINE_CB_ADDR)
#define PIN_HALF 0x3bu
#define PIN_FULL 0x3cu
#define HN_DS_GET ((u32 (*)(u32, u64, u32))0x41012c84ul)
#define HN_DS_FILE 0x4417945Aul
#define GT_START ((u32 (*)(u32, u32, void (*)(void)))0x403d7084ul)
#define GT_TABLE 0xa032b4860ul
#define HN_SLOT 0x2eu
#define GT_SLOT (GT_TABLE + HN_SLOT * 32u)
#define HN_TICK_MS 50u
#define HN_MAG 0x484e0000u              /* 'HN' */
#define ST_ACTIVE (HN_MAG | 1u)
#define ST_PENDING (HN_MAG | 2u)
#define ST_FALSE (HN_MAG | 3u)
#define HN_HOLD 225000u                 /* 150 ms in hn_now ticks (24 MHz >> 4) */
#define HN_LIMIT 90000000u              /* 60 s (v17.4, user 2026-12-03; 20 s until v17.3b) */
#define HN_BEAT_MAX 3000000u            /* 2 s without a tick */
#define HN_EDGES 64u                    /* v17.4: 32 presses per session (16 until v17.3b) for the 60 s limit */
#define HN_PQ 1024u
#define HN_EXPO 112500u                 /* 75 ms: photo-done -> exposure */
#define HN_TAIL 750000u                 /* 500 ms after the stop: photos already in flight */
#define HN_QMAX 180000000u              /* 120 s (v17.4, above the 60 s limit): an older queue entry is stale */
#define HN_SAME 450000u                 /* 300 ms: the frame's next file (z8) */
#define HN_SESS 4u
#define HN_WAIT_MAX 1500u               /* ms: the writer never waits longer for one frame */
#define HN_DELAY ((void (*)(u32))0x40d2d654ul)   /* ms (z7/z8 writer hold) */
#define HN_FD_MAG 0x44464e48u           /* 'HNFD': HN43 counting armed in this power-on session */
#define HN_FD_IDLE 4500000u             /* 3 s: no photo-done and no writer file for that long = nothing waiting */
#ifndef HN43_TEST_EXTRA
#define HN43_TEST_EXTRA 0u              /* emulator-only variant (v17.1 x8): extra photo-done counts per photo (fakes a later photo) */
#endif
typedef struct { u32 tc, sess; } hn_q;  /* h7: exposure time, session */
typedef struct { u32 sess, pre, t_end, e_n; u32 e_t[HN_EDGES]; u8 e_l[HN_EDGES]; } hn_s;     /* h7: per session */
typedef struct {
    u32 state, mode, t_arm, t_pend, beat, ticks, n_full, n_false, n_true, n_back;      /* phase 2 (h5) */
    u32 sess, t_stop, n_push, n_write, n_cancel, n_stale, n_lost, n_waits;              /* phase 3 / 4 */
    hn_s ss[HN_SESS];
    u32 head, tail, last_dec, t_last; u64 last_m;
    hn_q q[HN_PQ];
    u32 fd_arm, fd_done, fd_seen, fd_key, t_done, t_seen, fd_wait_n, fd_now_n;          /* v17.1: HN43 */
    u32 fd_cut_n, hq_quiet_n, hq_loud_n;                                                 /* v17.3: HN44, HN45 */
    u32 snd, t_snd;                                                                      /* k3: let-go sound (option C) */
    u32 area;                                                                            /* HN53: last freeze lift (session, state) */
} hn_t;
/* h6: RAM alias of 0x40A1B000..0x40A1D2xx (free in the stock image, checked by z8nvme/patcher.py; z8's HN37 block was
 * here). Survives a standby wake like the log (R4); cleared by a cold boot (block 1 copy). */
#define HN ((volatile hn_t *)ALIAS(0x40A1B000ul))
_Static_assert(sizeof(hn_t) <= 0x5000u, "HN block");
extern void hn_tick_entry(void);
static int cas32(volatile u32 *a, u32 o, u32 n) {
    u32 v, f;
    __asm__ volatile("1:\tldaxr %w0, [%2]\n\tcmp %w0, %w3\n\tb.ne 2f\n\tstlxr %w1, %w4, [%2]\n\tcbnz %w1, 1b\n2:"
                     : "=&r"(v), "=&r"(f) : "r"(a), "r"(o), "r"(n) : "memory", "cc");
    return v == o;
}
static u32 ms_of(u32 ticks) { return ticks / 1500u; }
static void hn_log(u32 what, u32 b, u32 s, u32 t_pend_ms) {
    (void)what; (void)b; (void)s; (void)t_pend_ms;                /* unused without the log */
    HN_PUT('N', what, b, 0, s, ms_of(hn_now() - HN->t_arm), R32(SW_COPY), R32(LINE_REG), t_pend_ms, HN->ticks);
}
/* The state is this session's: CSC's full copy set (only HN sets it while active) and no counter restart since. */
static int hn_ours(u32 now) {
    volatile hn_t *H = HN;
    return (R32(CSC_FULL) & 1u) && now >= H->t_arm && now >= H->beat;
}
/* v18: C20 = CH 20 with HN42, CH stock. With the RAW extras C20 row On, choosing C20 (the C15 slot, kind 6) stores CH
 * (kind 1) plus a flag, bit 6 of the RAW extras byte 0xA03D732A5; CH at any speed stays stock. Hooks (z8nvme/patcher.py), each an ID check in asm that goes straight to the stock function otherwise:
 *   R  bl 0x410ea70c at 0x410d62e8, the rule engine's only dispatcher call (UI, PTP 0x5013, proxy 0x0600010C):
 *      0x0600010A / 0x0600010C value 6 -> 1 before the rule (no C-mode resets, mirror 0x3902 = 1), request SET;
 *      any other value: request CLEAR.
 *   S  bl 0x41015d6c at 0x41013058, the core setter's store (every notifying set): 0x0600010A only; keeps the flag in
 *      step with the stored kind (a rule-less 6 becomes 1 + flag) and reports a change when only the flag changed
 *      (CH <-> C20), so listeners and the derived values follow.
 *   U  b 0x410d5ec8 at 0x403ec398, the UI's setting get: 0x0600010A reads 6 while kind 1 + flag + row (the selection
 *      UI). The UI reads it nowhere at start-up or on the shooting screen (emulator, run-lcd-c20log).
 *   V  derived calculator of 0x040021BE (effective CH speed: release control, capture record, CL/CH frame timing, the
 *      icon index 0x251c), table pointer 0x44e95b18 (stock 0x40f11320): 19 (20 fps) while C20 is active, else stock.
 *   D1 bl 0x40d4e2cc at 0x40d4923c, D2 bl 0x40d52784 at 0x40d4a944: the release-mode button + dials. The appc module, not the UI, steps them, from
 *      a position it remembers (0xa0321eff0) and refreshes from the stored kind after each change: CH while C20 is
 *      chosen, so the next click chose C20 again and a click left skipped CH. D1 puts the position on C20 / CH by the
 *      flag before the step; D2 lets the sub dial see C15 (6) in C20, so it doesn't change the CH speed (d1) there.
 *      Both run only when a dial is turned with the button held, never at start-up.
 *   B  b 0x406b594c at 0x403f6ae0: the UI's batch get, which fills the shooting displays' settings (439 IDs at 0x40424b08,
 *      322 at 0x404772b0) in one call and so bypasses U. 0x0600010A reads 6 in C20 there too: the release-mode strip
 *      (button held) highlights 20. Only the two display builders use it, and only the strip uses the value.
 * Bank switches (z8relbank) call c20_bank_save / c20_bank_restore; the RAW extras page calls c20_row_changed (table
 * +0x34) when the C20 row is toggled. HN42 (hn_mode) runs only while C20 is active. */
#ifndef C20A
#define C20A 1
#endif
#if C20A
#define C20_BYTE 0xa03d732a5ul          /* RAW extras: 0x80 | bits; bit 2 C20 row, bit 6 C20 chosen; bit 7 clear = defaults */
#define C20_ROW 0x04u
#define C20_FLAG 0x40u
#define C20_MODE 0x06000108u
#define C20_KIND 0x0600010Au
#define C20_SPEED_ID 0x040021BEu
#define C20_RULE ((u32 (*)(u32, u32, u64))0x410ea70cul)
#define C20_STORE ((u32 (*)(u32, u32, u8 *))0x41015d6cul)
#define C20_UI_GET ((u32 (*)(u32))0x410d5ec8ul)
#define C20_UI_BATCH ((u32 (*)(const u32 *, u32 *, u32))0x406b594cul)
#define C20_SPEED_CALC ((u32 (*)(u32, u64))0x40f11320ul)
#define C20_DERIVED_PUT ((u32 (*)(u32, volatile u32 *, volatile u32 *, u64))0x40ed3e24ul)
#define C20_SET ((u32 (*)(u32, u32))0x410d61d0ul)     /* single set with rules (the UI set thunk 0x403ec39c's target) */
#define C20_DIAL_TABLE ((const c20_pos *(*)(u32 *))0x40d4e2ccul) /* appc: the dial's positions (RAM 0xa0281fc58), count */
#define C20_DIAL_GET ((u32 (*)(u32))0x40d52784ul)     /* appc: setting get */
#define C20_DIAL_POS 0xa0321eff0ul      /* appc: the dial's remembered position (index into the table) */
#define C20_MIRROR 0xa03b98570ul        /* shooting-settings mirror: +0x6c mode, +0x80 kind, +0x874 0x040021BE */
#define REQ_NONE 0u
#define REQ_SET 1u
#define REQ_CLEAR 2u
typedef struct { u32 mode, kind, x, usable; } c20_pos;
#define C20_SEEN 400u                   /* twin: (id, caller) pairs logged once each (the shooting screen alone has ~40) */
typedef struct { u32 req, n_r, n_s, n_u, n_v, n_bank, n_row, seen_n; u64 seen[C20_SEEN]; } c20_t;
/* RAM alias of 0x40A1F000 (HN42's free block, zero in the image: cleared by a cold boot, kept over a standby wake). */
#define C20 ((volatile c20_t *)ALIAS(0x40A1F000ul))
_Static_assert(sizeof(hn_t) <= 0x4000u, "HN block below the C20 state");
_Static_assert(sizeof(c20_t) <= 0x1000u, "C20 state");
#if RATE_LOG
/* Twin log 'Q' (C20; 'C' is the line-change entry; only while the log is armed, i.e. after a half-press), a = what:
 *   1 R: b id & 0xff, c value in; v kind out, request, RAW extras byte, R count
 *   2 S: b request taken, c value in; v value stored, flag before, flag after, store result, changed, RAW extras byte
 *   3 UI read (each id / caller once): b id >> 24, c stored value; v value returned, id, caller low, caller high, n, byte
 *   4 speed: b 1 = C20 (19), c 0x040021BE before; v value set (0 = stock calculator), mode, kind, count, mirror +0
 *   5 bank save: b mode, c kind; v kind kept, byte, count
 *   6 bank restore: b mode, c slot kind; v kind to queue, current kind, queued, flag before, flag wanted, byte
 *   7 row toggled: b current kind, c RAW extras byte; v count
 *   8 dial step: b position before, c position used; v stored mode, kind, RAW extras byte, positions */
#define C20_LOG(...) do { if (active()) rl_put('Q', __VA_ARGS__); } while (0)
#else
#define C20_LOG(...) ((void)0)
#endif
static u32 c20_byte(void) { return R8(C20_BYTE); }
static u32 c20_row(u32 b) { return (b & 0x80u) ? (b & C20_ROW) != 0u : 1u; }     /* never written: defaults, C20 On */
static u32 c20_flag(u32 b) { return (b & (0x80u | C20_FLAG)) == (0x80u | C20_FLAG); }
static u32 c20_on(u32 mode, u32 kind) { u32 b = c20_byte(); return mode == 1u && kind == 1u && c20_row(b) && c20_flag(b); }
static void c20_set_flag(u32 on) {
    u32 b = c20_byte(), n;
    if (!(b & 0x80u)) {
        if (!on) return;
        b = 0x80u | (b == 2u ? 0x3fu : 0x3eu);     /* materialise the defaults as extras() reads them (Turbo from 1 / 2) */
    }
    n = on ? (b | C20_FLAG) : (b & ~C20_FLAG);
    if (n != b) *(volatile u8 *)C20_BYTE = (u8)n;
}
/* R */
__attribute__((used)) u32 c20_rule(u32 id, u32 v, u64 ctx) {
    u32 in = v;
    if (v == 6u && c20_row(c20_byte())) { v = 1u; C20->req = REQ_SET; } else C20->req = REQ_CLEAR;
    C20->n_r++;
    C20_LOG(1, id & 0xffu, in, v, C20->req, c20_byte(), C20->n_r, 0, 0);
    (void)in;
    return C20_RULE(id, v, ctx);
}
/* S */
__attribute__((used)) u32 c20_store(u32 id, u32 v, u8 *changed) {
    u32 r = C20->req, b = c20_byte(), f = c20_flag(b), nf, in = v, ok;
    C20->req = REQ_NONE;
    if (v == 6u && c20_row(b)) { v = 1u; nf = 1u; }
    else if (v == 1u) nf = r == REQ_SET ? 1u : r == REQ_CLEAR ? 0u : f;
    else nf = 0u;
    ok = C20_STORE(id, v, changed);
    if ((ok & 1u) && nf != f) { c20_set_flag(nf); *changed = 1; }
    C20->n_s++;
    C20_LOG(2, r, in, v, f, nf, ok, *changed, c20_byte());
    (void)in;
    return ok;
}
/* U (lr = the UI call site, for the twin log) */
__attribute__((used)) u32 c20_ui_get(u32 id, u64 lr) {
    u32 v = C20_UI_GET(id), b, out = v;
    if (id == C20_KIND && v == 1u) { b = c20_byte(); if (c20_row(b) && c20_flag(b)) out = 6u; }
    (void)lr;
#if RATE_LOG
    if (active()) {
        u64 key = (u64)id << 32 | (u32)lr; u32 n = C20->seen_n, k;
        for (k = 0; k < n && k < C20_SEEN; k++) if (C20->seen[k] == key) break;
        if (k == n && n < C20_SEEN) {                                 /* each (id, caller) once per power-on */
            C20->seen[n] = key; C20->seen_n = n + 1u;
            rl_put('Q', 3, id >> 24, v, out, id, (u32)lr, (u32)(lr >> 32), n + 1u, c20_byte());
        }
    }
#endif
    return out;
}
/* B */
__attribute__((used)) u32 c20_ui_batch(const u32 *ids, u32 *vals, u32 n) {
    u32 ok = C20_UI_BATCH(ids, vals, n), b = c20_byte();
    if ((ok & 1u) && c20_row(b) && c20_flag(b))
        for (u32 k = 0; k < n; k++) if (ids[k] == C20_KIND) { if (vals[k] == 1u) vals[k] = 6u; break; }
    return ok;
}
/* V (w0 unused by the stock calculator as well; ctx = the derived service's change list) */
__attribute__((used)) u32 c20_speed(u32 w0, u64 ctx) {
    volatile const u32 *m = (volatile const u32 *)C20_MIRROR;
    u32 mode = m[0x6cu / 4u], kind = m[0x80u / 4u], cur = m[0x874u / 4u];
    volatile u32 iv[2];
    C20->n_v++;
    if (!c20_on(mode, kind)) {
        C20_LOG(4, 0, cur, 0, mode, kind, C20->n_v, 0, 0);
        return C20_SPEED_CALC(w0, ctx);
    }
    C20_LOG(4, 1, cur, 19, mode, kind, C20->n_v, m[0], 0);
    if (m[0] == 1u && cur == 19u) return 1u;                         /* the stock calculator's "unchanged" case */
    iv[0] = C20_SPEED_ID; iv[1] = 19u;                               /* (id, value) side by side, as the stock call */
    return C20_DERIVED_PUT(1u, &iv[0], &iv[1], ctx) & 1u;
}
/* D1 (n = the caller's count): the stock table; the remembered position is corrected first when it is CH or C20. */
__attribute__((used)) const c20_pos *c20_dial(u32 *n) {
    const c20_pos *t = C20_DIAL_TABLE(n);
    u32 b = c20_byte(), i = R32(C20_DIAL_POS), k = i, mode, kind, want;
    if (!c20_row(b) || i >= *n || t[i].mode != 1u || (t[i].kind != 1u && t[i].kind != 6u)) return t;
    mode = C20_DIAL_GET(C20_MODE); kind = C20_DIAL_GET(C20_KIND);
    if (mode != 1u || kind != 1u) return t;
    want = c20_flag(b) ? 6u : 1u;
    for (k = 0; k < *n; k++) if (t[k].mode == 1u && t[k].kind == want && (t[k].usable & 0xffu)) break;
    if (k < *n && k != i) *(volatile u32 *)C20_DIAL_POS = k;
    C20_LOG(8, i, k, mode, kind, b, *n, 0, 0);
    return t;
}
/* D2 */
__attribute__((used)) u32 c20_dial_kind(u32 id) {
    u32 v = C20_DIAL_GET(id);
    return id == C20_KIND && c20_on(1u, v) ? 6u : v;
}
/* z8relbank, bank left: the kind its slot keeps (6 while C20 is active). */
__attribute__((used)) u32 c20_bank_save(u32 kind, u32 mode) {
    u32 k = c20_on(mode, kind) ? 6u : kind;
    C20->n_bank++;
    C20_LOG(5, mode, kind, k, c20_byte(), C20->n_bank, 0, 0, 0);
    return k;
}
/* z8relbank, bank entered (continuous mode): the kind to queue for the slot's kind, given the current kind, | 0x100 when
 * it must be queued (it differs, or only the C20 flag differs: CH <-> C20). Sets the request hook S applies at the
 * commit (z8relbank calls the 0x0600010A rule itself, so R doesn't run). */
__attribute__((used)) u32 c20_bank_restore(u32 kind, u32 mode, u32 cur) {
    u32 b = c20_byte(), f = c20_flag(b), want = kind, wf = 0, q;
    if (mode == 1u && c20_row(b) && (kind == 1u || kind == 6u)) {
        want = 1u; wf = kind == 6u;
        q = cur != want || f != wf;
        if (q) C20->req = wf ? REQ_SET : REQ_CLEAR;
    } else q = cur != kind;
    C20->n_bank++;
    C20_LOG(6, mode, kind, want, cur, q, f, wf, b);
    (void)wf;
    return want | (q ? 0x100u : 0u);
}
/* RAW extras page: the C20 row was toggled. Setting the kind again lets R / S bring the flag (and through it the CH
 * speed and the screens) in line with the row: On with C15 chosen -> C20; Off -> the flag is cleared. */
__attribute__((used)) void c20_row_changed(void) {
    u32 k = HN_DS_GET(C20_KIND, HN_DS_FILE, 1);
    C20->n_row++;
    C20_LOG(7, k, c20_byte(), 0, C20->n_row, 0, 0, 0, 0);
    if (k == 1u || k == 6u) C20_SET(C20_KIND, k);
}
__asm__(".pushsection .text.c20,\"ax\",%progbits\n"
        ".globl c20_rule_entry\n.type c20_rule_entry,%function\n"
        "c20_rule_entry:\n\tmovz w16, #0x010a\n\tmovk w16, #0x0600, lsl #16\n\tcmp w0, w16\n\tb.eq 1f\n"
        "\tadd w16, w16, #2\n\tcmp w0, w16\n\tb.eq 1f\n"
        "\tmovz x16, #0xa70c\n\tmovk x16, #0x410e, lsl #16\n\tbr x16\n"
        "1:\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_rule\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_store_entry\n.type c20_store_entry,%function\n"
        "c20_store_entry:\n\tmovz w16, #0x010a\n\tmovk w16, #0x0600, lsl #16\n\tcmp w0, w16\n\tb.eq 2f\n"
        "\tmovz x16, #0x5d6c\n\tmovk x16, #0x4101, lsl #16\n\tbr x16\n"
        "2:\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_store\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_ui_entry\n.type c20_ui_entry,%function\n"
        "c20_ui_entry:\n\tmovz w16, #0x010a\n\tmovk w16, #0x0600, lsl #16\n\tcmp w0, w16\n\tb.eq 3f\n"
#if RATE_LOG
        "\tsub w17, w16, #2\n\tcmp w0, w17\n\tb.eq 3f\n"                      /* 0x06000108 */
        "\tmov w17, #0x2126\n\tcmp w0, w17\n\tb.eq 3f\n"
        "\tmov w17, #0x2107\n\tcmp w0, w17\n\tb.eq 3f\n"
        "\tmov w17, #0x251c\n\tcmp w0, w17\n\tb.eq 3f\n"
#endif
        "\tmovz x16, #0x5ec8\n\tmovk x16, #0x410d, lsl #16\n\tbr x16\n"
        "3:\tmov x1, x30\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_ui_get\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_speed_entry\n.type c20_speed_entry,%function\n"
        "c20_speed_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_speed\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_batch_entry\n.type c20_batch_entry,%function\n"
        "c20_batch_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_ui_batch\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_dial_entry\n.type c20_dial_entry,%function\n"
        "c20_dial_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_dial\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_dial_kind_entry\n.type c20_dial_kind_entry,%function\n"
        "c20_dial_kind_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_dial_kind\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_row_entry\n.type c20_row_entry,%function\n"
        "c20_row_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_row_changed\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_bank_save_entry\n.type c20_bank_save_entry,%function\n"
        "c20_bank_save_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_bank_save\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl c20_bank_restore_entry\n.type c20_bank_restore_entry,%function\n"
        "c20_bank_restore_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl c20_bank_restore\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".popsection\n");
#endif /* C20A */
/* h7: the pre-release time in ms (0 = HN42 off): C20 (v18; CH + the "Pre-capture on CH20" row until v17.4) +
 * Pre-release burst 0.3 / 0.5 / 1 s. */
static u32 hn_mode(void) {
#if HN42_ANY_MODE
    return 300u;
#else
    u32 pre;
#if C20A
    if (!c20_on(HN_DS_GET(0x06000108u, HN_DS_FILE, 1), HN_DS_GET(0x0600010Au, HN_DS_FILE, 1))) return 0;
#else
    if (HN_DS_GET(0x06000108u, HN_DS_FILE, 1) != 1u || HN_DS_GET(0x0600010Au, HN_DS_FILE, 1) != 1u) return 0;
#endif
    pre = HN_DS_GET(0x02001C11u, HN_DS_FILE, 1);
    return pre == 1u ? 300u : pre == 2u ? 500u : pre == 3u ? 1000u : 0u;
#endif
}
/* Arm the one-shot tick: callback field first (the firing loop may run on another core), keep byte after the start. */
static int hn_timer(void) {
    volatile u8 *slot = (volatile u8 *)GT_SLOT;
    if (slot[0]) return 1;                                             /* already pending */
    *(volatile u64 *)(GT_SLOT + 0x10u) = (u64)hn_tick_entry;
    __asm__ volatile("dmb ish" ::: "memory");
    if (!GT_START(HN_SLOT, HN_TICK_MS, hn_tick_entry)) return 0;
    slot[0x18] = 1;
    return 1;
}
#define HN_CUR (&HN->ss[HN->sess % HN_SESS])
static void hn_ended(void) {                                                            /* h6/h7: half-press over */
    u32 t = hn_now(); if (!t) t = 1u;
    HN->t_stop = t; __asm__ volatile("dmb ish" ::: "memory"); HN_CUR->t_end = t;
}
static void hn_edge(u32 now, u32 level) {                                               /* h6: full press edge */
    volatile hn_s *Se = HN_CUR; u32 n = Se->e_n;
    if (n < HN_EDGES) { Se->e_t[n] = now; Se->e_l[n] = (u8)level; __asm__ volatile("dmb ish" ::: "memory"); Se->e_n = n + 1u; }
    else HN->n_lost++;
}
/* Stop: CSC gets (full, 0), and (half, 0) when the half line is already low. Only after winning the state word. */
static void hn_stop(u32 s, u32 why) {
    if (!cas32(&HN->state, s, 0)) return;
    hn_ended();
    LINE_CB(PIN_FULL, 0);
    if (!(R32(LINE_REG) >> 4 & 1u)) LINE_CB(PIN_HALF, 0);
    hn_log(7, why, s, 0);
}
/* Interrupt context (GPIO dispatcher -> br x2). */
__attribute__((used)) void hn_line(u64 pin, u64 level) {
    u32 p = (u32)pin, s, now;
    volatile hn_t *H = HN;
    if (p != PIN_HALF && p != PIN_FULL) { LINE_CB(pin, level); return; }
    s = H->state;                                                                              /* the one word */
    if ((s & 0xffff0000u) != HN_MAG) { LINE_CB(pin, level); return; }
    now = hn_now();
    if (!hn_ours(now)) { LINE_CB(pin, level); return; }                                         /* not this session's */
    if (now - H->beat > HN_BEAT_MAX || now - H->t_arm > HN_LIMIT + HN_BEAT_MAX) {               /* no tick */
        hn_stop(s, 1u); LINE_CB(pin, level); return;
    }
    if (p == PIN_FULL) { H->n_full++; hn_edge(now, (u32)level); hn_log(2, (u32)level, s, 0); return; } /* window */
    if (level == 0) {                                                                          /* half released */
        H->t_pend = now;
        if (cas32(&H->state, s, ST_PENDING)) hn_log(3, 0, s, 0);
        return;
    }
    H->n_back++;                                                                               /* half line back */
    if (s != ST_ACTIVE) cas32(&H->state, s, ST_ACTIVE);
    hn_log(6, 1, s, ms_of(now - H->t_pend));
}
/* Task side (GUI tick, frame messages, CSC events): the release decision and the time-limit stop (HN_LIMIT). */
static void hn_step(int from_timer) {
    volatile hn_t *H = HN; u32 s = H->state, now = hn_now();
    if ((s & 0xffff0000u) != HN_MAG || !hn_ours(now)) return;                                   /* idle / not ours */
    H->beat = now; if (from_timer) H->ticks++;
    if (s == ST_PENDING && now - H->t_pend >= HN_HOLD) {
        if (!(R32(SW_COPY) >> 31 & 1u)) {                                                      /* EX: released */
            if (cas32(&H->state, s, 0)) {
                hn_ended(); LINE_CB(PIN_FULL, 0); LINE_CB(PIN_HALF, 0);
                H->n_true++; hn_log(4, 0, s, ms_of(now - H->t_pend));
            }
        } else if (cas32(&H->state, s, ST_FALSE)) { H->n_false++; hn_log(5, 0, s, ms_of(now - H->t_pend)); }
    } else if (now - H->t_arm > HN_LIMIT) hn_stop(s, 0u);
    if ((H->state & 0xffff0000u) == HN_MAG) hn_timer();                                        /* keep ticking */
}
__attribute__((used)) void hn_tick(void) { hn_step(1); }
static void hn_task(void) { hn_step(0); }
/* At the session's first half-press event (after arm()): a state that isn't this session's is cleared. */
static void hn_clear(void) {
    volatile hn_t *H = HN; u32 s = H->state;
    if ((s & 0xffff0000u) == HN_MAG && !hn_ours(hn_now())) { H->state = 0; HN_PUT('N', 9, 0, 0, s, 0, 0, 0, 0, 0); }
}
/* At CSC's half-press event (task context, the log was just armed by it). */
static void hn_start(void) {
    volatile hn_t *H = HN; u32 m, now;
    if ((H->state & 0xffff0000u) == HN_MAG) return;
    if (!(R32(LINE_REG) >> 4 & 1u) || !(R32(CSC_HALF) & 1u) || (R32(CSC_FULL) & 1u)) return;  /* half only */
    if (!(m = hn_mode())) return;
    now = hn_now();
    H->mode = m; H->t_arm = now; H->t_pend = now; H->beat = now; H->ticks = 0;
    H->n_full = H->n_false = H->n_true = H->n_back = 0;
    if (!hn_timer()) { HN_PUT('N', 10, 0, 0, 0, 0, 0, 0, 0, 0); return; }                       /* no tick, no start */
    {   volatile hn_s *Se = &H->ss[(H->sess + 1u) % HN_SESS];                                     /* h7: new session */
        Se->e_n = 0; Se->t_end = 0; Se->pre = m * 1500u; Se->sess = H->sess + 1u;
        __asm__ volatile("dmb ish" ::: "memory");
        H->t_stop = 0; H->sess = H->sess + 1u; }
    H->state = ST_ACTIVE;
    LINE_CB(PIN_FULL, 1);                                                                      /* the full press */
    hn_log(1, m / 10u, ST_ACTIVE, 0);
}
/* h7: is exposure time tc inside [full press - pre, full release) of one of the session's full presses? */
static u32 hn_inwin(volatile hn_s *Se, u32 tc) {
    u32 n = Se->e_n, on = 0, open = 0;
    if (n > HN_EDGES) n = HN_EDGES;
    __asm__ volatile("dmb ish" ::: "memory");                                   /* edges written before e_n */
    for (u32 k = 0; k < n; k++) {
        if (Se->e_l[k] && !open) { on = Se->e_t[k]; open = 1; }
        else if (!Se->e_l[k] && open) {
            if ((int)(tc - (on - Se->pre)) >= 0 && (int)(tc - Se->e_t[k]) < 0) return 1u;
            open = 0;
        }
    }
    return open && (int)(tc - (on - Se->pre)) >= 0;
}
/* h6/h7, at CSC's photo-done event 0x040d0017 (task context, log armed): queue the photo's exposure time. */
static void hn_photo(void) {
    volatile hn_t *H = HN; u32 now = hn_now(), s = H->state, tc, h, in;
    int live = (s & 0xffff0000u) == HN_MAG && hn_ours(now);
    int tail = !live && H->t_stop && now >= H->t_stop && now - H->t_stop < HN_TAIL;
    if (!live && !tail) return;
    tc = now - HN_EXPO;
    in = hn_inwin(HN_CUR, tc);
    h = H->head;
    if (h - H->tail >= HN_PQ) { H->n_lost++; return; }
    H->q[h % HN_PQ].tc = tc; H->q[h % HN_PQ].sess = H->sess;
    __asm__ volatile("dmb ish" ::: "memory");
    H->head = h + 1u; H->n_push++;
    HN_PUT('N', 11, in ? 0u : 2u, 0, s, ms_of(tc - H->t_arm), R32(SW_COPY), R32(LINE_REG), h + 1u - H->tail, H->ticks);
    (void)in;
}
/* h6/h7, the writer (pre-capture unit, table +0x2c) before each file of a non-pre-capture job: 1 = cancel, 0 = write.
 * A frame outside every window waits while a full press could still take it (younger than PRE, half-press not over). */
static void hn_fd_file(u64 J);
__attribute__((used)) u32 hn_gate(u64 J, u32 mode) {
    volatile hn_t *H = HN; u32 hd, tl, now, tc, ss, dec, waited = 0; u64 m;
    volatile hn_s *Se;
    (void)mode;                                                              /* logged only */
    hn_fd_file(J);                                                           /* v17.1, HN43: every file, kept or not */
    hd = H->head; tl = H->tail;
    if (hd == tl && !H->t_last) return 0;                                    /* nothing queued, no frame in progress */
    now = hn_now(); m = J ? R64(J + 8) : 0;
    if (m && m == H->last_m && now - H->t_last < HN_SAME) {                  /* the frame's next file */
        HN_PUT('N', 12, H->last_dec, 0, 0, 0, 0, mode, hd - tl, 1);
        return H->last_dec;
    }
    H->t_last = 0;
    if (hd == tl) return 0;
    tc = H->q[tl % HN_PQ].tc; ss = H->q[tl % HN_PQ].sess;
    if (tc > now || now - tc > HN_QMAX) { H->tail = hd; H->n_stale++; return 0; }  /* another epoch: write, flush */
    __asm__ volatile("dmb ish" ::: "memory");
    H->tail = tl + 1u;
    Se = &H->ss[ss % HN_SESS];
    if (Se->sess != ss) dec = 0;                                              /* its presses are gone: keep it */
    else for (;;) {
        if (hn_inwin(Se, tc)) { dec = 0; break; }
        now = hn_now();
        if (Se->t_end || now - tc >= Se->pre || waited >= HN_WAIT_MAX) { dec = 1; break; }
        HN_DELAY(5u); waited += 5u;
    }
    if (dec && Se->sess == ss && hn_inwin(Se, tc)) dec = 0;                    /* a press recorded at the last moment */
    now = hn_now();
    H->last_m = m; H->last_dec = dec; H->t_last = now ? now : 1u;
    if (dec) H->n_cancel++; else H->n_write++;
    if (waited) H->n_waits++;
    HN_PUT('N', 12, dec, 0, ss, ms_of(now - tc), waited, mode, hd - tl - 1u, 0);
    return dec;
}
__asm__(".pushsection .text.hnline,\"ax\",%progbits\n"
        ".globl hn_line_entry\n.type hn_line_entry,%function\n"
        "hn_line_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl hn_line\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl hn_tick_entry\n.type hn_tick_entry,%function\n"
        "hn_tick_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl hn_tick\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".popsection\n");
/* v17.0..v17.4: the RAW extras row "CH: half-press burst" / "Pre-capture on CH20" (HN29 byte bit 2 set = Off) switched
 * HN42 in CH. v18: the row is gone and C20 is the switch (hn_mode); bit 2 is left as written and not read. */
/* v17.1, HN43: deferred card flush for CH files (Fast card writes On). The per-file NVMe Flush of a CH file is skipped
 * (z8nvme's HN29 FD path, writer mark 9) only while a LATER photo of this session is already taken: CSC's photo-done
 * events (0x040d0017, one per still) are counted against the photos reaching the writer (one per file number, RAW and
 * JPEG and both cards together, counted at the gate so cancelled HN42 frames count too). The last photo's files always
 * flush and cover everything before them. Armed only by the session's first half-press (nothing before it, R3.x);
 * a writer ahead of the count (a file without a photo-done: C-mode JPEG, a missed event) resyncs to it (flush kept);
 * 3 s without photo-done and without a writer file = nothing can be waiting, so a count left over is dropped. */
static void hn_fd_arm(void) {
    volatile hn_t *H = HN;
    if (H->fd_arm != HN_FD_MAG) {
        H->fd_done = H->fd_seen = H->fd_key = 0; H->t_done = H->t_seen = 0;
        H->fd_cut_n = H->hq_quiet_n = H->hq_loud_n = 0;                        /* v17.3 counters (log only) */
        H->fd_arm = HN_FD_MAG;
    }
}
static void hn_fd_photo(void) {
    volatile hn_t *H = HN; u32 now;
    if (H->fd_arm != HN_FD_MAG) return;
    now = hn_now();
    if (now - H->t_done > HN_FD_IDLE && now - H->t_seen > HN_FD_IDLE) H->fd_seen = H->fd_done;
    H->fd_done += 1u + HN43_TEST_EXTRA; H->t_done = now;
}
static void hn_fd_file(u64 J) {
    volatile hn_t *H = HN; u32 key;
    if (H->fd_arm != HN_FD_MAG) return;
    key = J ? (R32(J) >> 5) & 0xffffffu : 0u;                  /* DCF id: folder << 14 | file number (card, type out) */
    if (!key || key != H->fd_key) { H->fd_seen++; H->fd_key = key; }
    if ((int)(H->fd_seen - H->fd_done) > 0) H->fd_seen = H->fd_done;
    H->t_seen = hn_now();
}
/* v17.3, HN44 (planned as v17.2): in an HN42 burst the photos after the full release are cancelled, so a "later photo"
 * there doesn't mean a later file: v17.1 left the last kept file of such a burst unflushed (its flush waited for a
 * file that never came; camera test v17.1 step 8). A CH file's flush now waits only if a later file is certain to come:
 * no HN42 burst (no live session, empty queue) -> v17.1's count decides; HN42 live and the full press held -> wait;
 * else wait only if a queued later photo is inside a window of its session's presses (or its session is gone: the gate
 * keeps it). Everything else flushes now (errs towards flushing). Runs in the writer task, after this file's gate call
 * (the queue then holds later photos only; the gate is the only consumer). */
static u32 hn_fd_later(void) {
    volatile hn_t *H = HN; u32 now = hn_now(), s = H->state, hd = H->head, tl = H->tail;
    int live = (s & 0xffff0000u) == HN_MAG && hn_ours(now);
    if (!live && hd == tl) return 1u;                                          /* not an HN42 burst */
    if (live && hn_inwin(HN_CUR, now)) return 1u;                              /* full press held */
    __asm__ volatile("dmb ish" ::: "memory");                                  /* entries written before head */
    if (hd - tl > HN_PQ) tl = hd - HN_PQ;
    for (u32 k = tl; k != hd; k++) {
        u32 ss = H->q[k % HN_PQ].sess, tc = H->q[k % HN_PQ].tc;
        volatile hn_s *Se = &H->ss[ss % HN_SESS];
        if (Se->sess != ss || hn_inwin(Se, tc)) return 1u;                     /* a later photo the gate keeps */
    }
    return 0u;
}
static u32 hn_fd_more(void) {
    volatile hn_t *H = HN; u32 more = H->fd_arm == HN_FD_MAG && (int)(H->fd_done - H->fd_seen) > 0, cut = 0;
    if (more && !hn_fd_later()) { more = 0; cut = 1u; H->fd_cut_n++; }        /* v17.3, HN44 */
    if (more) H->fd_wait_n++; else H->fd_now_n++;
    HN_PUT('N', 13, more, cut, H->fd_done, H->fd_seen, H->fd_key, S->fd_skipped, H->fd_wait_n, H->fd_now_n);
    (void)cut;
    return more;
}
/* v17.0: one HN42 step per CaptureStateControlService event, the same in the everyday build (hn_ev_csc) and the twin
 * (rl_event). Before HN42 starts only the event number is compared; at the half-press (the first real one of the
 * session) an old state is cleared and HN42 may start; at each photo-done (only during a burst) the photo is queued and
 * the release decision / time-limit stop run (the GUI tick does both too). */
static void rate_half(void);                                   /* HN48 (detrate.inc): saved Detection 60/s */
static void hn_ev(u32 ev) {
    if (ev == EV_HALF_ON) { hn_fd_arm(); hn_clear(); hn_start(); rate_half(); }
    else if (ev == EV_PHOTO_DONE) { hn_fd_photo(); hn_photo(); hn_task(); }
}
/* v17.3, HN45: the half-press phase of an HN42 burst looks like C-mode pre-capture (CH20_PRECAPTURE_UI.md).
 * hn_phase: 0 = no HN42 session of this power-on session is live; 1 = live and the full press not held ("buffering");
 * 2 = live and the full press held (frames are kept). Before any half-press only CSC's half copy (normal RAM) is read:
 * the HN block (RAM alias) only once CSC has seen the half line, i.e. after the session's first real half-press (R3.x).
 * S, CL, stock CH and the C modes never have a live session. */
static u32 hn_phase(void) {
    volatile hn_t *H; u32 s, now;
    if (!(R32(CSC_HALF) & 1u)) return 0;
    H = HN; s = H->state;
    if ((s & 0xffff0000u) != HN_MAG) return 0;
    now = hn_now();
    if (!hn_ours(now)) return 0;
    return hn_inwin(HN_CUR, now) ? 2u : 1u;
}
/* (1) Per-shot CaptureService case 0x40f6cea4 (event 0x04110029, once per still in CL/CH/S): its shutter-sound call
 * `bl 0x40f9cccc` at 0x40f6cff0 (record x0: +8 = play flag) and its release-indicator call `bl 0x40f9b780` at
 * 0x40f6d074 (returns the indicator type; 0 = none) go through hn_snd_entry / hn_blk_entry. Quiet stills: play flag 0
 * (the sound task's stock "no sound" path, as when [0xa03bc4290] is set) and type 0 (the case skips the indicator and
 * continues stock).
 * v17.3b: quiet only while the live session has no full-press edge yet (before its first full press); from the first
 * full press until the session ends every still sounds and flashes as stock CH. v17.3 also went quiet again after the
 * full release, and that hung the camera (twin test step 3, 2026-12-03, endless shutter sound, power switch dead): in a
 * CH burst the sound task plays the shutter sound as a loop; each shot post 0x40f9cccc stops the loop-end timer
 * 0xa03bc6fc0 and only the task's play path re-arms it (0x40f9cb00 -> 0x40f9d0f8), the silent path doesn't, and the
 * burst-end stop (bit 2) is skipped when the last still was silent (0xa03bc7016). Before the first full press no loop
 * is running (the previous burst's end stopped it), so quiet stills there are what stock silent mode does.
 * k3: see hn_snd_act (option C) for the stills after a full press.
 * Twin log 'N' 14 per still: b 1 = quiet, c phase (0 none / 1 buffering / 2 full press held); v state, CSC full copy,
 * line register, full-press edges in the session, quiet / loud stills since the session's half-press. */
/* k3, option C (CH20_PRECAPTURE_UI.md section 3, user 2026-12-17): after a full press, the stills while it is not held sound
 * and flash no more, as stock C30 after its let-go, and buffering goes on. The first such still after a loud one posts Nikon's
 * burst-end sound 0x40f9cd54(0) instead of its shot (the sound task stops the loop and plays the closing sound; from the same
 * task and after the last loud shot, so it cannot overtake it); later ones post nothing at all, so the sound task never gets
 * a silent shot after loud ones (no loop-end timer stop, no 0xa03bc7016: the v17.3 hang cannot arise). The burst end itself
 * (0x40f6e174, hn_end_arg) then gets arg 1 = Nikon's "no closing sound". HN->snd: SND_LOUD = a loud shot was posted since the
 * last end, SND_END = the end was posted; t_snd = its time. Older than HN_SND_FRESH (or ahead of the counter: an earlier
 * power-on) = not this burst's. Stills of no live session read only snd (one word) unless it says SND_END. */
#define SND_LOUD (HN_MAG | 0x10u)
#define SND_END (HN_MAG | 0x11u)
#define HN_SND_FRESH 1500000u           /* 1 s in hn_now ticks */
static int hn_snd_fresh(u32 now) { return now - HN->t_snd < HN_SND_FRESH; }
/* 0 = stock (no live session), 1 = before the session's first full press (play flag 0), 2 = after a full press, not held, or
 * a still of a stopped session after the end post (no sound, no indicator), 3 = full press held (stock, loud). */
static u32 hn_snd_kind(void) {
    volatile hn_t *H = HN; u32 s, now;
    if (R32(CSC_HALF) & 1u) {
        s = H->state; now = hn_now();
        if ((s & 0xffff0000u) == HN_MAG && hn_ours(now)) {
            volatile hn_s *Se = HN_CUR;
            if (Se->e_n == 0u) return 1u;
            return hn_inwin(Se, now) ? 3u : 2u;
        }
    }
    if (H->snd != SND_END) return 0;
    return hn_snd_fresh(hn_now()) ? 2u : 0u;
}
/* The per-shot sound call (hn_snd_entry): 0 = Nikon's shot post as it is, 1 = with play flag 0, 2 = Nikon's burst-end post
 * 0x40f9cd54(0) instead, 3 = nothing. */
__attribute__((used)) u32 hn_snd_act(void) {
    volatile hn_t *H = HN; u32 k = hn_snd_kind(), a = 0, now;
    if (k == 1u) a = 1u;
    else if (k == 3u) { now = hn_now(); H->snd = SND_LOUD; H->t_snd = now; }
    else if (k == 2u) {
        now = hn_now(); a = 3u;
        if (H->snd == SND_LOUD && hn_snd_fresh(now)) { H->snd = SND_END; a = 2u; }
        if (H->snd == SND_END) H->t_snd = now;
    }
#if RATE_LOG
    if (k) { if (a) HN->hq_quiet_n++; else HN->hq_loud_n++; }
    HN_PUT('N', 14, a != 0u, hn_phase(), k ? HN->state : 0u, R32(CSC_FULL), R32(LINE_REG), k ? HN_CUR->e_n : 0u,
           k ? HN->hq_quiet_n : 0u, k ? HN->hq_loud_n : 0u);
#endif
    return a;
}
/* The per-shot indicator call (hn_blk_entry): 1 = none (type 0, Nikon's path when the indicator is off), 0 = Nikon's. */
__attribute__((used)) u32 hn_blk_quiet(void) { u32 k = hn_snd_kind(); return k == 1u || k == 2u; }
/* The burst-end sound call 0x40f6e174 (hn_end_entry), a = its arg: 1 if the end was already posted at the let-go. Reads one
 * word (snd) and returns a unchanged unless it is ours; clears it (the next burst starts clean). */
__attribute__((used)) u32 hn_end_arg(u32 a) {
    volatile hn_t *H = HN; u32 s = H->snd;
    if ((s & 0xffff0000u) != HN_MAG) return a;
    if (s == SND_END && hn_snd_fresh(hn_now())) a = 1u;
    H->snd = 0;
    return a;
}
/* (2) Pre-capture icon (shooting display): the UI wrapper 0x403ec2d8 asks CaptureService's 0x40f7afec (via the thunk
 * 0x40fba274; `bl` at 0x403ec2dc, the only call) for the icon state: 0 none, 1 PRE + "!", 2 white PRE, 3 PRE + green
 * dot, 4 green dot + blinking PRE (emulator, forced values); non-zero only in C modes (0 during their burst). In CH
 * with HN42 on (the RAW extras row, Pre-release burst 0.3 / 0.5 / 1 s): 2, 3 while buffering, 0 while the full press
 * is held (as a C-mode burst). The stock value is used whenever it isn't 0. */
#define ICON_STATE ((u32 (*)(void))0x40f7afecul)
__attribute__((used)) u32 hn_icon(void) {
    u32 v = ICON_STATE();
    if (v || !hn_mode()) return v;
    v = hn_phase();
    return v == 1u ? 3u : v == 2u ? 0u : 2u;
}
/* HN53 (v18.3, v19.3): AF-area hand-off by a button (assigned function 0x29 AF-area mode, 0x2a AF-area mode + AF-ON) during C20's
 * half-press. HN42 runs the burst from the half-press on, and Nikon keeps the AF area fixed during a burst in three places, so the
 * hand-off was dead in C20 with pre-capture only:
 *   1 the button module's press gate 0x40d42e70 -> 0x40d4df58(w0): while a release runs (bit 0x10 of 0xa0281dfc8, set at event
 *     0x0408001e, cleared at 0x0408001f) a press is dropped unless w0 = 1 (its only use). hn_btn_entry (site 0x40d4311c) sets
 *     w0 = 1 for the two functions (code in w21) while HN42 buffers; every other check of the gate stays. The flag is clear for
 *     a few ms between two photos, so a dial turn or another button could get through 20 times a second; v19.2 hung on the camera
 *     when the dials were turned during C20's half-press (user 2026-12-18: "Just handover buttons should be active"). So for a
 *     live session (half or full press) the answer is "no" without asking, as if the flag were set all the time, except what
 *     Nikon allows during a release (w0 = 1) and the two functions. hn_key_entry: the same for the two other callers
 *     (0x40d3c948, 0x40d4358c; they pass w0 = 0).
 *   2 CSC's check of a new AF area 0x40fd39f0: refused while a burst takes frames (0x40fde5ec = 1). hn_area_entry (its one call
 *     of it, 0x40fd3a0c) answers 0 while HN42 buffers, for the hand-off only: 0x40fd39f0's return address (at sp + 8 there) is
 *     0x40fb960c. Its other caller (0x40fb94bc; another assigned function, 0x40d4d760)
 *     gets Nikon's answer, as in v18.1 / v19.1; AF-ON of function 0x2a has its own path (0x40d50c9c).
 *   3 the freeze 0x40ecfcfc (property 0x40000133): on at every photo's release start (0x40fcc540), off at the burst's end only; while
 *     it is on the effective area follows the latched button state 0x4000012b, not the live one 0x4000012a. Settings are committed
 *     after every photo of a CH burst (0x40fccdf8: 0x40fbdd38(2)). hn_photo_end_entry there lifts the freeze first when HN42 buffers
 *     and the live and the latched state differ, so this commit applies the change (pressed or let go), as at a burst's end; the
 *     next photo's start sets the freeze again. One photo (50 ms) later at most. Nikon's latch rule (0x40f1541c, 0x40f155f0) can keep
 *     the old latch without the freeze too (property 0x40000102 set and a condition of its own); v19.2 then lifted the freeze after
 *     every photo. So once per change, and if the latch did not follow again after AREA_RETRY photos (half a second).
 * Buffering = live session, full press not held: then the camera behaves as at a half-press without a burst. With the full press
 * held, in every other mode and before the session's first half-press, all three are Nikon's. */
#define AREA_BUSY ((u32 (*)(void))0x40fde5ecul)
#define AREA_FREEZE ((void (*)(u32))0x40ecfcfcul)
#define AREA_RETRY 10u
#define AREA_LIVE 0xa03b9921cul         /* Nikon's property mirror: 0x4000012a (button override on) */
#define AREA_LATCHED 0xa03b99224ul      /* 0x4000012b: 1 = override on when latched, 0 / 2 = not */
__attribute__((used)) u32 hn_buffering(void) { return hn_phase() == 1u; }
__attribute__((used)) u32 hn_area_busy(u64 caller) {
    u32 r = AREA_BUSY();
    return (r & 1u) && (u32)caller == 0x40fb960cu && hn_buffering() ? 0u : r;
}
/* The release check's argument w0 and the function code -> 0 / 1 = ask Nikon's 0x40d4df58 with this w0, 2 = no. */
__attribute__((used)) u32 hn_press(u32 w0, u32 code) {
    u32 ph = hn_phase();
    if (!ph) return w0 & 1u;                                                   /* no session: Nikon's */
    if (ph == 1u && code - 0x29u < 2u) return 1u;                              /* buffering: the AF-area hand-off */
    return w0 & 1u ? 1u : 2u;
}
__attribute__((used)) void hn_photo_end(void) {
    volatile hn_t *H = HN; u32 live, key, n;
    if (!hn_buffering()) return;
    live = R32(AREA_LIVE) != 0u;
    if (live == (u32)(R32(AREA_LATCHED) == 1u)) { if (H->area) H->area = 0; return; }
    key = H->sess << 8 | 2u | live;                                                          /* session, state; bits 4..7: photos since */
    n = (H->area & ~0xf0u) == key ? (H->area >> 4 & 15u) + 1u : AREA_RETRY;
    if (n < AREA_RETRY) { H->area = key | n << 4; return; }
    H->area = key; AREA_FREEZE(0);
}
__asm__(".pushsection .text.hnquiet,\"ax\",%progbits\n"
        ".globl hn_snd_entry\n.type hn_snd_entry,%function\n"
        "hn_snd_entry:\n\tstp x29, x30, [sp, #-112]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n"
        "\tstp x4, x5, [sp, #48]\n\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tbl hn_snd_act\n\tmov w16, w0\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tldp x29, x30, [sp], #112\n"
        "\tcbz w16, 1f\n\tcmp w16, #2\n\tb.eq 3f\n\tb.hi 4f\n\tstrb wzr, [x0, #8]\n"
        "1:\tmovz x16, #0xcccc\n\tmovk x16, #0x40f9, lsl #16\n\tbr x16\n"
        "3:\tmov w0, wzr\n\tmovz x16, #0xcd54\n\tmovk x16, #0x40f9, lsl #16\n\tbr x16\n"   /* k3: burst-end sound instead */
        "4:\tret\n"                                                                          /* k3: no post */
        ".globl hn_blk_entry\n.type hn_blk_entry,%function\n"
        "hn_blk_entry:\n\tstp x29, x30, [sp, #-112]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n"
        "\tstp x4, x5, [sp, #48]\n\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tbl hn_blk_quiet\n\tmov w16, w0\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tldp x29, x30, [sp], #112\n"
        "\tcbz w16, 2f\n\tmov w0, wzr\n\tret\n"
        "2:\tmovz x16, #0xb780\n\tmovk x16, #0x40f9, lsl #16\n\tbr x16\n"
        ".globl hn_icon_entry\n.type hn_icon_entry,%function\n"
        "hn_icon_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl hn_icon\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl hn_area_entry\n.type hn_area_entry,%function\n"                            /* HN53: AF-area hand-off */
        "hn_area_entry:\n\tldr x0, [sp, #8]\n\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl hn_area_busy\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        ".globl hn_btn_entry\n.type hn_btn_entry,%function\n"                              /* HN53: w0 = allowed during a release */
        ".globl hn_key_entry\n.type hn_key_entry,%function\n"
        "hn_key_entry:\n\tmov w1, wzr\n\tb 1f\n"
        "hn_btn_entry:\n\tmov w1, w21\n"
        "1:\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl hn_press\n"
        "\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tcmp w0, #2\n\tb.eq 2f\n"
        "\tmovz x16, #0xdf58\n\tmovk x16, #0x40d4, lsl #16\n\tbr x16\n"
        "2:\tmov w0, wzr\n\tret\n"
        ".globl hn_photo_end_entry\n.type hn_photo_end_entry,%function\n"                  /* HN53: commit after a photo */
        "hn_photo_end_entry:\n\tstp x29, x30, [sp, #-32]!\n\tstp x0, x18, [sp, #16]\n\tbl hn_photo_end\n"
        "\tldp x0, x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n"
        "\tmovz x16, #0xdd38\n\tmovk x16, #0x40fb, lsl #16\n\tbr x16\n"
        ".globl hn_end_entry\n.type hn_end_entry,%function\n"                              /* k3: burst-end sound call */
        "hn_end_entry:\n\tstp x29, x30, [sp, #-112]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n"
        "\tstp x4, x5, [sp, #48]\n\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tbl hn_end_arg\n\tmov w16, w0\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tldp x29, x30, [sp], #112\n"
        "\tmov w0, w16\n\tmovz x16, #0xcd54\n\tmovk x16, #0x40f9, lsl #16\n\tbr x16\n"
        ".popsection\n");
#if !RATE_LOG
__attribute__((used)) void hn_csc_event(u64 ev) { hn_ev((u32)ev); }
/* The CSC handler 0x40fa884c, registered with its address built at 0x40fa8328/0x40fa8330 (x20) and 0x40fac114 (x0)
 * (z8nvme/patcher.py), goes through here: HN42's step, then the handler with x0..x8 and x18 unchanged. */
__asm__(".pushsection .text.hnev,\"ax\",%progbits\n"
        ".globl hn_ev_csc\n.type hn_ev_csc,%function\n"
        "hn_ev_csc:\n\tstp x29, x30, [sp, #-112]!\n\tstp x0, x1, [sp, #16]\n\tstp x2, x3, [sp, #32]\n"
        "\tstp x4, x5, [sp, #48]\n\tstp x6, x7, [sp, #64]\n\tstp x8, x18, [sp, #80]\n\tbl hn_csc_event\n"
        "\tldp x0, x1, [sp, #16]\n\tldp x2, x3, [sp, #32]\n\tldp x4, x5, [sp, #48]\n\tldp x6, x7, [sp, #64]\n"
        "\tldp x8, x18, [sp, #80]\n\tldp x29, x30, [sp], #112\n"
        "\tmovz x16, #0x884c\n\tmovk x16, #0x40fa, lsl #16\n\tbr x16\n"
        ".popsection\n");
#endif
#endif /* HN42 */

/* v19: HN46 "Bird model from card" (birdmodel.inc). Its table entries follow C20A's, and its file buffer lies where the
 * HN36 test log keeps its ring: a log twin needs another buffer first (and more code room: 0x40A12000..0x40A1A000). */
#if !C20A
#error "HN46: the table entries at +0x40 follow the C20A ones"
#endif
#if RATE_LOG
#error "HN46: buffer at 0x40A20000 overlaps the HN36 log"
#endif
#include "birdmodel.inc"
#include "detrate.inc"               /* HN48 Detection 60/s */
#include "zoom.inc"                  /* HN51 Zoomed look */
#include "grayjpeg.inc"
#include "c20turbo.inc"              /* HN49 Turbo RAW for C20 */

__asm__(".pushsection .text.entry,\"ax\",%progbits\n"
        ".globl nvme_table\n"
        "nvme_table:\n"
        "  b nvme_passthru\n"
        "  ret\n"
        "  ret\n"
        "  ret\n"
        "  b nvme_mark\n"
        "  .word 0x444d564e\n"           /* 'NVMD' */
#if RATE_LOG
        "  b rl_frame\n"                  /* +0x18 */
        "  b rl_rate\n"                   /* +0x1c */
        "  b rl_save\n"                   /* +0x20 */
        "  .word 0x31544152\n"           /* +0x24 'RAT1' */
        "  b rl_write\n"                  /* +0x28 (v3) */
#elif HN42
        "  ret\n  ret\n  ret\n  .word 0\n  ret\n"   /* +0x18..+0x28: the log's entries, unused */
#endif
#if HN42
        "  b hn_gate\n"                   /* +0x2c HN42 writer gate (h6/h7, v17.0) */
        "  .word 0x32344e48\n"           /* +0x30 'HN42' */
#if C20A
        "  b c20_row_entry\n"             /* +0x34 v18: the RAW extras C20 row was toggled */
        "  .word 0x41303243\n"           /* +0x38 'C20A' */
#endif
#endif
        "  .word 0\n"                   /* +0x3c free */
        "  b bird_set\n"                /* +0x40 HN46 bird model row: toggle (w0 = want) -> w0 = state */
        "  b bird_state\n"              /* +0x44 */
        "  .word 0x36344e48\n"          /* +0x48 'HN46' */
        "  b zm_set\n"                  /* +0x4c HN51 Zoomed look row: toggle (w0 = want) -> w0 = state */
        "  b zm_state\n"                /* +0x50 */
        "  .word 0x31354e48\n"          /* +0x54 'HN51' */
        "  b rate_set\n"                /* +0x58 HN48 detection 60/s row: toggle (w0 = want) -> w0 = state */
        "  b rate_state\n"              /* +0x5c */
        "  .word 0x38344e48\n"          /* +0x60 'HN48' */
        "  b ct_skip\n"                 /* +0x64 HN49 Turbo RAW for C20: w0 = 1 if photo x0 = R is a skipped one */
        "  .word 0x39344e48\n"          /* +0x68 'HN49' */
        "  .word 0, 0, 0\n"             /* +0x6c..+0x74 not used */
        "  b ct_file\n"                 /* +0x78 HN55 C20 file written: w0 = C20 / gray / more / held for photo record x0 = M */
        "  .word 0x35354e48\n"          /* +0x7c 'HN55' */
        ".popsection\n");
