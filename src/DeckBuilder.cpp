#include "DeckBuilder.hpp"

#include <algorithm>
#include <map>

#include "Config.hpp"

namespace cw {

namespace {

bool eligible(const Card& c, LandscapeType landscape) {
    if (!isPlayableType(c.type) || !c.cost) return false;
    if (*c.cost > config::kStarterMaxCost) return false;
    return c.landscape == landscape || c.landscape == LandscapeType::Rainbow;
}

using Pool = std::vector<const Card*>;

// Adds cards round-robin until the deck reaches `targetSize`, never exceeding `maxCopies` per card id.
void fill(std::vector<Card>& deck, std::map<int, int>& copies, const Pool& pool, std::size_t targetSize, int maxCopies) {
    bool progressed = true;
    while (deck.size() < targetSize && progressed) {
        progressed = false;
        for (const Card* c : pool) {
            if (deck.size() >= targetSize) break;
            if (copies[c->id] >= maxCopies) continue;
            ++copies[c->id];
            deck.push_back(*c);
            progressed = true;
        }
    }
}

} // namespace

StarterDeckResult buildStarterDeck(const std::vector<Card>& catalog, LandscapeType landscape) {
    Pool creaturesFull, buildingsFull, spellsFull, partial;
    for (const Card& c : catalog) {
        if (!eligible(c, landscape)) continue;
        if (c.abilityStatus == AbilityStatus::Unsupported) {
            partial.push_back(&c);
        } else if (c.type == CardType::Creature) {
            creaturesFull.push_back(&c);
        } else if (c.type == CardType::Building) {
            buildingsFull.push_back(&c);
        } else {
            spellsFull.push_back(&c);
        }
    }
    const auto byId = [](const Card* a, const Card* b) { return a->id < b->id; };
    for (Pool* pool : {&creaturesFull, &buildingsFull, &spellsFull, &partial}) std::sort(pool->begin(), pool->end(), byId);

    StarterDeckResult out;
    std::map<int, int> copies;
    const int maxCopies = config::kMaxCopiesPerCard;

    // 1) fully working cards, keeping a sensible mix of creatures, buildings and spells.
    fill(out.deck, copies, creaturesFull, config::kStarterCreatureQuota, maxCopies);
    fill(out.deck, copies, buildingsFull, out.deck.size() + config::kStarterBuildingQuota, maxCopies);
    fill(out.deck, copies, spellsFull, out.deck.size() + config::kStarterSpellQuota, maxCopies);

    // 2) any remaining fully working card.
    Pool allFull;
    allFull.insert(allFull.end(), creaturesFull.begin(), creaturesFull.end());
    allFull.insert(allFull.end(), buildingsFull.begin(), buildingsFull.end());
    allFull.insert(allFull.end(), spellsFull.begin(), spellsFull.end());
    fill(out.deck, copies, allFull, config::kMinDeckSize, maxCopies);

    // 3) only now cards whose text is not executed, spread over as many different cards as possible.
    const std::size_t fullCount = out.deck.size();
    for (int limit = 1; limit <= maxCopies && out.deck.size() < static_cast<std::size_t>(config::kMinDeckSize); ++limit) {
        fill(out.deck, copies, partial, config::kMinDeckSize, limit);
    }

    if (out.deck.size() < static_cast<std::size_t>(config::kMinDeckSize)) {
        out.error = std::string("o catálogo só tem ") + std::to_string(out.deck.size()) + " cartas elegíveis para " + ptName(landscape) +
                    ", são necessárias " + std::to_string(config::kMinDeckSize);
        out.deck.clear();
        return out;
    }
    out.fullEffectCards = static_cast<int>(fullCount);
    out.partialEffectCards = static_cast<int>(out.deck.size() - fullCount);
    return out;
}

} // namespace cw
