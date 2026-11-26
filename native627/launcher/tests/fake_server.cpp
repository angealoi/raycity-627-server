// Stand-in for a server EXE, used only by tests\e2e_fake.ps1 to drive rc627server.exe without the real servers.
// It imports rc627fk.dll (so the launcher's "patched EXE + DLL" check has something to look at) and reads fake.txt in
// its current directory:
//   ports=32080,32081     listen on these ports (0.0.0.0)
//   delay_ms=500          wait before listening
//   first_packet=1        send 10 00 00 00 0B 05 1A 22 to every connection (what the launcher expects of GameServer)
//   exit_after_ms=6000    end by itself after this long (0 = never)
//   exit_code=0x627       with this exit code
//   log_line=text         last line written to log\rc627_gs.log before it ends
#include <winsock2.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

extern "C" __declspec(dllimport) int rc627_anchor();

static std::string value(const std::string& text, const char* key, const char* def) {
    std::string k = std::string(key) + "=";
    size_t pos = text.find(k);
    while (pos != std::string::npos && pos != 0 && text[pos - 1] != '\n') pos = text.find(k, pos + 1);
    if (pos == std::string::npos) return def;
    size_t end = text.find_first_of("\r\n", pos);
    return text.substr(pos + k.size(), end == std::string::npos ? std::string::npos : end - pos - k.size());
}

static DWORD WINAPI serve(LPVOID param) {
    SOCKET listener = reinterpret_cast<SOCKET>(param);
    static const char first[] = {0x10, 0, 0, 0, 0x0B, 0x05, 0x1A, 0x22};
    for (;;) {
        SOCKET c = accept(listener, nullptr, nullptr);
        if (c == INVALID_SOCKET) return 0;
        send(c, first, sizeof first, 0);
        Sleep(100);
        closesocket(c);
    }
}

int main() {
    rc627_anchor();
    std::string text;
    if (FILE* f = std::fopen("fake.txt", "rb")) {
        char buf[2048];
        size_t n = std::fread(buf, 1, sizeof buf, f);
        text.assign(buf, n);
        std::fclose(f);
    }
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    std::printf("fake server, cwd=%ls\n", cwd);
    std::fflush(stdout);
    Sleep(static_cast<DWORD>(std::strtoul(value(text, "delay_ms", "0").c_str(), nullptr, 0)));
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    bool first_packet = value(text, "first_packet", "0") == "1";
    std::string ports = value(text, "ports", "");
    for (size_t pos = 0; pos < ports.size();) {
        size_t end = ports.find(',', pos);
        if (end == std::string::npos) end = ports.size();
        int port = std::atoi(ports.substr(pos, end - pos).c_str());
        pos = end + 1;
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<u_short>(port));
        if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(s, 8) != 0) {
            std::fprintf(stderr, "fake server: cannot listen on %d\n", port);
            return 9;
        }
        if (first_packet) CreateThread(nullptr, 0, serve, reinterpret_cast<LPVOID>(s), 0, nullptr);
    }
    DWORD exit_after = std::strtoul(value(text, "exit_after_ms", "0").c_str(), nullptr, 0);
    if (exit_after == 0) Sleep(INFINITE);
    Sleep(exit_after);
    CreateDirectoryW(L"log", nullptr);
    if (FILE* f = std::fopen("log\\rc627_gs.log", "ab")) {
        std::fprintf(f, "2026-11-25 00:00:00.000 %s\r\n", value(text, "log_line", "fake: ending").c_str());
        std::fclose(f);
    }
    std::fprintf(stderr, "fake server: ending as configured\n");
    std::fflush(stderr);
    ExitProcess(std::strtoul(value(text, "exit_code", "0").c_str(), nullptr, 0));
}
