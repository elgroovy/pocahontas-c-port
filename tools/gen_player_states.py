"""Decodes the simple player state templates straight from the ROM and writes src/game/player/player_states_data.c.
A player state template (ROM +0xC state script, +0x10 init script, +0x18 inline controller code) usually follows a fixed shape:
  controller = list of tests (btst / mask) each followed by "enter template X";
  init       = a few stores (state id, event clears, sprite spawn);
  state      = velocity approach calls, ledge checks, standing move.
This tool recognises exactly those shapes and emits them as data; anything else is marked MANUAL and ported by hand (player/*.c).
No game data is written: only template addresses, event bit numbers and constants. usage: python tools/gen_player_states.py"""
import os, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rom = open(os.path.join(root, "gen/rom.bin"), "rb").read()
u8 = lambda a: rom[a]
u16 = lambda a: (rom[a] << 8) | rom[a + 1]
u32 = lambda a: (u16(a) << 16) | u16(a + 2)
s16 = lambda a: u16(a) - 0x10000 if u16(a) & 0x8000 else u16(a)
ENTER = 0x786EE; SPAWN_LIST = 0x75204; APPROACH = 0x7162E; MOVE = 0x3759C; LEDGE_A = 0x42BE8; LEDGE_B = 0x42EF6; TRIGGER = 0x3FC5E
APPROACH_LONG = 0x7162E
MEEKO_FIND = 0x42A44; MEEKO_MOVE = 0x56AF2; MEEKO_FLOOR_LINE = 0x58DC2; MEEKO_ACQUIRE = 0x5AC44; MEEKO_STEP = 0x5B218
PROBE = 0x3754E; PLAY_STATE_SOUND = 0x375EC; AUDIO_PLAY = 0x72AE8; MOVE_LOW = 0x375DC; SLOPE_VEL = 0x374E6

s8 = lambda v: v - 256 if v & 0x80 else v

def lea_target(a):
    """lea d16(pc),a2 (45FA) / lea abs.l,a2 (45F9) / lea abs.l,a0 (41F9) / lea d16(pc),a0 (41FA): returns (target, length) or None"""
    op = u16(a)
    if op in (0x45FA, 0x41FA): return a + 2 + s16(a + 2), 4
    if op in (0x45F9, 0x41F9): return u32(a + 2) & 0xFFFFFF, 6
    return None

def go_block(a):
    if u16(a) == 0x2469 and u16(a + 2) == 0x000C and u16(a + 4) == 0x426A and u16(a + 6) == 0x005A:
        t = lea_target(a + 8)
        if t and u16(a + 8 + t[1]) == 0x4EF9 and u32(a + 10 + t[1]) == ENTER:
            return t[0], 8 + t[1] + 6
    return None

def call_block(a):
    """bsr.w sub (6100) or jsr abs.l (4EB9) -> (target, length)"""
    if u16(a) == 0x6100: return a + 2 + s16(a + 2), 4
    if u16(a) == 0x4EB9: return u32(a + 2) & 0xFFFFFF, 6
    return None

def branch(a):
    """returns (kind, length): kind 'beq' or 'bne' (skip when equal / not equal)"""
    op = u16(a); hi = op >> 8
    if hi in (0x67, 0x66):
        return ('beq' if hi == 0x67 else 'bne'), (2 if (op & 0xFF) not in (0, 0xFF) else 4)
    return None

def sound_block(a):
    """tst.b -$6E24(a5) ; beq.s ; moveq #id,d0 ; movem.l a0-a4,-(sp) ; jsr audio_play ; movem.l (sp)+,a0-a4 -> (sound id, length)"""
    if (u16(a) == 0x4A2D and u16(a + 2) == 0x91DC and (u16(a + 4) >> 8) == 0x67 and (u16(a + 6) >> 8) == 0x70 and u16(a + 8) == 0x48E7 and u16(a + 10) == 0x00F8
            and u16(a + 12) == 0x4EB9 and u32(a + 14) == AUDIO_PLAY and u16(a + 18) == 0x4CDF and u16(a + 20) == 0x1F00):
        return u16(a + 6) & 0xFF, 22
    return None

