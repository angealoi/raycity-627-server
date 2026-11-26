// Area "playalone": the rules and the hit authentication (src\codec\playalone_codec.h), the eight packet bodies and
// the handlers' logic (src\gs\wire_playalone.h), and the server functions of the settlement in the original EXE.
#include <string>

#include "../src/gs/hook_table_bonus.h"
#include "../src/gs/hook_table_playalone.h"
#include "../src/gs/hook_table_questauto.h"
#include "../src/gs/wire_playalone.h"
#include "../src/gs/wire_reg.h"
#include "gs_tests_ray.h"
#include "gs_tests_stage3.h"

using namespace rc627::gs;
using namespace rc627;

RC627_TEST(playalone_opcodes) {
    CHECK(class_opcode("PqPlayAloneStart") == kOpPqPlayAloneStart && class_opcode("PrPlayAloneStart") == kOpPrPlayAloneStart);
    CHECK(class_opcode("PqHitPlayAloneBoss") == kOpPqHitPlayAloneBoss && class_opcode("PrHitPlayAloneBoss") == kOpPrHitPlayAloneBoss);
    CHECK(class_opcode("PqPlayAloneStop") == kOpPqPlayAloneStop && class_opcode("PcPlayAloneFinish") == kOpPcPlayAloneFinish);
    CHECK(class_opcode("PqPlayAlonePickItem") == kOpPqPlayAlonePickItem && class_opcode("PrPlayAlonePickItem") == kOpPrPlayAlonePickItem);
}

static std::string hex_of(const uint8_t* d) {
    static const char* h = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 16; i++) { s += h[d[i] >> 4]; s += h[d[i] & 15]; }
    return s;
}
static std::string md5_text(const std::string& text) {
    uint8_t d[16];
    codec::md5((const uint8_t*)text.data(), text.size(), d);
    return hex_of(d);
}

