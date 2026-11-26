// Helpers for tests that read a whole 32-bit PE file (GameServer.exe given on the command line, AuctionAgent.exe found
// next to it in the backup tree): bytes at a virtual address, the import behind an IAT slot, every `FF 15 <slot>` in
// the file, and running a few bytes of code.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "gs_test.h"

namespace pe_test {

struct Pe {
    std::vector<uint8_t> file;
    uint32_t u32(size_t o) const { uint32_t v = 0; if (o + 4 <= file.size()) memcpy(&v, file.data() + o, 4); return v; }
    uint16_t u16(size_t o) const { uint16_t v = 0; if (o + 2 <= file.size()) memcpy(&v, file.data() + o, 2); return v; }
    size_t header() const { return u32(0x3C); }
    uint32_t base() const { return u32(header() + 24 + 28); }
    bool ok() const { return file.size() > 0x200 && u32(header()) == 0x00004550; }
    // file offset of a virtual address backed by file data, or (size_t)-1
    size_t offset(uint32_t va, size_t n) const {
        const size_t first = header() + 24 + u16(header() + 20);
        for (unsigned i = 0; i < u16(header() + 6); i++) {
            const size_t h = first + 40 * (size_t)i;
            const uint32_t rva = u32(h + 12), raw_size = u32(h + 16), raw = u32(h + 20);
            if (va >= base() + rva && va + n <= base() + rva + raw_size && (size_t)raw + (va - base() - rva) + n <= file.size())
                return (size_t)raw + (va - base() - rva);
        }
        return (size_t)-1;
    }
    bool is(uint32_t va, const uint8_t* bytes, size_t n) const {
        const size_t o = offset(va, n);
        return o != (size_t)-1 && memcmp(file.data() + o, bytes, n) == 0;
    }
    template <size_t N>
    bool is(uint32_t va, const uint8_t (&bytes)[N]) const { return is(va, bytes, N); }
    std::string text(uint32_t va) const {
        std::string s;
        for (size_t o = offset(va, 1); o != (size_t)-1 && o < file.size() && file[o]; o++) s += (char)file[o];
        return s;
    }
    // "dll!function" imported through the IAT slot at `slot_va`, or "" (imports by ordinal give "dll!#")
    std::string import_at(uint32_t slot_va) const {
        const uint32_t dir = u32(header() + 24 + 96 + 8);
        if (!dir) return "";
        for (uint32_t d = base() + dir;; d += 20) {
            const size_t o = offset(d, 20);
            if (o == (size_t)-1) return "";
            const uint32_t ilt = u32(o), name = u32(o + 12), iat = u32(o + 16);
            if (!name) return "";
            for (uint32_t i = 0;; i++) {
                const size_t t = offset(base() + (ilt ? ilt : iat) + 4 * i, 4);
                if (t == (size_t)-1 || !u32(t)) break;
                if (base() + iat + 4 * i != slot_va) continue;
                const uint32_t thunk = u32(t);
                return text(base() + name) + "!" + ((thunk & 0x80000000u) ? std::string("#") : text(base() + thunk + 2));
            }
        }
    }
    // virtual addresses of every `FF 15 <slot_va>` in the first (code) section
    std::vector<uint32_t> import_calls(uint32_t slot_va) const {
        std::vector<uint32_t> found;
        const size_t h = header() + 24 + u16(header() + 20);
        const uint32_t rva = u32(h + 12), raw_size = u32(h + 16), raw = u32(h + 20);
        uint8_t pattern[6] = {0xFF, 0x15};
        memcpy(pattern + 2, &slot_va, 4);
        for (size_t o = raw; o + 6 <= (size_t)raw + raw_size && o + 6 <= file.size(); o++)
            if (memcmp(file.data() + o, pattern, 6) == 0) found.push_back(base() + rva + (uint32_t)(o - raw));
        return found;
    }
};

inline Pe load(const std::string& path) {
    Pe pe;
    std::ifstream in(path, std::ios::binary);
    if (in) pe.file.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return pe;
}

// ...\GameServer\GameServer.exe -> ...\Agent\Auction\AuctionAgent.exe (the layout of backup-original and of a server tree)
inline std::string auction_agent_path() {
    if (!rc627_test_exe()) return "";
    std::string path = rc627_test_exe();
    const size_t cut = path.rfind("GameServer");
    const size_t cut2 = cut == std::string::npos || cut == 0 ? std::string::npos : path.rfind("GameServer", cut - 1);
    if (cut2 == std::string::npos) return "";
    return path.substr(0, cut2) + "Agent\\Auction\\AuctionAgent.exe";
}

// Runs: push ebp / mov ebp,esp / push 12345678h / xor eax,eax / <six bytes> / ecx = ebp - esp / eax |= ecx << 8 / leave / ret.
// Returns eax; the bits above the low byte are the stack imbalance the six bytes left.
inline uint32_t run_call_replacement(const uint8_t* six) {
    uint8_t code[] = {0x55, 0x8B, 0xEC, 0x68, 0x78, 0x56, 0x34, 0x12, 0x33, 0xC0, 0, 0, 0, 0, 0, 0,
                      0x8B, 0xCD, 0x2B, 0xCC, 0xC1, 0xE1, 0x08, 0x0B, 0xC1, 0x8B, 0xE5, 0x5D, 0xC3};
    memcpy(code + 10, six, 6);
    void* mem = VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!mem) return 0xFFFFFFFFu;
    memcpy(mem, code, sizeof(code));
    const uint32_t result = ((uint32_t(__cdecl*)())mem)();
    VirtualFree(mem, 0, MEM_RELEASE);
    return result;
}

}  // namespace pe_test
