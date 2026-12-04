#pragma once
#include <optional>
#include <string>

namespace cw {

// HTTPS GET through WinHTTP. Returns the body only for HTTP 200 with a complete read.
// On any failure returns nullopt and fills `error`.
void disableHttpForProcess();
std::optional<std::string> httpGet(const std::string& url, std::string& error);

} // namespace cw
