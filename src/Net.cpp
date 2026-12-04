#include "Net.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>

namespace cw {

namespace {

constexpr std::size_t kMaxLine = 64 * 1024;

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

#ifdef _WIN32
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;

bool startNetwork() {
    static bool ok = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return ok;
}

void closeSocket(SocketHandle s) { closesocket(s); }
void shutdownSocket(SocketHandle s) { shutdown(s, SD_BOTH); }
int lastNetError() { return WSAGetLastError(); }
const char* netErrorTag() { return "wsa "; }

void setNonBlocking(SocketHandle s) {
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
}

void setNoDelay(SocketHandle s) {
    BOOL noDelay = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof noDelay);
}

std::string narrow(const wchar_t* w) {
    if (!w) return "";
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "";
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr);
    return out;
}
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;

bool startNetwork() { return true; }
void closeSocket(SocketHandle s) { ::close(s); }
void shutdownSocket(SocketHandle s) { ::shutdown(s, SHUT_RDWR); }
int lastNetError() { return errno; }
const char* netErrorTag() { return "errno "; }

void setNonBlocking(SocketHandle s) {
    const int flags = ::fcntl(s, F_GETFL, 0);
    if (flags >= 0) ::fcntl(s, F_SETFL, flags | O_NONBLOCK);
}

void setNoDelay(SocketHandle s) {
    int noDelay = 1;
    ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof noDelay);
}
#endif

} // namespace

struct NetPeer::Impl {
    SocketHandle listener = kInvalidSocket;
    SocketHandle conn = kInvalidSocket;
};

NetPeer::NetPeer() : impl_(std::make_unique<Impl>()) { startNetwork(); }

NetPeer::~NetPeer() { close(); }

void NetPeer::note(const std::string& what) {
    trace_.push_back(what);
    if (trace_.size() > 40) trace_.pop_front();
}

std::string NetPeer::trace() const {
    std::string out;
    for (const auto& t : trace_) out += t + '\n';
    return out;
}

void NetPeer::fail(const std::string& what) {
    note("FAIL " + what + " (" + netErrorTag() + std::to_string(lastNetError()) + ")");
    error_ = what;
    state_ = State::Failed;
    if (impl_->conn != kInvalidSocket) closeSocket(impl_->conn);
    if (impl_->listener != kInvalidSocket) closeSocket(impl_->listener);
    impl_->conn = impl_->listener = kInvalidSocket;
}

void NetPeer::close() {
    if (state_ != State::Idle && state_ != State::Closed) note("close (state " + std::to_string(static_cast<int>(state_)) + ")");
    if (impl_->conn != kInvalidSocket) {
        shutdownSocket(impl_->conn);
        closeSocket(impl_->conn);
    }
    if (impl_->listener != kInvalidSocket) closeSocket(impl_->listener);
    impl_->conn = impl_->listener = kInvalidSocket;
    state_ = State::Closed;
    inbox_.clear();
    outbox_.clear();
    lines_.clear();
}

bool NetPeer::host(std::uint16_t port, const std::string& bindAddress) {
    close();
    error_.clear();
    if (!startNetwork()) { fail("não foi possível iniciar a rede do sistema"); return false; }
    SocketHandle s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kInvalidSocket) { fail("não foi possível criar o socket"); return false; }
#ifndef _WIN32
    int reuse = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, bindAddress.c_str(), &addr.sin_addr) != 1) addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
        closeSocket(s);
        fail("a porta " + std::to_string(port) + " já está em uso (outra sala aberta?)");
        return false;
    }
    if (::listen(s, SOMAXCONN) != 0) {
        closeSocket(s);
        fail("não foi possível abrir a sala");
        return false;
    }
    setNonBlocking(s);
    impl_->listener = s;
    state_ = State::Listening;
    note("listening on " + bindAddress + ":" + std::to_string(port));
    return true;
}

