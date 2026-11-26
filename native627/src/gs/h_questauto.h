// rc627gs area "questauto": what the QqReward body adapter of the area "wire" (h_wire.cpp, switch quest_reward)
// needs from it, so that a quest reward request with the 627 flag autoComplete = 1 is no longer dropped (N07).
#pragma once
#include "wire.h"

namespace rc627 {
namespace gs {

// The normaliser h_wire.cpp uses for QqReward: the one that accepts autoComplete = 1 while the development switch
// quest_autocomplete is on (default), else the old one that drops such a request.
NormalizeFn questauto_reward_normalizer();
// Before the body is read: is it a well-formed 627 body with autoComplete = 1?
bool questauto_reward_peek(void* serializer);
// After the body was read into `packet` on this thread: remembered until the quest reward handler (0x698070) runs
// for the same packet object, which happens on the same thread inside the same onPacket call.
void questauto_reward_read(void* packet, bool auto_complete);

}  // namespace gs
}  // namespace rc627
