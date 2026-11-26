// rc627gs: the parts of the wire adapters that only touch serializer objects. They take the serializer (and, where the
// server's own functions are needed, a table of function pointers) as arguments, so tests/gs_tests.cpp can drive them
// with fake serializers and no server process. Win32-free.
//
// Server serializer layout (login627-server.js, confirmed on the 580 EXE):
//   Serializer +16 -> Stream  { +4 cursor (uint8_t*), +8 end (uint8_t*) }       (readers)
//   Serializer +16 -> Writer  { vtable: +28 u8, +32 u16, +36 u32, +40 bytes }   (writers; thiscall, callee pops)
// The receive stream is the::RawBufferSSP (vtable 0x9060D0, built by 0x743EF0 in the receive loop 0x761AE0); the
// same vtable holds the read methods: +8 u8, +12 u16, +16 u32 (thiscall(destination*), callee pops), +20 bytes.
// Its u8/u32 readers (0x743F70 / 0x743FD0) copy and advance the cursor without looking at `end`.
#pragma once
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "../codec/login_codec.h"

namespace rc627 {
namespace gs {

typedef codec::Result (*NormalizeFn)(const uint8_t*, size_t);

// ---- writer access ---------------------------------------------------------------------------------------------
typedef int(__fastcall* PutFn)(void* writer, void* edx_unused, uint32_t value);
typedef int(__fastcall* PutBytesFn)(void* writer, void* edx_unused, const void* data, int length);

inline void* writer_of(void* serializer) { return *(void**)((uint8_t*)serializer + 16); }
inline void** vtable_of(void* object) { return *(void***)object; }
inline int put8(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[7])(writer, nullptr, v & 0xFF); }
inline int put16(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[8])(writer, nullptr, v & 0xFFFF); }
inline int put32(void* writer, uint32_t v) { return ((PutFn)vtable_of(writer)[9])(writer, nullptr, v); }
inline int put_bytes(void* writer, const void* p, int n) {
    return ((PutBytesFn)vtable_of(writer)[10])(writer, nullptr, p, n);
}

// ---- reader access ---------------------------------------------------------------------------------------------
typedef void*(__fastcall* GetFn)(void* reader, void* edx_unused, void* destination);

inline void* reader_of(void* serializer) { return *(void**)((uint8_t*)serializer + 16); }
inline void get32(void* reader, uint32_t* out) { ((GetFn)vtable_of(reader)[4])(reader, nullptr, out); }

// ---- incoming bodies ---------------------------------------------------------------------------------------------
enum AdaptOutcome { kAdaptPassThrough = 0, kAdaptConverted, kAdaptDropped, kAdaptRejected };

struct AdaptReport {
    AdaptOutcome outcome = kAdaptPassThrough;
    size_t input_bytes = 0;
    size_t legacy_bytes = 0;
    const char* reason = "";   // static text or the codec's message (valid until the next call on the same string)
    std::string message;       // codec message for dropped/rejected
    std::string note;          // converted: what the conversion discarded (empty = nothing worth a log line)
    bool complete = false;     // after the original reader: did it consume the whole converted body
};