def go_keep(a):
    """lea X,a2 ; jmp ENTER (the animation frame request is not cleared): (target, length)"""
    t = lea_target(a)
    if t and u16(a + t[1]) == 0x4EF9 and u32(a + t[1] + 2) == ENTER: return t[0], t[1] + 6
    return None

def decode_rules(a, limit):
    """controller tests from a until rts; returns (rules, end, ok)"""
    rules = []
    while a < limit:
        if u16(a) == 0x4E75: return rules, a + 2, True
        cond = None
        if u16(a) == 0x0811 and (u16(a + 2) >> 8) == 0: cond = ('bit', 0, u16(a + 2) & 0xFF); n = 4
        elif u16(a) == 0x0829 and (u16(a + 2) >> 8) == 0: cond = ('bit', u16(a + 4), u16(a + 2) & 0xFF); n = 6
        elif u16(a) == 0x203C and u16(a + 6) in (0x8091, 0xC091):
            m = u32(a + 2)
            if u16(a + 6) == 0x8091 and u16(a + 8) == 0x4680: cond = ('all', (~m) & 0xFFFFFFFF, 0); n = 10
            elif u16(a + 6) == 0xC091: cond = ('and', m, 0); n = 8
        elif u16(a) == 0x2011 and u16(a + 2) == 0x0280 and u16(a + 8) == 0x0C80: cond = ('eq', u32(a + 4), u32(a + 10)); n = 14
        if not cond: return rules, a, False
        b = branch(a + n)
        if not b: return rules, a, False
        p = a + n + b[1]; snd = sound_block(p)
        if snd: p += snd[1]
        g = go_block(p); call = 0
        if not g:
            g = go_keep(p); call = 2
        if not g:
            g = call_block(p); call = 1
            if not g or g[0] == ENTER or snd: return rules, a, False
        if snd: call |= 0x10000 | (snd[0] << 8)
        kind, tgt = cond[0], g[0]
        if kind == 'bit': test = 'RULE_SET' if b[0] == 'beq' else 'RULE_CLEAR'
        elif kind == 'all': test = 'RULE_ALL'
        elif kind == 'eq':
            if b[0] != 'bne': return rules, a, False
            test = 'RULE_MASK_EQ'
        else: test = 'RULE_ANY' if b[0] == 'beq' else 'RULE_NONE'
        rules.append((test, cond[1], cond[2], tgt, call))
        a += (p - a) + g[1]
    return rules, a, False

def decode_ctrl(tpl):
    a = tpl + 0x18; init = u32(tpl + 0x10) & 0xFFFFFF
    # optional camera-line prefix: move.l -$6CFA(a5),d0 ; beq.s ; movea.l d0,a2 ; cmpi.w #4,6(a2) ; bne.w
    cam = None
    if u16(a) == 0x202D and u16(a + 2) == 0x9306:
        b = branch(a + 4)
        if b and u16(a + 4 + b[1]) == 0x2440 and u16(a + 6 + b[1]) == 0x0C6A and u16(a + 8 + b[1]) == 4 and u16(a + 10 + b[1]) == 6 and (u16(a + 12 + b[1]) >> 8) == 0x66:
            skip = branch(a + 12 + b[1])
            r1, end, ok = decode_rules(a + 12 + b[1] + skip[1], init)
            if not ok: return [], r1, False, 0, end
            r2, end2, ok2 = decode_rules(end, init)
            return r2, r1, ok2, end2, 0
    r, end, ok = decode_rules(a, init)
    return r, None, ok, end, 0

