#include "ImageCache.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include <thread>

#include "CardPtLayout.hpp"
#include "CardTrim.hpp"
#include "Config.hpp"
#include "HttpClient.hpp"
#include "PakVfs.hpp"
#include "Priority.hpp"
#include "PtCardPatcher.hpp"

namespace cw {

namespace {

constexpr std::size_t kMaxImageBytes = 8u * 1024u * 1024u;
#ifdef __ANDROID__
constexpr int kMaxTexturesPerFrame = 2;
constexpr std::size_t kMaxCachedTextures = 120; // ~120-150 MB VRAM ceiling on mobile devices; zero visual downgrade
#else
constexpr int kMaxTexturesPerFrame = 4;
#endif

bool isUnreserved(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-' || c == '/';
}

bool readFile(const std::filesystem::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return !out.empty();
}

// The suffix names the crop version, so a changed crop never reuses stale files from an older cache.
const char* cropSuffix(ArtCrop crop) {
    switch (crop) {
        case ArtCrop::LandscapeArt: return "__land1";
        case ArtCrop::Full: return "__full1";
        case ArtCrop::FullPt: return "__fullpt1";
        case ArtCrop::CardArt: return "__art2";
    }
    return "__art2";
}

} // namespace

std::string ImageCache::encodePath(const std::string& relativePath) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    const auto isHex = [](unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); };
    for (std::size_t i = 0; i < relativePath.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(relativePath[i]);
        if (c == '%' && i + 2 < relativePath.size() && isHex(static_cast<unsigned char>(relativePath[i + 1])) && isHex(static_cast<unsigned char>(relativePath[i + 2]))) {
            out.push_back('%');   // the API already percent-encodes some names ("Ol%27_Corn_Eye.png"): do not encode the % again
        } else if (isUnreserved(c)) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

std::string ImageCache::cacheFileName(const std::string& relativePath) {
    std::string out;
    for (const unsigned char c : relativePath) {
        out.push_back((c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || c == '&')
                          ? '_'
                          : static_cast<char>(c));
    }
    return out;
}

// Regions measured on the card scans (small 227x319 and medium 600x850 share the layout).
// Whole pixels only: raylib's ImageCrop allocates (int)(w*h) bytes but copies rows from (int)y to (int)(y+h),
// so fractional rectangles copy one row more than allocated (heap overflow).
Rectangle ImageCache::cropRect(ArtCrop crop, int width, int height) {
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    if (crop == ArtCrop::Full || crop == ArtCrop::FullPt) return Rectangle{0, 0, w, h};
    Rectangle r = crop == ArtCrop::LandscapeArt ? Rectangle{w * 0.045f, h * 0.025f, w * 0.91f, h * 0.72f}
                                                : Rectangle{w * 0.06f, h * 0.14f, w * 0.88f, h * 0.375f};
    r.x = std::floor(r.x);
    r.y = std::floor(r.y);
    r.width = std::floor(std::min(r.width, w - r.x));
    r.height = std::floor(std::min(r.height, h - r.y));
    return r;
}

std::string ImageCache::keyOf(const std::string& path, ArtCrop crop) { return path + cropSuffix(crop); }

ImageCache::ImageCache(std::filesystem::path directory, int workers) : directory_(std::move(directory)) {
    std::error_code ec;
    std::filesystem::create_directories(directory_, ec);
    for (int i = 0; i < std::max(1, workers); ++i) workers_.emplace_back([this] { workerLoop(); });
}

ImageCache::~ImageCache() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    for (auto& t : workers_) if (t.joinable()) t.join();
    for (auto& d : decoded_) UnloadImage(d.image);
    for (auto& bucket : texturesByCrop_) {
        for (auto& [key, entry] : bucket) UnloadTexture(entry.tex);
    }
}

void ImageCache::enqueue(const std::string& path, ArtCrop crop, bool front) {
    const std::string key = keyOf(path, crop);
    auto st = state_.find(key);
    if (st != state_.end() && st->second == State::Failed) {
        // A download that failed while the Wi-Fi was down used to leave the card blank until restart.
        constexpr auto kRetryAfterFailure = std::chrono::seconds(30);
        const auto f = failedAt_.find(key);
        if (f != failedAt_.end() && std::chrono::steady_clock::now() - f->second >= kRetryAfterFailure) {
            failedAt_.erase(f);
            state_.erase(st);
            st = state_.end();
        }
    }
    if (st != state_.end()) {
        if (front && st->second == State::Queued) {
            // Promote a queued prefetch so what is on screen comes first.
            for (auto it = queue_.begin(); it != queue_.end(); ++it) {
                if (it->path == path && it->crop == crop) {
                    const Job job = *it;
                    queue_.erase(it);
                    queue_.push_front(job);
                    break;
                }
            }
        }
        return;
    }
    state_[key] = State::Queued;
    if (front) queue_.push_front(Job{path, crop});
    else queue_.push_back(Job{path, crop});
    wake_.notify_one();
}

