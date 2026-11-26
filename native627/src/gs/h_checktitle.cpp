// rc627gs area "checktitle" (stage 4, feature 11): forbidden window titles.
//   check_title   init ring: class PqCheckTitle (0x1D2104A1, GS -> client, made by the DLL).
//                 tick: once per selected character of a connection the list is sent (the first tick after the
//                 character is loaded; the specification's "right after character selection").
// The client's report comes back as PcLogging, which the 580 server already handles (log; KillHack setting).
// The list is built in or read from CheckTitleList.xml next to the EXE (wire_checktitle.h). No EXE code is hooked
// by this area itself: it uses the tick and the class registration. No JS prototype.
#include <cstdio>

#include "../common/log.h"
#include "gs.h"
#include "hook_table_reg.h"
#include "s4.h"
#include "wire_checktitle.h"

namespace rc627 {
namespace gs {
namespace {

const uint32_t kOpCheckTitle = 0x1D2104A1;

DerivedClass* g_class = nullptr;
TitleList* g_titles = nullptr;                // filled in DllMain, read-only afterwards
s4::ConnMap<uint32_t>* g_sent_for = nullptr;  // character id the list was sent for

int __fastcall title_write(void*, void*, void* serializer) { return check_title_write(*g_titles, serializer); }
void* __cdecl title_factory() { return s4::new_packet(g_class, 20); }

bool init_checktitle() {
    g_class = s4::make_class("PqCheckTitle", nullptr, title_write);
    return s4::register_class(g_class, "PqCheckTitle", (void*)title_factory, kOpCheckTitle, nullptr);
}

void on_tick(void* conn, uint64_t) {
    if (g_titles->empty() || !s4::in_game(conn)) return;
    const uint32_t character = s4::character_id(conn);
    const bool due = g_sent_for->with(conn, [&](uint32_t& sent) {
        if (sent == character) return false;
        sent = character;
        return true;
    });
    if (!due) return;
    void* p = title_factory();
    if (!p) return;
    reg::send(conn, p);
    log_printf("check title: %u title(s) sent, network id %u character %u", (unsigned)g_titles->size(),
               (unsigned)s4::network_id(conn), (unsigned)character);
}

void forget(void* conn) {
    if (g_sent_for) g_sent_for->erase(conn);
}

void load_titles() {
    *g_titles = default_titles();
    wchar_t path[MAX_PATH * 2];
    _snwprintf_s(path, _TRUNCATE, L"%lsCheckTitleList.xml", exe_dir());
    FILE* f = _wfopen(path, L"rb");
    if (!f) {
        log_printf("check title: built-in list, %u title(s) (no CheckTitleList.xml)", (unsigned)g_titles->size());
        return;
    }
    std::vector<uint8_t> raw;
    uint8_t chunk[4096];
    for (size_t n; raw.size() < 1024 * 1024 && (n = fread(chunk, 1, sizeof(chunk), f)) > 0;)
        raw.insert(raw.end(), chunk, chunk + n);
    fclose(f);
    if (raw.size() < 2 || raw[0] != 0xFF || raw[1] != 0xFE) {
        log_printf("check title: CheckTitleList.xml is not UTF-16LE with a byte order mark: built-in list kept");
        return;
    }
    std::u16string text((raw.size() - 2) / 2, u'\0');
    memcpy(&text[0], raw.data() + 2, text.size() * 2);
    *g_titles = parse_title_list(text.data(), text.size());
    log_printf("check title: %u title(s) from CheckTitleList.xml", (unsigned)g_titles->size());
}

}  // namespace

// Switch of this area (development only): check_title.
bool install_checktitle() {
    if (!dev_switch(L"check_title")) return true;
    g_titles = new TitleList();
    g_sent_for = new s4::ConnMap<uint32_t>();
    load_titles();
    at_session_end(forget);
    s4::at_tick(on_tick);
    reg::at_init("check_title", init_checktitle);
    return expect(kPacketVtbl);
}

}  // namespace gs
}  // namespace rc627
