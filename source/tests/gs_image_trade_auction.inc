// Part of gs_image_test.cpp (included there): areas "trade", "auction" and the item level limits of area
// "appearance", run on the mapped GameServer image with the DLL's patches applied. Real server code is executed:
//   trade    the two notice writers (nonce write gone, stack balanced), the four request readers through their
//            vtable slots, the PcTradeOpen writer through its slot, and the handler's own argument sequence
//            0x598E04..0x598E3B (lea patch + replaced format call), which must ask for the hash of the 627 text with
//            the key that PcTradeOpen carried
//   auction  the fee function 0x4DF910 with the EXE's own __aulldiv, the registration reader through its slot
//   ranges   the loader's insert call 0x4D5B0E..0x4D5B24
// Server functions these paths call but that need the server's runtime are replaced by small stubs for the duration
// of a test and restored afterwards (other tests may rely on the original bytes).

namespace ta {

struct Saved { uint32_t va; unsigned char bytes[32]; size_t n; };
static void stub(Saved* s, uint32_t va, const unsigned char* code, size_t n) {
    s->va = va; s->n = n;
    memcpy(s->bytes, (void*)(uintptr_t)va, n);
    plant(va, code, n);
}
static void restore(const Saved* s) { plant(s->va, s->bytes, s->n); }

// ---- fake stream objects (the::RawBufferSSP layout: vtable, +4 cursor, +8 end) -------------------------------------
struct Reader { void** vt; unsigned char* cursor; unsigned char* end; int reads; };
static void* __fastcall rd8(Reader* r, void*, void* d) { memcpy(d, r->cursor, 1); r->cursor += 1; r->reads++; return d; }
static void* __fastcall rd16(Reader* r, void*, void* d) { memcpy(d, r->cursor, 2); r->cursor += 2; r->reads++; return d; }
static void* __fastcall rd32(Reader* r, void*, void* d) { memcpy(d, r->cursor, 4); r->cursor += 4; r->reads++; return d; }
static void* g_rvt[5] = {nullptr, nullptr, (void*)rd8, (void*)rd16, (void*)rd32};

struct Writer { void** vt; uint32_t values[16]; int widths[16]; int count; };
static int wr(Writer* w, int width, uint32_t v) {
    if (w->count < 16) { w->values[w->count] = v; w->widths[w->count] = width; }
    w->count++;
    return 0;
}
static int __fastcall wr8(Writer* w, void*, uint32_t v) { return wr(w, 1, v & 0xFF); }
static int __fastcall wr16(Writer* w, void*, uint32_t v) { return wr(w, 2, v & 0xFFFF); }
static int __fastcall wr32(Writer* w, void*, uint32_t v) { return wr(w, 4, v); }
static void* g_wvt[11] = {0, 0, 0, 0, 0, 0, 0, (void*)wr8, (void*)wr16, (void*)wr32, nullptr};

struct Serializer { void* pad[4]; void* stream; };
typedef int(__fastcall * Method1)(void* self, void* edx, void* serializer);

static volatile uint32_t g_wstr_reads = 0;
// cdecl(serializer, x) returning the serializer, optionally counting
static const unsigned char kReturnArg1[] = {0x8B, 0x44, 0x24, 0x04, 0xC3};
static void make_counting_stub(unsigned char out[11]) {  // inc dword [g_wstr_reads] / mov eax,[esp+4] / ret
    out[0] = 0xFF; out[1] = 0x05;
    put32at(out + 2, (uint32_t)(uintptr_t)&g_wstr_reads);
    memcpy(out + 6, kReturnArg1, 5);
}

// ---- trade ------------------------------------------------------------------------------------------------------------
static struct { const wchar_t* format; void* out; uint32_t a, b, c, d; int calls; } g_format;
static int __cdecl capture_format(void* out, const wchar_t* format, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    g_format.out = out; g_format.format = format;
    g_format.a = a; g_format.b = b; g_format.c = c; g_format.d = d;
    g_format.calls++;
    return 0;
}

// The frame of the handler 0x598DC0 as far as 0x598E04..0x598E3B uses it: [ebp-58h] connection, [ebp-4] packet,
// [ebp-8] the string object. Jumps into the handler; 0x598E3E is replaced by `mov esp,ebp / pop ebp / ret`.
__declspec(naked) static void __cdecl run_confirm_arguments(void* /*conn*/, void* /*packet*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x70
        mov eax, [ebp + 8]
        mov [ebp - 0x58], eax
        mov eax, [ebp + 0x0C]
        mov [ebp - 4], eax
        mov eax, 0x598E04
        jmp eax
    }
}

static void test_trade() {
    static const unsigned char epilogue[] = {0x8B, 0xE5, 0x5D, 0xC3};
    Saved s_wstr, s_obj, s_vec, s_str, s_fmt, s_tail;
    unsigned char counting[11];
    make_counting_stub(counting);

    // the patches, as bytes
    CHECK(memcmp((void*)0x438A93, "\x58\x90\x8B\xE5\x5D\xC2\x04\x00", 8) == 0);  // PcTradeMoney
    CHECK(memcmp((void*)0x4387B5, "\x58\x90\x8B\xE5\x5D\xC2\x04\x00", 8) == 0);  // PcTradeInventoryChange
    CHECK(memcmp((void*)0x438409, "\x8B\xC2\x90\x90\x90\x83\xC4\x08", 8) == 0);  // Move reader
    CHECK(*(unsigned char*)0x598B5C == 0xEB && *(unsigned char*)0x598B5D == 0x36);
    CHECK(*(unsigned char*)0x598D1D == 0xEB && *(unsigned char*)0x598D1E == 0x36);
    CHECK(memcmp((void*)0x598E07, "\x8D\x88\x78\x0F\x00\x00", 6) == 0);
    CHECK(in_dll(call_target(0x598E36)));
    CHECK(in_dll(*(void**)0x8D9790) && in_dll(*(void**)0x8D9924) && in_dll(*(void**)0x8D97F8));
    CHECK(*(uint32_t*)0x8D98D0 == 0x415330);
    CHECK(*(unsigned char*)0x598EFD == 0x74);  // the ConfirmState comparison itself is NOT switched off

    unsigned char* packet = (unsigned char*)calloc(1, 0x80);
    Serializer ser = {{}, nullptr};

    // ---- PcTradeMoney writer 0x4389E0: +20, +24, +28, +32 and no nonce (+36)
    {
        for (uint32_t i = 0; i < 5; i++) put32at(packet + 20 + 4 * i, 0x1000 + i);
        Writer w = {g_wvt, {}, {}, 0};
        ser.stream = &w;
        ((Method1)0x4389E0)(packet, nullptr, &ser);
        CHECK(w.count == 4 && w.values[0] == 0x1000 && w.values[1] == 0x1001 && w.values[2] == 0x1002 &&
              w.values[3] == 0x1003 && w.widths[3] == 4);
    }
    // ---- PcTradeInventoryChange writer 0x4386D0: +20, +24, obj(+28), +32, obj(+36), +40 and no nonce (+44)
    {
        static const unsigned char ret = 0xC3;
        stub(&s_obj, 0x40A730, &ret, 1);  // the polymorphic object writer, cdecl
        memset(packet, 0, 0x80);
        for (uint32_t i = 0; i < 7; i++) put32at(packet + 20 + 4 * i, 0x2000 + i);
        Writer w = {g_wvt, {}, {}, 0};
        ser.stream = &w;
        ((Method1)0x4386D0)(packet, nullptr, &ser);
        CHECK(w.count == 4 && w.values[0] == 0x2000 && w.values[1] == 0x2001 && w.values[2] == 0x2003 &&
              w.values[3] == 0x2005);
        restore(&s_obj);
    }

    stub(&s_wstr, 0x402540, counting, sizeof(counting));  // the wstr reader, cdecl(serializer, CString*)

    // ---- PqTrade through its slot: 13 byte body, and a 9 byte body is not over-read
    {
        unsigned char body[32];
        memset(body, 0xEE, sizeof(body));
        put32at(body, 0x11223344); body[4] = 2; put32at(body + 5, 20); put32at(body + 9, 0xCDCDCDCD);
        memset(packet, 0, 0x80);
        Reader r = {g_rvt, body, body + 13, 0};
        ser.stream = &r;
        (*(Method1*)0x8D9790)(packet, nullptr, &ser);
        uint32_t target, reason;
        memcpy(&target, packet + 20, 4); memcpy(&reason, packet + 28, 4);
        CHECK(r.cursor == r.end && r.reads == 4 && target == 0x11223344 && packet[24] == 2 && reason == 20);
        Reader r9 = {g_rvt, body, body + 9, 0};
        ser.stream = &r9;
        (*(Method1*)0x8D9790)(packet, nullptr, &ser);
        CHECK(r9.cursor == r9.end && r9.reads == 3);
    }
    // ---- PqTradeConfirmState through its slot: u8, u32, wstr (stub), u32
    {
        unsigned char body[16];
        memset(body, 0xEE, sizeof(body));
        body[0] = 1; put32at(body + 1, 9); put32at(body + 5, 123456);
        memset(packet, 0, 0x80);
        Reader r = {g_rvt, body, body + 9, 0};
        ser.stream = &r;
        g_wstr_reads = 0;
        (*(Method1*)0x8D9924)(packet, nullptr, &ser);
        uint32_t seq;
        memcpy(&seq, packet + 24, 4);
        CHECK(r.cursor == r.end && r.reads == 3 && g_wstr_reads == 1 && packet[20] == 1 && seq == 9);
    }
    // ---- PqTradeMoney through its slot: u32 only, no wstr read
    {
        unsigned char body[8];
        memset(body, 0xEE, sizeof(body));
        put32at(body, 50000);
        memset(packet, 0, 0x80);
        Reader r = {g_rvt, body, body + 4, 0};
        ser.stream = &r;
        g_wstr_reads = 0;
        (*(Method1*)0x8D98D0)(packet, nullptr, &ser);
        uint32_t money;
        memcpy(&money, packet + 20, 4);
        CHECK(r.cursor == r.end && r.reads == 1 && g_wstr_reads == 0 && money == 50000);
    }
    // ---- PqTradeMoveToTradeInventory reader 0x438350: u32, u8, u32, vector (stub), u8 and no wstr read
    {
        stub(&s_vec, 0x436EF0, kReturnArg1, sizeof(kReturnArg1));  // vector reader, cdecl(serializer, vector*)
        unsigned char body[16];
        memset(body, 0xEE, sizeof(body));
        put32at(body, 31); body[4] = 6; put32at(body + 5, 1); body[9] = 3;
        memset(packet, 0, 0x80);
        Reader r = {g_rvt, body, body + 10, 0};
        ser.stream = &r;
        g_wstr_reads = 0;
        (*(Method1*)0x8D9878)(packet, nullptr, &ser);
        CHECK(*(void**)0x8D9878 == (void*)0x438350);
        CHECK(r.cursor == r.end && r.reads == 4 && g_wstr_reads == 0 && packet[24] == 6 && packet[44] == 3);
        restore(&s_vec);
    }
    restore(&s_wstr);

    // ---- PcTradeOpen through its slot: +20 id, +24, string +28 (stub), +32 = the open key
    uint32_t key77 = 0, key78 = 0;
    {
        stub(&s_str, 0x4028E0, kReturnArg1, sizeof(kReturnArg1));  // string writer, cdecl(serializer, CString*)
        for (int pass = 0; pass < 3; pass++) {
            memset(packet, 0, 0x80);
            put32at(packet + 20, pass == 2 ? 78 : 77);
            put32at(packet + 24, 11204);
            Writer w = {g_wvt, {}, {}, 0};
            ser.stream = &w;
            (*(Method1*)0x8D97F8)(packet, nullptr, &ser);
            uint32_t stored;
            memcpy(&stored, packet + 32, 4);
            CHECK(w.count == 3 && w.values[0] == (pass == 2 ? 78u : 77u) && w.values[1] == 11204 && w.values[2] == stored);
            CHECK(stored >= 1 && stored <= 0x7FFFFFFFu);
            if (pass == 0) key77 = stored;
            if (pass == 1) CHECK(stored == key77);  // the second participant's packet of the same trade
            if (pass == 2) key78 = stored;
        }
        CHECK(key78 != key77);
        restore(&s_str);
    }

    // ---- the handler's own code 0x598E04..0x598E3B with the two patches
    {
        unsigned char jump[5] = {0xE9, 0, 0, 0, 0};
        put32at(jump + 1, (uint32_t)((uintptr_t)capture_format - (0x7431E0 + 5)));
        stub(&s_fmt, 0x7431E0, jump, sizeof(jump));
        stub(&s_tail, 0x598E3E, epilogue, sizeof(epilogue));
        unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
        put32at(conn, 0x8EA9A4);
        put32at(conn + 0xAA4, 11204);      // character id
        put32at(conn + 0xF78, 0x5555AAAA); // the 580 nonce: must not reach the text any more
        memset(packet, 0, 0x80);
        packet[0x14] = 1;                  // state
        put32at(packet + 0x18, 9);         // change sequence

        put32at(conn + 0xE98, 77);
        memset(&g_format, 0, sizeof(g_format));
        run_confirm_arguments(conn, packet);
        CHECK(g_format.calls == 1 && g_format.format && wcscmp(g_format.format, L"%d|%d|ReiCty!GoGo|%d.%d") == 0);
        CHECK(g_format.a == 1 && g_format.b == 9 && g_format.c == 11204);
        CHECK(g_format.d == key77);        // the key PcTradeOpen of trade 77 carried

        put32at(conn + 0xE98, 78);
        run_confirm_arguments(conn, packet);
        CHECK(g_format.calls == 2 && g_format.d == key78);

        put32at(conn + 0xE98, 0);          // no open trade: key 0, which is never issued
        run_confirm_arguments(conn, packet);
        CHECK(g_format.calls == 3 && g_format.d == 0 && wcscmp(g_format.format, L"%d|%d|ReiCty!GoGo|%d.%d") == 0);
        free(conn);
        restore(&s_tail);
        restore(&s_fmt);
    }
    free(packet);
}

// ---- auction ----------------------------------------------------------------------------------------------------------
static void test_auction() {
    CHECK(*(unsigned char*)0x4DF93A == 1 && *(unsigned char*)0x4DF943 == 1 && *(unsigned char*)0x4DF94C == 1);
    CHECK(in_dll(*(void**)0x8E1F90));
    // the patched fee function with the EXE's own 64 bit division
    typedef uint32_t(__cdecl * FeeFn)(uint32_t price, uint32_t duration);
    FeeFn fee = (FeeFn)0x4DF910;
    CHECK(fee(10000, 12) == 300 && fee(10000, 24) == 300 && fee(10000, 48) == 300);
    CHECK(fee(250000, 12) == 2500 && fee(250000, 24) == 2500 && fee(250000, 48) == 2500);
    CHECK(fee(0, 48) == 300 && fee(30100, 24) == 301 && fee(0xFFFFFFFFu, 48) == 42949672u);
    // duration check untouched
    typedef char(__cdecl * DurationFn)(uint32_t);
    CHECK(((DurationFn)0x4DF8E0)(12) && ((DurationFn)0x4DF8E0)(24) && ((DurationFn)0x4DF8E0)(48) &&
          !((DurationFn)0x4DF8E0)(36));

    // the registration reader through its slot
    unsigned char* packet = (unsigned char*)calloc(1, 0x30);
    Serializer ser = {{}, nullptr};
    unsigned char body[48];
    for (int pass = 0; pass < 4; pass++) {
        memset(body, 0xEE, sizeof(body));
        put32at(body, 31); body[4] = 5; put32at(body + 5, 18514); put32at(body + 9, 1);
        put32at(body + 13, 24);                    // duration
        put32at(body + 17, 10000);                 // price
        put32at(body + 21, pass == 3 ? 600 : 300); // Tax (pass 3: the 580 fee for 24 h)
        put32at(body + 25, pass == 1 ? 300 : 1200);// SellFee (pass 1: wrong)
        const size_t length = pass == 2 ? 25 : 29; // pass 2: 580 shaped body
        memset(packet, 0, 0x30);
        Reader r = {g_rvt, body, body + length, 0};
        ser.stream = &r;
        (*(Method1*)0x8E1F90)(packet, nullptr, &ser);
        uint32_t price, tax, garage;
        memcpy(&garage, packet + 20, 4); memcpy(&price, packet + 40, 4); memcpy(&tax, packet + 44, 4);
        CHECK(r.cursor == r.end && garage == 31 && packet[24] == 5);
        if (pass == 0) CHECK(price == 10000 && tax == 300 && r.reads == 8);
        if (pass == 1) CHECK(price == 0xFFFFFFFFu && r.reads == 8);  // refused: the handler's price limit answers -1
        if (pass == 2) CHECK(price == 0xFFFFFFFFu && r.reads == 7);
        if (pass == 3) CHECK(price == 10000 && tax == 600 && r.reads == 8);  // left to the handler's Tax check
        // what the handler does with it: cmp [packet+28h],3B9ACA00h / jbe (within the limit)
        if (pass == 1 || pass == 2) CHECK(price > 0x3B9ACA00u);
    }
    free(packet);
}

// ---- item level limits ---------------------------------------------------------------------------------------------------
static volatile uint32_t g_insert_map = 0, g_insert_pair = 0, g_insert_calls = 0;

// The frame of the loader 0x4D3E40 as far as 0x4D5B0E..0x4D5B24 uses it: [ebp+10h] map, [ebp-2ECh] item id,
// [ebp-2E8h] definition, [ebp-2F4h] result. 0x4D5B24 is replaced by `mov esp,ebp / pop ebp / ret`.
__declspec(naked) static void __cdecl run_item_insert(uint32_t /*item*/, void* /*definition*/, void* /*map*/) {
    __asm {
        push ebp
        mov ebp, esp
        sub esp, 0x800
        mov eax, [ebp + 8]
        mov [ebp - 0x2EC], eax
        mov eax, [ebp + 0x0C]
        mov [ebp - 0x2E8], eax
        mov eax, 0x4D5B0E
        jmp eax
    }
}

static void test_item_level_ranges() {
    static const unsigned char epilogue[] = {0x8B, 0xE5, 0x5D, 0xC3};
    CHECK(in_dll(call_target(0x4D5B1F)));
    // the map insert 0x6B5F50 (needs the server's map): inc [calls] / mov [map],ecx / mov eax,[esp+8] / mov [pair],eax /
    // mov eax,[esp+4] / ret 8
    unsigned char insert[30] = {0xFF, 0x05, 0, 0, 0, 0, 0x89, 0x0D, 0, 0, 0, 0, 0x8B, 0x44, 0x24, 0x08,
                                0xA3, 0, 0, 0, 0, 0x8B, 0x44, 0x24, 0x04, 0xC2, 0x08, 0x00, 0x90, 0x90};
    put32at(insert + 2, (uint32_t)(uintptr_t)&g_insert_calls);
    put32at(insert + 8, (uint32_t)(uintptr_t)&g_insert_map);
    put32at(insert + 17, (uint32_t)(uintptr_t)&g_insert_pair);
    Saved s_insert, s_tail;
    stub(&s_insert, 0x6B5F50, insert, sizeof(insert));
    stub(&s_tail, 0x4D5B24, epilogue, sizeof(epilogue));

    unsigned char definition[64];
    static const int16_t restored[4] = {0, -1, 0, -1};
    int fake_map = 0;
    // an item of the table (18514: type 15, limits 30,255,0,255)
    memset(definition, 0xEE, sizeof(definition));
    put32at(definition + 12, 18514);
    definition[22] = 15; definition[23] = 0;
    memcpy(definition + 44, restored, 8);
    g_insert_calls = 0;
    run_item_insert(18514, definition, &fake_map);
    int16_t limits[4];
    memcpy(limits, definition + 44, 8);
    CHECK(g_insert_calls == 1 && g_insert_map == (uint32_t)(uintptr_t)&fake_map && g_insert_pair != 0);
    CHECK(limits[0] == 30 && limits[1] == 255 && limits[2] == 0 && limits[3] == 255);
    CHECK(definition[43] == 0xEE && definition[52] == 0xEE);
    // an item that is not in the table: inserted, untouched
    put32at(definition + 12, 7);
    memcpy(definition + 44, restored, 8);
    run_item_insert(7, definition, &fake_map);
    memcpy(limits, definition + 44, 8);
    CHECK(g_insert_calls == 2 && limits[0] == 0 && limits[1] == -1 && limits[3] == -1);
    restore(&s_tail);
    restore(&s_insert);
}

}  // namespace ta
