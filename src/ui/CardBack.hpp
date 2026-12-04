#pragma once
// The back of a Card Wars card: the printed one is orange with a flame border, the red four-part shield with crossed wooden swords,
// the red banner with CARD WARS in gold and the Adventure Time title above. It is painted in code once (a texture the size of a card
// scan, with mip-maps) and then drawn like any card, also turned the other way up for the cards on the opponent's side of the table.
#include "raylib.h"

namespace cw::ui {

void initCardBack();      // after InitWindow, initFonts and initRoundedShader
void unloadCardBack();
bool cardBackReady();
const Texture2D* cardBackTexture();
// The back of a card scaled into `r` (corners, shadow and outline like a card face). `rotated` turns it 180 degrees.
void drawCardBack(Rectangle r, bool rotated = false);

} // namespace cw::ui
