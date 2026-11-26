// Tests of the billing window (launcher\billing.cpp) without a client and without a database:
//   - the pure protocol functions,
//   - the real window + worker against five billing_fake_client.exe processes that run at the same time, each one a
//     different account found a different way, with a fake BillingStore in place of SQL Server.
// The window is made under a private title, never under the real one: a 627 client that is started while this test
// runs must not find it.
// Run: billing_tests.exe   (billing_fake_client.exe beside it; exit code 0 = all passed)
#include "../billing.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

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

static void test_protocol() {
    CHECK(std::wcscmp(kBillingTitle, L"D7CD782E-A5B6-471d-9564-72F87BA18BDF") == 0);

    BillRequest r = parse_billing_request("52401F44-E3B9-4bc9-A58F-89A477DF3726");
    CHECK(r.kind == BillKind::Balance);
    r = parse_billing_request("6487A280-3B1C-4e8f-9DA5-FDADD9978041=27701|42577|12585|3|0|0|");
    CHECK(r.kind == BillKind::Buy && r.stock == 27701 && r.user_key == "42577" && r.character == 12585);
    r = parse_billing_request("6487A280-3B1C-4e8f-9DA5-FDADD9978041=27701");
    CHECK(r.kind == BillKind::Buy && r.stock == 27701 && r.character == 0);
    r = parse_billing_request("6487A280-3B1C-4e8f-9DA5-FDADD9978041=x|y|99999999999|");
    CHECK(r.kind == BillKind::Buy && r.stock == 0 && r.character == 0);
    CHECK(parse_billing_request("6487A280-3B1C-4e8f-9DA5-FDADD9978041").kind == BillKind::Refused);
    CHECK(parse_billing_request("690D6E17-6D6A-4f51-9F8A-F81339DAB686").kind == BillKind::Refused);
    CHECK(parse_billing_request("7F7D5D1D-E648-4b56-9161-C5FF277B9C4D=27701").kind == BillKind::Refused);
    CHECK(parse_billing_request("D065B59C-67EF-4aa9-B822-6A9142299318=1|2").kind == BillKind::Refused);
    CHECK(parse_billing_request("4A027B02-1C87-46FC-BF8F-6C5C87A6E827").kind == BillKind::Refused);
    CHECK(parse_billing_request("8F7D5D1D-E648-4b56-9161-C5FF277B9C4D").kind == BillKind::Refused);
    CHECK(parse_billing_request("").kind == BillKind::Refused);
    CHECK(parse_billing_request("52401F44").kind == BillKind::Refused);

    CHECK(billing_reply(BillKind::Balance, 100500) == "CASH=100500");
    CHECK(billing_reply(BillKind::Balance, 0) == "CASH=0");
    CHECK(billing_reply(BillKind::Balance, -5) == "CASH=0");
    CHECK(billing_reply(BillKind::Buy, 97500) == "RESULT=1|RETMSG=OK|CASH=97500");
    {   // the client's rules for the purchase answer (0x00A63103): three non-empty tokens, token 0 = "RESULT=1"
        std::string s = billing_reply(BillKind::Buy, 1);
        CHECK(s.compare(0, 9, "RESULT=1|") == 0 && s.find("||") == std::string::npos && s.back() != '|');
    }

    CHECK(plausible_login(L"testuserkr") && plausible_login(L"a.b-c_d@e9"));
    CHECK(!plausible_login(L"") && !plausible_login(L"two words") && !plausible_login(std::wstring(65, L'a')) && !plausible_login(L"한글"));

    CHECK(login_from_command_line(L"C:\\game\\Raycity.exe testuserkr|0|0|0|0|0|0|0a5173c74b44137bfa4448033bc974fd 0") == L"testuserkr");
    CHECK(login_from_command_line(L"\"C:\\627 original clients\\Raycity.exe\" testuser|0|0 0") == L"testuser");
    CHECK(login_from_command_line(L"C:\\627 original clients\\Raycity.exe  abc|0") == L"abc");
    CHECK(login_from_command_line(L"C:\\game\\Raycity.exe").empty());
    CHECK(login_from_command_line(L"Raycity.exe |0|0").empty());
    CHECK(login_from_command_line(L"Raycity.exe b@d!|0").empty());
}

