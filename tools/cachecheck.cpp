// Offline art audit: for every playable deck of data/decks.json, how many of the card images the game draws are already in
// data/img_cache (the ZIP must open and play without internet). Usage: cachecheck <data dir>
// The game draws each card from its original scan (small and medium), so those two files per card, plus the Hero, are required.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

#include "Ability.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "ImageCache.hpp"

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) return 2;
    const fs::path data = argv[1];
    auto read = [&](const char* name) {
        std::ifstream in(data / name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = cw::parseCardArray(nlohmann::json::parse(read("cards_cache.json"))).cards;
    cw::attachAbilities(cards);
    std::vector<std::string> errors;
    const auto defs = cw::parseDeckDefs(read("decks.json"), errors);
    auto has = [&](const std::string& relative, const char* suffix) {
        if (relative.empty()) return true;   // a card without that image path needs nothing
        const std::string base = cw::ImageCache::cacheFileName(relative);
        return fs::exists(data / "img_cache" / (base + suffix + ".qoi"));
    };
    int missingTotal = 0;
    std::set<std::string> missingNames;
    for (const auto& def : defs) {
        const auto built = cw::buildDeck(def, cards);
        if (built.lines.empty()) continue;
        int missing = 0, needed = 0;
        std::set<int> seen;
        auto check = [&](const cw::Card& c) {
            if (!seen.insert(c.id).second) return;
            needed += 2;
            const bool small = has(c.smallImagePath, "__full1"), medium = has(c.imagePath, "__full1");
            missing += !small + !medium;
            if (!small || !medium) missingNames.insert(c.displayName() + " (" + std::to_string(c.id) + ")");
        };
        for (const auto& [card, copies] : built.lines) { (void)copies; check(card); }
        if (built.hero) check(*built.hero);
        missingTotal += missing;
        std::cout << (def.id + std::string(30, ' ')).substr(0, 30) << " images needed " << needed << " missing " << missing << "\n";
    }
    for (const auto& n : missingNames) std::cout << "  missing art: " << n << "\n";
    std::cout << "missing images in total: " << missingTotal << "\n";
    return missingTotal == 0 ? 0 : 1;
}
