// Part of gs_image_test.cpp (included there, after gs_image_car_mission.inc whose helpers it uses): area "slot48" on
// the mapped GameServer image with the DLL's patches applied.
//   - the patched bytes (three loop bounds of the ability calculation, PqNewCharacter size and loop, CarDefaultEquip
//     cells, the display car item test)
//   - the server's own option list packer 0x455560 EXECUTED, to pin the list format the DLL re-packs
//   - the display car path EXECUTED with the server's instructions: the <item> store fragment 0x4F6F45..0x4F6F9D of
//     the XML loader 0x4F6270 on a frame laid out like the loader's (no = 5 stored by the server, no = 42 no longer
//     overwrites the option count, no = 42..47 reach the DLL), the loader's packer call 0x4F6FA2, and then
//     OcParamCar::Write inside the send loop of a client connection: the cells 42..47 are on the wire.
//   - round 15: the ability sum 0x6C32B0 EXECUTED on fake 48 cell arrays with its callees replaced (definition
//     lookup, set bonus, option group function): which cells' options are summed (test_option_sum)
// Not executed: the caller 0x5A80E0 with a real inventory, the real option group function 0x484700 (needs the item
// manager's maps) and the PqNewCharacter handler (database): live checks.
namespace s48 {

using cm::Saved;
using cm::Serializer;
using cm::Writer;

// Frame of 0x4F6270 as its item loop uses it: [ebp-10h] object, [ebp-28h] no (u16), [ebp-20h] id, [ebp-2Ch] option1,
// [ebp-30h] option2, [ebp-24h] option3. The fragment keeps the stack level (the DLL stub pushes and pops six
// arguments), so the `ret` planted at 0x4F6D42 (next item) returns here.
__declspec(naked) static void __cdecl run_item(unsigned char* /*object*/, uint32_t /*no*/, uint32_t /*id*/,
                                               uint32_t /*option1*/, uint32_t /*option2*/, uint32_t /*option3*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x500
        mov eax, [ebp + 8]
        mov [ebp - 0x10], eax
        mov eax, [ebp + 12]
        mov word ptr [ebp - 0x28], ax
        mov eax, [ebp + 16]
        mov [ebp - 0x20], eax
        mov eax, [ebp + 20]
        mov [ebp - 0x2C], eax
        mov eax, [ebp + 24]
        mov [ebp - 0x30], eax
        mov eax, [ebp + 28]
        mov [ebp - 0x24], eax
        mov ecx, 0x4F6F45
        call ecx
        mov esp, ebp
        pop ebp
        ret
    }
}
// The loader's `mov ecx,[ebp-10h] / call 0x455560` (0x4F6FA2); the `ret` planted at 0x4F6FAA returns here.
__declspec(naked) static void __cdecl run_finish(unsigned char* /*object*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x500
        mov eax, [ebp + 8]
        mov [ebp - 0x10], eax
        mov ecx, 0x4F6FA2
        call ecx
        mov esp, ebp
        pop ebp
        ret
    }
}

static unsigned char g_car[0x380];
static Writer g_kr;
static void __cdecl send_side(void* /*conn*/) {
    Serializer ser = {{}, &g_kr};
    cm::wreset(&g_kr);
    ((cm::Method1)0x456F30)(g_car, nullptr, &ser);
}

// 0x455560 as decompiled, on a copy
static uint32_t pack_reference(const int32_t* values, int32_t* out) {
    int32_t scratch[127] = {0};
    int n = 0;
    for (int i = 0; i < 126; i++) {
        if (values[i] > 0) {
            if (scratch[n] < 0) ++n;
            scratch[n++] = values[i];
        } else {
            --scratch[n];
        }
    }
    if (scratch[n] < 0) ++n;
    memcpy(out, scratch, 4 * (size_t)n);
    return (uint32_t)n;
}
// reader side (0x456BB0): a value > 0 is an entry, -k is k empty entries
static int expand(const int32_t* list, uint32_t count, int32_t* out, int capacity) {
    int n = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (list[i] > 0) { if (n >= capacity) return -1; out[n++] = list[i]; }
        else { for (int k = 0; k < -list[i]; k++) { if (n >= capacity) return -1; out[n++] = 0; } }
    }
    return n;
}

