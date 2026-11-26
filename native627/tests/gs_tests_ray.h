// Shared by tests\gs_tests_{play,bonus,questauto}.cpp: a fake receive stream with the server's read methods
// (vtable +8 u8, +12 u16, +16 u32, +20 bytes; thiscall, callee pops), a helper that compares a table site with the
// bytes of the original EXE, and a fake packet object.
#pragma once
#include "../src/gs/hook_table.h"
#include "gs_test.h"

struct RayReader {
    void** vt;
    const uint8_t* cursor;
};
inline void* __fastcall ray_r8(void* self, void*, void* dst) {
    RayReader* r = (RayReader*)self;
    memcpy(dst, r->cursor, 1);
    r->cursor += 1;
    return dst;
}
inline void* __fastcall ray_r16(void* self, void*, void* dst) {
    RayReader* r = (RayReader*)self;
    memcpy(dst, r->cursor, 2);
    r->cursor += 2;
    return dst;
}
inline void* __fastcall ray_r32(void* self, void*, void* dst) {
    RayReader* r = (RayReader*)self;
    memcpy(dst, r->cursor, 4);
    r->cursor += 4;
    return dst;
}
inline void* __fastcall ray_rbytes(void* self, void*, void* dst, int n) {
    RayReader* r = (RayReader*)self;
    memcpy(dst, r->cursor, (size_t)n);
    r->cursor += n;
    return dst;
}
inline void** ray_reader_vtable() {
    static void* vt[6] = {nullptr, nullptr, (void*)ray_r8, (void*)ray_r16, (void*)ray_r32, (void*)ray_rbytes};
    return vt;
}

// a zeroed packet-sized buffer (the first 20 bytes stand for the::Packet)
struct RayPacket {
    uint8_t bytes[192];
    RayPacket() { memset(bytes, 0, sizeof(bytes)); }
    void* p() { return bytes; }
    uint32_t& u32(size_t offset) { return *(uint32_t*)(bytes + offset); }
    uint8_t& u8(size_t offset) { return bytes[offset]; }
};

inline bool ray_site_in_exe(const rc627::gs::Site& s) {
    std::vector<uint8_t> b;
    return rc627_test_exe_bytes((uint32_t)s.addr, s.len, b) && memcmp(b.data(), s.bytes, s.len) == 0;
}
