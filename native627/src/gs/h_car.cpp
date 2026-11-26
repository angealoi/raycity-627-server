// rc627gs area "car" (stage 3).
//   acquire_car       PqAcquireCar 0x43F3A0 / PqGiftCar 0x43F7F0: the 627 digest string removed (patch list B10, B12)
//   pr_acquire_car    PrAcquireCar vtable slot 0x8D9DB0 -> DLL writer: u32 X, the shared 580 body, the car name (C02)
//   car_upgrade_info  PcGetCarUpgradeInfo vtable slot 0x8D7460 -> DLL writer: u8 notifyType first (C01)
//   ocparam_car       OcParamCar::Write 0x456F30: 48 equipment slots (D04; reaches clients inside PcUpdateDisplayCar);
//                     the cells 42..47 carry what the area "slot48" kept for the object (event XML), else 0
// The two shared 580 writers 0x45F1A0 (24 classes) and 0x41E690 (2 classes) are not touched: only the vtable slot of
// the one class is replaced, and the replacement calls the shared writer.
// Prototype: packets627-wire.js (acquire/gift/PrAcquireCar; live-verified with Frida). C01 and D04 have no prototype.
#include <vector>

#include "../codec/car_codec.h"
#include "../common/log.h"
#include "gs.h"
#include "h_slot48.h"
#include "h_upgrade.h"
#include "hook_table_car.h"
#include "hook_table_wire.h"
#include "wire_car.h"

