#pragma once
#include <string>
#include <vector>

#include "Card.hpp"

namespace cw {

struct StarterDeckResult {
    std::vector<Card> deck;
    std::string error;        // non-empty when the catalog cannot supply a legal deck
    int fullEffectCards = 0;  // cards whose text has no rules text or is fully executed by the engine
    int partialEffectCards = 0; // cards whose text is NOT executed (they play as bare stats)
};

// Pure and deterministic. Uses only Creature/Building/Spell cards of `landscape` or Rainbow with cost <= kStarterMaxCost,
// at most kMaxCopiesPerCard copies per card id. Cards whose whole text the engine executes are always taken first;
// cards with unexecuted text are only used to reach the 40-card minimum.
StarterDeckResult buildStarterDeck(const std::vector<Card>& catalog, LandscapeType landscape);

} // namespace cw
