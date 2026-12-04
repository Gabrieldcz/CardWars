#pragma once
// Pre-built decks read from data/decks.json: the official player decks of the physical game (a Hero, four Landscapes, and the
// published list with exact copy counts). Older files that only have id/name/hero/landscapes/cards still load.
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Card.hpp"
#include "Config.hpp"

namespace cw {

struct DeckSource {
    std::string url;
    std::string page;
};

struct DeckDef {
    std::string id;         // stable identifier ("prismo", "jake_doubles"...), never an index
    std::string name;       // Portuguese display name
    std::string set;
    std::string note;       // provenance shown to the player
    bool verified = false;  // true only when the publisher's own document shows this list (evidence "publisher")
    int heroId = -1;
    std::array<LandscapeType, config::kLaneCount> landscapes{};
    std::vector<std::pair<int, int>> cards; // card id, copies

    // catalogue fields (all optional in the JSON)
    std::string nameEn;
    std::string character;
    std::string product;
    std::string edition;
    std::string collection;                 // group the selector files the deck under
    std::string format = "duel";            // "duel" or "doubles"
    std::string status = "full-list";       // full-list | partial | announced-only
    std::string evidence = "none";          // publisher | third-party | conflict | none
    std::string conflict;                   // open disagreement between sources, if any
    int expectedTotal = 0;                  // exact size of the published list (0: not stated)
    std::vector<int> teamwork;              // Teamwork card ids that belong to the list (2x2 decks)
    std::vector<LandscapeType> knownLandscapes; // announced types of a deck whose list is not published
    std::vector<DeckSource> sources;

    bool hasList() const { return !cards.empty(); }
};

struct BuiltDeck {
    std::vector<Card> cards;        // the playable 40+ cards (empty when the deck cannot be played)
    std::optional<Card> hero;
    std::array<LandscapeType, config::kLaneCount> landscapes{};
    std::string error;              // empty when the deck is legal and every card exists in the catalog

    // inspection: the list as published, also for decks the engine cannot play
    std::vector<std::pair<Card, int>> lines;
    int total = 0;
    int unsupportedCopies = 0;      // copies whose rules text the engine does not execute (they play as bare stats)
    std::vector<std::string> unsupportedNames;
    std::string blockedReason;      // why the deck cannot be played (type or data the engine rejects), if so
};

// How far a deck can be trusted and played, in the order the selector shows it.
enum class DeckState {
    Verified,   // list confirmed by the publisher and every card's text is executed
    Playable,   // playable, but the list comes from a third party / has a conflict, or some texts are not executed
    Blocked,    // the list is known but the engine cannot load it (Teamwork cards, unreadable card...)
    NoList,     // no list published (announced, partial, pre-release)
};

// Pure: parses the JSON text. Returns the decks it could read and appends problems to `errors`.
std::vector<DeckDef> parseDeckDefs(const std::string& jsonText, std::vector<std::string>& errors);
// Pure: serializes custom player-built decks to JSON compatible with parseDeckDefs().
std::string serializeCustomDecks(const std::vector<DeckDef>& decks);
std::vector<DeckDef> loadCustomDecks(const std::filesystem::path& file, std::vector<std::string>& errors);
bool saveCustomDecks(const std::filesystem::path& file, const std::vector<DeckDef>& decks);
// Pure: resolves the ids against the catalog and checks the deck rules (exact published size, max copies, playable types).
BuiltDeck buildDeck(const DeckDef& def, const std::vector<Card>& catalog);
DeckState deckState(const DeckDef& def, const BuiltDeck& built);
const char* deckStateLabel(DeckState state);

} // namespace cw
