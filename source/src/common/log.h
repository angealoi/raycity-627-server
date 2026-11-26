// rc627 common: thread-safe UTF-8 line log in <exe dir>\log\rc627_<module>.log
#pragma once
#include <cstdarg>

namespace rc627 {

// Opens (appends to) <exe dir>\log\rc627_<module>.log. Safe to call more than once; returns false if the file
// could not be opened (later log_printf calls then do nothing).
bool log_init(const char* module);

// printf-style; the format and %s arguments are UTF-8. One line per call, prefixed with a timestamp, pid, tid.
void log_printf(const char* fmt, ...);
void log_vprintf(const char* fmt, va_list ap);

// Appends a UTF-16 string, converted to UTF-8, to a line as "label=<text>".
void log_wide(const char* label, const wchar_t* text);

// Host EXE location. exe_dir() ends with a backslash. Valid after the first call of either function.
const wchar_t* exe_path();
const wchar_t* exe_dir();

// Closes the log file (tests only).
void log_close();

}  // namespace rc627
