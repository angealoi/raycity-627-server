#include "config.h"

#include <cctype>
#include <cstdlib>
#include <set>

namespace rc {

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

bool IniFile::has(const std::string& sec, const std::string& key) const {
    auto s = sections.find(sec);
    return s != sections.end() && s->second.count(key) != 0;
}

std::string IniFile::get(const std::string& sec, const std::string& key, const std::string& def) const {
    auto s = sections.find(sec);
    if (s == sections.end()) return def;
    auto k = s->second.find(key);
    return k == s->second.end() ? def : k->second;
}

IniFile parse_ini(const std::string& text) {
    IniFile ini;
    size_t pos = 0;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        pos = 3;
    std::string section;
    int line_no = 0;
    while (pos <= text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = trim(text.substr(pos, end - pos));
        pos = end + 1;
        ++line_no;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            size_t close = line.find(']');
            if (close == std::string::npos || trim(line.substr(close + 1)).size() != 0) {
                ini.errors.push_back("line " + std::to_string(line_no) + ": bad section header");
                continue;
            }
            section = lower(trim(line.substr(1, close - 1)));
            ini.sections[section];
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            ini.errors.push_back("line " + std::to_string(line_no) + ": expected key=value");
            continue;
        }
        if (section.empty()) {
            ini.errors.push_back("line " + std::to_string(line_no) + ": key before any [section]");
            continue;
        }
        ini.sections[section][lower(trim(line.substr(0, eq)))] = trim(line.substr(eq + 1));
    }
    return ini;
}

std::vector<std::string> default_procedures() {
    return {
        "GlobalAccount.dbo.InitFromAS",      "GlobalAccount.dbo.AddAccount",     "GameDefinition.dbo.GetAreaList",
        "GameDefinition.dbo.GetItemList",    "GameDefinition.dbo.GetQuestList",  "GameDefinition.dbo.GetStockList",
        "GameDB00.dbo.RAY_AddPlayEventLog",  "GameDB00.dbo.RAY_GetPlayEventLog", "GameDB00.dbo.RAY_BonusCapsule",
        "GameDB00.dbo.NW_BuyCashItem",
    };
}

static bool to_int(const std::string& s, int lo, int hi, int& out) {
    if (s.empty() || s.size() > 9) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    int v = std::atoi(s.c_str());
    if (v < lo || v > hi) return false;
    out = v;
    return true;
}

static bool to_bool(const std::string& s, bool& out) {
    std::string v = lower(s);
    if (v == "1" || v == "yes" || v == "true" || v == "on") { out = true; return true; }
    if (v == "0" || v == "no" || v == "false" || v == "off") { out = false; return true; }
    return false;
}

static std::vector<std::string> split_list(const std::string& s) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t end = s.find(',', pos);
        if (end == std::string::npos) end = s.size();
        std::string item = trim(s.substr(pos, end - pos));
        if (!item.empty()) out.push_back(item);
        pos = end + 1;
    }
    return out;
}

static bool safe_name(const std::string& s, const char* extra) {
    if (s.empty()) return false;
    for (char c : s) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        for (const char* e = extra; !ok && *e; ++e) ok = (c == *e);
        if (!ok) return false;
    }
    return true;
}

