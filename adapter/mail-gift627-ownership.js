"use strict";

(() => {
    const image = Process.getModuleByName("GameServer.exe").base;
    const address = va => image.add(va - 0x400000);
    const types = [
        {list:0x5723c0, state:0x589380, packet:0x8d780c, database:0x8ee608},
        {list:0x572e00, state:0x58dc60, packet:0x8d7950, database:0x8ee698},
    ];
    const listings = new Map();
    const transitions = new Map();

    for (const type of types) {
        type.rows = new Map();
        Interceptor.attach(address(type.list), {
            onEnter() {
                const player = this.context.ecx;
                this.previous = listings.get(this.threadId);
                listings.set(this.threadId,{type,character:player.add(2724).readU32()});
            },
            onLeave() {
                if (this.previous)
                    listings.set(this.threadId,this.previous);
                else
                    listings.delete(this.threadId);
            }
        });
        Interceptor.attach(address(type.state), {
            onEnter() {
                this.previous = transitions.get(this.threadId);
                transitions.set(this.threadId,type);
            },
            onLeave() {
                if (this.previous)
                    transitions.set(this.threadId,this.previous);
                else
                    transitions.delete(this.threadId);
            }
        });
    }

    Interceptor.attach(address(0x7625a0), {
        onEnter(args) {
            const entry = listings.get(this.threadId);
            const packet = args[0];
            if (!entry || !entry.character || packet.isNull() ||
                !packet.readPointer().equals(address(entry.type.packet)))
                return;
            const begin = packet.add(28).readPointer();
            const size = packet.add(32).readPointer().sub(begin).toInt32();
            if (size < 0 || size > 120 || size % 4 !== 0)
                return;
            const ids = new Set();
            for (let i = 0; i < size; i += 4) {
                const row = begin.add(i).readPointer();
                if (!row.isNull())
                    ids.add(row.add(12).readU32());
            }
            const rows = entry.type.rows;
            rows.delete(entry.character);
            if (rows.size >= 4096)
                rows.delete(rows.keys().next().value);
            rows.set(entry.character,ids);
        }
    });

    Interceptor.attach(address(0x551300), {
        onEnter(args) {
            const type = transitions.get(this.threadId);
            const wrapper = args[0];
            if (!type || wrapper.isNull() || !wrapper.readPointer().equals(address(type.database)))
                return;
            const character = this.context.ecx.add(2724).readU32();
            const parameter = wrapper.add(112);
            const id = parameter.readU32();
            const owned = type.rows.get(character);
            if (!owned || !owned.has(id))
                parameter.writeU32(0);
        }
    });
    send({point:"mail_gift_owner_guard_ready"});
})();
