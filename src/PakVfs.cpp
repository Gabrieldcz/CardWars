#include "PakVfs.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>

#ifdef __ANDROID__
#include <android/asset_manager.h>
#include <unistd.h>
#endif

namespace cw::vfs {

namespace {

inline uint32_t rotl32(uint32_t v, int n) {
    return (v << n) | (v >> (32 - n));
}

inline void chachaQr(uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d) {
    a += b; d ^= a; d = rotl32(d, 16);
    c += d; b ^= c; b = rotl32(b, 12);
    a += b; d ^= a; d = rotl32(d, 8);
    c += d; b ^= c; b = rotl32(b, 7);
}

inline void chachaBlock(const uint32_t stateIn[16], uint8_t keyStream[64]) {
    uint32_t x[16];
    for (int i = 0; i < 16; ++i) x[i] = stateIn[i];
    for (int i = 0; i < 10; ++i) {
        chachaQr(x[0], x[4], x[8],  x[12]);
        chachaQr(x[1], x[5], x[9],  x[13]);
        chachaQr(x[2], x[6], x[10], x[14]);
        chachaQr(x[3], x[7], x[11], x[15]);
        chachaQr(x[0], x[5], x[10], x[15]);
        chachaQr(x[1], x[6], x[11], x[12]);
        chachaQr(x[2], x[7], x[8],  x[13]);
        chachaQr(x[3], x[4], x[9],  x[14]);
    }
    for (int i = 0; i < 16; ++i) {
        uint32_t v = x[i] + stateIn[i];
        keyStream[i * 4 + 0] = static_cast<uint8_t>(v & 0xFF);
        keyStream[i * 4 + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
        keyStream[i * 4 + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
        keyStream[i * 4 + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
    }
}

} // namespace

namespace crypto {

void crypt(const uint8_t key[32], const uint8_t nonce[12], uint32_t blockCounter,
           uint8_t* data, std::size_t length, std::size_t subBlockOffset) {
    if (!data || length == 0) return;

    uint32_t state[16];
    state[0] = 0x61707865;
    state[1] = 0x3320646e;
    state[2] = 0x79622d32;
    state[3] = 0x6b206574;
    for (int i = 0; i < 8; ++i) {
        state[4 + i] = static_cast<uint32_t>(key[i * 4 + 0]) |
                      (static_cast<uint32_t>(key[i * 4 + 1]) << 8) |
                      (static_cast<uint32_t>(key[i * 4 + 2]) << 16) |
                      (static_cast<uint32_t>(key[i * 4 + 3]) << 24);
    }
    state[12] = blockCounter;
    for (int i = 0; i < 3; ++i) {
        state[13 + i] = static_cast<uint32_t>(nonce[i * 4 + 0]) |
                       (static_cast<uint32_t>(nonce[i * 4 + 1]) << 8) |
                       (static_cast<uint32_t>(nonce[i * 4 + 2]) << 16) |
                       (static_cast<uint32_t>(nonce[i * 4 + 3]) << 24);
    }

    uint8_t keyStream[64];
    std::size_t processed = 0;

    if (subBlockOffset > 0 && subBlockOffset < 64) {
        chachaBlock(state, keyStream);
        state[12]++;
        const std::size_t take = std::min(length, static_cast<std::size_t>(64 - subBlockOffset));
        for (std::size_t i = 0; i < take; ++i) {
            data[i] ^= keyStream[subBlockOffset + i];
        }
        processed += take;
    }

    while (processed < length) {
        chachaBlock(state, keyStream);
        state[12]++;
        const std::size_t take = std::min(length - processed, static_cast<std::size_t>(64));
        for (std::size_t i = 0; i < take; ++i) {
            data[processed + i] ^= keyStream[i];
        }
        processed += take;
    }
}

} // namespace crypto

void deriveMasterKey(uint8_t out[32]) {
    // Obfuscated key derivation: dynamic bitwise generator without plaintext strings
    uint64_t s0 = 0x9e3779b97f4a7c15ULL;
    uint64_t s1 = 0xc6a4a7935bd1e995ULL;
    for (int i = 0; i < 32; ++i) {
        s0 = (s0 ^ (s0 >> 30)) * 0xbf58476d1ce4e5b9ULL;
        s0 = (s0 ^ (s0 >> 27)) * 0x94d049bb133111ebULL;
        s1 = (s1 * 6364136223846793005ULL) + 1442695040888963407ULL;
        out[i] = static_cast<uint8_t>(((s0 >> (i % 32)) ^ (s1 >> ((31 - i) % 32)) ^ (i * 0x7A + 0x33)) & 0xFF);
    }
}

void deriveArchiveKey(const uint8_t salt[16], uint8_t keyOut[32]) {
    uint8_t master[32];
    deriveMasterKey(master);
    for (int i = 0; i < 32; ++i) {
        keyOut[i] = master[i] ^ salt[i % 16] ^ static_cast<uint8_t>((i + 1) * 0x1F);
    }
}

std::string PakReader::normalize(const std::string& p) {
    std::string s;
    s.reserve(p.size());
    for (char c : p) {
        if (c == '\\') s.push_back('/');
        else s.push_back(c);
    }
    while (s.starts_with("./")) s = s.substr(2);
    while (s.starts_with("/")) s = s.substr(1);
    if (s.starts_with("data/")) s = s.substr(5);
    return s;
}

PakReader::~PakReader() {
    close();
}

void PakReader::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (fileHandle_) {
        std::fclose(static_cast<FILE*>(fileHandle_));
        fileHandle_ = nullptr;
    }
    baseOffset_ = 0;
    entries_.clear();
    isOpen_ = false;
}

bool PakReader::openFromStream(void* fileStream, uint64_t baseOffset) {
    FILE* f = static_cast<FILE*>(fileStream);
    if (!f) return false;

    auto seekAbs = [f](uint64_t pos) -> bool {
#if defined(_WIN32)
        return _fseeki64(f, static_cast<__int64>(pos), SEEK_SET) == 0;
#else
        return fseeko(f, static_cast<off_t>(pos), SEEK_SET) == 0;
#endif
    };

    if (!seekAbs(baseOffset)) {
        std::fclose(f);
        return false;
    }

    if (std::fread(&header_, sizeof(header_), 1, f) != 1) {
        std::fclose(f);
        return false;
    }

    if (header_.magic != 0x4B505743 || header_.version != 1) {
        std::fclose(f);
        return false;
    }

    deriveArchiveKey(header_.salt, key_);
    std::memcpy(nonce_, header_.salt, 12);

    if (header_.indexLength > 64 * 1024 * 1024) { // sanity limit (64 MB index)
        std::fclose(f);
        return false;
    }

    if (!seekAbs(baseOffset + header_.indexOffset)) {
        std::fclose(f);
        return false;
    }

    std::vector<uint8_t> indexData(static_cast<std::size_t>(header_.indexLength));
    if (std::fread(indexData.data(), 1, indexData.size(), f) != indexData.size()) {
        std::fclose(f);
        return false;
    }

    // Decrypt index using key and nonce at block 0
    crypto::crypt(key_, nonce_, 0, indexData.data(), indexData.size());

    // Parse index entries
    std::size_t ptr = 0;
    entries_.clear();
    // Each entry takes at least 18 bytes, so a damaged fileCount cannot ask for gigabytes of buckets.
    constexpr std::size_t kMinEntryBytes = sizeof(uint16_t) + sizeof(uint64_t) * 2;
    entries_.reserve(std::min<std::size_t>(header_.fileCount, indexData.size() / kMinEntryBytes));

    for (uint32_t i = 0; i < header_.fileCount; ++i) {
        if (ptr + sizeof(uint16_t) > indexData.size()) break;
        uint16_t pathLen = 0;
        std::memcpy(&pathLen, indexData.data() + ptr, sizeof(uint16_t));
        ptr += sizeof(uint16_t);

        if (ptr + pathLen + sizeof(uint64_t) * 2 > indexData.size()) break;
        std::string relPath(reinterpret_cast<const char*>(indexData.data() + ptr), pathLen);
        ptr += pathLen;

        uint64_t offset = 0, size = 0;
        std::memcpy(&offset, indexData.data() + ptr, sizeof(uint64_t));
        ptr += sizeof(uint64_t);
        std::memcpy(&size, indexData.data() + ptr, sizeof(uint64_t));
        ptr += sizeof(uint64_t);

        // Packed files sit between the header and the index; anything else is a damaged entry and
        // would make read() allocate an absurd buffer.
        if (offset < sizeof(PakHeader) || offset > header_.indexOffset || size > header_.indexOffset - offset) continue;
        entries_[normalize(relPath)] = PakEntry{offset, size};
    }

    fileHandle_ = f;
    baseOffset_ = baseOffset;
    isOpen_ = true;
    return true;
}

bool PakReader::open(const std::filesystem::path& pakPath) {
    close();
    std::lock_guard<std::mutex> lock(mutex_);
    path_ = pakPath;

#if defined(_WIN32)
    FILE* f = _wfopen(pakPath.wstring().c_str(), L"rb");
#else
    FILE* f = std::fopen(pakPath.string().c_str(), "rb");
#endif
    return openFromStream(f, 0);
}

#ifdef __ANDROID__
bool PakReader::openAndroidAsset(void* assetManagerPtr, const std::string& assetName) {
    close();
    std::lock_guard<std::mutex> lock(mutex_);
    if (!assetManagerPtr) return false;
    auto* mgr = static_cast<AAssetManager*>(assetManagerPtr);
    AAsset* asset = AAssetManager_open(mgr, assetName.c_str(), AASSET_MODE_RANDOM);
    if (!asset) return false;
    off64_t start = 0;
    off64_t length = 0;
    const int fd = AAsset_openFileDescriptor64(asset, &start, &length);
    AAsset_close(asset); // fd is dup'd and owned independently by us
    if (fd < 0 || start < 0 || length < static_cast<off64_t>(sizeof(PakHeader))) {
        if (fd >= 0) ::close(fd);
        return false;
    }
    FILE* f = ::fdopen(fd, "rb");
    if (!f) {
        ::close(fd);
        return false;
    }
    path_ = assetName;
    return openFromStream(f, static_cast<uint64_t>(start));
}
#endif

bool PakReader::hasFile(const std::string& relativePath) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!isOpen_) return false;
    return entries_.find(normalize(relativePath)) != entries_.end();
}

bool PakReader::read(const std::string& relativePath, std::string& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!isOpen_ || !fileHandle_) return false;

