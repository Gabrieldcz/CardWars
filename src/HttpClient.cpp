#include "HttpClient.hpp"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#elif defined(__ANDROID__)
#include "AndroidBridge.hpp"
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <iterator>
#include <string>
#include <vector>

#include "Config.hpp"

namespace cw {

namespace {

constexpr std::size_t kMaxBodyBytes = 16u * 1024u * 1024u;

#ifdef _WIN32
constexpr DWORD kTimeoutMs = 15000;

class WinHttpHandle {
public:
    explicit WinHttpHandle(HINTERNET h = nullptr) : h_(h) {}
    ~WinHttpHandle() { if (h_) WinHttpCloseHandle(h_); }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    HINTERNET get() const { return h_; }
    explicit operator bool() const { return h_ != nullptr; }
private:
    HINTERNET h_;
};

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string lastError(const char* what) {
    return std::string(what) + " failed, Win32 error " + std::to_string(GetLastError());
}
#else
std::string narrowAscii(const wchar_t* ws) {
    std::string out;
    if (!ws) return out;
    for (; *ws; ++ws) {
        if (*ws >= 0x20 && *ws <= 0x7E) out.push_back(static_cast<char>(*ws));
    }
    return out;
}

bool validHttpUrl(const std::string& url) {
    if (url.empty()) return false;
    const bool okScheme = url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0;
    if (!okScheme) return false;
    for (unsigned char c : url) {
        if (c < 0x21 || c == 0x7F) return false;
    }
    return true;
}
#endif

} // namespace

static bool offline = false;
void disableHttpForProcess() { offline = true; }

std::optional<std::string> httpGet(const std::string& url, std::string& error) {
    if (offline) { error = "modo offline"; return std::nullopt; }
#ifdef _WIN32
    const std::wstring wurl = widen(url);
    if (wurl.empty()) { error = "empty or invalid URL"; return std::nullopt; }

    wchar_t host[256]{};
    wchar_t path[2048]{};
    wchar_t extra[2048]{};
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    uc.lpszExtraInfo = extra;
    uc.dwExtraInfoLength = static_cast<DWORD>(std::size(extra));
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { error = lastError("WinHttpCrackUrl"); return std::nullopt; }

    const bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
    const std::wstring hostName(host, uc.dwHostNameLength);
    const std::wstring target = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);

    WinHttpHandle session(WinHttpOpen(config::kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) { error = lastError("WinHttpOpen"); return std::nullopt; }
    WinHttpSetTimeouts(session.get(), kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);

    WinHttpHandle connection(WinHttpConnect(session.get(), hostName.c_str(), uc.nPort, 0));
    if (!connection) { error = lastError("WinHttpConnect"); return std::nullopt; }

    WinHttpHandle request(WinHttpOpenRequest(connection.get(), L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0));
    if (!request) { error = lastError("WinHttpOpenRequest"); return std::nullopt; }

    if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        error = lastError("WinHttpSendRequest"); return std::nullopt;
    }
    if (!WinHttpReceiveResponse(request.get(), nullptr)) { error = lastError("WinHttpReceiveResponse"); return std::nullopt; }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX)) {
        error = lastError("WinHttpQueryHeaders"); return std::nullopt;
    }
    if (status != 200) { error = "HTTP status " + std::to_string(status); return std::nullopt; }

    std::string body;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.get(), &available)) { error = lastError("WinHttpQueryDataAvailable"); return std::nullopt; }
        if (available == 0) break;
        if (body.size() + available > kMaxBodyBytes) { error = "response larger than limit"; return std::nullopt; }
        std::vector<char> chunk(available);
        DWORD read = 0;
        if (!WinHttpReadData(request.get(), chunk.data(), available, &read)) { error = lastError("WinHttpReadData"); return std::nullopt; }
        if (read == 0) break;
        body.append(chunk.data(), read);
    }
    return body;
#elif defined(__ANDROID__)
    if (!validHttpUrl(url)) { error = "empty or invalid URL"; return std::nullopt; }
    const std::string ua = narrowAscii(config::kUserAgent);
    return cw::android::httpGet(url, ua.empty() ? std::string("CardWars/1.0") : ua, kMaxBodyBytes, error);
#else
    if (!validHttpUrl(url)) { error = "empty or invalid URL"; return std::nullopt; }

    int pipefd[2]{-1, -1};
    if (::pipe(pipefd) != 0) {
        error = std::string("pipe failed: ") + std::strerror(errno);
        return std::nullopt;
    }
    // Up to 3 image workers fork at the same time: without close-on-exec, another worker's curl
    // inherits this pipe's write end and our read() only sees EOF when that other download ends too.
    // dup2 in the child clears the flag on its own stdout copy.
    (void)::fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);
    (void)::fcntl(pipefd[1], F_SETFD, FD_CLOEXEC);

    const std::string ua = narrowAscii(config::kUserAgent);
    const std::string maxBytesStr = std::to_string(kMaxBodyBytes);
    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        error = std::string("fork failed: ") + std::strerror(errno);
        return std::nullopt;
    }
    if (pid == 0) {
        ::close(pipefd[0]);
        (void)::dup2(pipefd[1], STDOUT_FILENO);
        ::close(pipefd[1]);
        const int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)::dup2(devnull, STDERR_FILENO);
            ::close(devnull);
        }
        std::string aCurl = "curl";
        std::string aFlags = "-fsSL";
        std::string aMaxTimeFlag = "--max-time";
        std::string aMaxTime = "15";
        std::string aConnFlag = "--connect-timeout";
        std::string aConn = "10";
        std::string aMaxSzFlag = "--max-filesize";
        std::string aMaxSz = maxBytesStr;
        std::string aUaFlag = "-A";
        std::string aUa = ua.empty() ? std::string("CardWars/1.0") : ua;
        std::string aEnd = "--";
        std::string aUrl = url;
        char* const argv[] = {
            aCurl.data(), aFlags.data(), aMaxTimeFlag.data(), aMaxTime.data(),
            aConnFlag.data(), aConn.data(), aMaxSzFlag.data(), aMaxSz.data(),
            aUaFlag.data(), aUa.data(), aEnd.data(), aUrl.data(), nullptr
        };
        ::execvp("curl", argv);
        ::_exit(127);
    }

    ::close(pipefd[1]);
    std::string body;
    bool tooLarge = false;
    char chunk[16384];
    for (;;) {
        const ssize_t n = ::read(pipefd[0], chunk, sizeof chunk);
        if (n > 0) {
            if (body.size() + static_cast<std::size_t>(n) > kMaxBodyBytes) {
                tooLarge = true;
                break;
            }
            body.append(chunk, static_cast<std::size_t>(n));
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            break;
        }
    }
    ::close(pipefd[0]);
    if (tooLarge) (void)::kill(pid, SIGKILL);

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

    if (tooLarge) { error = "response larger than limit"; return std::nullopt; }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        error = (code == 127) ? "curl não encontrado no sistema" : ("HTTP GET falhou (curl código " + std::to_string(code) + ")");
        return std::nullopt;
    }
    return body;
#endif
}

} // namespace cw
