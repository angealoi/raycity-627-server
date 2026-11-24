"use strict";

(function () {
    const moduleBase = Process.getModuleByName("GameServer.exe").base;
    const va = address => moduleBase.add(address - 0x400000);
    const native = {abi: "thiscall", exceptions: "propagate"};
    const findOwnCard = new NativeFunction(va(0x5741f0), "pointer", ["pointer","pointer","uint32"], native);
    const release = new NativeFunction(va(0x401ce0), "int", ["pointer"], native);

    // These packet handlers reach procedures keyed only by card instance ID. Use the
    // existing per-character card list before either handler reaches the shared DB.
    for (const handler of [0x576b00, 0x576cc0]) {
        Interceptor.attach(va(handler), {
            onEnter(args) {
                const request = args[0];
                if (request.isNull())
                    return;
                const id = request.add(20).readU32();
                const holder = Memory.alloc(4);
                holder.writePointer(NULL);
                findOwnCard(this.context.ecx, holder, id);
                const card = holder.readPointer();
                if (card.isNull())
                    request.add(20).writeU32(0);
                else
                    release(card);
            }
        });
    }
})();
