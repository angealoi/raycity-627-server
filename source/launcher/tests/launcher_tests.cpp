// Unit tests of the launcher parts that need no server: settings, server XML, state decisions, the byte relay
// (against a named pipe server made here), text helpers, PE imports, child start inside a job.
// Run: launcher_tests.exe   (exit code 0 = all passed)
#include "../config.h"
#include "../db.h"
#include "../relay.h"
#include "../status.h"
#include "../util.h"

#include <ws2tcpip.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

using namespace rc;

static int g_failed = 0, g_checks = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failed;                                                          \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                        \
    } while (0)

// ---------------------------------------------------------------- settings

static void test_ini() {
    IniFile ini = parse_ini("\xEF\xBB\xBF; comment\r\n[Server]\r\nRoot = ..\\server \r\n# other comment\r\n\r\n[db]\r\n"
                            "admin_password=a;b#c=d\r\nmode=TCP\r\n");
    CHECK(ini.errors.empty());
    CHECK(ini.get("server", "root", "") == "..\\server");
    CHECK(ini.get("db", "admin_password", "") == "a;b#c=d");   // no inline comments, '=' kept
    CHECK(ini.get("db", "mode", "") == "TCP");
    CHECK(ini.get("db", "missing", "x") == "x");
    CHECK(!ini.has("log", "dir"));

    IniFile bad = parse_ini("key=1\n[a\nnoequals\n[ok]\n=v\n");
    CHECK(bad.errors.size() == 4);

    Config cfg;
    std::vector<std::string> errors;
    CHECK(load_config(parse_ini(""), cfg, errors));
    CHECK(cfg.db_mode == "localdb" && cfg.relay_port == 14330 && cfg.on_exit == "stop" && cfg.localdb_instance == "RC627H231127");
    CHECK(cfg.procedures.size() == default_procedures().size() && !cfg.show_windows && cfg.gs_first_packet);

    CHECK(cfg.billing_enable && cfg.billing_reply_delay == 50 && cfg.billing_buy_wait == 1500 && cfg.billing_buy_poll == 250);
    {
        Config cb;
        std::vector<std::string> eb;
        CHECK(load_config(parse_ini("[billing]\nenable=0\nreply_delay_ms=120\nbuy_wait_ms=0\nbuy_poll_ms=100\n"), cb, eb));
        CHECK(!cb.billing_enable && cb.billing_reply_delay == 120 && cb.billing_buy_wait == 0 && cb.billing_buy_poll == 100);
        CHECK(!load_config(parse_ini("[billing]\nbuy_poll_ms=1\n"), cb, eb) && !load_config(parse_ini("[billing]\ntitle=x\n"), cb, eb));
    }

    Config c2;
    errors.clear();
    CHECK(load_config(parse_ini("[server]\nroot=D:\\rc\\server\nshow_windows=1\n[db]\nmode=tcp\nadmin_auth=sql\nadmin_user=sa\n"
                                "admin_password=p w\nrelay_port=15000\nprocedures= A.dbo.P1 , B.dbo.P2\n[start]\ncenter_timeout=45\n"
                                "[watch]\non_exit=RESTART\nrestart_max=7\nstop_file=halt\n[log]\ndir=logs\n"),
                      c2, errors));
    CHECK(c2.root == "D:\\rc\\server" && c2.show_windows && c2.db_mode == "tcp" && c2.admin_auth == "sql" && c2.admin_password == "p w");
    CHECK(c2.relay_port == 15000 && c2.procedures.size() == 2 && c2.procedures[1] == "B.dbo.P2" && c2.center_timeout == 45);
    CHECK(c2.on_exit == "restart" && c2.restart_max == 7 && c2.stop_file == "halt" && c2.log_dir == "logs");

    Config c3;
    errors.clear();
    CHECK(!load_config(parse_ini("[db]\nmode=oracle\nrelay_port=70000\nadmin_auth=sql\nbogus=1\nprocedures=x;drop\n[nosuch]\na=1\n"
                                 "[watch]\non_exit=maybe\n[start]\ngs_first_packet=perhaps\n"),
                       c3, errors));
    CHECK(errors.size() == 8);   // mode, relay_port, admin_user missing, bogus, procedures, [nosuch], on_exit, gs_first_packet
    Config c4;
    errors.clear();
    CHECK(!load_config(parse_ini("[db]\nlocaldb_instance=a b\" & calc\n"), c4, errors));   // goes to a command line
}

