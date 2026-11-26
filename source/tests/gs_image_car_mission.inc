// Part of gs_image_test.cpp (included there): areas "car", "mission", "run" and "misc" (stage 3), run on the mapped
// GameServer image with the patches of the DLL applied. Real server code is executed through the hooks, and, unlike
// the unit tests, INSIDE the connection context the hooks ask for: the receive loop 0x761AE0 and the send loop
// 0x7626A0 are entered through their detours (which set the "current connection" of the thread) with their bodies
// replaced for the duration by a call into this file. So the 627 branch of every hook runs with the real callee
// conventions, and the same calls made outside a loop show the untouched 580 behaviour for comparison:
//   receive  PqAcquireCar, PqGiftCar, MqAccept, McEvent (type 4 and 2), PqNotifyMatchFee through their vtable slots
//   send     PrAcquireCar (X = car id of the request read before on the same connection), MrMakeMissionFail and
//            PcGetCarUpgradeInfo through their replaced slots, MrAccept, the team member element, the three RUN
//            packets, McObjectiveSuccess after the team sender 0x66DD80, OcParamCar (the DLL's 48 slot writer
//            against the output of the original 0x456F30 for the same object)
//   filter   the queue push call 0x762609: a class the 627 client does not know is released instead of queued
// Server functions that need the server's runtime (CString allocation, polymorphic object writer, tree reader) are
// replaced by small stubs for the duration of a test and restored afterwards.

