// rc627gs: what the area "upgrade" (car upgrade change / undo) uses from the area "car".
//
// PcGetCarUpgradeInfo has no member for the notifyType the 627 client reads first (the 580 object is two smart
// pointers); the writer of the area "car" (h_car.cpp, vtable slot 0x8D7460) sends 0 unless a value was announced for
// the packet object here. The value is taken (forgotten) when the packet is written.
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

// h_car.cpp. Call before the packet is queued; any thread.
void car_upgrade_info_notify(void* packet, uint8_t notify_type);

}  // namespace gs
}  // namespace rc627
