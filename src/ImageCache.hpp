#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "raylib.h"

namespace cw {

// Which part of the downloaded card scan becomes the texture. The game draws its own Portuguese card frame,
// so only the artwork is kept (smaller in memory, and no English text from the scan ever shows).
// Full: original scan cropped cleanly to card edges. FullPt: Full scan with original English text removed using clean patches.
enum class ArtCrop { CardArt, LandscapeArt, Full, FullPt };

// Downloads card images on worker threads (disk cache first), crops the artwork, and turns it into mip-mapped
// textures on the GL thread. Create it after InitWindow and destroy it before CloseWindow.
class ImageCache {
public:
    explicit ImageCache(std::filesystem::path directory, int workers = 3);
    ~ImageCache();
    ImageCache(const ImageCache&) = delete;
    ImageCache& operator=(const ImageCache&) = delete;

    // Never blocks. Returns the texture once ready, otherwise queues it (in front of prefetches) and returns nullopt.
    std::optional<Texture2D> get(const std::string& relativePath, ArtCrop crop = ArtCrop::CardArt);
    // GL thread only, lock-free: returns the uploaded GL texture id, or 0 if not yet ready (does not enqueue).
    unsigned textureId(const std::string& relativePath, ArtCrop crop = ArtCrop::CardArt) const;
    // Queues a download behind everything else, for images that will probably be needed soon.
    void prefetch(const std::string& relativePath, ArtCrop crop = ArtCrop::CardArt);
    // GL thread only, call once per frame.
    void pump();
    // Images waiting for download or decoding.
    int pending();
    // Grows every time a texture becomes available: whoever caches a picture made from textures redraws it when this changes.
    unsigned generation() const { return generation_.load(std::memory_order_relaxed); }
    // Registers relative image path -> card id so ArtCrop::FullPt knows which clean patch to composite.
    void setPtCardPaths(std::unordered_map<std::string, int> pathToCardId);
    // Without a GL context (pre-caching tool): frees decoded images instead of uploading them. Returns how many.
    int discardDecoded();

    // Pure helpers (public so tests can reach them).
    static std::string encodePath(const std::string& relativePath);
    static std::string cacheFileName(const std::string& relativePath);
    static Rectangle cropRect(ArtCrop crop, int width, int height);

private:
    enum class State { Queued, Ready, Failed };
    struct Job {
        std::string path;
        ArtCrop crop;
    };
    struct Decoded {
        std::string key;
        std::string path;
        ArtCrop crop = ArtCrop::CardArt;
        Image image;
    };
    struct CachedTexture {
        Texture2D tex{};
        std::uint64_t lastUsed = 0;
    };

    static std::string keyOf(const std::string& path, ArtCrop crop);
    static std::size_t cropIndex(ArtCrop crop) { return static_cast<std::size_t>(crop) & 3u; }
    void enqueue(const std::string& path, ArtCrop crop, bool front);
    void workerLoop();
    Image loadJob(const Job& job);
    int cardIdForPath(const std::string& path);
#ifdef __ANDROID__
    void evictOldTexturesIfNeeded();
#endif

    std::filesystem::path directory_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Job> queue_;
    std::deque<Decoded> decoded_;
    std::unordered_map<std::string, State> state_;
    // When a load failed (usually no internet): it is tried again after kRetryAfterFailure.
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> failedAt_;
    std::array<std::unordered_map<std::string, CachedTexture>, 4> texturesByCrop_; // GL thread only: lock-free & allocation-free hits
    std::uint64_t frameTick_ = 0;
    std::size_t totalTextures_ = 0;
    std::unordered_map<std::string, int> pathToCardId_;
    bool stop_ = false;
    std::atomic<unsigned> generation_{0};
    std::vector<std::thread> workers_;
};

} // namespace cw
