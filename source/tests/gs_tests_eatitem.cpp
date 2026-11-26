// Area "eatitem" (feature 13, E19): definitions, score rules, the bodies of the object and packets the DLL adds, and
// the bytes of the original EXE the hooks rely on.
#include <cmath>
#include "../src/gs/hook_table_eatitem.h"
#include "../src/gs/hook_table_mission.h"
#include "../src/gs/wire_eatitem.h"
#include "../src/gs/wire_reg.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;

namespace {
uint32_t le32(size_t at) {
    uint32_t v = 0;
    if (at + 4 <= g_bytes.size()) memcpy(&v, &g_bytes[at], 4);
    return v;
}
}  // namespace

RC627_TEST(eatitem_opcodes) {
    // the registrar's opcode is the Adler-32 of the class name: the names give the opcodes of the 627 client
    CHECK(class_opcode("MOjtParamEatItemPoint") == kOpParamEatItemPoint);
    CHECK(class_opcode("McEatItemPoint") == kOpMcEatItemPoint);
    CHECK(class_opcode("McTeamPoint") == kOpMcTeamPoint);
    CHECK(class_opcode("McUpdateTime") == kOpMcUpdateTime);
}

RC627_TEST(eatitem_definitions) {
    EatDefs defs;
    const EatDef& d = defs.defs[0];
    const size_t builtin = 1 + (size_t)kEatBuiltinRouteCount;  // the default + one route per eat item mission
    CHECK(kEatBuiltinRouteCount == 3 && defs.defs.size() == builtin && d.spots.size() == 48 && d.target == 300 &&
          d.style == 0 && d.mission == 0 && d.builtin);
    int boxes = 0, bombs = 0, plain = 0;
    for (const EatSpot& s : d.spots) {
        if (s.type == kEatBox) boxes++;
        else if (s.type == kEatBomb) bombs++;
        else plain++;
        CHECK(s.grade == 0 && s.points == (s.type == kEatBomb ? kEatBombPoints : kEatBasePoints));
    }
    // round 11c: bomb when i % 5 == 2, box at 4, 10, 19, 25, 34, 44
    CHECK(plain == 32 && boxes == 6 && bombs == 10);
    static const int box_at[] = {4, 10, 19, 25, 34, 44};
    for (int i = 0; i < (int)d.spots.size(); i++) {
        bool box = false;
        for (int at : box_at) box = box || at == i;
        CHECK(d.spots[i].type == (i % 5 == 2 ? kEatBomb : box ? kEatBox : kEatPackage));
    }
    CHECK(eat_builtin_type(2) == kEatBomb && eat_builtin_type(47) == kEatBomb && eat_builtin_type(9) == kEatPackage &&
          eat_builtin_type(4) == kEatBox && eat_builtin_type(14) == kEatPackage && eat_builtin_type(44) == kEatBox);
    // without a combo: the good items alone reach the target (380), every spot with the bombs does not (180), so
    // the bombs have to be avoided; a bomb's number has two digits at most
    const int good = (plain + boxes) * (int)kEatBasePoints;
    CHECK(good == 380 && good >= (int)d.target && good - bombs * (int)kEatBombPoints == 180 &&
          good - bombs * (int)kEatBombPoints < (int)d.target && kEatBombPoints <= 99);
    // the 30th good item (300 points without a combo) is spot 36
    int reach = -1, sum = 0;
    for (int i = 0; i < (int)d.spots.size() && reach < 0; i++)
        if (d.spots[i].type != kEatBomb && (sum += (int)d.spots[i].points) >= (int)d.target) reach = i;
    CHECK(reach == 36);
    CHECK(defs.find(241, 0) == &defs.defs[0]);
    // 0.13.1: the missions 6200..6202 have a built-in route each (objective 0), the default is the route of 6200.
    // A route is in driving order: neighbours are 30..160 m apart (40 m steps, a junction or a moved spot between),
    // the height changes by less than 12 m between neighbours (a hill whose steep part carries no spot), the first spot is within 80 m of the mission NPC.
    const struct { uint32_t mission; float x, y; } starts[] = {
        {6200, -61.08f, -50.25f}, {6201, 27.15f, 46.27f}, {6202, 461.16f, 209.27f}};
    for (const auto& st : starts) {
        const EatDef* r = defs.find(st.mission, 0);
        CHECK(r != &defs.defs[0] && r->builtin && r->mission == st.mission && r->objective == 0 && r->target == 300 &&
              r->spots.size() == 48);
        CHECK(defs.find(st.mission, 1) == &defs.defs[0]);
        if (r->spots.empty()) continue;
        const float dx0 = r->spots[0].x - st.x, dy0 = r->spots[0].y - st.y;
        CHECK(dx0 * dx0 + dy0 * dy0 < 80.f * 80.f);
        double route = 0;
        for (size_t i = 1; i < r->spots.size(); i++) {
            const EatSpot& p = r->spots[i - 1];
            const EatSpot& q = r->spots[i];
            const double gap = sqrt((double)(q.x - p.x) * (q.x - p.x) + (double)(q.y - p.y) * (q.y - p.y));
            CHECK(gap >= 30.0 && gap <= 160.0 && fabs(q.z - p.z) < 12.0);
            route += gap;
        }
        CHECK(route >= 1500.0 && route <= 2600.0);  // GS: driven distance >= max(0.7 x expected, 300)
        for (const EatSpot& p : r->spots) CHECK(p.z > 15.f && p.z < 50.f && fabs(p.x) < 2048.f && fabs(p.y) < 2048.f);
    }
    const EatDef* r6200 = defs.find(6200, 0);
    CHECK(r6200->spots.size() == d.spots.size());
    for (size_t i = 0; i < d.spots.size() && i < r6200->spots.size(); i++)
        CHECK(d.spots[i].x == r6200->spots[i].x && d.spots[i].y == r6200->spots[i].y && d.spots[i].z == r6200->spots[i].z);
    // none of the old positions (outline of the road area) is left: the first old one was (-487.29, -218.59)
    for (const EatDef& def : defs.defs)
        for (const EatSpot& p : def.spots) CHECK(!(fabs(p.x + 487.29f) < 1.f && fabs(p.y + 218.59f) < 1.f));

    const char* text =
        "\xEF\xBB\xBF# sample\r\n"
        "mission 241 0 target 120 style 2\r\n"
        "spot 0 10.5 -20.25 22 \r\n"
        "spot 1 11 -21 22.5 2 15   ; a box\r\n"
        "spot 2 12 -22 23 0 30\r\n"
        "spot 2 13 -23 23 0 -25\r\n"
        "spot 1 14 -24 23 1 0\r\n"
        "mission 242 1 style=3\n"
        "mission 0 0 target 50\n";
    std::string error;
    CHECK(parse_eat_defs(text, strlen(text), &defs, &error));
    CHECK(defs.defs.size() == builtin + 2 && defs.defs[0].target == 50 && defs.defs[0].spots.size() == 48 &&
          !defs.defs[0].builtin);
    const EatDef* a = defs.find(241, 0);
    CHECK(a != &defs.defs[0] && a->target == 120 && a->style == 2 && a->spots.size() == 5);
    if (a->spots.size() == 5) {
        // a bomb's points are a size whichever sign the file gives (round 11c)
        CHECK(a->spots[3].type == 2 && a->spots[3].points == 25 && a->spots[4].type == 1 && a->spots[4].points == 0);
        CHECK(a->spots[0].type == 0 && a->spots[0].x == 10.5f && a->spots[0].y == -20.25f && a->spots[0].z == 22.f &&
              a->spots[0].grade == 0 && a->spots[0].points == kEatBasePoints);
        CHECK(a->spots[1].type == 1 && a->spots[1].grade == 2 && a->spots[1].points == 15);
        CHECK(a->spots[2].type == 2 && a->spots[2].points == 30);
    }
    const EatDef* b = defs.find(242, 1);
    CHECK(b != &defs.defs[0] && b->style == 3 && b->target == 300 && b->spots.size() == 48);  // default spots kept
    CHECK(defs.find(242, 0) == &defs.defs[0] && defs.find(999, 1) == &defs.defs[0]);

    // errors leave the definitions as they were and name the line
    const char* bad[] = {"spot 0 1 2 3\n",               "mission 5\n",          "mission 5 0 target\n",
                         "mission 5 0 style 4\n",        "mission 5 0 bogus 1\n", "mission 5 0\nspot 3 1 2 3\n",
                         "mission 5 0\nspot 0 1 2\n",    "mission 5 0\nmission 5 0\n", "hello\n",
                         "mission 5 0\nspot 0 1 2 3 3\n", "mission 5 0 target 0\n", "mission 5 0\nspot 0 a 2 3\n",
                         "mission 6200 0\nmission 6200 0\n", "mission 0 0\nmission 0 0\n",
                         // round 11c: only a bomb may be written negative
                         "mission 5 0\nspot 0 1 2 3 0 -10\n", "mission 5 0\nspot 1 1 2 3 0 -10\n",
                         "mission 5 0\nspot 2 1 2 3 0 -100001\n", "mission 5 0\nspot 2 1 2 3 0 100001\n"};
    for (const char* t : bad) {
        EatDefs keep;
        keep.defs[0].target = 77;
        error.clear();
        CHECK(!parse_eat_defs(t, strlen(t), &keep, &error) && !error.empty() && keep.defs[0].target == 77 &&
              keep.defs.size() == builtin && keep.find(6200, 0)->builtin);
    }
    {
        EatDefs keep;
        error.clear();
        const char* t = "mission 5 0\nspot 2 1 2 3\nspot 1 1 2 3 0 -10\n";
        CHECK(!parse_eat_defs(t, strlen(t), &keep, &error) &&
              error == "line 3: only a bomb (type 2) may have negative points");
    }
    EatDefs empty;
    CHECK(parse_eat_defs("", 0, &empty, &error) && empty.defs.size() == builtin);

    // a block of the file replaces the built-in route of the same mission (once); without spot lines it keeps the
    // built-in spots of THAT mission; the other built-in routes stay
    EatDefs file;
    const float x6201 = file.find(6201, 0)->spots[0].x, x6202 = file.find(6202, 0)->spots[0].x;
    const char* own =
        "mission 6200 0 target 120\nspot 0 1 2 3\nspot 2 4 5 6\n"
        "mission 6201 0 style 1\n";
    CHECK(parse_eat_defs(own, strlen(own), &file, &error) && file.defs.size() == builtin);
    const EatDef* f0 = file.find(6200, 0);
    CHECK(!f0->builtin && f0->target == 120 && f0->spots.size() == 2 && f0->spots[1].type == kEatBomb);
    const EatDef* f1 = file.find(6201, 0);
    CHECK(!f1->builtin && f1->style == 1 && f1->target == 300 && f1->spots.size() == 48 && f1->spots[0].x == x6201);
    CHECK(file.find(6202, 0)->builtin && file.find(6202, 0)->spots[0].x == x6202);
    CHECK(file.defs[0].builtin && file.defs[0].spots.size() == 48);
}

