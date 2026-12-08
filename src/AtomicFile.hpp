#pragma once
// Saves a whole file without ever leaving it half written: the text goes to "<name>.tmp" first and only
// replaces the real file after it was fully flushed. A crash, power cut or full disk keeps the old version.
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace cw {

inline bool writeFileAtomic(const std::filesystem::path& file, const std::string& text) {
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << text;
        out.flush();
        if (!out) {
            out.close();
            std::error_code ignored;
            std::filesystem::remove(tmp, ignored);
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(tmp, ignored);
        return false;
    }
    return true;
}

} // namespace cw
