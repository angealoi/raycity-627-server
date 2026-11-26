// rc627gs area "mailpoll" (round 22, specs-20261125\round29-defects.md section 2.5). No JS prototype; nothing of this
// has been run against a live client.
//
// 580 shows a new mail (and a new gift) to its receiver only when the receiver's own session asks: the repeating
// session timer 6100 (60 000 ms) ends with the check 0x566780 (GetRecentIDX; when the newest mail / gift index differs
// from the one kept in the session: store it, then send the list again - PcUpdateMail / PcUpdateGift). Nothing is
// sent to the receiver when the mail is written. The 29th live run saw exactly that: PcUpdateMail in the same
// millisecond as the keep-alive, up to a minute after the mail.
//
//   mail_poll_fast   the call of the session's 500 ms timer (6101) to 0x664CA0 at 0x566E6A is replaced. The DLL counts
//                    the ticks per session and on every N-th one calls the server's 0x566780 for that session, then
//                    0x664CA0 as before. N = [mail] poll_ms of rc627.ini / 500 (default 5000 ms = 10 ticks).
//                    ARBITRARY rule (580: 60 seconds). The minute check stays as it is.
//
// Why two callers of 0x566780 do not announce one mail twice: the function compares the newest index with the session
// field and writes the field BEFORE it sends (0x5667E2..0x566817, the gift 0x566825..0x56685A); a call that finds the
// same index sends nothing. Both calls come from the same function (0x566870, the session's timer events), so the
// DLL adds no thread and no caller from another session.
// Cost: one GetRecentIDX per logged-in character every N ticks.
#include "../common/ini.h"
#include "../common/log.h"
#include "gs.h"
#include "hook_table_mailpoll.h"
#include "hook_table_time.h"
#include "hook_table_vipskill.h"
#include "s4.h"
#include "wire_mailpoll.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* HalfSecondFn)(void* self, void* edx, void* session);  // 0x664CA0 thiscall(session + 0CE0h, session) retn 4
typedef void(__fastcall* MailCheckFn)(void* session, void* edx);              // 0x566780 thiscall(session), ret

uint32_t g_every = 0;  // ticks between two checks; set in DllMain only
s4::ConnMap<uint32_t>* g_counters = nullptr;
volatile LONG g_checks = 0, g_news = 0;

inline uint32_t field(const void* session, size_t offset) { return *(const uint32_t*)((const uint8_t*)session + offset); }

int __fastcall hook_half_second(void* self, void*, void* session) {
    const bool has_character = field(session, kMailConnCharacter) != 0;
    const bool due = g_counters->with(session, [&](uint32_t& counter) { return mail_poll_tick(&counter, g_every, has_character); });
    if (due) {
        const uint32_t mail = field(session, kMailConnRecentMail), gift = field(session, kMailConnRecentGift);
        ((MailCheckFn)kMailCheck.addr)(session, nullptr);
        const uint32_t mail_now = field(session, kMailConnRecentMail), gift_now = field(session, kMailConnRecentGift);
        const LONG n = InterlockedIncrement(&g_checks);
        if (n <= 3)
            log_printf("mailpoll: check #%ld (character %u): newest mail index %u, newest gift index %u (first 3 logged)", n,
                       (unsigned)field(session, kMailConnCharacter), (unsigned)mail_now, (unsigned)gift_now);
        if (mail_now != mail || gift_now != gift) {
            const LONG m = InterlockedIncrement(&g_news);
            if (m <= 50 || m % 1000 == 0)
                log_printf("mailpoll: news #%ld for character %u found by the fast check: newest mail index %u -> %u%s, "
                           "newest gift index %u -> %u%s (the minute check would have found it up to %u s later)", m,
                           (unsigned)field(session, kMailConnCharacter), (unsigned)mail, (unsigned)mail_now,
                           mail_now != mail ? " (PcUpdateMail sent by 0x5723C0)" : "", (unsigned)gift, (unsigned)gift_now,
                           gift_now != gift ? " (PcUpdateGift sent by 0x572E00)" : "", (unsigned)(kMailTimerMinuteMs / 1000));
        }
    }
    return ((HalfSecondFn)kMailHalfSecond.addr)(self, nullptr, session);
}

void forget(void* conn) {
    if (g_counters) g_counters->erase(conn);
}