bool load_config(const IniFile& ini, Config& cfg, std::vector<std::string>& errors) {
    size_t before = errors.size();
    for (const std::string& e : ini.errors) errors.push_back(e);

    static const std::map<std::string, std::set<std::string>> known = {
        {"server", {"root", "show_windows"}},
        {"db", {"mode", "localdb_instance", "relay_listen", "relay_port", "odbc_driver", "admin_server", "admin_auth",
                "admin_user", "admin_password", "check", "procedures"}},
        {"start", {"center_timeout", "ready_timeout", "gs_first_packet", "strict_agents"}},
        {"watch", {"on_exit", "restart_max", "restart_delay", "restart_reset", "stop_file"}},
        {"log", {"dir"}},
        {"billing", {"enable", "reply_delay_ms", "buy_wait_ms", "buy_poll_ms"}},
    };
    for (const auto& sec : ini.sections) {
        auto k = known.find(sec.first);
        if (k == known.end()) {
            errors.push_back("unknown section [" + sec.first + "]");
            continue;
        }
        for (const auto& kv : sec.second)
            if (!k->second.count(kv.first)) errors.push_back("unknown key [" + sec.first + "] " + kv.first);
    }

    auto text = [&](const char* sec, const char* key, std::string& dst) {
        if (ini.has(sec, key)) dst = ini.get(sec, key, "");
    };
    auto num = [&](const char* sec, const char* key, int lo, int hi, int& dst) {
        if (!ini.has(sec, key)) return;
        if (!to_int(ini.get(sec, key, ""), lo, hi, dst))
            errors.push_back(std::string("[") + sec + "] " + key + ": expected a number " + std::to_string(lo) + ".." +
                             std::to_string(hi));
    };
    auto flag = [&](const char* sec, const char* key, bool& dst) {
        if (!ini.has(sec, key)) return;
        if (!to_bool(ini.get(sec, key, ""), dst)) errors.push_back(std::string("[") + sec + "] " + key + ": expected 0 or 1");
    };

    text("server", "root", cfg.root);
    if (cfg.root.empty()) errors.push_back("[server] root: empty");
    flag("server", "show_windows", cfg.show_windows);

    text("db", "mode", cfg.db_mode);
    cfg.db_mode = lower(cfg.db_mode);
    if (cfg.db_mode != "localdb" && cfg.db_mode != "tcp") errors.push_back("[db] mode: expected localdb or tcp");
    text("db", "localdb_instance", cfg.localdb_instance);
    if (cfg.db_mode == "localdb" && !safe_name(cfg.localdb_instance, "_-."))
        errors.push_back("[db] localdb_instance: letters, digits, _ - . only");
    text("db", "relay_listen", cfg.relay_listen);
    if (!safe_name(cfg.relay_listen, ".")) errors.push_back("[db] relay_listen: expected an IPv4 address");
    num("db", "relay_port", 1, 65535, cfg.relay_port);
    text("db", "odbc_driver", cfg.odbc_driver);
    if (cfg.odbc_driver.empty() || cfg.odbc_driver.find_first_of("{};") != std::string::npos)
        errors.push_back("[db] odbc_driver: bad driver name");
    text("db", "admin_server", cfg.admin_server);
    if (cfg.admin_server.find(';') != std::string::npos) errors.push_back("[db] admin_server: ';' is not allowed");
    text("db", "admin_auth", cfg.admin_auth);
    cfg.admin_auth = lower(cfg.admin_auth);
    if (cfg.admin_auth != "windows" && cfg.admin_auth != "sql") errors.push_back("[db] admin_auth: expected windows or sql");
    text("db", "admin_user", cfg.admin_user);
    text("db", "admin_password", cfg.admin_password);
    if (cfg.admin_auth == "sql" && cfg.admin_user.empty()) errors.push_back("[db] admin_user: required when admin_auth=sql");
    flag("db", "check", cfg.check_db);
    cfg.procedures = default_procedures();
    if (ini.has("db", "procedures")) {
        cfg.procedures = split_list(ini.get("db", "procedures", ""));
        for (const std::string& p : cfg.procedures)
            if (!safe_name(p, "_.")) errors.push_back("[db] procedures: bad name " + p);
    }

    num("start", "center_timeout", 1, 3600, cfg.center_timeout);
    num("start", "ready_timeout", 1, 3600, cfg.ready_timeout);
    flag("start", "gs_first_packet", cfg.gs_first_packet);
    flag("start", "strict_agents", cfg.strict_agents);

    text("watch", "on_exit", cfg.on_exit);
    cfg.on_exit = lower(cfg.on_exit);
    if (cfg.on_exit != "stop" && cfg.on_exit != "restart") errors.push_back("[watch] on_exit: expected stop or restart");
    num("watch", "restart_max", 0, 1000, cfg.restart_max);
    num("watch", "restart_delay", 0, 3600, cfg.restart_delay);
    num("watch", "restart_reset", 0, 86400, cfg.restart_reset);
    text("watch", "stop_file", cfg.stop_file);
    if (cfg.stop_file.empty()) errors.push_back("[watch] stop_file: empty");
    text("log", "dir", cfg.log_dir);
    if (cfg.log_dir.empty()) errors.push_back("[log] dir: empty");
    flag("billing", "enable", cfg.billing_enable);
    num("billing", "reply_delay_ms", 0, 5000, cfg.billing_reply_delay);
    num("billing", "buy_wait_ms", 0, 10000, cfg.billing_buy_wait);
    num("billing", "buy_poll_ms", 20, 5000, cfg.billing_buy_poll);
    return errors.size() == before;
}

// ---- XML ----

bool xml_attr(const std::string& tag, const std::string& name, std::string& value) {
    size_t pos = 0;
    while ((pos = tag.find(name, pos)) != std::string::npos) {
        size_t after = pos + name.size();
        bool starts = pos > 0 && (tag[pos - 1] == ' ' || tag[pos - 1] == '\t' || tag[pos - 1] == '\r' || tag[pos - 1] == '\n');
        size_t i = after;
        while (i < tag.size() && (tag[i] == ' ' || tag[i] == '\t')) ++i;
        if (starts && i < tag.size() && tag[i] == '=') {
            ++i;
            while (i < tag.size() && (tag[i] == ' ' || tag[i] == '\t')) ++i;
            if (i < tag.size() && (tag[i] == '\'' || tag[i] == '"')) {
                char q = tag[i];
                size_t end = tag.find(q, i + 1);
                if (end != std::string::npos) {
                    value = tag.substr(i + 1, end - i - 1);
                    return true;
                }
            }
        }
        pos = after;
    }
    return false;
}

