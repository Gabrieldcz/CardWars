#pragma once
// The cartoon look of the interface during a match: wooden signs and paper notes with a thick ink outline, drawn in the same wood
// and ink as the table and the cabin, so the player bars, the pile plates, the hint line and the buttons belong to the same drawing.
// Everything is vector drawing (gradient fills built from triangles), so it stays sharp at any resolution and costs a few draw calls.
#include <string>

#include "raylib.h"

namespace cw::ui {

struct CabinPalette {
    Color ink{46, 30, 20, 255};            // outline of every sign and icon
    Color cream{255, 244, 214, 255};       // lettering on wood
    Color paperInk{62, 42, 24, 255};       // lettering on paper
    Color paperMuted{116, 92, 62, 255};
    Color gold{255, 207, 84, 255};
    Color heart{228, 72, 80, 255};
    Color leaf{112, 188, 108, 255};
};
const CabinPalette& cabin();

enum class Plank { Wood, Dark, Paper, Moss, Gold, Berry };

// Which look the generic widgets (button, panel, tooltip) use: the menus keep theirs, a match uses the cabin's.
enum class Skin { Menu, Cabin };
void setSkin(Skin s);
Skin skin();

// ----- primitives
// Rounded rectangle with a vertical colour gradient (top to bottom).
void fillRounded(Rectangle r, float radius, Color top, Color bottom);
// A sign: soft shadow, ink outline, gradient body, gloss on the upper edge, and a few wood grain strokes on the wooden kinds.
void plank(Rectangle r, Plank kind, float radius = 8.0f, bool shadow = true);
// Ring around a sign (focus, "your turn", pulse).
void plankRing(Rectangle r, float radius, Color c, float width);
// Cord from a point to a point (a sign hanging from the top of the screen).
void cord(Vector2 from, Vector2 to);

// ----- lettering on signs. On wood, gold, berry and moss: cream with an ink outline. On paper: dark ink.
Color signColor(Plank kind);
void signText(const std::string& s, float x, float y, float size, Plank kind, bool bold = true, Color fill = {0, 0, 0, 0});
void signTextCentered(const std::string& s, float cx, float y, float size, Plank kind, bool bold = true, Color fill = {0, 0, 0, 0});
void signTextRight(const std::string& s, float rx, float y, float size, Plank kind, bool bold = true, Color fill = {0, 0, 0, 0});
// Lettering centred in a rectangle, both ways.
void signLabel(const std::string& s, Rectangle r, float size, Plank kind, bool bold = true, Color fill = {0, 0, 0, 0});

// ----- icons, drawn with an ink outline
void heartIcon(float cx, float cy, float size);
void inkCardsIcon(float cx, float cy, float size, Color fill);   // two cards, one behind the other
void discardPileIcon(float cx, float cy, float size);            // a card with a cross
void coinIcon(float cx, float cy, float radius, bool full);      // an Action: gold when available, an empty ring when spent
void pegNumber(float cx, float cy, float radius, const std::string& n, Color fill);   // numbered wooden peg (lane numbers)
void healthBar(Rectangle r, float fraction, Color fill);

// ----- speech bubble (chat): paper with an ink outline and a tail pointing at (tailX, r.y + r.height)
void speechBubble(Rectangle r, float tailX, bool tailDown, float alpha);

} // namespace cw::ui
