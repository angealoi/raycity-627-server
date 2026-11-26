// rc627gs area "reg": the memory-only parts of packet class registration (Win32-free, unit tested in
// tests\gs_tests_reg.cpp): the opcode of a class name, and MSVC x86 RTTI records for a class that the DLL adds.
//
// How the 580 server identifies packet classes (registrar 0x739090, object 0x9622E4):
//   opcode   = Adler-32 of the registered ASCII name with start value 0 (0x71DBE0(0, name, strlen)); 0 and
//              0xFFFFFFFF become 1. "PrResetSocket" -> 0x2367052E, "PqRemoveRuneItem" -> 0x354D0658.
//   receive  = opcode -> factory (cdecl, no arguments); the transport stores the frame's opcode in the object (+16)
//              and the handler is found by that opcode
//   send     = typeid(*object) -> opcode: the object's vftable[-1] (RTTI complete object locator) -> type
//              descriptor; the registrar's maps are keyed by the ADDRESS of the type descriptor
// So a class added by the DLL needs a type descriptor of its own (make_type_descriptor) and, when objects of it are
// sent, a vftable whose locator points to that descriptor (derive_class).
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

uint32_t class_opcode(const char* name);

#pragma pack(push, 4)
// MSVC `type_info` object as laid out in the EXE's .data: vftable, cached undecorated name, decorated name.
struct TypeDescriptor {
    const void* type_info_vftable;
    void* undecorated;
    char name[72];
};

// The 580 packet classes are structs (".?AUName@@"). False when the name does not fit.
bool make_type_descriptor(TypeDescriptor& td, const void* type_info_vftable, const char* class_name);

const int kMaxVtableSlots = 16;
const int kMaxBaseClasses = 15;

// RTTI and vftable of a class that derives (single, non-virtual inheritance) from an existing class of the EXE.
// One block of plain memory; it must stay alive and at the same address for as long as objects of the class exist.
struct DerivedClass {
    TypeDescriptor type;
    struct {
        uint32_t signature, offset, cd_offset;
        const void* type;
        const void* hierarchy;
    } locator;  // _RTTICompleteObjectLocator
    struct {
        uint32_t signature, attributes, base_count;
        const void* bases;
    } hierarchy;  // _RTTIClassHierarchyDescriptor
    struct {
        const void* type;
        uint32_t contained;
        int32_t mdisp, pdisp, vdisp;
        uint32_t attributes;
        const void* hierarchy;
    } self_base;  // _RTTIBaseClassDescriptor of the class itself
    const void* bases[1 + kMaxBaseClasses];
    const void* vftable_block[1 + kMaxVtableSlots];  // [0] = &locator, then the slots

    void** vftable() { return (void**)&vftable_block[1]; }
};
#pragma pack(pop)

// Fills `out` from the model class's vftable: copies `slots` slots (override them afterwards in out.vftable()),
// builds the class's own type descriptor (same type_info vftable as the model's) and a hierarchy "class_name :
// model : model's bases". False (out untouched in meaning) when the model's records do not look like single
// inheritance RTTI or a limit is exceeded.
bool derive_class(DerivedClass& out, const void* model_vftable, int slots, const char* class_name);

}  // namespace gs
}  // namespace rc627
