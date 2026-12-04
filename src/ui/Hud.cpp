#include "ui/Hud.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "rlgl.h"
#include "ui/Theme.hpp"

namespace cw::ui {

namespace {

Skin g_skin = Skin::Menu;

Color mix(Color a, Color b, float k) {
    const auto lerp = [k](unsigned char x, unsigned char y) { return static_cast<unsigned char>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * k)); };
    return Color{lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

Rectangle grow(Rectangle r, float d) { return Rectangle{r.x - d, r.y - d, r.width + 2 * d, r.height + 2 * d}; }

struct Kind {
    Color top, bottom, grain;
};

Kind kindColors(Plank k) {
    switch (k) {
        case Plank::Wood: return {Color{206, 158, 104, 255}, Color{160, 114, 72, 255}, Color{104, 70, 44, 255}};
        case Plank::Dark: return {Color{134, 96, 64, 255}, Color{92, 64, 44, 255}, Color{58, 38, 26, 255}};
        case Plank::Paper: return {Color{255, 247, 222, 255}, Color{238, 222, 180, 255}, Color{200, 176, 130, 255}};
        case Plank::Moss: return {Color{158, 188, 128, 255}, Color{112, 144, 92, 255}, Color{78, 108, 66, 255}};
        case Plank::Gold: return {Color{255, 220, 110, 255}, Color{238, 170, 54, 255}, Color{180, 120, 30, 255}};
        case Plank::Berry: return {Color{230, 98, 88, 255}, Color{172, 54, 58, 255}, Color{120, 34, 38, 255}};
    }
    return {};
}

std::uint32_t hash(float a, float b, float c) {
    std::uint32_t h = 2166136261u;
    for (const float v : {a, b, c}) {
        h ^= static_cast<std::uint32_t>(static_cast<int>(v * 7.0f)) + 0x9E3779B9u;
        h *= 16777619u;
    }
    return h;
}

float unit(std::uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s & 0xFFFFFF) / 16777215.0f;
}

} // namespace

const CabinPalette& cabin() {
    static const CabinPalette p;
    return p;
}

void setSkin(Skin s) { g_skin = s; }
Skin skin() { return g_skin; }

void fillRounded(Rectangle r, float radius, Color top, Color bottom) {
    if (r.width <= 0 || r.height <= 0) return;
    radius = std::max(0.0f, std::min(radius, std::min(r.width, r.height) * 0.5f));
    const int seg = radius < 4.0f ? 2 : (radius < 11.0f ? 4 : 6);
    struct ArcTable {
        std::array<Vector2, 4 * 7> unit{};
        int count = 0;
    };
    auto buildTable = [](int s) {
        ArcTable t;
        auto addArc = [&](float from, float to) {
            for (int i = 0; i <= s; ++i) {
                const float a = (from + (to - from) * static_cast<float>(i) / static_cast<float>(s)) * DEG2RAD;
                t.unit[static_cast<std::size_t>(t.count++)] = Vector2{std::cos(a), std::sin(a)};
            }
        };
        addArc(270, 180);
        addArc(180, 90);
        addArc(90, 0);
        addArc(0, -90);
        return t;
    };
    static const ArcTable kTab2 = buildTable(2);
    static const ArcTable kTab4 = buildTable(4);
    static const ArcTable kTab6 = buildTable(6);
    const ArcTable& tab = (seg == 2) ? kTab2 : (seg == 4 ? kTab4 : kTab6);

    const Vector2 centers[4] = {
        {r.x + radius, r.y + radius},
        {r.x + radius, r.y + r.height - radius},
        {r.x + r.width - radius, r.y + r.height - radius},
        {r.x + r.width - radius, r.y + radius},
    };
    const int perCorner = seg + 1;
    std::array<Vector2, 4 * 7> pts;
    const int n = tab.count;
    for (int i = 0; i < n; ++i) {
        const Vector2 c = centers[i / perCorner];
        const Vector2 u = tab.unit[static_cast<std::size_t>(i)];
        pts[static_cast<std::size_t>(i)] = Vector2{c.x + u.x * radius, c.y + u.y * radius};
    }
    const Texture2D tex = GetShapesTexture();
    const Rectangle src = GetShapesTextureRectangle();
    const float u = (src.x + src.width * 0.5f) / static_cast<float>(tex.width), v = (src.y + src.height * 0.5f) / static_cast<float>(tex.height);
    const auto colorAt = [&](float y) { return mix(top, bottom, std::clamp((y - r.y) / r.height, 0.0f, 1.0f)); };
    const Vector2 centre{r.x + r.width * 0.5f, r.y + r.height * 0.5f};
    const Color cc = colorAt(centre.y);
    rlSetTexture(tex.id);
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < n; ++i) {
        const Vector2 a = pts[static_cast<std::size_t>(i)], b = pts[static_cast<std::size_t>((i + 1) % n)];
        const Color ca = colorAt(a.y), cb = colorAt(b.y);
        rlColor4ub(cc.r, cc.g, cc.b, cc.a); rlTexCoord2f(u, v); rlVertex2f(centre.x, centre.y);
        rlColor4ub(ca.r, ca.g, ca.b, ca.a); rlTexCoord2f(u, v); rlVertex2f(a.x, a.y);
        rlColor4ub(cb.r, cb.g, cb.b, cb.a); rlTexCoord2f(u, v); rlVertex2f(b.x, b.y);
    }
    rlEnd();
    rlSetTexture(0);
}

