// "db": the DLL's own database access. src\gs\db.cpp is compiled INTO this file (RC627_DB_TEST leaves out the part
// that reads the server's memory and hooks into the init ring), so the queue, the worker thread, the breaker and the
// ODBC backend are the code the DLL runs. The backend is replaced by a fake for the queue tests.
//
// Optional live check of the ODBC backend (read only): set RC627_DB_LIVE to "server|database|user|password"
// (e.g. the values of the center server's gameDb element) and the test connects and calls dbo.GetCarList, a
// SELECT-only procedure of the 580 schema. Without the variable it is skipped.
#define RC627_DB_TEST
#include "../src/gs/db.cpp"

#include "../src/gs/hook_table_db.h"
#include "gs_tests_ray.h"

using namespace rc627::gs;
using namespace rc627::gs::db;

RC627_TEST(db_connector_layout) {
    // a the::DbConnector as 0x766720 leaves it
    uint8_t c[kConnectorSize];
    memset(c, 0xCC, sizeof(c));
    static const wchar_t server[] = L"tcp:127.0.0.1,14330", database[] = L"GameDB00", user[] = L"login", pass[] = L"p;w}d";
    const struct { int id_at, vt_at, value_at; uint32_t id; const wchar_t* text; } props[] = {
        {68, 104, 112, 59, server}, {120, 156, 164, 233, database}, {172, 208, 216, 12, user}, {224, 260, 268, 9, pass}};
    for (const auto& p : props) {
        memcpy(c + p.id_at, &p.id, 4);
        const uint16_t vt = 8;
        memcpy(c + p.vt_at, &vt, 2);
        memcpy(c + p.value_at, &p.text, sizeof(p.text));
    }
    Target t;
    const char* why = "x";
    CHECK(parse_connector(c, t, &why) && why[0] == 0);
    CHECK(t.server == server && t.database == database && t.user == user && t.password == pass);
    // the offsets are the ones the EXE's instructions use: +0x44/+0x70, +0x78/+0xA4, +0xAC/+0xD8, +0xE0/+0x10C
    CHECK(kConnDataSourceId.bytes[2] == 68 && kConnDataSourceValue.bytes[2] == 112);
    CHECK(kConnCatalogId.bytes[2] == 120 && kConnCatalogValue.bytes[2] == 164);
    CHECK(kConnUserId.bytes[2] == 172 && kConnUserValue.bytes[2] == 216);
    CHECK(kConnPasswordId.bytes[2] == 224 && kConnPasswordValue.bytes[2] == 0x0C && kConnPasswordValue.bytes[3] == 0x01);
    CHECK(kConnDataSourceId.bytes[3] == 59 && kConnCatalogId.bytes[3] == 233 && kConnUserId.bytes[6] == 12 &&
          kConnPasswordId.bytes[6] == 9);
    // the globals of the game DB pick
    uint32_t array_global, count_global;
    memcpy(&array_global, kGameDbPick.bytes + 1, 4);
    memcpy(&count_global, kGameDbPick.bytes + 15, 4);
    CHECK(array_global == kGameDbArray && count_global == kGameDbCount);

    // refused: wrong property id, value that is not a BSTR, empty data source, no connector
    uint8_t bad[kConnectorSize];
    memcpy(bad, c, sizeof(c));
    const uint32_t other = 60;
    memcpy(bad + 68, &other, 4);
    CHECK(!parse_connector(bad, t, &why) && strcmp(why, "data source") == 0);
    memcpy(bad, c, sizeof(c));
    const uint16_t vt_i4 = 3;
    memcpy(bad + 260, &vt_i4, 2);
    CHECK(!parse_connector(bad, t, &why) && strcmp(why, "password") == 0);
    memcpy(bad, c, sizeof(c));
    const wchar_t* empty = L"";
    memcpy(bad + 112, &empty, sizeof(empty));
    CHECK(!parse_connector(bad, t, &why));
    CHECK(!parse_connector(nullptr, t, &why));
    // a null BSTR for user / password is an empty string
    memcpy(bad, c, sizeof(c));
    const wchar_t* null_text = nullptr;
    memcpy(bad + 268, &null_text, sizeof(null_text));
    CHECK(parse_connector(bad, t, &why) && t.password.empty());
}

