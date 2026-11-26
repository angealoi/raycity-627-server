// rc627gs area "skillparam": the display parameter rows of the legend skills 707 / 708 (Win32-free, unit tested in
// tests\gs_tests_skillparam.cpp).
//
// The skill definition loader 0x704550 gives every skill of cache 11 a list of parameter rows
//   { u8 index, u8 has_format, wstr key, wstr label, wstr format }
// (the client shows "label: <instance parameter `key`> format" in the skill window). The rows come from a table that
// is hard coded in the EXE for the skills 701..706 only; SkillParamText.xml replaces five LABEL texts of the first
// rows (ItemID, ItemCount, Power, SPRecover, qty) and adds no row. So no file can give 707 / 708 their rows.
// The rows below are the ones the 627 KR client cache holds for 707 / 708 (data11.a.sub.csv, parents data11.a#68
// and #69, in analysis-v2\20-client627\data-cache\cache-rows): 707 = the rows of 702, 708 = the rows of 703.
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

struct SkillParamRow {
    uint16_t skill;
    uint8_t index;       // b0 of the cache row
    uint8_t has_format;  // b1
    const wchar_t* key;
    const wchar_t* label;
    const wchar_t* format;
};

const SkillParamRow kKrLegendSkillParams[] = {
    {707, 0, 0, L"LegendSkill.ItemID", L"#sb(stSkill701Param1)", L""},
    {707, 1, 1, L"LegendSkill.ItemCount", L"#sb(stSkill701Param2)", L"#sb(wrNumberOf)"},
    {707, 3, 1, L"Trans.SPRecover", L"#sb(stSkill701Param4)", L"%d"},
    {708, 0, 0, L"LegendSkill.ItemID", L"#sb(stSkill701Param1)", L""},
    {708, 1, 1, L"LegendSkill.ItemCount", L"#sb(stSkill701Param2)", L"#sb(wrNumberOf)"},
    {708, 2, 1, L"AirDash.Power", L"#sb(stSkill703Param3)", L"%.1lf"},
    {708, 3, 1, L"AirDash.TransTime", L"#sb(stSkill703Param4)", L"#sb(stSkill703Param4Unit)"},
};
const int kKrLegendSkillParamCount = (int)(sizeof(kKrLegendSkillParams) / sizeof(kKrLegendSkillParams[0]));

#pragma pack(push, 4)
// The 16 bytes the EXE keeps per row (table 0x96CCC4 + 20 * n, vector element copied by 0x4A99A0).
struct SkillParamEntry {
    uint8_t index;
    uint8_t has_format;
    uint8_t pad[2];
    void* key;     // the server's wide string (one pointer)
    void* label;
    void* format;
};
#pragma pack(pop)

struct SkillParamFns {
    void* (*find)(void* map, const uint16_t* skill);            // the node, or `map` when the skill is absent
    void (*push)(void* row_vector, const SkillParamEntry* row);  // copies the row
    void (*make_string)(void** out, const wchar_t* text);
    void (*free_string)(void** s);
};

const int kSkillNodeRows = 0x28;  // skill map node -> its row vector

// Files the rows of `rows` under their skills. A skill that the definition procedure did not return is skipped
// (`*missing` counts its rows). Returns the number of rows filed.
inline int add_skill_param_rows(void* map, const SkillParamRow* rows, int count, const SkillParamFns& fns,
                                int* missing) {
    int added = 0, skipped = 0;
    for (int i = 0; i < count; i++) {
        const uint16_t id = rows[i].skill;
        void* node = fns.find(map, &id);
        if (!node || node == map) {
            skipped++;
            continue;
        }
        SkillParamEntry e = {};
        e.index = rows[i].index;
        e.has_format = rows[i].has_format;
        fns.make_string(&e.key, rows[i].key);
        fns.make_string(&e.label, rows[i].label);
        fns.make_string(&e.format, rows[i].format);
        fns.push((uint8_t*)node + kSkillNodeRows, &e);
        fns.free_string(&e.format);
        fns.free_string(&e.label);
        fns.free_string(&e.key);
        added++;
    }
    if (missing) *missing = skipped;
    return added;
}

// ---- using the skills (PqUseSkill handler 0x655290) --------------------------------------------------------------------
// The handler's branch on the skill id knows 501..510 and 701..706; everything else is answered PrUseSkill result 1.
// 707 / 708 take the branch of the skill whose rows the KR cache gives them: 707 = 702 ("invisible"), 708 = 703
// ("air spin"); 702..704 share one branch (the request's block +16 is zeroed, the skill is applied to the user only).
// The id in the request, in PrUseSkill and in PcUpdateSkillExecuting stays 707 / 708.
const uint32_t kSkillUseSwitchBase = 501;
inline uint32_t legend_use_branch(uint32_t skill) {
    if (skill == 707) return 702;
    if (skill == 708) return 703;
    return skill;
}

}  // namespace gs
}  // namespace rc627
