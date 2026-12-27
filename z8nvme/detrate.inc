/* HN48 "Detection 60/s" (RAW extras row; PLAN_V19_V20.md 19.4): subject detection on every live-view frame that carries a
 * detection image (every 2nd frame at 120 fps) instead of every 4th. v2 (test build 03.12.q4): 1-frame states.
 *
 * Stock: the subject-search request 0x410FA16C asks the state selector 0x410F9EC4 for the detection state of each live-view
 * frame. A detection cycle lasts 1, 2 or 4 frames by state; at 120 fps S/CL/CH (and C20) get 0x206 and C120 gets 0x21C, both
 * 4 frames (30/s). n9 swapped them to the 2-frame 0x207/0x218: still 30/s, because a 2-frame cycle ends at ~18 ms, just after
 * the next detection image (16.7 ms; probe 03.12.q3). v2 swaps to the 1-frame states, which the stock selector uses below
 * 50 fps (it picks X or X+1 by frame rate): their step lists are the 2-frame state's first half alone (AI job, frame steps,
 * lists A/B/C), done at ~6 ms. Stock at 120 fps runs only single 1-frame cycles (0x20D); 60/s kept up is to be shown.
 * Swapping the selector's answer is enough: masks, controller record, steps and start values all follow the state.
 *
 * Saved (03.12.q6, user 2026-12-16: "leave the switch default to last state going forward to enable easy testing"): bit 3 of
 * byte 0xA03D732A6 (0x80 | bit 0 Fast card writes | bit 1 Continue when buffer full Off | bit 3 this row; bit 2 was HN42's
 * row until v17.4 and is not read). The row shows the saved state. After power-on RT is clear and the selector stays stock
 * until the session's first half-press (CSC event 0x0408001A, hn_ev): a saved On becomes active there. A toggle in the
 * menu acts at once, as before. Until then the hook reads one word (RT->active) and goes on to the stock selector.
 * Hook (z8nvme/patcher.py): bl 0x410F9EC4 at 0x410FA1BC (in the request function; x0 = frame).
 * Session check (q8; q6/q7 crashed after a start-up): RT lies in the RAM alias, which survives the power switch off/on (standby
 * wake), while the counter restarts at every start. Every live-view frame notes the counter; a counter that went back, or no
 * live-view frame for more than 2 s (menus, playback), makes the row inactive again (stock states) until the next half-press
 * (v19.0 beta 3: RT->active bit 2 = HN51 Zoomed look hooks armed, set with bit 0 when that row is On, cleared with bit 0; zoom.inc)
 * (rate_half) or a toggle. So after every start nothing is active before the session's first half-press. */
typedef struct {
    u32 active, magic, on, uses, calls, swaps, last, ends;
    u64 seen;                             /* counter at the last live-view frame */
    u32 pad[6];
} rt_t;
_Static_assert(sizeof(rt_t) == 0x40u, "HN48 state");
#define RT_AT ALIAS(0x40A32F00ul)
#define RT ((volatile rt_t *)RT_AT)
#define RT_MAGIC 0x38344e48u              /* 'HN48' */
#define SELECT ((u32 (*)(u64))0x410F9EC4ul)
_Static_assert(RT_AT == 0xa10032f00ul, "the hook reads this address (rt_active)");

static u32 rt_swap(u32 st) {
    switch (st) {                         /* v2: to the 1-frame state */
    case 0x206u: case 0x207u: return 0x208u;   /* S, CL, CH, C20 half-press: >= 100 fps / 50-100 fps */
    case 0x209u: return 0x20Au;                /* S/CL/CH viewfinder without half-press */
    case 0x21Cu: case 0x218u: return 0x219u;   /* C120 / C30, C60 */
    case 0x210u: return 0x211u;
    case 0x20Bu: case 0x20Cu: return 0x208u;   /* v3 (q7): the frames before a photo in CH/C20 bursts and S shots: 0x20B/0x20C run
                                                * no detection network (services 0x700) and 0x20B refuses images <= 24 ms before
                                                * a photo; with 0x208 the 2nd image per C20 photo (16.6 ms) gets its own cycle */
    }
    return st;
}
static u32 rt_fresh(void) {
    u64 c = cnt(), l = RT->seen, f = cntfrq();
    return c >= l ? c - l <= 2u * f : l - c <= f / 100u;       /* 10 ms: another task wrote "seen" a moment ago */
}
__attribute__((used)) u32 rate_sel(u64 frame) {
    u32 st = SELECT(frame), use = st, a = RT->active;
    if (a & 1u) {
        if (rt_fresh()) { RT->seen = cnt(); use = rt_swap(st); }
        else { RT->active &= ~5u; RT->ends++; }                 /* a new session, or live view paused: stock again (the zoom too) */
    }
    if (RT->magic == RT_MAGIC) { RT->calls++; if (use != st) RT->swaps++; }
    return use;
}
#define RT_BYTE 0xa03d732a6ul
#define RT_SAVED 8u
static u32 rt_saved(void) { u32 b = R8(RT_BYTE); return (b & 0x80u) && (b & RT_SAVED); }
static void rt_save(u32 on) {
    u32 b = R8(RT_BYTE), n;
    if (!(b & 0x80u)) { if (!on) return; b = 0x81u; }     /* never set: Fast card writes On, Continue On (their defaults) */
    n = on ? (b | RT_SAVED) : (b & ~RT_SAVED);
    if (n != b) *(volatile u8 *)RT_BYTE = (u8)n;
}
__attribute__((used)) u32 rate_state(void) { return rt_saved(); }
static u32 zm_arm(void);                  /* zoom.inc */
__attribute__((used)) u32 rate_set(u32 want) {
    if (RT->magic != RT_MAGIC) {          /* first use */
        for (u32 i = 1; i < sizeof(rt_t) / 4; i++) ((volatile u32 *)RT)[i] = 0;
        RT->magic = RT_MAGIC; RT->active = 0;
    }
    RT->on = want ? 1u : 0u;
    if (want) RT->uses++;
    RT->seen = cnt();
    __asm__ volatile("dsb sy" ::: "memory");
    RT->active = RT->on ? 1u | zm_arm() : 0u;   /* the zoom hooks with it when that row is On */
    rt_save(RT->on);
    return rate_state();
}
/* At CSC's half-press event (hn_ev, task context): a saved On that is not active yet in this power-on session. */
static void rate_half(void) {
    if (!rt_saved()) return;
    if (RT->active & 1u) RT->seen = cnt();                     /* e.g. the half-press that leaves the menu */
    else rate_set(1u);
}
/* Entry: keeps x18; with RT->active 0 it continues in the stock selector with the stock return address. */
__asm__(".pushsection .text.rt,\"ax\",%progbits\n"
        ".globl rate_sel_entry\n.type rate_sel_entry,%function\n"
        "rate_sel_entry:\n\tmovz x17, #0x2f00\n\tmovk x17, #0x1003, lsl #16\n\tmovk x17, #0xa, lsl #32\n\tldr w16, [x17]\n\tcbz w16, 1f\n"
        "\tstp x29, x30, [sp, #-32]!\n\tstr x18, [sp, #16]\n\tbl rate_sel\n\tldr x18, [sp, #16]\n\tldp x29, x30, [sp], #32\n\tret\n"
        "1:\tmovz x16, #0x9ec4\n\tmovk x16, #0x410f, lsl #16\n\tbr x16\n"
        ".popsection\n");
