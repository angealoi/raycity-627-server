// rc627gs area "checktitle": the PqCheckTitle body and its list file (Win32-free, unit tested in
// tests\gs_tests_checktitle.cpp). Feature 11.
//
// 627 client (static, read in IDA): PqCheckTitle 0x1D2104A1 is sent BY THE SERVER; reader 0x47395F -> 0x416FDE:
//   u32 count, then count x wstr (u32 n + 2n bytes UTF-16LE, 0x40BCF6).
// Handler 0x5ABEA9 keeps the list and looks for a window with each title; a hit is reported to the server as a
// PcLogging line "HACK title found (byCheckTitleName, ...) - <title>" (the 580 server logs it; it ends the session
// only when the setting KillHack lists it).
// List (ARBITRARY, arbitrary-rules.csv 11-check-title): "Cheat Engine 7.5", "Cheat Engine 7.4"; replaced by the
// <title> elements of CheckTitleList.xml (UTF-16LE with BOM, next to the EXE) when that file exists.
#pragma once
#include <string>
#include <vector>

#include "wire.h"

namespace rc627 {
namespace gs {

typedef std::vector<std::u16string> TitleList;
const size_t kTitleMaxCount = 64;
const size_t kTitleMaxUnits = 128;

inline TitleList default_titles() { return TitleList{u"Cheat Engine 7.5", u"Cheat Engine 7.4"}; }

// Every <title>text</title> of the text, in order; empty titles and titles over the limits are skipped. The five
// predefined XML entities are decoded. Not a general XML parser: the file is a flat list.
inline TitleList parse_title_list(const char16_t* text, size_t units) {
    static const struct { const char16_t* name; char16_t ch; } entities[] = {
        {u"&amp;", u'&'}, {u"&lt;", u'<'}, {u"&gt;", u'>'}, {u"&quot;", u'"'}, {u"&apos;", u'\''}};
    const std::u16string s(text, units);
    const std::u16string open = u"<title>", close = u"</title>";
    TitleList out;
    size_t at = 0;
    while (out.size() < kTitleMaxCount) {
        const size_t a = s.find(open, at);
        if (a == std::u16string::npos) break;
        const size_t b = s.find(close, a + open.size());
        if (b == std::u16string::npos) break;
        std::u16string raw = s.substr(a + open.size(), b - a - open.size()), title;
        for (size_t i = 0; i < raw.size();) {
            bool matched = false;
            for (const auto& e : entities) {
                const std::u16string name(e.name);
                if (raw.compare(i, name.size(), name) == 0) {
                    title += e.ch;
                    i += name.size();
                    matched = true;
                    break;
                }
            }
            if (!matched) title += raw[i++];
        }
        if (!title.empty() && title.size() <= kTitleMaxUnits) out.push_back(title);
        at = b + close.size();
    }
    return out;
}

inline int check_title_write(const TitleList& list, void* serializer) {
    void* w = writer_of(serializer);
    int result = put32(w, (uint32_t)list.size());
    for (const std::u16string& title : list) {
        put32(w, (uint32_t)title.size());
        result = put_bytes(w, title.data(), (int)(title.size() * 2));
    }
    return result;
}

}  // namespace gs
}  // namespace rc627
