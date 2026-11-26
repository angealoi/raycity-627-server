#include "util.h"

#include <bcrypt.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <ws2tcpip.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "bcrypt.lib")

namespace rc {

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

std::string sfmt(const char* format, ...) {
    char buf[2048];
    va_list args;
    va_start(args, format);
    int n = std::vsnprintf(buf, sizeof buf, format, args);
    va_end(args);
    if (n < 0) return std::string();
    return std::string(buf, static_cast<size_t>(n) < sizeof buf ? static_cast<size_t>(n) : sizeof buf - 1);
}

bool read_file(const std::wstring& path, std::string& bytes, size_t max_bytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    bool ok = GetFileSizeEx(h, &size) && static_cast<unsigned long long>(size.QuadPart) <= max_bytes;
    if (ok) {
        bytes.resize(static_cast<size_t>(size.QuadPart));
        size_t done = 0;
        while (ok && done < bytes.size()) {
            DWORD got = 0;
            ok = ReadFile(h, &bytes[done], static_cast<DWORD>(bytes.size() - done), &got, nullptr) && got != 0;
            done += got;
        }
    }
    CloseHandle(h);
    return ok;
}

static std::string from_utf16le(const char* data, size_t bytes) {
    std::wstring w(bytes / 2, L'\0');
    if (!w.empty()) std::memcpy(&w[0], data, w.size() * 2);
    return narrow(w);
}

std::string decode_text(const std::string& b) {
    if (b.size() >= 2 && static_cast<unsigned char>(b[0]) == 0xFF && static_cast<unsigned char>(b[1]) == 0xFE)
        return from_utf16le(b.data() + 2, b.size() - 2);
    size_t skip = (b.size() >= 3 && static_cast<unsigned char>(b[0]) == 0xEF && static_cast<unsigned char>(b[1]) == 0xBB &&
                   static_cast<unsigned char>(b[2]) == 0xBF) ? 3 : 0;
    if (b.size() == skip) return std::string();
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b.data() + skip, static_cast<int>(b.size() - skip), nullptr, 0);
    if (n > 0) return b.substr(skip);
    n = MultiByteToWideChar(CP_ACP, 0, b.data(), static_cast<int>(b.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_ACP, 0, b.data(), static_cast<int>(b.size()), &w[0], n);
    return narrow(w);
}

std::string last_line_of_file(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return std::string();
    std::string text;
    LARGE_INTEGER size;
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0) {
        unsigned char bom[2] = {0, 0};
        DWORD got = 0;
        ReadFile(h, bom, 2, &got, nullptr);
        bool utf16 = got == 2 && bom[0] == 0xFF && bom[1] == 0xFE;
        LONGLONG tail = size.QuadPart > 8192 ? 8192 : size.QuadPart;
        LARGE_INTEGER pos;
        pos.QuadPart = size.QuadPart - tail;
        if (utf16 && (pos.QuadPart & 1)) ++pos.QuadPart;
        if (utf16 && pos.QuadPart < 2) pos.QuadPart = 2;
        SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
        std::string bytes(static_cast<size_t>(size.QuadPart - pos.QuadPart), '\0');
        got = 0;
        if (!bytes.empty()) ReadFile(h, &bytes[0], static_cast<DWORD>(bytes.size()), &got, nullptr);
        bytes.resize(got);
        if (utf16) text = from_utf16le(bytes.data(), bytes.size());
        else {
            // do not start inside a UTF-8 sequence
            size_t start = 0;
            if (pos.QuadPart > 0)
                while (start < bytes.size() && (static_cast<unsigned char>(bytes[start]) & 0xC0) == 0x80) ++start;
            text = decode_text(bytes.substr(start));
        }
    }
    CloseHandle(h);
    size_t end = text.size();
    while (end > 0) {
        size_t begin = text.find_last_of('\n', end - 1);
        begin = begin == std::string::npos ? 0 : begin + 1;
        std::string line = text.substr(begin, end - begin);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t' || line.back() == '\0'))
            line.pop_back();
        if (!line.empty()) return line.size() > 400 ? line.substr(0, 400) + "..." : line;
        if (begin == 0) break;
        end = begin - 1;
    }
    return std::string();
}

