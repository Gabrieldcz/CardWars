#pragma once
// User preferences, saved as data/config.json. Parsing is pure and tolerant: unknown or invalid values fall back to defaults.
#include <array>
#include <filesystem>
#include <string>

namespace cw {

struct Resolution {
    int width = 1600;
    int height = 900;
};

// Window sizes offered in the settings screen (filtered by the monitor size at runtime).
inline constexpr std::array<Resolution, 7> kResolutions = {{
    {1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3200, 1800}, {3840, 2160},
}};

inline constexpr std::array<int, 5> kFpsOptions = {30, 60, 120, 144, 0}; // 0 = no limit

enum class DisplayMode { Windowed = 0, BorderlessFullscreen = 1, ExclusiveFullscreen = 2 };
enum class BotSpeed { Slow = 0, Normal = 1, Fast = 2 };
// Text font (Windows system fonts). Verdana and Tahoma were drawn for small sizes on screen; Comic Sans MS (comic.ttf) is the lettering
// of the cartoon interface, close to the hand lettering printed on the cards.
enum class FontFace { Verdana = 0, Tahoma = 1, SegoeUI = 2, Arial = 3, Comic = 4 };
inline constexpr int kFontFaceCount = 5;
// Version of the look of the interface, saved in config.json. Preferences saved before the cartoon interface (style 2) get its lettering once.
inline constexpr int kHudStyle = 2;

struct Settings {
    DisplayMode displayMode = DisplayMode::Windowed;
    Resolution resolution{1600, 900};
    bool vsync = true;
    int fpsLimit = 60;
    bool highResCards = true;
    float masterVolume = 0.7f; // 0..1
    bool soundEffects = true;
    bool musicEnabled = true;
    float musicVolume = 0.45f; // 0..1 relative to masterVolume
    BotSpeed botSpeed = BotSpeed::Normal;
    bool animations = true;
    bool confirmBeforeFight = true;
    bool showHints = true;
    bool showFps = false;      // frames per second counter in a corner of the screen (also toggled with F3)
    FontFace fontFace = FontFace::Comic;
    bool originalCards = false; // false = originais em português (padrão), true = originais em inglês com painel traduzido
    int botDifficulty = 0;     // the bot of "Jogar contra o Bot": 0 easy (the original bot), 1 medium, 2 hard
    int graphicsQuality = 1;   // 0 = standard (drawn at the window size), 1 = high (supersampled 2x: smooth edges whatever the driver's MSAA does)
    // remembered between sessions
    std::string playerName;
    std::string lastIp;
    int lastDeck = 0;           // index in decks.json, kept so older preferences still work
    std::string lastDeckId;     // stable id of the last deck ("prismo"); preferred over the index when present
};

// Pure: JSON text <-> Settings. Never throws; invalid input gives defaults for the affected fields.
Settings parseSettings(const std::string& jsonText);
std::string serializeSettings(const Settings& s);

Settings loadSettings(const std::filesystem::path& file);
bool saveSettings(const std::filesystem::path& file, const Settings& s);

double botStepSeconds(BotSpeed speed);

} // namespace cw
