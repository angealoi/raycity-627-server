"use strict";

const appendNativeEquipOption = new NativeFunction(
    va(0x484700), "int", ["pointer", "int", "pointer"], "thiscall"
);

function appendKRAppearanceOptions(inventory, result) {
    if (inventory.isNull() || result.isNull())
        return;
    const begin = inventory.add(24).readPointer();
    const end = inventory.add(28).readPointer();
    const bytes = end.toUInt32() - begin.toUInt32();
    if (begin.isNull() || bytes < 0 || bytes > 255 * 64 || bytes % 64 !== 0)
        return;
    const manager = va(0x9649a8);
    for (let offset = 0; offset < bytes; offset += 64) {
        const item = begin.add(offset);
        const slot = item.add(8).readU8();
        if ((slot !== 42 && slot !== 43) || item.add(29).readU8() !== 1)
            continue;
        for (let option = 0; option < 3; ++option) {
            const group = item.add(40 + option * 4).readS32();
            if (group !== 0)
                appendNativeEquipOption(manager, group, result);
        }
    }
}

function installKRAppearanceOptionHooks() {
    const equipped = new Map();
    Interceptor.attach(va(0x5a80e0), {
        onEnter(args) {
            this.previous = equipped.get(this.threadId);
            equipped.set(this.threadId, args[0]);
        },
        onLeave() {
            if (this.previous)
                equipped.set(this.threadId, this.previous);
            else
                equipped.delete(this.threadId);
        },
    });
    Interceptor.attach(va(0x6c32b0), {
        onEnter(args) {
            if (!this.returnAddress.equals(va(0x5a82e3)))
                return;
            this.inventory = equipped.get(this.threadId);
            this.output = args[3];
        },
        onLeave() {
            if (this.inventory)
                appendKRAppearanceOptions(this.inventory, this.output);
        },
    });
    send({ state: "appearance_slot_options_ready" });
}
