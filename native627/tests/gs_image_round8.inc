// Part of gs_image_test.cpp (included there): the round 8 fixes on the mapped GameServer image with the patches of
// the DLL applied (specs-20261125\native-round8-fixes.md).
//   gates       the nine deal password handlers added to the owner gate, called at their real address: a request
//               that names another character is released by the server's real 0x401CE0 and the 580 body (replaced by
//               "return 0x777" for the duration) is not reached.
//   use switch  the stub behind `call` at 0x655E24, entered like the handler does (ecx = skill id), and the real
//               dispatch bytes of the handler looked up with its result.
//   class       the real skill class lookup 0x4A8EF0 executed for ids of its hard coded ranges and for the ids that
//               ended in int 3.
// Uses sec:: (gs_image_security.inc) and cm:: (gs_image_car_mission.inc).

namespace r8 {

static const sec::Guarded kDealPwd[] = {{0x5B0FD0, 9}, {0x5B12A0, 6}, {0x5B13D0, 9}, {0x5B1640, 9}, {0x5B1BC0, 9},
                                        {0x5B1E60, 9}, {0x5B2020, 9}, {0x5B22E0, 9}, {0x5B2BD0, 9}};

static void test_deal_pwd_family() {
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);
    put32at(conn + 0xAA4, 12579);
    sec::Packet p = {nullptr, 5, {}, 0, {}};
    cm::Saved saved;
    for (const sec::Guarded& g : kDealPwd) {
        CHECK(*(unsigned char*)(uintptr_t)g.va == 0xE9 && in_dll(call_target(g.va)));
        cm::stub(&saved, g.va + g.prologue, sec::kReturn777, sizeof(sec::kReturn777));
        conn[0xA64] = 0;
        p.refs = 5; p.f20 = 12579;  // the session's own character: the 580 body runs
        CHECK(sec::call_handler(g.va, conn, &p) == 0x777 && p.refs == 5);
        p.f20 = 12585;              // another character (the request of the live test): released once, body not reached
        CHECK(sec::call_handler(g.va, conn, &p) == 0 && p.refs == 4);
        conn[0xA64] = 0x20;         // the GM bit does not widen it
        CHECK(sec::call_handler(g.va, conn, &p) == 0 && p.refs == 3);
        p.f20 = 0;                  // "character 0"
        CHECK(sec::call_handler(g.va, conn, &p) == 0 && p.refs == 2);
        cm::restore(&saved);
    }
    // the two handlers of the family that are left alone
    CHECK(*(unsigned char*)0x5B2ED0 == 0x55 && *(unsigned char*)0x5B3640 == 0x55);
    free(conn);
}

struct AuctionPacket { void* vtbl; LONG refs; uint32_t pad[3]; uint32_t f20, f24, f28, f32, more[8]; };
static_assert(offsetof(AuctionPacket, f32) == 32, "buyer at +32");

static void test_auction_owner() {
    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);
    put32at(conn + 0xAA4, 12579);
    cm::Saved saved;
    AuctionPacket p = {};
    // PqCancelAuctionEntry: +20 = seller
    CHECK(*(unsigned char*)0x5A2440 == 0xE9 && in_dll(call_target(0x5A2440)));
    cm::stub(&saved, 0x5A2440 + 9, sec::kReturn777, sizeof(sec::kReturn777));
    p.refs = 5; p.f20 = 12579; p.f24 = 62;
    CHECK(sec::call_handler(0x5A2440, conn, (sec::Packet*)&p) == 0x777 && p.refs == 5);
    p.f20 = 12585;
    CHECK(sec::call_handler(0x5A2440, conn, (sec::Packet*)&p) == 0 && p.refs == 4);
    cm::restore(&saved);
    // PqBuyAuctionEntry: +20 = seller (anybody), +32 = buyer; the trampoline resumes at `call __chkstk` (0x59FCD8)
    CHECK(*(unsigned char*)0x59FCD0 == 0xE9 && in_dll(call_target(0x59FCD0)) && *(unsigned char*)0x59FCD8 == 0xE8);
    cm::stub(&saved, 0x59FCD8, sec::kReturn777, sizeof(sec::kReturn777));
    p.refs = 5; p.f20 = 12585; p.f28 = 62; p.f32 = 12579;
    CHECK(sec::call_handler(0x59FCD0, conn, (sec::Packet*)&p) == 0x777 && p.refs == 5);
    p.f32 = 12585;  // buying in somebody else's name
    CHECK(sec::call_handler(0x59FCD0, conn, (sec::Packet*)&p) == 0 && p.refs == 4);
    p.f20 = 12579; p.f32 = 0;
    CHECK(sec::call_handler(0x59FCD0, conn, (sec::Packet*)&p) == 0 && p.refs == 3);
    cm::restore(&saved);
    free(conn);
}

