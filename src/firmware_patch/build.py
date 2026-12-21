"""Build patched SYNTRX II 1.05 firmware + SysEx.
usage: python3 -I build.py <orig.syx> <fw_trim.bin> <patch.bin> <out.syx> <out.bin>
"""
import struct, sys

orig_syx, fw_path, blob_path, out_syx, out_bin, elf_path = sys.argv[1:7]
import subprocess
SYM = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.run(['arm-none-eabi-nm', elf_path], capture_output=True, text=True).stdout.splitlines() if len(l.split()) == 3}
BASE = 0x6000C000
img = bytearray(open(fw_path, 'rb').read())
assert len(img) == 100508
blob = open(blob_path, 'rb').read()

def rd32(a): return struct.unpack_from('<I', img, a - BASE)[0]
def wr32(a, v, expect=None):
    if expect is not None:
        assert rd32(a) == expect, (hex(a), hex(rd32(a)), hex(expect))
    struct.pack_into('<I', img, a - BASE, v)
def patch_bytes(a, old, new):
    o = a - BASE
    assert img[o:o + len(old)] == old, (hex(a), img[o:o + len(old)].hex(), old.hex())
    img[o:o + len(new)] = new

# ---- 1. append code blob at 0x600248a0 ----
BLOB_AT = 0x600248a0
img += b'\0' * (BLOB_AT - BASE - len(img))
img += blob
def here(): return BASE + len(img)
def align(n=4):
    while len(img) % n: img.append(0)
def put_str(s):
    align(4); a = here(); img.extend(s.encode() + b'\0'); return a

# ---- 2. strings + option list for the new menu entry ----
s_long = put_str('Reverb Type')
s_short = put_str('REVT')
s_hall = put_str('HALL')
s_sprg = put_str('SPRG')
s_dlong = put_str('Delay Type')
s_dshort = put_str('DLYT')
s_stck = put_str('STCK')
s_rvox = put_str('RVOX')
def opt_table(zero, other):
    # 256 entries so any stray byte value still displays safely (0 = first option, anything
    # else = second, matching the dispatchers' "nonzero = new mode" test)
    align(4); a = here()
    for i in range(256):
        img.extend(struct.pack('<I', zero if i == 0 else other))
    return a
opt_list = opt_table(s_hall, s_sprg)
opt_dly = opt_table(s_stck, s_rvox)

# ---- 3. relocated config-menu table with the new entry after REVF ----
OLD_TAB, N_OLD, ESZ = 0x600230a8, 21, 0x1c
old_entries = [bytes(img[OLD_TAB - BASE + i * ESZ: OLD_TAB - BASE + (i + 1) * ESZ]) for i in range(N_OLD)]
# sanity: index 1 is REVF (offset 0x4b), index 0 is FXBD (0x4a)
assert struct.unpack_from('<I', old_entries[0], 12)[0] == 0x4a
assert struct.unpack_from('<I', old_entries[1], 12)[0] == 0x4b
assert struct.unpack_from('<I', old_entries[2], 12)[0] == 0x4c    # DELL
rev_entry = struct.pack('<IIIIIII', 1, s_long, s_short, 0x8f, 2, opt_list, 2)
dly_entry = struct.pack('<IIIIIII', 1, s_dlong, s_dshort, 0x8e, 2, opt_dly, 2)
entries = old_entries[:2] + [rev_entry] + old_entries[2:3] + [dly_entry] + old_entries[3:]
align(4)
new_tab = here()
for e in entries:
    img.extend(e)
N_NEW = len(entries)
assert N_NEW == 23

# menu code: table base literals, loop end, page clamp
wr32(0x6001674c, new_tab, expect=OLD_TAB)
wr32(0x60016848, new_tab, expect=OLD_TAB)
patch_bytes(0x600165a8, bytes.fromhex('05f51378'), bytes.fromhex('05f52178'))   # add.w r8,r5,#0x24c -> #0x284
patch_bytes(0x600167f2, bytes.fromhex('142d'), bytes.fromhex('162d'))           # cmp r5,#20 -> #22
patch_bytes(0x600167f6, bytes.fromhex('1425'), bytes.fromhex('1625'))           # movge r5,#20 -> #22
assert N_NEW * ESZ == 0x284

