// rc627server.exe - one launcher for the seven RayCity 627 server processes.
//   rc627server.exe [--config <ini>]            start everything, watch, stop on Ctrl+C / window close / stop file
//   rc627server.exe --check                     preflight only (starts nothing, changes nothing)
//   rc627server.exe --status | --stop
//   rc627server.exe --account add <id> <password> | --account passwd <id> <password>   [--dry-run]
//   rc627server.exe --billing-only              only the billing window (billing.h), for a client PC without the servers
//   rc627server.exe --billing-query <id> [--dry-run]   what the billing window would answer for that login id
// What it replaces: probe-with-db.py + probe-headless.py + local-sql-relay.py (see specs-20261125\launcher.md).
#include "billing.h"
#include "config.h"
#include "db.h"
#include "relay.h"
#include "status.h"
#include "util.h"

#include <ws2tcpip.h>

#include <algorithm>
#include <set>

using namespace rc;

namespace {

struct ModuleRt {
    const ModuleDef* def = nullptr;
    std::wstring dir, exe;
    std::vector<int> need;
    Child child;
    bool started = false;
    bool exit_seen = false;
    uint32_t exit_code = 0;
};

struct Ctx {
    std::wstring ini_path, base_dir, root, log_dir, stop_file, state_file;
    Config cfg;
    int center_port = 0;
    ServerPorts ports;
    std::vector<DbEntry> dbs;
    std::vector<ModuleRt> mods;
    Relay relay;
    HANDLE job = nullptr;
    std::wstring mutex_name;
    std::unique_ptr<BillingStore> billing_store;
    Billing billing;
};

struct Report {
    int errors = 0, warnings = 0;
    void err(const std::string& s) { ++errors; say("[오류] " + s); }
    void warn(const std::string& s) { ++warnings; say("[경고] " + s); }
    void ok(const std::string& s) { say("[확인] " + s); }
};

HANDLE g_stop = nullptr;   // manual reset: stop requested
HANDLE g_done = nullptr;   // manual reset: shutdown finished (the console handler waits for it)

BOOL WINAPI on_console(DWORD type) {
    SetEvent(g_stop);
    if (type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT)
        WaitForSingleObject(g_done, 20000);  // Windows ends the process when this returns
    return TRUE;
}

bool stop_requested(const Ctx& ctx) {
    if (WaitForSingleObject(g_stop, 0) == WAIT_OBJECT_0) return true;
    if (file_exists(ctx.stop_file)) {
        say("정지 파일 발견: " + narrow(ctx.stop_file));
        DeleteFileW(ctx.stop_file.c_str());
        SetEvent(g_stop);
        return true;
    }
    return false;
}

// Sleeps up to ms; true when a stop was requested meanwhile.
bool wait_or_stop(const Ctx& ctx, DWORD ms) {
    ULONGLONG end = GetTickCount64() + ms;
    for (;;) {
        if (stop_requested(ctx)) return true;
        ULONGLONG now = GetTickCount64();
        if (now >= end) return false;
        WaitForSingleObject(g_stop, static_cast<DWORD>(std::min<ULONGLONG>(end - now, 250)));
    }
}

std::string ports_text(const std::vector<int>& ports) {
    std::string s;
    for (int p : ports) s += (s.empty() ? "" : ",") + std::to_string(p);
    return s.empty() ? "-" : s;
}

std::string xml_of(const std::wstring& path) {
    std::string bytes;
    return read_file(path, bytes, 4u << 20) ? decode_text(bytes) : std::string();
}

// ---- settings ----

bool load(Ctx& ctx, const std::wstring& ini_arg, bool quiet_missing = false) {
    wchar_t self[1024];
    GetModuleFileNameW(nullptr, self, 1024);
    ctx.ini_path = ini_arg.empty() ? join_path(dir_of(self), L"rc627server.ini") : full_path(ini_arg);
    ctx.base_dir = dir_of(ctx.ini_path);
    std::string bytes;
    if (!read_file(ctx.ini_path, bytes, 1u << 20)) {
        if (!quiet_missing)
            say("[오류] 설정 파일이 없습니다: " + narrow(ctx.ini_path) +
                "\n       rc627server.ini.sample 을 rc627server.ini 로 복사해 [server] root 를 맞춘 뒤 다시 실행하세요.");
        return false;
    }
    std::vector<std::string> errors;
    if (!load_config(parse_ini(decode_text(bytes)), ctx.cfg, errors)) {
        say("[오류] 설정 파일 " + narrow(ctx.ini_path) + " 에 잘못된 항목이 있습니다:");
        for (const std::string& e : errors) say("       " + e);
        return false;
    }
    ctx.root = full_path(join_path(ctx.base_dir, widen(ctx.cfg.root)));
    ctx.log_dir = full_path(join_path(ctx.base_dir, widen(ctx.cfg.log_dir)));
    ctx.stop_file = full_path(join_path(ctx.base_dir, widen(ctx.cfg.stop_file)));
    ctx.state_file = join_path(ctx.log_dir, L"rc627_launcher.state");
    ctx.mutex_name = widen(sfmt("Local\\rc627server-%08X", fnv1a(ctx.root)));
    for (const ModuleDef& def : modules()) {
        ModuleRt m;
        m.def = &def;
        m.dir = join_path(ctx.root, widen(def.dir));
        m.exe = join_path(m.dir, widen(def.exe));
        ctx.mods.push_back(m);
    }
    // server XML (reported in detail by check_files)
    const std::wstring cs_dir = ctx.mods[0].dir;
    std::string cs = xml_of(join_path(cs_dir, L"config.xml"));
    ctx.center_port = parse_host_port(cs);
    ctx.dbs = parse_db_entries(cs);
    ctx.ports = parse_server_ports(xml_of(join_path(cs_dir, L"info_server.xml")));
    for (ModuleRt& m : ctx.mods) m.need = ready_ports(m.def->key, ctx.center_port, ctx.ports);
    return true;
}

// ---- preflight: files ----

void check_files(Ctx& ctx, Report& rep) {
    if (!dir_exists(ctx.root)) {
        rep.err("서버 루트 폴더가 없습니다: " + narrow(ctx.root) + " ([server] root)");
        return;
    }
    wchar_t sysdir[MAX_PATH] = L"", windir[MAX_PATH] = L"";
    GetSystemDirectoryW(sysdir, MAX_PATH);   // 32-bit process: redirected to SysWOW64, which is what the servers load from
    GetWindowsDirectoryW(windir, MAX_PATH);
    // msvcr80 / msvcp80 are side-by-side assemblies (EXE manifest), not files on the DLL search path
    bool vc80 = false, vc80_needed = false;
    {
        std::wstring sxs = join_path(windir, L"WinSxS");
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(join_path(sxs, L"x86_microsoft.vc80.crt_*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                vc80 = vc80 || file_exists(join_path(join_path(sxs, fd.cFileName), L"msvcr80.dll"));
            } while (!vc80 && FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    int good = 0;
    for (ModuleRt& m : ctx.mods) {
        const std::string name = m.def->name;
        if (!dir_exists(m.dir)) {
            rep.err(name + ": 폴더가 없습니다: " + narrow(m.dir));
            continue;
        }
        if (!file_exists(m.exe)) {
            rep.err(name + ": 실행 파일이 없습니다: " + narrow(m.exe));
            continue;
        }
        size_t errors_before = rep.errors;
        std::wstring cfg_path = join_path(m.dir, L"config.xml");
        if (!file_exists(cfg_path)) rep.err(name + ": config.xml 이 없습니다: " + narrow(cfg_path));
        else if (std::string(m.def->key) != "CS") {
            int want = expected_center_port(m.def->key, ctx.center_port), have = parse_center_port(xml_of(cfg_path));
            if (have == 0) rep.warn(name + ": config.xml 에서 <center port> 를 읽지 못했습니다");
            else if (want != 0 && have != want)
                rep.warn(sfmt("%s: config.xml 의 center 포트가 %d 입니다(CenterServer 설정으로는 %d 이어야 함)", name.c_str(), have, want));
        }
        std::vector<std::string> imports;
        std::string pe_error;
        if (!pe_imports(m.exe, imports, pe_error)) {
            rep.err(name + ": EXE 를 읽을 수 없습니다(" + pe_error + ")");
            continue;
        }
        bool has_native = false;
        for (const std::string& dll : imports) {
            std::wstring wdll = widen(dll);
            bool beside = file_exists(join_path(m.dir, wdll));
            if (dll.compare(0, 5, "rc627") == 0) {
                has_native = true;
                if (!beside)
                    rep.err(name + ": 패치본 EXE 가 가져오는 " + dll + " 이 EXE 옆에 없습니다(" + narrow(m.dir) +
                            "). 이대로 켜면 0xC0000135 로 끝납니다");
                else if (dll != m.def->dll)
                    rep.warn(name + ": EXE 가 " + dll + " 을 가져옵니다(예상: " + m.def->dll + ")");
            } else if (dll == "msvcr80.dll" || dll == "msvcp80.dll" || dll == "msvcm80.dll") {
                vc80_needed = vc80_needed || !beside;
            } else if (!beside && dll.compare(0, 7, "api-ms-") != 0 && dll.compare(0, 7, "ext-ms-") != 0 &&
                       !file_exists(join_path(sysdir, wdll)) && !file_exists(join_path(windir, wdll))) {
                rep.warn(name + ": 가져오는 DLL " + dll + " 을 EXE 폴더와 시스템 폴더에서 찾지 못했습니다");
            }
        }
        if (!has_native) {
            bool dll_present = file_exists(join_path(m.dir, widen(m.def->dll)));
            std::string text = name + ": EXE 가 " + m.def->dll + " 을 가져오지 않습니다(패치되지 않은 원본 EXE" +
                               (dll_present ? ", DLL 파일만 있음)" : ")");
            if (m.def->dll_need == 2) rep.err(text + ". 627 변환이 적용되지 않습니다");
            else if (m.def->dll_need == 1) rep.warn(text);
        }
        if (rep.errors == static_cast<int>(errors_before)) ++good;
    }
    if (vc80_needed && !vc80)
        rep.err("Visual C++ 2005 런타임(x86, msvcr80.dll)이 설치돼 있지 않습니다. 서버 EXE 가 시작되지 않습니다(Microsoft Visual C++ 2005 SP1 재배포 패키지 x86 설치)");
    const std::wstring cs_dir = ctx.mods[0].dir;
    if (file_exists(join_path(cs_dir, L"config.xml"))) {
        if (ctx.center_port == 0) rep.err("CenterServer config.xml 에서 <host port> 를 읽지 못했습니다");
        if (ctx.dbs.empty()) rep.err("CenterServer config.xml 에 DB 접속 정보(<slaveNote> 의 ip/dbName)가 없습니다");
    }
    if (!file_exists(join_path(cs_dir, L"info_server.xml"))) rep.err("CenterServer\\info_server.xml 이 없습니다");
    else
        for (const ModuleRt& m : ctx.mods)
            if (m.need.empty()) rep.warn(std::string(m.def->name) + ": info_server.xml 에서 포트를 찾지 못해 준비 판정을 '프로세스 생존'으로 대신합니다");
    if (good == static_cast<int>(ctx.mods.size()))
        rep.ok(sfmt("서버 폴더와 EXE·DLL 짝 7종 (%s)", narrow(ctx.root).c_str()));
}

// ---- preflight: running processes and ports ----

void check_running_and_ports(Ctx& ctx, Report& rep, bool for_run) {
    auto problem = [&](const std::string& s) { for_run ? rep.err(s) : rep.warn(s + " (지금 기동하면 실패합니다)"); };
    std::set<uint32_t> ours;
    for (const ModuleRt& m : ctx.mods)
        for (uint32_t pid : processes_running(m.exe)) {
            ours.insert(pid);
            problem(sfmt("%s 가 이미 실행 중입니다 (PID %u)", m.def->name, pid));
        }
    std::vector<std::pair<int, std::string>> wanted;
    for (const ModuleRt& m : ctx.mods)
        for (int p : m.need) wanted.push_back({p, m.def->name});
    if (ctx.cfg.db_mode == "localdb") wanted.push_back({ctx.cfg.relay_port, "SQL 중계"});
    std::vector<Listener> listeners = tcp_listeners();
    int free_ports = 0;
    for (const auto& w : wanted) {
        bool reported = false, owned_by_ours = false;
        for (const Listener& l : listeners) {
            if (l.port != w.first) continue;
            if (ours.count(l.pid)) {
                owned_by_ours = true;
                continue;
            }
            std::wstring image = process_image(l.pid);
            problem(sfmt("포트 %d (%s 용) 를 PID %u (%s) 가 쓰고 있습니다", w.first, w.second.c_str(), l.pid,
                         image.empty() ? "이미지 확인 불가" : narrow(image).c_str()));
            reported = true;
        }
        if (!reported && !owned_by_ours && port_in_use(w.first)) {
            problem(sfmt("포트 %d (%s 용) 에 바인드할 수 없습니다(다른 프로세스가 사용 중)", w.first, w.second.c_str()));
            reported = true;
        }
        if (!reported && !owned_by_ours) ++free_ports;
    }
    if (free_ports == static_cast<int>(wanted.size())) {
        std::string list;
        for (const auto& w : wanted) list += (list.empty() ? "" : ",") + std::to_string(w.first);
        rep.ok("포트 비어 있음: " + list);
    }
}

// ---- preflight: database ----

// localdb mode: the instance's pipe ("np:..."). Starts the instance only when for_run.
bool localdb_pipe(Ctx& ctx, Report& rep, bool for_run, std::string& pipe) {
    std::string error;
    if (!localdb_info(ctx.cfg.localdb_instance, pipe, error)) {
        rep.err("LocalDB: " + error);
        return false;
    }
    if (pipe.empty()) {
        if (!for_run) {
            rep.warn("LocalDB 인스턴스 " + ctx.cfg.localdb_instance + " 가 중지 상태입니다(기동 때 자동으로 시작합니다). DB 점검은 건너뜁니다");
            return false;
        }
        say("LocalDB 인스턴스 " + ctx.cfg.localdb_instance + " 시작 중...");
        if (!localdb_start(ctx.cfg.localdb_instance, pipe, error)) {
            rep.err("LocalDB: " + (error.empty() ? std::string("시작했지만 파이프 이름을 얻지 못했습니다") : error));
            return false;
        }
    }
    rep.ok("LocalDB 인스턴스 " + ctx.cfg.localdb_instance + " 실행 중, 파이프 " + pipe);
    return true;
}

bool open_admin(Ctx& ctx, Db& db, const std::string& database, const std::string& pipe, std::string& error) {
    if (ctx.cfg.db_mode == "localdb") return db.open(conn_trusted(ctx.cfg.odbc_driver, pipe, database), 8, error);
    std::string server = ctx.cfg.admin_server;
    if (server.empty() && !ctx.dbs.empty()) server = ctx.dbs[0].ip;
    if (server.empty()) {
        error = "[db] admin_server 가 비어 있고 config.xml 에서도 서버 주소를 얻지 못했습니다";
        return false;
    }
    if (ctx.cfg.admin_auth == "sql")
        return db.open(conn_sql(ctx.cfg.odbc_driver, server, database, ctx.cfg.admin_user, ctx.cfg.admin_password), 8, error);
    return db.open(conn_trusted(ctx.cfg.odbc_driver, server, database), 8, error);
}

// view_port: the relay port to reach LocalDB through (localdb mode); the servers' own account and password are used,
// so this is the path the servers themselves take.
void check_db(Ctx& ctx, Report& rep, int view_port, const std::string& pipe) {
    bool localdb = ctx.cfg.db_mode == "localdb";
    for (const DbEntry& e : ctx.dbs) {
        if (e.host.empty()) {
            rep.err("config.xml <" + e.tag + "> 의 ip='" + e.ip + "' 는 TCP 주소가 아닙니다(서버는 tcp:호스트,포트 형식만 씁니다)");
        } else if (localdb && (e.port != ctx.cfg.relay_port || (e.host != "127.0.0.1" && e.host != "localhost"))) {
            rep.err(sfmt("config.xml <%s> 의 ip='%s' 가 중계 주소 127.0.0.1,%d 와 다릅니다([db] relay_port 또는 config.xml 을 맞추세요)",
                         e.tag.c_str(), e.ip.c_str(), ctx.cfg.relay_port));
        }
    }
    {
        Db admin;
        std::string error;
        std::vector<std::vector<std::wstring>> rows;
        if (!open_admin(ctx, admin, "master", pipe, error)) rep.err("DB 직접 접속 실패(런처 자신의 접속): " + error);
        else if (admin.query(L"SELECT CONVERT(nvarchar(40), SERVERPROPERTY('ProductVersion')), SUSER_SNAME()", {}, rows, error) && !rows.empty())
            rep.ok("DB 직접 접속: SQL Server " + narrow(rows[0][0]) + ", 로그인 " + narrow(rows[0][1]));
        else rep.err("DB 직접 접속 후 질의 실패: " + error);
    }
    // the servers' view
    std::set<std::string> done;
    std::string ok_list;
    const DbEntry* first_ok = nullptr;
    const DbEntry* global = nullptr;
    for (const DbEntry& e : ctx.dbs) {
        if (e.host.empty()) continue;
        std::string key = e.ip + "|" + e.db + "|" + e.account;
        if (!done.insert(key).second) continue;
        std::string server = localdb ? sfmt("tcp:127.0.0.1,%d", view_port) : e.ip;
        Db db;
        std::string error;
        std::vector<std::vector<std::wstring>> rows;
        if (!db.open(conn_sql(ctx.cfg.odbc_driver, server, e.db, e.account, e.password), 8, error))
            rep.err("서버 계정 접속 실패: DB " + e.db + ", 계정 " + e.account + ", 서버 " + server + ": " + error);
        else if (!db.query(L"SELECT DB_NAME()", {}, rows, error) || rows.empty() || narrow(rows[0][0]) != e.db)
            rep.err("서버 계정 접속은 됐지만 DB " + e.db + " 를 쓸 수 없습니다: " + error);
        else {
            ok_list += (ok_list.empty() ? "" : ", ") + e.db;
            if (!first_ok) first_ok = &e;
            if (e.db == "GlobalAccount" && !global) global = &e;
        }
    }
    if (!ok_list.empty())
        rep.ok(std::string("서버 계정 접속") + (localdb ? sfmt("(중계 포트 %d 경유)", view_port) : std::string("(직결)")) + ": " + ok_list);
    const DbEntry* use = global ? global : first_ok;
    if (!use) return;
    Db db;
    std::string error;
    std::vector<std::vector<std::wstring>> rows;
    std::string server = localdb ? sfmt("tcp:127.0.0.1,%d", view_port) : use->ip;
    if (!db.open(conn_sql(ctx.cfg.odbc_driver, server, use->db, use->account, use->password), 8, error)) {
        rep.err("프로시저 점검용 접속 실패: " + error);
        return;
    }
    if (!ctx.cfg.procedures.empty()) {
        std::wstring sql = L"SELECT v.n FROM (VALUES ";
        std::vector<std::wstring> params;
        for (size_t i = 0; i < ctx.cfg.procedures.size(); ++i) {
            sql += i ? L",(?)" : L"(?)";
            params.push_back(widen(ctx.cfg.procedures[i]));
        }
        sql += L") AS v(n) WHERE OBJECT_ID(v.n) IS NULL";
        if (!db.query(sql, params, rows, error)) rep.err("프로시저 존재 확인 실패: " + error);
        else if (rows.empty()) rep.ok(sfmt("필수 프로시저 %u개 존재", static_cast<unsigned>(params.size())));
        else
            for (const auto& row : rows) rep.err("필수 프로시저가 없습니다: " + narrow(row[0]));
    }
    if (global) {
        if (!db.query(L"SELECT ISNULL(COL_LENGTH(N'dbo.RC627_TestCredential', N'KrVerifier'), 0), "
                      L"CASE WHEN OBJECT_DEFINITION(OBJECT_ID(N'dbo.InitFromAS')) LIKE N'%KrVerifier%' THEN 1 ELSE 0 END",
                      {}, rows, error) || rows.empty())
            rep.err("로그인 자격 저장소 확인 실패: " + error);
        else if (rows[0][0] == L"0") rep.err("GlobalAccount.dbo.RC627_TestCredential 에 KrVerifier 열이 없습니다(자격 SQL 미설치)");
        else if (rows[0][1] != L"1") rep.warn("InitFromAS 가 KrVerifier 를 검사하지 않습니다(비밀번호 로그인용 credential627b.sql 미설치로 보임)");
        else rep.ok("로그인 자격 저장소(RC627_TestCredential.KrSalt/KrVerifier)와 InitFromAS 비밀번호 검사");
    }
}

// ---- billing window ----

// The connection of the billing window: the launcher's own (pipe + Windows login in localdb mode, [db] admin_* in tcp
// mode), then the servers' GameDB00 account at the address of config.xml (in localdb mode that is the relay).
bool open_billing_db(Ctx& ctx, Db& db, std::string& error) {
    std::string pipe, first;
    bool own = true;
    if (ctx.cfg.db_mode == "localdb" && (!localdb_info(ctx.cfg.localdb_instance, pipe, first) || pipe.empty())) {
        if (first.empty()) first = "LocalDB instance " + ctx.cfg.localdb_instance + " is stopped";
        own = false;
    }
    if (own && open_admin(ctx, db, "GameDB00", pipe, first)) return true;
    for (const DbEntry& e : ctx.dbs) {
        if (e.db != "GameDB00" || e.host.empty()) continue;
        std::string second;
        if (db.open(conn_sql(ctx.cfg.odbc_driver, e.ip, e.db, e.account, e.password), 8, second)) return true;
        error = first + " / server account at " + e.ip + ": " + second;
        return false;
    }
    error = first;
    return false;
}

std::wstring billing_log_path(const Ctx& ctx) { return join_path(ctx.log_dir, L"rc627_billing.log"); }

// Never fatal: without the window the servers work, only the cash shop of the KR client stays closed.
bool start_billing(Ctx& ctx, bool echo, bool dry_run) {
    CreateDirectoryW(ctx.log_dir.c_str(), nullptr);
    BillingOptions opt;
    opt.reply_delay_ms = ctx.cfg.billing_reply_delay;
    opt.buy_wait_ms = ctx.cfg.billing_buy_wait;
    opt.buy_poll_ms = ctx.cfg.billing_buy_poll;
    if (ctx.ports.game) opt.game_ports.push_back(ctx.ports.game);
    opt.log = billing_file_logger(billing_log_path(ctx), echo);
    // Tests only (launcher\tests\billing_e2e.ps1): a private window title, so that this run can share the desktop
    // with a real client without that client finding the window.
    wchar_t test_title[128];
    DWORD test_len = GetEnvironmentVariableW(L"RC627_BILLING_TEST_TITLE", test_title, 128);
    if (test_len > 0 && test_len < 128) {
        opt.title = test_title;
        opt.log("billing: RC627_BILLING_TEST_TITLE is set: the window gets a test title, a real client will NOT find it");
    }
    Ctx* c = &ctx;
    ctx.billing_store = make_db_billing_store([c](Db& db, std::string& error) { return open_billing_db(*c, db, error); }, dry_run);
    std::string error;
    if (!ctx.billing.start(ctx.billing_store.get(), opt, error)) {
        opt.log("billing: window NOT started: " + error);
        say("[경고] 빌링 창을 열지 못했습니다: " + error + ". 627 클라이언트의 캐시 잔액 표시·캐시 상품 구입이 되지 않습니다.");
        return false;
    }
    say(sfmt("빌링 창 준비됨(hwnd 0x%08X, 로그 %s). 클라이언트는 이 뒤에 실행해야 캐시 잔액·캐시 상품 구입이 됩니다.",
             static_cast<unsigned>(reinterpret_cast<uintptr_t>(ctx.billing.hwnd())), narrow(billing_log_path(ctx)).c_str()));
    return true;
}

// ---- status table ----

std::vector<int> listening_of(const std::vector<Listener>& all, uint32_t pid) {
    std::vector<int> out;
    for (const Listener& l : all)
        if (l.pid == pid) out.push_back(l.port);
    return out;
}

void print_table(const Ctx& ctx, const std::vector<Listener>& listeners) {
    std::string text = std::string("모듈            PID     포트        상태");
    for (const ModuleRt& m : ctx.mods) {
        bool alive = m.started && !m.exit_seen;
        ModState st = module_state(m.started, alive, m.need, listening_of(listeners, m.child.pid));
        std::string state = state_text(st);
        if (st == ModState::Exited) state += " - " + describe_exit(m.exit_code);
        text += "\n" + sfmt("%-15s %-7s %-11s %s", m.def->name, m.started ? std::to_string(m.child.pid).c_str() : "-",
                            ports_text(m.need).c_str(), state.c_str());
    }
    if (ctx.cfg.db_mode == "localdb")
        text += "\n" + sfmt("SQL 중계        %-7s %-11d %s (세션 %llu, 열림 %d, 실패 %llu)", "(내장)", ctx.relay.port(),
                            ctx.relay.running() ? "동작 중" : "정지", ctx.relay.sessions.load(), ctx.relay.active.load(),
                            ctx.relay.failures.load());
    say(text);
}

void write_state(const Ctx& ctx) {
    std::string text = sfmt("launcher_pid=%lu\r\nroot=%s\r\n", GetCurrentProcessId(), narrow(ctx.root).c_str());
    for (const ModuleRt& m : ctx.mods)
        if (m.started && !m.exit_seen) text += sfmt("%s=%u\r\n", m.def->key, m.child.pid);
    HANDLE h = CreateFileW(ctx.state_file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr);
    CloseHandle(h);
}

// ---- run ----

bool start_module(Ctx& ctx, ModuleRt& m) {
    std::wstring children = join_path(ctx.log_dir, L"children");
    CreateDirectoryW(children.c_str(), nullptr);
    std::wstring stem = widen(m.def->name);
    std::string error;
    m.child = Child();
    m.exit_seen = false;
    m.exit_code = 0;
    if (!launch_child(m.exe, join_path(children, stem + L".stdout.log"), join_path(children, stem + L".stderr.log"),
                      ctx.cfg.show_windows, ctx.job, m.child, error)) {
        say(std::string("[오류] ") + m.def->name + " 기동 실패: " + error);
        return false;
    }
    m.started = true;
    say(sfmt("기동: %-15s PID %u  (cwd %s)", m.def->name, m.child.pid, narrow(m.dir).c_str()));
    return true;
}

// Notes a process that ended; prints the reason and the last log lines once. True when m ended.
bool reap(Ctx& ctx, ModuleRt& m) {
    if (!m.started || m.exit_seen) return m.exit_seen;
    if (WaitForSingleObject(m.child.process, 0) != WAIT_OBJECT_0) return false;
    DWORD code = 0;
    GetExitCodeProcess(m.child.process, &code);
    m.exit_seen = true;
    m.exit_code = code;
    say(sfmt("[종료] %s (PID %u): %s", m.def->name, m.child.pid, describe_exit(code).c_str()));
    std::wstring log_dir = join_path(m.dir, L"log");
    std::string line = last_line_of_file(join_path(log_dir, widen(m.def->dll_log)));
    if (!line.empty()) say(std::string("       DLL 로그 마지막 줄(") + m.def->dll_log + "): " + line);
    std::wstring main_log = newest_file(log_dir, L"main_*.log");
    if (!main_log.empty() && !(line = last_line_of_file(main_log)).empty())
        say("       서버 로그 마지막 줄(" + narrow(main_log.substr(main_log.find_last_of(L'\\') + 1)) + "): " + line);
    std::wstring err_log = join_path(join_path(ctx.log_dir, L"children"), widen(m.def->name) + L".stderr.log");
    if (!(line = last_line_of_file(err_log)).empty()) say("       stderr 마지막 줄: " + line);
    return true;
}

void stop_children(Ctx& ctx) {
    // probe-with-db.py: terminate() in reverse start order, then wait up to 8 s each
    bool any = false;
    for (auto it = ctx.mods.rbegin(); it != ctx.mods.rend(); ++it)
        if (it->started && !it->exit_seen && WaitForSingleObject(it->child.process, 0) != WAIT_OBJECT_0) {
            TerminateProcess(it->child.process, 1);
            any = true;
        }
    for (ModuleRt& m : ctx.mods) {
        if (!m.started) continue;
        if (WaitForSingleObject(m.child.process, 8000) != WAIT_OBJECT_0)
            say(sfmt("[경고] %s (PID %u) 가 8초 안에 끝나지 않았습니다(런처 종료 때 Job Object 가 정리합니다)", m.def->name, m.child.pid));
        CloseHandle(m.child.process);
        m.child.process = nullptr;
        m.started = false;
        m.exit_seen = false;
    }
    if (any) say("서버 프로세스를 모두 종료했습니다.");
    write_state(ctx);
}

bool gs_first_packet(const std::vector<Listener>& listeners, const ModuleRt& gs, std::string& detail) {
    for (const Listener& l : listeners) {
        if (l.pid != gs.child.pid || gs.need.empty() || l.port != gs.need[0]) continue;
        SOCKET s = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_NO_HANDLE_INHERIT);
        if (s == INVALID_SOCKET) continue;
        DWORD timeout = 3000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<u_short>(l.port));
        addr.sin_addr.s_addr = l.addr ? l.addr : htonl(INADDR_LOOPBACK);
        unsigned char buf[256];
        int n = -1;
        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0) n = recv(s, reinterpret_cast<char*>(buf), sizeof buf, 0);
        closesocket(s);
        detail = sfmt("%s:%d, %d바이트", ip_text(addr.sin_addr.s_addr).c_str(), l.port, n);
        if (n > 0 && is_gs_first_packet(buf, static_cast<size_t>(n))) return true;
    }
    if (detail.empty()) detail = "리스너를 찾지 못함";
    return false;
}

enum class RunEnd { StopRequested, StartFailed, ChildExited, RelayDied };

RunEnd run_once(Ctx& ctx, uint32_t& exit_code, ULONGLONG& ready_since) {
    exit_code = 0;
    ready_since = 0;
    ModuleRt& cs = ctx.mods[0];
    if (!start_module(ctx, cs)) return RunEnd::StartFailed;
    write_state(ctx);
    // CenterServer first: the other six wait for its hello before they touch the database (startup.md 1).
    ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(ctx.cfg.center_timeout) * 1000;
    for (;;) {
        if (reap(ctx, cs)) {
            exit_code = cs.exit_code;
            return RunEnd::StartFailed;
        }
        if (module_state(true, true, cs.need, listening_of(tcp_listeners(), cs.child.pid)) == ModState::Ready) break;
        if (GetTickCount64() > deadline) {
            say(sfmt("[오류] CenterServer 가 %d초 안에 포트 %s 를 열지 않았습니다", ctx.cfg.center_timeout, ports_text(cs.need).c_str()));
            return RunEnd::StartFailed;
        }
        if (wait_or_stop(ctx, 400)) return RunEnd::StopRequested;
    }
    say("CenterServer 준비됨(포트 " + ports_text(cs.need) + "). 나머지 6종을 기동합니다.");
    for (size_t i = 1; i < ctx.mods.size(); ++i)
        if (!start_module(ctx, ctx.mods[i])) return RunEnd::StartFailed;
    write_state(ctx);

    deadline = GetTickCount64() + static_cast<ULONGLONG>(ctx.cfg.ready_timeout) * 1000;
    std::vector<ModState> shown(ctx.mods.size(), ModState::NotStarted);
    bool announced = false;
    for (;;) {
        for (ModuleRt& m : ctx.mods)
            if (!m.exit_seen && reap(ctx, m)) {
                exit_code = m.exit_code;
                print_table(ctx, tcp_listeners());
                write_state(ctx);
                return announced ? RunEnd::ChildExited : RunEnd::StartFailed;
            }
        if (ctx.cfg.db_mode == "localdb" && !ctx.relay.running()) {
            say("[오류] SQL 중계가 멈췄습니다");
            return RunEnd::RelayDied;
        }
        if (!announced) {
            std::vector<Listener> listeners = tcp_listeners();
            bool all = true, required = true;
            for (size_t i = 0; i < ctx.mods.size(); ++i) {
                ModuleRt& m = ctx.mods[i];
                ModState st = module_state(true, true, m.need, listening_of(listeners, m.child.pid));
                if (st != shown[i]) {
                    if (st == ModState::Ready) say(sfmt("준비됨: %-15s 포트 %s", m.def->name, ports_text(m.need).c_str()));
                    shown[i] = st;
                }
                if (st != ModState::Ready) {
                    all = false;
                    if (ctx.cfg.strict_agents || std::string(m.def->key) == "GS" || std::string(m.def->key) == "CS") required = false;
                }
            }
            bool timed_out = GetTickCount64() > deadline;
            if (timed_out && !required) {
                say(sfmt("[오류] %d초 안에 준비되지 않은 모듈이 있습니다:", ctx.cfg.ready_timeout));
                print_table(ctx, listeners);
                return RunEnd::StartFailed;
            }
            if (all || timed_out) {
                if (ctx.cfg.gs_first_packet) {
                    std::string detail;
                    if (!gs_first_packet(listeners, ctx.mods[1], detail)) {
                        say("[오류] GameServer 가 첫 패킷을 보내지 않았습니다(" + detail + ")");
                        return RunEnd::StartFailed;
                    }
                    say("GameServer 첫 패킷 확인(" + detail + ")");
                }
                print_table(ctx, listeners);
                if (!all) say("[경고] 일부 에이전트가 아직 준비되지 않았습니다. 감시는 계속합니다.");
                say("기동 완료. 종료: Ctrl+C, 창 닫기, `rc627server.exe --stop`, 또는 파일 " + narrow(ctx.stop_file) + " 생성.");
                announced = true;
                ready_since = GetTickCount64();
            }
        }
        if (wait_or_stop(ctx, announced ? 1000 : 400)) return RunEnd::StopRequested;
    }
}

int cmd_run(Ctx& ctx) {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, ctx.mutex_name.c_str());
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        say("[오류] 같은 서버 루트를 맡은 rc627server 가 이미 실행 중입니다. (`--status`, `--stop`)");
        return 1;
    }
    CreateDirectoryW(ctx.log_dir.c_str(), nullptr);
    if (!log_open(join_path(ctx.log_dir, L"rc627_launcher.log"))) say("[경고] 로그 파일을 열 수 없습니다: " + narrow(ctx.log_dir));
    say("rc627server 시작. 설정 " + narrow(ctx.ini_path) + ", 서버 루트 " + narrow(ctx.root));
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(on_console, TRUE);
    if (file_exists(ctx.stop_file)) {
        say("이전 실행이 남긴 정지 파일을 지웁니다: " + narrow(ctx.stop_file));
        DeleteFileW(ctx.stop_file.c_str());
    }

    Report rep;
    say("== 기동 전 점검 ==");
    check_files(ctx, rep);
    check_running_and_ports(ctx, rep, true);
    std::string pipe;
    bool localdb = ctx.cfg.db_mode == "localdb";
    if (rep.errors == 0 && localdb) {
        std::wstring pipe_path;
        std::string error;
        if (localdb_pipe(ctx, rep, true, pipe)) {
            if (!pipe_path_from_np(pipe, pipe_path)) rep.err("LocalDB 파이프 이름을 해석할 수 없습니다: " + pipe);
            else {
                ctx.relay.on_event([](const std::string& line) { logonly(line); });
                if (!ctx.relay.start(ctx.cfg.relay_listen, static_cast<uint16_t>(ctx.cfg.relay_port), pipe_path, error))
                    rep.err("SQL 중계를 열 수 없습니다: " + error);
                else rep.ok(sfmt("SQL 중계 %s:%d -> %s", ctx.cfg.relay_listen.c_str(), ctx.relay.port(), pipe.c_str()));
            }
        }
    }
    if (rep.errors == 0 && ctx.cfg.check_db) check_db(ctx, rep, ctx.relay.port(), pipe);
    if (rep.errors) {
        say(sfmt("점검 실패: 오류 %d, 경고 %d. 서버를 기동하지 않습니다.", rep.errors, rep.warnings));
        ctx.relay.stop();
        SetEvent(g_done);
        return 2;
    }
    say(sfmt("점검 통과(경고 %d).", rep.warnings));
    if (ctx.cfg.billing_enable) start_billing(ctx, false, false);

    ctx.job = create_kill_on_close_job();
    if (!ctx.job) say(sfmt("[경고] Job Object 를 만들지 못했습니다(Win32 %lu). 런처가 비정상 종료하면 서버가 남을 수 있습니다", GetLastError()));

    int restarts = 0, result = 0;
    for (;;) {
        say("== 서버 기동 ==");
        uint32_t code = 0;
        ULONGLONG ready_since = 0;
        RunEnd end = run_once(ctx, code, ready_since);
        bool ran_long = ready_since != 0 && ctx.cfg.restart_reset > 0 &&
                        GetTickCount64() - ready_since >= static_cast<ULONGLONG>(ctx.cfg.restart_reset) * 1000;
        stop_children(ctx);
        if (end == RunEnd::StopRequested) {
            say("정지 요청으로 종료합니다.");
            break;
        }
        if (end == RunEnd::StartFailed) {
            say("기동에 실패해 정지합니다(기동 실패는 자동 재시작하지 않습니다).");
            result = 3;
            break;
        }
        if (ran_long) restarts = 0;
        Action action = end == RunEnd::RelayDied ? (ctx.cfg.on_exit == "restart" && restarts < ctx.cfg.restart_max ? Action::Restart : Action::Stop)
                                                 : decide_on_exit(ctx.cfg.on_exit, code, restarts, ctx.cfg.restart_max);
        if (action == Action::Stop) {
            say(ctx.cfg.on_exit == "restart" ? sfmt("재시작하지 않고 정지합니다(재시작 %d/%d회, 또는 재시작해도 반복될 종료 코드).", restarts, ctx.cfg.restart_max)
                                             : std::string("[watch] on_exit=stop 이므로 전체를 정지했습니다."));
            result = 4;
            break;
        }
        ++restarts;
        say(sfmt("%d초 뒤 전체를 다시 기동합니다(재시작 %d/%d).", ctx.cfg.restart_delay, restarts, ctx.cfg.restart_max));
        if (wait_or_stop(ctx, static_cast<DWORD>(ctx.cfg.restart_delay) * 1000)) break;
        if (localdb) {  // the pipe name changes when the instance was restarted
            Report again;
            std::wstring pipe_path;
            std::string error;
            if (!localdb_pipe(ctx, again, true, pipe) || !pipe_path_from_np(pipe, pipe_path)) {
                result = 3;
                break;
            }
            if (ctx.relay.running()) ctx.relay.set_pipe(pipe_path);
            else if (!ctx.relay.start(ctx.cfg.relay_listen, static_cast<uint16_t>(ctx.cfg.relay_port), pipe_path, error)) {
                say("[오류] SQL 중계를 다시 열 수 없습니다: " + error);
                result = 3;
                break;
            }
        }
    }
    ctx.billing.stop();
    ctx.relay.stop();
    if (ctx.job) CloseHandle(ctx.job);
    DeleteFileW(ctx.state_file.c_str());
    say(sfmt("rc627server 종료(코드 %d).", result));
    CloseHandle(mutex);
    SetEvent(g_done);
    return result;
}

