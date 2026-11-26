// Part of gs_image_test.cpp (included there): round 12 on the mapped GameServer image with the patches of the DLL
// applied (specs-20261125\native-round12-anticheat-switch.md).
//   missiondist   the patched block 0x676DEC..0x676E30 of the MqSuccess handler is EXECUTED with a frame like the
//                 handler's ([ebp-2B8h] = a fake mission object); the resume address 0x676E31 is replaced by `ret`
//                 for the test and the needed mileage is read back from [ebp-2D8h]. The format push at 0x676F82.
//   anticheat     switch 1 (the normal run of this host): every fail / pass site still holds the original bytes.
//                 switch 0 (the host is run a second time with the argument `anticheat0`; it writes
//                 `[test] anticheat=0` to rc627.ini next to itself before the DLL is loaded and removes the file
//                 again): every fail site is `jmp thunk`, the thunk calls into the DLL and ends in a jump to the
//                 pass address of the table; each site is then ENTERED at its real address with the pass address
//                 replaced by "return the pass address", and must come back there with every register kept. The
//                 start-up line and one "skipped" line per site are looked up in the DLL's log.
// Uses cm:: (gs_image_car_mission.inc).
#include "../src/common/skipsite.h"
#include "../src/gs/hook_table_anticheat.h"
#include "../src/gs/hook_table_missiondist.h"

