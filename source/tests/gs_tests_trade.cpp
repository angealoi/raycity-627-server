// Area "trade": the 627 trailing u32 of PqTrade / PqTradeConfirmState, the open key (feature 16), and the bytes of
// the original EXE that fix the calling conventions and patch sites h_trade.cpp relies on.
#include <cwchar>
#include <set>
#include <string>

#include "../src/gs/hook_table_trade.h"
#include "../src/gs/wire_trade.h"
#include "gs_test.h"

using namespace rc627::gs;
namespace codec = rc627::codec;

namespace {

// the::RawBufferSSP as the readers use it: vtable +8 u8, +12 u16, +16 u32 (thiscall(destination*)), +4 cursor, +8 end.
// Like the server's, the fixed width readers do not look at `end`.
struct TradeReader { void** vt; uint8_t* cursor; uint8_t* end; };
void* __fastcall trd8(TradeReader* r, void*, void* d) { memcpy(d, r->cursor, 1); r->cursor += 1; return d; }
void* __fastcall trd16(TradeReader* r, void*, void* d) { memcpy(d, r->cursor, 2); r->cursor += 2; return d; }
void* __fastcall trd32(TradeReader* r, void*, void* d) { memcpy(d, r->cursor, 4); r->cursor += 4; return d; }
void* g_trade_rvt[5] = {nullptr, nullptr, (void*)trd8, (void*)trd16, (void*)trd32};

uint32_t test_key(uint32_t trade) { return codec::trade_open_key(0x1122334455667788ull, 0x99AABBCCDDEEFF00ull, trade); }

bool exe_is(uint32_t va, const uint8_t* want, size_t n) {
    std::vector<uint8_t> b;
    return rc627_test_exe_bytes(va, n, b) && memcmp(b.data(), want, n) == 0;
}
#define EXE_IS(va, ...)                                    \
    do {                                                   \
        static const uint8_t want_[] = {__VA_ARGS__};      \
        CHECK(exe_is(va, want_, sizeof(want_)));           \
    } while (0)

}  // namespace

RC627_TEST(trade_request_tail) {
    // PqTrade 627: u32 target, u8 action, u32 reason, u32 (unset). The 580 reader takes 9 bytes.
    std::vector<uint8_t> body = seq(9, 1);
    u32le(body, 0xCAFEF00D);
    uint8_t padded[32];
    memset(padded, 0xEE, sizeof(padded));  // what lies behind the body must never be read
    memcpy(padded, body.data(), body.size());
    {
        TradeReader rd = {g_trade_rvt, padded, padded + 13};
        FakeSerializer ser = {{}, &rd};
        TradeTail tail;
        int r = trade_read_with_tail(&ser, &tail, [&]() { rd.cursor += 9; return 41; });
        CHECK(r == 41 && tail.present && tail.value == 0xCAFEF00D && rd.cursor == rd.end);
    }
    {   // 580 shaped body: nothing is read behind it, the reader's position stays
        TradeReader rd = {g_trade_rvt, padded, padded + 9};
        FakeSerializer ser = {{}, &rd};
        TradeTail tail;
        trade_read_with_tail(&ser, &tail, [&]() { rd.cursor += 9; return 0; });
        CHECK(!tail.present && tail.value == 0 && rd.cursor == rd.end);
    }
    {   // fewer than 4 bytes left: not read (the transport then reports the length mismatch)
        TradeReader rd = {g_trade_rvt, padded, padded + 12};
        FakeSerializer ser = {{}, &rd};
        TradeTail tail;
        trade_read_with_tail(&ser, &tail, [&]() { rd.cursor += 9; return 0; });
        CHECK(!tail.present && rd.cursor == padded + 9);
    }
    {   // the 580 reader ran past the end (short body): nothing more is read
        TradeReader rd = {g_trade_rvt, padded, padded + 5};
        FakeSerializer ser = {{}, &rd};
        TradeTail tail;
        trade_read_with_tail(&ser, &tail, [&]() { rd.cursor += 9; return 0; });
        CHECK(!tail.present && rd.cursor == padded + 9);
    }
    {   // PqTradeConfirmState 627: u8, u32, wstr(u32 units + 2 * units), u32 openKey; null report pointer
        std::vector<uint8_t> confirm = {1};
        u32le(confirm, 7);
        u32le(confirm, 32);
        for (int i = 0; i < 64; i++) confirm.push_back((uint8_t)('a' + i % 6));
        u32le(confirm, 123456789);
        TradeReader rd = {g_trade_rvt, confirm.data(), confirm.data() + confirm.size()};
        FakeSerializer ser = {{}, &rd};
        trade_read_with_tail(&ser, nullptr, [&]() { rd.cursor += 1 + 4 + 4 + 64; return 0; });
        CHECK(rd.cursor == rd.end);
    }
}

