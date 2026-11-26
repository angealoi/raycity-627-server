// rc627gs area "mailpoll" (round 22): the rules of h_mailpoll.cpp that can be tested without the server
// (tests\gs_tests_mailpoll.cpp). Win32-free.
// Spec: specs-20261125\round29-defects.md section 2.5.
//
// 580 tells a receiver about new mail by polling only: every session has the repeating timer 6100 (60 000 ms), whose
// case in the session timer function 0x566870 ends with a call of 0x566780. That function asks GetRecentIDX for the
// newest mail and gift index of the character and, when one differs from the value kept in the session (+0E34h mail,
// +0E38h gift), stores the new value and sends the list again (0x5723C0 PcUpdateMail, 0x572E00 PcUpdateGift). A new
// mail therefore shows up to a minute late.
// The second repeating timer of a session is 6101 (500 ms). The DLL counts its ticks per session and calls the same
// 0x566780 every `ticks` of them (ARBITRARY rule: 5 seconds by default). Calling it more often is safe because it
// compares and stores before it sends: a second call with the same newest index sends nothing.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

const uint32_t kMailTimerMinute = 6100;      // 17D4h, 60 000 ms: keep-alive ... 0x566780
const uint32_t kMailTimerHalfSecond = 6101;  // 17D5h, 500 ms: 0x664CA0
const uint32_t kMailTimerMinuteMs = 60000, kMailTickMs = 500;

// session fields 0x566780 reads and writes
const size_t kMailConnCharacter = 0xAA4, kMailConnRecentMail = 0xE34, kMailConnRecentGift = 0xE38;

// rc627.ini [mail] poll_ms: how often the newest mail / gift index is asked. ARBITRARY default 5000.
// Below one tick it is one tick; from the server's own minute on the fast check would add nothing, so the value is
// held just under it.
const int kMailPollDefaultMs = 5000;
const int kMailPollMinMs = (int)kMailTickMs, kMailPollMaxMs = (int)(kMailTimerMinuteMs - kMailTickMs);

// The number of 500 ms ticks between two checks for a configured interval (rounded to the nearest tick).
inline uint32_t mail_poll_ticks(int poll_ms) {
    if (poll_ms < kMailPollMinMs) poll_ms = kMailPollMinMs;
    if (poll_ms > kMailPollMaxMs) poll_ms = kMailPollMaxMs;
    return ((uint32_t)poll_ms + kMailTickMs / 2) / kMailTickMs;
}
inline bool mail_poll_ms_valid(int poll_ms) { return poll_ms >= kMailPollMinMs && poll_ms <= kMailPollMaxMs; }

// One 500 ms tick of a session. True on every `every`-th tick; the counter starts again then.
// A session without a character does not count (0x566780 would leave at once): the first check comes a full
// interval after the character was selected, and the selection itself asks once (0x56F88C).
inline bool mail_poll_tick(uint32_t* counter, uint32_t every, bool has_character) {
    if (!has_character) {
        *counter = 0;
        return false;
    }
    if (++*counter < every) return false;
    *counter = 0;
    return true;
}

}  // namespace gs
}  // namespace rc627
