"use strict";

// 580 GameServer.exe -> 627 KR wire conversion for the vehicle-acquire, gift-car,
// mission and race-result packets listed in specs-20261124/unconverted-packets.md.
//
// Load AFTER login627-server.js: it reuses that script's globals (va, inputConnections,
// outputConnections). Every conversion applies only when the current connection's
// version field (+2704) is 627, resolved through the same per-thread maps the other
// adapters use (0x761AE0 for reads, 0x7626A0 for writes).
//
// All addresses are 580 GameServer.exe addresses.

// ---------------------------------------------------------------------------
// Incoming (627 -> 580) normalizers. Input is the body after the opcode.
// Pure functions: unit-testable in node.
// ---------------------------------------------------------------------------

function packets627Bytes(input) {
    return input instanceof Uint8Array ? input : new Uint8Array(input);
}

function packets627Cursor(bytes) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    let cursor = 0;
    const api = {
        get position() { return cursor; },
        advance(size) {
            if (size < 0 || size > bytes.length - cursor)
                throw new Error("truncated body at offset " + cursor);
            cursor += size;
        },
        // u32 unit count + width*count bytes
        counted(width, label) {
            if (bytes.length - cursor < 4)
                throw new Error("truncated " + label + " length");
            const count = view.getUint32(cursor, true);
            if (count > 4096)
                throw new Error(label + " count exceeds the compatibility limit");
            if (count * width > bytes.length - cursor - 4)
                throw new Error(label + " runs past the body");
            cursor += 4 + count * width;
        },
        wide(label) { api.counted(2, label); },
        end() { return cursor === bytes.length; }
    };
    return api;
}

// PqAcquireCar 0x1D9C04A1. 627 writer 0x0043412A; 580 reader 0x0043F3A0.
// The 627 body has a trailing UTF-16 digest (request +88) the 580 reader lacks.
function normalizeAcquireCar627(input) {
    const bytes = packets627Bytes(input);
    const c = packets627Cursor(bytes);
    c.advance(4 + 4 + 1);          // u32 +20, u32 +24, u8 +28
    c.counted(8, "acquire list 1"); // 0x0042C8A5 / 0x00436EF0
    c.counted(8, "acquire list 2");
    c.advance(2 + 4);              // u16 +60 (car id), u32 +64
    c.wide("acquire name");        // UTF-16 +68
    c.advance(1 + 4 + 4 + 2);      // u8 +72, u32 +76, u32 +80, u16 +84
    c.advance(2 + 2);              // 0x0040FABD / 0x00402A80
    const keep = c.position;
    c.wide("acquire digest");      // UTF-16 +88, 627 only
    if (!c.end())
        throw new Error("unexpected bytes after the 627 acquire-car digest");
    return bytes.subarray(0, keep);
}

// PqGiftCar 0x108A0361. 627 writer 0x004345A7; 580 reader 0x0043F7F0.
function normalizeGiftCar627(input) {
    const bytes = packets627Bytes(input);
    const c = packets627Cursor(bytes);
    c.advance(2 + 4);              // u16 +20, u32 +24
    c.wide("gift recipient");
    c.wide("gift message");
    const keep = c.position;
    c.wide("gift digest");         // UTF-16 +40, 627 only
    if (!c.end())
        throw new Error("unexpected bytes after the 627 gift-car digest");
    return bytes.subarray(0, keep);
}

// MqAccept 0x0D03030E. 627 writer 0x0041FAFB:
//   u32 mission(+20) | u32 distance(+40) | raw8 (+32) | u8 accept(+24) | UTF-16 digest
// 580 reader 0x00429030:
//   u32 mission(+20) | u8 accept(+24) | raw8 (+32) | u32 distance(+40)
function normalizeAccept627(input) {
    const bytes = packets627Bytes(input);
    if (bytes.length < 21)
        throw new Error("truncated 627 mission accept body");
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const units = view.getUint32(17, true);
    if (units > 4096 || bytes.length !== 21 + 2 * units)
        throw new Error("invalid 627 mission accept digest length");
    const out = new Uint8Array(17);
    out.set(bytes.subarray(0, 4), 0);
    out[4] = bytes[16];
    out.set(bytes.subarray(8, 16), 5);
    out.set(bytes.subarray(4, 8), 13);
    return out;
}

if (typeof module !== "undefined")
    module.exports = { normalizeAcquireCar627, normalizeGiftCar627, normalizeAccept627 };

// ---------------------------------------------------------------------------
// Frida hooks
// ---------------------------------------------------------------------------

