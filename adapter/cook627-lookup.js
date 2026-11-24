// The 627 cook request identifies its input groups and optional item instance,
// but carries no recipe ID. Keep the empty records in cache 12 and exclude them
// only when they shadow an output-bearing recipe with the exact same input.
{
    const copyAddress = address => Process.mainModule.base.add(address - 0x400000);
    const fromCook = copyAddress(0x5f1e1b);
    const destroyRecipe = new NativeFunction(copyAddress(0x6c64b0), "void", ["pointer"], "thiscall");
    const collisionOutputCounts = new Map([[19168, 3], [20148, 10]]);
    const recipeSize = 44;

    Interceptor.attach(copyAddress(0x4842c0), {
        onEnter(args) {
            if (!this.returnAddress.equals(fromCook) || args[0].toInt32() !== 1)
                return;
            const input = args[1].readPointer();
            if (!args[1].add(4).readPointer().equals(input.add(8)) || input.add(4).readU32() !== 1)
                return;
            this.units = collisionOutputCounts.get(input.readU32());
            this.material = input.readU32();
            this.candidates = args[2];
        },
        onLeave() {
            if (!this.units)
                return;
            const first = this.candidates.readPointer();
            const trailing = first.add(recipeSize);
            const end = this.candidates.add(4);
            if (!end.readPointer().equals(trailing.add(recipeSize)))
                return;
            for (const candidate of [first, trailing]) {
                const input = candidate.add(8).readPointer();
                if (!candidate.add(12).readPointer().equals(input.add(8)) || input.readU32() !== this.material ||
                    input.add(4).readU32() !== 1)
                    return;
            }
            const product = first.add(20).readPointer();
            if (!first.add(24).readPointer().equals(product.add(8)) || product.readU32() !== 11838 ||
                product.add(4).readU32() !== this.units ||
                !trailing.add(20).readPointer().equals(trailing.add(24).readPointer()))
                return;
            destroyRecipe(trailing);
            end.writePointer(trailing);
            send({state: "cook_duplicate_empty_recipe_skipped", material: this.material, units: this.units});
        }
    });
}