static const char* kCenterXml =
    "<?xml version='1.0' encoding='UTF-16'?>\n<config>\n\t<host name='레이시티-서울' port='2080' authenKey='1234'/>\n"
    "\t<!-- <globalDb ip='tcp:9.9.9.9,1' dbName='Old' account='x' password='y'/> -->\n"
    "\t<slaveNote>\n\t\t<worldId>1</worldId>\n"
    "\t\t<globalDb ip='tcp:127.0.0.1,14330' dbName='GlobalAccount' account='RC627GameLocal' password='a-b!c;d'/>\n"
    "\t\t<gameDefDb dbName=\"GameDefinition\" ip=\"10.0.0.5\" account='u' password=''/>\n"
    "\t\t<gameDbList>\n\t\t\t<gameDb idx='0' ip='tcp:127.0.0.1,14330' dbName='GameDB00' account='RC627GameLocal' password='pw'/>\n"
    "\t\t</gameDbList>\n\t\t<pipeDb ip='np:\\\\.\\pipe\\x\\tsql\\query' dbName='P'/>\n\t</slaveNote>\n</config>\n";

static void test_xml() {
    std::vector<DbEntry> dbs = parse_db_entries(kCenterXml);
    CHECK(dbs.size() == 4);
    if (dbs.size() == 4) {
        CHECK(dbs[0].tag == "globalDb" && dbs[0].db == "GlobalAccount" && dbs[0].account == "RC627GameLocal" && dbs[0].password == "a-b!c;d");
        CHECK(dbs[0].host == "127.0.0.1" && dbs[0].port == 14330);
        CHECK(dbs[1].tag == "gameDefDb" && dbs[1].host == "10.0.0.5" && dbs[1].port == 0 && dbs[1].password.empty());
        CHECK(dbs[2].tag == "gameDb" && dbs[2].db == "GameDB00");
        CHECK(dbs[3].host.empty());   // a pipe address is not a TCP address
    }
    CHECK(parse_host_port(kCenterXml) == 2080);
    CHECK(parse_center_port("<config>\n\t<center\tip='127.0.0.1' port='2081' authenKey='1234'/>\n</config>") == 2081);
    CHECK(parse_center_port("<config/>") == 0);
    std::string v;
    CHECK(xml_attr("<a transport='9' port = \"12\">", "port", v) && v == "12");   // "transport" is not "port"
    CHECK(!xml_attr("<a transport='9'>", "port", v));

    std::string host;
    int port = -1;
    CHECK(parse_sql_address("tcp:127.0.0.1,14330", host, port) && host == "127.0.0.1" && port == 14330);
    CHECK(parse_sql_address(" db.example.com ", host, port) && host == "db.example.com" && port == 0);
    CHECK(!parse_sql_address("np:\\\\.\\pipe\\x", host, port));
    CHECK(!parse_sql_address("(localdb)\\Inst", host, port));
    CHECK(!parse_sql_address("tcp:host,notaport", host, port));

    ServerPorts p = parse_server_ports(
        "<?xml version='1.0'  encoding='UTF-16'?>\n<server>\n<global>\n<messenger>\n<ip>127.0.0.1</ip>\n<port>2183</port>\n</messenger>\n"
        "<race><ip>127.0.0.1</ip><port>2184</port></race>\n<auction><ip>127.0.0.1</ip><port>2185</port></auction>\n</global>\n"
        "<channels>\n<channel>\n<name>일반-1</name>\n<ip>127.0.0.1</ip>\n<port>2180</port>\n<MaxFill>5</MaxFill>\n"
        "<agent>\n<traffic><port>2181</port></traffic>\n<chat><port>2182</port></chat>\n</agent>\n</channel>\n"
        "<channel><port>2280</port><agent><traffic><port>2281</port></traffic></agent></channel>\n</channels>\n</server>\n");
    CHECK(p.game == 2180 && p.traffic == 2181 && p.chat == 2182 && p.messenger == 2183 && p.race == 2184 && p.auction == 2185);
    CHECK(parse_server_ports("<server/>").game == 0);
}