def decode_init(init, limit):
    iops = []; a = init; state_id = None; sprite = None; set_tpl = False; clear_ev = 0xFFFFFFFF; bclr = []; bset = []; clr6cfa = False
    while a < limit:
        op = u16(a)
        if op == 0x4E75: return dict(tail=0, iops=iops, state_id=state_id, sprite=sprite, set_tpl=set_tpl, clear=clear_ev, bclr=bclr, bset=bset, clr6cfa=clr6cfa), True
        if op == 0x137C and u16(a + 4) == 0x005E: state_id = u16(a + 2) & 0xFF; a += 6
        elif op == 0x0291:                                   # andi.l #mask,(a1): kept in order with the other stores
            m = u32(a + 2); iops.append(('IOP_CLEAR_EVENTS', m - (1 << 32) if m & 0x80000000 else m)); a += 6
        elif op in (0x08A9, 0x08E9) and u16(a + 4) != 0xFFFF:
            iops.append(('IOP_BIT_CLEAR' if op == 0x08A9 else 'IOP_BIT_SET', (u16(a + 4) << 8) | (u16(a + 2) & 0xFF))); a += 6      # bclr/bset #bit,disp(a1), in order
        elif op == 0x08A9: return dict(iops=iops, state_id=state_id, sprite=sprite, set_tpl=set_tpl, clear=clear_ev, bclr=bclr, bset=bset, clr6cfa=clr6cfa, tail=a), True
        elif op == 0x48E7 and u16(a + 2) == 0x00C8 and u16(a + 4) == 0x49E8 and u16(a + 6) == 0x14:
            t = lea_target(a + 8)
            if not t or u16(a + 8 + t[1]) != 0x4EB9 or u32(a + 10 + t[1]) != SPAWN_LIST or u16(a + 14 + t[1]) != 0x4CDF: return dict(iops=iops, state_id=state_id, sprite=sprite, set_tpl=set_tpl, clear=clear_ev, bclr=bclr, bset=bset, clr6cfa=clr6cfa, tail=a), True
            sprite = t[0]; a += 8 + t[1] + 10
        elif op >> 8 == 0x70 and u16(a + 2) >> 8 == 0x72 and u16(a + 4) == 0x4EBA and a + 6 + s16(a + 6) == PROBE:
            dx = s8(u16(a) & 0xFF); dy = s8(u16(a + 2) & 0xFF); iops.append(('IOP_PROBE', (dx << 16) | (dy & 0xFFFF))); a += 8
        elif op >> 8 == 0x70 and u16(a + 2) == 0x6100 and a + 4 + s16(a + 4) == PLAY_STATE_SOUND:
            iops.append(('IOP_SOUND', u16(a) & 0x7F)); a += 6
        elif op >> 8 == 0x70 and u16(a + 2) == 0x4EBA and a + 4 + s16(a + 4) == PLAY_STATE_SOUND:
            iops.append(('IOP_SOUND', u16(a) & 0x7F)); a += 6
        elif op >> 8 == 0x70 and u16(a + 2) == 0x4EB9 and u32(a + 4) == PLAY_STATE_SOUND:
            iops.append(('IOP_SOUND', u16(a) & 0x7F)); a += 8
        elif op == 0x223C and u16(a + 6) == 0x4EBA and a + 8 + s16(a + 8) == SLOPE_VEL: iops.append(('IOP_SLOPE_VEL', u32(a + 2))); a += 10
        elif op == 0x336D and u16(a + 2) == 0x92FA and u16(a + 4) == 0x97A0 and u16(a + 6) == 0x336D and u16(a + 8) == 0x92FC and u16(a + 10) == 0x97A2: iops.append(('IOP_RESTORE_ORIGIN', 0)); a += 12
        elif op == 0x42A9 and u16(a + 2) == 0x001C: iops.append(('IOP_CLEAR_GROUND', 0)); a += 4
        elif op == 0x1B7C and u16(a + 4) == 0x9312: iops.append(('IOP_HEALTH', u16(a + 2) & 0xFF)); a += 6
        elif op == 0x4A2D and u16(a + 2) == 0x91DC and u16(a + 4) >> 8 == 0x67 and a + 6 + (u16(a + 4) & 0xFF) == a + 22 and u16(a + 6) >> 8 == 0x70 and u16(a + 8) == 0x48E7 and u16(a + 10) == 0x00F8 and u16(a + 12) == 0x4EB9 and u32(a + 14) == AUDIO_PLAY and u16(a + 18) == 0x4CDF:
            iops.append(('IOP_SOUND_PLAIN', u16(a + 6) & 0x7F)); a += 22
        elif op == 0x3B69 and u16(a + 2) == 0x0022 and u16(a + 4) == 0x92FA and u16(a + 6) == 0x3B69 and u16(a + 8) == 0x0026 and u16(a + 10) == 0x92FC: iops.append(('IOP_SAVE_POS', 0)); a += 12
        elif op == 0x336D and u16(a + 2) == 0x92FA and u16(a + 4) == 0x0022 and u16(a + 6) == 0x336D and u16(a + 8) == 0x92FC and u16(a + 10) == 0x0026: iops.append(('IOP_RESTORE_POS', 0)); a += 12
        elif op == 0x3B6D and u16(a + 2) == 0x97A0 and u16(a + 4) == 0x9374: iops.append(('IOP_MEEKO_MARK_X', 0)); a += 6
        elif op == 0x3B6D and u16(a + 2) == 0x97A2 and u16(a + 4) == 0x92FE: iops.append(('IOP_MARK_Y', 0)); a += 6
        elif op == 0x303C and u16(a + 4) == 0xD06D and u16(a + 6) == 0x92E6 and u16(a + 8) == 0x3B40 and u16(a + 10) == 0xA914:
            v = u16(a + 2); iops.append(('IOP_CAMERA_X', v - 65536 if v & 0x8000 else v)); a += 12
        elif op == 0x303C and u16(a + 4) == 0xD06D and u16(a + 6) == 0x92E8 and u16(a + 8) == 0x3B40 and u16(a + 10) == 0xA916:
            v = u16(a + 2); iops.append(('IOP_CAMERA_Y', v - 65536 if v & 0x8000 else v)); a += 12
        elif op == 0x2B4A and u16(a + 2) == 0x92FA: set_tpl = True; a += 4
        elif op == 0x0869 and u16(a + 2) == 0x000B and u16(a + 4) == 4: iops.append(('IOP_FLIP', 0)); a += 6
        elif op == 0x237C and u16(a + 6) in (0x002A, 0x002E):
            v = u32(a + 2); v = v - (1 << 32) if v & 0x80000000 else v
            iops.append(('IOP_VEL_X' if u16(a + 6) == 0x002A else 'IOP_VEL_Y', v)); a += 8
        elif (op >> 8 == 0x70 or op == 0x203C):
            v = (u16(a) & 0xFF) if op >> 8 == 0x70 else u32(a + 2)
            if op >> 8 == 0x70 and v & 0x80: v -= 256
            b = a + (2 if op >> 8 == 0x70 else 6)
            if u16(b) == 0x0829 and u16(b + 2) == 0x000B and u16(b + 4) == 4:
                br = branch(b + 6); b2 = b + 6 + br[1] if br else 0
                if br and br[0] == 'beq' and u16(b2) == 0x4480 and u16(b2 + 2) == 0x2340 and u16(b2 + 4) == 0x002A:
                    iops.append(('IOP_VEL_X_MIRRORED', v)); a = b2 + 6; continue
            return dict(iops=iops, state_id=state_id, sprite=sprite, set_tpl=set_tpl, clear=clear_ev, bclr=bclr, bset=bset, clr6cfa=clr6cfa, tail=a), True
        elif op == 0x42AD and u16(a + 2) == 0x9306: clr6cfa = True; a += 4
        else: return dict(iops=iops, state_id=state_id, sprite=sprite, set_tpl=set_tpl, clear=clear_ev, bclr=bclr, bset=bset, clr6cfa=clr6cfa, tail=a), True
    return None, False

