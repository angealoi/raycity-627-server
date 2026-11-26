// rc627 codec: channel list "timeEnvironment" attribute. Port of time_change627_wire.py (encode_channel_time) minus
// the zlib calls, which the caller supplies (the server has zlib 1.2.3 linked in). No Win32.
//
// Container ("compression wrapper", decode_resources.decode_wrapper): 'S', flag, u32 adler32(plain, start 0),
// [u32 seed if flag&2], [u32 plain size if flag&1], data. Only flag == 1 (zlib, no mask) is converted.
// Payload: binary XML, see decode_resources.binary_xml: node = str tag, str text, u32 nattr, nattr*(str,str),
// u32 nchild, children; str = u32 UTF-16 units + units.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rc627 {
namespace codec {

// zlib.adler32(data, 0): the container starts the checksum at 0, not at 1.
uint32_t adler32_start0(const uint8_t* data, size_t n);

struct WrapperView {
    uint32_t checksum = 0;
    uint32_t plain_size = 0;
    const uint8_t* deflated = nullptr;
    size_t deflated_size = 0;
};

// Accepts only flag == 1. `err` receives the reason on failure.
bool wrapper_parse(const uint8_t* data, size_t n, WrapperView& out, std::string& err);

// 'S' 0x01 adler32 plain_size deflated
std::vector<uint8_t> wrapper_build(uint32_t checksum, uint32_t plain_size, const uint8_t* deflated, size_t n);

// Parses `payload` as the server list tree, sets timeEnvironment=<phase> on every serverlist/server/channel and
// re-encodes it. Fails (err) unless the tree consumes the whole payload, the root is "serverlist" and at least
// one server/channel exists, as in the Python.
bool channel_add_time_environment(const uint8_t* payload, size_t n, int phase, std::vector<uint8_t>& out,
                                  std::string& err);

}  // namespace codec
}  // namespace rc627
