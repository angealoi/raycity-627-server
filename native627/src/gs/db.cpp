// rc627gs "db": see db.h (shape) and wire_db.h (where the connection data comes from).
// tests\gs_tests_db.cpp compiles this file with RC627_DB_TEST defined: the queue and the ODBC backend without the
// part that belongs to the server process (bottom of the file).
#include <windows.h>

#include <sql.h>
#include <sqlext.h>

#include <deque>
#include <memory>
#include <string>

#include "../common/log.h"
#include "db.h"

#pragma comment(lib, "odbc32.lib")

namespace rc627 {
namespace gs {
namespace db {

// =====================================================================================================================
// queue + worker
// =====================================================================================================================
namespace {

const size_t kMaxQueued = 4096;  // new jobs
const size_t kMaxKept = 2048;    // writes waiting for the database to come back

struct Job {
    Call call;
    Result result;
    HANDLE done = nullptr;  // sync jobs: set when the worker is finished with the job
    bool sync = false;
    bool from_kept = false;
    volatile long abandoned = 0;  // the caller stopped waiting
    ~Job() {
        if (done) CloseHandle(done);
    }
};
typedef std::shared_ptr<Job> JobPtr;

struct Lock {
    CRITICAL_SECTION* cs;
    explicit Lock(CRITICAL_SECTION* c) : cs(c) { EnterCriticalSection(cs); }
    ~Lock() { LeaveCriticalSection(cs); }
};

}  // namespace

class Engine {
public:
    Backend* backend = nullptr;
    uint64_t (*now)() = nullptr;
    CRITICAL_SECTION lock;
    std::deque<JobPtr> queue;
    std::deque<JobPtr> kept;
    HANDLE wake = nullptr;
    HANDLE thread = nullptr;
    bool started = false;
    bool stopping = false;
    bool busy = false;
    bool up = false;          // the last job reached the database
    bool connecting = false;  // the worker is inside a connection attempt: callers do not queue behind it
    Breaker breaker;
    Counters counters = {};
    long errors_logged = 0;

    void log_error(const char* what, const Call& call, const std::string& error) {
        const long n = ++errors_logged;
        if (n <= 5 || n % 100 == 0)
            log_printf("db: %s (%ls): %s [error %ld; the first 5 and every 100th are logged]", what,
                       call.procedure && *call.procedure ? call.procedure : L"connect", error.c_str(), n);
    }

    // connect + execute, one reconnect when the connection turned out to be dead
    Backend::Status attempt(const Call& call, Result& result) {
        std::string error;
        const uint32_t shard = backend->shard_of(call.key);
        const bool was_up = up;
        if (!was_up) {
            Lock g(&lock);
            connecting = true;
        }
        Backend::Status st = Backend::kLost;
        for (int round = 0; round < 2; round++) {
            if (!backend->connect(shard, error)) {
                log_error("connection failed", call, error);
                st = Backend::kLost;
                break;
            }
            if (!call.procedure || !*call.procedure) {  // warm-up job: the connection is all that was asked for
                st = Backend::kOk;
                break;
            }
            st = backend->execute(shard, call, result, error);
            if (st != Backend::kLost) break;
            backend->disconnect(shard);
            {
                Lock g(&lock);
                connecting = true;
                counters.reconnects++;
            }
            if (round == 1) log_error("connection lost twice", call, error);
        }
        if (st == Backend::kFailed) log_error("call failed", call, error);
        Lock g(&lock);
        connecting = false;
        up = st != Backend::kLost;
        if (up && !was_up) log_printf("db: the database is reachable");
        return st;
    }

    void keep(const JobPtr& job) {  // lock held
        if (job->from_kept) {
            kept.push_front(job);
        } else {
            job->from_kept = true;
            kept.push_back(job);
            counters.kept_writes++;
        }
        while (kept.size() > kMaxKept) {
            kept.pop_front();
            counters.dropped_writes++;
        }
    }