void plank(Rectangle r, Plank kind, float radius, bool shadow) {
    const CabinPalette& c = cabin();
    const Kind k = kindColors(kind);
    if (shadow) {
#ifdef __ANDROID__
        fillRounded(Rectangle{r.x + 1.0f, r.y + 3.2f, r.width, r.height}, radius + 1, Fade(BLACK, 0.32f), Fade(BLACK, 0.32f));
#else
        fillRounded(Rectangle{r.x + 1.0f, r.y + 4.0f, r.width, r.height}, radius + 1, Fade(BLACK, 0.20f), Fade(BLACK, 0.20f));
        fillRounded(Rectangle{r.x + 0.5f, r.y + 2.0f, r.width, r.height}, radius + 1, Fade(BLACK, 0.18f), Fade(BLACK, 0.18f));
#endif
    }
    fillRounded(grow(r, 2.0f), radius + 2.0f, c.ink, c.ink);
    fillRounded(r, radius, k.top, k.bottom);
    if (r.height >= 12 && r.width >= 16) {   // gloss on the upper edge + subtle warm lower bevel shade
        fillRounded(Rectangle{r.x + 2.5f, r.y + 2.0f, r.width - 5.0f, r.height * 0.36f}, std::max(1.0f, radius - 2.5f), Fade(WHITE, 0.28f), Fade(WHITE, 0.04f));
        if (r.height >= 20) {
            fillRounded(Rectangle{r.x + 2.0f, r.y + r.height - std::min(6.0f, r.height * 0.18f), r.width - 4.0f, std::min(6.0f, r.height * 0.18f) - 1.0f},
                        std::max(1.0f, radius - 3.0f), Fade(BLACK, 0.0f), Fade(c.ink, 0.20f));
        }
    }
    if ((kind == Plank::Wood || kind == Plank::Dark) && r.width > 48 && r.height >= 14) {   // grain strokes, fixed for a given sign
        std::uint32_t s = hash(r.x, r.y, r.width) | 1u;
        for (int i = 0; i < 3; ++i) {
            const float y = r.y + r.height * (0.28f + 0.5f * unit(s));
            const float x0 = r.x + radius + (r.width - 2 * radius) * 0.28f * unit(s);
            const float x1 = std::min(r.x + r.width - radius, x0 + (r.width - 2 * radius) * (0.25f + 0.45f * unit(s)));
            DrawLineEx(Vector2{x0, y}, Vector2{x1, y + (unit(s) - 0.5f) * 1.6f}, 1.0f, Fade(k.grain, 0.15f));
        }
    }
}

void plankRing(Rectangle r, float radius, Color col, float width) {
    const Rectangle outer = grow(r, 1.3f);
    const float roundness = std::min(1.0f, (radius + 1.3f) * 2.0f / std::max(1.0f, std::min(outer.width, outer.height)));
    DrawRectangleRoundedLinesEx(outer, roundness, 10, width, col);
}