// ---------------------------------------------------------------- state decisions

static void test_status() {
    CHECK(modules().size() == 7 && std::string(modules()[0].key) == "CS" && std::string(modules()[1].key) == "GS");
    const char* order[] = {"CS", "GS", "AA", "CA", "MA", "RA", "TA"};   // probe-with-db.py
    for (size_t i = 0; i < 7; ++i) CHECK(std::string(modules()[i].key) == order[i]);

    ServerPorts p;
    p.game = 2180; p.traffic = 2181; p.chat = 2182; p.messenger = 2183; p.race = 2184; p.auction = 2185;
    CHECK(ready_ports("CS", 2080, p) == (std::vector<int>{2080, 2081}));
    CHECK(ready_ports("GS", 2080, p) == (std::vector<int>{2180}));
    CHECK(ready_ports("TA", 2080, p) == (std::vector<int>{2181}));
    CHECK(ready_ports("AA", 2080, ServerPorts()).empty());
    CHECK(expected_center_port("GS", 2080) == 2080 && expected_center_port("RA", 2080) == 2081 && expected_center_port("CS", 2080) == 0);

    CHECK(classify_exit(0) == ExitKind::Clean);
    CHECK(classify_exit(0x627) == ExitKind::PatchFailed);
    CHECK(classify_exit(0xC0000135u) == ExitKind::DllMissing);
    CHECK(classify_exit(0xC0000005u) == ExitKind::Crash && classify_exit(0xC0000409u) == ExitKind::Crash);
    CHECK(classify_exit(0xE06D7363u) == ExitKind::Crash);   // C++ exception
    CHECK(classify_exit(1) == ExitKind::Killed && classify_exit(3) == ExitKind::Other);
    CHECK(describe_exit(0x627).find("0x00000627") != std::string::npos);
    CHECK(describe_exit(0xC0000005u).find("0xC0000005") != std::string::npos);

    CHECK(module_state(false, false, {2180}, {}) == ModState::NotStarted);
    CHECK(module_state(true, true, {2080, 2081}, {2080}) == ModState::Starting);
    CHECK(module_state(true, true, {2080, 2081}, {2081, 9, 2080}) == ModState::Ready);
    CHECK(module_state(true, false, {2080}, {2080}) == ModState::Exited);
    CHECK(module_state(true, true, {}, {}) == ModState::Ready);

    CHECK(decide_on_exit("stop", 0xC0000005u, 0, 3) == Action::Stop);
    CHECK(decide_on_exit("restart", 0xC0000005u, 0, 3) == Action::Restart);
    CHECK(decide_on_exit("restart", 0xC0000005u, 3, 3) == Action::Stop);
    CHECK(decide_on_exit("restart", 0, 2, 3) == Action::Restart);
    CHECK(decide_on_exit("restart", 0x627, 0, 3) == Action::Stop);          // patch failure repeats
    CHECK(decide_on_exit("restart", 0xC0000135u, 0, 3) == Action::Stop);    // missing DLL repeats
    CHECK(decide_on_exit("restart", 0xC0000409u, 0, 0) == Action::Stop);

    const unsigned char first[] = {0x10, 0, 0, 0, 0x0B, 0x05, 0x1A, 0x22, 1, 2};
    CHECK(is_gs_first_packet(first, sizeof first) && !is_gs_first_packet(first, 7) && !is_gs_first_packet(first + 1, 9));

    CHECK(valid_account_name("user_1.a-b@x") && !valid_account_name("") && !valid_account_name("a b") && !valid_account_name("a'b"));
    CHECK(!valid_account_name(std::string(33, 'a')) && valid_account_name(std::string(32, 'a')));
    CHECK(valid_password("p@ss;'\"w0rd") && !valid_password("") && !valid_password("a b") && !valid_password("\xEA\xB0\x80"));
}

// ---------------------------------------------------------------- helpers

