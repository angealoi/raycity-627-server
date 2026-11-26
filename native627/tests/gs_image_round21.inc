// Part of gs_image_test.cpp (included there): round 21, area "skillresult", on the mapped GameServer image with the
// patches of the DLL applied (specs-20261125\native-round21-skill-result-remap.md).
//   writer     the PrImproveSkill writer is called the way the send loop calls it (through slot 2 of the class's
//              vtable, thiscall with the archive as its one argument) for every result value: the server's own body
//              runs behind the detour and writes into a fake archive. The wire carries the value (+14h, u16) and the
//              result in 627 numbers; the packet object keeps its 580 value; four bytes of stack are removed.
//   guard      an object of another class given to the same function is written unchanged.
// Not run here: the PqImproveSkill handler 0x6533D0 (database) and the real send loop.
// Uses r12::read_log / log_has.
#include "../src/gs/hook_table_skillresult.h"
#include "../src/gs/wire_skillresult.h"

namespace r21 {

namespace sr = rc627::gs;

static unsigned char g_out[32];
static size_t g_out_len = 0;
static void* g_writer_seen = nullptr;
static void out(const void* p, size_t n) {
    if (g_out_len + n <= sizeof(g_out)) memcpy(g_out + g_out_len, p, n);
    g_out_len += n;
}
// the archive's writer: thiscall with one pushed value, slot +1Ch = u8, slot +20h = u16
static int __fastcall w8(void* self, void*, uint32_t v) { g_writer_seen = self; out(&v, 1); return 8; }
static int __fastcall w16(void* self, void*, uint32_t v) { g_writer_seen = self; out(&v, 2); return 16; }
static void* g_vt[9] = {0, 0, 0, 0, 0, 0, 0, (void*)w8, (void*)w16};
struct Writer { void** vt; };
struct Archive { void* pad[4]; Writer* writer; };
static Writer g_writer = {g_vt};
static Archive g_archive = {{}, &g_writer};

// thiscall(object, archive) ret 4 through the vtable slot; *moved = how far esp is off afterwards
static int write_reply(void* object, int* moved) {
    void* archive = &g_archive;
    const uint32_t target = *(uint32_t*)sr::kImproveWriteSlot.addr;
    uint32_t before = 0, after = 0;
    int result = 0;
    g_out_len = 0;
    memset(g_out, 0xEE, sizeof(g_out));
    __asm {
        mov before, esp
        push archive
        mov ecx, object
        call target
        mov after, esp
        mov result, eax
    }
    *moved = (int)(after - before);
    return result;
}

static void test_writer() {
    CHECK(*(unsigned char*)0x435400 == 0xE9 && in_dll(call_target(0x435400)));
    CHECK(memcmp((void*)sr::kImproveWriteBody.addr, sr::kImproveWriteBody.bytes, sr::kImproveWriteBody.len) == 0);  // behind the detour: the server's
    CHECK(*(uint32_t*)sr::kImproveWriteSlot.addr == 0x435400);  // the slot is not changed, the function is
    // the handler that makes the reply is the server's
    CHECK(memcmp((void*)sr::kImproveCodeDone.addr, sr::kImproveCodeDone.bytes, sr::kImproveCodeDone.len) == 0);
    CHECK(memcmp((void*)sr::kImproveCodeDefault.addr, sr::kImproveCodeDefault.bytes, sr::kImproveCodeDefault.len) == 0);

    unsigned char object[0x18], before[0x18];
    for (unsigned result = 0; result < 256; result++) {
        memset(object, 0xEE, sizeof(object));
        put32at(object, (uint32_t)sr::kPrImproveSkillVtbl);
        const uint16_t value = (uint16_t)(0x1200 + result);
        memcpy(object + 0x14, &value, 2);
        object[0x16] = (unsigned char)result;
        memcpy(before, object, sizeof(object));
        int moved = -1;
        const int answer = write_reply(object, &moved);
        const unsigned char want = (unsigned char)((result >= 6 && result <= 9) ? result + 1 : result);
        CHECK(moved == 0 && answer == 8);  // one argument removed; eax is what the last write returned
        CHECK(g_out_len == 3 && memcmp(g_out, &value, 2) == 0 && g_out[2] == want);
        CHECK(want == sr::improve_result_627((uint8_t)result));
        CHECK(memcmp(object, before, sizeof(object)) == 0);  // the packet object keeps the 580 value
        CHECK(g_writer_seen == &g_writer);
    }
    // the values the two 580 servers really send
    static const struct { unsigned char sent, wire; } rows[] = {{4, 4}, {6, 7}, {7, 8}, {8, 9}, {9, 10}};
    for (const auto& row : rows) {
        memset(object, 0, sizeof(object));
        put32at(object, (uint32_t)sr::kPrImproveSkillVtbl);
        object[0x14] = 2;  // the 25th live run: level 2, result 6
        object[0x16] = row.sent;
        int moved = -1;
        write_reply(object, &moved);
        CHECK(moved == 0 && g_out_len == 3 && g_out[0] == 2 && g_out[1] == 0 && g_out[2] == row.wire);
        // written twice (a second pass over the same packet): the same bytes again
        write_reply(object, &moved);
        CHECK(moved == 0 && g_out_len == 3 && g_out[2] == row.wire && object[0x16] == row.sent);
    }
    // guard: another class's object through the same function is not converted
    memset(object, 0, sizeof(object));
    put32at(object, (uint32_t)sr::kPrImproveSkillVtbl + 4);
    object[0x14] = 0x34; object[0x15] = 0x12; object[0x16] = 6;
    int moved = -1;
    write_reply(object, &moved);
    CHECK(moved == 0 && g_out_len == 3 && g_out[0] == 0x34 && g_out[1] == 0x12 && g_out[2] == 6);
}

static void test_skillresult(size_t log_start) {
    test_writer();

    char* log = r12::read_log(log_start);
    CHECK(log != nullptr);
    CHECK(r12::log_has(log, "skillresult: skill_result_remap=1: PrImproveSkill writer 0x435400 detoured"));
    CHECK(r12::log_has(log, "(580 6 done -> 7, 7 failed -> 8, 8 -> 9, 9 -> 10; 4 and everything below 6 unchanged)"));
    CHECK(r12::log_has(log, "skillresult: PrImproveSkill result 6 -> 7 for the 627 client, value 4614 (converted #1)"));
    CHECK(r12::log_has(log, "skillresult: PrImproveSkill result 9 -> 10 for the 627 client, value 4617 (converted #4)"));
    CHECK(r12::log_has(log, "skillresult: PrImproveSkill result 0 sent as it is #1 (first 5 logged)"));
    CHECK(!r12::log_has(log, "sent as it is #6"));
    CHECK(r12::log_has(log, "skillresult: writer 0x435400 called for an object with vtable 0x008D92B0 #1, not converted"));
    CHECK(!r12::log_has(log, "area skillresult: FAILED"));
    free(log);
}

}  // namespace r21