// Runs `call()` (the original body reader) on a normalised view of the 627 body.
//
//  converted  the reader sees the 580-shaped body in `keep` (kept alive by the caller until its next conversion on
//             the same thread, because an exception from the reader may leave the stream pointing at it)
//  dropped    well-formed 627 body the 580 server cannot represent (codec Unsupported): the reader sees the
//             untouched body, stops before the 627-only tail, and the cursor is left one byte short of the end, so
//             the transport takes its "length mismatch" branch and does not dispatch the packet
//  rejected   malformed body: the reader sees an empty body. A reader whose first read is length-prefixed raises
//             0xE0001103 (decode error: the server closes the connection); a reader that only does fixed-width
//             reads returns normally (those reads have no bounds check) and ends in "length mismatch" as well
//
// What "length mismatch" means in the 580 receive loop 0x761AE0 (branch 0x761FF4..0x76213C): the packet is released
// and the function returns WITHOUT arming the next header receive (0x762370) and without closing: the connection
// stays open but never receives again. "This packet only is dropped and the connection goes on" is therefore true
// only together with the area "recv" (h_recv.cpp / wire_recv.h), which makes that branch re-arm the receive for
// client connections. Without it every dropped / incomplete / rejected outcome below silences the session.
//
// After a normal return the stream end is restored; the cursor becomes the original end when the reader consumed
// the whole converted body and end-1 otherwise (same as the JS onLeave). If `call` throws, nothing is restored
// (JS parity): the exception travels on with the stream as the reader left it.
template <class Call>
int adapt_incoming(void* serializer, NormalizeFn normalize, std::vector<uint8_t>& keep, AdaptReport* report,
                   Call call) {
    uint8_t* stream = *(uint8_t**)((uint8_t*)serializer + 16);
    uint8_t** cursor = (uint8_t**)(stream + 4);
    uint8_t** end = (uint8_t**)(stream + 8);
    uint8_t* start = *cursor;
    uint8_t* stop = *end;
    const int64_t length = (int64_t)(uint32_t)(uintptr_t)stop - (int64_t)(uint32_t)(uintptr_t)start;
    uint8_t* normalized_end = nullptr;
    AdaptReport local;
    AdaptReport& rep = report ? *report : local;
    rep = AdaptReport();
    rep.input_bytes = length > 0 ? (size_t)length : 0;

    if (length <= 0 || length > 65531) {
        *end = start;
        rep.outcome = kAdaptRejected;
        rep.message = "invalid packet body length";
    } else {
        codec::Result r = normalize(start, (size_t)length);
        if (r.status == codec::Status::Ok) {
            keep = r.out;
            if (keep.empty()) keep.push_back(0);  // a valid empty body still needs a non-null buffer
            *cursor = keep.data();
            normalized_end = keep.data() + r.out.size();
            *end = normalized_end;
            rep.outcome = kAdaptConverted;
            rep.legacy_bytes = r.out.size();
            rep.note = r.note;
        } else if (r.status == codec::Status::Unsupported) {
            rep.outcome = kAdaptDropped;
            rep.message = r.message;
        } else {
            *end = start;
            rep.outcome = kAdaptRejected;
            rep.message = r.message;
        }
    }

    int result = call();

    const bool complete = normalized_end && *cursor == normalized_end;
    *end = stop;
    *cursor = complete ? stop : stop - 1;
    rep.complete = complete;
    return result;
}

// ---- PcPerfomanceLog (C->GS 0x2DFE05D5): statistics sub-structure ------------------------------------------------
// The 580 reader 0x476670 (cdecl(serializer, stats*), returns the serializer) takes 104 wire bytes:
//   u8, u32 x13, u8, u32 x8, u8 x6, u32 x3            into stats +0 .. +111 (the next member starts at +112)
// The 627 client's writer 0x4805C2 sends the same 104 bytes followed by two more u32 (its own +100 / +104): 112 bytes.
// So the two extra values are the LAST 8 wire bytes of this sub-structure, directly before the three small
// sub-structures that close the packet. They are read with the stream's own u32 reader, exactly where the 580
// reader stops, and are not stored: the 580 object has no room for them and the handler 0x5A48C0 only logs.
const int kPerfStatsLegacyWire = 104;
const int kPerfStatsKrWire = 112;

struct PerfStatsTail {
    uint32_t x1 = 0;  // meaning unknown (627 statistics +100)
    uint32_t x2 = 0;  // meaning unknown (627 statistics +104)
};

// `original()` is the 580 reader on (serializer, stats); its result is returned unchanged.
template <class Call>
void* perf_stats_read(void* serializer, PerfStatsTail* tail, Call original) {
    void* result = original();
    PerfStatsTail local;
    PerfStatsTail& t = tail ? *tail : local;
    get32(reader_of(serializer), &t.x1);
    get32(reader_of(serializer), &t.x2);
    return result;
}

// ---- outgoing bodies ---------------------------------------------------------------------------------------------
// PrUserLogin success: one byte after the body, the game time phase (1..4). Failure: nothing.
inline void append_login_time(void* serializer, bool success, int phase) {
    if (success) put8(writer_of(serializer), (uint32_t)phase);
}