function installPackets627() {
    if (typeof va !== "function" || typeof inputConnections === "undefined" ||
        typeof outputConnections === "undefined")
        throw new Error("packets627-wire.js must be loaded after login627-server.js");

    const thiscall = { abi: "thiscall", exceptions: "propagate" };
    const plain = { exceptions: "propagate" };

    // --- 580 vtable / function constants. Source: unconverted-packets.md sections 1 and 4;
    //     vtable slot 2 (write) / slot 1 (read) read from GameServer.exe with rizin.
    const A = {
        sharedWrite: 0x0045F1A0,       // slot 2 of 24 vtables (PrAcquireCar, MrMakeMissionFail, ...)
        vtPrAcquireCar: 0x008D9DA8,
        vtMrMakeMissionFail: 0x008D7B90,
        acquireHandler: 0x00608F30,    // PqAcquireCar handler (CTC_ProcessBuy), thiscall(connection, packet)
        readAcquireCar: 0x0043F3A0,
        readGiftCar: 0x0043F7F0,
        readAccept: 0x00429030,
        writeAccept: 0x004292A0,       // MrAccept (vtable 0x008D7C2C)
        writeMember: 0x00494590,       // mission member element, cdecl(archive, element)
        writeMakeMission: 0x004232C0,  // MrMakeMission (vtable 0x008D7B64)
        writeObjectiveSuccess: 0x004296C0, // McObjectiveSuccess (vtable 0x008D7CC0)
        writeSuccess: 0x00429E60,      // MrSuccess (vtable 0x008D7D30)
        writeRaceResult: 0x0040BAA0,   // PcNotifyRaceResult (vtable 0x008D5954)
        writeDestinationItem: 0x00775A30, // the::DestinationItem slot 2 (vtable 0x00910024)
        writeWide: 0x004028E0          // cdecl(archive, CStringW*) -> archive
    };

    // The launcher's dispose() reverts every Interceptor.replace target before the script is unloaded.
    function noteReplaced(target) {
        if (typeof adapterReplaced627 !== "undefined")
            adapterReplaced627.push(target);
    }

    const writeWide = new NativeFunction(va(A.writeWide), "pointer", ["pointer", "pointer"], plain);
    const slots = new Map();

    function slotFunction(writer, offset, returns, parameters) {
        const target = writer.readPointer().add(offset).readPointer();
        const key = target.toString() + "/" + parameters.length;
        let fn = slots.get(key);
        if (!fn) {
            fn = new NativeFunction(target, returns, parameters, thiscall);
            slots.set(key, fn);
        }
        return fn;
    }
    const writerOf = archive => archive.add(16).readPointer();
    const putU8 = (w, v) => slotFunction(w, 28, "void", ["pointer", "uint32"])(w, v);
    const putU16 = (w, v) => slotFunction(w, 32, "void", ["pointer", "uint32"])(w, v);
    const putU32 = (w, v) => slotFunction(w, 36, "void", ["pointer", "uint32"])(w, v);
    const putRaw = (w, p, n) => slotFunction(w, 40, "void", ["pointer", "pointer", "int"])(w, p, n);

    // Module-global zero block, kept alive for the life of the script.
    const zeros16 = Memory.alloc(16);
    zeros16.writeByteArray(new Array(16).fill(0));

    function output627() {
        const connection = outputConnections.get(Process.getCurrentThreadId());
        return connection && connection.version === 627 ? connection : null;
    }

    function guarded(point, body) {
        try {
            return body();
        } catch (err) {
            send({ point: point + "_error", reason: String(err) });
            throw err;
        }
    }

    // ---------------- incoming ----------------
    const incomingBuffers = new Map(); // threadId -> last replacement body, kept alive

    function adaptIncoming(address, normalize, operation) {
        Interceptor.attach(va(address), {
            onEnter(args) {
                const connection = inputConnections.get(this.threadId);
                if (!connection || connection.version !== 627)
                    return;
                const stream = args[0].add(16).readPointer();
                const cursor = stream.add(4);
                const end = stream.add(8);
                const start = cursor.readPointer();
                const stop = end.readPointer();
                const length = stop.sub(start).toInt32();
                let bytes;
                try {
                    if (length <= 0 || length > 65531)
                        throw new Error("invalid packet body length " + length);
                    bytes = normalize(new Uint8Array(start.readByteArray(length)));
                } catch (err) {
                    // Unexpected shape: leave the body untouched so the 580 reader
                    // rejects it through its own length check.
                    send({ point: operation + "_request_passthrough", input_bytes: length, reason: String(err) });
                    return;
                }
                const copy = bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length);
                const buffer = Memory.alloc(Math.max(copy.byteLength, 1));
                buffer.writeByteArray(copy);
                incomingBuffers.set(this.threadId, buffer);
                this.cursor = cursor;
                this.end = end;
                this.stop = stop;
                this.normalizedEnd = buffer.add(copy.byteLength);
                cursor.writePointer(buffer);
                end.writePointer(this.normalizedEnd);
                send({ point: operation + "_request_adapted", input_bytes: length, legacy_bytes: copy.byteLength });
            },
            onLeave() {
                if (!this.cursor)
                    return;
                // Restore the transport's original frame bounds; make the cursor land on
                // the original end only if the legacy reader consumed the whole rewritten body.
                const complete = this.cursor.readPointer().equals(this.normalizedEnd);
                this.end.writePointer(this.stop);
                this.cursor.writePointer(complete ? this.stop : this.stop.sub(1));
                send({ point: "legacy_" + operation + "_decode_completed", complete });
            }
        });
    }

    adaptIncoming(A.readAcquireCar, normalizeAcquireCar627, "acquire_car");
    adaptIncoming(A.readGiftCar, normalizeGiftCar627, "gift_car");
    adaptIncoming(A.readAccept, normalizeAccept627, "mission_accept");

    // ---------------- PrAcquireCar / MrMakeMissionFail (shared writer 0x0045F1A0) ----------------
    // 627 PrAcquireCar: u32 carId | u32 result(580 +20) | u8 flag(580 +24) | UTF-16(580 +28)
    // carId has no 580 counterpart. It is the u16 at request +60, captured when the
    // PqAcquireCar handler (0x00608F30) starts; its `this` is the connection that
    // 0x007625A0/0x007626A0 later receive (call at 0x006090E1 loads ecx from the saved this).
    const carIdByConnection = new Map();

    Interceptor.attach(va(A.acquireHandler), {
        onEnter(args) {
            const connection = this.context.ecx;
            if (connection.add(676 * 4).readU32() !== 627)
                return;
            if (carIdByConnection.size > 4096)
                carIdByConnection.clear();
            carIdByConnection.set(connection.toString(), args[0].add(60).readU16());
        }
    });

    Interceptor.attach(va(A.sharedWrite), {
        onEnter(args) {
            const connection = output627();
            if (!connection)
                return;
            const packet = this.context.ecx;
            const vtable = packet.readPointer();
            if (vtable.equals(va(A.vtPrAcquireCar))) {
                this.kind = "acquire";
                this.archive = args[0];
                this.packet = packet;
                const key = connection.connection.toString();
                const carId = carIdByConnection.get(key);
                carIdByConnection.delete(key);
                guarded("pr_acquire_car627", () => putU32(writerOf(args[0]), carId === undefined ? 0 : carId));
                this.carId = carId === undefined ? 0 : carId;
            } else if (vtable.equals(va(A.vtMrMakeMissionFail))) {
                this.kind = "fail";
                this.writer = writerOf(args[0]);
            }
        },
        onLeave() {
            if (this.kind === "acquire") {
                guarded("pr_acquire_car627", () => writeWide(this.archive, this.packet.add(28)));
                send({ point: "pr_acquire_car627_adapted", car_id: this.carId,
                       result: this.packet.add(20).readU32(), flag: this.packet.add(24).readU8() });
            } else if (this.kind === "fail") {
                // 627 reads u32 +28, u32 +32, UTF-16 after the shared u32/u8; meaning unconfirmed -> 0 / empty.
                guarded("mr_make_mission_fail627", () => {
                    putU32(this.writer, 0);
                    putU32(this.writer, 0);
                    putU32(this.writer, 0); // empty UTF-16: length 0
                });
                send({ point: "mr_make_mission_fail627_adapted" });
            }
        }
    });

    // ---------------- append-only tails ----------------
    function appendOnLeave(address, point, emit) {
        Interceptor.attach(va(address), {
            onEnter(args) {
                if (output627())
                    this.writer = writerOf(args[0]);
            },
            onLeave() {
                if (!this.writer)
                    return;
                guarded(point, () => emit(this.writer));
                send({ point: point + "_adapted" });
            }
        });
    }

    // MrMakeMission: 627 reads three more u32 (+180,+184,+188) after the team list. Meaning unconfirmed -> 0.
    appendOnLeave(A.writeMakeMission, "mr_make_mission627", w => { putU32(w, 0); putU32(w, 0); putU32(w, 0); });
    // McObjectiveSuccess: 627 reads u32 +48 last. Meaning unconfirmed -> 0.
    appendOnLeave(A.writeObjectiveSuccess, "mc_objective_success627", w => putU32(w, 0));
    // MrSuccess: 627 reads four more counted lists (empty).
    appendOnLeave(A.writeSuccess, "mr_success627", w => { putU32(w, 0); putU32(w, 0); putU32(w, 0); putU32(w, 0); });
    // PcNotifyRaceResult: 627 reads u8 +33 last. Meaning unconfirmed -> 0.
    appendOnLeave(A.writeRaceResult, "pc_notify_race_result627", w => putU8(w, 0));
    // DestinationItem (nested in MrMakeMission objective parameters): 627 reads a trailing u16 (+72).
    // Not in the original spec; found by comparing 580 0x00775A30 with 627 0x00E5126D.
    appendOnLeave(A.writeDestinationItem, "destination_item627", w => putU16(w, 0));

    // ---------------- MrAccept: field order differs ----------------
    // 627 order: u32 +20 | u32 +40 | u8 +32 | u32 +36 | u32 +28 (float bits) | u8 +24
    const originalAccept = new NativeFunction(va(A.writeAccept), "pointer", ["pointer", "pointer"], thiscall);
    Interceptor.replace(va(A.writeAccept), new NativeCallback(function (packet, archive) {
        if (!output627())
            return originalAccept(packet, archive);
        guarded("mr_accept627", () => {
            const w = writerOf(archive);
            putU32(w, packet.add(20).readU32());
            putU32(w, packet.add(40).readU32());
            putU8(w, packet.add(32).readU8());
            putU32(w, packet.add(36).readU32());
            putU32(w, packet.add(28).readU32());
            putU8(w, packet.add(24).readU8());
        });
        send({ point: "mr_accept627_adapted" });
        return archive;
    }, "pointer", ["pointer", "pointer"], "thiscall"));
    noteReplaced(va(A.writeAccept));

    // ---------------- mission member element (McTeamChanged, MrMakeMission) ----------------
    // 627 element: u32 id | UTF-16 name | u8 +8 | u16 +10 | u16 (627 only) | 16 bytes (627 only) | u8 flag
    const originalMember = new NativeFunction(va(A.writeMember), "pointer", ["pointer", "pointer"], plain);
    Interceptor.replace(va(A.writeMember), new NativeCallback(function (archive, element) {
        if (!output627())
            return originalMember(archive, element);
        guarded("mission_member627", () => {
            const w = writerOf(archive);
            putU32(w, element.readU32());
            writeWide(archive, element.add(4));
            putU8(w, element.add(8).readU8());
            putU16(w, element.add(10).readU16());
            putU16(w, 0);
            putRaw(w, zeros16, 16);
            putU8(w, element.add(12).readU8());
        });
        return archive;
    }, "pointer", ["pointer", "pointer"], "default"));
    noteReplaced(va(A.writeMember));

    // ---------------- PrRemoveJewelItem -> PrResetSocket (opcode only) ----------------
    // 627 has no PrRemoveJewelItem; PrResetSocket (0x2367052E, reader 0x0045A417) reads the same single
    // u32 (+20). The 580 body writer 0x0040F280 is left alone (time-change627-wire.js replaces it).
    // The opcode is returned by the lookup sub_739830, called from the packet serializer sub_402890
    // (call at 0x0040289D, return address 0x004028A2). time-change627-wire.js patches that call to a
    // selector stub whose default path jumps to sub_739830, so the return address is unchanged and this
    // attach works with or without that patch; it only changes the result for the jewel packet.
    const lookup = { address: 0x00739830, returnAddress: 0x004028A2, vtPrRemoveJewelItem: 0x008DB194,
                     opcode580: 0x3BB906B6, opcode627: 0x2367052E };
    Interceptor.attach(va(lookup.address), {
        onEnter(args) {
            if (!this.returnAddress.equals(va(lookup.returnAddress)))
                return;
            if (!args[0].readPointer().equals(va(lookup.vtPrRemoveJewelItem)))
                return;
            const connection = outputConnections.get(this.threadId);
            if (!connection || connection.version !== 627)
                return;
            this.removeJewel = true;
        },
        onLeave(result) {
            if (!this.removeJewel)
                return;
            const native = result.toUInt32();
            if (native !== lookup.opcode580) {
                send({ point: "remove_jewel_opcode627_unexpected", native_opcode: native });
                return;
            }
            result.replace(ptr(lookup.opcode627));
            send({ point: "remove_jewel_opcode627_adapted" });
        }
    });

    send({ state: "packets627_ready" });
}

if (typeof Process !== "undefined")
    installPackets627();