void cord(Vector2 from, Vector2 to) {
    const CabinPalette& c = cabin();
    DrawLineEx(from, to, 4.2f, c.ink);
    DrawLineEx(from, to, 2.0f, Color{222, 188, 128, 255});
}

Color signColor(Plank kind) { return kind == Plank::Paper ? cabin().paperInk : cabin().cream; }

void signText(const std::string& s, float x, float y, float size, Plank kind, bool bold, Color fill) {
    const CabinPalette& c = cabin();
    const bool custom = fill.a != 0;
    if (kind == Plank::Paper) {
        text(s, x, y, size, custom ? fill : c.paperInk, bold);
        return;
    }
    textOutlined(s, x, y, size, custom ? fill : c.cream, c.ink, std::max(1.0f, size * 0.085f), bold);
}

void signTextCentered(const std::string& s, float cx, float y, float size, Plank kind, bool bold, Color fill) {
    signText(s, cx - textWidth(s, size, bold) * 0.5f, y, size, kind, bold, fill);
}

void signTextRight(const std::string& s, float rx, float y, float size, Plank kind, bool bold, Color fill) {
    signText(s, rx - textWidth(s, size, bold), y, size, kind, bold, fill);
}

void signLabel(const std::string& s, Rectangle r, float size, Plank kind, bool bold, Color fill) {
    signTextCentered(s, r.x + r.width * 0.5f, r.y + (r.height - size * 1.2f) * 0.5f, size, kind, bold, fill);
}

void heartIcon(float cx, float cy, float size) {
    const CabinPalette& c = cabin();
    const float r = size * 0.27f;
    const auto shape = [&](float grow, Color col) {
        DrawCircleV(Vector2{cx - r, cy - r * 0.5f}, r + grow, col);
        DrawCircleV(Vector2{cx + r, cy - r * 0.5f}, r + grow, col);
        const Vector2 a{cx - size * 0.52f - grow, cy - r * 0.1f}, b{cx, cy + size * 0.5f + grow * 1.4f}, d{cx + size * 0.52f + grow, cy - r * 0.1f};
        DrawTriangle(a, b, d, col);
        DrawTriangle(d, b, a, col);
    };
    shape(1.6f, c.ink);
    shape(0.0f, c.heart);
    DrawCircleV(Vector2{cx - r * 1.1f, cy - r * 0.95f}, r * 0.34f, Fade(WHITE, 0.55f));
}

void inkCardsIcon(float cx, float cy, float size, Color fill) {
    const CabinPalette& c = cabin();
    const float w = size * 0.56f, h = size * 0.78f;
    const Rectangle back{cx - w * 0.78f, cy - h * 0.56f, w, h}, front{cx - w * 0.22f, cy - h * 0.44f, w, h};
    DrawRectangleRounded(grow(back, 1.4f), 0.28f, 4, c.ink);
    DrawRectangleRounded(back, 0.28f, 4, mix(fill, c.ink, 0.35f));
    DrawRectangleRounded(grow(front, 1.4f), 0.28f, 4, c.ink);
    DrawRectangleRounded(front, 0.28f, 4, fill);
    DrawRectangleRounded(Rectangle{front.x + 1.6f, front.y + 1.6f, front.width - 3.2f, front.height * 0.3f}, 0.4f, 4, Fade(WHITE, 0.35f));
}

void discardPileIcon(float cx, float cy, float size) {
    const CabinPalette& c = cabin();
    const float w = size * 0.62f, h = size * 0.82f;
    const Rectangle card{cx - w * 0.5f, cy - h * 0.5f, w, h};
    DrawRectangleRounded(grow(card, 1.4f), 0.28f, 4, c.ink);
    DrawRectangleRounded(card, 0.28f, 4, Color{226, 214, 184, 255});
    const float k = size * 0.14f;
    DrawLineEx(Vector2{cx - k, cy - k * 1.3f}, Vector2{cx + k, cy + k * 1.3f}, 2.6f, c.ink);
    DrawLineEx(Vector2{cx + k, cy - k * 1.3f}, Vector2{cx - k, cy + k * 1.3f}, 2.6f, c.ink);
}

