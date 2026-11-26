// rc627gs area "mission": what other areas may ask it (h_mission.cpp).
#pragma once
#include <cstdint>

namespace rc627 {
namespace gs {

// The 8 byte object id a McEvent of type 4 carried (read by the area's McEvent reader hook, switch mission_event).
// False when this packet object had none.
bool mission_event_item(void* packet, uint64_t* item);

}  // namespace gs
}  // namespace rc627
