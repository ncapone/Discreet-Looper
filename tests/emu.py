"""Emulate the patched firmware pieces with Unicorn (Cortex-M7).
usage: python3 -I emu.py fw_patched.bin
"""
import struct, sys, math
from unicorn import *
from unicorn.arm_const import *

img = open(sys.argv[1], 'rb').read()
BASE = 0x6000C000

def new_cpu():
    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    try: mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
    except Exception: pass
    mu.mem_map(0x60000000, 0x40000); mu.mem_write(BASE, img)
    mu.mem_map(0x20000000, 0x20000)               # DTCM
    mu.mem_map(0x80000000, 0x800000)              # SDRAM heap
    mu.mem_map(0x40000000, 0x1000000)             # peripherals (absorb)
    mu.mem_map(0xE0000000, 0x100000)              # SCS / DWT
    mu.mem_map(0x7f000000, 0x1000)                # return trap page
    # startup: copy .data, zero .bss (with patched end literal)
    rd = lambda a: struct.unpack_from('<I', img, a - BASE)[0]
    src, d0, e0, d1, e1, z1, z2, z3 = [rd(0x6000c4e4 + 4 * i) for i in range(8)]
    n0 = e0 - d0; mu.mem_write(d0, img[src - BASE:src - BASE + n0])
    mu.mem_write(d1, img[src - BASE + n0:src - BASE + n0 + (e1 - d1)])
    assert z3 == 0x20017700, hex(z3)
    mu.reg_write(UC_ARM_REG_SP, 0x2001fff0)
    return mu

STOP = 0x7f000000
def call(mu, fn, args=(), stubs=None, limit=5_000_000):
    stubs = stubs or {}
    for i, a in enumerate(args): mu.reg_write(UC_ARM_REG_R0 + i, a)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    log = []
    def hk(uc, addr, size, user):
        if addr in stubs:
            r = stubs[addr](uc)
            log.append((addr, r))
            uc.reg_write(UC_ARM_REG_R0, r if r is not None else 0)
            uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR) | 1)
    h = mu.hook_add(UC_HOOK_CODE, hk)
    try:
        mu.emu_start(fn | 1, STOP, count=limit)
    finally:
        mu.hook_del(h)
    return mu.reg_read(UC_ARM_REG_R0), log

def s16(mu, a, v): mu.mem_write(a, struct.pack('<h', v))
def u8(mu, a, v): mu.mem_write(a, bytes([v]))

ok = True
# ---------------- 1. FX table + dispatch ----------------
mu = new_cpu()
tab = struct.unpack('<6I', bytes(mu.mem_read(0x6001ef1c, 24)))
print('FX table', [hex(x) for x in tab])
IN, OUT = 0x20018000, 0x20018100
# HALL (byte 0) -> must jump into stock reverb at 0x6000e7a8 / 0x6000e2dc
for idx, stock in ((2, 0x6000e7a8), (4, 0x6000e2dc)):
    u8(mu, 0x200010cb, 0)
    hit = []
    def hk(uc, a, s, u):
        if a == stock: hit.append(a); uc.emu_stop()
    h = mu.hook_add(UC_HOOK_CODE, hk)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    for i, a in enumerate((IN, OUT, 0x40)): mu.reg_write(UC_ARM_REG_R0 + i, a)
    mu.emu_start(tab[idx], STOP, count=100)
    mu.hook_del(h)
    print(f'idx {idx} HALL -> stock {hex(stock)} reached:', bool(hit)); ok &= bool(hit)