int cmd_check(Ctx& ctx) {
    say("rc627server --check: 설정 " + narrow(ctx.ini_path) + ", 서버 루트 " + narrow(ctx.root) + " (아무것도 기동·변경하지 않습니다)");
    Report rep;
    check_files(ctx, rep);
    check_running_and_ports(ctx, rep, false);
    if (!ctx.cfg.check_db) rep.warn("[db] check=0: DB 점검을 건너뜁니다");
    else if (ctx.cfg.db_mode == "localdb") {
        std::string pipe, error;
        std::wstring pipe_path;
        if (localdb_pipe(ctx, rep, false, pipe)) {
            // a private relay on a free port: the configured port may belong to a running stack
            Relay temp;
            if (!pipe_path_from_np(pipe, pipe_path)) rep.err("LocalDB 파이프 이름을 해석할 수 없습니다: " + pipe);
            else if (!temp.start("127.0.0.1", 0, pipe_path, error)) rep.err("점검용 SQL 중계를 열 수 없습니다: " + error);
            else {
                say(sfmt("       (점검용 임시 중계 127.0.0.1:%d 사용)", temp.port()));
                check_db(ctx, rep, temp.port(), pipe);
                temp.stop();
                if (temp.failures.load()) rep.err(sfmt("점검용 중계에서 실패한 세션 %llu개", temp.failures.load()));
                else rep.ok(sfmt("내장 SQL 중계 동작: 세션 %llu개, 서버로 %llu바이트, 서버에서 %llu바이트", temp.sessions.load(),
                                 temp.to_pipe.load(), temp.from_pipe.load()));
            }
        }
    } else {
        check_db(ctx, rep, 0, std::string());
    }
    say(sfmt("점검 결과: 오류 %d, 경고 %d.", rep.errors, rep.warnings));
    return rep.errors ? 1 : 0;
}