    void run(const JobPtr& job) {
        if (job->sync && job->abandoned) return;
        bool allowed;
        {
            Lock g(&lock);
            allowed = breaker.may_try(now());
            if (!allowed) {
                if (job->sync) {
                    counters.fast_refusals++;
                } else {
                    keep(job);
                    return;
                }
            }
        }
        if (!allowed) {
            job->result.ok = false;
            SetEvent(job->done);
            return;
        }
        const Backend::Status st = attempt(job->call, job->result);
        {
            Lock g(&lock);
            if (st == Backend::kOk) {
                breaker.succeeded();
                counters.executed++;
            } else if (st == Backend::kFailed) {
                breaker.succeeded();  // the server answered: the connection is fine
                counters.failed++;
            } else {
                const bool first = !breaker.open;
                breaker.failed(now());
                if (first)
                    log_printf("db: the database is not reachable; features keep their state in memory, writes are "
                               "kept (at most %u) and retried", (unsigned)kMaxKept);
                if (!job->sync) keep(job);
            }
        }
        job->result.ok = st == Backend::kOk;
        if (job->sync) SetEvent(job->done);
    }

    static DWORD WINAPI thread_main(LPVOID self) {
        ((Engine*)self)->work();
        return 0;
    }

    void work() {
        for (;;) {
            WaitForSingleObject(wake, 1000);
            for (;;) {
                JobPtr job;
                {
                    Lock g(&lock);
                    if (stopping) return;
                    if (!kept.empty() && breaker.may_try(now())) {
                        job = kept.front();
                        kept.pop_front();
                    } else if (!queue.empty()) {
                        job = queue.front();
                        queue.pop_front();
                    } else {
                        busy = false;
                        break;
                    }
                    busy = true;
                }
                run(job);
            }
        }
    }
};

Engine* engine_create(Backend* backend, uint64_t (*now_ms)()) {
    Engine* e = new Engine();
    e->backend = backend;
    e->now = now_ms;
    InitializeCriticalSection(&e->lock);
    e->wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    return e;
}

bool engine_start(Engine* e) {
    Lock g(&e->lock);
    if (e->started) return true;
    if (!e->wake) return false;
    e->thread = CreateThread(nullptr, 0, Engine::thread_main, e, 0, nullptr);
    e->started = e->thread != nullptr;
    return e->started;
}

void engine_stop(Engine* e) {
    {
        Lock g(&e->lock);
        e->stopping = true;
    }
    SetEvent(e->wake);
    if (e->thread) {
        WaitForSingleObject(e->thread, INFINITE);
        CloseHandle(e->thread);
    }
    CloseHandle(e->wake);
    DeleteCriticalSection(&e->lock);
    delete e;
}

bool engine_call(Engine* e, const Call& call, Result& result, uint32_t wait_ms) {
    JobPtr job = std::make_shared<Job>();
    job->call = call;
    job->sync = true;
    {
        Lock g(&e->lock);
        if (!e->started || e->stopping) return false;
        if (e->connecting || !e->breaker.may_try(e->now()) || e->queue.size() >= kMaxQueued) {
            e->counters.fast_refusals++;
            return false;
        }
        job->done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!job->done) return false;
        e->queue.push_back(job);
    }
    SetEvent(e->wake);
    if (WaitForSingleObject(job->done, wait_ms) != WAIT_OBJECT_0) {
        InterlockedExchange(&job->abandoned, 1);
        Lock g(&e->lock);
        e->counters.timeouts++;
        return false;
    }
    result = job->result;
    return result.ok;
}

bool engine_post(Engine* e, const Call& call) {
    JobPtr job = std::make_shared<Job>();
    job->call = call;
    {
        Lock g(&e->lock);
        if (!e->started || e->stopping) return false;
        if (e->queue.size() >= kMaxQueued) {
            e->counters.dropped_writes++;
            return false;
        }
        e->queue.push_back(job);
    }
    SetEvent(e->wake);
    return true;
}

bool engine_available(Engine* e) {
    Lock g(&e->lock);
    return e->started && !e->stopping && !e->connecting && !e->breaker.open;
}

Counters engine_counters(Engine* e) {
    Lock g(&e->lock);
    return e->counters;
}

bool engine_drain(Engine* e, uint32_t wait_ms) {
    const DWORD start = GetTickCount();
    for (;;) {
        {
            Lock g(&e->lock);
            if (e->queue.empty() && !e->busy) return true;
        }
        if (GetTickCount() - start > wait_ms) return false;
        SetEvent(e->wake);
        Sleep(1);
    }
}

// =====================================================================================================================
// ODBC
// =====================================================================================================================
namespace {

const uint32_t kMaxShards = 16;
const SQLULEN kLoginTimeoutSeconds = 3;
const SQLULEN kQueryTimeoutSeconds = 5;
// The legacy driver comes with every Windows (32 and 64 bit) and is the ODBC twin of the SQLOLEDB provider the 580
// server itself connects with; the others are tried when it is missing or refused.
const wchar_t* const kDrivers[] = {L"SQL Server", L"ODBC Driver 17 for SQL Server", L"ODBC Driver 18 for SQL Server",
                                   L"SQL Server Native Client 11.0"};

std::string utf8(const wchar_t* w) {
    char buf[1024];
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, sizeof(buf) - 1, nullptr, nullptr);
    if (n <= 0) return std::string();
    buf[sizeof(buf) - 1] = 0;
    return std::string(buf);
}

// "state: message" of every diagnostic record; `lost` when a record says the connection is gone
std::string diagnostics(SQLSMALLINT type, SQLHANDLE handle, bool* lost) {
    std::string text;
    for (SQLSMALLINT i = 1; i <= 4; i++) {
        SQLWCHAR state[8] = {0}, message[512] = {0};
        SQLINTEGER native = 0;
        SQLSMALLINT length = 0;
        const SQLRETURN rc = SQLGetDiagRecW(type, handle, i, state, &native, message, 511, &length);
        if (!SQL_SUCCEEDED(rc)) break;
        if (lost && state[0] == L'0' && state[1] == L'8') *lost = true;
        if (!text.empty()) text += " | ";
        text += utf8((const wchar_t*)state) + ": " + utf8((const wchar_t*)message);
    }
    return text.empty() ? std::string("no diagnostic record") : text;
}

class OdbcBackend : public Backend {
    SQLHENV env_ = nullptr;
    SQLHDBC dbc_[kMaxShards] = {};
    bool (*target_)(uint32_t, Target&, std::string&);
    uint32_t (*shards_)();
    std::wstring preferred_;
    int working_ = -1;  // index into kDrivers of the driver that connected, -2 = the preferred one

public:
    OdbcBackend(bool (*target)(uint32_t, Target&, std::string&), uint32_t (*shards)(), const wchar_t* preferred)
        : target_(target), shards_(shards), preferred_(preferred ? preferred : L"") {}

