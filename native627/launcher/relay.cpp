#include "relay.h"

#include <ws2tcpip.h>

#include <cstdio>
#include <vector>

namespace rc {

namespace {

const DWORD kPipeOpenWaitMs = 4000;  // local-sql-relay.py: wait_for(create_pipe_connection, 4)
const int kChunk = 16384;            // the python relay reads 16384 at a time; the size does not matter for the result

struct WsaInit {
    WsaInit() {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
    }
};

// Overlapped handle: a reader and a writer thread use the pipe at the same time. On a synchronous handle the blocked
// ReadFile would hold the file lock and the write of the other direction would never start.
HANDLE open_pipe(const std::wstring& path, DWORD& error) {
    ULONGLONG deadline = GetTickCount64() + kPipeOpenWaitMs;
    for (;;) {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED,
                               nullptr);
        if (h != INVALID_HANDLE_VALUE) return h;
        error = GetLastError();
        if (error != ERROR_PIPE_BUSY) return INVALID_HANDLE_VALUE;
        ULONGLONG now = GetTickCount64();
        if (now >= deadline || !WaitNamedPipeW(path.c_str(), static_cast<DWORD>(deadline - now))) {
            error = ERROR_PIPE_BUSY;
            return INVALID_HANDLE_VALUE;
        }
    }
}

// Reads at least one byte. 0 = end / error (error holds the reason, 0 for a normal end). When `stop` is set the read
// is not started, or a pending one is cancelled by this thread (no race with the thread that sets the event).
DWORD pipe_read(HANDLE pipe, HANDLE event, HANDLE stop, char* buf, DWORD size, DWORD& error) {
    OVERLAPPED ov = {};
    ov.hEvent = event;
    DWORD got = 0;
    error = 0;
    if (WaitForSingleObject(stop, 0) == WAIT_OBJECT_0) return 0;
    if (!ReadFile(pipe, buf, size, &got, &ov)) {
        DWORD e = GetLastError();
        if (e == ERROR_IO_PENDING) {
            HANDLE both[2] = {event, stop};
            if (WaitForMultipleObjects(2, both, FALSE, INFINITE) != WAIT_OBJECT_0) CancelIoEx(pipe, &ov);
            if (!GetOverlappedResult(pipe, &ov, &got, TRUE)) e = GetLastError();
            else e = 0;
        }
        if (e != 0 && e != ERROR_MORE_DATA) {
            if (e != ERROR_BROKEN_PIPE && e != ERROR_OPERATION_ABORTED && e != ERROR_PIPE_NOT_CONNECTED && e != ERROR_HANDLE_EOF)
                error = e;
            return 0;
        }
    }
    return got;
}

bool pipe_write(HANDLE pipe, HANDLE event, const char* buf, DWORD size, DWORD& error) {
    DWORD done = 0;
    while (done < size) {
        OVERLAPPED ov = {};
        ov.hEvent = event;
        DWORD wrote = 0;
        if (!WriteFile(pipe, buf + done, size - done, &wrote, &ov)) {
            DWORD e = GetLastError();
            if (e != ERROR_IO_PENDING || !GetOverlappedResult(pipe, &ov, &wrote, TRUE)) {
                error = e == ERROR_IO_PENDING ? GetLastError() : e;
                return false;
            }
        }
        done += wrote;
    }
    return true;
}

bool sock_write(SOCKET s, const char* buf, int size) {
    int done = 0;
    while (done < size) {
        int n = send(s, buf + done, size - done, 0);
        if (n <= 0) return false;
        done += n;
    }
    return true;
}

// Ends a blocking recv on the socket from another thread. shutdown() alone does not wake a recv that is already
// waiting; CancelIoEx alone would miss one that starts a moment later. After shutdown a new recv fails at once.
void end_socket(SOCKET s) {
    shutdown(s, SD_BOTH);
    CancelIoEx(reinterpret_cast<HANDLE>(s), nullptr);
}

}  // namespace

bool pipe_path_from_np(const std::string& np, std::wstring& path) {
    std::string s = np;
    if (s.size() >= 3 && (s[0] == 'n' || s[0] == 'N') && (s[1] == 'p' || s[1] == 'P') && s[2] == ':') s = s.substr(3);
    const char prefix[] = "\\\\.\\pipe\\";
    if (s.compare(0, sizeof prefix - 1, prefix) != 0 || s.size() <= sizeof prefix - 1) return false;
    path.assign(s.begin(), s.end());  // pipe names from LocalDB are ASCII
    for (char c : s)
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) return false;
    return true;
}

