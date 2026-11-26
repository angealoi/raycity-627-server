// The billing window (see billing.h). Two threads: the window thread only answers WM_COPYDATA (taken / refused) and
// queues the work; the worker finds the account, reads the balance and sends the answer. The spec lets the window
// thread do everything; the work was moved off it because a purchase answer may wait up to buy_wait_ms and a client
// that calls SendMessage on our window is blocked for as long as the window thread is busy (several clients share
// the one window).
#include "billing.h"

#include "db.h"

#include <iphlpapi.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#pragma comment(lib, "user32.lib")

namespace rc {

const wchar_t* const kBillingTitle = L"D7CD782E-A5B6-471d-9564-72F87BA18BDF";

static const char kGuidBalance[] = "52401F44-E3B9-4bc9-A58F-89A477DF3726";
static const char kGuidBuy[] = "6487A280-3B1C-4e8f-9DA5-FDADD9978041";
static const wchar_t kClassName[] = L"rc627BillingWindow";

// ---------------------------------------------------------------- protocol

static bool starts_with_nocase(const std::string& text, const char* prefix) {
    size_t n = std::strlen(prefix);
    return text.size() >= n && _strnicmp(text.c_str(), prefix, n) == 0;
}

static int to_int_or_zero(const std::string& s) {
    if (s.empty() || s.size() > 10) return 0;
    for (char c : s)
        if (c < '0' || c > '9') return 0;
    long long v = _atoi64(s.c_str());
    return v > 0x7FFFFFFF ? 0 : static_cast<int>(v);
}

BillRequest parse_billing_request(const std::string& text) {
    BillRequest r;
    size_t guid = sizeof kGuidBuy - 1;
    if (starts_with_nocase(text, kGuidBalance)) {
        r.kind = BillKind::Balance;
    } else if (starts_with_nocase(text, kGuidBuy) && text.size() > guid && text[guid] == '=') {
        std::vector<std::string> fields;
        size_t pos = guid + 1;
        while (pos <= text.size()) {
            size_t end = text.find('|', pos);
            if (end == std::string::npos) end = text.size();
            fields.push_back(text.substr(pos, end - pos));
            pos = end + 1;
        }
        r.kind = BillKind::Buy;
        r.stock = to_int_or_zero(fields[0]);
        if (fields.size() > 1) r.user_key = fields[1];
        if (fields.size() > 2) r.character = to_int_or_zero(fields[2]);
    }
    return r;
}

std::string billing_reply(BillKind kind, int balance) {
    if (balance < 0) balance = 0;
    if (kind == BillKind::Balance) return sfmt("CASH=%d", balance);
    if (kind == BillKind::Buy) return sfmt("RESULT=1|RETMSG=OK|CASH=%d", balance);
    return std::string();
}

bool plausible_login(const std::wstring& text) {
    if (text.empty() || text.size() > 64) return false;
    for (wchar_t c : text) {
        bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'.' ||
                  c == L'-' || c == L'@';
        if (!ok) return false;
    }
    return true;
}

std::wstring login_from_command_line(const std::wstring& cl) {
    size_t bar = cl.find(L'|');
    if (bar == std::wstring::npos) return std::wstring();
    size_t start = bar;
    while (start > 0 && cl[start - 1] != L' ' && cl[start - 1] != L'\t' && cl[start - 1] != L'"') --start;
    std::wstring token = cl.substr(start, bar - start);
    return plausible_login(token) ? token : std::wstring();
}

// ---------------------------------------------------------------- log

std::function<void(const std::string&)> billing_file_logger(const std::wstring& path, bool echo) {
    struct State {
        std::mutex mutex;
        HANDLE file = INVALID_HANDLE_VALUE;
        ~State() {
            if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        }
    };
    auto state = std::make_shared<State>();
    state->file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return [state, echo](const std::string& line) {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (state->file != INVALID_HANDLE_VALUE) {
                SYSTEMTIME t;
                GetLocalTime(&t);
                std::string text = sfmt("%04u-%02u-%02u %02u:%02u:%02u.%03u pid=%lu ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                                        t.wSecond, t.wMilliseconds, GetCurrentProcessId()) + line + "\r\n";
                DWORD wrote = 0;
                WriteFile(state->file, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr);
            }
        }
        if (echo) say(line);
    };
}

// ---------------------------------------------------------------- database store

namespace {

class DbBillingStore : public BillingStore {
public:
    DbBillingStore(std::function<bool(Db&, std::string&)> open, bool dry_run) : open_(std::move(open)), dry_run_(dry_run) {}

