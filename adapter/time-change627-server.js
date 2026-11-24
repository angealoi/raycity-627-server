// The existing lucky-rain packet owns a native one-byte serializer and allocation.
// Mark only packets created here with the KR opcode before they enter the native queue.
const base = Process.getModuleByName("GameServer.exe").base;
const va = address => base.add(address - 0x400000);
const native = {abi:"thiscall", exceptions:"propagate"};
const connectionVersion = 676 * 4;
const timeChangeOpcode627 = 0x40fe06eb;
const gameClientTable627 = va(0x008ea9a4);
const luckyRainActive = va(0x0096bf48).add(288);
const newOneBytePacket627 = new NativeFunction(va(0x00447180), "pointer", []);
const enqueueTimeChange627 = new NativeFunction(va(0x007625a0), "void", ["pointer", "pointer"], native);
const timeChangeSessions627 = new Map();

function queueBytePacket627(connection, stamp, value) {
    const packet = newOneBytePacket627();
    if (packet.isNull())
        return false;
    packet.add(4).writeU32(1);
    packet.add(16).writeU32(stamp);
    packet.add(20).writeU8(value);
    enqueueTimeChange627(connection, packet);
    return true;
}

// Timer 6101 runs every 500 ms on the live native communicator, including idle sessions.
Interceptor.attach(va(0x00566870), {
    onEnter(args) {
        if (args[0].toUInt32() !== 6101)
            return;
        const connection = this.context.ecx;
        if (!connection.readPointer().equals(gameClientTable627) ||
            connection.add(connectionVersion).readU32() !== 627 ||
            connection.add(28).readU32() !== 1 || connection.add(4012).readU8() !== 0)
            return;
        const networkId = connection.add(0xa6c).readU32();
        if (networkId === 0)
            return;
        const key = connection.toString();
        const previous = timeChangeSessions627.get(key);
        const first = previous?.networkId !== networkId;
        const phase = gameTimePhase627();
        if (!first && phase === previous.phase)
            return;
        if (!queueBytePacket627(connection, timeChangeOpcode627, phase)) {
            send({ point:"time_change_allocation_failed" });
            return;
        }
        timeChangeSessions627.set(key, {networkId, phase});
        send({ point:"time_change_queued", phase, network_id:networkId });
        if (first && luckyRainActive.readU8() === 1 && queueBytePacket627(connection, 0, 1))
            send({ point:"lucky_rain_initial_sync", network_id:networkId });
    },
});

for (const address of [0x00551930, 0x00550670]) {
    Interceptor.attach(va(address), {
        onEnter() {
            timeChangeSessions627.delete(this.context.ecx.toString());
        },
    });
}

send({ state:"time_change_compat_ready", durations_seconds:timeChangeDurations });
