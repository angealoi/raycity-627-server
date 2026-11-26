// Shared pieces of gs_tests.exe. The executable is built from tests\gs_tests*.cpp, src\gs\wire*.cpp and
// src\codec\*.cpp (build.cmd, wildcards), so a new area adds tests by adding tests\gs_tests_<area>.cpp:
//
//   #include "gs_test.h"
//   #include "../src/gs/wire_<area>.h"
//   RC627_TEST(area_something) { ... CHECK(...); }
//
// Tests register themselves; nothing else has to be edited. `rc627_test_exe()` is the path of the original
// GameServer.exe given on the command line (or null), for tests that read bytes of the EXE.
// x86 only: the fake serializer objects use 32-bit pointers, as in GameServer.exe.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

extern int g_fail, g_checks;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        g_checks++;                                                                   \
        if (!(cond)) { g_fail++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

struct Rc627TestReg {
    Rc627TestReg(const char* name, void (*fn)());
};
#define RC627_TEST(name)                                     \
    static void rc627_test_##name();                         \
    static Rc627TestReg rc627_reg_##name(#name, rc627_test_##name); \
    static void rc627_test_##name()
const char* rc627_test_exe();
// Bytes of the EXE file at a virtual address (ImageBase 0x400000); false when not backed by file data.
bool rc627_test_exe_bytes(uint32_t va, size_t n, std::vector<uint8_t>& out);

// ---- fake writer: records the bytes the serializer writes, one vtable slot per width (+28 u8, +32 u16, +36 u32,
// +40 bytes), as the server's writer ---------------------------------------------------------------------------------
extern std::vector<uint8_t> g_bytes;
extern std::vector<int> g_widths;  // width of each write call in order
extern void* g_vt[11];
struct FakeWriter { void** vt; };
struct FakeSerializer { void* pad[4]; void* writer; };  // +16 = writer / stream
void reset();

// ---- fake reader stream (cursor/end layout used by adapt_incoming) -------------------------------------------------
struct FakeStream { uint32_t pad; uint8_t* cursor; uint8_t* end; };

std::vector<uint8_t> seq(size_t n, int start);
void u32le(std::vector<uint8_t>& v, uint32_t x);
