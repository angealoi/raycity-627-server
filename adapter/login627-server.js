"use strict";

const base = Process.getModuleByName("GameServer.exe").base;
const va = n => base.add(n - 0x400000);
const connectionVersion = 676 * 4;
const inputConnections = new Map();
const outputConnections = new Map();
const nil = ptr(0);
const native = { abi: "thiscall", exceptions: "propagate" };

function registerConnection(address, active) {
    Interceptor.attach(va(address), {
        onEnter() {
            this.previous = active.get(this.threadId);
            const connection = this.context.ecx;
            active.set(this.threadId, { connection, version: connection.add(connectionVersion).readU32() });
        },
        onLeave() {
            if (this.previous)
                active.set(this.threadId, this.previous);
            else
                active.delete(this.threadId);
        }
    });
}

registerConnection(0x761ae0, inputConnections);
registerConnection(0x7626a0, outputConnections);

function adaptIncomingPacket(address, normalize, operation) {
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
            const length = stop.toUInt32() - start.toUInt32();
            this.cursor = cursor;
            this.end = end;
            this.stop = stop;
            try {
                if (length <= 0 || length > 65531)
                    throw new Error("invalid packet body length");
                const bytes = normalize(start.readByteArray(length));
                // Keep the replacement buffer alive until transport parsing returns,
                // including when the original reader raises an exception.
                const buffer = Memory.alloc(bytes.length);
                connection.packetBuffer = buffer;
                buffer.writeByteArray(bytes);
                this.normalizedEnd = buffer.add(bytes.length);
                cursor.writePointer(buffer);
                end.writePointer(this.normalizedEnd);
                send({ point: operation + "_request_adapted", input_bytes: length, legacy_bytes: bytes.length });
            } catch (err) {
                if (typeof Unsupported627Packet === "function" && err instanceof Unsupported627Packet) {
                    // Well-formed 627 body that 580 cannot represent: leave the body untouched. The 580 reader
                    // stops before the 627-only tail and onLeave leaves the cursor short of the frame end, so
                    // the transport logs "length mismatch", drops only this packet and keeps the connection.
                    send({ point: operation + "_request_dropped", reason: String(err), input_bytes: length });
                } else {
                    // Let the native reader reject an invalid packet through its usual decode-error path.
                    end.writePointer(start);
                    send({ point: operation + "_request_rejected", reason: String(err) });
                }
            }
        },
        onLeave() {
            if (!this.cursor)
                return;
            const complete = this.normalizedEnd && this.cursor.readPointer().equals(this.normalizedEnd);
            this.end.writePointer(this.stop);
            this.cursor.writePointer(complete ? this.stop : this.stop.sub(1));
            send({ point: "legacy_" + operation + "_decode_completed", complete: Boolean(complete) });
        }
    });
}

adaptIncomingPacket(0x41d250, normalizeLogin627, "login");
adaptIncomingPacket(0x41f160, normalizeNewCharacter627, "new_character");
adaptIncomingPacket(0x43f080, normalizeBuyCar627, "buy_car");
send({ state: "buy_car627_wire_ready" });
adaptIncomingPacket(0x433260, normalizeQuestReward627, "quest_reward");
send({ state: "quest_reward627_wire_ready" });

function installQuestInfo627Writer() {
    Interceptor.attach(va(0x49f960), {
        onEnter(args) {
            const connection = outputConnections.get(this.threadId);
            if (connection && connection.version === 627)
                this.writer = args[0].add(16).readPointer();
        },
        onLeave() {
            if (!this.writer)
                return;
            const writeShort = new NativeFunction(this.writer.readPointer().add(32).readPointer(),
                "void", ["pointer", "uint32"], native);
            // The restored definitions lack the KR display order. Use equal priority.
            writeShort(this.writer, 0);
        }
    });
}

installQuestInfo627Writer();
send({ state: "quest_info627_wire_ready" });
if (enableStage627)
    adaptIncomingPacket(0x43b630, normalizeChangeStage627, "change_stage");

const krEntry = va(0x554b20);
const originalKr = new NativeFunction(krEntry, "int", ["pointer", "pointer"], native);
const passwordLogin = new NativeFunction(va(0x627240), "int", ["pointer", "pointer"], native);

Interceptor.replace(krEntry, new NativeCallback(function (connection, packet) {
    if (connection.add(connectionVersion).readU32() !== 627 || packet.equals(nil))
        return originalKr(connection, packet);
    const name = packet.add(20).readPointer();
    const nameLength = name.isNull() ? 0 : name.sub(12).readU32();
    const isTestUser = (nameLength === 8 || nameLength === 10) &&
        localTestUsers.has(name.readCString(nameLength).toLowerCase());
    if (!isTestUser)
        return originalKr(connection, packet);
    // Real native SQL credential path, with the KR communicator's password
    // conversion. Preserve native session/result handling and refcounts.
    const result = passwordLogin(connection, packet);
    send({ point: "local_test_password_authentication", native_result: result });
    return result;
}, "int", ["pointer", "pointer"], "thiscall"));
// The launcher's dispose() reverts every replaced target before the script is unloaded.
if (typeof adapterReplaced627 !== "undefined")
    adapterReplaced627.push(krEntry);

Interceptor.attach(va(0x41e1e0), {
    onEnter(args) {
        const connection = outputConnections.get(this.threadId);
        this.for627 = Boolean(connection && connection.version === 627);
        if (this.for627) {
            this.writer = args[0].add(16).readPointer();
            this.success = this.context.ecx.add(20).readU8() !== 0;
        }
    },
    onLeave() {
        if (!this.for627)
            return;
        const phase = this.success ? gameTimePhase627() : null;
        if (this.success) {
            const writeByte = new NativeFunction(this.writer.readPointer().add(28).readPointer(),
                "void", ["pointer", "uint32"], native);
            writeByte(this.writer, phase);
        }
        send({ point: "login_reply_adapted", success: this.success, time_byte_added: this.success, phase });
    }
});

send({ state: "login_compat_ready" });
