#pragma once
// Finds the printed card inside a scan. Some scans (all the Heroes, a few other cards) come with the scanner's surroundings:
// flat black bars above and below the card (the scan was padded to fit the card's proportions) and a strip of white paper, with the
// card's own black outline after it, on the left and right. Drawn as they are, that border shows around the card on the table and in
// the zoom, and the card looks cut off and misaligned.
//
// findCardBox() measures it; trimToCard() crops to it and stretches the result back to the size the scan had, so every card keeps
// the same proportions on the table. (A Hero scan is squashed by about 5% once its black bars are removed; the stretch gives the
// card back the shape of a printed card.) A scan that is already tight is returned untouched.
//
// What is cut, and what never is:
//   - flat black or white lines at the top and bottom (padding), on every scan;
//   - a strip of white paper at the very edge of the left or right side, on every scan (a card's own frame is coloured, never white);
//   - on the padded scans only (the ones that have tall bars: the Heroes), the paper and the outline's outer fringe on both sides.
// Header only and free of any window or file access: the game and tools/scanedges share it.
#include <algorithm>
#include <cmath>

#include "raylib.h"

namespace cw {

struct CardBox {
    int x = 0, y = 0, w = 0, h = 0;
    bool trimmed(int imageW, int imageH) const { return x > 0 || y > 0 || w < imageW || h < imageH; }
};

namespace cardtrim {

// mean / sd: luminance; chroma: how coloured the line is (max - min of the channels), near 0 for white paper and the scanner bed.
struct Line {
    float mean = 0, sd = 0, chroma = 0;
};

struct Accum {
    double sum = 0, sq = 0, chroma = 0;
    void add(const unsigned char* p) {
        const double l = (p[0] * 299 + p[1] * 587 + p[2] * 114) / 1000.0;
        sum += l;
        sq += l * l;
        chroma += std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]});
    }
    Line line(int n) const {
        const double count = std::max(1, n), mean = sum / count;
        return Line{static_cast<float>(mean), static_cast<float>(std::sqrt(std::max(0.0, sq / count - mean * mean))), static_cast<float>(chroma / count)};
    }
};

// Statistics of one row over [from, to) of x, or of one column over [from, to) of y. `px` is RGBA8.
inline Line rowLine(const unsigned char* px, int w, int y, int from, int to) {
    Accum a;
    for (int x = from; x < to; ++x) a.add(px + (static_cast<long>(y) * w + x) * 4);
    return a.line(to - from);
}

inline Line colLine(const unsigned char* px, int w, int x, int from, int to) {
    Accum a;
    for (int y = from; y < to; ++y) a.add(px + (static_cast<long>(y) * w + x) * 4);
    return a.line(to - from);
}

// A flat black (or flat white) line: scanner bed or padding, never picture.
inline bool flatBar(Line l) { return (l.mean < 16.0f && l.sd < 12.0f) || (l.mean > 244.0f && l.sd < 6.0f); }
// Blank paper: light and colourless.
inline bool paperLine(Line l) { return l.mean > 205.0f && l.chroma < 14.0f; }

// Number of flat lines at the start of a side. `at(i)` gives the statistics of the i-th line counted from that side.
template <typename At>
int barCut(At at, int limit) {
    int n = 0;
    while (n < limit && flatBar(at(n))) ++n;
    return n;
}

// Lines of blank paper at the very edge of a side (plus one half-paper line when the paper fades into the card).
template <typename At>
int paperEdgeCut(At at, int limit) {
    int n = 0;
    while (n < limit && paperLine(at(n))) ++n;
    if (n < 4) return 0;                       // a line or two of pale pixels is not a margin
    if (n < limit && at(n).mean > 170.0f && at(n).chroma < 40.0f) ++n;
    return n;
}

