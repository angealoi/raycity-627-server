// rc627gs "db": the parts of the DLL's own database access that need neither Windows nor ODBC (unit tested in
// tests\gs_tests_db.cpp). The connection itself is db.cpp.
//
// Where the connection data comes from (decision, native-stage4-db-play-bonus-questauto.md):
// the 580 GameServer has no DB settings of its own; the center server sends them (slaveNote) and the server keeps one
// the::DbConnector per database (0x4D1F20 builds them, 0x766720 fills them). The DLL reads the game DB connector the
// server itself uses for a racer, so both always talk to the same database and there is no second place to configure:
//   0x964054  u32   number of game DBs
//   0x964058  ptr   array of 8-byte elements { DbConnector* game, DbConnector* log }
//   shard     = CharacterID % number of game DBs                                   (0x551270)
// the::DbConnector (0x168 bytes) holds six OLE DB properties of 52 bytes each from +16: DBPROPID u32 at +0 of the
// entry, VARIANT at +36 (vt u16 at +36, value at +44). 0x766720 writes them in this order:
//   +68  = 59  DBPROP_INIT_DATASOURCE   BSTR at +112   (config attribute ip, e.g. "tcp:127.0.0.1,14330")
//   +120 = 233 DBPROP_INIT_CATALOG      BSTR at +164   (dbName)
//   +172 = 12  DBPROP_AUTH_USERID       BSTR at +216   (account)
//   +224 = 9   DBPROP_AUTH_PASSWORD     BSTR at +268   (password)
// The server connects with SQLOLEDB and SQL authentication; the DLL uses ODBC with the same four values.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace rc627 {
namespace gs {
namespace db {

const uintptr_t kGameDbCount = 0x964054;
const uintptr_t kGameDbArray = 0x964058;
const int kConnectorSize = 0x168;

struct Target {
    std::wstring server, database, user, password;
};

// Reads the four values out of a the::DbConnector image. `why` names the first thing that does not look right.
inline bool parse_connector(const uint8_t* c, Target& out, const char** why) {
    static const struct {
        int id_at, vt_at, value_at;
        uint32_t id;
        const char* what;
    } kProps[4] = {{68, 104, 112, 59, "data source"},
                   {120, 156, 164, 233, "catalog"},
                   {172, 208, 216, 12, "user id"},
                   {224, 260, 268, 9, "password"}};
    std::wstring* fields[4] = {&out.server, &out.database, &out.user, &out.password};
    if (!c) {
        *why = "no connector";
        return false;
    }
    for (int i = 0; i < 4; i++) {
        uint32_t id;
        uint16_t vt;
        const wchar_t* text;
        memcpy(&id, c + kProps[i].id_at, 4);
        memcpy(&vt, c + kProps[i].vt_at, 2);
        memcpy(&text, c + kProps[i].value_at, sizeof(text));
        if (id != kProps[i].id || vt != 8 /* VT_BSTR */) {
            *why = kProps[i].what;
            return false;
        }
        *fields[i] = text ? text : L"";
    }
    if (out.server.empty() || out.database.empty()) {
        *why = "empty data source or catalog";
        return false;
    }
    *why = "";
    return true;
}

inline bool iswalnum_ascii(wchar_t ch) {
    return (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z');
}

// ODBC attribute value: braces around anything that is not plain, a closing brace doubled.
inline std::wstring odbc_value(const std::wstring& v) {
    bool plain = !v.empty();
    for (wchar_t ch : v)
        if (!(iswalnum_ascii(ch) || ch == L'.' || ch == L'_' || ch == L'-' || ch == L':' || ch == L',' || ch == L'\\' ||
              ch == L'#' || ch == L'(' || ch == L')'))
            plain = false;
    if (plain && v[0] != L'{') return v;
    std::wstring quoted = L"{";
    for (wchar_t ch : v) {
        quoted += ch;
        if (ch == L'}') quoted += L'}';
    }
    return quoted + L"}";
}

inline std::wstring connection_string(const std::wstring& driver, const Target& t) {
    std::wstring s = L"DRIVER={" + driver + L"};SERVER=" + odbc_value(t.server) + L";DATABASE=" + odbc_value(t.database) +
                     L";UID=" + odbc_value(t.user) + L";PWD=" + odbc_value(t.password) + L";APP=rc627gs;";
    // the newer Microsoft drivers encrypt by default and then refuse the self-signed certificate of a local server
    if (driver.find(L"ODBC Driver 18") != std::wstring::npos) s += L"Encrypt=no;TrustServerCertificate=yes;";
    return s;
}

// The same string with the password blanked, for the log.
inline std::wstring connection_string_for_log(const std::wstring& driver, Target t) {
    t.password = L"***";
    return connection_string(driver, t);
}

// ---- a call ---------------------------------------------------------------------------------------------------------
// Every procedure the DLL calls has int / tinyint parameters only and at most one result set of int columns.
const int kMaxParams = 6;

struct Call {
    const wchar_t* procedure = L"";  // literal, without schema: L"RAY_GetBonusCapsule"
    int count = 0;                   // parameters after the return value, in declaration order
    int32_t value[kMaxParams] = {};
    bool output[kMaxParams] = {};
    int columns = 0;                 // int columns of the result set to read (0 = no result set expected)
    int max_rows = 0;
    uint32_t key = 0;                // CharacterID: selects the game DB
};

struct Result {
    bool ok = false;                 // executed (the procedure's RETURN is in `ret`)
    int32_t ret = 0;
    int32_t value[kMaxParams] = {};  // the outputs, at the index of their parameter
    int rows = 0;
    int32_t cells[64] = {};          // rows * columns, row by row
};
const int kMaxCells = 64;

// "{? = call dbo.NAME(?,?,?)}"
inline std::wstring call_text(const Call& c) {
    std::wstring s = L"{? = call dbo.";
    s += c.procedure;
    if (c.count > 0) {
        s += L"(";
        for (int i = 0; i < c.count; i++) s += i ? L",?" : L"?";
        s += L")";
    }
    return s + L"}";
}

inline Call make_call(const wchar_t* procedure, uint32_t key) {
    Call c;
    c.procedure = procedure;
    c.key = key;
    return c;
}
inline Call& in(Call& c, int32_t v) {
    if (c.count < kMaxParams) {
        c.value[c.count] = v;
        c.output[c.count++] = false;
    }
    return c;
}
inline Call& out(Call& c) {
    if (c.count < kMaxParams) {
        c.value[c.count] = 0;
        c.output[c.count++] = true;
    }
    return c;
}

// ---- when to try the database ---------------------------------------------------------------------------------------
// After a failed connection the database is left alone for a while, so that a server whose database is away does not
// spend its time in connection attempts: callers are told "not available" at once and keep their state in memory.
// Times are milliseconds of a monotonic clock (GetTickCount64 in the DLL, a counter in the tests).
struct Breaker {
    bool open = false;        // true = the last attempt failed
    uint64_t retry_at = 0;
    uint32_t failures = 0;

    static uint64_t delay_ms(uint32_t failures) {  // 2 s, 4 s, 8 s, 16 s, then 30 s
        if (failures >= 5) return 30000;
        return 1000ull << failures;
    }
    bool may_try(uint64_t now) const { return !open || now >= retry_at; }
    void failed(uint64_t now) {
        open = true;
        if (failures < 1000) failures++;
        retry_at = now + delay_ms(failures);
    }
    void succeeded() {
        open = false;
        failures = 0;
        retry_at = 0;
    }
};

}  // namespace db
}  // namespace gs
}  // namespace rc627
