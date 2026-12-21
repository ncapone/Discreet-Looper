// SYNTRX II 1.05 patcher core: SysEx codec, build, checks. No DOM.
const SX = (() => {
  const BASE = 0x6000C000, STOCK_LEN = 100508, STOCK_CRC = 4107546192;
  const BLOB_AT = 0x600248a0;
  const BLOB_B64 = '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';
  const BLOB_CRC = 3667369614;
  const SYM = { rev_tape: 0x600248a0, rev_bbd: 0x600248b8, dly_tape: 0x600248d0, dly_bbd: 0x600248ec };
  const HDR = [0xF0, 0x7D, 0x03, 0x01];
  const OUT_CRC = { SR: 2941226761, S: 3812742009, R: 2309530274 };   // emulator-verified builds

  const CRC_T = (() => { const t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
    return t; })();
  function crc32(u8) { let c = 0xFFFFFFFF; for (let i = 0; i < u8.length; i++) c = CRC_T[(c ^ u8[i]) & 0xFF] ^ (c >>> 8); return (c ^ 0xFFFFFFFF) >>> 0; }

  // 8-bit bytes <-> MSB-first bitstream of 7-bit SysEx bytes
  function unpack(src, from, to) {
    const out = []; let acc = 0, nb = 0;
    for (let i = from; i < to; i++) { acc = ((acc << 7) | (src[i] & 0x7F)) & 0x7FFF; nb += 7; if (nb >= 8) { nb -= 8; out.push((acc >> nb) & 0xFF); } }
    return out;
  }
  function pack(bytes, nOut) {
    const out = new Uint8Array(nOut); let acc = 0, nb = 0, o = 0;
    for (const b of bytes) { acc = ((acc << 8) | b) & 0x7FFF; nb += 8; while (nb >= 7 && o < nOut) { nb -= 7; out[o++] = (acc >> nb) & 0x7F; } }
    if (o < nOut && nb > 0) out[o++] = (acc << (7 - nb)) & 0x7F;
    return out;
  }
  const le3 = a => a[0] | (a[1] << 8) | (a[2] << 16);
  const neg7 = (m, from, to) => { let s = 0; for (let i = from; i < to; i++) s += m[i]; return (-s) & 0x7F; };

  function split(syx) {
    const msgs = []; let i = 0;
    while (i < syx.length) {
      if (syx[i] !== 0xF0) throw new Error('not a SysEx file');
      let j = i; while (j < syx.length && syx[j] !== 0xF7) j++;
      if (j >= syx.length) throw new Error('file ends in the middle of a message');
      msgs.push(syx.subarray(i, j + 1)); i = j + 1;
    }
    return msgs;
  }

  // -> image (Uint8Array, length from header); throws readable errors
  function decode(syx) {
    const msgs = split(syx);
    const isFw = m => HDR.every((b, k) => m[k] === b);
    if (msgs.length < 3 || !msgs.every(isFw)) throw new Error('not a SYNTRX II firmware file');
    const h = msgs[0], f = msgs[msgs.length - 1];
    if (h.length !== 16 || h[4] !== 0x7F || h[5] !== 0x01 || f[4] !== 0x7F || f[5] !== 0x02) throw new Error('not a SYNTRX II firmware file');
    if (neg7(h, 6, 14) !== h[14]) throw new Error('the header is damaged');
    const off = le3(unpack(h, 6, 10)), len = le3(unpack(h, 10, 14));
    if (off !== 0xC000) throw new Error('unexpected load address');
    const img = [];
    for (let k = 1; k < msgs.length - 1; k++) {
      const m = msgs[k];
      if (m.length !== 128 || m[4] !== 0x7E) throw new Error('unexpected message ' + k);
      if (neg7(m, 5, 126) !== m[126]) throw new Error('message ' + k + ' is damaged (checksum)');
      if (le3(unpack(m, 6, 10)) !== img.length) throw new Error('message ' + k + ' is out of order');
      const d = unpack(m, 14, 126); for (const b of d) img.push(b);
    }
    if (img.length < len) throw new Error('file is too short');
    return new Uint8Array(img.slice(0, len));
  }

  function encode(img) {
    const out = [];
    const hb = [0x01, ...pack([0x00, 0xC0, 0x00], 4), ...pack([img.length & 0xFF, (img.length >> 8) & 0xFF, img.length >> 16], 4)];
    out.push(...HDR, 0x7F, ...hb, neg7(hb, 1, hb.length), 0xF7);
    const n = Math.ceil(img.length / 98), padded = new Uint8Array(n * 98); padded.set(img);
    for (let k = 0; k < n; k++) {
      const a = k * 98;
      const body = [0x00, ...pack([a & 0xFF, (a >> 8) & 0xFF, a >> 16], 4), 0x31, 0, 0, 0, ...pack(padded.subarray(a, a + 98), 112)];
      let s = 0; for (const b of body) s += b;
      out.push(...HDR, 0x7E, ...body, (-s) & 0x7F, 0xF7);
    }
    out.push(...HDR, 0x7F, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xF7);
    return new Uint8Array(out);
  }

  function b64(s) { const bin = atob(s); const u = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i); return u; }

  // opts: {spring: bool, revox: bool}; img: stock 1.05 image
  function build(stock, opts) {
    if (!opts.spring && !opts.revox) throw new Error('choose at least one mode');
    if (stock.length !== STOCK_LEN || crc32(stock) !== STOCK_CRC) throw new Error('not the stock 1.05 firmware');
    const blob = b64(BLOB_B64);
    if (crc32(blob) !== BLOB_CRC) throw new Error('patch data is damaged');
    const img = []; for (const b of stock) img.push(b);
    const here = () => BASE + img.length;
    const align = () => { while (img.length % 4) img.push(0); };
    const rd32 = a => { const o = a - BASE; return (img[o] | (img[o + 1] << 8) | (img[o + 2] << 16) | (img[o + 3] << 24)) >>> 0; };
    const wr32 = (a, v, expect) => { if (rd32(a) !== expect >>> 0) throw new Error('unexpected bytes at 0x' + a.toString(16)); const o = a - BASE; for (let k = 0; k < 4; k++) img[o + k] = (v >>> (8 * k)) & 0xFF; };
    const pb = (a, oldB, newB) => { const o = a - BASE; oldB.forEach((b, k) => { if (img[o + k] !== b) throw new Error('unexpected bytes at 0x' + a.toString(16)); }); newB.forEach((b, k) => img[o + k] = b); };
    const u32 = v => [v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF, v >>> 24];

    while (here() < BLOB_AT) img.push(0);
    for (const b of blob) img.push(b);
    const str = s => { align(); const a = here(); for (const c of s) img.push(c.charCodeAt(0)); img.push(0); return a; };
    const S = {};
    for (const s of ['Reverb Type', 'REVT', 'HALL', 'SPRG', 'Delay Type', 'DLYT', 'STCK', 'RVOX']) S[s] = str(s);
    const optTable = (z, o) => { align(); const a = here(); for (let i = 0; i < 256; i++) img.push(...u32(i === 0 ? z : o)); return a; };
    const optRev = optTable(S.HALL, S.SPRG), optDly = optTable(S.STCK, S.RVOX);

    const OLD = 0x600230a8, ESZ = 0x1c;
    const entry = i => img.slice(OLD - BASE + i * ESZ, OLD - BASE + (i + 1) * ESZ);
    const old = Array.from({ length: 21 }, (_, i) => entry(i));
    const ofs = e => e[12] | (e[13] << 8);
    if (ofs(old[0]) !== 0x4a || ofs(old[1]) !== 0x4b || ofs(old[2]) !== 0x4c) throw new Error('config menu not as expected');
    const mk = (l, s, off, opt) => [1, S[l], S[s], off, 2, opt, 2].flatMap(u32);
    const ents = [old[0], old[1]];
    if (opts.spring) ents.push(mk('Reverb Type', 'REVT', 0x8f, optRev));
    ents.push(old[2]);
    if (opts.revox) ents.push(mk('Delay Type', 'DLYT', 0x8e, optDly));
    ents.push(...old.slice(3));
    align(); const tab = here(); for (const e of ents) img.push(...e);
    const N = ents.length, end = N * ESZ;

    wr32(0x6001674c, tab, OLD); wr32(0x60016848, tab, OLD);
    const addEnc = { 0x268: [0x05, 0xf5, 0x1a, 0x78], 0x284: [0x05, 0xf5, 0x21, 0x78] }[end];
    pb(0x600165a8, [0x05, 0xf5, 0x13, 0x78], addEnc);
    pb(0x600167f2, [0x14, 0x2d], [N - 1, 0x2d]);
    pb(0x600167f6, [0x14, 0x25], [N - 1, 0x25]);
    const FX = 0x6001ef1c;
    if (opts.spring) { wr32(FX + 8, SYM.rev_tape | 1, 0x6000e7a9); wr32(FX + 16, SYM.rev_bbd | 1, 0x6000e2dd); }
    if (opts.revox) { wr32(FX + 4, SYM.dly_tape | 1, 0x6000dfe1); wr32(FX + 12, SYM.dly_bbd | 1, 0x6000deb1); }
    wr32(0x6000c500, 0x20017708, 0x200176f4);
    const out = new Uint8Array(img);
    const key = (opts.spring ? 'S' : '') + (opts.revox ? 'R' : '');
    if (crc32(out) !== OUT_CRC[key]) throw new Error('the built image failed its check');
    return out;
  }

  // classify a file: {state: 'stock'|'patched'|'other', image}
  function identify(syx) {
    const image = decode(syx);
    if (image.length === STOCK_LEN && crc32(image) === STOCK_CRC) return { state: 'stock', image };
    if (image.length > STOCK_LEN && crc32(image.subarray(BLOB_AT - BASE, BLOB_AT - BASE + 3804)) === BLOB_CRC) return { state: 'patched', image };
    return { state: 'other', image };
  }

  return { decode, encode, build, identify, crc32 };
})();
if (typeof module !== 'undefined') module.exports = SX;