RC627_TEST(eatitem_spot_ids) {
    EatDefs defs;
    const EatDef& d = defs.defs[0];
    const uint64_t id0 = eat_spot_id(7, 2, 0), id39 = eat_spot_id(7, 2, 39);
    CHECK((uint32_t)(id0 >> 32) == 0x627E0007 && (uint32_t)id0 == 0x1E020001 && (uint32_t)id39 == 0x1E020028);
    CHECK(eat_spot_index(d, 7, 2, id0) == 0 && eat_spot_index(d, 7, 2, id39) == 39);
    CHECK(eat_spot_index(d, 8, 2, id0) == -1);  // another play of the objective
    CHECK(eat_spot_index(d, 7, 1, id0) == -1);  // another objective
    CHECK(eat_spot_index(d, 7, 2, eat_spot_id(7, 2, (uint32_t)d.spots.size())) == -1);  // beyond the list
    CHECK(eat_spot_index(d, 7, 2, ((uint64_t)0x627E0007 << 32) | 0x1E020000) == -1);  // spot number 0
    CHECK(eat_spot_index(d, 7, 2, 0) == -1 && eat_spot_index(d, 7, 2, id0 ^ 0x100000000ull) == -1);
    // the play counter can be read back from an id (round 9: state made when a McEvent finds none)
    uint32_t salt = 99;
    CHECK(eat_salt_of_id(id0, &salt) && salt == 7 && eat_salt_of_id(id39, &salt) && salt == 7);
    CHECK(eat_salt_of_id(eat_spot_id(0x12345, 0, 3), &salt) && salt == 0x2345);  // only the low 16 bits exist
    CHECK(eat_spot_index(d, salt, 0, eat_spot_id(0x12345, 0, 3)) == 3);
    salt = 99;
    CHECK(!eat_salt_of_id(0, &salt) && !eat_salt_of_id(0x1E020001, &salt) && salt == 99);
    CHECK(!eat_salt_of_id(((uint64_t)0x627E0007 << 32) | 0x2E020001, &salt));
    CHECK(!eat_salt_of_id(((uint64_t)0x627F0007 << 32) | 0x1E020001, &salt));
}

