#include "ui/CardBack.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "rlgl.h"
#include "ui/RoundedCards.hpp"
#include "ui/Theme.hpp"

namespace cw::ui {

namespace {

constexpr float kW = 360.0f, kH = 504.0f;   // design space of the back (a 5:7 card); the texture is painted at twice this size
constexpr float kZoom = 2.0f;

RenderTexture2D g_back{};
bool g_ready = false;

using Pts = std::vector<Vector2>;

// Filled polygon around a centre point: every triangle is sent in both windings, so the order the points come in never matters.
void fill(const Pts& p, Color c) {
    if (p.size() < 3) return;
    Vector2 mid{0, 0};
    for (const Vector2& v : p) { mid.x += v.x; mid.y += v.y; }
    mid.x /= static_cast<float>(p.size());
    mid.y /= static_cast<float>(p.size());
    for (std::size_t i = 0; i < p.size(); ++i) {
        const Vector2 a = p[i], b = p[(i + 1) % p.size()];
        DrawTriangle(mid, a, b, c);
        DrawTriangle(mid, b, a, c);
    }
}

void outline(const Pts& p, float width, Color c) {
    for (std::size_t i = 0; i < p.size(); ++i) {
        const Vector2 a = p[i], b = p[(i + 1) % p.size()];
        DrawLineEx(a, b, width, c);
        DrawCircleV(a, width * 0.5f, c);   // round joins
    }
}

void shape(const Pts& p, Color body, Color ink, float width) {
    fill(p, body);
    outline(p, width, ink);
}

Vector2 quad(Vector2 a, Vector2 b, Vector2 c, float t) {
    const float u = 1.0f - t;
    return Vector2{u * u * a.x + 2 * u * t * b.x + t * t * c.x, u * u * a.y + 2 * u * t * b.y + t * t * c.y};
}

void curve(Pts& out, Vector2 a, Vector2 b, Vector2 c, int steps) {
    for (int i = 0; i <= steps; ++i) out.push_back(quad(a, b, c, static_cast<float>(i) / static_cast<float>(steps)));
}

// A flame tongue standing on y = baseY (tip up).
Pts tongue(float cx, float baseY, float width, float height, float lean) {
    return Pts{{cx - width * 0.5f, baseY},
               {cx - width * 0.30f + lean * 0.3f, baseY - height * 0.50f},
               {cx - width * 0.06f + lean * 0.8f, baseY - height * 0.80f},
               {cx + lean, baseY - height},
               {cx + width * 0.16f + lean * 0.6f, baseY - height * 0.62f},
               {cx + width * 0.34f + lean * 0.3f, baseY - height * 0.38f},
               {cx + width * 0.5f, baseY}};
}

// A sword lying along a -> b: blade, rounded tip, cross-guard and pommel.
void sword(Vector2 hilt, Vector2 tip, float width, Color blade, Color bladeLight, Color guard, Color ink) {
    const float dx = tip.x - hilt.x, dy = tip.y - hilt.y, len = std::hypot(dx, dy);
    const Vector2 d{dx / len, dy / len}, n{-d.y, d.x};
    const auto at = [&](float along, float across) { return Vector2{hilt.x + d.x * along + n.x * across, hilt.y + d.y * along + n.y * across}; };
    const float w = width * 0.5f;
    const Pts bladeShape{at(len * 0.16f, -w), at(len * 0.92f, -w), at(len, 0), at(len * 0.92f, w), at(len * 0.16f, w)};
    shape(bladeShape, blade, ink, 3.0f);
    fill(Pts{at(len * 0.20f, -w * 0.15f), at(len * 0.90f, -w * 0.15f), at(len * 0.96f, 0), at(len * 0.90f, w * 0.35f), at(len * 0.20f, w * 0.35f)}, Fade(bladeLight, 0.7f));
    const Pts guardShape{at(len * 0.13f, -w * 2.1f), at(len * 0.20f, -w * 2.1f), at(len * 0.20f, w * 2.1f), at(len * 0.13f, w * 2.1f)};
    shape(guardShape, guard, ink, 3.0f);
    const Vector2 pommel = at(len * 0.04f, 0);
    DrawCircleV(pommel, w * 0.95f + 2.0f, ink);
    DrawCircleV(pommel, w * 0.95f, guard);
    const Pts grip{at(len * 0.04f, -w * 0.55f), at(len * 0.14f, -w * 0.55f), at(len * 0.14f, w * 0.55f), at(len * 0.04f, w * 0.55f)};
    shape(grip, Color{120, 70, 40, 255}, ink, 2.0f);
}

// Cartoon lettering used on the logo: ink outline, then the colour.
void letters(const std::string& s, float x, float baseline, float size, Color fillColor, Color inkColor, float thick) {
    textOutlined(s, x, baseline - size * 0.84f, size, fillColor, inkColor, thick, true);
}

void paintBack() {
    const Color cream{253, 236, 186, 255}, creamShade{232, 208, 150, 255};
    const Color band{228, 68, 34, 255}, field{245, 134, 32, 255}, flameLight{252, 178, 56, 255};
    const Color ink{66, 24, 16, 255};

    // card stock, flame-red frame band, orange field
    DrawRectangle(0, 0, static_cast<int>(kW), static_cast<int>(kH), cream);
    DrawRectangleRoundedLinesEx(Rectangle{3, 3, kW - 6, kH - 6}, 0.09f, 20, 3.0f, creamShade);
    DrawRectangleRounded(Rectangle{12, 12, kW - 24, kH - 24}, 0.075f, 24, band);
    DrawRectangleRounded(Rectangle{22, 22, kW - 44, kH - 44}, 0.06f, 24, field);

    // top and bottom flames: orange tongues rising into the red band, red tongues rising into the orange field
    {
        const float topBase = 108.0f, bottomBase = 436.0f;
        const float heights[] = {64, 44, 70, 48, 66, 40, 62, 50};
        const float step = (kW - 44.0f) / 8.0f;   // 8 tongues across the field, each as wide as its slot: nothing leaves the field
        DrawRectangle(24, 24, static_cast<int>(kW - 48), static_cast<int>(topBase - 24), band);
        DrawRectangle(24, static_cast<int>(bottomBase), static_cast<int>(kW - 48), static_cast<int>(kH - 24 - bottomBase), band);
        for (int i = 0; i < 8; ++i) {
            const float cx = 22.0f + step * (static_cast<float>(i) + 0.5f), lean = (i % 2 == 0 ? 5.0f : -4.0f);
            shape(tongue(cx, topBase + 3, step - 2, heights[i], lean), field, flameLight, 2.2f);
            fill(tongue(cx + lean * 0.2f, topBase + 3, step * 0.5f, heights[i] * 0.6f, lean * 0.6f), flameLight);
            shape(tongue(cx, bottomBase + 3, step - 2, heights[(i + 3) % 8] * 0.62f, -lean), band, Color{196, 52, 28, 255}, 2.0f);
        }
        DrawRectangle(24, static_cast<int>(topBase), static_cast<int>(kW - 48), 3, field);
        DrawRectangleRoundedLinesEx(Rectangle{22, 22, kW - 44, kH - 44}, 0.06f, 24, 3.0f, Color{200, 56, 30, 255});
    }
    // soft light on the upper left of the field (the cards are printed with a little gloss)
    DrawRectangleGradientV(24, 24, static_cast<int>(kW - 48), 60, Fade(WHITE, 0.07f), Fade(WHITE, 0.0f));

    const float cx = kW * 0.5f;

    // two wooden swords crossing behind the shield; their ends stick out at the four corners of the shield
    {
        const Color wood{238, 192, 122, 255}, woodLight{255, 226, 168, 255}, guard{212, 150, 78, 255};
        sword(Vector2{cx - 98, 408}, Vector2{cx + 100, 218}, 28, wood, woodLight, guard, ink);
        sword(Vector2{cx + 98, 408}, Vector2{cx - 100, 218}, 28, wood, woodLight, guard, ink);
    }

    // the shield: red heater shield split in four
    {
        const float x0 = cx - 62, x1 = cx + 62, top = 216, mid = 298, tip = 410;
        Pts outlinePts{{x0, top}, {x1, top}};
        curve(outlinePts, {x1, mid}, {x1, mid + 54}, {cx, tip}, 14);
        curve(outlinePts, {cx, tip}, {x0, mid + 54}, {x0, mid}, 14);
        outlinePts.erase(outlinePts.begin() + 2);   // the first sample repeats (x1, mid)
        const Color red{196, 40, 36, 255}, redDark{150, 24, 30, 255}, redLight{228, 76, 62, 255};
        shape(outlinePts, red, ink, 6.0f);
        // quadrants
        fill(Pts{{x0 + 3, top + 3}, {cx, top + 3}, {cx, mid}, {x0 + 3, mid}}, redDark);                  // top left
        fill(Pts{{cx, top + 3}, {x1 - 3, top + 3}, {x1 - 3, mid}, {cx, mid}}, Color{240, 142, 42, 255});   // top right (lava)
        {
            Pts bl{{cx, mid}}, br{{cx, mid}};
            curve(br, {x1 - 3, mid}, {x1 - 3, mid + 52}, {cx, tip - 4}, 12);
            curve(bl, {cx, tip - 4}, {x0 + 3, mid + 52}, {x0 + 3, mid}, 12);
            fill(br, redDark);
            fill(bl, red);
        }
        // symbols: a block "5", flames, three drops, a square spiral
        {
            const Color mark{255, 176, 156, 255};
            const float sx = x0 + 14, sy = top + 14, sw = 30, sh = 52;
            const Vector2 five[] = {{sx + sw, sy}, {sx, sy}, {sx, sy + sh * 0.5f}, {sx + sw, sy + sh * 0.5f}, {sx + sw, sy + sh}, {sx, sy + sh}};
            for (int i = 0; i + 1 < 6; ++i) { DrawLineEx(five[i], five[i + 1], 6.0f, ink); }
            for (int i = 0; i + 1 < 6; ++i) { DrawLineEx(five[i], five[i + 1], 3.2f, mark); }
        }
        {
            const float fx = cx + 8, fy = top + 62;
            const Pts flame{{fx, fy}, {fx + 4, fy - 20}, {fx + 12, fy - 8}, {fx + 20, fy - 34}, {fx + 28, fy - 12}, {fx + 36, fy - 26}, {fx + 42, fy}};
            shape(flame, Color{255, 204, 70, 255}, Color{176, 52, 20, 255}, 2.2f);
        }
        {
            const Color drop{118, 14, 20, 255};
            for (const Vector2 d : {Vector2{x0 + 18, 352}, Vector2{x0 + 38, 366}, Vector2{x0 + 24, 384}}) {
                DrawCircleV(Vector2{d.x, d.y + 3}, 5.6f, drop);
                DrawTriangle(Vector2{d.x, d.y - 10}, Vector2{d.x - 5.2f, d.y + 1.5f}, Vector2{d.x + 5.2f, d.y + 1.5f}, drop);
                DrawTriangle(Vector2{d.x, d.y - 10}, Vector2{d.x + 5.2f, d.y + 1.5f}, Vector2{d.x - 5.2f, d.y + 1.5f}, drop);
            }
        }
        {
            const float sx = cx + 14, sy = 344;
            const Vector2 spiral[] = {{sx + 30, sy}, {sx, sy}, {sx, sy + 38}, {sx + 30, sy + 38}, {sx + 30, sy + 10}, {sx + 10, sy + 10}, {sx + 10, sy + 28}, {sx + 20, sy + 28}};
            for (int i = 0; i + 1 < 8; ++i) DrawLineEx(spiral[i], spiral[i + 1], 5.6f, ink);
            for (int i = 0; i + 1 < 8; ++i) DrawLineEx(spiral[i], spiral[i + 1], 3.0f, Color{255, 200, 140, 255});
        }
        DrawLineEx(Vector2{cx, top + 3}, Vector2{cx, tip - 6}, 4.0f, ink);
        DrawLineEx(Vector2{x0 + 3, mid}, Vector2{x1 - 3, mid}, 4.0f, ink);
        outline(outlinePts, 6.0f, ink);
        // inner highlight along the upper left edge of the shield
        DrawLineEx(Vector2{x0 + 9, top + 10}, Vector2{x0 + 9, mid + 20}, 2.0f, Fade(redLight, 0.8f));
    }

    // the red banner across the shield, swallow-tailed, with CARD WARS in gold
    {
        const float yTop = 284, yBot = 334, xl = cx - 90, xr = cx + 90;
        const Color ribbon{162, 32, 38, 255}, ribbonDark{112, 18, 26, 255};
        shape(Pts{{xl + 6, yTop + 6}, {xl - 40, yTop - 10}, {xl - 24, (yTop + yBot) * 0.5f + 2}, {xl - 40, yBot + 10}, {xl + 6, yBot - 4}}, ribbonDark, ink, 4.0f);
        shape(Pts{{xr - 6, yTop + 6}, {xr + 40, yTop - 10}, {xr + 24, (yTop + yBot) * 0.5f + 2}, {xr + 40, yBot + 10}, {xr - 6, yBot - 4}}, ribbonDark, ink, 4.0f);
        shape(Pts{{xl, yTop}, {xr, yTop}, {xr, yBot}, {xl, yBot}}, ribbon, ink, 4.5f);
        DrawRectangleGradientV(static_cast<int>(xl) + 3, static_cast<int>(yTop) + 3, static_cast<int>(xr - xl) - 6, 10, Fade(WHITE, 0.16f), Fade(WHITE, 0.0f));
        const Color gold{255, 214, 72, 255}, goldInk{74, 40, 8, 255};
        ui::ScaleScope sc(kZoom);
        const float big = 40.0f, small = 31.0f, base = 324.0f;
        const float wC = textWidth("C", big, true), wARD = textWidth("ARD", small, true), wW = textWidth("W", big, true), wARS = textWidth("ARS", small, true), gap = 11.0f;
        float x = cx - (wC + wARD + gap + wW + wARS) * 0.5f;
        letters("C", x, base, big, gold, goldInk, 2.4f); x += wC;
        letters("ARD", x, base, small, gold, goldInk, 2.2f); x += wARD + gap;
        letters("W", x, base, big, gold, goldInk, 2.4f); x += wW;
        letters("ARS", x, base, small, gold, goldInk, 2.2f);
    }

    // Adventure Time title above the shield, with a sword laid across it
    {
        ui::ScaleScope sc(kZoom);
        const Color title{176, 38, 44, 255}, titleInk{70, 16, 18, 255};
        // the blade lies behind the lettering: drawn first
        sword(Vector2{cx - 118, 176}, Vector2{cx + 112, 214}, 9, Color{160, 188, 206, 255}, WHITE, Color{232, 176, 56, 255}, ink);
        textOutlinedCentered("Adventure", cx, 116, 28, title, titleInk, 1.8f, true);
        textOutlinedCentered("TIME", cx + 6, 144, 52, title, titleInk, 2.2f, true);
    }
}

} // namespace

void initCardBack() {
    if (g_ready) return;
    g_back = LoadRenderTexture(static_cast<int>(kW * kZoom), static_cast<int>(kH * kZoom));
    if (!IsRenderTextureValid(g_back)) return;
    Camera2D cam{};
    cam.zoom = kZoom;
    BeginTextureMode(g_back);
    ClearBackground(BLANK);
    BeginMode2D(cam);
    paintBack();
    EndMode2D();
    EndTextureMode();
    GenTextureMipmaps(&g_back.texture);
    SetTextureFilter(g_back.texture, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(g_back.texture, TEXTURE_WRAP_CLAMP);
    g_ready = true;
}

void unloadCardBack() {
    if (g_ready) UnloadRenderTexture(g_back);
    g_ready = false;
}

bool cardBackReady() { return g_ready; }
const Texture2D* cardBackTexture() { return g_ready ? &g_back.texture : nullptr; }

void drawCardBack(Rectangle r, bool rotated) {
    const Palette& p = pal();
    DrawRectangleRounded(Rectangle{r.x + 1.5f, r.y + 3.0f, r.width, r.height}, kCardRoundness, 12, Fade(BLACK, 0.38f));
    if (!g_ready) {   // the painting failed (no render texture): a plain orange card, never an empty hole
        DrawRectangleRounded(r, kCardRoundness, 12, Color{236, 116, 30, 255});
        DrawRectangleRoundedLinesEx(r, kCardRoundness, 12, std::max(1.0f, r.width * 0.025f), Color{253, 236, 186, 255});
        return;
    }
    const float tw = static_cast<float>(g_back.texture.width), th = static_cast<float>(g_back.texture.height);
    beginRounded(r.width / r.height);
    // render textures are stored upside down: the usual draw flips the height, a half turn flips the width as well
    DrawTexturePro(g_back.texture, Rectangle{0, 0, rotated ? -tw : tw, rotated ? th : -th}, r, Vector2{0, 0}, 0.0f, WHITE);
    endRounded();
    DrawRectangleRoundedLinesEx(r, kCardRoundness, 12, std::max(1.0f, r.width * 0.012f), Fade(BLACK, 0.55f));
    (void)p;
}

} // namespace cw::ui
