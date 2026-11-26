// Part of gs_image_test.cpp (included there): the round 10 changes on the mapped GameServer image with the patches of
// the DLL applied (specs-20261125\native-round10-fixes.md).
//   mission init  0x668C40 is entered at its real address through the detour with two stack arguments; the body
//                 behind the displaced prologue is replaced by "return *definition + run-time id / ret 8", so the
//                 argument order, the pass-through and the stack balance of the hook are visible.
//   row owner     the six handlers are called at their real address. The DLL's database connection does not exist in
//                 this process, so every lookup has no answer: the 580 body (replaced by "return 0x777") must run and
//                 the request must not be released by the DLL (a failed lookup never costs a request). The drop
//                 path itself is the unit test round10_row_owner_rule.
// Uses sec:: (gs_image_security.inc) and cm:: (gs_image_car_mission.inc).

namespace r10 {

static volatile int g_esp_delta = 0x7FFFFFFF;
static volatile uint32_t g_saved[2];

// thiscall(ecx = self, a, b) retn 8 through a frame that measures esp and keeps ebx / edi honest
__declspec(naked) static uint32_t __cdecl call_this2(uint32_t /*fn*/, void* /*self*/, uint32_t /*a*/, const void* /*b*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        push dword ptr [ebp + 20]
        push dword ptr [ebp + 16]
        mov ecx, [ebp + 12]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_saved], ebx
        mov dword ptr [g_saved + 4], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

static void test_mission_init() {
    CHECK(*(unsigned char*)0x668C40 == 0xE9 && in_dll(call_target(0x668C40)));
    static const unsigned char keep_this[3] = {0x89, 0x4D, 0x80};  // the instruction the trampoline resumes at
    CHECK(memcmp((void*)0x668C49, keep_this, 3) == 0);
    // mov eax,[ebp+0Ch] / mov eax,[eax] / add eax,[ebp+8] / mov esp,ebp / pop ebp / ret 8
    static const unsigned char body[] = {0x8B, 0x45, 0x0C, 0x8B, 0x00, 0x03, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC2, 0x08, 0x00};
    cm::Saved saved;
    cm::stub(&saved, 0x668C49, body, sizeof(body));
    unsigned char mission[0x400] = {};
    uint32_t definition[16] = {6200};
    g_esp_delta = 0x7FFFFFFF;
    CHECK(call_this2(0x668C40, mission, 56, definition) == 6200 + 56);
    CHECK(g_esp_delta == 0 && g_saved[0] == 0x0B0B0B0B && g_saved[1] == 0x0D0D0D0D);
    definition[0] = 6000;  // again, nested state of the hook restored
    g_esp_delta = 0x7FFFFFFF;
    CHECK(call_this2(0x668C40, mission, 1, definition) == 6001 && g_esp_delta == 0);
    cm::restore(&saved);
    // the other two detours of the chain are still in place
    CHECK(*(unsigned char*)0x68BA80 == 0xE9 && *(unsigned char*)0x68D580 == 0xE9 && *(unsigned char*)0x6721C0 == 0xE9);
}

struct RowPacket { void* vtbl; LONG refs; uint32_t pad[3]; uint32_t f20, f24, f28, more[8]; };
static_assert(offsetof(RowPacket, f20) == 20 && offsetof(RowPacket, f24) == 24, "row index at +20 / +24");

static const sec::Guarded kRowHandlers[] = {{0x589380, 9}, {0x5895A0, 9}, {0x58DC60, 9}, {0x59BD20, 6}, {0x576B00, 9},
                                            {0x59BF60, 9}};

static void test_row_owner() {
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);
    put32at(conn + 0xAA4, 12579);
    cm::Saved saved;
    for (const sec::Guarded& g : kRowHandlers) {
        CHECK(*(unsigned char*)(uintptr_t)g.va == 0xE9 && in_dll(call_target(g.va)));
        CHECK(*(unsigned char*)(uintptr_t)(g.va + g.prologue) == 0x89);  // mov [ebp-N],ecx: where the trampoline resumes
        cm::stub(&saved, g.va + g.prologue, sec::kReturn777, sizeof(sec::kReturn777));
        RowPacket p = {};
        p.refs = 5; p.f20 = 74; p.f24 = 74;      // a row index; no database here: the handler runs, nothing released
        CHECK(sec::call_handler(g.va, conn, (sec::Packet*)&p) == 0x777 && p.refs == 5);
        p.f20 = 0; p.f24 = 0;                    // index 0
        CHECK(sec::call_handler(g.va, conn, (sec::Packet*)&p) == 0x777 && p.refs == 5);
        p.f20 = 0x80000001u; p.f24 = 5; p.f28 = 1;  // indexes that cannot be looked up
        CHECK(sec::call_handler(g.va, conn, (sec::Packet*)&p) == 0x777 && p.refs == 5);
        CHECK(sec::call_handler(g.va, conn, nullptr) == 0x777);  // a null request reaches the handler
        cm::restore(&saved);
    }
    free(conn);
}

static void test_round10() {
    test_mission_init();
    test_row_owner();
}

}  // namespace r10
