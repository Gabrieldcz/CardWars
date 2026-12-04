#include "PtCardPatcher.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "PakVfs.hpp"

namespace cw {

namespace {

constexpr int kRefW = 480;
constexpr int kRefH = 680;

void blendPatchSub(Image& dst, const Image& patch, const PtPatchSub& sub) {
    if (!dst.data || !patch.data || dst.width <= 0 || dst.height <= 0) return;
    unsigned char* dstPx = static_cast<unsigned char*>(dst.data);
    const unsigned char* srcPx = static_cast<const unsigned char*>(patch.data);
    const float sx = static_cast<float>(dst.width) / static_cast<float>(kRefW);
    const float sy = static_cast<float>(dst.height) / static_cast<float>(kRefH);

    const int dx0 = std::clamp(static_cast<int>(std::lround(static_cast<float>(sub.dx) * sx)), 0, dst.width);
    const int dy0 = std::clamp(static_cast<int>(std::lround(static_cast<float>(sub.dy) * sy)), 0, dst.height);
    const int dx1 = std::clamp(static_cast<int>(std::lround(static_cast<float>(sub.dx + sub.w) * sx)), dx0, dst.width);
    const int dy1 = std::clamp(static_cast<int>(std::lround(static_cast<float>(sub.dy + sub.h) * sy)), dy0, dst.height);
    const int dw = dx1 - dx0;
    const int dh = dy1 - dy0;
    if (dw <= 0 || dh <= 0) return;

    const bool exact = (dst.width == kRefW && dst.height == kRefH && dw == sub.w && dh == sub.h);

    for (int y = 0; y < dh; ++y) {
        const int ty = dy0 + y;
        const int py = exact
            ? (sub.sy + y)
            : (sub.sy + std::clamp(static_cast<int>((static_cast<float>(y) + 0.5f) * static_cast<float>(sub.h) / static_cast<float>(dh)), 0, sub.h - 1));
        if (py < 0 || py >= patch.height) continue;

        for (int x = 0; x < dw; ++x) {
            const int tx = dx0 + x;
            const int px = exact
                ? x
                : std::clamp(static_cast<int>((static_cast<float>(x) + 0.5f) * static_cast<float>(sub.w) / static_cast<float>(dw)), 0, sub.w - 1);
            if (px < 0 || px >= patch.width) continue;

            const unsigned char* sp = &srcPx[(py * patch.width + px) * 4];
            const unsigned char sa = sp[3];
            if (sa == 0) continue;

            unsigned char* dp = &dstPx[(ty * dst.width + tx) * 4];
            if (sa == 255) {
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
                dp[3] = 255;
            } else {
                const int inv = 255 - static_cast<int>(sa);
                dp[0] = static_cast<unsigned char>((static_cast<int>(sp[0]) * sa + static_cast<int>(dp[0]) * inv + 127) / 255);
                dp[1] = static_cast<unsigned char>((static_cast<int>(sp[1]) * sa + static_cast<int>(dp[1]) * inv + 127) / 255);
                dp[2] = static_cast<unsigned char>((static_cast<int>(sp[2]) * sa + static_cast<int>(dp[2]) * inv + 127) / 255);
                dp[3] = 255;
            }
        }
    }
}

void cleanBandMedianFallback(Image& img, int rx0, int ry0, int rx1, int ry1) {
    if (!img.data || img.width <= 0 || img.height <= 0) return;
    unsigned char* px = static_cast<unsigned char*>(img.data);
    const int x0 = std::clamp(rx0 * img.width / kRefW, 0, img.width - 1);
    const int x1 = std::clamp(rx1 * img.width / kRefW, x0, img.width - 1);
    const int y0 = std::clamp(ry0 * img.height / kRefH, 0, img.height - 1);
    const int y1 = std::clamp(ry1 * img.height / kRefH, y0, img.height - 1);
    std::vector<int> rs, gs, bs;
    for (int y = y0; y <= y1; y += 2) {
        for (int x = x0; x <= x1; x += 2) {
            const unsigned char* p = &px[(y * img.width + x) * 4];
            rs.push_back(p[0]);
            gs.push_back(p[1]);
            bs.push_back(p[2]);
        }
    }
    if (rs.empty()) return;
    const std::size_t mid = rs.size() / 2;
    std::nth_element(rs.begin(), rs.begin() + mid, rs.end());
    std::nth_element(gs.begin(), gs.begin() + mid, gs.end());
    std::nth_element(bs.begin(), bs.begin() + mid, bs.end());
    const int mr = rs[mid], mg = gs[mid], mb = bs[mid];
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            unsigned char* p = &px[(y * img.width + x) * 4];
            const int diff = std::abs(static_cast<int>(p[0]) - mr) +
                             std::abs(static_cast<int>(p[1]) - mg) +
                             std::abs(static_cast<int>(p[2]) - mb);
            if (diff > 45) {
                p[0] = static_cast<unsigned char>(mr);
                p[1] = static_cast<unsigned char>(mg);
                p[2] = static_cast<unsigned char>(mb);
            }
        }
    }
}

} // namespace

bool applyPtCardPatch(Image& img, int cardId, const std::filesystem::path& dataDir, const PtCardLayout* layout) {
    if (!img.data || img.width <= 0 || img.height <= 0) return false;
    if (img.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

    if (cardId >= 0 && layout && !layout->patches.empty()) {
        const std::string idStr = std::to_string(cardId);
        const std::string rel = "card_pt_patches/" + idStr + ".png";
        Image patchImg{};
        std::string bytes;
        if (vfs::readAsset(rel, bytes)) {
            patchImg = LoadImageFromMemory(".png", reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()));
        } else {
            const std::filesystem::path diskPath = dataDir / "card_pt_patches" / (idStr + ".png");
            std::error_code ec;
            if (std::filesystem::exists(diskPath, ec)) patchImg = LoadImage(diskPath.string().c_str());
        }
        if (patchImg.data) {
            if (patchImg.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) ImageFormat(&patchImg, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            for (const PtPatchSub& sub : layout->patches) blendPatchSub(img, patchImg, sub);
            UnloadImage(patchImg);
            return true;
        }
    }

    // Fallback for uncached cards discovered at runtime without precomputed patches: clean inside safe text bands.
    cleanBandMedianFallback(img, 142, 26, 376, 66);
    cleanBandMedianFallback(img, 32, 416, 448, 446);
    cleanBandMedianFallback(img, 36, 452, 444, 584);
    return false;
}

} // namespace cw
