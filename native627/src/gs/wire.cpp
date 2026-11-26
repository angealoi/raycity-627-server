#include "wire.h"

#include <cstring>

namespace rc627 {
namespace gs {
namespace {
inline uint16_t rd16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
inline uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
}  // namespace

int stock_car_def_write(const uint8_t* self, void* serializer, const StockFns& fns) {
    // 0x4AC6C0, written from the IDA pseudocode; the numbers in comments are its offsets
    put16(writer_of(serializer), rd16(self + 12));
    const uint16_t group = rd16(self + 20);
    void* named = fns.serialize_string(serializer, self + 16);  // sub_4028E0(serializer, this+16)
    put16(writer_of(named), group);
    put32(writer_of(named), rd32(self + 24));
    put8(writer_of(named), self[28]);
    const uint32_t count = (rd32(self + 36) - rd32(self + 32)) / 184;
    int result = put32(writer_of(serializer), count);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* rec = (const uint8_t*)(uintptr_t)rd32(self + 32) + 184 * (size_t)i;
        fns.serialize_object(serializer, rd32(rec));  // sub_40A730(serializer, rec[0])
        put16(writer_of(serializer), rd16(rec + 4));
        put16(writer_of(serializer), rd16(rec + 6));
        put16(writer_of(serializer), rd16(rec + 8));
        for (int j = 0; j < kStockLegacySlots; j++) put32(writer_of(serializer), rd32(rec + 12 + 4 * j));
        for (int j = kStockLegacySlots; j < kStockKrSlots; j++) put32(writer_of(serializer), 0);
        result = put16(writer_of(serializer), rd16(rec + 180));
    }
    return result;
}

}  // namespace gs
}  // namespace rc627