# SPRING: feed an impulse, collect 1.5 s of output in 16-frame blocks
for idx in (2, 4):
    mu = new_cpu()
    u8(mu, 0x200010cb, 1)
    s16(mu, 0x20000070, 0)        # TIME at middle  -> (0+32768)/65535 ~ 0.5
    s16(mu, 0x200000d4, 0)        # FEEDBACK middle
    ys = []; clipped = 0
    for blk in range(int(48000 * 1.5) // 16):
        frames = [(0, 0)] * 16
        if blk == 1: frames[0] = (0, 16000)
        mu.mem_write(IN, b''.join(struct.pack('<hh', l, r) for l, r in frames))
        r0, _ = call(mu, tab[idx], (IN, OUT, 0x40))
        clipped |= r0
        words = struct.unpack('<16I', bytes(mu.mem_read(OUT, 64)))
        for w in words:
            lo, hi = struct.unpack('<hh', struct.pack('<I', w))
            assert lo == hi
            ys.append(lo)
    g = struct.unpack('<2I', bytes(mu.mem_read(0x200176f8, 8)))
    e = [sum(y * y for y in ys[i:i + 4800]) for i in range(0, len(ys), 4800)]
    print(f'idx {idx} SPRING: state ptr {hex(g[0])} failed={g[1]} peak={max(map(abs, ys))} clip={clipped}')
    print('   energy per 100 ms:', ' '.join(f'{x:.2e}' for x in e[:12]))
    ok &= g[0] >= 0x80000000 and g[1] == 0 and max(map(abs, ys)) > 100 and e[0] > e[2] > e[5] > 0
open('emu_spring_out.raw', 'wb').write(struct.pack('<%dh' % len(ys), *ys))

# ---------------- 2. menu encoder handler ----------------
mu = new_cpu()
PAGE = 0x20016e78
stubs = {0x60014c50: lambda uc: 0, 0x60011224: lambda uc: 0}
EV = 0x20018200
def turn(which, direction):   # which: 1 = page encoder, 0 = value encoder; direction 6 = +1, 7 = -1
    mu.mem_write(EV, bytes([which, direction, 0, 0]))
    call(mu, 0x60016770, (EV,), stubs)
mu.mem_write(PAGE, struct.pack('<I', 0))
for _ in range(30): turn(1, 6)
last = struct.unpack('<I', bytes(mu.mem_read(PAGE, 4)))[0]
print('page after 30 clicks right:', last, '(expect 21)'); ok &= last == 21
mu.mem_write(PAGE, struct.pack('<I', 2))
vals = []
for d in (6, 6, 6, 7, 7, 7):
    turn(0, d); vals.append(bytes(mu.mem_read(0x200010cb, 1))[0])
print('REVT value while turning +,+,+,-,-,-:', vals, '(expect 1,1,1,0,0,0)'); ok &= vals == [1, 1, 1, 0, 0, 0]
# neighbouring settings untouched
print('FXBD/REVF bytes:', bytes(mu.mem_read(0x2000103c + 0x4a, 4)).hex())

# ---------------- 3. menu display walks 22 entries and shows HALL/SPRG ----------------
def cstr(uc, a):
    s = bytes(uc.mem_read(a, 32)); return s.split(b'\0')[0].decode(errors='replace')
shown = []
def draw_text(uc):
    shown.append(cstr(uc, uc.reg_read(UC_ARM_REG_R2))); return 0
def sprintf(uc):   # (buf, size, fmt, a, b) -> write "a-b" for %s-%s
    buf = uc.reg_read(UC_ARM_REG_R0); fmt = cstr(uc, uc.reg_read(UC_ARM_REG_R2))
    a, b_ = uc.reg_read(UC_ARM_REG_R3), struct.unpack('<I', bytes(uc.mem_read(uc.reg_read(UC_ARM_REG_SP), 4)))[0]
    txt = f'{cstr(uc, a)}-{cstr(uc, b_)}' if fmt == '%s-%s' else str(a)
    uc.mem_write(buf, txt.encode() + b'\0'); return 0
disp_stubs = {0x6001d2b8: sprintf, 0x60013d04: lambda uc: 0, 0x60013d30: draw_text,
              0x60013a8c: lambda uc: 0, 0x6001306c: lambda uc: 0, 0x6000c74c: lambda uc: 4}
SCROLL = struct.unpack('<I', bytes(mu.mem_read(0x6001676c, 4)))[0]
for v in (0, 1):
    u8(mu, 0x200010cb, v)
    mu.mem_write(PAGE, struct.pack('<I', 2))
    mu.mem_write(SCROLL, struct.pack('<h', 32))
    # scroll offset variable -> 0 so entries around page 2 are on screen
    shown.clear()
    call(mu, 0x60016584, (), disp_stubs)
    print(f'value {v}: drawn texts:', shown)
    ok &= ('HALL' if v == 0 else 'SPRG') in shown
print('ALL CHECKS PASSED' if ok else 'SOME CHECKS FAILED')
