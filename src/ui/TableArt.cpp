#include "ui/TableArt.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "rlgl.h"
#include "ui/Theme.hpp"

namespace cw::ui {

namespace {

using layout::Rect;

constexpr Color kInk{54, 52, 39, 255};

struct Rng {
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) {}
    float next() {   // 0..1
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s & 0xFFFFFF) / 16777215.0f;
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

Vector2 at(float x, float y) { return Vector2{layout::tableX(x, y), y}; }

using Quad = std::array<Vector2, 4>;

Quad quadOf(const Rect& r) { return {at(r.x, r.y), at(r.x, r.y + r.h), at(r.x + r.w, r.y + r.h), at(r.x + r.w, r.y)}; }

Color mix(Color a, Color b, float k) {
    const auto lerp = [k](unsigned char x, unsigned char y) { return static_cast<unsigned char>(std::lround(x + (y - x) * k)); };
    return Color{lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

// Quad with one colour per corner (0 far-left, 1 near-left, 2 near-right, 3 far-right), optionally textured over its whole area.
void fill(const Quad& q, Color c0, Color c1, Color c2, Color c3, const Texture2D* texture = nullptr) {
    rlSetTexture(texture ? texture->id : rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    const Color colors[4] = {c0, c1, c2, c3};
    const Vector2 uv[4] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
    for (int i = 0; i < 4; ++i) {
        rlColor4ub(colors[i].r, colors[i].g, colors[i].b, colors[i].a);
        rlTexCoord2f(uv[i].x, uv[i].y);
        rlVertex2f(q[static_cast<std::size_t>(i)].x, q[static_cast<std::size_t>(i)].y);
    }
    rlEnd();
    rlSetTexture(0);
}

void fillFarNear(const Quad& q, Color far, Color near, const Texture2D* texture = nullptr) { fill(q, far, near, near, far, texture); }

// A hand-drawn looking line: short segments with a small wobble, like the ink of the cabin's backdrop.
void inkLine(Vector2 a, Vector2 b, float width, Color color, std::uint32_t seed) {
    const float length = std::hypot(b.x - a.x, b.y - a.y);
    if (length < 0.5f) return;
    const int steps = std::max(1, static_cast<int>(length / 15.0f));
    const Vector2 normal{-(b.y - a.y) / length, (b.x - a.x) / length};
    Rng rng(seed);
    Vector2 previous = a;
    for (int i = 1; i <= steps; ++i) {
        const float k = static_cast<float>(i) / static_cast<float>(steps);
        const float wobble = i == steps ? 0.0f : rng.range(-0.9f, 0.9f);
        const Vector2 point{a.x + (b.x - a.x) * k + normal.x * wobble, a.y + (b.y - a.y) * k + normal.y * wobble};
        DrawLineEx(previous, point, width, color);
        previous = point;
    }
}

void inkQuad(const Quad& q, float width, Color color, std::uint32_t seed) {
    for (std::size_t i = 0; i < q.size(); ++i) inkLine(q[i], q[(i + 1) % q.size()], width, color, seed + static_cast<std::uint32_t>(i) * 7919u);
}

// Soft blob of light from the window, kept inside `area` (canvas coordinates) by the scissor.
void windowLight(Rectangle area, Vector2 centre, float radius, float strength) {
    beginClip(area);
    DrawCircleGradient(static_cast<int>(centre.x), static_cast<int>(centre.y), radius, Fade(Color{255, 243, 200, 255}, strength), Fade(Color{255, 243, 200, 255}, 0.0f));
    endClip();
}

} // namespace

void TableArt::init() {
    if (ready_) return;
    // Sage-green moss: two octaves of smooth noise plus a fine speckle, low contrast so cards stay readable on top of it.
#ifdef __ANDROID__
    constexpr int kW = 1024, kH = 512;   // matches native mobile felt size with trilinear mipmaps; 2.25x faster startup & less VRAM
#else
    constexpr int kW = 1536, kH = 768;   // fine enough to stay sharp at 2560x1440 with the 2x supersampled frame
#endif
    Image coarse = GenImagePerlinNoise(kW, kH, 0, 0, 4.5f);
    Image medium = GenImagePerlinNoise(kW, kH, 91, 37, 16.0f);
    Image fine = GenImagePerlinNoise(kW, kH, 17, 211, 70.0f);
    Color* a = LoadImageColors(coarse);
    Color* b = LoadImageColors(medium);
    Color* c = LoadImageColors(fine);
    Image out = GenImageColor(kW, kH, BLANK);
    Color* dst = static_cast<Color*>(out.data);
    Rng speckle(4242);
    const Color dark{108, 140, 100, 255}, base{136, 166, 120, 255}, light{166, 190, 128, 255};
    const std::size_t totalPx = static_cast<std::size_t>(kW) * static_cast<std::size_t>(kH);
    for (std::size_t i = 0; i < totalPx; ++i) {
        const float v = 0.45f * a[i].r / 255.0f + 0.35f * b[i].r / 255.0f + 0.20f * c[i].r / 255.0f;
        Color col = v < 0.5f ? mix(dark, base, v * 2.0f) : mix(base, light, (v - 0.5f) * 2.0f);
        const float grain = speckle.range(-5.0f, 5.0f);
        col.r = static_cast<unsigned char>(std::clamp(col.r + grain, 0.0f, 255.0f));
        col.g = static_cast<unsigned char>(std::clamp(col.g + grain * 1.2f, 0.0f, 255.0f));
        col.b = static_cast<unsigned char>(std::clamp(col.b + grain * 0.8f, 0.0f, 255.0f));
        dst[i] = col;
    }
    UnloadImageColors(a);
    UnloadImageColors(b);
    UnloadImageColors(c);
    UnloadImage(coarse);
    UnloadImage(medium);
    UnloadImage(fine);
    moss_ = LoadTextureFromImage(out);
    UnloadImage(out);
    if (IsTextureValid(moss_)) {
        GenTextureMipmaps(&moss_);
        SetTextureFilter(moss_, TEXTURE_FILTER_TRILINEAR);
    }
    ready_ = IsTextureValid(moss_);
}

void TableArt::unload() {
    if (ready_) UnloadTexture(moss_);
    ready_ = false;
}

void TableArt::draw(Rect felt) const {
    const Color woodLight{181, 134, 86, 255}, woodMid{152, 109, 69, 255}, woodDark{112, 78, 51, 255}, woodDeep{82, 57, 39, 255};
    constexpr float rim = 17.0f;        // wooden rim around the recess
    constexpr float lip = 16.0f;        // visible thickness of the top at the front edge
    const Rect top{felt.x - rim, felt.y - rim + 3, felt.w + 2 * rim, felt.h + 2 * rim - 3};
    const Quad outer = quadOf(top);
    const Quad inner = quadOf(felt);

    // --- shadow on the floor, long and soft toward the lower right
    {
        Quad shadow = outer;
        for (auto& p : shadow) { p.x += 26; p.y += 84; }
        fillFarNear(shadow, Fade(kInk, 0.10f), Fade(kInk, 0.24f));
        Quad core = outer;
        for (auto& p : core) { p.x += 14; p.y += 62; }
        fillFarNear(core, Fade(kInk, 0.08f), Fade(kInk, 0.16f));
    }

    // --- legs: four tapered posts joined to the top; the front pair is longer (closer to the camera)
    auto leg = [&](float x, float y, bool front, bool left) {
        const float length = front ? 96.0f : 68.0f;
        const float foot = x + (left ? -8.0f : 8.0f);
        const Quad body{{{x, y}, {foot, y + length}, {foot + 13, y + length}, {x + 24, y}}};
        fill(body, woodDark, woodDeep, woodDeep, woodDark);
        fill(Quad{{{x + 3, y + 4}, {foot + 2, y + length - 6}, {foot + 5, y + length - 6}, {x + 8, y + 4}}}, Fade(woodLight, 0.55f), Fade(woodLight, 0.25f), Fade(woodLight, 0.25f), Fade(woodLight, 0.55f));
        Rng rng(static_cast<std::uint32_t>(x * 13 + y * 7 + (front ? 5 : 0)));
        for (int i = 0; i < 4; ++i) {   // grain
            const float k = rng.range(0.15f, 0.85f);
            inkLine({x + 24 * k, y + 6}, {foot + 13 * k, y + length - 6}, 1.0f, Fade(woodDeep, 0.55f), static_cast<std::uint32_t>(i) * 31u + static_cast<std::uint32_t>(x));
        }
        fill(Quad{{{foot - 1, y + length - 7}, {foot - 2, y + length}, {foot + 14, y + length}, {foot + 13, y + length - 7}}}, woodDeep, kInk, kInk, woodDeep);   // worn foot
        DrawEllipse(static_cast<int>(foot + 6.5f), static_cast<int>(y + length + 2), 17, 4, Fade(kInk, 0.26f));
        inkQuad(body, 1.8f, kInk, static_cast<std::uint32_t>(x + y));
    };
    leg(outer[0].x + 18, outer[0].y, false, true);
    leg(outer[3].x - 40, outer[3].y, false, false);
    leg(outer[1].x + 14, outer[1].y, true, true);
    leg(outer[2].x - 38, outer[2].y, true, false);
    // rail between the front legs, joined with visible tenons
    {
        const float y = outer[1].y + 52;
        const Quad rail{{{outer[1].x + 30, y}, {outer[1].x + 31, y + 11}, {outer[2].x - 31, y + 11}, {outer[2].x - 30, y}}};
        fill(rail, woodMid, woodDark, woodDark, woodMid);
        for (int i = 0; i < 3; ++i) inkLine({rail[0].x + 20, y + 3 + i * 3.0f}, {rail[3].x - 20, y + 3 + i * 3.0f}, 0.9f, Fade(woodDeep, 0.5f), 90u + static_cast<std::uint32_t>(i));
        inkQuad(rail, 1.6f, kInk, 301);
        for (const float px : {rail[0].x - 2, rail[3].x + 2}) DrawCircleV({px, y + 5.5f}, 3.2f, woodDeep);   // tenon ends through the legs
    }

    // --- front face of the top (its thickness) with plank joints and wooden pegs
    const Quad front{{outer[1], {outer[1].x + 2, outer[1].y + lip}, {outer[2].x - 2, outer[2].y + lip}, outer[2]}};
    fill(front, woodMid, woodDark, woodDark, woodMid);
    for (int i = 1; i < 7; ++i) {
        const float k = static_cast<float>(i) / 7.0f;
        const float x = front[0].x + (front[3].x - front[0].x) * k;
        if (i % 2 == 0) inkLine({x, front[0].y + 1}, {x, front[0].y + lip - 1}, 1.0f, Fade(woodDeep, 0.8f), static_cast<std::uint32_t>(400 + i));
    }
    for (const float k : {0.18f, 0.5f, 0.82f}) {
        const float x = front[0].x + (front[3].x - front[0].x) * k;
        DrawCircleV({x, front[0].y + lip * 0.5f}, 2.4f, woodDeep);
        DrawCircleV({x - 0.6f, front[0].y + lip * 0.5f - 0.7f}, 1.1f, Fade(woodLight, 0.7f));
    }
    inkQuad(front, 1.8f, kInk, 777);

    // --- top surface: worn wood, lighter where it is rubbed by hands and sleeves
    fillFarNear(outer, woodLight, woodMid);
    {
        Rng rng(2024);
        const float length = top.w;
        for (int row = 0; row < 26; ++row) {   // long irregular grain strokes along the planks
            const float y = top.y + rng.range(1.0f, top.h - 1.0f);
            const float x0 = top.x + rng.range(0.0f, length * 0.55f);
            const float x1 = std::min(top.x + top.w, x0 + rng.range(length * 0.25f, length * 0.6f));
            inkLine(at(x0, y), at(x1, y + rng.range(-1.5f, 1.5f)), rng.range(0.8f, 1.3f), Fade(woodDeep, rng.range(0.18f, 0.35f)), static_cast<std::uint32_t>(900 + row));
        }
        for (const float k : {0.34f, 0.67f}) {   // plank seams, seen on the side rims
            const float y = top.y + top.h * k;
            inkLine(at(top.x, y), at(felt.x, y), 1.3f, Fade(kInk, 0.55f), static_cast<std::uint32_t>(1200 + k * 100));
            inkLine(at(felt.x + felt.w, y), at(top.x + top.w, y), 1.3f, Fade(kInk, 0.55f), static_cast<std::uint32_t>(1300 + k * 100));
        }
    }
    // mitred joints at the corners of the rim, and a pair of pegs on each
    for (int corner = 0; corner < 4; ++corner) {
        inkLine(outer[static_cast<std::size_t>(corner)], inner[static_cast<std::size_t>(corner)], 1.5f, Fade(kInk, 0.8f), static_cast<std::uint32_t>(1500 + corner));
        const Vector2 o = outer[static_cast<std::size_t>(corner)], n = inner[static_cast<std::size_t>(corner)];
        DrawCircleV({o.x + (n.x - o.x) * 0.45f, o.y + (n.y - o.y) * 0.45f}, 1.9f, Fade(woodDeep, 0.9f));
    }
    // worn edge: the outer border is rubbed lighter and chipped in a few places
    {
        const Quad worn = quadOf(Rect{top.x + 2, top.y + 2, top.w - 4, top.h - 4});
        for (std::size_t i = 0; i < 4; ++i) {
            if (i == 1) continue;   // the front edge keeps its own face
            DrawLineEx(worn[i], worn[(i + 1) % 4], 2.2f, Fade(Color{222, 184, 126, 255}, 0.55f));
        }
        Rng rng(31337);
        for (int i = 0; i < 9; ++i) {
            const float x = top.x + rng.range(8.0f, top.w - 8.0f);
            const bool upper = rng.next() < 0.6f;
            const Vector2 p = at(x, upper ? top.y + 1 : top.y + top.h - 1);
            DrawTriangle(Vector2{p.x - 3, p.y}, Vector2{p.x + 2, p.y + (upper ? 4.0f : -4.0f)}, Vector2{p.x + 4, p.y}, Fade(woodDeep, 0.75f));
        }
    }
    inkQuad(outer, 2.2f, kInk, 55);

    // --- the recess: walls of the shallow cut (shadowed at the top and left, lit at the bottom and right)
    {
        const float depth = 6.0f;
        const Quad wallRect = quadOf(Rect{felt.x - depth, felt.y - depth, felt.w + 2 * depth, felt.h + 2 * depth});
        fill(wallRect, woodDeep, woodDark, woodDark, woodDeep);
        const Quad rightLit{{inner[3], inner[2], wallRect[2], wallRect[3]}};
        fill(rightLit, woodMid, woodLight, woodLight, woodMid);
        const Quad bottomLit{{inner[1], wallRect[1], wallRect[2], inner[2]}};
        fill(bottomLit, woodMid, woodLight, woodLight, woodMid);
        inkQuad(wallRect, 1.4f, kInk, 66);
    }

    // --- moss
    if (ready_) {
        fillFarNear(inner, Color{214, 222, 204, 255}, WHITE, &moss_);
    } else {
        fillFarNear(inner, Color{125, 152, 112, 255}, Color{143, 168, 130, 255});
    }
    // shadow cast by the top and left walls of the recess onto the moss
    {
        const float s = 11.0f;
        const Quad topShade{{inner[0], at(felt.x, felt.y + s), at(felt.x + felt.w, felt.y + s), inner[3]}};
        fill(topShade, Fade(kInk, 0.34f), Fade(kInk, 0.0f), Fade(kInk, 0.0f), Fade(kInk, 0.34f));
        const Quad leftShade{{inner[0], inner[1], at(felt.x + 9, felt.y + felt.h), at(felt.x + 9, felt.y)}};
        fill(leftShade, Fade(kInk, 0.28f), Fade(kInk, 0.28f), Fade(kInk, 0.0f), Fade(kInk, 0.0f));
        const Quad rightGlow{{at(felt.x + felt.w - 8, felt.y), at(felt.x + felt.w - 8, felt.y + felt.h), inner[2], inner[3]}};
        fill(rightGlow, Fade(WHITE, 0.0f), Fade(WHITE, 0.0f), Fade(WHITE, 0.10f), Fade(WHITE, 0.10f));
    }

    // --- short blades along the margin and a few specks in the open corridor; none under where cards sit
    {
        Rng rng(8675309);
        const int count = static_cast<int>(felt.w / 3.4f);
        for (int i = 0; i < count; ++i) {
            const int edge = static_cast<int>(rng.next() * 4.0f) % 4;
            float x, y;
            const float inset = rng.range(2.0f, 11.0f);
            if (edge == 0) { x = felt.x + rng.range(4.0f, felt.w - 4.0f); y = felt.y + inset; }
            else if (edge == 1) { x = felt.x + rng.range(4.0f, felt.w - 4.0f); y = felt.y + felt.h - inset; }
            else if (edge == 2) { x = felt.x + inset; y = felt.y + rng.range(4.0f, felt.h - 4.0f); }
            else { x = felt.x + felt.w - inset; y = felt.y + rng.range(4.0f, felt.h - 4.0f); }
            const Vector2 base = at(x, y);
            const float height = rng.range(4.0f, 10.0f), lean = rng.range(-0.45f, 0.45f);
            const bool light = rng.next() < 0.5f;
            const Color blade = light ? Color{176, 196, 140, 255} : Color{104, 132, 94, 255};
            for (int b = 0; b < 3; ++b) {
                const float spread = (static_cast<float>(b) - 1.0f) * 2.2f;
                DrawLineEx({base.x + spread, base.y}, {base.x + spread + (lean + (static_cast<float>(b) - 1.0f) * 0.35f) * height, base.y - height * rng.range(0.7f, 1.0f)}, 1.3f, blade);
            }
        }
        const float corridorY = felt.y + felt.h * 0.5f;
        for (int i = 0; i < 26; ++i) {   // small specks and clover leaves in the middle strip, kept faint
            const Vector2 p = at(felt.x + rng.range(24.0f, felt.w - 24.0f), corridorY + rng.range(-16.0f, 16.0f));
            const float h = rng.range(3.0f, 6.0f);
            DrawLineEx({p.x, p.y}, {p.x + rng.range(-1.5f, 1.5f), p.y - h}, 1.1f, Fade(Color{176, 196, 140, 255}, 0.55f));
        }
    }

    // --- light from the round window, falling on the upper left of the felt
    {
        const Rectangle area{inner[0].x - 2, inner[0].y, inner[3].x - inner[0].x + 4, inner[1].y - inner[0].y};
        windowLight(area, Vector2{inner[0].x + (inner[3].x - inner[0].x) * 0.34f, inner[0].y + 18}, felt.w * 0.42f, 0.13f);
    }
    inkQuad(inner, 1.6f, Color{66, 82, 58, 255}, 99);
}

} // namespace cw::ui