RC627_TEST(trade_open_key_rule) {
    // 1..0x7FFFFFFF, one value per trade id, repeatable, different under another secret
    std::set<uint32_t> seen;
    bool in_range = true, repeatable = true;
    for (uint32_t id = 0; id < 20000; id++) {
        const uint32_t k = test_key(id);
        if (k < 1 || k > codec::kTradeOpenKeyMax) in_range = false;
        if (k != test_key(id)) repeatable = false;
        seen.insert(k);
    }
    CHECK(in_range && repeatable);
    CHECK(seen.size() >= 19990);  // 31 bit values: a handful of collisions among 20000 at most
    CHECK(test_key(0xFFFFFFFFu) >= 1 && test_key(0xFFFFFFFFu) <= codec::kTradeOpenKeyMax);
    int same = 0;
    for (uint32_t id = 1; id <= 1000; id++)
        if (codec::trade_open_key(1, 2, id) == codec::trade_open_key(1, 3, id) ||
            codec::trade_open_key(1, 2, id) == codec::trade_open_key(2, 2, id)) same++;
    CHECK(same <= 1);
    // neighbouring ids do not give neighbouring keys
    int close = 0;
    for (uint32_t id = 1; id <= 1000; id++) {
        const int64_t d = (int64_t)test_key(id) - (int64_t)test_key(id + 1);
        if (d > -1000 && d < 1000) close++;
    }
    CHECK(close <= 1);
}

RC627_TEST(trade_open_packet_and_confirm_agree) {
    // PcTradeOpen object (0x24 bytes): +20 trade id, +32 open key
    uint8_t open_a[0x24], open_b[0x24];
    memset(open_a, 0xEE, sizeof(open_a));
    memset(open_b, 0xEE, sizeof(open_b));
    const uint32_t trade = 4711, zero = 0;
    memcpy(open_a + 20, &trade, 4);
    memcpy(open_b + 20, &trade, 4);
    memcpy(open_a + 32, &zero, 4);  // what 0x709FE0 stores
    memcpy(open_b + 32, &zero, 4);
    const uint32_t ka = stamp_trade_open(open_a, test_key);
    const uint32_t kb = stamp_trade_open(open_b, test_key);
    uint32_t stored;
    memcpy(&stored, open_a + 32, 4);
    CHECK(ka == kb && ka == test_key(trade) && stored == ka && ka != 0);
    CHECK(open_a[19] == 0xEE && open_a[24] == 0xEE && open_a[31] == 0xEE);  // nothing else touched
    CHECK(stamp_trade_open(open_a, test_key) == ka);                        // serialising twice changes nothing

    // the connection of either participant: +0xE98 = trade id; the handler passes the address of +0xF78
    std::vector<uint8_t> conn(0x1200, 0xEE);
    memcpy(conn.data() + kConnTradeId, &trade, 4);
    TradeConfirm c = trade_confirm_key(conn.data() + kConnTradeNonce, test_key);
    CHECK(c.trade == trade && c.key == ka);
    // another trade: another key; no trade: key 0, which is never issued
    const uint32_t other = 4712;
    memcpy(conn.data() + kConnTradeId, &other, 4);
    CHECK(trade_confirm_key(conn.data() + kConnTradeNonce, test_key).key != ka);
    memcpy(conn.data() + kConnTradeId, &zero, 4);
    c = trade_confirm_key(conn.data() + kConnTradeNonce, test_key);
    CHECK(c.trade == 0 && c.key == 0);
    static_assert(kConnTradeId == 934 * 4 && kConnTradeNonce == 990 * 4, "this[934] / this[990]");
}

RC627_TEST(trade_confirm_text) {
    CHECK(codec::trade_confirm_plain(1, 7, 11204, 1234567) == "1|7|ReiCty!GoGo|11204.1234567");
    CHECK(codec::trade_confirm_plain(0, 0, 1, 0x7FFFFFFF) == "0|0|ReiCty!GoGo|1.2147483647");
    // the wide format handed to the server's formatter gives the same text
    wchar_t wide[96];
    swprintf(wide, 96, kTradeConfirmFormat, 1, 7, 11204, 1234567);
    const std::string narrow = codec::trade_confirm_plain(1, 7, 11204, 1234567);
    CHECK(wcslen(wide) == narrow.size());
    for (size_t i = 0; i < narrow.size() && wide[i]; i++) CHECK(wide[i] == (wchar_t)narrow[i]);
    // and it is the 580 text (0x8F2B88, checked by the table) plus ".%d"
    CHECK(std::wstring(kTradeConfirmFormat) == std::wstring(L"%d|%d|ReiCty!GoGo|%d") + L".%d");
}