// QuestInfo: the restored definitions lack the KR display order; equal priority = 0.
inline void append_quest_info(void* serializer) { put16(writer_of(serializer), 0); }

// PcAddNpc: the 6 bytes 627 expects before each entry's nested job list. NPC kinds 1..13 carry the existing
// required-level field as the level (0,0,1,0,255,0), all others get zeros.
inline bool npc_uses_legacy_level(uint8_t kind) { return kind >= 1 && kind <= 13; }
inline void npc_state_bytes(uint8_t kind, uint8_t out[6]) {
    static const uint8_t legacy[6] = {0, 0, 1, 0, 255, 0};
    for (int i = 0; i < 6; i++) out[i] = npc_uses_legacy_level(kind) ? legacy[i] : 0;
}

// ---- PcDynamicP2PFreqPacket to the connection that logs in ------------------------------------------------------
// What the 580 KR login route 0x554B20 does at 0x55540D..0x555580 and the password route 0x627240 does not: copy the
// 80 u32 of the P2P frequency manager and send them to the same connection.
//   get      0x50DFA0  thiscall(ecx=manager 0x9644E8, u32 out[80]) retn 4 -> al; 0 when the manager is not ready
//                      (byte 0x96425B == 0): then nothing is sent, as in the original
//   create   0x439070  cdecl() -> PcDynamicP2PFreqPacket (0x154 bytes, reference count 0, table at +20) or null
//   enqueue  0x7625A0  thiscall(ecx=connection, packet) retn 4: consumes one reference
//   release  0x401CE0  thiscall(ecx=packet): at 0 the server destroys the object with its own allocator
// Reference counting as in the original: +1 held by the caller, +1 for the enqueue, release of the held one.
const int kP2PFreqCount = 80;
const int kP2PFreqTableOffset = 20;

struct P2PFreqFns {
    char(__fastcall* get)(void* manager, void* edx_unused, uint32_t* out80);
    void*(__cdecl* create)();
    int(__fastcall* enqueue)(void* conn, void* edx_unused, void* packet);
    int(__fastcall* release)(void* packet, void* edx_unused);
};

enum P2PFreqResult { kP2PFreqSent = 0, kP2PFreqNotReady, kP2PFreqNoMemory };

inline void add_packet_ref(void* packet) { _InterlockedIncrement((volatile long*)((uint8_t*)packet + 4)); }

inline P2PFreqResult send_p2p_freq(void* conn, void* manager, const P2PFreqFns& fns) {
    uint32_t freq[kP2PFreqCount];
    if (!fns.get(manager, nullptr, freq)) return kP2PFreqNotReady;
    uint8_t* p = (uint8_t*)fns.create();
    if (!p) return kP2PFreqNoMemory;
    add_packet_ref(p);  // held by this function
    memcpy(p + kP2PFreqTableOffset, freq, sizeof(freq));
    add_packet_ref(p);  // consumed by the enqueue
    fns.enqueue(conn, nullptr, p);
    fns.release(p, nullptr);
    return kP2PFreqSent;
}

// ---- StockCarDef::Write for the KR 48-slot layout ---------------------------------------------------------------
struct StockFns {
    void*(__cdecl* serialize_string)(void* serializer, const void* cstring_field);  // 0x4028E0
    void(__cdecl* serialize_object)(void* serializer, uint32_t value);              // 0x40A730
};
const int kStockLegacySlots = 42;
const int kStockKrSlots = 48;

// Same record layout as 0x4AC6C0 (variation records of 184 bytes, 42 u32 equipment slots at +12, a trailing u16 at
// +180), with kStockKrSlots-kStockLegacySlots empty u32 slots written after the equipment slots, which is where
// cache627-stock.py inserts EMPTY_KR_SLOTS. Returns what the original returns (the last write's result).
int stock_car_def_write(const uint8_t* self, void* serializer, const StockFns& fns);

}  // namespace gs
}  // namespace rc627
