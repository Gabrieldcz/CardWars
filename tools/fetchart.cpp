// Fetches only the card images that the playable decks of data/decks.json still miss in data/img_cache (small and medium scans, whole
// card), then exits. Faster than `CardWars.exe --precache`, which walks the whole catalogue. Usage: fetchart <data dir> [timeout seconds]
#include <algorithm>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <thread>

#include "Ability.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "ImageCache.hpp"
#include "raylib.h"

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) return 2;
    SetTraceLogLevel(LOG_WARNING);
    const fs::path data = argv[1];
    const int timeout = argc > 2 ? std::atoi(argv[2]) : 300;
    auto read = [&](const char* name) {
        std::ifstream in(data / name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = cw::parseCardArray(nlohmann::json::parse(read("cards_cache.json"))).cards;
    cw::attachAbilities(cards);
    std::vector<std::string> errors;
    cw::ImageCache cache(data / "img_cache", 3);
    int queued = 0;
    std::set<int> seen;
    std::vector<fs::path> expected;   // pending() does not count a download that a worker is still running, so wait for the files themselves
    auto expect = [&](const std::string& relative) {
        if (!relative.empty()) expected.push_back(data / "img_cache" / (cw::ImageCache::cacheFileName(relative) + "__full1.qoi"));
    };
    for (const auto& def : cw::parseDeckDefs(read("decks.json"), errors)) {
        const auto built = cw::buildDeck(def, cards);
        if (built.cards.empty()) continue;   // only decks that can be played
        auto want = [&](const cw::Card& c) {
            if (!seen.insert(c.id).second) return;
            cache.prefetch(c.smallImagePath, cw::ArtCrop::Full);
            cache.prefetch(c.imagePath, cw::ArtCrop::Full);
            expect(c.smallImagePath);
            expect(c.imagePath);
            queued += 2;
        };
        for (const auto& [card, copies] : built.lines) { (void)copies; want(card); }
        if (built.hero) want(*built.hero);
    }
    const auto start = std::chrono::steady_clock::now();
    int done = 0;
    std::error_code ec;
    while (std::chrono::steady_clock::now() - start < std::chrono::seconds(timeout)) {
        done += cache.discardDecoded();
        const bool all = std::all_of(expected.begin(), expected.end(), [&](const fs::path& f) { return fs::exists(f, ec); });
        if (all && cache.pending() == 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    done += cache.discardDecoded();
    int missing = 0;
    for (const auto& f : expected) {
        if (!fs::exists(f, ec)) {
            ++missing;
            std::cout << "  still missing: " << f.filename().string() << "\n";
        }
    }
    std::cout << "requests " << queued << ", decoded " << done << ", missing files " << missing << "\n";
    return missing == 0 ? 0 : 1;
}
