#pragma once
// Draws cards with our own Portuguese frame. Only the artwork comes from the downloaded card scan, so names, types,
// rules text and numbers are always rendered in Portuguese.
#include "Card.hpp"
#include "ImageCache.hpp"
#include "raylib.h"
#include "ui/CardBack.hpp"

namespace cw::ui {

// Mini/Large: the card (scan, or our frame when the player chose it). Token: art-only card with live numbers, for crowded tables.
enum class CardStyle { Mini, Large, Token };

struct CardView {
    const Card* card = nullptr;
    int damage = 0;
    int shownAttack = -1;  // effective ATK on the board; -1 = printed value
    int shownDefense = -1; // effective DEF on the board; -1 = printed value
    bool onBoard = false;
    bool exhausted = false;
    bool flooped = false;
    bool dimmed = false;
    bool highlighted = false;
    Color highlightColor{255, 201, 90, 255};
    bool canActivate = false;
    int shownCost = -1;     // cost after reductions (hand cards); -1 = printed cost
    int attackTokens = 0;   // [ATTACK] tokens on a creature in play (+1 ATK each)
    float alpha = 1.0f;     // fade-in for cards entering play
    float rotationDeg = 0.0f; // clockwise tilt in screen degrees (used by the fanned hand and dragged cards)
    bool shadow = true;     // false inside recessed preview trays where an offset drop shadow would clip against the bezel
    // The card seen from the other side of the table (the opponent's cards face the opponent): the picture is turned 180 degrees and the live
    // numbers move with the printed ones to the top corners, but the digits themselves stay upright so they can always be read.
    bool rotated = false;
    bool showFallbackTitle = false; // in Gallery/Editor/Mulligan: show name, cost, stats & rules if the scan is not cached yet
};

Color landscapeColor(LandscapeType t);
void setHighResCards(bool on);
// true: cards are drawn as the original scans with only the live numbers on top; false: our Portuguese frame.
void setOriginalCards(bool on);
bool originalCards();
// Asks the cache for the images drawCard needs for this card (whole scans when original cards are on).
void prefetchCard(ImageCache& images, const Card& c);
void drawCard(ImageCache& images, const CardView& v, Rectangle r, CardStyle style);
// drawCardBack(Rectangle, bool rotated) is declared in ui/CardBack.hpp.
// Artwork of a Landscape card, cropped to fill `r` (used behind the lanes).
void drawLandscapeArt(ImageCache& images, const Card& landscapeCard, Rectangle r, Color tint);

} // namespace cw::ui
