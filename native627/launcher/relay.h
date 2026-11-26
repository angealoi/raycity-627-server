// rc627server launcher - loopback TCP <-> named pipe byte relay (what local-sql-relay.py does).
// The relay knows nothing about TDS: every byte read on one side is written to the other, in order, until one side
// ends; then both are closed.
#pragma once
#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace rc {

class Relay {
public:
    Relay() = default;
    ~Relay() { stop(); }
    Relay(const Relay&) = delete;
    Relay& operator=(const Relay&) = delete;

    // pipe: \\.\pipe\... (without the "np:" prefix). port 0 = any free port (see port()).
    bool start(const std::string& listen_ip, uint16_t port, const std::wstring& pipe, std::string& error);
    void stop();  // closes the listener and every open connection, waits for the workers
    bool running() const { return listener_ != INVALID_SOCKET && !accept_dead_.load(); }
    uint16_t port() const { return port_; }
    void set_pipe(const std::wstring& pipe);  // after a LocalDB restart the pipe name changes
    void on_event(std::function<void(const std::string&)> fn) { log_ = std::move(fn); }  // one line per closed session

    std::atomic<uint64_t> sessions{0}, to_pipe{0}, from_pipe{0}, failures{0};
    std::atomic<int> active{0};

private:
    void accept_loop();
    void session(SOCKET client);

    SOCKET listener_ = INVALID_SOCKET;
    uint16_t port_ = 0;
    std::wstring pipe_;
    std::mutex mutex_;                 // pipe_, clients_
    std::set<SOCKET> clients_;
    std::thread accept_thread_;
    std::atomic<bool> stopping_{false}, accept_dead_{false};
    std::function<void(const std::string&)> log_;
};

// "np:\\.\pipe\X\tsql\query" -> "\\.\pipe\X\tsql\query"; false when it is not a local pipe path.
bool pipe_path_from_np(const std::string& np, std::wstring& path);

}  // namespace rc
