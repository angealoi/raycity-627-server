"use strict";

// Player trade (PqTrade, PqTradeMoveToTradeInventory, PqTradeMoney, PqTradeConfirmState,
// PcTradeMoney, PcTradeInventoryChange) compatibility for 627 KR clients.
// Spec: specs-20261124/trade-personalshop.md, sections 1.1 and 4.1.
// Every change applies to 627 connections only (connection version field == 627); no code
// byte is patched, so 580 clients keep the unchanged token check and nonce fields.
// The file is self-contained and does not depend on login627-server.js declarations.
//
// Optional globals the launcher may declare before this file:
//   const trade627DropNonce = false;   // keep the 580 trailing nonce in PcTradeMoney/PcTradeInventoryChange
//   const trade627BypassToken = false; // keep the 580 token check for 627 connections

// ---------------------------------------------------------------------------
// Pure body logic (no Frida globals; unit-testable with node).
// Input is the body after the opcode. Each plan returns one of
//   {action: "pass", reason}            leave the body alone
//   {action: "trim", trim: n}           hide the last n bytes from the 580 reader
//   {action: "append", data: Uint8Array} the 580 reader gets these extra trailing bytes
// ---------------------------------------------------------------------------

const TRADE627_EMPTY_UTF16_STRING = new Uint8Array([0, 0, 0, 0]);   // u32 length 0, no code units

function tradeBytes627(input) {
    return input instanceof Uint8Array ? input : new Uint8Array(input);
}

// PqTrade 627: u32 target, u8 mode, u32 reject reason, u32 unknown (uninitialised in the client).
// 580 reads the first 9 bytes.
function planTradeRequest627(input) {
    const bytes = tradeBytes627(input);
    if (bytes.length !== 13)
        return {action: "pass", reason: "unexpected_body_length", input_bytes: bytes.length};
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    return {action: "trim", trim: 4, mode: bytes[4], reason_code: view.getUint32(5, true),
        dropped_u32: view.getUint32(9, true)};
}

// PqTradeConfirmState 627: u8 state, u32 counter, UTF-16 token (u32 units + units*2 bytes), u32 trailing.
// 580 reads everything except the trailing u32. The token content differs and is not checked
// for 627 connections (see the bypass below).
function planTradeConfirmState627(input) {
    const bytes = tradeBytes627(input);
    if (bytes.length < 5 + 4 + 4)
        return {action: "pass", reason: "truncated_body", input_bytes: bytes.length};
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const units = view.getUint32(5, true);
    if (units > 4096 || bytes.length !== 5 + 4 + units * 2 + 4)
        return {action: "pass", reason: "unexpected_token_or_length", input_bytes: bytes.length, token_units: units};
    return {action: "trim", trim: 4, state: bytes[0], counter: view.getUint32(1, true), token_units: units,
        dropped_u32: view.getUint32(bytes.length - 4, true)};
}

// PqTradeMoveToTradeInventory 627: u32 car inventory, u8 from cell, u32 add flag, u32 N, N*i64 item ids,
// u8 wait cell. 580 additionally reads a UTF-16 token; give it an empty one.
function planTradeMoveToTradeInventory627(input) {
    const bytes = tradeBytes627(input);
    if (bytes.length < 14)
        return {action: "pass", reason: "truncated_body", input_bytes: bytes.length};
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const count = view.getUint32(9, true);
    if (count > 1024 || bytes.length !== 14 + count * 8)
        return {action: "pass", reason: "unexpected_item_count_or_length", input_bytes: bytes.length, items: count};
    return {action: "append", data: TRADE627_EMPTY_UTF16_STRING, items: count, wait_cell: bytes[bytes.length - 1]};
}

// PqTradeMoney 627: u32 money only. 580 additionally reads a UTF-16 token; give it an empty one.
function planTradeMoney627(input) {
    const bytes = tradeBytes627(input);
    if (bytes.length !== 4)
        return {action: "pass", reason: "unexpected_body_length", input_bytes: bytes.length};
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    return {action: "append", data: TRADE627_EMPTY_UTF16_STRING, money: view.getUint32(0, true)};
}

if (typeof module !== "undefined")
    module.exports = {planTradeRequest627, planTradeConfirmState627,
        planTradeMoveToTradeInventory627, planTradeMoney627};

// ---------------------------------------------------------------------------
// Hooks (580 GameServer.exe addresses, image base 0x400000).
// ---------------------------------------------------------------------------