// Padded scans: after the bars, a strip of paper (of any tint) followed within `maxMargin` lines by the thin dark outline of the card.
// The card starts at the outline's outer edge.
template <typename At>
int outlineCut(At at, int limit, int maxMargin) {
    const int bars = barCut(at, limit);
    int core = -1;   // first line of the outline proper: clearly dark
    for (int i = bars; i < std::min(limit, bars + maxMargin + 4); ++i) {
        if (at(i).mean < 100.0f) { core = i; break; }
    }
    if (core <= bars) return bars;                  // the outline is the first thing there, or there is none
    double brightest = 0;
    for (int i = bars; i < core; ++i) brightest = std::max<double>(brightest, at(i).mean);
    if (brightest < 130.0) return bars;             // nothing pale before the outline
    int run = 0;
    while (core + run < limit + 16 && at(core + run).mean < 100.0f) ++run;
    if (run > 12) return bars;                      // a wide dark band is picture, not an outline
    // the outline fades in over a line or two: its outer edge is where the level passes the middle between the paper and the outline
    const float mid = (static_cast<float>(brightest) + at(core).mean) * 0.5f;
    int edge = core;
    while (edge > bars && at(edge - 1).mean < mid) --edge;
    return edge;
}

} // namespace cardtrim

// `img` must be RGBA8. Returns the whole image when nothing needs cutting.
inline CardBox findCardBox(const Image& img) {
    const CardBox full{0, 0, img.width, img.height};
    if (!img.data || img.width < 64 || img.height < 64 || img.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) return full;
    const auto* px = static_cast<const unsigned char*>(img.data);
    const int w = img.width, h = img.height;
    const int limX = std::max(8, w / 12), limY = std::max(8, h / 12);
    const int margin = std::max(6, w / 30);   // 16 px on a 480 px scan
    // rows are judged over the middle 80 % of the width, columns over the middle 80 % of the height (rounded corners excluded)
    const int cx0 = w / 10, cx1 = w - w / 10;
    const int top = cardtrim::barCut([&](int i) { return cardtrim::rowLine(px, w, i, cx0, cx1); }, limY);
    const int bottom = cardtrim::barCut([&](int i) { return cardtrim::rowLine(px, w, h - 1 - i, cx0, cx1); }, limY);
    const int cy0 = top + (h - top - bottom) / 10, cy1 = h - bottom - (h - top - bottom) / 10;
    auto leftAt = [&](int i) { return cardtrim::colLine(px, w, i, cy0, cy1); };
    auto rightAt = [&](int i) { return cardtrim::colLine(px, w, w - 1 - i, cy0, cy1); };
    int left = cardtrim::paperEdgeCut(leftAt, limX), right = cardtrim::paperEdgeCut(rightAt, limX);
    const int tall = std::max(10, h / 60);                        // 11 px on a 680 px scan
    const bool padded = top >= tall && bottom >= tall;            // tall bars above and below: the padded Hero scans
    if (padded) {
        left = std::max(left, cardtrim::outlineCut(leftAt, limX, margin));
        right = std::max(right, cardtrim::outlineCut(rightAt, limX, margin));
    }
    // A cut of a few pixels is not worth resampling the whole picture (it would only soften it): sides under 4 px stay as they are.
    constexpr int kMinCut = 4;
    const int t = top >= kMinCut ? top : 0, b = bottom >= kMinCut ? bottom : 0, l = left >= kMinCut ? left : 0, r = right >= kMinCut ? right : 0;
    const CardBox box{l, t, w - l - r, h - t - b};
    if (box.w < w * 0.8f || box.h < h * 0.8f) return full;   // implausible: keep the scan as it is
    return box;
}

// Crops to the printed card and returns to the original size. No-op when the scan is already tight.
inline bool trimToCard(Image& img) {
    if (img.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const CardBox box = findCardBox(img);
    if (!box.trimmed(img.width, img.height)) return false;
    const int w = img.width, h = img.height;
    ImageCrop(&img, Rectangle{static_cast<float>(box.x), static_cast<float>(box.y), static_cast<float>(box.w), static_cast<float>(box.h)});
    ImageResize(&img, w, h);
    return true;
}

} // namespace cw