bool Relay::start(const std::string& listen_ip, uint16_t port, const std::wstring& pipe, std::string& error) {
    static WsaInit wsa;
    stop();
    stopping_ = false;
    accept_dead_ = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pipe_ = pipe;
    }
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, listen_ip.c_str(), &addr.sin_addr) != 1) {
        error = "bad listen address " + listen_ip;
        return false;
    }
    // Not inheritable: the server processes must not get a copy of the listening socket.
    SOCKET s = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
    if (s == INVALID_SOCKET) {
        error = "socket: " + std::to_string(WSAGetLastError());
        return false;
    }
    BOOL exclusive = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(s, SOMAXCONN) != 0) {
        error = "bind/listen " + listen_ip + ":" + std::to_string(port) + ": WSA " + std::to_string(WSAGetLastError());
        closesocket(s);
        return false;
    }
    sockaddr_in bound = {};
    int len = sizeof bound;
    getsockname(s, reinterpret_cast<sockaddr*>(&bound), &len);
    port_ = ntohs(bound.sin_port);
    listener_ = s;
    accept_thread_ = std::thread(&Relay::accept_loop, this);
    return true;
}

void Relay::set_pipe(const std::wstring& pipe) {
    std::lock_guard<std::mutex> lock(mutex_);
    pipe_ = pipe;
}

void Relay::stop() {
    stopping_ = true;
    if (listener_ != INVALID_SOCKET) {
        closesocket(listener_);  // wakes accept()
        if (accept_thread_.joinable()) accept_thread_.join();
        listener_ = INVALID_SOCKET;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (SOCKET c : clients_) end_socket(c);  // each session closes its own socket and pipe
    }
    for (int i = 0; i < 100 && active.load() > 0; ++i) Sleep(50);
}

void Relay::accept_loop() {
    for (;;) {
        SOCKET c = accept(listener_, nullptr, nullptr);
        if (c == INVALID_SOCKET) {
            if (stopping_) break;
            int e = WSAGetLastError();
            if (e == WSAECONNRESET || e == WSAEINTR) continue;
            if (log_) log_("relay: accept failed, WSA " + std::to_string(e));
            break;
        }
        SetHandleInformation(reinterpret_cast<HANDLE>(c), HANDLE_FLAG_INHERIT, 0);
        BOOL nodelay = TRUE;
        setsockopt(c, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof nodelay);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            clients_.insert(c);
        }
        ++active;
        ++sessions;
        std::thread(&Relay::session, this, c).detach();
    }
    if (!stopping_) accept_dead_ = true;
}

void Relay::session(SOCKET client) {
    std::wstring path;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        path = pipe_;
    }
    uint64_t up = 0, down = 0;
    DWORD pipe_error = 0, read_error = 0, write_error = 0;
    HANDLE pipe = open_pipe(path, pipe_error);
    if (pipe != INVALID_HANDLE_VALUE) {
        HANDLE read_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE write_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE up_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        // client -> pipe on a second thread, pipe -> client here. When either direction ends the other is cancelled
        // (the python relay: asyncio.wait(FIRST_COMPLETED), then cancel + close both).
        std::thread upstream([&] {
            std::vector<char> buf(kChunk);
            for (;;) {
                int n = recv(client, buf.data(), kChunk, 0);
                if (n <= 0) break;
                if (!pipe_write(pipe, write_event, buf.data(), static_cast<DWORD>(n), write_error)) break;
                up += static_cast<uint64_t>(n);
                to_pipe += static_cast<uint64_t>(n);
            }
            SetEvent(up_done);  // ends the pipe read of the other direction
        });
        std::vector<char> buf(kChunk);
        for (;;) {
            DWORD n = pipe_read(pipe, read_event, up_done, buf.data(), kChunk, read_error);
            if (n == 0) break;
            if (!sock_write(client, buf.data(), static_cast<int>(n))) break;
            down += n;
            from_pipe += n;
        }
        end_socket(client);  // ends the recv of the other direction
        CancelIoEx(pipe, nullptr);  // and a pipe write that is still waiting
        upstream.join();
        CloseHandle(pipe);
        CloseHandle(read_event);
        CloseHandle(write_event);
        CloseHandle(up_done);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        clients_.erase(client);
    }
    closesocket(client);
    bool failed = pipe == INVALID_HANDLE_VALUE || read_error != 0 || (write_error != 0 && write_error != ERROR_OPERATION_ABORTED);
    if (failed) ++failures;
    if (log_) {
        char line[200];
        std::snprintf(line, sizeof line, "relay: session closed, to_sql=%llu from_sql=%llu%s", up, down,
                      pipe == INVALID_HANDLE_VALUE ? " (pipe open failed" : failed ? " (error" : "");
        std::string text = line;
        if (pipe == INVALID_HANDLE_VALUE) text += ", Win32 " + std::to_string(pipe_error) + ")";
        else if (failed) text += ", read " + std::to_string(read_error) + " write " + std::to_string(write_error) + ")";
        log_(text);
    }
    --active;
}

}  // namespace rc