    bool account_of_login(const std::wstring& login, int& account, std::string& error) override {
        return one_int(L"SELECT CONVERT(int, AccountID) FROM GlobalAccount.dbo.RC_Account WHERE EmailID = ?", {login}, account, error);
    }
    bool account_of_character(int character, int& account, std::string& error) override {
        return one_int(L"SELECT CONVERT(int, AccountID) FROM GameDB00.dbo.RC_CharacterInfo WHERE CharacterID = CONVERT(int, ?)",
                       {std::to_wstring(character)}, account, error);
    }
    bool account_of_endpoint(const std::string& ip, int port, int& account, std::string& error) override {
        // Contract for the game server side that does not exist yet: one row per client connection.
        return one_int(L"IF OBJECT_ID(N'GameDB00.dbo.RC627_BillingSession', N'U') IS NOT NULL\n"
                       L"    SELECT TOP 1 CONVERT(int, AccountID) FROM GameDB00.dbo.RC627_BillingSession\n"
                       L"     WHERE ClientIP = ? AND ClientPort = CONVERT(int, ?) ORDER BY UpdatedAt DESC;",
                       {widen(ip), std::to_wstring(port)}, account, error);
    }
    bool balance(int account, int& balance, int& granted, std::string& error) override {
        balance = granted = 0;
        SYSTEMTIME t;
        GetLocalTime(&t);
        int day_key = t.wYear * 10000 + t.wMonth * 100 + t.wDay;
        // The procedure and nothing else: it is the only place the daily cash is given (the KR client never sends
        // PqGetCashBalance), spec 4.
        static const wchar_t* sql =
            L"SET NOCOUNT ON;\n"
            L"DECLARE @a int, @d int, @dry int, @b int, @g int;\n"
            L"SELECT @a = CONVERT(int, ?), @d = CONVERT(int, ?), @dry = CONVERT(int, ?);\n"
            L"IF @dry = 1 BEGIN TRANSACTION;\n"
            L"EXEC GameDB00.dbo.RAY_GetCashBalance @AccountID = @a, @DayKey = @d, @Balance = @b OUTPUT, @Granted = @g OUTPUT;\n"
            L"IF @dry = 1 ROLLBACK TRANSACTION;\n"
            L"SELECT ISNULL(@b, 0), ISNULL(@g, 0);\n";
        std::vector<std::vector<std::wstring>> rows;
        if (!run(sql, {std::to_wstring(account), std::to_wstring(day_key), dry_run_ ? L"1" : L"0"}, rows, error)) return false;
        if (rows.empty() || rows[0].size() < 2) {
            error = "RAY_GetCashBalance returned no row";
            return false;
        }
        balance = _wtoi(rows[0][0].c_str());
        granted = _wtoi(rows[0][1].c_str());
        return true;
    }
    bool last_cash_log(int account, long long& log_idx, std::string& error) override {
        log_idx = 0;
        std::vector<std::vector<std::wstring>> rows;
        if (!run(L"SELECT ISNULL(MAX(LogIDX), 0) FROM GameDB00.dbo.RAY_CashLog WHERE AccountID = CONVERT(int, ?)",
                 {std::to_wstring(account)}, rows, error))
            return false;
        if (!rows.empty() && !rows[0].empty()) log_idx = _wtoi64(rows[0][0].c_str());
        return true;
    }

private:
    bool one_int(const wchar_t* sql, const std::vector<std::wstring>& params, int& out, std::string& error) {
        out = 0;
        std::vector<std::vector<std::wstring>> rows;
        if (!run(sql, params, rows, error)) return false;
        if (!rows.empty() && !rows[0].empty()) out = _wtoi(rows[0][0].c_str());
        return true;
    }
    // One reconnect: the connection may have died since the last request (LocalDB restarted, relay gone).
    bool run(const wchar_t* sql, const std::vector<std::wstring>& params, std::vector<std::vector<std::wstring>>& rows,
             std::string& error) {
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!connected_) {
                // a database that is down must not hold every answer for a login timeout
                if (GetTickCount64() < retry_at_) {
                    error = "no connection (last attempt: " + last_open_error_ + ")";
                    return false;
                }
                if (!open_(db_, error)) {
                    last_open_error_ = error;
                    retry_at_ = GetTickCount64() + 5000;
                    return false;
                }
                connected_ = true;
            }
            if (db_.query(sql, params, rows, error)) return true;
            db_.close();
            connected_ = false;
        }
        return false;
    }

