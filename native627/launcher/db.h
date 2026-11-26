// rc627server launcher - ODBC (the driver that ships with Windows) and LocalDB instance control.
#pragma once
#include <string>
#include <vector>

namespace rc {

class Db {
public:
    Db() = default;
    ~Db() { close(); }
    Db(const Db&) = delete;
    Db& operator=(const Db&) = delete;

    bool open(const std::wstring& connection_string, int login_timeout_s, std::string& error);
    // Runs one batch. params are bound as nvarchar in order of the '?' markers. rows = the first result set that has
    // columns (NULL -> empty string).
    bool query(const std::wstring& sql, const std::vector<std::wstring>& params, std::vector<std::vector<std::wstring>>& rows,
               std::string& error);
    void close();

private:
    void* env_ = nullptr;
    void* dbc_ = nullptr;
};

// Connection strings. A value is wrapped in {} with } doubled.
std::wstring conn_trusted(const std::string& driver, const std::string& server, const std::string& database);
std::wstring conn_sql(const std::string& driver, const std::string& server, const std::string& database,
                      const std::string& user, const std::string& password);

// LocalDB through sqllocaldb.exe. pipe = "np:\\.\pipe\LOCALDB#XXXXXXXX\tsql\query", empty when the instance is stopped.
// False when sqllocaldb cannot be run or the instance does not exist (error says which).
bool localdb_info(const std::string& instance, std::string& pipe, std::string& error);
bool localdb_start(const std::string& instance, std::string& pipe, std::string& error);
// Finds the "np:\\.\pipe\...\tsql\query" token in the (localised) output of `sqllocaldb info`.
std::string find_pipe_token(const std::string& sqllocaldb_output);

}  // namespace rc