# ---- 4. FX algorithm table: route both reverb variants through the dispatchers ----
assert SYM['rev_dispatch_tape'] == BLOB_AT
wr32(0x6001ef1c + 4 * 2, SYM['rev_dispatch_tape'] | 1, expect=0x6000e7a9)  # idx 2: reverb TAPE
wr32(0x6001ef1c + 4 * 4, SYM['rev_dispatch_bbd'] | 1, expect=0x6000e2dd)   # idx 4: reverb BBD
wr32(0x6001ef1c + 4 * 1, SYM['dly_dispatch_tape'] | 1, expect=0x6000dfe1)  # idx 1: delay TAPE
wr32(0x6001ef1c + 4 * 3, SYM['dly_dispatch_bbd'] | 1, expect=0x6000deb1)   # idx 3: delay BBD

# ---- 5. extend zeroed .bss end to cover the patch globals at 0x200176f8 (16 bytes) ----
wr32(0x6000c500, 0x20017708, expect=0x200176f4)

new_len = len(img)
open(out_bin, 'wb').write(img)
print('image bytes', new_len, 'end', hex(BASE + new_len), 'table', hex(new_tab), 'opts', hex(opt_list))

# ---- 6. SysEx encode (format reverse-engineered from the stock file) ----
d = open(orig_syx, 'rb').read()
msgs = []; i = 0
while i < len(d):
    j = d.index(b'\xf7', i); msgs.append(d[i:j + 1]); i = j + 1

def pack(by, nout):
    bits = ''.join(format(x, '08b') for x in by).ljust(nout * 7, '0')
    return bytes(int(bits[k:k + 7], 2) for k in range(0, nout * 7, 7))
def unpack(b):
    bits = ''.join(format(x, '07b') for x in b)
    return bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits) - 7, 8))
def chk(body): return (-sum(body)) & 0x7f

hdr = msgs[0]
# header: f0 7d 03 01 7f | 01 | offset(4) | length(4) | chk | f7 ; verify our understanding
assert unpack(hdr[6:10])[:3] == bytes.fromhex('00c000') and unpack(hdr[10:14])[:3] == (100508).to_bytes(3, 'little')
hbody = bytes([hdr[5]]) + hdr[6:10] + pack(new_len.to_bytes(3, 'little'), 4)
# header checksum rule: find which rule reproduces the stock header byte
cands = {
    'neg_sum_5': lambda m: (-sum(m[5:-2])) & 0x7f,
    'neg_sum_1': lambda m: (-sum(m[1:-2])) & 0x7f,
    'neg_sum_4': lambda m: (-sum(m[4:-2])) & 0x7f,
    'neg_sum_6': lambda m: (-sum(m[6:-2])) & 0x7f,
    'neg_sum_3': lambda m: (-sum(m[3:-2])) & 0x7f,
    'neg_sum_2': lambda m: (-sum(m[2:-2])) & 0x7f,
}
rule = [k for k, f in cands.items() if f(hdr) == hdr[-2] and f(msgs[-1]) == msgs[-1][-2]]
print('header checksum rule', rule)
assert rule
newhdr = bytearray(hdr[:5] + hbody + b'\0\xf7')
newhdr[-2] = cands[rule[0]](bytes(newhdr))
out = bytearray(newhdr)
padded = img + b'\0' * ((-len(img)) % 98)
for k in range(len(padded) // 98):
    body = bytes([0]) + pack((k * 98).to_bytes(3, 'little'), 4) + bytes([0x31, 0, 0, 0]) + pack(padded[k * 98:k * 98 + 98], 112)
    out += b'\xf0\x7d\x03\x01\x7e' + body + bytes([chk(body)]) + b'\xf7'
out += msgs[-1]
open(out_syx, 'wb').write(out)
print('sysex bytes', len(out), 'packets', len(padded) // 98)
