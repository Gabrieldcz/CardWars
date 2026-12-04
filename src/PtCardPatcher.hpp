#pragma once
// Applies precomputed alpha-masked clean background patches (from PakVfs or disk) onto card images in memory.
#include <filesystem>

#include "CardPtLayout.hpp"
#include "raylib.h"

namespace cw {

// Composites cleaned background regions onto a trimmed original card scan (`img`, converted to RGBA8 if needed).
// Returns true if a precomputed patch PNG was applied; falls back to in-place color infill when uncached.
bool applyPtCardPatch(Image& img, int cardId, const std::filesystem::path& dataDir, const PtCardLayout* layout);

} // namespace cw
