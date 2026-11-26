"use strict";
// Generates cases.tsv: the output of the JS prototype (login627-codec.js, unmodified) for a fixed input set.
// Line format (tab separated):  fn  case  inputHex  status  payload
//   status = ok          payload = output bytes (hex, may be empty)
//   status = error       payload = Error message
//   status = unsupported payload = Unsupported627Packet message
// Run:  node gen_golden.js   (writes cases.tsv next to this script)
const fs = require("fs");
const path = require("path");
const codec = require(path.join(__dirname, "..", "..", "..", "login627-codec.js"));

const u32 = (n) => { const b = Buffer.alloc(4); b.writeUInt32LE(n >>> 0); return b; };
const astr = (s) => { const b = Buffer.from(s, "utf8"); return Buffer.concat([u32(b.length), b]); };
const wstr = (s) => { const b = Buffer.from(s, "utf16le"); return Buffer.concat([u32(b.length / 2), b]); };
const fill = (n, v) => Buffer.alloc(n, v);
const seq = (n, start) => Buffer.from(Array.from({ length: n }, (_, i) => (start + i) & 0xff));
const cat = (...p) => Buffer.concat(p);

const cases = [];
function add(fn, name, buf) { cases.push({ fn, name, buf: Buffer.from(buf) }); }

function sweep(fn, name, good) {
    add(fn, name + ":full", good);
    for (let n = 0; n < good.length; n++) add(fn, name + ":prefix" + n, good.subarray(0, n));
    add(fn, name + ":plus1", cat(good, Buffer.from([0])));
    add(fn, name + ":plus1nz", cat(good, Buffer.from([7])));
}

// ---- Login (opcode body after the opcode)
const login = (id, a, b, x, y, pw1, pw2) => cat(
    astr(id), seq(12, 1), astr(a), astr(b), Buffer.from([1]), astr(x), astr(y), seq(31, 100), wstr(pw1), wstr(pw2), seq(12, 200));
sweep("login", "normal", login("testuser", "cl", "ver", "ex1", "ex2", "pass1234", "pass1234"));
sweep("login", "korean", login("테스트유저", "클라", "버전", "가나", "다라", "비밀번호열두", "비밀번호열두"));
add("login", "empty-input", Buffer.alloc(0));
add("login", "all-empty-strings", login("", "", "", "", "", "", ""));
add("login", "max4096", login("a".repeat(4096), "b".repeat(4096), "c".repeat(4096), "d".repeat(4096), "e".repeat(4096), "가".repeat(4096), "나".repeat(4096)));
add("login", "over4096-first", login("a".repeat(4097), "", "", "", "", "", ""));
add("login", "over4096-pw", login("a", "", "", "", "", "x".repeat(4097), ""));
add("login", "huge-length-field", cat(u32(0xffffffff), fill(64, 0)));
add("login", "body-65531-zeros", fill(65531, 0));
add("login", "body-65532-zeros", fill(65532, 0));
add("login", "max-frame-valid-shape", login("a".repeat(4096), "b".repeat(4096), "c".repeat(4096), "d".repeat(4096), "e".repeat(4096), "가".repeat(4096), "나".repeat(4096)).subarray(0, 65531));

// ---- NewCharacter
const newchar = (n1, n2, n3, ext) => cat(wstr(n1), wstr(n2), seq(3, 10), wstr(n3), seq(5, 20), seq(42 * 4, 30), ext);
const ext0 = fill(24, 0);
sweep("newchar", "normal", newchar("Racer", "Nick", "Third", ext0));
sweep("newchar", "korean", newchar("레이서", "별명", "세번째", ext0));
add("newchar", "empty-input", Buffer.alloc(0));
add("newchar", "empty-names", newchar("", "", "", ext0));
add("newchar", "max4096", newchar("가".repeat(4096), "나".repeat(4096), "다".repeat(4096), ext0));
add("newchar", "over4096", newchar("가".repeat(4097), "", "", ext0));
add("newchar", "ext-first-nonzero", newchar("a", "b", "c", cat(u32(1), fill(20, 0))));
add("newchar", "ext-last-nonzero", newchar("a", "b", "c", cat(fill(20, 0), u32(0x80000000))));
add("newchar", "ext-short", newchar("a", "b", "c", fill(20, 0)));
add("newchar", "ext-long", newchar("a", "b", "c", fill(28, 0)));
add("newchar", "huge-length-field", cat(u32(0xffffffff), fill(300, 0)));

// ---- ChangeStage
const stage = (a, b, c) => cat(wstr(a), wstr(b), wstr(c));
sweep("stage", "normal", stage("field", "zone", "extra"));
sweep("stage", "korean", stage("필드", "존이름", "추가"));
add("stage", "empty-input", Buffer.alloc(0));
add("stage", "empty-strings", stage("", "", ""));
add("stage", "max4096", stage("가".repeat(4096), "나".repeat(4096), "다".repeat(4096)));
add("stage", "over4096", stage("가".repeat(4097), "", ""));
add("stage", "huge-length-field", cat(u32(0xffffffff), fill(32, 0)));