    std::function<bool(Db&, std::string&)> open_;
    bool dry_run_;
    Db db_;
    bool connected_ = false;
    ULONGLONG retry_at_ = 0;
    std::string last_open_error_;
};

}  // namespace

std::unique_ptr<BillingStore> make_db_billing_store(std::function<bool(Db&, std::string&)> open, bool dry_run) {
    return std::unique_ptr<BillingStore>(new DbBillingStore(std::move(open), dry_run));
}

// ---------------------------------------------------------------- reading the client process

namespace {

bool read_mem(HANDLE process, uint32_t address, void* out, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(process, reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(address)), out, size, &got) && got == size;
}

// ATL CString: the variable holds the data pointer, the character count is the int at pointer - 12. wide = CStringW
// (what the spec infers); the same bytes are also tried as a CStringA.
bool read_cstring(HANDLE process, uint32_t variable, bool wide, std::wstring& out, std::string& why) {
    uint32_t data = 0;
    int32_t length = 0;
    if (!read_mem(process, variable, &data, 4)) {
        why = sfmt("read 0x%08X failed (Win32 %lu)", variable, GetLastError());
        return false;
    }
    if (data < 0x10000 || !read_mem(process, data - 12, &length, 4)) {
        why = sfmt("pointer 0x%08X not readable", data);
        return false;
    }
    if (length < 1 || length > 64) {
        why = sfmt("length %d out of range", length);
        return false;
    }
    if (wide) {
        std::wstring text(static_cast<size_t>(length), L'\0');
        if (!read_mem(process, data, &text[0], static_cast<size_t>(length) * 2)) {
            why = "text not readable";
            return false;
        }
        out = text;
    } else {
        std::string text(static_cast<size_t>(length), '\0');
        if (!read_mem(process, data, &text[0], static_cast<size_t>(length))) {
            why = "text not readable";
            return false;
        }
        out.assign(text.begin(), text.end());
    }
    if (!plausible_login(out)) {
        why = "not an account name";
        out.clear();
        return false;
    }
    return true;
}

std::wstring process_command_line(HANDLE process) {
    // ProcessCommandLineInformation (60): a UNICODE_STRING followed by its text. Works with QUERY_LIMITED_INFORMATION.
    typedef LONG(NTAPI * QueryFn)(HANDLE, int, PVOID, ULONG, PULONG);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    QueryFn query = ntdll ? reinterpret_cast<QueryFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQueryInformationProcess"))) : nullptr;
    if (!query) return std::wstring();
    std::vector<unsigned char> buffer(66000);
    ULONG got = 0;
    if (query(process, 60, buffer.data(), static_cast<ULONG>(buffer.size()), &got) < 0) return std::wstring();
    struct Ustr {
        USHORT length, maximum;
        wchar_t* text;
    };
    Ustr u;
    std::memcpy(&u, buffer.data(), sizeof u);
    const unsigned char* begin = buffer.data();
    const unsigned char* text = reinterpret_cast<const unsigned char*>(u.text);
    if (!u.text || text < begin || text + u.length > begin + buffer.size()) return std::wstring();
    return std::wstring(u.text, u.length / sizeof(wchar_t));
}

