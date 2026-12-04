#pragma once
// Printed-card corners. The card picture itself is clipped by a shader (a rounded-box signed distance mask), so a square texture
// never shows its corners under a round frame, and frame, shadow, glow and overlays all use the same radius.
//
// kCardCorner is a fraction of the card's SHORT side (a printed 63x88 mm card has about 3 mm corners, i.e. ~5% of 63 mm).
#include "raylib.h"

namespace cw::ui {

inline constexpr float kCardCorner = 0.055f;

// Roundness parameter for raylib's DrawRectangleRounded*: radius = min(w, h) * roundness / 2.
inline constexpr float kCardRoundness = 2.0f * kCardCorner;
inline float cardRadius(Rectangle r) { return (r.width < r.height ? r.width : r.height) * kCardCorner; }

void initRoundedShader();    // after InitWindow
void unloadRoundedShader();
bool roundedShaderReady();

// Clips everything drawn until endRounded() to a rounded box. `uv` is the texture region that is mapped onto the whole
// card (u0, v0, u1, v1); pass {0,0,1,1} for a plain DrawTexturePro of a whole texture or an untextured fill.
void beginRounded(float aspect, Vector4 uv = {0, 0, 1, 1}, float corner = kCardCorner);
void endRounded();

} // namespace cw::ui
