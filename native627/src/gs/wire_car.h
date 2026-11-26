// rc627gs area "car": serializer-level pieces (Win32-free, unit tested in tests\gs_tests_car.cpp).
// Also holds two small helpers that the areas "mission", "run" and "misc" of the same author reuse: the raw reads of
// the receive stream and KeyedSlots (a value remembered for a connection or a packet object).
#pragma once
#include <intrin.h>

#include "wire.h"

namespace rc627 {
namespace gs {

// ---- receive stream: the reads wire.h does not have (same vtable, see wire.h) -----------------------------------
typedef void*(__fastcall* GetBytesFn)(void* reader, void* edx_unused, void* destination, int length);
inline void get8(void* reader, uint8_t* out) { ((GetFn)vtable_of(reader)[2])(reader, nullptr, out); }
inline void get_bytes(void* reader, void* out, int n) { ((GetBytesFn)vtable_of(reader)[5])(reader, nullptr, out, n); }

// ---- a value kept for a key (connection or packet object) between two hooks ----------------------------------------
// Fixed size, no allocation, spin lock (the hooks run on the server's worker threads). A new key takes the next slot
// in turn, so an entry that is never read again is simply overwritten later; a key that is put again is replaced in
// place. Key 0 is "empty".
template <class V, int N = 256>
class KeyedSlots {
    struct Slot {
        uintptr_t key;
        V value;
    };
    Slot slots_[N];
    unsigned next_;
    volatile long lock_;

