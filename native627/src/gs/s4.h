// rc627gs: helpers shared by the stage 4 feature areas (hacksuspect, shutdown, checktitle, resultcodes, refund,
// upgrade, rune): session fields, a per-connection tick, packet classes made by the DLL, the forced log-out.
// Implemented in h_s4.cpp (area "s4", no switch). Not Win32-free: the testable parts of each area are in wire_<area>.h.
#pragma once
#include <windows.h>

#include <cstdint>
#include <map>

#include "gs.h"
#include "reg.h"

namespace rc627 {
namespace gs {
namespace s4 {

// ---- ClientTcpCommunicator fields (static: specs-20261125\login-route-and-recvloop.md 2.2, handler pseudocode) ----
const uintptr_t kConnAlive = 28;            // u32, 1 = connected (0x765210)
const uintptr_t kConnAccountState = 0xA64;  // i16
const uintptr_t kConnUserInfo = 0xAE0;      // UserInfo holder; its first dword is the UserInfo object or null
const uintptr_t kConnBirthYear = 0xC46;     // u16, OUT @BirthYear of InitFromAS / InitFromLocal
const uintptr_t kConnHackFlag = 4012;       // u8, non-zero = the server is about to end the session
const uintptr_t kUserInfoMoney = 48;        // UserInfo +48 = money

inline uint32_t conn_u32(void* conn, uintptr_t off) { return *(const uint32_t*)((const uint8_t*)conn + off); }
inline uint32_t character_id(void* conn) { return conn_u32(conn, kConnCharacter); }
inline uint32_t account_id(void* conn) { return conn_u32(conn, kConnAccount); }
inline uint32_t network_id(void* conn) { return conn_u32(conn, kConnNetworkId); }
inline uint16_t birth_year(void* conn) { return *(const uint16_t*)((const uint8_t*)conn + kConnBirthYear); }
inline void* user_info(void* conn) { return *(void* const*)((const uint8_t*)conn + kConnUserInfo); }
// connected, logged in (network id set), not being ended
inline bool logged_in(void* conn) {
    return is_client(conn) && conn_u32(conn, kConnAlive) == 1 && network_id(conn) != 0 &&
           *((const uint8_t*)conn + kConnHackFlag) == 0;
}
// logged in and a character is loaded
inline bool in_game(void* conn) { return logged_in(conn) && character_id(conn) != 0 && user_info(conn) != nullptr; }

// ---- tick --------------------------------------------------------------------------------------------------------
// `fn(conn, now_ms)` runs about once a second for every logged-in client connection, on the worker thread that
// serves that connection's timer (the same thread context as its packet handlers). Register from install_<area>().
void at_tick(void (*fn)(void* conn, uint64_t now_ms));
inline uint64_t now_ms() { return GetTickCount64(); }

// ---- packet classes of the DLL -----------------------------------------------------------------------------------
// A class derived from the::Packet (5 slots). `read` / `write` replace slots 1 / 2 when not null; both are
// thiscall(ecx=packet, serializer) retn 4, written as int __fastcall f(void* packet, void*, void* serializer).
// Ring only (reg::at_init). Null (logged) on failure.
typedef int(__fastcall* BodyFn)(void* packet, void* edx_unused, void* serializer);
DerivedClass* make_class(const char* name, BodyFn read, BodyFn write);
// Registers the class (factory: cdecl(), returns a new object; a send-only class still needs one because the
// registrar stores it) and, when `handler` is not null, its handler in the client main group.
bool register_class(DerivedClass* cls, const char* name, void* factory, uint32_t opcode, void* handler);
inline void* new_packet(DerivedClass* cls, size_t size) { return reg::new_packet(size, cls->vftable()); }

// ---- [GS.kick] ------------------------------------------------------------------------------------------------------
// Forced log-out with a source name and line of the DLL (lines >= 90000 are the DLL's).
void kick(void* conn, const wchar_t* source, int line);

// ---- a value per connection, any thread ----------------------------------------------------------------------------
template <class V>
class ConnMap {
    SRWLOCK lock_ = SRWLOCK_INIT;
    std::map<void*, V> map_;

public:
    // f(V&) runs under the lock; the entry is created when missing
    template <class F>
    auto with(void* conn, F f) -> decltype(f(*(V*)nullptr)) {
        AcquireSRWLockExclusive(&lock_);
        struct Unlock {
            SRWLOCK* l;
            ~Unlock() { ReleaseSRWLockExclusive(l); }
        } u{&lock_};
        return f(map_[conn]);
    }
    void erase(void* conn) {
        AcquireSRWLockExclusive(&lock_);
        map_.erase(conn);
        ReleaseSRWLockExclusive(&lock_);
    }
};

}  // namespace s4
}  // namespace gs
}  // namespace rc627
