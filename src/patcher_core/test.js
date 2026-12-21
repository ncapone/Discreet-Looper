const SX = require('./core.js'); const fs = require('fs');
const stockSyx = new Uint8Array(fs.readFileSync('/home/claude/syx/f.syx'));
// codec round trip on the stock file
const img = SX.decode(stockSyx);
console.log('stock decode len', img.length, 'identify', SX.identify(stockSyx).state);
console.log('re-encode stock identical:', Buffer.compare(Buffer.from(SX.encode(img)), Buffer.from(stockSyx)) === 0);
const py = new Uint8Array(fs.readFileSync('/home/claude/patch/syntrx2_105_spring_revox.syx'));
const combos = { both: { spring: true, revox: true }, spring: { spring: true, revox: false }, revox: { spring: false, revox: true } };
for (const [k, o] of Object.entries(combos)) {
  const out = SX.build(img, o), syx = SX.encode(out);
  fs.writeFileSync(`/home/claude/page/out_${k}.syx`, syx); fs.writeFileSync(`/home/claude/page/out_${k}.bin`, out);
  console.log(k, 'len', out.length, 'crc', SX.crc32(out), 'redecode ok', Buffer.compare(Buffer.from(SX.decode(syx)), Buffer.from(out)) === 0, 'identify', SX.identify(syx).state);
}
console.log('both == python build:', Buffer.compare(Buffer.from(fs.readFileSync('/home/claude/page/out_both.syx')), Buffer.from(py)) === 0);
for (const bad of [stockSyx.slice(0, 5000), (() => { const c = stockSyx.slice(); c[3000] ^= 1; return c; })()]) {
  try { SX.decode(bad); console.log('NO ERROR?!'); } catch (e) { console.log('rejected:', e.message); }
}