RC627_TEST(db_connection_string) {
    Target t;
    t.server = L"tcp:127.0.0.1,14330";
    t.database = L"GameDB00";
    t.user = L"RC627GameLocal";
    t.password = L"a;b}c=d";
    CHECK(connection_string(L"SQL Server", t) ==
          L"DRIVER={SQL Server};SERVER=tcp:127.0.0.1,14330;DATABASE=GameDB00;UID=RC627GameLocal;PWD={a;b}}c=d};APP=rc627gs;");
    CHECK(connection_string(L"ODBC Driver 18 for SQL Server", t).find(L"Encrypt=no;TrustServerCertificate=yes;") !=
          std::wstring::npos);
    CHECK(connection_string(L"ODBC Driver 17 for SQL Server", t).find(L"Encrypt") == std::wstring::npos);
    const std::wstring logged = connection_string_for_log(L"SQL Server", t);
    CHECK(logged.find(L"a;b") == std::wstring::npos && logged.find(L"PWD={***}") != std::wstring::npos);
    CHECK(odbc_value(L"") == L"{}" && odbc_value(L"(localdb)\\RC627H231127") == L"(localdb)\\RC627H231127" &&
          odbc_value(L"{x") == L"{{x}" && odbc_value(L"p w") == L"{p w}");
}

RC627_TEST(db_call_text_and_breaker) {
    Call c = make_call(L"RAY_GetBonusCapsule", 12579);
    in(c, 12579);
    out(c);
    out(c);
    out(c);
    CHECK(call_text(c) == L"{? = call dbo.RAY_GetBonusCapsule(?,?,?,?)}");
    CHECK(c.count == 4 && !c.output[0] && c.output[1] && c.output[3] && c.value[0] == 12579 && c.key == 12579);
    CHECK(call_text(make_call(L"RAY_X", 1)) == L"{? = call dbo.RAY_X}");
    for (int i = 0; i < 10; i++) in(c, i);
    CHECK(c.count == kMaxParams);

    Breaker b;
    CHECK(b.may_try(0) && !b.open);
    b.failed(1000);
    CHECK(b.open && !b.may_try(1000) && !b.may_try(2999) && b.may_try(3000));  // 2 s after the first failure
    b.failed(3000);
    CHECK(!b.may_try(6999) && b.may_try(7000));                                // 4 s
    b.failed(7000);
    b.failed(15000);
    b.failed(31000);
    CHECK(b.failures == 5 && !b.may_try(60999) && b.may_try(61000));           // 30 s from the fifth on
    b.succeeded();
    CHECK(!b.open && b.may_try(0) && b.failures == 0);
}

namespace {

uint64_t g_now = 0;
uint64_t test_now() { return g_now; }

struct FakeBackend : Backend {
    bool reachable = true;
    bool connected = false;
    int connects = 0, disconnects = 0, executes = 0;
    int lose_next = 0;       // the next N executes report a dead connection
    int fail_next = 0;       // the next N executes fail on the server (connection fine)
    DWORD execute_sleep = 0;
    std::vector<int32_t> seen;  // first input value of each executed call, in order
    uint32_t shard_of(uint32_t key) override { return key % 2; }
    bool connect(uint32_t, std::string& error) override {
        if (connected) return true;
        connects++;
        if (!reachable) {
            error = "unreachable";
            return false;
        }
        connected = true;
        return true;
    }
    void disconnect(uint32_t) override {
        disconnects++;
        connected = false;
    }
    Status execute(uint32_t, const Call& call, Result& result, std::string& error) override {
        executes++;
        if (execute_sleep) Sleep(execute_sleep);
        if (lose_next > 0) {
            lose_next--;
            error = "08S01: gone";
            return kLost;
        }
        if (fail_next > 0) {
            fail_next--;
            error = "42000: no such procedure";
            return kFailed;
        }
        seen.push_back(call.value[0]);
        result.ret = 0;
        for (int i = 0; i < call.count; i++) result.value[i] = call.output[i] ? call.value[0] + 100 + i : call.value[i];
        if (call.columns == 2) {
            result.rows = 2;
            result.cells[0] = 1; result.cells[1] = 5; result.cells[2] = 9; result.cells[3] = 1;
        }
        return kOk;
    }
};

Call get_call(int32_t character) {
    Call c = make_call(L"RAY_GetQuestAutoPoint", (uint32_t)character);
    in(c, character);
    out(c);
    return c;
}

}  // namespace

