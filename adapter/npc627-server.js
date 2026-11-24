// 627 extends each PcAddNpc entry just before its nested job list.
const npcPacketWriters = new Map();
const npcStateEmpty = Memory.alloc(6);
npcStateEmpty.writeByteArray([0, 0, 0, 0, 0, 0]);
const npcStateLegacyLevel = Memory.alloc(6);
// The 627 client falls back to the existing required-level field for 1..255.
npcStateLegacyLevel.writeByteArray([0, 0, 1, 0, 255, 0]);

Interceptor.attach(va(0x00417740), {
    onEnter(args) {
        const output = outputConnections.get(this.threadId);
        const packet = this.context.ecx;
        if (!output || output.version !== 627 || !packet.readPointer().equals(va(0x008d6ab4)))
            return;

        const count = packet.add(20).readU32();
        if (count === 0 || count > 32)
            return;

        this.previous = npcPacketWriters.get(this.threadId);
        this.batch = {serializer:args[0], entries:packet.add(24), count, written:0, missionLevels:[]};
        npcPacketWriters.set(this.threadId, this.batch);
    },
    onLeave() {
        if (!this.batch)
            return;
        if (this.previous)
            npcPacketWriters.set(this.threadId, this.previous);
        else
            npcPacketWriters.delete(this.threadId);
        const {count, written, missionLevels} = this.batch;
        send({point:"npc627_add_serialized", count, written, mission_levels:missionLevels});
    },
});

Interceptor.attach(va(0x00415de0), {
    onEnter(args) {
        const batch = npcPacketWriters.get(this.threadId);
        if (!batch || !this.returnAddress.equals(va(0x0041591c)) || !batch.serializer.equals(args[0]) ||
            batch.written >= batch.count)
            return;

        const entry = batch.entries.add(80 * batch.written);
        if (!args[1].equals(entry.add(52)))
            return;

        const kind = entry.add(48).readU8();
        const useLegacyLevel = kind >= 1 && kind <= 13;
        const writer = args[0].add(16).readPointer();
        const writeBytes = new NativeFunction(writer.readPointer().add(40).readPointer(),
            "void", ["pointer", "pointer", "int"], native);
        writeBytes(writer, useLegacyLevel ? npcStateLegacyLevel : npcStateEmpty, 6);
        if (useLegacyLevel) {
            batch.missionLevels.push({id:entry.add(8).readU32(), kind, required:entry.add(50).readU16()});
        }
        ++batch.written;
    },
});

send({state:"npc627_compat_ready"});
