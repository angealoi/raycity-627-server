"use strict";

// A well-formed 627 body whose content the 580 server cannot represent. The launcher drops that one
// packet through the transport's own "length mismatch" path and keeps the connection open, unlike a
// malformed body, which still makes the native reader fail.
class Unsupported627Packet extends Error {
    constructor(message) {
        super(message);
        this.name = "Unsupported627Packet";
    }
}

// Input starts after the opcode. Preserve the shared username/password fields
// and reject incomplete or overlong bodies before calling the 580 reader.
function normalizeLogin627(input) {
    const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    if (bytes.length > 65531)
        throw new Error("login body exceeds the server frame limit");
    let cursor = 0;

    function advance(size) {
        if (size > bytes.length - cursor)
            throw new Error("truncated login body");
        cursor += size;
    }

    function string(width) {
        const first = cursor;
        advance(4);
        const size = view.getUint32(first, true);
        if (size > 4096)
            throw new Error("login string exceeds the compatibility limit");
        advance(size * width);
    }

    string(1);
    advance(12);
    string(1);
    string(1);
    advance(1);
    const firstExtra = cursor;
    string(1);
    string(1);
    const resumeFixed = cursor;
    advance(31);
    const secondExtra = cursor;
    string(2);
    const resumePassword = cursor;
    string(2);
    advance(12);
    if (cursor !== bytes.length)
        throw new Error("unexpected bytes after the 627 login body");

    const output = new Uint8Array(firstExtra + secondExtra - resumeFixed + cursor - resumePassword);
    output.set(bytes.subarray(0, firstExtra));
    output.set(bytes.subarray(resumeFixed, secondExtra), firstExtra);
    output.set(bytes.subarray(resumePassword), firstExtra + secondExtra - resumeFixed);
    return output;
}

function normalizeNewCharacter627(input) {
    const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    let cursor = 0;

    function skipWideString() {
        if (bytes.length - cursor < 4)
            throw new Error("truncated character string length");
        const length = view.getUint32(cursor, true);
        if (length > 4096 || length * 2 > bytes.length - cursor - 4)
            throw new Error("invalid character string length");
        cursor += 4 + length * 2;
    }

    skipWideString();
    skipWideString();
    cursor += 3;
    skipWideString();
    cursor += 5;
    const legacyEnd = cursor + 42 * 4;
    if (legacyEnd + 6 * 4 !== bytes.length)
        throw new Error("unexpected 627 character equipment length");
    for (let offset = legacyEnd; offset < bytes.length; offset += 4) {
        if (view.getUint32(offset, true) !== 0)
            throw new Unsupported627Packet("627-exclusive starter equipment requires server persistence");
    }
    return bytes.subarray(0, legacyEnd);
}

function normalizeChangeStage627(input) {
    const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    let cursor = 0;
    let sharedEnd = 0;
    for (let field = 0; field < 3; field++) {
        if (bytes.length - cursor < 4)
            throw new Error("incomplete 627 stage string length");
        const units = view.getUint32(cursor, true);
        if (units > 4096 || units * 2 > bytes.length - cursor - 4)
            throw new Error("invalid 627 stage string length");
        cursor += 4 + units * 2;
        if (field === 1)
            sharedEnd = cursor;
    }
    if (cursor !== bytes.length)
        throw new Error("unexpected bytes after the 627 stage body");
    return bytes.subarray(0, sharedEnd);
}

function normalizeBuyCar627(input) {
    const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
    const nameLengthOffset = 2 + 4 + 4;
    const fixedSuffixSize = 1 + 4 + 4 + 2;
    const stageValueSize = 4;
    const minimumSize = nameLengthOffset + 4 + fixedSuffixSize + stageValueSize;
    if (bytes.length < minimumSize)
        throw new Error("truncated 627 vehicle purchase body");
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const nameUnits = view.getUint32(nameLengthOffset, true);
    if (bytes.length !== minimumSize + 2 * nameUnits)
        throw new Error("invalid 627 vehicle purchase name or suffix length");
    // The KR client appends the value captured when it sent PqChangeStage.
    // The 580 handler consumes the preceding fields and runs its own shop checks.
    return bytes.subarray(0, bytes.length - stageValueSize);
}

function normalizeQuestReward627(input) {
    const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
    const countOffset = 16;
    const flagsOffset = countOffset + 4;
    if (bytes.length <= flagsOffset)
        throw new Error("truncated 627 quest reward body");
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const count = view.getUint32(countOffset, true);
    if (bytes.length !== flagsOffset + count + 1)
        throw new Error("invalid 627 quest reward option count");
    if (bytes[bytes.length - 1] !== 0)
        throw new Unsupported627Packet("627 automatic quest completion requires its own reward handler");
    return bytes.subarray(0, bytes.length - 1);
}

if (typeof module !== "undefined")
    module.exports = { Unsupported627Packet, normalizeLogin627, normalizeNewCharacter627, normalizeChangeStage627,
        normalizeBuyCar627, normalizeQuestReward627 };
