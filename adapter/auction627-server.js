"use strict";

// Auction registration (PqRegisterAuctionEntry) compatibility for 627 KR clients.
// Spec: specs-20261124/auction-register.md, adapters 1 and 2.
// Every change applies to 627 connections only (connection version field == 627).
// The file is self-contained: it tracks connections itself, so it does not depend on
// login627-server.js declarations. Load it into the same Frida script as the others.

// ---------------------------------------------------------------------------
// Pure body logic (no Frida globals; unit-testable with node).
// Input is the body after the opcode.
// ---------------------------------------------------------------------------

// 627 writes u32 garage, u8 cell, u32 item, u32 amount, u32 duration, u32 price,
// u32 registration tax and a trailing u32 sale-time fee. 580 reads the first 25 bytes.
const AUCTION627_BODY_BYTES = 29;
const AUCTION627_LEGACY_BYTES = 25;
const AUCTION627_TAX_OFFSET = 21;
const AUCTION627_SALE_FEE_OFFSET = 25;

function planRegisterAuction627(input) {
    const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
    if (bytes.length !== AUCTION627_BODY_BYTES)
        return {action: "pass", reason: "unexpected_body_length", input_bytes: bytes.length};
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const tax = view.getUint32(AUCTION627_TAX_OFFSET, true);
    const saleFee = view.getUint32(AUCTION627_SALE_FEE_OFFSET, true);
    // The server never reads the sale-time fee. A mismatch is only recorded.
    return {action: "trim", trim: AUCTION627_BODY_BYTES - AUCTION627_LEGACY_BYTES,
        tax, sale_fee: saleFee, sale_fee_is_4x_tax: saleFee === tax * 4};
}

// KR registration fee shown by the 627 client when SellTaxinOpenMarket is on (default).
function krRegistrationTax627(price) {
    return Math.max(Math.floor(price / 100), 300);
}

if (typeof module !== "undefined")
    module.exports = {planRegisterAuction627, krRegistrationTax627};

// ---------------------------------------------------------------------------
// Hooks (580 GameServer.exe addresses, image base 0x400000).
// ---------------------------------------------------------------------------

