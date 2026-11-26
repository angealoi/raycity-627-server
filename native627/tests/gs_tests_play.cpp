// Area "play": play event definitions and history (src\codec\play_codec.h), the three packet bodies and the request
// handler's logic (src\gs\wire_play.h), and the bytes of the original EXE the area relies on.
#include "../src/gs/hook_table_play.h"
#include "../src/gs/hook_table_reg.h"
#include "../src/gs/wire_play.h"
#include "../src/gs/wire_reg.h"
#include "gs_tests_ray.h"

using namespace rc627::gs;
using namespace rc627;

RC627_TEST(play_opcodes) {
    CHECK(class_opcode("PqUpdatePlayEvent") == kOpPqUpdatePlayEvent);
    CHECK(class_opcode("PrUpdatePlayEvent") == kOpPrUpdatePlayEvent);
    CHECK(class_opcode("PcPlayEventLog") == kOpPcPlayEventLog);
}

RC627_TEST(play_definitions) {
    // KR playeventlist.xml: one event, id 1, levels 1..5
    const codec::PlayEventDef* d = codec::play_event_def(1);
    CHECK(d && d->min_level == 1 && d->max_level == 5 && d->max_count == 0);
    CHECK(codec::play_event_def(0) == nullptr && codec::play_event_def(2) == nullptr);
    CHECK(codec::play_decide(1, 1) == codec::PlayDecision::Reply);
    CHECK(codec::play_decide(1, 5) == codec::PlayDecision::Reply);
    CHECK(codec::play_decide(1, 0) == codec::PlayDecision::LevelOutOfRange);
    CHECK(codec::play_decide(1, 6) == codec::PlayDecision::LevelOutOfRange);
    CHECK(codec::play_decide(7, 3) == codec::PlayDecision::UnknownEvent);
}

RC627_TEST(play_log_counts) {
    codec::PlayLog log;
    CHECK(codec::play_log_value(log, 1) == 0);
    CHECK(codec::play_log_add(log, 1) == 1 && codec::play_log_add(log, 1) == 2 && codec::play_log_add(log, 9) == 1);
    CHECK(log.count == 2 && codec::play_log_value(log, 1) == 2 && codec::play_log_value(log, 9) == 1);
    // database rows merged with what the process counted: the larger value per event, new events appended
    codec::PlayLog rows;
    rows.count = 3;
    rows.id[0] = 1; rows.value[0] = 5;
    rows.id[1] = 9; rows.value[1] = 0;
    rows.id[2] = 4; rows.value[2] = 7;
    codec::play_log_merge(log, rows);
    CHECK(log.count == 3 && codec::play_log_value(log, 1) == 5 && codec::play_log_value(log, 9) == 1 &&
          codec::play_log_value(log, 4) == 7);
    // full log: a new event is not counted, known ones still are
    codec::PlayLog full;
    for (uint32_t i = 0; i < (uint32_t)codec::kPlayLogMax; i++) CHECK(codec::play_log_add(full, 100 + i) == 1);
    CHECK(codec::play_log_add(full, 999) == 0 && full.count == codec::kPlayLogMax);
    CHECK(codec::play_log_add(full, 100) == 2);
    full.value[0] = 0x7FFFFFFF;
    CHECK(codec::play_log_add(full, 100) == 0x7FFFFFFF);  // saturates
}

RC627_TEST(play_bodies) {
    // request: one u32 read to +20 (627 writer 0x430793)
    static const uint8_t body[] = {0x01, 0x00, 0x00, 0x00, 0xEE};
    RayReader reader = {ray_reader_vtable(), body};
    FakeSerializer in = {{}, &reader};
    RayPacket request;
    play_scalar_read(request.p(), &in);
    CHECK(request.u32(20) == 1 && reader.cursor == body + 4);

    // reply: one u32 write
    FakeWriter w = {g_vt};
    FakeSerializer out = {{}, &w};
    RayPacket reply;
    reply.u32(20) = 0x11223344;
    reset();
    play_scalar_write(reply.p(), &out);
    static const uint8_t reply_wire[] = {0x44, 0x33, 0x22, 0x11};
    CHECK(g_bytes.size() == 4 && memcmp(g_bytes.data(), reply_wire, 4) == 0 && g_widths.size() == 1 && g_widths[0] == 4);

    // history: u32 count, then (u32 id, u32 value) per entry (627 reader 0x43132E / 0x4B56AE)
    codec::PlayLog log;
    codec::play_log_add(log, 1);
    codec::play_log_add(log, 1);
    codec::play_log_add(log, 7);
    RayPacket history;
    static_assert(sizeof(history.bytes) >= kPlayLogSize, "test packet too small");
    play_log_fill(history.p(), log);
    reset();
    play_log_write(history.p(), &out);
    std::vector<uint8_t> want;
    u32le(want, 2); u32le(want, 1); u32le(want, 2); u32le(want, 7); u32le(want, 1);
    CHECK(g_bytes == want);
    for (int width : g_widths) CHECK(width == 4);
    // no history: count 0 only
    RayPacket empty;
    play_log_fill(empty.p(), codec::PlayLog());
    reset();
    play_log_write(empty.p(), &out);
    CHECK(g_bytes.size() == 4 && g_bytes[0] == 0 && g_bytes[1] == 0 && g_bytes[2] == 0 && g_bytes[3] == 0);
    // a count beyond the object is never written out
    history.u32(20) = 1000;
    reset();
    play_log_write(history.p(), &out);
    CHECK(g_bytes.size() == 4 + 8 * (size_t)codec::kPlayLogMax);
}