namespace rc627 {
namespace gs {
namespace {

typedef int(__fastcall* Method1)(void* self, void* edx, void* a);  // thiscall(this, one stack arg) retn 4
typedef void*(__cdecl* WriteWideFn)(void* serializer, const void* cstring_field);

__declspec(thread) std::vector<uint8_t>* t_keep = nullptr;

// ---- incoming -----------------------------------------------------------------------------------------------------
struct AdaptSpec {
    const char* name;
    NormalizeFn normalize;
    Method1 original;
    volatile long logged;
};

// Returns the original's result; `converted` tells whether the 580 reader saw (and consumed) a converted body.
int adapt_entry(AdaptSpec& spec, void* self, void* serializer, bool* converted) {
    *converted = false;
    if (!is_client(in_conn())) return spec.original(self, nullptr, serializer);
    if (!t_keep) t_keep = new std::vector<uint8_t>();  // lives as long as the thread: see adapt_incoming
    AdaptReport rep;
    int result = adapt_incoming(serializer, spec.normalize, *t_keep, &rep,
                                [&]() { return spec.original(self, nullptr, serializer); });
    if (rep.outcome == kAdaptConverted && rep.complete) {
        *converted = true;
        if (InterlockedIncrement(&spec.logged) <= 3)
            log_printf("adapt %s: converted %u -> %u bytes (first 3 logged)", spec.name, (unsigned)rep.input_bytes,
                       (unsigned)rep.legacy_bytes);
    } else if (rep.outcome == kAdaptConverted) {
        log_printf("adapt %s: converted body (%u -> %u bytes) not fully consumed by the 580 reader", spec.name,
                   (unsigned)rep.input_bytes, (unsigned)rep.legacy_bytes);
    } else {
        log_printf("adapt %s: request %s: %s [input %u bytes]", spec.name,
                   rep.outcome == kAdaptDropped ? "dropped" : "rejected", rep.message.c_str(),
                   (unsigned)rep.input_bytes);
    }
    return result;
}

AdaptSpec g_acquire = {"acquire_car", codec::normalize_acquire_car, nullptr, 0};
AdaptSpec g_gift = {"gift_car", codec::normalize_gift_car, nullptr, 0};

// car id of the last PqAcquireCar read on a connection, for the X of its PrAcquireCar reply
KeyedSlots<uint32_t> g_car_id;

int __fastcall hook_acquire_read(void* packet, void*, void* serializer) {
    bool converted;
    void* conn = in_conn();
    int result = adapt_entry(g_acquire, packet, serializer, &converted);
    // request +60 = u16 car id (read by the 580 reader); the reply of this request is written in the send loop of
    // the same connection
    if (converted) g_car_id.put((uintptr_t)conn, *(const uint16_t*)((const uint8_t*)packet + 60));
    return result;
}

int __fastcall hook_gift_read(void* packet, void*, void* serializer) {
    bool converted;
    return adapt_entry(g_gift, packet, serializer, &converted);
}

void forget_connection(void* conn) { g_car_id.erase((uintptr_t)conn); }

// ---- PrAcquireCar slot ---------------------------------------------------------------------------------------------
volatile long g_pr_acquire_logged = 0;

int __fastcall slot_pr_acquire_write(void* packet, void*, void* serializer) {
    const Method1 shared = (Method1)kSharedResultWrite.addr;
    void* conn = out_conn();
    if (!is_client(conn)) return shared(packet, nullptr, serializer);
    uint32_t car_id = 0;
    const bool known = g_car_id.take((uintptr_t)conn, &car_id);
    const int result = pr_acquire_car_write(packet, serializer, car_id,
                                            [&]() { return shared(packet, nullptr, serializer); },
                                            (WriteWideFn)kSerializeString.addr);
    if (InterlockedIncrement(&g_pr_acquire_logged) <= 3)
        log_printf("car: PrAcquireCar written for 627 (X=%u%s, result %u, flag %u) (first 3 logged)", (unsigned)car_id,
                   known ? "" : " [no request seen on this connection]",
                   (unsigned)*(const uint32_t*)((const uint8_t*)packet + 20),
                   (unsigned)*((const uint8_t*)packet + 24));
    return result;
}

// ---- PcGetCarUpgradeInfo slot ---------------------------------------------------------------------------------------
volatile long g_upgrade_info_logged = 0;
// notifyType announced for a packet object by the area "upgrade" (h_upgrade.h): 2 = undo done, 3 = changed
KeyedSlots<uint8_t, 64> g_notify_type;

int __fastcall slot_car_upgrade_info_write(void* packet, void*, void* serializer) {
    const Method1 shared = (Method1)kCarInfoWrite.addr;
    uint8_t notify_type = 0;
    // taken even when the peer is not a client, so that no entry outlives its packet
    const bool announced = g_notify_type.take((uintptr_t)packet, &notify_type);
    if (!is_client(out_conn())) return shared(packet, nullptr, serializer);
    if (announced || InterlockedIncrement(&g_upgrade_info_logged) <= 3)
        log_printf("car: PcGetCarUpgradeInfo written for 627 with notifyType %u%s", (unsigned)notify_type,
                   announced ? " (car upgrade change / undo)" : " (first 3 logged)");
    return car_upgrade_info_write(serializer, notify_type, [&]() { return shared(packet, nullptr, serializer); });
}

// ---- OcParamCar ------------------------------------------------------------------------------------------------------
Method1 g_ocparam_write = nullptr;
volatile long g_ocparam_logged = 0;

int __fastcall hook_ocparam_write(void* object, void*, void* serializer) {
    if (!is_client(out_conn())) return g_ocparam_write(object, nullptr, serializer);
    // cells 42..47: the items the event XML gave this display car (area "slot48"), else empty
    Slot48CarExt ext;
    const bool extended = slot48_display_ext(object, &ext);
    if (InterlockedIncrement(&g_ocparam_logged) <= 3)
        log_printf("car: OcParamCar written with %d equipment slots%s (first 3 logged)", kOcParamCarKrSlots,
                   extended ? ", cells 42..47 from the event XML" : "");
    const OcParamCarFns fns = {(int(__fastcall*)(void*, void*, void*))kOcParamBaseWrite.addr,
                               (WriteWideFn)kSerializeString.addr,
                               (void*(__cdecl*)(void*, const void*))kOcParamTailWrite.addr};
    return ocparam_car_write48((const uint8_t*)object, serializer, fns, extended ? &ext : nullptr);
}

}  // namespace

void car_upgrade_info_notify(void* packet, uint8_t notify_type) { g_notify_type.put((uintptr_t)packet, notify_type); }

// Switches of this area (development only): acquire_car, pr_acquire_car, car_upgrade_info, ocparam_car.
bool install_car() {
    bool ok = true;
    if (dev_switch(L"acquire_car")) {
        ok = detour(kPqAcquireCarRead, (Method1)hook_acquire_read, &g_acquire.original) && ok;
        ok = detour(kPqGiftCarRead, (Method1)hook_gift_read, &g_gift.original) && ok;
        at_session_end(forget_connection);
    }
    if (dev_switch(L"pr_acquire_car")) {
        ok = expect(kSharedResultWrite) && expect(kSerializeString) && ok;
        ok = patch_u32("PrAcquireCar_slot2(0x45F1A0->DLL)", kPrAcquireCarSlot.addr, (uint32_t)kSharedResultWrite.addr,
                       (uint32_t)(uintptr_t)slot_pr_acquire_write) &&
             ok;
    }
    if (dev_switch(L"car_upgrade_info")) {
        ok = expect(kCarInfoWrite) && expect(kPrGetCarInfoSlot) && ok;
        ok = patch_u32("PcGetCarUpgradeInfo_slot2(0x41E690->DLL)", kCarUpgradeInfoSlot.addr,
                       (uint32_t)kCarInfoWrite.addr, (uint32_t)(uintptr_t)slot_car_upgrade_info_write) &&
             ok;
    }
    if (dev_switch(L"ocparam_car")) {
        ok = expect(kOcParamBaseWrite) && expect(kOcParamTailWrite) && expect(kSerializeString) && ok;
        ok = detour(kOcParamCarWrite, (Method1)hook_ocparam_write, &g_ocparam_write) && ok;
    }
    return ok;
}

}  // namespace gs
}  // namespace rc627
