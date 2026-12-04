#pragma once
// One TCP connection between two copies of the game (LAN, Radmin VPN, ZeroTier...). Messages are JSON objects, one per
// line. Everything is non-blocking: call poll() every frame. Kept free of windows.h so it can live next to raylib.
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cw {

inline constexpr std::uint16_t kDefaultPort = 47777;

class NetPeer {
public:
    enum class State { Idle, Listening, Connecting, Connected, Failed, Closed };

    NetPeer();
    ~NetPeer();
    NetPeer(const NetPeer&) = delete;
    NetPeer& operator=(const NetPeer&) = delete;

    // Host: opens a listener. Accepted connections have independent queues and sockets.
    bool host(std::uint16_t port, const std::string& bindAddress = "0.0.0.0");
    std::unique_ptr<NetPeer> acceptGuest();
    // Client: starts connecting to the host's IP (IPv4, as shown by Radmin/ZeroTier).
    bool join(const std::string& ip, std::uint16_t port);

    void poll();
    void send(const std::string& line); // one message (no newline inside)
    std::optional<std::string> receive();
    void close();

    State state() const { return state_; }
    const std::string& error() const { return error_; }
    std::string remoteAddress() const { return remote_; }
    std::string trace() const; // last network events (diagnostics)

    // IPv4 addresses of this computer with the adapter name (to tell the friend which one to type).
    static std::vector<std::pair<std::string, std::string>> localAddresses();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    State state_ = State::Idle;
    std::string error_;
    std::string remote_;
    std::string inbox_;
    std::string outbox_;
    std::deque<std::string> lines_;
    double connectStarted_ = 0;
    std::deque<std::string> trace_;
    void note(const std::string& what);
    void fail(const std::string& what);
};

} // namespace cw
