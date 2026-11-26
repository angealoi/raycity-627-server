// Part of gs_image_test.cpp (included there): areas "eatitem", "run" (night RUN) and "skillparam" on the mapped
// GameServer image with the DLL's patches applied.
//   kind 30      the objective factory's own dispatch 0x6870A7..0x6870DC is EXECUTED (the DLL's stub inside it, the
//                server's index and jump tables); the first instruction of every case body is replaced for the test
//                by `mov eax,<its address> / ret`, so the call returns the body the factory would have run.
//                The base initialiser 0x68BA80 runs through its detour on a kind 30 record (the original ends in a
//                breakpoint for it) and on a 580 kind.
//   night RUN    the stub that replaced the <EventName> read of the RUN start is called with a frame like that of
//                0x6EC980 (manager at [ebp-0A6Ch]); the XML reader 0x7366C0 is replaced by a fake that returns a
//                name. Then PcRUNApplyCount is written inside the send loop of a client connection.
//   skill rows   the replaced cache builder call: with an empty skill map nothing is filed and the builder (cut
//                short here) is reached with its three arguments; the callee pops them.
// Not executed: the factory's case bodies, the parameter object and the McEvent handler (they need the registrar,
// the mission objects and the string manager), the round judge (needs a RUN round with STLport maps): live checks.
namespace e19 {

static volatile int g_esp_delta = 0x7FFFFFFF;

// ---- kind 30 -------------------------------------------------------------------------------------------------------------
__declspec(naked) static uint32_t __cdecl factory_dispatch(const void* /*record*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x800
        mov eax, [ebp + 8]
        mov [ebp - 8], eax
        mov ecx, 0x6870A7
        call ecx
        mov esp, ebp
        pop ebp
        ret
    }
}

static void test_objective_kind30() {
    // the patch: call + 4 nop over the two instructions; the bound check behind it untouched
    CHECK(*(unsigned char*)0x6870AA == 0xE8 && in_dll(call_target(0x6870AA)));
    static const unsigned char nops[4] = {0x90, 0x90, 0x90, 0x90};
    CHECK(memcmp((void*)0x6870AF, nops, 4) == 0);
    static const unsigned char after[6] = {0x8B, 0x85, 0x6C, 0xFD, 0xFF, 0xFF};  // mov eax,[ebp-294h]
    CHECK(memcmp((void*)0x6870B3, after, 6) == 0);
    CHECK(*(unsigned char*)0x68BA80 == 0xE9 && in_dll(call_target(0x68BA80)));  // base initialiser
    CHECK(*(unsigned char*)0x68D580 == 0xE9 && in_dll(call_target(0x68D580)));  // MiObjectiveDeal: parameter object
    CHECK(*(unsigned char*)0x6721C0 == 0xE9 && in_dll(call_target(0x6721C0)));  // MqMakeMission handler
    CHECK(*(unsigned char*)0x675790 == 0xE9 && in_dll(call_target(0x675790)));  // McEvent handler

    uint32_t jump[17];
    memcpy(jump, (void*)0x688280, sizeof(jump));
    CHECK(jump[0] == 0x6870E3 && jump[8] == 0x687A22 && jump[16] == 0x688149);
    cm::Saved saved[17];
    for (int i = 0; i < 17; i++) {
        unsigned char code[6] = {0xB8, 0, 0, 0, 0, 0xC3};
        put32at(code + 1, jump[i]);
        cm::stub(&saved[i], jump[i], code, 6);
    }
    unsigned char record[36] = {};
    const unsigned char* index = (const unsigned char*)0x6882C4;
    for (int kind = 0; kind <= 40; kind++) {
        record[0] = (unsigned char)kind;
        const uint32_t body = factory_dispatch(record);
        uint32_t expected;
        if (kind == 30) expected = 0x687A22;                            // built as a MiObjectiveDeal
        else if (kind >= 1 && kind <= 28) expected = jump[index[kind - 1]];  // the server's own table
        else expected = 0x688149;                                       // default (breakpoint), as before
        CHECK(body == expected);
    }
    record[0] = 0x13;
    CHECK(factory_dispatch(record) == 0x687A22);
    for (int i = 0; i < 17; i++) cm::restore(&saved[i]);

    // base initialiser through the detour
    typedef int(__fastcall * InitFn)(void* objective, void* edx, void* record);
    const InitFn init = (InitFn)0x68BA80;
    unsigned char objective[0x80];
    uint32_t dw[9] = {0, 11, 12, 13, 14, 250, 7, 3000, 9};  // record dwords 1..8 (dword 0 = the four bytes below)
    memcpy(record, dw, sizeof(dw));
    record[0] = 30; record[1] = 2; record[2] = 1; record[3] = 0;
    memset(objective, 0xEE, sizeof(objective));
    init(objective, nullptr, record);
    float gauge;
    uint32_t v;
    memcpy(&gauge, objective + 16, 4);
    CHECK(objective[13] == 30 && objective[14] == 2 && objective[15] == 1 && gauge == 250.0f);
    memcpy(&v, objective + 20, 4); CHECK(v == 7000);   // column 9 x 1000
    memcpy(&v, objective + 24, 4); CHECK(v == 3000);
    memcpy(&v, objective + 28, 4); CHECK(v == 9);
    CHECK(objective[32] == 0 && objective[33] == 0 && objective[34] == 0);  // flags of the borrowed kind 13h
    for (int i = 0; i < 16; i++) CHECK(objective[80 + i] == 0);           // no team has it yet
    CHECK(record[0] == 30);                                               // the caller's record is not modified
    // a 580 kind is untouched: 14h sets both flags
    record[0] = 0x14;
    memset(objective, 0xEE, sizeof(objective));
    init(objective, nullptr, record);
    CHECK(objective[13] == 0x14 && objective[33] == 1 && objective[34] == 1);
}

// ---- night RUN ---------------------------------------------------------------------------------------------------------------
static cm::WideString g_event_name;
static const wchar_t* g_event_text = nullptr;
static int g_child_calls = 0;
static void* g_child_node = nullptr;
// stands for 0x7366C0: thiscall(ecx = node, wide string* out, wide string* name) retn 8
static void** __fastcall fake_child_text(void* node, void*, void** out, void* /*name*/) {
    g_child_calls++;
    g_child_node = node;
    *out = (void*)g_event_text;
    return out;
}
__declspec(naked) static void* __cdecl call_event_name(void* /*stub*/, void* /*manager*/, void** /*out*/, void* /*node*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0xB00
        push esi
        mov eax, [ebp + 12]
        mov [ebp - 0xA6C], eax
        mov esi, esp
        push 0
        push dword ptr [ebp + 16]
        mov ecx, [ebp + 20]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        mov esi, [ebp - 0xB04]
        mov esp, ebp
        pop ebp
        ret
    }
}
static uint32_t g_apply_tail[2];
static void __cdecl apply_count_side(void* /*conn*/) {
    cm::Serializer ser = {{}, nullptr};
    static cm::Writer w;
    unsigned char packet[0x40];
    ser.stream = &w;
    for (int i = 0; i < 2; i++) {
        memset(packet, 0, sizeof(packet));
        put32at(packet + 20, 77 + (uint32_t)i);  // run id
        cm::wreset(&w);
        (*(cm::Method1*)0x8DC66C)(packet, nullptr, &ser);
        g_apply_tail[i] = 0xFFFFFFFF;
        if (w.n == 20) memcpy(&g_apply_tail[i], w.bytes + 16, 4);
    }
}
static void test_night_run(unsigned char* conn) {
    CHECK(*(unsigned char*)0x6ED958 == 0xE8 && in_dll(call_target(0x6ED958)));
    CHECK(*(unsigned char*)0x4CF470 == 0xE9 && in_dll(call_target(0x4CF470)));
    cm::Saved s;
    cm::jump_stub(&s, 0x7366C0, (void*)fake_child_text);
    unsigned char manager[0x200] = {};
    put32at(manager + 480, 77);
    void* out = nullptr;
    int node = 0;
    // a name that starts with "Night": RUN 77 is a night RUN
    g_event_text = cm::wide(&g_event_name, L"NightRun1");
    g_child_calls = 0;
    void* r = call_event_name(call_target(0x6ED958), manager, &out, &node);
    CHECK(r == (void*)&out && out == (void*)g_event_text && g_child_calls == 1 && g_child_node == (void*)&node);
    CHECK(g_esp_delta == 0);  // the stub pops the two arguments, as 0x7366C0 does
    cm::run_in_loop(cm::kSendLoop, conn, apply_count_side);
    CHECK(g_apply_tail[0] == 3 && g_apply_tail[1] == 0);  // 77 night, 78 unknown
    // the same run id started again under another name: a normal RUN
    g_event_text = cm::wide(&g_event_name, L"Run survival");
    call_event_name(call_target(0x6ED958), manager, &out, &node);
    CHECK(g_esp_delta == 0 && g_child_calls == 2);
    cm::run_in_loop(cm::kSendLoop, conn, apply_count_side);
    CHECK(g_apply_tail[0] == 0 && g_apply_tail[1] == 0);
    cm::restore(&s);

    // the round judge passes a round of an unknown game on to the server's own check: state 1 returns at once
    unsigned char round[0x100] = {};
    put32at(round + 32, 1);
    ((void(__fastcall*)(void*, void*))0x4CF470)(round, nullptr);
    CHECK(round[32] == 1);
}

// ---- skill rows --------------------------------------------------------------------------------------------------------------
__declspec(naked) static int __cdecl call_build(void* /*fn*/, void* /*self*/, void* /*map*/, void* /*a2*/, int /*kind*/) {
    __asm {
        push ebp
        mov ebp, esp
        push esi
        mov esi, esp
        push dword ptr [ebp + 24]
        push dword ptr [ebp + 20]
        push dword ptr [ebp + 16]
        mov ecx, [ebp + 12]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        lea esp, [ebp - 4]
        pop esi
        pop ebp
        ret
    }
}
static void test_skill_rows() {
    CHECK(in_dll(call_target(0x70585D)));
    CHECK(call_target(0x7062EF) == (void*)0x707DB0);  // the builder's other caller is not replaced
    // the builder cut short: mov eax,[esp+0Ch] (its third argument) / ret 0Ch
    static const unsigned char builder[] = {0x8B, 0x44, 0x24, 0x0C, 0xC2, 0x0C, 0x00};
    cm::Saved s;
    cm::stub(&s, 0x707DB0, builder, sizeof(builder));
    // an empty STLport map: the header is its own leftmost / rightmost, no root. The server's find 0x661A80 runs on
    // it for 707 and 708 and returns the header: nothing is filed.
    uint32_t map[8] = {};
    map[2] = map[3] = (uint32_t)(uintptr_t)map;
    int self = 0, other = 0;
    g_esp_delta = 0x7FFFFFFF;
    const int r = call_build(call_target(0x70585D), &self, map, &other, 11);
    CHECK(r == 11 && g_esp_delta == 0);
    CHECK(map[1] == 0 && map[2] == (uint32_t)(uintptr_t)map && map[3] == (uint32_t)(uintptr_t)map);
    cm::restore(&s);
}

static void test_e19_e21() {
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);  // ClientTcpCommunicator
    test_objective_kind30();
    test_night_run(conn);
    test_skill_rows();
    free(conn);
}

}  // namespace e19