// ---------------------------------------------------------------- fake data

struct FakeAccount {
    int balance = 0;
    long long log_idx = 100;
    int debit = 0;            // taken off once ...
    int debit_on_call = 0;    // ... debit_delay ms after this last_cash_log call (0 = never)
    DWORD debit_delay = 0;
    int calls = 0;
    ULONGLONG debit_at = 0;
    bool debited = false;
    int balance_calls = 0;
};

struct FakeStore : BillingStore {
    std::mutex mutex;
    std::map<std::wstring, int> logins;
    std::map<int, int> characters;
    std::map<int, FakeAccount> accounts;
    int broken_account = 0;   // every lookup about it fails like a dead connection

    void settle(FakeAccount& a) {
        if (!a.debited && a.debit_at && GetTickCount64() >= a.debit_at) {
            a.debited = true;
            a.balance -= a.debit;
            ++a.log_idx;
        }
    }
    bool account_of_login(const std::wstring& login, int& account, std::string& error) override {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = logins.find(login);
        account = it == logins.end() ? 0 : it->second;
        if (account && account == broken_account) {
            account = 0;
            error = "fake: connection is down";
            return false;
        }
        return true;
    }
    bool account_of_character(int character, int& account, std::string&) override {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = characters.find(character);
        account = it == characters.end() ? 0 : it->second;
        return true;
    }
    bool account_of_endpoint(const std::string&, int, int& account, std::string&) override {
        account = 0;
        return true;
    }
    bool balance(int account, int& balance, int& granted, std::string&) override {
        std::lock_guard<std::mutex> lock(mutex);
        FakeAccount& a = accounts[account];
        settle(a);
        ++a.balance_calls;
        balance = a.balance;
        granted = 0;
        return true;
    }
    bool last_cash_log(int account, long long& log_idx, std::string&) override {
        std::lock_guard<std::mutex> lock(mutex);
        FakeAccount& a = accounts[account];
        if (++a.calls == a.debit_on_call) a.debit_at = GetTickCount64() + a.debit_delay;
        settle(a);
        log_idx = a.log_idx;
        return true;
    }
};

struct Client {
    const char* name;
    std::wstring args;       // after the title
    const char* env_login;   // RC627_FAKE_LOGIN
    HANDLE process = nullptr;
    std::wstring out_path;
};

static std::wstring self_dir() {
    wchar_t self[1024];
    GetModuleFileNameW(nullptr, self, 1024);
    return dir_of(self);
}