// ---- BuyCar
// layout: u16, u32, u32, then u32 name length (UTF-16 units) at offset 10, name, 11 fixed bytes, trailing stage u32
const buy = (name) => { const w = Buffer.from(name, "utf16le"); return cat(seq(2, 1), u32(77), u32(5), u32(w.length / 2), w, seq(11, 50), u32(0xdeadbeef)); };
sweep("buycar", "normal", buy("Car"));
sweep("buycar", "korean", buy("레이시티차량"));
add("buycar", "empty-input", Buffer.alloc(0));
add("buycar", "empty-name", buy(""));
add("buycar", "name-4096", buy("가".repeat(4096)));
add("buycar", "name-len-mismatch", cat(seq(2, 1), u32(77), u32(5), u32(5), seq(11, 50), u32(1)));
add("buycar", "name-len-huge", cat(seq(2, 1), u32(77), u32(5), u32(0xffffffff), seq(15, 50)));

// ---- QuestReward
const quest = (count, extra, flag) => cat(seq(16, 1), u32(count), fill(extra, 3), Buffer.from([flag]));
sweep("quest", "normal", quest(3, 3, 0));
add("quest", "empty-input", Buffer.alloc(0));
add("quest", "count0-flag0", quest(0, 0, 0));
add("quest", "count0-flag1", quest(0, 0, 1));
add("quest", "flag-nonzero", quest(3, 3, 1));
add("quest", "flag-255", quest(2, 2, 255));
add("quest", "count-mismatch", quest(4, 3, 0));
add("quest", "count-huge", cat(seq(16, 1), u32(0xffffffff), Buffer.from([0])));
add("quest", "exactly-20", seq(20, 1));
add("quest", "exactly-21-count-big", cat(seq(16, 1), u32(1), Buffer.from([0])));

const map = { login: codec.normalizeLogin627, newchar: codec.normalizeNewCharacter627, stage: codec.normalizeChangeStage627,
    buycar: codec.normalizeBuyCar627, quest: codec.normalizeQuestReward627 };
const counts = {};
const lines = cases.map(({ fn, name, buf }) => {
    let status, payload;
    try {
        const out = map[fn](new Uint8Array(buf));
        status = "ok";
        payload = Buffer.from(out.buffer, out.byteOffset, out.length).toString("hex");
    } catch (e) {
        status = e instanceof codec.Unsupported627Packet ? "unsupported" : "error";
        payload = e.message;
    }
    counts[fn + "/" + status] = (counts[fn + "/" + status] || 0) + 1;
    return [fn, name, buf.toString("hex"), status, payload].join("\t");
});
// ---- Game clock: time-change627-clock.js (unmodified) evaluated with the configured cycle.
// input = u64 LE now (ms) + 4 * u32 LE seconds ; payload = one byte phase
const clockSource = fs.readFileSync(path.join(__dirname, "..", "..", "..", "time-change627-clock.js"), "utf8");
function jsPhase(now, cycle) {
    return new Function("timeChangeDurations", clockSource + "\nreturn gameTimePhase627;")(cycle)(now);
}
const clockCycles = [[1500, 300, 1500, 300], [1, 1, 1, 1], [86400, 86400, 86400, 86400], [10, 20, 30, 40], [7, 1, 86399, 3]];
const clockNows = [0, 1, 999, 1000, 1001, 1500000 - 1, 1500000, 1500001, 1800000, 3299999, 3300000, 3599999, 3600000,
    1763942400000, 1763942400001, 1763942399999, 1700000000123, 9007199254740 /* < 2^53 / 1000 */];
let seed = 12345;
const rnd = () => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed; };
for (let i = 0; i < 200; i++) clockNows.push(1.6e12 + rnd() * 1000 + rnd() % 997);
const clockLines = [];
for (const cycle of clockCycles) {
    for (const now of clockNows) {
        const input = Buffer.alloc(24);
        input.writeBigUInt64LE(BigInt(Math.floor(now)), 0);
        cycle.forEach((s, i) => input.writeUInt32LE(s, 8 + 4 * i));
        // each cycle boundary of the first 4 phases as well
        clockLines.push(["clock", `c${cycle.join("-")}:n${Math.floor(now)}`, input.toString("hex"), "ok",
            Buffer.from([jsPhase(Math.floor(now), cycle)]).toString("hex")].join("\t"));
    }
    const total = cycle.reduce((a, b) => a + b, 0) * 1000;
    let edge = 0;
    for (const s of cycle) {
        for (const d of [-1, 0, 1]) {
            for (const base of [0, total * 1234567]) {
                const now = base + edge + d * 1 + (edge === 0 && d < 0 ? total : 0);
                const input = Buffer.alloc(24);
                input.writeBigUInt64LE(BigInt(now), 0);
                cycle.forEach((v, i) => input.writeUInt32LE(v, 8 + 4 * i));
                clockLines.push(["clock", `edge${cycle.join("-")}:${now}`, input.toString("hex"), "ok",
                    Buffer.from([jsPhase(now, cycle)]).toString("hex")].join("\t"));
            }
        }
        edge += s * 1000;
    }
}
lines.push(...clockLines);
counts["clock/ok"] = clockLines.length;

fs.writeFileSync(path.join(__dirname, "cases.tsv"), lines.join("\n") + "\n");
console.log(cases.length + " cases written");
console.log(JSON.stringify(counts, null, 1));