def decode_state_approach(a):
    """one approach call at a: returns ((field, target, step), None, end) or None"""
    step = target = field = None; b = a
    if u16(b) == 0x203C: step = u32(b + 2); b += 6
    elif (u16(b) >> 8) == 0x70: step = u16(b) & 0xFF; b += 2
    if step is None: return None
    if u16(b) == 0x223C: target = u32(b + 2); b += 6
    elif (u16(b) >> 8) == 0x72: target = u16(b) & 0xFF; target = target - 256 if target & 0x80 else target; b += 2
    elif u16(b) == 0x7200: target = 0; b += 2
    if target is None or (u16(b) >> 8) != 0x76: return None
    field = u16(b) & 0xFF; b += 2
    if u16(b) != 0x4EB9 or u32(b + 2) != APPROACH: return None
    return (field, target if target < 0x80000000 else target - (1 << 32), step), None, b + 6

SNAP_BLOCK = bytes.fromhex("2011028001000000670000462669000c246d936c37520022426b0024302b0022322b0026266b0018d053d26b00023b4097a03b4197a270000829000b00046700000444802340002a237c00000000002e")
def face_velocity_at(a):
    w = [u16(a + 2 * i) for i in range(16)]
    return (w[0] == 0x2669 and w[1] == 0x000C and w[2] == 0x4AAB and w[3] == 0x002A and w[4] == 0x6700 and w[6] == 0x08A9 and w[7] == 0x000B and w[8] == 4
            and w[9] == 0x4AAB and w[10] == 0x002A and w[11] == 0x6A00 and w[13] == 0x08E9 and w[14] == 0x000B and w[15] == 4)

