// rc627gs area "pcbang" (round 11, specs-20261125\reward-chat-pcbang-talisman.md section 5; round 14,
// specs-20261125\native-round14-pcbang-nw.md). No JS prototype; round 14 has not been run against a live client.
//
// The 580 server takes "this is a PC room" from the client: PqUserLogin carries a PC room text and everything but "_"
// counts (the 627 test command line sends "0", so every client was a PC room and every mission success printed
// the PC room bonus line (stTakePCBonus) while no PC room buff and no PC room state was shown). Now:
//
//   pcbang            P1  0x555A41 (PqUserLogin handler): the client's text is not asked. A session is a PC room when
//                         its login id is listed in rc627.ini `[pcbang] logins=` (read at every login, so the list
//                         can change while the server runs), or, as before, when the CenterServer finds the client
//                         address in pcbangadv.xml (PrCenterUserLogin sets the same flag, untouched).
//                     P2  0x656A21 (tick loop of the "skills in use" refresh 0x656930): the entry of skill 605 is
//                         not written to the database, like 601 / 602 (SkillUsingIDX -1: the write would fail and a
//                         failure there is a forced close, also at log-out).
//                     P3  0x656D14 (same function): a PC room session without an iCafe grade gets the entry of
//                         skill 605 (KR "PC room benefit") appended to the list that PcUpdateSkillUsing carries,
//                         by the code that appends 601 / 602 for iCafe. Only when the skill definitions know 605.
//                     P4  0x55D5C9 (character entry): a PC room session is sent PcUserInPcBang{1, minutes} before
//                         the refresh. `[pcbang] minutes=` (default 1440) is the time the client shows.
//   pcbang_nw         N1  (round 14) P4 does it with the server's own 0x5A9460(session, 1, minutes): the same packet,
//                         and the NW PC room flag (session +10B8h) is set. With the flag the refresh 0x656930 puts
//                         the effects 1005 / 1002 / 1004 with the values 130.001 / 200.001 / 200.001 of the session
//                         constructor into the list (after PcUpdateSkillUsing was built: no charm icons), and the
//                         mission success 0x6703C0 pays +30 % user experience, +100 % car experience, +100 % rain:
//                         the three fixed lines of the 627 tooltip of skill 605. 0 = round 11 (packet built here,
//                         flag never set; the bonus is then whatever pcbangadv.xml says).
//                     N2  P2 also skips the three NW entries (SkillUsingIDX 0, start tick 0): 580 hands them to
//                         SetSkillUsingRemainTick with the whole tick counter as the elapsed time.
//   pcbang_nw_inventory   default 1 = 580: with the flag set, 0x5A9030 (called later in the same character entry and
//                         by the event 0x5A9460 posts) gives the racer the PC room inventory (type 15) through the
//                         procedure NW_GetPCInventory and sends it with PcUpdateInventory. 0 = that one step is
//                         left out for a session that has no such inventory yet (N3: the calls at 0x55DCF4 and
//                         0x5A96B6 are replaced). Only for isolating a problem.
//   popping_notice    P5  0x67059F 01 -> 00, P6 0x670932 00 -> 01 (MrSuccess sender 0x6703C0): the byte that prints
//                         the line stNoEffectPoppingExpCharm is 1 only when the popping charm is in use and
//                         neither experience charm share is paid (580: 1 for everybody who uses no charm at all).
//                         wire_pcbang.h popping_notice_627.
//
// What a client can still do with skill 605 (read from the EXE, not seen live):
//   PqUnuseSkill{605}  the handler 0x656540 asks the skill class 0x4A8EF0 first; 605 is outside its ranges, which is
//                      `int 3` in 580 and class 0 = answer 3 "cannot be cancelled" with the round 8 patch
//                      (skill_class_unknown, area "skillparam"). The list is not searched, nothing reaches the
//                      database. Because of that `int 3` this area does NOT append 605 when skill_class_unknown is off.
//   log-out            session end calls 0x656930(0, 1): tick loop (605 skipped by P2), list cleared, return. The
//                      entry is never stored; the next log-in builds it again from the PC room flag.
//
// All three stubs are entered by `jmp` with the frame of the function they sit in (ebp based, nothing pushed) and
// leave by `push address / ret`. eax / ecx / edx are free at every entry and loaded again by the server code at every
// exit (hook_table_pcbang.h); esi / edi / ebx are kept by the cdecl helpers.
#include <cstring>

