// Part of gs_image_test.cpp (included there): round 22 (specs-20261125\round29-defects.md sections 3 and 2.5), on the
// mapped GameServer image with the patches of the DLL applied.
//   box stack  area "invmove", switch move_box_stack. The patched branch 0x55F029 is EXECUTED with the frame of the
//              handler 0x55EC20 (as in round 17) and the server's validator 0x535D70 behind it: the conversion
//              window's "receive" (result box -> garage cell that holds the same item, target = that item) now goes
//              on to the serial path, while the validator itself, asked directly, still refuses it; every other
//              request with a target is judged as before.
//   mailpoll   area "mailpoll", switch mail_poll_fast. The replaced call 0x566E6A is called the way the 6101 case of
//              the timer function calls it (ecx = session + 0CE0h, the session pushed). First with the check
//              0x566780 replaced by a recorder (every tenth tick, per session, not without a character), then with
//              the server's 0x566780 EXECUTED (GetRecentIDX wrapper, its execution and the two list senders are
//              recorders): the fast check and the minute check never send the list twice for one newest index.
// Not run here: the handler's serial path and the database, the timer function 0x566870 itself, a real GetRecentIDX.
// Uses r17:: (session, definitions, gate), cm::, r12::read_log / log_has.
#include "../src/gs/hook_table_mailpoll.h"
#include "../src/gs/wire_mailpoll.h"

