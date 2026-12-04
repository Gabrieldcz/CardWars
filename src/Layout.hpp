#pragma once
// Screen geometry and hit-testing as pure functions, so clicks are checkable without a window.
// Coordinates: pixels, origin top-left, y grows downward, window 1280x720.
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "Game.hpp"

#include "Config.hpp"

#if defined(__ANDROID__) || defined(CW_MOBILE_UI)
#define CW_MOBILE_LAYOUT 1
#endif

namespace cw::layout {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

inline constexpr float kWindowW = 1280;
inline constexpr float kWindowH = 720;
inline constexpr float kCardW = 120;
inline constexpr float kCardH = 168;
inline constexpr float kLaneW = 240;
inline constexpr float kBoardX = 20;
inline constexpr float kBoardW = kLaneW * config::kLaneCount;

inline constexpr float kHandY = 508;
inline constexpr float kHandWidth = 824;

// Side panel (desktop defaults, x from 1000).
// Desktop localBar ends at 505, resting hand cards sit at y=508..688 (even outer tilted cards), leaving a clean gap above kHintBar (y=692..717).
inline constexpr Rect kLocalPlayerBar{kBoardX, 479, kBoardW, 26};
inline constexpr Rect kPhaseStepper{1012, 10, 218, 34};
inline constexpr Rect kMenuButton{1236, 10, 34, 34};
inline constexpr Rect kPreviewCard{1020, 52, 240, 336};
inline constexpr Rect kPrimaryButton{1015, 396, 250, 44};
inline constexpr Rect kDrawOneButton{1015, 446, 121, 34};
inline constexpr Rect kDrawTwoButton{1144, 446, 121, 34};
inline constexpr Rect kLogArea{1015, 494, 250, 216};
inline constexpr Rect kHintBar{kBoardX, 692, kBoardW, 25};

inline constexpr float kTableCenterX = kBoardX + kBoardW / 2;
inline constexpr float kTableFarScale = 0.91f;
inline constexpr float kTableScalePerPixel = (1.0f - kTableFarScale) / 485.0f;

// 1x1 desktop constants (preserved unchanged for desktop & unit tests).
inline constexpr float kDuelTileW = 98.0f;
inline constexpr float kDuelTileGap = 2.0f;
inline constexpr float kDuelGridLeft = kTableCenterX - (4.0f * kDuelTileW + 3.0f * kDuelTileGap) * 0.5f; // 301.0f
inline constexpr float kDuelNearY = 269.0f, kDuelNearH = 126.0f;
inline constexpr float kDuelFarY = 142.0f, kDuelFarH = 125.0f;
inline constexpr float kDuelBuildingW = 60.0f, kDuelBuildingH = 77.0f, kDuelBuildingGap = 3.0f;   // a printed card is 5:7

// Responsive viewport metrics: identical to desktop constants on Windows/Linux, dynamically expanded into a
// true-5:7 3-zone mobile layout (Left Player Rail | Center Full-Height Battlefield + Hand | Right Thumb Rail) on phones.
struct Viewport {
    float visX = 0.0f, visW = kWindowW;
    float safeL = 0.0f, safeR = kWindowW, safeW = kWindowW;
    float leftX = 0.0f, leftW = 0.0f;
    float playX = 0.0f, playW = 1000.0f;
    float boardX = kBoardX, boardW = kBoardW;
    float tableCenterX = kTableCenterX;
    float sideX = 1000.0f, sideW = 280.0f;
    float cardW = kCardW, cardH = kCardH;
    float handTopY = 508.0f, handSpan = 790.0f;
    float duelTileW = kDuelTileW;
    float duelTileGap = kDuelTileGap;
    float duelGridLeft = kDuelGridLeft;
    float duelNearY = kDuelNearY, duelNearH = kDuelNearH;
    float duelFarY = kDuelFarY, duelFarH = kDuelFarH;
    float duelBuildW = kDuelBuildingW, duelBuildH = kDuelBuildingH;
    Rect localBar = kLocalPlayerBar;
    Rect hintBar = kHintBar;
    Rect phaseStepper = kPhaseStepper;
    Rect menuBtn = kMenuButton;
    Rect previewCard = kPreviewCard;
    Rect primaryBtn = kPrimaryButton;
    Rect drawOneBtn = kDrawOneButton;
    Rect drawTwoBtn = kDrawTwoButton;
    Rect logArea = kLogArea;
    // Mobile 3-zone rail controls (Android / CW_MOBILE_UI only; desktop ignores these)
    Rect logBtn{};
    Rect soundBtn{};
    Rect inspectBtn{};
    Rect actionBox{};
    Rect replayBtn{};
    Rect turnSign{};
    Rect onlinePill{};
};

inline Viewport& vpMutable() {
    static Viewport v{};
    return v;
}

inline const Viewport& vp() { return vpMutable(); }

inline void updateViewport(float visX, float visW) {
    Viewport& v = vpMutable();
    v.visX = visX;
    v.visW = std::max(kWindowW * 0.5f, visW);
#ifdef CW_MOBILE_LAYOUT
    // Reserve modest horizontal cutout/corner safe inset on ultra-wide phones (19:9..22:9) while keeping 16:9 full-width.
    const float safeInset = std::clamp((v.visW - kWindowW) * 0.09f, 0.0f, 28.0f);
    v.safeL = v.visX + safeInset;
    v.safeR = v.visX + v.visW - safeInset;
    v.safeW = std::max(960.0f, v.safeR - v.safeL);

    // 3-Zone Mobile Layout:
    //   Left Rail  (~16.5%): Opponent card(s) at top, Turn + Online Ping/Chat in middle, Your HP + Action Coins + Hero at bottom.
    //   Center     (~69.7%): Full vertical height (y=8..510) for true-5:7 portrait battlefield + full-visibility bottom hand dock (y=520..712).
    //   Right Rail (~13.8%): Menu/Log/Som, Phase Pill, Lupa, Draw 1/2, Replay, and massive right-thumb Primary CTA at bottom.
    v.leftW = std::clamp(v.safeW * 0.165f, 212.0f, 256.0f);
    v.leftX = v.safeL;
    v.sideW = std::clamp(v.safeW * 0.138f, 184.0f, 214.0f);
    v.sideX = v.safeR - v.sideW;
    v.playX = v.leftX + v.leftW;
    v.playW = std::max(640.0f, v.sideX - v.playX);
    v.boardX = v.playX + 8.0f;
    v.boardW = std::max(620.0f, v.playW - 16.0f);
    v.tableCenterX = v.playX + v.playW * 0.5f;

    // 1x1 TRUE PORTRAIT LANES & BUILDINGS (natural ~0.80 portrait proportion, +40% larger than desktop, ZERO squashing, fits 90deg exhausted cards cleanly!)
    v.duelBuildH = 68.0f;
    v.duelBuildW = 49.0f;   // exact 5:7 portrait (0.720)
    v.duelFarY = 85.0f;
    v.duelFarH = 170.0f;    // far building sits cleanly at y=14..82 inside felt top y=8
    v.duelNearY = 260.0f;
    v.duelNearH = 172.0f;   // near building sits cleanly at y=435..503 inside felt bottom y=510
    v.duelTileGap = 8.0f;
    v.duelTileW = 138.0f;   // 138/172 = 0.802 (true portrait, never flattened!)
    v.duelGridLeft = v.tableCenterX - (4.0f * v.duelTileW + 3.0f * v.duelTileGap) * 0.5f;

    // Exact 5:7 resting hand cards fully visible above the bottom edge (522 + 190 = 712 <= 720, zero bottom clipping!)
    // Tapping/selecting lifts and enlarges the card smoothly to ~185x258 right above the dock.
    v.cardW = 136.0f;
    v.cardH = 190.0f;
    v.handTopY = 522.0f;
    v.handSpan = std::max(720.0f, v.boardW - 20.0f);

    // Left Player Rail geometry
    const float lx = v.leftX + 8.0f;
    const float lw = v.leftW - 16.0f;
    v.turnSign = {lx, 278.0f, lw, 54.0f};
    v.onlinePill = {lx, 338.0f, lw, 42.0f};
    v.localBar = {lx, 388.0f, lw, 322.0f};
    v.actionBox = {lx + 8.0f, v.localBar.y + 114.0f, lw - 16.0f, 78.0f};

    // Center-top banner/toast strip (never overlaps either rail)
    v.hintBar = {v.boardX + 12.0f, 12.0f, v.boardW - 24.0f, 44.0f};

    // Right Thumb Rail geometry
    const float sx = v.sideX + 8.0f;
    const float innerW = v.sideW - 16.0f;
    const float u3 = (innerW - 12.0f) / 3.0f;
    v.menuBtn = {sx, 10.0f, u3, 52.0f};
    v.logBtn = {sx + u3 + 6.0f, 10.0f, u3, 52.0f};
    v.soundBtn = {sx + 2.0f * (u3 + 6.0f), 10.0f, u3, 52.0f};
    v.phaseStepper = {sx, 70.0f, innerW, 48.0f};
    v.inspectBtn = {sx, 132.0f, innerW, 58.0f};
    v.drawOneBtn = {sx, 204.0f, innerW, 60.0f};
    v.drawTwoBtn = {sx, 276.0f, innerW, 60.0f};
    v.replayBtn = {sx, 348.0f, innerW, 50.0f};
    v.primaryBtn = {sx, 562.0f, innerW, 146.0f};

    // Reveal reading box centered in the play area; log drawer slides cleanly beside the right rail
    v.previewCard = {v.tableCenterX - 160.0f, 76.0f, 320.0f, 448.0f};
    v.logArea = {v.sideX - 492.0f, 16.0f, 478.0f, 688.0f};
#else
    v.safeL = 0.0f;
    v.safeR = kWindowW;
    v.safeW = kWindowW;
    v.leftX = 0.0f;
    v.leftW = 0.0f;
#endif
}

// Hand cards overlap when there are many; later cards are drawn on top.
inline Rect handCard(int index, int count) {
    const float spacing = count <= 1 ? 0.0f
                                     : (kCardW + 10 < (kHandWidth - kCardW) / static_cast<float>(count - 1)
                                            ? kCardW + 10
                                            : (kHandWidth - kCardW) / static_cast<float>(count - 1));
    const float total = kCardW + spacing * static_cast<float>(count > 0 ? count - 1 : 0);
    const float x0 = kBoardX + (kBoardW - total) / 2;
    return Rect{x0 + spacing * static_cast<float>(index), kHandY, kCardW, kCardH};
}

// Topmost card under the point (the last one drawn wins).
inline std::optional<int> handCardAt(float px, float py, int count) {
    for (int i = count - 1; i >= 0; --i) {
        if (handCard(i, count).contains(px, py)) return i;
    }
    return std::nullopt;
}

// Fan ("leque") layout for the viewer's hand: outer cards tilt gently along a shallow arc, while hovering/selecting lifts a card
// smoothly without breaking it out of the fan.
struct HandPose {
    float cx = 0, cy = 0, w = kCardW, h = kCardH, angleDeg = 0;
};

inline HandPose handCardPose(int index, int count, float lift = 0.0f) {
    if (count <= 0) return {};
    const auto& v = vp();
    const float cw = v.cardW, ch = v.cardH;
    const float mid = static_cast<float>(count - 1) * 0.5f;
    const float t = static_cast<float>(index) - mid;
    const float u = count <= 1 ? 0.0f : t / std::max(1.0f, mid);
#ifdef CW_MOBILE_LAYOUT
    const float maxSpacing = cw * 1.04f;
    const float liftY = 112.0f;
    const float liftScale = 0.36f;
    const float stepDeg = count <= 1 ? 0.0f : std::min(1.6f, 6.0f / std::max(1.0f, mid));
    const float arcDrop = u * u * std::min(6.0f, static_cast<float>(count - 1) * 1.2f);
#else
    const float maxSpacing = 116.0f;
    const float liftY = 30.0f;
    const float liftScale = 0.09f;
    // Keep resting outer rotated corners cleanly above kHintBar (y=692) on desktop so the online ping/chat bar never covers hand cards.
    const float stepDeg = count <= 1 ? 0.0f : std::min(1.8f, 7.2f / std::max(1.0f, mid));
    const float arcDrop = u * u * std::min(6.0f, static_cast<float>(count - 1) * 1.4f);
#endif
    const float spacing = count <= 1 ? 0.0f : std::min(maxSpacing, (v.handSpan - cw) / static_cast<float>(count - 1));
    const float baseAngle = t * stepDeg;
    const float angleDeg = baseAngle * (1.0f - 0.85f * lift);
    const float scale = 1.0f + liftScale * lift;
    const float cx = (v.boardX + v.boardW * 0.5f) + t * spacing;
    const float cy = v.handTopY + ch * 0.5f + arcDrop - lift * liftY;
    return {cx, cy, cw * scale, ch * scale, angleDeg};
}

inline bool handPoseContains(float px, float py, const HandPose& p) {
    if (p.w <= 0 || p.h <= 0) return false;
    const float rad = -p.angleDeg * 0.0174532925f;
    const float c = std::cos(rad), s = std::sin(rad);
    const float dx = px - p.cx, dy = py - p.cy;
    const float lx = dx * c - dy * s;
    const float ly = dx * s + dy * c;
    return std::fabs(lx) <= p.w * 0.5f && std::fabs(ly) <= p.h * 0.5f;
}

// Tables use world positions on the felt. Screen rows get wider toward the viewer.
enum class TableSeat { Bottom, Left, Top, Right };

inline float tableX(float x, float y) {
    const float center = vp().tableCenterX;
    return center + (x - center) * (kTableFarScale + y * kTableScalePerPixel);
}

inline Rect projectTableRect(Rect r) {
    const float depth = r.y + r.h / 2;
    const float left = tableX(r.x, depth);
    return {left, r.y, tableX(r.x + r.w, depth) - left, r.h};
}

struct Point { float x, y; };

// world is expressed in the tile's local axes. Subareas keep the parent's basis and origin.
struct TableArea {
    Rect world;
    Point origin{};
    float cosine = 1, sine = 0, depthScale = 1;
    bool frontAtTop = true;

