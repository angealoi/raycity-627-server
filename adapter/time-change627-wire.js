const phaseImage = Process.getModuleByName("GameServer.exe");
const phaseVa = address => phaseImage.base.add(address - 0x400000);
const timeChangeWireOpcode = 0x40fe06eb;
const bytePacketType = phaseVa(0x008dab3c);
const playEventPacketType = phaseVa(0x008d5160);
const playEventReplyWireOpcode = 0x3b7606bd;
const playEventHistoryWireOpcode = 0x27b5056d;
const channelListType = phaseVa(0x008d72a4);
const listWriters = new Map();
let listRequestSequence = 0;

function installTimeOpcodeSelector() {
    const call = phaseVa(0x0040289d);
    const lookup = phaseVa(0x00739830);
    if (call.readU8() !== 0xe8 || !call.add(5).add(call.add(1).readS32()).equals(lookup))
        throw new Error("Unexpected native opcode lookup call");
    const kernel = Process.getModuleByName("kernel32.dll");
    const allocate = new NativeFunction(kernel.getExportByName("VirtualAlloc"),
        "pointer", ["pointer", "size_t", "uint32", "uint32"], "stdcall");
    const protect = new NativeFunction(kernel.getExportByName("VirtualProtect"),
        "bool", ["pointer", "size_t", "uint32", "pointer"], "stdcall");
    // Native memory survives a diagnostic detach. Only the copied GameServer process owns it.
    const entry = allocate(NULL, Process.pageSize, 0x3000, 4);
    if (entry.isNull())
        throw new Error("Unable to allocate the native time opcode selector");

    const code = [
        0x9c, 0x52,                       // pushfd, push edx
        0x8b, 0x54, 0x24, 0x0c,           // mov edx, [esp+12] (packet)
        0x81, 0x3a, 0, 0, 0, 0,           // cmp dword [edx], bytePacketType
        0x75, 0x13,                       // jne legacy
        0x81, 0x7a, 0x10, 0, 0, 0, 0,     // cmp dword [edx+16], timeChangeWireOpcode
        0x75, 0x0a,                       // jne legacy
        0x5a, 0x9d,                       // pop edx, popfd
        0xb8, 0, 0, 0, 0,                 // mov eax, timeChangeWireOpcode
        0xc2, 0x04, 0x00,                 // ret 4
        0x5a, 0x9d,                       // legacy: pop edx, popfd
    ];
    entry.writeByteArray(code);
    entry.add(8).writeU32(bytePacketType.toUInt32());
    entry.add(17).writeU32(timeChangeWireOpcode);
    entry.add(26).writeU32(timeChangeWireOpcode);
    const tail = new X86Writer(entry.add(code.length), {pc:entry.add(code.length)});
    tail.putJmpAddress(lookup);
    tail.flush();
    tail.dispose();
    if (!protect(entry, Process.pageSize, 0x20, Memory.alloc(4)))
        throw new Error("Unable to make the time opcode selector executable");
    Memory.patchCode(call, 5, (address) => {
        const writer = new X86Writer(address, {pc:call});
        writer.putCallAddress(entry);
        writer.flush();
        writer.dispose();
    });
    send({state:"time_opcode_native_ready"});
}

installTimeOpcodeSelector();

// Play event packets share the same scalar class, so the stamp selects the opcode.
Interceptor.attach(phaseVa(0x00739830), {
    onEnter(args) {
        if (!this.returnAddress.equals(phaseVa(0x004028a2)))
            return;
        const packet = args[0];
        const type = packet.readPointer();
        const stamp = packet.add(16).readU32();
        if (type.equals(playEventPacketType)) {
            if (stamp === playEventReplyWireOpcode) {
                this.opcode = stamp;
                this.detail = {point:"play_event_reply_serialized", event_id:packet.add(20).readU32()};
            } else if (stamp === playEventHistoryWireOpcode) {
                this.opcode = stamp;
                this.detail = {point:"play_event_history_opcode_serialized"};
            }
        }
    },
    onLeave(result) {
        if (this.opcode !== undefined) {
            result.replace(ptr(this.opcode));
            send(this.detail);
        }
    },
});

const legacyScalarWriter = phaseVa(0x0040f280);
const writeLegacyScalar = new NativeFunction(legacyScalarWriter,
    "int", ["pointer", "pointer"], {abi:"thiscall", exceptions:"propagate"});
Interceptor.replace(legacyScalarWriter, new NativeCallback((packet, serializer) => {
    if (!packet.readPointer().equals(playEventPacketType) ||
        packet.add(16).readU32() !== playEventHistoryWireOpcode)
        return writeLegacyScalar(packet, serializer);

    const count = packet.add(20).readU32();
    const writer = serializer.add(16).readPointer();
    const writeDword = new NativeFunction(writer.readPointer().add(36).readPointer(),
        "int", ["pointer", "uint32"], {abi:"thiscall", exceptions:"propagate"});
    let result = writeDword(writer, count === 0 ? 0 : 1);
    if (count !== 0) {
        writeDword(writer, 1);
        result = writeDword(writer, count);
    }
    send({point:"play_event_history_serialized", records:count === 0 ? 0 : 1, count});
    return result;
}, "int", ["pointer", "pointer"], "thiscall"));

Interceptor.attach(phaseVa(0x00418210), {
    onEnter(args) {
        const packet = this.context.ecx;
        if (!packet.readPointer().equals(channelListType))
            return;
        const source = packet.add(20).readPointer();
        if (source.isNull())
            return;
        this.wrapper = args[0];
        listWriters.set(this.threadId, {source, wrapper:this.wrapper});
    },
    onLeave() {
        if (this.wrapper)
            listWriters.delete(this.threadId);
    },
});

Interceptor.attach(phaseVa(0x007356a0), {
    onEnter(args) {
        const selected = listWriters.get(this.threadId);
        if (!selected || !args[0].equals(selected.wrapper) || !args[1].equals(selected.source))
            return;
        const size = selected.source.add(8).readU32();
        const data = selected.source.add(12).readPointer();
        if (size === 0 || size > 65520 || data.isNull())
            return;
        const phase = gameTimePhase627();
        const request = ++listRequestSequence;
        let converted;
        const reply = recv("channel-time-" + request, (_message, bytes) => { converted = bytes; });
        send({point:"encode_channel_time", request, phase}, data.readByteArray(size));
        reply.wait();
        if (!converted)
            return;
        const payload = Memory.alloc(converted.byteLength);
        payload.writeByteArray(converted);
        const storage = Memory.alloc(16);
        storage.add(8).writeU32(converted.byteLength);
        storage.add(12).writePointer(payload);
        this.replacement = {storage, payload};
        args[1] = storage;
        send({point:"channel_time_serialized", phase, bytes:converted.byteLength});
    },
});

send({state:"time_change_wire_ready"});