bool NetPeer::join(const std::string& ip, std::uint16_t port) {
    close();
    error_.clear();
    if (!startNetwork()) { fail("não foi possível iniciar a rede do sistema"); return false; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) { fail("IP inválido: use o formato 26.12.34.56"); return false; }
    SocketHandle s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kInvalidSocket) { fail("não foi possível criar o socket"); return false; }
    setNoDelay(s);
    setNonBlocking(s);
    const int r = ::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr);
    if (r == 0) {
        impl_->conn = s;
        remote_ = ip;
        state_ = State::Connected;
        note("connected immediately to " + ip + ":" + std::to_string(port));
        return true;
    }
#ifdef _WIN32
    const bool inProgress = (WSAGetLastError() == WSAEWOULDBLOCK);
#else
    const bool inProgress = (errno == EINPROGRESS || errno == EWOULDBLOCK);
#endif
    if (!inProgress) {
        closeSocket(s);
        fail("não foi possível conectar");
        return false;
    }
    impl_->conn = s;
    remote_ = ip;
    state_ = State::Connecting;
    connectStarted_ = nowSeconds();
    return true;
}

std::unique_ptr<NetPeer> NetPeer::acceptGuest() {
    if (state_ != State::Listening) return {};
    sockaddr_in from{};
#ifdef _WIN32
    int len = sizeof from;
#else
    socklen_t len = sizeof from;
#endif
    const SocketHandle c = ::accept(impl_->listener, reinterpret_cast<sockaddr*>(&from), &len);
    if (c == kInvalidSocket) return {};
    setNonBlocking(c);
    setNoDelay(c);
    auto guest = std::make_unique<NetPeer>();
    guest->impl_->conn = c;
    char buf[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &from.sin_addr, buf, sizeof buf);
    guest->remote_ = buf;
    guest->state_ = State::Connected;
    guest->note(std::string("accepted ") + buf + ":" + std::to_string(ntohs(from.sin_port)));
    return guest;
}

void NetPeer::poll() {
    if (state_ == State::Connecting) {
        fd_set w, e;
        FD_ZERO(&w);
        FD_ZERO(&e);
        FD_SET(impl_->conn, &w);
        FD_SET(impl_->conn, &e);
        timeval tv{0, 0};
#ifdef _WIN32
        const int nfds = 0;
#else
        const int nfds = impl_->conn + 1;
#endif
        if (::select(nfds, nullptr, &w, &e, &tv) > 0) {
            if (FD_ISSET(impl_->conn, &e)) { fail("o host recusou a conexão (a sala está aberta? o firewall liberou o jogo?)"); return; }
            if (FD_ISSET(impl_->conn, &w)) {
#ifndef _WIN32
                int soErr = 0;
                socklen_t soLen = sizeof soErr;
                if (::getsockopt(impl_->conn, SOL_SOCKET, SO_ERROR, &soErr, &soLen) != 0 || soErr != 0) {
                    errno = soErr;
                    fail("o host recusou a conexão (a sala está aberta? o firewall liberou o jogo?)");
                    return;
                }
#endif
                state_ = State::Connected;
                sockaddr_in local{};
#ifdef _WIN32
                int ll = sizeof local;
#else
                socklen_t ll = sizeof local;
#endif
                ::getsockname(impl_->conn, reinterpret_cast<sockaddr*>(&local), &ll);
                note("connected from local port " + std::to_string(ntohs(local.sin_port)));
            }
        } else if (nowSeconds() - connectStarted_ > 10.0) {
            fail("tempo esgotado: confira o IP, se a sala está aberta e se os dois estão na mesma rede Radmin/ZeroTier");
            return;
        }
        if (state_ != State::Connected) return;
    }
    if (state_ != State::Connected) return;

    // send what is pending
    while (!outbox_.empty()) {
#ifdef _WIN32
        const int n = ::send(impl_->conn, outbox_.data(), static_cast<int>(std::min<std::size_t>(outbox_.size(), 16384)), 0);
        if (n == SOCKET_ERROR) {
            if (WSAGetLastError() == WSAEWOULDBLOCK) break;
            fail("a conexão caiu");
            return;
        }
#else
        const ssize_t n = ::send(impl_->conn, outbox_.data(), std::min<std::size_t>(outbox_.size(), 16384), MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            fail("a conexão caiu");
            return;
        }
#endif
        outbox_.erase(0, static_cast<std::size_t>(n));
    }
    // receive
    char buf[8192];
    bool disconnected = false;
    for (int batch = 0; batch < 16; ++batch) {
#ifdef _WIN32
        const int n = ::recv(impl_->conn, buf, sizeof buf, 0);
        if (n > 0) {
            inbox_.append(buf, static_cast<std::size_t>(n));
            if (inbox_.size() > 16 * kMaxLine) { fail("mensagem inválida recebida"); return; }
            continue;
        }
        if (n == 0) { disconnected = true; break; }
        if (WSAGetLastError() == WSAEWOULDBLOCK) break;
        fail("a conexão caiu");
        return;
#else
        const ssize_t n = ::recv(impl_->conn, buf, sizeof buf, 0);
        if (n > 0) {
            inbox_.append(buf, static_cast<std::size_t>(n));
            if (inbox_.size() > 16 * kMaxLine) { fail("mensagem inválida recebida"); return; }
            continue;
        }
        if (n == 0) { disconnected = true; break; }
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        fail("a conexão caiu");
        return;
#endif
    }
    for (std::size_t nl = inbox_.find('\n'); nl != std::string::npos; nl = inbox_.find('\n')) {
        if (nl > kMaxLine || lines_.size() >= 256) { fail("mensagem inválida recebida"); return; }
        std::string line = inbox_.substr(0, nl);
        inbox_.erase(0, nl + 1);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) {
            note("in  " + line.substr(0, 90));
            lines_.push_back(std::move(line));
        }
    }
    if (inbox_.size() > kMaxLine) fail("mensagem inválida recebida");
    else if (disconnected) fail("o outro jogador saiu da partida");
}