def pad_approach_at(a):
    """three-way horizontal approach driven by the control word: returns (step, speed, length) or None"""
    def blk(b, mask):
        if not (u16(b) == 0x2011 and u16(b + 2) == 0x0280 and u32(b + 4) == mask and u16(b + 8) == 0x6700 and u16(b + 12) == 0x203C and u16(b + 18) == 0x223C and u16(b + 24) == 0x762A and u16(b + 26) == 0x4EB9 and u32(b + 28) == APPROACH_LONG and u16(b + 32) == 0x6000): return None
        return u32(b + 14), u32(b + 20)
    r1 = blk(a, 0x1000); r2 = blk(a + 36, 0x2000)
    if not r1 or not r2 or r1[0] != r2[0] or r2[1] != ((-r1[1]) & 0xFFFFFFFF): return None
    b = a + 72
    if u16(b) == 0x203C and u32(b + 2) == r1[0] and u16(b + 6) == 0x7200 and u16(b + 8) == 0x762A and u16(b + 10) == 0x4EB9 and u32(b + 12) == APPROACH_LONG: return r1[0], r1[1], 88
    return None

def decode_one_op(a):
    """one state operation at a: returns (op tuple, end) or None. op = (kind, field, target, step, table)"""
    op = u16(a)
    if op == 0x4EFA and a + 2 + s16(a + 2) == MOVE: return ('MOVE', 0, 0, 0, 0), a + 4
    if op == 0x4EF9 and u32(a + 2) == MOVE: return ('MOVE', 0, 0, 0, 0), a + 6
    if op == 0x4EFA and a + 2 + s16(a + 2) == MOVE_LOW: return ('MOVE_LOW', 0, 0, 0, 0), a + 4
    if op == 0x1B7C and u16(a + 4) == 0xA91C: return ('SET_CHARACTER', u16(a + 2) & 0xFF, 0, 0, 0), a + 6
    # tst.l $2E(a1) ; bmi.w skip ; bset #5,1(a1)
    if op == 0x4AA9 and u16(a + 2) == 0x002E and u16(a + 4) == 0x6B00 and u16(a + 8) == 0x08E9 and u16(a + 10) == 5 and u16(a + 12) == 1: return ('FALLING_CHECK', 0, 0, 0, 0), a + 14
    # drop check: move.w $26(a1),d0 ; sub.w -6D02(a5),d0 ; cmpi.w #K,d0 ; blt ; bset #5,1(a1)
    if op == 0x3029 and u16(a + 2) == 0x0026 and u16(a + 4) == 0x906D and u16(a + 6) == 0x92FE and u16(a + 8) == 0x0C40 and u16(a + 12) == 0x6D00 and u16(a + 16) == 0x08E9 and u16(a + 18) == 5 and u16(a + 20) == 1:
        return ('DROP_CHECK', u16(a + 10), 0, 0, 0), a + 22
    if op == 0x2029 and u16(a + 2) == 0x0026 and u16(a + 4) == 0x90AD and u16(a + 6) == 0x92FE and u16(a + 8) == 0x0C80 and u16(a + 14) == 0x6D00 and u16(a + 18) == 0x08E9 and u16(a + 20) == 5 and u16(a + 22) == 1:
        return ('DROP_CHECK', u32(a + 10), 1, 0, 0), a + 24
    if rom[a:a + len(SNAP_BLOCK)] == SNAP_BLOCK: return ('MEEKO_SNAP', 0, 0, 0, 0), a + len(SNAP_BLOCK)
    if face_velocity_at(a): return ('FACE_VELOCITY', 0, 0, 0, 0), a + 32
    pa = pad_approach_at(a)
    if pa: return ('PAD_APPROACH', pa[1] if pa[1] < 0x80000000 else pa[1] - (1 << 32), 0, pa[0], 0), a + pa[2]
    if op == 0x2669 and u16(a + 2) == 0x000C and u16(a + 4) == 0x4AAB and u16(a + 6) == 0x002E and u16(a + 8) == 0x6B00 and u16(a + 12) == 0x08E9 and u16(a + 14) == 5 and u16(a + 16) == 1: return ('FALLING_CHECK', 0, 0, 0, 0), a + 18
    if op == 0x6100 and a + 2 + s16(a + 2) == MEEKO_FLOOR_LINE: return ('MEEKO_FLOOR_LINE', 0, 0, 0, 0), a + 4
    if op == 0x6100 and a + 2 + s16(a + 2) == MEEKO_ACQUIRE: return ('MEEKO_ACQUIRE', 0, 0, 0, 0), a + 4
    if op == 0x6100 and a + 2 + s16(a + 2) == MEEKO_STEP: return ('MEEKO_STEP', 0, 0, 0, 0), a + 4
    r = decode_state_approach(a)
    if r: return ('APPROACH', r[0][0], r[0][1], r[0][2], 0), r[2]
    t = lea_target(a)
    if t and u16(a + t[1]) == 0x4EB9 and u32(a + t[1] + 2) in (LEDGE_A, LEDGE_B):
        return ('LEDGE_A' if u32(a + t[1] + 2) == LEDGE_A else 'LEDGE_B', 0, 0, 0, t[0]), a + t[1] + 6
    if op == 0x6100 and a + 2 + s16(a + 2) == TRIGGER: return ('TRIGGER', 0, 0, 0, 0), a + 4
    if op == 0x4EB9 and u32(a + 2) == MEEKO_FIND: return ('MEEKO_FIND', 0, 0, 0, 0), a + 6
    if op == 0x6100 and a + 2 + s16(a + 2) == MEEKO_MOVE: return ('MEEKO_MOVE', 0, 0, 0, 0), a + 4
    if op == 0x4EBA and a + 2 + s16(a + 2) == MEEKO_MOVE: return ('MEEKO_MOVE', 0, 0, 0, 0), a + 4
    return None

