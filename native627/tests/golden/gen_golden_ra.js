"use strict";
// Generates cases_ra.tsv: what the Frida prototype race627-agent.js (unmodified, loaded from the work folder) writes
// for a fixed set of structures. The prototype is run under node with a small stand-in for the Frida API:
//   - Process / Interceptor / NativeFunction / send / rpc are replaced by the objects below
//   - memory reads inside the RaceAgent.exe image come from the bytes of the original EXE file (so the prototype's
//     own prologue check runs against the real file), all other reads from a sparse fake heap
//   - the three stream methods the prototype calls (u8/u16/u32 writers) append to a byte array: the wire
// For every case the generator plays what the server does: enter the serialization loop for a connection, call the
// hook's onEnter, write the bytes of the 580 writer, call onLeave. The match member hook sits on the conditional-tail
// writer, so the 580 bytes are written in two parts with the hook entry between them.
//
// Line format (tab separated):  kind  case  conn  param  input580Hex  outputHex
//   kind  = record | member | fee          conn = client | center | none (no serialization frame)
//   param = record: display rank (u16 at record+40, not on the 580 wire); others: 0
// Run:  node gen_golden_ra.js   (writes cases_ra.tsv next to this script)
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const WORK = path.join(__dirname, "..", "..", "..");
const SCRIPT = path.join(WORK, "race627-agent.js");
const EXE = path.join(__dirname, "..", "..", "backup-original", "Agent", "Race", "RaceAgent.exe");

// ---- the EXE image by virtual address ------------------------------------------------------------------------------
const file = fs.readFileSync(EXE);
const peOff = file.readUInt32LE(0x3c);
const imageBase = file.readUInt32LE(peOff + 24 + 28);
const sections = [];
{
    const count = file.readUInt16LE(peOff + 6);
    let o = peOff + 24 + file.readUInt16LE(peOff + 20);
    for (let i = 0; i < count; i++, o += 40)
        sections.push({ va: file.readUInt32LE(o + 12), vsize: file.readUInt32LE(o + 8),
                        raw: file.readUInt32LE(o + 20), rsize: file.readUInt32LE(o + 16) });
}
function imageByte(va) {
    const rva = va - imageBase;
    for (const s of sections)
        if (rva >= s.va && rva < s.va + Math.max(s.vsize, s.rsize))
            return rva - s.va < s.rsize ? file[s.raw + rva - s.va] : 0;
    return undefined;
}

// ---- fake memory and pointers ---------------------------------------------------------------------------------------
const heap = new Map();   // address -> byte; overrides the image (the Center link global is written here)
function readByte(address) {
    if (heap.has(address)) return heap.get(address);
    const b = imageByte(address);
    if (b === undefined) throw new Error("read of unmapped address 0x" + address.toString(16));
    return b;
}
function poke(address, bytes) { for (let i = 0; i < bytes.length; i++) heap.set(address + i, bytes[i]); }
const le = (value, size) => { const b = Buffer.alloc(size); b.writeUIntLE(value >>> 0, 0, size); return b; };
class Ptr {
    constructor(value) { this.value = value >>> 0; }
    add(n) { return new Ptr(this.value + (n instanceof Ptr ? n.value : n)); }
    isNull() { return this.value === 0; }
    equals(other) { return other instanceof Ptr && other.value === this.value; }
    toString() { return "0x" + this.value.toString(16); }
    readU8() { return readByte(this.value); }
    readU16() { return readByte(this.value) | (readByte(this.value + 1) << 8); }
    readU32() { return (this.readU16() | (new Ptr(this.value + 2).readU16() << 16)) >>> 0; }
    readPointer() { return new Ptr(this.readU32()); }
    readByteArray(n) { const b = new Uint8Array(n); for (let i = 0; i < n; i++) b[i] = readByte(this.value + i); return b.buffer; }
}

// ---- stand-in for the Frida API --------------------------------------------------------------------------------------
const hooks = new Map();      // address -> callbacks
const events = [];
let wire = [];
const SLOT_FN = { u8: 0x10000100, u16: 0x10000200, u32: 0x10000300 };
const sandbox = {
    Process: { getModuleByName: name => {
                   if (name !== "RaceAgent.exe") throw new Error("unexpected module " + name);
                   return { base: new Ptr(imageBase) };
               },
               getCurrentThreadId: () => 1 },
    Interceptor: { attach(target, callbacks) { hooks.set(target.value, callbacks); }, detachAll() {}, flush() {} },
    NativeFunction: function (target) {
        const width = { [SLOT_FN.u8]: 1, [SLOT_FN.u16]: 2, [SLOT_FN.u32]: 4 }[target.value];
        if (!width) throw new Error("NativeFunction for unknown target " + target);
        return (writer, value) => { for (const b of le(value & (width === 4 ? 0xffffffff : (1 << (8 * width)) - 1), width)) wire.push(b); };
    },
    send: message => { events.push(message); },
    rpc: { exports: {} },
};
vm.createContext(sandbox);
vm.runInContext(fs.readFileSync(SCRIPT, "utf8"), sandbox, { filename: SCRIPT });
if (!events.some(e => e.state === "race627_agent_ready")) throw new Error("the prototype did not report ready");