static bool start_client(Client& c, const std::wstring& title) {
    std::wstring dir = self_dir();
    c.out_path = join_path(dir, L"billing_client_" + widen(c.name) + L".out.txt");
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE out = CreateFileW(c.out_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return false;
    SetEnvironmentVariableA("RC627_FAKE_LOGIN", c.env_login);
    std::wstring cmd = L"\"" + join_path(dir, L"billing_fake_client.exe") + L"\" \"" + title + L"\" " + c.args;
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out;
    si.hStdError = out;
    si.hStdInput = nullptr;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(out);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    c.process = pi.hProcess;
    return true;
}

static void test_window() {
    std::wstring title = L"rc627-billing-test-" + std::to_wstring(GetCurrentProcessId());
    FakeStore store;
    store.logins = {{L"alice", 101}, {L"bob", 202}, {L"carol", 303}, {L"erin", 505}};
    store.characters = {{7004, 404}};
    store.accounts[101].balance = 900;      // debit 300 shows up 400 ms into the purchase wait
    store.accounts[101].debit = 300;
    store.accounts[101].debit_on_call = 2;  // call 1 = after the first balance answer, call 2 = the purchase's first look
    store.accounts[101].debit_delay = 400;
    store.accounts[202].balance = 100500;   // no debit ever: the purchase answer comes after the whole wait
    store.accounts[303].balance = 2000;     // debit 1000 is logged before the client asks: no waiting
    store.accounts[303].debit = 1000;
    store.accounts[303].debit_on_call = 2;
    store.accounts[404].balance = 77;       // found by the purchase's character only
    store.broken_account = 505;

    std::mutex log_mutex;
    std::vector<std::string> lines;
    BillingOptions opt;
    opt.title = title;
    opt.buy_wait_ms = 1500;
    opt.buy_poll_ms = 100;
    opt.log = [&](const std::string& line) {
        std::lock_guard<std::mutex> lock(log_mutex);
        lines.push_back(line);
    };
    Billing billing;
    std::string error;
    CHECK(billing.start(&store, opt, error));
    CHECK(billing.running() && billing.hwnd() != nullptr);
    CHECK(FindWindowW(nullptr, title.c_str()) == billing.hwnd());
    CHECK(!IsWindowVisible(billing.hwnd()) && GetParent(billing.hwnd()) == nullptr);
    {
        Billing second;   // "a window with that title already exists": the second one must not start
        std::string e2;
        CHECK(!second.start(&store, opt, e2) && e2.find("already exists") != std::string::npos);
    }

    //                    mode  bal1    buy     bal2    char  min   max   command line tail
    Client clients[] = {
        {"alice", L"mem   900    600    600    0     350  1300  wrong|0|0|0 0", "alice"},   // memory wins over the command line
        {"bob",   L"none  100500 100500 100500 0     1400 2800  bob|0|0|0|0|0|0|abcdef 0", ""},
        {"carol", L"ansi  2000   1000   1000   0     0    700", "carol"},
        {"dave",  L"none  0      77     77     7004  1400 2800", ""},                        // nothing but the character
        {"erin",  L"mem   0      0      0      0     0    700", "erin"},                     // the database is down
    };
    for (Client& c : clients) CHECK(start_client(c, title));
    for (Client& c : clients) {
        if (!c.process) continue;
        DWORD code = 99;
        CHECK(WaitForSingleObject(c.process, 30000) == WAIT_OBJECT_0);
        GetExitCodeProcess(c.process, &code);
        if (code != 0) TerminateProcess(c.process, 9);
        CloseHandle(c.process);
        std::string text;
        read_file(c.out_path, text);
        text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
        std::printf("---- client %s (exit %lu)\n%s", c.name, code, text.c_str());
        if (code == 3) std::printf("NOTE client %s does not have the fixed address in its image: the memory read was not exercised\n", c.name);
        CHECK(code == 0);
    }
    // 5 clients x (2 balance + 1 buy) taken, 8 refused each
    CHECK(billing.requests() == 5 * 11);
    CHECK(billing.replies() == 5 * 3);
    CHECK(store.accounts[101].balance == 600 && store.accounts[303].balance == 1000);
    billing.stop();
    CHECK(!billing.running() && FindWindowW(nullptr, title.c_str()) == nullptr);

    std::string all;
    for (const std::string& l : lines) all += l + "\n";
    std::printf("---- billing log\n%s", all.c_str());
    auto has = [&](const char* s) { return all.find(s) != std::string::npos; };
    CHECK(has("account=101") && has("by memory-utf16 login=\"alice\""));
    CHECK(has("account=202") && has("by command-line login=\"bob\""));
    CHECK(has("account=303") && has("by memory-ansi login=\"carol\""));
    CHECK(has("account=404") && has("by character=7004") && has("by last account of this window"));
    CHECK(has("fake: connection is down"));
    CHECK(has("debit already logged") && has("debit logged after") && has("no new RAY_CashLog row within 1500 ms"));
    CHECK(has("(refused, no answer)") && has("text=\"RESULT=1|RETMSG=OK|CASH=600\"") && has("delivered (client returned 1)"));
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    test_protocol();
    test_window();
    std::printf("billing_tests: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