    void lock() {
        while (_InterlockedExchange(&lock_, 1) != 0) _mm_pause();
    }
    void unlock() { _InterlockedExchange(&lock_, 0); }
    int find(uintptr_t key) const {
        for (int i = 0; i < N; i++)
            if (slots_[i].key == key) return i;
        return -1;
    }

public:
    KeyedSlots() : slots_(), next_(0), lock_(0) {}
    void put(uintptr_t key, const V& value) {
        if (!key) return;
        lock();
        int i = find(key);
        if (i < 0) i = (int)(next_++ % (unsigned)N);
        slots_[i].key = key;
        slots_[i].value = value;
        unlock();
    }
    bool get(uintptr_t key, V* out) {
        if (!key) return false;
        lock();
        const int i = find(key);
        if (i >= 0) *out = slots_[i].value;
        unlock();
        return i >= 0;
    }
    bool take(uintptr_t key, V* out) {  // get and forget
        if (!key) return false;
        lock();
        const int i = find(key);
        if (i >= 0) {
            *out = slots_[i].value;
            slots_[i].key = 0;
        }
        unlock();
        return i >= 0;
    }
    void erase(uintptr_t key) {
        V unused;
        take(key, &unused);
    }
};

// ---- PrAcquireCar 0x1DA704A2 (GS -> client; patch list C02) ---------------------------------------------------------
// 580 object (0x20 bytes): +20 u32 result, +24 u8 rentExtended, +28 CString car name (constructed empty by every
// creation site, filled by the handler 0x608F30 on success; the 580 writer does not send it).
// 580 wire (shared writer 0x45F1A0): u32 +20, u8 +24.   627 reader 0x434382: u32 X, u32 result, u8, wstring name.
// X has no room in the object. The value sent is the car id of the request (u16 at request +60), which is what
// the JS prototype sent when the live client accepted the reply; the specification's own value is 0 ("meaning not
// confirmed"). `original()` is the 580 writer on (packet, serializer); `write_wide` is 0x4028E0.
const int kPrAcquireCarNameOffset = 28;
template <class Original, class WriteWide>
int pr_acquire_car_write(void* packet, void* serializer, uint32_t x, Original original, WriteWide write_wide) {
    put32(writer_of(serializer), x);
    const int result = original();
    write_wide(serializer, (const uint8_t*)packet + kPrAcquireCarNameOffset);
    return result;
}

// ---- PcGetCarUpgradeInfo 0x467F073D (GS -> client; C01) ----------------------------------------------------------
// 580 wire (writer 0x41E690, shared with PrGetCarInfo): Object(+20), Object(+24). 627 reader 0x443D38 reads a u8
// notifyType first. 0 = plain information (2 / 3 open the upgrade change / undo windows: features E09, E10 will set
// them; the 580 object has no member for it).
template <class Original>
int car_upgrade_info_write(void* serializer, uint8_t notify_type, Original original) {
    put8(writer_of(serializer), notify_type);
    return original();
}

// ---- OcParamCar 0x13FA03B9 (object inside PcUpdateDisplayCar; D04) ----------------------------------------------
// 580 writer 0x456F30, rewritten from its code. kr = the 627 layout: 48 equipment slots instead of 42, i.e. 24 zero
// bytes after the 168 bytes at +28 and 6 zero bytes after the 42 bytes at +704. Everything else is byte identical
// (the option run-length list and the float list are valid for the 627 reader as they are).
struct OcParamCarFns {
    int(__fastcall* base_write)(void* self, void* edx_unused, void* serializer);  // 0x456B50 OcParamBase
    void*(__cdecl* write_wide)(void* serializer, const void* cstring_field);     // 0x4028E0
    void*(__cdecl* write_tail)(void* serializer, const void* block);             // 0x4B1CC0 (28 bytes at +804)
};
const int kOcParamCarLegacySlots = 42;
const int kOcParamCarKrSlots = 48;

inline int ocparam_car_write(const uint8_t* self, void* serializer, const OcParamCarFns& fns, bool kr) {
    static const uint8_t zeros[4 * (kOcParamCarKrSlots - kOcParamCarLegacySlots)] = {};
    auto u16at = [&](int off) { uint16_t v; memcpy(&v, self + off, 2); return (uint32_t)v; };
    auto u32at = [&](int off) { uint32_t v; memcpy(&v, self + off, 4); return v; };

    fns.base_write((void*)self, nullptr, serializer);
    void* w = writer_of(serializer);
    put8(w, self[24]);
    put16(w, u16at(26));
    put_bytes(w, self + 28, 4 * kOcParamCarLegacySlots);
    if (kr) put_bytes(w, zeros, 4 * (kOcParamCarKrSlots - kOcParamCarLegacySlots));
    const uint32_t options = u32at(196);
    put32(w, options);
    put_bytes(w, self + 200, (int)(4 * options));
    put_bytes(w, self + 704, kOcParamCarLegacySlots);
    if (kr) put_bytes(w, zeros, kOcParamCarKrSlots - kOcParamCarLegacySlots);
    put8(w, self[746]);
    void* s1 = fns.write_wide(serializer, self + 748);
    put16(writer_of(s1), u16at(752));
    put16(writer_of(s1), u16at(754));
    void* s2 = fns.write_wide(s1, self + 756);
    put16(writer_of(s2), u16at(760));
    put8(writer_of(s2), self[762]);
    put32(writer_of(s2), u32at(764));
    void* s3 = fns.write_wide(s2, self + 768);
    put8(writer_of(s3), self[772]);
    put8(writer_of(s3), self[773]);
    // floats at +776: trailing 0.0 values are not sent (at most 7 values)
    int count = 7;
    for (int i = 6; i >= 0; --i) {
        float f;
        memcpy(&f, self + 776 + 4 * i, 4);
        if (!(f == 0.0f)) break;
        count = i;
    }
    put8(writer_of(serializer), (uint32_t)count);
    for (int j = 0; j < count; j++) put32(writer_of(serializer), u32at(776 + 4 * j));
    void* s4 = fns.write_tail(serializer, self + 804);
    put32(writer_of(s4), u32at(832));
    put16(writer_of(s4), u16at(836));
    return put32(writer_of(s4), u32at(840));
}

}  // namespace gs
}  // namespace rc627
