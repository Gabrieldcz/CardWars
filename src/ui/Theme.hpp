#pragma once
// Look and feel: palette, resolution-independent drawing, fonts (Segoe UI with Portuguese accents), icons and widgets.
//
// Coordinates: every screen is designed on a virtual 1280x720 canvas (origin top-left, y down). beginFrame() computes the
// scale and letterbox offset for the real window, camera() maps the canvas to the window, and fonts are rasterised at the
// real pixel size, so text and shapes stay sharp at any resolution.
#include <functional>
#include <string>
#include <vector>

#include "raylib.h"

namespace cw::ui {

inline constexpr float kVirtualW = 1280.0f;
inline constexpr float kVirtualH = 720.0f;

struct Palette {
    Color bgTop{16, 13, 30, 255};
    Color bgBottom{34, 24, 52, 255};
    Color panel{42, 30, 56, 248};
    Color panelLight{62, 46, 82, 255};
    Color panelHi{84, 64, 110, 255};
    Color line{132, 108, 160, 255};
    Color text{255, 248, 236, 255};
    Color muted{220, 208, 230, 255};
    Color faint{170, 156, 186, 255};
    Color gold{255, 206, 86, 255};
    Color teal{96, 214, 236, 255};
    Color danger{242, 96, 94, 255};
    Color success{98, 212, 128, 255};
    Color warning{255, 178, 66, 255};
    Color violet{178, 146, 255, 255};
};
const Palette& pal();

// ----- frame transform -----
void beginFrame();                 // call once per frame before drawing
float scale();                     // DRAW pixels per canvas unit (window pixels x supersample factor)
Vector2 offset();                  // letterbox offset in draw pixels
Camera2D camera();
Vector2 mouse();                   // mouse position on the canvas (window pixels, whatever the supersample factor)
// Supersampling: with a factor above 1 the frame is drawn into a render texture `factor` times larger than the window and shrunk when it is
// presented, so every edge is smooth even where the driver ignores MSAA. scale()/offset()/camera()/fonts follow the draw size; mouse() the window.
void setSupersample(float factor);
float supersample();
Vector2 framebufferSize();         // draw surface in pixels (window size x supersample factor)
// Temporarily draws with another scale (the card atlas renders at its own resolution, fonts included).
struct ScaleScope {
    explicit ScaleScope(float s);
    ~ScaleScope();
    ScaleScope(const ScaleScope&) = delete;
    ScaleScope& operator=(const ScaleScope&) = delete;
    float saved;
};
bool mouseIn(Rectangle r);
void beginClip(Rectangle canvasRect);
void endClip();

// ----- fonts and text -----
void initFonts();
// Colors of the two decks in play (top = opponent, bottom = viewer); the screen background glows with them.
void setAmbient(Color top, Color bottom);
void clearAmbient();
// 0 Verdana, 1 Tahoma, 2 Segoe UI, 3 Arial, 4 Comic Sans MS (falls back to the next available one).
void setFontFace(int face);
int fontFace();   // the face last asked for
void unloadFonts();
// Cost of building font atlases (one per size and weight, made the first time a size is drawn): the --perf report prints it.
struct FontStats {
    int loads = 0, clears = 0;
    double totalMs = 0, worstMs = 0;
};
const FontStats& fontStats();
// Builds the atlases for these (size, bold) pairs now (the loading screen does it, so no size is first made in the middle of a match).
void warmFonts(const std::vector<std::pair<float, bool>>& sizes);
// After a resize the atlases are gone: call once a frame to rebuild up to `count` of the ones that were in use, a few per frame.
void pumpFonts(int count);
std::vector<std::pair<float, bool>> fontSizesUsed();   // every (size, bold) asked for so far (the --perf report prints them)
float textWidth(const std::string& s, float size, bool bold = false);
void text(const std::string& s, float x, float y, float size, Color c, bool bold = false);
void textCentered(const std::string& s, float cx, float y, float size, Color c, bool bold = false);
void textRight(const std::string& s, float rx, float y, float size, Color c, bool bold = false);
void textShadow(const std::string& s, float cx, float y, float size, Color c, bool bold = true);
// Cartoon lettering: the text with a solid outline `thick` canvas units wide (drawn as copies around it), the way the table and the cabin are inked.
void textOutlined(const std::string& s, float x, float y, float size, Color fill, Color outline, float thick, bool bold = true);
void textOutlinedCentered(const std::string& s, float cx, float y, float size, Color fill, Color outline, float thick, bool bold = true);
std::vector<std::string> wrap(const std::string& s, float maxWidth, float size, bool bold = false);
float wrapped(const std::string& s, float x, float y, float maxWidth, float size, Color c, int maxLines = 99, bool bold = false);
std::string fitWithEllipsis(const std::string& s, float maxWidth, float size, bool bold = false);

// Hand-lettered comic card lettering (always uses Comic Sans when installed, independent of HUD font setting).
float cardTextWidth(const std::string& s, float size, bool bold = false);
float cardTextHeight(const std::string& s, float size, bool bold = false);
void cardTextCenteredAt(const std::string& s, float cx, float cy, float size, Color c, float rotDeg = 0.0f, bool bold = false);
void cardTextRotatedAt(const std::string& s, Vector2 pivot, Vector2 origin, float size, float rotDeg, Color c, bool bold = false);

// ----- backgrounds and shapes -----
void screenBackground();   // draw-surface space, call outside camera()
void panel(Rectangle r, Color fill, float roundness = 0.06f, bool shadow = true);
void heart(float cx, float cy, float size, Color c);
void swordIcon(float cx, float cy, float size, Color c);
void shieldIcon(float cx, float cy, float size, Color c);
void cardsIcon(float cx, float cy, float size, Color c);
void discardIcon(float cx, float cy, float size, Color c);
void gearIcon(float cx, float cy, float size, Color c, float rotDeg = 0.0f);
void arrow(Vector2 from, Vector2 to, float thickness, Color c);

// ----- widgets (return true when the value changed or the button was clicked) -----
enum class ButtonStyle { Primary, Secondary, Danger, Ghost };
bool button(Rectangle r, const std::string& label, bool enabled = true, ButtonStyle style = ButtonStyle::Primary, float fontSize = 20,
            bool hot = false);
bool toggle(Rectangle r, const std::string& label, bool& value);
bool selector(Rectangle r, const std::string& label, const std::vector<std::string>& options, int& index);
bool slider(Rectangle r, const std::string& label, float& value);

// Tooltip drawn on top of everything at the end of the frame (call flushTooltip() last).
void tooltip(const std::string& text, Vector2 anchor);
void flushTooltip();

void setClickSound(std::function<void()> fn);
void setAnimationsEnabled(bool on);
bool animationsEnabled();

float easeOutCubic(float t);
float easeInOutCubic(float t);
float easeOutBack(float t);
float easeOutQuint(float t);
float easeInQuad(float t);

} // namespace cw::ui
