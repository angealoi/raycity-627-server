#include "log.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace rc627 {
namespace {

wchar_t g_exe_path[MAX_PATH * 2];
wchar_t g_exe_dir[MAX_PATH * 2];
bool g_paths_ready = false;
HANDLE g_file = INVALID_HANDLE_VALUE;
CRITICAL_SECTION g_lock;
volatile LONG g_lock_state = 0;  // 0 = uninitialised, 1 = initialising, 2 = ready

void ensure_lock() {
    if (g_lock_state == 2) return;
    if (InterlockedCompareExchange(&g_lock_state, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        InterlockedExchange(&g_lock_state, 2);
    } else {
        while (g_lock_state != 2) Sleep(0);
    }
}

void ensure_paths() {
    if (g_paths_ready) return;
    DWORD n = GetModuleFileNameW(nullptr, g_exe_path, (DWORD)(sizeof(g_exe_path) / sizeof(wchar_t)));
    if (n == 0 || n >= sizeof(g_exe_path) / sizeof(wchar_t)) g_exe_path[0] = 0;
    wcscpy_s(g_exe_dir, g_exe_path);
    wchar_t* slash = wcsrchr(g_exe_dir, L'\\');
    if (slash) slash[1] = 0; else g_exe_dir[0] = 0;
    g_paths_ready = true;
}

void write_line_locked(const char* text, int len) {
    if (g_file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(g_file, text, (DWORD)len, &written, nullptr);
}

}  // namespace

const wchar_t* exe_path() { ensure_paths(); return g_exe_path; }
const wchar_t* exe_dir() { ensure_paths(); return g_exe_dir; }

bool log_init(const char* module) {
    ensure_lock();
    ensure_paths();
    EnterCriticalSection(&g_lock);
    if (g_file != INVALID_HANDLE_VALUE) { LeaveCriticalSection(&g_lock); return true; }
    wchar_t dir[MAX_PATH * 2];
    swprintf_s(dir, L"%slog", g_exe_dir);
    CreateDirectoryW(dir, nullptr);  // already exists is fine
    wchar_t wmod[64] = {0};
    MultiByteToWideChar(CP_UTF8, 0, module, -1, wmod, 63);
    wchar_t path[MAX_PATH * 2];
    swprintf_s(path, L"%s\\rc627_%s.log", dir, wmod);
    g_file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = g_file != INVALID_HANDLE_VALUE;
    LeaveCriticalSection(&g_lock);
    return ok;
}

void log_vprintf(const char* fmt, va_list ap) {
    if (g_lock_state != 2) return;
    char body[3072];
    int bn = vsnprintf(body, sizeof(body) - 1, fmt, ap);
    if (bn < 0) bn = 0;
    if (bn > (int)sizeof(body) - 2) bn = (int)sizeof(body) - 2;
    // strip trailing newlines so each call is exactly one line
    while (bn > 0 && (body[bn - 1] == '\n' || body[bn - 1] == '\r')) --bn;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[3200];
    int hn = _snprintf_s(line, sizeof(line), _TRUNCATE, "%04d-%02d-%02d %02d:%02d:%02d.%03d pid=%lu tid=%lu ", st.wYear,
                         st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                         GetCurrentProcessId(), GetCurrentThreadId());
    if (hn < 0) hn = 0;
    if (hn + bn + 1 > (int)sizeof(line)) bn = (int)sizeof(line) - hn - 1;
    memcpy(line + hn, body, (size_t)bn);
    line[hn + bn] = '\n';
    EnterCriticalSection(&g_lock);
    write_line_locked(line, hn + bn + 1);
    LeaveCriticalSection(&g_lock);
}

void log_printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    log_vprintf(fmt, ap);
    va_end(ap);
}

void log_wide(const char* label, const wchar_t* text) {
    char utf8[2048];
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, (int)sizeof(utf8) - 1, nullptr, nullptr);
    if (n <= 0) utf8[0] = 0; else utf8[n < (int)sizeof(utf8) ? n : (int)sizeof(utf8) - 1] = 0;
    log_printf("%s=%s", label, utf8);
}

void log_close() {
    if (g_lock_state != 2) return;
    EnterCriticalSection(&g_lock);
    if (g_file != INVALID_HANDLE_VALUE) { CloseHandle(g_file); g_file = INVALID_HANDLE_VALUE; }
    LeaveCriticalSection(&g_lock);
}

}  // namespace rc627