namespace r22 {

namespace mp = rc627::gs;

// ---- box stack -----------------------------------------------------------------------------------------------------------
static void test_box_stack() {
    using namespace r17;
    CHECK(memcmp((void*)mp::kMvTargetTail.addr, mp::kMvTargetTail.bytes, mp::kMvTargetTail.len) == 0);      // the validator
    CHECK(memcmp((void*)mp::kMvTargetRefuse.addr, mp::kMvTargetRefuse.bytes, mp::kMvTargetRefuse.len) == 0);  // is the server's
    CHECK(memcmp((void*)mp::kMvValidate.addr, mp::kMvValidate.bytes, mp::kMvValidate.len) == 0);

    static const unsigned char no_serials[] = {0xB8, kNoSerials, 0, 0, 0, 0xC3};
    static const unsigned char refused[] = {0xB8, kRefused, 0, 0, 0, 0xC3};
    static const unsigned char serial_path[] = {0xB8, kSerialPath, 0, 0, 0, 0xC3};
    cm::Saved s_a, s_refuse, s_serial;
    cm::stub(&s_a, 0x55F02F, no_serials, sizeof(no_serials));
    cm::stub(&s_refuse, 0x55F075, refused, sizeof(refused));
    cm::stub(&s_serial, 0x55FDE3, serial_path, sizeof(serial_path));

    const uint32_t dust = 11838, saber = 19050, part = 8664, stack = 11154;
    const unsigned char* dust_def = add_def(dust, 7);
    const unsigned char* saber_def = g_defs[0].bytes;
    const unsigned char* stack_def = nullptr;
    for (int i = 0; i < g_def_count; i++)
        if (g_defs[i].id == stack) stack_def = g_defs[i].bytes;
    CHECK(g_defs[0].id == saber && g_defs[1].id == part && stack_def != nullptr);

    // the server's validator, asked directly: a box source with a target is refused whatever the target is, without
    // a target it is accepted (580, unchanged)
    CHECK(!validate(kBox5, 0, dust, kGarage, 18, dust) && !validate(kBox5, 1, dust, kGarage, 18, stack));
    CHECK(validate(kBox5, 0, dust, kGarage, 18, 0) && validate(kBox5, 0, dust, kGarage, 29, 0));

    // the 29th live run, "receive": box cell 0 -> garage cell 18 that holds the same item. Refused in rounds 17..21.
    CHECK(gate(kBox5, 0, dust, kGarage, 18, dust, 1, dust_def) == kSerialPath);
    CHECK(gate(kBox5, 2, dust, kGarage, 0, dust, 3, dust_def) == kSerialPath);
    // the drag onto a free cell: as before
    CHECK(gate(kBox5, 0, dust, kGarage, 29, 0, 1, dust_def) == kSerialPath);
    // the box to anywhere but the garage, and anything into the box: refused as before, target or not
    CHECK(gate(kBox5, 0, dust, kStorage, 0, dust, 1, dust_def) == kRefused && gate(kBox5, 0, dust, kStorage, 0, 0, 1, dust_def) == kRefused);
    CHECK(gate(kBox5, 0, dust, kEquipped, 1, dust, 1, dust_def) == kRefused && gate(kBox5, 0, dust, kTrunk, 0, dust, 1, dust_def) == kRefused);
    CHECK(gate(kBox5, 0, dust, kUnknown, 0, dust, 1, dust_def) == kRefused && gate(kBox5, 0, dust, kBox5, 1, dust, 1, dust_def) == kRefused);
    CHECK(gate(kGarage, 18, dust, kBox5, 0, dust, 1, dust_def) == kRefused && gate(kGarage, 18, dust, kBox5, 0, 0, 1, dust_def) == kRefused);
    // other sources keep their target: the validator's own answer decides
    //   garage / storage / trunk source with a target: accepted (its cases 2, 3, 4)
    CHECK(gate(kGarage, 2, stack, kGarage, 9, stack, 1, stack_def) == kSerialPath);
    CHECK(gate(kGarage, 2, stack, kStorage + 2, 0, stack, 2, stack_def) == kSerialPath);
    CHECK(gate(kStorage, 7, stack, kStorage + 1, 1, stack, 1, stack_def) == kSerialPath);
    //   equipped source with a target: the replaced item must fit the cell the moved one leaves (its case 1) - a
    //   part does not fit the saber cell 41, a saber does. With the target dropped both would pass.
    CHECK(validate(kEquipped, 41, saber, kGarage, 3, 0));
    CHECK(gate(kEquipped, 41, saber, kGarage, 3, part, 1, saber_def) == kRefused);
    CHECK(gate(kEquipped, 41, saber, kGarage, 3, saber, 1, saber_def) == kSerialPath);
    // no serials: the gate is not asked at all
    CHECK(gate(kBox5, 0, dust, kGarage, 18, dust, 0, dust_def) == kNoSerials);

    cm::restore(&s_a);
    cm::restore(&s_refuse);
    cm::restore(&s_serial);
    CHECK(memcmp((void*)mp::kMvRefuse.addr, mp::kMvRefuse.bytes, mp::kMvRefuse.len) == 0);
}

// ---- mailpoll ------------------------------------------------------------------------------------------------------------
static volatile uint32_t g_esp_delta = 0x7FFFFFFF;
static volatile uint32_t g_regs[3];

// thiscall(ecx = self, a) retn 4 through a frame that measures esp and the callee-saved registers
__declspec(naked) static uint32_t __cdecl call_this1(void* /*fn*/, void* /*self*/, void* /*a*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        push dword ptr [ebp + 16]
        mov ecx, [ebp + 12]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}
// thiscall(ecx = self), plain ret
__declspec(naked) static uint32_t __cdecl call_this0(uint32_t /*fn*/, void* /*self*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ebx, 0x0B0B0B0B
        mov edi, 0x0D0D0D0D
        mov esi, esp
        mov ecx, [ebp + 12]
        call dword ptr [ebp + 8]
        sub esi, esp
        mov g_esp_delta, esi
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

static int g_half = 0, g_half_bad = 0, g_recorded = 0, g_exec = 0, g_exec_bad = 0, g_mail_lists = 0, g_gift_lists = 0;
static void* g_recorded_session = nullptr;
static void* g_list_session = nullptr;
static uint32_t g_db_mail = 0, g_db_gift = 0, g_db_ok = 1;

// stands for 0x664CA0: thiscall(ecx = session + 0CE0h, session) retn 4
static uint32_t __fastcall fake_half_second(void* self, void*, void* session) {
    g_half++;
    if ((unsigned char*)self != (unsigned char*)session + 0xCE0) g_half_bad++;
    return 0x4CA0;
}
// stands for 0x566780: thiscall(ecx = session), ret
static void __fastcall fake_check(void* session) {
    g_recorded++;
    g_recorded_session = session;
}
// stands for 0x551300: thiscall(ecx = session, wrapper) retn 4 -> al. The wrapper is the frame's [ebp-0C8h]:
// +70h @CharacterID (in), +98h @RecentMailIDX, +0C0h @RecentGiftIDX (out)
static uint32_t __fastcall fake_exec(void* session, void*, unsigned char* wrapper) {
    g_exec++;
    uint32_t character_in, character;
    memcpy(&character_in, wrapper + 0x70, 4);
    memcpy(&character, (unsigned char*)session + 0xAA4, 4);
    if (character_in != character || character == 0) g_exec_bad++;
    put32at(wrapper + 0x98, g_db_mail);
    put32at(wrapper + 0xC0, g_db_gift);
    return g_db_ok;
}
static void __fastcall fake_mail_list(void* session) { g_mail_lists++; g_list_session = session; }  // 0x5723C0
static void __fastcall fake_gift_list(void* session) { g_gift_lists++; g_list_session = session; }  // 0x572E00

static unsigned char* new_session(uint32_t character) {
    unsigned char* s = (unsigned char*)calloc(1, 0x1200);
    put32at(s, 0x8EA9A4);
    put32at(s + 0x1C, 1);
    put32at(s + 0xAA4, character);
    return s;
}
static uint32_t field(const unsigned char* s, size_t offset) { uint32_t v; memcpy(&v, s + offset, 4); return v; }

static void* g_hook = nullptr;
// one 500 ms tick of the session, as 0x566E57..0x566E6A does it
static void tick(unsigned char* session, int times) {
    for (int i = 0; i < times; i++) {
        g_esp_delta = 0x7FFFFFFF;
        const int before = g_half;
        CHECK(call_this1(g_hook, session + 0xCE0, session) == 0x4CA0);  // the answer of 0x664CA0 comes back
        CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0D0D0D0D && g_half == before + 1);
    }
}

static void test_mailpoll() {
    g_hook = call_target((uint32_t)mp::kMailTickCall.addr);
    CHECK(*(unsigned char*)0x566E6A == 0xE8 && in_dll(g_hook));
    // everything around the replaced rel32 is the server's
    CHECK(memcmp((void*)mp::kMailTickArgs.addr, mp::kMailTickArgs.bytes, mp::kMailTickArgs.len) == 0);
    CHECK(memcmp((void*)mp::kMailTickLeave.addr, mp::kMailTickLeave.bytes, mp::kMailTickLeave.len) == 0);
    CHECK(memcmp((void*)mp::kMailHalfSecond.addr, mp::kMailHalfSecond.bytes, mp::kMailHalfSecond.len) == 0);  // not detoured
    CHECK(memcmp((void*)mp::kMailCheck.addr, mp::kMailCheck.bytes, mp::kMailCheck.len) == 0);                // not detoured
    CHECK(call_target(0x566E37) == (void*)mp::kMailCheck.addr);  // the minute check is still the server's call
    CHECK(call_target(0x56F88C) == (void*)mp::kMailCheck.addr);

    cm::Saved s_half, s_check;
    cm::jump_stub(&s_half, 0x664CA0, (void*)fake_half_second);

    // ---- the counter: every tenth tick (default 5000 ms), per session, not without a character ----------------------------
    cm::jump_stub(&s_check, 0x566780, (void*)fake_check);
    unsigned char* a = new_session(12579);
    unsigned char* b = new_session(12585);
    unsigned char* none = new_session(0);
    tick(a, 9);
    CHECK(g_recorded == 0 && g_half == 9);
    tick(a, 1);
    CHECK(g_recorded == 1 && g_recorded_session == a);
    tick(a, 9);
    CHECK(g_recorded == 1);
    tick(b, 9);  // the other session counts on its own
    CHECK(g_recorded == 1);
    tick(a, 1);
    CHECK(g_recorded == 2 && g_recorded_session == a);
    tick(b, 1);
    CHECK(g_recorded == 3 && g_recorded_session == b);
    tick(none, 35);  // no character: 0x664CA0 runs, the check is not asked
    CHECK(g_recorded == 3);
    put32at(none + 0xAA4, 12600);  // the character came: a full interval from here
    tick(none, 9);
    CHECK(g_recorded == 3);
    tick(none, 1);
    CHECK(g_recorded == 4 && g_recorded_session == none);
    // a minute of ticks: 12 checks
    g_recorded = 0;
    tick(a, 120);
    CHECK(g_recorded == 12 && g_half_bad == 0);
    cm::restore(&s_check);
    CHECK(memcmp((void*)mp::kMailCheck.addr, mp::kMailCheck.bytes, mp::kMailCheck.len) == 0);

    // ---- the server's check 0x566780 executed: one newest index is announced once, whoever asks first ---------------------
    cm::Saved s_ctor, s_exec, s_mail, s_gift, s_dtor;
    cm::stub(&s_ctor, 0x5C19B0, cm::kRet, 1);   // GetRecentIDX wrapper constructor: thiscall, no argument
    cm::stub(&s_dtor, 0x70DEE0, cm::kRet, 1);   // its destructor
    cm::jump_stub(&s_exec, 0x551300, (void*)fake_exec);
    cm::jump_stub(&s_mail, 0x5723C0, (void*)fake_mail_list);
    cm::jump_stub(&s_gift, 0x572E00, (void*)fake_gift_list);
    auto minute = [&](unsigned char* session) {  // what the 6100 case does at 0x566E31
        g_esp_delta = 0x7FFFFFFF;
        call_this0(0x566780, session);
        CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0D0D0D0D);
    };
    unsigned char* c = new_session(12579);
    put32at(c + 0xE34, 66);  // as the character selection left it: newest mail 66, newest gift 119
    put32at(c + 0xE38, 119);
    g_db_mail = 66; g_db_gift = 119; g_db_ok = 1;
    // nothing new: asked once per interval, nothing sent
    tick(c, 9);
    CHECK(g_exec == 0);
    tick(c, 1);
    CHECK(g_exec == 1 && g_mail_lists == 0 && g_gift_lists == 0);
    minute(c);
    CHECK(g_exec == 2 && g_mail_lists == 0 && g_gift_lists == 0);
    // mail 76 arrives; the minute check finds it first, the fast check after it sends nothing
    g_db_mail = 76;
    minute(c);
    CHECK(g_mail_lists == 1 && g_list_session == c && field(c, 0xE34) == 76 && g_gift_lists == 0);
    tick(c, 10);
    CHECK(g_exec == 4 && g_mail_lists == 1);
    // mail 77 arrives; the fast check finds it first, the minute check after it sends nothing
    g_db_mail = 77;
    tick(c, 10);
    CHECK(g_exec == 5 && g_mail_lists == 2 && field(c, 0xE34) == 77);
    minute(c);
    minute(c);
    tick(c, 30);
    CHECK(g_exec == 10 && g_mail_lists == 2 && g_gift_lists == 0);
    // a gift: its own field and sender, the mail list is not sent again
    g_db_gift = 120;
    tick(c, 10);
    CHECK(g_gift_lists == 1 && field(c, 0xE38) == 120 && g_mail_lists == 2);
    minute(c);
    CHECK(g_gift_lists == 1 && g_mail_lists == 2);
    // both at once
    g_db_mail = 78; g_db_gift = 121;
    tick(c, 10);
    CHECK(g_mail_lists == 3 && g_gift_lists == 2 && field(c, 0xE34) == 78 && field(c, 0xE38) == 121);
    // the procedure did not execute: nothing compared, nothing stored, nothing sent; found at the next check
    g_db_mail = 79; g_db_ok = 0;
    tick(c, 10);
    CHECK(g_mail_lists == 3 && field(c, 0xE34) == 78);
    g_db_ok = 1;
    tick(c, 10);
    CHECK(g_mail_lists == 4 && field(c, 0xE34) == 79);
    // another session of the same check does not disturb this one's field
    unsigned char* d = new_session(12585);
    g_db_mail = 5; g_db_gift = 0;
    tick(d, 10);
    CHECK(g_mail_lists == 5 && g_list_session == d && field(d, 0xE34) == 5 && field(c, 0xE34) == 79);
    CHECK(g_exec_bad == 0 && g_half_bad == 0);

    cm::restore(&s_ctor);
    cm::restore(&s_dtor);
    cm::restore(&s_exec);
    cm::restore(&s_mail);
    cm::restore(&s_gift);
    cm::restore(&s_half);
    CHECK(memcmp((void*)mp::kMailHalfSecond.addr, mp::kMailHalfSecond.bytes, mp::kMailHalfSecond.len) == 0);
    free(a); free(b); free(none); free(c); free(d);
}

static void test_round22(size_t log_start) {
    r17::make_session();
    cm::Saved s_lookup, s_release, s_class;
    cm::jump_stub(&s_lookup, 0x483610, (void*)r17::fake_lookup);
    cm::stub(&s_release, 0x401CE0, cm::kRet, 1);
    cm::stub(&s_class, 0x6BF980, r17::kCarClass, sizeof(r17::kCarClass));
    test_box_stack();
    cm::restore(&s_lookup);
    cm::restore(&s_release);
    cm::restore(&s_class);
    free(r17::g_session);

    test_mailpoll();

    char* log = r12::read_log(log_start);
    CHECK(log != nullptr);
    CHECK(r12::log_has(log, "rc627gs loaded: version=0.26.0-round22"));
    CHECK(r12::log_has(log, "rc627gs ready: 175 patches applied"));
    CHECK(r12::log_has(log, "invmove: move_box_stack=1: a move with serials from the result box onto a garage cell is asked of the "
                            "validator 0x535D70 without its target item"));
    CHECK(r12::log_has(log, "invmove: box -> garage stack #1 (character 12585): item 11838, 1 serial(s) from inventory 500 cell 0 "
                            "onto garage 100001992 cell 18, target item 11838: the validator 0x535D70 was asked without the target"));
    CHECK(r12::log_has(log, "invmove: box -> garage stack #2 (character 12585): item 11838, 3 serial(s) from inventory 500 cell 2"));
    CHECK(!r12::log_has(log, "invmove: box -> garage stack #3"));  // the drag (target 0) is not this case
    CHECK(r12::log_has(log, "mailpoll: mail_poll_fast=1: the session's 500 ms timer 6101 (call 0x566E6A) runs the server's new mail / "
                            "gift check 0x566780 every 10 ticks = 5000 ms"));
    CHECK(r12::log_has(log, "mailpoll: check #1 (character 12579)"));
    CHECK(r12::log_has(log, "for character 12579 found by the fast check: newest mail index 76 -> 77 (PcUpdateMail sent by 0x5723C0), "
                            "newest gift index 119 -> 119 ("));
    CHECK(r12::log_has(log, "newest mail index 77 -> 77, newest gift index 119 -> 120 (PcUpdateGift sent by 0x572E00)"));
    CHECK(r12::log_has(log, "for character 12585 found by the fast check: newest mail index 0 -> 5 (PcUpdateMail sent by 0x5723C0)"));
    CHECK(!r12::log_has(log, "newest mail index 66 -> 76"));  // found by the minute check: not the DLL's news
    CHECK(!r12::log_has(log, "area invmove: FAILED") && !r12::log_has(log, "area mailpoll: FAILED"));
    free(log);
}

}  // namespace r22
