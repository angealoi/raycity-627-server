// Report/modify Raycity.0m (zlib container + 14-byte prefix + binary XML).
// usage: node repack_config.js <file> [report|noguard]
const fs = require('fs');
const zlib = require('zlib');
const path = require('path');

function adler32(buf) {
  let a = 0, b = 0;
  for (let i = 0; i < buf.length; i++) {
    a = (a + buf[i]) % 65521;
    b = (b + a) % 65521;
  }
  return ((b << 16) | a) >>> 0;
}

function parseWrapper(buf, offset) {
  if (buf[offset] !== 0x53 || (buf[offset + 1] !== 1 && buf[offset + 1] !== 3)) throw new Error('bad wrapper');
  const flag = buf[offset + 1];
  const adler = buf.readUInt32LE(offset + 2);
  const size = buf.readUInt32LE(offset + 6);
  const plain = zlib.inflateSync(buf.subarray(offset + 10));
  if (plain.length !== size) throw new Error(`size ${plain.length} != ${size}`);
  if (adler32(plain) !== (adler >>> 0)) throw new Error('adler mismatch');
  return { flag, adler, size, plain };
}

function parseXml(buf, start) {
  let off = start;
  const u32 = () => { const v = buf.readUInt32LE(off); off += 4; return v; };
  const str = () => { const n = u32(); const s = buf.toString('utf16le', off, off + n * 2); off += n * 2; return s; };
  function tag() {
    const name = str();
    const text = str();
    const ac = u32();
    const attrs = [];
    for (let i = 0; i < ac; i++) attrs.push([str(), str()]);
    const cc = u32();
    const children = [];
    for (let i = 0; i < cc; i++) children.push(tag());
    return { name, text, attrs, children };
  }
  const root = tag();
  return { root, end: off };
}

function encStr(s) {
  const b = Buffer.from(s || '', 'utf16le');
  const out = Buffer.alloc(4 + b.length);
  out.writeUInt32LE(b.length / 2, 0);
  b.copy(out, 4);
  return out;
}
function encNode(n) {
  const parts = [encStr(n.name), encStr(n.text)];
  const ac = Buffer.alloc(4); ac.writeUInt32LE(n.attrs.length, 0); parts.push(ac);
  for (const [k, v] of n.attrs) parts.push(encStr(k), encStr(v));
  const cc = Buffer.alloc(4); cc.writeUInt32LE(n.children.length, 0); parts.push(cc);
  for (const c of n.children) parts.push(encNode(c));
  return Buffer.concat(parts);
}
function get(n, k) { const e = n.attrs.find(a => a[0] === k); return e ? e[1] : undefined; }
function set(n, k, v) { const e = n.attrs.find(a => a[0] === k); if (e) e[1] = v; else n.attrs.push([k, v]); }

const file = process.argv[2];
const mode = process.argv[3] || 'report';
const buf = fs.readFileSync(file);
if (buf.readUInt32LE(4) !== buf.length - 8) throw new Error('outer length mismatch');
const { plain } = parseWrapper(buf, 8);
const { root, end } = parseXml(plain, 14);
if (end !== plain.length) throw new Error(`xml consumed ${end} of ${plain.length}`);
const reenc = encNode(root);
if (!reenc.equals(plain.subarray(14))) throw new Error('round-trip mismatch; refusing to rewrite');

function collect(n, out) {
  if (n.name === 'channel') out.push({ name: get(n, 'name'), ip: get(n, 'ip'), port: get(n, 'port') });
  for (const c of n.children) collect(c, out);
  return out;
}
const report = {
  file, bytes: buf.length,
  root: root.name,
  nprotect: get(root, 'nprotect'),
  channels: collect(root, []),
  hosturl: Object.fromEntries(root.attrs.filter(([k]) => k.toLowerCase().endsWith('hosturl'))),
  http: Object.fromEntries(root.attrs.filter(([, v]) => /^https?:/i.test(v))),
};
console.log(JSON.stringify(report, null, 1));

if (['noguard','noguard-local','local','nonprotect'].includes(mode)) {
  const bak = file + '.bak';
  if (!fs.existsSync(bak)) fs.copyFileSync(file, bak);
  if (mode === 'nonprotect') { const i = root.attrs.findIndex(a => a[0] === 'nprotect'); if (i >= 0) root.attrs.splice(i, 1); }
  else if (mode !== 'local') set(root, 'nprotect', '');
  if (['noguard-local','local','nonprotect'].includes(mode)) {
    (function walk(n) { if (n.name === 'channel') { set(n, 'ip', '127.0.0.1'); set(n, 'port', '2180'); } for (const c of n.children) walk(c); })(root);
  }
  const xml = encNode(root);
  const payload = Buffer.concat([plain.subarray(0, 14), xml]);
  const adler = adler32(payload);
  const comp = zlib.deflateSync(payload, { level: 9 });
  const wrapper = Buffer.alloc(10);
  wrapper[0] = 0x53; wrapper[1] = 0x01;
  wrapper.writeUInt32LE(adler, 2); wrapper.writeUInt32LE(payload.length, 6);
  const out = Buffer.concat([buf.subarray(0, 4), Buffer.from([(wrapper.length + comp.length) & 0xff, ((wrapper.length + comp.length) >> 8) & 0xff, ((wrapper.length + comp.length) >> 16) & 0xff, ((wrapper.length + comp.length) >> 24) & 0xff]), wrapper, comp]);
  fs.writeFileSync(file, out);
  const check = parseWrapper(fs.readFileSync(file), 8);
  const again = parseXml(check.plain, 14);
  console.log(JSON.stringify({ repacked: file, bytes: out.length, nprotect_after: get(again.root, 'nprotect') }));
}