static std::wstring temp_file(const wchar_t* name) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    return std::wstring(dir) + L"rc627lt-" + std::to_wstring(GetCurrentProcessId()) + L"-" + name;
}

static void write_bytes(const std::wstring& path, const std::string& bytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD wrote = 0;
    WriteFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &wrote, nullptr);
    CloseHandle(h);
}

static void test_util() {
    CHECK(md5_hex("abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(md5_hex("") == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK(narrow(widen("한글 abc")) == "한글 abc");
    const char utf16[] = "\xFF\xFE" "a\0" "\x00\xAC" "b\0";   // a, U+AC00, b
    CHECK(decode_text(std::string(utf16, sizeof utf16 - 1)) == "a\xEA\xB0\x80" "b");
    CHECK(decode_text("\xEF\xBB\xBF" "x\xEA\xB0\x80") == "x\xEA\xB0\x80");
    CHECK(decode_text("plain") == "plain");

    CHECK(find_pipe_token("name: X\r\nstate: running\r\npipe: np:\\\\.\\pipe\\LOCALDB#9F019A50\\tsql\\query\r\n") ==
          "np:\\\\.\\pipe\\LOCALDB#9F019A50\\tsql\\query");
    CHECK(find_pipe_token("\xC0\xCC\xB8\xA7: X\r\n\xC0\xCE\xBD\xBA: \r\n").empty());
    std::wstring path;
    CHECK(pipe_path_from_np("np:\\\\.\\pipe\\LOCALDB#9F019A50\\tsql\\query", path) && path == L"\\\\.\\pipe\\LOCALDB#9F019A50\\tsql\\query");
    CHECK(!pipe_path_from_np("np:\\\\otherhost\\pipe\\x", path) && !pipe_path_from_np("tcp:127.0.0.1,1", path));

    CHECK(conn_sql("SQL Server", "tcp:127.0.0.1,14330", "GameDB00", "u", "a}b;c") ==
          L"Driver={SQL Server};Server=tcp:127.0.0.1,14330;Database=GameDB00;UID={u};PWD={a}}b;c};APP=rc627server;");

    std::wstring f = temp_file(L"tail.log");
    write_bytes(f, "first\r\nsecond line \xEA\xB0\x80\r\n\r\n   \r\n");
    CHECK(last_line_of_file(f) == "second line \xEA\xB0\x80");
    std::string big(20000, 'x');
    write_bytes(f, big + "\nlast-one\n");
    CHECK(last_line_of_file(f) == "last-one");
    std::wstring w = L"\xFEFF";
    for (int i = 0; i < 6000; ++i) w += L"line \xAC00\r\n";
    w += L"끝 줄\r\n";
    write_bytes(f, std::string(reinterpret_cast<const char*>(w.data()), w.size() * 2));
    CHECK(last_line_of_file(f) == narrow(L"끝 줄"));
    write_bytes(f, "");
    CHECK(last_line_of_file(f).empty());
    DeleteFileW(f.c_str());
    CHECK(last_line_of_file(f).empty());

    wchar_t self[1024];
    GetModuleFileNameW(nullptr, self, 1024);
    std::vector<std::string> dlls;
    std::string error;
    CHECK(pe_imports(self, dlls, error));
    bool kernel = false, native = false;
    for (const std::string& d : dlls) {
        kernel = kernel || d == "kernel32.dll";
        native = native || d.compare(0, 5, "rc627") == 0;
    }
    CHECK(kernel && !native);
    std::wstring junk = temp_file(L"junk.exe");
    write_bytes(junk, "MZ this is not a program");
    CHECK(!pe_imports(junk, dlls, error));
    DeleteFileW(junk.c_str());
    CHECK(fnv1a(L"C:\\A\\b") == fnv1a(L"c:\\a\\B") && fnv1a(L"C:\\A\\b") != fnv1a(L"C:\\A\\c"));
    CHECK(join_path(L"C:\\a", L"b") == L"C:\\a\\b" && join_path(L"C:\\a", L"D:\\b") == L"D:\\b" && dir_of(L"C:\\a\\b.ini") == L"C:\\a");
}

// ---------------------------------------------------------------- relay

// A byte-mode pipe server. Each connection: sends `greeting` first (the server talks first, as a login banner would),
// then answers every byte with byte ^ 0x5A, in reads of `chunk` bytes. `close_after` > 0: closes after that many bytes.
struct PipeServer {
    std::wstring name;
    std::string greeting;
    DWORD chunk = 777;
    size_t close_after = 0;
    std::atomic<bool> stop{false};
    std::atomic<int> connections{0}, clean_ends{0};
    std::vector<std::thread> workers;
    std::thread acceptor;

    void start() {
        name = L"\\\\.\\pipe\\rc627-launcher-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
        HANDLE first = make();
        acceptor = std::thread([this, first] {
            HANDLE pipe = first;
            for (;;) {
                BOOL ok = ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED;
                if (stop) {
                    CloseHandle(pipe);
                    return;
                }
                if (!ok) continue;
                ++connections;
                workers.emplace_back([this, pipe] { serve(pipe); });
                pipe = make();
            }
        });
    }
    HANDLE make() {
        return CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, PIPE_UNLIMITED_INSTANCES,
                                4096, 4096, 0, nullptr);
    }
    void serve(HANDLE pipe) {
        DWORD n = 0;
        if (!greeting.empty()) WriteFile(pipe, greeting.data(), static_cast<DWORD>(greeting.size()), &n, nullptr);
        std::vector<char> buf(chunk);
        size_t total = 0;
        for (;;) {
            if (!ReadFile(pipe, buf.data(), chunk, &n, nullptr) || n == 0) {
                ++clean_ends;   // the client side went away
                break;
            }
            for (DWORD i = 0; i < n; ++i) buf[i] = static_cast<char>(buf[i] ^ 0x5A);
            DWORD w = 0;
            if (!WriteFile(pipe, buf.data(), n, &w, nullptr)) break;
            total += n;
            if (close_after && total >= close_after) break;
        }
        FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
    void finish() {
        stop = true;
        HANDLE poke = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (poke != INVALID_HANDLE_VALUE) CloseHandle(poke);
        acceptor.join();
        for (std::thread& t : workers) t.join();
    }
};

static SOCKET connect_to(uint16_t port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    DWORD timeout = 15000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
    if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

static bool recv_all(SOCKET s, char* buf, size_t size) {
    size_t done = 0;
    while (done < size) {
        int n = recv(s, buf + done, static_cast<int>(size - done), 0);
        if (n <= 0) return false;
        done += static_cast<size_t>(n);
    }
    return true;
}

// Sends `total` pseudo-random bytes in pieces of irregular size while a second thread reads; checks greeting + bytes.
static bool roundtrip(uint16_t port, const std::string& greeting, size_t total, unsigned seed) {
    SOCKET s = connect_to(port);
    if (s == INVALID_SOCKET) return false;
    std::string sent(total, '\0');
    unsigned x = seed;
    for (char& c : sent) {
        x = x * 1664525u + 1013904223u;
        c = static_cast<char>(x >> 24);
    }
    std::string got_greeting(greeting.size(), '\0'), got(total, '\0');
    bool read_ok = false;
    std::thread reader([&] { read_ok = recv_all(s, &got_greeting[0], greeting.size()) && recv_all(s, &got[0], total); });
    size_t pos = 0;
    bool send_ok = true;
    while (pos < total && send_ok) {
        x = x * 1664525u + 1013904223u;
        size_t piece = 1 + (x >> 16) % 40000;   // 1 .. 40000: below and above the relay's 16384 buffer
        if (piece > total - pos) piece = total - pos;
        size_t done = 0;
        while (done < piece && send_ok) {
            int n = send(s, sent.data() + pos + done, static_cast<int>(piece - done), 0);
            send_ok = n > 0;
            if (n > 0) done += static_cast<size_t>(n);
        }
        pos += piece;
    }
    reader.join();
    closesocket(s);
    if (!send_ok || !read_ok || got_greeting != greeting) return false;
    for (size_t i = 0; i < total; ++i)
        if (static_cast<char>(sent[i] ^ 0x5A) != got[i]) return false;
    return true;
}

static void test_relay() {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    PipeServer server;
    server.greeting = std::string("\x04\x01\x00\x25\x00\x00\x01\x00", 8) + "banner";
    server.start();

    Relay relay;
    std::string error;
    std::vector<std::string> events;
    std::mutex events_mutex;
    relay.on_event([&](const std::string& line) {
        std::lock_guard<std::mutex> lock(events_mutex);
        events.push_back(line);
    });
    CHECK(relay.start("127.0.0.1", 0, server.name, error));
    CHECK(relay.port() != 0 && relay.running());

    // 1. bytes pass unchanged in both directions, whatever the piece sizes are
    CHECK(roundtrip(relay.port(), server.greeting, 1, 1));
    CHECK(roundtrip(relay.port(), server.greeting, 16384, 2));
    CHECK(roundtrip(relay.port(), server.greeting, 3 * 1024 * 1024 + 17, 3));

    // 2. several connections at once, each with its own pipe instance
    {
        bool ok[6] = {};
        std::vector<std::thread> clients;
        for (int i = 0; i < 6; ++i)
            clients.emplace_back([&, i] { ok[i] = roundtrip(relay.port(), server.greeting, 200000 + static_cast<size_t>(i) * 7919, 100u + static_cast<unsigned>(i)); });
        for (std::thread& t : clients) t.join();
        for (bool b : ok) CHECK(b);
    }
    for (int i = 0; i < 100 && relay.active.load() > 0; ++i) Sleep(20);
    CHECK(relay.active.load() == 0);
    for (int i = 0; i < 100 && server.clean_ends.load() < 9; ++i) Sleep(20);
    CHECK(relay.sessions.load() == 9 && relay.failures.load() == 0);
    CHECK(server.clean_ends.load() == 9);   // closing the TCP side closed each pipe
    CHECK(relay.to_pipe.load() == relay.from_pipe.load() - 9 * server.greeting.size());

    // 3. the pipe side ends first: the TCP client sees the remaining bytes and then the end of the stream
    server.close_after = 10;
    {
        SOCKET s = connect_to(relay.port());
        CHECK(s != INVALID_SOCKET);
        std::string greeting(server.greeting.size(), '\0');
        CHECK(recv_all(s, &greeting[0], greeting.size()));
        CHECK(send(s, "0123456789", 10, 0) == 10);
        char reply[10];
        CHECK(recv_all(s, reply, 10) && reply[0] == ('0' ^ 0x5A) && reply[9] == ('9' ^ 0x5A));
        char extra;
        CHECK(recv(s, &extra, 1, 0) <= 0);
        closesocket(s);
    }
    server.close_after = 0;

    // 4. a half-closed client (shutdown of its send side) ends the session as the python relay does
    {
        SOCKET s = connect_to(relay.port());
        std::string greeting(server.greeting.size(), '\0');
        CHECK(recv_all(s, &greeting[0], greeting.size()));
        shutdown(s, SD_SEND);
        char extra;
        CHECK(recv(s, &extra, 1, 0) <= 0);
        closesocket(s);
    }

    // 5. stop() with a connection still open returns and closes it
    {
        SOCKET s = connect_to(relay.port());
        std::string greeting(server.greeting.size(), '\0');
        CHECK(recv_all(s, &greeting[0], greeting.size()));
        ULONGLONG before = GetTickCount64();
        relay.stop();
        CHECK(GetTickCount64() - before < 4000);
        CHECK(relay.active.load() == 0 && !relay.running());
        char extra;
        CHECK(recv(s, &extra, 1, 0) <= 0);
        closesocket(s);
        CHECK(connect_to(relay.port()) == INVALID_SOCKET);   // the port is closed
    }
    server.finish();

    // 6. no pipe behind the relay: the connection is accepted and closed, and counted as a failure
    {
        Relay dead;
        CHECK(dead.start("127.0.0.1", 0, L"\\\\.\\pipe\\rc627-launcher-test-no-such-pipe", error));
        SOCKET s = connect_to(dead.port());
        CHECK(s != INVALID_SOCKET);
        char extra;
        CHECK(recv(s, &extra, 1, 0) <= 0);
        closesocket(s);
        for (int i = 0; i < 100 && dead.active.load() > 0; ++i) Sleep(20);
        CHECK(dead.failures.load() == 1);
        // 7. a port that is taken is reported, not shared
        Relay second;
        CHECK(!second.start("127.0.0.1", dead.port(), L"\\\\.\\pipe\\x", error) && !error.empty());
        CHECK(port_in_use(dead.port()));
        bool listed = false;
        for (const Listener& l : tcp_listeners()) listed = listed || (l.port == dead.port() && l.pid == GetCurrentProcessId());
        CHECK(listed);
        dead.stop();
    }
    std::lock_guard<std::mutex> lock(events_mutex);
    CHECK(events.size() == 12);   // one line per closed session of `relay`
}

// ---------------------------------------------------------------- child process + job

static int child_main() {
    // Started by test_child: prints its current directory, listens on a free port, prints the port, then sleeps.
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr);
    listen(s, 1);
    int len = sizeof addr;
    getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len);
    std::printf("cwd=%s\nport=%d\n", narrow(cwd).c_str(), ntohs(addr.sin_port));
    std::fflush(stdout);
    std::fprintf(stderr, "child stderr line\n");
    std::fflush(stderr);
    Sleep(60000);
    return 7;
}

static void test_child() {
    wchar_t self[1024];
    GetModuleFileNameW(nullptr, self, 1024);
    std::wstring out = temp_file(L"child.stdout.log"), err = temp_file(L"child.stderr.log");
    SetEnvironmentVariableW(L"RC627_LAUNCHER_TEST_CHILD", L"1");
    HANDLE job = create_kill_on_close_job();
    CHECK(job != nullptr);
    Child child;
    std::string error;
    bool started = launch_child(self, out, err, false, job, child, error);
    SetEnvironmentVariableW(L"RC627_LAUNCHER_TEST_CHILD", nullptr);
    CHECK(started);
    if (!started) {
        std::printf("launch_child: %s\n", error.c_str());
        return;
    }
    std::string text;
    int port = 0;
    for (int i = 0; i < 100 && port == 0; ++i) {
        Sleep(50);
        std::string bytes;
        if (read_file(out, bytes)) {
            text = bytes;
            size_t pos = text.find("port=");
            if (pos != std::string::npos && text.find('\n', pos) != std::string::npos) port = std::atoi(text.c_str() + pos + 5);
        }
    }
    CHECK(port != 0);
    CHECK(text.find("cwd=" + narrow(dir_of(self))) == 0);   // current directory = the EXE's folder
    CHECK(last_line_of_file(err) == "child stderr line");
    CHECK(process_alive(child.pid));
    std::vector<uint32_t> pids = processes_running(full_path(self));
    CHECK(std::find(pids.begin(), pids.end(), child.pid) != pids.end());
    bool listening = false;
    for (int i = 0; i < 40 && !listening; ++i) {
        for (const Listener& l : tcp_listeners()) listening = listening || (l.pid == child.pid && l.port == port);
        if (!listening) Sleep(50);
    }
    CHECK(listening);
    CHECK(module_state(true, true, {port}, {port}) == ModState::Ready);
    BOOL in_job = FALSE;
    CHECK(IsProcessInJob(child.process, job, &in_job) && in_job);
    // closing the job ends the child: the launcher cannot leave servers behind
    CloseHandle(job);
    CHECK(WaitForSingleObject(child.process, 5000) == WAIT_OBJECT_0);
    CHECK(!process_alive(child.pid));
    CloseHandle(child.process);
    DeleteFileW(out.c_str());
    DeleteFileW(err.c_str());

    std::string output;
    CHECK(run_capture(L"cmd.exe /c echo captured-text", output, 10000) == 0 && output.find("captured-text") != std::string::npos);
    CHECK(run_capture(L"rc627-no-such-program.exe", output, 1000) == -1);
}

int main() {
    wchar_t marker[8];
    if (GetEnvironmentVariableW(L"RC627_LAUNCHER_TEST_CHILD", marker, 8) > 0) return child_main();
    test_ini();
    test_xml();
    test_status();
    test_util();
    test_relay();
    test_child();
    std::printf("launcher_tests: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