namespace {
struct PlayEnv {
    bool has_character = true;
    uint32_t character = 12579, level = 3;
    int released = 0, recorded = 0, replied = 0;
    uint32_t reply_event = 0, record_event = 0, record_character = 0;
    void* released_packet = nullptr;
    int order = 0, record_at = 0, reply_at = 0, release_at = 0;
    bool selected(void*, uint32_t& c, uint32_t& l) {
        c = character;
        l = level;
        return has_character;
    }
    void record(void*, uint32_t c, uint32_t e) { recorded++; record_character = c; record_event = e; record_at = ++order; }
    void reply(void*, uint32_t e) { replied++; reply_event = e; reply_at = ++order; }
    void release(void* p) { released++; released_packet = p; release_at = ++order; }
};
}  // namespace

// The regression this area must never have: a PqUpdatePlayEvent that is not consumed. With the 0.2..0.4 mechanism
// a 627 client was disconnected 2.7 s after field entry when the request was not taken (live, 2026-11-25). Whatever
// the request holds, the handler releases its one reference exactly once and only answers a known event of a racer in
// the event's level range.
RC627_TEST(play_request_always_consumed) {
    int conn = 0;
    {   // the live case: event 1, low level racer
        PlayEnv env;
        RayPacket rq;
        rq.u32(20) = 1;
        CHECK(play_handle_request(env, &conn, rq.p()) == kPlayReplied);
        CHECK(env.released == 1 && env.released_packet == rq.p());
        CHECK(env.recorded == 1 && env.record_character == 12579 && env.record_event == 1);
        CHECK(env.replied == 1 && env.reply_event == 1);
        CHECK(env.record_at == 1 && env.reply_at == 2 && env.release_at == 3);  // released last: the id was read before
    }
    {   // unknown event: consumed, no answer, nothing counted
        PlayEnv env;
        RayPacket rq;
        rq.u32(20) = 77;
        CHECK(play_handle_request(env, &conn, rq.p()) == kPlayUnknownEvent);
        CHECK(env.released == 1 && env.recorded == 0 && env.replied == 0);
    }
    {   // level outside 1..5
        PlayEnv env;
        env.level = 30;
        RayPacket rq;
        rq.u32(20) = 1;
        CHECK(play_handle_request(env, &conn, rq.p()) == kPlayLevelOutOfRange);
        CHECK(env.released == 1 && env.recorded == 0 && env.replied == 0);
    }
    {   // no selected character
        PlayEnv env;
        env.has_character = false;
        RayPacket rq;
        rq.u32(20) = 1;
        CHECK(play_handle_request(env, &conn, rq.p()) == kPlayNoCharacter);
        CHECK(env.released == 1 && env.recorded == 0 && env.replied == 0);
    }
    // every event id a client could send
    for (uint32_t id : {0u, 1u, 2u, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
        PlayEnv env;
        RayPacket rq;
        rq.u32(20) = id;
        play_handle_request(env, &conn, rq.p());
        CHECK(env.released == 1);
    }
}

RC627_TEST(play_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, play EXE byte test skipped\n"); return; }
    std::vector<uint8_t> b;
    for (const Site* s : {&kFieldEnterWrite, &kHandlePacket, &kFrameDecode, &kPacketByStamp, &kPacketDeletingDtor,
                          &kPacketLocatorSlot, &kPacketLocator, &kPacketHierarchy})
        CHECK(ray_site_in_exe(*s));
    // onPacket: thiscall, ONE stack argument (retn 4); its first test is the byte at connection +4012 (0xFAC)
    static const uint8_t ret4[] = {0xC2, 0x04, 0x00};
    CHECK(rc627_test_exe_bytes(0x55305C, 3, b) && memcmp(b.data(), ret4, 3) == 0);
    static const uint8_t flag[] = {0x0F, 0xB6, 0x88, 0xAC, 0x0F, 0x00, 0x00};
    CHECK(rc627_test_exe_bytes(0x552845, sizeof(flag), b) && memcmp(b.data(), flag, sizeof(flag)) == 0);
    // field entry writer: thiscall, one stack argument
    CHECK(rc627_test_exe_bytes(0x440EA8, 3, b) && memcmp(b.data(), ret4, 3) == 0);
    // the::Packet's deleting destructor (slot 0 of the DLL's classes): thiscall(flags) retn 4, frees through the
    // EXE's operator delete thunk when flags & 1
    static const uint8_t dtor_tail[] = {0x8B, 0x4D, 0x08, 0x83, 0xE1, 0x01, 0x74, 0x0C, 0x8B, 0x55, 0xFC, 0x52, 0xE8};
    CHECK(rc627_test_exe_bytes(0x434938, sizeof(dtor_tail), b) && memcmp(b.data(), dtor_tail, sizeof(dtor_tail)) == 0);
    CHECK(rc627_test_exe_bytes(0x434952, 3, b) && memcmp(b.data(), ret4, 3) == 0);
    // the::Packet's vftable is the model: slot 0 is that destructor
    CHECK(kPacketVtbl.bytes[0] == 0x20 && kPacketVtbl.bytes[1] == 0x49 && kPacketVtbl.bytes[2] == 0x43 &&
          (uint32_t)kPacketDeletingDtor.addr == 0x434920);
    // level: the quest start condition 0x6AB5F0 takes connection +0xAE0 (0x5511E0: add eax,0AE0h), its first dword
    // (CharacterInfo) and reads the level as a word at +40: mov dx, word [ecx+28h]
    static const uint8_t holder[] = {0x05, 0xE0, 0x0A, 0x00, 0x00};
    CHECK(rc627_test_exe_bytes(0x5511EA, sizeof(holder), b) && memcmp(b.data(), holder, sizeof(holder)) == 0);
    static const uint8_t level[] = {0x66, 0x8B, 0x51, 0x28};
    CHECK(rc627_test_exe_bytes(0x6AB661, sizeof(level), b) && memcmp(b.data(), level, sizeof(level)) == 0);
}

// The RTTI records the DLL builds for a class of its own (wire_reg.h derive_class), exercised by the compiler's real
// run-time: typeid finds the DLL's type descriptor (this is how the server's opcode lookup 0x739830 identifies an
// object that is sent) and a dynamic_cast to an unrelated class gives null without touching anything invalid (this
// is what the quest / mission pre-dispatch 0x6A6190 / 0x6823D0 does with EVERY packet of the client main group
// before the handler group is searched). x86 RTTI records have the same layout in the 580 EXE's compiler.
#include <typeinfo>

namespace {
struct RttiModel {
    virtual ~RttiModel() {}
    virtual int f() { return 41; }
    int x = 0;
};
struct RttiUnrelated : RttiModel {
    int f() override { return 42; }
};
__declspec(noinline) RttiUnrelated* cast_unrelated(RttiModel* p) { return dynamic_cast<RttiUnrelated*>(p); }
__declspec(noinline) const std::type_info& type_of(RttiModel* p) { return typeid(*p); }
__declspec(noinline) void* most_derived(RttiModel* p) { return dynamic_cast<void*>(p); }
}  // namespace

RC627_TEST(play_class_under_real_rtti) {
    RttiModel* object = new RttiModel();
    RttiModel* volatile hidden = object;
    void** model = *(void***)object;
    static DerivedClass d;
    CHECK(derive_class(d, model, 2, "PqUpdatePlayEvent"));
    CHECK(cast_unrelated(hidden) == nullptr);             // the model itself, for comparison
    *(void***)object = d.vftable();                       // the object is now of the DLL's class
    CHECK((const void*)&type_of(hidden) == (const void*)&d.type);
    CHECK(strcmp(type_of(hidden).raw_name(), ".?AUPqUpdatePlayEvent@@") == 0);
    CHECK(cast_unrelated(hidden) == nullptr);
    CHECK(most_derived(hidden) == (void*)object);
    CHECK(hidden->f() == 41);                             // the model's slots were copied
    *(void***)object = model;
    delete object;
}