    uint32_t shard_of(uint32_t key) override {
        const uint32_t n = shards_ ? shards_() : 1;
        return n ? key % n : 0;
    }

    bool try_driver(const std::wstring& driver, const Target& t, uint32_t shard, std::string& error) {
        SQLHDBC dbc = nullptr;
        if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, env_, &dbc))) {
            error = "SQLAllocHandle(DBC) failed";
            return false;
        }
        SQLSetConnectAttrW(dbc, SQL_ATTR_LOGIN_TIMEOUT, (SQLPOINTER)kLoginTimeoutSeconds, 0);
        std::wstring text = connection_string(driver, t);
        SQLWCHAR out[8];
        SQLSMALLINT out_len = 0;
        const SQLRETURN rc = SQLDriverConnectW(dbc, nullptr, (SQLWCHAR*)text.c_str(), SQL_NTS, out, 0, &out_len,
                                               SQL_DRIVER_NOPROMPT);
        if (!SQL_SUCCEEDED(rc)) {
            if (!error.empty()) error += " || ";
            error += utf8(driver.c_str()) + " -> " + diagnostics(SQL_HANDLE_DBC, dbc, nullptr);
            SQLFreeHandle(SQL_HANDLE_DBC, dbc);
            return false;
        }
        dbc_[shard] = dbc;
        log_printf("db: connected, game DB %u, %ls", (unsigned)shard, connection_string_for_log(driver, t).c_str());
        return true;
    }

    bool connect(uint32_t shard, std::string& error) override {
        if (shard >= kMaxShards) {
            error = "game DB index out of range";
            return false;
        }
        if (dbc_[shard]) return true;
        if (!env_) {
            if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env_))) {
                env_ = nullptr;
                error = "SQLAllocHandle(ENV) failed";
                return false;
            }
            SQLSetEnvAttr(env_, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
        }
        Target t;
        std::string why;
        if (!target_(shard, t, why)) {
            error = "no connection data: " + why;
            return false;
        }
        error.clear();
        if (working_ == -2) return try_driver(preferred_, t, shard, error);
        if (working_ >= 0) return try_driver(kDrivers[working_], t, shard, error);
        if (!preferred_.empty() && try_driver(preferred_, t, shard, error)) {
            working_ = -2;
            return true;
        }
        for (int i = 0; i < (int)(sizeof(kDrivers) / sizeof(kDrivers[0])); i++) {
            if (try_driver(kDrivers[i], t, shard, error)) {
                working_ = i;
                return true;
            }
        }
        return false;
    }

    void disconnect(uint32_t shard) override {
        if (shard >= kMaxShards || !dbc_[shard]) return;
        SQLDisconnect(dbc_[shard]);
        SQLFreeHandle(SQL_HANDLE_DBC, dbc_[shard]);
        dbc_[shard] = nullptr;
    }

    Status fail(SQLHSTMT st, SQLHDBC dbc, const char* step, std::string& error) {
        bool lost = false;
        error = std::string(step) + ": " + diagnostics(SQL_HANDLE_STMT, st, &lost);
        SQLUINTEGER dead = SQL_CD_FALSE;
        if (SQL_SUCCEEDED(SQLGetConnectAttrW(dbc, SQL_ATTR_CONNECTION_DEAD, &dead, 0, nullptr)) && dead == SQL_CD_TRUE)
            lost = true;
        SQLFreeHandle(SQL_HANDLE_STMT, st);
        return lost ? kLost : kFailed;
    }

    Status execute(uint32_t shard, const Call& call, Result& result, std::string& error) override {
        SQLHDBC dbc = shard < kMaxShards ? dbc_[shard] : nullptr;
        if (!dbc) {
            error = "not connected";
            return kLost;
        }
        if (call.count < 0 || call.count > kMaxParams || call.columns < 0) {
            error = "invalid call";
            return kFailed;
        }
        SQLHSTMT st = nullptr;
        if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, dbc, &st))) {
            error = "SQLAllocHandle(STMT) failed";
            return kLost;
        }
        SQLSetStmtAttrW(st, SQL_ATTR_QUERY_TIMEOUT, (SQLPOINTER)kQueryTimeoutSeconds, 0);
        SQLINTEGER ret = 0, values[kMaxParams] = {};
        SQLLEN lengths[1 + kMaxParams] = {};
        SQLRETURN rc = SQLBindParameter(st, 1, SQL_PARAM_OUTPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &ret, 0, &lengths[0]);
        for (int i = 0; SQL_SUCCEEDED(rc) && i < call.count; i++) {
            values[i] = call.value[i];
            rc = SQLBindParameter(st, (SQLUSMALLINT)(i + 2), call.output[i] ? SQL_PARAM_OUTPUT : SQL_PARAM_INPUT,
                                  SQL_C_SLONG, SQL_INTEGER, 0, 0, &values[i], 0, &lengths[i + 1]);
        }
        if (!SQL_SUCCEEDED(rc)) return fail(st, dbc, "bind", error);
        const std::wstring text = call_text(call);
        rc = SQLExecDirectW(st, (SQLWCHAR*)text.c_str(), SQL_NTS);
        if (!SQL_SUCCEEDED(rc) && rc != SQL_NO_DATA) return fail(st, dbc, "execute", error);
        result.rows = 0;
        bool first = true;
        while (rc != SQL_NO_DATA) {
            SQLSMALLINT columns = 0;
            SQLNumResultCols(st, &columns);
            if (columns > 0 && first && call.columns > 0) {
                first = false;
                if (columns < call.columns) {
                    error = "the result set has fewer columns than the call expects";
                    SQLFreeHandle(SQL_HANDLE_STMT, st);
                    return kFailed;
                }
                for (;;) {
                    rc = SQLFetch(st);
                    if (rc == SQL_NO_DATA) break;
                    if (!SQL_SUCCEEDED(rc)) return fail(st, dbc, "fetch", error);
                    if (result.rows >= call.max_rows || (result.rows + 1) * call.columns > kMaxCells) continue;
                    for (int c = 0; c < call.columns; c++) {
                        SQLINTEGER v = 0;
                        SQLLEN n = 0;
                        if (!SQL_SUCCEEDED(SQLGetData(st, (SQLUSMALLINT)(c + 1), SQL_C_SLONG, &v, 0, &n)))
                            return fail(st, dbc, "get data", error);
                        result.cells[result.rows * call.columns + c] = n == SQL_NULL_DATA ? 0 : (int32_t)v;
                    }
                    result.rows++;
                }
            }
            // outputs and the return value arrive after the last result set
            rc = SQLMoreResults(st);
            if (!SQL_SUCCEEDED(rc) && rc != SQL_NO_DATA) return fail(st, dbc, "more results", error);
        }
        result.ret = lengths[0] == SQL_NULL_DATA ? 0 : (int32_t)ret;
        for (int i = 0; i < call.count; i++)
            result.value[i] = lengths[i + 1] == SQL_NULL_DATA ? 0 : (int32_t)values[i];
        SQLFreeHandle(SQL_HANDLE_STMT, st);
        return kOk;
    }
};

}  // namespace