// ---- round 15: the ability sum 0x6C32B0 EXECUTED (patched: 48 cells, the 627 client's option cell rule) ----------------
// What it calls is replaced for the run: the set bonus 0x484670, the definition lookup 0x483610 (thiscall(out*, id)
// retn 8, returns out), __RTDynamicCast (import thunk 0x73315C; returns its first argument), the release 0x401CE0
// (the fake definitions are not counted objects) and the option group function 0x484700, which records. The kind
// predicate 0x486F90 (socket kinds) is the server's.
struct OptDef { unsigned char bytes[96]; };  // +22 kind (u16), +78 equip id (u16)
static OptDef g_opt_defs[64];
static uint32_t g_opt_groups[64];
static void* g_opt_stats[64];
static void* g_opt_this[64];
static int g_opt_count = 0, g_opt_set_calls = 0;
static uint32_t* g_opt_set_ids = nullptr;
static void** __fastcall opt_lookup(void*, void*, void** out, uint32_t id) {
    *out = (id && id < 64) ? (void*)&g_opt_defs[id] : nullptr;
    return out;
}
static int __fastcall opt_group(void* self, void*, uint32_t group, void* stats) {
    if (g_opt_count < 64) { g_opt_groups[g_opt_count] = group; g_opt_stats[g_opt_count] = stats; g_opt_this[g_opt_count] = self; }
    g_opt_count++;
    return 0;
}
static int __fastcall opt_set(void*, void*, uint32_t* ids, void*) { g_opt_set_calls++; g_opt_set_ids = ids; return 0; }
typedef char(__fastcall* OptCalcFn)(void* manager, void* edx, uint32_t* ids, uint32_t* options, uint16_t* kinds, void* stats);

