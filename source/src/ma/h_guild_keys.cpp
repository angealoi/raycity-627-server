// rc627ma: the content keys hasNewGuild2010 / hasNewGuild2011 always read as true (round 20, spec
// ..\..\..\specs-20261125\native-round20-ma-guild-keys.md).
//
// Why: the MessengerAgent fills a guild's skill table (guild +204, what PcUpdateGuildSkill sends) only while the
// guild instance is loaded (0x490D60), and only when `hasNewGuild2010` reads true at that moment; the oil skill needs
// `hasNewGuild2011` the same way. The keys come from the CenterServer: PcUpdateContentsSetting right after
// PrCenterHello and again whenever GetContentRelease's result changes. All seven servers start within the same
// second, and the CenterServer reads GetContentRelease on its own 1 s configuration thread, so the map it sends with
// the hello is still empty (an 8 byte packet in the start-up statistics of every run since 2026-11-25 06:32). The
// MessengerAgent then runs its guild system start (0x49F800 -> 0x4A2BF0) and loads every zone owner's guild without
// the keys. The real map arrives later, but nothing reloads an instance that is already in the cache: the guild
// keeps an empty skill table until the server stops, PcUpdateGuildSkill goes out empty and the 627 client shows
// every guild skill as "not acquired".
//
// What: the reader of the content map, 0x473F50, is detoured. For these two keys it answers true whatever the map
// holds; any other key gets the server's own answer. The MessengerAgent asks for no other key (nine call sites, all
// listed in hook_table_ma.h), so nothing else changes, and a 627 server has both features on by definition.
// The original reader still runs (with a fallback of 0), so the log shows what the map holds (the first reads at
// start-up: 0) and the moment the map itself starts answering true.
// The handler of PcUpdateContentsSetting (0x473340) is detoured for logging only: number of entries of each packet.
// Switches: [features] guild_keys_forced, content_setting_log (default on). Not run against a live client yet.
#include "../common/log.h"
#include "guild_keys.h"
#include "ma.h"

namespace rc627 {
namespace ma {
namespace {

// thiscall(map, key, fallback) ret 8; `key` points at the server's string object, whose first member is the text
typedef char(__fastcall* FlagFn)(void* map, void* edx, const wchar_t* const* key, const char* fallback);
typedef int(__fastcall* ContentFn)(void* self, void* edx, void* packet);  // (ecx unused, packet) ret 4
FlagFn g_original_flag = nullptr;
ContentFn g_original_content = nullptr;

volatile LONG g_forced_count[2] = {0, 0}, g_map_true[2] = {0, 0}, g_content_count = 0;

// PcUpdateContentsSetting: map object at +14h (the same class as the store's map); STLport tree, node count at +10h
const size_t kPacketMap = 0x14, kMapNodeCount = 0x10;

char __fastcall hook_flag(void* map, void*, const wchar_t* const* key, const char* fallback) {
    const int which = key ? forced_content_key(*key) : 0;
    if (!which) return g_original_flag(map, nullptr, key, fallback);
    // what the map holds, whatever fallback the caller brought (the answer is true either way)
    const char absent = 0;
    const char stored = g_original_flag(map, nullptr, key, &absent);
    const wchar_t* const name = which == 1 ? kKeyGuild2010 : kKeyGuild2011;
    if (stored) {
        if (InterlockedExchange(&g_map_true[which - 1], 1) == 0)
            log_printf("guild_keys: the content map itself answers true for %ls from now on (%ld reads were forced before)",
                       name, g_forced_count[which - 1]);
        return 1;
    }
    LONG n;
    if (agent::should_log(&g_forced_count[which - 1], &n))
        log_printf("guild_keys: #%ld %ls read as true (the content map answered 0)", n, name);
    return 1;
}

int map_answer(const wchar_t* name) {
    const char fallback = 0;
    const FlagFn reader = g_original_flag ? g_original_flag : (FlagFn)kContentFlag.addr;
    return reader((void*)(kContentStore + kContentMapOffset), nullptr, &name, &fallback) ? 1 : 0;
}

int __fastcall hook_content(void* self, void*, void* packet) {
    // read before the call: the handler releases the packet
    const uint32_t entries = packet ? *(const uint32_t*)((const uint8_t*)packet + kPacketMap + kMapNodeCount) : 0;
    const int result = g_original_content(self, nullptr, packet);
    LONG n;
    if (agent::should_log(&g_content_count, &n))
        log_printf("content: PcUpdateContentsSetting #%ld with %u entries; the map now answers hasNewGuild2010=%d "
                   "hasNewGuild2011=%d",
                   n, entries, map_answer(kKeyGuild2010), map_answer(kKeyGuild2011));
    return result;
}

}  // namespace

bool install_guild_keys(bool forced, bool content_log) {
    static const agent::Site* const kCalls[] = {&kContentFlagCall1, &kContentFlagCall2, &kContentFlagCall3,
                                                &kContentFlagCall4, &kContentFlagCall5, &kContentFlagCall6,
                                                &kContentFlagCall7, &kContentFlagCall8, &kContentFlagCall9};
    // the reader: prologue, the find it does, ret 8; the map it is always called with; the two keys of the EXE
    bool ok = agent::expect(kContentFlag);
    ok = agent::expect(kContentFlagFind) && ok;
    ok = agent::expect(kContentFlagEnd) && ok;
    ok = agent::expect(kContentStoreMap) && ok;
    for (const agent::Site* call : kCalls) ok = agent::expect(*call) && ok;
    ok = agent::expect(kContentKey2010) && ok;
    ok = agent::expect(kContentKey2011) && ok;
    if (ok && (wcscmp((const wchar_t*)kContentKey2010.addr, kKeyGuild2010) ||
               wcscmp((const wchar_t*)kContentKey2011.addr, kKeyGuild2011))) {
        log_printf("guild_keys: the key strings of the EXE are not the two keys of guild_keys.h");
        ok = false;
    }
    // the handler: prologue, the store it fills, ret 4, its registration
    ok = agent::expect(kContentHandler) && ok;
    ok = agent::expect(kContentHandlerStore) && ok;
    ok = agent::expect(kContentHandlerEnd) && ok;
    ok = agent::expect(kContentHandlerRegistration) && ok;
    if (!ok) return false;
    if (forced) {
        if (!agent::detour(kContentFlag, (FlagFn)hook_flag, &g_original_flag)) return false;
        log_printf("guild_keys: content flag reader 0x%X detoured, hasNewGuild2010 and hasNewGuild2011 always read as "
                   "true (9 call sites, no other key is read)",
                   (unsigned)kContentFlag.addr);
    }
    if (content_log) {
        if (!agent::detour(kContentHandler, (ContentFn)hook_content, &g_original_content)) return false;
        log_printf("content: PcUpdateContentsSetting handler 0x%X detoured (log only)", (unsigned)kContentHandler.addr);
    }
    return true;
}

}  // namespace ma
}  // namespace rc627
