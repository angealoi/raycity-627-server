// rc627gs area "playalone": packet bodies and the handlers' logic of PlayAlone ("crash time", feature 01), the parts
// that only touch packet objects and serializers (Win32-free, unit tested in tests\gs_tests_playalone.cpp).
//
// Objects made by the DLL (first 20 bytes = the::Packet). Wire bodies in the order of the 627 client's readers / writers
// (analysis-v2 50-diff-580-627\run-playalone\packets):
//   PqPlayAloneStart     0x34520654  C -> GS  u32 ctx, 8 bytes item index, u32 movId, time, plusRain%, hitRain, maxRain,
//                                             u32 N + N x {u16 hit, u32 rain}                     (36 + 6N bytes)
//   PrPlayAloneStart     0x34610655  GS -> C  u32 result, u16 group, u32 token                    (10 bytes)
//   PqHitPlayAloneBoss   0x41120702  C -> GS  u32 n + n UTF-16 code units                         (36 bytes when valid)
//   PrHitPlayAloneBoss   0x41230703  GS -> C  i32 rainDelta, u16 hit, u32 total, u8 bonus, u8 flag2, u32 nextToken (16)
//   PqPlayAloneStop      0x2E1805EC  C -> GS  u8 waitFinish
//   PcPlayAloneFinish    0x39C00699  GS -> C  u32 rewardSession, u16 hit, u32 rain, u32 userExp, u32 carExp,
//                                             u32 N + N x u32 item                                (22 + 4N bytes)
//   PqPlayAlonePickItem  0x48B9075C  C -> GS  u32 session, u8 mode, u32 inventory, u32 N + N x u32 item, u32 M + M x u8 cell
//   PrPlayAlonePickItem  0x48CB075D  GS -> C  u32 session, u32 N + N x u32 item, u8 result        (9 + 4N bytes)
// A count the server does not accept (more than the limits below) stops the read: the rest of the body stays unread
// and the receive loop drops the packet as a length mismatch (h_recv.cpp).
#pragma once
#include "../codec/playalone_codec.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {

const uint32_t kOpPqPlayAloneStart = 0x34520654;
const uint32_t kOpPrPlayAloneStart = 0x34610655;
const uint32_t kOpPqHitPlayAloneBoss = 0x41120702;
const uint32_t kOpPrHitPlayAloneBoss = 0x41230703;
const uint32_t kOpPqPlayAloneStop = 0x2E1805EC;
const uint32_t kOpPcPlayAloneFinish = 0x39C00699;
const uint32_t kOpPqPlayAlonePickItem = 0x48B9075C;
const uint32_t kOpPrPlayAlonePickItem = 0x48CB075D;

const uint32_t kPaMaxBonusEntries = 64;  // PqPlayAloneStart: map entries read and dropped
const uint32_t kPaMaxAuthUnits = 64;     // PqHitPlayAloneBoss: code units kept
const uint32_t kPaMaxPick = 8;           // PqPlayAlonePickItem: items / cells

inline uint8_t* pa_at(void* packet, size_t offset) { return (uint8_t*)packet + offset; }
inline uint32_t& pa_u32(void* packet, size_t offset) { return *(uint32_t*)pa_at(packet, offset); }
inline uint16_t& pa_u16(void* packet, size_t offset) { return *(uint16_t*)pa_at(packet, offset); }

// ---- PqPlayAloneStart: +20 ctx, +24 item index low, +28 high, +32 movId, +36 time, +40 %, +44 hitRain, +48 maxRain,
//      +52 N, +56 valid (1 = whole body read) ----------------------------------------------------------------------------
const size_t kPaStartSize = 60;
inline int pa_start_read(void* packet, void* serializer) {
    void* r = reader_of(serializer);
    get32(r, &pa_u32(packet, 20));
    get_bytes(r, pa_at(packet, 24), 8);
    for (size_t off = 32; off <= 52; off += 4) get32(r, &pa_u32(packet, off));
    const uint32_t n = pa_u32(packet, 52);
    if (n > kPaMaxBonusEntries) return 0;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t entry[6];
        get_bytes(r, entry, 6);  // u16 hit + u32 rain: the server uses its own definition
    }
    pa_u32(packet, 56) = 1;
    return 0;
}

// ---- PrPlayAloneStart: +20 result, +24 group, +28 token -------------------------------------------------------------------
const size_t kPaStartReplySize = 32;
inline int pa_start_reply_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, pa_u32(packet, 20));
    put16(w, pa_u16(packet, 24));
    return put32(w, pa_u32(packet, 28));
}