    Point point(float x, float y) const {
        const float depth = origin.y + (sine * x + cosine * y) * depthScale;
        return {tableX(origin.x + cosine * x - sine * y, depth), depth};
    }
    TableArea sub(Rect r) const {
        auto result = *this;
        result.world = r;
        return result;
    }
    std::array<Point, 4> corners() const {
        const auto [x,y,w,h] = world;
        return {point(x,y), point(x,y+h), point(x+w,y+h), point(x+w,y)};
    }
    Rect midline() const {
        auto pts = corners();
        float left = pts[0].x, right = left, top = pts[0].y, bottom = top;
        for (auto pt : pts) {
            left = std::min(left, pt.x); right = std::max(right, pt.x);
            top = std::min(top, pt.y); bottom = std::max(bottom, pt.y);
        }
        return {left, top, right-left, bottom-top};
    }
    bool contains(float x, float y) const {
        if (world.w <= 0 || world.h <= 0) return false;
        const auto pts = corners();
        for (int i = 0; i < 4; ++i) {
            const auto a = pts[i], b = pts[(i+1)%4];
            if ((b.x-a.x)*(y-a.y) - (b.y-a.y)*(x-a.x) > 0.001f) return false;
        }
        return true;
    }
    Point front() const {
        return point(world.x + world.w/2, world.y + (frontAtTop ? 0 : world.h));
    }
};

// Inverse of tableX: the world x that lands on `screenX` once projected at `depth`.
inline float tableWorldX(float screenX, float depth) {
    const float center = vp().tableCenterX;
    return center + (screenX - center) / (kTableFarScale + depth * kTableScalePerPixel);
}

inline float tableScaleAt(float depth) { return kTableFarScale + depth * kTableScalePerPixel; }

inline float duelWorldColX(int lane) {
    const auto& v = vp();
    return v.duelGridLeft + (v.duelTileW + v.duelTileGap) * static_cast<float>(lane);
}

// Screen x of the middle of a lane's tile.
inline float duelColumnCenter(int lane) {
    const auto& v = vp();
    return tableX(duelWorldColX(lane) + v.duelTileW * 0.5f, (v.duelFarY + v.duelNearY + v.duelNearH) * 0.5f);
}

inline TableArea duelLane(bool bottom, int lane) {
    const auto& v = vp();
    const float y = bottom ? v.duelNearY : v.duelFarY;
    const float h = bottom ? v.duelNearH : v.duelFarH;
    return {Rect{duelWorldColX(lane), y, v.duelTileW, h}, {}, 1, 0, 1, bottom};
}

// The Building card of a lane: directly behind the lane (below a near tile, above a far tile).
inline TableArea duelBuilding(bool bottom, int lane) {
    const auto& v = vp();
    const float y = bottom ? v.duelNearY + v.duelNearH + kDuelBuildingGap : v.duelFarY - kDuelBuildingGap - v.duelBuildH;
    const float x = duelWorldColX(lane) + (v.duelTileW - v.duelBuildW) * 0.5f;
    return {Rect{x, y, v.duelBuildW, v.duelBuildH}, {}, 1, 0, 1, bottom};
}

// The living seats form a cycle. Each directed edge owns one island with two matched columns.
// Traversing the actual opposing lanes also handles round rotation and a spectator's camera.
inline TableArea matchLane(const Game& game, int viewer, int side, int lane) {
    if (game.playerCount() == 2) return duelLane(viewer == side, lane);
    if (!game.alive(side)) return {};
    std::array<int, kMaxPlayers> cycle{};
    int count = 0;
    int seat = viewer;
    for (int i = 0; i < game.playerCount(); ++i) {
        if (game.alive(seat)) cycle[count++] = seat;
        seat = game.adjacentSeat(seat, 1);
    }
    if (count < 2) return duelLane(true, lane);
    const auto foe = game.opposingLane(side, lane);
    const bool outbound = lane >= config::kLaneCount / 2;
    const int source = outbound ? side : foe.side;
    const int edge = static_cast<int>(std::find(cycle.begin(), cycle.begin()+count, source)-cycle.begin());
    // Each group holds two matched columns. Place the viewer's incoming and outgoing
    // groups next to each other, with their four landscapes along the near row.
    const int group = (edge+1) % count;
    const int attackColumn = (outbound ? lane : foe.lane) % 2;
    const int column = group == 0 ? 1-attackColumn : attackColumn;
#ifdef CW_MOBILE_LAYOUT
    const auto& v = vp();
    // Strict portrait aspect ratio (w/h ~ 0.70..0.72) on 3P & 4P tables so landscapes and creatures are NEVER flattened!
    const float pitch = count == 4 ? std::clamp((v.playW - 24.0f) / 4.0f, 206.0f, 258.0f)
                                   : std::clamp((v.playW - 96.0f) / 3.0f, 250.0f, 326.0f);
    const float w = count == 4 ? std::clamp(pitch * 0.46f, 96.0f, 118.0f)
                               : std::clamp(pitch * 0.46f, 118.0f, 146.0f);
    const float h = count == 4 ? std::min(170.0f, std::round(w / 0.695f))
                               : std::min(204.0f, std::round(w / 0.715f));
    const float cx = v.tableCenterX + (group - (count - 1) * 0.5f) * pitch;
    const float cy = count == 4 ? 248.0f : 258.0f;
#else
    const float pitch = count == 4 ? 216.0f : count == 3 ? 252.0f : 252.0f;
    const float w = count == 4 ? 106.0f : 124.0f;
    const float h = count == 4 ? 155.0f : 174.0f;
    const float cx = 500 + (group - (count-1)*0.5f)*pitch;
    const float cy = 267.0f;
#endif
    const bool frontAtTop = outbound == (edge < (count+1)/2);
    constexpr float aisle = 4.0f;
    return {{column == 0 ? -w-1 : 1, frontAtTop ? aisle/2 : -aisle/2-h, w,h},
            {cx,cy}, 1,0,1,frontAtTop};
}

inline Rect tableMat(bool multiplayer) {
#ifdef CW_MOBILE_LAYOUT
    const auto& v = vp();
    const float inset = multiplayer ? 8.0f : 10.0f;
    return Rect{v.playX + inset, 8.0f, v.playW - inset * 2.0f, 502.0f};
#else
    return multiplayer ? Rect{35, 57, 930, 421} : Rect{39, 57, 922, 421};
#endif
}

inline Rect tableCreatureSlot(Rect tile, bool multiplayer = false, bool hasBuilding = false) {
    // Keep the printed name and landscape symbol (bottom quarter of the scan) visible. In 1x1 the Building has a card of its own behind
    // the tile; on the crowded tables it only gets a strip across the lower part of the tile, so the creature gives way to it there.
#ifdef CW_MOBILE_LAYOUT
    // Enforce exact 5:7 portrait card proportions (w/h <= 5/7) on mobile so creature art is NEVER stretched horizontally!
    const float top = multiplayer ? 5.0f : 4.0f;
    const float bottom = tile.h * (multiplayer ? 0.78f : 0.84f) - (multiplayer && hasBuilding ? 22.0f : 0.0f);
    const float h = std::max(24.0f, bottom - top);
    const float width = std::min(tile.w * (multiplayer ? 0.82f : 0.80f), h * (5.0f / 7.0f));
    const float finalH = std::min(h, width * 1.4f);
    return {tile.x + (tile.w - width) * 0.5f, tile.y + top + (h - finalH) * 0.5f, width, finalH};
#else
    const float top = multiplayer ? 9.0f : 6.0f;
    const float width = tile.w*(multiplayer ? 0.80f : 0.72f);
    const float bottom = tile.h*0.755f - (multiplayer && hasBuilding ? 23.0f : 0.0f);
    return {tile.x+(tile.w-width)/2, tile.y+top, width, bottom-top};
#endif
}

// Crowded tables (3+ seats): the strip across the tile where the Building shows its illustration.
inline Rect tableBuildingSlot(Rect tile, bool = false) {
    return {tile.x+6, tile.y+tile.h*0.755f-21, tile.w-12, 20};
}

// The area where a lane's Building is drawn and picked: its own card in 1x1, the strip on the crowded tables.
inline TableArea matchBuilding(const Game& game, int viewer, int side, int lane) {
    if (game.playerCount() == 2) return duelBuilding(viewer == side, lane);
    const TableArea tile = matchLane(game, viewer, side, lane);
    return tile.sub(tableBuildingSlot(tile.world, true));
}

inline Rect tablePlayerBar(TableSeat seat, int players) {
#ifdef CW_MOBILE_LAYOUT
    const auto& v = vp();
    if (seat == TableSeat::Bottom) return v.localBar;
    const float lx = v.leftX + 8.0f;
    const float lw = v.leftW - 16.0f;
    if (players == 2) {
        return Rect{lx, 10.0f, lw, 246.0f};
    }
    if (players == 3) {
        return seat == TableSeat::Left ? Rect{lx, 10.0f, lw, 124.0f} : Rect{lx, 142.0f, lw, 124.0f};
    }
    switch (seat) {
        case TableSeat::Left: return {lx, 8.0f, lw, 84.0f};
        case TableSeat::Top: return {lx, 98.0f, lw, 84.0f};
        case TableSeat::Right: return {lx, 188.0f, lw, 84.0f};
        case TableSeat::Bottom: return v.localBar;
    }
    return {};
#else
    switch (seat) {
        case TableSeat::Bottom: return kLocalPlayerBar;
        case TableSeat::Top: return players == 2 ? Rect{195, 14, 709, 27} : Rect{464, 14, 254, 30};
        case TableSeat::Left: return {202, 14, 254, 30};
        case TableSeat::Right: return {726, 14, 254, 30};
    }
    return {};
#endif
}

// ---------------------------------------------------------------- deck and discard piles
//
// Every living player owns a draw pile and a discard pile on the table, reserved here so they never cover a Lane, the hand or a
// button. Felt piles carry a TableArea so rendering and hit-testing follow the table perspective; BarBadge piles stand on the straight
// opponent bars above the table.
enum class PileStyle {
    DuelPlate,    // 1x1: large piles in the felt margins on both sides of the row, owner and count on a plate under the pile
    MarginBadge,  // 1x1x1, local player: piles stacked in the left felt margin, count on the pile
    StripBadge,   // 4 seats, local player: piles in the felt strip under the near row
    BarBadge,     // opponents in 3+ seats: small piles standing on the player's bar, count to the right
};

struct SeatPiles {
    Rect deck, discard;
    TableArea deckArea, discardArea;
    PileStyle style = PileStyle::DuelPlate;
    bool onFelt = true;
};

// Same mapping the renderer uses: which edge of the screen a seat sits at, seen by `viewer`.
inline TableSeat seatOf(const Game& game, int viewer, int side) {
    if (side == viewer) return TableSeat::Bottom;
    if (game.playerCount() == 2) return TableSeat::Top;
    if (side == game.adjacentSeat(viewer, -1)) return TableSeat::Left;
    if (side == game.adjacentSeat(viewer, 1)) return TableSeat::Right;
    return TableSeat::Top;
}

inline SeatPiles pilesFor(const Game& game, int viewer, int side) {
    const int players = game.playerCount();
    const TableSeat seat = seatOf(game, viewer, side);
    if (players == 2) {
#ifdef CW_MOBILE_LAYOUT
        const auto& v = vp();
        const Rect felt = tableMat(false);
        const float lanesLeft = v.duelGridLeft;
        const float lanesRight = v.duelGridLeft + 4.0f * v.duelTileW + 3.0f * v.duelTileGap;
        const float leftMargin = std::max(84.0f, lanesLeft - felt.x);
        const float w = std::clamp(leftMargin * 0.56f, 82.0f, 112.0f);
        const float h = std::round(w * 1.4f);   // exact 5:7 portrait piles
        const bool bottom = seat == TableSeat::Bottom;
        const float y = bottom ? (v.duelNearY + (v.duelNearH - h) * 0.5f) : (v.duelFarY + (v.duelFarH - h) * 0.5f);
        const float discX = (felt.x + lanesLeft - w) * 0.5f;
        const float deckX = (lanesRight + felt.x + felt.w - w) * 0.5f;
        const TableArea deckArea{Rect{deckX, y, w, h}, {}, 1, 0, 1, bottom};
        const TableArea discardArea{Rect{discX, y, w, h}, {}, 1, 0, 1, bottom};
        return {deckArea.midline(), discardArea.midline(), deckArea, discardArea, PileStyle::DuelPlate, true};
#else
        constexpr float w = 80.0f, h = 112.0f;
        const bool bottom = seat == TableSeat::Bottom;
        const float y = bottom ? 298.0f : 112.0f;
        const TableArea deckArea{Rect{800.0f, y, w, h}, {}, 1, 0, 1, bottom};
        const TableArea discardArea{Rect{120.0f, y, w, h}, {}, 1, 0, 1, bottom};
        return {deckArea.midline(), discardArea.midline(), deckArea, discardArea, PileStyle::DuelPlate, true};
#endif
    }
    if (seat == TableSeat::Bottom) {
#ifdef CW_MOBILE_LAYOUT
        const Rect felt = tableMat(true);
        if (players == 3) {
            const TableArea deckArea{Rect{felt.x + 10.0f, 290.0f, 52.0f, 73.0f}, {}, 1, 0, 1, true};
            const TableArea discardArea{Rect{felt.x + 10.0f, 372.0f, 52.0f, 73.0f}, {}, 1, 0, 1, true};
            return {deckArea.midline(), discardArea.midline(), deckArea, discardArea, PileStyle::MarginBadge, true};
        }
        const TableArea deckArea{Rect{felt.x + 18.0f, 444.0f, 34.0f, 48.0f}, {}, 1, 0, 1, true};
        const TableArea discardArea{Rect{felt.x + 96.0f, 444.0f, 34.0f, 48.0f}, {}, 1, 0, 1, true};
        return {deckArea.midline(), discardArea.midline(), deckArea, discardArea, PileStyle::StripBadge, true};
#else
        if (players == 3) {
            const TableArea deckArea{Rect{50.0f, 296.0f, 46.0f, 62.0f}, {}, 1, 0, 1, true};
            const TableArea discardArea{Rect{50.0f, 364.0f, 46.0f, 62.0f}, {}, 1, 0, 1, true};
            return {deckArea.midline(), discardArea.midline(), deckArea, discardArea, PileStyle::MarginBadge, true};
        }
        const TableArea deckArea{Rect{58.0f, 445.0f, 25.0f, 30.0f}, {}, 1, 0, 1, true};
        const TableArea discardArea{Rect{122.0f, 445.0f, 25.0f, 30.0f}, {}, 1, 0, 1, true};
        return {deckArea.midline(), discardArea.midline(), deckArea, discardArea, PileStyle::StripBadge, true};
#endif
    }
    const Rect bar = tablePlayerBar(seat, players);
#ifdef CW_MOBILE_LAYOUT
    // Stacked opponent cards in the left rail show crisp inline hand/deck/discard counters; keep small clickable pile anchors inside the card.
    const Rect deck{bar.x + bar.w - 84.0f, bar.y + bar.h - 32.0f, 34.0f, 26.0f};
    const Rect discard{bar.x + bar.w - 44.0f, bar.y + bar.h - 32.0f, 36.0f, 26.0f};
    return {deck, discard, TableArea{deck}, TableArea{discard}, PileStyle::DuelPlate, false};
#else
    const float right = bar.x + bar.w - 6;
    const Rect deck{right - 92, bar.y - 6, 26, 36};
    const Rect discard{right - 44, bar.y - 6, 26, 36};
    return {deck, discard, TableArea{deck}, TableArea{discard}, PileStyle::BarBadge, false};
#endif
}

} // namespace cw::layout
