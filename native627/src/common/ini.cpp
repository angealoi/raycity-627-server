#include "ini.h"

#include <windows.h>

#include <cwchar>

#include "log.h"

namespace rc627 {
namespace {
const wchar_t* ini_path() {
    static wchar_t path[MAX_PATH * 2];
    if (!path[0]) swprintf_s(path, L"%src627.ini", exe_dir());
    return path;
}
}  // namespace

bool ini_exists() { return GetFileAttributesW(ini_path()) != INVALID_FILE_ATTRIBUTES; }

size_t ini_string(const wchar_t* section, const wchar_t* key, const wchar_t* def, wchar_t* out, size_t cap) {
    if (!cap) return 0;
    return GetPrivateProfileStringW(section, key, def, out, (DWORD)cap, ini_path());
}

int ini_int(const wchar_t* section, const wchar_t* key, int def) {
    wchar_t buf[64];
    ini_string(section, key, L"", buf, 64);
    if (!buf[0]) return def;
    wchar_t* end = nullptr;
    long v = wcstol(buf, &end, 0);
    if (end == buf) return def;
    return (int)v;
}

bool ini_feature(const wchar_t* name, bool def) {
    wchar_t buf[32];
    ini_string(L"features", name, L"", buf, 32);
    if (!buf[0]) return def;
    if (!_wcsicmp(buf, L"1") || !_wcsicmp(buf, L"true") || !_wcsicmp(buf, L"on") || !_wcsicmp(buf, L"yes")) return true;
    if (!_wcsicmp(buf, L"0") || !_wcsicmp(buf, L"false") || !_wcsicmp(buf, L"off") || !_wcsicmp(buf, L"no")) return false;
    log_printf("ini: [features] %ls has unrecognised value '%ls', using default %d", name, buf, def ? 1 : 0);
    return def;
}

}  // namespace rc627
