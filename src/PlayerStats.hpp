#pragma once
// Persistent win/loss/draw statistics per deck, per Bot difficulty, and for human/online matches (saved to data/stats.json).
#include <array>
#include <filesystem>
#include <map>
#include <string>

namespace cw {

struct WinRecord {
    int wins = 0;
    int losses = 0;
    int draws = 0;

    int total() const { return wins + losses + draws; }
    int winPct() const {
        const int t = total();
        return t > 0 ? (wins * 100 + t / 2) / t : 0;
    }
    void add(int outcome) {
        if (outcome > 0) ++wins;
        else if (outcome < 0) ++losses;
        else ++draws;
    }
};

struct PlayerStats {
    std::map<std::string, WinRecord> byDeck;
    std::array<WinRecord, 3> byBotDifficulty{}; // 0 = Easy, 1 = Medium, 2 = Hard
    WinRecord vsHuman{};
    WinRecord online{};
    int totalMatches = 0;

    // outcome: +1 win, -1 loss, 0 draw; botDifficulty: 0..2 for vsBot, -1 otherwise.
    void recordMatch(const std::string& deckId, int outcome, int botDifficulty, bool isOnline) {
        ++totalMatches;
        if (!deckId.empty()) byDeck[deckId].add(outcome);
        if (botDifficulty >= 0 && botDifficulty < 3) {
            byBotDifficulty[static_cast<std::size_t>(botDifficulty)].add(outcome);
        } else {
            vsHuman.add(outcome);
            if (isOnline) online.add(outcome);
        }
    }

    WinRecord forDeck(const std::string& deckId) const {
        const auto it = byDeck.find(deckId);
        return it != byDeck.end() ? it->second : WinRecord{};
    }
};

// Pure: tolerant JSON serialization/parsing. Invalid input returns empty stats without throwing.
PlayerStats parsePlayerStats(const std::string& jsonText);
std::string serializePlayerStats(const PlayerStats& stats);

PlayerStats loadPlayerStats(const std::filesystem::path& file);
bool savePlayerStats(const std::filesystem::path& file, const PlayerStats& stats);

} // namespace cw