std::wstring newest_file(const std::wstring& dir, const std::wstring& pattern) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(join_path(dir, pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return std::wstring();
    std::wstring best;
    FILETIME best_time = {};
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (best.empty() || CompareFileTime(&fd.ftLastWriteTime, &best_time) > 0) {
            best = fd.cFileName;
            best_time = fd.ftLastWriteTime;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best.empty() ? best : join_path(dir, best);
}

std::wstring join_path(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (b.size() >= 2 && (b[1] == L':' || (b[0] == L'\\' && b[1] == L'\\'))) return b;
    wchar_t last = a.back();
    return (last == L'\\' || last == L'/') ? a + b : a + L"\\" + b;
}

std::wstring dir_of(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : path.substr(0, slash);
}

std::wstring full_path(const std::wstring& path) {
    wchar_t buf[1024];
    DWORD n = GetFullPathNameW(path.c_str(), 1024, buf, nullptr);
    return n > 0 && n < 1024 ? std::wstring(buf, n) : path;
}

bool file_exists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool dir_exists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// ---- output ----

static std::mutex g_out_mutex;
static HANDLE g_log = INVALID_HANDLE_VALUE;

bool log_open(const std::wstring& path) {
    std::lock_guard<std::mutex> lock(g_out_mutex);
    if (g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
    g_log = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return g_log != INVALID_HANDLE_VALUE;
}

static void write_log_locked(const std::string& line) {
    if (g_log == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::string text = sfmt("%04u-%02u-%02u %02u:%02u:%02u.%03u pid=%lu ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                            t.wSecond, t.wMilliseconds, GetCurrentProcessId()) + line + "\r\n";
    DWORD wrote = 0;
    WriteFile(g_log, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr);
}

void logonly(const std::string& line) {
    std::lock_guard<std::mutex> lock(g_out_mutex);
    write_log_locked(line);
}

void say(const std::string& line) {
    std::lock_guard<std::mutex> lock(g_out_mutex);
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0, wrote = 0;
    if (out && out != INVALID_HANDLE_VALUE) {
        if (GetConsoleMode(out, &mode)) {
            std::wstring w = widen(line) + L"\r\n";
            WriteConsoleW(out, w.data(), static_cast<DWORD>(w.size()), &wrote, nullptr);
        } else {
            std::string s = line + "\r\n";
            WriteFile(out, s.data(), static_cast<DWORD>(s.size()), &wrote, nullptr);
        }
    }
    // a table of several lines becomes several log lines
    size_t pos = 0;
    while (pos <= line.size()) {
        size_t end = line.find('\n', pos);
        if (end == std::string::npos) end = line.size();
        write_log_locked(line.substr(pos, end - pos));
        pos = end + 1;
    }
}

// ---- PE ----

bool pe_imports(const std::wstring& path, std::vector<std::string>& dlls, std::string& error) {
    std::string f;
    if (!read_file(path, f)) {
        error = "cannot read the file";
        return false;
    }
    auto u16 = [&](size_t o) -> uint32_t { return o + 2 <= f.size() ? static_cast<uint8_t>(f[o]) | (static_cast<uint8_t>(f[o + 1]) << 8) : 0; };
    auto u32 = [&](size_t o) -> uint32_t {
        return o + 4 <= f.size() ? u16(o) | (u16(o + 2) << 16) : 0;
    };
    if (f.size() < 0x40 || u16(0) != 0x5A4D) {
        error = "not an executable (MZ)";
        return false;
    }
    size_t nt = u32(0x3C);
    if (nt + 0xF8 > f.size() || u32(nt) != 0x4550) {
        error = "not a PE file";
        return false;
    }
    if (u16(nt + 24) != 0x10B) {
        error = "not a 32-bit (PE32) image";
        return false;
    }
    uint32_t sections = u16(nt + 6), opt_size = u16(nt + 20);
    size_t sec = nt + 24 + opt_size;
    uint32_t import_rva = u32(nt + 24 + 96 + 8);
    auto offset_of = [&](uint32_t rva) -> size_t {
        for (uint32_t i = 0; i < sections; ++i) {
            size_t s = sec + i * 40u;
            uint32_t vsize = u32(s + 8), va = u32(s + 12), rsize = u32(s + 16), raw = u32(s + 20);
            uint32_t span = vsize > rsize ? vsize : rsize;
            if (rva >= va && rva < va + span) return rva - va < rsize ? raw + (rva - va) : static_cast<size_t>(-1);
        }
        return static_cast<size_t>(-1);
    };
    dlls.clear();
    if (import_rva == 0) return true;
    size_t d = offset_of(import_rva);
    if (d == static_cast<size_t>(-1)) {
        error = "import directory outside the file";
        return false;
    }
    for (int i = 0; i < 512; ++i, d += 20) {
        if (d + 20 > f.size()) break;
        uint32_t name_rva = u32(d + 12);
        if (name_rva == 0 && u32(d) == 0 && u32(d + 16) == 0) break;
        size_t n = offset_of(name_rva);
        if (n == static_cast<size_t>(-1)) continue;
        std::string name;
        while (n < f.size() && f[n] != 0 && name.size() < 260) {
            char c = f[n++];
            name.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
        }
        dlls.push_back(name);
    }
    return true;
}

// ---- TCP ----

std::vector<Listener> tcp_listeners() {
    std::vector<Listener> out;
    DWORD size = 0;
    GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0);
    for (int attempt = 0; attempt < 4; ++attempt) {
        std::vector<char> buf(size + 4096);
        size = static_cast<DWORD>(buf.size());
        DWORD r = GetExtendedTcpTable(buf.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0);
        if (r == ERROR_INSUFFICIENT_BUFFER) continue;
        if (r != NO_ERROR) break;
        const MIB_TCPTABLE_OWNER_PID* table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buf.data());
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const MIB_TCPROW_OWNER_PID& row = table->table[i];
            // probe-headless.py: state LISTENING, or state 0 without a peer ("BOUND")
            bool listening = row.dwState == MIB_TCP_STATE_LISTEN || (row.dwState == 0 && row.dwRemoteAddr == 0 && row.dwRemotePort == 0);
            if (listening) out.push_back({row.dwLocalAddr, ntohs(static_cast<u_short>(row.dwLocalPort & 0xFFFF)), row.dwOwningPid});
        }
        break;
    }
    return out;
}

std::string ip_text(uint32_t addr) {
    const unsigned char* b = reinterpret_cast<const unsigned char*>(&addr);
    return sfmt("%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
}

bool port_in_use(int port) {
    static bool wsa = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    (void)wsa;
    SOCKET s = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) return false;
    BOOL exclusive = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    bool used = bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0;
    closesocket(s);
    return used;
}

// ---- processes ----

std::wstring process_image(uint32_t pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return std::wstring();
    wchar_t buf[1024];
    DWORD n = 1024;
    std::wstring path;
    if (QueryFullProcessImageNameW(h, 0, buf, &n)) path.assign(buf, n);
    CloseHandle(h);
    return path;
}

std::vector<uint32_t> processes_running(const std::wstring& exe_full_path) {
    std::vector<uint32_t> out;
    const wchar_t* base = exe_full_path.c_str();
    size_t slash = exe_full_path.find_last_of(L"\\/");
    if (slash != std::wstring::npos) base += slash + 1;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W e;
    e.dwSize = sizeof e;
    if (Process32FirstW(snap, &e)) {
        do {
            if (_wcsicmp(e.szExeFile, base) != 0) continue;
            std::wstring image = process_image(e.th32ProcessID);
            if (!image.empty() && _wcsicmp(image.c_str(), exe_full_path.c_str()) == 0) out.push_back(e.th32ProcessID);
        } while (Process32NextW(snap, &e));
    }
    CloseHandle(snap);
    return out;
}

bool process_alive(uint32_t pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return false;
    bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
}

HANDLE create_kill_on_close_job() {
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (!job) return nullptr;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info)) {
        CloseHandle(job);
        return nullptr;
    }
    return job;
}

