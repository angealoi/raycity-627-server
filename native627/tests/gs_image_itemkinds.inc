// Part of gs_image_test.cpp (included there): area "itemkinds" on the mapped GameServer image with the DLL's patches
// applied. The item definition loader's own dispatch 0x4D482B..0x4D48BB is EXECUTED for a kind (the instructions of
// the server, the index table as the DLL left it, the server's jump table): the first instruction of every body the
// dispatch can reach is replaced for the duration of the test by `mov eax,<its address> / ret`, so the call returns
// the body the loader would have run for that kind. Bodies: the 8 cases of the jump table and the three range
// branches (301..305, 310..315, 321).
// Not executed: the bodies themselves and the rest of the loader 0x4D3E40 (they need the server's string manager,
// its database row objects and the STLport item map), so "the definition enters the map" is a live check.
#include "../src/gs/wire_itemkinds.h"

namespace ik {

// The fragment reads the kind from [ebp-1F0h], keeps its work value in [ebp-7A0h], uses eax / ecx / edx and does not
// touch the stack, so the return address pushed by `call ecx` is what the planted `ret` pops.
__declspec(naked) static uint32_t __cdecl dispatch(uint32_t /*kind*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x800
        mov eax, [ebp + 8]
        mov word ptr [ebp - 0x1F0], ax
        mov ecx, 0x4D482B
        call ecx
        mov esp, ebp
        pop ebp
        ret
    }
}

static void test_item_kinds() {
    using namespace rc627::gs;
    const unsigned char* table = (const unsigned char*)0x4D5C10;
    uint32_t jump[8];
    memcpy(jump, (void*)0x4D5BF0, sizeof(jump));
    CHECK(jump[kKindItem] == 0x4D48BC && jump[kKindEquip] == 0x4D4F97 && jump[kKindUnhandled] == 0x4D57BB);
    // the six entries after both areas (appearance: 126 / 127, itemkinds: 39, 128..130); the neighbours unchanged
    CHECK(table[37] == 0 && table[38] == 0 && table[39] == 7);
    static const unsigned char around_126[8] = {0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x07, 0x07};  // kinds 125..132
    CHECK(memcmp(table + 124, around_126, 8) == 0);
    CHECK(kr_item_kinds_missing(table) == 0);

    uint32_t bodies[11];
    memcpy(bodies, jump, sizeof(jump));
    bodies[8] = 0x4D55AB; bodies[9] = 0x4D565C; bodies[10] = 0x4D570D;
    unsigned char saved[11][6];
    for (int i = 0; i < 11; i++) {
        unsigned char stub[6] = {0xB8, 0, 0, 0, 0, 0xC3};
        put32at(stub + 1, bodies[i]);
        memcpy(saved[i], (void*)(uintptr_t)bodies[i], 6);
        plant(bodies[i], stub, 6);
    }
    // the kinds this area adds, and the two of the area "appearance"
    CHECK(dispatch(39) == 0x4D48BC);  // PlayAlone ticket: the ItemDefItem body
    CHECK(dispatch(126) == 0x4D4F97 && dispatch(127) == 0x4D4F97);
    CHECK(dispatch(128) == 0x4D4F97 && dispatch(129) == 0x4D4F97 && dispatch(130) == 0x4D4F97);  // the ItemDefEquip body
    // every kind of the KR item cache reaches the body of the class the KR cache holds; none reaches the default
    int kr_unhandled = 0, kr_wrong = 0;
    for (size_t i = 0; i < kKrItemKindCount; i++) {
        const uint16_t kind = kKrItemKinds[i].kind;
        const uint32_t got = dispatch(kind);
        const uint32_t want = kind >= 310 ? (kind == 321 ? 0x4D570Du : 0x4D565Cu) : kind >= 301 ? 0x4D55ABu : jump[kKrItemKinds[i].cls];
        if (got == 0x4D57BB) kr_unhandled++;
        if (got != want) kr_wrong++;
    }
    CHECK(kr_unhandled == 0 && kr_wrong == 0);
    // every other value: what the rule says, and the default for the kinds nobody uses
    int mismatch = 0;
    for (uint32_t kind = 0; kind <= 400; kind++) {
        const uint32_t got = dispatch(kind);
        const uint8_t cls = item_kind_class(table, (uint16_t)kind);
        const bool high = kind >= 301;
        if (high ? (got == 0x4D57BB) != (cls == kKindUnhandled) : got != jump[cls]) mismatch++;
    }
    CHECK(mismatch == 0);
    CHECK(dispatch(0) == 0x4D57BB && dispatch(40) == 0x4D57BB && dispatch(119) == 0x4D57BB && dispatch(131) == 0x4D57BB);
    CHECK(dispatch(200) == 0x4D57BB && dispatch(202) == 0x4D57BB && dispatch(306) == 0x4D57BB && dispatch(65535) == 0x4D57BB);
    for (int i = 0; i < 11; i++) plant(bodies[i], saved[i], 6);
}

}  // namespace ik