static void test_option_sum() {
    // the patch as bytes: jmp DLL at the head of the filter, the rest of the function untouched
    CHECK(*(unsigned char*)0x6C3393 == 0xE9 && in_dll(call_target(0x6C3393)));
    static const unsigned char before[] = {0x83, 0x7D, 0xF0, 0x00, 0x74, 0x32};  // cmp [ebp-10h],0 / jz next
    static const unsigned char loop_jmp[] = {0xEB, 0xA5};                         // 0x6C33C5: jmp short 0x6C336C
    static const unsigned char socket_test[] = {0x83, 0x7D, 0xFC, 0x1B, 0x0F, 0x83};  // sockets stay below cell 27
    CHECK(memcmp((void*)0x6C338D, before, sizeof(before)) == 0 && memcmp((void*)0x6C33C5, loop_jmp, 2) == 0);
    CHECK(memcmp((void*)0x6C33E2, socket_test, sizeof(socket_test)) == 0);
    CHECK(*(unsigned char*)0x484700 == 0x55 && *(unsigned char*)0x6C32DE == 0x30);
    CHECK(*(uint16_t*)0x73315C == 0x25FF && call_target(0x6C3318) == (void*)0x73315C);

    Saved s_set, s_lookup, s_cast, s_release, s_group;
    cm::jump_stub(&s_set, 0x484670, (void*)opt_set);
    cm::jump_stub(&s_lookup, 0x483610, (void*)opt_lookup);
    cm::stub(&s_cast, 0x73315C, cm::kReturnArg1, sizeof(cm::kReturnArg1));
    cm::stub(&s_release, 0x401CE0, cm::kRet, 1);
    cm::jump_stub(&s_group, 0x484700, (void*)opt_group);

    struct Cell { int cell; uint16_t kind; uint32_t opt[3]; };
    const uint32_t saber_full = (653u << 20) | (641u << 10) | 632u, saber_two = (700u << 20) | (701u << 10);
    static const int kManager = 0x9649A8;
    uint32_t ids[48], options[144];
    uint16_t kinds[48];
    unsigned char stats[16];
    auto run = [&](const Cell* cells, int n, void* stats_arg) {
        memset(ids, 0, sizeof(ids)); memset(options, 0, sizeof(options)); memset(kinds, 0xEE, sizeof(kinds));
        memset(g_opt_defs, 0, sizeof(g_opt_defs));
        for (int i = 0; i < n; i++) {
            const int c = cells[i].cell;
            ids[c] = (uint32_t)c + 1;
            memcpy(g_opt_defs[c + 1].bytes + 22, &cells[i].kind, 2);
            const uint16_t equip = (uint16_t)(0x100 + c);
            memcpy(g_opt_defs[c + 1].bytes + 78, &equip, 2);
            memcpy(&options[3 * c], cells[i].opt, 12);
        }
        g_opt_count = 0; g_opt_set_calls = 0; g_opt_set_ids = nullptr;
        ((OptCalcFn)0x6C32B0)((void*)(uintptr_t)kManager, nullptr, ids, options, kinds, stats_arg);
    };

    // (1) a car with every interesting cell filled. Loadout of the test character: emblem 19798 in cell 43 with the
    // option group 763, turbo 785 in 46, 266 in 47.
    static const Cell full[] = {
        {0, 104, {0x00050006, 0, 0}},  // socket kind below 27: the value itself, then the sockets hi1, lo1
        {11, 117, {14, 45, 61}},       // engine: three groups
        {18, 102, {3610, 0, 0}},       // glass: summed by the 627 client (580: skipped)
        {20, 115, {3550, 0, 0}},       // decal: never (the value is a paint item)
        {26, 101, {7, 0, 0}},
        {27, 104, {0x00080009, 900, 0}},  // appearance 2: neither the options nor the sockets
        {38, 103, {901, 0, 0}},
        {39, 101, {902, 0, 0}},
        {40, 101, {903, 0, 0}},        // not in the client's list
        {41, 125, {saber_full, 1, saber_two}},  // saber: 3 groups, empty socket, 2 groups
        {42, 126, {904, 0, 0}},
        {43, 127, {763, 0, 0}},        // emblem
        {44, 102, {905, 0, 0}},        // glass 2: never, even with a definition
        {45, 128, {0, 906, 0}},
        {46, 129, {785, 0, 0}},
        {47, 130, {266, 0, 907}},
    };
    run(full, (int)(sizeof(full) / sizeof(full[0])), stats);
    static const uint32_t want[] = {0x00050006, 5, 6, 14, 45, 61, 3610, 7, 902, 653, 641, 632, 700, 701,
                                    904, 763, 906, 785, 266, 907};
    const int want_n = (int)(sizeof(want) / sizeof(want[0]));
    CHECK(g_opt_count == want_n);
    for (int i = 0; i < want_n && i < g_opt_count; i++)
        CHECK(g_opt_groups[i] == want[i] && g_opt_stats[i] == (void*)stats && g_opt_this[i] == (void*)(uintptr_t)kManager);
    bool emblem = false;
    for (int i = 0; i < g_opt_count && i < 64; i++) emblem = emblem || g_opt_groups[i] == 763;
    CHECK(emblem);
    CHECK(g_opt_set_calls == 1 && g_opt_set_ids == ids);
    // the kinds array is written for all 48 cells: equip id of a filled cell, 0 of an empty one
    CHECK(kinds[43] == 0x100 + 43 && kinds[47] == 0x100 + 47 && kinds[0] == 0x100 && kinds[1] == 0 && kinds[28] == 0);

    // (2) options only in the appearance 2 cells 27..38, in 40 and 44: nothing is summed
    {
        Cell outside[14];
        int n = 0;
        for (int c = 27; c <= 38; c++) { const Cell x = {c, 127, {763, 763, 763}}; outside[n++] = x; }
        const Cell c40 = {40, 101, {763, 0, 0}}, c44 = {44, 102, {763, 763, 763}};
        outside[n++] = c40; outside[n++] = c44;
        run(outside, n, stats);
        CHECK(g_opt_count == 0 && g_opt_set_calls == 1);
    }
    // (3) saber values that hold no rune: 0, 1, a plain group id (bits 20..29 empty), second group missing
    {
        static const Cell saber[] = {{41, 125, {653, 1, (5u << 20) | 77u}}};
        run(saber, 1, stats);
        CHECK(g_opt_count == 1 && g_opt_groups[0] == 5);
    }
    // (4) no stats object (the test the replaced code had): the emblem's group is not handed on
    {
        static const Cell one[] = {{43, 127, {763, 0, 0}}, {11, 117, {14, 0, 0}}};
        run(one, 2, nullptr);
        CHECK(g_opt_count == 0);
        // and no option array at all: the kinds are still written
        memset(kinds, 0xEE, sizeof(kinds));
        ((OptCalcFn)0x6C32B0)((void*)(uintptr_t)kManager, nullptr, ids, nullptr, kinds, stats);
        CHECK(g_opt_count == 0 && kinds[43] == 0x100 + 43 && kinds[42] == 0);
    }

    cm::restore(&s_group);
    cm::restore(&s_release);
    cm::restore(&s_cast);
    cm::restore(&s_lookup);
    cm::restore(&s_set);
    CHECK(*(unsigned char*)0x484700 == 0x55 && *(unsigned char*)0x401CE0 == 0x55 && *(unsigned char*)0x483610 == 0x55);
}