RC627_TEST(trade_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, trade EXE byte test skipped\n"); return; }
    // ---- vtable slots: [0] destructor, [1] read, [2] write
    EXE_IS(0x8D978C, 0x20, 0x49, 0x43, 0x00, 0xF0, 0x72, 0x44, 0x00, 0x60, 0x7E, 0x43, 0x00);  // PqTrade
    EXE_IS(0x8D9920, 0x80, 0x81, 0x43, 0x00, 0x10, 0xD1, 0x44, 0x00, 0x80, 0xD1, 0x44, 0x00);  // PqTradeConfirmState
    EXE_IS(0x8D98CC, 0x10, 0x83, 0x44, 0x00, 0xD0, 0x43, 0x41, 0x00, 0x60, 0x17, 0x4E, 0x00);  // PqTradeMoney
    EXE_IS(0x8D9874, 0xF0, 0x84, 0x43, 0x00, 0x50, 0x83, 0x43, 0x00, 0x20, 0x84, 0x43, 0x00);  // PqTradeMoveToTradeInventory
    EXE_IS(0x8D98F4, 0x20, 0x49, 0x43, 0x00, 0x40, 0x89, 0x43, 0x00, 0xE0, 0x89, 0x43, 0x00);  // PcTradeMoney
    EXE_IS(0x8D98A4, 0xC0, 0x87, 0x43, 0x00, 0xF0, 0x85, 0x43, 0x00, 0xD0, 0x86, 0x43, 0x00);  // PcTradeInventoryChange
    EXE_IS(0x8D97F0, 0x80, 0x81, 0x43, 0x00, 0x60, 0x80, 0x43, 0x00, 0xE0, 0x80, 0x43, 0x00);  // PcTradeOpen
    // ---- readers are thiscall with one stack argument: mov esp,ebp / pop ebp / ret 4
    EXE_IS(0x447351, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);  // 0x4472F0 (PqTrade)
    EXE_IS(0x44D169, 0x83, 0xC4, 0x08, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);  // 0x44D110 after its wstr read
    // 0x415330, whole: base read, then u32 into this+14h through the stream's vtable +10h, ret 4
    EXE_IS(0x415330, 0x55, 0x8B, 0xEC, 0x51, 0x89, 0x4D, 0xFC, 0x8B, 0x45, 0x08, 0x50, 0x8B, 0x4D, 0xFC, 0xE8, 0x7D, 0xEB,
           0x31, 0x00, 0x8B, 0x4D, 0xFC, 0x83, 0xC1, 0x14, 0x51, 0x8B, 0x55, 0x08, 0x8B, 0x42, 0x10, 0x8B, 0x4D, 0x08,
           0x8B, 0x49, 0x10, 0x8B, 0x10, 0x8B, 0x42, 0x10, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);
    // PqTradeMoney's 580 reader 0x4143D0 reads the same u32 into +14h and then the wstr into +18h
    EXE_IS(0x4143E5, 0x8B, 0x4D, 0x90, 0x83, 0xC1, 0x14, 0x51);
    EXE_IS(0x4143FF, 0x8B, 0x4D, 0x90, 0x83, 0xC1, 0x18, 0x51, 0x8B, 0x55, 0x08, 0x52, 0xE8, 0x31, 0xE1, 0xFE, 0xFF);
    // Move reader 0x438350, its end: u8 into +2Ch, then push ecx(+30h) / push edx / call 0x402540 / add esp,8 / ret 4
    EXE_IS(0x4383F9, 0xFF, 0xD0, 0x8B, 0x8D, 0x6C, 0xFF, 0xFF, 0xFF, 0x83, 0xC1, 0x30, 0x51, 0x8B, 0x55, 0xDC, 0x52, 0xE8,
           0x32, 0xA1, 0xFC, 0xFF, 0x83, 0xC4, 0x08, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);
    static_assert(0x438409 + 5 + (int32_t)0xFFFCA132 == 0x402540, "wstr read call target");
    // 0x402540 is cdecl and returns its first argument: mov eax,[ebp+8] / mov esp,ebp / pop ebp / ret
    EXE_IS(0x40262F, 0x8B, 0x45, 0x08, 0x8B, 0xE5, 0x5D, 0xC3);
    // ---- nonce writes: push eax (value) ... mov eax,[edx+24h] / call eax / mov esp,ebp / pop ebp / ret 4
    EXE_IS(0x438A7E, 0x8B, 0x45, 0xEC, 0x50, 0x8B, 0x4D, 0x08, 0x8B, 0x51, 0x10, 0x8B, 0x45, 0x08, 0x8B, 0x48, 0x10, 0x8B,
           0x12, 0x8B, 0x42, 0x24, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);
    EXE_IS(0x4387A0, 0x8B, 0x45, 0xDC, 0x50, 0x8B, 0x4D, 0x08, 0x8B, 0x51, 0x10, 0x8B, 0x45, 0x08, 0x8B, 0x48, 0x10, 0x8B,
           0x12, 0x8B, 0x42, 0x24, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);
    // the values written last are the nonce fields: PcTradeMoney +24h, PcTradeInventoryChange +2Ch
    EXE_IS(0x438A75, 0x8B, 0x4D, 0xE8, 0x8B, 0x51, 0x24);
    EXE_IS(0x438797, 0x8B, 0x4D, 0xD8, 0x8B, 0x51, 0x2C);
    // ---- hash branches: je +36h leads to the "hash equal" code
    CHECK(kTradeMoveHashBranch.addr + 6 == 0x598B5C && kTradeMoneyHashBranch.addr + 6 == 0x598D1D);
    // the "differs" side of both: push 0 / push 65h (101) ... call 0x70BBE0
    EXE_IS(0x598B5E, 0x6A, 0x00, 0x6A, 0x65);
    EXE_IS(0x598D1F, 0x6A, 0x00, 0x6A, 0x65);
    // ---- ConfirmState 0x598DC0: the whole argument sequence of the format call
    EXE_IS(0x598E04,
           0x8B, 0x45, 0xA8,                    // mov eax,[ebp-58h]        connection
           0x8B, 0x88, 0x78, 0x0F, 0x00, 0x00,  // mov ecx,[eax+0F78h]      -> lea
           0x89, 0x4D, 0xE0, 0x8B, 0x55, 0xE0,  // mov [ebp-20h],ecx / mov edx,[ebp-20h]
           0x52,                                // push edx                 6th argument
           0x8B, 0x45, 0xA8, 0x8B, 0x88, 0xA4, 0x0A, 0x00, 0x00, 0x51,  // push [connection+0AA4h]  character id
           0x8B, 0x55, 0xFC, 0x8B, 0x42, 0x18, 0x50,                    // push [packet+18h]        seq
           0x8B, 0x4D, 0xFC, 0x0F, 0xB6, 0x51, 0x14, 0x52,              // push byte [packet+14h]   state
           0x68, 0x88, 0x2B, 0x8F, 0x00,                                // push 0x8F2B88            format
           0x8D, 0x45, 0xF8, 0x50,                                      // push &string
           0xE8, 0xA5, 0xA3, 0x1A, 0x00,                                // call 0x7431E0
           0x83, 0xC4, 0x18);                                           // add esp,18h (6 arguments)
    CHECK(0x598E36 + 5 + 0x1AA3A5 == (int)kTradeFormat.addr);
    CHECK(kTradeConfirmFormat580.addr == 0x8F2B88);
    // the whole 580 format: "%d|%d|ReiCty!GoGo|%d" + terminator
    {
        std::vector<uint8_t> b;
        CHECK(rc627_test_exe_bytes(0x8F2B88, 42, b));
        static const char text[] = "%d|%d|ReiCty!GoGo|%d";
        bool same = b.size() == 42;
        for (size_t i = 0; same && i < 21; i++) same = b[2 * i] == (uint8_t)text[i] && b[2 * i + 1] == 0;
        CHECK(same);
    }
    // the mismatch branch is still the server's own: je over push 0 / push 65h
    EXE_IS(0x598EF7, 0x0F, 0xB6, 0x55, 0xF7, 0x85, 0xD2, 0x74, 0x36, 0x6A, 0x00, 0x6A, 0x65);
    // the handler compares with packet +1Ch (the hash string): mov ecx,[ebp-4] / mov edx,[ecx+1Ch]
    EXE_IS(0x598E7B, 0x8B, 0x4D, 0xFC, 0x8B, 0x51, 0x1C);
    // ---- PcTradeOpen writer 0x4380E0: +14h, +18h, string +1Ch, then +20h (open key); ret 4
    EXE_IS(0x438135, 0x8B, 0x4D, 0xD8, 0x8B, 0x51, 0x20, 0x89, 0x55, 0xDC);
    EXE_IS(0x438168, 0x8B, 0x42, 0x24, 0xFF, 0xD0, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00);
}
