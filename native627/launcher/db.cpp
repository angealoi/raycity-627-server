#include "db.h"

#include "util.h"

#include <sql.h>
#include <sqlext.h>

#pragma comment(lib, "odbc32.lib")

namespace rc {

static std::string diag(SQLSMALLINT type, SQLHANDLE handle) {
    std::string out;
    for (SQLSMALLINT i = 1; i <= 4; ++i) {
        SQLWCHAR state[6] = {}, text[1024] = {};
        SQLINTEGER native = 0;
        SQLSMALLINT len = 0;
        if (!SQL_SUCCEEDED(SQLGetDiagRecW(type, handle, i, state, &native, text, 1024, &len))) break;
        if (!out.empty()) out += " / ";
        out += narrow(std::wstring(reinterpret_cast<const wchar_t*>(state))) + " " +
               narrow(std::wstring(reinterpret_cast<const wchar_t*>(text)));
    }
    return out.empty() ? std::string("ODBC error without a diagnostic record") : out;
}

bool Db::open(const std::wstring& cs, int timeout, std::string& error) {
    close();
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env_))) {
        error = "SQLAllocHandle(ENV) failed";
        env_ = nullptr;
        return false;
    }
    SQLSetEnvAttr(env_, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0);
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, env_, &dbc_))) {
        error = diag(SQL_HANDLE_ENV, env_);
        dbc_ = nullptr;
        close();
        return false;
    }
    SQLSetConnectAttrW(dbc_, SQL_ATTR_LOGIN_TIMEOUT, reinterpret_cast<SQLPOINTER>(static_cast<SQLULEN>(timeout)), 0);
    SQLWCHAR out[1024];
    SQLSMALLINT out_len = 0;
    std::wstring copy = cs;
    SQLRETURN r = SQLDriverConnectW(dbc_, nullptr, reinterpret_cast<SQLWCHAR*>(&copy[0]), SQL_NTS, out, 1024, &out_len,
                                    SQL_DRIVER_NOPROMPT);
    if (!SQL_SUCCEEDED(r)) {
        error = diag(SQL_HANDLE_DBC, dbc_);
        SQLFreeHandle(SQL_HANDLE_DBC, dbc_);
        dbc_ = nullptr;
        close();
        return false;
    }
    return true;
}

void Db::close() {
    if (dbc_) {
        SQLDisconnect(dbc_);
        SQLFreeHandle(SQL_HANDLE_DBC, dbc_);
        dbc_ = nullptr;
    }
    if (env_) {
        SQLFreeHandle(SQL_HANDLE_ENV, env_);
        env_ = nullptr;
    }
}