bool install_fast_poll() {
    if (!expect(kMailTimers) || !expect(kMailRecentInit) || !expect(kMailTimerDispatch) || !expect(kMailMinuteCall) ||
        !expect(kMailTickArgs) || !expect(kMailTickLeave) || !expect(kMailHalfSecond) || !expect(kMailHalfSecondRet) ||
        !expect(kMailCheck) || !expect(kMailCheckExec) || !expect(kMailCheckMail) || !expect(kMailCheckGift) ||
        !expect(kMailCheckRet) || !expect(kMailSelectCall))
        return false;
    // the table against wire_mailpoll.h and against itself: timer ids and periods, the 6101 branch, the minute
    // call, the session fields
    uint32_t minute_ms, minute_id, tick_ms, tick_id, dispatch_minute, dispatch_tick, character, recent_mail, recent_gift;
    int32_t je_tick, minute_rel, arm1, arm2;
    memcpy(&minute_ms, kMailTimers.bytes + 3, 4);
    memcpy(&minute_id, kMailTimers.bytes + 8, 4);
    memcpy(&arm1, kMailTimers.bytes + 19, 4);
    memcpy(&tick_ms, kMailTimers.bytes + 26, 4);
    memcpy(&tick_id, kMailTimers.bytes + 31, 4);
    memcpy(&arm2, kMailTimers.bytes + 42, 4);
    memcpy(&dispatch_minute, kMailTimerDispatch.bytes + 6, 4);
    memcpy(&dispatch_tick, kMailTimerDispatch.bytes + 18, 4);
    memcpy(&je_tick, kMailTimerDispatch.bytes + 24, 4);
    memcpy(&minute_rel, kMailMinuteCall.bytes + 7, 4);
    memcpy(&character, kMailCheck.bytes + 23, 4);
    memcpy(&recent_mail, kMailCheckMail.bytes + 17, 4);
    memcpy(&recent_gift, kMailCheckGift.bytes + 17, 4);
    if (minute_ms != kMailTimerMinuteMs || minute_id != kMailTimerMinute || tick_ms != kMailTickMs ||
        tick_id != kMailTimerHalfSecond || dispatch_minute != kMailTimerMinute || dispatch_tick != kMailTimerHalfSecond ||
        kMailTimers.addr + 23 + arm1 != kVsTimerAdd.addr || kMailTimers.addr + 46 + arm2 != kVsTimerAdd.addr ||
        kMailTimerDispatch.addr + kMailTimerDispatch.len + je_tick != kMailTickArgs.addr ||
        kMailTickArgs.addr + kMailTickArgs.len != kMailTickCall.addr ||
        kMailTickCall.addr + kMailTickCall.len != kMailTickLeave.addr ||
        kMailMinuteCall.addr + kMailMinuteCall.len + minute_rel != kMailCheck.addr ||
        kMailTimerDispatch.addr < kConnTimer.addr || character != kMailConnCharacter ||
        recent_mail != kMailConnRecentMail || recent_gift != kMailConnRecentGift) {
        log_printf("mailpoll: the table and wire_mailpoll.h disagree");
        return false;
    }
    const int poll_ms = ini_int(L"mail", L"poll_ms", kMailPollDefaultMs);
    g_every = mail_poll_ticks(poll_ms);
    if (!mail_poll_ms_valid(poll_ms))
        log_printf("mailpoll: WARNING [mail] poll_ms=%d of rc627.ini is outside %d..%d, %u ms used", poll_ms, kMailPollMinMs,
                   kMailPollMaxMs, (unsigned)(g_every * kMailTickMs));
    g_counters = new s4::ConnMap<uint32_t>();
    at_session_end(forget);
    if (!call_replace("mail_poll_fast(0x566E6A)", kMailTickCall.addr, kMailHalfSecond.addr, (void*)hook_half_second, nullptr))
        return false;
    log_printf("mailpoll: mail_poll_fast=1: the session's 500 ms timer 6101 (call 0x566E6A) runs the server's new mail / "
               "gift check 0x566780 every %u ticks = %u ms ([mail] poll_ms; ARBITRARY, 580: only the 60 s timer 6100, "
               "which still runs). The check sends PcUpdateMail / PcUpdateGift only when the newest index changed",
               (unsigned)g_every, (unsigned)(g_every * kMailTickMs));
    return true;
}

}  // namespace

// Switch of this area (development only): mail_poll_fast. Value: [mail] poll_ms.
bool install_mailpoll() {
    bool ok = true;
    if (dev_switch(L"mail_poll_fast")) ok = install_fast_poll() && ok;
    return ok;
}

}  // namespace gs
}  // namespace rc627
