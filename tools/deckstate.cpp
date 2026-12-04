// Audit of data/decks.json against the real catalogue: for every deck its state, size, how many card copies have a text the engine
// does not execute, and why a deck cannot be played. Usage: deckstate <data dir> [--list]
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

#include "Ability.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) {
        std::cerr << "usage: deckstate <data dir> [--list]\n";
        return 2;
    }
    const bool list = argc > 2 && std::string(argv[2]) == "--list";
    auto read = [&](const char* name) {
        std::ifstream in(fs::path(argv[1]) / name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = cw::parseCardArray(nlohmann::json::parse(read("cards_cache.json"))).cards;
    cw::attachAbilities(cards);
    cw::applyTranslations(cards, nlohmann::json::parse(read("pt_br.json")));
    std::vector<std::string> errors;
    const auto defs = cw::parseDeckDefs(read("decks.json"), errors);
    for (const auto& e : errors) std::cout << "parse error: " << e << "\n";
    int bad = 0;
    std::set<std::string> ids;
    for (const auto& def : defs) {
        if (!ids.insert(def.id).second) { std::cout << "DUPLICATE id " << def.id << "\n"; ++bad; }
        const auto built = cw::buildDeck(def, cards);
        const auto state = cw::deckState(def, built);
        std::cout << (def.id + std::string(30, ' ')).substr(0, 30) << " " << (std::string(cw::deckStateLabel(state)) + std::string(24, ' ')).substr(0, 24)
                  << " total " << built.total << " unsupported " << built.unsupportedCopies << " evidence " << def.evidence;
        if (!built.error.empty()) std::cout << " | " << built.error;
        std::cout << "\n";
        if (def.hasList() && built.total != def.expectedTotal) { std::cout << "  SIZE MISMATCH\n"; ++bad; }
        if (list) for (const auto& n : built.unsupportedNames) std::cout << "    unsupported: " << n << "\n";
    }
    std::cout << defs.size() << " decks, " << bad << " problems\n";
    return bad == 0 ? 0 : 1;
}
