// Which cards of the catalogued decks the engine does not execute, with the first sentence the compiler could not read.
// Usage: unsupported <data dir> [--tsv]     (one line per card: id | decks using it | type | reason | text)
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "Ability.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Scripted.hpp"

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) return 2;
    auto read = [&](const char* name) {
        std::ifstream in(fs::path(argv[1]) / name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = cw::parseCardArray(nlohmann::json::parse(read("cards_cache.json"))).cards;
    cw::attachAbilities(cards);
    std::map<int, const cw::Card*> byId;
    for (const auto& c : cards) byId[c.id] = &c;
    std::vector<std::string> errors;
    std::map<int, std::set<std::string>> usedBy;
    for (const auto& def : cw::parseDeckDefs(read("decks.json"), errors)) {
        for (const auto& [id, copies] : def.cards) {
            (void)copies;
            const auto it = byId.find(id);
            if (it == byId.end()) continue;
            const cw::Card& c = *it->second;
            if (c.abilityStatus == cw::AbilityStatus::Unsupported || !cw::isPlayableType(c.type)) usedBy[id].insert(def.id);
        }
        if (def.heroId >= 0) usedBy[def.heroId].insert(def.id);
    }
    std::map<std::string, int> perDeck;
    for (const auto& [id, decks] : usedBy) {
        const cw::Card& c = *byId[id];
        if (c.type == cw::CardType::Hero && cw::isScriptedCard(id)) continue;
        std::string reason;
        if (c.type == cw::CardType::Creature || c.type == cw::CardType::Spell || c.type == cw::CardType::Building) reason = cw::compileAbility(c).reason;
        std::string text = c.ability;
        for (char& ch : text) if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
        std::string deckList;
        for (const auto& d : decks) deckList += (deckList.empty() ? "" : ",") + d;
        std::cout << id << "\t" << deckList << "\t" << cw::toString(c.type) << "\t" << c.name << "\t" << reason << "\t" << text << "\n";
        for (const auto& d : decks) ++perDeck[d];
    }
    std::cerr << usedBy.size() << " distinct cards or heroes without full support\n";
    for (const auto& [d, n] : perDeck) std::cerr << "  " << d << ": " << n << "\n";
    return 0;
}
