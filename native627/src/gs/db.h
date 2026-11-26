// rc627gs "db": the DLL's own database connection (native-module-interface.md section 4, last paragraph).
//
// What it is for: the RAY_* procedures of ray-features627.sql, i.e. state of 627-only features that the 580 schema
// has no place for. It is NOT a second way to change racer data: money, items, experience and quest state are changed
// through the server's own functions only, otherwise the server's memory and the database drift apart.
//
// Shape:
//   - one worker thread owns every ODBC handle (thread safety by confinement); the server's threads only queue jobs
//   - db::call   waits for the result, but never longer than `wait_ms`, and returns at once (false) while the database
//                is known to be away (wire_db.h Breaker). A caller treats false as "keep the state in memory"
//   - db::post   write-behind: queued, never waits. While the database is away the writes are kept (bounded) and sent
//                in order when the connection is back
//   - a lost connection is reopened once inside the failing job, later by the breaker's schedule
//   - connection data: the server's own game DB connector, read from the server's memory at the first use (wire_db.h)
// db::call may be used from packet handlers (session threads). The longest a handler can be held is wait_ms; the three
// features call it once per character entry and otherwise post.
#pragma once
#include "wire_db.h"

namespace rc627 {
namespace gs {
namespace db {

const uint32_t kDefaultWaitMs = 1500;

// Seam between the queue and ODBC (tests replace it).
class Backend {
public:
    enum Status { kOk, kFailed, kLost };  // kFailed: the statement failed, the connection is fine; kLost: reconnect
    virtual ~Backend() {}
    virtual uint32_t shard_of(uint32_t key) = 0;
    virtual bool connect(uint32_t shard, std::string& error) = 0;  // true when connected (also when it already was)
    virtual void disconnect(uint32_t shard) = 0;
    virtual Status execute(uint32_t shard, const Call& call, Result& result, std::string& error) = 0;
};

struct Counters {
    long executed, failed, reconnects, kept_writes, dropped_writes, fast_refusals, timeouts;
};

class Engine;
Engine* engine_create(Backend* backend, uint64_t (*now_ms)());
bool engine_start(Engine*);
void engine_stop(Engine*);  // tests: ends the worker and frees the engine (not the backend)
bool engine_call(Engine*, const Call&, Result&, uint32_t wait_ms);
bool engine_post(Engine*, const Call&);
bool engine_available(Engine*);
Counters engine_counters(Engine*);
// tests: blocks until the queue is empty and the worker is idle (or `wait_ms` passed)
bool engine_drain(Engine*, uint32_t wait_ms);

Backend* odbc_backend_create(bool (*target)(uint32_t shard, Target&, std::string& why), uint32_t (*shards)(),
                             const wchar_t* preferred_driver);

// ---- what the feature modules use (the process-wide engine; false / dropped until the init ring started it) --------
bool call(const Call&, Result&, uint32_t wait_ms = kDefaultWaitMs);
void post(const Call&);
bool available();

}  // namespace db
}  // namespace gs
}  // namespace rc627