// ---- PqHitPlayAloneBoss: +20 n, +24 text (64 code units) ---------------------------------------------------------------
const size_t kPaHitSize = 24 + 2 * kPaMaxAuthUnits;
inline int pa_hit_read(void* packet, void* serializer) {
    void* r = reader_of(serializer);
    get32(r, &pa_u32(packet, 20));
    const uint32_t n = pa_u32(packet, 20);
    if (n > kPaMaxAuthUnits) return 0;
    if (n) get_bytes(r, pa_at(packet, 24), (int)(2 * n));
    return 0;
}

// ---- PrHitPlayAloneBoss: +20 delta, +24 hit, +28 total, +32 bonus, +33 flag2, +36 token ---------------------------------
const size_t kPaHitReplySize = 40;
inline int pa_hit_reply_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, pa_u32(packet, 20));
    put16(w, pa_u16(packet, 24));
    put32(w, pa_u32(packet, 28));
    put8(w, *pa_at(packet, 32));
    put8(w, *pa_at(packet, 33));
    return put32(w, pa_u32(packet, 36));
}

// ---- PqPlayAloneStop: +20 waitFinish ---------------------------------------------------------------------------------------
const size_t kPaStopSize = 24;
inline int pa_stop_read(void* packet, void* serializer) {
    get8(reader_of(serializer), pa_at(packet, 20));
    return 0;
}

// ---- PcPlayAloneFinish: +20 session, +24 hit, +28 rain, +32 userExp, +36 carExp, +40 N, +44 items[3] -----------------
const size_t kPaFinishSize = 44 + 4 * codec::kPlayAloneMaxItems;
inline int pa_finish_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, pa_u32(packet, 20));
    put16(w, pa_u16(packet, 24));
    put32(w, pa_u32(packet, 28));
    put32(w, pa_u32(packet, 32));
    put32(w, pa_u32(packet, 36));
    uint32_t n = pa_u32(packet, 40);
    if (n > (uint32_t)codec::kPlayAloneMaxItems) n = codec::kPlayAloneMaxItems;
    int result = put32(w, n);
    for (uint32_t i = 0; i < n; i++) result = put32(w, pa_u32(packet, 44 + 4 * i));
    return result;
}

// ---- PqPlayAlonePickItem: +20 session, +24 mode, +28 inventory, +32 N, +36 items[8], +68 M, +72 cells[8], +80 valid ---
const size_t kPaPickSize = 84;
inline int pa_pick_read(void* packet, void* serializer) {
    void* r = reader_of(serializer);
    get32(r, &pa_u32(packet, 20));
    get8(r, pa_at(packet, 24));
    get32(r, &pa_u32(packet, 28));
    get32(r, &pa_u32(packet, 32));
    const uint32_t n = pa_u32(packet, 32);
    if (n > kPaMaxPick) return 0;
    for (uint32_t i = 0; i < n; i++) get32(r, &pa_u32(packet, 36 + 4 * i));
    get32(r, &pa_u32(packet, 68));
    const uint32_t m = pa_u32(packet, 68);
    if (m > kPaMaxPick) return 0;
    if (m) get_bytes(r, pa_at(packet, 72), (int)m);
    pa_u32(packet, 80) = 1;
    return 0;
}

// ---- PrPlayAlonePickItem: +20 session, +24 N, +28 items[8], +60 result ------------------------------------------------
const size_t kPaPickReplySize = 64;
inline int pa_pick_reply_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    put32(w, pa_u32(packet, 20));
    uint32_t n = pa_u32(packet, 24);
    if (n > kPaMaxPick) n = kPaMaxPick;
    put32(w, n);
    for (uint32_t i = 0; i < n; i++) put32(w, pa_u32(packet, 28 + 4 * i));
    return put8(w, *pa_at(packet, 60));
}