RC627_TEST(db_engine_calls) {
    g_now = 1000;
    FakeBackend backend;
    Engine* e = engine_create(&backend, test_now);
    Result r;
    CHECK(!engine_call(e, get_call(7), r, 100));  // not started: no queueing, no wait
    CHECK(engine_start(e) && engine_start(e));
    CHECK(engine_call(e, get_call(7), r, 2000) && r.ok && r.ret == 0 && r.value[0] == 7 && r.value[1] == 108);
    Call rows = make_call(L"RAY_GetPlayEventLog", 7);
    in(rows, 7);
    rows.columns = 2;
    rows.max_rows = 16;
    CHECK(engine_call(e, rows, r, 2000) && r.rows == 2 && r.cells[0] == 1 && r.cells[1] == 5 && r.cells[2] == 9);
    CHECK(backend.connects == 1 && engine_available(e));

    // a dead connection inside a call: reopened once, the call succeeds
    backend.lose_next = 1;
    CHECK(engine_call(e, get_call(8), r, 2000) && r.value[1] == 109);
    CHECK(backend.disconnects == 1 && backend.connects == 2 && engine_counters(e).reconnects == 1);

    // a statement that fails on the server (procedure missing): false, the connection is kept, no breaker
    backend.fail_next = 1;
    CHECK(!engine_call(e, get_call(9), r, 2000));
    CHECK(backend.disconnects == 1 && engine_available(e) && engine_counters(e).failed == 1);
    CHECK(engine_call(e, get_call(9), r, 2000));

    // writes are executed in the order they were posted
    backend.seen.clear();
    for (int i = 0; i < 20; i++) CHECK(engine_post(e, get_call(100 + i)));
    CHECK(engine_drain(e, 5000));
    CHECK(backend.seen.size() == 20);
    for (int i = 0; i < 20 && i < (int)backend.seen.size(); i++) CHECK(backend.seen[i] == 100 + i);

    // a caller never waits longer than it asked for; the late result is discarded and the next call works
    backend.execute_sleep = 300;
    const DWORD t0 = GetTickCount();
    CHECK(!engine_call(e, get_call(10), r, 30));
    CHECK(GetTickCount() - t0 < 250 && engine_counters(e).timeouts == 1);
    backend.execute_sleep = 0;
    CHECK(engine_drain(e, 5000));
    CHECK(engine_call(e, get_call(11), r, 2000) && r.value[0] == 11);
    engine_stop(e);
}

RC627_TEST(db_engine_outage) {
    g_now = 1000;
    FakeBackend backend;
    backend.reachable = false;
    Engine* e = engine_create(&backend, test_now);
    CHECK(engine_start(e));
    Result r;
    // the database is away: the first call tries once and fails
    CHECK(!engine_call(e, get_call(1), r, 2000));
    CHECK(backend.connects == 1 && !engine_available(e));
    // from then on callers are refused at once, without touching the backend, until the retry time
    const long refused_before = engine_counters(e).fast_refusals;
    const DWORD t0 = GetTickCount();
    for (int i = 0; i < 50; i++) CHECK(!engine_call(e, get_call(2), r, 2000));
    CHECK(GetTickCount() - t0 < 500 && backend.connects == 1);
    CHECK(engine_counters(e).fast_refusals == refused_before + 50);
    // writes posted meanwhile are kept, not executed and not lost
    for (int i = 0; i < 5; i++) CHECK(engine_post(e, get_call(200 + i)));
    CHECK(engine_drain(e, 5000));
    CHECK(backend.executes == 0 && engine_counters(e).kept_writes == 5 && backend.connects == 1);

    // retry time reached but still away: one more attempt, the writes stay kept
    g_now += 2000;
    CHECK(!engine_call(e, get_call(3), r, 2000));
    CHECK(engine_drain(e, 5000));
    CHECK(backend.connects >= 2 && backend.executes == 0 && engine_counters(e).dropped_writes == 0);
    const int attempts = backend.connects;

    // the database is back: after the retry time the kept writes go out first, in order, then new work
    backend.reachable = true;
    CHECK(!engine_call(e, get_call(4), r, 2000) && backend.connects == attempts);  // not yet time
    g_now += 60000;
    CHECK(engine_call(e, get_call(5), r, 2000) && r.value[1] == 106);
    CHECK(engine_drain(e, 5000));
    CHECK(backend.seen.size() == 6);
    if (backend.seen.size() == 6) {
        for (int i = 0; i < 5; i++) CHECK(backend.seen[i] == 200 + i);
        CHECK(backend.seen[5] == 5);
    }
    CHECK(engine_available(e) && engine_counters(e).dropped_writes == 0);

    // the connection dies and cannot be reopened: the write that hit it is kept and sent after the outage
    backend.seen.clear();
    backend.lose_next = 1;
    backend.reachable = false;
    CHECK(engine_post(e, get_call(300)));
    CHECK(engine_drain(e, 5000));
    CHECK(!engine_available(e) && backend.seen.empty());
    backend.reachable = true;
    g_now += 60000;
    for (int i = 0; i < 300 && backend.seen.empty(); i++) Sleep(10);  // the worker looks at kept writes once a second
    CHECK(backend.seen.size() == 1 && backend.seen[0] == 300);
    engine_stop(e);
}

