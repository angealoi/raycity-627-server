// rc627gs area "play": the parts of the play event feature that only touch packet objects and serializers
// (Win32-free, unit tested in tests\gs_tests_play.cpp).
//
// Objects made by the DLL (first 20 bytes = the::Packet: vftable, references, +8, receive tick +12, opcode +16):
//   PqUpdatePlayEvent 0x3B6606BC  C -> GS   u32 event id at +20                        24 bytes
//   PrUpdatePlayEvent 0x3B7606BD  GS -> C   u32 event id at +20                        24 bytes
//   PcPlayEventLog    0x27B5056D  GS -> C   u32 count at +20, count x {u32 id, u32 value} from +24
// Wire bodies (627 client readers 0x430765 / 0x4307C7 / 0x430713 -> 0x43132E -> 0x4B56AE): u32 | u32 |
// u32 count, count x (u32, u32).
#pragma once
#include "../codec/play_codec.h"
#include "wire.h"

namespace rc627 {
namespace gs {

const uint32_t kOpPqUpdatePlayEvent = 0x3B6606BC;
const uint32_t kOpPrUpdatePlayEvent = 0x3B7606BD;
const uint32_t kOpPcPlayEventLog = 0x27B5056D;
const size_t kPlayScalarSize = 24;
const size_t kPlayLogSize = 24 + 8 * (size_t)codec::kPlayLogMax;

inline uint32_t& packet_u32(void* packet, size_t offset) { return *(uint32_t*)((uint8_t*)packet + offset); }

inline int play_scalar_read(void* packet, void* serializer) {
    get32(reader_of(serializer), &packet_u32(packet, 20));
    return 0;
}
inline int play_scalar_write(void* packet, void* serializer) {
    return put32(writer_of(serializer), packet_u32(packet, 20));
}
inline void play_log_fill(void* packet, const codec::PlayLog& log) {
    const int n = log.count < 0 ? 0 : log.count > codec::kPlayLogMax ? codec::kPlayLogMax : log.count;
    packet_u32(packet, 20) = (uint32_t)n;
    for (int i = 0; i < n; i++) {
        packet_u32(packet, 24 + 8 * (size_t)i) = log.id[i];
        packet_u32(packet, 28 + 8 * (size_t)i) = log.value[i];
    }
}
inline int play_log_write(void* packet, void* serializer) {
    void* w = writer_of(serializer);
    uint32_t n = packet_u32(packet, 20);
    if (n > (uint32_t)codec::kPlayLogMax) n = (uint32_t)codec::kPlayLogMax;
    int result = put32(w, n);
    for (uint32_t i = 0; i < n; i++) {
        put32(w, packet_u32(packet, 24 + 8 * (size_t)i));
        result = put32(w, packet_u32(packet, 28 + 8 * (size_t)i));
    }
    return result;
}

// ---- the request handler's logic ----------------------------------------------------------------------------------
// The handler of a registered class owns one reference of the request and must release it exactly once on every
// path ([GS.handler]); a request that is not released leaks, one that is released twice ends the server (int 3 in
// 0x401CE0). `Env` supplies the server side:
//   bool selected(void* conn, uint32_t& character, uint32_t& level)   a character is selected on this connection
//   void record(void* conn, uint32_t character, uint32_t event)       count the event (memory + database)
//   void reply(void* conn, uint32_t event)                            send PrUpdatePlayEvent{event}
//   void release(void* packet)
enum PlayOutcome { kPlayReplied = 0, kPlayNoCharacter, kPlayUnknownEvent, kPlayLevelOutOfRange };

template <class Env>
PlayOutcome play_handle_request(Env& env, void* conn, void* packet) {
    struct Release {
        Env& env;
        void* packet;
        ~Release() { env.release(packet); }
    } release{env, packet};
    const uint32_t event = packet_u32(packet, 20);
    uint32_t character = 0, level = 0;
    if (!env.selected(conn, character, level)) return kPlayNoCharacter;
    switch (codec::play_decide(event, level)) {
        case codec::PlayDecision::UnknownEvent:
            return kPlayUnknownEvent;
        case codec::PlayDecision::LevelOutOfRange:
            return kPlayLevelOutOfRange;
        default:
            break;
    }
    env.record(conn, character, event);
    env.reply(conn, event);
    return kPlayReplied;
}

}  // namespace gs
}  // namespace rc627