bool launcher_running(const Ctx& ctx) {
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, ctx.mutex_name.c_str());
    if (!m) return false;
    CloseHandle(m);
    return true;
}

int cmd_status(Ctx& ctx) {
    std::vector<Listener> listeners = tcp_listeners();
    bool launcher = launcher_running(ctx);
    std::string text = std::string("런처: ") + (launcher ? "실행 중" : "실행 중 아님") + "   서버 루트: " + narrow(ctx.root) + "\n" +
                       std::string("모듈            PID     포트        상태");
    int ready = 0;
    for (const ModuleRt& m : ctx.mods) {
        std::vector<uint32_t> pids = processes_running(m.exe);
        uint32_t pid = pids.empty() ? 0 : pids[0];
        ModState st = module_state(pid != 0, pid != 0, m.need, listening_of(listeners, pid));
        if (pid == 0) st = ModState::NotStarted;
        if (st == ModState::Ready) ++ready;
        text += "\n" + sfmt("%-15s %-7s %-11s %s", m.def->name, pid ? std::to_string(pid).c_str() : "-", ports_text(m.need).c_str(),
                            state_text(st));
    }
    if (ctx.cfg.db_mode == "localdb") {
        std::string owner = "열려 있지 않음";
        for (const Listener& l : listeners)
            if (l.port == ctx.cfg.relay_port) {
                std::wstring image = process_image(l.pid);
                owner = sfmt("PID %u (%s)", l.pid, image.empty() ? "?" : narrow(image.substr(image.find_last_of(L'\\') + 1)).c_str());
            }
        text += "\n" + sfmt("SQL 중계        %-7s %-11d %s", "", ctx.cfg.relay_port, owner.c_str());
    }
    {
        HWND w = FindWindowW(nullptr, kBillingTitle);
        DWORD pid = 0;
        if (w) GetWindowThreadProcessId(w, &pid);
        std::wstring image = w ? process_image(pid) : std::wstring();
        text += "\n" + (w ? sfmt("빌링 창         %-7lu %-11s 열림 (hwnd 0x%08X, %s)", pid, "-", static_cast<unsigned>(reinterpret_cast<uintptr_t>(w)),
                                 image.empty() ? "?" : narrow(image.substr(image.find_last_of(L'\\') + 1)).c_str())
                          : std::string("빌링 창         -       -           없음 (KR 클라이언트 캐시 상점 불가)"));
    }
    say(text);
    return ready == static_cast<int>(ctx.mods.size()) ? 0 : 1;
}