    const auto it = entries_.find(normalize(relativePath));
    if (it == entries_.end()) return false;

    const PakEntry entry = it->second;
    FILE* f = static_cast<FILE*>(fileHandle_);

#if defined(_WIN32)
    if (_fseeki64(f, static_cast<__int64>(baseOffset_ + entry.offset), SEEK_SET) != 0) return false;
#else
    if (fseeko(f, static_cast<off_t>(baseOffset_ + entry.offset), SEEK_SET) != 0) return false;
#endif

    out.resize(static_cast<std::size_t>(entry.size));
    if (std::fread(out.data(), 1, out.size(), f) != out.size()) {
        out.clear();
        return false;
    }

    const uint32_t blockCounter = static_cast<uint32_t>(entry.offset / 64);
    const std::size_t subBlockOffset = static_cast<std::size_t>(entry.offset % 64);
    crypto::crypt(key_, nonce_, blockCounter, reinterpret_cast<uint8_t*>(out.data()), out.size(), subBlockOffset);

    return true;
}

namespace {
    std::unique_ptr<PakReader> g_pak;
    std::filesystem::path g_dataDir;
}

void init(const std::filesystem::path& appDir) {
    g_dataDir = appDir / "data";
    g_pak = std::make_unique<PakReader>();

    // Look for data.pak in the application directory or in data/
    const auto pakCandidates = {
        appDir / "data.pak",
        g_dataDir / "data.pak"
    };

    for (const auto& p : pakCandidates) {
        std::error_code ec;
        if (std::filesystem::exists(p, ec)) {
            if (g_pak->open(p)) break;
        }
    }
}