RC627_TEST(playalone_md5) {
    // RFC 1321 test suite
    CHECK(md5_text("") == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK(md5_text("a") == "0cc175b9c0f1b6a831c399e269772661");
    CHECK(md5_text("abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(md5_text("message digest") == "f96b697d7cb7938d525a2f31aaf161d0");
    CHECK(md5_text("abcdefghijklmnopqrstuvwxyz") == "c3fcd3d76192e4007dfb496cca67e13b");
    CHECK(md5_text("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") == "d174ab98d277d9f5a5611c2c9f419d9f");
    CHECK(md5_text("12345678901234567890123456789012345678901234567890123456789012345678901234567890") ==
          "57edf4a22be3c955ac49da2e2107b67a");
    // padding boundaries: 55 / 56 / 64 bytes
    CHECK(md5_text(std::string(55, 'x')) == md5_text(std::string(55, 'x')) && md5_text(std::string(55, 'x')) != md5_text(std::string(56, 'x')));
    CHECK(md5_text(std::string(56, 'a')) == "3b0c8ac703f828b04c6c197006d17218");
    CHECK(md5_text(std::string(64, 'a')) == "014842d480b571495a4a0363793f7367");
    // the authentication string: md5hex("ghswkshfrldlswmdzhem|<token>") as UTF-16
    uint16_t auth[33];
    codec::playalone_auth(12345, auth);
    const std::string want = md5_text("ghswkshfrldlswmdzhem|12345");
    bool same = auth[32] == 0;
    for (int i = 0; i < 32; i++) same = same && auth[i] == (uint16_t)want[i];
    CHECK(same);
    CHECK(codec::playalone_auth_matches(12345, auth, 32));
    CHECK(!codec::playalone_auth_matches(12346, auth, 32) && !codec::playalone_auth_matches(12345, auth, 31));
    auth[0] ^= 0x20;
    CHECK(!codec::playalone_auth_matches(12345, auth, 32));
    // the token is printed with %d: a 31 bit token is never negative
    CHECK(codec::playalone_token(0) == 1 && codec::playalone_token(0x80000000u) == 1 &&
          codec::playalone_token(0xFFFFFFFFu) == 0x7FFFFFFF && codec::playalone_token(77) == 77);
}

RC627_TEST(playalone_rules) {
    // the four groups of playalone_mov.xml
    static const struct { uint32_t id, mov, time, pct, hit, max; } rows[] = {
        {1, 50006, 123000, 50, 2000, 500000}, {2, 50003, 123000, 60, 3000, 500000},
        {3, 50000, 123000, 70, 5000, 700000}, {4, 50009, 183000, 70, 5000, 1000000}};
    for (const auto& row : rows) {
        const codec::PlayAloneGroup* g = codec::playalone_group(row.id);
        CHECK(g && g->id == row.id && g->mov_id == row.mov && g->time_ms == row.time &&
              g->plus_rain_percentage == row.pct && g->hit_rain == row.hit && g->max_rain == row.max);
        CHECK(g && g->bonus[0].hit == 5 && g->bonus[0].rain == 30000 && g->bonus[5].hit == 30 && g->bonus[5].rain == 200000);
    }
    CHECK(!codec::playalone_group(0) && !codec::playalone_group(5));

    const codec::PlayAloneGroup& g1 = *codec::playalone_group(1);
    codec::PlayAloneRun run;
    // roll 0 -> k = -2: the total never goes below 0, the delta is reported as rolled
    codec::PlayAloneHit h = codec::playalone_hit(run, g1, 0);
    CHECK(h.delta == -4000 && h.hit == 1 && h.total == 0 && h.bonus == 0 && h.flag2 == 0);
    // roll 12 -> k = 10
    h = codec::playalone_hit(run, g1, 12);
    CHECK(h.delta == 20000 && h.hit == 2 && h.total == 20000);
    // roll 2 -> k = 0
    h = codec::playalone_hit(run, g1, 2 + 13 * 5);
    CHECK(h.delta == 0 && h.hit == 3 && h.total == 20000);
    h = codec::playalone_hit(run, g1, 3);
    CHECK(h.delta == 2000 && h.hit == 4 && h.total == 22000);
    // the fifth hit is a bonus step: + 30000
    h = codec::playalone_hit(run, g1, 3);
    CHECK(h.delta == 32000 && h.hit == 5 && h.total == 54000 && h.bonus == 1 && h.flag2 == 1);
    // the total stops at maxRain
    for (int i = 0; i < 40; i++) h = codec::playalone_hit(run, g1, 12);
    CHECK(h.total == 500000 && run.total_rain == 500000 && run.hit == 45);

    // finish: below 30 hits no percentage; items by hit count
    codec::PlayAloneRun r;
    r.group = 2;
    r.hit = 9;
    r.total_rain = 100000;
    const codec::PlayAloneGroup& g2 = *codec::playalone_group(2);
    codec::PlayAloneResult res = codec::playalone_finish(r, g2);
    CHECK(res.rain == 100000 && res.user_exp == 9 * 100 * 2 && res.car_exp == 9 * 50 * 2 && res.item_count == 0);
    r.hit = 10;
    res = codec::playalone_finish(r, g2);
    CHECK(res.item_count == 1 && res.items[0] == 19985);
    r.hit = 20;
    res = codec::playalone_finish(r, g2);
    CHECK(res.item_count == 2 && res.items[0] == 19985 && res.items[1] == 19985 && res.rain == 100000);
    r.hit = 30;
    res = codec::playalone_finish(r, g2);
    CHECK(res.item_count == 3 && res.items[0] == 19984 && res.items[1] == 19985 && res.items[2] == 19985);
    CHECK(res.rain == 160000);  // + 60 %
    r.total_rain = 400000;
    CHECK(codec::playalone_finish(r, g2).rain == 500000);  // cut at maxRain
    r.hit = 0;
    r.total_rain = 0;
    res = codec::playalone_finish(r, g2);
    CHECK(res.rain == 0 && res.user_exp == 0 && res.car_exp == 0 && res.item_count == 0);
}

RC627_TEST(playalone_bodies) {
    // PqPlayAloneStart: ctx, 8 byte item index, 5 x u32, map of 2 entries = 36 + 12 bytes
    std::vector<uint8_t> body;
    u32le(body, 0x11223344);
    u32le(body, 0x00ABCDEF);
    u32le(body, 0);
    for (uint32_t v : {50006u, 123000u, 50u, 2000u, 500000u}) u32le(body, v);
    u32le(body, 2);
    for (int i = 0; i < 12; i++) body.push_back((uint8_t)(0xA0 + i));
    body.push_back(0xEE);
    {
        RayReader reader = {ray_reader_vtable(), body.data()};
        FakeSerializer in = {{}, &reader};
        RayPacket p;
        pa_start_read(p.p(), &in);
        CHECK(reader.cursor == body.data() + 48);
        CHECK(p.u32(20) == 0x11223344 && p.u32(24) == 0x00ABCDEF && p.u32(28) == 0 && p.u32(32) == 50006 &&
              p.u32(48) == 500000 && p.u32(52) == 2 && p.u32(56) == 1);
    }
    {   // an absurd map size stops the read: the body is left unread and the object is marked invalid
        std::vector<uint8_t> bad(body.begin(), body.begin() + 32);
        u32le(bad, 100000);
        RayReader reader = {ray_reader_vtable(), bad.data()};
        FakeSerializer in = {{}, &reader};
        RayPacket p;
        pa_start_read(p.p(), &in);
        CHECK(reader.cursor == bad.data() + 36 && p.u32(56) == 0);
    }
    FakeWriter w = {g_vt};
    FakeSerializer out = {{}, &w};
    {   // PrPlayAloneStart: u32, u16, u32 = 10 bytes
        RayPacket p;
        p.u32(20) = 0;
        *(uint16_t*)(p.bytes + 24) = 3;
        p.u32(28) = 0x12345678;
        reset();
        pa_start_reply_write(p.p(), &out);
        static const uint8_t wire[] = {0, 0, 0, 0, 3, 0, 0x78, 0x56, 0x34, 0x12};
        static const int widths[] = {4, 2, 4};
        CHECK(g_bytes.size() == sizeof(wire) && memcmp(g_bytes.data(), wire, sizeof(wire)) == 0);
        CHECK(g_widths.size() == 3 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
    }
    {   // PqHitPlayAloneBoss: u32 32 + 64 bytes
        std::vector<uint8_t> hit;
        u32le(hit, 32);
        for (int i = 0; i < 32; i++) { hit.push_back((uint8_t)('a' + i % 6)); hit.push_back(0); }
        RayReader reader = {ray_reader_vtable(), hit.data()};
        FakeSerializer in = {{}, &reader};
        RayPacket p;
        pa_hit_read(p.p(), &in);
        CHECK(reader.cursor == hit.data() + 68 && p.u32(20) == 32 && *(uint16_t*)(p.bytes + 24) == 'a' &&
              *(uint16_t*)(p.bytes + 24 + 62) == (uint16_t)('a' + 31 % 6));
        std::vector<uint8_t> big;
        u32le(big, 65);
        RayReader reader2 = {ray_reader_vtable(), big.data()};
        FakeSerializer in2 = {{}, &reader2};
        RayPacket p2;
        pa_hit_read(p2.p(), &in2);
        CHECK(reader2.cursor == big.data() + 4);
    }
    {   // PrHitPlayAloneBoss: i32, u16, u32, u8, u8, u32 = 16 bytes
        RayPacket p;
        p.u32(20) = (uint32_t)-4000;
        *(uint16_t*)(p.bytes + 24) = 7;
        p.u32(28) = 54000;
        p.u8(32) = 1;
        p.u8(33) = 1;
        p.u32(36) = 0x0A0B0C0D;
        reset();
        pa_hit_reply_write(p.p(), &out);
        static const uint8_t wire[] = {0x60, 0xF0, 0xFF, 0xFF, 7, 0, 0xF0, 0xD2, 0, 0, 1, 1, 0x0D, 0x0C, 0x0B, 0x0A};
        static const int widths[] = {4, 2, 4, 1, 1, 4};
        CHECK(g_bytes.size() == 16 && memcmp(g_bytes.data(), wire, 16) == 0);
        CHECK(g_widths.size() == 6 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
    }
    {   // PqPlayAloneStop: u8
        static const uint8_t stop[] = {1, 0xEE};
        RayReader reader = {ray_reader_vtable(), stop};
        FakeSerializer in = {{}, &reader};
        RayPacket p;
        pa_stop_read(p.p(), &in);
        CHECK(reader.cursor == stop + 1 && p.u8(20) == 1);
    }
    {   // PcPlayAloneFinish: u32, u16, u32, u32, u32, u32 N + N x u32 = 22 + 4N bytes
        RayPacket p;
        p.u32(20) = 0x01020304;
        *(uint16_t*)(p.bytes + 24) = 30;
        p.u32(28) = 500000;
        p.u32(32) = 3000;
        p.u32(36) = 1500;
        p.u32(40) = 2;
        p.u32(44) = 19984;
        p.u32(48) = 19985;
        reset();
        pa_finish_write(p.p(), &out);
        static const int widths[] = {4, 2, 4, 4, 4, 4, 4, 4};
        CHECK(g_bytes.size() == 30 && g_widths.size() == 8 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0);
        CHECK(g_bytes[4] == 30 && g_bytes[18] == 2 && g_bytes[22] == 0x10 && g_bytes[23] == 0x4E && g_bytes[26] == 0x11);
        p.u32(40) = 0;
        reset();
        pa_finish_write(p.p(), &out);
        CHECK(g_bytes.size() == 22);
    }
    {   // PqPlayAlonePickItem: u32, u8, u32, vec<u32>, vec<u8>: one item, one cell = 22 bytes
        std::vector<uint8_t> pick;
        u32le(pick, 0x01020304);
        pick.push_back(1);
        u32le(pick, 777);
        u32le(pick, 1);
        u32le(pick, 19985);
        u32le(pick, 1);
        pick.push_back(5);
        pick.push_back(0xEE);
        RayReader reader = {ray_reader_vtable(), pick.data()};
        FakeSerializer in = {{}, &reader};
        RayPacket p;
        pa_pick_read(p.p(), &in);
        CHECK(reader.cursor == pick.data() + 22);
        CHECK(p.u32(20) == 0x01020304 && p.u8(24) == 1 && p.u32(28) == 777 && p.u32(32) == 1 && p.u32(36) == 19985 &&
              p.u32(68) == 1 && p.u8(72) == 5 && p.u32(80) == 1);
    }
    {   // PrPlayAlonePickItem: u32, vec<u32>, u8 = 9 + 4N bytes
        RayPacket p;
        p.u32(20) = 9;
        p.u32(24) = 2;
        p.u32(28) = 19984;
        p.u32(32) = 19985;
        p.u8(60) = 2;
        reset();
        pa_pick_reply_write(p.p(), &out);
        static const int widths[] = {4, 4, 4, 4, 1};
        CHECK(g_bytes.size() == 17 && g_widths.size() == 5 && memcmp(g_widths.data(), widths, sizeof(widths)) == 0 &&
              g_bytes[16] == 2);
    }
    static_assert(kPaStartSize >= 60 && kPaHitSize <= 192 && kPaPickSize >= 84 && kPaPickReplySize >= 61 &&
                      kPaFinishSize >= 56 && kPaHitReplySize >= 40 && kPaStartReplySize >= 32,
                  "object sizes");
}

namespace {
struct PaEnv {
    bool has_racer = true, has_ticket = true, deletes = true, pays = true;
    uint32_t ticket_group = 1, held = 600000, next_random = 100;
    uint64_t clock = 10000;
    codec::PlayAloneRun state;
    int released = 0, consumed = 0, gives = 0, reloads = 0, give_fail_at = -1;
    // what was sent
    int start_replies = 0, hit_replies = 0, finishes = 0, pick_replies = 0;
    uint32_t start_result = 99, start_token = 0, hit_token = 0, paid = 0, racer_exp = 0, car_exp = 0, pick_n = 0;
    uint16_t start_group = 0;
    uint8_t pick_result = 99;
    codec::PlayAloneHit last_hit = {};
    codec::PlayAloneResult result = {};
    std::vector<uint32_t> given;

    bool selected(void*) { return has_racer; }
    codec::PlayAloneRun& run(void*) { return state; }
    bool ticket(void*, uint32_t, uint32_t* group) { *group = ticket_group; return has_ticket; }
    uint32_t money(void*) { return held; }
    bool consume(void*, uint32_t) { consumed++; return deletes; }
    uint32_t random() { return next_random++; }
    uint64_t now() { return clock; }
    bool pay(void*, uint32_t rain) { if (pays) paid += rain; return pays; }
    void exp(void*, uint32_t racer, uint32_t car) { racer_exp += racer; car_exp += car; }
    bool give(void*, uint32_t, uint32_t cell, uint32_t item) {
        if (gives++ == give_fail_at) return false;
        given.push_back(item * 1000 + cell);
        return true;
    }
    void reload(void*, uint32_t) { reloads++; }
    void start_reply(void*, uint32_t r, uint16_t g, uint32_t t) { start_replies++; start_result = r; start_group = g; start_token = t; }
    void hit_reply(void*, const codec::PlayAloneHit& h, uint32_t t) { hit_replies++; last_hit = h; hit_token = t; }
    void finish(void*, uint32_t, uint16_t, const codec::PlayAloneResult& r) { finishes++; result = r; }
    void pick_reply(void*, uint32_t, const uint32_t*, uint32_t n, uint8_t r) { pick_replies++; pick_n = n; pick_result = r; }
    void release(void*) { released++; }
};

RayPacket start_packet(uint32_t index_low, uint32_t index_high = 0) {
    RayPacket p;
    p.u32(24) = index_low;
    p.u32(28) = index_high;
    p.u32(56) = 1;
    return p;
}
RayPacket hit_packet(uint32_t token) {
    RayPacket p;
    p.u32(20) = 32;
    codec::playalone_auth(token, (uint16_t*)(p.bytes + 24));
    return p;
}
}  // namespace

RC627_TEST(playalone_start) {
    int conn = 0;
    {   // every refusal answers PrPlayAloneStart{1} and releases the request once; nothing is consumed
        struct Case { void (*prepare)(PaEnv&, RayPacket&); PaStartOutcome want; };
        static const Case cases[] = {
            {[](PaEnv& e, RayPacket&) { e.has_racer = false; }, kPaNoRacer},
            {[](PaEnv&, RayPacket& p) { p.u32(56) = 0; }, kPaBadBody},
            {[](PaEnv&, RayPacket& p) { p.u32(28) = 1; }, kPaBadBody},
            {[](PaEnv& e, RayPacket&) { e.state.state = codec::kPlayAloneRunning; }, kPaBusy},
            {[](PaEnv& e, RayPacket&) { e.has_ticket = false; }, kPaNoTicket},
            {[](PaEnv& e, RayPacket&) { e.ticket_group = 9; }, kPaNoGroup},
            {[](PaEnv& e, RayPacket&) { e.held = 499999; }, kPaNoMoney},
        };
        for (const Case& c : cases) {
            PaEnv env;
            RayPacket p = start_packet(55);
            c.prepare(env, p);
            CHECK(pa_handle_start(env, &conn, p.p()) == c.want);
            CHECK(env.start_replies == 1 && env.start_result == 1 && env.released == 1 && env.consumed == 0);
        }
        PaEnv env;
        env.deletes = false;
        RayPacket p = start_packet(55);
        CHECK(pa_handle_start(env, &conn, p.p()) == kPaNotConsumed && env.start_result == 1 && env.consumed == 1 &&
              env.state.state == codec::kPlayAloneIdle && env.released == 1);
    }
    {   // start: ticket consumed, token from the generator, deadline = time + 3000 ms
        PaEnv env;
        env.ticket_group = 4;
        env.held = 500000;
        RayPacket p = start_packet(55);
        CHECK(pa_handle_start(env, &conn, p.p()) == kPaStarted);
        CHECK(env.start_replies == 1 && env.start_result == 0 && env.start_group == 4 && env.start_token == 100);
        CHECK(env.consumed == 1 && env.released == 1);
        CHECK(env.state.state == codec::kPlayAloneRunning && env.state.group == 4 && env.state.token == 100 &&
              env.state.deadline == 10000 + 183000 + 3000 && env.state.hit == 0);
    }
    {   // a result that was never picked up does not block the next run
        PaEnv env;
        env.state.state = codec::kPlayAloneResult;
        env.state.items[0] = 19985;
        env.state.item_count = 1;
        RayPacket p = start_packet(55);
        CHECK(pa_handle_start(env, &conn, p.p()) == kPaStarted && env.state.items[0] == 0 && env.state.item_count == 0);
    }
}

RC627_TEST(playalone_hit_and_end) {
    int conn = 0;
    PaEnv env;
    RayPacket s = start_packet(55);
    CHECK(pa_handle_start(env, &conn, s.p()) == kPaStarted);
    const uint32_t token = env.state.token;
    {   // wrong token: not counted, not answered
        RayPacket p = hit_packet(token + 1);
        CHECK(pa_handle_hit(env, &conn, p.p()) == kPaHitBadAuth && env.hit_replies == 0 && env.state.hit == 0);
    }
    env.clock += 1000;
    {   // right token: counted, a new token is sent
        RayPacket p = hit_packet(token);
        CHECK(pa_handle_hit(env, &conn, p.p()) == kPaHitCounted);
        CHECK(env.hit_replies == 1 && env.state.hit == 1 && env.last_hit.hit == 1 && env.hit_token == env.state.token &&
              env.state.token != token);
    }
    {   // the old token is not accepted again
        env.clock += 1000;
        RayPacket p = hit_packet(token);
        CHECK(pa_handle_hit(env, &conn, p.p()) == kPaHitBadAuth && env.hit_replies == 1);
    }
    {   // 499 ms after the last counted hit: ignored; 500 ms: counted
        env.clock = env.state.last_hit + 499;
        RayPacket p = hit_packet(env.state.token);
        CHECK(pa_handle_hit(env, &conn, p.p()) == kPaHitTooFast && env.hit_replies == 1);
        env.clock = env.state.last_hit + 500;
        RayPacket p2 = hit_packet(env.state.token);
        CHECK(pa_handle_hit(env, &conn, p2.p()) == kPaHitCounted && env.hit_replies == 2 && env.state.hit == 2);
    }
    // the tick does nothing before the deadline
    env.clock = env.state.deadline - 1;
    CHECK(!pa_tick(env, &conn) && env.finishes == 0);
    {   // a hit after the deadline is not counted
        env.clock = env.state.deadline + 1;
        RayPacket p = hit_packet(env.state.token);
        CHECK(pa_handle_hit(env, &conn, p.p()) == kPaHitLate && env.hit_replies == 2);
    }
    // the tick settles: rain paid, experience given, result sent, state "result"
    env.state.hit = 12;
    env.state.total_rain = 80000;
    CHECK(pa_tick(env, &conn));
    CHECK(env.finishes == 1 && env.paid == 80000 && env.racer_exp == 1200 && env.car_exp == 600);
    CHECK(env.result.rain == 80000 && env.result.item_count == 1 && env.state.state == codec::kPlayAloneResult &&
          env.state.items[0] == 19985 && env.state.reward_session != 0);
    CHECK(!pa_tick(env, &conn) && env.finishes == 1);  // only once
    {   // a hit after the end
        RayPacket p = hit_packet(env.state.token);
        CHECK(pa_handle_hit(env, &conn, p.p()) == kPaHitNotRunning);
    }
    CHECK(env.released == 1 + 7);

    {   // the server refuses the payment: the result shows 0 rain
        PaEnv e2;
        e2.pays = false;
        e2.state.state = codec::kPlayAloneRunning;
        e2.state.group = 1;
        e2.state.total_rain = 5000;
        e2.state.hit = 3;
        CHECK(pa_settle(e2, &conn) && e2.result.rain == 0 && e2.paid == 0 && e2.finishes == 1);
    }
    {   // stop 0: given up, nothing sent; stop 1: settled; no run: nothing
        PaEnv e3;
        RayPacket stop0, stop1;
        stop1.u8(20) = 1;
        CHECK(pa_handle_stop(e3, &conn, stop0.p()) == kPaStopNotRunning && e3.released == 1);
        e3.state.state = codec::kPlayAloneRunning;
        e3.state.group = 1;
        e3.state.total_rain = 1000;
        CHECK(pa_handle_stop(e3, &conn, stop0.p()) == kPaStopAbandoned && e3.finishes == 0 && e3.paid == 0 &&
              e3.state.state == codec::kPlayAloneIdle);
        e3.state.state = codec::kPlayAloneRunning;
        e3.state.group = 1;
        e3.state.total_rain = 1000;
        CHECK(pa_handle_stop(e3, &conn, stop1.p()) == kPaStopSettled && e3.finishes == 1 && e3.paid == 1000 &&
              e3.state.state == codec::kPlayAloneResult && e3.released == 3);
    }
}

namespace {
RayPacket pick_packet(uint32_t session, uint8_t mode, std::initializer_list<uint32_t> ids, std::initializer_list<uint8_t> cells) {
    RayPacket p;
    p.u32(20) = session;
    p.u8(24) = mode;
    p.u32(28) = 777;
    p.u32(32) = (uint32_t)ids.size();
    int i = 0;
    for (uint32_t id : ids) p.u32(36 + 4 * i++) = id;
    p.u32(68) = (uint32_t)cells.size();
    i = 0;
    for (uint8_t c : cells) p.u8(72 + i++) = c;
    p.u32(80) = 1;
    return p;
}
PaEnv result_env() {
    PaEnv env;
    env.state.state = codec::kPlayAloneResult;
    env.state.reward_session = 4242;
    env.state.items[0] = 19984;
    env.state.items[1] = 19985;
    env.state.items[2] = 19985;
    env.state.item_count = 3;
    return env;
}
}  // namespace

RC627_TEST(playalone_pick) {
    int conn = 0;
    {   // wrong session / no result: 4, always answered
        PaEnv env = result_env();
        RayPacket p = pick_packet(1, 1, {19985}, {3});
        CHECK(pa_handle_pick(env, &conn, p.p()) == kPaPickInvalid && env.pick_replies == 1 && env.gives == 0 && env.released == 1);
        PaEnv idle;
        RayPacket p2 = pick_packet(0, 1, {19985}, {3});
        CHECK(pa_handle_pick(idle, &conn, p2.p()) == kPaPickInvalid && idle.pick_replies == 1);
        PaEnv broken = result_env();
        RayPacket p3 = pick_packet(4242, 1, {19985}, {3});
        p3.u32(80) = 0;
        CHECK(pa_handle_pick(broken, &conn, p3.p()) == kPaPickInvalid && broken.gives == 0);
    }
    {   // mode 0: nothing given, window closes, run over
        PaEnv env = result_env();
        RayPacket p = pick_packet(4242, 0, {19984, 19985}, {});
        CHECK(pa_handle_pick(env, &conn, p.p()) == kPaPickClosed && env.gives == 0 && env.state.state == codec::kPlayAloneIdle);
    }
    {   // mode 1: all three into their cells
        PaEnv env = result_env();
        RayPacket p = pick_packet(4242, 1, {19985, 19984, 19985}, {3, 4, 5});
        CHECK(pa_handle_pick(env, &conn, p.p()) == kPaPickTaken);
        CHECK(env.given.size() == 3 && env.given[0] == 19985003 && env.given[1] == 19984004 && env.given[2] == 19985005);
        CHECK(env.reloads == 1 && env.pick_n == 3 && env.state.state == codec::kPlayAloneIdle && env.released == 1);
    }
    {   // an item that is no candidate is ignored; a candidate cannot be taken twice
        PaEnv env = result_env();
        RayPacket p = pick_packet(4242, 1, {19984, 19984, 12345}, {1, 2, 3});
        CHECK(pa_handle_pick(env, &conn, p.p()) == kPaPickTaken && env.given.size() == 1 && env.given[0] == 19984001);
    }
    {   // the second grant is refused: 2, the first stays given, the rest can be asked for again
        PaEnv env = result_env();
        env.give_fail_at = 1;
        RayPacket p = pick_packet(4242, 1, {19984, 19985, 19985}, {1, 2, 3});
        CHECK(pa_handle_pick(env, &conn, p.p()) == kPaPickNoSpace);
        CHECK(env.given.size() == 1 && env.reloads == 1 && env.state.state == codec::kPlayAloneResult &&
              env.state.items[0] == 0 && env.state.items[1] == 19985 && env.state.items[2] == 19985);
        env.give_fail_at = -1;
        RayPacket again = pick_packet(4242, 1, {19984, 19985, 19985}, {1, 2, 3});
        CHECK(pa_handle_pick(env, &conn, again.p()) == kPaPickTaken && env.given.size() == 3 &&
              env.state.state == codec::kPlayAloneIdle);
    }
    {   // fewer cells than items: 2 for the item without a cell
        PaEnv env = result_env();
        RayPacket p = pick_packet(4242, 1, {19984, 19985}, {1});
        CHECK(pa_handle_pick(env, &conn, p.p()) == kPaPickNoSpace && env.given.size() == 1);
    }
}

RC627_TEST(playalone_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, playalone EXE byte test skipped\n"); return; }
    using namespace stage3;
    CHECK(ray_site_in_exe(kRacerExp) && ray_site_in_exe(kRacerExpRet) && exe_ret(0x5333E5, 0x10));
    CHECK(ray_site_in_exe(kCarExp) && ray_site_in_exe(kCarExpRet) && exe_ret(0x53567C, 0x0C));
    CHECK(ray_site_in_exe(kInventoryReload) && ray_site_in_exe(kInventoryReloadRet) && exe_ret(0x55EB52, 8));
    // sites of other tables this area calls
    CHECK(ray_site_in_exe(kBonusMoney) && ray_site_in_exe(kBonusMoneyRet));
    CHECK(ray_site_in_exe(kInventoryFind) && ray_site_in_exe(kInventoryFindRet) && ray_site_in_exe(kItemDefinition) &&
          ray_site_in_exe(kItemDefinitionRet) && ray_site_in_exe(kItemDelete) && ray_site_in_exe(kItemDeleteRet) &&
          ray_site_in_exe(kInventoryRemove) && ray_site_in_exe(kInventoryRemoveRet));
    // the server reads an item definition's category as a u16 at +22 and its value as a u16 at +24 (0x56FAA0:
    // movzx edx, word [ecx+16h] / cmp edx, 1Eh ... mov cx, [eax+18h]); the 627 client's item use 0x7F5525 reads the
    // same offsets (category 39 = ticket, value = group)
    static const uint8_t category[] = {0x0F, 0xB7, 0x51, 0x16, 0x83, 0xFA, 0x1E};
    static const uint8_t value[] = {0x66, 0x8B, 0x48, 0x18};
    CHECK(exe_is(0x56FB67, category) && exe_is(0x56FB76, value));
}