// Only the billing window: for a client PC that does not run the servers, or beside servers that were started some
// other way. Ends on Ctrl+C, window close, or when the file <stop_file>.billing appears.
int cmd_billing_only(Ctx& ctx) {
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(on_console, TRUE);
    std::wstring stop_file = ctx.stop_file + L".billing";
    DeleteFileW(stop_file.c_str());
    say("rc627server --billing-only: 설정 " + narrow(ctx.ini_path) + " (서버는 기동하지 않습니다)");
    if (!start_billing(ctx, true, false)) {
        SetEvent(g_done);
        return 1;
    }
    say("종료: Ctrl+C, 창 닫기, 또는 파일 " + narrow(stop_file) + " 생성.");
    while (WaitForSingleObject(g_stop, 500) != WAIT_OBJECT_0) {
        if (file_exists(stop_file)) {
            DeleteFileW(stop_file.c_str());
            break;
        }
        if (!ctx.billing.running()) break;
    }
    ctx.billing.stop();
    say("빌링 창을 닫았습니다.");
    SetEvent(g_done);
    return 0;
}

// The database half of one answer, without a window: login id -> account -> balance.
int cmd_billing_query(Ctx& ctx, const std::string& login, bool dry_run) {
    if (!plausible_login(widen(login))) {
        say("[오류] 로그인 ID 는 영문·숫자와 _ . - @ 로 1~64자여야 합니다.");
        return 1;
    }
    Ctx* c = &ctx;
    std::unique_ptr<BillingStore> store =
        make_db_billing_store([c](Db& db, std::string& error) { return open_billing_db(*c, db, error); }, dry_run);
    std::string error;
    int account = 0, balance = 0, granted = 0;
    long long log_idx = 0;
    if (!store->account_of_login(widen(login), account, error)) {
        say("[오류] DB 조회 실패(빌링 창은 이 경우 잔액 0 으로 회신합니다): " + error);
        return 1;
    }
    if (account <= 0) {
        say("[오류] GlobalAccount.dbo.RC_Account 에 EmailID = " + login + " 인 계정이 없습니다(빌링 창은 잔액 0 으로 회신합니다).");
        return 1;
    }
    if (!store->balance(account, balance, granted, error) || !store->last_cash_log(account, log_idx, error)) {
        say("[오류] 잔액 조회 실패: " + error);
        return 1;
    }
    say(sfmt("%s%s: AccountID %d, RAY_GetCashBalance 잔액 %d (이번 호출의 일일 지급 %d), RAY_CashLog 최신 LogIDX %lld",
             dry_run ? "[시험 실행, 롤백함] " : "", login.c_str(), account, balance, granted, log_idx));
    say("빌링 창 회신: \"" + billing_reply(BillKind::Balance, balance) + "\" / \"" + billing_reply(BillKind::Buy, balance) + "\"");
    return 0;
}