bool Db::query(const std::wstring& sql, const std::vector<std::wstring>& params, std::vector<std::vector<std::wstring>>& rows,
               std::string& error) {
    rows.clear();
    if (!dbc_) {
        error = "not connected";
        return false;
    }
    SQLHSTMT st = nullptr;
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, dbc_, &st))) {
        error = diag(SQL_HANDLE_DBC, dbc_);
        return false;
    }
    SQLSetStmtAttrW(st, SQL_ATTR_QUERY_TIMEOUT, reinterpret_cast<SQLPOINTER>(static_cast<SQLULEN>(30)), 0);
    std::vector<SQLLEN> lens(params.size());
    bool ok = true;
    for (size_t i = 0; ok && i < params.size(); ++i) {
        lens[i] = static_cast<SQLLEN>(params[i].size() * sizeof(wchar_t));
        SQLULEN column = params[i].empty() ? 1 : params[i].size();
        ok = SQL_SUCCEEDED(SQLBindParameter(st, static_cast<SQLUSMALLINT>(i + 1), SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WVARCHAR, column, 0,
                                            const_cast<wchar_t*>(params[i].c_str()), lens[i], &lens[i]));
    }
    SQLRETURN r = SQL_SUCCESS;
    if (ok) {
        std::wstring copy = sql;
        r = SQLExecDirectW(st, reinterpret_cast<SQLWCHAR*>(&copy[0]), SQL_NTS);
        ok = SQL_SUCCEEDED(r) || r == SQL_NO_DATA;
    }
    if (!ok) {
        error = diag(SQL_HANDLE_STMT, st);
        SQLFreeHandle(SQL_HANDLE_STMT, st);
        return false;
    }
    bool have_rows = false;
    while (r != SQL_NO_DATA) {
        SQLSMALLINT cols = 0;
        SQLNumResultCols(st, &cols);
        if (cols > 0 && !have_rows) {
            have_rows = true;
            while (SQL_SUCCEEDED(SQLFetch(st))) {
                std::vector<std::wstring> row;
                for (SQLSMALLINT c = 1; c <= cols; ++c) {
                    std::wstring value;
                    for (;;) {
                        wchar_t buf[2048];
                        SQLLEN ind = 0;
                        SQLRETURN g = SQLGetData(st, static_cast<SQLUSMALLINT>(c), SQL_C_WCHAR, buf, sizeof buf, &ind);
                        if (!SQL_SUCCEEDED(g) || ind == SQL_NULL_DATA) break;
                        value += buf;
                        if (g != SQL_SUCCESS_WITH_INFO) break;  // SUCCESS_WITH_INFO = truncated, more to read
                    }
                    row.push_back(value);
                }
                rows.push_back(row);
            }
        }
        r = SQLMoreResults(st);
        if (!SQL_SUCCEEDED(r) && r != SQL_NO_DATA) {
            error = diag(SQL_HANDLE_STMT, st);
            SQLFreeHandle(SQL_HANDLE_STMT, st);
            return false;
        }
    }
    SQLFreeHandle(SQL_HANDLE_STMT, st);
    return true;
}

static std::wstring braced(const std::string& v) {
    std::string out = "{";
    for (char c : v) {
        out.push_back(c);
        if (c == '}') out.push_back('}');
    }
    return widen(out + "}");
}

std::wstring conn_trusted(const std::string& driver, const std::string& server, const std::string& database) {
    return L"Driver={" + widen(driver) + L"};Server=" + widen(server) + L";Database=" + widen(database) +
           L";Trusted_Connection=Yes;APP=rc627server;";
}

std::wstring conn_sql(const std::string& driver, const std::string& server, const std::string& database,
                      const std::string& user, const std::string& password) {
    return L"Driver={" + widen(driver) + L"};Server=" + widen(server) + L";Database=" + widen(database) + L";UID=" +
           braced(user) + L";PWD=" + braced(password) + L";APP=rc627server;";
}

std::string find_pipe_token(const std::string& text) {
    size_t pos = text.find("np:\\\\.\\pipe\\");
    if (pos == std::string::npos) return std::string();
    size_t end = pos;
    while (end < text.size() && static_cast<unsigned char>(text[end]) > 0x20 && static_cast<unsigned char>(text[end]) < 0x7F) ++end;
    return text.substr(pos, end - pos);
}

static bool run_sqllocaldb(const std::string& verb, const std::string& instance, std::string& output, std::string& error) {
    int code = run_capture(widen("sqllocaldb.exe " + verb + " \"" + instance + "\""), output, 60000);
    if (code == -1) {
        error = "sqllocaldb.exe 를 실행할 수 없습니다(SQL Server LocalDB 미설치 또는 PATH 에 없음)";
        return false;
    }
    if (code != 0) {
        error = "sqllocaldb " + verb + " " + instance + " 실패(종료 코드 " + std::to_string(code) +
                "): 인스턴스가 없거나 시작할 수 없습니다";
        return false;
    }
    return true;
}

bool localdb_info(const std::string& instance, std::string& pipe, std::string& error) {
    std::string output;
    if (!run_sqllocaldb("info", instance, output, error)) return false;
    pipe = find_pipe_token(output);
    return true;
}

bool localdb_start(const std::string& instance, std::string& pipe, std::string& error) {
    std::string output;
    if (!run_sqllocaldb("start", instance, output, error)) return false;
    return localdb_info(instance, pipe, error) && !pipe.empty();
}

}  // namespace rc
