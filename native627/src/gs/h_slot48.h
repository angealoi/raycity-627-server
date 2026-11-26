// rc627gs area "slot48": what the areas "wire" (PqNewCharacter reader) and "car" (OcParamCar writer) ask it.
#pragma once
#include <cstdint>

#include "wire_slot48.h"

namespace rc627 {
namespace gs {

// True once the PqNewCharacter object is 0xEC bytes and the handler reads 48 cells (switch slot48_newchar). Only
// then may the reader hook write the cells 42..47 behind the 580 object.
bool slot48_newchar_enabled();

// The items of the cells 42..47 the event XML gave a display car (object = OcParamCar / OcParamDisplayCar).
bool slot48_display_ext(const void* object, Slot48CarExt* out);

}  // namespace gs
}  // namespace rc627
