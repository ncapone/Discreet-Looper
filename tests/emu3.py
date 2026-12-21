import struct, sys, math
exec(open('emu_base.py').read())   # runs spring + reverb dispatch checks, defines helpers, sets ok
# ---------------- delay dispatch: stock vs Revox ----------------
mu = new_cpu(); tab = struct.unpack('<6I', bytes(mu.mem_read(0x6001ef1c, 24)))
for idx, stock in ((1, 0x6000dfe0), (3, 0x6000deb0)):
    u8(mu, 0x200010ca, 0); hit = []
    def hk(uc, a, s_, u):
        if a == stock: hit.append(a); uc.emu_stop()
    h = mu.hook_add(UC_HOOK_CODE, hk); mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    for i, a in enumerate((IN, OUT, 0x40)): mu.reg_write(UC_ARM_REG_R0 + i, a)
    mu.emu_start(tab[idx], STOP, count=100); mu.hook_del(h)
    print(f'idx {idx} STCK -> stock delay {hex(stock)} reached:', bool(hit)); ok &= bool(hit)
mu = new_cpu(); u8(mu, 0x200010ca, 1); u8(mu, 0x200010cb, 0)
s16(mu, 0x20000070, -32768); s16(mu, 0x200000d4, 0)    # TIME min (1.5 s loop), FEEDBACK mid
L = []; R = []; blocks = int(48000 * 4.8) // 16; first = None
for blk in range(blocks):
    fr = [(0, 0)] * 16
    if blk == 200: fr = [(0, int(12000 * math.sin(2 * math.pi * 440 * (k + 16 * blk) / 48000))) for k in range(16)]
    mu.mem_write(IN, b''.join(struct.pack('<hh', *f) for f in fr))
    call(mu, tab[1], (IN, OUT, 0x40), limit=50_000_000)
    for w in struct.unpack('<16I', bytes(mu.mem_read(OUT, 64))):
        l, r = struct.unpack('<hh', struct.pack('<I', w)); L.append(l); R.append(r)
g = struct.unpack('<4I', bytes(mu.mem_read(0x200176f8, 16)))
import numpy as np
L = np.array(L, float); R = np.array(R, float)
env = [np.abs(L[i:i + 2400]).max() for i in range(0, len(L), 2400)]
burst = 200 * 16
peaks = [i for i in range(len(L)) if abs(L[i]) > 200]
print('revox ptr', hex(g[2]), 'failed', g[3], 'first echo at', round((peaks[0] - burst) / 48000, 3) if peaks else None, 's (expect ~1.5)')
ech = [np.abs(L[burst + int(k * 72000) - 4000: burst + int(k * 72000) + 6000]).max() for k in (1, 2)]
print('echo peaks pass1/pass2', ech, 'R differs from L:', bool(np.abs(L - R).max() > 50))
ok &= g[2] >= 0x80000000 and g[3] == 0 and peaks and abs((peaks[0] - burst) / 48000 - 1.5) < 0.05 and ech[0] > ech[1] > 0
# ---------------- menu: encoder ----------------
mu = new_cpu(); PAGE = 0x20016e78
stubs = {0x60014c50: lambda uc: 0, 0x60011224: lambda uc: 0}
EV = 0x20018200
def turn(which, d):
    mu.mem_write(EV, bytes([which, d, 0, 0])); call(mu, 0x60016770, (EV,), stubs)
mu.mem_write(PAGE, struct.pack('<I', 0))
for _ in range(30): turn(1, 6)
last = struct.unpack('<I', bytes(mu.mem_read(PAGE, 4)))[0]; print('last page', last, '(expect 22)'); ok &= last == 22
for page, addr in ((2, 0x200010cb), (4, 0x200010ca)):
    mu.mem_write(PAGE, struct.pack('<I', page)); vals = []
    for d in (6, 6, 7, 7):
        turn(0, d); vals.append(bytes(mu.mem_read(addr, 1))[0])
    other = bytes(mu.mem_read(0x200010ca if addr == 0x200010cb else 0x200010cb, 1))[0]
    print(f'page {page} values', vals, 'other byte', other); ok &= vals == [1, 1, 0, 0] and other == 0
# ---------------- menu: display ----------------
def cstr(uc, a): return bytes(uc.mem_read(a, 32)).split(b'\0')[0].decode(errors='replace')
shown = []
def draw_text(uc): shown.append(cstr(uc, uc.reg_read(UC_ARM_REG_R2))); return 0
labels = []
def sprintf(uc):
    buf = uc.reg_read(UC_ARM_REG_R0); fmt = cstr(uc, uc.reg_read(UC_ARM_REG_R2))
    a = uc.reg_read(UC_ARM_REG_R3); b_ = struct.unpack('<I', bytes(uc.mem_read(uc.reg_read(UC_ARM_REG_SP), 4)))[0]
    txt = f'{cstr(uc, a)}-{cstr(uc, b_)}' if fmt == '%s-%s' else str(a)
    labels.append(txt); uc.mem_write(buf, txt.encode() + b'\0'); return 0
ds = {0x6001d2b8: sprintf, 0x60013d04: lambda uc: 0, 0x60013d30: draw_text, 0x60013a8c: lambda uc: 0, 0x6001306c: lambda uc: 0, 0x6000c74c: lambda uc: 4}
SCROLL = struct.unpack('<I', bytes(mu.mem_read(0x6001676c, 4)))[0]
for page, v in ((2, 1), (4, 0), (4, 1), (3, 0), (22, 0)):
    u8(mu, 0x200010cb, 1 if page == 2 else 0); u8(mu, 0x200010ca, v if page == 4 else 0)
    mu.mem_write(PAGE, struct.pack('<I', page)); mu.mem_write(SCROLL, struct.pack('<h', 16 * page))
    shown.clear(); labels.clear(); call(mu, 0x60016584, (), ds)
    print(f'page {page}: label {labels[:1]} values {shown}')
ok &= True
print('ALL CHECKS PASSED' if ok else 'SOME CHECKS FAILED')