// Calls fn(name, whole tag text) for every start tag; comments are skipped.
template <class Fn>
static void each_tag(const std::string& xml, Fn fn) {
    size_t pos = 0;
    while ((pos = xml.find('<', pos)) != std::string::npos) {
        if (xml.compare(pos, 4, "<!--") == 0) {
            size_t end = xml.find("-->", pos);
            if (end == std::string::npos) return;
            pos = end + 3;
            continue;
        }
        size_t end = xml.find('>', pos);
        if (end == std::string::npos) return;
        size_t n = pos + 1;
        while (n < end && (std::isalnum(static_cast<unsigned char>(xml[n])) || xml[n] == '_')) ++n;
        if (n > pos + 1) fn(xml.substr(pos + 1, n - pos - 1), xml.substr(pos, end - pos + 1), end + 1);
        pos = end + 1;
    }
}

bool parse_sql_address(const std::string& ip, std::string& host, int& port) {
    std::string s = trim(ip);
    std::string l = lower(s);
    if (l.compare(0, 4, "tcp:") == 0) s = s.substr(4);
    else if (l.compare(0, 3, "np:") == 0 || l.compare(0, 4, "lpc:") == 0 || s.find('\\') != std::string::npos) return false;
    size_t comma = s.find(',');
    host = trim(s.substr(0, comma));
    port = 0;
    if (host.empty()) return false;
    if (comma != std::string::npos && !to_int(trim(s.substr(comma + 1)), 1, 65535, port)) return false;
    return true;
}

std::vector<DbEntry> parse_db_entries(const std::string& xml) {
    std::vector<DbEntry> out;
    each_tag(xml, [&](const std::string& name, const std::string& tag, size_t) {
        DbEntry e;
        if (!xml_attr(tag, "ip", e.ip) || !xml_attr(tag, "dbName", e.db)) return;
        e.tag = name;
        xml_attr(tag, "account", e.account);
        xml_attr(tag, "password", e.password);
        if (!parse_sql_address(e.ip, e.host, e.port)) {
            e.host.clear();
            e.port = 0;
        }
        out.push_back(e);
    });
    return out;
}

static int tag_port(const std::string& xml, const char* wanted) {
    int port = 0;
    each_tag(xml, [&](const std::string& name, const std::string& tag, size_t) {
        std::string v;
        if (port == 0 && name == wanted && xml_attr(tag, "port", v)) to_int(trim(v), 1, 65535, port);
    });
    return port;
}

int parse_host_port(const std::string& xml) { return tag_port(xml, "host"); }
int parse_center_port(const std::string& xml) { return tag_port(xml, "center"); }

ServerPorts parse_server_ports(const std::string& xml) {
    // <messenger><port>N</port></messenger> etc.; the channel's own <port> is a direct child of <channel>.
    ServerPorts p;
    std::vector<std::string> stack;
    size_t pos = 0;
    while ((pos = xml.find('<', pos)) != std::string::npos) {
        size_t end = xml.find('>', pos);
        if (end == std::string::npos) break;
        std::string inner = xml.substr(pos + 1, end - pos - 1);
        pos = end + 1;
        if (inner.empty() || inner[0] == '?' || inner[0] == '!') continue;
        if (inner[0] == '/') {
            if (!stack.empty()) stack.pop_back();
            continue;
        }
        size_t n = 0;
        while (n < inner.size() && (std::isalnum(static_cast<unsigned char>(inner[n])) || inner[n] == '_')) ++n;
        std::string name = inner.substr(0, n);
        bool self_closing = inner.back() == '/';
        if (name == "port" && !stack.empty() && !self_closing) {
            size_t close = xml.find('<', pos);
            int v = 0;
            if (close != std::string::npos && to_int(trim(xml.substr(pos, close - pos)), 1, 65535, v)) {
                const std::string& parent = stack.back();
                int* dst = parent == "channel" ? &p.game : parent == "traffic" ? &p.traffic : parent == "chat" ? &p.chat :
                           parent == "messenger" ? &p.messenger : parent == "race" ? &p.race :
                           parent == "auction" ? &p.auction : nullptr;
                if (dst && *dst == 0) *dst = v;
            }
        }
        if (!self_closing) stack.push_back(name);
    }
    return p;
}

}  // namespace rc