function installAuction627() {
    const image = Process.getModuleByName("GameServer.exe").base;
    const at = address => image.add(address - 0x400000);
    const connectionVersionOffset = 676 * 4;        // same field login627-server.js checks
    const sessionGarageOffset = 697 * 4;            // this[697] compared by the handler (spec 3, row 5)

    // 580 addresses. Source: auction-register.md sections 3 and 7.1.
    const READER_REGISTER_AUCTION = 0x4e09d0;       // PqRegisterAuctionEntry reader, vtable slot 1 at 0x8e1f90 (only xref)
    const HANDLER_REGISTER_AUCTION = 0x59f1c0;      // thiscall(conn, packet), ret 4
    const FEE_FUNCTION = 0x4df910;                  // cdecl(price, duration) -> u32, sole caller 0x59f3b4
    const FEE_CALL_RETURN = 0x59f3b9;               // return address of that call
    const TRANSPORT_READ = 0x761ae0;                // transport receive; same hook point as login627-server.js

    const expectedBytes = [
        [READER_REGISTER_AUCTION, "55 8b ec 51"],
        [HANDLER_REGISTER_AUCTION, "55 8b ec 81 ec 6c 04 00 00"],
        [FEE_FUNCTION, "55 8b ec 83 ec 0c"],
    ];
    for (const [address, hex] of expectedBytes) {
        const actual = Array.from(new Uint8Array(at(address).readByteArray(hex.split(" ").length)))
            .map(byte => byte.toString(16).padStart(2, "0")).join(" ");
        if (actual !== hex) {
            send({state: "auction627_error", reason: "unexpected_function_prologue", address, actual, expected: hex});
            throw new Error("Unexpected GameServer bytes at 0x" + address.toString(16));
        }
    }

    // ---- connection tracking while the transport decodes a packet --------------------------
    const inputConnections = new Map();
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
            if (pendingAdaptations.delete(this.threadId))
                send({point: "register_auction_onleave_skipped"});
        },
    });

    // ---- adapter 1: drop the trailing u32 before the 580 reader runs -----------------------
    Interceptor.attach(at(READER_REGISTER_AUCTION), {
        onEnter(args) {
            const input = inputConnections.get(this.threadId);
            if (!input || input.version !== 627)
                return;
            const stream = args[0].add(16).readPointer();
            const cursor = stream.add(4);
            const end = stream.add(8);
            const start = cursor.readPointer();
            const stop = end.readPointer();
            const length = stop.sub(start).toInt32();
            if (length <= 0 || length > 65531) {
                send({point: "register_auction_request_passthrough", reason: "invalid_body_length", input_bytes: length});
                return;
            }
            const plan = planRegisterAuction627(start.readByteArray(length));
            if (plan.action !== "trim") {
                send({point: "register_auction_request_passthrough", reason: plan.reason, input_bytes: plan.input_bytes});
                return;
            }
            const trimmedEnd = stop.sub(plan.trim);
            end.writePointer(trimmedEnd);
            this.cursor = cursor;
            this.end = end;
            this.stop = stop;
            this.trimmedEnd = trimmedEnd;
            pendingAdaptations.set(this.threadId, true);
            send({point: "register_auction_request_adapted", input_bytes: length,
                legacy_bytes: length - plan.trim, tax: plan.tax, sale_fee: plan.sale_fee,
                sale_fee_is_4x_tax: plan.sale_fee_is_4x_tax});
        },
        onLeave() {
            if (!this.cursor)
                return;
            pendingAdaptations.delete(this.threadId);
            const complete = this.cursor.readPointer().equals(this.trimmedEnd);
            this.end.writePointer(this.stop);
            // A complete 580 decode consumed the 25 legacy bytes; report full consumption to the
            // transport. Otherwise leave one byte unread so it logs its usual length mismatch.
            this.cursor.writePointer(complete ? this.stop : this.stop.sub(1));
            send({point: "legacy_register_auction_decode_completed", complete});
        },
    });

    // ---- adapter 2: accept the KR registration fee ------------------------------------------
    // Per-thread state for the handler currently running. onEnter always overwrites or deletes it,
    // so a skipped onLeave cannot leave a stale value for the next call on this thread.
    const registerState = new Map();
    Interceptor.attach(at(HANDLER_REGISTER_AUCTION), {
        onEnter(args) {
            registerState.delete(this.threadId);
            const connection = this.context.ecx;
            const packet = args[0];
            if (packet.isNull() || connection.add(connectionVersionOffset).readU32() !== 627)
                return;
            const state = {
                price: packet.add(40).readU32(),
                tax: packet.add(44).readU32(),
                duration: packet.add(36).readU32(),
                garage: packet.add(20).readU32(),
                sessionGarage: connection.add(sessionGarageOffset).readU32(),
            };
            registerState.set(this.threadId, state);
            send({point: "auction_register_enter", price: state.price, tax: state.tax,
                duration: state.duration, garage: state.garage, session_garage: state.sessionGarage});
        },
        onLeave() {
            registerState.delete(this.threadId);
        },
    });

    Interceptor.attach(at(FEE_FUNCTION), {
        onEnter(args) {
            const state = registerState.get(this.threadId);
            if (!state || !this.returnAddress.equals(at(FEE_CALL_RETURN)))
                return;
            this.state = state;
            this.price = args[0].toUInt32();
            this.duration = args[1].toInt32();
        },
        onLeave(retval) {
            if (!this.state || this.price !== this.state.price)
                return;
            const native = retval.toUInt32();
            const kr = krRegistrationTax627(this.price);
            if (this.state.tax === kr) {
                if (native !== kr)
                    retval.replace(ptr(kr));
                send({point: "auction_register_tax_checked", price: this.price, duration: this.duration,
                    native_tax: native, kr_tax: kr, replaced: native !== kr});
            } else {
                // Neither the 580 value nor the KR value: leave the native result, so the handler
                // rejects the request exactly as it did before.
                send({point: "auction_register_tax_mismatch", price: this.price, duration: this.duration,
                    native_tax: native, kr_tax: kr, client_tax: this.state.tax});
            }
        },
    });

    send({state: "auction627_ready"});
}

if (typeof Process !== "undefined")
    installAuction627();
