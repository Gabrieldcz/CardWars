#pragma once
// The play table: a piece of furniture built inside the cabin's tree. A wooden top with thickness and worn, jointed edges
// stands on four legs; its centre is a shallow recess lined with a short layer of sage-green moss, lit from the cabin's round
// window (upper left of the table, so every shadow in the game falls down and to the right).
//
// Everything is drawn in the same 2.5D projection as the Lanes (layout::tableX), so the tops of the piles, cards and the
// recess share one plane. The moss texture is generated once at start-up; nothing is loaded from disk. Tufts and wood grain
// come from a fixed-seed generator, so the table looks identical every frame and on every machine.
#include "Layout.hpp"
#include "raylib.h"

namespace cw::ui {

class TableArt {
public:
    void init();       // after InitWindow
    void unload();
    // `felt` is layout::tableMat(...): the playable area. The wood top, legs and shadow are drawn around it.
    void draw(layout::Rect felt) const;

private:
    Texture2D moss_{};
    bool ready_ = false;
};

} // namespace cw::ui