int cmd_stop(Ctx& ctx) {
    if (!launcher_running(ctx)) {
        say("이 서버 루트를 맡은 rc627server 가 실행 중이 아닙니다. (다른 방법으로 띄운 서버는 건드리지 않습니다)");
        return 1;
    }
    HANDLE h = CreateFileW(ctx.stop_file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        say(sfmt("[오류] 정지 파일을 만들 수 없습니다: %s (Win32 %lu)", narrow(ctx.stop_file).c_str(), GetLastError()));
        return 1;
    }
    CloseHandle(h);
    say("정지 파일을 만들었습니다: " + narrow(ctx.stop_file) + ". 런처가 끝나기를 기다립니다...");
    for (int i = 0; i < 240; ++i) {
        if (!launcher_running(ctx)) {
            say("런처가 종료됐습니다.");
            return 0;
        }
        Sleep(250);
    }
    say("[경고] 60초 안에 런처가 끝나지 않았습니다.");
    return 1;
}

int cmd_account(Ctx& ctx, const std::wstring& verb, const std::string& name, const std::string& password, bool dry_run) {
    bool add = verb == L"add";
    if (!add && verb != L"passwd") {
        say("사용법: rc627server.exe --account add <id> <password>  |  --account passwd <id> <password>  [--dry-run]");
        return 1;
    }
    if (!valid_account_name(name)) {
        say("[오류] 계정 이름은 영문·숫자와 _ . - @ 로 1~32자여야 합니다.");
        return 1;
    }
    if (!valid_password(password)) {
        say("[오류] 비밀번호는 공백 없는 ASCII 문자 1~64자여야 합니다.");
        return 1;
    }
    std::string lowered = name;
    for (char& c : lowered) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    if (!add && (lowered == "testuser" || lowered == "testuserkr")) {
        say("[오류] 시험 계정 testuser / testuserkr 의 자격은 이 명령으로 바꾸지 않습니다(검증 스크립트가 쓰는 값).");
        return 1;
    }
    // What the 627 client sends as @AsPassword: the lower-case MD5 hex of the password (credential627b.sql header).
    std::string md5 = md5_hex(password);
    if (md5.size() != 32) {
        say("[오류] MD5 계산 실패");
        return 1;
    }
    std::string pipe, error;
    if (ctx.cfg.db_mode == "localdb") {
        Report rep;
        if (!localdb_pipe(ctx, rep, true, pipe)) return 1;
    }
    Db db;
    if (!open_admin(ctx, db, "GlobalAccount", pipe, error)) {
        say("[오류] GlobalAccount 접속 실패: " + error);
        return 1;
    }
    // Same stored form as InitFromAS of credential627b.sql: KrVerifier = SHA2_256(KrSalt + UTF-16LE(@AsPassword)),
    // KrSalt = 16 random bytes; the other four NOT NULL columns get random values that match nothing.
    // New accounts are made by the existing dbo.AddAccount (0 created, 2 exists); without it the same row is inserted.
    static const wchar_t* sql =
        L"SET NOCOUNT ON; SET XACT_ABORT ON;\n"
        L"DECLARE @name nvarchar(32), @pw nvarchar(32), @mode int, @dry int, @id int, @res tinyint, @code int, @salt binary(16), @ver binary(32), @match int;\n"
        L"SELECT @name = ?, @pw = ?, @mode = CONVERT(int, ?), @dry = CONVERT(int, ?), @id = 0, @res = 255, @code = 0, @match = 0;\n"
        L"IF COL_LENGTH(N'dbo.RC627_TestCredential', N'KrVerifier') IS NULL BEGIN SELECT 9, 0, 0; RETURN; END;\n"
        L"BEGIN TRANSACTION;\n"
        L"IF @mode = 0\n"
        L"BEGIN\n"
        L"    IF OBJECT_ID(N'dbo.AddAccount', N'P') IS NOT NULL\n"
        L"        EXEC dbo.AddAccount @UserID = @name, @AccountID = @id OUTPUT, @Result = @res OUTPUT;\n"
        L"    ELSE\n"
        L"    BEGIN\n"
        L"        SELECT @id = CONVERT(int, AccountID) FROM dbo.RC_Account WITH (UPDLOCK, HOLDLOCK) WHERE EmailID = @name;\n"
        L"        IF ISNULL(@id, 0) > 0 SET @res = 2;\n"
        L"        ELSE\n"
        L"        BEGIN\n"
        L"            INSERT dbo.RC_Account (EmailID, Password, Gender, AccountState, BirthYear, CashBalance, CreateDate, LastTutorial, Ban, Session)\n"
        L"            VALUES (@name, NULL, 0, 5, 1990, 0, GETDATE(), 0, 0, 0);\n"
        L"            SELECT @id = CONVERT(int, SCOPE_IDENTITY()), @res = 0;\n"
        L"        END;\n"
        L"    END;\n"
        L"    IF @res <> 0 SET @code = CASE WHEN @res = 2 THEN 2 ELSE 3 END;\n"
        L"END\n"
        L"ELSE\n"
        L"BEGIN\n"
        L"    SELECT @id = CONVERT(int, AccountID) FROM dbo.RC_Account WHERE EmailID = @name;\n"
        L"    IF ISNULL(@id, 0) = 0 SET @code = 4;\n"
        L"END;\n"
        L"IF @code = 0\n"
        L"BEGIN\n"
        L"    SET @salt = CRYPT_GEN_RANDOM(16);\n"
        L"    SET @ver = HASHBYTES('SHA2_256', CONVERT(varbinary(max), @salt) + CONVERT(varbinary(max), @pw));\n"
        L"    IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential WITH (UPDLOCK, HOLDLOCK) WHERE AccountID = @id)\n"
        L"        UPDATE dbo.RC627_TestCredential SET KrSalt = @salt, KrVerifier = @ver WHERE AccountID = @id;\n"
        L"    ELSE\n"
        L"        INSERT dbo.RC627_TestCredential (AccountID, AsSalt, AsVerifier, GsSalt, GsVerifier, KrSalt, KrVerifier)\n"
        L"        VALUES (@id, CRYPT_GEN_RANDOM(16), CRYPT_GEN_RANDOM(32), CRYPT_GEN_RANDOM(16), CRYPT_GEN_RANDOM(32), @salt, @ver);\n"
        L"    IF EXISTS (SELECT 1 FROM dbo.RC627_TestCredential c WHERE c.AccountID = @id\n"
        L"                 AND c.KrVerifier=HASHBYTES('SHA2_256',CONVERT(varbinary(max),c.KrSalt)+CONVERT(varbinary(max),@pw)))\n"
        L"        SET @match = 1;\n"
        L"END;\n"
        L"IF @code = 0 AND @dry = 0 COMMIT TRANSACTION; ELSE ROLLBACK TRANSACTION;\n"
        L"SELECT @code, @id, @match;\n";
    std::vector<std::vector<std::wstring>> rows;
    if (!db.query(sql, {widen(name), widen(md5), add ? L"0" : L"1", dry_run ? L"1" : L"0"}, rows, error) || rows.empty() || rows[0].size() < 3) {
        say("[오류] 계정 SQL 실행 실패: " + error);
        return 1;
    }
    int code = _wtoi(rows[0][0].c_str());
    std::string id = narrow(rows[0][1]);
    switch (code) {
        case 0:
            if (rows[0][2] != L"1") {
                say("[오류] 자격 행을 썼지만 검증식이 맞지 않습니다(AccountID " + id + ")");
                return 1;
            }
            if (dry_run)
                say("[시험 실행] " + name + ": 계정·자격 행 쓰기와 검증식 확인까지 통과했고, 트랜잭션을 롤백해 아무것도 남기지 않았습니다.");
            else
                say(std::string(add ? "계정을 만들었습니다: " : "비밀번호를 바꿨습니다: ") + name + " (AccountID " + id +
                    "). 게임 로그인 창에서 이 ID 와 비밀번호를 쓰면 됩니다.");
            return 0;
        case 2: say("[오류] 이미 있는 계정입니다: " + name + " (AccountID " + id + "). 비밀번호 변경은 --account passwd"); return 1;
        case 4: say("[오류] 없는 계정입니다: " + name); return 1;
        case 9: say("[오류] GlobalAccount.dbo.RC627_TestCredential 에 KrVerifier 열이 없습니다(자격 SQL 미설치)"); return 1;
        default: say("[오류] 계정을 만들지 못했습니다(AddAccount 결과 코드 이상)"); return 1;
    }
}

