// Notify the custom pearl-box quest after the native binding handler commits its recipe.
function installQuest627BindingProgress() {
    const fixtureQuest = 627042;
    const box = 11804;
    const pearl = 3125;
    const transformProcedure = va(0x8f5f1c);
    const pending = new Map();
    const lock = new NativeFunction(va(0x73e280), "void", ["pointer"], native);
    const unlock = new NativeFunction(va(0x73e2c0), "void", ["pointer"], native);
    const findQuest = new NativeFunction(va(0x6a7110), "pointer", ["pointer", "pointer", "int"], native);
    const recordCombination = new NativeFunction(va(0x6978b0), "pointer",
        ["pointer", "pointer", "int", "int"], native);
    const releaseQuest = new NativeFunction(va(0x401ce0), "int", ["pointer"], native);

    Interceptor.attach(va(0x5f4070), {
        onEnter(args) {
            const worker = this.context.ecx;
            if (worker.add(676 * 4).readU32() !== 627)
                return;
            const request = args[0];
            const materials = request.add(24).readPointer();
            if (materials.isNull() || !request.add(28).readPointer().equals(materials.add(64)) ||
                    materials.readU32() !== box || materials.add(32).readU32() !== pearl)
                return;
            this.previous = pending.get(this.threadId);
            this.binding = {worker, committed:false};
            pending.set(this.threadId, this.binding);
        },
        onLeave() {
            if (!this.binding)
                return;
            if (this.previous)
                pending.set(this.threadId, this.previous);
            else
                pending.delete(this.threadId);
            if (!this.binding.committed)
                return;
            const worker = this.binding.worker;
            const quests = worker.add(0xae0 + 204);
            const ref = Memory.alloc(Process.pointerSize);
            ref.writePointer(ptr(0));
            lock(quests);
            try {
                findQuest(quests, ref, fixtureQuest);
                const quest = ref.readPointer();
                if (!quest.isNull() && quest.add(12).readU8() === 0) {
                    recordCombination(quest, worker, box, pearl);
                    send({point:"quest627_binding_recorded", quest:fixtureQuest, materials:[box, pearl]});
                }
            } finally {
                const quest = ref.readPointer();
                if (!quest.isNull())
                    releaseQuest(quest);
                unlock(quests);
            }
        }
    });

    Interceptor.attach(va(0x551300), {
        onEnter(args) {
            const binding = pending.get(this.threadId);
            if (binding && this.context.ecx.equals(binding.worker) &&
                    args[0].readPointer().equals(transformProcedure))
                this.binding = binding;
        },
        onLeave(result) {
            if (this.binding && (result.toUInt32() & 0xff) !== 0)
                this.binding.committed = true;
        }
    });
}

installQuest627BindingProgress();
send({state:"quest627_binding_ready"});