std::optional<Texture2D> ImageCache::get(const std::string& relativePath, ArtCrop crop) {
    if (relativePath.empty()) return std::nullopt;
    // Fast path (GL thread): zero mutex locks and zero string allocations on cache hit.
    auto& bucket = texturesByCrop_[cropIndex(crop)];
    auto tex = bucket.find(relativePath);
    if (tex != bucket.end()) {
        tex->second.lastUsed = frameTick_;
        return tex->second.tex;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    enqueue(relativePath, crop, true);
    return std::nullopt;
}

unsigned ImageCache::textureId(const std::string& relativePath, ArtCrop crop) const {
    if (relativePath.empty()) return 0u;
    const auto& bucket = texturesByCrop_[cropIndex(crop)];
    const auto it = bucket.find(relativePath);
    return it != bucket.end() ? it->second.tex.id : 0u;
}

void ImageCache::prefetch(const std::string& relativePath, ArtCrop crop) {
    if (relativePath.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    enqueue(relativePath, crop, false);
}

int ImageCache::pending() {
    std::lock_guard<std::mutex> lock(mutex_);
    int n = 0;
    for (const auto& [k, s] : state_) if (s == State::Queued) ++n;
    return n;
}

int ImageCache::discardDecoded() {
    std::lock_guard<std::mutex> lock(mutex_);
    int n = 0;
    while (!decoded_.empty()) {
        UnloadImage(decoded_.front().image);
        state_[decoded_.front().key] = State::Ready;
        decoded_.pop_front();
        ++n;
    }
    return n;
}

#ifdef __ANDROID__
void ImageCache::evictOldTexturesIfNeeded() {
    if (totalTextures_ <= kMaxCachedTextures) return;
    constexpr std::size_t kTarget = kMaxCachedTextures - 12;
    struct Victim {
        std::size_t cropIdx;
        std::string path;
        std::uint64_t lastUsed;
    };
    std::vector<Victim> candidates;
    candidates.reserve(totalTextures_);
    for (std::size_t ci = 0; ci < texturesByCrop_.size(); ++ci) {
        for (const auto& [path, entry] : texturesByCrop_[ci]) {
            if (entry.lastUsed + 4 < frameTick_) {
                candidates.push_back({ci, path, entry.lastUsed});
            }
        }
    }
    if (candidates.empty()) return;
    const std::size_t wantEvict = std::min(candidates.size(), totalTextures_ - kTarget);
    std::nth_element(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(wantEvict), candidates.end(),
                     [](const Victim& a, const Victim& b) { return a.lastUsed < b.lastUsed; });
    std::vector<std::string> keysToClear;
    keysToClear.reserve(wantEvict);
    for (std::size_t i = 0; i < wantEvict; ++i) {
        auto& bucket = texturesByCrop_[candidates[i].cropIdx];
        auto it = bucket.find(candidates[i].path);
        if (it != bucket.end()) {
            UnloadTexture(it->second.tex);
            bucket.erase(it);
            if (totalTextures_ > 0) --totalTextures_;
            keysToClear.push_back(keyOf(candidates[i].path, static_cast<ArtCrop>(candidates[i].cropIdx)));
        }
    }
    if (!keysToClear.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& k : keysToClear) state_.erase(k);
    }
}
#endif

void ImageCache::pump() {
    ++frameTick_;
    std::vector<Decoded> batch;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        while (!decoded_.empty() && static_cast<int>(batch.size()) < kMaxTexturesPerFrame) {
            batch.push_back(decoded_.front());
            decoded_.pop_front();
        }
    }
    for (auto& d : batch) {
        Texture2D tex = LoadTextureFromImage(d.image);
        UnloadImage(d.image);
        if (tex.id != 0) {
            GenTextureMipmaps(&tex);
            SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
            SetTextureWrap(tex, TEXTURE_WRAP_CLAMP);
        }
        if (tex.id != 0) {
            auto& bucket = texturesByCrop_[cropIndex(d.crop)];
            auto [it, inserted] = bucket.emplace(d.path, CachedTexture{tex, frameTick_});
            if (inserted) {
                ++totalTextures_;
            } else {
                UnloadTexture(it->second.tex);
                it->second = CachedTexture{tex, frameTick_};
            }
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (tex.id != 0) {
            state_[d.key] = State::Ready;
            generation_.fetch_add(1, std::memory_order_relaxed);
        } else {
            state_[d.key] = State::Failed;
        }
    }
#ifdef __ANDROID__
    evictOldTexturesIfNeeded();
#endif
}

void ImageCache::setPtCardPaths(std::unordered_map<std::string, int> pathToCardId) {
    std::lock_guard<std::mutex> lock(mutex_);
    pathToCardId_ = std::move(pathToCardId);
}

int ImageCache::cardIdForPath(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = pathToCardId_.find(path);
    return it == pathToCardId_.end() ? -1 : it->second;
}

Image ImageCache::loadJob(const Job& job) {
    const ArtCrop diskCrop = (job.crop == ArtCrop::FullPt) ? ArtCrop::Full : job.crop;
    const std::string base = cacheFileName(job.path);
    const std::string relQoi = "img_cache/" + (base + cropSuffix(diskCrop) + ".qoi");
    const std::string relPng = "img_cache/" + (base + cropSuffix(diskCrop) + ".png");

    auto finishFull = [&](Image& img) {
        if (diskCrop == ArtCrop::Full) trimToCard(img);
        if (job.crop == ArtCrop::FullPt) {
            const int cardId = cardIdForPath(job.path);
            const auto reg = PtLayoutRegistry::global();
            const PtCardLayout* lay = (cardId >= 0 && reg) ? reg->findCard(cardId) : nullptr;
            applyPtCardPatch(img, cardId, directory_.parent_path(), lay);
        }
    };

    // 0) VFS / encrypted .pak in-memory read
    for (const auto& rel : {relQoi, relPng}) {
        std::string bytes;
        if (vfs::readAsset(rel, bytes)) {
            const char* ext = rel.ends_with(".qoi") ? ".qoi" : ".png";
            Image img = LoadImageFromMemory(ext, reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()));
            if (img.data) {
                finishFull(img);
                return img;
            }
        }
    }

    const std::filesystem::path cropFile = directory_ / (base + cropSuffix(diskCrop) + ".qoi");
    const std::filesystem::path cropFilePng = directory_ / (base + cropSuffix(diskCrop) + ".png");
    const std::filesystem::path original = directory_ / base;

    // 1) cropped artwork already on disk
    for (const auto& f : {cropFile, cropFilePng}) {
        std::error_code ec;
        if (std::filesystem::exists(f, ec)) {
            Image img = LoadImage(f.string().c_str());
            if (img.data) {
                finishFull(img);   // the scanner's black bars and paper around the card never reach the screen (files on disk stay as they are)
                return img;
            }
            std::filesystem::remove(f, ec);
        }
    }

    // 2) original scan (VFS, disk cache or download)
    std::string bytes;
    bool fromDisk = vfs::readAsset("img_cache/" + base, bytes) || readFile(original, bytes);
    if (!fromDisk) {
        std::string error;
        const auto body = httpGet(std::string(config::kImageBaseUrl) + encodePath(job.path), error);
        if (body && !body->empty() && body->size() <= kMaxImageBytes) bytes = *body;
    }
    if (bytes.empty()) return Image{};

    Image img = LoadImageFromMemory(".png", reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()));
    if (!img.data) {
        std::error_code ec;
        if (fromDisk) std::filesystem::remove(original, ec);
        return Image{};
    }
    ImageCrop(&img, cropRect(diskCrop, img.width, img.height));
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    // Whole cards are kept at most 480 px wide: enough for the enlarged preview, a third of the disk space.
    if (diskCrop == ArtCrop::Full && img.width > 480) ImageResize(&img, 480, img.height * 480 / img.width);

    // 3) keep only the cropped artwork on disk (much smaller than the scan)
    // Written under a temporary name and renamed when complete: raylib's QOI loader accepts a truncated
    // file, so a crash mid-export used to leave a half-smeared card in the cache forever. The name is
    // per thread because two workers can export the same base (original and PT art share the crop).
    const auto exportAtomic = [&img](const std::filesystem::path& target) {
        std::filesystem::path tmp = target;
        tmp.replace_extension(".tmp" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()) % 100000) +
                              target.extension().string());
        std::error_code e;
        if (!ExportImage(img, tmp.string().c_str())) {
            std::filesystem::remove(tmp, e);
            return false;
        }
        std::filesystem::rename(tmp, target, e);
        if (e) std::filesystem::remove(tmp, e);
        return !e;
    };
    bool saved = exportAtomic(cropFile);
    if (!saved) saved = exportAtomic(cropFilePng);
    std::error_code ec;
    if (saved && fromDisk) std::filesystem::remove(original, ec);
    finishFull(img);   // after saving: the cache keeps the scan untouched, the screen gets the card alone
    return img;
}

void ImageCache::workerLoop() {
    lowerThreadPriority();
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) return;
            job = queue_.front();
            queue_.pop_front();
        }
        Image img = loadJob(job);
        std::lock_guard<std::mutex> lock(mutex_);
        if (img.data) decoded_.push_back({keyOf(job.path, job.crop), job.path, job.crop, img});
        else {
            const std::string key = keyOf(job.path, job.crop);
            state_[key] = State::Failed;
            failedAt_[key] = std::chrono::steady_clock::now();
        }
    }
}

} // namespace cw