const ADDR = { serializeLoop: 0x006954F0, centerLink: 0x007ED4D0, resultRecord: 0x004CBBC0,
               memberCondition: 0x00510B50, matchFee: 0x00428C50 };
for (const [name, address] of Object.entries(ADDR))
    if (name !== "centerLink" && !hooks.has(address)) throw new Error("the prototype did not hook " + name);

// archive -> stream -> vtable with the three writer slots (offsets 28 / 32 / 36)
const ARCHIVE = 0x20000000, STREAM = 0x20001000, VTABLE = 0x20002000, OBJECT = 0x20003000;
const CLIENT_CONN = 0x30000000, CENTER_CONN = 0x30001000;
poke(ARCHIVE + 16, le(STREAM, 4));
poke(STREAM, le(VTABLE, 4));
poke(VTABLE + 28, le(SLOT_FN.u8, 4));
poke(VTABLE + 32, le(SLOT_FN.u16, 4));
poke(VTABLE + 36, le(SLOT_FN.u32, 4));
poke(ADDR.centerLink + 8, le(CENTER_CONN, 4));

const CONNS = { client: CLIENT_CONN, center: CENTER_CONN, none: null };
function inFrame(conn, body) {
    if (CONNS[conn] === null) return body();
    const frame = { threadId: 1, context: { ecx: new Ptr(CONNS[conn]) } };
    hooks.get(ADDR.serializeLoop).onEnter.call(frame, []);
    body();
    hooks.get(ADDR.serializeLoop).onLeave.call(frame, new Ptr(0));
}
function hooked(address, args, original) {
    const invocation = { threadId: 1, context: {} };
    const h = hooks.get(address);
    if (h.onEnter) h.onEnter.call(invocation, args);
    original();
    if (h.onLeave) h.onLeave.call(invocation, new Ptr(0));
}
const emit = bytes => { for (const b of bytes) wire.push(b); };

// ---- 580 wire builders -----------------------------------------------------------------------------------------------
const u8 = n => Buffer.from([n & 0xff]);
const u16 = n => le(n, 2);
const u32 = n => le(n, 4);
const wstr = s => { const b = Buffer.from(s, "utf16le"); return Buffer.concat([u32(b.length / 2), b]); };
const vec32 = list => Buffer.concat([u32(list.length), ...list.map(u32)]);
const cat = (...parts) => Buffer.concat(parts);
const tree = (key, value, attrs, children) => cat(wstr(key), wstr(value), u32(attrs.length),
    ...attrs.map(([k, v]) => cat(wstr(k), wstr(v))), u32(children.length), ...children);

// RR, 580 order (writer 0x4CBBC0): u8 +0, u32 +4, WSTR +8, u16 +12, u16 +14, u16 +16, u32 +20, u32 +28, u8 +24,
// u8 +32, u32 +56, u32 +60, u32 +64
function record(r) {
    return cat(u8(r.slot), u32(r.character), wstr(r.name), u16(r.a), u16(r.b), u16(r.rank), u32(r.c), u32(r.finish),
               u8(r.flag), u8(r.excluded), u32(r.d), u32(r.exp), u32(r.money));
}
// MRI, 580 order (writer 0x510CB0): u32 +0, WSTR +4, u32 +8, WSTR +32, VEC<u32> +12, WSTR +24 | tail 0x510B50:
// u8 f +36, [u8 +37, u32 +40, u8 +44 when f != 0] | u8 +28
function member(m) {
    const head = cat(u32(m.id), wstr(m.name), u32(m.x), wstr(m.s2), vec32(m.list), wstr(m.s3));
    const tail = cat(u8(m.f), m.f ? cat(u8(m.t1), u32(m.t2), u8(m.t3)) : Buffer.alloc(0), u8(m.last));
    return { head, tail };
}
// PqNotifyMatchFee body, 580 order (writer 0x428C50): u32 +20 +24 +28 +32 +36, FEEINFO +40 (u8, u32, u32, OPT_TREE),
// u32 +56
function fee(f) {
    return cat(u32(f.match), u32(f.fee), u32(f.a), u32(f.b), u32(f.need), u8(f.i0), u32(f.i1), u32(f.i2),
               f.tree ? cat(u8(1), f.tree) : u8(0), u32(f.last));
}