static void test_slot48() {
    test_option_sum();
    // ---- the patches, as bytes ---------------------------------------------------------------------------------------
    CHECK(*(unsigned char*)0x5A80E0 == 0xE9 && in_dll(call_target(0x5A80E0)));  // recalculation detour
    CHECK(in_dll(call_target(0x5A82DE)));                                        // its call of 0x6C32B0
    CHECK(*(unsigned char*)0x6C32B0 == 0x55 && *(unsigned char*)0x484670 == 0x55 && *(unsigned char*)0x484470 == 0x55);
    CHECK(*(unsigned char*)0x6C32DE == 0x30 && *(unsigned char*)0x4844B1 == 0x30 && *(unsigned char*)0x4845F6 == 0x30);
    CHECK(*(unsigned char*)0x5A8230 == 0x2A);  // the caller's own filter stays 42 (its arrays are 42 wide)
    CHECK(*(uint32_t*)0x41F0A7 == 0xEC && *(unsigned char*)0x55931F == 0x30);
    CHECK(*(unsigned char*)0x41F21A == 0xA8);  // the 580 reader still takes 168 bytes
    CHECK(*(unsigned char*)0x6C2974 == 0x30);
    CHECK(*(unsigned char*)0x4F6F4C == 0x7C && *(unsigned char*)0x4F6F4E == 0xE9 && in_dll(call_target(0x4F6F4E)));
    CHECK(in_dll(call_target(0x4F6FA5)) && *(unsigned char*)0x455560 == 0x55);

    // ---- the server's packer on a raw option array ----------------------------------------------------------------------
    // 0x455560 clears its scratch array with the C runtime's memset: import slot 0x8D2254 (jmp thunk 0x733156), which
    // the host leaves empty like every MSVCR80 import
    CHECK(*(uint16_t*)0x733156 == 0x25FF && *(uint32_t*)0x733158 == 0x8D2254);
    *(void**)0x8D2254 = (void*)(void* (__cdecl*)(void*, int, size_t))memset;
    {
        static unsigned char object[0x380];
        memset(object, 0, sizeof(object));
        int32_t values[126] = {0};
        values[0] = 500; values[1] = 501; values[4] = -9; values[33] = 1133; values[34] = 7; values[125] = 99;
        memcpy(object + 200, values, sizeof(values));
        ((int(__fastcall*)(void*, void*))0x455560)(object, nullptr);
        int32_t want[127];
        const uint32_t n = pack_reference(values, want);
        CHECK(*(uint32_t*)(object + 196) == n && n == 7);
        CHECK(memcmp(object + 200, want, 4 * (size_t)n) == 0);
        static const int32_t by_hand[7] = {500, 501, -31, 1133, 7, -90, 99};
        CHECK(memcmp(object + 200, by_hand, sizeof(by_hand)) == 0);
        int32_t back[126];
        CHECK(expand((const int32_t*)(object + 200), n, back, 126) == 126 && back[33] == 1133 && back[4] == 0);
    }

    // ---- display car: XML items -> object + DLL -> wire ---------------------------------------------------------------
    cm::WideString s1, s2, s3;
    memset(g_car, 0, sizeof(g_car));
    put32at(g_car, 0x8DC0A8);  // OcParamCar vtable (not used by the calls below)
    g_car[24] = 2;
    g_car[26] = 0x39; g_car[27] = 0x05;  // car id 1337
    {
        const wchar_t* t1 = cm::wide(&s1, L"Driver"); const wchar_t* t2 = cm::wide(&s2, L"Show"); const wchar_t* t3 = cm::wide(&s3, L"");
        memcpy(g_car + 748, &t1, 4); memcpy(g_car + 756, &t2, 4); memcpy(g_car + 768, &t3, 4);
    }
    Saved s_next, s_after_pack;
    cm::stub(&s_next, 0x4F6D42, cm::kRet, 1);
    cm::stub(&s_after_pack, 0x4F6FAA, cm::kRet, 1);

    run_item(g_car, 5, 5555, 51, 0, 53);  // stored by the server's own instructions
    CHECK(*(uint32_t*)(g_car + 28 + 4 * 5) == 5555);
    CHECK(*(uint32_t*)(g_car + 200 + 4 * 15) == 51 && *(uint32_t*)(g_car + 200 + 4 * 17) == 53);
    run_item(g_car, 41, 4141, 0, 0, 0);
    CHECK(*(uint32_t*)(g_car + 28 + 4 * 41) == 4141);
    // no = 42: the 580 code wrote the id over the option count (+196) and options over the list; now it goes to the DLL
    run_item(g_car, 42, 19957, 4201, 0, 0);
    CHECK(*(uint32_t*)(g_car + 196) == 0);
    CHECK(*(uint32_t*)(g_car + 200 + 4 * 126) == 0 && g_car[704] == 0);
    run_item(g_car, 45, 20247, 0, 0, 0);
    run_item(g_car, 47, 20508, 0, 4772, 4773);
    run_item(g_car, 48, 1, 1, 1, 1);     // beyond the 627 cells: ignored
    run_item(g_car, 0xFFFF, 1, 1, 1, 1);
    static unsigned char before_finish[0x380];
    memcpy(before_finish, g_car, sizeof(g_car));
    run_finish(g_car);  // the server's packer, through the DLL
    cm::restore(&s_next);
    cm::restore(&s_after_pack);
    CHECK(*(uint32_t*)(g_car + 196) == 5);  // 51, -1, 53, (-108: up to 125) => {-15, 51, -1, 53, -108}
    static const int32_t packed[5] = {-15, 51, -1, 53, -108};
    CHECK(memcmp(g_car + 200, packed, sizeof(packed)) == 0);
    CHECK(memcmp(g_car + 28, before_finish + 28, 168) == 0);  // ids untouched by the packer

    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);  // ClientTcpCommunicator
    cm::run_in_loop(cm::kSendLoop, conn, send_side);
    static Writer legacy;
    {
        Serializer ser = {{}, &legacy};
        cm::wreset(&legacy);
        ((cm::Method1)0x456F30)(g_car, nullptr, &ser);  // not inside a client send loop: the original 580 writer
    }
    {
        const int ids_at = 9 + 1 + 2;
        const int list_at_legacy = ids_at + 168;
        const int tail_legacy = list_at_legacy + 4 + 4 * 5;  // the 42 per-cell bytes and what follows
        CHECK(legacy.n > tail_legacy + 42);
        CHECK(memcmp(legacy.bytes + ids_at, g_car + 28, 168) == 0);
        // 627: the same head, then the six ids of the cells 42..47
        CHECK(memcmp(g_kr.bytes, legacy.bytes, (size_t)list_at_legacy) == 0);
        static const uint32_t ext_ids[6] = {19957, 0, 0, 20247, 0, 20508};
        CHECK(memcmp(g_kr.bytes + list_at_legacy, ext_ids, 24) == 0);
        // the option list covers 144 entries now
        const int list_at = list_at_legacy + 24;
        uint32_t count = 0;
        memcpy(&count, g_kr.bytes + list_at, 4);
        CHECK(count >= 5 && count <= 144);
        int32_t list[144], entries[144];
        if (count <= 144) {
            memcpy(list, g_kr.bytes + list_at + 4, 4 * (size_t)count);
            CHECK(expand(list, count, entries, 144) == 144);
            for (int i = 0; i < 144; i++) {
                const int32_t want = i == 15 ? 51 : i == 17 ? 53 : i == 126 ? 4201 : i == 142 ? 4772 : i == 143 ? 4773 : 0;
                CHECK(entries[i] == want);
            }
            // then the 42 per-cell bytes, 6 more, and the rest exactly as the 580 writer has it
            const int tail = list_at + 4 + 4 * (int)count;
            static const unsigned char zeros[6] = {0};
            CHECK(memcmp(g_kr.bytes + tail, legacy.bytes + tail_legacy, 42) == 0);
            CHECK(memcmp(g_kr.bytes + tail + 42, zeros, 6) == 0);
            CHECK(g_kr.n - (tail + 48) == legacy.n - (tail_legacy + 42));
            CHECK(memcmp(g_kr.bytes + tail + 48, legacy.bytes + tail_legacy + 42, (size_t)(legacy.n - tail_legacy - 42)) == 0);
        }
    }
    // the same address loaded again without items in the new cells: the entry is gone, the plain 48 cell form is sent
    {
        Saved s2_next, s2_after;
        cm::stub(&s2_next, 0x4F6D42, cm::kRet, 1);
        cm::stub(&s2_after, 0x4F6FAA, cm::kRet, 1);
        memset(g_car + 200, 0, 504);
        put32at(g_car + 196, 0);
        run_item(g_car, 5, 5555, 51, 0, 53);
        run_finish(g_car);
        cm::restore(&s2_next);
        cm::restore(&s2_after);
        cm::run_in_loop(cm::kSendLoop, conn, send_side);
        static const unsigned char zeros24[24] = {0};
        CHECK(memcmp(g_kr.bytes + 12 + 168, zeros24, 24) == 0);
        CHECK(g_kr.n == legacy.n + 30);
    }
    free(conn);
}

}  // namespace s48