struct Endpoint {
    std::string ip;
    int port;
};
// Local ends of the TCP connections of pid whose remote port is one of ports.
std::vector<Endpoint> endpoints_of(uint32_t pid, const std::vector<int>& ports) {
    std::vector<Endpoint> out;
    if (ports.empty()) return out;
    ULONG size = 0;
    GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0);
    std::vector<unsigned char> buffer(size + 4096);
    size = static_cast<ULONG>(buffer.size());
    if (GetExtendedTcpTable(buffer.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0) != NO_ERROR) return out;
    const MIB_TCPTABLE_OWNER_PID* table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buffer.data());
    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        const MIB_TCPROW_OWNER_PID& row = table->table[i];
        if (row.dwOwningPid != pid) continue;
        int remote = ntohs(static_cast<u_short>(row.dwRemotePort));
        for (int p : ports)
            if (p == remote) {
                out.push_back({ip_text(row.dwLocalAddr), ntohs(static_cast<u_short>(row.dwLocalPort))});
                break;
            }
    }
    return out;
}

std::string printable(const std::string& text) {
    std::string out;
    for (unsigned char c : text) out += (c >= 0x20 && c < 0x7F && c != '"') ? std::string(1, static_cast<char>(c)) : sfmt("\\x%02X", c);
    return out;
}

const char* kind_name(BillKind k) { return k == BillKind::Balance ? "BALANCE" : k == BillKind::Buy ? "BUY" : "REFUSED"; }

struct Job {
    unsigned long long id = 0;
    HWND game = nullptr;
    BillRequest req;
    ULONGLONG received = 0, due = 0;
    // filled by the worker
    bool resolved = false;
    uint32_t pid = 0;
    int account = 0;
    bool waiting = false;
    long long baseline = 0;
    ULONGLONG deadline = 0;
};

}  // namespace

// ---------------------------------------------------------------- the window and the worker

struct Billing::Impl {
    BillingStore* store = nullptr;
    BillingOptions opt;
    std::thread window_thread, worker_thread;
    HANDLE ready = nullptr;
    std::atomic<HWND> hwnd{nullptr};
    std::string start_error;
    std::atomic<bool> stopping{false};
    std::atomic<unsigned long long> requests{0}, replies{0};

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Job> queue;

    // worker thread only
    struct Known {
        uint32_t pid;
        int account;
    };
    std::map<HWND, Known> known;           // last account that was found for a game window
    std::map<int, long long> seen_log;     // newest RAY_CashLog row at the time of our last answer for the account

