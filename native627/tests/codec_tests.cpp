// Golden comparison of the C++ codec against output captured from login627-codec.js (see golden\gen_golden.js).
// usage: codec_tests.exe [path\to\cases.tsv ...] [--override path\to\cases_native.tsv ...]
// An override file lists the cases where the native codec deliberately differs from the JS prototype (see
// golden\gen_native_overrides.py): a line with the same fn/case as a golden line replaces that expectation, any other
// line is an additional case. An override that equals the golden line it replaces is an error (stale override).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "../src/codec/channel_codec.h"
#include "../src/codec/clock_codec.h"
#include "../src/codec/login_codec.h"

using namespace rc627::codec;

static std::vector<uint8_t> from_hex(const std::string& s) {
    std::vector<uint8_t> v;
    v.reserve(s.size() / 2);
    for (size_t i = 0; i + 1 < s.size(); i += 2) v.push_back((uint8_t)strtoul(s.substr(i, 2).c_str(), nullptr, 16));
    return v;
}

static std::string to_hex(const std::vector<uint8_t>& v) {
    static const char* d = "0123456789abcdef";
    std::string s;
    s.reserve(v.size() * 2);
    for (uint8_t b : v) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}

static bool split(const std::string& line, std::vector<std::string>& f) {
    f.clear();
    size_t p = 0;
    for (int i = 0; i < 4; i++) {
        size_t t = line.find('\t', p);
        if (t == std::string::npos) return false;
        f.push_back(line.substr(p, t - p));
        p = t + 1;
    }
    f.push_back(line.substr(p));
    return true;
}

// clock: input = u64 LE now (ms) + 4 * u32 LE seconds, payload = one byte phase
static Result run_clock(const uint8_t* in, size_t n) {
    Result r;
    if (n != 24) { r.status = Status::Error; r.message = "bad clock input"; return r; }
    int64_t now = 0;
    for (int i = 7; i >= 0; i--) now = (now << 8) | in[i];
    int cycle[4];
    for (int i = 0; i < 4; i++) cycle[i] = (int)((uint32_t)in[8 + 4 * i] | ((uint32_t)in[9 + 4 * i] << 8) |
                                                  ((uint32_t)in[10 + 4 * i] << 16) | ((uint32_t)in[11 + 4 * i] << 24));
    r.status = Status::Ok;
    r.out.push_back((uint8_t)game_time_phase(now, cycle));
    return r;
}

// channel: input = one byte phase + plain payload. The reference's error text is not compared.
static Result run_channel(const uint8_t* in, size_t n) {
    Result r;
    if (n < 1) { r.status = Status::Error; r.message = "bad channel input"; return r; }
    std::string err;
    if (channel_add_time_environment(in + 1, n - 1, in[0], r.out, err)) { r.status = Status::Ok; return r; }
    r.status = Status::Error;
    r.message = err;
    return r;
}

// Reads one case file into `out` (fields: fn, case, inputHex, status, payload). False after a message on error.
static bool load(const std::string& path, std::vector<std::vector<std::string>>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { fprintf(stderr, "cannot open %s\n", path.c_str()); return false; }
    std::string line;
    std::vector<std::string> f;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (!split(line, f)) { fprintf(stderr, "bad line in %s\n", path.c_str()); return false; }
        out.push_back(f);
    }
    return true;
}

int main(int argc, char** argv) {
    std::vector<std::string> paths, override_paths;
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--override") {
            if (++i >= argc) { fprintf(stderr, "--override needs a path\n"); return 2; }
            override_paths.push_back(argv[i]);
        } else {
            paths.push_back(argv[i]);
        }
    }
    if (paths.empty()) paths.push_back("golden\\cases.tsv");
    std::map<std::string, Result (*)(const uint8_t*, size_t)> fns = {
        {"login", normalize_login}, {"newchar", normalize_new_character}, {"stage", normalize_change_stage},
        {"buycar", normalize_buy_car}, {"quest", normalize_quest_reward}, {"clock", run_clock},
        {"channel", run_channel}};

    std::vector<std::vector<std::string>> cases, native;
    for (const std::string& path : paths)
        if (!load(path, cases)) return 2;
    for (const std::string& path : override_paths)
        if (!load(path, native)) return 2;

    // overrides by "fn\tcase"; the ones that match a golden line replace it, the rest are appended
    std::map<std::string, size_t> override_at;
    for (size_t i = 0; i < native.size(); i++) {
        const std::string key = native[i][0] + "\t" + native[i][1];
        if (override_at.count(key)) { fprintf(stderr, "override %s listed twice\n", key.c_str()); return 2; }
        override_at[key] = i;
    }
    std::vector<bool> used(native.size(), false);
    int replaced = 0, added = 0;
    for (std::vector<std::string>& f : cases) {
        auto ov = override_at.find(f[0] + "\t" + f[1]);
        if (ov == override_at.end()) continue;
        const std::vector<std::string>& o = native[ov->second];
        if (o[2] != f[2]) {
            fprintf(stderr, "override %s/%s: input differs from the golden case\n", f[0].c_str(), f[1].c_str());
            return 2;
        }
        if (o[3] == f[3] && o[4] == f[4]) {
            fprintf(stderr, "override %s/%s equals the golden expectation (stale)\n", f[0].c_str(), f[1].c_str());
            return 2;
        }
        used[ov->second] = true;
        f = o;
        replaced++;
    }
    for (size_t i = 0; i < native.size(); i++)
        if (!used[i]) { cases.push_back(native[i]); added++; }

    std::map<std::string, int> pass, fail;
    int total = 0, bad = 0;
    for (const std::vector<std::string>& f : cases) {
        auto it = fns.find(f[0]);
        if (it == fns.end()) { fprintf(stderr, "unknown fn %s\n", f[0].c_str()); return 2; }
        std::vector<uint8_t> input = from_hex(f[2]);
        Result r = it->second(input.data(), input.size());
        const char* st = r.status == Status::Ok ? "ok" : r.status == Status::Unsupported ? "unsupported" : "error";
        std::string got = r.status == Status::Ok ? to_hex(r.out) : r.message;
        total++;
        const bool message_matters = f[0] != "channel";
        if (f[3] == st && (r.status != Status::Ok && !message_matters ? true : f[4] == got)) { pass[f[0]]++; continue; }
        fail[f[0]]++;
        if (++bad <= 10)
            fprintf(stderr, "MISMATCH %s/%s: want %s '%.80s' got %s '%.80s'\n", f[0].c_str(), f[1].c_str(),
                    f[3].c_str(), f[4].c_str(), st, got.c_str());
    }
    for (auto& kv : pass) printf("%-8s pass %d fail %d\n", kv.first.c_str(), kv.second, fail[kv.first]);
    if (!override_paths.empty())
        printf("native overrides: %d golden expectations replaced, %d cases added\n", replaced, added);
    printf("total %d cases, %d mismatches\n", total, bad);
    return bad ? 1 : 0;
}