static HANDLE open_inheritable(const std::wstring& path, bool write) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    return CreateFileW(path.c_str(), write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       &sa, write ? CREATE_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

// CreateProcess with exactly `handles` inherited (PROC_THREAD_ATTRIBUTE_HANDLE_LIST).
static bool create_process(const std::wstring& app, std::wstring command_line, const wchar_t* cwd, DWORD flags, HANDLE in,
                           HANDLE out, HANDLE err, WORD show, PROCESS_INFORMATION& pi, DWORD& win_error) {
    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.StartupInfo.wShowWindow = show;
    si.StartupInfo.hStdInput = in;
    si.StartupInfo.hStdOutput = out;
    si.StartupInfo.hStdError = err;
    HANDLE list[3];
    DWORD count = 0;
    for (HANDLE h : {in, out, err}) {
        bool seen = h == nullptr || h == INVALID_HANDLE_VALUE;
        for (DWORD i = 0; i < count; ++i) seen = seen || list[i] == h;
        if (!seen) list[count++] = h;
    }
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<char> attr(attr_size);
    LPPROC_THREAD_ATTRIBUTE_LIST al = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr.data());
    bool ok = InitializeProcThreadAttributeList(al, 1, 0, &attr_size) != 0;
    if (ok && count) ok = UpdateProcThreadAttribute(al, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list, count * sizeof(HANDLE), nullptr, nullptr) != 0;
    if (ok) {
        si.lpAttributeList = al;
        std::vector<wchar_t> cl(command_line.begin(), command_line.end());
        cl.push_back(0);
        ok = CreateProcessW(app.empty() ? nullptr : app.c_str(), cl.data(), nullptr, nullptr, count ? TRUE : FALSE,
                            flags | EXTENDED_STARTUPINFO_PRESENT, nullptr, cwd, &si.StartupInfo, &pi) != 0;
    }
    win_error = ok ? 0 : GetLastError();
    if (al) DeleteProcThreadAttributeList(al);
    return ok;
}