    void log(const std::string& line) {
        if (opt.log) opt.log("billing: " + line);
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_COPYDATA && self) return self->on_copydata(hwnd, reinterpret_cast<HWND>(wp), reinterpret_cast<const COPYDATASTRUCT*>(lp));
        if (msg == WM_DESTROY) {
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    LRESULT on_copydata(HWND self, HWND game, const COPYDATASTRUCT* cds) {
        unsigned long long id = ++requests;
        std::string text;
        if (cds && cds->lpData && cds->cbData > 0 && cds->cbData <= 4096) {
            text.assign(static_cast<const char*>(cds->lpData), cds->cbData);
            size_t nul = text.find('\0');
            if (nul != std::string::npos) text.resize(nul);
        }
        DWORD pid = 0;
        if (game) GetWindowThreadProcessId(game, &pid);
        BillRequest req = parse_billing_request(text);
        LRESULT result = req.kind == BillKind::Refused ? 0 : reinterpret_cast<LRESULT>(self);
        std::string detail;
        if (req.kind == BillKind::Buy) detail = sfmt(" stock=%d userKey=\"%s\" character=%d", req.stock, printable(req.user_key).c_str(), req.character);
        log(sfmt("#%llu request kind=%s from hwnd=0x%08X pid=%lu dwData=%lu cbData=%lu text=\"%s\"%s -> return 0x%08X%s", id,
                 kind_name(req.kind), static_cast<unsigned>(reinterpret_cast<uintptr_t>(game)), pid,
                 cds ? static_cast<unsigned long>(cds->dwData) : 0ul, cds ? static_cast<unsigned long>(cds->cbData) : 0ul,
                 printable(text).c_str(), detail.c_str(), static_cast<unsigned>(result),
                 result ? " (taken, answer follows)" : " (refused, no answer)"));
        if (result) {
            Job job;
            job.id = id;
            job.game = game;
            job.req = req;
            job.received = GetTickCount64();
            job.due = job.received + static_cast<ULONGLONG>(opt.reply_delay_ms);
            {
                std::lock_guard<std::mutex> lock(mutex);
                queue.push_back(job);
            }
            // The answer must not reach the client before this handler has returned (the client switches to the
            // "waiting for the launcher" state only after its SendMessage came back): the worker waits reply_delay_ms.
            wake.notify_one();
        }
        return result;
    }

    void window_main() {
        HINSTANCE inst = GetModuleHandleW(nullptr);
        WNDCLASSW wc = {};
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = inst;
        wc.lpszClassName = kClassName;
        RegisterClassW(&wc);   // fails harmlessly when it is registered already
        // A top-level window that is never shown. Not HWND_MESSAGE: FindWindow does not see message-only windows.
        HWND w = CreateWindowExW(0, kClassName, opt.title.c_str(), WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
        if (!w) {
            start_error = sfmt("CreateWindowEx failed (Win32 %lu)", GetLastError());
            SetEvent(ready);
            return;
        }
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        // A client that runs elevated could not send to us otherwise (the client opens the same filter for our answer).
        ChangeWindowMessageFilterEx(w, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
        hwnd = w;
        SetEvent(ready);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        hwnd = nullptr;
    }

    // Finds the account of the client that owns the game window. Order: login id in the client's memory (spec 4),
    // the client's command line, the character of a purchase, the client's TCP connection, the last account of this window.
    void resolve(Job& job, std::string& how, bool& db_failed) {
        job.resolved = true;
        DWORD pid = 0;
        GetWindowThreadProcessId(job.game, &pid);
        job.pid = pid;
        std::vector<std::pair<std::wstring, std::string>> candidates;
        std::string notes;
        HANDLE process = pid ? OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
        if (!process && pid) {
            notes += sfmt(" open(VM_READ)=fail(Win32 %lu)", GetLastError());
            process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        }
        if (process) {
            std::wstring text;
            std::string why;
            if (read_cstring(process, opt.login_address, true, text, why)) candidates.push_back({text, "memory-utf16"});
            else {
                notes += " memory-utf16=" + why;
                if (read_cstring(process, opt.login_address, false, text, why)) candidates.push_back({text, "memory-ansi"});
                else notes += " memory-ansi=" + why;
            }
            text = login_from_command_line(process_command_line(process));
            if (!text.empty()) candidates.push_back({text, "command-line"});
            else notes += " command-line=none";
            CloseHandle(process);
        } else if (pid) {
            notes += sfmt(" open=fail(Win32 %lu)", GetLastError());
        } else {
            notes += " pid=unknown";
        }
        std::string error;
        for (const auto& c : candidates) {
            int account = 0;
            if (!store->account_of_login(c.first, account, error)) {
                db_failed = true;
                notes += " db=" + error;
                break;
            }
            if (account > 0) {
                job.account = account;
                how = c.second + " login=\"" + narrow(c.first) + "\"";
                break;
            }
            notes += " " + c.second + "=\"" + narrow(c.first) + "\"(no RC_Account row)";
        }
        if (job.account == 0 && !db_failed && job.req.kind == BillKind::Buy && job.req.character > 0) {
            int account = 0;
            if (!store->account_of_character(job.req.character, account, error)) {
                db_failed = true;
                notes += " db=" + error;
            } else if (account > 0) {
                job.account = account;
                how = sfmt("character=%d", job.req.character);
            } else notes += sfmt(" character=%d(no row)", job.req.character);
        }
        if (job.account == 0 && !db_failed && pid) {
            for (const Endpoint& e : endpoints_of(pid, opt.game_ports)) {
                int account = 0;
                if (!store->account_of_endpoint(e.ip, e.port, account, error)) {
                    notes += " endpoint-db=" + error;
                    break;
                }
                if (account > 0) {
                    job.account = account;
                    how = sfmt("endpoint=%s:%d", e.ip.c_str(), e.port);
                    break;
                }
                notes += sfmt(" endpoint=%s:%d(no row)", e.ip.c_str(), e.port);
            }
        }
        if (job.account == 0) {
            auto k = known.find(job.game);
            if (k != known.end() && k->second.pid == pid) {
                job.account = k->second.account;
                how = "last account of this window";
            }
        }
        if (job.account > 0) known[job.game] = {pid, job.account};
        if (!notes.empty()) how += (how.empty() ? "not found;" : ";") + notes;
    }

    // True when the job is finished; false = it was changed to run again at job.due.
    bool handle(Job& job) {
        if (!IsWindow(job.game)) {
            log(sfmt("#%llu dropped: hwnd=0x%08X is not a window any more", job.id, static_cast<unsigned>(reinterpret_cast<uintptr_t>(job.game))));
            return true;
        }
        std::string error;
        bool db_failed = false;
        if (!job.resolved) {
            std::string how;
            resolve(job, how, db_failed);
            log(sfmt("#%llu account=%d pid=%lu by %s", job.id, job.account, static_cast<unsigned long>(job.pid), how.c_str()));
        }
        ULONGLONG now = GetTickCount64();
        if (job.req.kind == BillKind::Buy && job.account > 0 && !db_failed) {
            // Arbitrary rule (spec 5.1 step 4): the server's debit should be in the answer, so wait until a new
            // RAY_CashLog row of the account shows up, buy_wait_ms at most. The server normally finishes the purchase
            // before the client even asks us, so a row that is newer than our last answer for the account counts too.
            long long newest = 0;
            if (!store->last_cash_log(job.account, newest, error)) {
                log(sfmt("#%llu RAY_CashLog lookup failed, not waiting: %s", job.id, error.c_str()));
            } else if (!job.waiting) {
                auto seen = seen_log.find(job.account);
                if (seen != seen_log.end() && newest > seen->second) {
                    log(sfmt("#%llu debit already logged (LogIDX %lld > %lld)", job.id, newest, seen->second));
                } else {
                    job.waiting = true;
                    job.baseline = newest;
                    job.deadline = job.received + static_cast<ULONGLONG>(opt.buy_wait_ms);
                }
            } else if (newest > job.baseline) {
                log(sfmt("#%llu debit logged after %llu ms (LogIDX %lld)", job.id, now - job.received, newest));
                job.waiting = false;
            }
            if (job.waiting) {
                if (now < job.deadline) {
                    job.due = std::min<ULONGLONG>(now + static_cast<ULONGLONG>(opt.buy_poll_ms), job.deadline);
                    return false;
                }
                log(sfmt("#%llu no new RAY_CashLog row within %d ms, answering with the balance as it is", job.id, opt.buy_wait_ms));
            }
        }
        int balance = 0, granted = 0;
        if (job.account > 0) {
            if (!store->balance(job.account, balance, granted, error)) {
                log(sfmt("#%llu balance lookup failed, answering 0: %s", job.id, error.c_str()));
                balance = 0;
            } else {
                long long newest = 0;
                if (store->last_cash_log(job.account, newest, error)) seen_log[job.account] = newest;
            }
        }
        std::string reply = billing_reply(job.req.kind, balance);
        COPYDATASTRUCT cds = {};
        cds.dwData = 0;
        cds.cbData = static_cast<DWORD>(reply.size() + 1);   // the client reads up to the NUL and ignores cbData
        cds.lpData = const_cast<char*>(reply.c_str());
        HWND self = hwnd.load();
        DWORD_PTR answer = 0;
        SetLastError(0);
        LRESULT sent = SendMessageTimeoutW(job.game, WM_COPYDATA, reinterpret_cast<WPARAM>(self), reinterpret_cast<LPARAM>(&cds),
                                           SMTO_ABORTIFHUNG, 2000, &answer);
        DWORD win32 = GetLastError();
        if (sent) ++replies;
        log(sfmt("#%llu reply kind=%s to hwnd=0x%08X pid=%lu account=%d balance=%d granted=%d text=\"%s\" wParam=0x%08X after %llu ms: %s",
                 job.id, kind_name(job.req.kind), static_cast<unsigned>(reinterpret_cast<uintptr_t>(job.game)),
                 static_cast<unsigned long>(job.pid), job.account, balance, granted, reply.c_str(),
                 static_cast<unsigned>(reinterpret_cast<uintptr_t>(self)), GetTickCount64() - job.received,
                 sent ? sfmt("delivered (client returned %lu)", static_cast<unsigned long>(answer)).c_str()
                      : sfmt("NOT delivered (Win32 %lu)", win32).c_str()));
        return true;
    }

    void worker_main() {
        std::unique_lock<std::mutex> lock(mutex);
        while (!stopping) {
            ULONGLONG now = GetTickCount64(), next = ~0ull;
            auto it = queue.begin();
            for (; it != queue.end(); ++it) {
                if (it->due <= now) break;
                next = std::min(next, it->due);
            }
            if (it == queue.end()) {
                if (next == ~0ull) wake.wait(lock);
                else wake.wait_for(lock, std::chrono::milliseconds(next - now));
                continue;
            }
            Job job = *it;
            queue.erase(it);
            lock.unlock();
            bool done = handle(job);
            lock.lock();
            if (!done) queue.push_back(job);
        }
    }
};

Billing::Billing() : impl_(new Impl) {}
Billing::~Billing() {
    stop();
    delete impl_;
}

bool Billing::start(BillingStore* store, const BillingOptions& options, std::string& error) {
    if (running()) {
        error = "already running";
        return false;
    }
    HWND other = FindWindowW(nullptr, options.title.c_str());
    if (other) {
        DWORD pid = 0;
        GetWindowThreadProcessId(other, &pid);
        std::wstring image = process_image(pid);
        error = sfmt("a window with this title already exists: hwnd 0x%08X, PID %lu (%s)", static_cast<unsigned>(reinterpret_cast<uintptr_t>(other)),
                     pid, image.empty() ? "?" : narrow(image).c_str());
        return false;
    }
    impl_->store = store;
    impl_->opt = options;
    impl_->stopping = false;
    impl_->start_error.clear();
    impl_->ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    impl_->window_thread = std::thread([this] { impl_->window_main(); });
    WaitForSingleObject(impl_->ready, INFINITE);
    CloseHandle(impl_->ready);
    impl_->ready = nullptr;
    if (!impl_->hwnd.load()) {
        impl_->window_thread.join();
        error = impl_->start_error;
        return false;
    }
    impl_->worker_thread = std::thread([this] { impl_->worker_main(); });
    impl_->log(sfmt("window ready: hwnd=0x%08X title=\"%s\" (start the client AFTER this line; it looks for the window once at start)",
                    static_cast<unsigned>(reinterpret_cast<uintptr_t>(impl_->hwnd.load())), narrow(options.title).c_str()));
    return true;
}

void Billing::stop() {
    if (!impl_->window_thread.joinable()) return;
    HWND w = impl_->hwnd.load();
    if (w) PostMessageW(w, WM_CLOSE, 0, 0);
    impl_->window_thread.join();
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->stopping = true;
        impl_->queue.clear();
    }
    impl_->wake.notify_all();
    if (impl_->worker_thread.joinable()) impl_->worker_thread.join();
    impl_->log(sfmt("window closed (requests %llu, answers delivered %llu)", impl_->requests.load(), impl_->replies.load()));
}

bool Billing::running() const { return impl_->hwnd.load() != nullptr; }
HWND Billing::hwnd() const { return impl_->hwnd.load(); }
unsigned long long Billing::requests() const { return impl_->requests.load(); }
unsigned long long Billing::replies() const { return impl_->replies.load(); }

}  // namespace rc