// ---- handlers ----------------------------------------------------------------------------------------------------------
// `Env` supplies the server side (h_playalone.cpp; a fake in the tests):
//   bool selected(void* conn)                                   a racer is selected on the connection
//   codec::PlayAloneRun& run(void* conn)                        the racer's run on this connection
//   bool ticket(void* conn, uint32_t index_low, uint32_t* group)  the item is in the current inventory and is a
//                                                               PlayAlone ticket (category 39); its value = group
//   uint32_t money(void* conn)
//   bool consume(void* conn, uint32_t index_low)                delete the ticket (database + memory + client)
//   uint32_t random()
//   uint64_t now()                                              monotonic milliseconds
//   bool pay(void* conn, uint32_t rain)                         [GS.money]
//   void exp(void* conn, uint32_t racer, uint32_t car)          [GS.exp] / [GS.carexp]
//   bool give(void* conn, uint32_t inventory, uint32_t cell, uint32_t item)
//   void reload(void* conn, uint32_t inventory)                 [GS.invReload]: reload and send that inventory
//   void start_reply(void* conn, uint32_t result, uint16_t group, uint32_t token)
//   void hit_reply(void* conn, const codec::PlayAloneHit& h, uint32_t token)
//   void finish(void* conn, uint32_t session, uint16_t hit, const codec::PlayAloneResult& r)
//   void pick_reply(void* conn, uint32_t session, const uint32_t* items, uint32_t n, uint8_t result)
//   void release(void* packet)
// Every handler releases its request exactly once.
template <class Env>
struct PaRelease {
    Env& env;
    void* packet;
    ~PaRelease() { env.release(packet); }
};

enum PaStartOutcome { kPaStarted = 0, kPaNoRacer, kPaBadBody, kPaBusy, kPaNoTicket, kPaNoGroup, kPaNoMoney, kPaNotConsumed };

// PrPlayAloneStart is sent on every path (0 = started, 1 = the client's "cannot play now").
template <class Env>
PaStartOutcome pa_handle_start(Env& env, void* conn, void* packet) {
    PaRelease<Env> release{env, packet};
    auto refuse = [&](PaStartOutcome why) {
        env.start_reply(conn, 1, 0, 0);
        return why;
    };
    if (!env.selected(conn)) return refuse(kPaNoRacer);
    if (pa_u32(packet, 56) != 1 || pa_u32(packet, 28) != 0) return refuse(kPaBadBody);
    codec::PlayAloneRun& run = env.run(conn);
    if (run.state == codec::kPlayAloneRunning) return refuse(kPaBusy);
    const uint32_t index = pa_u32(packet, 24);
    uint32_t group_id = 0;
    if (!env.ticket(conn, index, &group_id)) return refuse(kPaNoTicket);
    const codec::PlayAloneGroup* group = codec::playalone_group(group_id);
    if (!group) return refuse(kPaNoGroup);
    if (env.money(conn) < codec::kPlayAloneMinMoney) return refuse(kPaNoMoney);
    if (!env.consume(conn, index)) return refuse(kPaNotConsumed);
    run = codec::PlayAloneRun();  // a result of an earlier run that was never picked up is given up here
    run.state = codec::kPlayAloneRunning;
    run.group = group->id;
    run.token = codec::playalone_token(env.random());
    run.deadline = env.now() + group->time_ms + codec::kPlayAloneGraceMs;
    env.start_reply(conn, 0, group->id, run.token);
    return kPaStarted;
}

enum PaHitOutcome { kPaHitCounted = 0, kPaHitNotRunning, kPaHitLate, kPaHitBadAuth, kPaHitTooFast };

// A hit that is not counted is not answered (the client then repeats the same token with its next hit).
template <class Env>
PaHitOutcome pa_handle_hit(Env& env, void* conn, void* packet) {
    PaRelease<Env> release{env, packet};
    if (!env.selected(conn)) return kPaHitNotRunning;
    codec::PlayAloneRun& run = env.run(conn);
    const codec::PlayAloneGroup* group = codec::playalone_group(run.group);
    if (run.state != codec::kPlayAloneRunning || !group) return kPaHitNotRunning;
    const uint64_t now = env.now();
    if (now > run.deadline) return kPaHitLate;
    if (!codec::playalone_auth_matches(run.token, (const uint16_t*)pa_at(packet, 24), pa_u32(packet, 20)))
        return kPaHitBadAuth;
    if (run.last_hit != 0 && now - run.last_hit < codec::kPlayAloneMinHitGapMs) return kPaHitTooFast;
    const codec::PlayAloneHit h = codec::playalone_hit(run, *group, env.random());
    run.last_hit = now ? now : 1;
    run.token = codec::playalone_token(env.random());
    env.hit_reply(conn, h, run.token);
    return kPaHitCounted;
}

