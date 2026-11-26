// rc627 codec: pure 627 -> 580 body normalisers. No Win32, no allocation beyond std::vector.
// Ported from login627-codec.js (the rule prototype); error strings are kept identical so the golden comparison
// covers the failure class and message too. Input starts after the opcode.
// One deliberate difference from the JS (reanalysis N04): normalize_new_character accepts non-zero values in the
// 627-only equipment slots 42..47 and discards them (the JS refuses the request). tests\golden\cases_native.tsv
// holds the expectations for that; the JS and cases.tsv stay as they are.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rc627 {
namespace codec {

enum class Status {
    Ok,           // `out` holds the 580-shaped body
    Error,        // malformed body (JS: plain Error)
    Unsupported,  // well-formed 627 body the 580 server cannot represent (JS: Unsupported627Packet)
};

struct Result {
    Status status = Status::Error;
    std::vector<uint8_t> out;  // valid when status == Ok
    std::string message;       // valid when status != Ok
    std::string note;          // optional, status == Ok: what the conversion left out (for the log); empty = nothing
};

Result normalize_login(const uint8_t* in, size_t n);
Result normalize_new_character(const uint8_t* in, size_t n);
Result normalize_change_stage(const uint8_t* in, size_t n);
Result normalize_buy_car(const uint8_t* in, size_t n);
Result normalize_quest_reward(const uint8_t* in, size_t n);

}  // namespace codec
}  // namespace rc627
