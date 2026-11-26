// rc627server launcher - the "billing window": a stand-in for the hidden window of the Pmang launcher that the KR 627
// client asks for the cash balance and for the go-ahead of a cash purchase (specs-20261125\round27-cash-shop-balance.md).
//
// The client looks the window up ONCE at start (FindWindowW(NULL, kBillingTitle)), so the window has to exist before
// the client is started. Requests are WM_COPYDATA with wParam = the client's game window; the answer of SendMessage is
// our own HWND ("taken") or 0 ("refused"), and the data goes back later as a WM_COPYDATA to the game window.
#pragma once
#include "util.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace rc {

class Db;

extern const wchar_t* const kBillingTitle;   // L"D7CD782E-A5B6-471d-9564-72F87BA18BDF"

// ---- protocol (pure, unit tested) ----
enum class BillKind { Refused, Balance, Buy };
struct BillRequest {
    BillKind kind = BillKind::Refused;
    int stock = 0;          // Buy: field 0
    std::string user_key;   // Buy: field 1 (logged only)
    int character = 0;      // Buy: field 2
};
// text = lpData without the trailing NUL.
BillRequest parse_billing_request(const std::string& text);
// Balance -> "CASH=<n>", Buy -> "RESULT=1|RETMSG=OK|CASH=<n>".
std::string billing_reply(BillKind kind, int balance);
// 1..64 characters of [A-Za-z0-9_.@-] (the account name rule of --account, with room for longer names).
bool plausible_login(const std::wstring& text);
// The client is started as `Raycity.exe <login>|0|0|... 0`: the token in front of the first '|'. Empty when none.
std::wstring login_from_command_line(const std::wstring& command_line);

// ---- data source ----
// Every function: false = the lookup itself failed (error says why); true with account 0 = no such row.
struct BillingStore {
    virtual ~BillingStore() = default;
    virtual bool account_of_login(const std::wstring& login, int& account, std::string& error) = 0;
    virtual bool account_of_character(int character, int& account, std::string& error) = 0;
    // The client's own end of its TCP connection to the game server (spec 7.2 alternative; needs a table that the
    // game server does not write yet).
    virtual bool account_of_endpoint(const std::string& ip, int port, int& account, std::string& error) = 0;
    virtual bool balance(int account, int& balance, int& granted, std::string& error) = 0;
    virtual bool last_cash_log(int account, long long& log_idx, std::string& error) = 0;
};

// The real one: GlobalAccount.dbo.RC_Account, GameDB00.dbo.RAY_GetCashBalance / RAY_CashLog / RC_CharacterInfo.
// open: makes the connection (called again after a failed query). dry_run: the balance procedure runs inside a
// transaction that is rolled back (the procedure creates the row and gives the daily cash; --billing-query --dry-run).
std::unique_ptr<BillingStore> make_db_billing_store(std::function<bool(Db&, std::string&)> open, bool dry_run);

struct BillingOptions {
    std::wstring title = kBillingTitle;   // tests use another title so that a running client cannot find them
    int reply_delay_ms = 50;      // earliest answer after the request (the client changes its state after SendMessage returns)
    int buy_wait_ms = 1500;       // longest wait for the server's debit to show up in RAY_CashLog
    int buy_poll_ms = 250;
    uint32_t login_address = 0x0118E864;   // CL627: CStringW data pointer of the login id
    std::vector<int> game_ports;  // remote ports that count as "the game server" for account_of_endpoint
    std::function<void(const std::string&)> log;
};

class Billing {
public:
    Billing();
    ~Billing();
    Billing(const Billing&) = delete;
    Billing& operator=(const Billing&) = delete;
    // False (error set) when a window with that title already exists or the window cannot be made. store must outlive stop().
    bool start(BillingStore* store, const BillingOptions& options, std::string& error);
    void stop();
    bool running() const;
    HWND hwnd() const;
    unsigned long long requests() const;   // WM_COPYDATA received
    unsigned long long replies() const;    // answers delivered

private:
    struct Impl;
    Impl* impl_;
};

// A logger for BillingOptions::log: appends "time pid=N line" (UTF-8) to path; echo also prints through say().
std::function<void(const std::string&)> billing_file_logger(const std::wstring& path, bool echo);

}  // namespace rc
