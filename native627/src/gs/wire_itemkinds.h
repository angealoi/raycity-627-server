// rc627gs / rc627aa area "itemkinds": which class of the 580 item definition loader receives each item kind of the
// KR 627 item cache. Header only and Win32-free (rc627aa.dll includes it too); tests\gs_tests_itemkinds.cpp.
//
// The loader (GameServer 0x4D3E40, AuctionAgent 0x4708D0; the same code) dispatches on the kind (column 2 of
// GetItemList, definition +22):
//   kind 301..305, 310..315, 321          -> ItemDefItem, by range compares in front of the table
//   kind 1..201                           -> index table (GameServer 0x4D5C10, AuctionAgent 0x4726A0; byte per
//                                            kind - 1) -> one of 8 cases
//   everything else, and table value 7    -> "Unhandled item": no definition
// The 627 client does not choose a class from the kind: the cache carries each definition with its class name
// (data04, the::Object archive), so the class the KR server used is read from the KR cache rows. kKrItemKinds below
// is that census (analysis-v2\20-client627\data-cache\cache-rows\data04.obj_at_*.csv, 15,015 definitions).
#pragma once
#include <cstddef>
#include <cstdint>

namespace rc627 {
namespace gs {

const size_t kItemKindTableSize = 201;  // kinds 1..201

enum ItemKindCase : uint8_t {
    kKindItem = 0,        // ItemDefItem 0x3C bytes: class byte +20 = 0, +56 = column 9
    kKindQuestStart = 1,  // ItemDefQuestStart: + (+60) column 22
    kKindCharm = 2,       // ItemDefCharm: + (+60, +62) columns 23, 24
    kKindEnchant = 3,     // ItemDefEnchant: + list +60 (GetEnchantList)
    kKindSaverRune = 4,   // ItemDefSaverRune: + rune lists +60
    kKindEquip = 5,       // ItemDefEquip 0x78 bytes: class byte +20 = 1, +56..+78 columns 10..16, 18..20, option lists +80
    kKindBingo = 6,       // ItemDefBingo: class byte +20 = 2
    kKindUnhandled = 7,   // no definition
};

// The table entries this area changes (126 / 127 -> 5 is the older patch of the area "appearance").
struct ItemKindPatch {
    uint16_t kind;
    uint8_t from, to;
};
static const ItemKindPatch kItemKindPatches[] = {
    {39, kKindUnhandled, kKindItem},    // PlayAlone ticket (20752, 20766, 20767, 20875)
    {128, kKindUnhandled, kKindEquip},  // cell 45 "driver"
    {129, kKindUnhandled, kKindEquip},  // cell 46 (turbo charger)
    {130, kKindUnhandled, kKindEquip},  // cell 47 (T part)
};
const size_t kItemKindPatchCount = sizeof(kItemKindPatches) / sizeof(kItemKindPatches[0]);
static const ItemKindPatch kAppearanceKindPatches[] = {{126, kKindUnhandled, kKindEquip}, {127, kKindUnhandled, kKindEquip}};

// Every kind of the KR cache with the class the KR server gave it and the number of definitions.
struct KrItemKind {
    uint16_t kind;
    uint8_t cls;  // ItemKindCase
    uint16_t count;
};
static const KrItemKind kKrItemKinds[] = {
    {1, kKindItem, 24},     {2, kKindItem, 385},     {3, kKindItem, 27},      {4, kKindItem, 1143},
    {5, kKindQuestStart, 25}, {6, kKindItem, 16},    {7, kKindItem, 2},       {8, kKindItem, 4},
    {9, kKindItem, 22},     {10, kKindCharm, 149},   {11, kKindEnchant, 12},  {12, kKindItem, 4},
    {13, kKindItem, 2},     {14, kKindItem, 6},      {15, kKindItem, 162},    {16, kKindItem, 309},
    {18, kKindItem, 11},    {19, kKindItem, 4},      {20, kKindItem, 4},      {21, kKindItem, 2},
    {22, kKindItem, 60},    {23, kKindItem, 2},      {24, kKindItem, 7},      {26, kKindItem, 18},
    {27, kKindItem, 1},     {28, kKindItem, 185},    {29, kKindItem, 116},    {30, kKindCharm, 1},
    {31, kKindItem, 6},     {32, kKindItem, 1},      {33, kKindItem, 1},      {34, kKindItem, 10},
    {35, kKindItem, 1},     {36, kKindSaverRune, 8}, {37, kKindItem, 3},      {38, kKindItem, 1},
    {39, kKindItem, 4},
    {101, kKindEquip, 509}, {102, kKindEquip, 453},  {103, kKindEquip, 1078}, {104, kKindEquip, 655},
    {105, kKindEquip, 639}, {106, kKindEquip, 1448}, {107, kKindEquip, 357},  {108, kKindEquip, 663},
    {109, kKindEquip, 987}, {110, kKindEquip, 776},  {111, kKindEquip, 481},  {112, kKindEquip, 768},
    {113, kKindEquip, 629}, {114, kKindEquip, 641},  {115, kKindEquip, 752},  {117, kKindEquip, 97},
    {118, kKindEquip, 30},  {121, kKindEquip, 42},   {122, kKindEquip, 54},   {123, kKindEquip, 42},
    {124, kKindEquip, 142}, {125, kKindEquip, 4},    {126, kKindEquip, 121},  {127, kKindEquip, 2},
    {128, kKindEquip, 1},   {129, kKindEquip, 3},    {130, kKindEquip, 36},
    {201, kKindBingo, 851},
    {301, kKindItem, 1},    {302, kKindItem, 1},     {303, kKindItem, 1},     {304, kKindItem, 1},
    {305, kKindItem, 1},    {310, kKindItem, 2},     {311, kKindItem, 2},     {312, kKindItem, 1},
    {313, kKindItem, 2},    {314, kKindItem, 1},     {315, kKindItem, 2},     {321, kKindItem, 1},
};
const size_t kKrItemKindCount = sizeof(kKrItemKinds) / sizeof(kKrItemKinds[0]);

// The loader's dispatch as a function of the kind and the 201 byte index table: the class that is built.
inline uint8_t item_kind_class(const uint8_t* table, uint16_t kind) {
    if (kind > 305) return (kind >= 310 && kind <= 315) || kind == 321 ? kKindItem : kKindUnhandled;
    if (kind >= 301) return kKindItem;
    if (kind < 1 || kind > kItemKindTableSize) return kKindUnhandled;
    return table[kind - 1];
}

// Applies `patches` to a copy of the table. False (table untouched) when an entry does not hold `from`.
inline bool apply_item_kind_patches(uint8_t* table, const ItemKindPatch* patches, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (patches[i].kind < 1 || patches[i].kind > kItemKindTableSize || table[patches[i].kind - 1] != patches[i].from)
            return false;
    for (size_t i = 0; i < n; i++) table[patches[i].kind - 1] = patches[i].to;
    return true;
}

// Number of KR kinds whose class in `table` is not the class of the KR cache (0 = the loader takes them all).
inline size_t kr_item_kinds_missing(const uint8_t* table, uint32_t* definitions = nullptr) {
    size_t kinds = 0;
    uint32_t rows = 0;
    for (size_t i = 0; i < kKrItemKindCount; i++)
        if (item_kind_class(table, kKrItemKinds[i].kind) != kKrItemKinds[i].cls) {
            kinds++;
            rows += kKrItemKinds[i].count;
        }
    if (definitions) *definitions = rows;
    return kinds;
}

}  // namespace gs
}  // namespace rc627
