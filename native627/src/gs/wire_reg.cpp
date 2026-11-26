#include "wire_reg.h"

#include <cstring>

namespace rc627 {
namespace gs {
namespace {
#pragma pack(push, 4)
struct Locator {
    uint32_t signature, offset, cd_offset;
    const void* type;
    const void* hierarchy;
};
struct Hierarchy {
    uint32_t signature, attributes, base_count;
    const void* const* bases;
};
#pragma pack(pop)
}  // namespace

uint32_t class_opcode(const char* name) {
    uint32_t a = 0, b = 0;
    for (const unsigned char* p = (const unsigned char*)name; *p; ++p) {
        a = (a + *p) % 65521;
        b = (b + a) % 65521;
    }
    const uint32_t v = (b << 16) | a;
    return (v == 0 || v == 0xFFFFFFFFu) ? 1 : v;
}

bool make_type_descriptor(TypeDescriptor& td, const void* type_info_vftable, const char* class_name) {
    const size_t n = strlen(class_name);
    if (n == 0 || n + 7 > sizeof(td.name)) return false;  // ".?AU" + name + "@@" + NUL
    memset(&td, 0, sizeof(td));
    td.type_info_vftable = type_info_vftable;
    memcpy(td.name, ".?AU", 4);
    memcpy(td.name + 4, class_name, n);
    memcpy(td.name + 4 + n, "@@", 3);
    return true;
}

bool derive_class(DerivedClass& out, const void* model_vftable, int slots, const char* class_name) {
    if (!model_vftable || slots < 1 || slots > kMaxVtableSlots) return false;
    const void* const* model = (const void* const*)model_vftable;
    const Locator* loc = (const Locator*)model[-1];
    if (!loc || loc->signature != 0 || loc->offset != 0 || loc->cd_offset != 0 || !loc->type || !loc->hierarchy)
        return false;
    const Hierarchy* h = (const Hierarchy*)loc->hierarchy;
    if (h->signature != 0 || h->attributes != 0 || h->base_count < 1 || h->base_count > (uint32_t)kMaxBaseClasses ||
        !h->bases)
        return false;
    const TypeDescriptor* model_type = (const TypeDescriptor*)loc->type;
    if (!make_type_descriptor(out.type, model_type->type_info_vftable, class_name)) return false;

    out.self_base.type = &out.type;
    out.self_base.contained = h->base_count;
    out.self_base.mdisp = 0;
    out.self_base.pdisp = -1;
    out.self_base.vdisp = 0;
    out.self_base.attributes = 0x40;  // BCD_HASPCHD, as every class of the EXE
    out.self_base.hierarchy = &out.hierarchy;
    memset(out.bases, 0, sizeof(out.bases));
    out.bases[0] = &out.self_base;
    for (uint32_t i = 0; i < h->base_count; i++) out.bases[1 + i] = h->bases[i];
    out.hierarchy.signature = 0;
    out.hierarchy.attributes = 0;
    out.hierarchy.base_count = h->base_count + 1;
    out.hierarchy.bases = out.bases;
    out.locator.signature = 0;
    out.locator.offset = 0;
    out.locator.cd_offset = 0;
    out.locator.type = &out.type;
    out.locator.hierarchy = &out.hierarchy;
    memset(out.vftable_block, 0, sizeof(out.vftable_block));
    out.vftable_block[0] = &out.locator;
    for (int i = 0; i < slots; i++) out.vftable_block[1 + i] = model[i];
    return true;
}

}  // namespace gs
}  // namespace rc627