#ifdef __ANDROID__
void initAndroid(const std::filesystem::path& appDir, void* assetManager) {
    init(appDir);
    if (!hasPak() && assetManager) {
        if (!g_pak) g_pak = std::make_unique<PakReader>();
        g_pak->openAndroidAsset(assetManager, "data.pak");
    }
}
#endif

bool hasPak() {
    return g_pak && g_pak->isOpen();
}

bool readPakOnly(const std::string& relativePath, std::string& out) {
    return g_pak && g_pak->isOpen() && g_pak->read(relativePath, out);
}

std::filesystem::path dataDirectory() {
    return g_dataDir;
}

bool readAsset(const std::string& relativePath, std::string& out) {
    std::string norm = relativePath;
    for (char& c : norm) if (c == '\\') c = '/';
    while (norm.starts_with("./")) norm = norm.substr(2);
    while (norm.starts_with("/")) norm = norm.substr(1);
    if (norm.starts_with("data/")) norm = norm.substr(5);

    if (g_pak && g_pak->isOpen()) {
        if (g_pak->read(norm, out)) return true;
    }

    // Dev fallback: read loose file from disk
    const std::filesystem::path diskPath = g_dataDir / norm;
    std::error_code ec;
    if (std::filesystem::exists(diskPath, ec)) {
        std::ifstream in(diskPath, std::ios::binary);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            out = ss.str();
            return true;
        }
    }
    return false;
}

bool exists(const std::string& relativePath) {
    std::string norm = relativePath;
    for (char& c : norm) if (c == '\\') c = '/';
    while (norm.starts_with("./")) norm = norm.substr(2);
    while (norm.starts_with("/")) norm = norm.substr(1);
    if (norm.starts_with("data/")) norm = norm.substr(5);

    if (g_pak && g_pak->isOpen() && g_pak->hasFile(norm)) return true;

    std::error_code ec;
    return std::filesystem::exists(g_dataDir / norm, ec);
}

