"""z8nvme, HN29 "Fast card writes" (see nvme.c): the NVMe pass-through pointer; with HN42 (v17.0) also CSC's
shutter-line callback and its event handler (without the HN36 test log); with HN45 (v17.3) the per-shot sound and
release-indicator calls and the UI's pre-capture icon state call.

Photo/RAW selections only: the unit (0x40A12000) and its RAM alias page lie in the video groups' area.
"""
import struct
from z8prores.package import require

BASE = 0x40160000
CODE_AT, CODE_END = 0x40A12000, 0x40A1A000


def _movz(rd, imm):
    return struct.pack('<I', 0xD2800000 | (imm << 5) | rd)


def _movk16(rd, imm):
    return struct.pack('<I', 0xF2A00000 | (imm << 5) | rd)


def edits(eg, code, symbols):
    table = int(symbols['nvme_table']['va'], 16)
    require(table == CODE_AT and CODE_AT + len(code) <= CODE_END, 'z8nvme: unit placement')
    require(code[0x14:0x18] == b'NVMD', 'z8nvme: table magic')
    require(not any(eg[CODE_AT - BASE:0x40A1B000 - BASE]), 'z8nvme: code/state area not free')
    out = []

    def put(va, new, old, why):
        off = va - BASE
        require(eg[off:off + len(old)] == old, 'z8nvme: stock bytes differ at ' + hex(va))
        out.append(dict(offset=off, old=old, new=new, purpose='z8nvme: ' + why))

    put(0x40271F48, _movz(9, table & 0xFFFF), _movz(9, 0x78B0), 'NVMe pass-through pointer (stock 0x402778b0), low half')
    put(0x40271F70, _movk16(9, table >> 16), _movk16(9, 0x4027), 'NVMe pass-through pointer, high half')
    if 'rl_frame_msg' in symbols:            # HN36 test log (03.12.z1/z2): frame messages through rl_frame_msg
        require(code[0x24:0x28] == b'RAT1', 'z8nvme: HN36 log table')
        require(not any(eg[0x40A20000 - BASE:0x40A50000 - BASE]), 'z8nvme: HN36 log area not free')
        t = int(symbols['rl_frame_msg']['va'], 16)
        for va in (0x40F6D838, 0x40F6DF54):
            put(va, _movz(0, t & 0xFFFF) + _movk16(0, t >> 16), _movz(0, 0xBCC8) + _movk16(0, 0x40F7),
                'HN36 test log: frame message handler 0x40f7bcc8 -> rl_frame_msg')
        if 'rl_drive_entry' in symbols:       # HN36 log v2 (03.12.z4): the drive request's rate call
            d = int(symbols['rl_drive_entry']['va'], 16)
            def bl(at, to):
                return struct.pack('<I', 0x94000000 | (((to - at) // 4) & 0x3FFFFFF))
            put(0x41162F70, bl(0x41162F70, d), bl(0x41162F70, 0x41174864), 'HN36 test log v2: drive request rate call -> rl_drive_entry')
        if 'rl_ev_csc' in symbols:            # HN36 log v3 (03.12.z5): module event handlers through logging wrappers
            c = int(symbols['rl_ev_csc']['va'], 16)
            r = int(symbols['rl_ev_crc']['va'], 16)
            put(0x40FA8328, _movz(20, c & 0xFFFF), _movz(20, 0x884C), 'HN36 log v3: CaptureStateControlService handler, low')
            put(0x40FA8330, _movk16(20, c >> 16), _movk16(20, 0x40FA), 'HN36 log v3: CaptureStateControlService handler, high')
            put(0x40FAC114, _movz(0, c & 0xFFFF) + _movk16(0, c >> 16), _movz(0, 0x884C) + _movk16(0, 0x40FA),
                'HN36 log v3: CaptureStateControlService handler (second use)')
            put(0x40F9530C, _movz(1, r & 0xFFFF), _movz(1, 0x5374), 'HN36 log v3: ContinuousReleaseControl handler, low')
            put(0x40F95318, _movk16(1, r >> 16), _movk16(1, 0x40F9), 'HN36 log v3: ContinuousReleaseControl handler, high')
        if 'kl_key_0' in symbols:             # HN42 phase 1 log v9 (03.12.h2): key-handler calls, log only
            def bk(at, to, link):
                d = (to - at) // 4
                require(-(1 << 25) <= d < (1 << 25), 'z8nvme: branch range at ' + hex(at))
                return struct.pack('<I', (0x94000000 if link else 0x14000000) | (d & 0x3FFFFFF))
            for k, (va, link) in enumerate(((0x40D53B44, True), (0x40D53CA4, False), (0x40D54284, True))):
                s_ = int(symbols['kl_key_%d' % k]['va'], 16)
                put(va, bk(va, s_, link), bk(va, 0x40D57B50, link),
                    'HN42 phase 1 log v9: key handler call %d -> kl_key_%d (log only)' % (k, k))
        if 'rl_jn' in symbols:                # HN36 log v8 (03.12.l4): the chain that ends in event 0x040d0017
            def bx(at, to, link):
                d = (to - at) // 4
                require(-(1 << 25) <= d < (1 << 25), 'z8nvme: branch range at ' + hex(at))
                return struct.pack('<I', (0x94000000 if link else 0x14000000) | (d & 0x3FFFFFF))
            join = 0x40F7D150                 # CaptureService join; all 14 direct calls (no other reference exists)
            sites = ((0x40F6C91C, 0), (0x40F6F7B4, 1), (0x40F8DC00, 1), (0x40F8DC64, 1), (0x40F8DD18, 1), (0x40F8DD38, 1),
                     (0x40F8DFFC, 1), (0x40F8E1A0, 1), (0x40F8E1F8, 1), (0x40F8E900, 0), (0x40F8F660, 1), (0x40F8F668, 1),
                     (0x40F9261C, 0), (0x40F9269C, 0))
            for k, (va, link) in enumerate(sites):
                s = int(symbols['rl_jn_%d' % k]['va'], 16)
                put(va, bx(va, s, link), bx(va, join, link), 'HN36 log v8: CaptureService join call %d -> rl_jn_%d' % (k, k))
            hooks = (('rl_ev_clch', 0x40F6BF64, 'CL/CH module front-end event handler',
                      ((0x40F6BC1C, 0x40F6BC20, 19), (0x40F6BD18, 0x40F6BD1C, 20))),
                     ('rl_ev_fe', 0x4102D484, 'front-end event handler',
                      ((0x4102B7D4, 0x4102B7D8, 0), (0x4102D1D4, 0x4102D1D8, 0), (0x4102D288, 0x4102D28C, 0),
                       (0x4102D6A4, 0x4102D6A8, 2))),
                     ('rl_ev_still', 0x40F43A84, 'still-capture task event-flag handler', ((0x40F43704, 0x40F4370C, 1),)))
            for sym, stock, what, regs in hooks:
                t = int(symbols[sym]['va'], 16)
                require(t >> 32 == 0, 'z8nvme: wrapper address')
                for lo_va, hi_va, rd in regs:
                    put(lo_va, _movz(rd, t & 0xFFFF), _movz(rd, stock & 0xFFFF), 'HN36 log v8: %s -> %s, low' % (what, sym))
                    put(hi_va, _movk16(rd, t >> 16), _movk16(rd, stock >> 16), 'HN36 log v8: %s -> %s, high' % (what, sym))
    if 'rl_tk_0' in symbols:                  # HN36 log v12 (03.12.t2): sensor-drive still block timing (CH20_TIMING.md 9.7)
        def bk2(at, to):
            d = (to - at) // 4
            require(-(1 << 25) <= d < (1 << 25), 'z8nvme: branch range at ' + hex(at))
            return struct.pack('<I', 0x94000000 | (d & 0x3FFFFFF))
        blr_x8 = struct.pack('<I', 0xD63F0100)
        tsites = ((0x40F58068, 0, 0x40F5ABE4, 'wait 0x1000000'), (0x40F580FC, 1, 0x40F5ABE4, 'wait 0x100000'),
                  (0x40F58180, 2, 0x40F5ABE4, 'wait flag 2'), (0x40F5814C, 3, 0x40D2D654, 'DELAY'),
                  (0x40F581A4, 4, 0x41158648, 'driver still end'), (0x40F581A8, 5, 0x40F5B2A0, '0x40f5b2a0'),
                  (0x40F581E0, 6, 0x40F5B228, 'pin switch 0x40f5b228'), (0x40F581FC, 7, None, 'post still finished (blr x8)'),
                  (0x40F6F7B4, 8, 0x40F7D150, 'CaptureService join bit 1 (0x0411000f)'),
                  (0x40F57FCC, 9, None, 'still block first post (blr x8)'),
                  # log v13 (03.12.t3): CH's still path, the drive task's event bit 16 handler
                  (0x40F567A8, 10, 0x40C7C778, 'bit 16 A: t_base := now'), (0x40F567D4, 11, 0x40D2D654, 'bit 16 A: DELAY(1)'),
                  (0x40F569A4, 12, 0x41158598, 'bit 16 A: driver still start'), (0x40F569A8, 13, 0x40F5B2A0, 'bit 16 A: 0x40f5b2a0'),
                  (0x40F56A0C, 14, None, 'bit 16 A: post +2 (blr x8)'), (0x40F56A30, 15, 0x40F5ABE4, 'bit 16 A: wait 0x100000'),
                  (0x40F56ACC, 16, 0x40D2D654, 'bit 16 A: DELAY(duration)'), (0x40F56AE4, 17, 0x40F5ABE4, 'bit 16 A: wait flag 2'),
                  (0x40F56AE8, 18, 0x41158648, 'bit 16 A: driver still end'), (0x40F56AEC, 19, 0x40F5B2A0, 'bit 16 A: 0x40f5b2a0 after end'),
                  (0x40F56874, 20, 0x40F602D8, 'bit 16 B: 0x40f602d8'), (0x40F56934, 21, None, 'bit 16 B: post +1 (blr x8)'),
                  (0x40F5694C, 22, 0x40C7C778, 'bit 16 B: t_base := now'), (0x40F5699C, 23, 0x40D2D654, 'bit 16 B: DELAY(duration)'),
                  (0x40F56B14, 24, 0x40F5ABE4, 'bit 16 B: wait flag 2'), (0x40F56B18, 25, 0x41158648, 'bit 16 B: driver still end'),
                  (0x40F56B1C, 30, 0x40F5B2A0, 'bit 16 B: 0x40f5b2a0 after end'), (0x40F56B50, 26, None, 'bit 16 B: post +0x7d (blr x8)'),
                  (0x40F56B54, 27, 0x40F64C08, 'bit 16: 0x40f64c08'), (0x40F56B8C, 28, 0x40F5B228, 'bit 16: pin switch 0x40f5b228'),
                  (0x40F56BB8, 29, None, 'bit 16: post still finished (blr x8)'))
        for va, k, stock, what in tsites:
            if 'rl_tk_%d' % k not in symbols:
                continue                      # t2 had sites 0..9 only
            t_ = int(symbols['rl_tk_%d' % k]['va'], 16)
            put(va, bk2(va, t_), bk2(va, stock) if stock else blr_x8, 'HN36 log v12: %s -> rl_tk_%d' % (what, k))
    if 'hn_line_entry' in symbols:            # HN42 (03.12.h4..h7, v17.0): CH 20 burst from the half-press, write window
        require(code[0x30:0x34] == b'HN42' and 'hn_gate' in symbols, 'z8nvme: HN42 gate table entry')
        require(not any(eg[0x40A1B000 - BASE:0x40A20000 - BASE]), 'z8nvme: HN42 state area (RAM alias of 0x40A1B000) not free')
        t = int(symbols['hn_line_entry']['va'], 16)
        require(t >> 32 == 0, 'z8nvme: wrapper address')
        put(0x40FD901C, _movz(9, t & 0xFFFF), _movz(9, 0x9350), 'HN42: CSC shutter-line callback 0x40fd9350 -> hn_line_entry, low')
        put(0x40FD9020, _movk16(9, t >> 16), _movk16(9, 0x40FD), 'HN42: CSC shutter-line callback -> hn_line_entry, high')
        if 'rl_ev_csc' not in symbols:        # without the test log: HN42's own CSC event wrapper at the same sites
            c = int(symbols['hn_ev_csc']['va'], 16)
            require(c >> 32 == 0, 'z8nvme: wrapper address')
            put(0x40FA8328, _movz(20, c & 0xFFFF), _movz(20, 0x884C), 'HN42: CaptureStateControlService handler -> hn_ev_csc, low')
            put(0x40FA8330, _movk16(20, c >> 16), _movk16(20, 0x40FA), 'HN42: CaptureStateControlService handler -> hn_ev_csc, high')
            put(0x40FAC114, _movz(0, c & 0xFFFF) + _movk16(0, c >> 16), _movz(0, 0x884C) + _movk16(0, 0x40FA),
                'HN42: CaptureStateControlService handler -> hn_ev_csc (second use)')
    if 'hn_snd_entry' in symbols:             # HN45 (v17.3): quiet half-press phase + pre-capture icon in CH
        require('hn_line_entry' in symbols, 'z8nvme: HN45 needs HN42')

        def bl_(at, to):
            d = (to - at) // 4
            require(-(1 << 25) <= d < (1 << 25), 'z8nvme: branch range at ' + hex(at))
            return struct.pack('<I', 0x94000000 | (d & 0x3FFFFFF))
        for va, stock, sym, what in ((0x40F6CFF0, 0x40F9CCCC, 'hn_snd_entry', 'per-shot shutter-sound call'),
                                     (0x40F6D074, 0x40F9B780, 'hn_blk_entry', 'per-shot release-indicator call'),
                                     (0x403EC2DC, 0x40FBA274, 'hn_icon_entry', 'UI pre-capture icon state call'),
                                     (0x40F6E174, 0x40F9CD54, 'hn_end_entry', 'k3: burst-end shutter-sound call'),
                                     (0x40FD3A0C, 0x40FDE5EC, 'hn_area_entry', 'HN53: burst check of an AF-area change'),
                                     (0x40D4311C, 0x40D4DF58, 'hn_btn_entry', 'HN53: press gate of the buttons and dials'),
                                     (0x40D3C948, 0x40D4DF58, 'hn_key_entry', 'HN53: release check, second caller'),
                                     (0x40D4358C, 0x40D4DF58, 'hn_key_entry', 'HN53: release check, third caller'),
                                     (0x40FCCDF8, 0x40FBDD38, 'hn_photo_end_entry', 'HN53: settings commit after a photo')):
            t = int(symbols[sym]['va'], 16)
            put(va, bl_(va, t), bl_(va, stock), 'HN45: %s %s -> %s' % (what, hex(stock), sym))
    # HN46 (v19): no site of its own; the RAW extras row calls table +0x40 / +0x44 (z8precapture/menu/hooks.S)
    require('bird_set' in symbols and code[0x48:0x4C] == b'HN46', 'z8nvme: HN46 bird model table entries')
    require('rl_frame_msg' not in symbols, 'z8nvme: HN46 buffer overlaps the HN36 log')
    require(not any(eg[0x40A20000 - BASE:0x40A33000 - BASE]), 'z8nvme: HN46 buffer area (RAM alias of 0x40A20000) not free')
    # HN48 detection 60/s: the request function's call of the state selector, see detrate.inc
    require('af_set' not in symbols and 'probe_run' not in symbols, 'z8nvme: the AF timing log is for test builds only')
    require('rate_set' in symbols and code[0x60:0x64] == b'HN48', 'z8nvme: HN48 table entries')
    require(not any(eg[0x40A32F00 - BASE:0x40A32F40 - BASE]), 'z8nvme: HN48 state (RAM alias of 0x40A32F00) not free')
    va = 0x410FA1BC; t = int(symbols['rate_sel_entry']['va'], 16)
    bl48 = lambda to: struct.pack('<I', 0x94000000 | (((to - va) // 4) & 0x3FFFFFF))
    put(va, bl48(t), bl48(0x410F9EC4), 'HN48 detection 60/s: state selector call in the subject-search request -> rate_sel_entry')
    # HN51 zoomed look (v19.0 beta 3, ZOOM_LOOK_PLAN.md step 4): calls the stock code makes anyway, see zoom.inc
    require('zm_send_entry' in symbols and code[0x54:0x58] == b'HN51', 'z8nvme: HN51 table entries')
    require(not any(eg[0x40A33000 - BASE:0x40A34000 - BASE]), 'z8nvme: HN51 state (RAM alias of 0x40A33000) not free')
    def br51(at, to, link):
        d = (to - at) // 4
        require(-(1 << 25) <= d < (1 << 25), 'z8nvme: branch range at ' + hex(at))
        return struct.pack('<I', (0x94000000 if link else 0x14000000) | (d & 0x3FFFFFF))
    for va, old, sym, link, what in ((0x40FEA4D4, 0x40FE73C8, 'zm_send_entry', False, 'bird job sender (tail call)'),
                                     (0x40FE752C, 0x40C9A38C, 'zm_alloc_entry', True, 'bird job work-area allocation'),
                                     (0x40FEA228, 0x40FE76A8, 'zm_res_entry', True, 'bird result, first call'),
                                     (0x40FEA288, 0x40FE76A8, 'zm_res_entry', True, 'bird result, second call'),
                                     (0x40FE9E8C, 0x40FEEDF4, 'zm_ctrl_entry', True, 'subject controller (AF-area code, AF area, mode)')):
        put(va, br51(va, int(symbols[sym]['va'], 16), link), br51(va, old, link), 'HN51 zoomed look: %s -> %s' % (what, sym))
    # HN49 Turbo RAW for C20 (C20_TURBO_RAW.md): the preparation job's call and the second pass of the two still pipelines
    require('ct_pass2' in symbols and code[0x68:0x6C] == b'HN49', 'z8nvme: HN49 table entries')
    require(code[0x7C:0x80] == b'HN55', 'z8nvme: HN55 table entry')
    t = int(symbols['ct_prep_entry']['va'], 16)
    put(0x40EA9BB8, struct.pack('<I', 0x94000000 | (((t - 0x40EA9BB8) // 4) & 0x3FFFFFF)),
        struct.pack('<I', 0x94000000 | (((0x40E87C54 - 0x40EA9BB8) // 4) & 0x3FFFFFF)), 'HN49: preparation job call 0x40e87c54 -> ct_prep_entry')
    for va in (0x44F35198, 0x44F49698):
        put(va, struct.pack('<Q', int(symbols['ct_pass2']['va'], 16)), struct.pack('<Q', 0x40EAAFC0), 'HN49: second pass of the still pipeline -> ct_pass2')
    if 'c20_rule_entry' in symbols:           # v18 (c20a): C20 = CH 20 + HN42; CH stays stock (C20_CH20_ALIAS.md)
        require('hn_line_entry' in symbols, 'z8nvme: C20 needs HN42')
        require(code[0x38:0x3C] == b'C20A', 'z8nvme: C20 table entry')
        require(not any(eg[0x40A1F000 - BASE:0x40A20000 - BASE]), 'z8nvme: C20 state area (RAM alias of 0x40A1F000) not free')

        def br_(at, to, link):
            d = (to - at) // 4
            require(-(1 << 25) <= d < (1 << 25), 'z8nvme: branch range at ' + hex(at))
            return struct.pack('<I', (0x94000000 if link else 0x14000000) | (d & 0x3FFFFFF))
        for va, stock, sym, link, what in (
                (0x410D62E8, 0x410EA70C, 'c20_rule_entry', True, 'rule engine dispatcher call (R: C20 6 -> CH 1 before the rule)'),
                (0x41013058, 0x41015D6C, 'c20_store_entry', True, 'core setter store (S: C20 flag with 0x0600010A)'),
                (0x403EC398, 0x410D5EC8, 'c20_ui_entry', False, 'UI setting get (U: 0x0600010A reads 6 in C20)'),
                (0x403F6AE0, 0x406B594C, 'c20_batch_entry', False, 'UI batch get for the displays (B: 0x0600010A reads 6 in C20)'),
                (0x40D4923C, 0x40D4E2CC, 'c20_dial_entry', True, 'release-mode button + main dial: positions (D1: C20 / CH by the flag)'),
                (0x40D4A944, 0x40D52784, 'c20_dial_kind_entry', True, 'release-mode button + sub dial: kind (D2: 6 in C20)')):
            t = int(symbols[sym]['va'], 16)
            put(va, br_(va, t, link), br_(va, stock, link), 'C20: %s %s -> %s' % (what, hex(stock), sym))
        t = int(symbols['c20_speed_entry']['va'], 16)
        put(0x44E95B18, struct.pack('<Q', t), struct.pack('<Q', 0x40F11320),
            'C20: derived calculator of 0x040021BE (effective CH speed) 0x40f11320 -> c20_speed_entry (V: 20 fps in C20)')
    out.append(dict(offset=CODE_AT - BASE, old=bytes(len(code)), new=code, purpose='z8nvme: code (HN29 Fast card writes)'))
    return out