bool launch_child(const std::wstring& exe, const std::wstring& stdout_path, const std::wstring& stderr_path, bool show_window,
                  HANDLE job, Child& child, std::string& error) {
    HANDLE in = open_inheritable(L"NUL", false);
    HANDLE out = open_inheritable(stdout_path, true);
    HANDLE err = open_inheritable(stderr_path, true);
    bool ok = false;
    if (in == INVALID_HANDLE_VALUE || out == INVALID_HANDLE_VALUE || err == INVALID_HANDLE_VALUE) {
        error = sfmt("표준 출력 파일을 열 수 없습니다 (Win32 %lu)", GetLastError());
    } else {
        PROCESS_INFORMATION pi = {};
        DWORD e = 0;
        std::wstring cwd = dir_of(exe);
        // probe-headless.py launch(): [path], cwd = the EXE's folder, hidden window, CREATE_NO_WINDOW
        if (!create_process(exe, L"\"" + exe + L"\"", cwd.c_str(), CREATE_NO_WINDOW | CREATE_SUSPENDED, in, out, err,
                            static_cast<WORD>(show_window ? SW_SHOWNOACTIVATE : SW_HIDE), pi, e)) {
            error = sfmt("CreateProcess 실패 (Win32 %lu%s)", e, e == ERROR_ELEVATION_REQUIRED ? ", 관리자 권한 필요" : "");
        } else {
            if (job && !AssignProcessToJobObject(job, pi.hProcess)) {
                error = sfmt("Job Object 에 넣지 못했습니다 (Win32 %lu)", GetLastError());
                TerminateProcess(pi.hProcess, 1);
                CloseHandle(pi.hProcess);
            } else {
                ResumeThread(pi.hThread);
                child.process = pi.hProcess;
                child.pid = pi.dwProcessId;
                ok = true;
            }
            CloseHandle(pi.hThread);
        }
    }
    for (HANDLE h : {in, out, err})
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    return ok;
}

int run_capture(const std::wstring& command_line, std::string& output, uint32_t timeout_ms) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 16)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE in = open_inheritable(L"NUL", false);
    PROCESS_INFORMATION pi = {};
    DWORD e = 0;
    bool ok = create_process(L"", command_line, nullptr, CREATE_NO_WINDOW, in, wr, wr, SW_HIDE, pi, e);
    CloseHandle(wr);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (!ok) {
        CloseHandle(rd);
        return -1;
    }
    output.clear();
    ULONGLONG deadline = GetTickCount64() + timeout_ms;
    char buf[4096];
    for (;;) {
        DWORD avail = 0, got = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;  // writer closed
        if (avail == 0) {
            if (GetTickCount64() > deadline) {
                TerminateProcess(pi.hProcess, 1);
                break;
            }
            Sleep(20);
            continue;
        }
        if (!ReadFile(rd, buf, sizeof buf, &got, nullptr) || got == 0) break;
        output.append(buf, got);
    }
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(rd);
    return static_cast<int>(code);
}

std::string md5_hex(const std::string& bytes) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    unsigned char digest[16];
    std::string out;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_MD5_ALGORITHM, nullptr, 0) != 0) return out;
    if (BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())), static_cast<ULONG>(bytes.size()),
                   digest, sizeof digest) == 0)
        for (unsigned char b : digest) out += sfmt("%02x", b);
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

uint32_t fnv1a(const std::wstring& text) {
    uint32_t h = 2166136261u;
    for (wchar_t c : text) {
        wchar_t l = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
        h = (h ^ static_cast<uint32_t>(l & 0xFF)) * 16777619u;
        h = (h ^ static_cast<uint32_t>(l >> 8)) * 16777619u;
    }
    return h;
}

}  // namespace rc
