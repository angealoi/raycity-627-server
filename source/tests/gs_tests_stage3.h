// Helpers shared by tests\gs_tests_car.cpp, gs_tests_mission.cpp and gs_tests_run.cpp (stage 3 areas car, mission,
// run, misc): the golden file of the JS prototype, a fake receive stream, and checks on the bytes of the original EXE.
#pragma once
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../src/codec/login_codec.h"
#include "gs_test.h"

namespace stage3 {

// ---- golden cases (tests\golden\cases_car_mission.tsv, written by gen_golden_car_mission.js from packets627-wire.js)
struct GoldenCase {
    std::string fn, name, status, payload;
    std::vector<uint8_t> input;
};

inline std::vector<uint8_t> from_hex(const std::string& s) {
    std::vector<uint8_t> v;
    for (size_t i = 0; i + 1 < s.size(); i += 2) v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), nullptr, 16));
    return v;
}
inline std::string to_hex(const std::vector<uint8_t>& v) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (uint8_t b : v) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}

// The file sits next to this header: <tests>\golden\cases_car_mission.tsv.
inline const std::vector<GoldenCase>& golden() {
    static std::vector<GoldenCase> cases;
    static bool loaded = false;
    if (loaded) return cases;
    loaded = true;
    std::string path = __FILE__;
    const size_t slash = path.find_last_of("\\/");
    path = (slash == std::string::npos ? std::string(".") : path.substr(0, slash)) + "\\golden\\cases_car_mission.tsv";
    std::ifstream in(path, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> f;
        size_t p = 0;
        for (int i = 0; i < 4; i++) {
            const size_t t = line.find('\t', p);
            if (t == std::string::npos) break;
            f.push_back(line.substr(p, t - p));
            p = t + 1;
        }
        if (f.size() != 4) continue;
        GoldenCase c;
        c.fn = f[0]; c.name = f[1]; c.input = from_hex(f[2]); c.status = f[3]; c.payload = line.substr(p);
        cases.push_back(c);
    }
    if (cases.empty()) fprintf(stderr, "gs_tests: cannot read %s\n", path.c_str());
    return cases;
}

// Runs every golden case of `fn` through `normalize`; returns the number of cases compared (0 = file missing).
inline int run_golden(const char* fn, rc627::codec::Result (*normalize)(const uint8_t*, size_t)) {
    int compared = 0, ok_cases = 0;
    for (const GoldenCase& c : golden()) {
        if (c.fn != fn) continue;
        compared++;
        static const uint8_t none = 0;
        const rc627::codec::Result r = normalize(c.input.empty() ? &none : c.input.data(), c.input.size());
        const bool ok = r.status == rc627::codec::Status::Ok;
        const std::string status = ok ? "ok" : "error";
        const std::string payload = ok ? to_hex(r.out) : r.message;
        g_checks++;
        if (status != c.status || payload != c.payload) {
            g_fail++;
            fprintf(stderr, "FAIL golden %s/%s: got %s '%.80s', JS %s '%.80s'\n", fn, c.name.c_str(), status.c_str(),
                    payload.c_str(), c.status.c_str(), c.payload.c_str());
        }
        if (ok) ok_cases++;
    }
    CHECK(compared > 0);  // the golden file was found and has cases of this function
    CHECK(ok_cases > 0);
    return compared;
}

// ---- fake receive stream with the reader vtable of the server (+8 u8, +12 u16, +16 u32, +20 bytes) --------------------
struct Reader {
    void** vt;
    const uint8_t* cursor;
    const uint8_t* end;
};
inline std::vector<int>& reads() { static std::vector<int> r; return r; }
inline void* rd_n(void* self, void* dst, int n) {
    Reader* r = (Reader*)self;
    memcpy(dst, r->cursor, (size_t)n);
    r->cursor += n;
    reads().push_back(n);
    return self;
}
inline void* __fastcall rd8(void* self, void*, void* dst) { return rd_n(self, dst, 1); }
inline void* __fastcall rd16(void* self, void*, void* dst) { return rd_n(self, dst, 2); }
inline void* __fastcall rd32(void* self, void*, void* dst) { return rd_n(self, dst, 4); }
inline void* __fastcall rdbytes(void* self, void*, void* dst, int n) { return rd_n(self, dst, n); }
inline void** reader_vtable() {
    static void* vt[6] = {0, 0, (void*)rd8, (void*)rd16, (void*)rd32, (void*)rdbytes};
    return vt;
}

// ---- original EXE --------------------------------------------------------------------------------------------------
inline bool exe_is(uint32_t va, const uint8_t* bytes, size_t n) {
    std::vector<uint8_t> b;
    return rc627_test_exe_bytes(va, n, b) && memcmp(b.data(), bytes, n) == 0;
}
template <size_t N>
bool exe_is(uint32_t va, const uint8_t (&bytes)[N]) { return exe_is(va, bytes, N); }
// the function ends with `mov esp,ebp / pop ebp / ret N` at `ret_va` (N = 0: plain ret)
inline bool exe_ret(uint32_t ret_va, int n) {
    static const uint8_t leave[] = {0x8B, 0xE5, 0x5D};
    if (!exe_is(ret_va - 3, leave)) return false;
    if (n == 0) { static const uint8_t r[] = {0xC3}; return exe_is(ret_va, r); }
    const uint8_t r[] = {0xC2, (uint8_t)n, 0x00};
    return exe_is(ret_va, r, 3);
}
// a 4 byte slot (vtable entry) holds `value`
inline bool exe_slot(uint32_t slot_va, uint32_t value) {
    uint8_t b[4];
    memcpy(b, &value, 4);
    return exe_is(slot_va, b, 4);
}
// RTTI class name of a vtable (".?AUName@@" -> "Name"): vtable[-1] -> complete object locator +12 -> type
// descriptor +8 = decorated name
inline std::string exe_rtti_name(uint32_t vtable) {
    std::vector<uint8_t> b;
    uint32_t locator = 0, descriptor = 0;
    if (!rc627_test_exe_bytes(vtable - 4, 4, b)) return "";
    memcpy(&locator, b.data(), 4);
    if (!rc627_test_exe_bytes(locator + 12, 4, b)) return "";
    memcpy(&descriptor, b.data(), 4);
    if (!rc627_test_exe_bytes(descriptor + 8, 64, b)) return "";
    std::string name((const char*)b.data(), strnlen((const char*)b.data(), 64));
    if (name.size() > 6 && name.compare(0, 4, ".?AU") == 0 && name.compare(name.size() - 2, 2, "@@") == 0)
        return name.substr(4, name.size() - 6);
    return name;
}
// how often the dword `value` occurs in the EXE file (vtable references of a function)
inline int exe_dword_count(uint32_t value) {
    static std::vector<uint8_t> file;
    if (file.empty() && rc627_test_exe()) {
        std::ifstream in(rc627_test_exe(), std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    int count = 0;
    for (size_t i = 0; i + 4 <= file.size(); i++)
        if (memcmp(&file[i], &value, 4) == 0) count++;
    return count;
}

}  // namespace stage3
