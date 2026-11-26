// Area "skillparam": the rows of the legend skills 707 / 708 and the bytes of the original EXE the hook relies on.
#include <map>
#include <string>

#include "../src/gs/hook_table_cash.h"
#include "../src/gs/hook_table_skillparam.h"
#include "../src/gs/wire_skillparam.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
struct FakeRow { uint8_t index, has_format; std::wstring key, label, format; };
struct FakeNode { uint8_t head[kSkillNodeRows]; std::vector<FakeRow> rows; };
std::map<uint16_t, FakeNode> g_skills;
int g_strings_alive = 0;
char g_map_tag;

void* fake_find(void* map, const uint16_t* id) {
    auto it = g_skills.find(*id);
    return it == g_skills.end() ? map : (void*)&it->second;
}
void fake_push(void* vec, const SkillParamEntry* row) {
    auto* rows = (std::vector<FakeRow>*)vec;
    rows->push_back({row->index, row->has_format, *(std::wstring*)row->key, *(std::wstring*)row->label,
                     *(std::wstring*)row->format});
}
void fake_make(void** out, const wchar_t* text) { *out = new std::wstring(text); g_strings_alive++; }
void fake_free(void** s) { delete (std::wstring*)*s; *s = nullptr; g_strings_alive--; }
}  // namespace

RC627_TEST(skillparam_rows) {
    CHECK(sizeof(SkillParamEntry) == 16);
    CHECK(offsetof(FakeNode, rows) == (size_t)kSkillNodeRows);
    const SkillParamFns fns = {fake_find, fake_push, fake_make, fake_free};
    g_skills.clear();
    g_skills[706];
    g_skills[707];
    g_skills[708];
    int missing = -1;
    CHECK(add_skill_param_rows(&g_map_tag, kKrLegendSkillParams, kKrLegendSkillParamCount, fns, &missing) == 7);
    CHECK(missing == 0 && g_strings_alive == 0);
    CHECK(g_skills[706].rows.empty());
    // KR cache 11: 707 has the three rows of 702, 708 the four rows of 703
    const std::vector<FakeRow>& a = g_skills[707].rows;
    const std::vector<FakeRow>& b = g_skills[708].rows;
    CHECK(a.size() == 3 && b.size() == 4);
    if (a.size() == 3 && b.size() == 4) {
        CHECK(a[0].index == 0 && a[0].has_format == 0 && a[0].key == L"LegendSkill.ItemID" && a[0].format.empty());
        CHECK(a[1].index == 1 && a[1].has_format == 1 && a[1].key == L"LegendSkill.ItemCount" &&
              a[1].format == L"#sb(wrNumberOf)");
        CHECK(a[2].index == 3 && a[2].key == L"Trans.SPRecover" && a[2].label == L"#sb(stSkill701Param4)" &&
              a[2].format == L"%d");
        CHECK(b[2].index == 2 && b[2].key == L"AirDash.Power" && b[2].label == L"#sb(stSkill703Param3)" &&
              b[2].format == L"%.1lf");
        CHECK(b[3].index == 3 && b[3].key == L"AirDash.TransTime" && b[3].format == L"#sb(stSkill703Param4Unit)");
    }
    // a skill the database does not return: its rows are skipped, the others still filed
    g_skills.clear();
    g_skills[708];
    CHECK(add_skill_param_rows(&g_map_tag, kKrLegendSkillParams, kKrLegendSkillParamCount, fns, &missing) == 4);
    CHECK(missing == 3 && g_strings_alive == 0 && g_skills[708].rows.size() == 4);
}

RC627_TEST(skillparam_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, skillparam EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kSkillCacheBuildCall, &kSkillCacheBuild, &kSkillRowLoop, &kSkillRowPushArg, &kSkillMapFind,
                           &kSkillRowPush, &kWideStringCtor, &kWideStringDtor};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    CHECK(exe_ret(0x707E4F, 12));  // cache builder: three stack arguments
    CHECK(exe_ret(0x661B04, 4));   // map find
    CHECK(exe_ret(0x4A9613, 4));   // row push
    CHECK(exe_ret(0x462EA1, 4));   // wide string from text
    CHECK(exe_ret(0x41DA5E, 0));   // wide string destructor
    // the caller pushes exactly three arguments before the replaced call: push 0Bh, push edx, push eax
    static const uint8_t push_kind[] = {0x6A, 0x0B};
    static const uint8_t push_edx[] = {0x52};
    static const uint8_t push_eax[] = {0x50};
    CHECK(exe_is(0x70583E, push_kind) && exe_is(0x705849, push_edx) && exe_is(0x705853, push_eax));
    // the hard coded table: first id 701 is written at run time; the 20 byte stride and the row offset +4
    static const uint8_t stride[] = {0x6B, 0xC9, 0x14};  // imul ecx, 14h
    CHECK(exe_is(0x70577E, stride));
    static const uint8_t row_off[] = {0x81, 0xC1, 0xC4, 0xCC, 0x96, 0x00};  // add ecx, offset 0x96CCC4
    CHECK(exe_is(0x705824, row_off));
    // the vector element is 16 bytes: `add edx, 10h` in the push
    static const uint8_t elem[] = {0x83, 0xC2, 0x10};
    CHECK(exe_is(0x4A95DA, elem));
}
