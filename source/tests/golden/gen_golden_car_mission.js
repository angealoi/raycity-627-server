"use strict";
// Generates cases_car_mission.tsv: the output of the JS prototype packets627-wire.js (unmodified; its pure
// normalizers normalizeAcquireCar627 / normalizeGiftCar627 / normalizeAccept627) for a fixed input set.
// Same line format as cases.tsv:  fn  case  inputHex  status  payload   (status ok | error)
// Read by tests\gs_tests_car.cpp and tests\gs_tests_mission.cpp (native codecs car_codec / mission_codec).
// Run:  node gen_golden_car_mission.js
const fs = require("fs");
const path = require("path");
const wire = require(path.join(__dirname, "..", "..", "..", "packets627-wire.js"));

const u16 = (n) => { const b = Buffer.alloc(2); b.writeUInt16LE(n & 0xffff); return b; };
const u32 = (n) => { const b = Buffer.alloc(4); b.writeUInt32LE(n >>> 0); return b; };
const wstr = (s) => { const b = Buffer.from(s, "utf16le"); return Buffer.concat([u32(b.length / 2), b]); };
const seq = (n, start) => Buffer.from(Array.from({ length: n }, (_, i) => (start + i) & 0xff));
const cat = (...p) => Buffer.concat(p);
const list8 = (n, start) => cat(u32(n), seq(8 * n, start));
const digest = "0123456789abcdef0123456789abcdef";

const cases = [];
function add(fn, name, buf) { cases.push({ fn, name, buf: Buffer.from(buf) }); }
function sweep(fn, name, good) {
    add(fn, name + ":full", good);
    for (let n = 0; n < good.length; n++) add(fn, name + ":prefix" + n, good.subarray(0, n));
    add(fn, name + ":plus1", cat(good, Buffer.from([0])));
    add(fn, name + ":plus1nz", cat(good, Buffer.from([7])));
}

// ---- PqAcquireCar
const acquire = (n1, n2, carId, name, dig) => cat(
    u32(0x11223344), u32(0x55667788), Buffer.from([9]), list8(n1, 0x10), list8(n2, 0x80),
    u16(carId), u32(0xA1A2A3A4), wstr(name), Buffer.from([1]), u32(0xB1B2B3B4), u32(0xC1C2C3C4), u16(0xD1D2),
    u16(0xE1E2), u16(0xF1F2), dig);
sweep("acquire_car", "normal", acquire(0, 0, 102, "MyCar", wstr(digest)));
sweep("acquire_car", "lists", acquire(2, 1, 7, "차량이름", wstr(digest)));
add("acquire_car", "empty-input", Buffer.alloc(0));
add("acquire_car", "empty-name-empty-digest", acquire(0, 0, 1, "", wstr("")));
add("acquire_car", "no-digest-580-shape", acquire(0, 0, 1, "abc", Buffer.alloc(0)));
add("acquire_car", "name-4096", acquire(0, 0, 1, "a".repeat(4096), wstr(digest)));
add("acquire_car", "name-4097", acquire(0, 0, 1, "a".repeat(4097), wstr(digest)));
add("acquire_car", "list1-4096", acquire(4096, 0, 1, "a", wstr(digest)));
add("acquire_car", "list1-4097", cat(u32(1), u32(2), Buffer.from([3]), u32(4097), Buffer.alloc(8 * 4097), Buffer.alloc(64)));
add("acquire_car", "list1-huge-count", cat(u32(1), u32(2), Buffer.from([3]), u32(0xffffffff), Buffer.alloc(64)));
add("acquire_car", "digest-odd-length", cat(acquire(0, 0, 1, "a", Buffer.alloc(0)), u32(2), Buffer.from([1, 2, 3])));

// ---- PqGiftCar
const gift = (to, msg, dig) => cat(u16(0x0102), u32(0x03040506), wstr(to), wstr(msg), dig);
sweep("gift_car", "normal", gift("Friend", "Enjoy", wstr(digest)));
sweep("gift_car", "korean", gift("친구", "선물이야", wstr(digest)));
add("gift_car", "empty-input", Buffer.alloc(0));
add("gift_car", "all-empty", gift("", "", wstr("")));
add("gift_car", "no-digest-580-shape", gift("a", "b", Buffer.alloc(0)));
add("gift_car", "message-4096", gift("a", "m".repeat(4096), wstr(digest)));
add("gift_car", "message-4097", gift("a", "m".repeat(4097), wstr(digest)));
add("gift_car", "huge-count", cat(u16(1), u32(2), u32(0xffffffff), Buffer.alloc(32)));

// ---- MqAccept
const accept = (mission, x, raw8, flag, dig) => cat(u32(mission), u32(x), raw8, Buffer.from([flag]), dig);
sweep("mission_accept", "normal", accept(0x01020304, 0x41200000, seq(8, 0x30), 1, wstr(digest)));
sweep("mission_accept", "refuse", accept(77, 0, seq(8, 0xA0), 0, wstr("")));
add("mission_accept", "empty-input", Buffer.alloc(0));
add("mission_accept", "580-shape-17-bytes", cat(u32(1), Buffer.from([1]), seq(8, 1), u32(2)));
add("mission_accept", "digest-4096", accept(1, 2, seq(8, 0), 1, wstr("d".repeat(4096))));
add("mission_accept", "digest-4097", accept(1, 2, seq(8, 0), 1, wstr("d".repeat(4097))));
add("mission_accept", "digest-count-too-large", cat(accept(1, 2, seq(8, 0), 1, Buffer.alloc(0)), u32(5), Buffer.alloc(8)));
add("mission_accept", "digest-count-too-small", cat(accept(1, 2, seq(8, 0), 1, Buffer.alloc(0)), u32(3), Buffer.alloc(8)));

const fns = {
    acquire_car: wire.normalizeAcquireCar627,
    gift_car: wire.normalizeGiftCar627,
    mission_accept: wire.normalizeAccept627,
};
const lines = [];
for (const c of cases) {
    let status, payload;
    try {
        const out = fns[c.fn](new Uint8Array(c.buf));
        status = "ok";
        payload = Buffer.from(out).toString("hex");
    } catch (err) {
        status = "error";
        payload = String(err && err.message !== undefined ? err.message : err);
    }
    lines.push([c.fn, c.name, c.buf.toString("hex"), status, payload].join("\t"));
}
fs.writeFileSync(path.join(__dirname, "cases_car_mission.tsv"), lines.join("\n") + "\n");
console.log("cases_car_mission.tsv: " + lines.length + " cases");