Backend* odbc_backend_create(bool (*target)(uint32_t, Target&, std::string&), uint32_t (*shards)(),
                             const wchar_t* preferred_driver) {
    return new OdbcBackend(target, shards, preferred_driver);
}

}  // namespace db
}  // namespace gs
}  // namespace rc627

// =====================================================================================================================
// the server process: connection data out of the server's memory, start in the init ring
// =====================================================================================================================
#ifndef RC627_DB_TEST
#include "../common/ini.h"
#include "gs.h"
#include "hook_table_db.h"
#include "reg.h"

namespace rc627 {
namespace gs {
namespace db {
namespace {

Engine* g_engine = nullptr;

uint64_t tick() { return GetTickCount64(); }

uint32_t server_shards() { return *(const uint32_t*)kGameDbCount; }

// Runs on the worker thread. The connectors are built once at start-up (before the init ring) and never change.
bool server_target(uint32_t shard, Target& t, std::string& why) {
    const uint32_t count = *(const uint32_t*)kGameDbCount;
    const uint8_t* array = *(const uint8_t* const*)kGameDbArray;
    if (count == 0 || !array || shard >= count) {
        why = "the server has no game DB connector (the center server has not sent the DB list yet?)";
        return false;
    }
    const uint8_t* connector = *(const uint8_t* const*)(array + 8 * (size_t)shard);
    const char* reason = "";
    if (!parse_connector(connector, t, &reason)) {
        why = std::string("the game DB connector does not have the expected layout: ") + reason;
        return false;
    }
    return true;
}

bool init_db() {
    wchar_t driver[128];
    ini_string(L"db", L"driver", L"", driver, 128);
    Backend* backend = odbc_backend_create(server_target, server_shards, driver);
    Engine* e = backend ? engine_create(backend, tick) : nullptr;
    if (!e || !engine_start(e)) {
        log_printf("db: the worker thread could not be started; the RAY_ features keep their state in memory");
        return true;  // not fatal: the features work without persistence
    }
    g_engine = e;
    Target t;
    std::string why;
    if (server_target(0, t, why))
        log_printf("db: worker started; %u game DB(s); game DB 0 = server '%ls', database '%ls', login '%ls'",
                   (unsigned)server_shards(), t.server.c_str(), t.database.c_str(), t.user.c_str());
    else
        log_printf("db: worker started; %s", why.c_str());
    engine_post(e, Call());  // warm-up: connect now, so that the first racer does not wait for the login
    return true;
}

}  // namespace

bool call(const Call& c, Result& r, uint32_t wait_ms) { return g_engine && engine_call(g_engine, c, r, wait_ms); }
void post(const Call& c) {
    if (g_engine) engine_post(g_engine, c);
}
bool available() { return g_engine && engine_available(g_engine); }

}  // namespace db

// Switch of this area (development only): ray_db. Off = no connection is opened and bonus capsule points, quest
// auto-complete points and play event counts live in memory until the server stops.
bool install_db() {
    if (!dev_switch(L"ray_db")) return true;
    // the instructions that fix where the connection data is: the game DB pick of 0x551270 and the property writes
    // of the::DbConnector's initialiser 0x766720
    if (!(expect(kGameDbPick) && expect(kConnDataSourceId) && expect(kConnDataSourceValue) && expect(kConnCatalogId) &&
          expect(kConnCatalogValue) && expect(kConnUserId) && expect(kConnUserValue) && expect(kConnPasswordId) &&
          expect(kConnPasswordValue)))
        return false;
    reg::at_init("db", db::init_db);
    return true;
}

}  // namespace gs
}  // namespace rc627
#endif  // RC627_DB_TEST