void coinIcon(float cx, float cy, float radius, bool full) {
    const CabinPalette& c = cabin();
    DrawCircleV(Vector2{cx, cy}, radius + 1.8f, c.ink);
    if (full) {
        DrawCircleV(Vector2{cx, cy}, radius, Color{255, 204, 70, 255});
        DrawCircleV(Vector2{cx, cy + radius * 0.18f}, radius * 0.7f, Color{240, 170, 40, 255});
        DrawCircleV(Vector2{cx - radius * 0.3f, cy - radius * 0.34f}, radius * 0.26f, Fade(WHITE, 0.7f));
    } else {
        DrawCircleV(Vector2{cx, cy}, radius, Color{86, 62, 44, 255});
        DrawCircleLinesV(Vector2{cx, cy}, radius * 0.62f, Fade(Color{150, 118, 84, 255}, 0.7f));
    }
}

void pegNumber(float cx, float cy, float radius, const std::string& n, Color fill) {
    const CabinPalette& c = cabin();
    DrawCircleV(Vector2{cx + 0.6f, cy + 1.6f}, radius + 2.0f, Fade(BLACK, 0.28f));
    DrawCircleV(Vector2{cx, cy}, radius + 2.0f, c.ink);
    DrawCircleV(Vector2{cx, cy}, radius, fill);
    DrawCircleV(Vector2{cx - radius * 0.22f, cy - radius * 0.3f}, radius * 0.62f, Fade(WHITE, 0.16f));
    const float size = radius * (n.size() > 2 ? 1.0f : 1.35f);
    textOutlinedCentered(n, cx, cy - size * 0.62f, size, c.cream, c.ink, std::max(1.0f, size * 0.09f), true);
}

void healthBar(Rectangle r, float fraction, Color fillColor) {
    const CabinPalette& c = cabin();
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    fillRounded(grow(r, 2.0f), r.height * 0.5f + 2.0f, c.ink, c.ink);
    fillRounded(r, r.height * 0.5f, Color{70, 48, 34, 255}, Color{98, 70, 50, 255});
    if (fraction > 0.0f) {
        const Rectangle f{r.x, r.y, std::max(r.height, r.width * fraction), r.height};
        fillRounded(f, r.height * 0.5f, mix(fillColor, WHITE, 0.25f), mix(fillColor, BLACK, 0.18f));
        fillRounded(Rectangle{f.x + 2.0f, f.y + 1.2f, f.width - 4.0f, f.height * 0.34f}, 1.5f, Fade(WHITE, 0.45f), Fade(WHITE, 0.05f));
    }
}

void speechBubble(Rectangle r, float tailX, bool tailDown, float alpha) {
    const CabinPalette& c = cabin();
    const Color ink = Fade(c.ink, alpha);
    const float baseY = tailDown ? r.y + r.height : r.y;
    const float dir = tailDown ? 1.0f : -1.0f;
    const Vector2 a{tailX - 8, baseY - dir * 1.0f}, b{tailX + 8, baseY - dir * 1.0f}, tip{tailX + 3, baseY + dir * 11.0f};
    DrawRectangleRounded(Rectangle{r.x + 1, r.y + 3, r.width, r.height}, 0.5f, 8, Fade(BLACK, 0.22f * alpha));
    DrawRectangleRounded(grow(r, 2.0f), 0.5f, 8, ink);
    DrawTriangle(Vector2{a.x - 2, a.y}, Vector2{tip.x, tip.y + dir * 2.0f}, Vector2{b.x + 2, b.y}, ink);
    DrawTriangle(Vector2{b.x + 2, b.y}, Vector2{tip.x, tip.y + dir * 2.0f}, Vector2{a.x - 2, a.y}, ink);
    DrawRectangleRounded(r, 0.5f, 8, Fade(Color{255, 247, 222, 255}, alpha));
    DrawTriangle(a, tip, b, Fade(Color{255, 247, 222, 255}, alpha));
    DrawTriangle(b, tip, a, Fade(Color{255, 247, 222, 255}, alpha));
}

} // namespace cw::ui