void NetPeer::send(const std::string& line) {
    if (state_ != State::Connected) return;
    if (line.size() > kMaxLine || outbox_.size() > 64 * kMaxLine) { fail("fila de rede cheia"); return; }
    note("out " + line.substr(0, 90));
    outbox_ += line;
    outbox_ += '\n';
    poll();
}

std::optional<std::string> NetPeer::receive() {
    if (lines_.empty()) return std::nullopt;
    std::string l = std::move(lines_.front());
    lines_.pop_front();
    return l;
}

std::vector<std::pair<std::string, std::string>> NetPeer::localAddresses() {
    std::vector<std::pair<std::string, std::string>> out;
#ifdef _WIN32
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buf(size);
    auto* info = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    ULONG r = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, info, &size);
    if (r == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        info = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        r = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, info, &size);
    }
    if (r != NO_ERROR) return out;
    for (auto* a = info; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto* sa = reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            char ip[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof ip);
            const std::string s = ip;
            if (s.rfind("169.254.", 0) == 0) continue; // no DHCP: not usable
            out.push_back({s, narrow(a->FriendlyName)});
        }
    }
#else
    ifaddrs* ifa = nullptr;
    if (::getifaddrs(&ifa) != 0 || !ifa) return out;
    for (auto* p = ifa; p; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
        if (!(p->ifa_flags & IFF_UP) || (p->ifa_flags & IFF_LOOPBACK)) continue;
        const auto* sa = reinterpret_cast<const sockaddr_in*>(p->ifa_addr);
        char ip[INET_ADDRSTRLEN] = {};
        if (!inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof ip)) continue;
        const std::string s = ip;
        if (s.rfind("169.254.", 0) == 0) continue; // link-local without DHCP
        out.push_back({s, p->ifa_name ? std::string(p->ifa_name) : std::string("rede")});
    }
    ::freeifaddrs(ifa);
#endif
    return out;
}

} // namespace cw