#include "../common/ini.h"
#include "../common/log.h"
#include "gs.h"
#include "hook_table_pcbang.h"
#include "hook_table_skillparam.h"
#include "reg.h"
#include "wire_pcbang.h"

namespace rc627 {
namespace gs {
namespace {

bool g_buff = true;  // append 605 (set in DllMain, read-only afterwards)
bool g_nw = true;    // pcbang_nw (set in DllMain, read-only afterwards)
volatile LONG g_listed_logged = 0, g_state_sent = 0, g_def_state = 0;  // g_def_state: 0 not asked, 1 found, 2 missing
volatile LONG g_nw_on = 0, g_nw_stale = 0, g_nw_inv_skipped = 0;

// rc627.ini [pcbang] logins, in the code page of the server (the login id of the request is a CStringA).
void read_logins(char* out, size_t capacity) {
    wchar_t wide[2048];
    ini_string(L"pcbang", L"logins", L"", wide, sizeof(wide) / sizeof(wide[0]));
    const int n = WideCharToMultiByte(CP_ACP, 0, wide, -1, out, (int)capacity, nullptr, nullptr);
    if (n <= 0) out[0] = 0;
    out[capacity - 1] = 0;
}

// P1. `id` = the login id of the PqUserLogin being handled. 1 = PC room.
int __cdecl login_is_pcbang(const char* id) {
    char list[4096];
    read_logins(list, sizeof(list));
    if (!pcbang_login_listed(list, id)) return 0;
    const LONG n = InterlockedIncrement(&g_listed_logged);
    if (n <= 20 || n % 1000 == 0)
        log_printf("pcbang: login #%ld '%s' is a PC room session (rc627.ini [pcbang] logins)", n, id);
    return 1;
}

// At 0x555A41: [ebp-8] = packet. Replaced: the comparison of the client's PC room text with "_".
__declspec(naked) void stub_login() {
    __asm {
        mov eax, dword ptr [ebp - 0x08]
        push dword ptr [eax + 0x14]
        call login_is_pcbang
        add esp, 4
        test eax, eax
        jz normal
        push 0x555A5E
        ret
    normal:
        push 0x555A9B
        ret
    }
}

// At 0x656A21: edx = skill of the entry, ecx = the entry (0x656A1A). Replaced: cmp edx,25Ah / jne 656A2E /
// jmp 65699C. The second half is pcbang_nw_entry of wire_pcbang.h: IDX 0, start tick 0, effect 1005 / 1002 / 1004.
__declspec(naked) void stub_tick() {
    __asm {
        cmp edx, 0x25A
        je skip
        cmp edx, 0x25D
        je skip
        cmp dword ptr [ecx], 0
        jne write
        cmp dword ptr [ecx + 0x24], 0
        jne write
        cmp edx, 0x3ED
        je skip
        cmp edx, 0x3EA
        je skip
        cmp edx, 0x3EC
        je skip
    write:
        push 0x656A2E
        ret
    skip:
        push 0x65699C
        ret
    }
}

// The server's own lookup 0x706380 would stop in `int 3` for an unknown skill and reads row 0 without a test.
bool skill_605_defined() {
    typedef void*(__fastcall * FindFn)(void* map, void* edx, const uint16_t* id);  // thiscall, retn 4
    uint8_t* const map = (uint8_t*)(kSkillDefs + kSkillDefMap);
    const uint16_t id = kSkillPcBang;
    const uint8_t* node = (const uint8_t*)((FindFn)kSkillMapFind.addr)(map, nullptr, &id);
    bool found = false;
    if (node && node != map) {
        const void* begin = *(const void* const*)(node + kSkillDefNodeValue);
        const void* end = *(const void* const*)(node + kSkillDefNodeValue + 4);
        found = begin && begin != end;
    }
    const LONG state = found ? 1 : 2;
    if (InterlockedExchange(&g_def_state, state) != state)
        log_printf(found ? "pcbang: skill 605 has a definition row: PC room sessions get it in PcUpdateSkillUsing"
                         : "pcbang: WARNING skill 605 has no definition row (GetSkillList / GetSkillInstanceList): "
                           "PC room sessions get no buff entry");
    return found;
}

// P3. Skill of the synthetic entry, 0 = none.
uint32_t __cdecl pick_using_skill(uint32_t icafe_grade, const uint8_t* conn) {
    const uint8_t grade = (uint8_t)icafe_grade;
    const bool pcbang = g_buff && conn[kConnPcBang] != 0;
    const bool ask = pcbang && grade != 1 && grade != 2;
    return pcbang_using_skill(grade, pcbang, ask && skill_605_defined());
}

// At 0x656D14: word [ebp-40h] = 0, [ebp-0Ch] = iCafe grade, [ebp-314h] = session. The entry is built at [ebp-70h];
// the server leaves its +28h / +2Ch ([ebp-48h] / [ebp-44h], the two durations of a stored entry) unwritten. For 605
// they are set to 0 here so that the client always gets the same entry; 601 / 602 are left exactly as in 580.
__declspec(naked) void stub_pick() {
    __asm {
        movzx eax, byte ptr [ebp - 0x0C]
        push dword ptr [ebp - 0x314]
        push eax
        call pick_using_skill
        add esp, 8
        mov word ptr [ebp - 0x40], ax
        cmp ax, 0x25D
        jne done
        mov dword ptr [ebp - 0x48], 0
        mov dword ptr [ebp - 0x44], 0
    done:
        push 0x656D34
        ret
    }
}

// P4. The call of 0x656930 in the character entry: thiscall(ecx = session, skill, logout) retn 8.
typedef int(__fastcall* RefreshFn)(void* conn, void* edx, uint32_t skill, uint32_t logout);

// N1. 0x5A9460: thiscall(ecx = session, char state, int minutes) retn 8.
typedef void(__fastcall* NwSetFn)(void* conn, void* edx, uint32_t state, uint32_t minutes);

int __fastcall enter_refresh(void* conn, void*, uint32_t skill, uint32_t logout) {
    const uint8_t* const c = (const uint8_t*)conn;
    const bool pcbang = c[kConnPcBang] != 0;
    if (g_nw) {
        if (pcbang) {
            const uint32_t minutes = pcbang_minutes(ini_int(L"pcbang", L"minutes", kPcBangDefaultMinutes));
            const bool was_on = c[kConnNwPcBang] != 0;
            ((NwSetFn)kPcbNwSet.addr)(conn, nullptr, 1, minutes);  // PcUserInPcBang{1, minutes}, flag, event
            const LONG n = InterlockedIncrement(&g_nw_on);
            if (n <= 20 || n % 1000 == 0)
                log_printf("pcbang: NW PC room %s #%ld for character %u (0x5A9460(1, %u min)): mission success pays "
                           "user exp %.3f%%, car exp %.3f%%, rain %.3f%% (effects 1005 / 1002 / 1004)",
                           was_on ? "still on" : "on", n, (unsigned)*(const uint32_t*)(c + kConnCharacter),
                           (unsigned)minutes, (double)*(const float*)(c + kConnNwUserExp),
                           (double)*(const float*)(c + kConnNwCarExp), (double)*(const float*)(c + kConnNwRain));
        } else if (c[kConnNwPcBang] != 0) {
            // not expected (the constructor clears the flag and only the call above sets it): a session that is no
            // PC room must not keep the bonus
            ((NwSetFn)kPcbNwSet.addr)(conn, nullptr, 0, 0);
            const LONG n = InterlockedIncrement(&g_nw_stale);
            if (n <= 20 || n % 1000 == 0)
                log_printf("pcbang: WARNING NW PC room flag was set on a session that is no PC room (character %u): "
                           "cleared with 0x5A9460(0, 0) #%ld", (unsigned)*(const uint32_t*)(c + kConnCharacter), n);
        }
    } else if (pcbang) {
        const uint32_t minutes = pcbang_minutes(ini_int(L"pcbang", L"minutes", kPcBangDefaultMinutes));
        if (uint8_t* packet = (uint8_t*)reg::new_packet(kPcUserInPcBangSize, (void**)kPcbStateVtbl.addr)) {
            packet[kPcStateFlag] = 1;
            *(uint32_t*)(packet + kPcStateMinutes) = minutes;
            reg::send(conn, packet);  // reference count 0 + the one the queue consumes: destroyed by the server
            const LONG n = InterlockedIncrement(&g_state_sent);
            if (n <= 20 || n % 1000 == 0)
                log_printf("pcbang: PcUserInPcBang{1, %u min} #%ld to character %u", (unsigned)minutes, n,
                           (unsigned)*(const uint32_t*)((const uint8_t*)conn + kConnCharacter));
        }
    }
    return ((RefreshFn)kPcbRefresh.addr)(conn, nullptr, skill, logout);
}

// N3 (only with pcbang_nw_inventory=0). 0x5A9030: thiscall(ecx = session), no stack argument.
typedef int(__fastcall* PcInventoryFn)(void* conn, void* edx);

int __fastcall nw_inventory(void* conn, void*) {
    const uint8_t* const c = (const uint8_t*)conn;
    if (c[kConnNwPcBang] != 0 && *(const uint32_t*)(c + kConnPcInventory) == 0) {
        const LONG n = InterlockedIncrement(&g_nw_inv_skipped);
        if (n <= 20 || n % 1000 == 0)
            log_printf("pcbang: pcbang_nw_inventory=0: NW_GetPCInventory / PC room inventory left out #%ld "
                       "(character %u)", n, (unsigned)*(const uint32_t*)(c + kConnCharacter));
        return 0;
    }
    return ((PcInventoryFn)kPcbNwInventory.addr)(conn, nullptr);
}

// The facts N1..N3 stand on. False (after logging) when the EXE differs.
bool nw_facts() {
    bool ok = expect(kPcbNwDefaults) && expect(kPcbNwFlagInit) && expect(kPcbNwUserExp) && expect(kPcbNwDouble) &&
              expect(kPcbNwSet) && expect(kPcbNwLock) && expect(kPcbNwFlagWrite) && expect(kPcbNwSetRet) &&
              expect(kPcbNwPost) && expect(kPcbNwCheck) && expect(kPcbNwAppend) && expect(kPcbNwEntry) &&
              expect(kPcbNwEntryStart) && expect(kPcbNwInventory) && expect(kPcbNwInvSlot) && expect(kPcbNwInvTest) &&
              expect(kPcbNwInvEnterCall) && expect(kPcbNwInvEventCall);
    if (ok && (*(const uint32_t*)(kPcbNwDefaults.bytes + 8) != kConnNwUserExp ||
               *(const uint32_t*)(kPcbNwDefaults.bytes + 26) != kConnNwCarExp ||
               *(const uint32_t*)(kPcbNwDefaults.bytes + 44) != kConnNwRain ||
               *(const uint32_t*)(kPcbNwDefaults.bytes + 2) != kPcbNwUserExp.addr ||
               *(const uint32_t*)(kPcbNwDefaults.bytes + 20) != kPcbNwDouble.addr ||
               *(const uint32_t*)(kPcbNwDefaults.bytes + 38) != kPcbNwDouble.addr ||
               *(const uint32_t*)(kPcbNwFlagInit.bytes + 2) != kConnNwPcBang ||
               *(const uint32_t*)(kPcbNwFlagWrite.bytes + 30) != kConnNwPcBang ||
               *(const uint32_t*)(kPcbNwCheck.bytes + 2) != kConnNwPcBang ||
               *(const uint32_t*)(kPcbNwAppend.bytes + 2) != kConnNwPcBang ||
               *(const uint32_t*)(kPcbNwInvTest.bytes + 3) != kConnNwPcBang ||
               *(const uint32_t*)(kPcbNwPost.bytes + 3) != kNwEvent ||
               *(const uint32_t*)(kPcbNwInvSlot.bytes + 17) + 5 * 4 != kConnPcInventory ||
               kPcbNwEntryStart.bytes[2] != 0x100 - (0x30 - kUsingStart))) {
        log_printf("pcbang: the table and wire_pcbang.h disagree about an NW offset");
        ok = false;
    }
    return ok;
}

bool jump_patch(const char* name, const Site& site, void* stub) {
    uint8_t code[32];
    if (site.len < 5 || site.len > sizeof(code)) return false;
    memset(code, 0x90, sizeof(code));
    code[0] = 0xE9;
    const int32_t rel = (int32_t)((uintptr_t)stub - (site.addr + 5));
    memcpy(code + 1, &rel, 4);
    return patch_bytes(name, site.addr, site.bytes, code, site.len);
}

bool install_pc_room() {
    // the addresses written into the stubs are the ones of the table
    if (kPcbLoginYes.addr != 0x555A5E || kPcbLoginNo.addr != 0x555A9B || kPcbTickResume.addr != 0x656A2E ||
        kPcbTickNext.addr != 0x65699C || kPcbPickResume.addr != 0x656D34 ||
        kPcbLoginTest.addr + kPcbLoginTest.len != kPcbLoginYes.addr ||
        kPcbTickTest.addr + kPcbTickTest.len != kPcbTickResume.addr ||
        kPcbPick.addr + kPcbPick.len != kPcbPickResume.addr) {
        log_printf("pcbang: the stubs' addresses differ from the table");
        return false;
    }
    // facts every piece stands on: the flag byte, the login id field, the refresh function, the packet class
    bool ok = expect(kPcbFlagGetter) && expect(kPcbLoginIdCopy) && expect(kPcbLoginClear) && expect(kPcbLoginYes) &&
              expect(kPcbLoginNo) && expect(kPcbRefresh) && expect(kPcbTickNext) && expect(kPcbTickLoad) &&
              expect(kPcbTickResume) && expect(kPcbPickInit) && expect(kPcbPickResume) && expect(kPcbPickLookup) &&
              expect(kPcbPickPush) && expect(kPcbDefLookup) && expect(kPcbDefValue) && expect(kSkillMapFind) &&
              expect(kPcbEnterArgs) && expect(kPcbStateVtbl) && expect(kPcbStateNew) && expect(kPcbStateFields);
    if (ok && (*(const uint32_t*)(kPcbFlagGetter.bytes + 12) != kConnPcBang ||
               *(const uint32_t*)(kPcbLoginClear.bytes + 2) != kConnPcBang || kPcbLoginIdCopy.bytes[5] != kLoginPacketId ||
               kPcbStateNew.bytes[1] != kPcUserInPcBangSize || kPcbStateFields.bytes[8] != kPcStateFlag ||
               kPcbStateFields.bytes[17] != kPcStateMinutes || kPcbDefLookup.bytes[5] != kSkillDefMap ||
               kPcbDefValue.bytes[5] != kSkillDefNodeValue ||
               *(const uint32_t*)(kPcbPickLookup.bytes + 6) != kSkillDefs)) {
        log_printf("pcbang: the table and wire_pcbang.h disagree about an offset");
        ok = false;
    }
    if (!ok) return false;

    // round 14: the NW PC room state. Its facts are checked also with pcbang_nw=0 (the tick stub names the entries).
    g_nw = dev_switch(L"pcbang_nw");
    if (!nw_facts()) return false;

    // 605 can only be listed when a client's PqUnuseSkill{605} cannot reach the int 3 of the class lookup
    g_buff = dev_switch(L"skill_class_unknown");
    if (!g_buff)
        log_printf("pcbang: WARNING skill_class_unknown=0: the PC room buff entry (skill 605) is not appended");

    ok = jump_patch("pcbang_login(0x555A41)", kPcbLoginTest, (void*)stub_login) && ok;
    ok = jump_patch("pcbang_tick(0x656A21)", kPcbTickTest, (void*)stub_tick) && ok;
    ok = jump_patch("pcbang_pick(0x656D14)", kPcbPick, (void*)stub_pick) && ok;
    ok = call_replace("pcbang_enter(0x55D5C9)", kPcbEnterCall.addr, kPcbRefresh.addr, (void*)enter_refresh, nullptr) && ok;
    if (g_nw && !dev_switch(L"pcbang_nw_inventory")) {
        ok = call_replace("pcbang_nw_inventory(0x55DCF4)", kPcbNwInvEnterCall.addr, kPcbNwInventory.addr,
                          (void*)nw_inventory, nullptr) && ok;
        ok = call_replace("pcbang_nw_inventory(0x5A96B6)", kPcbNwInvEventCall.addr, kPcbNwInventory.addr,
                          (void*)nw_inventory, nullptr) && ok;
        log_printf("pcbang: WARNING pcbang_nw_inventory=0: an NW PC room session is not given the PC room inventory "
                   "(type 15, NW_GetPCInventory)");
    }
    if (ok && g_nw)
        log_printf("pcbang: pcbang_nw=1: a PC room session gets the NW PC room state by 0x5A9460 at character entry; "
                   "mission success then pays user exp %.3f%%, car exp %.3f%%, rain %.3f%% of the reward (effects "
                   "1005 / 1002 / 1004, constants 0x8EA99C / 0x8EA998); the PC room ratios of pcbangadv.xml must be 1.0",
                   (double)*(const float*)kPcbNwUserExp.addr, (double)*(const float*)kPcbNwDouble.addr,
                   (double)*(const float*)kPcbNwDouble.addr);
    else if (ok)
        log_printf("pcbang: WARNING pcbang_nw=0: the NW PC room state is never set (round 11: PcUserInPcBang built "
                   "here, mission bonus = the ratios of pcbangadv.xml)");
    if (ok) {
        char list[4096];
        read_logins(list, sizeof(list));
        log_printf("pcbang: the client's PC room text is ignored; PC room = [pcbang] logins of rc627.ini (now: '%s', "
                   "read at every login) or the CenterServer's pcbangadv.xml address list; PcUserInPcBang minutes %u",
                   list, (unsigned)pcbang_minutes(ini_int(L"pcbang", L"minutes", kPcBangDefaultMinutes)));
    }
    return ok;
}

bool install_popping_notice() {
    if (!expect(kPopStart) || !expect(kPopCharm) || !expect(kPopShares)) return false;
    static const uint8_t zero = 0x00, one = 0x01;
    // the last byte of each site is the immediate of `mov byte [reg+45h], imm8`
    const uintptr_t start = kPopStart.addr + kPopStart.len - 1, charm = kPopCharm.addr + kPopCharm.len - 1;
    bool ok = patch_bytes("popping_start(0x67059F)", start, &one, &zero, 1);
    ok = patch_bytes("popping_charm(0x670932)", charm, &zero, &one, 1) && ok;
    return ok;
}

}  // namespace

// Switches of this area (development only): pcbang, pcbang_nw, pcbang_nw_inventory, popping_notice.
bool install_pcbang() {
    bool ok = true;
    if (dev_switch(L"pcbang")) ok = install_pc_room() && ok;
    if (dev_switch(L"popping_notice")) ok = install_popping_notice() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