static bool writePak(const std::filesystem::path& sourceDir, const std::filesystem::path& outputPak) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(sourceDir, ec) || !fs::is_directory(sourceDir, ec)) return false;

#if defined(_WIN32)
    FILE* f = _wfopen(outputPak.wstring().c_str(), L"wb");
#else
    FILE* f = std::fopen(outputPak.string().c_str(), "wb");
#endif
    if (!f) return false;

    PakHeader header{};
    header.magic = 0x4B505743;
    header.version = 1;

    // Generate random 16-byte salt
    std::random_device rd;
    for (int i = 0; i < 16; ++i) header.salt[i] = static_cast<uint8_t>(rd() & 0xFF);

    uint8_t key[32], nonce[12];
    deriveArchiveKey(header.salt, key);
    std::memcpy(nonce, header.salt, 12);

    // Reserve space for header
    if (std::fwrite(&header, sizeof(header), 1, f) != 1) {
        std::fclose(f);
        return false;
    }

    struct EntryInfo {
        std::string relPath;
        uint64_t offset;
        uint64_t size;
    };
    std::vector<EntryInfo> entries;

    uint64_t currentOffset = sizeof(header);

    for (const auto& it : fs::recursive_directory_iterator(sourceDir, ec)) {
        if (!it.is_regular_file(ec)) continue;

        fs::path rel = fs::relative(it.path(), sourceDir, ec);
        std::string relStr = rel.generic_string();

        // Skip user-specific / temporary files
        if (relStr == "config.json" || relStr == "data.pak" || relStr.starts_with("partidas/")) continue;

        std::ifstream in(it.path(), std::ios::binary);
        if (!in) continue;
        std::ostringstream ss;
        ss << in.rdbuf();
        std::string buffer = ss.str();

        const uint64_t fileSize = buffer.size();
        const uint32_t blockCounter = static_cast<uint32_t>(currentOffset / 64);
        const std::size_t subBlockOffset = static_cast<std::size_t>(currentOffset % 64);

        crypto::crypt(key, nonce, blockCounter, reinterpret_cast<uint8_t*>(buffer.data()), buffer.size(), subBlockOffset);

        if (std::fwrite(buffer.data(), 1, buffer.size(), f) != buffer.size()) {
            std::fclose(f);
            return false;
        }

        entries.push_back({relStr, currentOffset, fileSize});
        currentOffset += fileSize;
    }

    // Serialize index
    std::vector<uint8_t> indexBuf;
    for (const auto& e : entries) {
        const uint16_t pathLen = static_cast<uint16_t>(e.relPath.size());
        const std::size_t start = indexBuf.size();
        indexBuf.resize(start + sizeof(uint16_t) + pathLen + sizeof(uint64_t) * 2);

        uint8_t* p = indexBuf.data() + start;
        std::memcpy(p, &pathLen, sizeof(uint16_t));
        p += sizeof(uint16_t);
        std::memcpy(p, e.relPath.data(), pathLen);
        p += pathLen;
        std::memcpy(p, &e.offset, sizeof(uint64_t));
        p += sizeof(uint64_t);
        std::memcpy(p, &e.size, sizeof(uint64_t));
    }

    header.indexOffset = currentOffset;
    header.indexLength = indexBuf.size();
    header.fileCount = static_cast<uint32_t>(entries.size());

    // Encrypt index
    crypto::crypt(key, nonce, 0, indexBuf.data(), indexBuf.size());

    if (std::fwrite(indexBuf.data(), 1, indexBuf.size(), f) != indexBuf.size()) {
        std::fclose(f);
        return false;
    }

    // Rewind and write final header
#if defined(_WIN32)
    const bool rewound = _fseeki64(f, 0, SEEK_SET) == 0;
#else
    const bool rewound = std::fseek(f, 0, SEEK_SET) == 0;
#endif
    if (!rewound || std::fwrite(&header, sizeof(header), 1, f) != 1) {
        std::fclose(f);
        return false;
    }

    // fclose flushes the last buffer: a full disk only shows up here.
    return std::fclose(f) == 0;
}

// Builds the pak next to the destination and only replaces it once it is complete, so a failed
// run never leaves a half-written data.pak that the game would open as a valid, empty archive.
bool packDirectory(const std::filesystem::path& sourceDir, const std::filesystem::path& outputPak) {
    namespace fs = std::filesystem;
    fs::path tmp = outputPak;
    tmp += ".tmp";
    std::error_code ec;
    if (!writePak(sourceDir, tmp)) {
        fs::remove(tmp, ec);
        return false;
    }
    fs::rename(tmp, outputPak, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

} // namespace cw::vfs
