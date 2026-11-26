// rc627server launcher - settings file and server XML readers. No <windows.h>: everything here is unit tested.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace rc {

struct IniFile {
    // section -> key -> value, section and key lower-cased, value trimmed. Text is UTF-8 (a BOM is skipped).
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::vector<std::string> errors;  // "line N: ..." for lines that are neither blank, comment, [section] nor key=value
    bool has(const std::string& sec, const std::string& key) const;
    std::string get(const std::string& sec, const std::string& key, const std::string& def) const;
};

// Comments are whole lines starting with ';' or '#'. There are no inline comments (a password may hold ';' or '#').
IniFile parse_ini(const std::string& text);

struct Config {
    // [server]
    std::string root = ".";            // folder that holds CenterServer\, GameServer\, Agent\ ; relative to the ini
    bool show_windows = false;         // the python runner hides the server windows; 1 shows them
    // [db]
    std::string db_mode = "localdb";   // localdb: named pipe behind the built-in relay; tcp: servers connect directly
    std::string localdb_instance = "RC627H231127";
    std::string relay_listen = "127.0.0.1";
    int relay_port = 14330;
    std::string odbc_driver = "SQL Server";
    std::string admin_server;          // tcp mode: target of the launcher's own connection (default: config.xml's)
    std::string admin_auth = "windows";  // windows | sql
    std::string admin_user;
    std::string admin_password;
    bool check_db = true;
    std::vector<std::string> procedures;  // three-part names that must exist
    // [start]
    int center_timeout = 30;           // seconds for CenterServer to listen on both ports
    int ready_timeout = 90;            // seconds for the six others
    bool gs_first_packet = true;       // connect to GameServer once and require its first packet
    bool strict_agents = false;        // 1: an agent that is not ready in time is a start failure
    // [watch]
    std::string on_exit = "stop";      // stop | restart
    int restart_max = 3;
    int restart_delay = 5;
    int restart_reset = 600;           // a run this long (seconds) clears the restart counter
    std::string stop_file = "stop";    // relative to the ini
    // [log]
    std::string log_dir = "log";       // relative to the ini
    // [billing] the stand-in for the Pmang launcher window (billing.h)
    bool billing_enable = true;        // 1: the launcher keeps the window while it runs
    int billing_reply_delay = 50;      // ms between a request and its answer, at least
    int billing_buy_wait = 1500;       // ms a purchase answer waits for the debit to be logged, at most
    int billing_buy_poll = 250;        // ms between two looks at RAY_CashLog while waiting
};

// Fills cfg from the file; unknown sections / keys and bad values are reported in errors (false when any).
bool load_config(const IniFile& ini, Config& cfg, std::vector<std::string>& errors);

std::vector<std::string> default_procedures();

// ---- server XML (text already decoded to UTF-8) ----
struct DbEntry {
    std::string tag;       // globalDb, gameDefDb, ..., gameDb
    std::string ip;        // as written, e.g. tcp:127.0.0.1,14330
    std::string db;
    std::string account;
    std::string password;
    std::string host;      // parsed from ip (empty when it cannot be parsed)
    int port = 0;          // 0 = none given
};

// Value of attribute `name` inside one tag text (`<tag a='1' b="2">`); false when absent.
bool xml_attr(const std::string& tag_text, const std::string& name, std::string& value);
// Every element that has ip + dbName attributes (CenterServer config.xml <slaveNote>).
std::vector<DbEntry> parse_db_entries(const std::string& xml);
// "tcp:host,port" | "host,port" | "host" | "np:..." -> host / port. False for a form that is not host[,port].
bool parse_sql_address(const std::string& ip, std::string& host, int& port);
// <host ... port='2080'> of the CenterServer config (0 when absent).
int parse_host_port(const std::string& xml);
// <center ip=.. port=..> of the other six configs (0 when absent).
int parse_center_port(const std::string& xml);

struct ServerPorts {   // info_server.xml; 0 = not found
    int game = 0, traffic = 0, chat = 0, messenger = 0, race = 0, auction = 0;
};
ServerPorts parse_server_ports(const std::string& xml);

}  // namespace rc