namespace cm {

struct Saved { uint32_t va; unsigned char bytes[16]; size_t n; };
static void stub(Saved* s, uint32_t va, const unsigned char* code, size_t n) {
    s->va = va; s->n = n;
    memcpy(s->bytes, (void*)(uintptr_t)va, n);
    plant(va, code, n);
}
static void restore(const Saved* s) { plant(s->va, s->bytes, s->n); }
static void jump_stub(Saved* s, uint32_t va, void* target) {
    unsigned char code[5] = {0xE9, 0, 0, 0, 0};
    put32at(code + 1, (uint32_t)(uintptr_t)target - (va + 5));
    stub(s, va, code, 5);
}
static const unsigned char kReturnArg1[] = {0x8B, 0x44, 0x24, 0x04, 0xC3};  // cdecl: mov eax,[esp+4] / ret
static const unsigned char kRet[] = {0xC3};

// ---- fake stream objects ------------------------------------------------------------------------------------------------
struct Reader { void** vt; unsigned char* cursor; unsigned char* end; };
static void* __fastcall rd8(Reader* r, void*, void* d) { memcpy(d, r->cursor, 1); r->cursor += 1; return d; }
static void* __fastcall rd16(Reader* r, void*, void* d) { memcpy(d, r->cursor, 2); r->cursor += 2; return d; }
static void* __fastcall rd32(Reader* r, void*, void* d) { memcpy(d, r->cursor, 4); r->cursor += 4; return d; }
static void* __fastcall rdn(Reader* r, void*, void* d, int n) { memcpy(d, r->cursor, (size_t)n); r->cursor += n; return d; }
static char __fastcall rdcan(Reader*, void*, int) { return 1; }
static void* g_rvt[7] = {nullptr, nullptr, (void*)rd8, (void*)rd16, (void*)rd32, (void*)rdn, (void*)rdcan};

struct Writer { void** vt; unsigned char bytes[4096]; int n; };
static int wput(Writer* w, const void* p, int n) {
    if (w->n + n <= (int)sizeof(w->bytes)) memcpy(w->bytes + w->n, p, (size_t)n);
    w->n += n;
    return 0;
}
static int __fastcall wr8(Writer* w, void*, uint32_t v) { unsigned char b = (unsigned char)v; return wput(w, &b, 1); }
static int __fastcall wr16(Writer* w, void*, uint32_t v) { unsigned short b = (unsigned short)v; return wput(w, &b, 2); }
static int __fastcall wr32(Writer* w, void*, uint32_t v) { return wput(w, &v, 4); }
static int __fastcall wrn(Writer* w, void*, const void* p, int n) { return wput(w, p, n); }
static char __fastcall wrcan(Writer*, void*, int) { return 1; }
static void* g_wvt[12] = {0, 0, 0, 0, 0, 0, 0, (void*)wr8, (void*)wr16, (void*)wr32, (void*)wrn, (void*)wrcan};
static void wreset(Writer* w) { w->vt = g_wvt; w->n = 0; }

struct Serializer { void* pad[4]; void* stream; };
typedef int(__fastcall * Method1)(void* self, void* edx, void* serializer);
typedef void*(__cdecl * ElementFn)(void* serializer, void* element);

// ATL CStringW as the server reads it: the member is a pointer to the text, the length sits 12 bytes before it
struct WideString { int manager, length, capacity, refs; wchar_t text[16]; };
static const wchar_t* wide(WideString* s, const wchar_t* text) {
    memset(s, 0, sizeof(*s));
    s->length = (int)wcslen(text);
    s->capacity = 15;
    s->refs = 1;
    wcscpy(s->text, text);
    return s->text;
}

// ---- running code inside a transport loop --------------------------------------------------------------------------------
typedef void(__cdecl * InLoopFn)(void* conn);
// The loops are thiscall(ecx=connection) with a 9 byte prologue (push ebp / mov ebp,esp / sub esp,imm32) that the
// detour displaced; the body is replaced by: push ecx / mov eax,fn / call eax / add esp,4 / mov esp,ebp / pop ebp / ret
static void run_in_loop(uint32_t loop_va, void* conn, InLoopFn fn) {
    unsigned char code[15] = {0x51, 0xB8, 0, 0, 0, 0, 0xFF, 0xD0, 0x83, 0xC4, 0x04, 0x8B, 0xE5, 0x5D, 0xC3};
    put32at(code + 2, (uint32_t)(uintptr_t)fn);
    Saved s;
    stub(&s, loop_va + 9, code, sizeof(code));
    ((void(__fastcall*)(void*, void*))(uintptr_t)loop_va)(conn, nullptr);
    restore(&s);
}
static const uint32_t kRecvLoop = 0x761AE0, kSendLoop = 0x7626A0;

static void le32(unsigned char** p, uint32_t v) { memcpy(*p, &v, 4); *p += 4; }
static void le16(unsigned char** p, uint32_t v) { unsigned short s = (unsigned short)v; memcpy(*p, &s, 2); *p += 2; }
static void lewide(unsigned char** p, const wchar_t* text) {
    const uint32_t n = (uint32_t)wcslen(text);
    le32(p, n);
    memcpy(*p, text, 2 * n);
    *p += 2 * n;
}

// ---- stubs of the readers that need the server runtime: they consume what the real ones consume -----------------------
static void* __cdecl skip_wide(Serializer* ser, void*) {  // 0x402540: u32 n + 2n bytes
    Reader* r = (Reader*)ser->stream;
    uint32_t n;
    memcpy(&n, r->cursor, 4);
    r->cursor += 4 + 2 * n;
    return ser;
}
static void* __cdecl skip_acquire_lists(Serializer* ser, void*) {  // 0x43A640: u32, u8, two lists of 8 byte records
    Reader* r = (Reader*)ser->stream;
    r->cursor += 5;
    for (int i = 0; i < 2; i++) {
        uint32_t n;
        memcpy(&n, r->cursor, 4);
        r->cursor += 4 + 8 * n;
    }
    return ser;
}
static void* __cdecl skip_u16_pair(Serializer* ser, void*) {  // 0x402A80: u16, u16
    ((Reader*)ser->stream)->cursor += 4;
    return ser;
}

// ---- receive side ---------------------------------------------------------------------------------------------------------
static unsigned char g_mcevent4[33];
static unsigned char g_matchfee[25];

static void __cdecl recv_side(void* /*conn*/) {
    Serializer ser = {{}, nullptr};
    unsigned char body[256];
    unsigned char packet[0x80];
    Saved s_wide, s_lists, s_pair, s_fee;
    jump_stub(&s_wide, 0x402540, (void*)skip_wide);

    // PqAcquireCar: 627 body with the digest; the 580 reader must end exactly at the end of the frame
    {
        jump_stub(&s_lists, 0x43A640, (void*)skip_acquire_lists);
        jump_stub(&s_pair, 0x402A80, (void*)skip_u16_pair);
        unsigned char* p = body;
        le32(&p, 0x11111111);                     // +20
        le32(&p, 0x22222222); *p++ = 3;           // 0x43A640: +24, +28
        le32(&p, 1); memset(p, 0x44, 8); p += 8;  //           list 1: one record
        le32(&p, 0);                              //           list 2: empty
        le16(&p, 102);                            // +60 car id
        le32(&p, 0x55555555);                     // +64
        lewide(&p, L"ab");                        // +68
        *p++ = 6; le32(&p, 0x77777777); le32(&p, 0x88888888); le16(&p, 0x9999);
        le16(&p, 1); le16(&p, 2);                 // 0x402A80
        lewide(&p, L"0123456789abcdef0123456789abcdef");  // 627 digest
        memset(packet, 0, sizeof(packet));
        Reader r = {g_rvt, body, p};
        ser.stream = &r;
        (*(Method1*)0x8D9D84)(packet, nullptr, &ser);
        uint32_t first; unsigned short car, last;
        memcpy(&first, packet + 20, 4); memcpy(&car, packet + 60, 2); memcpy(&last, packet + 84, 2);
        CHECK(r.cursor == p && r.end == p);  // whole frame consumed: no "length mismatch"
        CHECK(first == 0x11111111 && car == 102 && packet[72] == 6 && last == 0x9999);
        restore(&s_lists);
        restore(&s_pair);
    }
    // PqGiftCar: u16, u32, wstring, wstring + digest
    {
        unsigned char* p = body;
        le16(&p, 0x0102); le32(&p, 0x03040506);
        lewide(&p, L"Friend"); lewide(&p, L"Enjoy");
        lewide(&p, L"0123456789abcdef0123456789abcdef");
        memset(packet, 0, sizeof(packet));
        Reader r = {g_rvt, body, p};
        ser.stream = &r;
        (*(Method1*)0x8D9DD0)(packet, nullptr, &ser);
        unsigned short a; uint32_t b;
        memcpy(&a, packet + 20, 2); memcpy(&b, packet + 24, 4);
        CHECK(r.cursor == p && a == 0x0102 && b == 0x03040506);
    }
    restore(&s_wide);
    // MqAccept: 627 order u32 +20, u32 +40, 8 bytes +32, u8 +24, wstring
    {
        unsigned char* p = body;
        le32(&p, 0x00C0FFEE); le32(&p, 0x41200000);
        for (int i = 0; i < 8; i++) *p++ = (unsigned char)(0x30 + i);
        *p++ = 1;
        lewide(&p, L"token");
        memset(packet, 0, sizeof(packet));
        Reader r = {g_rvt, body, p};
        ser.stream = &r;
        (*(Method1*)0x8D7C0C)(packet, nullptr, &ser);
        uint32_t mission, x;
        memcpy(&mission, packet + 20, 4); memcpy(&x, packet + 40, 4);
        CHECK(r.cursor == p && mission == 0x00C0FFEE && packet[24] == 1 && x == 0x41200000);
        CHECK(packet[32] == 0x30 && packet[39] == 0x37);
    }
    // McEvent type 4: 25 common bytes + 8; type 2: 25 + 1
    {
        memset(packet, 0, sizeof(packet));
        Reader r = {g_rvt, g_mcevent4, g_mcevent4 + sizeof(g_mcevent4)};
        ser.stream = &r;
        (*(Method1*)0x8D7D9C)(packet, nullptr, &ser);
        uint32_t objective;
        memcpy(&objective, packet + 28, 4);
        CHECK(r.cursor == r.end && packet[24] == 4 && objective == 5);
        unsigned char type2[26];
        memcpy(type2, g_mcevent4, 25);
        type2[12] = 2; type2[25] = 0x5A;
        memset(packet, 0, sizeof(packet));
        Reader r2 = {g_rvt, type2, type2 + sizeof(type2)};
        ser.stream = &r2;
        (*(Method1*)0x8D7D9C)(packet, nullptr, &ser);
        CHECK(r2.cursor == r2.end && packet[24] == 2 && packet[64] == 0x5A);
    }
    // PqNotifyMatchFee: u32 x5, FEEINFO (stub: nothing), u32, + the 627 u8
    {
        stub(&s_fee, 0x48CE00, kReturnArg1, sizeof(kReturnArg1));
        memset(packet, 0, sizeof(packet));
        Reader r = {g_rvt, g_matchfee, g_matchfee + sizeof(g_matchfee)};
        ser.stream = &r;
        (*(Method1*)0x8D5900)(packet, nullptr, &ser);
        uint32_t last;
        memcpy(&last, packet + 56, 4);
        CHECK(r.cursor == r.end && last == 0x06060606);
        restore(&s_fee);
    }
}

// ---- send side --------------------------------------------------------------------------------------------------------------
static unsigned char g_car_object[848];
static Writer g_car_kr;

static void __cdecl send_side(void* /*conn*/) {
    Serializer ser = {{}, nullptr};
    static Writer w;
    unsigned char packet[0x80];
    WideString name;
    Saved s_obj, s_a, s_b;
    ser.stream = &w;

    // PrAcquireCar through its replaced slot: X (car id of the request read before), result, flag, name
    {
        memset(packet, 0, sizeof(packet));
        put32at(packet + 20, 0x11223344); packet[24] = 1;
        const wchar_t* text = wide(&name, L"Car");
        memcpy(packet + 28, &text, 4);
        wreset(&w);
        (*(Method1*)0x8D9DB0)(packet, nullptr, &ser);
        static const unsigned char expected[19] = {102, 0, 0, 0, 0x44, 0x33, 0x22, 0x11, 1, 3, 0, 0, 0,
                                                   'C', 0, 'a', 0, 'r', 0};
        CHECK(w.n == 19 && memcmp(w.bytes, expected, 19) == 0);
        // a second reply on the same connection without a new request: X = 0
        wreset(&w);
        (*(Method1*)0x8D9DB0)(packet, nullptr, &ser);
        CHECK(w.n == 19 && w.bytes[0] == 0 && memcmp(w.bytes + 1, expected + 1, 18) == 0);
    }
    // MrMakeMissionFail through its replaced slot: u32, u8 + u32 0, u32 0, empty string
    {
        memset(packet, 0, sizeof(packet));
        put32at(packet + 20, 77); packet[24] = 7;
        wreset(&w);
        (*(Method1*)0x8D7B98)(packet, nullptr, &ser);
        static const unsigned char expected[17] = {77, 0, 0, 0, 7};
        CHECK(w.n == 17 && memcmp(w.bytes, expected, 17) == 0);
    }
    // PcGetCarUpgradeInfo through its replaced slot: u8 0, then the two objects (object writer stubbed out)
    {
        stub(&s_obj, 0x40A730, kRet, 1);
        memset(packet, 0, sizeof(packet));
        wreset(&w);
        (*(Method1*)0x8D7460)(packet, nullptr, &ser);
        CHECK(w.n == 1 && w.bytes[0] == 0);
        wreset(&w);
        (*(Method1*)0x8D7434)(packet, nullptr, &ser);  // PrGetCarInfo: the shared writer, nothing added
        CHECK(w.n == 0);
        // PcRUNResult: object (stub), u32 +24, u32 +28, list (stub) + u8 0, u8 0
        stub(&s_a, 0x4C5330, kReturnArg1, sizeof(kReturnArg1));
        put32at(packet + 24, 0xAAAA0001); put32at(packet + 28, 0xAAAA0002);
        wreset(&w);
        (*(Method1*)0x8DC59C)(packet, nullptr, &ser);
        static const unsigned char expected[10] = {0x01, 0x00, 0xAA, 0xAA, 0x02, 0x00, 0xAA, 0xAA, 0, 0};
        CHECK(w.n == 10 && memcmp(w.bytes, expected, 10) == 0);
        restore(&s_a);
        restore(&s_obj);
    }
    // MrAccept: 627 order u32 +20, u32 +40, u8 +32, u32 +36, u32 +28, u8 +24
    {
        memset(packet, 0, sizeof(packet));
        put32at(packet + 20, 0x20202020); packet[24] = 0x24; put32at(packet + 28, 0x28282828);
        packet[32] = 0x32; put32at(packet + 36, 0x36363636); put32at(packet + 40, 0x40404040);
        wreset(&w);
        (*(Method1*)0x8D7C34)(packet, nullptr, &ser);
        static const unsigned char expected[18] = {0x20, 0x20, 0x20, 0x20, 0x40, 0x40, 0x40, 0x40, 0x32,
                                                   0x36, 0x36, 0x36, 0x36, 0x28, 0x28, 0x28, 0x28, 0x24};
        CHECK(w.n == 18 && memcmp(w.bytes, expected, 18) == 0);
    }
    // team member element: u32, wstring, u8, u16, u16 (580 u8 +12), 16 zero bytes, u8 0
    {
        unsigned char element[16] = {0};
        put32at(element, 0x11111111);
        const wchar_t* text = wide(&name, L"ab");
        memcpy(element + 4, &text, 4);
        element[8] = 0x08; element[10] = 0x10; element[11] = 0x10; element[12] = 0x0C;
        wreset(&w);
        CHECK(((ElementFn)0x494590)(&ser, element) == &ser);
        static const unsigned char expected[34] = {0x11, 0x11, 0x11, 0x11, 2, 0, 0, 0, 'a', 0, 'b', 0,
                                                   0x08, 0x10, 0x10, 0x0C, 0x00};
        CHECK(w.n == 34 && memcmp(w.bytes, expected, 34) == 0);
    }
    // PcRUNApplyCount: u32 x4 + u32 0
    {
        memset(packet, 0, sizeof(packet));
        for (uint32_t i = 0; i < 4; i++) put32at(packet + 20 + 4 * i, 0xC0DE0000 + i);
        wreset(&w);
        (*(Method1*)0x8DC66C)(packet, nullptr, &ser);
        uint32_t tail;
        memcpy(&tail, w.bytes + 16, 4);
        CHECK(w.n == 20 && memcmp(w.bytes, packet + 20, 16) == 0 && tail == 0);
    }
    // PcRUNPrepare: key (stub), u32 +28, u32 +32, course (stub), u32 +48, u32 +56, u8 +52, u32 +60, u8 +64, u32 +68, + u8 0
    {
        stub(&s_a, 0x4C4BD0, kReturnArg1, sizeof(kReturnArg1));
        stub(&s_b, 0x415F00, kReturnArg1, sizeof(kReturnArg1));
        memset(packet, 0, sizeof(packet));
        put32at(packet + 28, 1); put32at(packet + 32, 2); put32at(packet + 48, 3); put32at(packet + 56, 4);
        packet[52] = 5; put32at(packet + 60, 6); packet[64] = 7; put32at(packet + 68, 0x08080808);
        wreset(&w);
        (*(Method1*)0x8DC458)(packet, nullptr, &ser);
        static const unsigned char expected[27] = {1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0, 5,
                                                   6, 0, 0, 0, 7, 8, 8, 8, 8, 0};
        CHECK(w.n == 27 && memcmp(w.bytes, expected, 27) == 0);
        restore(&s_a);
        restore(&s_b);
    }
    // McObjectiveSuccess: the team sender remembers the team of the packet, the writer appends it
    {
        unsigned char* mission = (unsigned char*)calloc(1, 0x400);  // no team objects: nothing is queued
        memset(packet, 0, sizeof(packet));
        put32at(packet, 0x8D7CC0);
        put32at(packet + 4, 3);  // reference count: the sender releases one
        put32at(packet + 20, 0x0A0A0A0A); put32at(packet + 24, 2);
        ((void(__fastcall*)(void*, void*, void*, uint32_t))0x66DD80)(mission, nullptr, packet, 3);
        uint32_t refs;
        memcpy(&refs, packet + 4, 4);
        CHECK(refs == 2);
        wreset(&w);
        (*(Method1*)0x8D7CC8)(packet, nullptr, &ser);
        uint32_t team;
        memcpy(&team, w.bytes + 22, 4);
        CHECK(w.n == 26 && team == 3 && memcmp(w.bytes, packet + 20, 8) == 0);
        free(mission);
    }
    // OcParamCar in the 627 layout (compared with the original writer's output by the caller)
    {
        ser.stream = &g_car_kr;
        wreset(&g_car_kr);
        ((Method1)0x456F30)(g_car_object, nullptr, &ser);
    }
}

static void test_car_mission() {
    // the patches, as bytes
    CHECK(in_dll(*(void**)0x8D9DB0) && in_dll(*(void**)0x8D7B98) && in_dll(*(void**)0x8D7460));
    CHECK(*(uint32_t*)0x8D7434 == 0x41E690);                    // PrGetCarInfo keeps the shared writer
    CHECK(*(unsigned char*)0x45F1A0 == 0x55 && *(unsigned char*)0x41E690 == 0x55);  // shared writers not detoured
    CHECK(in_dll(call_target(0x762609)));
    CHECK(*(unsigned char*)0x7625A0 == 0x55);                   // the enqueue itself is not detoured
    static const uint32_t detoured[] = {0x43F3A0, 0x43F7F0, 0x456F30, 0x429030, 0x4292A0, 0x4232C0, 0x4296C0,
                                        0x429E60, 0x42A5F0, 0x42A7D0, 0x494590, 0x66DD80, 0x45C6D0, 0x45BB60,
                                        0x45C1A0, 0x40B3A0};
    for (uint32_t va : detoured) CHECK(*(unsigned char*)(uintptr_t)va == 0xE9 && in_dll(call_target(va)));

    unsigned char* conn = (unsigned char*)calloc(1, 0x1200);
    put32at(conn, 0x8EA9A4);  // ClientTcpCommunicator
    Serializer ser = {{}, nullptr};
    unsigned char packet[0x80];

    // bodies used inside and outside the receive loop
    {
        unsigned char* p = g_mcevent4;
        le32(&p, 77);
        for (int i = 0; i < 8; i++) *p++ = (unsigned char)(0xA0 + i);
        *p++ = 4;
        le32(&p, 5);
        for (int i = 0; i < 8; i++) *p++ = (unsigned char)(0xB0 + i);
        le32(&p, 0x11223344); le32(&p, 0x55667788);
        p = g_matchfee;
        for (uint32_t i = 1; i <= 6; i++) le32(&p, 0x01010101 * i);
        *p++ = 1;
    }
    // OcParamCar object: every byte distinct enough, three strings, 5 option tokens, floats 1.0, 0, 2.0, 0...
    WideString s1, s2, s3;
    {
        for (int i = 0; i < 848; i++) g_car_object[i] = (unsigned char)(i * 7 + 3);
        const wchar_t* t1 = wide(&s1, L"Driver"); const wchar_t* t2 = wide(&s2, L"MyCar"); const wchar_t* t3 = wide(&s3, L"");
        memcpy(g_car_object + 748, &t1, 4); memcpy(g_car_object + 756, &t2, 4); memcpy(g_car_object + 768, &t3, 4);
        put32at(g_car_object + 196, 5);
        const float floats[7] = {1.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        memcpy(g_car_object + 776, floats, sizeof(floats));
    }

    run_in_loop(kRecvLoop, conn, recv_side);
    run_in_loop(kSendLoop, conn, send_side);

    // ---- the same calls outside a loop: the 580 behaviour is untouched ------------------------------------------------
    {
        memset(packet, 0, sizeof(packet));
        Reader r = {g_rvt, g_mcevent4, g_mcevent4 + sizeof(g_mcevent4)};
        ser.stream = &r;
        (*(Method1*)0x8D7D9C)(packet, nullptr, &ser);
        CHECK(r.cursor == g_mcevent4 + 25);  // the 580 reader stops before the 8 bytes of type 4
        Saved s_fee;
        stub(&s_fee, 0x48CE00, kReturnArg1, sizeof(kReturnArg1));
        Reader r2 = {g_rvt, g_matchfee, g_matchfee + sizeof(g_matchfee)};
        ser.stream = &r2;
        (*(Method1*)0x8D5900)(packet, nullptr, &ser);
        CHECK(r2.cursor == g_matchfee + 24);
        restore(&s_fee);
    }
    static Writer w;
    {
        ser.stream = &w;
        memset(packet, 0, sizeof(packet));
        put32at(packet + 20, 0x11223344); packet[24] = 1;
        wreset(&w);
        (*(Method1*)0x8D9DB0)(packet, nullptr, &ser);  // PrAcquireCar to another server: u32, u8
        CHECK(w.n == 5 && w.bytes[0] == 0x44 && w.bytes[4] == 1);
        wreset(&w);
        (*(Method1*)0x8D7B98)(packet, nullptr, &ser);  // MrMakeMissionFail
        CHECK(w.n == 5);
        wreset(&w);
        (*(Method1*)0x8DC66C)(packet, nullptr, &ser);  // PcRUNApplyCount: the copy for the Center stays 16 bytes
        CHECK(w.n == 16);
        put32at(packet + 20, 0x20202020); packet[24] = 0x24; put32at(packet + 28, 0x28282828);
        packet[32] = 0x32; put32at(packet + 36, 0x36363636); put32at(packet + 40, 0x40404040);
        wreset(&w);
        (*(Method1*)0x8D7C34)(packet, nullptr, &ser);  // MrAccept in the 580 order
        static const unsigned char legacy[18] = {0x20, 0x20, 0x20, 0x20, 0x24, 0x28, 0x28, 0x28, 0x28,
                                                 0x32, 0x36, 0x36, 0x36, 0x36, 0x40, 0x40, 0x40, 0x40};
        CHECK(w.n == 18 && memcmp(w.bytes, legacy, 18) == 0);
        unsigned char element[16] = {0};
        WideString name;
        const wchar_t* text = wide(&name, L"ab");
        memcpy(element + 4, &text, 4);
        element[12] = 0x0C;
        wreset(&w);
        ((ElementFn)0x494590)(&ser, element);  // 580 element: 12 bytes + the name
        CHECK(w.n == 16 && w.bytes[15] == 0x0C);
    }
    // OcParamCar: the original 0x456F30 on the same object; the 627 output must be that with 24 zero bytes after
    // the 168 slot bytes and 6 after the 42 slot bytes, nothing else different
    {
        wreset(&w);
        ((Method1)0x456F30)(g_car_object, nullptr, &ser);
        const int slots_end = 9 + 1 + 2 + 168;      // OcParamBase (u8 + 8 bytes), u8, u16, 168 bytes
        const int bytes_end = slots_end + 4 + 20 + 42;  // u32 count, 5 tokens, 42 bytes
        CHECK(w.n > bytes_end && g_car_kr.n == w.n + 30);
        static const unsigned char zeros[24] = {0};
        CHECK(memcmp(g_car_kr.bytes, w.bytes, (size_t)slots_end) == 0);
        CHECK(memcmp(g_car_kr.bytes + slots_end, zeros, 24) == 0);
        CHECK(memcmp(g_car_kr.bytes + slots_end + 24, w.bytes + slots_end, (size_t)(bytes_end - slots_end)) == 0);
        CHECK(memcmp(g_car_kr.bytes + bytes_end + 24, zeros, 6) == 0);
        CHECK(memcmp(g_car_kr.bytes + bytes_end + 30, w.bytes + bytes_end, (size_t)(w.n - bytes_end)) == 0);
        CHECK(memcmp(w.bytes + 12, g_car_object + 28, 168) == 0);  // the original really wrote the slot ids there
    }
    // ---- the class filter at the queue push call ---------------------------------------------------------------------
    {
        typedef char(__fastcall * PushFn)(void* conn, void* edx, void* packet);
        const PushFn push = (PushFn)call_target(0x762609);
        static const unsigned char pushed[] = {0xB0, 0x01, 0xC2, 0x04, 0x00};  // the real push: mov al,1 / ret 4
        Saved s_push;
        stub(&s_push, 0x762DF0, pushed, sizeof(pushed));
        unsigned char unknown[0x20] = {0}, known[0x20] = {0};
        put32at(unknown, 0x8D5378); put32at(unknown + 4, 2);  // PcApplyGlobalGameEvent, two references
        put32at(known, 0x8D9DA8); put32at(known + 4, 2);      // PrAcquireCar
        unsigned char* other = (unsigned char*)calloc(1, 0x1200);  // not a client connection
        uint32_t refs;
        CHECK(push(conn, nullptr, known) == 1);
        CHECK(push(other, nullptr, unknown) == 1);
        memcpy(&refs, unknown + 4, 4);
        CHECK(refs == 2);
        CHECK(push(conn, nullptr, unknown) == 0);  // not queued; the reference of the push released by 0x401CE0
        memcpy(&refs, unknown + 4, 4);
        CHECK(refs == 1);
        restore(&s_push);
        free(other);
    }
    free(conn);
}

}  // namespace cm
