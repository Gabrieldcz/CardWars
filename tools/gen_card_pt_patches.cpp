// Generates compact alpha-masked background cleanup patches (build/data/card_pt_patches/<id>.png)
// and per-card normalized layout metadata (build/data/card_pt_layout.json) for all cached card scans,
// so Portuguese cards render directly onto the original artwork without synthetic frames.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <queue>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include "raylib.h"
#include "CardCatalog.hpp"
#include "CardTrim.hpp"
#include "ImageCache.hpp"

namespace fs = std::filesystem;

namespace {

constexpr int kW = 480;
constexpr int kH = 680;

struct RectI {
    int x = 0, y = 0, w = 0, h = 0;
};

struct ColorRGB {
    int r = 0, g = 0, b = 0;
};

inline int idx(int x, int y) { return y * kW + x; }

inline int luma(const unsigned char* px, int x, int y) {
    const unsigned char* p = &px[idx(x, y) * 4];
    return (299 * p[0] + 587 * p[1] + 114 * p[2]) / 1000;
}

inline int manhattan(const unsigned char* px, int x, int y, ColorRGB bg) {
    const unsigned char* p = &px[idx(x, y) * 4];
    return std::abs(static_cast<int>(p[0]) - bg.r) +
           std::abs(static_cast<int>(p[1]) - bg.g) +
           std::abs(static_cast<int>(p[2]) - bg.b);
}

std::string readAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Channel-wise median inside region, avoiding obvious ink pixels when computing mode-like median.
ColorRGB regionMedian(const unsigned char* px, int x0, int y0, int x1, int y1,
                      const std::function<bool(int, int)>& allow = {}) {
    std::vector<int> rs, gs, bs;
    for (int y = std::max(0, y0); y <= std::min(kH - 1, y1); y += 2) {
        for (int x = std::max(0, x0); x <= std::min(kW - 1, x1); x += 2) {
            if (allow && !allow(x, y)) continue;
            const unsigned char* p = &px[idx(x, y) * 4];
            rs.push_back(p[0]);
            gs.push_back(p[1]);
            bs.push_back(p[2]);
        }
    }
    if (rs.empty()) return {220, 220, 220};
    const size_t mid = rs.size() / 2;
    std::nth_element(rs.begin(), rs.begin() + mid, rs.end());
    std::nth_element(gs.begin(), gs.begin() + mid, gs.end());
    std::nth_element(bs.begin(), bs.begin() + mid, bs.end());
    return {rs[mid], gs[mid], bs[mid]};
}

ColorRGB rowColorQ(const unsigned char* px, int x0, int x1, int y, float qFrac, int* outLum = nullptr) {
    struct Px { int l, r, g, b; };
    std::vector<Px> pts;
    y = std::clamp(y, 0, kH - 1);
    for (int x = std::max(0, x0); x <= std::min(kW - 1, x1); x += 2) {
        const unsigned char* p = &px[idx(x, y) * 4];
        const int l = (299 * p[0] + 587 * p[1] + 114 * p[2]) / 1000;
        pts.push_back({l, p[0], p[1], p[2]});
    }
    if (pts.empty()) {
        if (outLum) *outLum = 200;
        return {200, 200, 200};
    }
    std::sort(pts.begin(), pts.end(), [](const Px& a, const Px& b) { return a.l < b.l; });
    const size_t qi = std::clamp<size_t>(static_cast<size_t>(qFrac * static_cast<float>(pts.size() - 1)), 0, pts.size() - 1);
    if (outLum) *outLum = pts[qi].l;
    return {pts[qi].r, pts[qi].g, pts[qi].b};
}

ColorRGB colColorQ(const unsigned char* px, int x, int y0, int y1, float qFrac, int* outLum = nullptr) {
    struct Px { int l, r, g, b; };
    std::vector<Px> pts;
    x = std::clamp(x, 0, kW - 1);
    for (int y = std::max(0, y0); y <= std::min(kH - 1, y1); y += 2) {
        const unsigned char* p = &px[idx(x, y) * 4];
        const int l = (299 * p[0] + 587 * p[1] + 114 * p[2]) / 1000;
        pts.push_back({l, p[0], p[1], p[2]});
    }
    if (pts.empty()) {
        if (outLum) *outLum = 200;
        return {200, 200, 200};
    }
    std::sort(pts.begin(), pts.end(), [](const Px& a, const Px& b) { return a.l < b.l; });
    const size_t qi = std::clamp<size_t>(static_cast<size_t>(qFrac * static_cast<float>(pts.size() - 1)), 0, pts.size() - 1);
    if (outLum) *outLum = pts[qi].l;
    return {pts[qi].r, pts[qi].g, pts[qi].b};
}

// Smooth local background field inside [rx0..rx1, ry0..ry1] using coarse cell medians (ignores ink outliers).
// lightInkMode = false assumes text is darker than bg (takes upper-60% pixels); true assumes text is brighter (takes lower-60%).
struct LocalBgField {
    int x0 = 0, y0 = 0, gw = 1, gh = 1, cell = 18;
    std::vector<ColorRGB> grid;

    void build(const unsigned char* px, int rx0, int ry0, int rx1, int ry1,
               const std::function<bool(int, int)>& inSafePoly, bool lightInkMode, ColorRGB fallback) {
        x0 = rx0;
        y0 = ry0;
        gw = std::max(1, (rx1 - rx0 + cell) / cell);
        gh = std::max(1, (ry1 - ry0 + cell) / cell);
        grid.assign(static_cast<std::size_t>(gw * gh), fallback);

        for (int gy = 0; gy < gh; ++gy) {
            for (int gx = 0; gx < gw; ++gx) {
                const int cx0 = std::max(rx0, x0 + gx * cell);
                const int cy0 = std::max(ry0, y0 + gy * cell);
                const int cx1 = std::min(rx1, cx0 + cell - 1);
                const int cy1 = std::min(ry1, cy0 + cell - 1);
                struct Sample { int lum; int r, g, b; };
                std::vector<Sample> pts;
                for (int y = cy0; y <= cy1; y += 2) {
                    for (int x = cx0; x <= cx1; x += 2) {
                        if (!inSafePoly(x, y)) continue;
                        const unsigned char* p = &px[idx(x, y) * 4];
                        const int l = (299 * p[0] + 587 * p[1] + 114 * p[2]) / 1000;
                        pts.push_back({l, p[0], p[1], p[2]});
                    }
                }
                if (pts.size() < 4) {
                    const int ex0 = std::max(rx0, cx0 - cell), ey0 = std::max(ry0, cy0 - cell);
                    const int ex1 = std::min(rx1, cx1 + cell), ey1 = std::min(ry1, cy1 + cell);
                    pts.clear();
                    for (int y = ey0; y <= ey1; y += 2) {
                        for (int x = ex0; x <= ex1; x += 2) {
                            if (!inSafePoly(x, y)) continue;
                            const unsigned char* p = &px[idx(x, y) * 4];
                            const int l = (299 * p[0] + 587 * p[1] + 114 * p[2]) / 1000;
                            pts.push_back({l, p[0], p[1], p[2]});
                        }
                    }
                }
                if (pts.empty()) continue;
                std::sort(pts.begin(), pts.end(), [](const Sample& a, const Sample& b) { return a.lum < b.lum; });
                // Pick median within the background quantile side so printed letters/halos don't skew bg color
                const std::size_t q = lightInkMode
                    ? std::min(pts.size() - 1, (pts.size() * 35) / 100)
                    : std::min(pts.size() - 1, (pts.size() * 68) / 100);
                grid[static_cast<std::size_t>(gy * gw + gx)] = {pts[q].r, pts[q].g, pts[q].b};
            }
        }
    }

