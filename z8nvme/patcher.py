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
                                     (0x403EC2DC, 0x40FBA274, 'hn_icon_entry', 'UI pre-capture icon state call')):
            t = int(symbols[sym]['va'], 16)
            put(va, bl_(va, t), bl_(va, stock), 'HN45: %s %s -> %s' % (what, hex(stock), sym))
    out.append(dict(offset=CODE_AT - BASE, old=bytes(len(code)), new=code, purpose='z8nvme: code (HN29 Fast card writes)'))
    return out
