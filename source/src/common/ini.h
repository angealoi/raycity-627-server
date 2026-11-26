// rc627 common: <exe dir>\rc627.ini reader. Missing file/key -> the caller's default.
#pragma once
#include <cstddef>

namespace rc627 {

// True when rc627.ini exists next to the host EXE.
bool ini_exists();

// [features] <name> = 1|0|true|false|on|off|yes|no
bool ini_feature(const wchar_t* name, bool default_value);

int ini_int(const wchar_t* section, const wchar_t* key, int default_value);

// Returns the number of characters copied (excluding the terminator).
size_t ini_string(const wchar_t* section, const wchar_t* key, const wchar_t* default_value, wchar_t* out,
                  size_t capacity);

}  // namespace rc627