def decode_state(a, limit):
    ops = []
    while a < limit:
        op = u16(a)
        if op == 0x4E75: return ops, 0
        if rom[a:a + len(SNAP_BLOCK)] == SNAP_BLOCK: ops.append(('MEEKO_SNAP', 0, 0, 0, 0, 0)); a += len(SNAP_BLOCK); continue
        pa = pad_approach_at(a)
        if pa: ops.append(('PAD_APPROACH', pa[1] if pa[1] < 0x80000000 else pa[1] - (1 << 32), 0, pa[0], 0, 0)); a += pa[2]; continue
        # conditional: move.l (a1),d0 ; andi.l #M,d0 ; beq skip ; <one operation> (skip = end of that operation)
        if op == 0x2011 and u16(a + 2) == 0x0280:
            br = branch(a + 8)
            if br and br[0] == 'beq':
                skip_to = (a + 10 + s16(a + 10)) if br[1] == 4 else (a + 10 + (u16(a + 8) & 0xFF))
                r = decode_one_op(a + 8 + br[1])
                if r and r[1] == skip_to:
                    k = r[0]; ops.append((k[0], k[1], k[2], k[3], k[4], u32(a + 4))); a = r[1]; continue
            return ops, a
        r = decode_one_op(a)
        if not r: return ops, a
        k = r[0]; ops.append((k[0], k[1], k[2], k[3], k[4], 0)); a = r[1]
        if k[0] in ('MOVE', 'MOVE_LOW'): return ops, 0
    return ops, a