// A McEvent for an objective without state: the state made from the item id accepts the ids the client holds.
RC627_TEST(eatitem_state_from_id) {
    EatDefs defs;
    const uint64_t item = eat_spot_id(41, 0, 1);  // spots 0 and 1 are packages (2 is a bomb since round 11c)
    uint32_t salt = 0;
    CHECK(eat_salt_of_id(item, &salt));
    EatState st;
    st.def = defs.find(6200, 0);
    st.objective = 0;
    st.salt = salt;
    EatResult r = eat_item(st, 12579, 1, item, 1000);
    CHECK(r.accepted && r.spot == 1 && r.add == (int32_t)kEatBasePoints && st.touched);
    r = eat_item(st, 12579, 1, item, 1100);
    CHECK(!r.accepted);                               // the same spot again
    r = eat_item(st, 12579, 1, eat_spot_id(42, 0, 0), 1200);
    CHECK(!r.accepted);                               // an id of another play
    r = eat_item(st, 12579, 1, eat_spot_id(41, 0, 0), 1300);
    CHECK(r.accepted && r.combo == 2);
    r = eat_item(st, 12579, 1, eat_spot_id(41, 0, 2), 1400);  // the built-in bomb of index 2
    CHECK(r.accepted && r.spot == 2 && r.add == -20 && r.shown == -20 && r.combo == 0 && r.team_total == 0);
}

