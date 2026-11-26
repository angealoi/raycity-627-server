// rc627gs area "defguard" (round 9): a quest id in a dealer NPC's quest list that has no quest definition must not
// end the server. No switch: this is not a 627 feature but protection against one bad row of data.
//   0x6DEAD0  "has this dealer a quest for the character" (caller 0x6E446A in the handler 0x6E4270): the 580 code
//             runs into `int 3` at 0x6DEB33 when the lookup 0x6A03B0 returns null (static; seen live as a crash).
//             7 bytes at 0x6DEB2D -> `jmp stub`: a null definition is skipped (the loop goes on with the next id),
//             so such an id counts as "no quest".
//   0x6E4C80  "the quests of a dealer" (handler): its first loop reads the definition without a test (access
//             violation at 0x6E4DCA for the same bad id). 8 bytes at 0x6E4DC4 -> `jmp stub`: a null definition is
//             skipped, the id is not collected and so not part of the answer.
// One warning line per (place, quest id).
// Both stubs are entered by `jmp` with the frame of the function they sit in (ebp based, nothing pushed) and leave
// by `push address / ret`, so no register the server code still needs is used: at the "next" anchors and at the
// resume addresses eax / ecx / edx are loaded again before they are read (hook_table_defguard.h), except eax and
// edx at 0x6E4DCC, which the stub sets as the replaced instructions did.
#include "../common/log.h"
#include "gs.h"
#include "hook_table_defguard.h"
#include "wire_defguard.h"

namespace rc627 {
namespace gs {
namespace {

SRWLOCK g_lock = SRWLOCK_INIT;
SeenIds g_seen;

void __cdecl missing_quest(uint32_t place, uint32_t quest) {
    AcquireSRWLockExclusive(&g_lock);
    const int first = g_seen.note(place, quest);
    ReleaseSRWLockExclusive(&g_lock);
    if (first == 1)
        log_printf("defguard: WARNING dealer quest list names quest %u, which has no quest definition: skipped "
                   "(function 0x%06X; logged once per id)",
                   (unsigned)quest, (unsigned)place);
    else if (first == 2)
        log_printf("defguard: WARNING more quest ids without a definition than are logged (%u listed)",
                   (unsigned)kSeenIdsMax);
}

// At 0x6DEB2D: [ebp-0Ch] = definition or null, [ebp-14h] = the id array, [ebp-8] = index.
__declspec(naked) void stub_dealer_has_quest() {
    __asm {
        cmp dword ptr [ebp - 0x0C], 0
        je missing
        push 0x6DEB34
        ret
    missing:
        mov eax, dword ptr [ebp - 0x14]
        mov edx, dword ptr [ebp - 0x08]
        push dword ptr [eax + edx * 4]
        push 0x6DEAD0
        call missing_quest
        add esp, 8
        push 0x6DEAFC
        ret
    }
}

// At 0x6E4DC4: eax = definition or null, [ebp-28h] = pointer to the current id. Replaced instructions:
// mov [ebp-2Ch],eax / mov edx,[ebp-2Ch] / mov eax,[edx].
__declspec(naked) void stub_dealer_quests() {
    __asm {
        mov dword ptr [ebp - 0x2C], eax
        test eax, eax
        jz missing
        mov edx, eax
        mov eax, dword ptr [edx]
        push 0x6E4DCC
        ret
    missing:
        mov eax, dword ptr [ebp - 0x28]
        push dword ptr [eax]
        push 0x6E4C80
        call missing_quest
        add esp, 8
        push 0x6E4D94
        ret
    }
}

bool jump_patch(const char* name, const Site& site, void* stub) {
    uint8_t code[16];
    if (site.len < 5 || site.len > sizeof(code)) return false;
    memset(code, 0x90, sizeof(code));
    code[0] = 0xE9;
    const int32_t rel = (int32_t)((uintptr_t)stub - (site.addr + 5));
    memcpy(code + 1, &rel, 4);
    return patch_bytes(name, site.addr, site.bytes, code, site.len);
}

}  // namespace

bool install_defguard() {
    bool ok = true;
    if (kDealerHasQuestResume.addr != 0x6DEB34 || kDealerHasQuestNext.addr != 0x6DEAFC ||
        kDealerQuestsResume.addr != 0x6E4DCC || kDealerQuestsNext.addr != 0x6E4D94) {
        log_printf("defguard: the stubs' addresses differ from the table");
        return false;
    }
    if (expect(kDealerHasQuestNext) && expect(kDealerHasQuestLookup) && expect(kDealerHasQuestAssert) &&
        expect(kDealerHasQuestResume))
        ok = jump_patch("dealer_has_quest(0x6DEB2D)", kDealerHasQuestAssert, (void*)stub_dealer_has_quest) && ok;
    else
        ok = false;
    if (expect(kDealerQuestsNext) && expect(kDealerQuestsLookup) && expect(kDealerQuestsUse) &&
        expect(kDealerQuestsResume))
        ok = jump_patch("dealer_quests(0x6E4DC4)", kDealerQuestsUse, (void*)stub_dealer_quests) && ok;
    else
        ok = false;
    return ok;
}

}  // namespace gs
}  // namespace rc627