const lines = [];
function run(kind, name, param, input, play) {
    for (const conn of ["client", "center", "none"]) {
        wire = [];
        inFrame(conn, play);
        lines.push([kind, name, conn, String(param), Buffer.from(input).toString("hex"), Buffer.from(wire).toString("hex")].join("\t"));
    }
}

const RECORDS = {
    "solo-first": { slot: 0, character: 1001, name: "testuserkr", a: 3, b: 0, rank: 1, c: 91234, finish: 1, flag: 1, excluded: 0, d: 7, exp: 1200, money: 3400, display: 1 },
    "solo-last-no-rank": { slot: 7, character: 0x7fffffff, name: "테스트유저", a: 0xffff, b: 0xffff, rank: 0xffff, c: 0, finish: 0, flag: 0, excluded: 0, d: 0, exp: 0, money: 0, display: 0xffff },
    "team-rank-differs": { slot: 3, character: 42, name: "ab", a: 1, b: 2, rank: 5, c: 10, finish: 9, flag: 1, excluded: 0, d: 4, exp: 0xffffffff, money: 1, display: 2 },
    "empty-name": { slot: 1, character: 2, name: "", a: 0, b: 0, rank: 2, c: 0, finish: 1, flag: 0, excluded: 1, d: 0, exp: 5, money: 6, display: 2 },
    "long-name": { slot: 15, character: 77, name: "가".repeat(64), a: 9, b: 8, rank: 3, c: 123456789, finish: 2, flag: 1, excluded: 0, d: 1, exp: 2, money: 3, display: 3 },
    "display-zero": { slot: 2, character: 5, name: "x", a: 0, b: 0, rank: 4, c: 0, finish: 0, flag: 0, excluded: 0, d: 0, exp: 0, money: 0, display: 0 },
};
for (const [name, r] of Object.entries(RECORDS)) {
    const bytes = record(r);
    // the record object as the server keeps it: only the fields the prototype reads
    poke(OBJECT + 4, u32(r.character));
    poke(OBJECT + 16, u16(r.rank));
    poke(OBJECT + 40, u16(r.display));
    run("record", name, r.display, bytes,
        () => hooked(ADDR.resultRecord, [new Ptr(ARCHIVE), new Ptr(OBJECT)], () => emit(bytes)));
}

const MEMBERS = {
    "plain": { id: 11, name: "testuser", x: 3, s2: "guild", list: [1, 2, 3], s3: "title", f: 0, last: 1 },
    "with-tail": { id: 12, name: "testuserkr", x: 0, s2: "", list: [], s3: "", f: 1, t1: 2, t2: 0x11223344, t3: 5, last: 0 },
    "all-empty": { id: 0, name: "", x: 0, s2: "", list: [], s3: "", f: 0, last: 0 },
    "korean-long-list": { id: 0xffffffff, name: "매치회원", x: 0x80000000, s2: "길드이름", list: Array.from({ length: 40 }, (_, i) => i * 3), s3: "칭호", f: 7, t1: 0xff, t2: 0, t3: 0xff, last: 0xff },
};
for (const [name, m] of Object.entries(MEMBERS)) {
    const { head, tail } = member(m);
    run("member", name, 0, cat(head, tail), () => {
        emit(head);                                                     // 0x510CB0 up to the call at 0x510D4D
        hooked(ADDR.memberCondition, [new Ptr(ARCHIVE), new Ptr(OBJECT)], () => emit(tail.subarray(0, tail.length - 1)));
        emit(tail.subarray(tail.length - 1));                           // the u8 that 0x510CB0 writes after the call
    });
}

const FEES = {
    "no-tree": { match: 900, fee: 10000, a: 1, b: 2, need: 30, i0: 1, i1: 2, i2: 3, tree: null, last: 4 },
    "zeros": { match: 0, fee: 0, a: 0, b: 0, need: 0, i0: 0, i1: 0, i2: 0, tree: null, last: 0 },
    "with-tree": { match: 5, fee: 500, a: 0, b: 0, need: 0, i0: 2, i1: 0xffffffff, i2: 1, last: 9,
                   tree: tree("fee", "", [["money", "10000"], ["item", "없음"]], [tree("child", "v", [], []), tree("", "", [["k", ""]], [tree("leaf", "값", [], [])])]) },
};
for (const [name, f] of Object.entries(FEES)) {
    const bytes = fee(f);
    run("fee", name, 0, bytes, () => hooked(ADDR.matchFee, [new Ptr(ARCHIVE)], () => emit(bytes)));
}

fs.writeFileSync(path.join(__dirname, "cases_ra.tsv"), lines.join("\n") + "\n");
const stats = sandbox.rpc.exports.stats();
console.log("cases_ra.tsv: " + lines.length + " lines; prototype adapted " + JSON.stringify(stats.adapted) +
            " skipped " + JSON.stringify(stats.skipped));