void usage() {
    say("rc627server.exe - RayCity 627 서버 7종 통합 런처\n"
        "  rc627server.exe [--config <ini>]      점검 후 서버 7종 기동·감시 (Ctrl+C / 창 닫기 / stop 파일로 종료)\n"
        "  rc627server.exe --check               기동 전 점검만(아무것도 띄우지 않음)\n"
        "  rc627server.exe --status              모듈별 PID·포트·상태\n"
        "  rc627server.exe --stop                실행 중인 런처에 정지 요청\n"
        "  rc627server.exe --account add <id> <password>      로그인 계정 등록\n"
        "  rc627server.exe --account passwd <id> <password>   비밀번호 변경\n"
        "  rc627server.exe --billing-only        빌링 창만 띄움(서버 없이; 클라이언트보다 먼저 실행)\n"
        "  rc627server.exe --billing-query <id> [--dry-run]   그 로그인 ID 에 빌링 창이 회신할 잔액 조회\n"
        "설정: 실행 파일 옆의 rc627server.ini (없으면 rc627server.ini.sample 을 복사)");
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring ini, command = L"run";
    std::vector<std::wstring> rest;
    bool dry_run = false;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--config" && i + 1 < argc) ini = argv[++i];
        else if (a == L"--dry-run") dry_run = true;
        else if (a == L"--check" || a == L"--status" || a == L"--stop" || a == L"--account" || a == L"--billing-only" || a == L"--billing-query" || a == L"--help" || a == L"-h" || a == L"/?")
            command = a;
        else if (command == L"--account" || command == L"--billing-query") rest.push_back(a);
        else {
            say("[오류] 알 수 없는 인자: " + narrow(a));
            usage();
            return 1;
        }
    }
    if (command == L"--help" || command == L"-h" || command == L"/?") {
        usage();
        return 0;
    }
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    Ctx ctx;
    if (!load(ctx, ini)) return 1;
    if (command == L"--check") return cmd_check(ctx);
    if (command == L"--status") return cmd_status(ctx);
    if (command == L"--stop") return cmd_stop(ctx);
    if (command == L"--billing-only") return cmd_billing_only(ctx);
    if (command == L"--billing-query") {
        if (rest.size() != 1) {
            say("사용법: rc627server.exe --billing-query <id> [--dry-run]");
            return 1;
        }
        return cmd_billing_query(ctx, narrow(rest[0]), dry_run);
    }
    if (command == L"--account") {
        if (rest.size() != 3) {
            say("사용법: rc627server.exe --account add <id> <password>  |  --account passwd <id> <password>");
            return 1;
        }
        return cmd_account(ctx, rest[0], narrow(rest[1]), narrow(rest[2]), dry_run);
    }
    return cmd_run(ctx);
}