static volatile uint32_t g_regs[4];
// Enters `fn` like the handler enters the replaced instruction: ecx = skill id, eax / edx / ebx hold values the
// stub must keep. Returns ecx; g_regs = eax, edx, ebx, esp delta afterwards.
__declspec(naked) static uint32_t __cdecl enter_with_ecx(void* /*fn*/, uint32_t /*ecx*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        mov esi, esp
        mov ecx, [ebp + 12]
        mov eax, 0x11111111
        mov edx, 0x22222222
        mov ebx, 0x33333333
        call dword ptr [ebp + 8]
        mov dword ptr [g_regs], eax
        mov dword ptr [g_regs + 4], edx
        mov dword ptr [g_regs + 8], ebx
        sub esi, esp
        mov dword ptr [g_regs + 12], esi
        mov eax, ecx
        lea esp, [ebp - 8]
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

static void test_skill_use_switch() {
    // 0x655E24: call stub / nop; the instructions around it are untouched
    CHECK(*(unsigned char*)0x655E24 == 0xE8 && *(unsigned char*)0x655E29 == 0x90 && in_dll(call_target(0x655E24)));
    CHECK(*(unsigned char*)0x655E1E == 0x8B && *(unsigned char*)0x655E2A == 0x89 && *(uint32_t*)0x655E36 == 0xCD);
    void* stub = call_target(0x655E24);
    const unsigned char* index = (const unsigned char*)0x656470;  // the handler's byte table (206 entries)
    const uint32_t* targets = (const uint32_t*)0x656460;
    static const struct { uint32_t skill; int entry; } cases[] = {
        {501, 0}, {510, 0}, {511, 3}, {700, 3}, {701, 1}, {702, 2}, {703, 2}, {704, 2}, {705, 0}, {706, 1},
        {707, 2}, {708, 2},  // the two aliases: the branch of 702 / 703
        {709, -1}, {500, -1}, {0, -1}, {0xFFFF, -1},  // above the bound (unsigned): the handler's default branch
    };
    for (const auto& c : cases) {
        const uint32_t ecx = enter_with_ecx(stub, c.skill);
        CHECK(g_regs[0] == 0x11111111 && g_regs[1] == 0x22222222 && g_regs[2] == 0x33333333 && g_regs[3] == 0);
        if (c.entry < 0) {
            CHECK(ecx > 0xCD);
        } else {
            CHECK(ecx <= 0xCD && index[ecx] == c.entry);
        }
    }
    // 707 and 708 reach the same code as 702 / 703, not the default branch
    CHECK(targets[index[enter_with_ecx(stub, 707)]] == 0x65618C && targets[index[enter_with_ecx(stub, 708)]] == 0x65618C);
    CHECK(targets[3] == 0x656361);
}

typedef char(__cdecl * ClassFn)(unsigned short);

static void test_skill_class() {
    CHECK(*(unsigned char*)0x4A9124 == 0x90 && *(unsigned char*)0x4A9123 == 0x01 && *(unsigned char*)0x4A9125 == 0x32);
    const ClassFn skill_class = (ClassFn)0x4A8EF0;
    // ids of the hard coded ranges keep their class
    static const struct { unsigned short skill; char cls; } known[] = {
        {101, 0}, {501, 0}, {510, 0}, {601, 0}, {602, 0}, {701, 0}, {706, 0}, {801, 0}, {901, 0}, {1001, 1},
        {1006, 1}, {1101, 1}, {1201, 1}, {1301, 1}, {2001, 0}, {2005, 0}, {2101, 0}, {2200, 0}, {10000, 1}, {20001, 1},
    };
    for (const auto& k : known) CHECK(skill_class(k.skill) == k.cls);
    // ids that ended in int 3: KR legend skills, the other KR additions, charm skills above 2005
    // (603 / 604 are answered by the round 16 detour: gs_image_round16.inc)
    static const unsigned short unknown[] = {707, 708, 154, 160, 605, 2006, 2009, 23, 0xFFFF};
    for (unsigned short id : unknown) CHECK(skill_class(id) == 0);
}

static void test_round8() {
    test_deal_pwd_family();
    test_auction_owner();
    test_skill_use_switch();
    test_skill_class();
}

}  // namespace r8