def find_targets(tpl):
    out = set(); a = tpl + 0x18; end = u32(tpl + 0x10) & 0xFFFFFF
    while a < end:
        g = go_block(a)
        if g: out.add(g[0]); a += g[1]
        else: a += 2
    return out

def main():
    seeds = [int(x, 16) for x in sys.argv[1:]] or [0x39BA2, 0x44E74, 0x56B02, 0x5A6FE, 0x5A762, 0x5A5A0,
                                                    # child templates of the level 1 actor groups (spawn_group definitions +2)
                                                    0x61F14, 0x48CE6, 0x493CA, 0x49DF6, 0x5033E, 0x45680, 0x46826, 0x471E6, 0x4AF1E, 0x4DB7C, 0x4E066,
                                                    0x4DF2E, 0x44908, 0x564FA, 0x44614, 0x56912, 0x617DE, 0x4791E,
                                                    # player reaction templates of the table at 0x38116 (entered by 0x380DE from player.helper_kind)
                                                    0x39312, 0x38B6E, 0x3893E, 0x38F46, 0x39628, 0x39710, 0x39938, 0x383EE,
                                                    # child template (0x38214) of the streak groups (world_spawn groups at 0x38330 .. 0x3987A) and the streamed-animal templates of table 0x3813E
                                                    0x38214, 0x3EEC0,
                                                    0x3927C, 0x38664, 0x38AD8, 0x38828, 0x38EB0, 0x39592, 0x398A2, 0x38358, 0x3801A, 0x3818E,
                                                    # underwater (swimming) templates, entered from init scripts and controller tails the walk cannot follow
                                                    0x3FD42, 0x3FF3C, 0x400AE, 0x40226, 0x402D2, 0x40384, 0x40478, 0x40564, 0x40614, 0x406C6, 0x40754, 0x407EC, 0x408A0, 0x40934, 0x40B30,
                                                    0x40D26, 0x4103A, 0x411C0, 0x412EC, 0x41586, 0x416A4, 0x417BC, 0x41AB2, 0x41C3E, 0x41D70, 0x42014, 0x42150]
    seen = {}; queue = list(seeds)
    while queue:
        t = queue.pop()
        if t in seen: continue
        init = u32(t + 0x10) & 0xFFFFFF; state = u32(t + 0xC) & 0xFFFFFF
        if not (0x30000 <= init < 0x80000) or not (0x30000 <= t < 0x80000): seen[t] = None; continue
        rules, camrules, okc, ctail, camtail = decode_ctrl(t)
        ini, oki = decode_init(init, init + 0x80)
        st, stail = decode_state(state, state + 0x100) if state else ([], 0)
        seen[t] = dict(rules=rules, cam=camrules, ctail=ctail if not okc else 0, camtail=camtail, ctrl_ok=okc, ini=ini if oki else None, st=st, stail=stail, init=init, state=state)
        for x in find_targets(t): queue.append(x)
        sp = u32(t + 0x14) & 0xFFFFFF
        if sp and u16(sp + 6) == 0x28: queue.append(sp)
    emit(seen)

