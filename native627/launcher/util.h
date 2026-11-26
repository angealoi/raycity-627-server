// rc627server launcher - Win32 helpers: text, files, console + log output, PE imports, processes, TCP table.
#pragma once
#include <winsock2.h>
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace rc {

std::wstring widen(const std::string& utf8);
std::string narrow(const std::wstring& utf16);
std::string sfmt(const char* format, ...);

bool read_file(const std::wstring& path, std::string& bytes, size_t max_bytes = 64u << 20);
// UTF-16LE with BOM, UTF-8 (with or without BOM) or, when the bytes are not valid UTF-8, the ANSI code page -> UTF-8.
std::string decode_text(const std::string& bytes);
// Last non-empty line of a log file (reads the tail only; UTF-16LE files are recognised by their BOM).
std::string last_line_of_file(const std::wstring& path);
// Newest file in dir whose name matches the pattern (e.g. main_*.log); empty when none.
std::wstring newest_file(const std::wstring& dir, const std::wstring& pattern);

std::wstring join_path(const std::wstring& a, const std::wstring& b);
std::wstring dir_of(const std::wstring& path);
std::wstring full_path(const std::wstring& path);
bool file_exists(const std::wstring& path);
bool dir_exists(const std::wstring& path);

// Console (UTF-16 when it is a console, UTF-8 when redirected) and, once log_open() succeeded, the log file with a
// time stamp. logonly() skips the console.
bool log_open(const std::wstring& path);
void say(const std::string& utf8_line);
void logonly(const std::string& utf8_line);

// Lower-case names of the DLLs in the import table of a 32-bit PE file.
bool pe_imports(const std::wstring& path, std::vector<std::string>& dlls, std::string& error);

struct Listener {
    uint32_t addr;   // network byte order
    int port;
    uint32_t pid;
};
// IPv4 sockets that are listening (or bound without a peer, which is how the servers' acceptors show up).
std::vector<Listener> tcp_listeners();
std::string ip_text(uint32_t addr_network_order);
// True when nothing can be bound on 0.0.0.0:port right now.
bool port_in_use(int port);

std::wstring process_image(uint32_t pid);                       // empty when it cannot be read
std::vector<uint32_t> processes_running(const std::wstring& exe_full_path);
bool process_alive(uint32_t pid);

struct Child {
    HANDLE process = nullptr;
    uint32_t pid = 0;
};
// Starts exe with its own folder as the current directory, no arguments, stdout / stderr to the two files, inside
// the job. Only the three standard handles are inherited.
bool launch_child(const std::wstring& exe, const std::wstring& stdout_path, const std::wstring& stderr_path, bool show_window,
                  HANDLE job, Child& child, std::string& error);
HANDLE create_kill_on_close_job();

// Runs a console program, returns its exit code and captured stdout + stderr (raw bytes). -1 when it did not start.
int run_capture(const std::wstring& command_line, std::string& output, uint32_t timeout_ms);

std::string md5_hex(const std::string& bytes);  // lower case; empty on failure
uint32_t fnv1a(const std::wstring& text);

}  // namespace rc
