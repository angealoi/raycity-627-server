// Part of gs_image_test.cpp (included there): round 17, area "invmove", on the mapped GameServer image with the
// patches of the DLL applied (specs-20261125\native-round17-saber-unequip-gate.md).
//   M1 saber   the server's validator 0x535D70 is EXECUTED on a fake session for every source / destination pair
//              (what it calls outside itself is replaced: car class 0x6BF980, definition lookup 0x483610, release
//              0x401CE0): the equipped cell 41 now leaves to the garage and only to the garage, and the answers
//              are the table of wire_invmove.h.
//   M2 gate    the patched branch 0x55F029 is EXECUTED with the frame of the handler 0x55EC20; its three
//              continuations (0x55F02F no serials, 0x55F075 refusal, 0x55FDE3 serial path) are `mov eax,N / ret`
//              meanwhile. The validator behind the gate is the server's.
//   M3 trunk   the patched row count 0x531EB1 is EXECUTED with the frame of the loader 0x531D90; 0x531ED7 is `ret`.
// Not run here: the handler itself (database), the reload and ability sum after a move, the trunk loop.
// Uses cm:: (gs_image_car_mission.inc), r12::read_log / log_has.
#include "../src/gs/hook_table_invmove.h"
#include "../src/gs/wire_invmove.h"