def rl(rs):
    def one(r):
        if r[0] == 'RULE_MASK_EQ': return "{RULE_MASK_EQ, 0, 0, 0x%08XU, 0x%X, %d, 0x%08XU}" % (r[1], r[3], r[4], r[2])
        return "{%s, %d, %d, 0x%08XU, 0x%X, %d}" % (r[0], r[2], r[1] if r[0] in ('RULE_SET', 'RULE_CLEAR') else 0, r[1] if r[0] not in ('RULE_SET', 'RULE_CLEAR') else 0, r[3], r[4])
    return ", ".join(one(r) for r in rs)

def emit(seen):
    o = ["/* GENERATED by tools/gen_player_states.py from the ROM - do not edit. Player state templates decoded into data (addresses, event bits, constants).",
         " * A decoded part may end in a TAIL: the ROM address of the first instruction the tool did not recognise; the tail is run as a script",
         " * (ported by hand under that address, reported once as not ported otherwise). */",
         '#include "player/player_states.h"', "", "const PlayerStateDef player_state_defs[] = {"]
    n = 0; tails = []
    for t in sorted(k for k in seen if seen[k]):
        d = seen[t]; ini = d['ini']
        flags = ["PSD_CTRL"]
        if ini: flags.append("PSD_INIT")
        if d['state']: flags.append("PSD_STATE")
        bc = ini['bclr'] if ini else []; bs = ini['bset'] if ini else []
        pad = lambda l: ", ".join(["{%d,%d}" % b for b in l[:2]] + ["{255,255}"] * (2 - len(l[:2])))
        io = ini['iops'] if ini else []
        itail = ini['tail'] if ini else 0
        o.append("    { 0x%X, %s," % (t, " | ".join(flags)))
        o.append("      %d, 0x%08XU, 0x%X, %d, %d, { %s }, { %s }, 0," % (ini['state_id'] if ini and ini['state_id'] is not None else -1, ini['clear'] if ini else 0xFFFFFFFF, (ini['sprite'] or 0) if ini else 0,
                 1 if ini and ini['set_tpl'] else 0, 1 if ini and ini['clr6cfa'] else 0, pad(bc), pad(bs)))
        o.append("      %d, { %s }, 0x%X," % (len(d['rules']), rl(d['rules']), d['ctail']))
        cr = d['cam'] or []
        o.append("      %d, { %s }, 0x%X," % (len(cr), rl(cr), d['camtail']))
        o.append("      %d, { %s }, 0x%X," % (len(io), ", ".join("{%s, %d}" % x for x in io), itail))
        ops = d['st']
        o.append("      %d, { %s }, 0x%X }," % (len(ops), ", ".join("{OP_%s, %d, %d, %d, 0x%X, 0x%XU}" % (k, f, tg, sp, tb, cd) for k, f, tg, sp, tb, cd in ops), d['stail']))
        for what, a in (("ctrl", d['ctail']), ("cam ctrl", d['camtail']), ("init", itail), ("state", d['stail'])):
            if a: tails.append((t, what, a))
        n += 1
    o.append("};")
    o.append("const unsigned player_state_def_count = %d;" % n)
    open(os.path.join(root, "src/game/player/player_states_data.c"), "w").write("\n".join(o) + "\n")
    import glob, re
    src = "".join(open(f).read() for f in glob.glob(os.path.join(root, "src/game/player/player_*.c")) + glob.glob(os.path.join(root, "src/game/meeko/*.c")) if not f.endswith("_data.c"))
    ported = {int(m, 16) for m in re.findall(r"0x([0-9A-Fa-f]{5})\b", src)}
    tails = [t for t in tails if t[2] not in ported]
    open(os.path.join(root, "gen/player_state_tails.txt"), "w").write("\n".join("%X %s tail %X" % x for x in tails))
    print("templates:", n, "unported tails:", len(tails))

main()
