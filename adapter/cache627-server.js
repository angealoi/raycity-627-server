"use strict";

const stockCacheId = 8;
const stockFragmentLimit = 0xf000;
const stockCache = va(0x964cf8);
const outgoingStock = new Map();
let originalStock = [];
let stockFrames = new Map();

function readStockFragments() {
    const begin = stockCache.add(36).readPointer();
    const end = stockCache.add(40).readPointer();
    const count = (end.toUInt32() - begin.toUInt32()) / Process.pointerSize;
    if (!Number.isInteger(count) || count < 1 || count > 256)
        throw new Error("unexpected stock fragment vector size");

    const fragments = [];
    for (let index = 0; index < count; ++index) {
        const packet = begin.add(index * Process.pointerSize).readPointer();
        if (packet.isNull() || packet.add(20).readU8() !== stockCacheId)
            throw new Error("unexpected packet in stock fragment vector");
        const expectedPhase = index === count - 1 ? 2 : index === 0 ? 0 : 1;
        if (packet.add(21).readU8() !== expectedPhase)
            throw new Error("unexpected stock fragment phase");
        const storage = packet.add(24).readPointer();
        if (storage.isNull())
            throw new Error("stock fragment buffer is missing");
        const size = storage.add(8).readU32();
        const data = storage.add(12).readPointer();
        if (size < 1 || size > stockFragmentLimit || data.isNull())
            throw new Error("unexpected stock fragment length");
        fragments.push({ packet, storage, size, data });
    }
    return fragments;
}

rpc.exports.readstock = function () {
    originalStock = readStockFragments();
    const output = new Uint8Array(originalStock.reduce((size, fragment) => size + fragment.size, 0));
    let offset = 0;
    for (const fragment of originalStock) {
        output.set(new Uint8Array(fragment.data.readByteArray(fragment.size)), offset);
        offset += fragment.size;
    }
    return output.buffer;
};

rpc.exports.installstock = function (converted) {
    const current = readStockFragments();
    if (current.length !== originalStock.length || current.some((fragment, index) => {
        const previous = originalStock[index];
        return !fragment.packet.equals(previous.packet) || !fragment.storage.equals(previous.storage) ||
            !fragment.data.equals(previous.data) || fragment.size !== previous.size;
    }))
        throw new Error("native stock cache changed while preparing the converted version");

    const output = new Uint8Array(converted);
    if (Math.ceil(output.length / stockFragmentLimit) !== current.length)
        throw new Error("transformed stock cache needs a different fragment count");

    const replacements = new Map();
    current.forEach((fragment, index) => {
        const bytes = output.subarray(index * stockFragmentLimit, (index + 1) * stockFragmentLimit);
        const payload = Memory.alloc(bytes.length);
        payload.writeByteArray(bytes);
        // The native writer reads only the length and data members of MemBlock.
        const storage = Memory.alloc(16);
        storage.add(8).writeU32(bytes.length);
        storage.add(12).writePointer(payload);
        replacements.set(fragment.packet.toString(), { source: fragment.storage, storage, payload });
    });
    stockFrames = replacements;
    send({ point: "stock_cache_ready", cache: stockCacheId, fragments: current.length, wire_bytes: output.length });
};

// 0x6D48F0 rebuilds the cache objects. Its only caller (0x6CECA0, reached from 0x4E7BD0) is the one-shot
// server initialization: it ends with a `__debugbreak` if the "already initialized" flag (0x96424C) was
// set, so a second rebuild would stop the server itself. The converted cache is therefore not reinstalled
// here (converting from the script thread while the game thread rebuilds the fragment vector could read
// freed memory); the invalidation is only reported, and connections then receive the native 580 cache.
Interceptor.attach(va(0x6d48f0), {
    onEnter() {
        stockFrames.clear();
        originalStock = [];
        send({ point: "stock_cache_invalidated", cache: stockCacheId });
    }
});

Interceptor.attach(va(0x41d090), {
    onEnter(args) {
        const connection = outputConnections.get(this.threadId);
        const packet = this.context.ecx;
        if (!connection || connection.version !== 627 || packet.add(20).readU8() !== stockCacheId)
            return;
        const frame = stockFrames.get(packet.toString());
        if (!frame || !packet.add(24).readPointer().equals(frame.source)) {
            send({ point: "stock_cache_source_changed", cache: stockCacheId });
            return;
        }
        this.selected = true;
        outgoingStock.set(this.threadId, { frame, wrapper: args[0], phase: packet.add(21).readU8() });
    },
    onLeave() {
        if (this.selected)
            outgoingStock.delete(this.threadId);
    }
});

Interceptor.attach(va(0x7356a0), {
    onEnter(args) {
        const state = outgoingStock.get(this.threadId);
        if (!state || !args[0].equals(state.wrapper) || !args[1].equals(state.frame.source))
            return;
        args[1] = state.frame.storage;
        send({ point: "stock_cache_fragment_adapted", cache: stockCacheId, phase: state.phase,
            bytes: state.frame.storage.add(8).readU32() });
    }
});