namespace r12 {

namespace ac = rc627::gs;

struct Pair { const ac::Site* fail; const ac::Site* pass; const char* text; };
static const Pair kPairs[] = {
    {&ac::kAcMissionDurationFail, &ac::kAcMissionDurationPass, "mission success: duration under 3 s"},
    {&ac::kAcMissionSpeedFail, &ac::kAcMissionSpeedPass, "mission success: over 450 km/h"},
    {&ac::kAcMissionElapsedFail, &ac::kAcMissionElapsedPass, "mission success: elapsed time mismatch"},
    {&ac::kAcMissionMileageFail, &ac::kAcMissionMileagePass, "mission success: driven mileage"},
    {&ac::kAcMissionGaugeFail, &ac::kAcMissionGaugePass, "mission gauge mismatch"},
    {&ac::kAcArrivePositionFail, &ac::kAcArrivePositionPass, "destination arrival: position within 50 m"},
    {&ac::kAcArriveDelayFail, &ac::kAcArriveAcceptPass, "destination arrival: delay is zero"},
    {&ac::kAcArriveFastFail, &ac::kAcArriveAcceptPass, "destination arrival: too fast"},
    {&ac::kAcArriveMileageFail, &ac::kAcArriveAcceptPass, "destination arrival: invalid mileage"},
    {&ac::kAcLuckySpotZeroFail, &ac::kAcLuckySpotPass, "lucky spot: no time since the previous spot"},
    {&ac::kAcLuckySpotSpeedFail, &ac::kAcLuckySpotPass, "lucky spot: speed between two spots"},
    {&ac::kAcMoveFieldSosFail, &ac::kAcMoveFieldSosPass, "PqMoveField: client file hash"},
    {&ac::kAcMoveFieldClockFail, &ac::kAcMoveFieldClockPass, "PqMoveField: client clock"},
    {&ac::kAcFieldInfoSosFail, &ac::kAcFieldInfoSosPass, "field info: client file hash"},
    {&ac::kAcCarMoveMileageFail, &ac::kAcCarMoveMileagePass, "PcPlayCarMove: mileage of one packet"},
    {&ac::kAcDealSellSpeedFail, &ac::kAcDealSellSpeedPass, "PqDealSellItem: speed since PqDealBuyItem"},
};
static const int kPairCount = (int)(sizeof(kPairs) / sizeof(kPairs[0]));

// ---- missiondist ------------------------------------------------------------------------------------------------------
// Runs the server code at 0x676DEC with [ebp-2B8h] = mission and returns the double the block stores at [ebp-2D8h].
static volatile uint32_t g_need_saved[3];
static volatile int g_need_esp = 0x7FFFFFFF;
__declspec(naked) static double __cdecl run_need_block(const void* /*mission*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x800
        push ebx
        push esi
        push edi
        mov eax, [ebp + 8]
        mov dword ptr [ebp - 0x2B8], eax
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        mov ecx, 0x676DEC
        call ecx
        sub esi, esp
        mov g_need_esp, esi
        mov dword ptr [g_need_saved], ebx
        mov dword ptr [g_need_saved + 4], edi
        fld qword ptr [ebp - 0x2D8]
        pop edi
        pop esi
        pop ebx
        mov esp, ebp
        pop ebp
        ret
    }
}

struct NeedMission {
    unsigned char bytes[0x400];
    unsigned char objective[3][0x40];
    void* vector[3];
};
static double need_of(float expected, float distance, unsigned char k0, unsigned char k1, unsigned char k2) {
    static NeedMission m;
    memset(&m, 0, sizeof(m));
    put32at(m.bytes + 520, 1);
    memcpy(m.bytes + 836, &expected, 4);
    memcpy(m.bytes + 656, &distance, 4);
    const unsigned char kinds[3] = {k0, k1, k2};
    int n = 0;
    for (int i = 0; i < 3; i++) {
        if (!kinds[i]) continue;
        m.objective[n][13] = kinds[i];
        m.vector[n] = m.objective[n];
        n++;
    }
    put32at(m.bytes + 528, (uint32_t)(uintptr_t)&m.vector[0]);
    put32at(m.bytes + 532, (uint32_t)(uintptr_t)&m.vector[n]);
    g_need_esp = 0x7FFFFFFF;
    const double need = run_need_block(&m);
    CHECK(g_need_esp == 0 && g_need_saved[0] == 0x0B0B0B0B && g_need_saved[1] == 0x0D0D0D0D);
    return need;
}
static bool near_to(double a, double b) { return a - b < 0.001 && b - a < 0.001; }

static void test_missiondist() {
    // the block: mov ecx,[ebp-2B8h] / push ecx / call <DLL> / add esp,4 / fstp qword [ebp-2D8h] / jmp short 676E31
    static const unsigned char head[7] = {0x8B, 0x8D, 0x48, 0xFD, 0xFF, 0xFF, 0x51};
    static const unsigned char tail[11] = {0x83, 0xC4, 0x04, 0xDD, 0x9D, 0x28, 0xFD, 0xFF, 0xFF, 0xEB, 0x2E};
    CHECK(memcmp((void*)0x676DEC, head, 7) == 0 && *(unsigned char*)0x676DF3 == 0xE8 && in_dll(call_target(0x676DF3)));
    CHECK(memcmp((void*)0x676DF8, tail, 11) == 0);
    for (uint32_t a = 0x676E03; a < 0x676E31; a++) CHECK(*(unsigned char*)(uintptr_t)a == 0x90);
    CHECK(memcmp((void*)0x676E31, ac::kMissionNeedResume.bytes, ac::kMissionNeedResume.len) == 0);  // untouched
    cm::Saved resume;
    cm::stub(&resume, 0x676E31, cm::kRet, 1);
    CHECK(near_to(need_of(0.0f, 0.0f, 6, 14, 0), 0.0));        // mission 1: no objective that moves the player
    CHECK(near_to(need_of(0.0f, 0.0f, 1, 0, 0), 300.0));       // destination, the client sent no distance: 580 rule
    CHECK(near_to(need_of(0.0f, 0.0f, 6, 30, 0), 300.0));      // eat item objective without a route length
    CHECK(near_to(need_of(0.0f, 460.6f, 1, 0, 0), 300.0));     // 0.7 x 460.6 = 322 -> capped at 300
    CHECK(near_to(need_of(0.0f, 394.4f, 1, 0, 0), 276.08));    // the shortest destination mission: 0.7 x its route
    CHECK(near_to(need_of(0.0f, 2107.4f, 30, 0, 0), 300.0));   // eat item mission 6200 (route length from the DLL)
    CHECK(near_to(need_of(1000.0f, 0.0f, 1, 0, 0), 700.0));    // expected distance: 0.7 x, as 580
    CHECK(near_to(need_of(1000.0f, 50.0f, 1, 0, 0), 700.0));
    CHECK(near_to(need_of(0.0f, 10.0f, 6, 14, 0), 7.0));       // a small accept distance asks for 0.7 x of it
    CHECK(near_to(need_of(0.0f, -5.0f, 6, 0, 0), 0.0));
    cm::restore(&resume);
    // the log format: push <text of the DLL>, the same words with %I64d for the two mileages
    CHECK(*(unsigned char*)0x676F82 == 0x68);
    const wchar_t* text = *(const wchar_t**)0x676F83;
    CHECK(in_dll(text));
    if (in_dll(text)) {
        CHECK(wcsstr(text, L"position hack suspect!! - ID:%s - Dest Mileage:%I64d, Start Mileage:%I64d - Mission id: %d") == text);
        // the server's own text is the same up to the first number
        CHECK(wcsncmp(text, (const wchar_t*)0x8FA318, wcslen(L"position hack suspect!! - ID:%s - Dest Mileage:%")) == 0);
    }
}

// ---- anticheat: switch 1 ------------------------------------------------------------------------------------------------
static void test_anticheat_on() {
    for (int i = 0; i < kPairCount; i++) {
        const Pair& p = kPairs[i];
        CHECK(memcmp((void*)p.fail->addr, p.fail->bytes, p.fail->len) == 0);
        CHECK(memcmp((void*)p.pass->addr, p.pass->bytes, p.pass->len) == 0);
    }
}

// ---- anticheat: switch 0 ------------------------------------------------------------------------------------------------
static volatile uint32_t g_site_regs[6];
static volatile int g_site_esp = 0x7FFFFFFF;
// Enters `site` by call with known registers; the code there must come back by `ret` with eax = its answer.
__declspec(naked) static uint32_t __cdecl enter_site(uint32_t /*site*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov ecx, 0x0C0C0C0C
        mov edx, 0x0E0E0E0E
        mov esi, esp
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_site_esp, esi
        mov dword ptr [g_site_regs], ebx
        mov dword ptr [g_site_regs + 4], edi
        mov dword ptr [g_site_regs + 8], ecx
        mov dword ptr [g_site_regs + 12], edx
        mov dword ptr [g_site_regs + 16], ebp
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

static bool log_has(const char* log, const char* text) { return log && strstr(log, text) != nullptr; }

static char* read_log(size_t from) {
    char path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    strcpy(path + n, "log\\rc627_gs.log");
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    const DWORD size = GetFileSize(h, nullptr);
    char* text = (char*)calloc(1, (size > from ? size - from : 0) + 1);
    DWORD got = 0;
    if (size > from) {
        SetFilePointer(h, (LONG)from, nullptr, FILE_BEGIN);
        ReadFile(h, text, size - (DWORD)from, &got, nullptr);
    }
    CloseHandle(h);
    return text;
}
static size_t log_size() {
    char path[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    while (n && path[n - 1] != '\\') n--;
    strcpy(path + n, "log\\rc627_gs.log");
    WIN32_FILE_ATTRIBUTE_DATA data;
    return GetFileAttributesExA(path, GetFileExInfoStandard, &data) ? data.nFileSizeLow : 0;
}

// `log_start` = size of the DLL's log before the DLL was loaded.
static void test_anticheat_off(size_t log_start) {
    for (int i = 0; i < kPairCount; i++) {
        const Pair& p = kPairs[i];
        const uint32_t fail = (uint32_t)p.fail->addr, pass = (uint32_t)p.pass->addr;
        // the pass site is untouched, the fail site is `jmp thunk` + nop
        CHECK(memcmp((void*)p.pass->addr, p.pass->bytes, p.pass->len) == 0);
        CHECK(*(unsigned char*)(uintptr_t)fail == 0xE9);
        for (size_t k = 5; k < p.fail->len; k++) CHECK(*(unsigned char*)(uintptr_t)(fail + k) == 0x90);
        const unsigned char* thunk = (const unsigned char*)call_target(fail);
        MEMORY_BASIC_INFORMATION mbi;
        const bool mapped = VirtualQuery(thunk, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT &&
                            (mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)) != 0;
        CHECK(mapped);
        if (*(unsigned char*)(uintptr_t)fail != 0xE9 || !mapped) continue;
        uint32_t index = 0xFFFFFFFF;
        uintptr_t note = 0, to = 0;
        const bool parsed = rc627::skipsite::parse_thunk(thunk, (uintptr_t)thunk, &index, &note, &to);
        CHECK(parsed && index == (uint32_t)i && in_dll((void*)note) && to == pass);
        if (!parsed || to != pass) continue;
        // enter the block as the server's conditional jump falls into it; the pass address answers
        unsigned char answer[6] = {0xB8, 0, 0, 0, 0, 0xC3};  // mov eax,<pass> / ret
        put32at(answer + 1, pass);
        cm::Saved saved;
        cm::stub(&saved, pass, answer, 6);
        g_site_esp = 0x7FFFFFFF;
        const uint32_t reached = enter_site(fail);
        cm::restore(&saved);
        CHECK(reached == pass && g_site_esp == 0);
        CHECK(g_site_regs[0] == 0x0B0B0B0B && g_site_regs[1] == 0x0D0D0D0D && g_site_regs[2] == 0x0C0C0C0C &&
              g_site_regs[3] == 0x0E0E0E0E);
    }
    // seven skips of one site: the first five and no more are logged
    {
        const Pair& p = kPairs[0];
        unsigned char answer[6] = {0xB8, 0, 0, 0, 0, 0xC3};
        put32at(answer + 1, (uint32_t)p.pass->addr);
        cm::Saved saved;
        cm::stub(&saved, (uint32_t)p.pass->addr, answer, 6);
        for (int k = 0; k < 6; k++) enter_site((uint32_t)p.fail->addr);
        cm::restore(&saved);
    }
    char* log = read_log(log_start);
    CHECK(log != nullptr);
    char line[160];
    sprintf(line, "TEST MODE: anti-cheat checks disabled (%d sites)", kPairCount + 2);
    CHECK(log_has(log, line));
    for (int i = 0; i < kPairCount; i++) {
        sprintf(line, "anticheat off: skipped %s", kPairs[i].text);
        CHECK(log_has(log, line));
    }
    if (log) {
        int first_site = 0;
        sprintf(line, "anticheat off: skipped %s", kPairs[0].text);
        for (const char* at = log; (at = strstr(at, line)) != nullptr; at++) first_site++;
        CHECK(first_site == 5);
        CHECK(log_has(log, "(#5, from now on every 1000th is logged)"));
    }
    free(log);
}

}  // namespace r12