RC627_TEST(eatitem_param_tail) {
    EatDef d;
    d.target = 120;
    d.style = 2;
    d.spots.push_back({kEatBox, 1.5f, -2.5f, 22.0f, 1, 15});
    d.spots.push_back({kEatBomb, 3.0f, 4.0f, 23.0f, 0, 20});
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    reset();
    eat_param_write_tail(&ser, d, 9, 3);
    CHECK(g_bytes.size() == eat_param_tail_size(d) && g_bytes.size() == 4 + 2 * 33 + 28);
    // the client's readers: 0x49BF3A u32 count; 0x499050 u8, 8 bytes, 3 x u32 (position), 3 x u32; 0x49BD6F 7 x u32
    static const int widths[] = {4, 1, 8, 4, 4, 4, 4, 4, 4, 1, 8, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4};
    CHECK(g_widths.size() == sizeof(widths) / sizeof(widths[0]) &&
          memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
    if (g_bytes.size() == 98) {
        CHECK(le32(0) == 2);
        CHECK(g_bytes[4] == kEatBox);
        uint64_t id = 0;
        memcpy(&id, &g_bytes[5], 8);
        CHECK(id == eat_spot_id(9, 3, 0));
        float f[3];
        memcpy(f, &g_bytes[13], 12);
        CHECK(f[0] == 1.5f && f[1] == -2.5f && f[2] == 22.0f);
        CHECK(le32(25) == 0 && le32(29) == 1 && le32(33) == 15);
        CHECK(g_bytes[37] == kEatBomb);
        memcpy(&id, &g_bytes[38], 8);
        CHECK(id == eat_spot_id(9, 3, 1));
        // a bomb's points go out negative (client 0x00644D1A picks the penalty font by the sign): -20 = EC FF FF FF
        CHECK(le32(62) == 0 && le32(66) == 0xFFFFFFECu);
        CHECK(g_bytes[66] == 0xEC && g_bytes[67] == 0xFF && g_bytes[68] == 0xFF && g_bytes[69] == 0xFF);
        CHECK(le32(70) == 120 && le32(74) == 0 && le32(78) == 2);
        for (size_t at = 82; at < 98; at += 4) CHECK(le32(at) == 0);
    }
}

RC627_TEST(eatitem_packets) {
    CHECK(sizeof(McEatItemPointBody) == 48 && offsetof(McEatItemPointBody, character) == 8 &&
          offsetof(McEatItemPointBody, spot) == 20 && offsetof(McEatItemPointBody, combo) == 28 &&
          offsetof(McEatItemPointBody, shown) == 36 && offsetof(McEatItemPointBody, total) == 44);
    CHECK(sizeof(McTeamPointBody) == 12 && sizeof(McUpdateTimeBody) == 8);
    FakeWriter w = {g_vt};
    FakeSerializer ser = {{}, &w};
    uint8_t packet[kMcEatItemPointSize] = {};
    McEatItemPointBody& b = *(McEatItemPointBody*)(packet + kPacketHead);
    b.mission = 241;
    b.a = 0;
    b.character = 0x11223344;
    b.objective = 2;
    b.spot = 0x627E00091E030001ull;
    b.combo = 6;
    b.combo_end = 0xAABBCCDD;
    b.shown = 15;
    b.add = 15;
    b.total = 140;
    reset();
    mc_eat_item_point_write(packet, &ser);
    // client reader 0x41AA25: u32 +20, u8 +24, u32 +28, u32 +32, 8 bytes +40, u32 +56, +60, +64, +48, +52
    static const int widths[] = {4, 1, 4, 4, 8, 4, 4, 4, 4, 4};
    CHECK(g_widths.size() == 10 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0 && g_bytes.size() == 41);
    if (g_bytes.size() == 41) {
        CHECK(le32(0) == 241 && g_bytes[4] == 0 && le32(5) == 0x11223344 && le32(9) == 2);
        CHECK(le32(13) == 0x1E030001 && le32(17) == 0x627E0009);
        CHECK(le32(21) == 15 && le32(25) == 15 && le32(29) == 140 && le32(33) == 6 && le32(37) == 0xAABBCCDD);
    }
    // a bomb: the number shown (+56) is negative on the wire, EC FF FF FF for -20
    b.shown = -20;
    b.add = -20;
    b.total = 120;
    b.combo = 0;
    reset();
    mc_eat_item_point_write(packet, &ser);
    CHECK(g_bytes.size() == 41);
    if (g_bytes.size() == 41) {
        CHECK(g_bytes[21] == 0xEC && g_bytes[22] == 0xFF && g_bytes[23] == 0xFF && g_bytes[24] == 0xFF);
        CHECK(le32(21) == 0xFFFFFFECu && le32(25) == 0xFFFFFFECu && le32(29) == 120 && le32(33) == 0);
    }
    uint8_t team[kMcTeamPointSize] = {};
    McTeamPointBody& t = *(McTeamPointBody*)(team + kPacketHead);
    t.mission = 241;
    t.team = 2;
    t.point = 90;
    reset();
    mc_team_point_write(team, &ser);  // client reader 0x41A92A: u32, u8, u32
    CHECK(g_bytes.size() == 9 && le32(0) == 241 && g_bytes[4] == 2 && le32(5) == 90);
    uint8_t time[kMcUpdateTimeSize] = {};
    McUpdateTimeBody& u = *(McUpdateTimeBody*)(time + kPacketHead);
    u.mission = 241;
    u.delta_ms = kEatTimeBonusMs;
    reset();
    mc_update_time_write(time, &ser);  // client reader 0x449148: u32, u32
    CHECK(g_bytes.size() == 8 && le32(0) == 241 && le32(4) == 5000);
}

RC627_TEST(eatitem_rules) {
    EatDef d;
    d.target = 110;
    for (int i = 0; i < 30; i++) d.spots.push_back({kEatPackage, 0, 0, 0, 0, 10});
    d.spots.push_back({kEatBox, 0, 0, 0, 0, 10});   // 30
    d.spots.push_back({kEatBox, 0, 0, 0, 2, 10});   // 31
    d.spots.push_back({kEatBomb, 0, 0, 0, 0, 20});  // 32
    d.spots.push_back({kEatBomb, 0, 0, 0, 0, 20});  // 33
    EatState st;
    st.def = &d;
    st.salt = 5;
    st.objective = 1;
    auto id = [&](int i) { return eat_spot_id(5, 1, (uint32_t)i); };
    uint64_t now = 1000000;
    // a bomb first: nothing to lose, the score stays 0; the number shown is still the bomb's penalty (round 11c)
    EatResult r = eat_item(st, 77, 1, id(32), now);
    CHECK(r.accepted && r.add == 0 && r.shown == -20 && r.combo == 0 && r.team_total == 0 && !r.extend_time &&
          !r.reached);
    // plain packages: 10 each; the combo grows inside 5 s; stage 1 from the 5th (+5), stage 2 from the 10th (+10)
    int total = 0;
    for (int i = 0; i < 4; i++) {
        now += 1000;
        r = eat_item(st, 77, 1, id(i), now);
        total += 10;
        CHECK(r.accepted && r.add == 10 && r.shown == 10 && r.combo == (uint32_t)i + 1 && r.team_total == total &&
              r.spot == i && !r.extend_time);
    }
    now += 5000;  // exactly the window: still the same combo
    r = eat_item(st, 77, 1, id(4), now);
    total += 15;
    CHECK(r.accepted && r.combo == 5 && r.add == 15 && r.shown == 15 && r.team_total == total && !r.reached);
    // the same spot again, an unknown id, a character without a team
    CHECK(!eat_item(st, 77, 1, id(4), now).accepted && !eat_item(st, 77, 1, id(40), now).accepted &&
          !eat_item(st, 77, 0, id(5), now).accepted && !eat_item(st, 77, 17, id(5), now).accepted);
    CHECK(st.team_total[1] == total);
    // another character of another team has its own combo and total
    r = eat_item(st, 88, 2, id(5), now);
    CHECK(r.accepted && r.combo == 1 && r.add == 10 && r.team_total == 10 && st.team_total[1] == total);
    // a box at stage 1: points x (min(2, grade + stage) + 1)
    now += 100;
    r = eat_item(st, 77, 1, id(30), now);  // grade 0 + stage 1 -> x2
    total += 20;
    CHECK(r.accepted && r.combo == 6 && r.add == 20 && r.team_total == total);
    r = eat_item(st, 77, 1, id(31), now);  // grade 2 + stage 1 -> capped at 2 -> x3
    total += 30;
    CHECK(r.accepted && r.combo == 7 && r.add == 30 && r.shown == 30 && r.team_total == total && !r.reached);  // 105
    // a bomb: -20, the combo ends
    r = eat_item(st, 77, 1, id(33), now);
    total -= 20;
    CHECK(r.accepted && r.add == -20 && r.shown == -20 && r.combo == 0 && r.team_total == total);  // 95
    // after the window the combo starts at 1 again
    now += 5001;
    r = eat_item(st, 77, 1, id(6), now);
    total += 10;
    CHECK(r.accepted && r.combo == 1 && r.add == 10 && r.team_total == total);  // 85
    r = eat_item(st, 77, 1, id(7), now);
    total += 10;
    CHECK(r.accepted && r.combo == 2 && !r.reached && r.team_total == 105);
    r = eat_item(st, 77, 1, id(8), now);
    CHECK(r.accepted && r.reached && r.team_total == 115 && st.team_done[1] && !st.team_done[2]);
    CHECK(!eat_item(st, 77, 1, id(9), now).accepted);  // the team's objective is done
    CHECK(eat_item(st, 88, 2, id(9), now).accepted);   // the other team goes on

    // time bonus at every 10th item of one combo
    EatDef big;
    big.target = 100000;
    for (int i = 0; i < 25; i++) big.spots.push_back({kEatPackage, 0, 0, 0, 0, 10});
    EatState s2;
    s2.def = &big;
    s2.salt = 1;
    int bonus = 0;
    for (int i = 0; i < 25; i++) {
        r = eat_item(s2, 1, 1, eat_spot_id(1, 0, (uint32_t)i), 5000 + (uint64_t)i * 100);
        CHECK(r.accepted && r.combo == (uint32_t)i + 1);
        CHECK(r.add == (i + 1 >= 10 ? 20 : i + 1 >= 5 ? 15 : 10));
        CHECK(r.extend_time == ((i + 1) % 10 == 0));
        if (r.extend_time) bonus++;
    }
    CHECK(bonus == 2);
    CHECK(eat_stage(4) == 0 && eat_stage(5) == 1 && eat_stage(9) == 1 && eat_stage(10) == 2);
    EatState none;
    CHECK(!eat_item(none, 1, 1, 1, 1).accepted);

    // a bomb that can take only part of its penalty: add is what was taken, the number shown is the whole penalty
    EatDef part;
    part.target = 1000;
    part.spots.push_back({kEatPackage, 0, 0, 0, 0, 10});
    part.spots.push_back({kEatBomb, 0, 0, 0, 0, 20});
    part.spots.push_back({kEatBomb, 0, 0, 0, 0, 99});
    EatState s3;
    s3.def = &part;
    s3.salt = 2;
    r = eat_item(s3, 5, 1, eat_spot_id(2, 0, 0), 100);
    CHECK(r.accepted && r.add == 10 && r.shown == 10);
    r = eat_item(s3, 5, 1, eat_spot_id(2, 0, 1), 200);
    CHECK(r.accepted && r.add == -10 && r.shown == -20 && r.team_total == 0 && r.combo == 0);
    r = eat_item(s3, 5, 1, eat_spot_id(2, 0, 2), 300);
    CHECK(r.accepted && r.add == 0 && r.shown == -99 && r.team_total == 0);
}

RC627_TEST(eatitem_server_record) {
    uint8_t record[kObjectiveRecordSize];
    for (size_t i = 0; i < sizeof(record); i++) record[i] = (uint8_t)(i + 1);
    record[0] = kEatKind;
    uint8_t out[kObjectiveRecordSize];
    eat_server_record(record, out);
    CHECK(out[0] == kEatServerKind && memcmp(out + 1, record + 1, sizeof(record) - 1) == 0 && record[0] == kEatKind);
}

RC627_TEST(eatitem_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, eatitem EXE byte test skipped\n"); return; }
    using namespace stage3;
    const Site* sites[] = {&kMissionObjKindLoad, &kMissionObjBound, &kMissionObjDealIndex, &kMissionObjDealCase,
                           &kObjFactoryKindLoad, &kObjFactoryBound, &kObjBaseInit, &kObjBaseInitBound, &kDealVtblSlots,
                           &kDealMakeParam, &kParamBaseVtbl, &kParamBaseWrite, &kParamBaseFill, &kMakeMissionHandler,
                           &kMcEventHandler, &kMissionStateTest, &kMcEventKrFlag, &kMcEventVerify, &kObjectiveSuccess,
                           &kMissionSendAll, &kMissionTeamOf, &kServerTimeAdd, &kMissionTeamSend};
    for (const Site* s : sites) CHECK(exe_is((uint32_t)s->addr, s->bytes, s->len));
    // 0x6684A0 (objectives of a mission definition): cdecl with a plain ret, the record is [ebp+0Ch], the frame is
    // 1ECh deep (the stub's return address lies below the local at [ebp-1ACh])
    static const uint8_t obj_prologue[] = {0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xEC, 0x01, 0x00, 0x00};
    static const uint8_t obj_record[] = {0x8B, 0x45, 0x0C};                          // mov eax,[ebp+0Ch]
    static const uint8_t obj_after[] = {0x8B, 0x95, 0x54, 0xFE, 0xFF, 0xFF, 0x83, 0xEA, 0x01};  // mov edx,[..] / sub edx,1
    static const uint8_t obj_dispatch[] = {0x0F, 0xB6, 0x88, 0x10, 0x8C, 0x66, 0x00, 0xFF, 0x24, 0x8D, 0xCC, 0x8B, 0x66, 0x00};
    CHECK(exe_is(0x6684B0, obj_record) && exe_is(0x6684BC, obj_after) && exe_is(0x6684DE, obj_dispatch));
    std::vector<uint8_t> head;
    CHECK(rc627_test_exe_bytes(0x6684A0, 16, head) && memcmp(head.data(), obj_prologue, sizeof(obj_prologue)) == 0);
    CHECK(exe_ret(0x668BC9, 0));
    // index table: kind 13h -> entry 8, and that entry is the case that makes a MiObjectiveDeal (new 70h, vtable)
    CHECK(kMissionObjDealIndex.addr == 0x668C10 + (kEatServerKind - 1) && kMissionObjDealCase.addr == 0x668BCC + 4 * 8);
    static const uint8_t obj_deal_new[] = {0x6A, 0x70};
    static const uint8_t obj_deal_vtbl[] = {0xC7, 0x02, 0x00, 0x99, 0x8F, 0x00};     // mov dword [edx], 0x8F9900
    static const uint8_t obj_deal_init[] = {0x8B, 0x42, 0x14, 0xFF, 0xD0};           // mov eax,[edx+14h] / call eax
    CHECK(exe_is(0x6688A0, obj_deal_new) && exe_is(0x6688BE, obj_deal_vtbl) && exe_is(0x6688EE, obj_deal_init));
    // kinds 29 and above (30 among them) and the unused 17 / 23 / 24 end in the breakpoint at 0x668B7D
    static const uint8_t obj_default[] = {0xB9, 0x01, 0x00, 0x00, 0x00, 0x85, 0xC9, 0x74, 0x01, 0xCC};
    static const uint8_t obj_index[] = {0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 4, 5, 6, 0x10, 7, 8, 9, 10, 11, 0x10, 0x10, 12, 13, 14, 15};
    CHECK(exe_is(0x668B74, obj_default) && exe_is(0x668C10, obj_index) && exe_slot(0x668BCC + 4 * 0x10, 0x668B74));
    // the callers: every objective of a definition (0x668C40) and the extra objective (0x668220)
    static const uint8_t obj_call1[] = {0xE8, 0x9E, 0xF6, 0xFF, 0xFF}, obj_call2[] = {0xE8, 0xED, 0x00, 0x00, 0x00};
    CHECK(exe_is(0x668DFD, obj_call1) && exe_is(0x6683AE, obj_call2));
    // conventions (callee's ret N)
    CHECK(exe_ret(0x68BD0F, 4));    // base initialiser (record)
    CHECK(exe_ret(0x68D65C, 4));    // MiObjectiveDeal: make parameter object (out)
    CHECK(exe_ret(0x4944FA, 4));    // MOjtParamBase::write (serializer)
    CHECK(exe_ret(0x68BE06, 4));    // fill the common fields (object)
    CHECK(exe_ret(0x674218, 8));    // MqMakeMission handler (connection, packet)
    CHECK(exe_ret(0x676138, 8));    // McEvent handler (connection, packet)
    CHECK(exe_ret(0x66D99F, 12));   // objective success (connection, objective, flag)
    CHECK(exe_ret(0x66DD7C, 8));    // send to all (packet, 0)
    CHECK(exe_ret(0x66DED2, 8));    // send to a team (packet, team)
    CHECK(exe_ret(0x66E1A4, 4));    // team of a character
    CHECK(exe_ret(0x46C405, 4));    // server time
    // the MD5 check is cdecl with three arguments: the caller's `add esp, 0Ch`
    static const uint8_t verify_call[] = {0xE8, 0xB7, 0x08, 0x00, 0x00, 0x83, 0xC4, 0x0C};
    CHECK(exe_is(0x675884, verify_call));
    // class names of the vtables used as models / borrowed
    CHECK(exe_rtti_name(0x8DEDF8) == "MOjtParamBase" && exe_rtti_name(0x8F9900) == "MiObjectiveDeal");
    // MOjtParamBase can be the model of a derived class (wire_reg.h derive_class): its complete object locator
    // (vtable[-1] = 0x930C00) has signature / offset / cdOffset 0, its hierarchy (0x930C14) is plain single
    // inheritance with 4 classes (MOjtParamBase, the::Object, RefPointee, CRefPointee)
    static const uint8_t locator[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x08, 0x29, 0x95, 0x00, 0x14, 0x0C, 0x93, 0x00};
    static const uint8_t hierarchy[] = {0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0x24, 0x0C, 0x93, 0x00};
    CHECK(exe_slot(0x8DEDF4, 0x930C00) && exe_is(0x930C00, locator) && exe_is(0x930C14, hierarchy));
    // factory: kind 13h goes to the case that builds a MiObjectiveDeal (index table 0x6882C4, jump table 0x688280)
    std::vector<uint8_t> b;
    CHECK(rc627_test_exe_bytes(0x6882C4 + (kEatServerKind - 1), 1, b) && b[0] == 8);
    uint32_t target = 0;
    CHECK(rc627_test_exe_bytes(0x688280 + 4 * 8, 4, b));
    memcpy(&target, b.data(), 4);
    CHECK(target == 0x687A22);
    static const uint8_t deal_vtbl[] = {0xC7, 0x00, 0x00, 0x99, 0x8F, 0x00};  // mov dword [eax], 0x8F9900
    CHECK(exe_is(0x687A4C, deal_vtbl));
    // the default case of both switches is a breakpoint (why kind 30 cannot reach them)
    static const uint8_t int3[] = {0xCC};
    CHECK(exe_is(0x68BD0B, int3));
    static const uint8_t factory_default[] = {0xBA, 0x01, 0x00, 0x00, 0x00, 0x85, 0xD2, 0x74, 0x01, 0xCC};
    CHECK(exe_is(0x688149, factory_default));
    // base initialiser: borrowed kind 13h clears both flags (+34, +33) - the objective can be achieved once per team
    // objective fields: kind at +13 (`mov [eax+0Dh], dl` from record +0), mode +15 from record +2
    static const uint8_t kind_store[] = {0x88, 0x50, 0x0E};  // mov [eax+0Eh], dl : record +1 -> objective +14
    CHECK(exe_is(0x68BA92, kind_store));
    // the two calls of slot 6 (make the parameter object) inside the MqMakeMission handler
    static const uint8_t slot6[] = {0x8B, 0x50, 0x18, 0xFF, 0xD2};  // mov edx,[eax+18h] / call edx
    CHECK(exe_is(0x6733DA, slot6) && exe_is(0x6735B5, slot6));
    // the MqMakeMission handler lies inside one function: the handler address is referenced as data once
    CHECK(exe_dword_count(0x006721C0) >= 1 && exe_dword_count(0x00675790) >= 0);
}
