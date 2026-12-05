#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace cw::vfs {

// Obfuscated 256-bit key derivation
void deriveMasterKey(uint8_t out[32]);
void deriveArchiveKey(const uint8_t salt[16], uint8_t keyOut[32]);

// ChaCha20 symmetric stream cipher (RFC 7539 / RFC 8439)
namespace crypto {
void crypt(const uint8_t key[32], const uint8_t nonce[12], uint32_t blockCounter,
           uint8_t* data, std::size_t length, std::size_t subBlockOffset = 0);
}

#pragma pack(push, 1)
struct PakHeader {
    uint32_t magic = 0x4B505743; // 'CWPK'
    uint32_t version = 1;
    uint8_t  salt[16] = {0};
    uint64_t indexOffset = 0;
    uint64_t indexLength = 0;
    uint32_t fileCount = 0;
    uint32_t reserved = 0;
};
#pragma pack(pop)

struct PakEntry {
    uint64_t offset = 0;
    uint64_t size = 0;
};

class PakReader {
public:
    PakReader() = default;
    ~PakReader();

    bool open(const std::filesystem::path& pakPath);
#ifdef __ANDROID__
    bool openAndroidAsset(void* assetManager, const std::string& assetName);
#endif
    void close();
    bool isOpen() const { return isOpen_; }

    bool hasFile(const std::string& relativePath) const;
    bool read(const std::string& relativePath, std::string& out);

    std::size_t fileCount() const { return entries_.size(); }

private:
    bool openFromStream(void* fileStream, uint64_t baseOffset);
    std::filesystem::path path_;
    PakHeader header_{};
    uint8_t key_[32] = {0};
    uint8_t nonce_[12] = {0};
    std::unordered_map<std::string, PakEntry> entries_;
    void* fileHandle_ = nullptr; // native FILE*
    uint64_t baseOffset_ = 0;
    mutable std::mutex mutex_;
    bool isOpen_ = false;

    static std::string normalize(const std::string& p);
};

// Global VFS helpers
void init(const std::filesystem::path& appDir);
#ifdef __ANDROID__
void initAndroid(const std::filesystem::path& appDir, void* assetManager);
#endif
bool hasPak();
// Reads a file only from data.pak, never from the loose files on disk.
bool readPakOnly(const std::string& relativePath, std::string& out);
bool readAsset(const std::string& relativePath, std::string& out);
bool exists(const std::string& relativePath);
std::filesystem::path dataDirectory();

// Packer utility
bool packDirectory(const std::filesystem::path& sourceDir, const std::filesystem::path& outputPak);

} // namespace cw::vfs