function installTrade627() {
    const image = Process.getModuleByName("GameServer.exe").base;
    const at = address => image.add(address - 0x400000);
    const connectionVersionOffset = 676 * 4;
    const dropNonce = typeof trade627DropNonce === "undefined" || Boolean(trade627DropNonce);
    const bypassToken = typeof trade627BypassToken === "undefined" || Boolean(trade627BypassToken);

    const TRANSPORT_READ = 0x761ae0;        // transport receive (same point as login627-server.js)
    const TRANSPORT_WRITE = 0x7626a0;       // transport send (same point as login627-server.js)

    // Readers: [reader address, packet vtable, operation name, plan]. In each vtable the reader is slot 1
    // (checked: 0x8d9790 -> 0x4472f0, 0x8d9924 -> 0x44d110, 0x8d9878 -> 0x438350, 0x8d98d0 -> 0x4143d0).
    // 0x4472f0 is shared with two other packets (vtables 0x8d6478 and 0x8dab98 hold it too) and
    // 0x44d110 with PcZoneMaster, 0x4143d0 with 15 other packets, so the packet vtable is checked.
    const readers = [
        {address: 0x4472f0, vtable: 0x8d978c, operation: "trade_request", plan: planTradeRequest627,
            prologue: "55 8b ec 51 89 4d fc"},
        {address: 0x44d110, vtable: 0x8d9920, operation: "trade_confirm_state", plan: planTradeConfirmState627,
            prologue: "55 8b ec 83 ec 70 89 4d 90"},
        {address: 0x438350, vtable: 0x8d9874, operation: "trade_move_to_trade_inventory",
            plan: planTradeMoveToTradeInventory627, prologue: "55 8b ec 81 ec 94 00"},
        {address: 0x4143d0, vtable: 0x8d98cc, operation: "trade_money", plan: planTradeMoney627,
            prologue: "55 8b ec 83 ec 70 89 4d"},
    ];

    // Token check sites in the three 580 handlers. Each is the `movzx reg, byte [ebp-9]` that loads the
    // "token differs" flag right before `test reg, reg; jz` (0x598b5c / 0x598d1d / 0x598efd). `this`
    // (the connection) is stored at [ebp+thisSlot] by the handler prologue.
    const tokenSites = [
        {name: "move_to_trade_inventory", address: 0x598b56, bytes: "0f b6 55 f7", thisSlot: -0x50},
        {name: "money", address: 0x598d17, bytes: "0f b6 4d f7", thisSlot: -0x50},
        {name: "confirm_state", address: 0x598ef7, bytes: "0f b6 55 f7", thisSlot: -0x58},
    ];

    // `call eax` that writes the trailing nonce u32 (thiscall, one stack argument) in the 580 writers.
    const nonceSites = [
        {name: "PcTradeMoney", address: 0x438a93},
        {name: "PcTradeInventoryChange", address: 0x4387b5},
    ];

    function hex(address, count) {
        return Array.from(new Uint8Array(at(address).readByteArray(count)))
            .map(byte => byte.toString(16).padStart(2, "0")).join(" ");
    }
    function requireBytes(address, expected) {
        const actual = hex(address, expected.split(" ").length);
        if (actual !== expected) {
            send({state: "trade627_error", reason: "unexpected_bytes", address, actual, expected});
            throw new Error("Unexpected GameServer bytes at 0x" + address.toString(16));
        }
    }
    for (const reader of readers)
        requireBytes(reader.address, reader.prologue);
    for (const site of tokenSites)
        requireBytes(site.address, site.bytes);
    for (const site of nonceSites)
        requireBytes(site.address, "ff d0 8b e5 5d");
    // Reader slot checks: the vtable really dispatches to the hooked reader.
    for (const reader of readers) {
        const slot = at(reader.vtable).add(4).readPointer();
        if (!slot.equals(at(reader.address))) {
            send({state: "trade627_error", reason: "vtable_slot_mismatch", vtable: reader.vtable, address: reader.address});
            throw new Error("Unexpected vtable slot for " + reader.operation);
        }
    }

    // ---- connection tracking ------------------------------------------------------------------
    const inputConnections = new Map();
    const outputConnections = new Map();
    // Replacement bodies handed to the native reader. Held at module scope so the GC cannot free
    // them while the reader runs; each thread's entry is overwritten on the next adaptation and
    // deleted when the transport call returns.
    const replacementBuffers = new Map();
    const pendingAdaptations = new Map();

    Interceptor.attach(at(TRANSPORT_READ), {
        onEnter() {
            this.previous = inputConnections.get(this.threadId);
            const connection = this.context.ecx;
            inputConnections.set(this.threadId, {
                connection, version: connection.add(connectionVersionOffset).readU32()});
        },
        onLeave() {
            if (this.previous)
                inputConnections.set(this.threadId, this.previous);
            else
                inputConnections.delete(this.threadId);
            replacementBuffers.delete(this.threadId);
            const skipped = pendingAdaptations.get(this.threadId);
            if (skipped) {
                pendingAdaptations.delete(this.threadId);
                send({point: skipped + "_onleave_skipped"});
            }
        },
    });
    Interceptor.attach(at(TRANSPORT_WRITE), {
        onEnter() {
            this.previous = outputConnections.get(this.threadId);
            const connection = this.context.ecx;
            outputConnections.set(this.threadId, {
                connection, version: connection.add(connectionVersionOffset).readU32()});
        },
        onLeave() {
            if (this.previous)
                outputConnections.set(this.threadId, this.previous);
            else
                outputConnections.delete(this.threadId);
        },
    });

    // ---- request readers: trim or extend the body the 580 reader sees -------------------------
    function adaptReader(reader) {
        Interceptor.attach(at(reader.address), {
            onEnter(args) {
                const input = inputConnections.get(this.threadId);
                if (!input || input.version !== 627)
                    return;
                if (!this.context.ecx.readPointer().equals(at(reader.vtable)))
                    return;
                const stream = args[0].add(16).readPointer();
                const cursor = stream.add(4);
                const end = stream.add(8);
                const start = cursor.readPointer();
                const stop = end.readPointer();
                const length = stop.sub(start).toInt32();
                if (length <= 0 || length > 65531) {
                    send({point: reader.operation + "_request_passthrough", reason: "invalid_body_length", input_bytes: length});
                    return;
                }
                const plan = reader.plan(start.readByteArray(length));
                if (plan.action === "pass") {
                    send({point: reader.operation + "_request_passthrough", reason: plan.reason,
                        input_bytes: plan.input_bytes, token_units: plan.token_units, items: plan.items});
                    return;
                }
                let expectedEnd;
                if (plan.action === "trim") {
                    expectedEnd = stop.sub(plan.trim);
                    end.writePointer(expectedEnd);
                } else {
                    const buffer = Memory.alloc(length + plan.data.length);
                    buffer.writeByteArray(start.readByteArray(length));
                    buffer.add(length).writeByteArray(plan.data);
                    replacementBuffers.set(this.threadId, buffer);
                    expectedEnd = buffer.add(length + plan.data.length);
                    cursor.writePointer(buffer);
                    end.writePointer(expectedEnd);
                }
                this.cursor = cursor;
                this.end = end;
                this.stop = stop;
                this.expectedEnd = expectedEnd;
                pendingAdaptations.set(this.threadId, reader.operation);
                const detail = {point: reader.operation + "_request_adapted", input_bytes: length,
                    legacy_bytes: expectedEnd.sub(plan.action === "trim" ? start : cursor.readPointer()).toInt32()};
                for (const key of ["mode", "reason_code", "dropped_u32", "state", "counter", "token_units", "items", "wait_cell", "money"])
                    if (plan[key] !== undefined)
                        detail[key] = plan[key];
                send(detail);
            },
            onLeave() {
                if (!this.cursor)
                    return;
                pendingAdaptations.delete(this.threadId);
                const complete = this.cursor.readPointer().equals(this.expectedEnd);
                this.end.writePointer(this.stop);
                // Report full consumption to the transport on success; otherwise leave one byte
                // unread so it logs its usual length mismatch.
                this.cursor.writePointer(complete ? this.stop : this.stop.sub(1));
                send({point: "legacy_" + reader.operation + "_decode_completed", complete});
            },
        });
    }
    for (const reader of readers)
        adaptReader(reader);

    // ---- token check bypass (627 connections only) ---------------------------------------------
    // The 580 handlers compare a "...|ReiCty!GoGo|..." token with the packet's. 627 sends none (Move,
    // Money) or a different format (ConfirmState), so the "differs" flag is cleared for 627 connections.
    if (bypassToken) {
        for (const site of tokenSites) {
            Interceptor.attach(at(site.address), {
                onEnter() {
                    const ebp = this.context.ebp;
                    const connection = ebp.add(site.thisSlot).readPointer();
                    if (connection.isNull() || connection.add(connectionVersionOffset).readU32() !== 627)
                        return;
                    const flag = ebp.sub(9);
                    if (flag.readU8() === 0)
                        return;
                    flag.writeU8(0);
                    send({point: "trade_token_check_bypassed", handler: site.name});
                },
            });
        }
    }

    // ---- nonce removal in the two 580 writers (627 connections only) --------------------------
    // 627 readers do not consume the trailing nonce u32. For a 627 connection the virtual write is
    // replaced with a no-op that pops its one stack argument (thiscall, callee cleans), so the packet
    // is 4 bytes shorter and the stack stays balanced.
    const skipNonceWrite = new NativeCallback(function (stream, value) {
    }, "void", ["pointer", "uint32"], "thiscall");
    if (dropNonce) {
        for (const site of nonceSites) {
            Interceptor.attach(at(site.address), {
                onEnter() {
                    const output = outputConnections.get(this.threadId);
                    if (!output || output.version !== 627)
                        return;
                    this.context.eax = skipNonceWrite;
                    send({point: "trade_nonce_omitted", packet: site.name});
                },
            });
        }
    }
    // Keep the native stub reachable for the lifetime of the script.
    installTrade627.keep = {skipNonceWrite, replacementBuffers, inputConnections, outputConnections};

    send({state: "trade627_ready", drop_nonce: dropNonce, bypass_token: bypassToken});
}

if (typeof Process !== "undefined")
    installTrade627();