namespace r17 {

namespace mv = rc627::gs;

// ---- fakes of what the validator and the DLL call --------------------------------------------------------------------------
struct Def { uint32_t id; unsigned char bytes[96]; };  // +14h class (1 = equipment), +16h kind
static Def g_defs[16];
static int g_def_count = 0, g_lookups = 0;
static const unsigned char* add_def(uint32_t id, uint16_t kind) {
    Def* d = &g_defs[g_def_count++];
    memset(d, 0, sizeof(*d));
    d->id = id;
    d->bytes[0x14] = 1;
    memcpy(d->bytes + 0x16, &kind, 2);
    return d->bytes;
}
// stands for 0x483610: thiscall(ecx = item manager, out*, id) retn 8 -> out
static void** __fastcall fake_lookup(void* manager, void*, void** out, uint32_t id) {
    g_lookups++;
    CHECK(manager == (void*)0x9649A8);
    *out = nullptr;
    for (int i = 0; i < g_def_count; i++)
        if (g_defs[i].id == id) *out = g_defs[i].bytes;
    return out;
}
static const unsigned char kCarClass[] = {0x32, 0xC0, 0xC2, 0x04, 0x00};  // 0x6BF980: xor al,al / ret 4

enum : uint32_t { kGarage = 100001992, kEquipped = 36679, kTrunk = 36680, kBox5 = 500, kStorage = 700, kUnknown = 12345 };
static unsigned char* g_session = nullptr;
static unsigned char g_character[0x40], g_car[0x60];

static void make_session() {
    g_session = (unsigned char*)calloc(1, 0x1200);
    put32at(g_session + 0xAA4, 12585);
    unsigned char* inv = g_session + 0xAE0;
    put32at(inv + 0, (uint32_t)(uintptr_t)g_character);
    put32at(inv + 4 * 1, kGarage);
    put32at(inv + 4 * 5, kBox5);
    for (uint32_t i = 0; i < 6; i++) put32at(inv + 4 * (6 + i), kStorage + i);
    put32at(inv + 4 * 16, (uint32_t)(uintptr_t)g_car);
    put32at(inv + 4 * 17, kEquipped);
    put32at(inv + 4 * 18, kTrunk);
    memset(g_character, 0, sizeof(g_character));
    memset(g_car, 0, sizeof(g_car));
    g_character[0x28] = 200;  // level
    g_car[0x18] = 1;          // not a rental car (3)
    g_car[0x54] = 7;          // cells 36..38 open
}

typedef uint32_t(__fastcall * ValidateFn)(void* inventories, void* edx, uint32_t from, uint32_t from_cell, uint32_t item,
                                          uint32_t to, uint32_t to_cell, uint32_t target);
static bool validate(uint32_t from, uint32_t from_cell, uint32_t item, uint32_t to, uint32_t to_cell, uint32_t target) {
    return (((ValidateFn)0x535D70)(g_session + 0xAE0, nullptr, from, from_cell, item, to, to_cell, target) & 0xFF) != 0;
}
typedef uint32_t(__cdecl * CellKindFn)(uint32_t cell);  // 0x47F990 (detoured by area "appearance"): the kind in ax

static void test_saber() {
    CHECK(*(unsigned char*)0x535EB1 == 0xEB && *(unsigned char*)0x535EB2 == 0x07);
    // everything around the patched byte is the server's
    CHECK(memcmp((void*)0x535EA1, mv::kMvSaberCell.bytes, 16) == 0 && memcmp((void*)0x535EB3, mv::kMvSaberCell.bytes + 18, 7) == 0);
    CHECK(memcmp((void*)mv::kMvValidate.addr, mv::kMvValidate.bytes, mv::kMvValidate.len) == 0);  // not detoured

    const uint32_t saber = 19050, part = 8664;
    const uint16_t saber_kind = (uint16_t)((CellKindFn)0x47F990)(41), part_kind = (uint16_t)((CellKindFn)0x47F990)(1);
    CHECK(saber_kind != 0 && part_kind != 0 && saber_kind != part_kind);
    add_def(saber, saber_kind);
    add_def(part, part_kind);

    // the saber: off to the garage (580: refused), nowhere else; on from the garage as before
    CHECK(validate(kEquipped, 41, saber, kGarage, 3, 0));
    CHECK(!validate(kEquipped, 41, saber, kStorage, 0, 0) && !validate(kEquipped, 41, saber, kTrunk, 0, 0));
    CHECK(!validate(kEquipped, 41, saber, kBox5, 0, 0) && !validate(kEquipped, 41, saber, kUnknown, 0, 0));
    CHECK(validate(kGarage, 3, saber, kEquipped, 41, 0));
    CHECK(!validate(kGarage, 3, saber, kEquipped, 1, 0) && !validate(kGarage, 3, part, kEquipped, 41, 0));
    // exchanged with a garage item: that item must fit cell 41
    CHECK(validate(kEquipped, 41, saber, kGarage, 3, saber) && !validate(kEquipped, 41, saber, kGarage, 3, part));
    // an item id of 0 and a session without a car are refused before anything else
    CHECK(!validate(kEquipped, 41, 0, kGarage, 3, 0));
    put32at(g_session + 0xAE0 + 4 * 16, 0);
    CHECK(!validate(kEquipped, 41, saber, kGarage, 3, 0));
    put32at(g_session + 0xAE0 + 4 * 16, (uint32_t)(uintptr_t)g_car);

    // every pair: the server's answer is the table of wire_invmove.h (the moved part fits its equipped cell 1)
    static const uint32_t ids[] = {kGarage, kEquipped, kTrunk, kBox5, kStorage, kStorage + 5, kUnknown};
    mv::MoveInventories m;
    mv::move_inventories_read((const uint32_t*)(g_session + 0xAE0), &m);
    CHECK(m.garage == kGarage && m.equipped == kEquipped && m.trunk == kTrunk && m.box5 == kBox5 && m.storage[5] == kStorage + 5);
    int allowed = 0;
    for (uint32_t from : ids)
        for (uint32_t to : ids) {
            unsigned char f, t;
            mv::move_codes(m, from, to, &f, &t);
            const bool rule = mv::move_combo_allowed(f, t);
            CHECK(validate(from, 1, part, to, 1, 0) == rule);
            CHECK(validate(from, 41, part, to, 1, 0) == rule);  // cell 41 is no longer special for any pair
            if (rule) allowed++;
        }
    CHECK(allowed == 2 + 3 + 1 + 2 * 3);  // equipped <- 2, garage <- 3, trunk <- 1, each of the 2 storage ids <- garage + 2 storage ids
}

// ---- M2 ------------------------------------------------------------------------------------------------------------------
static volatile uint32_t g_esp_before = 0, g_esp_delta = 0x7FFFFFFF;
static volatile uint32_t g_regs[3];

// Frame of 0x55EC20: [ebp-0FD8h] session, [ebp-10h] request, [ebp-14h] definition; edx = 1 when the serial vector
// is empty. Runs the 6 bytes at 0x55F029 and returns the marker of the continuation taken.
__declspec(naked) static uint32_t __cdecl run_gate(void* /*session*/, void* /*request*/, const void* /*definition*/,
                                                   uint32_t /*empty*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        sub esp, 0x800
        mov dword ptr [esp], 0
        sub esp, 0x800
        mov dword ptr [esp], 0
        sub esp, 0x100
        mov eax, [ebp + 8]
        mov dword ptr [ebp - 0xFD8], eax
        mov eax, [ebp + 12]
        mov dword ptr [ebp - 0x10], eax
        mov eax, [ebp + 16]
        mov dword ptr [ebp - 0x14], eax
        mov ebx, 0x0B0B0B0B
        mov esi, 0x0E0E0E0E
        mov edi, 0x0D0D0D0D
        mov g_esp_before, esp
        mov edx, [ebp + 20]
        mov ecx, 0x55F029
        call ecx
        mov ecx, g_esp_before
        sub ecx, esp
        mov g_esp_delta, ecx
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], esi
        mov dword ptr [g_regs + 8], edi
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

enum { kNoSerials = 1, kRefused = 2, kSerialPath = 3 };
static uint64_t g_serials[3] = {1273496, 1273497, 1273498};

static uint32_t gate(uint32_t from, uint32_t from_cell, uint32_t item, uint32_t to, uint32_t to_cell, uint32_t target,
                     int serials, const unsigned char* def) {
    unsigned char request[0x50];
    memset(request, 0, sizeof(request));
    put32at(request + 0x14, (uint32_t)(uintptr_t)g_serials);
    put32at(request + 0x18, (uint32_t)(uintptr_t)(g_serials + serials));
    put32at(request + 0x20, from);
    request[0x24] = (unsigned char)from_cell;
    put32at(request + 0x28, item);
    put32at(request + 0x38, to);
    request[0x3C] = (unsigned char)to_cell;
    put32at(request + 0x40, target);
    g_esp_delta = 0x7FFFFFFF;
    const uint32_t taken = run_gate(g_session, request, def, serials == 0 ? 1 : 0);
    CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0E0E0E0E && g_regs[2] == 0x0D0D0D0D);
    return taken;
}

static void test_gate() {
    CHECK(*(unsigned char*)0x55F029 == 0xE9 && in_dll(call_target(0x55F029)) && *(unsigned char*)0x55F02E == 0x90);
    CHECK(memcmp((void*)mv::kMvSerialTest.addr, mv::kMvSerialTest.bytes, mv::kMvSerialTest.len) == 0);
    CHECK(memcmp((void*)mv::kMvPathA.addr, mv::kMvPathA.bytes, mv::kMvPathA.len) == 0);
    CHECK(memcmp((void*)mv::kMvRefuse.addr, mv::kMvRefuse.bytes, mv::kMvRefuse.len) == 0);
    CHECK(memcmp((void*)mv::kMvSerialPath.addr, mv::kMvSerialPath.bytes, mv::kMvSerialPath.len) == 0);
    CHECK(call_target(0x55F065) == (void*)0x535D70);  // the path without serials still asks the validator itself

    static const unsigned char no_serials[] = {0xB8, kNoSerials, 0, 0, 0, 0xC3};
    static const unsigned char refused[] = {0xB8, kRefused, 0, 0, 0, 0xC3};
    static const unsigned char serial_path[] = {0xB8, kSerialPath, 0, 0, 0, 0xC3};
    cm::Saved s_a, s_refuse, s_serial;
    cm::stub(&s_a, 0x55F02F, no_serials, sizeof(no_serials));
    cm::stub(&s_refuse, 0x55F075, refused, sizeof(refused));
    cm::stub(&s_serial, 0x55FDE3, serial_path, sizeof(serial_path));

    const uint32_t saber = 19050, part = 8664, paint = 9001, goods = 3490, stack = 11154;
    const unsigned char* saber_def = g_defs[0].bytes;
    const unsigned char* part_def = g_defs[1].bytes;
    const unsigned char* paint_def = add_def(paint, 101);
    const unsigned char* goods_def = add_def(goods, 3);
    const unsigned char* stack_def = add_def(stack, 7);

    // no serials: the gate is not asked (also for a pair it would refuse), the server's own path runs
    int lookups = g_lookups;
    CHECK(gate(kGarage, 3, part, kTrunk, 0, 0, 0, part_def) == kNoSerials && g_lookups == lookups);
    CHECK(gate(kEquipped, 41, saber, kGarage, 3, 0, 0, saber_def) == kNoSerials && g_lookups == lookups);

    // the hole: equipment into the trunk by serial (17th live run: garage / storage / equipped 1 -> trunk)
    CHECK(gate(kGarage, 14, part, kTrunk, 3, 0, 1, part_def) == kRefused);
    CHECK(gate(kStorage, 0, part, kTrunk, 0, 0, 1, part_def) == kRefused);
    CHECK(gate(kEquipped, 1, part, kTrunk, 3, 0, 1, part_def) == kRefused);
    CHECK(gate(kGarage, 0, stack, kTrunk, 0, stack, 3, stack_def) == kRefused);
    CHECK(g_lookups == lookups);  // refused by the table: the validator was not asked
    // ... and out of it, into box 5, from / to an inventory that is not the session's
    CHECK(gate(kTrunk, 0, goods, kGarage, 6, 0, 1, goods_def) == kRefused);
    CHECK(gate(kTrunk, 0, goods, kEquipped, 1, 0, 1, goods_def) == kRefused);
    CHECK(gate(kGarage, 0, stack, kBox5, 0, 0, 1, stack_def) == kRefused);
    CHECK(gate(kUnknown, 0, stack, kGarage, 0, 0, 1, stack_def) == kRefused);
    CHECK(gate(kGarage, 0, stack, kUnknown, 0, 0, 1, stack_def) == kRefused);
    CHECK(gate(kEquipped, 1, part, kStorage, 0, 0, 1, part_def) == kRefused);

    // what the 627 client sends with serials goes on: Shift drag off an equipped cell (also the saber), stacking and
    // splitting in the garage, garage -> storage and inside the storages, deal goods inside the trunk
    lookups = g_lookups;
    CHECK(gate(kEquipped, 1, part, kGarage, 5, 0, 1, part_def) == kSerialPath && g_lookups > lookups);  // validator asked
    CHECK(gate(kEquipped, 41, saber, kGarage, 5, 0, 1, saber_def) == kSerialPath);
    CHECK(gate(kGarage, 2, stack, kGarage, 9, stack, 1, stack_def) == kSerialPath);
    CHECK(gate(kGarage, 2, stack, kGarage, 9, 0, 3, stack_def) == kSerialPath);
    CHECK(gate(kGarage, 2, stack, kStorage + 2, 0, stack, 2, stack_def) == kSerialPath);
    CHECK(gate(kStorage, 7, stack, kStorage + 1, 1, 0, 1, stack_def) == kSerialPath);
    // out of a storage is PqDrawStorageItem (0x561BB0, fee); as a move it is refused like the request without serials
    CHECK(gate(kStorage + 5, 7, stack, kGarage, 1, 0, 1, stack_def) == kRefused);
    CHECK(gate(kTrunk, 0, goods, kTrunk, 4, goods, 2, goods_def) == kSerialPath);
    CHECK(gate(kBox5, 0, stack, kGarage, 4, 0, 1, stack_def) == kSerialPath);

    // onto the equipped inventory by serial: the item must fit the cell (580: anything, the 17th live run put the
    // serial of a trunk row into cell 42)
    CHECK(gate(kGarage, 14, part, kEquipped, 1, 0, 1, part_def) == kSerialPath);
    CHECK(gate(kGarage, 14, part, kEquipped, 42, 0, 1, part_def) == kRefused);
    CHECK(gate(kGarage, 14, saber, kEquipped, 1, 0, 1, saber_def) == kRefused);
    CHECK(gate(kGarage, 14, saber, kEquipped, 41, 0, 1, saber_def) == kSerialPath);
    g_car[0x18] = 3;  // rental car: nothing goes onto it
    CHECK(gate(kGarage, 14, part, kEquipped, 1, 0, 1, part_def) == kRefused);
    g_car[0x18] = 1;
    // the paint overwrite (kind 101 from another inventory onto the equipped one): the table only
    lookups = g_lookups;
    CHECK(gate(kGarage, 14, paint, kEquipped, 39, 0, 1, paint_def) == kSerialPath);
    CHECK(gate(kGarage, 14, paint, kEquipped, 1, 0, 3, paint_def) == kSerialPath);   // the cell is the handler's business
    CHECK(gate(kStorage, 14, paint, kEquipped, 39, 0, 1, paint_def) == kRefused);
    CHECK(gate(kTrunk, 0, paint, kEquipped, 39, 0, 1, paint_def) == kRefused);
    CHECK(g_lookups == lookups);
    // paint that is not the overwrite (equipped -> garage) is validated like everything else
    CHECK(gate(kEquipped, 39, paint, kGarage, 5, 0, 1, paint_def) == kSerialPath && g_lookups > lookups);

    cm::restore(&s_a);
    cm::restore(&s_refuse);
    cm::restore(&s_serial);
    CHECK(memcmp((void*)mv::kMvRefuse.addr, mv::kMvRefuse.bytes, mv::kMvRefuse.len) == 0);
}

// ---- M3 ------------------------------------------------------------------------------------------------------------------
static volatile uint32_t g_count = 0;
// Frame of 0x531D90: [ebp-0B0h] / [ebp-0ACh] row pointers, [ebp+0Ch] character, [ebp+10h] inventory. Runs the patched
// bytes at 0x531EB1 up to 0x531ED7 (`ret` meanwhile) and returns [ebp-0F4h].
__declspec(naked) static uint32_t __cdecl run_trunk(void** /*begin*/, uint32_t /*character*/, uint32_t /*inventory*/,
                                                    void** /*end*/) {
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        sub esp, 0x300
        mov eax, [ebp + 8]
        mov dword ptr [ebp - 0xB0], eax
        mov eax, [ebp + 20]
        mov dword ptr [ebp - 0xAC], eax
        mov dword ptr [ebp - 0xF4], 0xEEEEEEEE
        mov ebx, 0x0B0B0B0B
        mov esi, 0x0E0E0E0E
        mov edi, 0x0D0D0D0D
        mov g_esp_before, esp
        mov ecx, 0x531EB1
        call ecx
        mov ecx, g_esp_before
        sub ecx, esp
        mov g_esp_delta, ecx
        mov dword ptr [g_regs], ebx
        mov dword ptr [g_regs + 4], esi
        mov dword ptr [g_regs + 8], edi
        mov eax, [ebp - 0xF4]
        lea esp, [ebp - 12]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

struct Row { unsigned char bytes[0x40]; };
static void make_row(Row* r, uint32_t serial, unsigned char cell, uint32_t item) {
    memset(r, 0, sizeof(*r));
    put32at(r->bytes + 0x18, serial);
    r->bytes[0x24] = cell;
    put32at(r->bytes + 0x2C, item);
}
static uint32_t trunk_count(void** rows, uint32_t n) {
    g_esp_delta = 0x7FFFFFFF;
    const uint32_t count = run_trunk(rows, 12585, kTrunk, rows + n);
    CHECK(g_esp_delta == 0 && g_regs[0] == 0x0B0B0B0B && g_regs[1] == 0x0E0E0E0E && g_regs[2] == 0x0D0D0D0D);
    return count;
}

static void test_trunk() {
    CHECK(*(unsigned char*)0x531EB1 == 0xE9 && in_dll(call_target(0x531EB1)) && *(unsigned char*)0x531EB6 == 0x90);
    CHECK(memcmp((void*)0x531EB7, mv::kTrunkCount.bytes + 6, 32) == 0);  // the dead rest
    CHECK(memcmp((void*)mv::kTrunkResume.addr, mv::kTrunkResume.bytes, mv::kTrunkResume.len) == 0);
    CHECK(*(unsigned char*)0x532165 == 0xCC);  // the assert itself is untouched: it is no longer reached

    cm::Saved s_resume;
    cm::stub(&s_resume, 0x531ED7, cm::kRet, 1);
    add_def(11740, 126);
    add_def(3491, 3);

    // the rows of the 17th live run (12585: equipment in the trunk) with deal goods between them and a row whose
    // item has no definition
    Row r[7];
    make_row(&r[0], 1273496, 0, 11740);  // kind 126
    make_row(&r[1], 2000001, 1, 3490);   // deal goods
    make_row(&r[2], 1273400, 2, 11154);  // kind 7
    make_row(&r[3], 2000002, 3, 3491);   // deal goods
    make_row(&r[4], 1273401, 4, 77777);  // no definition
    make_row(&r[5], 2000003, 5, 3490);   // deal goods
    make_row(&r[6], 1273402, 6, 8664);   // equipment
    void* rows[7];
    for (int i = 0; i < 7; i++) rows[i] = &r[i];
    CHECK(trunk_count(rows, 7) == 3);
    CHECK(rows[0] == &r[1] && rows[1] == &r[3] && rows[2] == &r[5]);                       // deal goods first, in order
    CHECK(rows[3] == &r[0] && rows[4] == &r[2] && rows[5] == &r[4] && rows[6] == &r[6]);   // every row is still there
    // again on the same vector: nothing moves
    CHECK(trunk_count(rows, 7) == 3 && rows[0] == &r[1] && rows[2] == &r[5] && rows[3] == &r[0] && rows[6] == &r[6]);
    // only deal goods, nothing but equipment, no rows
    CHECK(trunk_count(rows, 3) == 3 && rows[0] == &r[1] && rows[1] == &r[3] && rows[2] == &r[5]);
    CHECK(trunk_count(rows + 3, 4) == 0 && rows[3] == &r[0] && rows[6] == &r[6]);
    CHECK(trunk_count(rows, 0) == 0);

    cm::restore(&s_resume);
    CHECK(memcmp((void*)mv::kTrunkResume.addr, mv::kTrunkResume.bytes, mv::kTrunkResume.len) == 0);
}

static void test_invmove(size_t log_start) {
    make_session();
    cm::Saved s_lookup, s_release, s_class;
    cm::jump_stub(&s_lookup, 0x483610, (void*)fake_lookup);
    cm::stub(&s_release, 0x401CE0, cm::kRet, 1);  // the fake definitions are not counted objects
    cm::stub(&s_class, 0x6BF980, kCarClass, sizeof(kCarClass));
    test_saber();
    test_gate();
    test_trunk();
    cm::restore(&s_lookup);
    cm::restore(&s_release);
    cm::restore(&s_class);
    free(g_session);

    char* log = r12::read_log(log_start);
    CHECK(log != nullptr);
    CHECK(r12::log_has(log, "invmove: saber_unequip=1: the move validator 0x535D70 accepts the equipped cell 41 (saber) as a source"));
    CHECK(r12::log_has(log, "invmove: move_serial_gate=1"));
    CHECK(r12::log_has(log, "invmove: trunk_nondeal_skip=1"));
    CHECK(r12::log_has(log, "invmove: move with 1 serial(s) refused #1 (character 12585): item 8664 (kind "));
    CHECK(r12::log_has(log, "from inventory 100001992 (code 2) cell 14 to 36680 (code 3) cell 3, target item 0: this source / "
                            "destination pair is not allowed -> PrMoveInventoryItem result 0"));
    CHECK(r12::log_has(log, "to 36679 (code 1) cell 42, target item 0: the validator 0x535D70 refuses it"));
    CHECK(r12::log_has(log, "invmove: move with 1 serial(s) passes the gate #1 (character 12585)"));
    CHECK(r12::log_has(log, "invmove: trunk row skipped #1 (character 12585, trunk inventory 36680): serial 1273496 cell 0 item "
                            "11740 (kind 126) is not deal goods"));
    CHECK(r12::log_has(log, "serial 1273401 cell 4 item 77777 (no definition) is not deal goods"));
    CHECK(!r12::log_has(log, "area invmove: FAILED"));
    free(log);
}

}  // namespace r17