    ColorRGB sample(int x, int y) const {
        const float fx = std::clamp((static_cast<float>(x - x0) / static_cast<float>(cell)) - 0.5f, 0.0f, static_cast<float>(std::max(0, gw - 1)));
        const float fy = std::clamp((static_cast<float>(y - y0) / static_cast<float>(cell)) - 0.5f, 0.0f, static_cast<float>(std::max(0, gh - 1)));
        const int xA = static_cast<int>(fx), yA = static_cast<int>(fy);
        const int xB = std::min(gw - 1, xA + 1), yB = std::min(gh - 1, yA + 1);
        const float tx = fx - static_cast<float>(xA), ty = fy - static_cast<float>(yA);
        const ColorRGB& c00 = grid[static_cast<std::size_t>(yA * gw + xA)];
        const ColorRGB& c10 = grid[static_cast<std::size_t>(yA * gw + xB)];
        const ColorRGB& c01 = grid[static_cast<std::size_t>(yB * gw + xA)];
        const ColorRGB& c11 = grid[static_cast<std::size_t>(yB * gw + xB)];
        auto mixC = [&](int a, int b, int c, int d) {
            const float top = static_cast<float>(a) * (1.0f - tx) + static_cast<float>(b) * tx;
            const float bot = static_cast<float>(c) * (1.0f - tx) + static_cast<float>(d) * tx;
            return static_cast<int>(std::lround(top * (1.0f - ty) + bot * ty));
        };
        return {mixC(c00.r, c10.r, c01.r, c11.r), mixC(c00.g, c10.g, c01.g, c11.g), mixC(c00.b, c10.b, c01.b, c11.b)};
    }
};

// Marks interior foreground ink blobs while locking any connected dark component touching perimeter `guardPerim`.
// Uses strict Neumann boundary conditions on inSafePoly edges and valid background seeds so outer card frames NEVER bleed black smudges.
void cleanPolygon(const unsigned char* srcPx, unsigned char* dstPx, std::vector<unsigned char>& patchAlpha,
                  int rx0, int ry0, int rx1, int ry1,
                  const std::function<bool(int, int)>& inSafePoly,
                  const std::function<bool(int, int)>& coreInkPred,
                  const std::function<bool(int, int)>& fringePred,
                  const std::function<bool(int, int)>& validSeedPred,
                  ColorRGB fallbackBg,
                  const std::function<bool(int, int)>& guardSeedPred, int dilatePx, int relaxIters) {
    const int rw = rx1 - rx0 + 1;
    const int rh = ry1 - ry0 + 1;
    auto atLocal = [&](int x, int y) { return (y - ry0) * rw + (x - rx0); };

    std::vector<unsigned char> safe(rw * rh, 0);
    std::vector<unsigned char> core(rw * rh, 0);
    std::vector<unsigned char> locked(rw * rh, 0);

    for (int y = ry0; y <= ry1; ++y) {
        for (int x = rx0; x <= rx1; ++x) {
            const int li = atLocal(x, y);
            const bool isSafe = inSafePoly(x, y);
            safe[li] = isSafe ? 1 : 0;
            if (isSafe && coreInkPred(x, y)) core[li] = 1;
        }
    }

    if (guardSeedPred) {
        std::queue<std::pair<int, int>> q;
        for (int y = ry0; y <= ry1; ++y) {
            for (int x = rx0; x <= rx1; ++x) {
                const int li = atLocal(x, y);
                if (guardSeedPred(x, y) && luma(srcPx, x, y) < 88) {
                    locked[li] = 1;
                    q.push({x, y});
                }
            }
        }
        static const int dx[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
        static const int dy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        while (!q.empty()) {
            auto [cx, cy] = q.front();
            q.pop();
            for (int k = 0; k < 8; ++k) {
                int nx = cx + dx[k], ny = cy + dy[k];
                if (nx < rx0 || nx > rx1 || ny < ry0 || ny > ry1) continue;
                int li = atLocal(nx, ny);
                if (locked[li]) continue;
                if (core[li] && luma(srcPx, nx, ny) < 96) {
                    locked[li] = 1;
                    q.push({nx, ny});
                }
            }
        }
        for (int i = 0; i < rw * rh; ++i) {
            if (locked[i]) core[i] = 0;
        }
    }

    // Dilate ink mask to capture anti-aliased stroke edges, never entering locked or outside inSafePoly
    std::vector<unsigned char> mask = core;
    for (int step = 0; step < dilatePx; ++step) {
        std::vector<unsigned char> next = mask;
        for (int y = ry0 + 1; y < ry1; ++y) {
            for (int x = rx0 + 1; x < rx1; ++x) {
                const int li = atLocal(x, y);
                if (!safe[li] || locked[li] || next[li]) continue;
                bool adj = mask[atLocal(x - 1, y)] || mask[atLocal(x + 1, y)] ||
                           mask[atLocal(x, y - 1)] || mask[atLocal(x, y + 1)];
                if (step == 0) {
                    adj = adj || mask[atLocal(x - 1, y - 1)] || mask[atLocal(x + 1, y - 1)] ||
                          mask[atLocal(x - 1, y + 1)] || mask[atLocal(x + 1, y + 1)];
                }
                if (adj && (step == 0 || fringePred(x, y))) next[li] = 1;
            }
        }
        mask.swap(next);
    }

    // 1-px soft feather ring strictly inside clean safe domain
    std::vector<unsigned char> halo(rw * rh, 0);
    for (int y = ry0 + 1; y < ry1; ++y) {
        for (int x = rx0 + 1; x < rx1; ++x) {
            const int li = atLocal(x, y);
            if (!safe[li] || locked[li] || mask[li]) continue;
            if (mask[atLocal(x - 1, y)] || mask[atLocal(x + 1, y)] ||
                mask[atLocal(x, y - 1)] || mask[atLocal(x, y + 1)]) {
                halo[li] = 1;
            }
        }
    }

    // Only valid clean interior pixels can seed multi-source BFS or act as Dirichlet boundaries
    std::vector<unsigned char> validSeed(rw * rh, 0);
    std::vector<float> bufR(rw * rh, static_cast<float>(fallbackBg.r));
    std::vector<float> bufG(rw * rh, static_cast<float>(fallbackBg.g));
    std::vector<float> bufB(rw * rh, static_cast<float>(fallbackBg.b));
    std::vector<int> dist(rw * rh, 999999);
    std::queue<std::pair<int, int>> initQ;
    for (int y = ry0; y <= ry1; ++y) {
        for (int x = rx0; x <= rx1; ++x) {
            int li = atLocal(x, y);
            const unsigned char* p = &srcPx[idx(x, y) * 4];
            if (!mask[li] && safe[li] && !locked[li] && validSeedPred(x, y)) {
                validSeed[li] = 1;
                bufR[li] = p[0];
                bufG[li] = p[1];
                bufB[li] = p[2];
                dist[li] = 0;
                initQ.push({x, y});
            }
        }
    }
    static const int dx4[4] = {-1, 1, 0, 0};
    static const int dy4[4] = {0, 0, -1, 1};
    while (!initQ.empty()) {
        auto [cx, cy] = initQ.front();
        initQ.pop();
        int cli = atLocal(cx, cy);
        for (int k = 0; k < 4; ++k) {
            int nx = cx + dx4[k], ny = cy + dy4[k];
            if (nx < rx0 || nx > rx1 || ny < ry0 || ny > ry1) continue;
            int nli = atLocal(nx, ny);
            if (!mask[nli]) continue;
            if (dist[nli] > dist[cli] + 1) {
                dist[nli] = dist[cli] + 1;
                bufR[nli] = bufR[cli];
                bufG[nli] = bufG[cli];
                bufB[nli] = bufB[cli];
                initQ.push({nx, ny});
            }
        }
    }

    // Harmonic relaxation inside mask with Neumann conditions at !safe and !validSeed (zero black border bleed!)
    std::vector<std::pair<int, int>> maskedCoords;
    maskedCoords.reserve(rw * rh / 4);
    for (int y = ry0; y <= ry1; ++y) {
        for (int x = rx0; x <= rx1; ++x) {
            if (mask[atLocal(x, y)]) maskedCoords.push_back({x, y});
        }
    }
    const float wSor = 1.55f;
    for (int it = 0; it < relaxIters; ++it) {
        for (const auto& [x, y] : maskedCoords) {
            int li = atLocal(x, y);
            float sumR = 0.0f, sumG = 0.0f, sumB = 0.0f;
            int cnt = 0;
            for (int k = 0; k < 4; ++k) {
                int nx = x + dx4[k], ny = y + dy4[k];
                if (nx < rx0 || nx > rx1 || ny < ry0 || ny > ry1) continue;
                int nli = atLocal(nx, ny);
                if (!safe[nli]) continue;
                if (!mask[nli] && !validSeed[nli]) continue;
                sumR += bufR[nli];
                sumG += bufG[nli];
                sumB += bufB[nli];
                ++cnt;
            }
            if (cnt == 0) continue;
            const float inv = 1.0f / static_cast<float>(cnt);
            bufR[li] = bufR[li] + wSor * (sumR * inv - bufR[li]);
            bufG[li] = bufG[li] + wSor * (sumG * inv - bufG[li]);
            bufB[li] = bufB[li] + wSor * (sumB * inv - bufB[li]);
        }
    }

    // Write repaired pixels & alpha into dstPx and patchAlpha
    for (int y = ry0; y <= ry1; ++y) {
        for (int x = rx0; x <= rx1; ++x) {
            int li = atLocal(x, y);
            if (!mask[li] && !halo[li]) continue;
            unsigned char* d = &dstPx[idx(x, y) * 4];
            if (mask[li]) {
                d[0] = static_cast<unsigned char>(std::clamp(std::lround(bufR[li]), 0L, 255L));
                d[1] = static_cast<unsigned char>(std::clamp(std::lround(bufG[li]), 0L, 255L));
                d[2] = static_cast<unsigned char>(std::clamp(std::lround(bufB[li]), 0L, 255L));
                patchAlpha[idx(x, y)] = 255;
            } else if (halo[li] && validSeed[li]) {
                float sumR = 0.0f, sumG = 0.0f, sumB = 0.0f;
                int cnt = 0;
                for (int k = 0; k < 4; ++k) {
                    int nx = x + dx4[k], ny = y + dy4[k];
                    if (nx < rx0 || nx > rx1 || ny < ry0 || ny > ry1) continue;
                    int nli = atLocal(nx, ny);
                    if (!safe[nli]) continue;
                    if (!mask[nli] && !validSeed[nli]) continue;
                    sumR += bufR[nli];
                    sumG += bufG[nli];
                    sumB += bufB[nli];
                    ++cnt;
                }
                if (cnt > 0) {
                    const float inv = 1.0f / static_cast<float>(cnt);
                    d[0] = static_cast<unsigned char>(std::clamp(std::lround(0.42f * d[0] + 0.58f * (sumR * inv)), 0L, 255L));
                    d[1] = static_cast<unsigned char>(std::clamp(std::lround(0.42f * d[1] + 0.58f * (sumG * inv)), 0L, 255L));
                    d[2] = static_cast<unsigned char>(std::clamp(std::lround(0.42f * d[2] + 0.58f * (sumB * inv)), 0L, 255L));
                    patchAlpha[idx(x, y)] = std::max<unsigned char>(patchAlpha[idx(x, y)], 180);
                }
            }
        }
    }
}

nlohmann::json arr4(int x, int y, int w, int h) {
    return nlohmann::json::array({x, y, w, h});
}

} // namespace

int main() {
    SetTraceLogLevel(LOG_WARNING);
    const fs::path root = R"(C:\Users\avkj1\CardWarsProto)";
    const fs::path cache = root / "build/data/img_cache";
    const fs::path patchDir = root / "build/data/card_pt_patches";
    const fs::path previewDir = R"(C:\Users\avkj1\.gemini\antigravity\brain\68f771a2-d89b-4124-80d2-847a5dc88463\scratch\clean_samples)";
    fs::create_directories(patchDir);
    fs::create_directories(previewDir);

    auto cardsArr = nlohmann::json::parse(readAll(root / "build/data/cards_cache.json"));
    auto parsed = cw::parseCardArray(cardsArr);
    auto pt = nlohmann::json::parse(readAll(root / "build/data/pt_br.json"));
    cw::applyTranslations(parsed.cards, pt);

    nlohmann::json layoutOut = nlohmann::json::object();
    layoutOut["version"] = 1;
    layoutOut["width"] = kW;
    layoutOut["height"] = kH;
    nlohmann::json cardsJson = nlohmann::json::object();

    int processed = 0;
    std::uintmax_t totalPatchBytes = 0;

    // Sample IDs to export cleaned backgrounds (including previously audited smudge/edge suspects)
    const std::vector<int> sampleIds = {1, 4, 8, 18, 22, 24, 28, 29, 30, 44, 56, 64, 75, 100, 110, 113, 114, 116, 128, 151, 162, 176, 179, 192, 261, 307, 343, 348, 365, 385, 407, 410, 418, 573, 590, 591, 594, 599, 600, 605, 613, 615, 616, 634, 647, 670, 714, 726, 727, 753, 767, 777, 780, 797};

    for (const auto& c : parsed.cards) {
        std::string rel = !c.imagePath.empty() ? c.imagePath : c.smallImagePath;
        if (rel.empty()) continue;
        fs::path qoiPath = cache / (cw::ImageCache::cacheFileName(rel) + "__full1.qoi");
        if (!fs::exists(qoiPath)) {
            if (!c.smallImagePath.empty() && rel != c.smallImagePath) {
                qoiPath = cache / (cw::ImageCache::cacheFileName(c.smallImagePath) + "__full1.qoi");
            }
            if (!fs::exists(qoiPath)) continue;
        }

        Image img = LoadImage(qoiPath.string().c_str());
        if (!img.data) continue;
        if (img.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        cw::trimToCard(img);
        if (img.width != kW || img.height != kH) ImageResize(&img, kW, kH);

        std::vector<unsigned char> orig(kW * kH * 4);
        std::memcpy(orig.data(), img.data, orig.size());
        unsigned char* dst = static_cast<unsigned char*>(img.data);
        std::vector<unsigned char> patchAlpha(kW * kH, 0);

        nlohmann::json entry = nlohmann::json::object();
        std::vector<RectI> subRects;

        if (c.type == cw::CardType::Creature || c.type == cw::CardType::Spell || c.type == cw::CardType::Building) {
            entry["tpl"] = "std";
            const bool cleanTitle = !c.namePt.empty();
            const bool isCreature = (c.type == cw::CardType::Creature);
            const bool lightRules = (c.landscape == cw::LandscapeType::UselessSwamp);
            entry["light"] = lightRules;

            if (cleanTitle) {
                const ColorRGB tbg = regionMedian(orig.data(), 184, 34, 356, 54,
                    [&](int x, int y) { return luma(orig.data(), x, y) > 105; });
                const int tbgLum = (299 * tbg.r + 587 * tbg.g + 114 * tbg.b) / 1000;

                // Measure per-card right faction circle arc (cx, cy, r) so long titles reaching x=382..392 erase cleanly without nicking the rim.
                int circCx = 428, circCy = 35, circR = 45;
                {
                    float bestScore = -1.0f;
                    static constexpr float kPi = 3.14159265f;
                    for (int cy = 32; cy <= 40; ++cy) {
                        for (int cx = 426; cx <= 435; ++cx) {
                            for (int r = 46; r >= 33; --r) {
                                int totRim = 0, darkRim = 0;
                                int totOut = 0, clearOut = 0;
                                for (int k = 0; k < 17; ++k) {
                                    const float a = (135.0f + static_cast<float>(k) * (85.0f / 16.0f)) * (kPi / 180.0f);
                                    const float cs = std::cos(a), sn = std::sin(a);
                                    bool hit = false;
                                    for (int dr = -1; dr <= 1; ++dr) {
                                        const int px = static_cast<int>(std::lround(cx + (r + dr) * cs));
                                        const int py = static_cast<int>(std::lround(cy + (r + dr) * sn));
                                        if (px >= 375 && px < kW && py >= 16 && py <= 68 && luma(orig.data(), px, py) < 115) {
                                            hit = true;
                                            break;
                                        }
                                    }
                                    const int rx = static_cast<int>(std::lround(cx + r * cs));
                                    const int ry = static_cast<int>(std::lround(cy + r * sn));
                                    if (rx >= 375 && rx < kW && ry >= 16 && ry <= 68) {
                                        ++totRim;
                                        if (hit) ++darkRim;
                                    }
                                    // Verify left exterior inside the banner (y=28..56) is bright background, not dark smoke or letter core
                                    const int ox = static_cast<int>(std::lround(cx + (r + 3) * cs));
                                    const int oy = static_cast<int>(std::lround(cy + (r + 3) * sn));
                                    if (ox >= 372 && ox <= 425 && oy >= 28 && oy <= 56) {
                                        ++totOut;
                                        if (luma(orig.data(), ox, oy) >= 120) ++clearOut;
                                    }
                                }
                                if (totRim < 12 || totOut < 5) continue;
                                const float rimFrac = static_cast<float>(darkRim) / static_cast<float>(totRim);
                                const float outFrac = static_cast<float>(clearOut) / static_cast<float>(totOut);
                                if (rimFrac >= 0.72f && outFrac >= 0.55f) {
                                    // Prefer outermost crisp ring fitting banner geometry
                                    const float score = rimFrac * 2.0f + outFrac + static_cast<float>(r) * 0.015f;
                                    if (score > bestScore) {
                                        bestScore = score;
                                        circCx = cx;
                                        circCy = cy;
                                        circR = r;
                                    }
                                }
                            }
                        }
                    }
                }

                // Banner top is y=28; scroll tip sits at x<176,y<29 / x<156,y<30.
                const int titleY0 = 28;
                int titleY1 = 64;
                for (int y = 60; y <= 66; ++y) {
                    int tot = 0, nonInk = 0, match = 0;
                    for (int x = 158; x <= 376; x += 2) {
                        if (x >= 225 && x <= 295) continue;
                        const int dxC = x - circCx, dyC = y - circCy;
                        if (dxC * dxC + dyC * dyC <= (circR + 2) * (circR + 2)) continue;
                        ++tot;
                        const int lum = luma(orig.data(), x, y);
                        if (lum >= 108) {
                            ++nonInk;
                            if (manhattan(orig.data(), x, y, tbg) <= 46) ++match;
                        }
                    }
                    const bool allDarkWall = (tot > 0 && static_cast<float>(nonInk) / static_cast<float>(tot) < 0.22f);
                    const bool nonBannerSky = (nonInk > 0 && static_cast<float>(match) / static_cast<float>(nonInk) < 0.25f);
                    if (allDarkWall || (y >= 62 && nonBannerSky)) {
                        titleY1 = std::clamp(y - 1, 60, 65);
                        break;
                    }
                }

                auto inTitleCoreBounds = [&](int x, int y, int maxY) {
                    if (y < titleY0 || y > maxY) return false;
                    if (x < 133 || x > 398) return false;
                    if (x < 176 && y < 30) return false;
                    if (x < 156 && y < 31) return false;
                    const int dxL = x - 78, dyL = y - 68;
                    if (dxL * dxL + dyL * dyL <= 58 * 58) return false;
                    const int dxC = x - circCx, dyC = y - circCy;
                    if (dxC * dxC + dyC * dyC <= (circR + 1) * (circR + 1)) return false;
                    return true;
                };

                // Trace connected title descenders (g, j, p, q, y) cleanly into y = titleY1+1..67 when narrow & surrounded by banner cream
                constexpr int kTR0 = 26, kTR1 = 68, kTC0 = 130, kTC1 = 400;
                constexpr int kTW = kTC1 - kTC0 + 1, kTH = kTR1 - kTR0 + 1;
                std::vector<unsigned char> descPix(static_cast<std::size_t>(kTW * kTH), 0);
                std::vector<unsigned char> descSafe(static_cast<std::size_t>(kTW * kTH), 0);
                auto dIdx = [&](int x, int y) { return (y - kTR0) * kTW + (x - kTC0); };
                if (titleY1 < 67) {
                    std::queue<std::pair<int, int>> dq;
                    for (int y = std::max(titleY0, titleY1 - 2); y <= titleY1; ++y) {
                        for (int x = 136; x <= 394; ++x) {
                            if (!inTitleCoreBounds(x, y, titleY1)) continue;
                            if (luma(orig.data(), x, y) < std::min(134, tbgLum - 40)) {
                                descPix[dIdx(x, y)] = 1;
                                dq.push({x, y});
                            }
                        }
                    }
                    static const int dx8[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
                    static const int dy8[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
                    while (!dq.empty()) {
                        auto [cx, cy] = dq.front();
                        dq.pop();
                        for (int k = 0; k < 8; ++k) {
                            const int nx = cx + dx8[k], ny = cy + dy8[k];
                            if (ny <= titleY1 || ny > 67 || nx < 136 || nx > 394) continue;
                            if (!inTitleCoreBounds(nx, ny, 67)) continue;
                            const int di = dIdx(nx, ny);
                            if (descPix[di]) continue;
                            const int nl = luma(orig.data(), nx, ny);
                            if (nl >= std::min(138, tbgLum - 38)) continue;
                            // Check narrow ink run & bright banner surroundings on row ny
                            int runW = 1;
                            for (int sx = nx - 1; sx >= std::max(136, nx - 15) && luma(orig.data(), sx, ny) < 140; --sx) ++runW;
                            for (int sx = nx + 1; sx <= std::min(394, nx + 15) && luma(orig.data(), sx, ny) < 140; ++sx) ++runW;
                            if (runW > 14) continue;
                            int sTot = 0, sMatch = 0;
                            for (int sx = std::max(136, nx - 14); sx <= std::min(394, nx + 14); ++sx) {
                                if (!inTitleCoreBounds(sx, ny, 67)) continue;
                                ++sTot;
                                const int sl = luma(orig.data(), sx, ny);
                                if (sl >= 120 && manhattan(orig.data(), sx, ny, tbg) <= 52) ++sMatch;
                            }
                            if (sTot > 0 && static_cast<float>(sMatch) / static_cast<float>(sTot) >= 0.42f) {
                                descPix[di] = 1;
                                dq.push({nx, ny});
                            }
                        }
                    }
                    for (int y = titleY1 + 1; y <= 67; ++y) {
                        for (int x = 136; x <= 394; ++x) {
                            if (!descPix[dIdx(x, y)]) continue;
                            for (int oy = -2; oy <= 2; ++oy) {
                                for (int ox = -2; ox <= 2; ++ox) {
                                    const int rx = x + ox, ry = y + oy;
                                    if (rx >= 134 && rx <= 397 && ry >= titleY1 + 1 && ry <= 67 && inTitleCoreBounds(rx, ry, 67)) {
                                        descSafe[dIdx(rx, ry)] = 1;
                                    }
                                }
                            }
                        }
                    }
                }

                auto inTitlePoly = [&](int x, int y) {
                    if (y <= titleY1) return inTitleCoreBounds(x, y, titleY1);
                    if (y > 67 || x < kTC0 || x > kTC1) return false;
                    return descSafe[dIdx(x, y)] != 0;
                };
                auto guardTitle = std::function<bool(int, int)>{};
                LocalBgField tField;
                tField.build(orig.data(), 130, 24, 398, 69, inTitlePoly, false, tbg);
                cleanPolygon(orig.data(), dst, patchAlpha, 130, 24, 398, 69, inTitlePoly,
                    [&](int x, int y) {
                        const ColorRGB b = tField.sample(x, y);
                        const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                        const int lum = luma(orig.data(), x, y);
                        return lum < std::min(138, bLum - 40);
                    },
                    [&](int x, int y) {
                        const ColorRGB b = tField.sample(x, y);
                        const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                        return luma(orig.data(), x, y) < bLum - 20;
                    },
                    [&](int x, int y) { return luma(orig.data(), x, y) >= std::max(85, tbgLum - 38); },
                    tbg, guardTitle, 2, 28);
                entry["titleBox"] = arr4(142, titleY0, 230, std::max(28, titleY1 - titleY0 + 1));
                subRects.push_back({130, 24, 270, 46});
                int titleRes = 0;
                for (int y = 31; y <= 66; ++y) {
                    for (int x = 140; x <= 394; ++x) {
                        if (!inTitleCoreBounds(x, y, 66)) continue;
                        const int dxC = x - circCx, dyC = y - circCy;
                        if (dxC * dxC + dyC * dyC <= (circR + 3) * (circR + 3)) continue;
                        if (y <= titleY1 && luma(dst, x, y) < 105 && luma(dst, x, y) < tbgLum - 50) ++titleRes;
                    }
                }
                if (titleRes > 8) {
                    std::cout << "  AUDIT title id=" << c.id << " (" << c.name << ") y=" << titleY0 << ".." << titleY1
                              << " circ=(" << circCx << "," << circCy << ",r=" << circR << ") titleRes=" << titleRes << "\n";
                }
            }

            const auto rgbDist = [](ColorRGB a, ColorRGB b) {
                return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
            };
            const ColorRGB tybg = regionMedian(orig.data(), 60, 424, 420, 438,
                [&](int x, int y) { return luma(orig.data(), x, y) > 120; });
            const int tyLum = (299 * tybg.r + 587 * tybg.g + 114 * tybg.b) / 1000;
            const ColorRGB rbg = regionMedian(orig.data(), 70, 474, 410, 558);

            // Detect per-card Type top/bottom and Rules inner side walls so strips never overlap art or borders
            int typeY0 = 415;
            for (int y = 430; y >= 410; --y) {
                int rLum = 0;
                const ColorRGB rc = rowColorQ(orig.data(), 60, 420, y, 0.72f, &rLum);
                if (rgbDist(rc, tybg) > 36 || rLum < tyLum - 40) {
                    typeY0 = std::clamp(y + 1, 414, 421);
                    break;
                }
            }
            int typeY1 = 447;
            for (int y = 432; y <= 454; ++y) {
                const ColorRGB rc = rowColorQ(orig.data(), 60, 420, y, 0.72f);
                const bool crossedRules = (rgbDist(tybg, rbg) > 25) && (rgbDist(rc, rbg) + 6 < rgbDist(rc, tybg));
                if (rgbDist(rc, tybg) > 32 || crossedRules) {
                    typeY1 = std::clamp(y - 1, 443, 450);
                    break;
                }
            }
            const int rulesY0 = typeY1 + 1;

            int boxX0 = 24, boxX1 = 455;
            for (int x = 240; x >= 17; --x) {
                const ColorRGB cc = colColorQ(orig.data(), x, std::max(rulesY0 + 6, 462), 566, lightRules ? 0.30f : 0.72f);
                if (rgbDist(cc, rbg) > 42) { boxX0 = std::clamp(x + 2, 22, 32); break; }
            }
            for (int x = 240; x <= 463; ++x) {
                const ColorRGB cc = colColorQ(orig.data(), x, std::max(rulesY0 + 6, 462), 566, lightRules ? 0.30f : 0.72f);
                if (rgbDist(cc, rbg) > 42) { boxX1 = std::clamp(x - 2, 448, 457); break; }
            }

            // Measured Type ribbon: flush above Rules box with zero bleed across seam
            auto inTypePoly = [&](int x, int y) {
                return x >= boxX0 && x <= boxX1 && y >= typeY0 && y <= typeY1;
            };
            LocalBgField tyField;
            tyField.build(orig.data(), 20, 412, 460, 452, inTypePoly, false, tybg);
            cleanPolygon(orig.data(), dst, patchAlpha, 20, 412, 460, 452, inTypePoly,
                [&](int x, int y) {
                    const ColorRGB b = tyField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    return luma(orig.data(), x, y) < bLum - 38 || manhattan(orig.data(), x, y, b) > 64;
                },
                [&](int x, int y) { return manhattan(orig.data(), x, y, tyField.sample(x, y)) > 24; },
                [&](int x, int y) { return luma(orig.data(), x, y) >= std::max(105, tyLum - 38); },
                tybg, {}, 2, 22);
            entry["typeBox"] = arr4(std::max(28, boxX0 + 4), typeY0, std::min(424, boxX1 - boxX0 - 8), std::max(24, typeY1 - typeY0 + 1));
            subRects.push_back({22, 413, 436, 39});

            // Measured Rules box: starts at rulesY0, full ATK/DEF dome superellipse protection, copyright protection
            auto inRulesPoly = [&](int x, int y) {
                if (x < boxX0 || x > boxX1 || y < rulesY0 || y > 615) return false;
                if (isCreature && y >= 584) {
                    const float dxL = std::max(0.0f, static_cast<float>(x - 10)) / 115.0f;
                    const float dxR = std::max(0.0f, static_cast<float>(470 - x)) / 115.0f;
                    const float dyD = std::max(0.0f, static_cast<float>(670 - y)) / 84.0f;
                    const float dyPow = std::pow(dyD, 2.2f);
                    if (std::pow(dxL, 2.2f) + dyPow <= 1.0f || std::pow(dxR, 2.2f) + dyPow <= 1.0f) return false;
                }
                if (y >= 607 && x >= 302 && x <= 368) return false; // preserve set emblem & 2v2 badge
                return true;
            };
            LocalBgField rField;
            rField.build(orig.data(), 20, 444, 460, 618, inRulesPoly, lightRules, rbg);
            cleanPolygon(orig.data(), dst, patchAlpha, 20, 444, 460, 618, inRulesPoly,
                [&](int x, int y) {
                    const ColorRGB b = rField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    const int lum = luma(orig.data(), x, y);
                    if (lightRules) return lum > bLum + 26 || manhattan(orig.data(), x, y, b) > 46;
                    return lum < bLum - 34 || manhattan(orig.data(), x, y, b) > 48;
                },
                [&](int x, int y) { return manhattan(orig.data(), x, y, rField.sample(x, y)) > 22; },
                [&](int x, int y) {
                    const ColorRGB b = rField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    const int lum = luma(orig.data(), x, y);
                    if (lightRules) return lum <= bLum + 22 && lum >= 75;
                    return lum >= std::max(85, bLum - 35);
                },
                rbg, {}, 2, 42);
            entry["rulesBox"] = arr4(std::max(34, boxX0 + 10), rulesY0 + 2, std::min(412, boxX1 - boxX0 - 20), 614 - rulesY0);
            subRects.push_back({20, 444, 440, 174});

            // Leftover residue self-audit on cleaned Type/Rules interior
            int typeRes = 0, rulesRes = 0;
            for (int y = typeY0 + 2; y <= typeY1 - 2; ++y)
                for (int x = 50; x <= 430; ++x)
                    if (luma(dst, x, y) < std::max(85, tyLum - 60)) ++typeRes;
            if (!lightRules) {
                const int rLum = (299 * rbg.r + 587 * rbg.g + 114 * rbg.b) / 1000;
                for (int y = rulesY0 + 4; y <= 575; ++y)
                    for (int x = 34; x <= 445; ++x)
                        if (luma(dst, x, y) < std::max(70, rLum - 65)) ++rulesRes;
            }
            if (typeRes > 15 || rulesRes > 15) {
                std::cout << "  AUDIT std id=" << c.id << " (" << c.name << ") typeRes=" << typeRes << " rulesRes=" << rulesRes << "\n";
            }
        } else if (c.type == cw::CardType::Hero) {
            entry["tpl"] = "hero";
            entry["light"] = false;
            if (!c.namePt.empty()) {
                const ColorRGB htbg = regionMedian(orig.data(), 36, 24, 420, 68,
                    [&](int x, int y) { return luma(orig.data(), x, y) > 175; });
                int hTitleY1 = 74;
                for (int y = 60; y <= 84; ++y) {
                    int lumQ = 0;
                    rowColorQ(orig.data(), 30, 430, y, 0.65f, &lumQ);
                    if (lumQ < 155) { hTitleY1 = std::clamp(y - 2, 64, 78); break; }
                }
                auto inHTitle = [&](int x, int y) { return x >= 16 && x <= 444 && y >= 18 && y <= hTitleY1; };
                LocalBgField htField;
                htField.build(orig.data(), 14, 15, 448, 82, inHTitle, false, htbg);
                cleanPolygon(orig.data(), dst, patchAlpha, 14, 15, 448, 82, inHTitle,
                    [&](int x, int y) {
                        const ColorRGB b = htField.sample(x, y);
                        const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                        return luma(orig.data(), x, y) < bLum - 40;
                    },
                    [&](int x, int y) {
                        const ColorRGB b = htField.sample(x, y);
                        const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                        const int lum = luma(orig.data(), x, y);
                        return lum < bLum - 20 && lum < 185;
                    },
                    [&](int x, int y) { return luma(orig.data(), x, y) >= 175; },
                    htbg, [&](int, int y) { return y <= 16 || y >= hTitleY1 + 2; }, 2, 28);
                entry["titleBox"] = arr4(26, 20, 412, std::max(38, hTitleY1 - 22));
                subRects.push_back({16, 16, 430, 66});
                int heroTitleRes = 0;
                for (int y = 24; y <= hTitleY1; ++y)
                    for (int x = 24; x <= 436; ++x)
                        if (luma(dst, x, y) < 105) ++heroTitleRes;
                if (heroTitleRes > 8) {
                    std::cout << "  AUDIT heroTitle id=" << c.id << " (" << c.name << ") y=.." << hTitleY1 << " res=" << heroTitleRes << "\n";
                }
            }
            const ColorRGB hrbg = regionMedian(orig.data(), 30, 526, 440, 616,
                [&](int x, int y) { return luma(orig.data(), x, y) > 175; });
            int hRulesY0 = 516;
            for (int y = 550; y >= 506; --y) {
                int lumQ = 0;
                rowColorQ(orig.data(), 24, 456, y, 0.42f, &lumQ);
                if (lumQ < 172) { hRulesY0 = std::clamp(y + 2, 512, 532); break; }
            }
            auto inHRules = [&](int x, int y) { return x >= 14 && x <= 466 && y >= hRulesY0 && y <= 630; };
            LocalBgField hrField;
            hrField.build(orig.data(), 11, 510, 469, 634, inHRules, false, hrbg);
            cleanPolygon(orig.data(), dst, patchAlpha, 11, 510, 469, 634, inHRules,
                [&](int x, int y) {
                    const ColorRGB b = hrField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    return luma(orig.data(), x, y) < bLum - 40;
                },
                [&](int x, int y) {
                    const ColorRGB b = hrField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    const int lum = luma(orig.data(), x, y);
                    return lum < bLum - 20 && lum < 185;
                },
                [&](int x, int y) { return luma(orig.data(), x, y) >= 175; },
                hrbg, [&](int, int y) { return y <= hRulesY0 - 2 || y >= 633; }, 2, 32);
            entry["rulesBox"] = arr4(26, hRulesY0 + 2, 428, std::max(80, 628 - hRulesY0));
            subRects.push_back({12, 512, 456, 121});

        } else if (c.type == cw::CardType::Teamwork) {
            entry["tpl"] = "teamwork";
            const bool lightRules = (c.landscape == cw::LandscapeType::UselessSwamp);
            entry["light"] = lightRules;
            if (!c.namePt.empty()) {
                auto inTwTitle = [&](int x, int y) { return x >= 420 && x <= 455 && y >= 132 && y <= 548; };
                const ColorRGB tbg = regionMedian(orig.data(), 422, 140, 450, 520,
                    [&](int x, int y) { return luma(orig.data(), x, y) > 110; });
                LocalBgField tField;
                tField.build(orig.data(), 417, 126, 458, 554, inTwTitle, false, tbg);
                cleanPolygon(orig.data(), dst, patchAlpha, 417, 126, 458, 554, inTwTitle,
                    [&](int x, int y) {
                        const ColorRGB b = tField.sample(x, y);
                        return luma(orig.data(), x, y) < 120 || manhattan(orig.data(), x, y, b) > 64;
                    },
                    [&](int x, int y) { return manhattan(orig.data(), x, y, tField.sample(x, y)) > 26; },
                    [&](int x, int y) { return luma(orig.data(), x, y) >= 95; },
                    tbg, [&](int x, int y) { return x <= 418 || x >= 457 || y <= 128 || y >= 552; }, 3, 26);
                entry["titleBox"] = arr4(421, 134, 33, 412);
                subRects.push_back({418, 130, 39, 420});
            }
            auto inTwType = [&](int x, int y) { return x >= 122 && x <= 155 && y >= 32 && y <= 646; };
            const ColorRGB tybg = regionMedian(orig.data(), 126, 50, 150, 630,
                [&](int x, int y) { return luma(orig.data(), x, y) > 120; });
            LocalBgField tyField;
            tyField.build(orig.data(), 119, 26, 158, 652, inTwType, false, tybg);
            cleanPolygon(orig.data(), dst, patchAlpha, 119, 26, 158, 652, inTwType,
                [&](int x, int y) {
                    const ColorRGB b = tyField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    return luma(orig.data(), x, y) < bLum - 38 || manhattan(orig.data(), x, y, b) > 64;
                },
                [&](int x, int y) { return manhattan(orig.data(), x, y, tyField.sample(x, y)) > 24; },
                [&](int x, int y) { return luma(orig.data(), x, y) >= 100; },
                tybg, {}, 3, 24);
            entry["typeBox"] = arr4(122, 28, 32, 624);
            subRects.push_back({120, 28, 37, 624});

            auto inTwRules = [&](int x, int y) { return x >= 46 && x <= 119 && y >= 32 && y <= 646; };
            const ColorRGB rbg = regionMedian(orig.data(), 56, 60, 112, 600);
            LocalBgField rField;
            rField.build(orig.data(), 43, 26, 122, 652, inTwRules, lightRules, rbg);
            cleanPolygon(orig.data(), dst, patchAlpha, 43, 26, 122, 652, inTwRules,
                [&](int x, int y) {
                    const ColorRGB b = rField.sample(x, y);
                    const int bLum = (299 * b.r + 587 * b.g + 114 * b.b) / 1000;
                    const int lum = luma(orig.data(), x, y);
                    if (lightRules) return lum > bLum + 26 || manhattan(orig.data(), x, y, b) > 46;
                    return lum < bLum - 34 || manhattan(orig.data(), x, y, b) > 48;
                },
                [&](int x, int y) { return manhattan(orig.data(), x, y, rField.sample(x, y)) > 20; },
                [&](int x, int y) {
                    const int lum = luma(orig.data(), x, y);
                    return lightRules ? (lum >= 70 && lum <= 190) : (lum >= 85);
                },
                rbg, {}, 3, 42);
            entry["rulesBox"] = arr4(48, 30, 70, 620);
            subRects.push_back({44, 28, 77, 624});

        } else if (c.type == cw::CardType::Landscape) {
            entry["tpl"] = "landscape";
            entry["light"] = false;
            entry["landscapeId"] = static_cast<int>(c.landscape);
            // White ribbon "Landscape": y in [532..561], black divider line y=563..565, circle ~(416, 548) r=55
            auto outFactionCircle = [](int x, int y) {
                int dx = x - 416, dy = y - 548;
                return dx * dx + dy * dy > 55 * 55;
            };
            auto inLType = [&](int x, int y) { return x >= 22 && x <= 363 && y >= 532 && y <= 561 && outFactionCircle(x, y); };
            const ColorRGB wbg = regionMedian(orig.data(), 30, 536, 330, 558);
            cleanPolygon(orig.data(), dst, patchAlpha, 16, 530, 372, 563, inLType,
                [&](int x, int y) { return luma(orig.data(), x, y) < 135 || manhattan(orig.data(), x, y, wbg) > 75; },
                [&](int x, int y) { return manhattan(orig.data(), x, y, wbg) > 24; },
                [&](int x, int y) { return luma(orig.data(), x, y) >= 130; },
                wbg, {}, 2, 24);
            entry["typeBox"] = arr4(24, 533, 326, 28);

            // Colored bottom panel "Blue Plains" etc.: y in [569..632] (divider y<=566, copyright y>=638)
            auto inLTitle = [&](int x, int y) { return x >= 24 && x <= 456 && y >= 569 && y <= 632 && outFactionCircle(x, y); };
            const ColorRGB lbg = regionMedian(orig.data(), 32, 572, 440, 628,
                [&](int x, int y) { return luma(orig.data(), x, y) > 70 && luma(orig.data(), x, y) < 235; });
            cleanPolygon(orig.data(), dst, patchAlpha, 18, 566, 462, 636, inLTitle,
                [&](int x, int y) {
                    int l = luma(orig.data(), x, y);
                    return l < 96 || l > 212 || manhattan(orig.data(), x, y, lbg) > 58;
                },
                [&](int x, int y) { return manhattan(orig.data(), x, y, lbg) > 22; },
                [&](int x, int y) {
                    int l = luma(orig.data(), x, y);
                    return l >= 75 && l <= 230;
                },
                lbg, {}, 2, 34);
            entry["titleBox"] = arr4(24, 570, 430, 62);
            subRects.push_back({18, 530, 444, 107});
        } else {
            UnloadImage(img);
            continue;
        }

        // Pack all subRects into one minimal stacked RGBA PNG (only cleaned pixels non-zero alpha!)
        if (!subRects.empty()) {
            int maxW = 1, sumH = 0;
            for (const RectI& sr : subRects) {
                maxW = std::max(maxW, sr.w);
                sumH += sr.h;
            }
            Image patchImg = GenImageColor(maxW, sumH, BLANK);
            unsigned char* pp = static_cast<unsigned char*>(patchImg.data);
            nlohmann::json patchesJson = nlohmann::json::array();
            int curSy = 0;
            for (const RectI& sr : subRects) {
                for (int dy = 0; dy < sr.h; ++dy) {
                    for (int dx = 0; dx < sr.w; ++dx) {
                        int sx = sr.x + dx, sy = sr.y + dy;
                        unsigned char a = patchAlpha[idx(sx, sy)];
                        if (a == 0) continue;
                        const unsigned char* sPx = &dst[idx(sx, sy) * 4];
                        unsigned char* outPx = &pp[((curSy + dy) * maxW + dx) * 4];
                        outPx[0] = sPx[0];
                        outPx[1] = sPx[1];
                        outPx[2] = sPx[2];
                        outPx[3] = a;
                    }
                }
                patchesJson.push_back({{"dx", sr.x}, {"dy", sr.y}, {"w", sr.w}, {"h", sr.h}, {"sy", curSy}});
                curSy += sr.h;
            }
            entry["patches"] = patchesJson;
            const fs::path pPath = patchDir / (std::to_string(c.id) + ".png");
            ExportImage(patchImg, pPath.string().c_str());
            totalPatchBytes += fs::file_size(pPath);
            UnloadImage(patchImg);
        }

        if (std::find(sampleIds.begin(), sampleIds.end(), c.id) != sampleIds.end()) {
            ExportImage(img, (previewDir / (std::to_string(c.id) + "_clean.png")).string().c_str());
        }

        cardsJson[std::to_string(c.id)] = entry;
        ++processed;
        UnloadImage(img);
    }

    layoutOut["cards"] = cardsJson;
    {
        std::ofstream out(root / "build/data/card_pt_layout.json", std::ios::binary | std::ios::trunc);
        out << layoutOut.dump();
    }

    std::cout << "Generated patches for " << processed << " cards, total PNG size = "
              << (totalPatchBytes / 1024.0 / 1024.0) << " MB (" << totalPatchBytes << " bytes)\n";
    return 0;
}
