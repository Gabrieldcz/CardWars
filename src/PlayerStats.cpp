#include "PlayerStats.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace cw {

namespace {

using nlohmann::json;

WinRecord readRecord(const json& j) {
    WinRecord r;
    if (!j.is_object()) return r;
    try {
        r.wins = std::max(0, j.value("w", 0));
        r.losses = std::max(0, j.value("l", 0));
        r.draws = std::max(0, j.value("d", 0));
    } catch (const std::exception&) {
        return WinRecord{};
    }
    return r;
}

json writeRecord(const WinRecord& r) {
    return json{{"w", r.wins}, {"l", r.losses}, {"d", r.draws}};
}

} // namespace

PlayerStats parsePlayerStats(const std::string& jsonText) {
    PlayerStats out;
    json root;
    try {
        root = json::parse(jsonText);
    } catch (const std::exception&) {
        return out;
    }
    if (!root.is_object()) return out;
    try {
        out.totalMatches = std::max(0, root.value("totalMatches", 0));
        if (root.contains("byDeck") && root["byDeck"].is_object()) {
            for (const auto& [k, v] : root["byDeck"].items()) {
                if (!k.empty() && k.size() <= 96) out.byDeck[k] = readRecord(v);
            }
        }
        if (root.contains("byBotDifficulty") && root["byBotDifficulty"].is_array()) {
            const auto& arr = root["byBotDifficulty"];
            for (std::size_t i = 0; i < std::min<std::size_t>(3, arr.size()); ++i) {
                out.byBotDifficulty[i] = readRecord(arr[i]);
            }
        }
        if (root.contains("vsHuman")) out.vsHuman = readRecord(root["vsHuman"]);
        if (root.contains("online")) out.online = readRecord(root["online"]);
    } catch (const std::exception&) {
        return out;
    }
    return out;
}

std::string serializePlayerStats(const PlayerStats& stats) {
    json root;
    root["totalMatches"] = stats.totalMatches;
    json decks = json::object();
    for (const auto& [k, v] : stats.byDeck) {
        if (!k.empty() && v.total() > 0) decks[k] = writeRecord(v);
    }
    root["byDeck"] = std::move(decks);
    root["byBotDifficulty"] = json::array({
        writeRecord(stats.byBotDifficulty[0]),
        writeRecord(stats.byBotDifficulty[1]),
        writeRecord(stats.byBotDifficulty[2]),
    });
    root["vsHuman"] = writeRecord(stats.vsHuman);
    root["online"] = writeRecord(stats.online);
    return root.dump(2);
}

PlayerStats loadPlayerStats(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return PlayerStats{};
    std::ostringstream ss;
    ss << in.rdbuf();
    return parsePlayerStats(ss.str());
}

bool savePlayerStats(const std::filesystem::path& file, const PlayerStats& stats) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << serializePlayerStats(stats);
    return static_cast<bool>(out);
}

} // namespace cw
