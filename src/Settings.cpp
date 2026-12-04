#include "Settings.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace cw {

namespace {

using nlohmann::json;

template <typename T>
T readOr(const json& j, const char* key, T fallback) {
    const auto it = j.find(key);
    if (it == j.end()) return fallback;
    try {
        return it->get<T>();
    } catch (const std::exception&) {
        return fallback;
    }
}

} // namespace

Settings parseSettings(const std::string& jsonText) {
    Settings s;
    json j;
    try {
        j = json::parse(jsonText);
    } catch (const std::exception&) {
        return s;
    }
    if (!j.is_object()) return s;

    const int mode = readOr<int>(j, "displayMode", 0);
    if (mode == 1) s.displayMode = DisplayMode::BorderlessFullscreen;
    if (mode == 2) s.displayMode = DisplayMode::ExclusiveFullscreen;

    const int w = readOr<int>(j, "width", s.resolution.width);
    const int h = readOr<int>(j, "height", s.resolution.height);
    if (w >= 960 && w <= 7680 && h >= 540 && h <= 4320) s.resolution = Resolution{w, h};

    s.vsync = readOr<bool>(j, "vsync", s.vsync);
    const int fps = readOr<int>(j, "fpsLimit", s.fpsLimit);
    if (std::find(kFpsOptions.begin(), kFpsOptions.end(), fps) != kFpsOptions.end()) s.fpsLimit = fps;
    s.highResCards = readOr<bool>(j, "highResCards", s.highResCards);
    s.masterVolume = std::clamp(readOr<float>(j, "masterVolume", s.masterVolume), 0.0f, 1.0f);
    s.soundEffects = readOr<bool>(j, "soundEffects", s.soundEffects);
    s.musicEnabled = readOr<bool>(j, "musicEnabled", s.musicEnabled);
    s.musicVolume = std::clamp(readOr<float>(j, "musicVolume", s.musicVolume), 0.0f, 1.0f);
    const int speed = readOr<int>(j, "botSpeed", 1);
    s.botSpeed = speed == 0 ? BotSpeed::Slow : (speed == 2 ? BotSpeed::Fast : BotSpeed::Normal);
    s.animations = readOr<bool>(j, "animations", s.animations);
    s.confirmBeforeFight = readOr<bool>(j, "confirmBeforeFight", s.confirmBeforeFight);
    s.showHints = readOr<bool>(j, "showHints", s.showHints);
    s.showFps = readOr<bool>(j, "showFps", s.showFps);
    const int font = readOr<int>(j, "fontFace", static_cast<int>(s.fontFace));
    if (font >= 0 && font < kFontFaceCount) s.fontFace = static_cast<FontFace>(font);
    if (readOr<int>(j, "hudStyle", 0) < kHudStyle) s.fontFace = FontFace::Comic;   // saved before the cartoon interface: it comes with its own lettering, once
    s.originalCards = readOr<bool>(j, "originalCards", s.originalCards);
    s.graphicsQuality = std::clamp(readOr<int>(j, "graphicsQuality", s.graphicsQuality), 0, 1);
    s.botDifficulty = std::clamp(readOr<int>(j, "botDifficulty", s.botDifficulty), 0, 2);
    s.playerName = readOr<std::string>(j, "playerName", "");
    if (s.playerName.size() > 32) s.playerName.clear();
    s.lastIp = readOr<std::string>(j, "lastIp", "");
    if (s.lastIp.size() > 15) s.lastIp.clear();
    s.lastDeck = std::max(0, readOr<int>(j, "lastDeck", 0));
    s.lastDeckId = readOr<std::string>(j, "lastDeckId", "");
    if (s.lastDeckId.size() > 64) s.lastDeckId.clear();
    return s;
}

std::string serializeSettings(const Settings& s) {
    json j;
    j["displayMode"] = static_cast<int>(s.displayMode);
    j["width"] = s.resolution.width;
    j["height"] = s.resolution.height;
    j["vsync"] = s.vsync;
    j["fpsLimit"] = s.fpsLimit;
    j["highResCards"] = s.highResCards;
    j["masterVolume"] = s.masterVolume;
    j["soundEffects"] = s.soundEffects;
    j["musicEnabled"] = s.musicEnabled;
    j["musicVolume"] = s.musicVolume;
    j["botSpeed"] = static_cast<int>(s.botSpeed);
    j["animations"] = s.animations;
    j["confirmBeforeFight"] = s.confirmBeforeFight;
    j["showHints"] = s.showHints;
    j["showFps"] = s.showFps;
    j["fontFace"] = static_cast<int>(s.fontFace);
    j["hudStyle"] = kHudStyle;
    j["originalCards"] = s.originalCards;
    j["graphicsQuality"] = s.graphicsQuality;
    j["botDifficulty"] = s.botDifficulty;
    j["playerName"] = s.playerName;
    j["lastIp"] = s.lastIp;
    j["lastDeck"] = s.lastDeck;
    j["lastDeckId"] = s.lastDeckId;
    return j.dump(2);
}

Settings loadSettings(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return Settings{};
    std::ostringstream ss;
    ss << in.rdbuf();
    return parseSettings(ss.str());
}

bool saveSettings(const std::filesystem::path& file, const Settings& s) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << serializeSettings(s);
    return static_cast<bool>(out);
}

double botStepSeconds(BotSpeed speed) {
    switch (speed) {
        case BotSpeed::Slow: return 1.15;
        case BotSpeed::Normal: return 0.7;
        case BotSpeed::Fast: return 0.3;
    }
    return 0.7;
}

} // namespace cw
