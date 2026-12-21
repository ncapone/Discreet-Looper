import struct, sys, math
which = sys.argv[1]; sys.argv = ['x', f'/home/claude/page/out_{which}.bin']
src = open('emu.py').read().split('ok = True')[0].replace('assert z3 == 0x20017700, hex(z3)', 'assert z3 == 0x20017708, hex(z3)')
src = src.replace("""    log = []
    def hk(uc, addr, size, user):""", """    log = []
    if not stubs:
        mu.emu_start(fn | 1, STOP, count=limit)
        return mu.reg_read(UC_ARM_REG_R0), log
    def hk(uc, addr, size, user):""")
exec(src)
ok = True
mu = new_cpu(); tab = struct.unpack('<6I', bytes(mu.mem_read(0x6001ef1c, 24)))
exp = {'spring': [0x6000dfe1, 0x600248a1, 0x6000deb1, 0x600248b9], 'revox': [0x600248d1, 0x6000e7a9, 0x600248ed, 0x6000e2dd]}[which]
print(which, 'FX table', [hex(x) for x in tab[1:5]], 'as expected:', list(tab[1:5]) == exp); ok &= list(tab[1:5]) == exp
IN, OUT = 0x20018000, 0x20018100
# the new mode produces audio and claims SDRAM
idx = 2 if which == 'spring' else 1; byte = 0x200010cb if which == 'spring' else 0x200010ca
mu = new_cpu(); u8(mu, byte, 1); s16(mu, 0x20000070, -32768); s16(mu, 0x200000d4, 0)
peak = 0; first = None
for blk in range(int(48000 * 2.0) // 16):
    fr = [(0, 0)] * 16
    if blk == 300: fr = [(0, int(12000 * math.sin(2 * math.pi * 440 * k / 48000))) for k in range(16)]
    mu.mem_write(IN, b''.join(struct.pack('<hh', *f) for f in fr))
    call(mu, tab[idx], (IN, OUT, 0x40), limit=50_000_000)
    for k, w in enumerate(struct.unpack('<16I', bytes(mu.mem_read(OUT, 64)))):
        v = abs(struct.unpack('<h', struct.pack('<I', w)[:2])[0])
        if v > 100 and first is None: first = (blk * 16 + k - 4800) / 48000
        peak = max(peak, v)
g = struct.unpack('<4I', bytes(mu.mem_read(0x200176f8, 16)))
ptr = g[0] if which == 'spring' else g[2]
print('  audio peak', peak, 'first output at', first, 's after input; heap ptr', hex(ptr))
ok &= peak > 100 and ptr >= 0x80000000 and (first is not None) and (first < 0.1 if which == 'spring' else abs(first - 1.5) < 0.05)
# menu
mu = new_cpu(); PAGE = 0x20016e78; EV = 0x20018200
stubs = {0x60014c50: lambda uc: 0, 0x60011224: lambda uc: 0}
def turn(w, d): mu.mem_write(EV, bytes([w, d, 0, 0])); call(mu, 0x60016770, (EV,), stubs)
mu.mem_write(PAGE, struct.pack('<I', 0))
for _ in range(30): turn(1, 6)
last = struct.unpack('<I', bytes(mu.mem_read(PAGE, 4)))[0]; print('  last page', last); ok &= last == 21
newpage = 2 if which == 'spring' else 3
mu.mem_write(PAGE, struct.pack('<I', newpage)); vals = []
for d in (6, 7): turn(0, d); vals.append(bytes(mu.mem_read(byte, 1))[0])
print('  new page', newpage, 'toggles', vals); ok &= vals == [1, 0]
def cstr(uc, a): return bytes(uc.mem_read(a, 32)).split(b'\0')[0].decode(errors='replace')
shown = []
def draw_text(uc): shown.append(cstr(uc, uc.reg_read(UC_ARM_REG_R2))); return 0
def sprintf(uc):
    buf = uc.reg_read(UC_ARM_REG_R0); a = uc.reg_read(UC_ARM_REG_R3); b_ = struct.unpack('<I', bytes(uc.mem_read(uc.reg_read(UC_ARM_REG_SP), 4)))[0]
    uc.mem_write(buf, f'{cstr(uc, a)}-{cstr(uc, b_)}'.encode() + b'\0'); return 0
ds = {0x6001d2b8: sprintf, 0x60013d04: lambda uc: 0, 0x60013d30: draw_text, 0x60013a8c: lambda uc: 0, 0x6001306c: lambda uc: 0, 0x6000c74c: lambda uc: 4}
SCROLL = struct.unpack('<I', bytes(mu.mem_read(0x6001676c, 4)))[0]
u8(mu, byte, 1); mu.mem_write(SCROLL, struct.pack('<h', 16 * newpage)); call(mu, 0x60016584, (), ds)
want = 'SPRG' if which == 'spring' else 'RVOX'
print('  drawn', shown); ok &= want in shown
print(which, 'ALL CHECKS PASSED' if ok else 'SOME CHECKS FAILED')