RC627_TEST(db_exe_bytes) {
    if (!rc627_test_exe()) { printf("gs_tests: no GameServer.exe given, db EXE byte test skipped\n"); return; }
    for (const Site* s : {&kGameDbPick, &kConnDataSourceId, &kConnDataSourceValue, &kConnCatalogId, &kConnCatalogValue,
                          &kConnUserId, &kConnUserValue, &kConnPasswordId, &kConnPasswordValue})
        CHECK(ray_site_in_exe(*s));
    std::vector<uint8_t> b;
    // the::DbConnector initialiser: thiscall with five stack arguments
    static const uint8_t ret14[] = {0xC2, 0x14, 0x00};
    CHECK(rc627_test_exe_bytes(0x76692C, 3, b) && memcmp(b.data(), ret14, 3) == 0);
    // the property values are BSTRs: mov word [eax+68h], 8 (VT_BSTR) for the data source
    static const uint8_t vt[] = {0x66, 0xC7, 0x40, 0x68, 0x08, 0x00};
    CHECK(rc627_test_exe_bytes(0x766806, sizeof(vt), b) && memcmp(b.data(), vt, sizeof(vt)) == 0);
}

namespace {
Target g_live;
bool live_target(uint32_t, Target& t, std::string&) {
    t = g_live;
    return true;
}
uint32_t live_shards() { return 1; }
uint64_t live_now() { return GetTickCount64(); }
}  // namespace

RC627_TEST(db_live_odbc_optional) {
    wchar_t spec[512];
    const DWORD n = GetEnvironmentVariableW(L"RC627_DB_LIVE", spec, 512);
    if (n == 0 || n >= 512) { printf("gs_tests: RC627_DB_LIVE not set, live ODBC check skipped\n"); return; }
    std::wstring parts[4];
    int k = 0;
    for (const wchar_t* p = spec; *p; p++) {
        if (*p == L'|' && k < 3) k++;
        else parts[k] += *p;
    }
    CHECK(k == 3);
    g_live.server = parts[0];
    g_live.database = parts[1];
    g_live.user = parts[2];
    g_live.password = parts[3];
    Backend* backend = odbc_backend_create(live_target, live_shards, L"");
    Engine* e = engine_create(backend, live_now);
    CHECK(engine_start(e));
    Result r;
    CHECK(engine_call(e, Call(), r, 20000));  // connect only
    // dbo.GetCarList @CharacterID: SELECT only; first column CarIDX int. RETURN value and rows through the same path
    // the RAY_ procedures use.
    Call c = make_call(L"GetCarList", 12585);
    in(c, 12585);
    c.columns = 1;
    c.max_rows = 8;
    const bool ok = engine_call(e, c, r, 20000);
    CHECK(ok && r.ret == 0);
    printf("gs_tests: live ODBC: GetCarList(12585) ok=%d return=%d rows=%d first CarIDX=%d\n", ok ? 1 : 0, (int)r.ret,
           r.rows, r.rows ? (int)r.cells[0] : 0);
    // a procedure that does not exist fails without losing the connection
    Call missing = make_call(L"RAY_NoSuchProcedure627", 1);
    in(missing, 1);
    CHECK(!engine_call(e, missing, r, 20000) && engine_available(e));
    CHECK(engine_call(e, c, r, 20000));
    const Counters n2 = engine_counters(e);
    CHECK(n2.reconnects == 0 && n2.failed == 1);
    engine_stop(e);
}
