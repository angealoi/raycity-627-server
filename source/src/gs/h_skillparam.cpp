// rc627gs area "skillparam" (feature 23): the legend skills 707 / 708 get the parameter rows of the KR cache.
//   skill_param_707_708   `call 0x707DB0` at 0x70585D (cache 11 builder, inside the skill definition loader 0x704550)
//                         replaced: the rows of wire_skillparam.h are filed under 707 / 708 with the loader's own
//                         functions (map find 0x661A80, row push 0x4A9590, wide string 0x462DE0 / 0x41DA20), then the
//                         builder runs. Skills the database does not define are skipped (logged).
// Why not a file: the loader's table is hard coded for 701..706 and SkillParamText.xml only replaces five label
// texts (wire_skillparam.h). The values of the two skills (duration, cool time, LegendSkill.ItemID / ItemCount) are
// instance parameters of GetSkillInstanceList: database, not this area. No JS prototype.
//   skill_use_707_708     round 8: `sub ecx,1F5h` at 0x655E24 (PqUseSkill handler 0x655290, in front of its switch on
//                         the skill id) -> `call stub / nop`: 707 takes the branch of 702, 708 the branch of 703
//                         (580: default branch = PrUseSkill result 1, also with the charm items).
//   skill_class_unknown   round 8: the `int 3` at 0x4A9124 (skill class lookup 0x4A8EF0, reached by PqUnuseSkill and
//                         PqUseCharmItem for a skill id outside its hard coded ranges) -> nop: class 0.
#include <cstring>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_cash.h"
#include "hook_table_skillparam.h"
#include "wire_skillparam.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* BuildFn)(void* self, void* edx, void* map, void* a2, int kind);  // thiscall, retn 0Ch
typedef void*(__fastcall* FindFn)(void* map, void* edx, const uint16_t* id);              // thiscall, retn 4
typedef int(__fastcall* PushFn)(void* vec, void* edx, const SkillParamEntry* row);        // thiscall, retn 4
typedef void*(__fastcall* CtorFn)(void** self, void* edx, const wchar_t* text);           // thiscall, retn 4
typedef void(__fastcall* DtorFn)(void** self, void* edx);                                 // thiscall, plain ret

void* exe_find(void* map, const uint16_t* id) { return ((FindFn)kSkillMapFind.addr)(map, nullptr, id); }
void exe_push(void* vec, const SkillParamEntry* row) { ((PushFn)kSkillRowPush.addr)(vec, nullptr, row); }
void exe_make_string(void** out, const wchar_t* text) { ((CtorFn)kWideStringCtor.addr)(out, nullptr, text); }
void exe_free_string(void** s) { ((DtorFn)kWideStringDtor.addr)(s, nullptr); }

int __fastcall hook_cache_build(void* self, void*, void* map, void* a2, int kind) {
    static const SkillParamFns fns = {exe_find, exe_push, exe_make_string, exe_free_string};
    int missing = 0;
    const int added = add_skill_param_rows(map, kKrLegendSkillParams, kKrLegendSkillParamCount, fns, &missing);
    log_printf("skill param: %d row(s) filed for the legend skills 707 / 708%s", added,
               missing ? " (rows skipped: GetSkillList does not return the skill)" : "");
    return ((BuildFn)kSkillCacheBuild.addr)(self, nullptr, map, a2, kind);
}

volatile LONG g_alias_uses = 0;

uint32_t __cdecl use_branch(uint32_t skill) {
    const uint32_t branch = legend_use_branch(skill);
    if (branch != skill) {
        const LONG n = InterlockedIncrement(&g_alias_uses);
        if (n <= 5 || n % 1000 == 0) log_printf("skill use: #%ld skill %u takes the branch of %u", n, skill, branch);
    }
    return branch;
}

// Called in place of `sub ecx, 1F5h` (0x655E24): ecx = skill id (zero extended). Only ecx may change.
__declspec(naked) void stub_use_switch() {
    __asm {
        push eax
        push edx
        push ecx
        call use_branch
        add esp, 4
        mov ecx, eax
        pop edx
        pop eax
        sub ecx, 501
        ret
    }
}

bool install_skill_param_rows() {
    bool ok = expect(kSkillCacheBuild) && expect(kSkillRowLoop) && expect(kSkillRowPushArg) && expect(kSkillMapFind) &&
              expect(kSkillRowPush) && expect(kWideStringCtor) && expect(kWideStringDtor);
    ok = call_replace("skill_cache_build(0x70585D)", kSkillCacheBuildCall.addr, kSkillCacheBuild.addr,
                      (void*)hook_cache_build, nullptr) &&
         ok;
    return ok;
}

bool install_skill_use() {
    // the immediate the stub subtracts is the one of the replaced instruction; the table behind the switch still has
    // 206 entries with 702..704 on one branch
    if (!expect(kSkillUseSwitchBound) || !expect(kSkillUseSwitchIndexTail)) return false;
    if (*(const uint32_t*)(kSkillUseSwitchSub.bytes + 2) != kSkillUseSwitchBase || kSkillUseSwitchBase != 501) {
        log_printf("skill use: the table and wire_skillparam.h disagree about the switch base");
        return false;
    }
    uint8_t call_stub[6] = {0xE8, 0, 0, 0, 0, 0x90};
    const int32_t rel = (int32_t)((uintptr_t)stub_use_switch - (kSkillUseSwitchSub.addr + 5));
    memcpy(call_stub + 1, &rel, 4);
    return patch_bytes("skill_use_switch(0x655E24)", kSkillUseSwitchSub.addr, kSkillUseSwitchSub.bytes, call_stub,
                       sizeof(call_stub));
}

bool install_skill_class() {
    if (!expect(kSkillClassEntry)) return false;
    uint8_t patched[sizeof(kSkillClassUnknown_bytes)];
    memcpy(patched, kSkillClassUnknown.bytes, sizeof(patched));
    patched[9] = 0x90;  // int 3 -> nop; `xor al,al / mov esp,ebp / pop ebp / ret` follows
    return patch_bytes("skill_class_unknown(0x4A9124 int 3 -> nop)", kSkillClassUnknown.addr, kSkillClassUnknown.bytes,
                       patched, sizeof(patched));
}

}  // namespace

// Switches of this area (development only): skill_param_707_708, skill_use_707_708, skill_class_unknown.
bool install_skillparam() {
    bool ok = true;
    if (dev_switch(L"skill_param_707_708")) ok = install_skill_param_rows() && ok;
    if (dev_switch(L"skill_use_707_708")) ok = install_skill_use() && ok;
    if (dev_switch(L"skill_class_unknown")) ok = install_skill_class() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