// End of a run (time over, or the client's stop button): pays, sends PcPlayAloneFinish, keeps the reward candidates.
// False when no run was going on.
template <class Env>
bool pa_settle(Env& env, void* conn) {
    codec::PlayAloneRun& run = env.run(conn);
    const codec::PlayAloneGroup* group = codec::playalone_group(run.group);
    if (run.state != codec::kPlayAloneRunning || !group) return false;
    codec::PlayAloneResult r = codec::playalone_finish(run, *group);
    if (r.rain != 0 && !env.pay(conn, r.rain)) r.rain = 0;  // the result shows what was really paid
    if (r.user_exp != 0 || r.car_exp != 0) env.exp(conn, r.user_exp, r.car_exp);
    run.state = codec::kPlayAloneResult;
    run.reward_session = codec::playalone_token(env.random());
    run.item_count = r.item_count;
    for (int i = 0; i < codec::kPlayAloneMaxItems; i++) run.items[i] = i < r.item_count ? r.items[i] : 0;
    env.finish(conn, run.reward_session, run.hit, r);
    return true;
}

// Once a second: the time of a running game is over -> settle. True when it settled.
template <class Env>
bool pa_tick(Env& env, void* conn) {
    codec::PlayAloneRun& run = env.run(conn);
    if (run.state != codec::kPlayAloneRunning || env.now() < run.deadline) return false;
    return pa_settle(env, conn);
}

enum PaStopOutcome { kPaStopNotRunning = 0, kPaStopAbandoned, kPaStopSettled };

// waitFinish 0: the client has ended the game itself -> the run is given up without a result.
// waitFinish 1: the client waits for PcPlayAloneFinish.
template <class Env>
PaStopOutcome pa_handle_stop(Env& env, void* conn, void* packet) {
    PaRelease<Env> release{env, packet};
    if (!env.selected(conn)) return kPaStopNotRunning;
    codec::PlayAloneRun& run = env.run(conn);
    if (run.state != codec::kPlayAloneRunning) return kPaStopNotRunning;
    if (*pa_at(packet, 20) == 0) {
        run = codec::PlayAloneRun();
        return kPaStopAbandoned;
    }
    return pa_settle(env, conn) ? kPaStopSettled : kPaStopNotRunning;
}

// PrPlayAlonePickItem results of the 627 client (0xA996A1): 0 taken (window closes), 2 no inventory space, 3 / 4 close.
const uint8_t kPaPickTaken = 0, kPaPickNoSpace = 2, kPaPickClosed = 3, kPaPickInvalid = 4;

// Always answered (the client's result window is locked until the reply). Returns the result sent.
//   wrong session / no result waiting / damaged body -> 4
//   mode 0 (leave the items)                          -> 3, the candidates are given up
//   mode 1: every requested item that is still a candidate goes to its cell; the first refusal stops with 2 (what was
//           given stays given and is no candidate any more, so the client can ask again); all given -> 0, run over
template <class Env>
uint8_t pa_handle_pick(Env& env, void* conn, void* packet) {
    PaRelease<Env> release{env, packet};
    const uint32_t session = pa_u32(packet, 20);
    const uint32_t n = pa_u32(packet, 32) > kPaMaxPick ? 0 : pa_u32(packet, 32);
    const uint32_t* ids = &pa_u32(packet, 36);
    auto reply = [&](uint8_t result) {
        env.pick_reply(conn, session, ids, n, result);
        return result;
    };
    if (!env.selected(conn) || pa_u32(packet, 80) != 1) return reply(kPaPickInvalid);
    codec::PlayAloneRun& run = env.run(conn);
    if (run.state != codec::kPlayAloneResult || session != run.reward_session) return reply(kPaPickInvalid);
    if (*pa_at(packet, 24) == 0) {
        run = codec::PlayAloneRun();
        return reply(kPaPickClosed);
    }
    const uint32_t inventory = pa_u32(packet, 28);
    const uint32_t cells = pa_u32(packet, 68);
    bool gave = false;
    uint8_t result = kPaPickTaken;
    for (uint32_t i = 0; i < n && result == kPaPickTaken; i++) {
        int slot = -1;
        for (int k = 0; k < codec::kPlayAloneMaxItems; k++)
            if (run.items[k] != 0 && run.items[k] == ids[i]) slot = k;
        if (slot < 0) continue;  // not a candidate (any more): ignored
        if (i >= cells || !env.give(conn, inventory, *pa_at(packet, 72 + i), ids[i])) {
            result = kPaPickNoSpace;
            break;
        }
        run.items[slot] = 0;
        gave = true;
    }
    if (gave) env.reload(conn, inventory);
    if (result == kPaPickTaken) run = codec::PlayAloneRun();
    return reply(result);
}

}  // namespace gs
}  // namespace rc627
