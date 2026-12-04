// Card Wars prototype, graphical client (raylib 5.5), Portuguese UI.
//   --selftest <outdir>   plays a bot-vs-bot game, saves screenshots and a result file, then exits.
//   --seed N              repeats the same shuffle.
//   --res WxH             window size for this run (does not change the saved settings).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <future>
#include <thread>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "raylib.h"
#include "rlgl.h"

#include "Bot.hpp"
#include "AsyncThinker.hpp"
#include "BotLevels.hpp"
#ifdef CW_AUTOPILOT
#include "LearnedPolicy.hpp"
#include "PilotTrainer.hpp"
#include "StrongBot.hpp"
#include "ValueNet.hpp"
#endif
#include "CatalogLoader.hpp"
#include "Command.hpp"
#include "Config.hpp"
#include "DeckBuilder.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "ImageCache.hpp"
#include "HttpClient.hpp"
#include "Layout.hpp"
#include "Online.hpp"
#include "PlayerStats.hpp"
#include "RevealQueue.hpp"
#include "Scripted.hpp"
#include "Settings.hpp"
#include "PakVfs.hpp"
#include "AndroidBridge.hpp"
#include "ui/Audio.hpp"
#include "ui/CardRenderer.hpp"
#include "ui/Hud.hpp"
#include "ui/RoundedCards.hpp"
#include "ui/TableArt.hpp"
#include "ui/Theme.hpp"
#include "ui/WinWindow.hpp"
#if !defined(_WIN32) && !defined(__ANDROID__)
#include "ui/AppIconPng.hpp"
#endif

namespace {

using namespace cw;
namespace fs = std::filesystem;

constexpr std::size_t kMaxLogLines = 400;
constexpr int kSelftestMaxTurns = 400;
constexpr std::size_t kMaxNameLength = 16;
constexpr const char* kVersion = "v1.4";

constexpr std::array<LandscapeType, 7> kChoosable = {
    LandscapeType::BluePlains, LandscapeType::Cornfield, LandscapeType::UselessSwamp, LandscapeType::SandyLands,
    LandscapeType::NiceLands,  LandscapeType::IcyLands,  LandscapeType::LavaFlats,
};

std::size_t us(int i) { return static_cast<std::size_t>(i); }
const Color kIce{150, 212, 255, 255};

Rectangle toRl(const layout::Rect& r) { return Rectangle{r.x, r.y, r.w, r.h}; }
Vector2 centerOf(Rectangle r) { return Vector2{r.x + r.width / 2, r.y + r.height / 2}; }
Rectangle grow(Rectangle r, float d) { return Rectangle{r.x - d, r.y - d, r.width + 2 * d, r.height + 2 * d}; }

enum class Screen { Loading, Menu, Setup, Lobby, Rules, Settings, Pass, Mulligan, Playing, Over, Fatal, DeckList, Gallery, DeckEditor };
enum class Overlay { None, Pause, ConfirmFight, ConfirmForfeit, Discard, ConfirmFrozenBuilding, ConfirmSelfHarm };
enum class Mode { Bot, HotSeat, Online };

struct TextField {
    std::string value;
    bool focused = false;
};

enum class TargetSource { Hand, Ability, Hero, Revealed };

// Choosing the target(s) of a card, ability or Hero. Cards with two targets ask them one after the other.
struct TargetRequest {
    bool active = false;
    TargetSource source = TargetSource::Hand;
    int handIndex = -1;
    int lane = -1;
    bool building = false;
    std::vector<TargetSpec> specs;
    std::vector<Target> chosen;
    std::vector<Target> legal; // legal targets for the current step, minus the ones already chosen
    std::vector<bool> legalHarmful; // true when a friendly legal target causes net harm/damage/destruction
};

// Thawing one of your frozen Landscapes: pick the cards to discard.
struct ThawRequest {
    bool active = false;
    int lane = -1;
    int cost = 0;
    std::vector<int> picked;
};

// A deck the player can choose on the setup screen.
struct DeckOption {
    std::string name;
    std::string subtitle;
    std::string note;
    bool official = false;
    bool custom = false;
    bool verified = false;
    std::optional<Card> hero;
    std::array<LandscapeType, config::kLaneCount> landscapes{};
    std::vector<Card> cards;
    int fullEffect = 0;
    // catalogue (official & custom decks)
    DeckDef def;
    BuiltDeck built;                              // composition lines, unsupported copies, why it cannot be played
    DeckState state = DeckState::NoList;
    bool selectable() const { return (official || custom) && (state == DeckState::Verified || state == DeckState::Playable) && !cards.empty(); }
    bool onlineSelectable() const { return official && (state == DeckState::Verified || state == DeckState::Playable) && !cards.empty(); }
};

struct FloatText {
    std::string text;
    Vector2 pos{};
    Color color{};
    float age = 0;
    float duration = 1.15f;
    float size = 22;
    float driftX = 0;
};

struct HandVisual {
    int cardId = -1;
    float cx = 0, cy = 0, w = layout::kCardW, h = layout::kCardH, angleDeg = 0;
    bool initialized = false;
};

struct CardFlight {
    enum class Kind { Creature, Building, Spell, Teamwork };
    Card card;
    Kind kind = Kind::Creature;
    int side = 0;
    int lane = -1;
    Rectangle fromRect{};
    float fromRot = 0.0f;
    Rectangle toRect{};
    float toRot = 0.0f;
    Rectangle discardRect{};
    float elapsed = 0.0f;
    float duration = 0.42f;
    float arcHeight = 58.0f;
    bool flipFromBack = false;
    bool rotatedFace = false;
    bool spellBurstDone = false;
};

struct DrawFlight {
    Card card;
    int side = 0;
    int handIndex = -1;
    Rectangle fromRect{};
    float delay = 0.0f;
    float elapsed = 0.0f;
    float duration = 0.36f;
    bool faceUpEnd = false;
    bool backTurned = false;
};

struct DestroyAnim {
    Card card;
    int side = 0;
    Rectangle fromRect{};
    Rectangle toRect{};
    float fromAngleDeg = 0.0f;
    bool rotated = false;
    float elapsed = 0.0f;
    float duration = 0.50f;
};

struct BoardVfx {
    enum class Kind { LandRing, HitSlash, HealSpark, BuffGlow, FloopSwirl, FreezeBurst, ThawShatter, SpellPulse };
    Kind kind = Kind::LandRing;
    Vector2 pos{};
    Vector2 size{};
    Color color{255, 206, 86, 255};
    float elapsed = 0.0f;
    float duration = 0.44f;
    float seed = 0.0f;
};

struct ActionBeam {
    Vector2 from{};
    Vector2 to{};
    Color color{255, 206, 86, 255};
    std::string label;
    float elapsed = 0.0f;
    float duration = 1.15f;
};

struct DragState {
    bool pressed = false;
    bool active = false;
    int index = -1;
    Vector2 start{};
    Vector2 grab{};
};

struct MenuCard {
    const Card* card = nullptr;
    Vector2 pos{};
    Vector2 vel{};
    float rot = 0;
    float spin = 0;
    float size = 1;
};

// Corner radius (fraction of the short side) applied by drawTableQuad / outlineTableQuad while a scope is alive.
// Card-shaped quads (Landscapes, creatures, targets) use ui::kCardCorner; the felt, wood and legs stay square.
float g_quadCorner = 0.0f;
struct CornerScope {
    float previous;
    explicit CornerScope(float corner) : previous(g_quadCorner) { g_quadCorner = corner; }
    ~CornerScope() { g_quadCorner = previous; }
    CornerScope(const CornerScope&) = delete;
    CornerScope& operator=(const CornerScope&) = delete;
};

class App {
public:
    App(bool selftest, fs::path outDir, std::optional<unsigned> seed, std::optional<Resolution> forcedRes)
        : selftest_(selftest), outDir_(std::move(outDir)), forcedRes_(forcedRes) {
        if (seed) rng_.seed(*seed);
        names_[0].value = "Jogador 1";
        names_[1].value = "Jogador 2";
    }

#ifdef CW_AUTOPILOT
    void enableAutoplaySelftest() { autoSelftest_ = true; autoSpeed_ = 0.05f; }
#endif

    int run() {
#ifdef __ANDROID__
        const fs::path appDir = fs::path(cw::android::internalDataPath());
        dataDir_ = appDir / "data";
        std::error_code ec;
        fs::create_directories(dataDir_, ec);
        cw::vfs::initAndroid(appDir, cw::android::assetManager());
#else
        dataDir_ = fs::path(GetApplicationDirectory()) / "data";
        std::error_code ec;
        fs::create_directories(dataDir_, ec);
        cw::vfs::init(GetApplicationDirectory());
#endif
#ifdef CW_AUTOPILOT
        pilotTrainer_.loadSaved(dataDir_);
#endif
        settings_ = loadSettings(dataDir_ / "config.json");
        playerStats_ = loadPlayerStats(dataDir_ / "stats.json");
        if (forcedRes_) {
            settings_.displayMode = DisplayMode::Windowed;
            settings_.resolution = *forcedRes_;
        }
        if (noAnimation_) settings_.animations = false;   // --noanim: same information, shown at once
        if (gfxOverride_ >= 0) settings_.graphicsQuality = std::clamp(gfxOverride_, 0, 1);   // --gfx 0|1 (this run only)
        if (noFrameLimit_) { settings_.vsync = false; settings_.fpsLimit = 0; }              // --nolimit: frame-time measurements
        if (showFpsOverride_) settings_.showFps = true;                                      // --showfps (this run only)

#ifdef __ANDROID__
        // On high-DPI mobile OLEDs (400-450 PPI), 4x MSAA quadruples tile-memory bandwidth for negligible visual gain
        // because card textures already use trilinear mipmaps and card edges use fwidth() shader AA.
        InitWindow(0, 0, "Card Wars");
        SetExitKey(KEY_NULL);
#else
        unsigned flags = FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_ALWAYS_RUN | FLAG_WINDOW_HIDDEN;
        if (settings_.vsync) flags |= FLAG_VSYNC_HINT;
        SetConfigFlags(flags);
#ifdef CW_AUTOPILOT
        InitWindow(settings_.resolution.width, settings_.resolution.height, "Card Wars Auto");
#else
        InitWindow(settings_.resolution.width, settings_.resolution.height, "Card Wars");
#endif
        ui::configureDarkWindow(GetWindowHandle());
#ifndef _WIN32
        {
            Image appIcon = LoadImageFromMemory(".png", ui::kAppIconPng, static_cast<int>(ui::kAppIconPngSize));
            if (appIcon.data) {
                SetWindowIcon(appIcon);
                UnloadImage(appIcon);
            }
        }
#endif
        SetWindowMinSize(960, 540);
        SetExitKey(KEY_NULL);
#endif
        ui::initFonts();
        ui::initRoundedShader();
        ui::initCardBack();
        tableArt_.init();
        boardCards_ = LoadRenderTexture(4 * kAtlasCell, (kMaxPlayers + 1) * kAtlasCell);
        SetTextureFilter(boardCards_.texture, TEXTURE_FILTER_BILINEAR);
        std::string menuBgBytes;
        if (vfs::readAsset("menu-background.png", menuBgBytes)) {
            Image bgImg = LoadImageFromMemory(".png", reinterpret_cast<const unsigned char*>(menuBgBytes.data()), static_cast<int>(menuBgBytes.size()));
            if (bgImg.data) {
                menuBackground_ = LoadTextureFromImage(bgImg);
                UnloadImage(bgImg);
                if (IsTextureValid(menuBackground_)) {
                    GenTextureMipmaps(&menuBackground_);
                    SetTextureFilter(menuBackground_, TEXTURE_FILTER_TRILINEAR);
                }
            }
        } else {
            const auto menuBackgroundPath = (dataDir_ / "menu-background.png").string();
            if (FileExists(menuBackgroundPath.c_str())) {
                menuBackground_ = LoadTexture(menuBackgroundPath.c_str());
                if (IsTextureValid(menuBackground_)) {
                    GenTextureMipmaps(&menuBackground_);
                    SetTextureFilter(menuBackground_, TEXTURE_FILTER_TRILINEAR);
                }
            }
        }
        std::string cabinBytes;
        if (vfs::readAsset("cabana.png", cabinBytes)) {
            Image cabinImage = LoadImageFromMemory(".png", reinterpret_cast<const unsigned char*>(cabinBytes.data()), static_cast<int>(cabinBytes.size()));
            if (cabinImage.data) {
#ifndef __ANDROID__
                if (cabinImage.width > 0 && cabinImage.width < 3000) ImageResize(&cabinImage, cabinImage.width * 2, cabinImage.height * 2);
#endif
                cabin_ = LoadTextureFromImage(cabinImage);
                UnloadImage(cabinImage);
                if (IsTextureValid(cabin_)) {
                    GenTextureMipmaps(&cabin_);
                    SetTextureFilter(cabin_, TEXTURE_FILTER_TRILINEAR);
                }
            }
        } else {
            const auto cabinFile = (dataDir_ / "cabana.png").string();
            if (FileExists(cabinFile.c_str())) {
                Image cabinImage = LoadImage(cabinFile.c_str());
#ifndef __ANDROID__
                if (cabinImage.data && cabinImage.width > 0 && cabinImage.width < 3000) ImageResize(&cabinImage, cabinImage.width * 2, cabinImage.height * 2);
#endif
                if (cabinImage.data) {
                    cabin_ = LoadTextureFromImage(cabinImage);
                    UnloadImage(cabinImage);
                }
                if (IsTextureValid(cabin_)) {
                    GenTextureMipmaps(&cabin_);
                    SetTextureFilter(cabin_, TEXTURE_FILTER_TRILINEAR);
                }
            }
        }
        audio_.init();
        ui::setClickSound([this] { audio_.play(ui::Sfx::Click); });
        applyNonWindowSettings();
        if (!settings_.playerName.empty()) names_[0].value = settings_.playerName;
        ipField_.value = settings_.lastIp;

#ifdef __ANDROID__
        images_ = std::make_unique<ImageCache>(dataDir_ / "img_cache", 2);
#else
        images_ = std::make_unique<ImageCache>(dataDir_ / "img_cache", 3);
#endif
        catalogFuture_ = std::async(std::launch::async, [this] { return loadCatalog(dataDir_, catalogError_); });

#ifdef __ANDROID__
        // EGL hardware vsync (eglSwapInterval(1)) paces frames cleanly at native refresh rate (60/90/120Hz).
        // Calling SetTargetFPS(60) on top of eglSwapInterval(1) causes nanosleep overshoot to miss vsync and halve FPS to 30-40.
        SetTargetFPS(settings_.fpsLimit == 30 ? 30 : 0);
#else
        // Size & position the hidden window, paint the first dark/loading frame into the framebuffer, and ONLY THEN
        // reveal the window — completely eliminating the brief white Win32 startup flash on double-click launch.
        const bool startExclusive = settings_.displayMode == DisplayMode::ExclusiveFullscreen;
        if (startExclusive) {
            const int mon = GetCurrentMonitor();
            const int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
            const auto origin = GetMonitorPosition(mon);
            SetWindowState(FLAG_WINDOW_UNDECORATED);
            if (mw > 0 && mh > 0) {
                SetWindowPosition(static_cast<int>(origin.x), static_cast<int>(origin.y));
                SetWindowSize(mw, mh);
            }
        } else {
            applyWindowSettings(true);
        }
        ui::setSupersample(1.0f);
        ui::beginFrame();
        BeginDrawing();
        ClearBackground(Color{16, 12, 28, 255});
        ui::clearAmbient();
        ui::screenBackground();
        BeginMode2D(ui::camera());
        draw();
        EndMode2D();
        EndDrawing();
        ClearWindowState(FLAG_WINDOW_HIDDEN);
        if (startExclusive) applyWindowSettings(true);
#endif

        bool focused = IsWindowFocused();
        while (!WindowShouldClose() && !quit_) {
            if (pendingWindowApply_) {
                pendingWindowApply_ = false;
                applyWindowSettings(false);
                focused = IsWindowFocused();
            }
            // in the background (e.g. waiting for the online opponent) the window is limited to 30 FPS
            const bool hasFocus = IsWindowFocused();
            if (hasFocus != focused) {
                focused = hasFocus;
#ifndef __ANDROID__
                // raylib disables GLFW auto-iconify. Release the exclusive monitor on Alt+Tab, and re-assert above taskbar on return.
                if (!focused && IsWindowFullscreen() && !IsWindowMinimized()) MinimizeWindow();
                else if (focused && IsWindowFullscreen()) ui::enforceExclusiveFullscreen(GetWindowHandle());
                SetTargetFPS(focused ? settings_.fpsLimit : (settings_.fpsLimit == 0 ? 30 : std::min(settings_.fpsLimit, 30)));
#endif
            }
            const float dt = selftest_ ? 1.0f/60.0f : std::min(GetFrameTime(), 0.05f);
            ++frame_;
            const double tStart = GetTime();
            ui::setSupersample(frameSupersample());
            const bool supersampled = ui::supersample() > 1.0f && ensureFrameTarget();
            if (!supersampled) ui::setSupersample(1.0f);   // no render texture (driver refused): this frame is drawn at the window size
            ui::beginFrame();
            {
                const Rectangle vis = visibleArea();
                layout::updateViewport(vis.x, vis.width);
            }
#ifdef __ANDROID__
            ui::pumpFonts(2);
#else
            ui::pumpFonts(3);
#endif
            images_->pump();
            update(dt);
            const double tUpdate = GetTime();
            if (game_ && (screen_ == Screen::Playing || screen_ == Screen::Over)) { prepareTableLayer(); prepareBoardCards(); }
            const double tAtlas = GetTime();
            BeginDrawing();
            ClearBackground(Color{6, 8, 14, 255});
            if (supersampled) {   // the whole frame goes into a surface 2x the window and is shrunk below: smooth edges and text, no matter what MSAA does
                BeginTextureMode(frameRT_);
                ClearBackground(Color{6, 8, 14, 255});
            }
            if (game_ && (screen_ == Screen::Playing || screen_ == Screen::Over || screen_ == Screen::Mulligan)) {
                ui::setAmbient(themeOf(game_->opposingLane(viewer_, 0).side), themeOf(viewer_));
            }
            else ui::clearAmbient();
            // Every screen except Fatal draws a 100% opaque full-viewport backdrop (tableLayer_, cabin_, or drawTitleScene);
            // skipping the 7-pass fullscreen gradient/circle screenBackground saves ~23M pixel writes/frame on high-DPI phones.
            if (screen_ == Screen::Fatal) { Prof t(this, "screen background"); ui::screenBackground(); }
            BeginMode2D(ui::camera());
            draw();
            ui::flushTooltip();
            EndMode2D();
            if (supersampled) {
                EndTextureMode();
                DrawTexturePro(frameRT_.texture, Rectangle{0, 0, static_cast<float>(frameRTW_), -static_cast<float>(frameRTH_)},
                               Rectangle{0, 0, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())}, Vector2{0, 0}, 0.0f, WHITE);
            }
            if (selftest_) selftestShots();
            const double tDraw = GetTime();
            EndDrawing();
            const double tEnd = GetTime();
            trackFrame(tStart, tUpdate, tAtlas, tDraw, tEnd);
            if (selftest_ && frame_ >= 30 && frame_ <= 65) { perfSum_ += static_cast<double>(GetFrameTime()); ++perfFrames_; }
            if (selftest_ && selftestDone_) {
                writePerfReport();
                break;
            }
        }
        if (perfLog_ && !selftest_) writePerfReport();

        if (online()) {
            if (game_ && game_->phase() != Phase::Over && online_.isHost() && game_->alive(viewer_)) submit(Command::forfeit(viewer_));
            online_.leave();
        }
        if (game_ && game_->started() && !savedAudit_) saveAudit(); // closed in the middle of a match
#ifdef CW_AUTOPILOT
        pilotTrainer_.stop();
#endif
        if (catalogFuture_.valid()) catalogFuture_.wait();
        images_.reset();
        if (IsTextureValid(cabin_)) UnloadTexture(cabin_);
        if (IsTextureValid(menuBackground_)) UnloadTexture(menuBackground_);
        UnloadRenderTexture(boardCards_);
        if (IsRenderTextureValid(tableLayer_)) UnloadRenderTexture(tableLayer_);
        if (IsRenderTextureValid(frameRT_)) UnloadRenderTexture(frameRT_);
        tableArt_.unload();
        ui::unloadCardBack();
        ui::unloadRoundedShader();
        ui::unloadFonts();
        audio_.shutdown();
        CloseWindow();
        return exitCode_;
    }

private:
    // ------------------------------------------------------------------ state
    bool selftest_;
    fs::path outDir_;
    std::optional<Resolution> forcedRes_;
    fs::path dataDir_;
    bool quit_ = false;
    int exitCode_ = 0;
    long frame_ = 0;
    std::mt19937 rng_{std::random_device{}()};

    Settings settings_;
    Settings editing_;
    Screen settingsReturn_ = Screen::Menu;
    Screen rulesReturn_ = Screen::Menu;
    ui::AudioBank audio_;

    Screen screen_ = Screen::Loading;
    Overlay overlay_ = Overlay::None;
    Mode mode_ = Mode::Bot;
    std::future<std::optional<CatalogResult>> catalogFuture_;
    std::string catalogError_;
    std::optional<CatalogResult> catalog_;
    std::map<int, std::vector<const Card*>> landscapeArt_; // landscape type -> Landscape cards (art for lanes)
    std::vector<MenuCard> menuCards_;
    Texture2D menuBackground_{};
    float menuBgOffsetX_ = 0.0f;
    Texture2D cabin_{};
    static constexpr int kAtlasCell = 192;
    RenderTexture2D boardCards_{};
    int atlasScale_ = 1;   // atlas pixels per atlas unit (1..3), see prepareBoardCards
    std::uint64_t boardCardsSignature_ = 0;   // what the atlas currently shows (see boardCardsSignature)
    // The table, the cabin and the side panel's boards never change during a match: they are drawn once into this texture (the size of the
    // draw surface) and every frame only copies it.
    RenderTexture2D tableLayer_{};
    int tableLayerW_ = 0, tableLayerH_ = 0;
    bool tableLayerMulti_ = false;
    std::string tableLayerStyle_;
    float tableLayerScale_ = 0.0f;
    float tableLayerVisX_ = 0.0f, tableLayerVisW_ = 0.0f, tableLayerSideX_ = 0.0f, tableLayerLeftW_ = 0.0f;
    std::uint64_t tableLayerTerrainSig_ = 0;
    bool tableLayerHasTerrains_ = false;
    bool tableLayerBroken_ = false;
    // Supersampled frame (settings_.graphicsQuality): the canvas is drawn into this texture, 2x the window, and shrunk to the window.
    RenderTexture2D frameRT_{};
    int frameRTW_ = 0, frameRTH_ = 0;
    bool frameTargetBroken_ = false;

    float frameSupersample() const {
#ifdef __ANDROID__
        return 1.0f; // mobile displays already have high native pixel density; avoid 2x 4K FBO overhead
#else
        if (settings_.graphicsQuality < 1 || frameTargetBroken_) return 1.0f;
        const int w = GetScreenWidth() * 2, h = GetScreenHeight() * 2;
        return (w <= 0 || h <= 0 || w > 8192 || h > 8192) ? 1.0f : 2.0f;   // stays inside the texture size every driver accepts
#endif
    }

    // (Re)creates the supersampled surface when the window size changed. False when the driver cannot make it.
    bool ensureFrameTarget() {
        const Vector2 fb = ui::framebufferSize();
        const int w = static_cast<int>(fb.x), h = static_cast<int>(fb.y);
        if (w <= 0 || h <= 0) return false;
        if (IsRenderTextureValid(frameRT_) && w == frameRTW_ && h == frameRTH_) return true;
        if (IsRenderTextureValid(frameRT_)) UnloadRenderTexture(frameRT_);
        frameRT_ = LoadRenderTexture(w, h);
        if (!IsRenderTextureValid(frameRT_)) { frameTargetBroken_ = true; return false; }
        SetTextureFilter(frameRT_.texture, TEXTURE_FILTER_BILINEAR);   // exactly 2x: every window pixel is the average of its 2x2 block
        SetTextureWrap(frameRT_.texture, TEXTURE_WRAP_CLAMP);
        frameRTW_ = w;
        frameRTH_ = h;
        return true;
    }
    std::string fatalMessage_;

    std::unique_ptr<ImageCache> images_;
    std::optional<Game> game_;

    std::array<TextField, 2> names_;
    // ----- online
    OnlineSession online_;
    TextField ipField_;
    // ----- Android touch / keyboard / clipboard helpers
    static constexpr int kFieldName0 = 0;
    static constexpr int kFieldName1 = 1;
    static constexpr int kFieldIp = 2;
    static constexpr int kFieldGallerySearch = 3;
    static constexpr int kFieldEditorSearch = 4;
    static constexpr int kFieldEditorName = 5;
    bool touchScrollActive_ = false;
    float touchScrollLastY_ = 0.0f;
    bool touchInspectArmed_ = false;
    std::optional<LanePosition> touchInspectLane_;
#ifdef CW_MOBILE_LAYOUT
    std::optional<Card> zoomCard_;
    bool zoomOnBoard_ = false;
    int zoomAtk_ = -1, zoomDef_ = -1, zoomDmg_ = 0, zoomTokens_ = 0;
    bool mobileLogOpen_ = false;
    bool mobileChatOpen_ = false;
    bool mobileInspectMode_ = false;
    float mobileLogScroll_ = 0.0f;

    void openCardZoom(const Card& c, bool onBoard = false, int atk = -1, int def = -1, int dmg = 0, int tokens = 0) {
        zoomCard_ = c;
        zoomOnBoard_ = onBoard;
        zoomAtk_ = atk;
        zoomDef_ = def;
        zoomDmg_ = dmg;
        zoomTokens_ = tokens;
        mobileLogOpen_ = false;
        mobileChatOpen_ = false;
        audio_.play(ui::Sfx::Click);
    }
#endif

    static bool backPressed() { return IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK); }

    static void copyToClipboard(const std::string& text) {
#ifdef __ANDROID__
        cw::android::setClipboardText(text);
#else
        SetClipboardText(text.c_str());
#endif
    }

    static std::string pasteFromClipboard() {
#ifdef __ANDROID__
        return cw::android::getClipboardText();
#else
        const char* clip = GetClipboardText();
        return clip ? std::string(clip) : std::string();
#endif
    }

    float touchScrollDelta(Rectangle area) {
#ifdef CW_MOBILE_LAYOUT
        const Vector2 m = ui::mouse();
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, area)) {
            touchScrollActive_ = true;
            touchScrollLastY_ = m.y;
            return 0.0f;
        }
        if (touchScrollActive_) {
            if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                touchScrollActive_ = false;
                return 0.0f;
            }
            const float dy = m.y - touchScrollLastY_;
            touchScrollLastY_ = m.y;
            return dy;
        }
        return 0.0f;
#else
        (void)area;
        return 0.0f;
#endif
    }
    std::string signature_;
    std::vector<std::pair<std::string, std::string>> localIps_;
    MatchFormat lobbyFormat_ = MatchFormat::Duel;
    // ----- polish
    ui::TableArt tableArt_;              // wooden table with the moss recess
    RevealQueue reveals_;                // top-of-deck reveals shown one after another, with their origin and destination
    std::optional<Card> reveal_;         // card the opponent just played, shown big for a moment
    std::string revealWho_;
    float revealTimer_ = 0;
    struct MatchStats {
        std::array<int, kMaxPlayers> played{};
        std::array<int, kMaxPlayers> damageReceived{};
        std::array<int, kMaxPlayers> lostCreatures{};
    } stats_;
    std::array<std::string, kMaxPlayers> chatText_;
    std::array<float, kMaxPlayers> chatTimer_{};
    std::vector<DeckOption> decks_;
    struct CollectionInfo { std::string id, title, subtitle; };
    std::vector<CollectionInfo> collections_;
    std::array<int, 2> viewDeck_{-1, -1};       // deck being inspected in each setup column (it may not be playable)
    std::array<int, 2> deckPage_{0, 0};
    std::array<int, 2> deckTab_{0, 0};          // 0 = all, then one tab per collection
    int deckListSide_ = 0;                      // deck whose composition the list screen shows
    Screen deckListReturn_ = Screen::Setup;
    float deckListScroll_ = 0;
    std::string deckLoadNote_;
    std::array<int, 2> chosen_{-1, -1};
    bool botRandom_ = true;
    std::array<std::array<LandscapeType, config::kLaneCount>, 2> laneOrder_{};
    std::array<int, 2> laneSwapPick_{-1, -1};
    std::array<std::string, kMaxPlayers> deckNames_;
    std::array<std::string, kMaxPlayers> deckIds_;
    PlayerStats playerStats_;
    bool recordedStats_ = false;
    bool returnFromChoice_ = false;

    // ----- Card Gallery & Custom Deck Editor
    std::vector<DeckDef> customDecks_;
    std::set<int> deckArtIds_; // card IDs present in official decks (guaranteed local art cached on disk)
    TextField gallerySearch_;
    int galleryTypeFilter_ = 0; // 0=Todos, 1=Criatura, 2=Magia, 3=Construção, 4=Herói, 5=Equipe
    int galleryLandFilter_ = 0; // 0=Todos, 1..7=kChoosable, 8=Rainbow
    int galleryPage_ = 0;
    int gallerySelectedId_ = -1;
    int galleryHoveredId_ = -1;

    TextField editorSearch_;
    TextField editorName_;
    int editorTypeFilter_ = 0;  // 0=Todos, 1=Criatura, 2=Magia, 3=Construção, 4=Herói
    int editorLandFilter_ = 0;  // 0=Todos, 1..7=kChoosable, 8=Rainbow
    int editorPage_ = 0;
    float editorListScroll_ = 0.0f;
    std::string editorDeckId_;
    std::array<LandscapeType, config::kLaneCount> editorLands_{
        LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::BluePlains, LandscapeType::BluePlains};
    int editorHeroId_ = -1;
    std::map<int, int> editorCards_;
    int editorHoverId_ = -1;
    bool editorDeleteConfirm_ = false;
    Screen editorReturn_ = Screen::Menu;

    int viewer_ = 0;
    Screen afterPass_ = Screen::Playing;
    int passTarget_ = 0;
    int mulliganCursor_ = 0;
    int mulliganHover_ = -1;
    int discardViewSide_ = 0;
    float discardScroll_ = 0;

    std::vector<std::string> log_;
    std::vector<std::string> wrappedLog_;
    std::size_t wrappedFor_ = static_cast<std::size_t>(-1);
    std::vector<FloatText> floats_;
    std::vector<HandVisual> handVis_;
    std::vector<CardFlight> flights_;
    std::vector<DrawFlight> drawFlights_;
    std::vector<DestroyAnim> destroyAnims_;
    std::vector<BoardVfx> vfx_;
    std::vector<ActionBeam> beams_;
    std::optional<Card> prevBoardCard_[kMaxPlayers][config::kLaneCount];
    float shake_[kMaxPlayers][config::kLaneCount]{};
    float lunge_[kMaxPlayers][config::kLaneCount]{};
    float flash_[kMaxPlayers][config::kLaneCount]{};
    float appear_[kMaxPlayers][config::kLaneCount]{};
    float landBounce_[kMaxPlayers][config::kLaneCount]{};
    float buildingBounce_[kMaxPlayers][config::kLaneCount]{};
    float hitFlash_[kMaxPlayers][config::kLaneCount]{};
    float healFlash_[kMaxPlayers][config::kLaneCount]{};
    float cardAngle_[kMaxPlayers][config::kLaneCount]{};
    int prevCreatureId_[kMaxPlayers][config::kLaneCount]{};
    bool hadCreature_[kMaxPlayers][config::kLaneCount]{};
    float barShake_[kMaxPlayers]{};
    float barFlash_[kMaxPlayers]{};
    bool barFlashHeal_[kMaxPlayers]{};
    float shownHp_[kMaxPlayers]{};
    float turnBannerTimer_ = 0.0f;
    float turnBannerDur_ = 1.25f;
    std::string turnBannerText_;
    std::string turnBannerSub_;
    bool turnBannerMine_ = false;
    float phasePillT_ = 0.0f;
    Overlay lastOverlay_ = Overlay::None;
    float overlayAnim_ = 1.0f;
    bool overlayOpenedThisFrame_ = false;
    bool pendingWindowApply_ = false;
    bool pauseAudioDirty_ = false;
    Screen lastScreen_ = Screen::Loading;
    float screenFade_ = 1.0f;
    float menuGearHover_ = 0.0f;
    std::unordered_map<std::string, float> menuBtnHover_;
    std::unordered_map<std::string, float> menuBtnPress_;
    int lastActionsLeft_ = -1;
    float actionCoinPop_ = 0.0f;
    // Fast-path caches avoiding redundant script/rule evaluation on unchanged frames
    std::uint64_t quickAtlasFp_ = 0;
    int quickAtlasScale_ = -1;
    unsigned quickAtlasGen_ = 0;
    bool quickAtlasOrig_ = false;
    bool quickAtlasMulti_ = false;
    bool quickAtlasValid_ = false;
    struct FrameRuleCache {
        std::uint64_t fp = 0;
        int viewer = -1;
        bool valid = false;
        std::vector<std::string> whyNot;
        std::vector<int> effCost;
        std::array<bool, config::kLaneCount> canActCreature{};
        std::array<bool, config::kLaneCount> canActBuilding{};
        std::array<bool, config::kLaneCount> canAttack{};
        bool canUseHero = false;
        bool hasSomething = false;
    } ruleCache_;
    struct PendingPlayPose {
        Rectangle rect{};
        float rot = 0.0f;
        bool fromDrag = false;
    };
    std::optional<PendingPlayPose> pendingPlayPose_;
    struct CachedLocalPlay {
        int cardId = -1;
        Rectangle rect{};
        float rot = 0.0f;
        double time = 0.0;
    };
    std::optional<CachedLocalPlay> cachedLocalPlay_;

    int selected_ = -1;
    int hoveredHand_ = -1;
    std::vector<float> handLift_;
    float dragVelX_ = 0.0f;
    float lastDragX_ = 0.0f;
    int revealTargetOffered_ = -1;   // reveal id whose target choice was already opened
    DragState drag_;
    TargetRequest target_;
    std::optional<Command> pendingCmd_; // waiting for "are you sure?"
    std::string selfHarmText_;
    int frozenBuildingHand_ = -1, frozenBuildingLane_ = -1; // Building waiting for confirmation on a frozen Landscape
    ThawRequest thaw_;
    std::optional<Card> preview_;
    bool previewOnBoard_ = false;
    int previewAtk_ = -1, previewDef_ = -1, previewDmg_ = 0, previewTokens_ = 0;
    std::string toast_;
    Color toastColor_{255, 130, 130, 255};
    double toastUntil_ = 0;
    double botTimer_ = 0.7;
    AsyncThinker botThinker_;          // Medium and Hard bots think here, in the background
    StrongMemory botMemory_;           // the positions the bot has already reached this turn (it never goes round in circles)
    std::mt19937 botRng_{std::random_device{}()};
    int lastActive_ = -1;
    float scrollY_ = 0;
    bool savedAudit_ = false;
    bool endSoundPlayed_ = false;

    // selftest
    int selftestStage_ = 0;
    int stageFrames_ = 0;
    bool shotInitial_ = false, shotInitialFocus_ = false;
    bool shotMid_ = false, shotFight_ = false, shotOver_ = false, selftestDone_ = false;
    int fightFreeze_ = 0, midFreeze_ = 0, overFrames_ = 0;
    int sceneFrame_ = 0;
    std::string shotPending_;
public:
    bool noAnimation_ = false;                // --noanim for this run only (the saved settings are not changed)
    int gfxOverride_ = -1;                    // --gfx 0|1: graphics quality for this run only
    bool noFrameLimit_ = false;               // --nolimit: no VSync and no FPS cap (to measure the frame time)
    int botLevelOverride_ = -1;               // --level 0|1|2: the bot difficulty for this run only
    double perfSum_ = 0.0;                    // selftest: frame time over frames 30..65
    int perfFrames_ = 0;
    bool perfLog_ = false;                    // --perf: frame-time statistics (average, percentiles, per stage) written to perf.txt when the run ends
    bool showFpsOverride_ = false;            // --showfps: the FPS counter is on for this run
    std::string scene_;                       // --scene duel|empty|full|reveal|zoom
    std::vector<Card> zoomCards_;             // scene "zoom": the Heroes and a few other cards, shown one by one in the side panel
    std::string tableStyle_ = "cabana";       // --table legacy keeps the previous table drawing for before/after comparisons
    std::array<int, 2> selftestDecks_{0, 1}; // --decks A,B (indices in data/decks.json)
    MatchFormat selftestFormat_ = MatchFormat::Duel;
    std::string selftestName_;
    std::string onlineSelftest_;              // --online host | --online join [ip]
    std::string onlineSelftestIp_ = "127.0.0.1";
private:

    // ------------------------------------------------------------------ frame time: the FPS counter and the --perf report
    struct FrameSamples {
        std::vector<float> frame, update, atlas, draw, present;   // milliseconds per frame, after the first 30 (warm-up)
        double lastEnd = 0;
    } samples_;
    bool shotThisFrame_ = false;
    // Where the drawing time goes (only with --perf): milliseconds and calls per named section, printed in perf.txt.
    struct ProfSlot { double ms = 0; long calls = 0; };
    std::map<std::string, ProfSlot> prof_;
    struct Prof {
        App* app; const char* name; double t0;
        Prof(App* a, const char* n) : app(a), name(n), t0(a->perfLog_ ? GetTime() : 0.0) {}
        ~Prof() { if (app->perfLog_ && app->frame_ > 30) { ProfSlot& s = app->prof_[name]; s.ms += (GetTime() - t0) * 1000.0; ++s.calls; } }
        Prof(const Prof&) = delete;
        Prof& operator=(const Prof&) = delete;
    };
    double fpsSince_ = 0;
    int fpsCount_ = 0;
    float fpsValue_ = 0, fpsMs_ = 0, fpsWorstMs_ = 0, fpsWorstWindow_ = 0, fpsWorkMs_ = 0;
    double fpsWorkSum_ = 0;   // CPU time spent preparing frames (everything but the wait for the screen): how much room the game has left

    // Called once per frame with the times (seconds) at its start, after update, after the card atlas, after drawing, and after the buffer swap.
    void trackFrame(double tStart, double tUpdate, double tAtlas, double tDraw, double tEnd) {
        const double interval = samples_.lastEnd > 0 ? tEnd - samples_.lastEnd : tEnd - tStart;
        samples_.lastEnd = tEnd;
        ++fpsCount_;
        fpsWorkSum_ += tDraw - tStart;
        fpsWorstWindow_ = std::max(fpsWorstWindow_, static_cast<float>(interval * 1000.0));
        if (tEnd - fpsSince_ >= 0.5) {   // the number on the screen is the average of the last half second
            fpsValue_ = static_cast<float>(fpsCount_ / (tEnd - fpsSince_));
            fpsMs_ = fpsValue_ > 0 ? 1000.0f / fpsValue_ : 0.0f;
            fpsWorkMs_ = static_cast<float>(fpsWorkSum_ / fpsCount_ * 1000.0);
            fpsWorstMs_ = fpsWorstWindow_;
            fpsCount_ = 0;
            fpsWorkSum_ = 0;
            fpsWorstWindow_ = 0;
            fpsSince_ = tEnd;
        }
        const bool shotFrame = shotThisFrame_;   // a screenshot (PNG export) takes a few hundred ms: not part of the game's frame time
        shotThisFrame_ = false;
        if ((!perfLog_ && !selftest_) || frame_ <= 30 || shotFrame) return;
        samples_.frame.push_back(static_cast<float>(interval * 1000.0));
        samples_.update.push_back(static_cast<float>((tUpdate - tStart) * 1000.0));
        samples_.atlas.push_back(static_cast<float>((tAtlas - tUpdate) * 1000.0));
        samples_.draw.push_back(static_cast<float>((tDraw - tAtlas) * 1000.0));
        samples_.present.push_back(static_cast<float>((tEnd - tDraw) * 1000.0));
    }

    static std::string statLine(std::vector<float> v, const char* name) {
        if (v.empty()) return std::string(name) + ": no samples\n";
        std::sort(v.begin(), v.end());
        double sum = 0;
        for (const float x : v) sum += x;
        const auto at = [&](double q) { return v[std::min(v.size() - 1, static_cast<std::size_t>(q * static_cast<double>(v.size())))]; };
        char buf[200];
        std::snprintf(buf, sizeof buf, "%-8s avg %7.3f  p50 %7.3f  p95 %7.3f  p99 %7.3f  max %8.3f ms\n", name, sum / static_cast<double>(v.size()), at(0.50), at(0.95), at(0.99), v.back());
        return buf;
    }

    void writePerfReport() {
        if (samples_.frame.empty()) return;
        std::ofstream perf(outDir_ / "perf.txt");
        perf << "window " << GetScreenWidth() << "x" << GetScreenHeight() << ", supersample " << ui::supersample() << ", vsync " << settings_.vsync << ", fps limit " << settings_.fpsLimit
             << ", frames " << samples_.frame.size() << "\n";
        perf << statLine(samples_.frame, "frame") << statLine(samples_.update, "update") << statLine(samples_.atlas, "atlas") << statLine(samples_.draw, "draw (cpu)")
             << statLine(samples_.present, "present");
        int slow = 0, hitches = 0;
        for (const float ms : samples_.frame) { slow += ms > 16.7f; hitches += ms > 33.4f; }
        perf << "frames over 16.7 ms: " << slow << ", over 33.4 ms: " << hitches << " (of " << samples_.frame.size() << ")\n";
        if (!prof_.empty()) {
            std::vector<std::pair<std::string, ProfSlot>> rows(prof_.begin(), prof_.end());
            std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });
            const double frames = static_cast<double>(std::max<std::size_t>(1, samples_.frame.size()));
            perf << "drawing sections (average per frame, ms):\n";
            for (const auto& [name, slot] : rows) {
                char line[160];
                std::snprintf(line, sizeof line, "  %-22s %7.3f ms/frame  (%ld calls)\n", name.c_str(), slot.ms / frames, slot.calls);
                perf << line;
            }
        }
        {
            perf << "font sizes used (canvas units, b = bold):";
            for (const auto& [size, bold] : ui::fontSizesUsed()) perf << ' ' << size << (bold ? "b" : "");
            perf << "\n";
        }
        const ui::FontStats& fs = ui::fontStats();
        perf << "fonts: " << fs.loads << " atlases built, " << fs.clears << " cache clears, " << fs.totalMs << " ms in total, worst " << fs.worstMs << " ms\n";
    }

    void toggleFps() {
        settings_.showFps = !settings_.showFps;
        if (screen_ == Screen::Settings) editing_.showFps = settings_.showFps;
        if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
    }

    // The counter: a small wooden sign in the top corner, the number coloured by how smooth the game is (green at 55 or more, amber, red).
    void drawFps() {
        const bool on = screen_ == Screen::Settings ? editing_.showFps : settings_.showFps;
        if (!on) return;
        const bool match = screen_ == Screen::Playing || screen_ == Screen::Over || screen_ == Screen::Mulligan || screen_ == Screen::Pass;
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const Rectangle r = match ? Rectangle{vp.sideX - 220.0f, 10.0f, 212.0f, 46.0f} : Rectangle{vp.safeR - 220.0f, 8.0f, 212.0f, 46.0f};
        char big[24], small[64];
        std::snprintf(big, sizeof big, "%d FPS", static_cast<int>(std::lround(fpsValue_)));
        std::snprintf(small, sizeof small, "%.1f ms · CPU %.1f · pior %.0f", static_cast<double>(fpsMs_), static_cast<double>(fpsWorkMs_), static_cast<double>(fpsWorstMs_));
        const Color c = fpsValue_ >= 55.0f ? Color{128, 232, 128, 255} : (fpsValue_ >= 30.0f ? Color{255, 196, 84, 255} : Color{255, 112, 100, 255});
        ui::plank(r, ui::Plank::Dark, 10.0f);
        ui::signTextCentered(big, r.x + r.width / 2, r.y + 3, 20.0f, ui::Plank::Dark, true, c);
        ui::signTextCentered(small, r.x + r.width / 2, r.y + 26, 12.5f, ui::Plank::Dark, false);
#else
        const float right = match ? (layout::vp().sideX - 8.0f) : visibleArea().x + visibleArea().width - 12.0f;
        const Rectangle r{right - 190, match ? 8.0f : visibleArea().y + 10.0f, 190, 40};
        char big[24], small[64];
        std::snprintf(big, sizeof big, "%d FPS", static_cast<int>(std::lround(fpsValue_)));
        std::snprintf(small, sizeof small, "%.1f ms · CPU %.1f · pior %.0f", static_cast<double>(fpsMs_), static_cast<double>(fpsWorkMs_), static_cast<double>(fpsWorstMs_));
        const Color c = fpsValue_ >= 55.0f ? Color{128, 232, 128, 255} : (fpsValue_ >= 30.0f ? Color{255, 196, 84, 255} : Color{255, 112, 100, 255});
        ui::plank(r, ui::Plank::Dark, 10.0f);
        ui::signTextCentered(big, r.x + r.width / 2, r.y + 3, 17, ui::Plank::Dark, true, c);
        ui::signTextCentered(small, r.x + r.width / 2, r.y + 23, 11, ui::Plank::Dark, false);
#endif
    }

    // ------------------------------------------------------------------ settings
    std::vector<Resolution> availableResolutions() const {
        const int mon = GetCurrentMonitor();
        const int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
        std::vector<Resolution> out;
        for (const Resolution& r : kResolutions) {
            if (mw <= 0 || (r.width <= mw && r.height <= mh)) out.push_back(r);
        }
        if (out.empty()) out.push_back(kResolutions[0]);
        return out;
    }

    void applyWindowSettings(bool initial) {
#ifdef __ANDROID__
        (void)initial;
        SetTargetFPS(settings_.fpsLimit == 30 ? 30 : 0);
        return;
#endif
        const auto mode = settings_.displayMode;
        const int mon = GetCurrentMonitor();
        const int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
        const auto origin = GetMonitorPosition(mon);
        if (IsWindowFullscreen() && mode != DisplayMode::ExclusiveFullscreen) {
            ToggleFullscreen();
            ClearWindowState(FLAG_WINDOW_UNDECORATED);
            ClearWindowState(FLAG_WINDOW_TOPMOST);
            ui::clearFullscreenTopmost(GetWindowHandle());
        }
        if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) && mode != DisplayMode::BorderlessFullscreen) {
            ToggleBorderlessWindowed();
        }

        if (mode == DisplayMode::BorderlessFullscreen) {
            if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) ToggleBorderlessWindowed();
            // raylib 5.5 also makes the window topmost. Other applications must be able to cover it.
            ClearWindowState(FLAG_WINDOW_TOPMOST);
            ui::clearFullscreenTopmost(GetWindowHandle());
        } else if (mode == DisplayMode::ExclusiveFullscreen) {
            if (!IsWindowFullscreen()) {
                // Keep FLAG_WINDOW_UNDECORATED active while in exclusive fullscreen; clearing it after ToggleFullscreen()
                // re-injects WS_SYSMENU/WS_MINIMIZEBOX on Windows and allows the taskbar to draw on top of the game.
                SetWindowState(FLAG_WINDOW_UNDECORATED);
                if (mw > 0 && mh > 0) {
                    SetWindowPosition(static_cast<int>(origin.x), static_cast<int>(origin.y));
                    SetWindowSize(mw, mh);
                }
                ToggleFullscreen();
            }
            ui::enforceExclusiveFullscreen(GetWindowHandle());
            SetWindowFocused();
        } else if (mode == DisplayMode::Windowed) {
            ClearWindowState(FLAG_WINDOW_UNDECORATED);
            ClearWindowState(FLAG_WINDOW_TOPMOST);
            ui::clearFullscreenTopmost(GetWindowHandle());
            auto res = settings_.resolution;
            if (mw > 0 && (res.width > mw || res.height > mh)) res = availableResolutions().back();
            SetWindowSize(res.width, res.height);
            if (mw > 0) SetWindowPosition(static_cast<int>(origin.x) + std::max(0, (mw - res.width) / 2),
                                          static_cast<int>(origin.y) + std::max(24, (mh - res.height) / 2));
        }
        if (!initial) {
            if (settings_.vsync) SetWindowState(FLAG_VSYNC_HINT);
            else ClearWindowState(FLAG_VSYNC_HINT);
        }
        SetTargetFPS(settings_.fpsLimit);
    }

    void applyAudioSettings() {
        audio_.setVolume(settings_.masterVolume);
        audio_.setEnabled(settings_.soundEffects);
        audio_.setMusicEnabled(settings_.musicEnabled);
        audio_.setMusicVolume(settings_.musicVolume);
    }

    void applyNonWindowSettings() {
        ui::setHighResCards(settings_.highResCards);
        ui::setFontFace(static_cast<int>(settings_.fontFace));
        ui::setOriginalCards(settings_.originalCards);
        applyAudioSettings();
    }

    void openOverlay(Overlay o) {
        if (overlay_ != o) {
            overlay_ = o;
            overlayOpenedThisFrame_ = true;
        }
    }

    void openSettings(Screen returnTo) {
        editing_ = settings_;
        settingsReturn_ = returnTo;
        screen_ = Screen::Settings;
        overlay_ = Overlay::None;
    }

    // ------------------------------------------------------------------ helpers
    bool isMine(int side) const { return side == viewer_; }

    // Signature color of a deck (by its Hero), used for the background, the player bar and the banners.
    static Color deckTheme(const std::optional<Card>& hero, LandscapeType fallback) {
        if (hero) {
            switch (hero->id) {
                case cp8::HeroPrismo: return Color{240, 196, 84, 255};          // gold, many landscapes
                case cp8::HeroLich: return Color{104, 200, 92, 255};            // toxic green
                case cp3::HeroPrincessBubblegum: return Color{244, 128, 190, 255}; // candy pink
                case cp3::HeroLumpySpacePrincess: return Color{172, 120, 226, 255}; // lavender
                default: break;
            }
        }
        return ui::landscapeColor(fallback);
    }
    Color themeOf(int side) const {
        const Player& p = game_->player(side);
        return deckTheme(p.hero, p.landscapes[0]);
    }
    bool online() const { return mode_ == Mode::Online; }

    Vector2 targetScreenPoint(const Target& t) const {
        if (!game_ || !game_->validSide(t.side)) return {layout::vp().tableCenterX, 360.0f};
        if (t.isPlayer) {
            const Rectangle r = playerArea(t.side);
            return {r.x + std::min(190.0f, r.width * 0.5f), r.y + r.height * 0.5f};
        }
        if (t.lane < 0 || t.lane >= config::kLaneCount) return centerOf(playerArea(t.side));
        if (t.isBuilding) return centerOf(toRl(buildingBounds(t.side, t.lane).midline()));
        if (t.isLandscape) return centerOf(toRl(laneBounds(t.side, t.lane).midline()));
        return centerOf(slotRect(t.side, t.lane));
    }

    std::vector<ActionBeam> buildCommandBeams(const Game& g, const Command& c, const std::optional<Rectangle>& playRect = std::nullopt) const {
        std::vector<ActionBeam> out;
        if (c.targets.empty()) return out;
        const int actor = commandActor(g, c);
        if (!g.validSide(actor)) return out;
        const auto& pal = ui::pal();
        Vector2 from{};
        std::string label;
        bool isHero = false;
        bool isFloop = false;
        if (c.kind == Command::Kind::Play) {
            const auto& hand = g.player(actor).hand;
            const Card* card = (c.a >= 0 && c.a < static_cast<int>(hand.size())) ? &hand[us(c.a)] : nullptr;
            if (card) label = card->displayName();
            if (card && (card->type == CardType::Creature || card->type == CardType::Building) && c.b >= 0 && c.b < config::kLaneCount) {
                from = card->type == CardType::Building ? centerOf(toRl(buildingBounds(actor, c.b).midline())) : centerOf(slotRect(actor, c.b));
            } else if (playRect) {
                from = centerOf(*playRect);
            } else if (actor == viewer_) {
                from = {layout::vp().tableCenterX, 595.0f};
            } else {
                const Rectangle bar = playerArea(actor);
                from = {bar.x + bar.width * 0.42f, bar.y + bar.height * 0.5f};
            }
        } else if (c.kind == Command::Kind::Activate && c.a >= 0 && c.a < config::kLaneCount) {
            isFloop = true;
            const Lane& l = g.player(actor).lanes[us(c.a)];
            if (c.flag && l.building) label = l.building->displayName();
            else if (!c.flag && l.creature) label = l.creature->displayName();
            from = c.flag ? centerOf(toRl(buildingBounds(actor, c.a).midline())) : centerOf(slotRect(actor, c.a));
        } else if (c.kind == Command::Kind::Hero) {
            isHero = true;
            from = centerOf(heroChipRect(actor));
            if (g.player(actor).hero) label = g.player(actor).hero->displayName();
            else label = "Herói";
        } else if (c.kind == Command::Kind::PlayRevealed) {
            from = centerOf(readingRect());
            if (const Card* rev = g.pendingRevealedCard()) label = rev->displayName();
        } else {
            return out;
        }
        for (const Target& t : c.targets) {
            ActionBeam b;
            b.from = from;
            b.to = targetScreenPoint(t);
            const bool hitsOpp = g.opponents(actor, t.side);
            if (isHero) b.color = pal.gold;
            else if (isFloop) b.color = hitsOpp ? Color{255, 118, 92, 255} : pal.violet;
            else b.color = hitsOpp ? pal.danger : (t.isLandscape ? kIce : pal.success);
            b.label = label;
            b.duration = (actor != viewer_) ? 1.35f : 0.95f;
            if (std::hypot(b.to.x - b.from.x, b.to.y - b.from.y) > 12.0f) out.push_back(std::move(b));
        }
        return out;
    }

    // Every action of the local player goes through here: applied at once offline, sent to the host online.
    ActionResult submit(const Command& c) {
        if (!game_) return {false, "sem partida"};
        std::optional<Card> playedCard;
        int playedActor = -1;
        Rectangle startRect{};
        float startRot = 0.0f;
        bool fromDrag = false;
        const auto capturedPose = pendingPlayPose_;
        pendingPlayPose_.reset();
        if (c.kind == Command::Kind::Play && anim() && screen_ == Screen::Playing) {
            const int actor = game_->activePlayer();
            if (actor == viewer_ && c.a >= 0 && c.a < static_cast<int>(game_->player(viewer_).hand.size())) {
                playedCard = game_->player(viewer_).hand[us(c.a)];
                playedActor = actor;
                if (capturedPose) {
                    startRect = capturedPose->rect;
                    startRot = capturedPose->rot;
                    fromDrag = capturedPose->fromDrag;
                } else {
                    const layout::HandPose p = currentHandPose(c.a, static_cast<int>(game_->player(viewer_).hand.size()));
                    startRect = Rectangle{p.cx - p.w * 0.5f, p.cy - p.h * 0.5f, p.w, p.h};
                    startRot = p.angleDeg;
                }
            }
        }
        std::vector<ActionBeam> pendingBeams;
        if (anim() && screen_ == Screen::Playing && !c.targets.empty()) {
            pendingBeams = buildCommandBeams(*game_, c, playedCard ? std::optional<Rectangle>(startRect) : std::nullopt);
        }
        const ActionResult res = online() ? online_.submit(*game_, c) : applyCommand(*game_, c);
        if (res.ok && !pendingBeams.empty() && (!online() || online_.isHost())) {
            for (auto& b : pendingBeams) {
                if (beams_.size() > 16) beams_.erase(beams_.begin());
                beams_.push_back(std::move(b));
            }
        }
        if (res.ok && playedCard && anim()) {
            if (!online() || online_.isHost()) {
                eraseHandVisualAt(c.a);
                launchCardFlight(*playedCard, playedActor, c.b, startRect, startRot, fromDrag ? 0.28f : 0.44f, false);
            } else {
                cachedLocalPlay_ = CachedLocalPlay{playedCard->id, startRect, startRot, GetTime()};
            }
        } else if (res.ok && c.kind == Command::Kind::Discard && anim() && (!online() || online_.isHost())) {
            eraseHandVisualAt(c.a);
        }
        return res;
    }
    bool vsBot() const { return mode_ == Mode::Bot; }
    bool humanTurn() const {
        if (!game_ || (online() && !game_->started())) return false;
        return game_->activePlayer() == viewer_ && game_->phase() != Phase::Over && !(vsBot() && viewer_ == 1);
    }
    bool anim() const { return settings_.animations; }

    void toast(const std::string& msg, bool error = true) {
        toast_ = msg;
        toastColor_ = error ? Color{255, 160, 160, 255} : Color{160, 232, 176, 255};
        toastUntil_ = GetTime() + 3.2;
        if (error) audio_.play(ui::Sfx::Error);
    }

    bool multiBoard() const { return game_ && game_->playerCount() > 2; }

    layout::TableSeat tableSeat(int side) const {
        if (isMine(side)) return layout::TableSeat::Bottom;
        if (!multiBoard()) return layout::TableSeat::Top;
        if (side == game_->adjacentSeat(viewer_, -1)) return layout::TableSeat::Left;
        if (side == game_->adjacentSeat(viewer_, 1)) return layout::TableSeat::Right;
        return layout::TableSeat::Top;
    }

    layout::TableArea laneBounds(int side, int lane) const {
        return layout::matchLane(*game_, viewer_, side, lane);
    }

    layout::TableArea creatureBounds(int side, int lane) const {
        const auto tile = laneBounds(side, lane);
        return tile.sub(layout::tableCreatureSlot(tile.world, multiBoard(), game_->player(side).lanes[us(lane)].building.has_value()));
    }

    float cardScale(int side, int lane) const {
        if (!anim()) return 1.0f;
        float s = 1.0f;
        if (landBounce_[side][lane] > 0.0f) {
            const float u = 1.0f - landBounce_[side][lane] / 0.28f;
            s *= 1.0f + 0.12f * std::sin(u * PI * 1.35f) * (1.0f - u);
        }
        if (lunge_[side][lane] > 0.0f) {
            const float u = 1.0f - lunge_[side][lane] / 0.40f;
            if (u < 0.24f) s *= 1.0f + 0.06f * (u / 0.24f);
            else if (u < 0.50f) s *= 1.06f + 0.09f * std::sin(((u - 0.24f) / 0.26f) * PI);
            else s *= 1.0f + 0.06f * (1.0f - (u - 0.50f) / 0.50f);
        }
        const float rotMid = std::fabs(std::sin(cardAngle_[side][lane] * 2.0f));
        if (rotMid > 0.03f) s *= 1.0f + 0.055f * rotMid;
        return s;
    }

    layout::TableArea creatureAreaAt(int side, int lane, bool withAnim) const {
        const layout::TableArea area = creatureBounds(side, lane);
        const float angle = cardAngle_[side][lane];
        const Vector2 offset = withAnim ? cardOffset(side, lane) : Vector2{0, 0};
        const float scale = withAnim ? cardScale(side, lane) : 1.0f;
        if (std::fabs(angle) < 1e-4f && offset.x == 0.0f && offset.y == 0.0f && std::fabs(scale - 1.0f) < 1e-4f) return area;
        layout::TableArea rotated = area;
        rotated.origin = {area.origin.x + area.world.x + area.world.w * 0.5f + offset.x,
                          area.origin.y + area.world.y + area.world.h * 0.5f + offset.y};
        const float sw = area.world.w * scale;
        const float sh = area.world.h * scale;
        rotated.world = {-sw * 0.5f, -sh * 0.5f, sw, sh};
        rotated.cosine = std::cos(angle);
        rotated.sine = std::sin(angle);
        return rotated;
    }

    layout::TableArea buildingBounds(int side, int lane) const {
        return layout::matchBuilding(*game_, viewer_, side, lane);
    }

    // A point on a lane: its tile or, in 1x1, the Building card beside it (a Building from the hand can be dropped on either).
    bool onLane(int side, int lane, Vector2 m) const {
        return laneBounds(side, lane).contains(m.x, m.y) || (!multiBoard() && game_->alive(side) && buildingBounds(side, lane).contains(m.x, m.y));
    }

    Rectangle slotRect(int side, int lane) const { return toRl(creatureBounds(side, lane).midline()); }

    Rectangle playerArea(int side) const {
        if (isMine(side)) return toRl(layout::vp().localBar);
        const auto bar = layout::tablePlayerBar(tableSeat(side), game_->playerCount());
#ifdef CW_MOBILE_LAYOUT
        return toRl(bar);
#else
        return toRl(multiBoard() ? bar : layout::projectTableRect(bar));
#endif
    }

    Rectangle discardArea(int side) const {
        const Rectangle bar = playerArea(side);
#ifdef CW_MOBILE_LAYOUT
        if (!isMine(side)) {
            if (!multiBoard()) return {bar.x + 8.0f, bar.y + 152.0f, bar.width - 16.0f, 38.0f};
            if (game_->playerCount() == 3) return {bar.x + bar.width - 96.0f, bar.y + 84.0f, 88.0f, 32.0f};
            return {bar.x + bar.width - 66.0f, bar.y + 46.0f, 58.0f, 30.0f};
        }
        return {bar.x + 8.0f, bar.y + 266.0f, bar.width - 16.0f, 44.0f};
#else
        if (!isMine(side)) return {bar.x + bar.width - 47, bar.y + 2, 45, bar.height - 4};
        return {bar.x + 470, bar.y, 110, bar.height};
#endif
    }

    bool pointInPile(int side, bool deck, Vector2 m) const {
        const auto piles = layout::pilesFor(*game_, viewer_, side);
        if (piles.onFelt) {
            const auto& area = deck ? piles.deckArea : piles.discardArea;
            return area.sub({area.world.x - 4, area.world.y - 4, area.world.w + 8, area.world.h + 8}).contains(m.x, m.y);
        }
        return CheckCollisionPointRec(m, grow(toRl(deck ? piles.deck : piles.discard), 4));
    }

    layout::TableArea targetOnTable(const Target& target) const {
        if (target.isBuilding) return buildingBounds(target.side, target.lane);
        if (target.isLandscape) return laneBounds(target.side, target.lane);
        return creatureAreaAt(target.side, target.lane, false);
    }

    void spawnVfx(BoardVfx::Kind kind, Vector2 pos, Color color, float duration = 0.44f, Vector2 size = {88, 120}) {
        if (!anim()) return;
        BoardVfx v;
        v.kind = kind;
        v.pos = pos;
        v.size = size;
        v.color = color;
        v.duration = duration;
        v.seed = static_cast<float>(rng_() % 1000) * 0.006283f;
        if (vfx_.size() > 48) vfx_.erase(vfx_.begin());
        vfx_.push_back(v);
    }

    const Card* findCardById(int id) const {
        if (id < 0 || !catalog_) return nullptr;
        for (const Card& c : catalog_->cards) if (c.id == id) return &c;
        return nullptr;
    }

    bool hasIncomingFlight(int side, int lane, bool building) const {
        if (!anim()) return false;
        for (const auto& f : flights_) {
            if (f.side == side && f.lane == lane) {
                if (!building && f.kind == CardFlight::Kind::Creature) return true;
                if (building && f.kind == CardFlight::Kind::Building) return true;
            }
        }
        return false;
    }

    bool hasIncomingDraw(int side, int handIndex) const {
        if (!anim()) return false;
        for (const auto& d : drawFlights_) {
            if (d.side == side && d.handIndex == handIndex && d.elapsed < d.duration) return true;
        }
        return false;
    }

    void eraseHandVisualAt(int idx) {
        if (idx >= 0 && idx < static_cast<int>(handVis_.size())) {
            handVis_.erase(handVis_.begin() + idx);
        }
        if (idx >= 0 && idx < static_cast<int>(handLift_.size())) {
            handLift_.erase(handLift_.begin() + idx);
        }
        for (auto it = drawFlights_.begin(); it != drawFlights_.end();) {
            if (it->side == viewer_) {
                if (it->handIndex == idx) { it = drawFlights_.erase(it); continue; }
                if (it->handIndex > idx) --it->handIndex;
            }
            ++it;
        }
    }

    layout::HandPose targetHandPose(int index, int count) const {
        layout::HandPose p = layout::handCardPose(index, count, currentHandLift(index));
        const int focus = selected_ >= 0 ? selected_ : hoveredHand_;
        if (focus >= 0 && focus < count && index != focus && !drag_.active) {
            const float fLift = currentHandLift(focus);
            if (fLift > 0.01f) {
                const float dist = static_cast<float>(index - focus);
                const float sign = dist > 0.0f ? 1.0f : -1.0f;
                const float push = (14.0f / std::max(1.0f, std::fabs(dist))) * fLift;
                p.cx += sign * push;
            }
        }
        return p;
    }

    layout::HandPose currentHandPose(int index, int count) const {
        if (index >= 0 && index < static_cast<int>(handVis_.size()) && handVis_[us(index)].initialized) {
            const auto& hv = handVis_[us(index)];
            return {hv.cx, hv.cy, hv.w, hv.h, hv.angleDeg};
        }
        return targetHandPose(index, count);
    }

    void launchCardFlight(const Card& card, int side, int lane, Rectangle fromRect, float fromRot, float duration, bool flipFromBack) {
        if (!anim() || !game_ || !game_->validSide(side)) return;
        CardFlight f;
        f.card = card;
        f.side = side;
        f.lane = lane;
        f.fromRect = fromRect;
        f.fromRot = fromRot;
        f.flipFromBack = flipFromBack;
        f.rotatedFace = turnedSeat(side);
        const Rectangle discSlot = pileSlot(side, false);
        f.discardRect = pileTop(discSlot, std::max(1, static_cast<int>(game_->player(side).discard.size())));
        if (card.type == CardType::Creature && lane >= 0 && lane < config::kLaneCount) {
            f.kind = CardFlight::Kind::Creature;
            f.toRect = slotRect(side, lane);
            f.toRot = 0.0f;
            f.duration = duration;
            f.arcHeight = isMine(side) ? 62.0f : 44.0f;
        } else if (card.type == CardType::Building && lane >= 0 && lane < config::kLaneCount) {
            f.kind = CardFlight::Kind::Building;
            f.toRect = toRl(buildingBounds(side, lane).midline());
            f.toRot = 0.0f;
            f.duration = duration;
            f.arcHeight = isMine(side) ? 54.0f : 38.0f;
        } else if (card.type == CardType::Teamwork) {
            f.kind = CardFlight::Kind::Teamwork;
            f.toRect = teamworkChipRect(side);
            f.toRot = 0.0f;
            f.duration = 0.60f;
            f.arcHeight = 68.0f;
        } else {
            f.kind = CardFlight::Kind::Spell;
            const Rectangle mat = toRl(layout::tableMat(multiBoard()));
            f.toRect = Rectangle{mat.x + mat.width * 0.5f - 78.0f, mat.y + mat.height * 0.5f - 109.0f, 156.0f, 218.0f};
            f.toRot = 0.0f;
            f.duration = 0.84f;
            f.arcHeight = 52.0f;
        }
        if (flights_.size() > 16) flights_.erase(flights_.begin());
        flights_.push_back(std::move(f));
    }

    void addFloat(const std::string& text, Vector2 pos, Color color, float size = 24) {
        if (!anim()) return;
        FloatText f;
        f.text = text;
        f.pos = pos;
        f.color = color;
        f.size = std::clamp(size * 0.82f, 16.0f, 24.0f);
        f.duration = 1.15f;
        f.driftX = (static_cast<float>(static_cast<int>(rng_() % 21) - 10)) * 1.1f;
        // Stack overlapping floats cleanly upward using their live visual Y so simultaneous combat hits never collide
        for (int tries = 0; tries < 5; ++tries) {
            bool overlap = false;
            for (const auto& old : floats_) {
                const float ot = std::clamp(old.age / std::max(0.01f, old.duration), 0.0f, 1.0f);
                const float oldVisY = old.pos.y - 34.0f * ui::easeOutCubic(ot);
                if (old.age < 0.75f && std::fabs(old.pos.x - f.pos.x) < 46.0f && std::fabs(oldVisY - f.pos.y) < 26.0f) {
                    f.pos.y -= 28.0f;
                    overlap = true;
                    break;
                }
            }
            if (!overlap) break;
        }
        if (floats_.size() > 24) floats_.erase(floats_.begin());
        floats_.push_back(f);
    }

    const Card* landscapeCardFor(LandscapeType t, int lane) const {
        const auto it = landscapeArt_.find(static_cast<int>(t));
        if (it == landscapeArt_.end() || it->second.empty()) return nullptr;
        return it->second[static_cast<std::size_t>(lane) % it->second.size()];
    }

    void pullLog() {
        if (!game_) return;
        for (auto& l : game_->takeLog()) log_.push_back(std::move(l));
        if (log_.size() > kMaxLogLines) log_.erase(log_.begin(), log_.begin() + static_cast<std::ptrdiff_t>(log_.size() - kMaxLogLines));
    }

    void pullEvents() {
        if (!game_) return;
        const auto& pal = ui::pal();
        bool hit = false, destroy = false, buildingDestroy = false, heal = false, play = false, floop = false, heroAct = false, freezeEv = false, thawEv = false, buff = false, phit = false, drawn = false;
        const auto events = game_->takeEvents();
        std::array<int, kMaxPlayers> drawTotal{};
        for (const GameEvent& e : events) {
            if (e.type == GameEvent::Type::Draw && game_->validSide(e.side)) ++drawTotal[us(e.side)];
        }
        std::array<int, kMaxPlayers> drawSeen{};

        for (const GameEvent& e : events) {
            const bool onBoard = e.lane >= 0 && e.lane < config::kLaneCount;
            switch (e.type) {
                case GameEvent::Type::Damage:
                    hit = true;
                    if (onBoard) {
                        const Vector2 ctr = centerOf(slotRect(e.side, e.lane));
                        if (anim()) {
                            shake_[e.side][e.lane] = 0.42f;
                            hitFlash_[e.side][e.lane] = 0.34f;
                            spawnVfx(BoardVfx::Kind::HitSlash, ctr, pal.danger, 0.36f);
                        }
                        addFloat("-" + std::to_string(e.amount), ctr, pal.danger, 30);
                    }
                    break;
                case GameEvent::Type::Heal:
                    heal = true;
                    if (onBoard) {
                        const Vector2 ctr = centerOf(slotRect(e.side, e.lane));
                        if (anim()) {
                            healFlash_[e.side][e.lane] = 0.40f;
                            spawnVfx(BoardVfx::Kind::HealSpark, ctr, pal.success, 0.56f);
                        }
                        addFloat("+" + std::to_string(e.amount), ctr, pal.success, 28);
                    }
                    break;
                case GameEvent::Type::Destroy:
                    if (e.amount == 1) {
                        buildingDestroy = true;
                        if (onBoard) {
                            const Rectangle br = toRl(buildingBounds(e.side, e.lane).midline());
                            const Vector2 ctr = centerOf(br);
                            if (anim()) spawnVfx(BoardVfx::Kind::HitSlash, ctr, pal.warning, 0.46f);
                            addFloat("Construção destruída!", ctr, pal.warning, 20);
                        }
                        break;
                    }
                    destroy = true;
                    if (onBoard) ++stats_.lostCreatures[us(e.side)];
                    if (onBoard) {
                        const Rectangle sr = slotRect(e.side, e.lane);
                        const Vector2 ctr = centerOf(sr);
                        if (anim()) {
                            flash_[e.side][e.lane] = 0.45f;
                            spawnVfx(BoardVfx::Kind::HitSlash, ctr, pal.warning, 0.44f);
                            if (prevBoardCard_[e.side][e.lane]) {
                                DestroyAnim da;
                                da.card = *prevBoardCard_[e.side][e.lane];
                                da.side = e.side;
                                da.fromRect = sr;
                                const int owner = da.card.owner >= 0 && game_->validSide(da.card.owner) ? da.card.owner : e.side;
                                da.toRect = pileTop(pileSlot(owner, false), std::max(1, static_cast<int>(game_->player(owner).discard.size())));
                                da.fromAngleDeg = cardAngle_[e.side][e.lane] * RAD2DEG;
                                da.rotated = turnedSeat(e.side);
                                if (destroyAnims_.size() > 12) destroyAnims_.erase(destroyAnims_.begin());
                                destroyAnims_.push_back(std::move(da));
                                prevBoardCard_[e.side][e.lane].reset();
                            }
                        }
                        addFloat("Destruída!", ctr, pal.warning, 22);
                    }
                    break;
                case GameEvent::Type::Buff:
                    buff = true;
                    if (onBoard) {
                        const Vector2 ctr = centerOf(slotRect(e.side, e.lane));
                        if (anim()) {
                            landBounce_[e.side][e.lane] = std::max(landBounce_[e.side][e.lane], 0.22f);
                            spawnVfx(BoardVfx::Kind::BuffGlow, ctr, e.amount >= 0 ? pal.gold : pal.danger, 0.46f);
                        }
                        addFloat((e.amount >= 0 ? "+" : "") + std::to_string(e.amount) + " ATQ", ctr, e.amount >= 0 ? pal.gold : pal.danger, 22);
                    }
                    break;
                case GameEvent::Type::Played: {
                    play = true;
                    ++stats_.played[us(e.side)];
                    const Card* playedPtr = findCardById(e.cardId);
                    if (playedPtr && e.side != viewer_ && mode_ != Mode::HotSeat) {
                        reveal_ = *playedPtr;
                        revealWho_ = game_->player(e.side).name;
                        revealTimer_ = 2.2f;
                    }
                    if (anim() && playedPtr && screen_ == Screen::Playing) {
                        // Avoid duplicating flights already launched from the viewer's hand in submit(), or currently animated by RevealQueue.
                        const bool alreadyFlying = std::any_of(flights_.begin(), flights_.end(), [&](const CardFlight& f) {
                            return f.side == e.side && f.lane == e.lane && f.card.id == e.cardId && f.elapsed < 0.12f;
                        });
                        const RevealQueue::Item* rev = reveals_.current();
                        const bool fromReveal = rev && rev->actor == e.side && rev->card.id == e.cardId && rev->fate == RevealFate::PlayedFree;
                        if (!alreadyFlying && !fromReveal) {
                            Rectangle from{};
                            float fromRot = 0.0f;
                            bool flipFromBack = false;
                            if (e.side == viewer_) {
                                if (cachedLocalPlay_ && cachedLocalPlay_->cardId == e.cardId && (GetTime() - cachedLocalPlay_->time) < 2.0) {
                                    from = cachedLocalPlay_->rect;
                                    fromRot = cachedLocalPlay_->rot;
                                    cachedLocalPlay_.reset();
                                } else {
                                    const layout::HandPose hp = layout::handCardPose(0, 1, 0.7f);
                                    from = Rectangle{hp.cx - hp.w * 0.5f, hp.cy - hp.h * 0.5f, hp.w, hp.h};
                                    fromRot = 0.0f;
                                }
                            } else {
                                const Rectangle bar = playerArea(e.side);
                                const float w = 88.0f, h = 123.0f;
                                from = Rectangle{bar.x + bar.width * 0.38f - w * 0.5f, bar.y + bar.height * 0.5f - h * 0.35f, w, h};
                                fromRot = (e.lane >= 0) ? (static_cast<float>(e.lane) - 1.5f) * -4.0f : 0.0f;
                                flipFromBack = true;
                            }
                            launchCardFlight(*playedPtr, e.side, e.lane, from, fromRot, isMine(e.side) ? 0.42f : 0.48f, flipFromBack);
                        }
                    } else if (onBoard && anim()) {
                        appear_[e.side][e.lane] = 0.35f;
                    }
                    break;
                }
                case GameEvent::Type::Floop:
                    floop = true;
                    if (onBoard && anim()) {
                        flash_[e.side][e.lane] = 0.35f;
                        spawnVfx(BoardVfx::Kind::FloopSwirl, centerOf(slotRect(e.side, e.lane)), pal.violet, 0.48f);
                    }
                    break;
                case GameEvent::Type::Attack:
                    if (onBoard && anim()) lunge_[e.side][e.lane] = 0.40f;
                    break;
                case GameEvent::Type::PlayerDamage: {
                    phit = true;
                    stats_.damageReceived[us(e.side)] += e.amount;
                    const Rectangle bar = playerArea(e.side);
                    const Vector2 hitPos{bar.x + std::min(210.0f, bar.width * 0.5f), bar.y + bar.height * 0.5f};
                    if (anim()) {
                        barShake_[e.side] = 0.44f;
                        barFlash_[e.side] = 0.40f;
                        barFlashHeal_[e.side] = false;
                        spawnVfx(BoardVfx::Kind::HitSlash, hitPos, pal.danger, 0.38f, {72, 34});
                    }
                    addFloat("-" + std::to_string(e.amount) + " PV", Vector2{hitPos.x, bar.y + 4}, pal.danger, 30);
                    break;
                }
                case GameEvent::Type::PlayerHeal: {
                    heal = true;
                    const Rectangle bar = playerArea(e.side);
                    const Vector2 healPos{bar.x + std::min(210.0f, bar.width * 0.5f), bar.y + bar.height * 0.5f};
                    if (anim()) {
                        barFlash_[e.side] = 0.42f;
                        barFlashHeal_[e.side] = true;
                        spawnVfx(BoardVfx::Kind::HealSpark, healPos, pal.success, 0.52f, {80, 36});
                    }
                    addFloat("+" + std::to_string(e.amount) + " PV", Vector2{healPos.x, bar.y + 4}, pal.success, 28);
                    break;
                }
                case GameEvent::Type::Freeze:
                    freezeEv = true;
                    if (onBoard) {
                        const Rectangle lr = toRl(laneBounds(e.side, e.lane).midline());
                        if (anim()) spawnVfx(BoardVfx::Kind::FreezeBurst, centerOf(lr), kIce, 0.55f, {lr.width, lr.height});
                        addFloat("Congelado!", centerOf(lr), kIce, 22);
                    }
                    break;
                case GameEvent::Type::Thaw:
                    thawEv = true;
                    if (onBoard) {
                        const Rectangle lr = toRl(laneBounds(e.side, e.lane).midline());
                        if (anim()) spawnVfx(BoardVfx::Kind::ThawShatter, centerOf(lr), kIce, 0.48f, {lr.width, lr.height});
                        addFloat("Descongelado", centerOf(lr), kIce, 20);
                    }
                    break;
                case GameEvent::Type::Token:
                    buff = true;
                    if (onBoard) {
                        const Vector2 ctr = centerOf(slotRect(e.side, e.lane));
                        if (anim()) {
                            landBounce_[e.side][e.lane] = std::max(landBounce_[e.side][e.lane], 0.24f);
                            spawnVfx(BoardVfx::Kind::BuffGlow, ctr, pal.gold, 0.48f);
                        }
                        addFloat("+" + std::to_string(e.amount) + " [ATAQUE]", ctr, pal.gold, 22);
                    }
                    break;
                case GameEvent::Type::Hero: {
                    heroAct = true;
                    const Rectangle chip = heroChipRect(e.side);
                    if (anim()) spawnVfx(BoardVfx::Kind::BuffGlow, centerOf(chip), pal.gold, 0.56f, {chip.width, chip.height});
                    addFloat("Herói!", Vector2{chip.x + chip.width * 0.5f, chip.y - 4}, pal.gold, 26);
                    if (!isMine(e.side) && game_->player(e.side).hero) {
                        const Card& h = *game_->player(e.side).hero;
                        toast(game_->player(e.side).name + " usou o Herói " + h.displayName() +
                                  (h.id == cp8::HeroLich && !multiBoard() ? ": 1 de dano em você (tinha mais cartas na mão)" : ""),
                              false);
                        toastUntil_ = GetTime() + 5.0;
                    }
                    break;
                }
                case GameEvent::Type::Draw: {
                    drawn = true;
                    if (anim() && screen_ == Screen::Playing && game_->validSide(e.side)) {
                        const Player& pl = game_->player(e.side);
                        const int nth = drawSeen[us(e.side)]++;
                        const int total = drawTotal[us(e.side)];
                        DrawFlight df;
                        df.side = e.side;
                        df.fromRect = pileTop(pileSlot(e.side, true), std::max(1, static_cast<int>(pl.deck.size()) + (total - nth)));
                        df.delay = static_cast<float>(nth) * 0.095f;
                        df.duration = isMine(e.side) ? 0.36f : 0.30f;
                        df.backTurned = turnedSeat(e.side);
                        if (e.side == viewer_ && !pl.hand.empty()) {
                            const int idx = std::max(0, static_cast<int>(pl.hand.size()) - total + nth);
                            df.handIndex = idx;
                            df.card = pl.hand[us(idx)];
                            df.faceUpEnd = true;
                        } else {
                            df.handIndex = -1;
                            df.faceUpEnd = false;
                        }
                        if (drawFlights_.size() > 16) drawFlights_.erase(drawFlights_.begin());
                        drawFlights_.push_back(std::move(df));
                    }
                    break;
                }
                case GameEvent::Type::Reveal:
                    reveals_.onEvent(e);
                    audio_.play(ui::Sfx::Draw);
                    break;
                case GameEvent::Type::RevealResolved: reveals_.onEvent(e); break;
                case GameEvent::Type::Shuffle: break;
            }
        }
        if (buildingDestroy) audio_.play(ui::Sfx::BuildingDestroy);
        else if (destroy) audio_.play(ui::Sfx::Destroy);
        else if (phit) audio_.play(ui::Sfx::PlayerHit);
        else if (hit) audio_.play(ui::Sfx::Hit);
        if (heal) audio_.play(ui::Sfx::Heal);
        if (heroAct) audio_.play(ui::Sfx::Hero);
        if (freezeEv) audio_.play(ui::Sfx::Freeze);
        if (thawEv) audio_.play(ui::Sfx::Thaw);
        if (play) audio_.play(ui::Sfx::Play);
        if (floop) audio_.play(ui::Sfx::Floop);
        if (buff && !play && !heroAct) audio_.play(ui::Sfx::Buff);
        if (drawn && !play && !hit) audio_.play(ui::Sfx::Draw);
    }

    void tickAnimations(float dt) {
        ui::setAnimationsEnabled(anim());
        if (!anim()) {
            flights_.clear();
            drawFlights_.clear();
            destroyAnims_.clear();
            vfx_.clear();
            beams_.clear();
            turnBannerTimer_ = 0.0f;
        }
        // Smooth screen / overlay / phase transitions
        if (screen_ != lastScreen_) {
            lastScreen_ = screen_;
            screenFade_ = anim() ? 0.0f : 1.0f;
        }
        screenFade_ = anim() ? std::min(1.0f, screenFade_ + dt * 6.5f) : 1.0f;
        if (overlay_ != lastOverlay_) {
            lastOverlay_ = overlay_;
            overlayAnim_ = (overlay_ != Overlay::None && anim()) ? 0.0f : 1.0f;
        }
        overlayAnim_ = anim() ? std::min(1.0f, overlayAnim_ + dt * 5.8f) : 1.0f;
        if (turnBannerTimer_ > 0.0f) turnBannerTimer_ = std::max(0.0f, turnBannerTimer_ - dt);
        if (actionCoinPop_ > 0.0f) actionCoinPop_ = std::max(0.0f, actionCoinPop_ - dt);
        if (game_) {
            const float targetPhase = (game_->phase() == Phase::Fight) ? 1.0f : 0.0f;
            phasePillT_ += (targetPhase - phasePillT_) * (anim() ? std::min(1.0f, dt * 14.0f) : 1.0f);
            if (std::fabs(targetPhase - phasePillT_) < 0.004f) phasePillT_ = targetPhase;
            if (game_->activePlayer() == viewer_ && lastActionsLeft_ != game_->actionsLeft()) {
                if (lastActionsLeft_ >= 0 && anim()) actionCoinPop_ = 0.28f;
                lastActionsLeft_ = game_->actionsLeft();
            }
        }
        const Rectangle menuBtn = toRl(layout::vp().menuBtn);
        const bool gearHover = screen_ == Screen::Playing && overlay_ == Overlay::None && ui::mouseIn(menuBtn);
        menuGearHover_ += ((gearHover ? 1.0f : 0.0f) - menuGearHover_) * (anim() ? std::min(1.0f, dt * 14.0f) : 1.0f);

        // Advance card play flights and trigger juicy touchdown bounce + impact ring on landing
        for (auto it = flights_.begin(); it != flights_.end();) {
            it->elapsed += dt;
            if (it->kind == CardFlight::Kind::Spell && !it->spellBurstDone && it->elapsed >= it->duration * 0.38f) {
                it->spellBurstDone = true;
                spawnVfx(BoardVfx::Kind::SpellPulse, centerOf(it->toRect), ui::landscapeColor(it->card.landscape), 0.60f, {it->toRect.width, it->toRect.height});
            }
            if (it->elapsed >= it->duration) {
                if (it->kind == CardFlight::Kind::Creature && it->lane >= 0 && it->lane < config::kLaneCount && game_ && game_->validSide(it->side)) {
                    landBounce_[it->side][it->lane] = 0.28f;
                    const Rectangle sr = slotRect(it->side, it->lane);
                    spawnVfx(BoardVfx::Kind::LandRing, centerOf(sr), ui::landscapeColor(it->card.landscape), 0.46f, {sr.width, sr.height});
                } else if (it->kind == CardFlight::Kind::Building && it->lane >= 0 && it->lane < config::kLaneCount && game_ && game_->validSide(it->side)) {
                    buildingBounce_[it->side][it->lane] = 0.28f;
                    const Rectangle br = toRl(buildingBounds(it->side, it->lane).midline());
                    spawnVfx(BoardVfx::Kind::LandRing, centerOf(br), ui::landscapeColor(it->card.landscape), 0.42f, {br.width, br.height});
                } else if (it->kind == CardFlight::Kind::Teamwork) {
                    spawnVfx(BoardVfx::Kind::BuffGlow, centerOf(it->toRect), ui::pal().success, 0.50f, {it->toRect.width, it->toRect.height});
                }
                it = flights_.erase(it);
            } else {
                ++it;
            }
        }

        // Advance draw-to-hand flights
        for (auto it = drawFlights_.begin(); it != drawFlights_.end();) {
            if (it->delay > 0.0f) {
                it->delay -= dt;
                ++it;
                continue;
            }
            it->elapsed += dt;
            if (it->elapsed >= it->duration) {
                if (it->side == viewer_ && game_ && game_->validSide(viewer_)) {
                    const int n = static_cast<int>(game_->player(viewer_).hand.size());
                    if (it->handIndex >= 0 && it->handIndex < n && it->handIndex < static_cast<int>(handVis_.size())) {
                        const layout::HandPose p = targetHandPose(it->handIndex, n);
                        handVis_[us(it->handIndex)] = HandVisual{game_->player(viewer_).hand[us(it->handIndex)].id, p.cx, p.cy, p.w, p.h, p.angleDeg, true};
                    }
                }
                it = drawFlights_.erase(it);
            } else {
                ++it;
            }
        }

        // Advance creature destroy-to-discard animations and board VFX
        for (auto& d : destroyAnims_) d.elapsed += dt;
        destroyAnims_.erase(std::remove_if(destroyAnims_.begin(), destroyAnims_.end(), [](const DestroyAnim& d) { return d.elapsed >= d.duration; }), destroyAnims_.end());
        for (auto& v : vfx_) v.elapsed += dt;
        vfx_.erase(std::remove_if(vfx_.begin(), vfx_.end(), [](const BoardVfx& v) { return v.elapsed >= v.duration; }), vfx_.end());
        for (auto& b : beams_) b.elapsed += dt;
        beams_.erase(std::remove_if(beams_.begin(), beams_.end(), [](const ActionBeam& b) { return b.elapsed >= b.duration; }), beams_.end());

        for (int s = 0; s < kMaxPlayers; ++s) {
            barShake_[s] = std::max(0.0f, barShake_[s] - dt);
            barFlash_[s] = std::max(0.0f, barFlash_[s] - dt);
            for (int l = 0; l < config::kLaneCount; ++l) {
                shake_[s][l] = std::max(0.0f, shake_[s][l] - dt);
                lunge_[s][l] = std::max(0.0f, lunge_[s][l] - dt);
                flash_[s][l] = std::max(0.0f, flash_[s][l] - dt);
                appear_[s][l] = std::max(0.0f, appear_[s][l] - dt);
                landBounce_[s][l] = std::max(0.0f, landBounce_[s][l] - dt);
                buildingBounce_[s][l] = std::max(0.0f, buildingBounce_[s][l] - dt);
                hitFlash_[s][l] = std::max(0.0f, hitFlash_[s][l] - dt);
                healFlash_[s][l] = std::max(0.0f, healFlash_[s][l] - dt);
                if (game_ && game_->validSide(s)) {
                    const Lane& ln = game_->player(s).lanes[us(l)];
                    const bool has = ln.creature.has_value() && game_->alive(s);
                    const int curId = has ? ln.creature->id : -1;
                    const bool wantHoriz = has && (ln.exhausted || lunge_[s][l] > 0.0f);
                    const float targetAngle = wantHoriz ? (turnedSeat(s) ? -PI * 0.5f : PI * 0.5f) : 0.0f;
                    if (!has || !hadCreature_[s][l] || curId != prevCreatureId_[s][l] || !anim()) {
                        cardAngle_[s][l] = targetAngle;
                    } else {
                        const float step = std::min(1.0f, dt * 13.0f);
                        cardAngle_[s][l] += (targetAngle - cardAngle_[s][l]) * step;
                        if (std::fabs(targetAngle - cardAngle_[s][l]) < 0.004f) cardAngle_[s][l] = targetAngle;
                    }
                    if (has) prevBoardCard_[s][l] = *ln.creature;
                    else prevBoardCard_[s][l].reset();
                    hadCreature_[s][l] = has;
                    prevCreatureId_[s][l] = curId;
                } else {
                    hadCreature_[s][l] = false;
                    cardAngle_[s][l] = 0.0f;
                    prevBoardCard_[s][l].reset();
                }
            }
            if (game_ && game_->validSide(s)) {
                const float target = static_cast<float>(game_->player(s).hp);
                shownHp_[s] += (target - shownHp_[s]) * (anim() ? std::min(1.0f, dt * 8.0f) : 1.0f);
                if (std::fabs(target - shownHp_[s]) < 0.02f) shownHp_[s] = target;
            }
        }
        for (auto& f : floats_) f.age += dt;
        floats_.erase(std::remove_if(floats_.begin(), floats_.end(), [](const FloatText& f) { return f.age >= f.duration; }), floats_.end());
        revealTimer_ = std::max(0.0f, revealTimer_ - dt);
        reveals_.setAnimated(anim());
        reveals_.update(dt);
        for (float& c : chatTimer_) c = std::max(0.0f, c - dt);
        if (game_ && game_->validSide(viewer_)) {
            const auto& hand = game_->player(viewer_).hand;
            const int n = static_cast<int>(hand.size());
            handLift_.resize(static_cast<std::size_t>(n), 0.0f);
            const float step = anim() ? std::min(1.0f, dt * 14.0f) : 1.0f;
            for (int i = 0; i < n; ++i) {
                const float target = (selected_ == i) ? 1.0f : (hoveredHand_ == i ? 0.80f : 0.0f);
                handLift_[us(i)] += (target - handLift_[us(i)]) * step;
                if (std::fabs(target - handLift_[us(i)]) < 0.004f) handLift_[us(i)] = target;
            }
            // Reconcile handVis_ smoothly so remaining cards glide into their new fan positions
            bool needsReconcile = static_cast<int>(handVis_.size()) != n;
            if (!needsReconcile) {
                for (int i = 0; i < n; ++i) {
                    if (handVis_[us(i)].cardId != hand[us(i)].id) { needsReconcile = true; break; }
                }
            }
            if (needsReconcile) {
                std::vector<HandVisual> nextVis(static_cast<std::size_t>(n));
                std::vector<bool> used(handVis_.size(), false);
                for (int i = 0; i < n; ++i) {
                    const int id = hand[us(i)].id;
                    bool found = false;
                    for (std::size_t j = 0; j < handVis_.size(); ++j) {
                        if (!used[j] && handVis_[j].initialized && handVis_[j].cardId == id) {
                            nextVis[us(i)] = handVis_[j];
                            used[j] = true;
                            found = true;
                            break;
                        }
                    }
                    if (!found) {
                        const layout::HandPose tp = targetHandPose(i, n);
                        nextVis[us(i)] = HandVisual{id, tp.cx, tp.cy, tp.w, tp.h, tp.angleDeg, true};
                    }
                }
                handVis_ = std::move(nextVis);
            }
            const float posStep = anim() ? std::min(1.0f, dt * 15.0f) : 1.0f;
            for (int i = 0; i < n; ++i) {
                const layout::HandPose tp = targetHandPose(i, n);
                auto& hv = handVis_[us(i)];
                hv.cardId = hand[us(i)].id;
                if (!hv.initialized || !anim()) {
                    hv.cx = tp.cx; hv.cy = tp.cy; hv.w = tp.w; hv.h = tp.h; hv.angleDeg = tp.angleDeg;
                    hv.initialized = true;
                } else {
                    hv.cx += (tp.cx - hv.cx) * posStep;
                    hv.cy += (tp.cy - hv.cy) * posStep;
                    hv.w += (tp.w - hv.w) * posStep;
                    hv.h += (tp.h - hv.h) * posStep;
                    hv.angleDeg += (tp.angleDeg - hv.angleDeg) * posStep;
                }
            }
        } else {
            handLift_.clear();
            handVis_.clear();
        }
        if (drag_.active) {
            const float mx = ui::mouse().x;
            const float inst = dt > 1e-4f ? (mx - lastDragX_) / dt : 0.0f;
            dragVelX_ += (inst - dragVelX_) * std::min(1.0f, dt * 16.0f);
            lastDragX_ = mx;
        } else {
            dragVelX_ = 0.0f;
            lastDragX_ = ui::mouse().x;
        }
        for (auto& m : menuCards_) {
            m.pos.x += m.vel.x * dt;
            m.pos.y += m.vel.y * dt;
            m.rot += m.spin * dt;
            if (m.pos.y < -200) m.pos.y = ui::kVirtualH + 180;
            if (m.pos.y > ui::kVirtualH + 200) m.pos.y = -180;
            if (m.pos.x < -200) m.pos.x = ui::kVirtualW + 180;
            if (m.pos.x > ui::kVirtualW + 200) m.pos.x = -180;
        }
    }

    // ------------------------------------------------------------------ flow
    void goPass(int player, Screen next) {
        passTarget_ = player;
        afterPass_ = next;
        screen_ = Screen::Pass;
    }

    void onCatalogReady() {
        {
            std::unordered_map<std::string, int> pathIds;
            pathIds.reserve(catalog_->cards.size() * 2);
            for (const Card& c : catalog_->cards) {
                if (!c.imagePath.empty()) pathIds.emplace(c.imagePath, c.id);
                if (!c.smallImagePath.empty()) pathIds.emplace(c.smallImagePath, c.id);
            }
            images_->setPtCardPaths(std::move(pathIds));
        }
        landscapeArt_.clear();
        for (const Card& c : catalog_->cards) {
            if (c.type == CardType::Landscape && !c.imagePath.empty()) landscapeArt_[static_cast<int>(c.landscape)].push_back(&c);
        }
        const ArtCrop fullCrop = ui::originalCards() ? ArtCrop::Full : ArtCrop::FullPt;
        for (auto& [t, list] : landscapeArt_) {
            std::sort(list.begin(), list.end(), [](const Card* a, const Card* b) { return a->id < b->id; });
            for (const Card* c : list) {
                images_->prefetch(c->imagePath, fullCrop);
                images_->prefetch(c->imagePath, ArtCrop::LandscapeArt);
            }
        }
        std::vector<const Card*> pool;
        for (const Card& c : catalog_->cards) {
            if (c.type == CardType::Creature && c.abilityStatus != AbilityStatus::Unsupported && !c.imagePath.empty()) pool.push_back(&c);
        }
        std::shuffle(pool.begin(), pool.end(), rng_);
        menuCards_.clear();
        for (std::size_t i = 0; i < std::min<std::size_t>(14, pool.size()); ++i) {
            MenuCard m;
            m.card = pool[i];
            m.pos = Vector2{static_cast<float>(rng_() % 1280), static_cast<float>(rng_() % 720)};
            const float speed = 6.0f + static_cast<float>(rng_() % 10);
            m.vel = Vector2{(static_cast<float>(rng_() % 100) / 50.0f - 1.0f) * speed, -speed};
            m.rot = static_cast<float>(rng_() % 40) - 20.0f;
            m.spin = (static_cast<float>(rng_() % 100) / 50.0f - 1.0f) * 3.0f;
            m.size = 0.7f + static_cast<float>(rng_() % 50) / 100.0f;
            menuCards_.push_back(m);
            ui::prefetchCard(*images_, *m.card);
        }
        loadDecks();
    }

    // Official decks from data/decks.json first, then one training deck per Landscape type.
    void loadDecks() {
        decks_.clear();
        deckLoadNote_.clear();
        std::string decksData;
        bool hasDecks = vfs::readAsset("decks.json", decksData);
        if (!hasDecks) {
            std::ifstream in(dataDir_ / "decks.json", std::ios::binary);
            if (in) {
                std::stringstream ss;
                ss << in.rdbuf();
                decksData = ss.str();
                hasDecks = true;
            }
        }
        if (hasDecks) {
            std::vector<std::string> errors;
            collections_.clear();
            try {
                const auto root = nlohmann::json::parse(decksData);
                if (root.is_object() && root.contains("collections")) {
                    for (const auto& col : root["collections"]) collections_.push_back({col.value("id", ""), col.value("title", ""), col.value("subtitle", "")});
                }
            } catch (const std::exception&) {}
            for (const DeckDef& d : parseDeckDefs(decksData, errors)) {
                BuiltDeck b = buildDeck(d, catalog_->cards);
                DeckOption o;
                o.name = d.name;
                o.subtitle = d.set;
                o.note = d.note;
                o.official = true;
                o.verified = d.verified;
                o.hero = b.hero;
                o.landscapes = d.hasList() ? d.landscapes : std::array<LandscapeType, config::kLaneCount>{};
                o.state = deckState(d, b);
                o.def = d;
                if (o.state == DeckState::Verified || o.state == DeckState::Playable) o.cards = b.cards;
                o.built = std::move(b);
                decks_.push_back(std::move(o));
            }
            for (const DeckOption& o : decks_) {
                if (o.state == DeckState::Blocked && o.def.hasList()) errors.push_back(o.name + ": " + o.built.error);
            }
            if (!errors.empty()) deckLoadNote_ = errors.front();
        } else {
            deckLoadNote_ = "data/decks.json não foi encontrado: só os baralhos de treino estão disponíveis.";
        }
        // Custom player-built decks (data/custom_decks.json) appended AFTER official decks so online indices stay identical.
        std::vector<std::string> customErrors;
        customDecks_ = loadCustomDecks(dataDir_ / "custom_decks.json", customErrors);
        if (!customDecks_.empty()) {
            collections_.push_back({"custom", "Meus Decks", "Baralhos personalizados montados no Editor de Decks."});
            for (const DeckDef& d : customDecks_) {
                BuiltDeck b = buildDeck(d, catalog_->cards);
                DeckOption o;
                o.name = d.name;
                o.subtitle = "Deck personalizado";
                o.note = d.note;
                o.official = false;
                o.custom = true;
                o.verified = false;
                o.hero = b.hero;
                o.landscapes = d.landscapes;
                o.state = deckState(d, b);
                o.def = d;
                if (o.state == DeckState::Verified || o.state == DeckState::Playable) o.cards = b.cards;
                o.built = std::move(b);
                decks_.push_back(std::move(o));
            }
        }
        deckArtIds_.clear();
        for (const DeckOption& o : decks_) {
            if (o.official) {
                for (const Card& c : o.cards) deckArtIds_.insert(c.id);
                if (o.hero) deckArtIds_.insert(o.hero->id);
            }
            if (o.hero && !o.hero->imagePath.empty()) images_->prefetch(o.hero->imagePath);
        }
    }

    void startMatch() {
        std::memset(hadCreature_, 0, sizeof(hadCreature_));
        std::memset(cardAngle_, 0, sizeof(cardAngle_));
        handLift_.clear();
        hoveredHand_ = -1;
        dragVelX_ = 0.0f;
        botMemory_ = StrongMemory{};
#ifdef CW_AUTOPILOT
        autoMemory_ = StrongMemory{};
        pilotTrainer_.releaseRam();   // free replay buffers and give 100% CPU/RAM to the real match
        pilotTrainOpen_ = false;
#endif
        const int humans = vsBot() ? 1 : 2;
        for (int i = 0; i < humans; ++i) {
            if (chosen_[us(i)] < 0 || chosen_[us(i)] >= static_cast<int>(decks_.size()) || !decks_[us(chosen_[us(i)])].selectable()) return;
        }
        if (vsBot() && (botRandom_ || chosen_[1] < 0)) {
            std::vector<int> options;
            for (int k = 0; k < static_cast<int>(decks_.size()); ++k) if (decks_[us(k)].selectable() && k != chosen_[0]) options.push_back(k);
            if (options.empty()) options.push_back(chosen_[0]);   // a single playable deck: the bot mirrors it
            const int pick = options[rng_() % options.size()];
            chosen_[1] = pick;
            laneOrder_[1] = decks_[us(pick)].landscapes;
        }
        if (chosen_[1] < 0 || chosen_[1] >= static_cast<int>(decks_.size()) || !decks_[us(chosen_[1])].selectable()) return;   // also covers --decks in the self-test
        rememberChoices();
        const DeckOption& d0 = decks_[us(chosen_[0])];
        const DeckOption& d1 = decks_[us(chosen_[1])];
        for (const DeckOption* d : {&d0, &d1}) {
            for (const Card& c : d->cards) ui::prefetchCard(*images_, c);
            if (d->hero) ui::prefetchCard(*images_, *d->hero);
        }

        std::string n0 = names_[0].value.empty() ? "Jogador 1" : names_[0].value;
        std::string n1 = vsBot() ? "Bot" : (names_[1].value.empty() ? "Jogador 2" : names_[1].value);
        if (!vsBot() && n0 == n1) n1 += " (2)";
        PlayerSetup a{n0, d0.cards, laneOrder_[0], d0.hero};
        PlayerSetup b{n1, d1.cards, laneOrder_[1], d1.hero};
        deckNames_ = {d0.name, d1.name};
        deckIds_ = {d0.def.id, d1.def.id};

        GameOptions options;
        options.seed = rng_();
        try {
            game_.emplace(std::move(a), std::move(b), options);
        } catch (const std::exception& e) {
            fatalMessage_ = e.what();
            screen_ = Screen::Fatal;
            return;
        }

        resetMatchUi();
        if (vsBot()) game_->mulligan(1);
        pullLog();
        advanceMulligan();
    }

    void resetMatchUi() {
        log_.clear();
        wrappedFor_ = static_cast<std::size_t>(-1);
        floats_.clear();
        handVis_.clear();
        flights_.clear();
        drawFlights_.clear();
        destroyAnims_.clear();
        vfx_.clear();
        beams_.clear();
        mulliganHover_ = -1;
        recordedStats_ = false;
        for (auto& row : prevBoardCard_) for (auto& slot : row) slot.reset();
        std::memset(shake_, 0, sizeof(shake_));
        std::memset(lunge_, 0, sizeof(lunge_));
        std::memset(flash_, 0, sizeof(flash_));
        std::memset(appear_, 0, sizeof(appear_));
        std::memset(landBounce_, 0, sizeof(landBounce_));
        std::memset(buildingBounce_, 0, sizeof(buildingBounce_));
        std::memset(hitFlash_, 0, sizeof(hitFlash_));
        std::memset(healFlash_, 0, sizeof(healFlash_));
        std::memset(barShake_, 0, sizeof(barShake_));
        std::memset(barFlash_, 0, sizeof(barFlash_));
        turnBannerTimer_ = 0.0f;
        phasePillT_ = 0.0f;
        lastActionsLeft_ = -1;
        actionCoinPop_ = 0.0f;
        pendingPlayPose_.reset();
        cachedLocalPlay_.reset();
        quickAtlasValid_ = false;
        ruleCache_.valid = false;
        overlayOpenedThisFrame_ = false;
        selected_ = -1;
        drag_ = DragState{};
        target_ = TargetRequest{};
        thaw_ = ThawRequest{};
        returnFromChoice_ = false;
        overlay_ = Overlay::None;
        preview_.reset();
        savedAudit_ = false;
        endSoundPlayed_ = false;
        lastActive_ = -1;
        viewer_ = 0;
        std::fill(std::begin(shownHp_), std::end(shownHp_), static_cast<float>(game_->maxHp()));
        mulliganCursor_ = 0;
        reveal_.reset();
        revealTimer_ = 0;
        reveals_.clear();
        stats_ = MatchStats{};
        chatTimer_.fill(0);
#ifdef CW_AUTOPILOT
        resetAutopilotState();
#endif
    }

    int officialDeckCount() const {
        return static_cast<int>(std::count_if(decks_.begin(), decks_.end(), [](const DeckOption& d) { return d.official; }));
    }

    // ----- online
    std::string computeSignature() const {
        std::uint64_t h = 1469598103934665603ULL;
        auto add = [&h](const std::string& v) {
            for (const unsigned char ch : v) {
                h ^= ch;
                h *= 1099511628211ULL;
            }
            h ^= 0xFF;
            h *= 1099511628211ULL;
        };
        add(kVersion);
        add(std::to_string(kOnlineProtocol));
        add(std::to_string(officialDeckCount()));
        for (const DeckOption& d : decks_) {
            if (!d.official) continue;
            add(d.official ? d.def.id : d.name);
            add(d.name);
            add(std::to_string(static_cast<int>(d.state)) + "/" + d.def.status + "/" + d.def.evidence);
            if (d.hero) add(std::to_string(d.hero->id));
            for (const LandscapeType t : d.landscapes) add(std::to_string(static_cast<int>(t)));
            for (const Card& c : d.cards) {
                add(std::to_string(c.id) + "/" + std::to_string(c.cost.value_or(-1)) + "/" + std::to_string(c.attack.value_or(-1)) + "/" +
                    std::to_string(c.defense.value_or(-1)) + "/" + std::to_string(static_cast<int>(c.landscape)) + "/" + c.ability);
            }
        }
        char buf[24];
        std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
        return buf;
    }

    // The deck remembered from the last session: by stable id, else by the index older versions saved; only if it can be played.
    int preferredDeck(bool onlineOnly = false) const {
        auto ok = [&](const DeckOption& d) { return onlineOnly ? d.onlineSelectable() : d.selectable(); };
        for (int i = 0; i < static_cast<int>(decks_.size()); ++i) {
            if (!settings_.lastDeckId.empty() && decks_[us(i)].def.id == settings_.lastDeckId && ok(decks_[us(i)])) return i;
        }
        const int old = settings_.lastDeck;
        if (old >= 0 && old < static_cast<int>(decks_.size()) && ok(decks_[us(old)])) return old;
        for (int i = 0; i < static_cast<int>(decks_.size()); ++i) if (ok(decks_[us(i)])) return i;
        return -1;
    }

    void gotoLobby() {
        mode_ = Mode::Online;
        online_.leave();
        if (chosen_[0] < 0 || chosen_[0] >= static_cast<int>(decks_.size()) || !decks_[us(chosen_[0])].onlineSelectable()) {
            chosen_[0] = preferredDeck(true);
            if (chosen_[0] >= 0) laneOrder_[0] = decks_[us(chosen_[0])].landscapes;
        }
        viewDeck_[0] = chosen_[0];
        deckTab_[0] = 0;
        deckPage_[0] = 0;
        if (names_[0].value == "Você" || names_[0].value == "Jogador 1") names_[0].value = "Jogador";
        localIps_ = NetPeer::localAddresses();
        signature_ = computeSignature();
        screen_ = Screen::Lobby;
    }

    void rememberChoices() {
        if (selftest_) return;
        settings_.playerName = names_[0].value;
        if (!ipField_.value.empty()) settings_.lastIp = ipField_.value;
        if (chosen_[0] >= 0) {
            settings_.lastDeck = chosen_[0];
            settings_.lastDeckId = decks_[us(chosen_[0])].def.id;
        }
        saveSettings(dataDir_ / "config.json", settings_);
    }

    void startOnlineMatch(const OnlineStart& st) {
        rememberChoices();
        if (st.names.size() != st.decks.size() || st.names.size() != static_cast<std::size_t>(seatsFor(st.format)) ||
            st.mySide < 0 || st.mySide >= seatsFor(st.format)) {
            fatalMessage_ = "A configuração da partida online é inválida.";
            screen_ = Screen::Fatal;
            return;
        }
        GameOptions options;
        options.seed = st.seed;
        options.firstPlayer = st.firstPlayer;
        options.format = st.format;
        options.unrestrictedMulligan = true;
        try {
            std::vector<PlayerSetup> seats;
            for (std::size_t i = 0; i < st.decks.size(); ++i) {
                const DeckOption& deck = decks_.at(us(st.decks[i]));
                if (!deck.selectable()) throw std::runtime_error(st.names[i] + " escolheu um baralho que não pode ser jogado nesta versão");
                for (const Card& c : deck.cards) ui::prefetchCard(*images_, c);
                if (deck.hero) ui::prefetchCard(*images_, *deck.hero);
                deckNames_[i] = deck.name;
                deckIds_[i] = deck.def.id;
                seats.push_back({st.names[i], deck.cards, deck.landscapes, deck.hero});
            }
            game_.emplace(std::move(seats), options);
        } catch (const std::exception& e) {
            fatalMessage_ = e.what();
            screen_ = Screen::Fatal;
            return;
        }
        resetMatchUi();
        viewer_ = st.mySide;
        pullLog();
        game_->takeEvents();
        if (game_->canMulligan(viewer_) && !selftest_) {
            screen_ = Screen::Mulligan;
        } else {
            submit(Command::keep(viewer_));
            screen_ = Screen::Playing;
        }
    }

    void updateLobby() {
        updateTextFields();
        online_.poll(nullptr);
        if (selftest_ && online_.isHost() && stageFrames_ > 45) {
            for (const auto& guest : online_.guests()) if (!guest.approved) online_.approve(guest.id);
            if (online_.canStart()) online_.startMatch();
        }
        if (auto st = online_.takeStart()) startOnlineMatch(*st);
    }

    // Network work during an online match; returns false when the match cannot go on.
    bool pumpOnline() {
        online_.poll(&*game_);
        const auto applied = online_.takeApplied();
        if (anim() && screen_ == Screen::Playing && game_) {
            for (const Command& cmd : applied) {
                if (cmd.targets.empty()) continue;
                for (auto& b : buildCommandBeams(*game_, cmd)) {
                    if (beams_.size() > 16) beams_.erase(beams_.begin());
                    beams_.push_back(std::move(b));
                }
            }
        }
        while (auto n = online_.takeNotice()) toast(*n);
        while (auto m = online_.takeChat()) showChat(m->side, m->message);
        if (online_.failed() && !game_->winner() && !game_->isDraw()) {
            saveAudit();
            fatalMessage_ = "A partida online foi interrompida: " + online_.error() + ".";
            online_.leave();
            screen_ = Screen::Fatal;
            return false;
        }
        return true;
    }

    void say(const std::string& line) { log_.push_back(line); }

    static const std::array<const char*, 4>& chatPhrases() {
        static const std::array<const char*, 4> list = {"Boa jogada!", "Ops!", "Hmm...", "Bom jogo!"};
        return list;
    }

    void showChat(int side, int message) {
        if (!game_ || !game_->validSide(side) || message < 0 || message >= static_cast<int>(chatPhrases().size())) return;
        chatText_[us(side)] = chatPhrases()[us(message)];
        chatTimer_[us(side)] = 3.0f;
        audio_.play(ui::Sfx::Click);
    }

    int creaturesInHand(int p) const {
        const auto& hand = game_->player(p).hand;
        return static_cast<int>(std::count_if(hand.begin(), hand.end(), [](const Card& c) { return c.type == CardType::Creature; }));
    }

    void advanceMulligan() {
        const int humans = vsBot() ? 1 : 2;
        while (mulliganCursor_ < humans) {
            const int p = mulliganCursor_;
            if (creaturesInHand(p) < config::kMulliganMinCreatures && !selftest_) {
                viewer_ = p;
                if (vsBot()) screen_ = Screen::Mulligan;
                else goPass(p, Screen::Mulligan);
                return;
            }
            ++mulliganCursor_;
        }
        beginPlay();
    }

    void beginPlay() {
        game_->start();
        pullLog();
        game_->takeEvents();
        lastActive_ = -1;
        botTimer_ = botStepSeconds(settings_.botSpeed);
        if (vsBot()) {
            viewer_ = 0;
            screen_ = Screen::Playing;
        } else {
            goPass(game_->activePlayer(), Screen::Playing);
        }
    }

    bool anyTextFieldFocused() const {
        return names_[0].focused || names_[1].focused || ipField_.focused ||
               gallerySearch_.focused || editorSearch_.focused || editorName_.focused;
    }

    void recordMatchStats() {
        if (recordedStats_ || selftest_ || !game_) return;
        if (!game_->winner() && !game_->isDraw()) return;
        recordedStats_ = true;
        if (mode_ == Mode::HotSeat) {
            // In HotSeat record both decks' outcomes if not a draw
            for (int seat = 0; seat < 2; ++seat) {
                const int outcome = game_->isDraw() ? 0 : (game_->won(seat) ? 1 : -1);
                playerStats_.recordMatch(deckIds_[us(seat)], outcome, -1, false);
            }
        } else {
            const int seat = online() ? viewer_ : 0;
            const int outcome = game_->isDraw() ? 0 : (game_->won(seat) ? 1 : -1);
            const int botDiff = vsBot() ? static_cast<int>(currentBotLevel()) : -1;
            playerStats_.recordMatch(deckIds_[us(seat)], outcome, botDiff, online());
        }
        savePlayerStats(dataDir_ / "stats.json", playerStats_);
    }

    // ------------------------------------------------------------------ update
    void update(float dt) {
        if (IsKeyPressed(KEY_F3) && !selftest_) toggleFps();
        if (IsKeyPressed(KEY_M) && !selftest_ && !anyTextFieldFocused() && screen_ != Screen::Loading) {
            settings_.musicEnabled = !settings_.musicEnabled;
            editing_.musicEnabled = settings_.musicEnabled;
            audio_.setMusicEnabled(settings_.musicEnabled);
            saveSettings(dataDir_ / "config.json", settings_);
            toast(settings_.musicEnabled ? "Música ativada (M)" : "Música silenciada (M)", false);
        }
        // Drive background music with smooth crossfade between Menu & Match, gentle ducking on overlays, and low-HP tension (<= 8 PV).
        if (selftest_) {
            audio_.setMusicTrack(ui::MusicTrack::None);
            audio_.setMusicIntense(false);
        } else {
            const bool matchMusic = screen_ == Screen::Playing || screen_ == Screen::Mulligan || screen_ == Screen::Pass || screen_ == Screen::Over ||
                                    (screen_ == Screen::Settings && settingsReturn_ == Screen::Playing) ||
                                    (screen_ == Screen::Rules && rulesReturn_ == Screen::Playing);
            audio_.setMusicTrack(matchMusic ? ui::MusicTrack::Match : ui::MusicTrack::Menu);
            audio_.setMusicDucked(overlay_ != Overlay::None || screen_ == Screen::Over ||
                                  (screen_ == Screen::Settings && settingsReturn_ == Screen::Playing) ||
                                  (screen_ == Screen::Rules && rulesReturn_ == Screen::Playing));
            bool lowHp = false;
            if (game_ && screen_ == Screen::Playing && !game_->winner() && !game_->isDraw()) {
                for (int s = 0; s < game_->playerCount(); ++s) {
                    if (game_->alive(s) && game_->player(s).hp <= 8) { lowHp = true; break; }
                }
            }
            audio_.setMusicIntense(lowHp);
        }
        audio_.update(dt);
#ifdef CW_AUTOPILOT
        if (!selftest_ && (screen_ == Screen::Menu || screen_ == Screen::Settings)) {
            const bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
            const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            if (ctrl && shift && IsKeyPressed(KEY_T)) {
                pilotTrainOpen_ = !pilotTrainOpen_;
                pilotResetConfirm_ = false;
            }
        }
#endif
        tickAnimations(dt);
        if (!scene_.empty() && selftestStage_ >= 100) {
            if (scene_ == "selector") sceneSelectorUpdate();
            else if (scene_ == "menus") sceneMenusUpdate();
            else if (scene_ == "newui") sceneNewUiUpdate();
            else if (scene_ == "mobile_audit") sceneUpdate();
        }
        switch (screen_) {
            case Screen::Loading: updateLoading(); break;
            case Screen::Menu: if (selftest_) selftestMenu(); break;
            case Screen::Setup: updateSetup(); if (selftest_) ++stageFrames_; break;
            case Screen::Lobby: updateLobby(); break;
            case Screen::Settings: if (selftest_) selftestSettings(); break;
            case Screen::DeckList: break;
            case Screen::Gallery: updateTextFields(); break;
            case Screen::DeckEditor: updateTextFields(); break;
            case Screen::Mulligan:
                if (online() && pumpOnline() && (game_->phase() == Phase::Over || !game_->alive(viewer_))) screen_ = Screen::Playing;
                break;
            case Screen::Playing: updatePlaying(dt); break;
            case Screen::Over:
                if (selftest_) ++overFrames_;
                if (online() && game_) {
                    online_.poll(&*game_);
                    online_.takeApplied();
                    while (auto m = online_.takeChat()) showChat(m->side, m->message);
                    if (auto st = online_.takeStart()) startOnlineMatch(*st);
                }
                break;
            default: break;
        }
    }

    // The text sizes the match and the menus use (canvas units, bold): their atlases are built while the game loads, a few per frame, so that
    // no size is made for the first time in the middle of a game (building one takes several milliseconds, a dropped frame).
    static const std::vector<std::pair<float, bool>>& warmFontList() {
        static const std::vector<std::pair<float, bool>> list = {
            {10.5f, true}, {11.5f, false}, {11.5f, true}, {12, false}, {12, true}, {12.5f, false}, {12.5f, true}, {13, false}, {13, true}, {13.5f, false}, {13.5f, true},
            {13.7f, true}, {13.85f, true}, {14, false}, {14, true}, {14.5f, true}, {15, false}, {15, true}, {15.33f, true}, {15.5f, true}, {16, false}, {16, true},
            {17, true}, {18, false}, {18, true}, {19, true}, {20, true}, {21, true}, {22, true}, {24, true}, {26, true}, {27, true}, {28, true}, {30, true}, {31, true},
            {34, true}, {38, true}, {40, true}, {52, true}, {92, true}};
        return list;
    }
    std::size_t warmedFonts_ = 0;

    void updateLoading() {
        if (selftest_ && frame_ == 1) return; // capture the loading screen even with a fast cache
        const auto& warm = warmFontList();
        for (int i = 0; i < 4 && warmedFonts_ < warm.size(); ++i, ++warmedFonts_) ui::warmFonts({warm[warmedFonts_]});
        if (warmedFonts_ < warm.size()) return;
        if (!catalogFuture_.valid()) return;
        if (catalogFuture_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return;
        catalog_ = catalogFuture_.get();
        if (!catalog_ || catalog_->cards.empty()) {
            fatalMessage_ = "Não consegui carregar as cartas. " + catalogError_;
            screen_ = Screen::Fatal;
        } else {
            onCatalogReady();
            screen_ = Screen::Menu;
        }
    }

    void updateSetup() { updateTextFields(); }

    void updateTextFields() {
#ifdef __ANDROID__
        cw::android::TextInputResult tr;
        while (cw::android::pollTextInput(tr)) {
            names_[0].focused = names_[1].focused = ipField_.focused = false;
            gallerySearch_.focused = editorSearch_.focused = editorName_.focused = false;
            if (!tr.accepted) continue;
            auto trimTo = [](std::string s, std::size_t maxLen) {
                while (s.size() > maxLen) {
                    const bool cont = (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80;
                    s.pop_back();
                    if (!cont && s.size() <= maxLen) break;
                }
                return s;
            };
            if (tr.fieldId == kFieldIp) {
                std::string clean;
                for (char ch : tr.text) {
                    if (((ch >= '0' && ch <= '9') || ch == '.') && clean.size() < 15) clean.push_back(ch);
                }
                ipField_.value = std::move(clean);
            } else if (tr.fieldId == kFieldName0) {
                names_[0].value = trimTo(std::move(tr.text), kMaxNameLength);
            } else if (tr.fieldId == kFieldName1) {
                names_[1].value = trimTo(std::move(tr.text), kMaxNameLength);
            } else if (tr.fieldId == kFieldGallerySearch) {
                gallerySearch_.value = trimTo(std::move(tr.text), 36);
                galleryPage_ = 0;
            } else if (tr.fieldId == kFieldEditorSearch) {
                editorSearch_.value = trimTo(std::move(tr.text), 36);
                editorPage_ = 0;
            } else if (tr.fieldId == kFieldEditorName) {
                editorName_.value = trimTo(std::move(tr.text), 26);
            }
        }
#endif
        if (ipField_.focused) {
            for (int ch = GetCharPressed(); ch > 0; ch = GetCharPressed()) {
                if (((ch >= '0' && ch <= '9') || ch == '.') && ipField_.value.size() < 15) ipField_.value += static_cast<char>(ch);
            }
            if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !ipField_.value.empty()) ipField_.value.pop_back();
            if (IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_V)) {
                if (const char* clip = GetClipboardText()) {
                    for (const char* q = clip; *q && ipField_.value.size() < 15; ++q)
                        if ((*q >= '0' && *q <= '9') || *q == '.') ipField_.value += *q;
                }
            }
            return;
        }
        auto editUtf8 = [](TextField& f, std::size_t maxLen) {
            if (!f.focused) return false;
            bool changed = false;
            for (int ch = GetCharPressed(); ch > 0; ch = GetCharPressed()) {
                if (ch >= 32 && f.value.size() < maxLen) {
                    int n = 0;
                    f.value += CodepointToUTF8(ch, &n);
                    changed = true;
                }
            }
            if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
                while (!f.value.empty()) {
                    const bool cont = (static_cast<unsigned char>(f.value.back()) & 0xC0) == 0x80;
                    f.value.pop_back();
                    changed = true;
                    if (!cont) break;
                }
            }
            return changed;
        };
        if (editUtf8(gallerySearch_, 36)) galleryPage_ = 0;
        if (editUtf8(editorSearch_, 36)) editorPage_ = 0;
        editUtf8(editorName_, 26);
        for (TextField& f : names_) editUtf8(f, kMaxNameLength);
    }

#ifdef CW_AUTOPILOT
    // ---- autopilot (only in CardWarsAuto.exe): the strong bot plays the local seat, slowly and unevenly like a person, until switched off ----
    bool autopilot_ = false;
    float autoDelay_ = 2.5f;
    int autoTurnSeen_ = -1;
    std::mt19937 autoRng_{std::random_device{}()};
    std::future<std::optional<Command>> autoPlan_;
    std::optional<Command> autoReady_;   // a finished plan waiting for its delay
    std::uint64_t autoPlanHash_ = 0;     // the state it was made for
    StrongMemory autoMemory_;            // the positions already reached this turn (the pilot never goes round in circles)
    float autoIdle_ = 0.0f;              // pause after a plan that found nothing to do
    bool autoSelftest_ = false;          // --autoplay: the selftest lets the autopilot play the local seat (short delays) to check the whole path
    float autoSpeed_ = 1.0f;             // delay multiplier (0.05 in that selftest)
    PilotTrainer pilotTrainer_;
    bool pilotTrainOpen_ = false;
    int pilotTrainMode_ = 1;   // 0 = Eco (~40%), 1 = Equilibrado (~65%), 2 = Máximo (todos - 1)
    bool pilotResetConfirm_ = false;
    int versionClicks_ = 0;
    double versionClickTime_ = 0.0;

    float autoRand(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(autoRng_); }

    void setAutopilot(bool on) {
        autopilot_ = on;
        autoDelay_ = autoRand(2.0f, 4.0f) * autoSpeed_;
        toast(on ? "Piloto automático LIGADO (F9 ou o botão desliga)" : "Piloto automático desligado", false);
    }

    void resetAutopilotState() {
        autopilot_ = false;
        autoReady_.reset();
        autoTurnSeen_ = -1;
        autoIdle_ = 0.0f;
        autoPlanHash_ = 0;
        autoMemory_ = StrongMemory{};
        if (autoPlan_.valid() && autoPlan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) autoPlan_.get();
    }

    // How long a person would take before the next move: longer for plays, shorter for attacks, now and then a longer pause.
    float autoDelayFor(const Command& c) {
        float d;
        switch (c.kind) {
            case Command::Kind::Play: case Command::Kind::Activate: case Command::Kind::Hero: d = autoRand(2.2f, 5.0f); break;
            case Command::Kind::Fight: d = autoRand(1.3f, 3.2f); break;
            default: d = autoRand(1.6f, 3.6f); break;
        }
        if (autoRand(0.0f, 1.0f) < 0.08f) d += autoRand(3.0f, 6.0f);
        return d * autoSpeed_;
    }

    // True when the autopilot owns this frame (it is on and it is the local player's move).
    // The strong bot thinks in the background as soon as it is the local player's move; the move is sent only when the "human" delay has also passed,
    // so the thinking time hides inside the delay. A plan made for a state that has changed since is thrown away.
    bool autopilotTick(float dt, int actor) {
        if (!autopilot_) {
            if (autoPlan_.valid() && autoPlan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) autoPlan_.get();   // a plan made before switching off is thrown away
            autoReady_.reset();
            return false;
        }
        if (actor != viewer_ || !game_->started()) return false;
        if (game_->turnNumber() != autoTurnSeen_) {   // a new turn: a moment to "look at the board" before the first move
            autoTurnSeen_ = game_->turnNumber();
            autoDelay_ += autoRand(1.2f, 3.0f) * autoSpeed_;
        }
        autoDelay_ -= dt;
        if (autoIdle_ > 0) autoIdle_ -= dt;
        if (autoPlan_.valid() && autoPlan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            autoReady_ = autoPlan_.get();
            if (!autoReady_) autoIdle_ = autoRand(0.8f, 1.6f);   // nothing to do right now
        }
        if (autoReady_) {
            if (stateHash(*game_) != autoPlanHash_) {   // the game moved on while it was thinking
                autoReady_.reset();
                return true;
            }
            if (autoDelay_ > 0) return true;
            const Command cmd = *autoReady_;
            autoReady_.reset();
            rememberPosition(autoMemory_, *game_);
            submit(cmd);
            autoDelay_ = autoDelayFor(cmd);
            return true;
        }
        if (!autoPlan_.valid() && autoIdle_ <= 0) {
            Game copy = *game_;
            const int self = viewer_;
            autoPlanHash_ = stateHash(*game_);
            std::mt19937 rng(autoRng_());
            const auto activePolicy = PolicyModel::activeShared();
            const auto activeValue = ValueNet::activeShared();
            StrongConfig cfg = pilotConfig(game_->playerCount(), activePolicy.get(), activeValue.get());   // the strongest the program has (see BotLevels.cpp)
            if (autoSelftest_) cfg.timeMs = 300;
            StrongMemory memory = autoMemory_;   // the plan works on its own copy of the memory
            autoPlan_ = std::async(std::launch::async, [copy = std::move(copy), self, rng, cfg, memory, activePolicy, activeValue]() mutable {
                lowerThreadPriority();   // the window keeps its frames while the pilot thinks
                cfg.memory = &memory;
                return strongBotChoose(copy, self, rng, cfg);
            });
        }
        return true;
    }

    void drawAutopilotChip() {
        const Rectangle r = multiBoard() ? Rectangle{12, 62, 182, 24} : Rectangle{18, 68, 168, 24};   // under the match sign
        if (ui::button(r, autopilot_ ? "Piloto: LIGADO (F9)" : "Piloto: desligado (F9)", true, autopilot_ ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 12)) setAutopilot(!autopilot_);
    }

    void drawPilotTrainerOverlay() {
        const auto& p = ui::pal();
        drawTitleScene(0.78f);
        const Rectangle box{260, 100, 760, 520};
        ui::panel(box, p.panel);
        ui::textShadow("Treino do Piloto (Oculto)", box.x + box.width / 2, box.y + 22, 32, p.gold);
        ui::textCentered("Auto-jogo StrongBot + ValueNetEx (68x96) + Replay RAM (até ~4 GB).", box.x + box.width / 2, box.y + 66, 15, p.muted);

        const PilotTrainStats st = pilotTrainer_.stats();
        const Rectangle card{box.x + 36, box.y + 104, box.width - 72, 198};
        DrawRectangleRounded(card, 0.08f, 8, Fade(BLACK, 0.28f));
        DrawRectangleRoundedLinesEx(card, 0.08f, 8, 1.0f, Fade(p.gold, 0.30f));

        auto fmtPct = [](double v) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.1f%%", v * 100.0);
            return std::string(buf);
        };
        auto fmtNum = [](double v, int dec) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), dec == 0 ? "%.0f" : "%.3f", v);
            return std::string(buf);
        };

        float sy = card.y + 16;
        ui::text("Status:", card.x + 20, sy, 16, p.muted);
        ui::text(st.status, card.x + 150, sy, 16, st.running ? p.gold : p.text, true);
        sy += 30;
        ui::text("Geração atual:", card.x + 20, sy, 16, p.muted);
        ui::text("#" + std::to_string(st.generation) + "  (iterações: " + std::to_string(st.iterations) + ")", card.x + 150, sy, 16, p.text);
        sy += 30;
        ui::text("Partidas:", card.x + 20, sy, 16, p.muted);
        ui::text(std::to_string(st.totalGames) + "  (" + fmtNum(st.gamesPerSec, 0) + " jogos/seg)", card.x + 150, sy, 16, p.text);
        sy += 30;
        ui::text("vs Campeão:", card.x + 20, sy, 16, p.muted);
        ui::text(fmtPct(st.vsChampionRate) + "  |  vs Bot Fácil: " + (st.vsPlainRate > 0.0 ? fmtPct(st.vsPlainRate) : "-"), card.x + 150, sy, 16, p.text);
        sy += 30;
        ui::text("Loss avaliador:", card.x + 20, sy, 16, p.muted);
        ui::text((st.valueLoss > 0.0 ? fmtNum(st.valueLoss, 3) : "-") + "  |  RAM buffer: " + std::to_string(st.ramMb) + " MB", card.x + 150, sy, 16, p.text);

        if (!st.running) {
            if (ui::selector({box.x + 36, box.y + 322, box.width - 72, 46}, "Uso de CPU",
                             {"Eco (~40% CPU, prioridade baixa)", "Equilibrado (~65% CPU, prioridade baixa)", "Máximo (todos - 1, prioridade baixa)"}, pilotTrainMode_)) {
            }
        } else {
            const char* modeLbl = st.cpuMode == TrainCpuMode::Eco ? "Eco" : (st.cpuMode == TrainCpuMode::Balanced ? "Equilibrado" : "Máximo");
            ui::text("Threads em uso: " + std::to_string(st.threads) + " (" + modeLbl + ", prioridade baixa)",
                     box.x + 48, box.y + 334, 16, p.muted);
        }

        ui::textCentered("Em partidas reais o comportamento humano (delays/pausas) continua intacto.", box.x + box.width / 2, box.y + 388, 14, p.muted);

        if (!st.running) {
            if (ui::button({box.x + 36, box.y + 436, 260, 50}, "Iniciar auto-treino", !decks_.empty(), ui::ButtonStyle::Primary, 19)) {
                std::vector<BuiltDeck> trainDecks;
                for (const DeckOption& o : decks_) {
                    if (o.def.format == "doubles") continue;
                    if (o.state == DeckState::Verified || o.state == DeckState::Playable) trainDecks.push_back(o.built);
                }
                pilotResetConfirm_ = false;
                pilotTrainer_.start(dataDir_, std::move(trainDecks), static_cast<TrainCpuMode>(pilotTrainMode_));
            }
        } else {
            const bool stopping = pilotTrainer_.stopping();
            if (ui::button({box.x + 36, box.y + 436, 260, 50}, stopping ? "Parando..." : "Parar e salvar", !stopping, ui::ButtonStyle::Danger, 19)) {
                pilotTrainer_.requestStop();   // non-blocking so the UI stays at 60 FPS
            }
        }

        const char* resetLbl = pilotResetConfirm_ ? "Confirmar reset?" : "Resetar pesos";
        if (ui::button({box.x + 318, box.y + 436, 210, 50}, resetLbl, true,
                       pilotResetConfirm_ ? ui::ButtonStyle::Danger : ui::ButtonStyle::Secondary, 17)) {
            if (pilotResetConfirm_) {
                pilotTrainer_.resetWeights(dataDir_);
                pilotResetConfirm_ = false;
                toast("Pesos do piloto restaurados", false);
            } else {
                pilotResetConfirm_ = true;
            }
        }

        if (ui::button({box.x + 548, box.y + 436, 176, 50}, "Fechar (Esc)", true, ui::ButtonStyle::Secondary, 18) || IsKeyPressed(KEY_ESCAPE)) {
            pilotResetConfirm_ = false;
            pilotTrainOpen_ = false;
        }
    }
#endif

    BotLevel currentBotLevel() const { return botLevelFromInt(botLevelOverride_ >= 0 ? botLevelOverride_ : settings_.botDifficulty); }

    // The bot (seat 1) takes its step. Easy plays as it always did; Medium and Hard think in the background and move when the pause is over.
    void botTurnTick(float dt, float easyPause) {
        const BotLevel level = currentBotLevel();
        if (level == BotLevel::Easy) {
            botTimer_ -= dt;
            if (botTimer_ <= 0) {
                botTimer_ = easyPause;
                botStep(1);
            }
            return;
        }
        const PendingChoice* c = game_->pendingChoice();
        const int self = c ? c->player : 1;
        float delay = static_cast<float>(botTimer_);
        const std::uint32_t seed = static_cast<std::uint32_t>(botRng_());
        const auto cmd = botThinker_.poll(*game_, dt, delay, [level, self, seed, memory = botMemory_](const Game& g) mutable {
            std::mt19937 rng(seed);
            return botLevelChoose(g, self, level, rng, &memory);   // the plan works on its own copy of the memory
        });
        botTimer_ = delay;
        if (cmd) {
            rememberPosition(botMemory_, *game_);
            submit(*cmd);
            botTimer_ = easyPause;
        }
    }

    void botStep(int self) {
        // a pending choice is answered by whoever owes it (it can be the player who is not taking the turn)
        const PendingChoice* c = game_->pendingChoice();
        botStepCommand(*game_, c ? c->player : self, [this](const Command& cmd) { return submit(cmd); });
    }

    void updatePlaying(float dt) {
        if (online() && !pumpOnline()) return;
        pullLog();
        pullEvents();
#ifdef CW_AUTOPILOT
        if (overlay_ == Overlay::None && IsKeyPressed(KEY_F9) && scene_.empty()) setAutopilot(!autopilot_);
#endif
        if (!scene_.empty()) {
            if (scene_ != "mobile_audit") sceneUpdate();
            return;
        }
        if (game_->winner() || game_->isDraw()) {
            screen_ = Screen::Over;
            overlay_ = Overlay::None;
#ifdef CW_MOBILE_LAYOUT
            zoomCard_.reset();
            mobileLogOpen_ = false;
            mobileChatOpen_ = false;
            mobileInspectMode_ = false;
#endif
            saveAudit();
            recordMatchStats();
            if (!endSoundPlayed_) {
                endSoundPlayed_ = true;
                const bool humanWon = game_->won(viewer_) || (mode_ == Mode::HotSeat && game_->winner());
                audio_.play(humanWon ? ui::Sfx::Victory : ui::Sfx::Defeat);
            }
            return;
        }
        if (lastActive_ != game_->activePlayer()) {
            const bool firstSeen = lastActive_ < 0;
            lastActive_ = game_->activePlayer();
            selected_ = -1;
            drag_ = DragState{};
            target_ = TargetRequest{};
            thaw_ = ThawRequest{};
            returnFromChoice_ = false;
            audio_.play(ui::Sfx::Turn);
            if (anim() && !selftest_ && game_->started() && (!firstSeen || game_->turnNumber() >= 1)) {
                turnBannerMine_ = isMine(lastActive_);
                turnBannerText_ = turnBannerMine_ ? "Seu turno!" : ("Turno de " + game_->player(lastActive_).name);
                turnBannerSub_ = game_->openingRestricted()
                    ? ("Turno " + std::to_string(game_->turnNumber()) + "  •  Abertura (sem luta)")
                    : ("Turno " + std::to_string(game_->turnNumber()));
                turnBannerDur_ = 1.25f;
                turnBannerTimer_ = turnBannerDur_;
            }
        }

        if (selftest_ && fightFreeze_ > 0) {
            --fightFreeze_;
            return;
        }
        if (selftest_ && online()) {
            if (midFreeze_ > 0) { --midFreeze_; return; }
            if (game_->turnNumber() > kSelftestMaxTurns) { exitCode_ = 3; selftestDone_ = true; return; }
            if (!game_->started() || online_.awaiting() > 0) return;
            const PendingChoice* c = game_->pendingChoice();
            if ((c ? c->player : game_->activePlayer()) == viewer_) botStep(viewer_);
            return;
        }
        if (selftest_) {
            if (midFreeze_ > 0) { --midFreeze_; return; }
            if (game_->turnNumber() > kSelftestMaxTurns) { exitCode_ = 3; selftestDone_ = true; return; }
#ifdef CW_AUTOPILOT
            if (autoSelftest_) {
                const PendingChoice* pc = game_->pendingChoice();
                const int who = pc ? pc->player : game_->activePlayer();
                if (who == viewer_) {
                    if (!autopilot_) setAutopilot(true);
                    autopilotTick(1.0f / 60.0f, who);
                    return;
                }
            }
#endif
            if (botLevelOverride_ > 0) {   // --level 1|2: the thinking bots play seat 1, with a short pause
                const PendingChoice* pc = game_->pendingChoice();
                if ((pc ? pc->player : game_->activePlayer()) == 1) { botTurnTick(1.0f / 60.0f, 0.02f); return; }
            }
            botStep(game_->activePlayer());
            return;
        }

        if (overlay_ != Overlay::None) {
            if (backPressed()) {
                if (overlay_ == Overlay::ConfirmForfeit) {
                    openOverlay(Overlay::Pause);
                } else {
                    if (overlay_ == Overlay::ConfirmSelfHarm) { pendingCmd_.reset(); selected_ = -1; }
                    else if (overlay_ == Overlay::ConfirmFrozenBuilding) { selected_ = -1; }
                    overlay_ = Overlay::None;
                }
            }
            return; // the game is paused while an overlay is open
        }

        // Who has to act now: the owner of a pending choice (it may be the player who is NOT taking the turn).
        const PendingChoice* choice = game_->pendingChoice();
        const int actor = choice ? choice->player : game_->activePlayer();

        if (mode_ == Mode::HotSeat && actor != viewer_) {
            cancelInteraction();
            goPass(actor, Screen::Playing);
            return;
        }
        if (online() && (actor != viewer_ || !game_->started() || online_.awaiting() > 0)) {
            // the other player's turn (or our command is on its way): only the menu and the discard piles
            cancelInteraction();
            updateHover();
            if (backPressed()) overlay_ = Overlay::Pause;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && ui::mouse().x < layout::vp().sideX) openDiscardPileAt(ui::mouse());
            return;
        }

        if (selected_ >= static_cast<int>(game_->player(viewer_).hand.size())) selected_ = -1;
        updateHover();

#ifdef CW_AUTOPILOT
        if (autopilotTick(dt, actor)) {
            cancelInteraction();
            if (backPressed()) overlay_ = Overlay::Pause;
            return;
        }
#endif
        if (vsBot() && actor == 1) {
            cancelInteraction();
            botTurnTick(dt, static_cast<float>(botStepSeconds(settings_.botSpeed)));
            if (backPressed()) overlay_ = Overlay::Pause;
            return;
        }
        botThinker_.cancel();   // it is not the bot's move: a plan still being made is dropped
        if (choice && choice->kind == PendingChoice::Kind::PlayRevealed && myChoice() && !target_.active && !game_->revealedNeedsLane() &&
            revealTargetOffered_ != choice->revealId && !game_->revealedPlaySpecs().empty()) {
            revealTargetOffered_ = choice->revealId;   // offered once; right click cancels, the side button offers it again
            beginRevealedTargeting();
        }
#ifdef CW_MOBILE_LAYOUT
        if (zoomCard_) {
            if (backPressed()) zoomCard_.reset();
            return;
        }
        if (mobileLogOpen_) {
            if (backPressed()) mobileLogOpen_ = false;
            return;
        }
        if (mobileChatOpen_) {
            if (backPressed()) mobileChatOpen_ = false;
            return;
        }
        if (touchInspectLane_) {
            if (backPressed()) touchInspectLane_.reset();
            return;
        }
        if (touchInspectArmed_ && multiBoard() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (auto lp = hoveredTableLane(ui::mouse())) {
                touchInspectLane_ = *lp;
                touchInspectArmed_ = false;
                audio_.play(ui::Sfx::Click);
                return;
            }
        }
#endif
        if (!inspectionLane()) handleInput();
    }

    void cancelInteraction() {
        selected_ = -1;
        target_ = TargetRequest{};
        thaw_ = ThawRequest{};
        drag_ = DragState{};
    }

    bool myChoice() const {
        const PendingChoice* c = game_ ? game_->pendingChoice() : nullptr;
        return c && c->player == viewer_ && !(vsBot() && viewer_ == 1);
    }

    Rectangle heroChipRect(int side) const {
        const Rectangle r = playerArea(side);
#ifdef CW_MOBILE_LAYOUT
        if (!isMine(side)) {
            if (multiBoard()) return r;
            return Rectangle{r.x + 8.0f, r.y + 196.0f, r.width - 16.0f, 42.0f};
        }
        return Rectangle{r.x + 8.0f, r.y + 202.0f, r.width - 16.0f, 54.0f};
#else
        if (!isMine(side)) return multiBoard() ? r : Rectangle{r.x + 324, r.y + 4, 160, r.height - 8};
        return Rectangle{r.x + 596, r.y + 4, game_->format() == MatchFormat::Doubles ? 120.0f : 196.0f, r.height - 8};   // 2x2: room for the Teamwork chip
#endif
    }

#ifdef CW_MOBILE_LAYOUT
    std::optional<Rectangle> selectedHandInspectRect() const {
        if (!game_ || selected_ < 0 || drag_.active) return std::nullopt;
        const int n = static_cast<int>(game_->player(viewer_).hand.size());
        if (selected_ >= n) return std::nullopt;
        const layout::HandPose pose = currentHandPose(selected_, n);
        const float w = 158.0f, h = 44.0f;
        const auto& vp = layout::vp();
        const float x = std::clamp(pose.cx - w * 0.5f, vp.boardX + 4.0f, vp.sideX - w - 12.0f);
        const float y = std::max(58.0f, pose.cy - pose.h * 0.5f - h - 8.0f);
        return Rectangle{x, y, w, h};
    }

    bool tryMobileInspectAt(Vector2 m, bool includeOwn) {
        if (!game_) return false;
        const Player& me = game_->player(viewer_);
        if (includeOwn) {
            if (const auto h = hoveredHandCardAt(m, static_cast<int>(me.hand.size()))) {
                openCardZoom(me.hand[us(*h)]);
                return true;
            }
        }
        for (int side = 0; side < game_->playerCount(); ++side) {
            if (!includeOwn && isMine(side)) continue;
            const Player& pl = game_->player(side);
            if (pl.hero && ui::mouseIn(heroChipRect(side))) { openCardZoom(*pl.hero); return true; }
            if (pl.teamwork && ui::mouseIn(teamworkChipRect(side))) { openCardZoom(*pl.teamwork); return true; }
        }
        for (int side = 0; side < game_->playerCount(); ++side) {
            if (!game_->alive(side)) continue;
            if (!includeOwn && isMine(side)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& l = game_->player(side).lanes[us(lane)];
                if (l.creature && creatureAreaAt(side, lane, false).contains(m.x, m.y)) {
                    openCardZoom(*l.creature, true, game_->effectiveAttack(side, lane), game_->effectiveDefense(side, lane), l.damage, l.attackTokens);
                    return true;
                }
                if (l.building && buildingBounds(side, lane).contains(m.x, m.y)) {
                    openCardZoom(*l.building);
                    return true;
                }
            }
        }
        if (includeOwn) {
            for (int side = 0; side < game_->playerCount(); ++side) {
                if (!game_->alive(side)) continue;
                const Player& pl = game_->player(side);
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    if (!pl.lanes[us(lane)].faceDown && laneBounds(side, lane).contains(m.x, m.y)) {
                        if (const Card* lc = landscapeCardFor(pl.landscapes[us(lane)], lane)) {
                            openCardZoom(*lc);
                            return true;
                        }
                    }
                }
            }
        }
        return false;
    }
#endif

    float currentHandLift(int index) const {
        return (index >= 0 && index < static_cast<int>(handLift_.size())) ? handLift_[us(index)] : 0.0f;
    }

    std::optional<int> hoveredHandCardAt(Vector2 m, int count) const {
        if (count <= 0) return std::nullopt;
        if (selected_ >= 0 && selected_ < count && !hasIncomingDraw(viewer_, selected_)) {
            if (layout::handPoseContains(m.x, m.y, currentHandPose(selected_, count))) return selected_;
        }
        // Check the currently hovered card against both its current and resting pose so moving slightly at the bottom edge never flickers.
        if (hoveredHand_ >= 0 && hoveredHand_ < count && hoveredHand_ != selected_ && !hasIncomingDraw(viewer_, hoveredHand_)) {
            if (layout::handPoseContains(m.x, m.y, currentHandPose(hoveredHand_, count)) ||
                layout::handPoseContains(m.x, m.y, layout::handCardPose(hoveredHand_, count, 0.0f))) {
                return hoveredHand_;
            }
        }
        for (int i = count - 1; i >= 0; --i) {
            if (i == selected_ || hasIncomingDraw(viewer_, i)) continue;
            if (layout::handPoseContains(m.x, m.y, currentHandPose(i, count))) return i;
        }
        return std::nullopt;
    }

    // The Teamwork card a player controls (Doubles rulebook p.6): next to the player's bar. It occupies no Lane.
    Rectangle teamworkChipRect(int side) const {
        const Rectangle r = playerArea(side);
#ifdef CW_MOBILE_LAYOUT
        if (isMine(side)) return Rectangle{r.x + 8.0f, r.y - 28.0f, r.width - 16.0f, 24.0f};
        return Rectangle{r.x + 6.0f, r.y + r.height - 22.0f, r.width - 12.0f, 19.0f};
#else
        if (isMine(side)) return Rectangle{r.x + 722, r.y + 3, 128, r.height - 6};
        return Rectangle{r.x + 3, r.y + r.height + 1, r.width - 6, 15};
#endif
    }

    void drawTeamworkChip(int side) {
        const Player& pl = game_->player(side);
        if (!pl.teamwork) return;
        const Rectangle chip = teamworkChipRect(side);
        const bool hover = screen_ == Screen::Playing && overlay_ == Overlay::None && ui::mouseIn(chip);
        ui::plank(chip, ui::Plank::Moss, std::min(8.0f, chip.height * 0.42f), false);
        if (hover) ui::fillRounded(chip, std::min(8.0f, chip.height * 0.42f), Fade(WHITE, 0.2f), Fade(WHITE, 0.08f));
        ui::signLabel(ui::fitWithEllipsis("Equipe: " + pl.teamwork->displayName(), chip.width - 14, 11.5f, true), chip, 11.5f, ui::Plank::Moss);
        if (hover) ui::tooltip("Carta de Trabalho em equipe de " + pl.name + " (vale para a dupla): " + pl.teamwork->displayName() + " - " + pl.teamwork->displayAbility(), ui::mouse());
    }

    void updateHover() {
        preview_.reset();
        previewOnBoard_ = false;
        previewAtk_ = previewDef_ = -1;
        previewDmg_ = previewTokens_ = 0;
        const Vector2 m = ui::mouse();
        const auto& hand = game_->player(viewer_).hand;
        const int handCount = static_cast<int>(hand.size());
        const bool canHoverHand = screen_ == Screen::Playing && overlay_ == Overlay::None && !target_.active && !drag_.active;
        hoveredHand_ = canHoverHand ? hoveredHandCardAt(m, handCount).value_or(-1) : -1;
        if (selected_ >= 0) preview_ = hand[static_cast<std::size_t>(selected_)];
        if (drag_.active) return;
        if (hoveredHand_ >= 0) {
            preview_ = hand[static_cast<std::size_t>(hoveredHand_)];
            return;
        }
        for (int side = 0; side < game_->playerCount(); ++side) {
            const Player& p = game_->player(side);
            if (p.hero && ui::mouseIn(heroChipRect(side))) { preview_ = p.hero; return; }
            if (p.teamwork && ui::mouseIn(teamworkChipRect(side))) { preview_ = p.teamwork; return; }
        }
        for (int side = 0; side < game_->playerCount(); ++side) {
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& l = game_->player(side).lanes[us(lane)];
                if (l.creature && creatureAreaAt(side, lane, false).contains(m.x, m.y)) {
                    preview_ = l.creature;
                    previewOnBoard_ = true;
                    previewAtk_ = game_->effectiveAttack(side, lane);
                    previewDef_ = game_->effectiveDefense(side, lane);
                    previewDmg_ = l.damage;
                    previewTokens_ = l.attackTokens;
                    return;
                }
                if (l.building && buildingBounds(side, lane).contains(m.x, m.y)) { preview_ = l.building; return; }
            }
        }
        for (int side = 0; side < game_->playerCount(); ++side) {
            if (!game_->alive(side)) continue;
            const Player& p = game_->player(side);
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& l = p.lanes[us(lane)];
                if (!l.faceDown && laneBounds(side, lane).contains(m.x, m.y)) {
                    if (const Card* lc = landscapeCardFor(p.landscapes[us(lane)], lane)) {
                        preview_ = *lc;
                        return;
                    }
                }
            }
        }
    }

    Command targetCommandWith(const std::vector<Target>& chosen) const {
        switch (target_.source) {
            case TargetSource::Hand: return Command::play(target_.handIndex, target_.lane, chosen);
            case TargetSource::Ability: return Command::activate(target_.lane, target_.building, chosen);
            case TargetSource::Hero: return Command::hero(chosen);
            case TargetSource::Revealed: return Command::playRevealed(target_.lane, chosen);
        }
        return {};
    }

    void refreshTargetLegal() {
        std::vector<Target> all;
        const int step = static_cast<int>(target_.chosen.size());
        switch (target_.source) {
            case TargetSource::Hand: all = game_->legalTargetsFor(target_.handIndex, step); break;
            case TargetSource::Ability: all = game_->legalActivateTargetsFor(target_.lane, target_.building, step); break;
            case TargetSource::Hero: all = game_->legalHeroTargets(step); break;
            case TargetSource::Revealed: all = game_->revealedPlayTargets(step); break;
        }
        target_.legal.clear();
        target_.legalHarmful.clear();
        const bool lastStep = game_ && target_.chosen.size() + 1 == target_.specs.size();
        for (const Target& t : all) {
            if (target_.specs[us(step)].kind == TargetKind::OpposingPlayer || target_.specs[us(step)].kind == TargetKind::OtherPlayer ||
                std::find(target_.chosen.begin(), target_.chosen.end(), t) == target_.chosen.end()) {
                bool harmful = false;
                if (lastStep && !game_->opponents(viewer_, t.side) && !t.isBuilding) {
                    std::vector<Target> cand = target_.chosen;
                    cand.push_back(t);
                    harmful = !selfHarmWarning(targetCommandWith(cand)).empty();
                }
                target_.legal.push_back(t);
                target_.legalHarmful.push_back(harmful);
            }
        }
    }

    void beginTargeting(TargetRequest req) {
        target_ = std::move(req);
        target_.active = true;
        refreshTargetLegal();
        toastUntil_ = 0;
        if (target_.legal.empty()) {
            target_ = TargetRequest{};
            toast("Não existe alvo válido");
        }
    }

    std::string targetPrompt() const {
        if (!target_.active) return "";
        const std::size_t step = target_.chosen.size();
        if (step < target_.specs.size() && !target_.specs[step].prompt.empty()) return target_.specs[step].prompt;
        return "Escolha um alvo destacado";
    }

    // Plays the command on a copy of the match and describes real harm to the viewer's own targeted creatures/landscapes
    // (destroyed to discard, damaged without a compensating buff, burned, lower ATK, or frozen). Moves and hand bounces are safe.
    std::string selfHarmWarning(const Command& cmd) const {
        if (!game_) return "";
        std::vector<Target> ownCreatures;
        std::vector<Target> ownLandscapes;
        for (const Target& t : cmd.targets) {
            if (game_->opponents(viewer_, t.side) || t.isPlayer || t.isBuilding) continue;
            if (t.lane < 0 || t.lane >= config::kLaneCount) continue;
            if (t.isLandscape) {
                if (!game_->player(t.side).lanes[us(t.lane)].frozen) ownLandscapes.push_back(t);
            } else if (game_->player(t.side).lanes[us(t.lane)].creature) {
                ownCreatures.push_back(t);
            }
        }
        if (ownCreatures.empty() && ownLandscapes.empty()) return "";
        Game copy = *game_;
        if (!applyCommand(copy, cmd).ok) return "";
        auto countIn = [](const std::vector<Card>& pile, int id) {
            return static_cast<int>(std::count_if(pile.begin(), pile.end(), [id](const Card& c) { return c.id == id; }));
        };
        auto burnOf = [](const Lane& ln) {
            const auto it = ln.tags.find("burn");
            return it == ln.tags.end() ? 0 : it->second;
        };
        std::string out;
        for (const Target& t : ownCreatures) {
            const Lane& before = game_->player(t.side).lanes[us(t.lane)];
            const Lane& after = copy.player(t.side).lanes[us(t.lane)];
            const std::string name = before.creature->displayName();
            if (!after.creature || after.creature->id != before.creature->id) {
                const int owner = before.creature->owner >= 0 ? before.creature->owner : t.side;
                const bool discarded = countIn(copy.player(owner).discard, before.creature->id) >
                                       countIn(game_->player(owner).discard, before.creature->id);
                if (discarded) out += name + " será destruída. ";
                continue;
            }
            const int a0 = game_->effectiveAttack(t.side, t.lane), a1 = copy.effectiveAttack(t.side, t.lane);
            if (a1 < a0) out += "O ATQ de " + name + " cai de " + std::to_string(a0) + " para " + std::to_string(a1) + " (perde um bônus). ";
            if (after.damage > before.damage && a1 <= a0) {
                out += name + " receberá " + std::to_string(after.damage - before.damage) + " de dano. ";
            }
            const int b0 = burnOf(before), b1 = burnOf(after);
            if (b1 > b0) out += name + " receberá " + std::to_string(b1 - b0) + " ficha(s) de queimadura. ";
        }
        for (const Target& t : ownLandscapes) {
            if (copy.player(t.side).lanes[us(t.lane)].frozen && !game_->player(t.side).lanes[us(t.lane)].frozen) {
                out += "Seu terreno na faixa " + std::to_string(t.lane + 1) + " será congelado. ";
            }
        }
        return out;
    }

    void executeTarget(const Target& t) {
        target_.chosen.push_back(t);
        if (target_.chosen.size() < target_.specs.size()) {
            refreshTargetLegal();
            if (target_.legal.empty()) {
                target_ = TargetRequest{};
                toast("Não existe alvo válido para a próxima escolha");
            }
            return;
        }
        Command cmd;
        switch (target_.source) {
            case TargetSource::Hand: cmd = Command::play(target_.handIndex, target_.lane, target_.chosen); break;
            case TargetSource::Ability: cmd = Command::activate(target_.lane, target_.building, target_.chosen); break;
            case TargetSource::Hero: cmd = Command::hero(target_.chosen); break;
            case TargetSource::Revealed: cmd = Command::playRevealed(target_.lane, target_.chosen); break;
        }
        target_ = TargetRequest{};
        // Would it make one of my own creatures weaker or kill it? Ask first.
        if (const std::string warn = selfHarmWarning(cmd); !warn.empty()) {
            pendingCmd_ = cmd;
            selfHarmText_ = warn;
            overlay_ = Overlay::ConfirmSelfHarm;
            return;
        }
        const ActionResult r = submit(cmd);
        if (!r.ok) {
            toast(r.message);
            return;
        }
        selected_ = -1;
        toastUntil_ = 0;
    }

    // Why the hand card cannot be played anywhere right now (empty when it can).
    std::string whyNotPlayable(int idx) const {
        const Card& c = game_->player(viewer_).hand[static_cast<std::size_t>(idx)];
        if (c.type == CardType::Spell || c.type == CardType::Teamwork) {   // a Teamwork card goes in front of the player, in no Lane (Doubles rulebook p.6)
            const auto r = game_->canPlay(idx, 0);
            return r.ok ? "" : r.message;
        }
        std::string first;
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const auto r = game_->canPlay(idx, lane);
            if (r.ok) return "";
            if (first.empty()) first = r.message;
        }
        return first;
    }

    void tryPlaySelected(int lane, bool confirmedFrozen = false) {
        const Card& c = game_->player(viewer_).hand[us(selected_)];
        // A Building on a frozen Landscape is legal, but no Creature can be played there until it is thawed: ask first.
        if (!confirmedFrozen && c.type == CardType::Building && lane >= 0 && lane < config::kLaneCount &&
            game_->player(viewer_).lanes[us(lane)].frozen && game_->canPlay(selected_, lane).ok) {
            frozenBuildingHand_ = selected_;
            frozenBuildingLane_ = lane;
            overlay_ = Overlay::ConfirmFrozenBuilding;
            return;
        }
        const int useLane = (c.type == CardType::Spell || c.type == CardType::Teamwork) ? 0 : lane;
        const auto specs = game_->targetSpecs(selected_);
        if (specs.empty()) {
            const ActionResult r = submit(Command::play(selected_, useLane));
            if (!r.ok) toast(r.message);
            else selected_ = -1;
            return;
        }
        pendingPlayPose_.reset();
        const ActionResult dry = game_->canPlay(selected_, useLane);
        if (!dry.ok) { toast(dry.message); return; }
        TargetRequest req;
        req.source = TargetSource::Hand;
        req.handIndex = selected_;
        req.lane = useLane;
        req.specs = specs;
        beginTargeting(std::move(req));
    }

    void tryActivate(int lane, bool building) {
        const ActionResult can = game_->canActivate(lane, building);
        if (!can.ok) { toast(can.message); return; }
        const auto specs = game_->activateSpecs(lane, building);
        if (specs.empty()) {
            const ActionResult r = submit(Command::activate(lane, building));
            if (!r.ok) toast(r.message);
            return;
        }
        TargetRequest req;
        req.source = TargetSource::Ability;
        req.lane = lane;
        req.building = building;
        req.specs = specs;
        beginTargeting(std::move(req));
    }

    void tryHero() {
        const ActionResult can = game_->canUseHero();
        if (!can.ok) { toast(can.message); return; }
        const auto specs = game_->heroSpecs();
        if (specs.empty()) {
            const ActionResult r = submit(Command::hero());
            if (!r.ok) toast(r.message);
            return;
        }
        TargetRequest req;
        req.source = TargetSource::Hero;
        req.specs = specs;
        beginTargeting(std::move(req));
    }

    void beginThaw(int lane) {
        if (game_->phase() != Phase::Main) { toast("Só dá para descongelar na fase principal"); return; }
        const int cost = game_->thawCost(viewer_, lane);
        if (static_cast<int>(game_->player(viewer_).hand.size()) < cost) {
            toast("Para descongelar esta faixa você precisa descartar " + std::to_string(cost) + " carta(s)");
            return;
        }
        selected_ = -1;
        target_ = TargetRequest{};
        thaw_ = ThawRequest{};
        thaw_.active = true;
        thaw_.lane = lane;
        thaw_.cost = cost;
        toastUntil_ = 0;
    }

    std::uint64_t quickBoardFingerprint() const {
        if (!game_) return 0;
        std::uint64_t h = 1469598103934665603ULL;
        const auto mix = [&h](std::uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2); };
        mix(static_cast<std::uint64_t>(game_->turnNumber()));
        mix(static_cast<std::uint64_t>(game_->phase()));
        mix(static_cast<std::uint64_t>(game_->activePlayer()));
        mix(static_cast<std::uint64_t>(game_->actionsLeft()));
        mix(game_->started() ? 1u : 0u);
        mix(game_->openingRestricted() ? 2u : 0u);
        mix(game_->pendingChoice() ? 0x101u : 0u);
        mix(game_->winner() ? static_cast<std::uint64_t>(*game_->winner() + 1) : 0u);
        for (int s = 0; s < game_->playerCount(); ++s) {
            const Player& pl = game_->player(s);
            mix(static_cast<std::uint64_t>(pl.hp + 1000));
            mix(pl.eliminated ? 1u : 0u);
            mix(static_cast<std::uint64_t>(pl.hand.size()));
            mix(static_cast<std::uint64_t>(pl.deck.size()));
            mix(static_cast<std::uint64_t>(pl.discard.size()));
            mix(pl.discard.empty() ? 0u : static_cast<std::uint64_t>(pl.discard.back().id));
            mix(pl.heroUsedThisTurn ? 1u : 0u);
            mix(pl.teamwork ? static_cast<std::uint64_t>(pl.teamwork->id) : 0u);
            mix(static_cast<std::uint64_t>(pl.playedThisTurn.size()));
            mix(static_cast<std::uint64_t>(pl.freeCostOneCredits));
            mix(static_cast<std::uint64_t>(pl.spellsPlayedThisTurn));
            mix(static_cast<std::uint64_t>(pl.drawnThisTurn));
            mix(static_cast<std::uint64_t>(pl.replacedThisTurn));
            for (const Card& hc : pl.hand) mix(static_cast<std::uint64_t>(hc.id) * 31u + static_cast<std::uint64_t>(hc.cost.value_or(0)));
            for (int l = 0; l < config::kLaneCount; ++l) {
                const Lane& ln = pl.lanes[us(l)];
                mix(static_cast<std::uint64_t>(pl.landscapes[us(l)]));
                mix(ln.creature ? (static_cast<std::uint64_t>(ln.creature->id) * 131u + static_cast<std::uint64_t>(ln.damage)) : 0x51u);
                mix(static_cast<std::uint64_t>(ln.tempAtk + 500) * 17u + static_cast<std::uint64_t>(ln.attackTokens));
                mix((ln.exhausted ? 1u : 0u) | (ln.flooped ? 2u : 0u) | (ln.frozen ? 4u : 0u) | (ln.faceDown ? 8u : 0u) |
                    (ln.shielded ? 16u : 0u) | (ln.buildingFlooped ? 32u : 0u) | (ln.replaceDiscount ? 64u : 0u));
                mix(ln.building ? static_cast<std::uint64_t>(ln.building->id) : 0x33u);
                mix(static_cast<std::uint64_t>(ln.extraBuildings.size()) * 9u + static_cast<std::uint64_t>(ln.under.size()));
                for (const auto& [k, val] : ln.tags) mix(static_cast<std::uint64_t>(val + 100) ^ (static_cast<std::uint64_t>(k.size()) << 16));
            }
        }
        return h;
    }

    void ensureRuleCache() {
        if (!game_ || !game_->validSide(viewer_)) { ruleCache_.valid = false; return; }
        const std::uint64_t fp = quickBoardFingerprint();
        if (ruleCache_.valid && ruleCache_.fp == fp && ruleCache_.viewer == viewer_) return;
        ruleCache_.fp = fp;
        ruleCache_.viewer = viewer_;
        ruleCache_.valid = true;
        const auto& hand = game_->player(viewer_).hand;
        const std::size_t n = hand.size();
        ruleCache_.whyNot.resize(n);
        ruleCache_.effCost.resize(n);
        const bool isMain = game_->phase() == Phase::Main;
        const bool isFight = game_->phase() == Phase::Fight;
        bool something = false;
        for (std::size_t i = 0; i < n; ++i) {
            ruleCache_.effCost[i] = game_->effectiveCost(viewer_, static_cast<int>(i));
            if (isMain) {
                ruleCache_.whyNot[i] = whyNotPlayable(static_cast<int>(i));
                if (ruleCache_.whyNot[i].empty()) something = true;
            } else {
                ruleCache_.whyNot[i].clear();
            }
        }
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            ruleCache_.canActCreature[us(lane)] = isMain && game_->canActivate(lane, false).ok;
            ruleCache_.canActBuilding[us(lane)] = isMain && game_->canActivate(lane, true).ok;
            ruleCache_.canAttack[us(lane)] = isFight && game_->previewFight(lane).valid;
            if (ruleCache_.canActCreature[us(lane)] || ruleCache_.canActBuilding[us(lane)]) something = true;
        }
        ruleCache_.canUseHero = isMain && game_->canUseHero().ok;
        if (ruleCache_.canUseHero) something = true;
        ruleCache_.hasSomething = isMain && something;
    }

    bool hasSomethingToDo() {
        ensureRuleCache();
        return ruleCache_.valid && ruleCache_.hasSomething;
    }

    void primaryAction(bool confirmed = false) {
        if (game_->pendingChoice()) { toast("Resolva a escolha pendente primeiro"); return; }
        if (game_->phase() == Phase::Main) {
            if (!confirmed && settings_.confirmBeforeFight && hasSomethingToDo()) {
                overlay_ = Overlay::ConfirmFight;
                return;
            }
            selected_ = -1;
            target_ = TargetRequest{};
            const ActionResult r = submit(Command::startFight());
            if (!r.ok) toast(r.message);
        } else if (game_->phase() == Phase::Fight) {
            const ActionResult r = submit(Command::endTurn());
            if (!r.ok) toast(r.message);
        }
    }

    bool myMainPhaseFree() const {
        return game_->phase() == Phase::Main && !game_->pendingChoice() && !target_.active && !thaw_.active;
    }

    bool openDiscardPileAt(Vector2 m) {
        for (int side = 0; side < game_->playerCount(); ++side) {
            const bool onPile = pointInPile(side, false, m);
            const bool onBar = CheckCollisionPointRec(m, discardArea(side)) && (!multiBoard() || isMine(side));
            if (onPile || onBar) {
                discardViewSide_ = side;
                discardScroll_ = 0;
                overlay_ = Overlay::Discard;
                return true;
            }
        }
        return false;
    }

    void handleInput() {
#ifdef CW_MOBILE_LAYOUT
        if (zoomCard_ || mobileLogOpen_ || mobileChatOpen_) return;
#endif
        const Vector2 m = ui::mouse();
        const Player& me = game_->player(viewer_);
        const int handCount = static_cast<int>(me.hand.size());
        const PendingChoice* choice = game_->pendingChoice();

        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) cancelInteraction();
        if (backPressed()) {
#ifdef CW_MOBILE_LAYOUT
            if (mobileInspectMode_) { mobileInspectMode_ = false; return; }
#endif
            if (target_.active || selected_ >= 0 || drag_.active || thaw_.active) cancelInteraction();
            else overlay_ = Overlay::Pause;
            return;
        }
        if (IsKeyPressed(KEY_SPACE)) {
            if (!choice) primaryAction();
            return;
        }

#ifdef CW_MOBILE_LAYOUT
        // Dedicated Lupa ("inspect") mode: tapping any card/hero/building/landscape opens the Giant Card Reader.
        if (mobileInspectMode_ && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && m.x < layout::vp().sideX) {
            if (tryMobileInspectAt(m, true)) {
                mobileInspectMode_ = false;
                return;
            }
            mobileInspectMode_ = false;
        }
        // Floating "Ler carta" pill right above a lifted/selected hand card opens the Giant Card Reader immediately.
        if (!drag_.active && selected_ >= 0 && selected_ < handCount && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (const auto btn = selectedHandInspectRect(); btn && CheckCollisionPointRec(m, *btn)) {
                openCardZoom(me.hand[us(selected_)]);
                return;
            }
        }
#endif

        // A choice that belongs to the viewer (updatePlaying sends the other ones to the bot or to the pass screen).
        if (choice && choice->kind == PendingChoice::Kind::Pick) {
            cancelInteraction();   // answered in the choice window (drawPickChoice)
            return;
        }
        if (choice && choice->kind == PendingChoice::Kind::RevealTop) {
            cancelInteraction();   // answered with the Revelar / Recusar buttons in the side panel
            return;
        }
        if (choice && choice->kind == PendingChoice::Kind::PlayRevealed) {
            handleRevealedPlay(m);
            return;
        }
        if (choice) {
            cancelInteraction();
            if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || m.x >= layout::vp().sideX) return;
            if (openDiscardPileAt(m)) return;
            if (choice->kind == PendingChoice::Kind::FreezeOwnOrDecline) {
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    if (onLane(viewer_, lane, m)) {
                        const ActionResult r = submit(Command::chooseLandscape(lane));
                        if (!r.ok) toast(r.message);
                        return;
                    }
                }
                return;
            }
            if (const auto h = hoveredHandCardAt(m, handCount)) {
                const ActionResult r = submit(Command::discard(*h));
                if (!r.ok) toast(r.message);
            }
            return;
        }

        // ----- drag and drop from the hand -----
        if (drag_.pressed) {
            if (!drag_.active && (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonReleased(MOUSE_BUTTON_LEFT))) {
                const float dx = m.x - drag_.start.x, dy = m.y - drag_.start.y;
                if (dx * dx + dy * dy > 100.0f && drag_.index < handCount) {
                    drag_.active = true;
                    selected_ = drag_.index;
                }
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                const DragState d = drag_;
                drag_ = DragState{};
                if (d.active) {
                    if (d.index >= handCount) return;
                    const Card& c = me.hand[static_cast<std::size_t>(d.index)];
                    const Rectangle dropRect{m.x - d.grab.x * 1.1f, m.y - d.grab.y * 1.1f, 132.0f, 185.0f};
                    const float dropRot = std::clamp(dragVelX_ * 0.032f, -10.0f, 10.0f);
                    if (c.type == CardType::Spell || c.type == CardType::Teamwork) {
                        if (layout::TableArea{layout::tableMat(multiBoard())}.contains(m.x, m.y)) {
                            pendingPlayPose_ = PendingPlayPose{dropRect, dropRot, true};
                            tryPlaySelected(0);
                        } else selected_ = -1;
                    } else {
                        bool dropped = false;
                        for (int i = 0; i < config::kLaneCount; ++i) {
                            if (onLane(viewer_, i, m)) {
                                pendingPlayPose_ = PendingPlayPose{dropRect, dropRot, true};
                                tryPlaySelected(i);
                                dropped = true;
                                break;
                            }
                        }
                        if (!dropped) selected_ = -1;
                    }
                    pendingPlayPose_.reset();
                } else if (d.index < handCount) {
                    const Card& c = me.hand[static_cast<std::size_t>(d.index)];
                    if (selected_ == d.index && (c.type == CardType::Spell || c.type == CardType::Teamwork)) tryPlaySelected(0);
                    else selected_ = (selected_ == d.index) ? -1 : d.index;
                }
            }
            return;
        }

        if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
        if (m.x >= layout::vp().sideX) return; // side panel widgets handle their own clicks

        if (!target_.active && !thaw_.active) {
            if (openDiscardPileAt(m)) return;
            if (deckPileClickAt(m)) return;
            if (me.hero && ui::mouseIn(heroChipRect(viewer_))) {
#ifdef CW_MOBILE_LAYOUT
                const bool canUse = humanTurn() && myMainPhaseFree() && ruleCache_.valid && ruleCache_.canUseHero;
                if (canUse) tryHero();
                else openCardZoom(*me.hero);
#else
                tryHero();
#endif
                return;
            }
        }

        if (thaw_.active) {
            if (const auto h = hoveredHandCardAt(m, handCount)) {
                auto it = std::find(thaw_.picked.begin(), thaw_.picked.end(), *h);
                if (it != thaw_.picked.end()) thaw_.picked.erase(it);
                else thaw_.picked.push_back(*h);
                if (static_cast<int>(thaw_.picked.size()) >= thaw_.cost) {
                    const ThawRequest req = thaw_;
                    thaw_ = ThawRequest{};
                    const ActionResult r = submit(Command::thaw(req.lane, req.picked));
                    if (!r.ok) toast(r.message);
                }
            }
            return;
        }

        if (target_.active) {
            for (const bool landscape : {false, true}) {
                for (const Target& target : target_.legal) {
                    if (target.isLandscape != landscape) continue;
                    const bool hit = target.isPlayer ? CheckCollisionPointRec(m, playerArea(target.side)) : targetOnTable(target).contains(m.x, m.y);
                    if (hit) { executeTarget(target); return; }
                }
            }
            toast("Esse não é um alvo válido");
            return;
        }

        if (game_->phase() == Phase::Fight) {
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                if (creatureAreaAt(viewer_, lane, false).contains(m.x, m.y)) {
                    const ActionResult r = submit(Command::fight(lane));
                    if (!r.ok) toast(r.message);
                    return;
                }
            }
#ifdef CW_MOBILE_LAYOUT
            if (tryMobileInspectAt(m, false)) return;
#endif
            return;
        }

        if (const auto h = hoveredHandCardAt(m, handCount)) {
            const layout::HandPose pose = currentHandPose(*h, handCount);
            drag_.pressed = true;
            drag_.index = *h;
            drag_.start = m;
            drag_.grab = Vector2{std::clamp(m.x - (pose.cx - pose.w * 0.5f), 0.0f, pose.w),
                                 std::clamp(m.y - (pose.cy - pose.h * 0.5f), 0.0f, pose.h)};
            lastDragX_ = m.x;
            return;
        }

        if (selected_ >= 0) {
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (onLane(viewer_, i, m)) { tryPlaySelected(i); return; }
            }
            const Card& c = me.hand[static_cast<std::size_t>(selected_)];
            if ((c.type == CardType::Spell || c.type == CardType::Teamwork) && layout::TableArea{layout::tableMat(multiBoard())}.contains(m.x,m.y)) { tryPlaySelected(0); return; }
#ifdef CW_MOBILE_LAYOUT
            if (tryMobileInspectAt(m, false)) return;
            selected_ = -1;
#endif
            return;
        }

        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& l = me.lanes[static_cast<std::size_t>(lane)];
            if (l.creature && creatureAreaAt(viewer_, lane, false).contains(m.x, m.y)) { tryActivate(lane, false); return; }
            if (l.building && buildingBounds(viewer_, lane).contains(m.x, m.y)) { tryActivate(lane, true); return; }
        }
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            if (me.lanes[us(lane)].frozen && laneBounds(viewer_, lane).contains(m.x, m.y)) { beginThaw(lane); return; }
        }
#ifdef CW_MOBILE_LAYOUT
        // Tapping any opponent card, building, or hero opens the Giant Card Reader in 1 tap.
        tryMobileInspectAt(m, false);
#endif
    }

    void saveAudit() {
        if (savedAudit_ || !game_) return;
        savedAudit_ = true;
        std::error_code ec;
        const fs::path dir = dataDir_ / "partidas";
        fs::create_directories(dir, ec);
        const std::time_t now = std::time(nullptr);
        char stamp[32] = "00000000-000000";
        std::tm tmBuf{};
#ifdef _WIN32
        if (const std::tm* t = std::localtime(&now)) tmBuf = *t;
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmBuf);
#else
        if (localtime_r(&now, &tmBuf)) std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmBuf);
#endif
        std::ofstream out(dir / (std::string("partida-") + stamp + ".txt"));
        if (!out) return;
        out << "Card Wars - registro da partida\n";
        out << "Formato: " << formatName(game_->format()) << '\n';
        for (int side = 0; side < game_->playerCount(); ++side) {
            const Player& player = game_->player(side);
            out << player.name << " (deck " << deckNames_[us(side)] << ")";
            if (game_->format() == MatchFormat::Doubles) out << " • Dupla " << (side % 2 + 1);
            out << " • PV: " << player.hp << " • cartas jogadas: " << stats_.played[us(side)]
                << " • dano recebido: " << stats_.damageReceived[us(side)] << " • criaturas perdidas: " << stats_.lostCreatures[us(side)] << '\n';
        }
        if (game_->winner()) out << "Vencedor: " << winnerNames() << '\n';
        else if (game_->isDraw()) out << "Resultado: empate\n";
        else out << "Partida interrompida no turno " << game_->turnNumber() << "\n";
        out << "\nAções validadas pela engine:\n";
        for (const auto& line : game_->auditTrail()) out << line << "\n";
    }

    // ------------------------------------------------------------------ drawing
    void draw() {
        // a match is drawn in the cabin's wood and ink; the menus keep their own look
        const bool inMatch = screen_ == Screen::Playing || screen_ == Screen::Over || screen_ == Screen::Mulligan || screen_ == Screen::Pass;
        ui::setSkin(inMatch ? ui::Skin::Cabin : ui::Skin::Menu);
        switch (screen_) {
            case Screen::Loading: drawLoading(); break;
            case Screen::Menu:
#ifdef CW_AUTOPILOT
                if (pilotTrainOpen_) { drawPilotTrainerOverlay(); break; }
#endif
                drawMenu();
                break;
            case Screen::Setup: {
                const Rectangle v = visibleArea();
                drawCabinSpan(v.x, v.x + v.width);
                DrawRectangle(static_cast<int>(v.x) - 2, static_cast<int>(v.y) - 2, static_cast<int>(v.width) + 4, static_cast<int>(v.height) + 4, Fade(BLACK, 0.36f));
                drawSetup();
                break;
            }
            case Screen::Lobby: {
                const Rectangle v = visibleArea();
                drawCabinSpan(v.x, v.x + v.width);
                DrawRectangle(static_cast<int>(v.x) - 2, static_cast<int>(v.y) - 2, static_cast<int>(v.width) + 4, static_cast<int>(v.height) + 4, Fade(BLACK, 0.36f));
                drawLobby();
                break;
            }
            case Screen::Rules: drawTitleScene(0.78f); drawRules(); break;
            case Screen::Settings:
#ifdef CW_AUTOPILOT
                if (pilotTrainOpen_) { drawPilotTrainerOverlay(); break; }
#endif
                drawTitleScene(0.78f);
                drawSettings();
                break;
            case Screen::Pass: drawPass(); break;
            case Screen::Mulligan: drawMulligan(); break;
            case Screen::Playing: drawBoard();
#ifdef CW_AUTOPILOT
                if (overlay_ == Overlay::None) drawAutopilotChip();
#endif
#ifdef CW_MOBILE_LAYOUT
                if (overlay_ == Overlay::None && mobileLogOpen_) drawMobileLogDrawer();
                if (overlay_ == Overlay::None && mobileChatOpen_) drawMobileChatPopover();
#endif
                drawOverlay();
                break;
            case Screen::Over: drawBoard(); drawOver(); break;
            case Screen::Fatal: drawFatal(); break;
            case Screen::DeckList: drawDeckList(); break;
            case Screen::Gallery: drawGallery(); break;
            case Screen::DeckEditor: drawDeckEditor(); break;
        }
#ifdef CW_MOBILE_LAYOUT
        if (zoomCard_) drawCardZoomModal();
#endif
        if (screen_ != Screen::Playing && screen_ != Screen::Loading && !toast_.empty()) {
            const float toastLife = static_cast<float>(toastUntil_ - GetTime());
            if (toastLife > 0.0f) {
                const float a = std::min(1.0f, toastLife * 3.0f);
                const bool good = toastColor_.g > 200;
                const float w = std::min(720.0f, ui::textWidth(toast_, 15.0f, true) + 42.0f);
                const Rectangle pill{(ui::kVirtualW - w) * 0.5f, 656.0f, w, 34.0f};
                ui::fillRounded(Rectangle{pill.x - 2.0f, pill.y - 2.0f, pill.width + 4.0f, pill.height + 4.0f}, 12.0f, Fade(kInk, 0.92f * a), Fade(kInk, 0.92f * a));
                const Color top = good ? Color{56, 134, 78, 255} : Color{168, 52, 60, 255};
                const Color bot = good ? Color{36, 96, 54, 255} : Color{122, 34, 42, 255};
                ui::fillRounded(pill, 10.0f, Fade(top, 0.96f * a), Fade(bot, 0.96f * a));
                ui::textCentered(ui::fitWithEllipsis(toast_, w - 24.0f, 15.0f, true), pill.x + pill.width * 0.5f, pill.y + 7.5f, 15.0f, Fade(WHITE, a), true);
            }
        }
        if (screenFade_ < 0.995f && anim() && screen_ != Screen::Loading) {
            const Rectangle v = visibleArea();
            DrawRectangle(static_cast<int>(v.x) - 4, static_cast<int>(v.y) - 4, static_cast<int>(v.width) + 8, static_cast<int>(v.height) + 8,
                          Fade(Color{16, 10, 26, 255}, (1.0f - ui::easeOutCubic(screenFade_)) * 0.45f));
        }
        drawFps();
    }

    // ------------------------------------------------------------------ title scene (loading, menu, and behind the other menus)
    // The part of the virtual canvas that is visible (wider/taller than 1280x720 when the window has another aspect).
    static Rectangle visibleArea() {
        const Vector2 o = ui::offset();
        const float k = ui::scale();
        const Vector2 fb = ui::framebufferSize();
        return Rectangle{-o.x / k, -o.y / k, fb.x / k, fb.y / k};
    }

    // Sunset valley (original art, drawn in code): banded pastel sky, flat lilac clouds, a big low sun, rolling green hills with
    // a thin line, and a giant mushroom house on the right. The left part of the sky stays empty for the menu.
    static constexpr Color kInk{46, 22, 70, 255};   // UI outline (logo, buttons, panels)
    static constexpr Color kLine{38, 50, 58, 255};  // thin scenery line
    static constexpr float kMushroomX = 1000;       // world x of the mushroom house (virtual canvas)

    static float hillY(float x, float base, float amp, float freq, int seed) {
        const float s = static_cast<float>(seed);
        return base - amp * (0.55f * std::sin(x * freq + s * 1.7f) + 0.30f * std::sin(x * freq * 2.13f + s * 0.9f) +
                             0.15f * std::sin(x * freq * 4.71f + s * 2.3f));
    }

    // Ellipse sector (raylib has none): a circle sector squashed vertically around its centre.
    static void ellipseSector(Vector2 c, float rx, float ry, float a0, float a1, Color col) {
        rlPushMatrix();
        rlTranslatef(c.x, c.y, 0);
        rlScalef(1.0f, ry / rx, 1.0f);
        DrawCircleSector(Vector2{0, 0}, rx, a0, a1, 64, col);
        rlPopMatrix();
    }

    static void lineEllipse(Vector2 c, float rx, float ry, Color fill, float line = 2.5f) {
        DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y), rx + line, ry + line, kLine);
        DrawEllipse(static_cast<int>(c.x), static_cast<int>(c.y), rx, ry, fill);
    }

    // Flat, stretched cloud: a long base with two or three bumps on top, lighter top edge, thin line.
    static void drawFlatCloud(float cx, float cy, float w) {
        const Color body{170, 152, 214, 255}, light{204, 190, 238, 255};
        const Vector3 bumps[] = {{-0.18f, -0.10f, 0.20f}, {0.10f, -0.16f, 0.24f}, {0.32f, -0.06f, 0.14f}};
        for (const Vector3& b : bumps) DrawEllipse(static_cast<int>(cx + b.x * w), static_cast<int>(cy + b.y * w * 0.5f), b.z * w + 2.5f, b.z * w * 0.5f + 2.5f, kLine);
        DrawEllipse(static_cast<int>(cx), static_cast<int>(cy), w * 0.5f + 2.5f, w * 0.07f + 2.5f, kLine);
        for (const Vector3& b : bumps) DrawEllipse(static_cast<int>(cx + b.x * w), static_cast<int>(cy + b.y * w * 0.5f), b.z * w, b.z * w * 0.5f, body);
        DrawEllipse(static_cast<int>(cx), static_cast<int>(cy), w * 0.5f, w * 0.07f, body);
        for (const Vector3& b : bumps) DrawEllipse(static_cast<int>(cx + b.x * w - 4), static_cast<int>(cy + b.y * w * 0.5f - b.z * w * 0.18f), b.z * w * 0.7f, b.z * w * 0.22f, light);
    }

    // One flat hill layer with a thin line on top.
    static void drawHill(const Rectangle& v, float bottom, float base, float amp, float freq, int seed, float shift, Color body) {
        for (float x = v.x - 3; x < v.x + v.width + 4; x += 3) {
            const float y = hillY(x + shift, base, amp, freq, seed);
            DrawRectangle(static_cast<int>(x), static_cast<int>(y - 2.5f), 4, static_cast<int>(bottom - y + 3), kLine);
            DrawRectangle(static_cast<int>(x), static_cast<int>(y), 4, static_cast<int>(bottom - y), body);
        }
    }

    // Giant mushroom house: cream stem with a door, lit windows and a ladder; spotted cap with a round window, chimney and flag.
    static void drawMushroomHouse(float cx, float groundY, float t) {
        const float stemW = 118, stemH = 170;
        const Rectangle stem{cx - stemW / 2, groundY - stemH, stemW, stemH + 10};
        const Color cream{242, 228, 196, 255}, creamDark{222, 202, 166, 255};
        // stem (slightly wider at the base: extra ellipse at the foot)
        DrawRectangleRounded(Rectangle{stem.x - 2.5f, stem.y - 2.5f, stem.width + 5, stem.height + 5}, 0.35f, 12, kLine);
        lineEllipse(Vector2{cx, groundY + 4}, stemW * 0.62f, 16, creamDark);
        DrawRectangleRounded(stem, 0.35f, 12, cream);
        DrawRectangle(static_cast<int>(stem.x + stemW * 0.62f), static_cast<int>(stem.y + 20), static_cast<int>(stemW * 0.30f), static_cast<int>(stemH - 20), creamDark);
        // door with a round top
        const Rectangle door{cx - 20, groundY - 58, 40, 58};
        DrawCircleV(Vector2{cx, door.y}, 22.5f, kLine);
        DrawRectangle(static_cast<int>(door.x - 2.5f), static_cast<int>(door.y), static_cast<int>(door.width + 5), static_cast<int>(door.height), kLine);
        DrawCircleV(Vector2{cx, door.y}, 20, Color{150, 96, 72, 255});
        DrawRectangleRec(door, Color{150, 96, 72, 255});
        DrawCircleV(Vector2{cx + 11, groundY - 28}, 3, Color{255, 214, 100, 255});
        // two lit windows with cross bars
        for (const Vector2 w : {Vector2{cx - 30, groundY - 118}, Vector2{cx + 26, groundY - 96}}) {
            DrawCircleV(w, 15.5f, kLine);
            DrawCircleV(w, 13, Color{255, 224, 140, 255});
            DrawLineEx(Vector2{w.x - 13, w.y}, Vector2{w.x + 13, w.y}, 2.0f, kLine);
            DrawLineEx(Vector2{w.x, w.y - 13}, Vector2{w.x, w.y + 13}, 2.0f, kLine);
        }
        // ladder leaning on the left of the stem, up to the cap
        const Vector2 lb0{cx - stemW / 2 - 34, groundY + 6}, lb1{cx - stemW / 2 - 12, groundY + 6};
        const Vector2 lt0{cx - stemW / 2 + 2, groundY - stemH - 6}, lt1{cx - stemW / 2 + 22, groundY - stemH - 6};
        for (int i = 1; i < 9; ++i) {
            const float k = static_cast<float>(i) / 9.0f;
            DrawLineEx(Vector2{lb0.x + (lt0.x - lb0.x) * k, lb0.y + (lt0.y - lb0.y) * k}, Vector2{lb1.x + (lt1.x - lb1.x) * k, lb1.y + (lt1.y - lb1.y) * k}, 3.0f,
                       Color{176, 120, 80, 255});
        }
        DrawLineEx(lb0, lt0, 4.5f, kLine);
        DrawLineEx(lb1, lt1, 4.5f, kLine);
        // cap: upper half-ellipse, underside rim, white spots, round attic window
        const Vector2 capC{cx, groundY - stemH + 6};
        const float rx = 158, ry = 118;
        ellipseSector(capC, rx + 2.5f, ry + 2.5f, 180, 360, kLine);
        ellipseSector(capC, rx, ry, 180, 360, Color{228, 96, 106, 255});
        ellipseSector(Vector2{capC.x + 20, capC.y}, rx * 0.86f, ry * 0.80f, 270, 360, Color{206, 78, 92, 255});
        lineEllipse(capC, rx + 4, 16, Color{236, 206, 176, 255});
        for (const Vector3 s : {Vector3{-95, -40, 20}, Vector3{-30, -86, 16}, Vector3{50, -70, 22}, Vector3{110, -30, 14}, Vector3{-128, -12, 10}})
            DrawEllipse(static_cast<int>(capC.x + s.x), static_cast<int>(capC.y + s.y), s.z, s.z * 0.75f, Color{255, 246, 232, 255});
        const Vector2 attic{capC.x - 18, capC.y - 40};
        DrawCircleV(attic, 14.5f, kLine);
        DrawCircleV(attic, 12, Color{255, 224, 140, 255});
        DrawLineEx(Vector2{attic.x - 12, attic.y}, Vector2{attic.x + 12, attic.y}, 2.0f, kLine);
        // chimney pipe with smoke rings rising and fading
        const Vector2 pipe{cx + 96, groundY - stemH - 58};
        DrawRectangle(static_cast<int>(pipe.x - 11), static_cast<int>(pipe.y - 2), 22, 34, kLine);
        DrawRectangle(static_cast<int>(pipe.x - 8.5f), static_cast<int>(pipe.y), 17, 32, Color{120, 128, 140, 255});
        DrawRectangle(static_cast<int>(pipe.x - 14), static_cast<int>(pipe.y - 8), 28, 12, kLine);
        DrawRectangle(static_cast<int>(pipe.x - 11.5f), static_cast<int>(pipe.y - 5.5f), 23, 7, Color{150, 158, 170, 255});
        for (int i = 0; i < 4; ++i) {
            const float life = std::fmod(t * 0.22f + static_cast<float>(i) * 0.25f, 1.0f);
            const Vector2 p{pipe.x + std::sin(life * 5 + static_cast<float>(i)) * 10 + life * 30, pipe.y - 14 - life * 120};
            DrawCircleV(p, 7 + life * 14, Fade(Color{220, 206, 240, 255}, 0.8f * (1.0f - life)));
        }
        // flag on top, waving
        const Vector2 pole{capC.x - 6, capC.y - ry - 2};
        DrawLineEx(pole, Vector2{pole.x, pole.y - 52}, 3.0f, kLine);
        const float flap = std::sin(t * 3.0f) * 5;
        const Vector2 f0{pole.x + 1, pole.y - 52}, f1{pole.x + 1, pole.y - 30}, f2{pole.x + 34, pole.y - 41 + flap};
        DrawTriangle(f0, f1, f2, Color{80, 196, 190, 255});
        DrawTriangle(f0, f2, f1, Color{80, 196, 190, 255});
        DrawLineEx(f0, f2, 2.0f, kLine);
        DrawLineEx(f1, f2, 2.0f, kLine);
        // stepping stones from the door down the hill
        for (int i = 0; i < 5; ++i) {
            const float k = static_cast<float>(i);
            lineEllipse(Vector2{cx - 6 - k * 22 + std::sin(k) * 8, groundY + 26 + k * 16}, 14 - k * 0.5f, 6, Color{200, 196, 186, 255}, 2.0f);
        }
    }

    void drawTitleScene(float dim) {
        const Rectangle v = visibleArea();
        if (IsTextureValid(menuBackground_)) {
            constexpr float kMaxShiftX = 28.0f;
            const float padY = kMaxShiftX * (v.height / std::max(1.0f, v.width));
            const float nx = std::clamp(ui::mouse().x / ui::kVirtualW, 0.0f, 1.0f);
            const float targetX = (0.5f - nx) * (kMaxShiftX * 2.0f);
            const float alpha = 1.0f - std::exp(-8.0f * std::min(GetFrameTime(), 0.05f));
            menuBgOffsetX_ += (targetX - menuBgOffsetX_) * alpha;
            const float tw = static_cast<float>(menuBackground_.width), th = static_cast<float>(menuBackground_.height);
            const float needW = v.width + kMaxShiftX * 2.0f, needH = v.height + padY * 2.0f;
            const float coverScale = std::max(needW / std::max(1.0f, tw), needH / std::max(1.0f, th));
            const float dw = tw * coverScale, dh = th * coverScale;
            const float cx = v.x + v.width * 0.5f + menuBgOffsetX_;
            const float cy = v.y + v.height * 0.5f;
            const Rectangle source{0, 0, tw, th};
            const Rectangle canvas{cx - dw * 0.5f, cy - dh * 0.5f, dw, dh};
            DrawTexturePro(menuBackground_, source, canvas, Vector2{}, 0.0f, WHITE);
            if (dim > 0.0f) {
                DrawRectangle(static_cast<int>(v.x) - 4, static_cast<int>(v.y) - 4, static_cast<int>(v.width) + 8,
                              static_cast<int>(v.height) + 8, Fade(Color{16, 12, 32, 255}, dim));
            }
            return;
        }
        const float t = static_cast<float>(GetTime());
        const Vector2 m = ui::mouse();
        const float px = (m.x / ui::kVirtualW - 0.5f);
        const int vx = static_cast<int>(v.x) - 2, vw = static_cast<int>(v.width) + 4;
        const float top = v.y, bottom = v.y + v.height + 2;

        // fallback banded sunset sky when menu-background.png is unavailable
        const Color bands[] = {Color{236, 120, 132, 255}, Color{244, 146, 140, 255}, Color{250, 174, 148, 255}, Color{254, 202, 156, 255},
                               Color{255, 226, 166, 255}};
        const float edges[] = {-1000, 120, 220, 310, 390};
        for (float x = v.x - 3; x < v.x + v.width + 4; x += 3) {
            for (int b = 0; b < 5; ++b) {
                const float y = b == 0 ? top : edges[b] + 9 * std::sin(x * 0.006f + static_cast<float>(b) * 1.9f + t * 0.05f);
                DrawRectangle(static_cast<int>(x), static_cast<int>(y), 4, static_cast<int>(bottom - y), bands[b]);
            }
        }
        // big low sun behind the hills
        const Vector2 sun{760 - px * 6, 470};
        DrawCircleGradient(static_cast<int>(sun.x), static_cast<int>(sun.y), 260, Fade(Color{255, 240, 180, 255}, 0.45f), Fade(Color{255, 240, 180, 255}, 0.0f));
        DrawCircleV(sun, 112, Color{255, 200, 72, 255});
        DrawCircleV(sun, 100, Color{255, 212, 92, 255});

        // flat clouds drifting slowly; kept small over the menu side so the buttons stay clean
        struct CloudDef { float x, y, w, speed; };
        const CloudDef clouds[] = {{60, 70, 200, 4}, {470, 150, 150, 6}, {820, 60, 240, 3}, {1150, 190, 180, 5}, {300, 300, 120, 7}, {980, 330, 140, 4}};
        const float span = v.width + 500;
        for (const CloudDef& c : clouds) {
            const float x = v.x - 250 + std::fmod(c.x - v.x + 250 + t * c.speed + span * 4, span);
            drawFlatCloud(x - px * 10, c.y, c.w);
        }

        // distant blue-lilac hills, then green layers; the mushroom house stands on the second green layer
        drawHill(v, bottom, 468, 26, 0.0072f, 4, px * 16 + 200, Color{156, 158, 206, 255});
        drawHill(v, bottom, 505, 30, 0.0060f, 9, px * 26 + 700, Color{132, 186, 132, 255});
        const float midShift = px * 40 + 1300;
        drawHill(v, bottom, 560, 30, 0.0052f, 14, midShift, Color{104, 166, 116, 255});
        const float hx = kMushroomX - px * 40;
        drawMushroomHouse(hx, hillY(hx + midShift, 560, 30, 0.0052f, 14) + 18, t);
        const float frontShift = px * 70 + 2400;
        drawHill(v, bottom, 650, 24, 0.0047f, 21, frontShift, Color{84, 146, 104, 255});

        // rocks and grass tufts on the front hill
        for (int i = 0; i < 18; ++i) {
            const float wx = v.x + std::fmod(static_cast<float>(i) * 151.0f + 30, v.width + 40) - 20 - px * 70;
            const float gy = hillY(wx + frontShift, 650, 24, 0.0047f, 21) + 14 + std::fmod(static_cast<float>(i) * 41.0f, 50.0f);
            if (i % 5 == 0) {
                ellipseSector(Vector2{wx, gy + 6}, 18 + 2.5f, 14 + 2.5f, 180, 360, kLine);
                ellipseSector(Vector2{wx, gy + 6}, 18, 14, 180, 360, Color{150, 150, 162, 255});
                ellipseSector(Vector2{wx + 5, gy + 6}, 10, 8, 270, 360, Color{124, 124, 138, 255});
            } else {
                for (int k = -1; k <= 1; ++k)
                    DrawLineEx(Vector2{wx + static_cast<float>(k) * 3, gy + 8}, Vector2{wx + static_cast<float>(k) * 6, gy - 2 + std::fabs(static_cast<float>(k)) * 3}, 2.0f,
                               Color{52, 104, 72, 255});
            }
        }
        if (dim > 0) DrawRectangle(vx, static_cast<int>(top), vw, static_cast<int>(v.height) + 2, Fade(Color{30, 18, 56, 255}, dim));
    }

    // Big bouncy title: thick outline, drop shadow, gradient-like fill (two tones), each letter bobbing a little.
    void drawLogoAt(float cx, float cy, float size) {
        const std::string title = "CARD WARS";
        const float t = static_cast<float>(GetTime());
        const float total = ui::textWidth(title, size, true) + static_cast<float>(title.size() - 1) * size * 0.04f;
        const float startX = cx - total / 2;
        const Color outline{46, 22, 70, 255};
#ifdef CW_MOBILE_LAYOUT
        constexpr int kOutlineSteps = 8;
#else
        constexpr int kOutlineSteps = 12;
#endif
        const float o = std::max(2.0f, size * 0.055f);
        struct GlyphPos { std::string ch; float x, y; };
        std::array<GlyphPos, 16> glyphs{};
        int count = 0;
        float x = startX;
        for (std::size_t i = 0; i < title.size(); ++i) {
            const std::string ch(1, title[i]);
            const float w = ui::textWidth(ch, size, true);
            if (title[i] != ' ' && count < 16) {
                const float bob = std::sin(t * 2.4f + static_cast<float>(i) * 0.7f) * size * 0.035f;
                const float y = cy + bob;
                glyphs[us(count++)] = {ch, x, y};
                ui::text(ch, x + size * 0.07f, y + size * 0.10f, size, Fade(BLACK, 0.45f), true); // shadow
                for (int k = 0; k < kOutlineSteps; ++k) {
                    const float a = static_cast<float>(k) * (2.0f * PI / static_cast<float>(kOutlineSteps));
                    ui::text(ch, x + std::cos(a) * o, y + std::sin(a) * o, size, outline, true);
                }
                ui::text(ch, x, y, size, Color{255, 170, 40, 255}, true);
            }
            x += w + size * 0.04f;
        }
        // Single scissor batch for the lighter top half of the whole title (1 GL flush instead of 9 per-letter flushes).
        BeginScissorMode(static_cast<int>(ui::offset().x + (startX - 8.0f) * ui::scale()),
                         static_cast<int>(ui::offset().y + (cy - size * 0.06f) * ui::scale()),
                         static_cast<int>((total + 16.0f) * ui::scale()),
                         static_cast<int>(size * 0.66f * ui::scale()));
        for (int i = 0; i < count; ++i) {
            ui::text(glyphs[us(i)].ch, glyphs[us(i)].x, glyphs[us(i)].y, size, Color{255, 228, 92, 255}, true);
        }
        EndScissorMode();
    }

    // Rich cartoon panel: soft grounded shadow, thick dark-plum ink outline, vertical twilight-plum gradient, clean top accent cap & clipped inner bevel.
    static void cartoonPanel(Rectangle r, Color accent) {
        const float rad = 16.0f;
        ui::fillRounded(Rectangle{r.x + 2.5f, r.y + 9.0f, r.width, r.height}, rad + 2.0f, Fade(Color{12, 6, 24, 255}, 0.38f), Fade(Color{12, 6, 24, 255}, 0.38f));
        ui::fillRounded(Rectangle{r.x - 3.2f, r.y - 3.2f, r.width + 6.4f, r.height + 6.4f}, rad + 3.2f, kInk, kInk);
        ui::fillRounded(r, rad, Color{54, 39, 72, 248}, Color{33, 23, 47, 252});
        // Subtle warm inner bevel clipped strictly below the top accent cap so it never cuts across the accent bar
        ui::beginClip(Rectangle{r.x, r.y + 8.0f, r.width, r.height - 8.0f});
        const Rectangle inner{r.x + 1.5f, r.y + 1.5f, r.width - 3.0f, r.height - 3.0f};
        const float inRound = std::min(1.0f, (rad - 1.5f) * 2.0f / std::max(1.0f, std::min(inner.width, inner.height)));
        DrawRectangleRoundedLinesEx(inner, inRound, 12, 1.1f, Fade(Color{255, 224, 152, 255}, 0.16f));
        ui::endClip();
        // Top accent cap cleanly clipped to the upper 8px with soft ambient falloff below (no protruding corner line)
        ui::beginClip(Rectangle{r.x, r.y, r.width, 8.0f});
        ui::fillRounded(r, rad, ColorBrightness(accent, 0.14f), ColorBrightness(accent, -0.10f));
        ui::endClip();
        ui::beginClip(Rectangle{r.x, r.y + 8.0f, r.width, 22.0f});
        ui::fillRounded(r, rad, Fade(WHITE, 0.06f), Fade(WHITE, 0.0f));
        ui::endClip();
    }

    // A cartoon ribbon banner with outlined swallow tails, gradient body and crisp lettering.
    void drawRibbon(float cx, float cy, const std::string& label, Color color, float size = 17) {
        const float w = ui::textWidth(label, size, true) + 60, h = size + 18;
        const Rectangle body{cx - w / 2, cy - h / 2, w, h};
        const Color dark = ColorBrightness(color, -0.38f);
        const Color fold = ColorBrightness(color, -0.58f);
        // swallow tails with crisp cartoon outline
        for (const float sgn : {-1.0f, 1.0f}) {
            const float ex = sgn < 0 ? body.x + 2.0f : body.x + body.width - 2.0f;
            const Vector2 a{ex, body.y + 7.0f}, b{ex + sgn * 32.0f, body.y + 7.0f},
                          c{ex + sgn * 20.0f, body.y + 7.0f + h * 0.5f},
                          d{ex + sgn * 32.0f, body.y + 7.0f + h}, e{ex, body.y + 7.0f + h};
            const Vector2 tri1[3] = {a, b, c}, tri2[3] = {a, c, e}, tri3[3] = {e, c, d};
            for (const auto* tri : {tri1, tri2, tri3}) {
                DrawTriangle(tri[0], tri[1], tri[2], dark);
                DrawTriangle(tri[0], tri[2], tri[1], dark);
            }
            // folded shadow crease tucked behind the main ribbon edge
            const Vector2 f0{ex, body.y + h - 2.0f}, f1{ex + sgn * 8.0f, body.y + h - 2.0f}, f2{ex, body.y + 7.0f + h};
            DrawTriangle(f0, f1, f2, fold);
            DrawTriangle(f0, f2, f1, fold);
            // outer cartoon ink outline on tail perimeter
            DrawLineEx(a, b, 2.2f, kInk);
            DrawLineEx(b, c, 2.2f, kInk);
            DrawLineEx(c, d, 2.2f, kInk);
            DrawLineEx(d, e, 2.2f, kInk);
        }
        const float rad = std::clamp(h * 0.24f, 6.0f, 11.0f);
        ui::fillRounded(Rectangle{body.x + 1.0f, body.y + 4.5f, body.width, body.height}, rad + 1.0f, Fade(Color{16, 8, 28, 255}, 0.36f), Fade(Color{16, 8, 28, 255}, 0.36f));
        ui::fillRounded(Rectangle{body.x - 2.4f, body.y - 2.4f, body.width + 4.8f, body.height + 4.8f}, rad + 2.4f, kInk, kInk);
        ui::fillRounded(body, rad, ColorBrightness(color, 0.10f), ColorBrightness(color, -0.10f));
        ui::fillRounded(Rectangle{body.x + 3.0f, body.y + 2.5f, body.width - 6.0f, body.height * 0.38f}, std::max(2.0f, rad - 2.5f), Fade(WHITE, 0.24f), Fade(WHITE, 0.02f));
        const float ty = body.y + (h - size * 1.24f) * 0.5f;
        ui::textCentered(label, cx + 1.0f, ty + 1.4f, size, Fade(kInk, 0.52f), true);
        ui::textCentered(label, cx, ty, size, WHITE, true);
    }

    enum class MenuIcon { Cards, Players, Online, Rules, Settings, Exit, Gallery, DeckEditor };
    enum class MenuButtonStyle { Primary, Mode, Utility };

    static void drawMenuIcon(MenuIcon icon, Vector2 center, Color ink) {
        const float x = center.x, y = center.y;
        switch (icon) {
            case MenuIcon::Cards:
                DrawLineEx({x - 9, y + 6}, {x - 12, y - 6}, 1.8f, ink);
                DrawLineEx({x - 12, y - 6}, {x - 6, y - 8}, 1.8f, ink);
                DrawRectangleRoundedLinesEx({x - 5, y - 9, 13, 18}, 0.30f, 8, 1.6f, ink);
                DrawPoly({x + 1.5f, y}, 4, 3.6f, 0, ink);
                break;
            case MenuIcon::Players:
                for (const float dx : {-6.0f, 6.0f}) {
                    DrawCircleV({x + dx, y - 4}, 3.5f, ink);
                    DrawRing({x + dx, y + 7}, 3.5f, 5.8f, 180, 360, 12, ink);
                }
                break;
            case MenuIcon::Online:
                DrawRing({x, y + 7}, 13, 15, 225, 315, 16, ink);
                DrawRing({x, y + 7}, 8, 10, 225, 315, 12, ink);
                DrawCircleV({x, y + 5}, 2.4f, ink);
                break;
            case MenuIcon::Rules:
                DrawRectangleRoundedLinesEx({x - 6, y - 8, 12, 16}, 0.25f, 8, 1.3f, ink);
                DrawLineEx({x - 3, y - 2}, {x + 3, y - 2}, 1.3f, ink);
                DrawLineEx({x - 3, y + 2}, {x + 2, y + 2}, 1.3f, ink);
                break;
            case MenuIcon::Settings:
                ui::gearIcon(x, y, 17.0f, ink);
                break;
            case MenuIcon::Exit: {
                const Vector2 door[] = {{x + 1, y - 7}, {x - 7, y - 7}, {x - 7, y + 7}, {x + 1, y + 7}};
                DrawLineStrip(door, 4, ink);
                DrawLineEx({x - 2, y}, {x + 8, y}, 1.6f, ink);
                DrawLineEx({x + 4, y - 4}, {x + 8, y}, 1.6f, ink);
                DrawLineEx({x + 8, y}, {x + 4, y + 4}, 1.6f, ink);
                break;
            }
            case MenuIcon::Gallery:
                for (int r = 0; r < 2; ++r) {
                    for (int c = 0; c < 2; ++c) {
                        DrawRectangleRoundedLinesEx({x - 8.0f + c * 9.0f, y - 8.0f + r * 9.0f, 7.0f, 7.0f}, 0.28f, 6, 1.4f, ink);
                    }
                }
                break;
            case MenuIcon::DeckEditor:
                DrawRectangleRoundedLinesEx({x - 8, y - 8, 11, 15}, 0.25f, 6, 1.5f, ink);
                DrawLineEx({x + 5, y - 4}, {x + 5, y + 4}, 1.8f, ink);
                DrawLineEx({x + 1, y}, {x + 9, y}, 1.8f, ink);
                break;
        }
    }

    bool menuButton(Rectangle r, const std::string& label, MenuIcon icon, Color accent, MenuButtonStyle style) {
        const bool primary = style == MenuButtonStyle::Primary;
        const bool utility = style == MenuButtonStyle::Utility;
        const bool hover = ui::mouseIn(r);
        const bool down = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        const float dt = std::clamp(GetFrameTime(), 0.001f, 0.05f);
        auto stepAnim = [&](std::unordered_map<std::string, float>& m, float target, float speed) {
            float& v = m[label];
            if (!anim()) { v = target; return v; }
            v += (target - v) * std::min(1.0f, dt * speed);
            if (std::fabs(target - v) < 0.003f) v = target;
            return v;
        };
        const float ht = stepAnim(menuBtnHover_, hover ? 1.0f : 0.0f, 18.0f);
        const float pt = stepAnim(menuBtnPress_, down ? 1.0f : 0.0f, 26.0f);

        const float rad = utility ? 13.0f : 16.0f;
        const float lipH = (utility ? 2.6f : 3.4f) * (1.0f - pt * 0.78f);
        const float lift = -2.0f * ht + 2.6f * pt;
        const Rectangle face{r.x, r.y + lift, r.width, r.height};
        const Vector2 center = centerOf(face);

        const Color darkInk{38, 20, 52, 255};
        const Color ink = primary ? Color{44, 24, 16, 255} : Color{255, 247, 234, 255};
        Color top = primary ? Color{255, 228, 126, 255} : Color{72, 52, 98, 246};
        Color bot = primary ? Color{242, 174, 52, 255}  : Color{44, 30, 62, 252};
        Color lip = primary ? Color{186, 112, 22, 255}  : Color{26, 17, 40, 255};
        if (ht > 0.005f) {
            top = ColorBrightness(top, 0.14f * ht);
            bot = ColorBrightness(bot, 0.10f * ht);
        }
        if (pt > 0.005f) {
            top = ColorBrightness(top, -0.09f * pt);
            bot = ColorBrightness(bot, -0.07f * pt);
        }

        // Grounded soft shadow
        const float shY = 5.5f + 2.0f * ht - 2.6f * pt;
        ui::fillRounded(Rectangle{r.x + 1.5f, r.y + shY, r.width, r.height}, rad + 1.5f,
                        Fade(Color{14, 6, 26, 255}, 0.38f + 0.10f * ht), Fade(Color{14, 6, 26, 255}, 0.38f + 0.10f * ht));
        // Thick cartoon ink outer border wrapping face + 3D bottom lip
        constexpr float stroke = 2.2f;
        ui::fillRounded(Rectangle{face.x - stroke, face.y - stroke, face.width + stroke * 2.0f, face.height + lipH + stroke * 2.0f},
                        rad + stroke, darkInk, darkInk);
        // 3D lower thickness lip
        if (lipH > 0.3f) ui::fillRounded(Rectangle{face.x, face.y + lipH, face.width, face.height}, rad, lip, lip);
        // Main gradient body
        ui::fillRounded(face, rad, top, bot);
        // Subtle specular top gloss
        ui::fillRounded(Rectangle{face.x + 3.0f, face.y + 2.0f, face.width - 6.0f, face.height * 0.38f}, std::max(3.0f, rad - 2.5f),
                        Fade(WHITE, (primary ? 0.30f : 0.12f) + 0.08f * ht), Fade(WHITE, 0.01f));
        // Clean inner accent rim (brightens smoothly on hover, stays strictly inside face)
        const Rectangle innerRim{face.x + 1.4f, face.y + 1.4f, face.width - 2.8f, face.height - 2.8f};
        const float rimRound = std::min(1.0f, (rad - 1.4f) * 2.0f / std::max(1.0f, std::min(innerRim.width, innerRim.height)));
        const Color rimCol = primary ? Fade(Color{255, 248, 210, 255}, 0.38f + 0.45f * ht) : Fade(accent, 0.34f + 0.56f * ht);
        DrawRectangleRoundedLinesEx(innerRim, rimRound, 10, 1.4f + 0.4f * ht, rimCol);

#ifdef CW_MOBILE_LAYOUT
        const float size = utility ? 22.5f : 29.0f;
#else
        const float size = utility ? 15.5f : 22.0f;
#endif
        const float labelX = utility ? center.x + (24.0f - ui::textWidth(label, size, true)) / 2 : face.x + 62;
        const Vector2 iconCenter{utility ? labelX - 16.0f : face.x + 30, center.y};
        if (!utility) {
            const Rectangle badge{iconCenter.x - 18, center.y - 18, 36, 36};
            const Color tileTop = primary ? Fade(Color{110, 56, 12, 255}, 0.16f) : Fade(accent, 0.22f + 0.10f * ht);
            const Color tileBot = primary ? Fade(Color{70, 34, 8, 255}, 0.10f)  : Fade(accent, 0.10f + 0.06f * ht);
            ui::fillRounded(badge, 10.0f, tileTop, tileBot);
            DrawRectangleRoundedLinesEx(badge, 0.52f, 8, 1.1f, primary ? Fade(Color{110, 56, 12, 255}, 0.24f) : Fade(accent, 0.42f + 0.32f * ht));
            const float arrowX = face.x + face.width - (24.0f - 4.0f * ht);
            const Color arrow = Fade(primary ? ink : accent, 0.70f + 0.30f * ht);
            DrawLineEx({arrowX - 3.5f, center.y - 5.5f}, {arrowX + 2.5f, center.y}, 2.2f, arrow);
            DrawLineEx({arrowX + 2.5f, center.y}, {arrowX - 3.5f, center.y + 5.5f}, 2.2f, arrow);
        }
        drawMenuIcon(icon, iconCenter, primary ? ink : accent);
        const float ty = center.y - size * 0.62f;
        if (!primary) ui::text(label, labelX + 0.8f, ty + 1.2f, size, Fade(darkInk, 0.55f), true);
        ui::text(label, labelX, ty, size, ink, true);
        if (hover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            audio_.play(ui::Sfx::Click);
            return true;
        }
        return false;
    }

    // Cards of the catalog fanned on each side of the menu, swaying gently.
    void drawMenuCards() {
        const float t = static_cast<float>(GetTime());
        const int n = std::min<int>(6, static_cast<int>(menuCards_.size()));
        for (int i = 0; i < n; ++i) {
            const bool left = i < n / 2;
            const int k = left ? i : i - n / 2;
            const float base = left ? -24.0f + static_cast<float>(k) * 13.0f : 24.0f - static_cast<float>(k) * 13.0f;
            const float sway = std::sin(t * 0.9f + static_cast<float>(i)) * 2.5f;
            const float cx = left ? 190 + static_cast<float>(k) * 58 : ui::kVirtualW - 190 - static_cast<float>(k) * 58;
            const float cy = 470 - (k == 1 ? 26.0f : 0.0f) + std::sin(t * 1.3f + static_cast<float>(i)) * 4;
            const float w = 150, h = 210;
            const float rot = base + sway;
            ui::CardView v;
            v.card = menuCards_[us(i)].card;
            v.rotationDeg = rot;
            v.shadow = true;
            ui::drawCard(*images_, v, Rectangle{cx - w / 2, cy - h / 2, w, h}, ui::CardStyle::Mini);
        }
    }

    float drawMenuHeading() {
        const bool hasArtwork = IsTextureValid(menuBackground_);
        drawTitleScene(0.0f);
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float x = hasArtwork ? (vp.safeL + vp.safeW * 0.67f) : (vp.safeL + vp.safeW * 0.50f);
        drawLogoAt(x, 12, 112);
        return x;
#else
        const float x = hasArtwork ? 852.0f : 340.0f;
        drawLogoAt(x, 54, 92);
        return x;
#endif
    }

    void drawLoading() {
        const float x = drawMenuHeading();
        const float time = static_cast<float>(GetTime());

        constexpr Color gold{249, 207, 120, 255};
        constexpr Color cream{255, 246, 229, 255};
        constexpr Color plum{40, 28, 52, 255};
        const Rectangle card{x - 190, 224, 380, 102};
        DrawRectangleRounded({card.x + 1, card.y + 6, card.width, card.height}, 0.28f, 10, Fade(kInk, 0.42f));
        DrawRectangleRounded(card, 0.28f, 10, plum);
        DrawRectangleRoundedLinesEx(card, 0.28f, 10, 1.4f, Fade(gold, 0.66f));

        const Vector2 icon{card.x + 41, card.y + 33};
        DrawRectangleRounded({icon.x - 18, icon.y - 18, 36, 36}, 0.48f, 8, Fade(gold, 0.15f));
        drawMenuIcon(MenuIcon::Cards, icon, gold);
        ui::text("Carregando as cartas", card.x + 70, card.y + 19, 22, cream, true);

        // The catalog has no measured percentage. Keep the entire moving segment inside the track.
        const Rectangle track{card.x + 23, card.y + 70, card.width - 46, 9};
        constexpr float segment = 74.0f;
        const float travel = (1.0f - std::cos(time * 2.8f)) * 0.5f;
        DrawRectangleRounded(track, 1.0f, 8, Color{74, 55, 82, 255});
        const float position = track.x + (track.width - segment) * travel;
        DrawRectangleRounded({position, track.y, segment, track.height}, 1.0f, 8, gold);

        static const char* const tips[] = {
            "Cada deck tem 40 cartas e 4 terrenos.",
            "Na luta, as criaturas causam dano ao mesmo tempo.",
            "Cada deck tem um Herói com habilidade própria.",
            "O custo indica quantos terrenos do tipo são exigidos.",
        };
        const Rectangle note{card.x, card.y + card.height + 13, card.width, 36};
        DrawRectangleRounded(note, 0.42f, 8, Fade(plum, 0.91f));
        const std::string tip = tips[static_cast<int>(time / 4.0f) % 4];
        ui::textCentered(ui::fitWithEllipsis(tip, note.width - 26, 13.5f), x, note.y + 9, 13.5f, cream);
    }

    void drawFatal() {
        const auto& p = ui::pal();
        ui::textCentered("Algo deu errado", ui::kVirtualW / 2, 170, 40, p.danger, true);
        ui::panel(Rectangle{240, 250, 800, 240}, p.panel);
        ui::wrapped(fatalMessage_, 270, 275, 740, 18, p.text, 9);
        if (catalog_ && ui::button({420, 540, 200, 46}, "Menu principal", true, ui::ButtonStyle::Primary)) {
            game_.reset();
            mode_ = Mode::Bot;
            screen_ = Screen::Menu;
        }
        if (ui::button({catalog_ ? 660.0f : 540.0f, 540, 200, 46}, "Sair", true, ui::ButtonStyle::Secondary)) quit_ = true;
    }

    void drawMenu() {
        const float colX = drawMenuHeading();
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        drawRibbon(colX, 146, "Duelo de cartas em terras mágicas", Color{240, 96, 150, 255}, 23.0f);
        const float bw = std::clamp(vp.safeW * 0.48f, 520.0f, 620.0f);
        const float x = std::clamp(colX - bw * 0.5f, vp.safeL + 16.0f, vp.safeR - bw - 16.0f);
        const float y0 = 186.0f, btnH = 74.0f, gap = 12.0f, row2H = 66.0f, row3H = 64.0f;
#else
        drawRibbon(colX, 188, "Duelo de cartas em terras mágicas", Color{240, 96, 150, 255}, 17);
        const float bw = 380, x = colX - bw / 2;
        const float y0 = 228.0f, btnH = 56.0f, gap = 10.0f, row2H = 46.0f, row3H = 44.0f;
#endif
        using Style = MenuButtonStyle;
        constexpr Color gold{249, 207, 120, 255};
        constexpr Color blue{157, 210, 250, 255};
        constexpr Color lavender{204, 178, 246, 255};
        constexpr Color mint{148, 228, 186, 255};
        constexpr Color amber{252, 194, 126, 255};
        constexpr Color neutral{223, 206, 187, 255};
        constexpr Color coral{250, 170, 172, 255};
        if (menuButton({x, y0, bw, btnH}, "Jogar contra o Bot", MenuIcon::Cards, gold, Style::Primary)) {
            mode_ = Mode::Bot;
            gotoSetup();
        }
        if (menuButton({x, y0 + (btnH + gap), bw, btnH}, "Dois jogadores", MenuIcon::Players, blue, Style::Mode)) {
            mode_ = Mode::HotSeat;
            gotoSetup();
        }
        if (menuButton({x, y0 + 2.0f * (btnH + gap), bw, btnH}, "Jogar online", MenuIcon::Online, lavender, Style::Mode)) gotoLobby();
        const float yRow2 = y0 + 3.0f * (btnH + gap) + 2.0f;
        const float hw = (bw - 12) / 2;
        if (menuButton({x, yRow2, hw, row2H}, "Galeria", MenuIcon::Gallery, mint, Style::Utility)) openGallery();
        if (menuButton({x + hw + 12, yRow2, hw, row2H}, "Editor de Decks", MenuIcon::DeckEditor, amber, Style::Utility)) openDeckEditor(Screen::Menu, "");
        const float yRow3 = yRow2 + row2H + 12.0f;
        const float sw = (bw - 24) / 3;
        if (menuButton({x, yRow3, sw, row3H}, "Regras", MenuIcon::Rules, neutral, Style::Utility)) {
            scrollY_ = 0;
            rulesReturn_ = Screen::Menu;
            screen_ = Screen::Rules;
        }
        if (menuButton({x + sw + 12, yRow3, sw, row3H}, "Ajustes", MenuIcon::Settings, neutral, Style::Utility)) openSettings(Screen::Menu);
        if (menuButton({x + 2 * (sw + 12), yRow3, sw, row3H}, "Sair", MenuIcon::Exit, coral, Style::Utility)) quit_ = true;

#ifdef CW_MOBILE_LAYOUT
        const float footCx = vp.safeL + vp.safeW * 0.5f;
        const float footR = vp.safeR - 14.0f;
        ui::textCentered("Cartas e imagens: CarddWeb / Cryptozoic Entertainment, Cartoon Network Studios, Capitão Cajazeiras.", footCx + 1, 691, 13.5f, Fade(BLACK, 0.55f));
        ui::textCentered("Cartas e imagens: CarddWeb / Cryptozoic Entertainment, Cartoon Network Studios, Capitão Cajazeiras.", footCx, 690, 13.5f, Fade(WHITE, 0.84f));
        ui::textRight(kVersion, footR + 1, 693, 14.5f, Fade(BLACK, 0.55f));
        ui::textRight(kVersion, footR, 692, 14.5f, Fade(WHITE, 0.84f));
#else
        ui::textCentered("Cartas e imagens: CarddWeb / Cryptozoic Entertainment, Cartoon Network Studios, Capitão Cajazeiras.", ui::kVirtualW / 2 + 1, 693, 12, Fade(BLACK, 0.55f));
        ui::textCentered("Cartas e imagens: CarddWeb / Cryptozoic Entertainment, Cartoon Network Studios, Capitão Cajazeiras.", ui::kVirtualW / 2, 692, 12, Fade(WHITE, 0.80f));
        ui::textRight(kVersion, ui::kVirtualW - 13, 697, 13, Fade(BLACK, 0.55f));
        ui::textRight(kVersion, ui::kVirtualW - 14, 696, 13, Fade(WHITE, 0.80f));
#endif
#ifdef CW_AUTOPILOT
        if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) &&
            CheckCollisionPointRec(ui::mouse(), Rectangle{ui::kVirtualW - 140, 684, 136, 34})) {
            const double now = GetTime();
            if (now - versionClickTime_ > 1.5) versionClicks_ = 0;
            versionClickTime_ = now;
            if (++versionClicks_ >= 3) {
                versionClicks_ = 0;
                pilotTrainOpen_ = true;
                pilotResetConfirm_ = false;
            }
        }
#endif
    }

    void gotoSetup() {
        chosen_ = {-1, -1};
        viewDeck_ = {-1, -1};
        deckPage_ = {0, 0};
        deckTab_ = {0, 0};
        laneSwapPick_ = {-1, -1};
        chosen_[0] = preferredDeck();
        if (chosen_[0] >= 0) {
            laneOrder_[0] = decks_[us(chosen_[0])].landscapes;
            viewDeck_[0] = chosen_[0];
        }
        botRandom_ = true;
        names_[0].focused = names_[1].focused = false;
        if (vsBot() && names_[0].value == "Jogador 1") names_[0].value = "Você";
        if (!vsBot() && names_[0].value == "Você") names_[0].value = "Jogador 1";
        screen_ = Screen::Setup;
    }

    void drawCheck(Rectangle r) {
        const auto& p = ui::pal();
        DrawCircle(static_cast<int>(r.x + r.width - 15), static_cast<int>(r.y + 15), 11, p.gold);
        DrawLineEx(Vector2{r.x + r.width - 21, r.y + 15}, Vector2{r.x + r.width - 16, r.y + 20}, 2.5f, Color{30, 22, 4, 255});
        DrawLineEx(Vector2{r.x + r.width - 16, r.y + 20}, Vector2{r.x + r.width - 9, r.y + 10}, 2.5f, Color{30, 22, 4, 255});
    }

    void drawSetupColumn(int idx, Rectangle box, const std::string& title, bool isBotColumn) {
        const auto& p = ui::pal();
        const std::size_t ui_ = us(idx);
        cartoonPanel(box, Color{255, 170, 40, 255});
#ifdef CW_MOBILE_LAYOUT
        ui::text(title, box.x + 20, box.y + 10, 26, p.gold, true);
        const float fieldY = box.y + 44.0f, fieldH = 42.0f;
        const float labelY = box.y + 94.0f, tabsY = box.y + 132.0f;
        constexpr float tabH = 42.0f, tabFs = 17.5f, tileH = 102.0f, tileGap = 10.0f, pagerBtnW = 68.0f, pagerBtnH = 42.0f;
        constexpr int kPerPage = 4, kRowsPerPage = 2;
#else
        ui::text(title, box.x + 22, box.y + 14, 22, p.gold, true);
        const float fieldY = box.y + 44.0f, fieldH = 34.0f;
        const float labelY = box.y + 87.0f, tabsY = box.y + 116.0f;
        constexpr float tabH = 25.0f, tabFs = 12.5f, tileH = 58.0f, tileGap = 8.0f, pagerBtnW = 34.0f, pagerBtnH = 24.0f;
        constexpr int kPerPage = 6, kRowsPerPage = 3;
#endif

        if (!isBotColumn) {
            const Rectangle field{box.x + 20, fieldY, box.width - 40, fieldH};
            TextField& f = names_[ui_];
            const bool hover = ui::mouseIn(field);
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                f.focused = hover;
                if (hover) {
                    names_[us(1 - idx)].focused = false;
#ifdef __ANDROID__
                    cw::android::promptTextInput(idx == 0 ? kFieldName0 : kFieldName1,
                                                 idx == 0 ? "Seu nome" : "Nome do Jogador 2", f.value, false, static_cast<int>(kMaxNameLength));
#endif
                }
            }
            ui::fillRounded(Rectangle{field.x - 1.5f, field.y - 1.5f, field.width + 3.0f, field.height + 3.0f}, 11.5f,
                            f.focused ? p.gold : (hover ? p.line : kInk), f.focused ? p.gold : (hover ? p.line : kInk));
            ui::fillRounded(field, 10.0f, Color{24, 17, 36, 255}, Color{34, 24, 50, 255});
            const bool caret = f.focused && (static_cast<int>(GetTime() * 2) % 2 == 0);
#ifdef CW_MOBILE_LAYOUT
            ui::text("Nome:", field.x + 12, field.y + 9, 20.0f, p.muted);
            ui::text(f.value + (caret ? "|" : ""), field.x + 82, field.y + 8, 21.5f, p.text, true);
#else
            ui::text("Nome:", field.x + 12, field.y + 7, 16.5f, p.muted);
            ui::text(f.value + (caret ? "|" : ""), field.x + 68, field.y + 6, 18.5f, p.text, true);
#endif
        } else {
#ifdef CW_MOBILE_LAYOUT
            ui::text("Dificuldade:", box.x + 20, fieldY + 10, 19.5f, p.muted, true);
            const float chipW = (box.width - 40 - 134 - 12.0f) / 3.0f;
            for (int level = 0; level < 3; ++level) {
                const Rectangle chip{box.x + 20 + 134 + static_cast<float>(level) * (chipW + 6), fieldY, chipW, fieldH};
                const bool on = settings_.botDifficulty == level;
                if (ui::button(chip, botLevelLabel(botLevelFromInt(level)), true, on ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 18.0f, false)) {
                    settings_.botDifficulty = level;
                    if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
                }
            }
#else
            ui::text("Dificuldade:", box.x + 22, box.y + 52, 16, p.muted, true);
            const float chipW = (box.width - 44 - 118 - 8.0f) / 3.0f;
            for (int level = 0; level < 3; ++level) {
                const Rectangle chip{box.x + 22 + 118 + static_cast<float>(level) * (chipW + 4), box.y + 45, chipW, 30};
                const bool on = settings_.botDifficulty == level;
                if (ui::button(chip, botLevelLabel(botLevelFromInt(level)), true, on ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 14.5f, false)) {
                    settings_.botDifficulty = level;
                    if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
                }
                if (ui::mouseIn(chip)) ui::tooltip(botLevelHint(botLevelFromInt(level)), ui::mouse());
            }
#endif
        }

        const bool isOnlineLobby = screen_ == Screen::Lobby;
        auto deckAllowed = [&](const DeckOption& d) { return isOnlineLobby ? d.onlineSelectable() : d.selectable(); };
        const bool randomBot = isBotColumn && botRandom_;
        auto pick = [&](int deckIndex) {
            chosen_[ui_] = deckIndex;
            laneOrder_[ui_] = decks_[us(deckIndex)].landscapes;
            laneSwapPick_[ui_] = -1;
            if (isBotColumn) botRandom_ = false;
        };

#ifdef CW_MOBILE_LAYOUT
        ui::text("Escolha o deck:", box.x + 20, labelY + 5, 19.0f, p.muted, true);
        if (isBotColumn) {
            const WinRecord br = playerStats_.byBotDifficulty[us(std::clamp(settings_.botDifficulty, 0, 2))];
            if (br.total() > 0) {
                const std::string recTxt = std::to_string(br.wins) + "V · " + std::to_string(br.losses) + "D (" + std::to_string(br.winPct()) + "%)";
                ui::text(recTxt, box.x + 174, labelY + 6, 16.5f, p.gold, true);
            }
            const Rectangle rnd{box.x + box.width - 168, labelY, 148, 32};
            if (ui::button(rnd, "Aleatório", true, botRandom_ ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 16.5f, false)) botRandom_ = true;
        } else if (!isOnlineLobby) {
            const Rectangle edBtn{box.x + box.width - 168, labelY, 148, 32};
            if (ui::button(edBtn, "+ Novo deck", true, ui::ButtonStyle::Secondary, 16.0f, false)) openDeckEditor(Screen::Setup, "");
        }
#else
        ui::text("Escolha o deck:", box.x + 22, labelY, 15, p.muted, true);
        if (isBotColumn) {
            const WinRecord br = playerStats_.byBotDifficulty[us(std::clamp(settings_.botDifficulty, 0, 2))];
            if (br.total() > 0) {
                const std::string recTxt = std::to_string(br.wins) + "V · " + std::to_string(br.losses) + "D (" + std::to_string(br.winPct()) + "%)";
                ui::text(recTxt, box.x + 150, box.y + 88, 13.0f, p.gold, true);
            }
            const Rectangle rnd{box.x + box.width - 144, box.y + 83, 122, 24};
            if (ui::button(rnd, "Aleatório", true, botRandom_ ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 13.5f, false)) botRandom_ = true;
        } else if (!isOnlineLobby) {
            const Rectangle edBtn{box.x + box.width - 134, box.y + 83, 112, 24};
            if (ui::button(edBtn, "+ Novo deck", true, ui::ButtonStyle::Secondary, 12.5f, false)) openDeckEditor(Screen::Setup, "");
        }
#endif
        if (decks_.empty()) {
            ui::wrapped(deckLoadNote_.empty() ? "Nenhum deck carregado (data/decks.json)." : deckLoadNote_, box.x + 22, box.y + 140, box.width - 44, 16, p.warning, 4);
            return;
        }

        // ----- collection tabs: all, then one per collection with at least one playable deck
        std::vector<int> activeCols;
        for (int ci = 0; ci < static_cast<int>(collections_.size()); ++ci) {
            const std::string& cid = collections_[us(ci)].id;
            const bool any = std::any_of(decks_.begin(), decks_.end(), [&](const DeckOption& d) { return deckAllowed(d) && d.def.collection == cid; });
            if (any) activeCols.push_back(ci);
        }
        const int tabCount = 1 + static_cast<int>(activeCols.size());
        deckTab_[ui_] = std::clamp(deckTab_[ui_], 0, tabCount - 1);
        const float tabW = (box.width - 40 - 4.0f * static_cast<float>(tabCount - 1)) / static_cast<float>(tabCount);
        for (int tab = 0; tab < tabCount; ++tab) {
            const std::string label = tab == 0 ? "Todos" : shortCollectionName(collections_[us(activeCols[us(tab - 1)])].id);
            const Rectangle r{box.x + 20 + static_cast<float>(tab) * (tabW + 4), tabsY, tabW, tabH};
            if (ui::button(r, label, true, deckTab_[ui_] == tab ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, tabFs)) {
                deckTab_[ui_] = tab;
                deckPage_[ui_] = 0;
            }
            if (tab > 0 && ui::mouseIn(r)) {
                const auto& col = collections_[us(activeCols[us(tab - 1)])];
                ui::tooltip(col.title + ": " + col.subtitle, ui::mouse());
            }
        }

        // ----- playable decks of the tab (2x2 large tiles on Android, 2x3 on desktop)
        std::vector<int> shown;
        for (int k = 0; k < static_cast<int>(decks_.size()); ++k) {
            if (!deckAllowed(decks_[us(k)])) continue;
            if (deckTab_[ui_] == 0 || decks_[us(k)].def.collection == collections_[us(activeCols[us(deckTab_[ui_] - 1)])].id) shown.push_back(k);
        }
        const int pages = std::max(1, (static_cast<int>(shown.size()) + kPerPage - 1) / kPerPage);
        deckPage_[ui_] = std::clamp(deckPage_[ui_], 0, pages - 1);
        const float tw = (box.width - 40 - 10) / 2, th = tileH, gap = tileGap;
        const float listY = tabsY + tabH + 8.0f;
        const Rectangle listRect{box.x + 20, listY, box.width - 40, kRowsPerPage * (th + gap)};
        if (ui::mouseIn(listRect) && screen_ != Screen::DeckList) {
            const float wheel = GetMouseWheelMove();
            if (wheel < 0 && deckPage_[ui_] < pages - 1) ++deckPage_[ui_];
            else if (wheel > 0 && deckPage_[ui_] > 0) --deckPage_[ui_];
        }
        for (int i = 0; i < kPerPage; ++i) {
            const int at = deckPage_[ui_] * kPerPage + i;
            if (at >= static_cast<int>(shown.size())) break;
            const int k = shown[us(at)];
            const Rectangle r{box.x + 20 + static_cast<float>(i % 2) * (tw + 10), listY + static_cast<float>(i / 2) * (th + gap), tw, th};
            bool clicked = false;
            drawDeckTile(r, &decks_[us(k)], !randomBot && chosen_[ui_] == k, viewDeck_[ui_] == k, clicked);
            if (clicked) {
                viewDeck_[ui_] = k;
                if (decks_[us(k)].selectable()) pick(k);
            }
        }
        const float pagerY = listY + kRowsPerPage * (th + gap) + 2;
        if (ui::button({box.x + 20, pagerY, pagerBtnW, pagerBtnH}, "<", deckPage_[ui_] > 0, ui::ButtonStyle::Secondary, tabFs + 3.0f)) --deckPage_[ui_];
        if (ui::button({box.x + 28 + pagerBtnW, pagerY, pagerBtnW, pagerBtnH}, ">", deckPage_[ui_] < pages - 1, ui::ButtonStyle::Secondary, tabFs + 3.0f)) ++deckPage_[ui_];
        ui::text("Página " + std::to_string(deckPage_[ui_] + 1) + " / " + std::to_string(pages) + "  •  " + std::to_string(shown.size()) + " baralho(s)",
                 box.x + 38 + pagerBtnW * 2.0f, pagerY + (pagerBtnH - (tabFs + 2.0f) * 1.15f) * 0.5f, tabFs + 1.5f, p.muted, true);

        // ----- details of the inspected deck (divider stays cleanly below the 3D pager buttons & their shadow)
        const float divY = pagerY + pagerBtnH + 8.0f;
        const float iy = divY + 6.0f;
        DrawLineEx(Vector2{box.x + 20, divY}, Vector2{box.x + box.width - 20, divY}, 1.2f, Fade(p.line, 0.45f));
        if (randomBot && viewDeck_[ui_] < 0) {
            ui::text("O bot vai sortear um deck diferente do seu.", box.x + 20, iy + 6, tabFs + 1.5f, p.muted);
            return;
        }
        if (viewDeck_[ui_] < 0 || viewDeck_[ui_] >= static_cast<int>(decks_.size())) {
            ui::text("Escolha um deck acima.", box.x + 20, iy + 6, tabFs + 1.5f, p.muted);
            return;
        }
        drawDeckDetails(idx, Rectangle{box.x + 20, iy, box.width - 40, box.y + box.height - iy - 6});
    }

    static std::string shortCollectionName(const std::string& id) {
        if (id == "cp-original") return "Originais";
        if (id == "line-2025") return "2025";
        if (id == "doubles") return "Duplas";
        if (id == "campaign-2026") return "2026";
        if (id == "custom") return "Meus Decks";
        return "Outros";
    }

    static std::string shortLandscapeName(LandscapeType t) {
        switch (t) {
            case LandscapeType::BluePlains: return "Plan. Azuis";
            case LandscapeType::Cornfield: return "Milharal";
            case LandscapeType::UselessSwamp: return "Pântano";
            case LandscapeType::SandyLands: return "Arenosas";
            case LandscapeType::NiceLands: return "T. Gentis";
            case LandscapeType::IcyLands: return "Geladas";
            case LandscapeType::LavaFlats: return "Lava";
            case LandscapeType::Rainbow: return "Arco-Íris";
        }
        return "?";
    }

    static std::string friendlyProductName(const std::string& raw) {
        if (raw == "Collector's Pack: BMO vs. Lady Rainicorn") return "BMO vs. Lady Íris";
        if (raw == "Collector's Pack: Finn vs. Jake") return "Finn vs. Jake";
        if (raw == "Collector's Pack: Fionna vs. Cake") return "Fionna vs. Cake";
        if (raw == "Collector's Pack: Flame Princess vs. Fern") return "Princesa de Fogo vs. Fern";
        if (raw == "Collector's Pack: Ice King vs. Marceline") return "Rei Gelado vs. Marceline";
        if (raw == "Collector's Pack: Lemongrab vs. Gunter") return "Lemongrab vs. Gunter";
        if (raw == "Collector's Pack: Peppermint Butler vs. Magic Man") return "Mordomo Menta vs. Magic Man";
        if (raw == "Collector's Pack: Princess Bubblegum vs. Lumpy Space Princess") return "Princesa Jujuba vs. Princesa Caroço";
        if (raw == "Collector's Pack: Prismo vs. The Lich") return "Prismo vs. O Lich";
        if (raw == "Doubles Tournament") return "Torneio em Duplas";
        return raw;
    }

    static std::string deckLandsSummary(const DeckOption& d) {
        std::string lands;
        const std::vector<LandscapeType> types = d.def.hasList()
            ? std::vector<LandscapeType>(d.landscapes.begin(), d.landscapes.end())
            : d.def.knownLandscapes;
        for (const LandscapeType t : types) lands += (lands.empty() ? "" : " • ") + std::string(ptName(t));
        return lands;
    }

    static const char* collectionBadge(const std::string& id) {
        if (id == "cp-original") return "ORIGINAL";
        if (id == "line-2025") return "2025";
        if (id == "doubles") return "2x2";
        if (id == "campaign-2026") return "2026";
        if (id == "custom") return "MEU DECK";
        return "ANÚNCIO";
    }

    Color stateColor(DeckState s) const {
        const auto& p = ui::pal();
        switch (s) {
            case DeckState::Verified: return p.success;
            case DeckState::Playable: return p.warning;
            case DeckState::Blocked: return p.danger;
            case DeckState::NoList: return p.faint;
        }
        return p.muted;
    }

    // One deck of the selector: its four Landscapes, name, collection, and the state of its list and of the engine behind it.
    void drawDeckTile(Rectangle r, const DeckOption* d, bool selected, bool inspected, bool& clicked) {
        const auto& p = ui::pal();
        const bool hover = ui::mouseIn(r);
        const bool usable = d && d->selectable();
        const Rectangle orig = r;
        if (hover && usable && anim()) r.y -= 2.0f;
        ui::fillRounded(Rectangle{orig.x + 1.0f, orig.y + (hover && usable ? 5.0f : 3.0f), orig.width, orig.height}, 7.0f,
                        Fade(Color{14, 6, 26, 255}, hover ? 0.45f : 0.35f), Fade(Color{14, 6, 26, 255}, hover ? 0.45f : 0.35f));
        ui::fillRounded(Rectangle{r.x - 1.6f, r.y - 1.6f, r.width + 3.2f, r.height + 3.2f}, 7.6f, kInk, kInk);
        const Color tint = (hover || selected) && usable ? WHITE : Fade(WHITE, usable ? 0.8f : 0.45f);
        const bool known = d && (d->def.hasList() || !d->def.knownLandscapes.empty());
        // Inset artwork 1.5px inside the rounded frame so square strip corners never poke outside the rounded border.
        const Rectangle inner{r.x + 1.5f, r.y + 1.5f, r.width - 3.0f, r.height - 3.0f};
        const float sw = inner.width / static_cast<float>(config::kLaneCount);
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Rectangle strip{inner.x + sw * static_cast<float>(i), inner.y, sw + 0.5f, inner.height};
            LandscapeType t = LandscapeType::Rainbow;
            bool has = false;
            if (d && d->def.hasList()) { t = d->landscapes[us(i)]; has = true; }
            else if (d && !d->def.knownLandscapes.empty()) { t = d->def.knownLandscapes[us(i) % d->def.knownLandscapes.size()]; has = true; }
            if (has) {
                if (const Card* art = landscapeCardFor(t, i)) ui::drawLandscapeArt(*images_, *art, strip, tint);
                else DrawRectangleRec(strip, ui::landscapeColor(t));
            } else {
                DrawRectangleRec(strip, Fade(p.panelHi, 0.8f));
            }
        }
        (void)known;
        ui::fillRounded(Rectangle{inner.x, inner.y + inner.height * 0.18f, inner.width, inner.height * 0.82f}, 4.0f, Fade(BLACK, 0.0f), Fade(BLACK, 0.86f));
        if (!usable) ui::fillRounded(inner, 4.0f, Fade(BLACK, 0.18f), Fade(BLACK, 0.18f));
        const Color sc = d ? stateColor(d->state) : p.gold;
        if (d) {
            const std::string prod = friendlyProductName(d->def.product.empty() ? d->def.set : d->def.product);
#ifdef CW_MOBILE_LAYOUT
            ui::text(ui::fitWithEllipsis(d->name, r.width - 44, 22.5f, true), r.x + 12, r.y + r.height - 54, 22.5f, WHITE, true);
            ui::text(ui::fitWithEllipsis(prod, r.width - 44, 16.0f, false), r.x + 12, r.y + r.height - 26, 16.0f, Fade(WHITE, 0.90f));
            const std::string badge = collectionBadge(d->def.collection);
            const float bw = ui::textWidth(badge, 13.5f, true) + 14;
            DrawRectangleRounded(Rectangle{r.x + 8, r.y + 7, bw, 22}, 1.0f, 6, Fade(Color{40, 30, 6, 255}, 0.92f));
            ui::text(badge, r.x + 15, r.y + 10, 13.5f, p.gold, true);
            if (d->def.format == "doubles" && d->def.collection != "doubles") {
                DrawRectangleRounded(Rectangle{r.x + bw + 12, r.y + 7, 38, 22}, 1.0f, 6, Fade(Color{36, 36, 60, 255}, 0.92f));
                ui::text("2x2", r.x + bw + 20, r.y + 10, 13.5f, p.violet, true);
            }
#else
            ui::text(ui::fitWithEllipsis(d->name, r.width - 36, 15.5f, true), r.x + 8, r.y + r.height - 36, 15.5f, WHITE, true);
            ui::text(ui::fitWithEllipsis(prod, r.width - 36, 11.2f, false), r.x + 8, r.y + r.height - 18, 11.2f, Fade(WHITE, 0.85f));
            const std::string badge = collectionBadge(d->def.collection);
            const float bw = ui::textWidth(badge, 10.5f, true) + 10;
            DrawRectangleRounded(Rectangle{r.x + 6, r.y + 5, bw, 16}, 1.0f, 6, Fade(Color{40, 30, 6, 255}, 0.9f));
            ui::text(badge, r.x + 11, r.y + 7, 10.5f, p.gold, true);
            if (d->def.format == "doubles" && d->def.collection != "doubles") {
                DrawRectangleRounded(Rectangle{r.x + bw + 10, r.y + 5, 30, 16}, 1.0f, 6, Fade(Color{36, 36, 60, 255}, 0.9f));
                ui::text("2x2", r.x + bw + 17, r.y + 7, 10.5f, p.violet, true);
            }
#endif
        } else {
            ui::textCentered("Aleatório", r.x + r.width / 2, r.y + r.height - 22, 14, WHITE, true);
        }
        const Color tc = d ? (d->hero ? deckTheme(d->hero, d->landscapes[0]) : sc) : p.gold;
        DrawRectangleRoundedLinesEx(r, 0.16f, 8, selected ? 3.2f : (inspected ? 2.4f : (hover ? 2.0f : 1.4f)),
                                    selected ? tc : (inspected ? Fade(WHITE, 0.85f) : (hover ? Fade(tc, 0.85f) : Fade(WHITE, 0.18f))));
        if (selected) {
            const Vector2 c{r.x + r.width - 16, r.y + r.height - 20};
            DrawCircleV(c, 10, p.gold);
            DrawLineEx({c.x - 5, c.y}, {c.x - 1, c.y + 4}, 2.5f, Color{30, 22, 4, 255});
            DrawLineEx({c.x - 1, c.y + 4}, {c.x + 6, c.y - 5}, 2.5f, Color{30, 22, 4, 255});
        }
        if (hover && d) {
            const std::string tip = (d->hero ? "Herói: " + d->hero->displayName() + " • " : "") + deckLandsSummary(*d);
            if (!tip.empty()) ui::tooltip(tip, ui::mouse());
        }
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            clicked = true;
            audio_.play(usable ? ui::Sfx::Click : ui::Sfx::Error);
        }
    }

    void drawDeckDetails(int idx, Rectangle area) {
        const auto& p = ui::pal();
        const std::size_t ui_ = us(idx);
        const DeckOption& d = decks_[us(viewDeck_[ui_])];
        const bool canEditCustom = d.custom && screen_ == Screen::Setup;
#ifdef CW_MOBILE_LAYOUT
        const float buttonW = canEditCustom ? 228.0f : 126.0f;
        const float btnH = 34.0f, headFs = 19.0f, btnFs = 16.5f;
#else
        const float buttonW = canEditCustom ? 176.0f : 104.0f;
        const float btnH = 26.0f, headFs = 14.5f, btnFs = 13.5f;
#endif
        const std::string prod = friendlyProductName(d.def.product);
        const WinRecord rec = playerStats_.forDeck(d.def.id);
        std::string head = d.name;
        if (rec.total() > 0) head += "  (" + std::to_string(rec.wins) + "V/" + std::to_string(rec.losses) + "D)";
        else if (!prod.empty()) head += "  •  " + prod;
        ui::text(ui::fitWithEllipsis(head, area.width - buttonW - 8, headFs, true), area.x, area.y + (btnH - headFs * 1.15f) * 0.5f, headFs, p.gold, true);

        if (canEditCustom) {
            const float editW = (buttonW - 8.0f) * 0.45f;
            const float listW = buttonW - editW - 8.0f;
            if (ui::button({area.x + area.width - buttonW, area.y, editW, btnH}, "Editar", true, ui::ButtonStyle::Secondary, btnFs)) {
                openDeckEditor(Screen::Setup, d.def.id);
                return;
            }
            if (ui::button({area.x + area.width - listW, area.y, listW, btnH}, "Ver lista", true, ui::ButtonStyle::Secondary, btnFs)) {
                deckListSide_ = viewDeck_[ui_];
                deckListScroll_ = 0;
                deckListReturn_ = screen_;
                screen_ = Screen::DeckList;
            }
        } else {
            if (ui::button({area.x + area.width - buttonW, area.y, buttonW, btnH}, "Ver lista", true, ui::ButtonStyle::Secondary, btnFs)) {
                deckListSide_ = viewDeck_[ui_];
                deckListScroll_ = 0;
                deckListReturn_ = screen_;
                screen_ = Screen::DeckList;
            }
        }

        // Interactive 4-Landscape lane order chips on Setup (human columns), read-only chips on Bot/Lobby
        const bool reorderable = screen_ == Screen::Setup && !(vsBot() && idx == 1) && chosen_[ui_] == viewDeck_[ui_];
        const auto& landsArr = (chosen_[ui_] == viewDeck_[ui_]) ? laneOrder_[ui_] : d.landscapes;
        const bool showResetLands = reorderable && laneOrder_[ui_] != d.landscapes;
        const float chipY = area.y + btnH + 6.0f;
#ifdef CW_MOBILE_LAYOUT
        const float chipH = 42.0f;
        const float chipFs = 16.5f;
        const float resetW = showResetLands ? 94.0f : 0.0f;
#else
        const float chipH = 24.0f;
        const float chipFs = 11.5f;
        const float resetW = showResetLands ? 76.0f : 0.0f;
#endif
        const float chipGap = 6.0f;
        const float chipW = (area.width - resetW - (showResetLands ? 6.0f : 0.0f) - chipGap * 3.0f) / 4.0f;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Rectangle cr{area.x + static_cast<float>(i) * (chipW + chipGap), chipY, chipW, chipH};
            const LandscapeType lt = landsArr[us(i)];
            const Color lc = ui::landscapeColor(lt);
            const bool picked = reorderable && laneSwapPick_[ui_] == i;
            const bool hover = reorderable && ui::mouseIn(cr);
            ui::fillRounded(Rectangle{cr.x - 1.2f, cr.y - 1.2f, cr.width + 2.4f, cr.height + 2.4f}, 7.2f,
                            picked ? p.gold : (hover ? Fade(p.gold, 0.8f) : kInk),
                            picked ? p.gold : (hover ? Fade(p.gold, 0.8f) : kInk));
            ui::fillRounded(cr, 6.0f, ColorBrightness(lc, hover ? -0.10f : -0.24f), ColorBrightness(lc, hover ? -0.26f : -0.42f));
            DrawCircleV({cr.x + 12, cr.y + cr.height * 0.5f}, chipH * 0.31f, Fade(kInk, 0.65f));
            ui::textCentered(std::to_string(i + 1), cr.x + 12, cr.y + (chipH - chipFs * 1.15f) * 0.5f, chipFs, picked ? p.gold : WHITE, true);
            ui::text(ui::fitWithEllipsis(shortLandscapeName(lt), cr.width - 26, chipFs, true), cr.x + 24, cr.y + (chipH - chipFs * 1.15f) * 0.5f, chipFs, WHITE, true);
            if (hover) {
                const std::string tip = picked
                    ? "Faixa " + std::to_string(i + 1) + " selecionada: clique em outra faixa para trocar (botão direito restaura)"
                    : "Faixa " + std::to_string(i + 1) + ": " + std::string(ptName(lt)) + " • clique em 2 terrenos para trocar a ordem (botão direito restaura)";
                ui::tooltip(tip, ui::mouse());
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    audio_.play(ui::Sfx::Click);
                    if (laneSwapPick_[ui_] < 0) laneSwapPick_[ui_] = i;
                    else if (laneSwapPick_[ui_] == i) laneSwapPick_[ui_] = -1;
                    else {
                        std::swap(laneOrder_[ui_][us(laneSwapPick_[ui_])], laneOrder_[ui_][us(i)]);
                        laneSwapPick_[ui_] = -1;
                    }
                } else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                    laneOrder_[ui_] = d.landscapes;
                    laneSwapPick_[ui_] = -1;
                    audio_.play(ui::Sfx::Click);
                    toast("Ordem dos terrenos restaurada", false);
                }
            }
        }
        if (showResetLands && ui::button({area.x + area.width - resetW, chipY, resetW, chipH}, "Padrão", true, ui::ButtonStyle::Secondary, chipFs - 1.5f)) {
            laneOrder_[ui_] = d.landscapes;
            laneSwapPick_[ui_] = -1;
            toast("Ordem dos terrenos restaurada", false);
        }
#ifndef CW_MOBILE_LAYOUT
        if (d.hero) {
            ui::wrapped("Herói " + d.hero->displayName() + ": " + d.hero->displayAbility(), area.x, chipY + chipH + 4.0f, area.width, chipFs, p.muted, 2, false);
        } else if (reorderable) {
            ui::text("Toque em 2 terrenos acima para trocar a ordem das faixas 1 a 4.", area.x, chipY + chipH + 6.0f, chipFs, p.muted);
        }
#endif
    }

    // Clean player-facing list of one deck: Landscapes, Hero, and all 40 cards.
    void drawDeckList() {
        const auto& p = ui::pal();
        drawTitleScene(0.7f);
        const DeckOption& d = decks_[us(std::clamp(deckListSide_, 0, static_cast<int>(decks_.size()) - 1))];
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const Rectangle box{vp.safeL + 14.0f, 16.0f, vp.safeW - 28.0f, 688.0f};
        constexpr float rowH = 44.0f, rowFs = 21.0f, kindFs = 17.5f;
        cartoonPanel(box, p.gold);
        const std::string prod = friendlyProductName(d.def.product);
        ui::text(d.name, box.x + 26, box.y + 18, 32, p.gold, true);
        ui::text(ui::fitWithEllipsis(prod + "  •  40 cartas  •  Toque numa carta para ler", box.width - 52, 18.0f, false), box.x + 26, box.y + 58, 18.0f, p.muted);
        float y = box.y + 88;
        const std::string lands = deckLandsSummary(d);
        ui::text("Terrenos: " + (lands.empty() ? "-" : lands), box.x + 26, y, 18.5f, p.text, true);
        y += 28;
        if (d.hero) y += ui::wrapped("Herói " + d.hero->displayName() + ": " + d.hero->displayAbility(), box.x + 26, y, box.width - 52, 17.5f, p.gold, 2) + 8;
        DrawLineEx(Vector2{box.x + 24, y + 1}, Vector2{box.x + box.width - 24, y + 1}, 1.4f, Fade(p.line, 0.55f));
        y += 8;
#else
        const Rectangle box{70, 42, 1140, 638};
        constexpr float rowH = 22.0f, rowFs = 14.0f, kindFs = 12.5f;
        cartoonPanel(box, p.gold);
        const std::string prod = friendlyProductName(d.def.product);
        ui::text(d.name, box.x + 26, box.y + 20, 28, p.gold, true);
        ui::text(ui::fitWithEllipsis(prod + "  •  40 cartas", box.width - 52, 14, false), box.x + 26, box.y + 56, 14, p.muted);
        float y = box.y + 84;
        const std::string lands = deckLandsSummary(d);
        ui::text("Terrenos (faixas 1 a 4): " + (lands.empty() ? "-" : lands), box.x + 26, y, 14.5f, p.text, true);
        y += 24;
        if (d.hero) y += ui::wrapped("Herói " + d.hero->displayName() + ": " + d.hero->displayAbility(), box.x + 26, y, box.width - 52, 13.5f, p.gold, 2) + 8;
        DrawLineEx(Vector2{box.x + 24, y + 1}, Vector2{box.x + box.width - 24, y + 1}, 1.4f, Fade(p.line, 0.55f));
        y += 8;
#endif

        const auto& lines = d.built.lines;
        if (lines.empty()) {
            ui::text("Nenhuma carta disponível para este baralho.", box.x + 26, y + 8, 16, p.muted);
        } else {
            const Rectangle listArea{box.x + 18, y, box.width - 36, box.y + box.height - 66 - y};
            const int perColumn = static_cast<int>((lines.size() + 1) / 2);
            const float totalH = static_cast<float>(perColumn) * rowH + 6.0f;
            const float maxScroll = std::max(0.0f, totalH - listArea.height);
            deckListScroll_ = std::clamp(deckListScroll_ + GetMouseWheelMove() * 36.0f + touchScrollDelta(listArea), -maxScroll, 0.0f);
            ui::beginClip(listArea);
            const float top = y + 2.0f + deckListScroll_;
            const float colW = (box.width - 56) / 2 - 8;
            for (std::size_t i = 0; i < lines.size(); ++i) {
                const bool right = static_cast<int>(i) >= perColumn;
                const int rowIdx = right ? static_cast<int>(i) - perColumn : static_cast<int>(i);
                const float x = box.x + 26 + (right ? colW + 20 : 0);
                const float ry = top + static_cast<float>(rowIdx) * rowH;
                const Rectangle row{x - 6, ry - 1, colW + 8, rowH};
                const bool rowHover = ui::mouseIn(listArea) && ui::mouseIn(row);
                if (rowHover) ui::fillRounded(row, 6.0f, Fade(p.gold, 0.16f), Fade(p.gold, 0.08f));
                else if (rowIdx % 2 == 0) ui::fillRounded(row, 6.0f, Fade(WHITE, 0.035f), Fade(WHITE, 0.02f));
                const Card& c = lines[i].first;
                const bool teamwork = std::find(d.def.teamwork.begin(), d.def.teamwork.end(), c.id) != d.def.teamwork.end();
                const bool unsupported = c.abilityStatus == AbilityStatus::Unsupported || !isPlayableType(c.type);
                ui::text(std::to_string(lines[i].second) + "×", x, ry + (rowH - rowFs * 1.15f) * 0.5f, rowFs, p.gold, true);
                ui::text(ui::fitWithEllipsis(c.displayName(), colW - 210, rowFs, true), x + 42, ry + (rowH - rowFs * 1.15f) * 0.5f, rowFs, unsupported ? p.warning : p.text, true);
                const std::string kind = teamwork ? "Trabalho em equipe" : std::string(ptName(c.type)) + (c.cost ? " • " + std::to_string(*c.cost) : std::string());
                ui::textRight(ui::fitWithEllipsis(kind, 165, kindFs, false), x + colW - 8, ry + (rowH - kindFs * 1.15f) * 0.5f, kindFs, p.muted);
#ifdef CW_MOBILE_LAYOUT
                if (!zoomCard_ && rowHover && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && std::fabs(touchScrollLastY_ - ui::mouse().y) < 10.0f) {
                    openCardZoom(c);
                }
#else
                if (rowHover) ui::tooltip(c.displayName() + ": " + (c.displayAbility().empty() ? "sem habilidade" : c.displayAbility()), ui::mouse());
#endif
            }
            ui::endClip();
        }
#ifdef CW_MOBILE_LAYOUT
        if (!zoomCard_ && (ui::button({box.x + box.width - 230, box.y + box.height - 68, 206, 56}, "Fechar", true, ui::ButtonStyle::Secondary, 23) || backPressed())) screen_ = deckListReturn_;
#else
        if (ui::button({box.x + box.width - 166, box.y + box.height - 56, 140, 42}, "Fechar", true, ui::ButtonStyle::Secondary, 16) || backPressed()) screen_ = deckListReturn_;
#endif
    }

    // ------------------------------------------------------------------ Card Gallery & Custom Deck Editor

    static std::string foldAsciiPt(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (std::size_t i = 0; i < s.size(); ++i) {
            const unsigned char c = static_cast<unsigned char>(s[i]);
            if (c < 128) {
                out.push_back(static_cast<char>((c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c));
            } else if (c == 0xC3 && i + 1 < s.size()) {
                const unsigned char n = static_cast<unsigned char>(s[++i]);
                if ((n >= 0x80 && n <= 0x85) || (n >= 0xA0 && n <= 0xA5)) out.push_back('a');
                else if (n == 0x87 || n == 0xA7) out.push_back('c');
                else if ((n >= 0x88 && n <= 0x8B) || (n >= 0xA8 && n <= 0xAB)) out.push_back('e');
                else if ((n >= 0x8C && n <= 0x8F) || (n >= 0xAC && n <= 0xAF)) out.push_back('i');
                else if ((n >= 0x92 && n <= 0x96) || (n >= 0xB2 && n <= 0xB6)) out.push_back('o');
                else if ((n >= 0x99 && n <= 0x9C) || (n >= 0xB9 && n <= 0xBC)) out.push_back('u');
            }
        }
        return out;
    }

    static bool cardMatchesQuery(const Card& c, const std::string& foldedQuery) {
        if (foldedQuery.empty()) return true;
        if (foldAsciiPt(c.displayName()).find(foldedQuery) != std::string::npos) return true;
        if (foldAsciiPt(c.name).find(foldedQuery) != std::string::npos) return true;
        if (foldAsciiPt(c.displayAbility()).find(foldedQuery) != std::string::npos) return true;
        return false;
    }

    static bool matchesLandFilter(LandscapeType lt, int filterIdx) {
        if (filterIdx == 0) return true;
        if (filterIdx >= 1 && filterIdx <= 7) return lt == kChoosable[us(filterIdx - 1)];
        return lt == LandscapeType::Rainbow;
    }

    void drawSearchBox(Rectangle field, TextField& tf, const char* placeholder) {
        const auto& p = ui::pal();
        const bool hover = ui::mouseIn(field);
#ifdef CW_MOBILE_LAYOUT
        const float clrW = 34.0f, sFs = 19.0f;
#else
        const float clrW = 22.0f, sFs = 15.0f;
#endif
        const Rectangle clearBtn{field.x + field.width - clrW - 4.0f, field.y + 4.0f, clrW, field.height - 8.0f};
        const bool overClear = !tf.value.empty() && ui::mouseIn(clearBtn);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (overClear) {
                tf.value.clear();
                tf.focused = true;
                galleryPage_ = 0;
                editorPage_ = 0;
                audio_.play(ui::Sfx::Click);
            } else {
                const bool was = tf.focused;
                tf.focused = hover;
                if (hover) {
                    names_[0].focused = names_[1].focused = ipField_.focused = false;
                    if (&tf != &gallerySearch_) gallerySearch_.focused = false;
                    if (&tf != &editorSearch_) editorSearch_.focused = false;
                    if (&tf != &editorName_) editorName_.focused = false;
#ifdef __ANDROID__
                    if (&tf == &gallerySearch_) cw::android::promptTextInput(kFieldGallerySearch, "Buscar carta", tf.value, false, 36);
                    else if (&tf == &editorSearch_) cw::android::promptTextInput(kFieldEditorSearch, "Buscar no catálogo", tf.value, false, 36);
                    else if (&tf == &editorName_) cw::android::promptTextInput(kFieldEditorName, "Nome do baralho", tf.value, false, 26);
#endif
                }
                (void)was;
            }
        }
        ui::fillRounded(Rectangle{field.x - 1.5f, field.y - 1.5f, field.width + 3.0f, field.height + 3.0f}, 9.5f,
                        tf.focused ? p.gold : (hover ? p.line : kInk), tf.focused ? p.gold : (hover ? p.line : kInk));
        ui::fillRounded(field, 8.0f, Color{24, 17, 36, 255}, Color{34, 24, 50, 255});
        const bool caret = tf.focused && (static_cast<int>(GetTime() * 2) % 2 == 0);
        if (tf.value.empty() && !tf.focused) {
            ui::text(placeholder, field.x + 12, field.y + (field.height - sFs * 1.15f) * 0.5f, sFs - 0.5f, p.faint);
        } else {
            ui::text(ui::fitWithEllipsis(tf.value + (caret ? "|" : ""), field.width - clrW - 18.0f, sFs, true),
                     field.x + 12, field.y + (field.height - sFs * 1.15f) * 0.5f, sFs, p.text, true);
        }
        if (!tf.value.empty()) {
            ui::fillRounded(clearBtn, 6.0f, Fade(overClear ? p.danger : WHITE, overClear ? 0.35f : 0.12f),
                            Fade(overClear ? p.danger : WHITE, overClear ? 0.25f : 0.08f));
            ui::textCentered("×", clearBtn.x + clearBtn.width * 0.5f, clearBtn.y + (clearBtn.height - sFs * 1.15f) * 0.5f, sFs + 1.0f, overClear ? WHITE : p.muted, true);
        }
    }

    void openGallery() {
        gallerySearch_.value.clear();
        gallerySearch_.focused = false;
        galleryTypeFilter_ = 0;
        galleryLandFilter_ = 0;
        galleryPage_ = 0;
        gallerySelectedId_ = -1;
        galleryHoveredId_ = -1;
        screen_ = Screen::Gallery;
    }

    void drawGallery() {
        const auto& p = ui::pal();
        drawTitleScene(0.76f);
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float cx = vp.safeL + vp.safeW * 0.5f;
        drawRibbon(cx, 26.0f, "Galeria de Cartas", Color{74, 168, 224, 255}, 26);
        const Rectangle filterBox{vp.safeL + 14.0f, 50.0f, vp.safeW - 28.0f, 114.0f};
        constexpr float row1H = 44.0f, chipH = 42.0f, chipFs = 17.5f;
        const bool uiLive = !zoomCard_;
#else
        drawRibbon(ui::kVirtualW * 0.5f, 30.0f, "Galeria de Cartas", Color{74, 168, 224, 255}, 23);
        const Rectangle filterBox{30, 56, 1220, 92};
        constexpr float row1H = 32.0f, chipH = 28.0f, chipFs = 13.0f;
        const bool uiLive = true;
#endif
        cartoonPanel(filterBox, Color{74, 168, 224, 255});

        // Row 1: Search + Type chips
        drawSearchBox({filterBox.x + 16, filterBox.y + 10, 310, row1H}, gallerySearch_, "Buscar carta ou efeito...");
        static constexpr std::array<const char*, 6> kTypeLabels = {"Todos", "Criaturas", "Magias", "Construções", "Heróis", "Equipe"};
        float tx = filterBox.x + 336;
        for (int i = 0; i < 6; ++i) {
#ifdef CW_MOBILE_LAYOUT
            const float tw = (i == 3) ? 142.0f : (i == 1 ? 122.0f : 100.0f);
#else
            const float tw = (i == 3) ? 116.0f : (i == 1 ? 102.0f : 86.0f);
#endif
            if (ui::button({tx, filterBox.y + 10, tw, row1H}, kTypeLabels[us(i)], uiLive,
                           galleryTypeFilter_ == i ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, chipFs)) {
                galleryTypeFilter_ = i;
                galleryPage_ = 0;
            }
            tx += tw + 6.0f;
        }

        // Row 2: Landscape filter chips
        const float row2Y = filterBox.y + 10.0f + row1H + 8.0f;
        float lx = filterBox.x + 16;
        const float lwAll = 88.0f;
        if (ui::button({lx, row2Y, lwAll, chipH}, "Todos", uiLive,
                       galleryLandFilter_ == 0 ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, chipFs)) {
            galleryLandFilter_ = 0;
            galleryPage_ = 0;
        }
        lx += lwAll + 6.0f;
        const float lw = (filterBox.width - 32 - lwAll - 6 - 7 * 6.0f) / 8.0f;
        for (int i = 1; i <= 8; ++i) {
            const LandscapeType lt = (i <= 7) ? kChoosable[us(i - 1)] : LandscapeType::Rainbow;
            const Rectangle cr{lx, row2Y, lw, chipH};
            const Color lc = ui::landscapeColor(lt);
            const bool active = galleryLandFilter_ == i;
            const bool hov = uiLive && ui::mouseIn(cr);
            ui::fillRounded(Rectangle{cr.x - 1.4f, cr.y - 1.4f, cr.width + 2.8f, cr.height + 2.8f}, 8.4f,
                            active ? p.gold : (hov ? Fade(p.gold, 0.75f) : kInk),
                            active ? p.gold : (hov ? Fade(p.gold, 0.75f) : kInk));
            ui::fillRounded(cr, 7.0f, ColorBrightness(lc, active ? 0.04f : (hov ? -0.14f : -0.32f)),
                            ColorBrightness(lc, active ? -0.14f : (hov ? -0.30f : -0.48f)));
            ui::textCentered(shortLandscapeName(lt), cr.x + cr.width * 0.5f, cr.y + (chipH - chipFs * 1.15f) * 0.5f, chipFs - 0.5f, WHITE, true);
            if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                audio_.play(ui::Sfx::Click);
                galleryLandFilter_ = active ? 0 : i;
                galleryPage_ = 0;
            }
            lx += lw + 6.0f;
        }

        // Filter catalog
        std::vector<const Card*> filtered;
        if (catalog_) {
            const std::string q = foldAsciiPt(gallerySearch_.value);
            filtered.reserve(catalog_->cards.size());
            for (const Card& c : catalog_->cards) {
                if (c.type == CardType::Landscape || c.type == CardType::Overlord || c.type == CardType::Curse || c.type == CardType::Barrier) continue;
                if (galleryTypeFilter_ == 1 && c.type != CardType::Creature) continue;
                if (galleryTypeFilter_ == 2 && c.type != CardType::Spell) continue;
                if (galleryTypeFilter_ == 3 && c.type != CardType::Building) continue;
                if (galleryTypeFilter_ == 4 && c.type != CardType::Hero) continue;
                if (galleryTypeFilter_ == 5 && c.type != CardType::Teamwork) continue;
                if (c.type != CardType::Hero && !matchesLandFilter(c.landscape, galleryLandFilter_)) continue;
                if (c.type == CardType::Hero && galleryLandFilter_ != 0) continue;
                if (!cardMatchesQuery(c, q)) continue;
                filtered.push_back(&c);
            }
            std::stable_sort(filtered.begin(), filtered.end(), [&](const Card* a, const Card* b) {
                const bool ha = deckArtIds_.count(a->id) > 0;
                const bool hb = deckArtIds_.count(b->id) > 0;
                if (ha != hb) return ha > hb; // illustrated official-deck cards appear first
                if (a->type != b->type) return static_cast<int>(a->type) < static_cast<int>(b->type);
                const int ca = a->cost.value_or(99), cb = b->cost.value_or(99);
                if (ca != cb) return ca < cb;
                return a->displayName() < b->displayName();
            });
        }
        ui::textRight(std::to_string(filtered.size()) + " carta(s)", filterBox.x + filterBox.width - 18, filterBox.y + 19, chipFs, p.gold, true);

#ifdef CW_MOBILE_LAYOUT
        // Full-width single-row gallery of 5 MASSIVE cards (~224..274u wide!) + 1-tap Giant Card Reader (no cramped sidebar!)
        const float gridTop = filterBox.y + filterBox.height + 10.0f;
        const float gridH = 642.0f - gridTop;
        const Rectangle gridBox{filterBox.x, gridTop, filterBox.width, gridH};
        cartoonPanel(gridBox, Color{74, 168, 224, 255});

        constexpr int kCols = 5, kRows = 1, kPerPage = kCols * kRows;
        const int pages = std::max(1, (static_cast<int>(filtered.size()) + kPerPage - 1) / kPerPage);
        galleryPage_ = std::clamp(galleryPage_, 0, pages - 1);

        const float gx = 20.0f;
        const float maxCh = gridBox.height - 84.0f;
        const float maxCw = (gridBox.width - 44.0f - (kCols - 1) * gx) / static_cast<float>(kCols);
        const float cw = std::min(maxCw, maxCh * (5.0f / 7.0f));
        const float ch = cw * 1.4f;
        const float startX = gridBox.x + (gridBox.width - (kCols * cw + (kCols - 1) * gx)) * 0.5f;
        const float startY = gridBox.y + (gridBox.height - 64.0f - ch) * 0.5f + 4.0f;
        const int base = galleryPage_ * kPerPage;
        for (int i = base; i < std::min<int>(static_cast<int>(filtered.size()), base + kPerPage * 2); ++i) {
            ui::prefetchCard(*images_, *filtered[us(i)]);
        }

        if (filtered.empty()) {
            ui::textCentered("Nenhuma carta encontrada com esses filtros.", gridBox.x + gridBox.width * 0.5f, gridBox.y + 180, 24, p.muted, true);
        } else {
            for (int i = 0; i < kPerPage; ++i) {
                const int idx = base + i;
                if (idx >= static_cast<int>(filtered.size())) break;
                const Card& c = *filtered[us(idx)];
                const Rectangle r{startX + static_cast<float>(i) * (cw + gx), startY, cw, ch};
                const bool hov = uiLive && ui::mouseIn(r);
                if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    gallerySelectedId_ = c.id;
                    openCardZoom(c);
                }
                ui::CardView v;
                v.card = &c;
                v.highlighted = hov || gallerySelectedId_ == c.id;
                v.highlightColor = p.gold;
                v.showFallbackTitle = true;
                ui::drawCard(*images_, v, r, ui::CardStyle::Large);
            }
        }

        const float py = gridBox.y + gridBox.height - 58.0f;
        if (ui::button({gridBox.x + 22, py, 82, 46}, "<", uiLive && galleryPage_ > 0, ui::ButtonStyle::Secondary, 24)) --galleryPage_;
        if (ui::button({gridBox.x + 114, py, 82, 46}, ">", uiLive && galleryPage_ < pages - 1, ui::ButtonStyle::Secondary, 24)) ++galleryPage_;
        ui::text("Página " + std::to_string(galleryPage_ + 1) + " / " + std::to_string(pages), gridBox.x + 214, py + 11, 21.0f, p.text, true);
        ui::textRight("Toque em qualquer carta para ampliar e ler em português", gridBox.x + gridBox.width - 24, py + 12, 18.5f, p.gold, true);

        if (uiLive && (ui::button({filterBox.x, 650, 230, 58}, "Voltar", true, ui::ButtonStyle::Secondary, 24) ||
            (backPressed() && !gallerySearch_.focused))) {
            gallerySearch_.focused = false;
            screen_ = Screen::Menu;
        } else if (uiLive && backPressed() && gallerySearch_.focused) {
            gallerySearch_.focused = false;
        }
#else
        // Card grid panel (5 x 2 = 10 per page)
        const Rectangle gridBox{30, 158, 874, 492};
        const Rectangle inspBox{916, 158, 334, 492};
        cartoonPanel(gridBox, Color{74, 168, 224, 255});
        cartoonPanel(inspBox, p.gold);

        constexpr int kCols = 5, kRows = 2, kPerPage = kCols * kRows;
        const int pages = std::max(1, (static_cast<int>(filtered.size()) + kPerPage - 1) / kPerPage);
        galleryPage_ = std::clamp(galleryPage_, 0, pages - 1);
        if (ui::mouseIn(gridBox)) {
            const float w = GetMouseWheelMove();
            if (w < 0 && galleryPage_ < pages - 1) ++galleryPage_;
            else if (w > 0 && galleryPage_ > 0) --galleryPage_;
        }

        const float cw = 152.0f, ch = 202.0f, gx = 16.0f, gy = 14.0f;
        const float startX = gridBox.x + (gridBox.width - (kCols * cw + (kCols - 1) * gx)) * 0.5f;
        const float startY = gridBox.y + 16.0f;
        const int base = galleryPage_ * kPerPage;
        // Prefetch current + next page images asynchronously
        for (int i = base; i < std::min<int>(static_cast<int>(filtered.size()), base + kPerPage * 2); ++i) {
            ui::prefetchCard(*images_, *filtered[us(i)]);
        }

        const Card* inspected = nullptr;
        galleryHoveredId_ = -1;
        if (filtered.empty()) {
            ui::textCentered("Nenhuma carta encontrada com esses filtros.", gridBox.x + gridBox.width * 0.5f, gridBox.y + 210, 18, p.muted, true);
        } else {
            for (int i = 0; i < kPerPage; ++i) {
                const int idx = base + i;
                if (idx >= static_cast<int>(filtered.size())) break;
                const Card& c = *filtered[us(idx)];
                const Rectangle r{startX + static_cast<float>(i % kCols) * (cw + gx), startY + static_cast<float>(i / kCols) * (ch + gy), cw, ch};
                const bool hov = ui::mouseIn(r);
                const bool sel = gallerySelectedId_ == c.id;
                if (hov) {
                    galleryHoveredId_ = c.id;
                    inspected = &c;
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                        gallerySelectedId_ = c.id;
                        audio_.play(ui::Sfx::Click);
                    }
                }
                const Rectangle dr{r.x, r.y - (hov ? 5.0f : 0.0f), r.width, r.height};
                ui::CardView v;
                v.card = &c;
                v.highlighted = hov || sel;
                v.highlightColor = sel ? p.gold : Fade(p.teal, 0.85f);
                v.showFallbackTitle = true;
                ui::drawCard(*images_, v, dr, ui::CardStyle::Mini);
                if (hov || sel) DrawRectangleRoundedLinesEx(grow(dr, 2.0f), 0.08f, 8, sel ? 2.8f : 2.0f, sel ? p.gold : p.teal);
            }
            if (!inspected) {
                for (const Card* c : filtered) {
                    if (c->id == gallerySelectedId_) { inspected = c; break; }
                }
                if (!inspected) inspected = filtered[us(base)];
            }
        }

        // Pager
        const float py = gridBox.y + gridBox.height - 40.0f;
        if (ui::button({gridBox.x + 20, py, 44, 28}, "<", galleryPage_ > 0, ui::ButtonStyle::Secondary, 15)) --galleryPage_;
        if (ui::button({gridBox.x + 72, py, 44, 28}, ">", galleryPage_ < pages - 1, ui::ButtonStyle::Secondary, 15)) ++galleryPage_;
        ui::text("Página " + std::to_string(galleryPage_ + 1) + " / " + std::to_string(pages), gridBox.x + 128, py + 5, 14.5f, p.text, true);
        ui::textRight("Roda do mouse muda de página  •  Clique fixa a carta", gridBox.x + gridBox.width - 20, py + 6, 12.5f, p.muted);

        // Right inspector panel
        if (inspected) {
            const Rectangle cr{inspBox.x + (inspBox.width - 216.0f) * 0.5f, inspBox.y + 16.0f, 216.0f, 302.0f};
            ui::fillRounded(grow(cr, 4.0f), 11.0f, Color{26, 18, 40, 255}, Color{36, 25, 54, 255});
            ui::CardView lv;
            lv.card = inspected;
            lv.shadow = false;
            lv.showFallbackTitle = true;
            ui::drawCard(*images_, lv, cr, ui::CardStyle::Large);

            const Rectangle exp{inspBox.x + 14, cr.y + cr.height + 12, inspBox.width - 28, inspBox.y + inspBox.height - (cr.y + cr.height + 22)};
            ui::fillRounded(exp, 9.0f, Fade(BLACK, 0.28f), Fade(BLACK, 0.22f));
            drawCardExplanation(*inspected, Rectangle{exp.x + 8, exp.y + 6, exp.width - 16, exp.height - 10});
        } else {
            ui::textCentered("Selecione uma carta", inspBox.x + inspBox.width * 0.5f, inspBox.y + 220, 16, p.muted);
        }

        if (ui::button({30, 660, 170, 44}, "Voltar", true, ui::ButtonStyle::Secondary, 18) ||
            (backPressed() && !gallerySearch_.focused)) {
            gallerySearch_.focused = false;
            screen_ = Screen::Menu;
        } else if (backPressed() && gallerySearch_.focused) {
            gallerySearch_.focused = false;
        }
#endif
    }

    static std::string slugifyDeckId(const std::string& name, int fallbackIdx) {
        std::string slug = "custom_";
        for (const char ch : foldAsciiPt(name)) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) slug.push_back(ch);
            else if ((ch == ' ' || ch == '-' || ch == '_') && slug.back() != '_') slug.push_back('_');
        }
        if (slug.size() <= 7) slug += "deck_" + std::to_string(fallbackIdx);
        return slug;
    }

    void loadEditorFromDeck(const DeckDef* def) {
        editorDeleteConfirm_ = false;
        editorListScroll_ = 0.0f;
        editorCards_.clear();
        if (!def) {
            editorDeckId_.clear();
            editorName_.value = "Meu Deck " + std::to_string(customDecks_.size() + 1);
            editorLands_ = {LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::BluePlains, LandscapeType::BluePlains};
            editorHeroId_ = -1;
            return;
        }
        editorDeckId_ = def->id;
        editorName_.value = def->name;
        editorLands_ = def->landscapes;
        editorHeroId_ = def->heroId;
        for (const auto& [id, copies] : def->cards) {
            if (copies > 0) editorCards_[id] = std::min(copies, config::kMaxCopiesPerCard);
        }
    }

    void openDeckEditor(Screen returnTo, const std::string& editId) {
        editorReturn_ = returnTo;
        editorSearch_.value.clear();
        editorSearch_.focused = false;
        editorName_.focused = false;
        editorTypeFilter_ = 0;
        editorLandFilter_ = 0;
        editorPage_ = 0;
        editorHoverId_ = -1;
        const DeckDef* found = nullptr;
        if (!editId.empty()) {
            for (const DeckDef& d : customDecks_) {
                if (d.id == editId) { found = &d; break; }
            }
        } else if (!customDecks_.empty()) {
            found = &customDecks_.front();
        }
        loadEditorFromDeck(found);
        screen_ = Screen::DeckEditor;
    }

    void drawDeckEditor() {
        const auto& p = ui::pal();
        drawTitleScene(0.76f);
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        drawRibbon(vp.safeL + vp.safeW * 0.5f, 26.0f, "Editor de Decks", Color{236, 150, 52, 255}, 26);
        const float fullW = vp.safeW - 28.0f;
        const float rightW = std::clamp(fullW * 0.40f, 520.0f, 610.0f);
        const Rectangle leftBox{vp.safeL + 14.0f, 50.0f, fullW - rightW - 14.0f, 592.0f};
        const Rectangle rightBox{leftBox.x + leftBox.width + 14.0f, 50.0f, rightW, 592.0f};
        constexpr float edFilterH = 40.0f, edLandH = 36.0f, edChipFs = 15.5f;
        const int kCols = leftBox.width >= 820.0f ? 4 : 3;
        constexpr int kRows = 1;
        const bool uiLive = !zoomCard_;
#else
        drawRibbon(ui::kVirtualW * 0.5f, 30.0f, "Editor de Decks", Color{236, 150, 52, 255}, 23);
        const Rectangle leftBox{30, 56, 734, 594};
        const Rectangle rightBox{778, 56, 472, 594};
        constexpr float edFilterH = 30.0f, edLandH = 26.0f, edChipFs = 12.5f;
        constexpr int kCols = 4, kRows = 2;
        const bool uiLive = true;
#endif
        cartoonPanel(leftBox, Color{236, 150, 52, 255});
        cartoonPanel(rightBox, p.gold);

        // ----- Left panel: searchable playable card catalog
        const float searchW = std::min(250.0f, leftBox.width * 0.30f);
        drawSearchBox({leftBox.x + 14, leftBox.y + 12, searchW, edFilterH}, editorSearch_, "Buscar carta...");
        static constexpr std::array<const char*, 5> kEdTypes = {"Todos", "Criaturas", "Magias", "Constr.", "Heróis"};
        float tx = leftBox.x + 22 + searchW;
        const float typeSpan = leftBox.x + leftBox.width - 14 - tx;
        const float typeW = (typeSpan - 20.0f) / 5.0f;
        for (int i = 0; i < 5; ++i) {
            if (ui::button({tx, leftBox.y + 12, typeW, edFilterH}, kEdTypes[us(i)], uiLive,
                           editorTypeFilter_ == i ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, edChipFs)) {
                editorTypeFilter_ = i;
                editorPage_ = 0;
            }
            tx += typeW + 5.0f;
        }

        // Landscape filter row
        const float landY = leftBox.y + 12 + edFilterH + 8.0f;
        float lx = leftBox.x + 14;
        const float allW = 68.0f;
        if (ui::button({lx, landY, allW, edLandH}, "Todos", uiLive,
                       editorLandFilter_ == 0 ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, edChipFs - 1.0f)) {
            editorLandFilter_ = 0;
            editorPage_ = 0;
        }
        lx += allW + 4.0f;
        const float lw = (leftBox.width - 28 - allW - 4 - 7 * 4.0f) / 8.0f;
        for (int i = 1; i <= 8; ++i) {
            const LandscapeType lt = (i <= 7) ? kChoosable[us(i - 1)] : LandscapeType::Rainbow;
            const Rectangle cr{lx, landY, lw, edLandH};
            const Color lc = ui::landscapeColor(lt);
            const bool active = editorLandFilter_ == i;
            const bool hov = uiLive && ui::mouseIn(cr);
            ui::fillRounded(Rectangle{cr.x - 1.2f, cr.y - 1.2f, cr.width + 2.4f, cr.height + 2.4f}, 7.2f,
                            active ? p.gold : (hov ? Fade(p.gold, 0.7f) : kInk),
                            active ? p.gold : (hov ? Fade(p.gold, 0.7f) : kInk));
            ui::fillRounded(cr, 6.0f, ColorBrightness(lc, active ? 0.04f : (hov ? -0.14f : -0.32f)),
                            ColorBrightness(lc, active ? -0.14f : (hov ? -0.30f : -0.48f)));
            ui::textCentered(ui::fitWithEllipsis(shortLandscapeName(lt), lw - 6, edChipFs - 1.5f, true), cr.x + cr.width * 0.5f, cr.y + (edLandH - (edChipFs - 1.5f) * 1.15f) * 0.5f, edChipFs - 1.5f, WHITE, true);
            if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                audio_.play(ui::Sfx::Click);
                editorLandFilter_ = active ? 0 : i;
                editorPage_ = 0;
            }
            lx += lw + 4.0f;
        }

        // Build filtered catalog list (only playable creatures/spells/buildings + Heroes)
        std::vector<const Card*> pool;
        if (catalog_) {
            const std::string q = foldAsciiPt(editorSearch_.value);
            for (const Card& c : catalog_->cards) {
                const bool playableMain = (c.type == CardType::Creature && c.attack && c.defense) ||
                                          c.type == CardType::Spell || c.type == CardType::Building;
                const bool isHero = c.type == CardType::Hero;
                if (!playableMain && !isHero) continue;
                if (editorTypeFilter_ == 0 && isHero) continue; // Heroes live cleanly in the "Heróis" tab
                if (editorTypeFilter_ == 1 && c.type != CardType::Creature) continue;
                if (editorTypeFilter_ == 2 && c.type != CardType::Spell) continue;
                if (editorTypeFilter_ == 3 && c.type != CardType::Building) continue;
                if (editorTypeFilter_ == 4 && !isHero) continue;
                if (!isHero && !matchesLandFilter(c.landscape, editorLandFilter_)) continue;
                if (!cardMatchesQuery(c, q)) continue;
                pool.push_back(&c);
            }
            std::stable_sort(pool.begin(), pool.end(), [&](const Card* a, const Card* b) {
                const bool ha = deckArtIds_.count(a->id) > 0;
                const bool hb = deckArtIds_.count(b->id) > 0;
                if (ha != hb) return ha > hb;
                if (a->type != b->type) return static_cast<int>(a->type) < static_cast<int>(b->type);
                const int ca = a->cost.value_or(99), cb = b->cost.value_or(99);
                if (ca != cb) return ca < cb;
                return a->displayName() < b->displayName();
            });
        }

        const int kPerPage = kCols * kRows;
        const int pages = std::max(1, (static_cast<int>(pool.size()) + kPerPage - 1) / kPerPage);
        editorPage_ = std::clamp(editorPage_, 0, pages - 1);
        if (uiLive && ui::mouseIn(leftBox)) {
            const float w = GetMouseWheelMove();
            if (w < 0 && editorPage_ < pages - 1) ++editorPage_;
            else if (w > 0 && editorPage_ > 0) --editorPage_;
        }

#ifdef CW_MOBILE_LAYOUT
        const float gx = 16.0f, gy = 12.0f;
        const float gridTop = landY + edLandH + 14.0f;
        const float gridAvailH = (leftBox.y + leftBox.height - 64.0f) - gridTop - 44.0f; // room for "Ler" button below each card
        const float maxCw = (leftBox.width - 32.0f - (kCols - 1) * gx) / static_cast<float>(kCols);
        const float cw = std::min(maxCw, gridAvailH * (5.0f / 7.0f));
        const float ch = cw * 1.4f;
        const float startX = leftBox.x + (leftBox.width - (kCols * cw + (kCols - 1) * gx)) * 0.5f;
        const float startY = gridTop + std::max(0.0f, (gridAvailH - ch) * 0.5f);
#else
        const float cw = 156.0f, ch = 216.0f, gx = 16.0f, gy = 14.0f;
        const float startX = leftBox.x + (leftBox.width - (kCols * cw + (kCols - 1) * gx)) * 0.5f;
        const float startY = leftBox.y + 92.0f;
#endif
        const int base = editorPage_ * kPerPage;
        for (int i = base; i < std::min<int>(static_cast<int>(pool.size()), base + kPerPage * 2); ++i) {
            ui::prefetchCard(*images_, *pool[us(i)]);
        }

        for (int i = 0; i < kPerPage; ++i) {
            const int idx = base + i;
            if (idx >= static_cast<int>(pool.size())) break;
            const Card& c = *pool[us(idx)];
            const Rectangle r{startX + static_cast<float>(i % kCols) * (cw + gx), startY + static_cast<float>(i / kCols) * (ch + gy), cw, ch};
            const bool hov = uiLive && ui::mouseIn(r);
            const int have = (c.type == CardType::Hero) ? (editorHeroId_ == c.id ? 1 : 0) : (editorCards_.count(c.id) ? editorCards_[c.id] : 0);
            const Rectangle dr{r.x, r.y - (hov ? 5.0f : 0.0f), r.width, r.height};
            ui::CardView v;
            v.card = &c;
            v.highlighted = hov || have > 0;
            v.highlightColor = have > 0 ? p.gold : p.teal;
            v.showFallbackTitle = true;
            ui::drawCard(*images_, v, dr, cw > 170.0f ? ui::CardStyle::Large : ui::CardStyle::Mini);
            if (have > 0) {
                const std::string badge = c.type == CardType::Hero ? "HERÓI" : (std::to_string(have) + "/3");
                const float bFs = cw > 170.0f ? 16.5f : 12.5f;
                const float bw = ui::textWidth(badge, bFs, true) + 16.0f;
                const Rectangle pill{dr.x + dr.width - bw - 6.0f, dr.y + 6.0f, bw, bFs + 11.0f};
                ui::fillRounded(grow(pill, 1.5f), 8.0f, kInk, kInk);
                ui::fillRounded(pill, 7.0f, have >= 3 || c.type == CardType::Hero ? p.gold : p.success,
                                ColorBrightness(have >= 3 || c.type == CardType::Hero ? p.gold : p.success, -0.15f));
                ui::textCentered(badge, pill.x + pill.width * 0.5f, pill.y + 4.0f, bFs, Color{30, 18, 6, 255}, true);
            }
#ifdef CW_MOBILE_LAYOUT
            // Dedicated "Ler" button right under each huge catalog card so players can read effects before adding!
            if (ui::button({r.x, r.y + r.height + 6.0f, r.width, 36.0f}, "Ler carta", uiLive, ui::ButtonStyle::Secondary, 16.5f)) {
                openCardZoom(c);
            }
#endif
            if (hov) {
                std::string tip = c.displayName() + " (" + std::string(ptName(c.type));
                if (c.type != CardType::Hero) tip += " · " + std::string(ptName(c.landscape)) + " · custo " + std::to_string(c.cost.value_or(0));
                tip += "): " + (c.displayAbility().empty() ? "sem habilidade" : c.displayAbility());
                ui::tooltip(tip, ui::mouse());
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    if (c.type == CardType::Hero) {
                        editorHeroId_ = (editorHeroId_ == c.id) ? -1 : c.id;
                        audio_.play(ui::Sfx::Click);
                    } else if (have < config::kMaxCopiesPerCard) {
                        editorCards_[c.id] = have + 1;
                        audio_.play(ui::Sfx::Click);
                    } else {
                        toast("Limite de 3 cópias atingido para " + c.displayName());
                    }
                } else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                    if (c.type == CardType::Hero && editorHeroId_ == c.id) {
                        editorHeroId_ = -1;
                        audio_.play(ui::Sfx::Click);
                    } else if (have > 1) {
                        editorCards_[c.id] = have - 1;
                        audio_.play(ui::Sfx::Click);
                    } else if (have == 1) {
                        editorCards_.erase(c.id);
                        audio_.play(ui::Sfx::Click);
                    }
                }
            }
        }

#ifdef CW_MOBILE_LAYOUT
        const float lpy = leftBox.y + leftBox.height - 54.0f;
        if (ui::button({leftBox.x + 16, lpy, 70, 42}, "<", uiLive && editorPage_ > 0, ui::ButtonStyle::Secondary, 22)) --editorPage_;
        if (ui::button({leftBox.x + 94, lpy, 70, 42}, ">", uiLive && editorPage_ < pages - 1, ui::ButtonStyle::Secondary, 22)) ++editorPage_;
        ui::text("Pág. " + std::to_string(editorPage_ + 1) + "/" + std::to_string(pages) + " (" + std::to_string(pool.size()) + ")", leftBox.x + 176, lpy + 9, 19.0f, p.text, true);
        ui::textRight("Toque na carta: +1", leftBox.x + leftBox.width - 16, lpy + 10, 17.5f, p.gold, true);
#else
        const float lpy = leftBox.y + leftBox.height - 40.0f;
        if (ui::button({leftBox.x + 18, lpy, 40, 28}, "<", editorPage_ > 0, ui::ButtonStyle::Secondary, 15)) --editorPage_;
        if (ui::button({leftBox.x + 64, lpy, 40, 28}, ">", editorPage_ < pages - 1, ui::ButtonStyle::Secondary, 15)) ++editorPage_;
        ui::text("Página " + std::to_string(editorPage_ + 1) + "/" + std::to_string(pages) + " (" + std::to_string(pool.size()) + ")", leftBox.x + 114, lpy + 5, 13.5f, p.text, true);
        ui::textRight("Clique esq: +1  •  Clique dir: -1", leftBox.x + leftBox.width - 18, lpy + 6, 12.5f, p.muted);
#endif

        // ----- Right panel: current custom deck editor
        const float rx = rightBox.x + 18.0f;
        const float rw = rightBox.width - 36.0f;
        int curSavedIdx = -1;
        for (int i = 0; i < static_cast<int>(customDecks_.size()); ++i) {
            if (!editorDeckId_.empty() && customDecks_[us(i)].id == editorDeckId_) { curSavedIdx = i; break; }
        }
#ifdef CW_MOBILE_LAYOUT
        // Touch-sized right panel header, name, 4 landscape pickers, hero bar & stats
        if (ui::button({rx, rightBox.y + 12, 108, 38}, "+ Novo", uiLive, ui::ButtonStyle::Secondary, 17.5f)) {
            loadEditorFromDeck(nullptr);
        }
        const bool hasSaved = !customDecks_.empty();
        if (ui::button({rx + 116, rightBox.y + 12, 46, 38}, "<", uiLive && hasSaved, ui::ButtonStyle::Secondary, 19.0f)) {
            const int next = (curSavedIdx <= 0) ? (static_cast<int>(customDecks_.size()) - 1) : (curSavedIdx - 1);
            loadEditorFromDeck(&customDecks_[us(next)]);
        }
        if (ui::button({rx + 168, rightBox.y + 12, 46, 38}, ">", uiLive && hasSaved, ui::ButtonStyle::Secondary, 19.0f)) {
            const int next = (curSavedIdx < 0 || curSavedIdx + 1 >= static_cast<int>(customDecks_.size())) ? 0 : (curSavedIdx + 1);
            loadEditorFromDeck(&customDecks_[us(next)]);
        }
        const std::string slotTag = curSavedIdx >= 0
            ? ("Salvo " + std::to_string(curSavedIdx + 1) + "/" + std::to_string(customDecks_.size()))
            : "Novo deck";
        ui::text(slotTag, rx + 224, rightBox.y + 20, 18.0f, p.muted, true);
        if (curSavedIdx >= 0) {
            const char* delLbl = editorDeleteConfirm_ ? "Confirmar?" : "Excluir";
            if (ui::button({rx + rw - 118, rightBox.y + 12, 118, 38}, delLbl, uiLive, ui::ButtonStyle::Danger, 16.5f)) {
                if (editorDeleteConfirm_) {
                    const std::string goneName = customDecks_[us(curSavedIdx)].name;
                    customDecks_.erase(customDecks_.begin() + curSavedIdx);
                    saveCustomDecks(dataDir_ / "custom_decks.json", customDecks_);
                    loadDecks();
                    loadEditorFromDeck(customDecks_.empty() ? nullptr : &customDecks_.front());
                    toast("Deck removido: " + goneName, false);
                } else {
                    editorDeleteConfirm_ = true;
                }
            }
        }

        ui::text("Nome:", rx, rightBox.y + 66, 18.5f, p.muted, true);
        drawSearchBox({rx + 70, rightBox.y + 58, rw - 70, 40}, editorName_, "Nome do baralho...");

        ui::text("Terrenos (toque para alternar):", rx, rightBox.y + 106, 16.0f, p.muted, true);
        const float lcw = (rw - 18.0f) / 4.0f;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Rectangle cr{rx + static_cast<float>(i) * (lcw + 6.0f), rightBox.y + 130, lcw, 38};
            const LandscapeType lt = editorLands_[us(i)];
            const Color lc = ui::landscapeColor(lt);
            const bool hov = uiLive && ui::mouseIn(cr);
            ui::fillRounded(Rectangle{cr.x - 1.2f, cr.y - 1.2f, cr.width + 2.4f, cr.height + 2.4f}, 7.2f, hov ? p.gold : kInk, hov ? p.gold : kInk);
            ui::fillRounded(cr, 6.0f, ColorBrightness(lc, hov ? -0.10f : -0.24f), ColorBrightness(lc, hov ? -0.26f : -0.42f));
            ui::textCentered(ui::fitWithEllipsis(std::to_string(i + 1) + "·" + shortLandscapeName(lt), lcw - 8.0f, 15.0f, true),
                             cr.x + cr.width * 0.5f, cr.y + 10.0f, 15.0f, WHITE, true);
            if (hov) {
                auto cycle = [&](int delta) {
                    int idx = 0;
                    for (int k = 0; k < 7; ++k) if (kChoosable[us(k)] == lt) { idx = k; break; }
                    editorLands_[us(i)] = kChoosable[us((idx + delta + 7) % 7)];
                    audio_.play(ui::Sfx::Click);
                };
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cycle(1);
                else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) cycle(-1);
            }
        }

        const Card* heroCard = editorHeroId_ >= 0 ? findCardById(editorHeroId_) : nullptr;
        const Rectangle heroBar{rx, rightBox.y + 176, rw, 36};
        ui::fillRounded(heroBar, 7.0f, Fade(p.gold, heroCard ? 0.14f : 0.05f), Fade(p.gold, heroCard ? 0.08f : 0.03f));
        DrawRectangleRoundedLinesEx(heroBar, 0.35f, 8, 1.0f, Fade(p.gold, heroCard ? 0.45f : 0.22f));
        ui::text(heroCard ? ("Herói: " + ui::fitWithEllipsis(heroCard->displayName(), rw - 160, 17.5f, true))
                          : "Sem Herói (use aba Heróis ao lado)",
                 heroBar.x + 12, heroBar.y + 8.0f, 17.5f, heroCard ? p.gold : p.muted, heroCard != nullptr);
        if (heroCard && ui::button({heroBar.x + heroBar.width - 96, heroBar.y + 3, 92, 30}, "Limpar", uiLive, ui::ButtonStyle::Secondary, 15.0f)) {
            editorHeroId_ = -1;
        }
        const float statsY = rightBox.y + 220.0f;
        const float listTopY = rightBox.y + 266.0f;
#else
        // Deck selector strip
        if (ui::button({rx, rightBox.y + 14, 72, 28}, "+ Novo", true, ui::ButtonStyle::Secondary, 13.0f)) {
            loadEditorFromDeck(nullptr);
        }
        const bool hasSaved = !customDecks_.empty();
        if (ui::button({rx + 78, rightBox.y + 14, 30, 28}, "<", hasSaved, ui::ButtonStyle::Secondary, 14.0f)) {
            const int next = (curSavedIdx <= 0) ? (static_cast<int>(customDecks_.size()) - 1) : (curSavedIdx - 1);
            loadEditorFromDeck(&customDecks_[us(next)]);
        }
        if (ui::button({rx + 112, rightBox.y + 14, 30, 28}, ">", hasSaved, ui::ButtonStyle::Secondary, 14.0f)) {
            const int next = (curSavedIdx < 0 || curSavedIdx + 1 >= static_cast<int>(customDecks_.size())) ? 0 : (curSavedIdx + 1);
            loadEditorFromDeck(&customDecks_[us(next)]);
        }
        const std::string slotTag = curSavedIdx >= 0
            ? ("Salvo " + std::to_string(curSavedIdx + 1) + "/" + std::to_string(customDecks_.size()))
            : "Novo deck";
        ui::text(slotTag, rx + 152, rightBox.y + 20, 13.5f, p.muted, true);
        if (curSavedIdx >= 0) {
            const char* delLbl = editorDeleteConfirm_ ? "Confirmar?" : "Excluir";
            if (ui::button({rx + rw - 92, rightBox.y + 14, 92, 28}, delLbl, true, ui::ButtonStyle::Danger, 12.5f)) {
                if (editorDeleteConfirm_) {
                    const std::string goneName = customDecks_[us(curSavedIdx)].name;
                    customDecks_.erase(customDecks_.begin() + curSavedIdx);
                    saveCustomDecks(dataDir_ / "custom_decks.json", customDecks_);
                    loadDecks();
                    loadEditorFromDeck(customDecks_.empty() ? nullptr : &customDecks_.front());
                    toast("Deck removido: " + goneName, false);
                } else {
                    editorDeleteConfirm_ = true;
                }
            }
        }

        // Deck name field
        ui::text("Nome:", rx, rightBox.y + 56, 14.5f, p.muted, true);
        drawSearchBox({rx + 56, rightBox.y + 50, rw - 56, 30}, editorName_, "Nome do baralho...");

        // 4 Landscape pickers
        ui::text("Terrenos (faixas 1 a 4 — clique esq/dir para mudar):", rx, rightBox.y + 88, 12.5f, p.muted, true);
        const float lcw = (rw - 18.0f) / 4.0f;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Rectangle cr{rx + static_cast<float>(i) * (lcw + 6.0f), rightBox.y + 108, lcw, 28};
            const LandscapeType lt = editorLands_[us(i)];
            const Color lc = ui::landscapeColor(lt);
            const bool hov = ui::mouseIn(cr);
            ui::fillRounded(Rectangle{cr.x - 1.2f, cr.y - 1.2f, cr.width + 2.4f, cr.height + 2.4f}, 7.2f, hov ? p.gold : kInk, hov ? p.gold : kInk);
            ui::fillRounded(cr, 6.0f, ColorBrightness(lc, hov ? -0.10f : -0.24f), ColorBrightness(lc, hov ? -0.26f : -0.42f));
            ui::textCentered(std::to_string(i + 1) + " · " + shortLandscapeName(lt), cr.x + cr.width * 0.5f, cr.y + 6.5f, 11.5f, WHITE, true);
            if (hov) {
                ui::tooltip("Faixa " + std::to_string(i + 1) + ": " + std::string(ptName(lt)) + " • clique para alternar terreno", ui::mouse());
                auto cycle = [&](int delta) {
                    int idx = 0;
                    for (int k = 0; k < 7; ++k) if (kChoosable[us(k)] == lt) { idx = k; break; }
                    editorLands_[us(i)] = kChoosable[us((idx + delta + 7) % 7)];
                    audio_.play(ui::Sfx::Click);
                };
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cycle(1);
                else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) cycle(-1);
            }
        }

        // Hero bar
        const Card* heroCard = editorHeroId_ >= 0 ? findCardById(editorHeroId_) : nullptr;
        const Rectangle heroBar{rx, rightBox.y + 144, rw, 28};
        ui::fillRounded(heroBar, 7.0f, Fade(p.gold, heroCard ? 0.14f : 0.05f), Fade(p.gold, heroCard ? 0.08f : 0.03f));
        DrawRectangleRoundedLinesEx(heroBar, 0.35f, 8, 1.0f, Fade(p.gold, heroCard ? 0.45f : 0.22f));
        ui::text(heroCard ? ("Herói: " + ui::fitWithEllipsis(heroCard->displayName(), rw - 132, 13.5f, true))
                          : "Sem Herói (selecione na aba Heróis ao lado)",
                 heroBar.x + 10, heroBar.y + 6.5f, 13.5f, heroCard ? p.gold : p.muted, heroCard != nullptr);
        if (heroCard && ui::button({heroBar.x + heroBar.width - 74, heroBar.y + 2, 72, 24}, "Limpar", true, ui::ButtonStyle::Secondary, 11.5f)) {
            editorHeroId_ = -1;
        }
        const float statsY = rightBox.y + 180.0f;
        const float listTopY = rightBox.y + 222.0f;
#endif

        // Deck totals & landscape requirement check
        int totalCards = 0, nCreat = 0, nSpell = 0, nBuild = 0, badLand = 0;
        std::vector<std::pair<const Card*, int>> rows;
        for (const auto& [id, cnt] : editorCards_) {
            if (cnt <= 0) continue;
            const Card* c = findCardById(id);
            if (!c) continue;
            totalCards += cnt;
            if (c->type == CardType::Creature) nCreat += cnt;
            else if (c->type == CardType::Spell) nSpell += cnt;
            else if (c->type == CardType::Building) nBuild += cnt;
            if (!Game::meetsLandscapeRequirement(editorLands_, *c)) badLand += cnt;
            rows.push_back({c, cnt});
        }
        std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
            if (a.first->type != b.first->type) return static_cast<int>(a.first->type) < static_cast<int>(b.first->type);
            const int ca = a.first->cost.value_or(0), cb = b.first->cost.value_or(0);
            if (ca != cb) return ca < cb;
            return a.first->displayName() < b.first->displayName();
        });

        const bool sizeOk = totalCards >= config::kMinDeckSize;
        const Color cntCol = sizeOk ? p.success : p.warning;
#ifdef CW_MOBILE_LAYOUT
        ui::text("Cartas: " + std::to_string(totalCards) + " / " + std::to_string(config::kMinDeckSize), rx, statsY, 19.0f, cntCol, true);
        ui::textRight("Criat. " + std::to_string(nCreat) + " · Mag. " + std::to_string(nSpell) + " · Const. " + std::to_string(nBuild),
                      rx + rw, statsY + 3.0f, 15.5f, p.muted, true);
        if (badLand > 0) {
            ui::text(std::to_string(badLand) + " carta(s) pedem mais terrenos do que os 4 escolhidos!",
                     rx, statsY + 24.0f, 14.5f, p.warning, true);
        } else {
            ui::text(sizeOk ? "Baralho válido! Pronto para salvar e jogar." : "Toque nas cartas à esquerda para adicionar.",
                     rx, statsY + 24.0f, 14.5f, sizeOk ? p.success : p.muted);
        }
        const Rectangle listArea{rx, listTopY, rw, (rightBox.y + rightBox.height - 64.0f) - listTopY};
#else
        ui::text("Cartas: " + std::to_string(totalCards) + " / " + std::to_string(config::kMinDeckSize), rx, statsY, 15.0f, cntCol, true);
        ui::textRight("Criat. " + std::to_string(nCreat) + " · Mag. " + std::to_string(nSpell) + " · Const. " + std::to_string(nBuild),
                      rx + rw, statsY + 2.0f, 12.5f, p.muted, true);
        if (badLand > 0) {
            ui::text(std::to_string(badLand) + " carta(s) pedem mais terrenos do tipo dela do que os 4 escolhidos!",
                     rx, statsY + 21.0f, 11.5f, p.warning, true);
        } else {
            ui::text(sizeOk ? "Baralho válido! Pronto para salvar e jogar." : "Adicione mais cartas clicando no catálogo à esquerda.",
                     rx, statsY + 21.0f, 11.5f, sizeOk ? p.success : p.muted);
        }
        const Rectangle listArea{rx, listTopY, rw, rightBox.height - 286};
#endif
        ui::fillRounded(listArea, 8.0f, Fade(BLACK, 0.25f), Fade(BLACK, 0.20f));
        DrawRectangleRoundedLinesEx(listArea, 0.04f, 8, 1.0f, Fade(p.line, 0.35f));
#ifdef CW_MOBILE_LAYOUT
        const float rowH = 46.0f;
        constexpr float edBtnW = 44.0f, edBtnH = 38.0f, edFs = 19.5f;
#else
        const float rowH = 26.0f;
        constexpr float edBtnW = 22.0f, edBtnH = 22.0f, edFs = 13.0f;
#endif
        const float totalH = static_cast<float>(rows.size()) * rowH + 8.0f;
        const float maxScroll = std::max(0.0f, totalH - listArea.height);
        const float edDelta = (uiLive && ui::mouseIn(listArea) ? GetMouseWheelMove() * 34.0f : 0.0f) + (uiLive ? touchScrollDelta(listArea) : 0.0f);
        editorListScroll_ = std::clamp(editorListScroll_ + edDelta, -maxScroll, 0.0f);

        ui::beginClip(listArea);
        if (rows.empty()) {
            ui::textCentered("Nenhuma carta no baralho ainda.", listArea.x + listArea.width * 0.5f, listArea.y + listArea.height * 0.45f, edFs, p.muted);
        }
        int deltaId = -1, deltaSign = 0;
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const Card& c = *rows[i].first;
            const int cnt = rows[i].second;
            const float ry = listArea.y + 4.0f + editorListScroll_ + static_cast<float>(i) * rowH;
            if (ry + rowH < listArea.y || ry > listArea.y + listArea.height) continue;
            const Rectangle row{listArea.x + 4, ry, listArea.width - 8, rowH - 2};
            const bool hov = uiLive && ui::mouseIn(listArea) && ui::mouseIn(row);
            if (hov) ui::fillRounded(row, 6.0f, Fade(p.gold, 0.14f), Fade(p.gold, 0.08f));
            else if (i % 2 == 0) ui::fillRounded(row, 6.0f, Fade(WHITE, 0.035f), Fade(WHITE, 0.02f));
            const bool landOk = Game::meetsLandscapeRequirement(editorLands_, c);
            DrawCircleV({row.x + 12, row.y + row.height * 0.5f}, 5.5f, ui::landscapeColor(c.landscape));
            ui::text(std::to_string(c.cost.value_or(0)), row.x + 24, row.y + (row.height - edFs * 1.15f) * 0.5f, edFs - 0.5f, p.gold, true);
            const float ctrlSpan = edBtnW * 2.0f + 48.0f;
            ui::text(ui::fitWithEllipsis(c.displayName(), row.width - ctrlSpan - 50.0f, edFs, true), row.x + 48, row.y + (row.height - edFs * 1.15f) * 0.5f, edFs, landOk ? p.text : p.warning, true);
            const float btnY = row.y + (row.height - edBtnH) * 0.5f;
            if (ui::button({row.x + row.width - ctrlSpan, btnY, edBtnW, edBtnH}, "-", uiLive, ui::ButtonStyle::Secondary, edFs + 2.0f)) { deltaId = c.id; deltaSign = -1; }
            ui::textCentered(std::to_string(cnt) + "×", row.x + row.width - edBtnW - 24.0f, row.y + (row.height - edFs * 1.15f) * 0.5f, edFs, p.gold, true);
            if (ui::button({row.x + row.width - edBtnW - 4.0f, btnY, edBtnW, edBtnH}, "+", uiLive && cnt < config::kMaxCopiesPerCard, ui::ButtonStyle::Secondary, edFs + 2.0f)) { deltaId = c.id; deltaSign = 1; }
            if (hov) {
                ui::tooltip(c.displayName() + (landOk ? "" : " [exige mais terrenos!]") + ": " +
                            (c.displayAbility().empty() ? "sem habilidade" : c.displayAbility()), ui::mouse());
            }
        }
        ui::endClip();
        if (deltaId >= 0) {
            const int cur = editorCards_[deltaId];
            if (deltaSign < 0) {
                if (cur <= 1) editorCards_.erase(deltaId);
                else editorCards_[deltaId] = cur - 1;
            } else if (cur < config::kMaxCopiesPerCard) {
                editorCards_[deltaId] = cur + 1;
            }
        }

        // Bottom actions inside right panel
#ifdef CW_MOBILE_LAYOUT
        const float by = rightBox.y + rightBox.height - 54.0f;
        if (ui::button({rx, by, 148, 44}, "Limpar", uiLive && !editorCards_.empty(), ui::ButtonStyle::Secondary, 19.0f)) {
            editorCards_.clear();
            editorHeroId_ = -1;
            editorDeleteConfirm_ = false;
        }
        const bool canSave = uiLive && sizeOk && !editorName_.value.empty();
        if (ui::button({rx + 160, by, rw - 160, 44}, "Salvar deck", canSave, ui::ButtonStyle::Primary, 20.5f, canSave)) {
#else
        const float by = rightBox.y + rightBox.height - 44.0f;
        if (ui::button({rx, by, 124, 34}, "Limpar", !editorCards_.empty(), ui::ButtonStyle::Secondary, 14.5f)) {
            editorCards_.clear();
            editorHeroId_ = -1;
            editorDeleteConfirm_ = false;
        }
        const bool canSave = sizeOk && !editorName_.value.empty();
        if (ui::button({rx + 136, by, rw - 136, 34}, "Salvar deck", canSave, ui::ButtonStyle::Primary, 16.0f, canSave)) {
#endif
            DeckDef def;
            def.name = editorName_.value;
            def.id = editorDeckId_.empty() ? slugifyDeckId(def.name, static_cast<int>(customDecks_.size()) + 1) : editorDeckId_;
            if (editorDeckId_.empty()) {
                // Avoid id collision with an existing custom deck
                std::string uniqueId = def.id;
                int suffix = 2;
                while (std::any_of(customDecks_.begin(), customDecks_.end(), [&](const DeckDef& x) { return x.id == uniqueId; })) {
                    uniqueId = def.id + "_" + std::to_string(suffix++);
                }
                def.id = uniqueId;
            }
            def.set = "Deck personalizado";
            def.product = "Meus Decks";
            def.collection = "custom";
            def.format = "duel";
            def.status = "full-list";
            def.evidence = "custom";
            def.verified = false;
            def.heroId = editorHeroId_;
            def.landscapes = editorLands_;
            for (const auto& [id, cnt] : editorCards_) if (cnt > 0) def.cards.push_back({id, cnt});

            const BuiltDeck check = buildDeck(def, catalog_->cards);
            if (!check.error.empty()) {
                toast("Deck inválido: " + check.error);
            } else {
                bool replaced = false;
                for (DeckDef& existing : customDecks_) {
                    if (existing.id == def.id) { existing = def; replaced = true; break; }
                }
                if (!replaced) customDecks_.push_back(def);
                editorDeckId_ = def.id;
                editorDeleteConfirm_ = false;
                if (saveCustomDecks(dataDir_ / "custom_decks.json", customDecks_)) {
                    loadDecks();
                    // Select the newly saved deck in Setup when returning there
                    for (int k = 0; k < static_cast<int>(decks_.size()); ++k) {
                        if (decks_[us(k)].def.id == def.id) {
                            chosen_[0] = k;
                            viewDeck_[0] = k;
                            laneOrder_[0] = decks_[us(k)].landscapes;
                            break;
                        }
                    }
                    toast("Deck \"" + def.name + "\" salvo com sucesso!", false);
                } else {
                    toast("Não foi possível salvar data/custom_decks.json");
                }
            }
        }

#ifdef CW_MOBILE_LAYOUT
        if (uiLive && (ui::button({leftBox.x, 650, 230, 58}, "Voltar", true, ui::ButtonStyle::Secondary, 24) ||
            (backPressed() && !editorSearch_.focused && !editorName_.focused))) {
#else
        if (ui::button({30, 660, 170, 44}, "Voltar", true, ui::ButtonStyle::Secondary, 18) ||
            (backPressed() && !editorSearch_.focused && !editorName_.focused)) {
#endif
            editorSearch_.focused = editorName_.focused = false;
            screen_ = editorReturn_;
        } else if (backPressed()) {
            editorSearch_.focused = editorName_.focused = false;
        }
    }

    void drawSetup() {
        const auto& p = ui::pal();
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float cx = vp.safeL + vp.safeW * 0.5f;
        drawRibbon(cx, 28, vsBot() ? "Partida contra o Bot" : "Partida para dois jogadores", vsBot() ? Color{92, 196, 92, 255} : Color{74, 150, 236, 255}, 27);
        const float colGap = 20.0f;
        const float colW = (vp.safeW - 28.0f - colGap) * 0.5f;
        const Rectangle left{vp.safeL + 14.0f, 58.0f, colW, 574.0f}, right{vp.safeL + 14.0f + colW + colGap, 58.0f, colW, 574.0f};
        if (vsBot()) {
            drawSetupColumn(0, left, "Você", false);
            drawSetupColumn(1, right, "Bot", true);
        } else {
            drawSetupColumn(0, left, "Jogador 1", false);
            drawSetupColumn(1, right, "Jogador 2", false);
        }
        const bool ready = chosen_[0] >= 0 && (vsBot() || chosen_[1] >= 0);
        if (ui::button({left.x, 642, 234, 64}, "Voltar", true, ui::ButtonStyle::Secondary, 25)) screen_ = Screen::Menu;
        if (!ready) ui::textCentered("Escolha um deck para cada jogador", cx, 662, 20, p.muted, true);
        if (ui::button({right.x + right.width - 348, 642, 348, 64}, "Começar partida", ready, ui::ButtonStyle::Primary, 27, ready)) startMatch();
#else
        drawRibbon(ui::kVirtualW / 2, 36, vsBot() ? "Partida contra o Bot" : "Partida para dois jogadores", vsBot() ? Color{92, 196, 92, 255} : Color{74, 150, 236, 255}, 24);
        const Rectangle left{60, 74, 560, 496}, right{660, 74, 560, 496};
        if (vsBot()) {
            drawSetupColumn(0, left, "Você", false);
            drawSetupColumn(1, right, "Bot", true);
        } else {
            drawSetupColumn(0, left, "Jogador 1", false);
            drawSetupColumn(1, right, "Jogador 2", false);
        }
        const Rectangle notePill{60, 580, 1160, 44};
        ui::fillRounded(Rectangle{notePill.x - 1.5f, notePill.y - 1.5f, notePill.width + 3.0f, notePill.height + 3.0f}, 12.5f, Fade(kInk, 0.85f), Fade(kInk, 0.85f));
        ui::fillRounded(notePill, 11.0f, Fade(Color{42, 30, 56, 255}, 0.86f), Fade(Color{30, 21, 42, 255}, 0.90f));
        ui::wrapped("Cada deck tem 40 cartas e 4 terrenos (clique em dois terrenos abaixo do deck para reordenar as faixas 1 a 4). Uma carta de custo N exige N terrenos do tipo dela.",
                    notePill.x + 16, notePill.y + 6, notePill.width - 32, 13.5f, p.muted, 2);

        const bool ready = chosen_[0] >= 0 && (vsBot() || chosen_[1] >= 0);
        if (ui::button({60, 638, 170, 48}, "Voltar", true, ui::ButtonStyle::Secondary)) screen_ = Screen::Menu;
        if (!ready) ui::textRight("Escolha um deck para cada jogador", 960, 653, 15, p.muted);
        if (ui::button({980, 638, 240, 48}, "Começar partida", ready, ui::ButtonStyle::Primary, 21, ready)) startMatch();
#endif
    }

    void drawFormatButtons(float x, float y, float width, bool hosted) {
        constexpr std::array formats{MatchFormat::Duel, MatchFormat::ThreeWay, MatchFormat::FourWay, MatchFormat::Doubles};
        const float buttonWidth = (width - 24) / 4;
        const MatchFormat selected = hosted ? online_.format() : lobbyFormat_;
#ifdef CW_MOBILE_LAYOUT
        constexpr float bh = 46.0f, bfs = 18.5f;
#else
        constexpr float bh = 34.0f, bfs = 15.0f;
#endif
        for (const MatchFormat format : formats) {
            const bool available = !hosted || online_.approvedCount() < seatsFor(format);
            if (ui::button({x, y, buttonWidth, bh}, formatName(format), available,
                           selected == format ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, bfs)) {
                lobbyFormat_ = format;
                if (hosted) online_.setFormat(format);
            }
            x += buttonWidth + 8;
        }
    }

    void drawHostedRoom(Rectangle box) {
        const auto& p = ui::pal();
        const float x = box.x + 22, w = box.width - 44;
        const int required = seatsFor(online_.format());
        const int current = online_.approvedCount() + 1;
#ifdef CW_MOBILE_LAYOUT
        ui::text("Sala de " + names_[0].value, x, box.y + 16, 26, p.gold, true);
        ui::textRight(std::to_string(current) + " / " + std::to_string(required) + " confirmados", x + w, box.y + 24, 19, p.text, true);
        drawFormatButtons(x, box.y + 56, w, true);
        ui::text("Pedidos de entrada e jogadores", x, box.y + 114, 20, p.text, true);
        float y = box.y + 146;
        const auto guests = online_.guests();
        if (guests.empty()) {
            ui::text("Os pedidos de entrada aparecem aqui.", x, y + 6, 19, p.muted);
        }
        for (const LobbyGuest& guest : guests) {
            const Rectangle row{x, y, w, 58};
            ui::fillRounded(row, 10.0f, Color{34, 24, 50, 235}, Color{44, 31, 64, 235});
            DrawRectangleRoundedLinesEx(row, 0.36f, 8, 1.0f, Fade(p.line, 0.38f));
            ui::text(ui::fitWithEllipsis(guest.name, w - 270, 20, true), x + 12, y + 6, 20, p.text, true);
            const std::string detail = decks_[us(guest.deck)].name + (guest.approved ? " · aprovado" : " · aguardando");
            ui::text(ui::fitWithEllipsis(detail, w - 270, 16), x + 12, y + 32, 16, guest.approved ? p.success : p.muted);
            if (!guest.approved) {
                if (ui::button({x + w - 244, y + 9, 114, 40}, "Aceitar", current < required, ui::ButtonStyle::Primary, 17)) online_.approve(guest.id);
            } else if (online_.format() == MatchFormat::Doubles) {
                const bool partner = guest.id == online_.partnerId();
                if (ui::button({x + w - 276, y + 9, 146, 40}, partner ? "Sua dupla" : "Fazer dupla", true,
                               partner ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 16.5f)) online_.choosePartner(guest.id);
            }
            if (ui::button({x + w - 120, y + 9, 114, 40}, guest.approved ? "Remover" : "Recusar", true, ui::ButtonStyle::Danger, 17)) online_.reject(guest.id);
            y += 66;
        }
        if (ui::button({x, box.y + box.height - 68, 210, 54}, "Fechar sala", true, ui::ButtonStyle::Secondary, 21)) online_.leave();
        if (ui::button({x + w - 260, box.y + box.height - 68, 260, 54}, "Começar partida", online_.canStart(), ui::ButtonStyle::Primary, 22)) online_.startMatch();
#else
        ui::text("Sala de " + names_[0].value, x, box.y + 18, 23, p.gold, true);
        ui::textRight(std::to_string(current) + " / " + std::to_string(required) + " confirmados", x + w, box.y + 25, 15, p.text, true);
        drawFormatButtons(x, box.y + 56, w, true);
        ui::text("Pedidos de entrada e jogadores", x, box.y + 101, 16, p.text, true);
        float y = box.y + 128;
        const auto guests = online_.guests();
        if (guests.empty()) {
            ui::text("Os pedidos de entrada aparecem aqui.", x, y + 5, 15, p.muted);
        }
        for (const LobbyGuest& guest : guests) {
            const Rectangle row{x, y, w, 46};
            ui::fillRounded(row, 10.0f, Color{34, 24, 50, 235}, Color{44, 31, 64, 235});
            DrawRectangleRoundedLinesEx(row, 0.36f, 8, 1.0f, Fade(p.line, 0.38f));
            ui::text(ui::fitWithEllipsis(guest.name, 245, 15, true), x + 12, y + 6, 15, p.text, true);
            const std::string detail = decks_[us(guest.deck)].name + (guest.approved ? " · aprovado" : " · aguardando");
            ui::text(ui::fitWithEllipsis(detail, 246, 12), x + 12, y + 25, 12, guest.approved ? p.success : p.muted);
            if (!guest.approved) {
                if (ui::button({x + w - 198, y + 6, 92, 30}, "Aceitar", current < required, ui::ButtonStyle::Primary, 13)) online_.approve(guest.id);
            } else if (online_.format() == MatchFormat::Doubles) {
                const bool partner = guest.id == online_.partnerId();
                if (ui::button({x + w - 226, y + 6, 120, 30}, partner ? "Sua dupla" : "Fazer dupla", true,
                               partner ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 13)) online_.choosePartner(guest.id);
            }
            if (ui::button({x + w - 98, y + 6, 92, 30}, guest.approved ? "Remover" : "Recusar", true, ui::ButtonStyle::Danger, 13)) online_.reject(guest.id);
            y += 52;
        }
        if (ui::button({x, box.y + 416, 182, 40}, "Fechar sala", true, ui::ButtonStyle::Secondary, 16)) online_.leave();
        if (ui::button({x + w - 214, box.y + 416, 214, 40}, "Começar partida", online_.canStart(), ui::ButtonStyle::Primary, 17)) online_.startMatch();
#endif
    }

    void drawRoomConnection(Rectangle box, bool hosted) {
        const auto& p = ui::pal();
        cartoonPanel(box, Color{168, 110, 226, 255});
        const float x = box.x + 24, w = box.width - 48;
#ifdef CW_MOBILE_LAYOUT
        ui::text("Você: " + names_[0].value, x, box.y + 22, 26, p.gold, true);
        ui::text("Deck: " + decks_[us(chosen_[0])].name, x, box.y + 60, 21, p.text);
        if (hosted) {
            ui::text("Endereços para convidar seus amigos", x, box.y + 114, 22, p.text, true);
            float y = box.y + 154;
            for (const auto& [ip, name] : localIps_) {
                const bool vpn = name.find("Radmin") != std::string::npos || name.find("ZeroTier") != std::string::npos;
                const Rectangle row{x - 6, y - 4, w + 12, 48};
                ui::fillRounded(row, 8.0f, Fade(vpn ? p.gold : WHITE, vpn ? 0.11f : 0.04f), Fade(vpn ? p.gold : WHITE, vpn ? 0.05f : 0.02f));
                ui::text(ip, x + 4, y + 8, 22, vpn ? p.gold : p.text, true);
                ui::text(ui::fitWithEllipsis(name, w - 330, 16.5f, false), x + 210, y + 12, 16.5f, vpn ? p.gold : p.muted);
                if (ui::button({x + w - 114, y + 1, 114, 38}, "Copiar", true, vpn ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 18)) {
                    copyToClipboard(ip);
                    toast("IP copiado: " + ip, false);
                }
                y += 56;
                if (y > box.y + box.height - 64) break;
            }
            if (localIps_.empty()) ui::text("Nenhum endereço disponível nesta rede.", x, y, 19, p.warning);
        } else {
            const std::string addr = online_.remoteAddress();
            ui::text("Host: " + addr, x, box.y + 120, 22, p.text, true);
            if (!addr.empty() && ui::button({x + w - 134, box.y + 114, 134, 42}, "Copiar IP", true, ui::ButtonStyle::Secondary, 18)) {
                copyToClipboard(addr);
                toast("IP do host copiado: " + addr, false);
            }
        }
#else
        ui::text("Você: " + names_[0].value, x, box.y + 25, 23, p.gold, true);
        ui::text("Deck: " + decks_[us(chosen_[0])].name, x, box.y + 62, 17, p.text);
        if (hosted) {
            ui::text("Endereços para convidar seus amigos", x, box.y + 116, 19, p.text, true);
            float y = box.y + 152;
            for (const auto& [ip, name] : localIps_) {
                const bool vpn = name.find("Radmin") != std::string::npos || name.find("ZeroTier") != std::string::npos;
                const Rectangle row{x - 6, y - 4, w + 12, 34};
                ui::fillRounded(row, 8.0f, Fade(vpn ? p.gold : WHITE, vpn ? 0.11f : 0.04f), Fade(vpn ? p.gold : WHITE, vpn ? 0.05f : 0.02f));
                ui::text(ip, x + 2, y + 3, 18, vpn ? p.gold : p.text, true);
                ui::text(ui::fitWithEllipsis(name, w - 266, 12.5f, false), x + 168, y + 7, 12.5f, vpn ? p.gold : p.muted);
                if (ui::button({x + w - 88, y, 88, 26}, "Copiar", true, vpn ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 13)) {
                    copyToClipboard(ip);
                    toast("IP copiado: " + ip, false);
                }
                y += 40;
                if (y > box.y + 392) break;
            }
            if (localIps_.empty()) ui::text("Nenhum endereço disponível nesta rede.", x, y, 15, p.warning);
        } else {
            const std::string addr = online_.remoteAddress();
            ui::text("Host: " + addr, x, box.y + 120, 17, p.text, true);
            if (!addr.empty() && ui::button({x + w - 96, box.y + 116, 96, 28}, "Copiar IP", true, ui::ButtonStyle::Secondary, 13)) {
                copyToClipboard(addr);
                toast("IP do host copiado: " + addr, false);
            }
        }
#endif
    }

    void drawLobby() {
        const auto& p = ui::pal();
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float cx = vp.safeL + vp.safeW * 0.5f;
        drawRibbon(cx, 28, "Jogar online", Color{168, 110, 226, 255}, 25);
        ui::textCentered("Todos precisam estar na mesma rede local, Radmin VPN ou ZeroTier.", cx, 57, 16, WHITE, true);
        const float colGap = 24.0f;
        const float colW = (vp.safeW - 32.0f - colGap) * 0.5f;
        const Rectangle left{vp.safeL + 16.0f, 80.0f, colW, 550.0f};
        const Rectangle box{vp.safeL + 16.0f + colW + colGap, 80.0f, colW, 550.0f};
#else
        drawRibbon(ui::kVirtualW / 2, 32, "Jogar online", Color{168, 110, 226, 255}, 24);
        ui::textCentered("Todos precisam estar na mesma rede local, Radmin VPN ou ZeroTier.", ui::kVirtualW / 2, 63, 15, WHITE, true);
        const Rectangle left{60, 82, 560, 492};
        const Rectangle box{660, 82, 560, 492};
#endif

        const bool hosted = online_.netState() == NetPeer::State::Listening;
        const bool joining = !online_.failed() && (online_.netState() == NetPeer::State::Connecting || online_.connected());
        if (hosted || joining) drawRoomConnection(left, hosted);
        else drawSetupColumn(0, left, "Você", false);

        cartoonPanel(box, Color{168, 110, 226, 255});
        const float x = box.x + 24, w = box.width - 48;
        const bool ready = chosen_[0] >= 0 && chosen_[0] < static_cast<int>(decks_.size()) && decks_[us(chosen_[0])].onlineSelectable();

        if (hosted) {
            drawHostedRoom(box);
        } else if (joining) {
            const char* status = online_.admitted() ? "Entrada aprovada" : online_.connected() ? "Aguardando aprovação do host" : "Conectando à sala";
            ui::text(status, x, box.y + 18, 22, p.gold, true);
            if (!online_.roomNames().empty()) {
                ui::text(std::string("Formato: ") + formatName(online_.format()), x, box.y + 63, 16, p.text, true);
                float y = box.y + 105;
                for (const auto& name : online_.roomNames()) {
                    ui::text(ui::fitWithEllipsis(name, w, 16, false), x, y, 16, p.text);
                    y += 32;
                }
                if (online_.admitted()) ui::text("Aguardando o host começar a partida.", x, y + 20, 15, p.success);
            }
            if (ui::button({x, box.y + 416, 200, 40}, "Cancelar", true, ui::ButtonStyle::Secondary, 16)) online_.leave();
        } else {
#ifdef CW_MOBILE_LAYOUT
            ui::text("Criar sala", x, box.y + 16, 26, p.gold, true);
            drawFormatButtons(x, box.y + 56, w, false);
            if (ui::button({x, box.y + 114, w, 58}, "Criar sala", ready, ui::ButtonStyle::Primary, 24)) {
                localIps_ = NetPeer::localAddresses();
                names_[0].focused = ipField_.focused = false;
                if (online_.host(kDefaultPort, names_[0].value.empty() ? "Host" : names_[0].value, chosen_[0], signature_, officialDeckCount())) {
                    online_.setFormat(lobbyFormat_);
                }
            }
            DrawLineEx(Vector2{x + 4, box.y + 188}, Vector2{x + w - 4, box.y + 188}, 1.4f, Fade(p.line, 0.45f));
            ui::text("Entrar na sala do amigo", x, box.y + 202, 26, p.gold, true);
            ui::text("IP do host (rede local, Radmin ou ZeroTier):", x, box.y + 240, 18.5f, p.text);
            const Rectangle field{x, box.y + 272, w - 124.0f, 52};
            const bool hover = ui::mouseIn(field);
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                ipField_.focused = hover;
                if (hover) {
                    names_[0].focused = names_[1].focused = false;
                    cw::android::promptTextInput(kFieldIp, "IP do host", ipField_.value, true, 15);
                }
            }
            ui::fillRounded(Rectangle{field.x - 1.5f, field.y - 1.5f, field.width + 3.0f, field.height + 3.0f}, 11.5f,
                            ipField_.focused ? p.gold : (hover ? p.line : kInk), ipField_.focused ? p.gold : (hover ? p.line : kInk));
            ui::fillRounded(field, 10.0f, Color{24, 17, 36, 255}, Color{34, 24, 50, 255});
            const bool caret = ipField_.focused && (static_cast<int>(GetTime() * 2) % 2 == 0);
            if (ipField_.value.empty() && !ipField_.focused) ui::text("ex.: 26.123.45.67", field.x + 14, field.y + 14, 21, p.faint);
            else ui::text(ipField_.value + (caret ? "|" : ""), field.x + 14, field.y + 13, 23, p.text, true);
            if (ui::button({x + w - 114.0f, box.y + 272, 114.0f, 52}, "Colar", true, ui::ButtonStyle::Secondary, 20)) {
                const std::string clip = pasteFromClipboard();
                std::string clean;
                for (char ch : clip) {
                    if (((ch >= '0' && ch <= '9') || ch == '.') && clean.size() < 15) clean.push_back(ch);
                }
                if (!clean.empty()) {
                    ipField_.value = std::move(clean);
                    toast("IP colado: " + ipField_.value, false);
                } else {
                    toast("Nenhum IP encontrado na área de transferência");
                }
            }
            const bool canJoin = ready && ipField_.value.size() >= 7;
            if (ui::button({x, box.y + 338, w, 58}, "Entrar", canJoin, ui::ButtonStyle::Primary, 24) ||
                (canJoin && ipField_.focused && IsKeyPressed(KEY_ENTER))) {
                names_[0].focused = ipField_.focused = false;
                online_.join(ipField_.value, kDefaultPort, names_[0].value.empty() ? "Convidado" : names_[0].value, chosen_[0], signature_, officialDeckCount());
            }
            if (online_.failed()) ui::wrapped("Não deu certo: " + online_.error(), x, box.y + 412, w, 18.5f, p.danger, 4);
            else ui::wrapped("O host aprova seu pedido. Todos precisam usar a mesma versão do jogo.", x, box.y + 412, w, 17.5f, p.muted, 3);
#else
            ui::text("Criar sala", x, box.y + 18, 22, p.gold, true);
            drawFormatButtons(x, box.y + 56, w, false);
            if (ui::button({x, box.y + 104, w, 46}, "Criar sala", ready, ui::ButtonStyle::Primary, 19)) {
                localIps_ = NetPeer::localAddresses();
                names_[0].focused = ipField_.focused = false;
                if (online_.host(kDefaultPort, names_[0].value.empty() ? "Host" : names_[0].value, chosen_[0], signature_, officialDeckCount())) {
                    online_.setFormat(lobbyFormat_);
                }
            }
            DrawLineEx(Vector2{x + 4, box.y + 170}, Vector2{x + w - 4, box.y + 170}, 1.2f, Fade(p.line, 0.45f));
            ui::text("Entrar na sala do amigo", x, box.y + 184, 22, p.gold, true);
            ui::text("IP do host (o que aparece na Radmin/ZeroTier dele):", x, box.y + 218, 14.5f, p.text);
            const Rectangle field{x, box.y + 244, w - 92.0f, 42};
            const bool hover = ui::mouseIn(field);
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                ipField_.focused = hover;
                if (hover) {
                    names_[0].focused = names_[1].focused = false;
                }
            }
            ui::fillRounded(Rectangle{field.x - 1.5f, field.y - 1.5f, field.width + 3.0f, field.height + 3.0f}, 11.5f,
                            ipField_.focused ? p.gold : (hover ? p.line : kInk), ipField_.focused ? p.gold : (hover ? p.line : kInk));
            ui::fillRounded(field, 10.0f, Color{24, 17, 36, 255}, Color{34, 24, 50, 255});
            const bool caret = ipField_.focused && (static_cast<int>(GetTime() * 2) % 2 == 0);
            if (ipField_.value.empty() && !ipField_.focused) ui::text("ex.: 26.123.45.67", field.x + 12, field.y + 11, 17, p.faint);
            else ui::text(ipField_.value + (caret ? "|" : ""), field.x + 12, field.y + 10, 19, p.text, true);
            if (ui::button({x + w - 84.0f, box.y + 244, 84.0f, 42}, "Colar", true, ui::ButtonStyle::Secondary, 15)) {
                const std::string clip = pasteFromClipboard();
                std::string clean;
                for (char ch : clip) {
                    if (((ch >= '0' && ch <= '9') || ch == '.') && clean.size() < 15) clean.push_back(ch);
                }
                if (!clean.empty()) {
                    ipField_.value = std::move(clean);
                    toast("IP colado: " + ipField_.value, false);
                } else {
                    toast("Nenhum IP encontrado na área de transferência");
                }
            }
            const bool canJoin = ready && ipField_.value.size() >= 7;
            if (ui::button({x, box.y + 298, w, 46}, "Entrar", canJoin, ui::ButtonStyle::Primary, 19) ||
                (canJoin && ipField_.focused && IsKeyPressed(KEY_ENTER))) {
                names_[0].focused = ipField_.focused = false;
                online_.join(ipField_.value, kDefaultPort, names_[0].value.empty() ? "Convidado" : names_[0].value, chosen_[0], signature_, officialDeckCount());
            }
            if (online_.failed()) ui::wrapped("Não deu certo: " + online_.error(), x, box.y + 358, w, 14.5f, p.danger, 4);
            else ui::wrapped("O host aprova seu pedido. Todos precisam usar a mesma versão do jogo.", x, box.y + 358, w, 13.5f, p.muted, 3);
#endif
        }
#ifdef CW_MOBILE_LAYOUT
        if (ui::button({left.x, 642, 234, 64}, "Voltar", true, ui::ButtonStyle::Secondary, 25) || (!ipField_.focused && !names_[0].focused && backPressed())) {
#else
        if (ui::button({60, 640, 170, 48}, "Voltar", true, ui::ButtonStyle::Secondary) || (!ipField_.focused && !names_[0].focused && backPressed())) {
#endif
            online_.leave();
            mode_ = Mode::Bot;
            screen_ = Screen::Menu;
        }
    }

    void drawRules() {
        const auto& p = ui::pal();
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float cx = vp.safeL + vp.safeW * 0.5f;
        drawRibbon(cx, 32, "Como jogar", Color{92, 188, 120, 255}, 28);
        const Rectangle box{vp.safeL + 18.0f, 66.0f, vp.safeW - 36.0f, 566.0f};
        constexpr float headFs = 28.0f, bodyFs = 22.5f;
#else
        drawRibbon(ui::kVirtualW / 2, 38, "Como jogar", Color{92, 188, 120, 255}, 24);
        const Rectangle box{110, 82, 1060, 544};
        constexpr float headFs = 21.0f, bodyFs = 16.5f;
#endif
        cartoonPanel(box, Color{92, 188, 120, 255});

        struct Section { const char* title; const char* body; };
        static const Section sections[] = {
            {"Objetivo", "No 1x1, reduza os pontos de vida (PV) do oponente de 25 a 0. Nos modos livres, vence o último sobrevivente. No 2x2, cada dupla compartilha 40 PV e vence quando a outra chega a zero."},
            {"Mesa online", "O host aprova os pedidos e inicia a partida. Cada jogador tem quatro faixas. Nos modos livres e no 2x2, duas faixas ficam voltadas para cada vizinho. No 1x1x1x1, os pares de faixas se alternam a cada rodada enquanto os quatro estiverem na mesa. No 2x2, a sua dupla fica do outro lado da mesa."},
            {"Montagem", "Cada jogador escolhe um deck: 40 cartas (no máximo 3 cópias da mesma carta) e 4 terrenos, que formam as 4 faixas. Os terrenos podem ser de tipos diferentes, como nos decks oficiais (o Prismo usa Terras Arenosas, Planícies Azuis, Milharal e Planícies de Lava; a Princesa Caroço usa Pântano Inútil e Planícies Azuis). Compre 5 cartas. Se tiver menos de 2 criaturas na mão inicial, pode trocar a mão uma única vez (mulligan)."},
            {"O turno", "1) Preparar: suas cartas ficam prontas.  2) Comprar 1 carta.  3) Fase principal: você tem 2 Ações para jogar cartas ou comprar cartas (1 Ação = 1 carta). Floop é grátis.  4) Luta: toda criatura pronta PRECISA lutar, e você escolhe a ordem."},
            {"Jogando cartas", "O custo é pago em Ações e também exige a mesma quantidade de terrenos do tipo da carta (custo 2 pede 2 terrenos daquele tipo, em qualquer faixa). Cartas Arco-Íris aceitam qualquer terreno. Custo 0 sempre pode ser jogado. Quando uma carta reduz o próprio custo, o número de terrenos exigido cai junto (a joia do custo fica verde). Cartas só entram no seu turno, antes da luta."},
            {"Heróis", "Cada baralho oficial traz um Herói mostrado na barra do jogador, com habilidade passiva ou ativável uma vez por turno (clique no Herói para usar quando ativável)."},
            {"Habilidades com descarte", "Algumas criaturas e construções têm habilidades pagas descartando uma carta da mão (etiqueta DESCARTE). Elas não cansam a carta e podem ser usadas no primeiro turno, respeitando o limite de usos por turno escrito na carta. Depois de ativar, escolha a carta que vai descartar."},
            {"Terreno virado", "Algumas cartas viram um terreno para baixo. Terreno virado não conta como nenhum tipo para pagar o custo das cartas."},
            {"Marcadores de [ATAQUE] e Queimar", "Cada marcador de [ATAQUE] dá +1 ATQ enquanto a criatura estiver em jogo. Queimar coloca marcadores de queimadura que causam dano imediato e no início do turno do controlador."},
            {"Gobble e Whump", "Gobble: ao substituir uma criatura, a antiga vai para baixo da nova transferindo dano e marcadores. Whump: ao jogar uma criatura com Whump substituindo uma criatura sua pronta, o custo em Ações cai pelo custo impresso da criatura substituída."},
            {"Terreno congelado", "Num terreno congelado não dá para jogar criaturas (nem substituir a que está lá). Para descongelar, clique na faixa no seu turno e descarte 1 carta da mão (2 se houver um Café Cone Gelado na faixa do oponente). Criaturas que já estão lá continuam lutando."},
            {"Escolhas", "Quando uma carta pede uma decisão (\"você pode\", descartar, recusar ou congelar um terreno), o jogo abre o seletor para o jogador que deve escolher. No modo 1x1 local a tela de privacidade protege o turno."},
            {"Tipos de carta", "Criatura: fica na faixa até ser destruída; para substituir, a criatura da faixa precisa estar pronta. Construção: fica abaixo da faixa e só é trocada por outra construção. Magia: efeito imediato e vai para a pilha de descarte."},
            {"Floop", "Cartas com FLOOP têm uma habilidade. Ao usar, a carta fica cansada e não luta no seu turno, mas continua defendendo a faixa. Ela volta ao normal no começo do seu próximo turno. Na primeira rodada, só quem joga por último pode usar Floop e lutar."},
            {"Luta", "Atacante e defensora causam dano uma à outra ao mesmo tempo, igual ao ATQ de cada uma. A criatura é destruída quando o dano chega à DEF. Se a faixa do oponente estiver vazia, o dano vai direto nos PV dele."},
            {"Baralho vazio", "Se o baralho acabar, você não perde: apenas não compra."},
            {"Dois jogadores", "No modo 1x1 no mesmo computador, a tela de privacidade aparece a cada troca de turno. Clique em \"Estou pronto\" só quando o outro jogador não estiver olhando. Todas as jogadas passam pela engine de regras, e o registro da partida é salvo em data/partidas."},
            {"Controles", "Arraste uma carta da mão até uma faixa (ou clique na carta e depois na faixa). Faixas verdes aceitam a carta; vermelhas explicam o motivo. Magias: arraste para o tabuleiro ou clique duas vezes. Criaturas com contorno azul têm habilidade: clique nelas. Na luta, passe o mouse para ver a prévia e clique para atacar. Espaço avança a fase, Esc abre o menu."},
            {"Coleção de decks", "Os 22 baralhos jogáveis reúnem as edições clássicas, a Linha 2025 e o Torneio em Duplas, executando criaturas, construções, magias, Heróis, Queimar, Gobble, Whump e cartas de Trabalho em equipe."},
        };
        ui::beginClip(Rectangle{box.x, box.y + 14, box.width - 18, box.height - 28});
        float y = box.y + 24 + scrollY_;
        float total = 0;
        for (const Section& s : sections) {
            ui::text(s.title, box.x + 30, y, headFs, p.gold, true);
            y += headFs + 10.0f;
            const float h = ui::wrapped(s.body, box.x + 30, y, box.width - 74, bodyFs, p.text, 99);
            y += h + 12;
            DrawLineEx(Vector2{box.x + 30, y}, Vector2{box.x + box.width - 42, y}, 1.0f, Fade(p.line, 0.30f));
            y += 10;
            total += headFs + 10.0f + h + 22;
        }
        ui::endClip();
        const float maxScroll = std::max(0.0f, total - box.height + 40);
        scrollY_ = std::clamp(scrollY_ + GetMouseWheelMove() * 40.0f + touchScrollDelta(box), -maxScroll, 0.0f);
        if (maxScroll > 0) {
            const Rectangle track{box.x + box.width - 16, box.y + 22, 7, box.height - 44};
            ui::fillRounded(track, 3.5f, Fade(Color{20, 12, 32, 255}, 0.7f), Fade(Color{20, 12, 32, 255}, 0.7f));
            const float thumbFrac = std::clamp(box.height / (total + 40.0f), 0.12f, 1.0f);
            const float thumbH = track.height * thumbFrac;
            const float scrollRatio = -scrollY_ / maxScroll;
            const Rectangle thumb{track.x, track.y + (track.height - thumbH) * scrollRatio, track.width, thumbH};
            ui::fillRounded(thumb, 3.5f, Color{255, 214, 102, 255}, Color{226, 158, 46, 255});
#ifdef CW_MOBILE_LAYOUT
            ui::textCentered("arraste para rolar", cx, 650, 16, p.muted);
#else
            ui::textCentered("role com o mouse", ui::kVirtualW / 2, 642, 14, p.muted);
#endif
        }
#ifdef CW_MOBILE_LAYOUT
        if (ui::button({box.x, 644, 234, 62}, "Voltar", true, ui::ButtonStyle::Secondary, 25) || backPressed()) {
#else
        if (ui::button({110, 644, 160, 46}, "Voltar", true, ui::ButtonStyle::Secondary) || backPressed()) {
#endif
            screen_ = rulesReturn_;
            if (rulesReturn_ == Screen::Playing) overlay_ = Overlay::Pause;
        }
    }

    void drawSettings() {
        const auto& p = ui::pal();
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float cx = vp.safeL + vp.safeW * 0.5f;
        drawRibbon(cx, 28, "Configurações", Color{240, 146, 68, 255}, 28);
        const float colGap = 20.0f;
        const float colW = (vp.safeW - 32.0f - colGap) * 0.5f;
        const Rectangle video{vp.safeL + 16.0f, 62.0f, colW, 566.0f}, other{vp.safeL + 16.0f + colW + colGap, 62.0f, colW, 566.0f};
#else
        drawRibbon(ui::kVirtualW / 2, 40, "Configurações", Color{240, 146, 68, 255}, 24);
        const Rectangle video{68, 88, 562, 526}, other{650, 88, 562, 526};
#endif
        cartoonPanel(video, Color{96, 198, 238, 255});
        cartoonPanel(other, Color{255, 186, 68, 255});
#ifdef CW_MOBILE_LAYOUT
        ui::text("Vídeo", video.x + 22, video.y + 14, 26, p.gold, true);
        ui::text("Áudio e jogo", other.x + 22, other.y + 14, 26, p.gold, true);
        DrawLineEx(Vector2{video.x + 18, video.y + 50}, Vector2{video.x + video.width - 18, video.y + 50}, 1.4f, Fade(p.line, 0.50f));
        DrawLineEx(Vector2{other.x + 18, other.y + 50}, Vector2{other.x + other.width - 18, other.y + 50}, 1.4f, Fade(p.line, 0.50f));

        const float rowH = 62.0f;
        float y = video.y + 60.0f;
        auto row = [&](const Rectangle& col, float yy) { return Rectangle{col.x + 10, yy, col.width - 20, rowH - 6}; };

        ui::text("Modo de tela", video.x + 22, y + 16, 21.0f, p.muted);
        ui::textRight("Tela cheia nativa", video.x + video.width - 26, y + 16, 21.0f, p.text, true);
        y += rowH;
        ui::text("Resolução", video.x + 22, y + 16, 21.0f, p.muted);
        ui::textRight(std::to_string(GetScreenWidth()) + " x " + std::to_string(GetScreenHeight()), video.x + video.width - 26, y + 16, 21.0f, p.gold, true);
        y += rowH;
#else
        ui::text("Vídeo", video.x + 24, video.y + 20, 22, p.gold, true);
        ui::text("Áudio e jogo", other.x + 24, other.y + 20, 22, p.gold, true);
        DrawLineEx(Vector2{video.x + 20, video.y + 52}, Vector2{video.x + video.width - 20, video.y + 52}, 1.4f, Fade(p.line, 0.50f));
        DrawLineEx(Vector2{other.x + 20, other.y + 52}, Vector2{other.x + other.width - 20, other.y + 52}, 1.4f, Fade(p.line, 0.50f));

        const float rowH = 52;
        float y = video.y + 62;
        auto row = [&](const Rectangle& col, float yy) { return Rectangle{col.x + 12, yy, col.width - 24, rowH - 6}; };

        int mode = static_cast<int>(editing_.displayMode);
        if (ui::selector(row(video, y), "Modo de tela", {"Janela", "Janela sem bordas", "Tela cheia exclusiva"}, mode)) editing_.displayMode = static_cast<DisplayMode>(mode);
        y += rowH;

        const auto avail = availableResolutions();
        std::vector<std::string> resNames;
        int resIndex = 0;
        for (std::size_t i = 0; i < avail.size(); ++i) {
            resNames.push_back(std::to_string(avail[i].width) + " x " + std::to_string(avail[i].height));
            if (avail[i].width == editing_.resolution.width && avail[i].height == editing_.resolution.height) resIndex = static_cast<int>(i);
        }
        if (editing_.displayMode == DisplayMode::Windowed) {
            if (ui::selector(row(video, y), "Resolução da janela", resNames, resIndex)) editing_.resolution = avail[static_cast<std::size_t>(resIndex)];
        } else {
            const int mon = GetCurrentMonitor();
            ui::text("Resolução", video.x + 24, y + 13, 16, p.muted);
            ui::textRight(std::to_string(GetMonitorWidth(mon)) + " x " + std::to_string(GetMonitorHeight(mon)) + " (monitor)", video.x + video.width - 30, y + 13, 16,
                          p.muted, true);
        }
        y += rowH;
        ui::toggle(row(video, y), "Sincronização vertical (VSync)", editing_.vsync);
        y += rowH;
#endif

        std::vector<std::string> fpsNames;
        int fpsIndex = 1;
        for (std::size_t i = 0; i < kFpsOptions.size(); ++i) {
            fpsNames.push_back(kFpsOptions[i] == 0 ? "Sem limite" : std::to_string(kFpsOptions[i]) + " FPS");
            if (kFpsOptions[i] == editing_.fpsLimit) fpsIndex = static_cast<int>(i);
        }
        if (ui::selector(row(video, y), "Limite de quadros", fpsNames, fpsIndex)) editing_.fpsLimit = kFpsOptions[static_cast<std::size_t>(fpsIndex)];
        y += rowH;
        int quality = editing_.highResCards ? 0 : 1;
        if (ui::selector(row(video, y), "Qualidade das cartas", {"Alta (600 x 850)", "Normal (227 x 319)"}, quality)) editing_.highResCards = quality == 0;
        y += rowH;
        int look = editing_.originalCards ? 0 : 1;
        if (ui::selector(row(video, y), "Aparência das cartas", {"Originais em inglês", "Originais em português"}, look)) {
            editing_.originalCards = look == 0;
            ui::setOriginalCards(editing_.originalCards); // preview right away; Cancel restores it
        }
        y += rowH;
        int gfx = editing_.graphicsQuality >= 1 ? 0 : 1;
        if (ui::selector(row(video, y), "Qualidade gráfica", {"Alta (bordas suavizadas)", "Padrão"}, gfx)) editing_.graphicsQuality = gfx == 0 ? 1 : 0;
        y += rowH + 8;
#ifdef CW_MOBILE_LAYOUT
        ui::wrapped("A interface se adapta automaticamente à resolução e proporção do celular. Qualidade das cartas alta usa artes nítidas incluídas no jogo.",
                    video.x + 24, y, video.width - 48, 17.5f, p.muted, 4);
#else
        ui::wrapped("A janela pode ser redimensionada livremente sem perder nitidez. Qualidade das cartas alta usa artes mais nítidas já incluídas no jogo. "
                    "Qualidade gráfica alta suaviza bordas e texto; use Padrão se o jogo ficar lento.",
                    video.x + 24, y, video.width - 48, 14, p.muted, 4);
#endif

#ifdef CW_MOBILE_LAYOUT
        y = other.y + 56.0f;
        const float rRowH = 50.0f;
        auto rRow = [&](float yy) { return Rectangle{other.x + 10, yy, other.width - 20, rRowH - 4.0f}; };
#else
        y = other.y + 60;
        const float rRowH = 45.0f;
        auto rRow = [&](float yy) { return Rectangle{other.x + 12, yy, other.width - 24, rRowH - 4.0f}; };
#endif
        ui::slider(rRow(y), "Volume geral", editing_.masterVolume);
        y += rRowH;
        ui::toggle(rRow(y), "Música de fundo", editing_.musicEnabled);
        y += rRowH;
        ui::slider(rRow(y), "Volume da música", editing_.musicVolume);
        y += rRowH;
        ui::toggle(rRow(y), "Efeitos sonoros", editing_.soundEffects);
        y += rRowH;
        int speed = static_cast<int>(editing_.botSpeed);
        if (ui::selector(rRow(y), "Velocidade do bot", {"Lenta", "Normal", "Rápida"}, speed)) editing_.botSpeed = static_cast<BotSpeed>(speed);
        y += rRowH;
        ui::toggle(rRow(y), "Animações", editing_.animations);
        y += rRowH;
        ui::toggle(rRow(y), "Confirmar antes de ir para a luta", editing_.confirmBeforeFight);
        y += rRowH;
        ui::toggle(rRow(y), "Dicas na tela", editing_.showHints);
        y += rRowH;
        int face = static_cast<int>(editing_.fontFace);
        if (ui::selector(rRow(y), "Fonte do texto", {"Verdana", "Tahoma", "Segoe UI", "Arial", "Desenho (Comic Sans)"}, face)) {
            editing_.fontFace = static_cast<FontFace>(face);
            ui::setFontFace(face); // preview right away; Cancel restores it
        }
        y += rRowH;
#ifdef CW_MOBILE_LAYOUT
        ui::toggle(rRow(y), "Mostrar FPS na tela", editing_.showFps);
#else
        ui::toggle(rRow(y), "Mostrar FPS na tela (tecla F3)", editing_.showFps);
#endif

        audio_.setVolume(editing_.masterVolume);
        audio_.setEnabled(editing_.soundEffects);
        audio_.setMusicEnabled(editing_.musicEnabled);
        audio_.setMusicVolume(editing_.musicVolume);

#ifdef CW_MOBILE_LAYOUT
        const float btnRight = other.x + other.width;
        if (ui::button({video.x, 638, 270, 64}, "Restaurar padrão", true, ui::ButtonStyle::Ghost, 22)) {
            editing_ = Settings{};
            ui::setFontFace(static_cast<int>(editing_.fontFace));
            ui::setOriginalCards(editing_.originalCards);
        }
        if (ui::button({btnRight - 510, 638, 244, 64}, "Cancelar", true, ui::ButtonStyle::Secondary, 24) || backPressed()) {
            applyNonWindowSettings();
            leaveSettings();
        }
        if (ui::button({btnRight - 248, 638, 248, 64}, "Aplicar", true, ui::ButtonStyle::Primary, 25)) {
#else
        if (ui::button({70, 640, 200, 48}, "Restaurar padrão", true, ui::ButtonStyle::Ghost, 17)) {
            editing_ = Settings{};
            ui::setFontFace(static_cast<int>(editing_.fontFace));
            ui::setOriginalCards(editing_.originalCards);
        }
        if (ui::button({830, 640, 180, 48}, "Cancelar", true, ui::ButtonStyle::Secondary, 18) || backPressed()) {
            applyNonWindowSettings();
            leaveSettings();
        }
        if (ui::button({1030, 640, 180, 48}, "Aplicar", true, ui::ButtonStyle::Primary, 19)) {
#endif
            const bool windowChanged = editing_.displayMode != settings_.displayMode || editing_.resolution.width != settings_.resolution.width ||
                                       editing_.resolution.height != settings_.resolution.height || editing_.vsync != settings_.vsync ||
                                       editing_.fpsLimit != settings_.fpsLimit;
            settings_ = editing_;
            if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
            if (windowChanged) pendingWindowApply_ = true;
            applyNonWindowSettings();
            toast("Configurações aplicadas", false);
            leaveSettings();
        }
    }

    void leaveSettings() {
        screen_ = settingsReturn_;
        if (settingsReturn_ == Screen::Playing) overlay_ = Overlay::Pause;
    }

    void drawPass() {
        const auto& p = ui::pal();
        const Rectangle v = visibleArea();
        drawCabinSpan(v.x, v.x + v.width);
        DrawRectangle(static_cast<int>(v.x) - 4, static_cast<int>(v.y) - 4, static_cast<int>(v.width) + 8, static_cast<int>(v.height) + 8, Fade(Color{14, 9, 24, 255}, 0.62f));
        SkinScope menuSkin(ui::Skin::Menu);

        const std::string who = game_ ? game_->player(passTarget_).name : "";
        const PendingChoice* c = game_ ? game_->pendingChoice() : nullptr;
        const bool choicePass = afterPass_ == Screen::Playing && c && c->player == passTarget_ && game_->started() && game_->activePlayer() != passTarget_;
        const Color accent = choicePass ? Color{236, 150, 52, 255} : Color{74, 150, 236, 255};
#ifdef CW_MOBILE_LAYOUT
        const float cx = v.x + v.width * 0.5f;
        const Rectangle box{cx - 390.0f, 122.0f, 780.0f, 476.0f};
#else
        const float cx = ui::kVirtualW * 0.5f;
        const Rectangle box{310, 152, 660, 416};
#endif
        cartoonPanel(box, accent);
        drawRibbon(cx, box.y + 4.0f, choicePass ? "Escolha Pendente" : "Troca de Jogador", accent, 22);

#ifdef CW_MOBILE_LAYOUT
        ui::textCentered("Passe o aparelho para", cx, box.y + 56, 24, p.muted, true);
        ui::textShadow(ui::fitWithEllipsis(who, box.width - 72, 62, true), cx, box.y + 96, 62, p.gold);
#else
        ui::textCentered("Passe o computador para", cx, box.y + 52, 21, p.muted, true);
        ui::textShadow(ui::fitWithEllipsis(who, box.width - 72, 56, true), cx, box.y + 88, 56, p.gold);
#endif

        if (passTarget_ >= 0 && passTarget_ < kMaxPlayers && !deckNames_[us(passTarget_)].empty()) {
            const std::string dLabel = "Deck: " + deckNames_[us(passTarget_)];
            const float dw = std::min(box.width - 96, ui::textWidth(dLabel, 15.5f, true) + 34);
            const Rectangle chip{cx - dw * 0.5f, box.y + 174, dw, 30};
            ui::fillRounded(chip, 10.0f, Fade(p.gold, 0.14f), Fade(p.gold, 0.06f));
            DrawRectangleRoundedLinesEx(chip, 0.45f, 8, 1.2f, Fade(p.gold, 0.42f));
            ui::textCentered(ui::fitWithEllipsis(dLabel, dw - 18, 15.5f, true), cx, chip.y + 6.0f, 15.5f, p.text, true);
        }

        const std::string sub = afterPass_ == Screen::Mulligan ? "Você vai decidir sobre a sua mão inicial."
                                : choicePass                   ? "Uma carta do oponente pede uma escolha sua."
                                                               : "É a sua vez de jogar.";
        const Rectangle infoBox{box.x + 54, box.y + 222, box.width - 108, 78};
        ui::fillRounded(infoBox, 12.0f, Fade(BLACK, 0.24f), Fade(BLACK, 0.18f));
        DrawRectangleRoundedLinesEx(infoBox, 0.22f, 8, 1.2f, Fade(accent, 0.36f));
        ui::textCentered(sub, cx, infoBox.y + 14, 18.5f, choicePass ? p.gold : p.text, true);
        ui::textCentered("Só toque quando o outro jogador não estiver olhando.", cx, infoBox.y + 44, 15.5f, p.muted);

#ifdef CW_MOBILE_LAYOUT
        if (ui::button({cx - 196, box.y + 356, 392, 72}, "Estou pronto", true, ui::ButtonStyle::Primary, 28, true) ||
#else
        if (ui::button({cx - 155, box.y + 324, 310, 58}, "Estou pronto", true, ui::ButtonStyle::Primary, 23, true) ||
#endif
            IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
            viewer_ = passTarget_;
            screen_ = afterPass_;
            if (choicePass) returnFromChoice_ = true; // the turn did not change
            else if (returnFromChoice_) returnFromChoice_ = false;
            else lastActive_ = -1;
            selected_ = -1;
            mulliganHover_ = -1;
        }
    }

    void drawMulligan() {
        const auto& p = ui::pal();
        const Rectangle v = visibleArea();
        drawCabinSpan(v.x, v.x + v.width);
        DrawRectangle(static_cast<int>(v.x) - 4, static_cast<int>(v.y) - 4, static_cast<int>(v.width) + 8, static_cast<int>(v.height) + 8, Fade(Color{14, 9, 24, 255}, 0.56f));
        SkinScope menuSkin(ui::Skin::Menu);

        const Player& pl = game_->player(viewer_);
        const auto& hand = pl.hand;
        const int n = static_cast<int>(hand.size());
        const int creatureN = creaturesInHand(viewer_);
        const bool waiting = online() && online_.awaiting() > 0;
        const bool canTrade = !waiting && game_->canMulligan(viewer_);

#ifdef CW_MOBILE_LAYOUT
        // Full-width mobile Mulligan: drop desktop right inspector so all 5 starting cards are MASSIVE (~226..266u wide!)
        // and directly readable; tapping any card opens the Giant Full-Screen Card Reader!
        const auto& vp = layout::vp();
        const Rectangle mainBox{vp.safeL + 16.0f, 24.0f, vp.safeW - 32.0f, 672.0f};
        const bool uiLive = !zoomCard_;
        cartoonPanel(mainBox, Color{240, 146, 68, 255});
        drawRibbon(mainBox.x + mainBox.width * 0.5f, mainBox.y + 4.0f, "Mão Inicial  •  " + pl.name, Color{240, 146, 68, 255}, 25);

        const std::string subtitle = (canTrade && creatureN < config::kMulliganMinCreatures)
            ? "Menos de 2 criaturas: você pode trocar a mão uma vez. Toque numa carta para ampliar e ler."
            : (canTrade ? "Você pode trocar a mão inicial uma vez. Toque numa carta para ampliar e ler."
                        : "Mão inicial pronta! Toque em qualquer carta para ler antes de começar.");
        ui::textCentered(ui::fitWithEllipsis(subtitle, mainBox.width - 48, 20.0f, false), mainBox.x + mainBox.width * 0.5f, mainBox.y + 46, 20.0f, p.text);

        const float stripY = mainBox.y + 84.0f;
        const float chipW = std::min(198.0f, (mainBox.width - 310.0f) / 4.0f);
        const float badgeW = 224.0f;
        const float totalStripW = 4.0f * chipW + 3.0f * 10.0f + 18.0f + badgeW;
        float sx = mainBox.x + (mainBox.width - totalStripW) * 0.5f;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const LandscapeType lt = pl.landscapes[us(i)];
            const Color lc = ui::landscapeColor(lt);
            const Rectangle cr{sx, stripY, chipW, 40};
            ui::fillRounded(Rectangle{cr.x - 1.2f, cr.y - 1.2f, cr.width + 2.4f, cr.height + 2.4f}, 8.2f, kInk, kInk);
            ui::fillRounded(cr, 7.0f, ColorBrightness(lc, -0.18f), ColorBrightness(lc, -0.38f));
            ui::textCentered(std::to_string(i + 1) + " · " + shortLandscapeName(lt), cr.x + cr.width * 0.5f, cr.y + 9.0f, 17.5f, WHITE, true);
            sx += chipW + 10.0f;
        }
        sx += 8.0f;
        const Rectangle cBadge{sx, stripY, badgeW, 40};
        const Color cTint = creatureN >= 2 ? p.success : p.warning;
        ui::fillRounded(cBadge, 8.0f, Fade(cTint, 0.20f), Fade(cTint, 0.10f));
        DrawRectangleRoundedLinesEx(cBadge, 0.45f, 8, 1.5f, Fade(cTint, 0.65f));
        ui::textCentered("Criaturas: " + std::to_string(creatureN) + " / " + std::to_string(n), cBadge.x + cBadge.width * 0.5f, cBadge.y + 9.0f, 18.5f, cTint, true);

        const float gap = 20.0f;
        const float maxCh = 382.0f;
        const float maxCw = (mainBox.width - 48.0f - static_cast<float>(std::max(1, n - 1)) * gap) / static_cast<float>(std::max(1, n));
        const float cw = std::min(maxCw, maxCh * (5.0f / 7.0f));
        const float ch = cw * 1.4f;
        const float x0 = mainBox.x + (mainBox.width - (static_cast<float>(n) * cw + static_cast<float>(std::max(0, n - 1)) * gap)) * 0.5f;
        const float cardY = mainBox.y + 144.0f + (maxCh - ch) * 0.5f;
        for (int i = 0; i < n; ++i) {
            ui::prefetchCard(*images_, hand[us(i)]);
            const Rectangle r{x0 + static_cast<float>(i) * (cw + gap), cardY, cw, ch};
            const bool hov = uiLive && ui::mouseIn(r);
            ui::CardView v;
            v.card = &hand[us(i)];
            v.highlighted = hov;
            v.highlightColor = p.gold;
            v.showFallbackTitle = true;
            ui::drawCard(*images_, v, r, ui::CardStyle::Large);
            if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                openCardZoom(hand[us(i)]);
            }
        }

        if (pl.mulligansUsed > 0) {
            ui::textCentered("Mão trocada! Agora toque em Manter a mão para começar.", mainBox.x + mainBox.width * 0.5f, mainBox.y + mainBox.height - 122.0f, 19.5f, p.gold, true);
        } else {
            ui::textCentered("Toque em qualquer carta acima para abrir o leitor ampliado em português.", mainBox.x + mainBox.width * 0.5f, mainBox.y + mainBox.height - 122.0f, 18.5f, p.muted);
        }

        const float btnY = mainBox.y + mainBox.height - 88.0f;
        if (uiLive && ui::button({mainBox.x + mainBox.width * 0.5f - 348, btnY, 332, 70}, "Trocar a mão", canTrade, ui::ButtonStyle::Secondary, 27)) {
            const ActionResult result = submit(Command::mulligan(viewer_));
            if (!result.ok) toast(result.message);
            mulliganHover_ = 0;
            pullLog();
            audio_.play(ui::Sfx::Draw);
        }
        if (uiLive && ui::button({mainBox.x + mainBox.width * 0.5f + 16, btnY, 332, 70}, "Manter a mão", !waiting, ui::ButtonStyle::Primary, 27, !canTrade)) {
            if (online()) {
                const ActionResult result = submit(Command::keep(viewer_));
                if (result.ok) screen_ = Screen::Playing;
                else toast(result.message);
            } else {
                ++mulliganCursor_;
                advanceMulligan();
            }
        }
#else
        const Rectangle mainBox{32, 62, 886, 616};
        const Rectangle inspectBox{934, 62, 314, 616};
        cartoonPanel(mainBox, Color{240, 146, 68, 255});
        cartoonPanel(inspectBox, p.gold);
        drawRibbon(mainBox.x + mainBox.width * 0.5f, mainBox.y + 4.0f, "Mão Inicial  •  " + pl.name, Color{240, 146, 68, 255}, 21);
        drawRibbon(inspectBox.x + inspectBox.width * 0.5f, inspectBox.y + 4.0f, "Detalhes da Carta", p.gold, 17);

        // Rule hint & hand summary strip
        const std::string subtitle = (canTrade && creatureN < config::kMulliganMinCreatures)
            ? "Menos de 2 criaturas na mão: você pode trocar a mão uma vez. Passe o mouse nas cartas para ler os efeitos."
            : (canTrade ? "Você pode trocar a mão inicial uma vez. Passe o mouse nas cartas para ler os efeitos."
                        : "Mão inicial pronta! Passe o mouse nas cartas para conferir seus efeitos antes de começar.");
        ui::textCentered(ui::fitWithEllipsis(subtitle, mainBox.width - 48, 15.0f, false), mainBox.x + mainBox.width * 0.5f, mainBox.y + 44, 15.0f, p.text);

        // Landscape order strip + creature count badge
        const float stripY = mainBox.y + 78;
        const float chipW = 142.0f;
        const float totalStripW = 4.0f * chipW + 3.0f * 8.0f + 16.0f + 178.0f;
        float sx = mainBox.x + (mainBox.width - totalStripW) * 0.5f;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const LandscapeType lt = pl.landscapes[us(i)];
            const Color lc = ui::landscapeColor(lt);
            const Rectangle cr{sx, stripY, chipW, 28};
            ui::fillRounded(Rectangle{cr.x - 1.2f, cr.y - 1.2f, cr.width + 2.4f, cr.height + 2.4f}, 8.2f, kInk, kInk);
            ui::fillRounded(cr, 7.0f, ColorBrightness(lc, -0.18f), ColorBrightness(lc, -0.38f));
            ui::textCentered(std::to_string(i + 1) + " · " + shortLandscapeName(lt), cr.x + cr.width * 0.5f, cr.y + 6.5f, 12.5f, WHITE, true);
            sx += chipW + 8.0f;
        }
        sx += 8.0f;
        const Rectangle cBadge{sx, stripY, 178, 28};
        const Color cTint = creatureN >= 2 ? p.success : p.warning;
        ui::fillRounded(cBadge, 8.0f, Fade(cTint, 0.20f), Fade(cTint, 0.10f));
        DrawRectangleRoundedLinesEx(cBadge, 0.45f, 8, 1.3f, Fade(cTint, 0.65f));
        ui::textCentered("Criaturas: " + std::to_string(creatureN) + " / " + std::to_string(n), cBadge.x + cBadge.width * 0.5f, cBadge.y + 6.0f, 13.5f, cTint, true);

        // 5 starting cards with hover elevation & selection into inspection panel
        const float cw = 152.0f, ch = 214.0f, gap = 16.0f;
        const float x0 = mainBox.x + (mainBox.width - (static_cast<float>(n) * cw + static_cast<float>(std::max(0, n - 1)) * gap)) * 0.5f;
        const float cardY = mainBox.y + 152.0f;
        int hoveredNow = -1;
        for (int i = 0; i < n; ++i) {
            const Rectangle hit{x0 + static_cast<float>(i) * (cw + gap), cardY, cw, ch};
            if (ui::mouseIn(hit)) hoveredNow = i;
        }
        if (hoveredNow >= 0) mulliganHover_ = hoveredNow;
        if (mulliganHover_ >= n) mulliganHover_ = n - 1;

        for (int i = 0; i < n; ++i) {
            const bool isHov = (hoveredNow == i);
            const bool isSel = (mulliganHover_ == i);
            const float lift = isHov ? -12.0f : (isSel ? -5.0f : 0.0f);
            const Rectangle r{x0 + static_cast<float>(i) * (cw + gap), cardY + lift, cw, ch};
            ui::CardView v;
            v.card = &hand[us(i)];
            v.highlighted = isHov || isSel;
            v.highlightColor = isHov ? p.gold : Fade(p.gold, 0.65f);
            v.showFallbackTitle = true;
            ui::drawCard(*images_, v, r, ui::CardStyle::Mini);
            if (isHov || isSel) {
                DrawRectangleRoundedLinesEx(grow(r, 2.0f), 0.08f, 10, isHov ? 3.2f : 2.0f, isHov ? p.gold : Fade(p.gold, 0.65f));
            }
        }

        // Helpful status note above action buttons
        if (pl.mulligansUsed > 0) {
            ui::textCentered("Mão trocada! Agora clique em Manter a mão para iniciar a partida.", mainBox.x + mainBox.width * 0.5f, mainBox.y + 422, 14.5f, p.gold, true);
        } else {
            ui::textCentered("Passe o cursor sobre qualquer carta acima para ver a arte ampliada e o efeito completo ao lado.", mainBox.x + mainBox.width * 0.5f, mainBox.y + 422, 13.5f, p.muted);
        }

        const float btnY = mainBox.y + 498.0f;
        if (ui::button({mainBox.x + mainBox.width * 0.5f - 236, btnY, 224, 54}, "Trocar a mão", canTrade, ui::ButtonStyle::Secondary, 20)) {
            const ActionResult result = submit(Command::mulligan(viewer_));
            if (!result.ok) toast(result.message);
            mulliganHover_ = 0;
            pullLog();
            audio_.play(ui::Sfx::Draw);
        }
        if (ui::button({mainBox.x + mainBox.width * 0.5f + 12, btnY, 224, 54}, "Manter a mão", !waiting, ui::ButtonStyle::Primary, 20, !canTrade)) {
            if (online()) {
                const ActionResult result = submit(Command::keep(viewer_));
                if (result.ok) screen_ = Screen::Playing;
                else toast(result.message);
            } else {
                ++mulliganCursor_;
                advanceMulligan();
            }
        }

        // Right-side enlarged inspection card + full translated explanation
        const int inspectIdx = (mulliganHover_ >= 0 && mulliganHover_ < n) ? mulliganHover_ : (n > 0 ? 0 : -1);
        if (inspectIdx >= 0) {
            const Card& ic = hand[us(inspectIdx)];
            ui::prefetchCard(*images_, ic);
            const Rectangle cardRect{inspectBox.x + (inspectBox.width - 244.0f) * 0.5f, inspectBox.y + 38.0f, 244.0f, 342.0f};
            ui::fillRounded(grow(cardRect, 4.0f), 12.0f, Color{28, 19, 42, 255}, Color{38, 26, 56, 255});
            DrawRectangleRoundedLinesEx(grow(cardRect, 4.0f), 0.06f, 10, 1.4f, Fade(p.gold, 0.35f));
            ui::CardView lv;
            lv.card = &ic;
            lv.shadow = false;
            lv.showFallbackTitle = true;
            ui::drawCard(*images_, lv, cardRect, ui::CardStyle::Large);

            const Rectangle expBox{inspectBox.x + 18, cardRect.y + cardRect.height + 16, inspectBox.width - 36, inspectBox.y + inspectBox.height - (cardRect.y + cardRect.height + 28)};
            ui::fillRounded(expBox, 10.0f, Fade(BLACK, 0.28f), Fade(BLACK, 0.22f));
            DrawRectangleRoundedLinesEx(expBox, 0.10f, 8, 1.0f, Fade(p.line, 0.35f));
            drawCardExplanation(ic, Rectangle{expBox.x + 10, expBox.y + 8, expBox.width - 20, expBox.height - 14});
        }
#endif
    }

    Vector2 cardOffset(int side, int lane) const {
        float dx = 0, dy = 0;
        if (shake_[side][lane] > 0.0f) {
            const float k = shake_[side][lane] / 0.42f;
            dx += std::sin(shake_[side][lane] * 78.0f) * 7.5f * k;
            dy += std::cos(shake_[side][lane] * 56.0f) * 3.5f * k;
        }
        if (lunge_[side][lane] > 0.0f) {
            // 3-beat combat lunge: quick wind-up pullback -> fast strike surge -> elastic settle back
            const float u = 1.0f - lunge_[side][lane] / 0.40f;
            const auto target = game_->opposingLane(side, lane);
            const layout::Rect a = laneBounds(side, lane).midline();
            const layout::Rect b = laneBounds(target.side, target.lane).midline();
            const float vx = b.x + b.w * 0.5f - a.x - a.w * 0.5f;
            const float vy = b.y + b.h * 0.5f - a.y - a.h * 0.5f;
            const float invLen = 1.0f / std::max(1.0f, std::hypot(vx, vy));
            const float reach = multiBoard() ? 22.0f : 48.0f;
            float dist = 0.0f;
            if (u < 0.24f) {
                dist = -10.0f * std::sin((u / 0.24f) * PI * 0.5f);
            } else if (u < 0.48f) {
                const float q = (u - 0.24f) / 0.24f;
                dist = -10.0f + (reach + 10.0f) * ui::easeInQuad(q);
            } else {
                const float q = (u - 0.48f) / 0.52f;
                dist = reach * (1.0f - ui::easeOutCubic(q)) - 3.5f * std::sin(q * PI) * (1.0f - q);
            }
            dx += vx * invLen * dist;
            dy += vy * invLen * dist;
        }
        if (appear_[side][lane] > 0.0f) {
            dy += (appear_[side][lane] / 0.35f) * (multiBoard() ? 9.0f : 24.0f) * (isMine(side) ? 1.0f : -1.0f);
        }
        return Vector2{dx, dy};
    }

    // ------------------------------------------------------------------ player bars and Building cards (the cartoon HUD, see ui/Hud.hpp)
    // Text on a bar is lifted a little so it sits in the middle of the sign whatever the font's own spacing.
    static constexpr float kBarTextLift = 0.60f;

    // Icon, number and label of a counter on a bar (hand, deck, discard).
    float barCounter(float x, float cy, int kind, int value, const char* label, bool hot) {
        const auto& hud = ui::cabin();
        if (kind == 0) ui::inkCardsIcon(x, cy, 16, Color{236, 226, 196, 255});
        else if (kind == 1) ui::inkCardsIcon(x, cy, 16, Color{112, 196, 214, 255});
        else ui::discardPileIcon(x, cy, 16);
        const std::string n = std::to_string(value);
        const float size = 14.0f;
        ui::signText(n, x + 12, cy - size * kBarTextLift, size, ui::Plank::Dark, true, hot ? hud.gold : Color{0, 0, 0, 0});
        const float lx = x + 12 + ui::textWidth(n, size, true) + 4;
        ui::textOutlined(label, lx, cy - 12.0f * kBarTextLift - 0.5f, 12.0f, hot ? hud.gold : Color{238, 220, 180, 255}, hud.ink, 1.0f, false);
        return lx + ui::textWidth(label, 12.0f, false);
    }

    void drawLocalPlayerBar() {
        const auto& hud = ui::cabin();
        const int side = viewer_;
        Rectangle r = toRl(layout::vp().localBar);
        if (barShake_[side] > 0) {
            const float k = barShake_[side] / 0.44f;
            r.x += std::sin(barShake_[side] * 74.0f) * 6.0f * k;
            r.y += std::cos(barShake_[side] * 52.0f) * 2.0f * k;
        }
        const Player& pl = game_->player(side);
        const bool active = game_->activePlayer() == side && game_->phase() != Phase::Over;
        ui::plank(r, ui::Plank::Dark, 10.0f);
        if (barFlash_[side] > 0.0f) {
            const Color fc = barFlashHeal_[side] ? ui::pal().success : ui::pal().danger;
            ui::fillRounded(r, 10.0f, Fade(fc, 0.40f * (barFlash_[side] / 0.42f)), Fade(fc, 0.14f * (barFlash_[side] / 0.42f)));
        }

        const float cy = r.y + r.height / 2;
#ifdef CW_MOBILE_LAYOUT
        // Left Rail Local Player Status Card: Name banner, HUGE HP + bar, BIG Action Coins box, BIG Hero button, tappable Discard & counts.
        if (active) ui::plankRing(r, 10.0f, Fade(Color{132, 226, 132, 255}, 0.92f), 2.4f);

        const Rectangle tag{r.x + 8.0f, r.y + 8.0f, r.width - 16.0f, 36.0f};
        ui::plank(tag, ui::Plank::Paper, 7.0f, false);
        ui::text(ui::fitWithEllipsis(pl.name, tag.width - 16.0f, 19.5f, true), tag.x + 8.0f, tag.y + 6.0f, 19.5f, hud.paperInk, true);

        const float hpY = r.y + 66.0f;
        ui::heartIcon(r.x + 26.0f, hpY, 24.0f);
        const int hpShown = static_cast<int>(std::lround(shownHp_[side]));
        const std::string hpTxt = std::to_string(hpShown) + (game_->format() == MatchFormat::Doubles ? " (2x2)" : " PV");
        ui::signText(hpTxt, r.x + 48.0f, hpY - 32.0f * 0.56f, 32.0f, ui::Plank::Dark, true);
        const float frac = std::clamp(shownHp_[side] / static_cast<float>(game_->maxHp()), 0.0f, 1.0f);
        const Color hpColor = frac > 0.5f ? Color{108, 206, 112, 255} : (frac > 0.25f ? Color{255, 176, 60, 255} : Color{240, 92, 88, 255});
        ui::healthBar(Rectangle{r.x + 12.0f, r.y + 92.0f, r.width - 24.0f, 14.0f}, frac, hpColor);

        // Big Action Coins box tucked right beside the hand dock
        {
            const Rectangle ab{r.x + 8.0f, r.y + 114.0f, r.width - 16.0f, 80.0f};
            ui::fillRounded(ab, 9.0f, Color{56, 38, 24, 225}, Color{42, 28, 18, 235});
            DrawRectangleRoundedLinesEx(ab, 0.22f, 8, 1.3f, Fade(active ? ui::pal().gold : hud.ink, 0.72f));
            const int maxAct = std::max(config::kActionsPerTurn, game_->actionsLeft());
            const int leftAct = active ? game_->actionsLeft() : 0;
            ui::signTextCentered("AÇÕES  " + std::to_string(leftAct) + "/" + std::to_string(maxAct),
                                 ab.x + ab.width * 0.5f, ab.y + 7.0f, 17.5f, ui::Plank::Dark, true, active ? ui::pal().gold : ui::pal().muted);
            const float pop = actionCoinPop_ > 0.0f ? (1.0f + 0.22f * std::sin((1.0f - actionCoinPop_ / 0.28f) * PI)) : 1.0f;
            const int showCoins = std::min(maxAct, 5);
            const float coinR = showCoins <= 3 ? 16.0f : 12.0f;
            const float spacing = coinR * 2.55f;
            const float x0 = ab.x + ab.width * 0.5f - static_cast<float>(showCoins - 1) * spacing * 0.5f;
            for (int i = 0; i < showCoins; ++i) {
                const bool full = active && i < leftAct;
                ui::coinIcon(x0 + static_cast<float>(i) * spacing, ab.y + 52.0f, coinR * (full ? pop : 1.0f), full);
            }
        }

        // Big Tappable Hero button
        {
            const Rectangle chip = heroChipRect(side);
            if (pl.hero) {
                const bool interactive = screen_ == Screen::Playing && overlay_ == Overlay::None && !zoomCard_;
                const bool canUse = interactive && humanTurn() && myMainPhaseFree() && ruleCache_.valid && ruleCache_.canUseHero;
                const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.0f);
                const ui::Plank kind = pl.heroUsedThisTurn ? ui::Plank::Dark : ui::Plank::Gold;
                ui::plank(chip, kind, 9.0f, false);
                if (canUse) ui::plankRing(chip, 9.0f, Fade(hud.gold, 0.50f + 0.50f * pulse), 2.4f);
                ui::signTextCentered(canUse ? "HERÓI PRONTO" : (pl.heroUsedThisTurn ? "HERÓI (USADO)" : "HERÓI"),
                                     chip.x + chip.width * 0.5f, chip.y + 5.0f, 13.0f, kind, true, canUse ? Color{255, 248, 210, 255} : Color{0, 0, 0, 0});
                ui::signTextCentered(ui::fitWithEllipsis(pl.hero->displayName(), chip.width - 14.0f, 17.0f, true),
                                     chip.x + chip.width * 0.5f, chip.y + 24.0f, 17.0f, kind, true);
            } else {
                ui::plank(chip, ui::Plank::Dark, 9.0f, false);
                ui::signLabel("Sem Herói", chip, 16.5f, ui::Plank::Dark, false);
            }
        }

        // Tappable Discard + Deck/Hand summary pill
        {
            const Rectangle discBtn = discardArea(side);
            ui::plank(discBtn, ui::Plank::Wood, 8.0f, false);
            const float dcy = discBtn.y + discBtn.height * 0.5f;
            ui::discardPileIcon(discBtn.x + 18.0f, dcy, 18.0f);
            ui::signText("Desc. " + std::to_string(pl.discard.size()), discBtn.x + 34.0f, dcy - 16.5f * kBarTextLift, 16.5f, ui::Plank::Wood);
            ui::signTextRight("Bar. " + std::to_string(pl.deck.size()), discBtn.x + discBtn.width - 10.0f, dcy - 15.5f * kBarTextLift, 15.5f, ui::Plank::Wood, true, Color{210, 240, 255, 255});
        }
        drawTeamworkChip(side);
        (void)cy;
#else
        const Rectangle tag{r.x + 6, r.y + 3, 130, r.height - 6};
        ui::plank(tag, ui::Plank::Paper, 6.0f, false);
        const float nameSize = 14.5f;
        ui::text(ui::fitWithEllipsis(pl.name, tag.width - 14, nameSize, true), tag.x + 7,
                 cy - nameSize * kBarTextLift - 0.5f, nameSize, hud.paperInk, true);

        ui::heartIcon(r.x + 156, cy, 13);
        const int hpShown = static_cast<int>(std::lround(shownHp_[side]));
        ui::signText(std::to_string(hpShown) + (game_->format() == MatchFormat::Doubles ? " / dupla" : ""), r.x + 171, cy - 16.0f * kBarTextLift, 16, ui::Plank::Dark);
        const float frac = std::clamp(shownHp_[side] / static_cast<float>(game_->maxHp()), 0.0f, 1.0f);
        const Color hpColor = frac > 0.5f ? Color{108, 206, 112, 255} : (frac > 0.25f ? Color{255, 176, 60, 255} : Color{240, 92, 88, 255});
        ui::healthBar(Rectangle{r.x + 254, cy - 5, 62, 10}, frac, hpColor);

        barCounter(r.x + 330, cy, 0, static_cast<int>(pl.hand.size()), "mão", false);
        barCounter(r.x + 400, cy, 1, static_cast<int>(pl.deck.size()), "baralho", false);
        const Rectangle discardHit{r.x + 470, r.y, 110, r.height};
        const bool hoverDiscard = ui::mouseIn(discardHit) && screen_ == Screen::Playing && overlay_ == Overlay::None;
        barCounter(r.x + 490, cy, 2, static_cast<int>(pl.discard.size()), "descarte", hoverDiscard);
        if (hoverDiscard) ui::tooltip("Clique para ver a pilha de descarte de " + pl.name, ui::mouse());

        {
            const Rectangle chip = heroChipRect(side);
            if (pl.hero) {
                const bool interactive = screen_ == Screen::Playing && overlay_ == Overlay::None;
                const bool canUse = interactive && humanTurn() && myMainPhaseFree() && ruleCache_.valid && ruleCache_.canUseHero;
                const bool hover = interactive && ui::mouseIn(chip);
                const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.0f);
                const ui::Plank kind = pl.heroUsedThisTurn ? ui::Plank::Dark : ui::Plank::Gold;
                ui::plank(chip, kind, 7.0f, false);
                if (hover) ui::fillRounded(chip, 7.0f, Fade(WHITE, 0.2f), Fade(WHITE, 0.08f));
                if (canUse) DrawRectangleRoundedLinesEx(grow(chip, 1.5f), 0.72f, 10, 1.2f, Fade(hud.gold, 0.45f + 0.5f * pulse));
                const std::string label = "Herói: " + pl.hero->displayName() + (pl.heroUsedThisTurn ? " (usado)" : "");
                ui::signText(ui::fitWithEllipsis(label, chip.width - 18, 12.5f, true), chip.x + 9, cy - 12.5f * kBarTextLift - 0.5f, 12.5f, kind);
                if (hover) {
                    std::string tip;
                    if (canUse) tip = "Clique para usar o Herói";
                    else if (humanTurn()) tip = "Ainda não: " + game_->canUseHero().message;
                    else tip = "O Herói só pode ser usado no seu turno";
                    ui::tooltip(tip, ui::mouse());
                }
            } else {
                ui::signText("Sem Herói", chip.x + 8, cy - 12.5f * kBarTextLift - 0.5f, 12.5f, ui::Plank::Dark, false);
            }
        }
        drawTeamworkChip(side);

        if (active) {
            const int max = std::max(config::kActionsPerTurn, game_->actionsLeft());
            const float pop = actionCoinPop_ > 0.0f ? (1.0f + 0.24f * std::sin((1.0f - actionCoinPop_ / 0.28f) * PI)) : 1.0f;
            for (int i = 0; i < max; ++i) {
                const Vector2 c{r.x + r.width - 20 - static_cast<float>(max - 1 - i) * 23, cy};
                const bool full = i < game_->actionsLeft();
                ui::coinIcon(c.x, c.y, 7.5f * (full ? pop : 1.0f), full);
            }
            ui::signTextRight("Ações", r.x + r.width - 26 - static_cast<float>(max) * 23 + 4, cy - 13.0f * kBarTextLift - 0.5f, 13, ui::Plank::Dark);
        }
#endif
    }

    Color tablePlayerColor(int side) const {
        const auto& p = ui::pal();
        if (!game_->alive(side)) return p.faint;
        if (game_->format() == MatchFormat::Doubles) return game_->opponents(viewer_, side) ? Color{243, 155, 151, 255} : Color{142, 222, 207, 255};
        constexpr std::array<Color, kMaxPlayers> seats{{{122, 221, 203, 255}, {255, 178, 130, 255}, {185, 174, 252, 255}, {121, 188, 251, 255}}};
        return seats[us(side)];
    }

    void drawTablePlayerBar(int side) {
        const auto& hud = ui::cabin();
        const Player& player = game_->player(side);
        Rectangle bar = playerArea(side);
        if (barShake_[side] > 0.0f) {
            const float k = barShake_[side] / 0.44f;
            bar.x += std::sin(barShake_[side] * 74.0f) * 5.5f * k;
            bar.y += std::cos(barShake_[side] * 52.0f) * 1.8f * k;
        }
        const Rectangle discard = discardArea(side);
        const bool ally = game_->teammates(viewer_, side);
        const bool active = game_->started() && game_->activePlayer() == side && game_->phase() != Phase::Over;
        const Color accent = tablePlayerColor(side);
        const bool duel = !multiBoard();
        const float cy = bar.y + bar.height / 2;
        ui::plank(bar, ui::Plank::Dark, 9.0f);
        if (barFlash_[side] > 0.0f) {
            const Color fc = barFlashHeal_[side] ? ui::pal().success : ui::pal().danger;
            ui::fillRounded(bar, 9.0f, Fade(fc, 0.42f * (barFlash_[side] / 0.42f)), Fade(fc, 0.14f * (barFlash_[side] / 0.42f)));
        }
        if (active) ui::plankRing(bar, 9.0f, Fade(accent, 0.95f), 2.4f);

        const std::string label = (ally ? "Parceiro · " : "") + player.name;
#ifdef CW_MOBILE_LAYOUT
        const float frac = std::clamp(static_cast<float>(player.hp) / static_cast<float>(game_->maxHp()), 0.0f, 1.0f);
        const Color hpCol = frac > 0.5f ? Color{108, 206, 112, 255} : (frac > 0.25f ? Color{255, 176, 60, 255} : Color{240, 92, 88, 255});
        if (duel) {
            // Stacked 1x1 Opponent Card in Left Rail (h=246)
            const Rectangle tag{bar.x + 8.0f, bar.y + 8.0f, bar.width - 32.0f, 36.0f};
            ui::plank(tag, ui::Plank::Paper, 7.0f, false);
            ui::text(ui::fitWithEllipsis(label, tag.width - 14.0f, 19.0f, true), tag.x + 8.0f, tag.y + 6.0f, 19.0f, player.eliminated ? hud.paperMuted : hud.paperInk, true);
            DrawCircleV(Vector2{bar.x + bar.width - 14.0f, tag.y + tag.height * 0.5f}, 6.2f, hud.ink);
            DrawCircleV(Vector2{bar.x + bar.width - 14.0f, tag.y + tag.height * 0.5f}, 4.4f, accent);

            const float hpY = bar.y + 66.0f;
            ui::heartIcon(bar.x + 26.0f, hpY, 22.0f);
            ui::signText(std::to_string(player.hp) + " PV", bar.x + 48.0f, hpY - 30.0f * 0.56f, 30.0f, ui::Plank::Dark, true,
                         player.eliminated ? Color{176, 160, 136, 255} : Color{0, 0, 0, 0});
            ui::healthBar(Rectangle{bar.x + 12.0f, bar.y + 92.0f, bar.width - 24.0f, 13.0f}, frac, hpCol);

            // Hand & Deck count row
            const float cntY = bar.y + 128.0f;
            ui::inkCardsIcon(bar.x + 22.0f, cntY, 18.0f, Color{236, 226, 196, 255});
            ui::signText("Mão " + std::to_string(player.hand.size()), bar.x + 36.0f, cntY - 17.0f * kBarTextLift, 17.0f, ui::Plank::Dark);
            ui::inkCardsIcon(bar.x + bar.width * 0.54f, cntY, 18.0f, Color{112, 196, 214, 255});
            ui::signText("Bar. " + std::to_string(player.deck.size()), bar.x + bar.width * 0.54f + 14.0f, cntY - 17.0f * kBarTextLift, 17.0f, ui::Plank::Dark);

            // Tappable Discard button
            ui::plank(discard, ui::Plank::Wood, 8.0f, false);
            const float dcy = discard.y + discard.height * 0.5f;
            ui::discardPileIcon(discard.x + 18.0f, dcy, 17.0f);
            ui::signText("Descarte: " + std::to_string(player.discard.size()), discard.x + 34.0f, dcy - 17.0f * kBarTextLift, 17.0f, ui::Plank::Wood);

            // Tappable Hero button
            const Rectangle chip = heroChipRect(side);
            if (player.hero) {
                ui::plank(chip, ui::Plank::Gold, 8.0f, false);
                ui::signLabel(ui::fitWithEllipsis("Herói: " + player.hero->displayName(), chip.width - 14.0f, 16.5f, true), chip, 16.5f, ui::Plank::Gold);
            } else {
                ui::plank(chip, ui::Plank::Dark, 8.0f, false);
                ui::signLabel("Sem Herói", chip, 15.5f, ui::Plank::Dark, false);
            }
        } else if (game_->playerCount() == 3) {
            // 3P Stacked Opponent Card in Left Rail (h=124)
            const Rectangle tag{bar.x + 8.0f, bar.y + 6.0f, bar.width - 30.0f, 30.0f};
            ui::plank(tag, ui::Plank::Paper, 6.0f, false);
            ui::text(ui::fitWithEllipsis(label, tag.width - 12.0f, 16.5f, true), tag.x + 6.0f, tag.y + 4.5f, 16.5f, player.eliminated ? hud.paperMuted : hud.paperInk, true);
            DrawCircleV(Vector2{bar.x + bar.width - 13.0f, tag.y + tag.height * 0.5f}, 5.5f, hud.ink);
            DrawCircleV(Vector2{bar.x + bar.width - 13.0f, tag.y + tag.height * 0.5f}, 3.8f, accent);

            const float hpY = bar.y + 56.0f;
            ui::heartIcon(bar.x + 22.0f, hpY, 18.0f);
            ui::signText(std::to_string(player.hp), bar.x + 38.0f, hpY - 23.0f * 0.56f, 23.0f, ui::Plank::Dark, true);
            ui::healthBar(Rectangle{bar.x + 84.0f, hpY - 6.0f, bar.width - 96.0f, 12.0f}, frac, hpCol);

            const float by = bar.y + 100.0f;
            ui::inkCardsIcon(bar.x + 20.0f, by, 15.0f, Color{236, 226, 196, 255});
            ui::signText(std::to_string(player.hand.size()), bar.x + 32.0f, by - 15.5f * kBarTextLift, 15.5f, ui::Plank::Dark);
            ui::inkCardsIcon(bar.x + 70.0f, by, 15.0f, Color{112, 196, 214, 255});
            ui::signText(std::to_string(player.deck.size()), bar.x + 82.0f, by - 15.5f * kBarTextLift, 15.5f, ui::Plank::Dark);
            ui::plank(discard, ui::Plank::Wood, 7.0f, false);
            ui::discardPileIcon(discard.x + 15.0f, discard.y + discard.height * 0.5f, 15.0f);
            ui::signText(std::to_string(player.discard.size()), discard.x + 30.0f, discard.y + 6.0f, 15.5f, ui::Plank::Wood);
        } else {
            // 4P / 2x2 Compact Stacked Opponent Card in Left Rail (h=84)
            const Rectangle tag{bar.x + 6.0f, bar.y + 5.0f, bar.width - 26.0f, 28.0f};
            ui::plank(tag, ui::Plank::Paper, 6.0f, false);
            ui::text(ui::fitWithEllipsis(label, tag.width - 10.0f, 15.0f, true), tag.x + 6.0f, tag.y + 4.5f, 15.0f, player.eliminated ? hud.paperMuted : hud.paperInk, true);
            DrawCircleV(Vector2{bar.x + bar.width - 12.0f, tag.y + tag.height * 0.5f}, 5.0f, hud.ink);
            DrawCircleV(Vector2{bar.x + bar.width - 12.0f, tag.y + tag.height * 0.5f}, 3.4f, accent);

            const float hpY = bar.y + 54.0f;
            ui::heartIcon(bar.x + 19.0f, hpY, 16.0f);
            ui::signText(std::to_string(player.hp), bar.x + 33.0f, hpY - 21.0f * 0.56f, 21.0f, ui::Plank::Dark, true);
            ui::healthBar(Rectangle{bar.x + 70.0f, hpY - 5.0f, bar.width - 144.0f, 10.0f}, frac, hpCol);
            ui::plank(discard, ui::Plank::Wood, 6.0f, false);
            ui::discardPileIcon(discard.x + 13.0f, discard.y + discard.height * 0.5f, 14.0f);
            ui::signText(std::to_string(player.discard.size()), discard.x + 26.0f, discard.y + 5.5f, 14.5f, ui::Plank::Wood);
        }
        drawTeamworkChip(side);
        (void)cy;
#else
        const Rectangle tag{bar.x + 6, bar.y + 3, duel ? 138.0f : std::max(70.0f, bar.width - 146.0f), bar.height - 6};
        ui::plank(tag, ui::Plank::Paper, 6.0f, false);
        const float nameSize = duel ? 14.0f : 12.5f;
        ui::text(ui::fitWithEllipsis(label, tag.width - 12, nameSize, true), tag.x + 6, cy - nameSize * kBarTextLift - 0.5f, nameSize, player.eliminated ? hud.paperMuted : hud.paperInk, true);
        // the little colour mark that tells the seat apart (the table's rim uses the same colour)
        DrawCircleV(Vector2{tag.x + tag.width + 5, cy}, 3.4f, hud.ink);
        DrawCircleV(Vector2{tag.x + tag.width + 5, cy}, 2.2f, accent);

        if (duel) {
            barCounter(bar.x + 166, cy, 0, static_cast<int>(player.hand.size()), "mão", false);
            barCounter(bar.x + 238, cy, 1, static_cast<int>(player.deck.size()), "baralho", false);
            if (player.hero) {
                const Rectangle chip = heroChipRect(side);
                ui::plank(chip, ui::Plank::Gold, 8.0f, false);
                ui::signText(ui::fitWithEllipsis("Herói: " + player.hero->displayName(), chip.width - 16, 12.0f, true), chip.x + 8, cy - 12.0f * kBarTextLift - 0.5f, 12.0f, ui::Plank::Gold);
            }
        }
        const std::string hp = std::to_string(player.hp);
        const float hpSize = 14.0f;
        const float right = multiBoard() ? bar.x + bar.width - 108 : discard.x - 8;   // the piles stand at the right end of a crowded bar
        ui::signTextRight(hp, right, cy - hpSize * kBarTextLift - 0.5f, hpSize, ui::Plank::Dark, true, player.eliminated ? Color{176, 160, 136, 255} : Color{0, 0, 0, 0});
        ui::heartIcon(right - ui::textWidth(hp, hpSize, true) - 11, cy, 11.5f);
        const bool interactive = screen_ == Screen::Playing && overlay_ == Overlay::None;
        if (!multiBoard()) {
            const bool hover = interactive && ui::mouseIn(discard);
            ui::plank(discard, ui::Plank::Wood, 7.0f, false);
            if (hover) ui::fillRounded(discard, 7.0f, Fade(WHITE, 0.2f), Fade(WHITE, 0.08f));
            ui::discardPileIcon(discard.x + 12, discard.y + discard.height / 2, 14);
            ui::signText(std::to_string(player.discard.size()), discard.x + 23, cy - 13.0f * kBarTextLift - 0.5f, 13, ui::Plank::Wood);
        }
        drawTeamworkChip(side);
        if (interactive) {
            if (!multiBoard() && ui::mouseIn(discard)) ui::tooltip("Ver descarte de " + player.name, ui::mouse());
            else if (ui::mouseIn(bar)) ui::tooltip(player.name + " • " + std::to_string(player.hand.size()) + " na mão • " + std::to_string(player.deck.size()) + " no baralho • " +
                                                  std::to_string(player.hp) + (game_->format() == MatchFormat::Doubles ? " PV da dupla" : " PV"), ui::mouse());
        }
#endif
    }

    // Whose cards face the other way: the opponents'. On a real table they sit across and read their cards the other way up; yours (and your
    // partner's in 2x2, who sits beside you) read upright from where you are.
    bool turnedSeat(int side) const { return side != viewer_ && game_->alive(side) && game_->opponents(viewer_, side); }
    bool turnedAway(int side, int /*lane*/) const { return turnedSeat(side); }

    static void drawRecessedSlot(const layout::TableArea& area, bool isDiscard, bool showEmblem) {
        const Quad base = areaQuad(area);
        const Rectangle bounds = toRl(area.midline());
        CornerScope corners(ui::kCardCorner);
        // Subtle moss depression clipped strictly inside the rounded card shape
        drawTableQuad(base, Fade(Color{30, 44, 28, 255}, 0.24f), Fade(Color{46, 66, 42, 255}, 0.14f));
        outlineTableQuad(base, 1.3f, Fade(Color{26, 38, 22, 255}, 0.42f));
        if (area.world.w > 16.0f && area.world.h > 16.0f) {
            const Quad inner = areaQuad(area.sub({area.world.x + 2.5f, area.world.y + 2.5f, area.world.w - 5.0f, area.world.h - 5.0f}));
            outlineTableQuad(inner, 0.9f, Fade(Color{210, 232, 180, 255}, 0.16f));
        }
        if (showEmblem && bounds.width >= 36.0f) {
            const auto mid = area.point(area.world.x + area.world.w * 0.5f, area.world.y + area.world.h * 0.5f);
            const float r = bounds.width * 0.14f;
            if (isDiscard) {
                DrawLineEx({mid.x - r, mid.y - r}, {mid.x + r, mid.y + r}, 2.0f, Fade(Color{224, 238, 200, 255}, 0.16f));
                DrawLineEx({mid.x + r, mid.y - r}, {mid.x - r, mid.y + r}, 2.0f, Fade(Color{224, 238, 200, 255}, 0.16f));
            } else {
                DrawCircleLinesV({mid.x, mid.y}, r, Fade(Color{224, 238, 200, 255}, 0.16f));
            }
        }
    }

    // Building: its own card behind the lane's tile in 1x1; on a crowded table a strip across the tile showing the illustration.
    void drawBuildingCard(int side, int lane, bool usable) {
        const auto& p = ui::pal();
        const Lane& l = game_->player(side).lanes[us(lane)];
        if (!game_->alive(side)) return;
        const layout::TableArea baseArea = buildingBounds(side, lane);
        layout::TableArea area = baseArea;
        const bool crowded = multiBoard();
        const bool rotated = turnedSeat(side);
        const Vector2 mouse = ui::mouse();
        CornerScope corners(crowded ? 0.12f : ui::kCardCorner);
        if (!l.building || hasIncomingFlight(side, lane, true)) {
            if (crowded) return;
            drawRecessedSlot(baseArea, false, false);
            return;
        }
        if (buildingBounce_[side][lane] > 0.0f && anim()) {
            const float u = 1.0f - buildingBounce_[side][lane] / 0.28f;
            const float sc = 1.0f + 0.12f * std::sin(u * PI * 1.35f) * (1.0f - u);
            const float cx = baseArea.world.x + baseArea.world.w * 0.5f;
            const float cy = baseArea.world.y + baseArea.world.h * 0.5f;
            const float sw = baseArea.world.w * sc, sh = baseArea.world.h * sc;
            area = baseArea.sub({cx - sw * 0.5f, cy - sh * 0.5f, sw, sh});
        }
        const Quad surface = areaQuad(area);
        const Card& b = *l.building;
        const bool hasAbility = (b.program && b.program->activated) || scriptedHasFloop(b.id);
        Quad softShadow = surface;
        for (auto& pt : softShadow) { pt.x += 2.0f; pt.y += 3.0f; }
        drawTableQuad(softShadow, Fade(BLACK, 0.28f), Fade(BLACK, 0.36f));
#ifndef __ANDROID__
        Quad contactShadow = surface;
        for (auto& pt : contactShadow) { pt.x += 0.7f; pt.y += 1.2f; }
        drawTableQuad(contactShadow, Fade(BLACK, 0.24f), Fade(BLACK, 0.30f));
#endif
        const ArtCrop crop = ui::originalCards() ? ArtCrop::Full : ArtCrop::FullPt;
        const float pixels = ui::scale() * (crowded ? 94.0f : layout::vp().duelBuildW);
        std::optional<Texture2D> tex;
        if (pixels > 200.0f && !b.imagePath.empty()) tex = images_->get(b.imagePath, crop);
        if (!tex && !b.smallImagePath.empty()) tex = images_->get(b.smallImagePath, crop);
        if (!tex && !b.imagePath.empty()) tex = images_->get(b.imagePath, crop);
        const Color tint = ui::landscapeColor(b.landscape);
        if (!tex) {
            drawTableQuad(surface, ColorBrightness(tint, -0.5f), ColorBrightness(tint, -0.35f));
        } else if (crowded) {   // the illustration of the card, as a banner across the tile
            const float tw = static_cast<float>(tex->width), th = static_cast<float>(tex->height);
            // a band across the middle of the illustration. drawTableQuad's atlas rectangle is made for render textures (stored upside down), so for
            // this ordinary texture the rectangle is given mirrored: y counted from the bottom and a negative height.
            const float bandTop = th * 0.26f, bandHeight = th * 0.13f;
            const Rectangle art{tw * 0.06f, th - bandTop, tw * 0.88f, -bandHeight};
            drawTableQuad(surface, WHITE, WHITE, &*tex, &art, true, rotated);
        } else {
            const Rectangle src = buildingAtlasSource(side, lane);
            drawTableQuad(surface, WHITE, WHITE, &boardCards_.texture, &src, true, false, true);
        }
        outlineTableQuad(surface, crowded ? 1.4f : 1.3f, Fade(BLACK, 0.7f));
        if (l.buildingFlooped) {   // used this turn: dimmed, with the same round mark the creatures get
            drawTableQuad(surface, Fade(BLACK, 0.34f), Fade(BLACK, 0.34f));
            if (!crowded) {
                const auto mid = area.point(area.world.x + area.world.w / 2, area.world.y + area.world.h * (rotated ? 0.66f : 0.34f));
                DrawCircleV(Vector2{mid.x, mid.y}, 9.5f, Fade(BLACK, 0.55f));
                DrawCircleLinesV(Vector2{mid.x, mid.y}, 9.5f, Fade(p.gold, 0.9f));
                ui::textCentered("F", mid.x, mid.y - 6.0f, 12.5f, p.gold, true);
            }
        }
        if (usable && hasAbility && !l.buildingFlooped) {
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.0f);
            outlineTableQuad(surface, 2.2f, Fade(p.teal, 0.35f + 0.6f * pulse));
        }
        const bool hover = area.contains(mouse.x, mouse.y);
        if (hover && overlay_ == Overlay::None) {
            if (usable && hasAbility && !l.buildingFlooped) ui::tooltip("Clique para usar a habilidade desta construção.", mouse);
            else if (crowded) ui::tooltip("Construção: " + b.displayName() + (hasAbility ? (l.buildingFlooped ? " (cansada)" : " (tem habilidade FLOOP)") : ""), mouse);
        }
    }

    using Quad = std::array<Vector2, 4>;

    static Quad areaQuad(const layout::TableArea& area) {
        Quad result;
        const auto points = area.corners();
        for (size_t i = 0; i < result.size(); ++i) result[i] = {points[i].x, points[i].y};
        return result;
    }

    // Render the card (scan and live counters) at its natural aspect into one atlas cell, then map the cell onto the hit-test quad:
    // the details stay together at every angle. The atlas is drawn at atlasScale_ pixels per unit, which follows the draw scale of the
    // window (so the cards are as sharp as the screen allows); atlasRect is in atlas units, atlasSource in texture pixels.
    Rectangle atlasRect(int side, int lane) const {
        return {static_cast<float>(lane*kAtlasCell+4), static_cast<float>(side*kAtlasCell+4), 128, multiBoard() ? 162.0f : 180.0f};
    }
    Rectangle atlasSource(int side, int lane) const {
        const Rectangle r = atlasRect(side, lane);
        const float k = static_cast<float>(atlasScale_);
        return {r.x * k, r.y * k, r.width * k, r.height * k};
    }
    Rectangle discardAtlasRect(int side) const {
        return {static_cast<float>(side * kAtlasCell + 4), static_cast<float>(kMaxPlayers * kAtlasCell + 4), 128.0f, 180.0f};
    }
    Rectangle discardAtlasSource(int side) const {
        const Rectangle r = discardAtlasRect(side);
        const float k = static_cast<float>(atlasScale_);
        return {r.x * k, r.y * k, r.width * k, r.height * k};
    }
    Rectangle buildingAtlasRect(int side, int lane) const {
        return {static_cast<float>(lane * kAtlasCell + 4), static_cast<float>((side + 2) * kAtlasCell + 4), 128.0f, 180.0f};
    }
    Rectangle buildingAtlasSource(int side, int lane) const {
        const Rectangle r = buildingAtlasRect(side, lane);
        const float k = static_cast<float>(atlasScale_);
        return {r.x * k, r.y * k, r.width * k, r.height * k};
    }

    // The atlas is drawn again only when something it shows changed (a creature, its numbers or state, a picture that has just loaded, the scale):
    // most frames of a game it is exactly the same, and drawing a dozen cards into it is the second most costly thing the frame does.
    std::uint64_t boardCardsSignature(int scaleWanted) const {
        std::uint64_t h = 1469598103934665603ULL;
        const auto mix = [&h](std::uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2); };
        const ArtCrop crop = ui::originalCards() ? ArtCrop::Full : ArtCrop::FullPt;
        const auto cardTexSig = [&](const Card& c) -> std::uint64_t {
            const unsigned hi = c.imagePath.empty() ? 0u : images_->textureId(c.imagePath, crop);
            const unsigned sm = c.smallImagePath.empty() ? 0u : images_->textureId(c.smallImagePath, crop);
            return (static_cast<std::uint64_t>(hi) << 32) | static_cast<std::uint64_t>(sm);
        };
        mix(static_cast<std::uint64_t>(scaleWanted));
        mix(multiBoard() ? 1u : 0u);
        mix(ui::originalCards() ? 1u : 0u);
        mix(settings_.highResCards ? 1u : 0u);
        for (int side = 0; side < game_->playerCount(); ++side) {
            const auto& pl = game_->player(side);
            if (pl.discard.empty()) {
                mix(0x17u);
            } else {
                mix(static_cast<std::uint64_t>(pl.discard.back().id) * 193u + (turnedSeat(side) ? 1u : 0u));
                mix(cardTexSig(pl.discard.back()));
            }
            if (!game_->alive(side)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const auto& l = pl.lanes[us(lane)];
                if (!multiBoard() && side < 2) {
                    if (l.building) {
                        mix(static_cast<std::uint64_t>(l.building->id) * 257u + (turnedSeat(side) ? 1u : 0u));
                        mix(cardTexSig(*l.building));
                    } else {
                        mix(0x33u);
                    }
                }
                if (!l.creature) { mix(0x51u); continue; }
                mix(static_cast<std::uint64_t>(l.creature->id) * 131 + static_cast<std::uint64_t>(l.damage));
                mix(cardTexSig(*l.creature));
                mix(static_cast<std::uint64_t>(game_->effectiveAttack(side, lane) + 1000) * 4099 + static_cast<std::uint64_t>(game_->effectiveDefense(side, lane) + 1000));
                mix((l.exhausted ? 1u : 0u) | (l.flooped ? 2u : 0u) | (turnedAway(side, lane) ? 4u : 0u) | (static_cast<std::uint64_t>(l.attackTokens) << 3));
            }
        }
        return h;
    }

    void prepareBoardCards() {
#ifdef __ANDROID__
        const int want = std::clamp(static_cast<int>(std::ceil(ui::scale() - 0.01f)), 1, 2);
#else
        const int want = std::clamp(static_cast<int>(std::ceil(ui::scale() - 0.01f)), 1, 3);
#endif
        const bool recreated = want != atlasScale_ || !IsRenderTextureValid(boardCards_);
        if (recreated) {
            if (IsRenderTextureValid(boardCards_)) UnloadRenderTexture(boardCards_);
            boardCards_ = LoadRenderTexture(4 * kAtlasCell * want, (kMaxPlayers + 1) * kAtlasCell * want);
            SetTextureFilter(boardCards_.texture, TEXTURE_FILTER_BILINEAR);
            SetTextureWrap(boardCards_.texture, TEXTURE_WRAP_CLAMP);
            atlasScale_ = want;
            quickAtlasValid_ = false;
        }
        const std::uint64_t qfp = quickBoardFingerprint() ^ (settings_.highResCards ? 0x55AA55AA55AA55AAULL : 0ULL);
        const unsigned gen = images_->generation();
        const bool orig = ui::originalCards();
        const bool multi = multiBoard();
        if (!recreated && quickAtlasValid_ && qfp == quickAtlasFp_ && want == quickAtlasScale_ &&
            gen == quickAtlasGen_ && orig == quickAtlasOrig_ && multi == quickAtlasMulti_) {
            return;
        }
        quickAtlasFp_ = qfp;
        quickAtlasScale_ = want;
        quickAtlasGen_ = gen;
        quickAtlasOrig_ = orig;
        quickAtlasMulti_ = multi;
        quickAtlasValid_ = true;
        const std::uint64_t signature = boardCardsSignature(want);
        if (!recreated && signature == boardCardsSignature_) return;
        boardCardsSignature_ = signature;
        const ui::CardStyle style = ui::CardStyle::Mini;
        Camera2D atlasCamera{};
        atlasCamera.zoom = static_cast<float>(want);
        BeginTextureMode(boardCards_);
        ClearBackground(BLANK);
        BeginMode2D(atlasCamera);
        const ui::ScaleScope atlasScale(static_cast<float>(want));   // fonts and picture sizes are chosen for the atlas, not for the window
        for (int side = 0; side < game_->playerCount(); ++side) {
            const auto& pl = game_->player(side);
            if (!pl.discard.empty()) {
                ui::CardView dv;
                dv.card = &pl.discard.back();
                dv.rotated = turnedSeat(side);
                ui::drawCard(*images_, dv, discardAtlasRect(side), ui::CardStyle::Mini);
            }
            if (!game_->alive(side)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const auto& l = pl.lanes[us(lane)];
                if (!multiBoard() && l.building && side < 2) {
                    ui::CardView bv;
                    bv.card = &*l.building;
                    bv.rotated = turnedSeat(side);
                    bv.shadow = false;
                    ui::drawCard(*images_, bv, buildingAtlasRect(side, lane), ui::CardStyle::Mini);
                }
                if (!l.creature) continue;
                ui::CardView view;
                view.card = &*l.creature;
                view.onBoard = true;
                view.damage = l.damage;
                view.shownAttack = game_->effectiveAttack(side, lane);
                view.shownDefense = game_->effectiveDefense(side, lane);
                view.exhausted = l.exhausted;
                view.flooped = l.flooped;
                view.attackTokens = l.attackTokens;
                view.rotated = turnedAway(side, lane);   // (the pulsing "can use its ability" ring is drawn on the table, so the atlas stays still between changes)
                ui::drawCard(*images_, view, atlasRect(side,lane), style);
            }
        }
        EndMode2D();
        EndTextureMode();
        if (IsTextureValid(boardCards_.texture)) {
            GenTextureMipmaps(&boardCards_.texture);
            SetTextureFilter(boardCards_.texture, TEXTURE_FILTER_TRILINEAR);
        }
    }

    static Quad tableQuad(layout::Rect r) {
        return {{{layout::tableX(r.x, r.y), r.y},
                 {layout::tableX(r.x, r.y + r.h), r.y + r.h},
                 {layout::tableX(r.x + r.w, r.y + r.h), r.y + r.h},
                 {layout::tableX(r.x + r.w, r.y), r.y}}};
    }

    // Batched rounded-corner solid quad rendered with the default shader (ZERO shader switches / pipeline flushes).
    static void drawRoundedSolidQuad(const Quad& quad, float cornerFrac, Color far, Color near) {
        const float wTop = std::hypot(quad[3].x - quad[0].x, quad[3].y - quad[0].y);
        const float hSide = std::hypot(quad[1].x - quad[0].x, quad[1].y - quad[0].y);
        const float radius = cornerFrac * std::min(wTop, hSide);
        const Texture2D shapeTex = GetShapesTexture();
        const Rectangle shapeSrc = GetShapesTextureRectangle();
        const float su = (shapeSrc.x + shapeSrc.width * 0.5f) / static_cast<float>(shapeTex.width);
        const float sv = (shapeSrc.y + shapeSrc.height * 0.5f) / static_cast<float>(shapeTex.height);
        if (radius < 1.2f) {
            rlSetTexture(shapeTex.id);
            rlBegin(RL_QUADS);
            for (std::size_t i = 0; i < 4; ++i) {
                const Color tint = (i == 1 || i == 2) ? near : far;
                rlColor4ub(tint.r, tint.g, tint.b, tint.a);
                rlTexCoord2f(su, sv);
                rlVertex2f(quad[i].x, quad[i].y);
            }
            rlEnd();
            rlSetTexture(0);
            return;
        }
        constexpr int kArc = 4;
        std::array<Vector2, 4 * (kArc + 1)> pts;
        std::size_t n = 0;
        float minY = quad[0].y, maxY = quad[0].y;
        Vector2 ctr{0.0f, 0.0f};
        for (std::size_t i = 0; i < 4; ++i) {
            ctr.x += quad[i].x * 0.25f;
            ctr.y += quad[i].y * 0.25f;
            minY = std::min(minY, quad[i].y);
            maxY = std::max(maxY, quad[i].y);
            const Vector2 prev = quad[(i + 3) % 4], cur = quad[i], next = quad[(i + 1) % 4];
            const float inLen = std::max(0.001f, std::hypot(cur.x - prev.x, cur.y - prev.y));
            const float outLen = std::max(0.001f, std::hypot(next.x - cur.x, next.y - cur.y));
            const float cut = std::min(radius, std::min(inLen, outLen) * 0.48f);
            const Vector2 a{cur.x + (prev.x - cur.x) * cut / inLen, cur.y + (prev.y - cur.y) * cut / inLen};
            const Vector2 b{cur.x + (next.x - cur.x) * cut / outLen, cur.y + (next.y - cur.y) * cut / outLen};
            for (int s = 0; s <= kArc; ++s) {
                const float k = static_cast<float>(s) / static_cast<float>(kArc), m = 1.0f - k;
                pts[n++] = {m * m * a.x + 2.0f * m * k * cur.x + k * k * b.x, m * m * a.y + 2.0f * m * k * cur.y + k * k * b.y};
            }
        }
        const float spanY = std::max(0.001f, maxY - minY);
        const auto colorAt = [&](float py) -> Color {
            const float t = std::clamp((py - minY) / spanY, 0.0f, 1.0f);
            const auto lerp = [t](unsigned char x, unsigned char y) {
                return static_cast<unsigned char>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t + 0.5f);
            };
            return {lerp(far.r, near.r), lerp(far.g, near.g), lerp(far.b, near.b), lerp(far.a, near.a)};
        };
        const Color cc = colorAt(ctr.y);
        rlSetTexture(shapeTex.id);
        rlBegin(RL_TRIANGLES);
        for (std::size_t i = 0; i < n; ++i) {
            const Vector2 a = pts[i], b = pts[(i + 1) % n];
            const Color ca = colorAt(a.y), cb = colorAt(b.y);
            rlColor4ub(cc.r, cc.g, cc.b, cc.a); rlTexCoord2f(su, sv); rlVertex2f(ctr.x, ctr.y);
            rlColor4ub(ca.r, ca.g, ca.b, ca.a); rlTexCoord2f(su, sv); rlVertex2f(a.x, a.y);
            rlColor4ub(cb.r, cb.g, cb.b, cb.a); rlTexCoord2f(su, sv); rlVertex2f(b.x, b.y);
        }
        rlEnd();
        rlSetTexture(0);
    }

    // `rotated`: the picture is mapped a half turn round, for the cards of the far side of the table (they face the other player).
    // `alreadyRounded`: true when `texture` already has alpha-clipped rounded corners (e.g. `boardCards_` atlas), skipping redundant shader switches.
    static void drawTableQuad(const Quad& quad, Color far, Color near, const Texture2D* texture = nullptr, const Rectangle* atlas = nullptr, bool fill = true,
                              bool rotated = false, bool alreadyRounded = false) {
        if (!texture) {
            drawRoundedSolidQuad(quad, g_quadCorner, far, near);
            return;
        }
        float u = 0.5f, v = 0.5f;
        const float width = std::hypot(quad[3].x-quad[0].x, quad[3].y-quad[0].y);
        const float height = std::hypot(quad[1].x-quad[0].x, quad[1].y-quad[0].y);
        if (!atlas && fill) {
            const float ratio = (width / height) / (static_cast<float>(texture->width) / static_cast<float>(texture->height));
            u *= std::min(ratio, 1.0f);
            v *= std::min(1.0f / ratio, 1.0f);
        }
        std::array<Vector2, 4> uv{{{0.5f - u, 0.5f - v}, {0.5f - u, 0.5f + v},
                                         {0.5f + u, 0.5f + v}, {0.5f + u, 0.5f - v}}};
        if (atlas) {
            const float x = atlas->x / texture->width, y = 1 - atlas->y / texture->height;
            const float right = x + atlas->width / texture->width, bottom = y - atlas->height / texture->height;
            uv = {{{x,y}, {x,bottom}, {right,bottom}, {right,y}}};
        }
        if (rotated) uv = {{uv[2], uv[3], uv[0], uv[1]}};
        // Printed-card corners: the mask clips the picture too, so the square texture never shows under a round frame.
        const bool rounded = !alreadyRounded && g_quadCorner > 0.0f && height > 1.0f;
        if (rounded) ui::beginRounded(width / height, Vector4{uv[0].x, uv[0].y, uv[2].x, uv[2].y}, g_quadCorner);
        rlSetTexture(texture->id);
        rlBegin(RL_QUADS);
        for (std::size_t i = 0; i < quad.size(); ++i) {
            const Color tint = i == 1 || i == 2 ? near : far;
            rlColor4ub(tint.r, tint.g, tint.b, tint.a);
            rlTexCoord2f(uv[i].x, uv[i].y);
            rlVertex2f(quad[i].x, quad[i].y);
        }
        rlEnd();
        rlSetTexture(0);
        if (rounded) ui::endRounded();
    }

    static void outlineTableQuad(const Quad& quad, float stroke, Color color) {
        const float short_side = std::min(std::hypot(quad[3].x-quad[0].x, quad[3].y-quad[0].y), std::hypot(quad[1].x-quad[0].x, quad[1].y-quad[0].y));
        const float radius = g_quadCorner * short_side;
        if (radius < 1.5f) {
            for (std::size_t i = 0; i < quad.size(); ++i) DrawLineEx(quad[i], quad[(i + 1) % quad.size()], stroke, color);
            return;
        }
        // Straight edges shortened by the radius, corners as quadratic curves through the original vertex.
#ifdef __ANDROID__
        constexpr int kSteps = 4;
#else
        constexpr int kSteps = 6;
#endif
        std::array<Vector2, 4 * (kSteps + 1)> path;
        std::size_t n = 0;
        for (std::size_t i = 0; i < quad.size(); ++i) {
            const Vector2 prev = quad[(i + 3) % 4], cur = quad[i], next = quad[(i + 1) % 4];
            const float inLen = std::hypot(cur.x - prev.x, cur.y - prev.y), outLen = std::hypot(next.x - cur.x, next.y - cur.y);
            const float cut = std::min(radius, std::min(inLen, outLen) * 0.5f);
            const Vector2 a{cur.x + (prev.x - cur.x) * cut / inLen, cur.y + (prev.y - cur.y) * cut / inLen};
            const Vector2 b{cur.x + (next.x - cur.x) * cut / outLen, cur.y + (next.y - cur.y) * cut / outLen};
            for (int s = 0; s <= kSteps; ++s) {
                const float k = static_cast<float>(s) / kSteps, m = 1.0f - k;
                path[n++] = Vector2{m * m * a.x + 2 * m * k * cur.x + k * k * b.x, m * m * a.y + 2 * m * k * cur.y + k * k * b.y};
            }
        }
        for (std::size_t i = 0; i < n; ++i) DrawLineEx(path[i], path[(i + 1) % n], stroke, color);
    }

    void drawCabinSpan(float x0, float x1) const {
        const float width = std::max(1.0f, x1 - x0);
        if (IsTextureValid(cabin_)) {
            const float w = static_cast<float>(cabin_.width), h = static_cast<float>(cabin_.height);
            // Keep the furniture at the back of the playing space. Stretch only the empty foreground.
            DrawTexturePro(cabin_, {0, 0, w, h * 0.57f}, {x0, 0, width, 222}, {}, 0, WHITE);
            DrawTexturePro(cabin_, {0, h * 0.57f, w, h * 0.43f}, {x0, 222, width, 498}, {}, 0, WHITE);
        } else {
            DrawRectangleGradientV(static_cast<int>(x0), 0, static_cast<int>(width) + 2, 720, {159, 148, 103, 255}, {215, 222, 151, 255});
            for (int i = -6; i < 12; ++i)
                DrawLineEx({x0 + i * 120.0f, 110}, {x0 + i * 187.0f - 160, 720}, 2, {151, 158, 109, 255});
        }
    }

    void drawCabin(float width) const {
        drawCabinSpan(0.0f, width);
    }

    // Cabin, table and the side panel's boards: everything behind the match that never changes while it is played.
    void drawTableSurfaceNow() const {
        const Rectangle v = visibleArea();
        const auto& vp = layout::vp();
        const float sideX = vp.sideX;
        const float rightEdge = std::max(sideX + vp.sideW, v.x + v.width);
#ifdef CW_MOBILE_LAYOUT
        const float leftEdge = std::min(0.0f, v.x);
        drawCabinSpan(vp.playX, sideX);
        if (tableStyle_ == "legacy") drawTableSurfaceLegacy();
        else tableArt_.draw(layout::tableMat(multiBoard()));
        drawWoodBoard(Rectangle{leftEdge, std::min(0.0f, v.y), vp.playX - leftEdge, std::max(720.0f, v.height)}, true);
        drawWoodBoard(Rectangle{sideX, std::min(0.0f, v.y), rightEdge - sideX, std::max(720.0f, v.height)}, false);
#else
        drawCabinSpan(std::min(0.0f, v.x), sideX);
        if (tableStyle_ == "legacy") drawTableSurfaceLegacy();   // the previous flat felt, kept for before/after comparisons
        else tableArt_.draw(layout::tableMat(multiBoard()));
        drawWoodBoard(Rectangle{sideX, std::min(0.0f, v.y), rightEdge - sideX, std::max(720.0f, v.height)}, false);
#endif
    }

    bool tableLayerReady() const { return !tableLayerBroken_ && IsRenderTextureValid(tableLayer_); }

    std::uint64_t terrainLayerSignature() const {
        if (!game_) return 0;
        std::uint64_t h = 1469598103934665603ULL;
        const auto mix = [&h](std::uint64_t v) { h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2); };
        mix(static_cast<std::uint64_t>(game_->playerCount()));
        mix(static_cast<std::uint64_t>(viewer_));
        mix(ui::originalCards() ? 1u : 0u);
        const ArtCrop crop = ui::originalCards() ? ArtCrop::Full : ArtCrop::FullPt;
        for (int side = 0; side < game_->playerCount(); ++side) {
            const bool alive = game_->alive(side);
            mix(alive ? 1u : 0u);
            if (!alive) continue;
            const auto& pl = game_->player(side);
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& t = pl.lanes[us(lane)];
                const LandscapeType lt = pl.landscapes[us(lane)];
                mix(static_cast<std::uint64_t>(lt) * 31u + (t.faceDown ? 1u : 0u) + (t.frozen ? 2u : 0u));
                if (!t.faceDown) {
                    if (const Card* art = landscapeCardFor(lt, lane)) {
                        mix(static_cast<std::uint64_t>(images_->textureId(art->imagePath, crop)));
                    }
                }
            }
        }
        return h;
    }

    // Draws the static layer (cabin, wooden table, side boards, and static landscape tiles) again only when size,
    // layout, style, or terrain state/textures changed — eliminating ~48+ per-frame terrain shader/quad draws!
    void prepareTableLayer() {
        if (tableLayerBroken_) return;
        const Vector2 fb = ui::framebufferSize();
        const int w = static_cast<int>(fb.x), h = static_cast<int>(fb.y);
        if (w <= 0 || h <= 0) return;
        const bool multi = multiBoard();
        const Rectangle v = visibleArea();
        const float sideX = layout::vp().sideX;
        const float leftW = layout::vp().leftW;
        const std::uint64_t tSig = terrainLayerSignature();
        const bool sizeChanged = !IsRenderTextureValid(tableLayer_) || w != tableLayerW_ || h != tableLayerH_;
        const bool contentChanged = sizeChanged || multi != tableLayerMulti_ || tableStyle_ != tableLayerStyle_ ||
            std::fabs(ui::scale() - tableLayerScale_) >= 1e-4f || std::fabs(v.x - tableLayerVisX_) >= 0.5f ||
            std::fabs(v.width - tableLayerVisW_) >= 0.5f || std::fabs(sideX - tableLayerSideX_) >= 0.5f ||
            std::fabs(leftW - tableLayerLeftW_) >= 0.5f || tSig != tableLayerTerrainSig_ || !tableLayerHasTerrains_;
        if (!contentChanged) return;
        if (sizeChanged) {
            if (IsRenderTextureValid(tableLayer_)) UnloadRenderTexture(tableLayer_);
            tableLayer_ = LoadRenderTexture(w, h);
            if (!IsRenderTextureValid(tableLayer_)) { tableLayerBroken_ = true; return; }   // the driver refused: it is drawn directly, as before
            SetTextureFilter(tableLayer_.texture, TEXTURE_FILTER_BILINEAR);   // copied 1:1, so every pixel is exactly the one that was drawn
            SetTextureWrap(tableLayer_.texture, TEXTURE_WRAP_CLAMP);
            tableLayerW_ = w;
            tableLayerH_ = h;
        }
        tableLayerMulti_ = multi;
        tableLayerStyle_ = tableStyle_;
        tableLayerScale_ = ui::scale();
        tableLayerVisX_ = v.x;
        tableLayerVisW_ = v.width;
        tableLayerSideX_ = sideX;
        tableLayerLeftW_ = leftW;
        tableLayerTerrainSig_ = tSig;
        tableLayerHasTerrains_ = game_.has_value();
        BeginTextureMode(tableLayer_);
        ClearBackground(BLANK);
        BeginMode2D(ui::camera());
        drawTableSurfaceNow();
        if (game_) {
            for (const bool wantNear : {false, true}) {
                for (int side = 0; side < game_->playerCount(); ++side) {
                    if (!game_->alive(side)) continue;
                    for (int lane = 0; lane < config::kLaneCount; ++lane) {
                        if (laneBounds(side, lane).frontAtTop != wantNear) continue;
                        drawTableTerrainStatic(side, lane);
                    }
                }
            }
        }
        EndMode2D();
        EndTextureMode();
    }

    void drawTableSurface() const {
        if (tableLayerReady()) {
            DrawTexturePro(tableLayer_.texture, Rectangle{0, 0, static_cast<float>(tableLayerW_), -static_cast<float>(tableLayerH_)}, visibleArea(), Vector2{0, 0}, 0.0f, WHITE);
            return;
        }
        drawTableSurfaceNow();
    }

    void drawTableSurfaceLegacy() const {
        const auto felt = layout::tableMat(multiBoard());
        const Quad edge = tableQuad({felt.x-10, felt.y-5, felt.w+20, felt.h+14});
        const Color ink{54, 52, 39, 255};
        Quad shadow = edge;
        for (auto& pt : shadow) { pt.x += 23; pt.y += 79; }
        drawTableQuad(shadow, Fade(ink, 0.14f), Fade(ink, 0.26f));
        for (const int corner : {0, 3, 1, 2}) {
            const bool left = corner < 2, front = corner == 1 || corner == 2;
            const float x = edge[corner].x + (left ? 16 : -34), y = edge[corner].y;
            const float foot = x + (left ? -7 : 7), length = front ? 91 : 65;
            DrawEllipse(static_cast<int>(foot + 11), static_cast<int>(y + length + 1), 18, 4, Fade(ink, 0.27f));
            const Quad leg{{{x, y}, {foot, y + length}, {foot + 12, y + length}, {x + 21, y}}};
            drawTableQuad(leg, {84, 83, 61, 255}, {116, 111, 78, 255});
            outlineTableQuad(leg, 2, ink);
            DrawLineEx({x + 6, y + 10}, {foot + 4, y + length - 1}, 1.4f, {156, 149, 103, 255});
        }
        const Quad front{{edge[1], {edge[1].x + 2, edge[1].y + 12}, {edge[2].x - 2, edge[2].y + 12}, edge[2]}};
        drawTableQuad(front, {135, 112, 73, 255}, {96, 82, 58, 255});
        outlineTableQuad(front, 2, ink);
        drawTableQuad(edge, {190, 164, 108, 255}, {166, 138, 89, 255});
        outlineTableQuad(edge, 2, ink);
        const Quad mat = tableQuad(layout::tableMat(multiBoard()));
        drawTableQuad(mat, {111, 139, 100, 255}, {88, 115, 84, 255});
        outlineTableQuad(mat, 2, {68, 77, 54, 255});
        outlineTableQuad(tableQuad({felt.x+6, felt.y+5, felt.w-12, felt.h-11}), 1, {149, 161, 115, 255});
    }

    std::optional<int> selftestFightLane() const {
        if (!selftest_ || shotFight_ || screen_ != Screen::Playing || !humanTurn() || game_->phase() != Phase::Fight ||
            game_->pendingChoice() || game_->turnNumber() < 4) return std::nullopt;
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const FightPreview preview = game_->previewFight(lane);
            if (preview.valid && (!preview.direct || game_->turnNumber() >= 7)) return lane;
        }
        return std::nullopt;
    }

    Vector2 tablePointer() const {
        if (fightFreeze_ == 1) {
            if (const auto lane = selftestFightLane()) return centerOf(slotRect(viewer_, *lane));
        }
        if (selftest_ && shotInitial_ && !shotInitialFocus_ && multiBoard()) return centerOf(toRl(laneBounds(viewer_,0).midline()));
        if (selftest_ && (midFreeze_ == 2 || midFreeze_ == 3)) {
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                if (game_->player(viewer_).lanes[us(lane)].creature) return centerOf(slotRect(viewer_, lane));
            }
            return centerOf(toRl(laneBounds(viewer_, 0).midline()));
        }
        return selftest_ ? Vector2{-1,-1} : ui::mouse();
    }

    std::optional<LanePosition> hoveredTableLane(Vector2 mouse) const {
        if (screen_ != Screen::Playing || overlay_ != Overlay::None || game_->pendingChoice() || target_.active ||
            thaw_.active || drag_.active || selected_ >= 0) return std::nullopt;
        for (int side = 0; side < game_->playerCount(); ++side) {
            if (!game_->alive(side)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                if (laneBounds(side, lane).contains(mouse.x, mouse.y)) return LanePosition{side, lane};
            }
        }
        return std::nullopt;
    }

    std::optional<LanePosition> inspectionLane() const {
#ifdef CW_MOBILE_LAYOUT
        if (multiBoard() && touchInspectLane_) return touchInspectLane_;
#endif
        if (!multiBoard() || (!IsKeyDown(KEY_LEFT_SHIFT) && !IsKeyDown(KEY_RIGHT_SHIFT) &&
                              !(selftest_ && midFreeze_ == 3))) return std::nullopt;
        return hoveredTableLane(tablePointer());
    }

    void drawMatchupInspector(LanePosition first) {
        const auto& p = ui::pal();
        const auto second = game_->opposingLane(first.side, first.lane);
        if (!game_->alive(second.side)) return;
#ifdef CW_MOBILE_LAYOUT
        const auto& vp = layout::vp();
        const float px = vp.safeL + (vp.safeW - 916.0f) * 0.5f;
        const Rectangle panel{px, 118.0f, 916.0f, 456.0f};
#else
        const Rectangle panel{42,53,916,425};
#endif
        ui::panel(panel, p.panel);
        ui::text("Confronto de faixas", panel.x + 20, panel.y + 12, 26, p.gold, true);
#ifdef CW_MOBILE_LAYOUT
        if (ui::button({panel.x + panel.width - 134, panel.y + 10, 118, 40}, "Fechar", true, ui::ButtonStyle::Secondary, 18)) {
            touchInspectLane_.reset();
        }
#else
        ui::textRight("Solte Shift para voltar à mesa", panel.x + panel.width - 22, panel.y + 20, 16, p.muted);
#endif
        int column = 0;
        for (auto pos : {first, second}) {
            const float x = panel.x + 18.0f + column++ * 448;
            const auto& player = game_->player(pos.side);
            const auto& lane = player.lanes[us(pos.lane)];
            const auto type = player.landscapes[us(pos.lane)];
            const Color color = tablePlayerColor(pos.side);
            const Rectangle card{x, panel.y + 89, 160, 224};
            ui::text(ui::fitWithEllipsis("J" + std::to_string(pos.side+1) + " · " + player.name +
                     "  /  Faixa " + std::to_string(pos.lane+1), 420, 20, true), x, panel.y + 55, 20, color, true);
            const Card* shown = lane.creature ? &*lane.creature : lane.building ? &*lane.building : nullptr;
            if (shown) {
                ui::CardView view;
                view.card = shown;
                if (lane.creature) {
                    view.onBoard = true;
                    view.damage = lane.damage;
                    view.shownAttack = game_->effectiveAttack(pos.side,pos.lane);
                    view.shownDefense = game_->effectiveDefense(pos.side,pos.lane);
                }
                ui::drawCard(*images_,view,card,ui::CardStyle::Large);
            } else if (!lane.faceDown) {
                if (const Card* terrain = landscapeCardFor(type,pos.lane)) {
                    if (auto texture = images_->get(terrain->imagePath, ui::originalCards() ? ArtCrop::Full : ArtCrop::FullPt))
                        DrawTexturePro(*texture,{0,0,static_cast<float>(texture->width),static_cast<float>(texture->height)},card,{},0,WHITE);
                }
            }
            const float tx = x + 174;
            float y = card.y;
            y += ui::wrapped(shown ? shown->displayName() : "Faixa vazia",tx,y,247,22,p.text,3,true)+8;
            if (lane.creature) {
                const auto attack = std::to_string(game_->effectiveAttack(pos.side,pos.lane));
                const auto hp = std::to_string(std::max(0, game_->effectiveDefense(pos.side,pos.lane)-lane.damage));
                ui::text("Ataque " + attack + "    Vida " + hp,tx,y,19,p.gold,true);
                y += 27;
                const char* status = lane.flooped ? "Floop" : lane.exhausted ? "Esgotada" : "Pronta";
                ui::text(std::string(status) + (lane.shielded ? " · Protegida" : ""),tx,y,16,color,true);
                y += 26;
            }
            if (shown) ui::wrapped(shown->displayAbility(),tx,y,247,16,p.text,std::max(1,static_cast<int>((panel.y + 331 - y)/21)));
            ui::text(std::string(ptName(type)) + (lane.frozen ? " · Congelado" : lane.faceDown ? " · Virado" : ""),
                     x, panel.y + 339, 17, color, true);
            if (lane.building) ui::wrapped("Construção · " + lane.building->displayName(), x, panel.y + 367, 423, 16, p.text, 2);
        }
    }

    void drawTableTerrainStatic(int side, int lane) const {
        CornerScope corners(ui::kCardCorner);
        const auto& player = game_->player(side);
        const Lane& tile = player.lanes[us(lane)];
        const LandscapeType type = player.landscapes[us(lane)];
        const layout::TableArea area = laneBounds(side, lane);
        const layout::Rect ground = area.world;
        const Quad rim = areaQuad(area);
        Quad softShadow = rim;
        for (Vector2& point : softShadow) { point.x += 2.0f; point.y += 4.2f; }
        drawTableQuad(softShadow, Fade(BLACK, 0.20f), Fade(BLACK, 0.34f));
        const Color accent = tablePlayerColor(side);
        {   // cardboard tile thickness lip along the lower edge
            Quad edge = rim;
            for (Vector2& point : edge) { point.y += 2.2f; }
            drawTableQuad(edge, ColorBrightness(accent, -0.78f), ColorBrightness(accent, -0.82f));
        }
        drawTableQuad(rim, ColorBrightness(accent, -0.62f), ColorBrightness(accent, -0.44f));
        const Quad face = areaQuad(area.sub({ground.x+2, ground.y+2, ground.w-4, ground.h-4}));
        const Color tint = ColorBrightness(ui::landscapeColor(type), -0.6f);
        drawTableQuad(face, tint, ColorBrightness(tint, -0.20f));
        if (!tile.faceDown && game_->alive(side)) {
            if (const Card* art = landscapeCardFor(type, lane)) {
                if (const auto texture = images_->get(art->imagePath, ui::originalCards() ? ArtCrop::Full : ArtCrop::FullPt)) {
                    drawTableQuad(face, WHITE, WHITE, &*texture, nullptr, false, turnedSeat(side));   // an opponent's Landscapes face that opponent
                }
            }
        }
        if (tile.frozen) drawTableQuad(face, Fade(kIce, 0.35f), Fade(kIce, 0.14f));
        if (tile.faceDown || !game_->alive(side)) drawTableQuad(face, Fade(BLACK, 0.68f), Fade(BLACK, 0.78f));
        {
            CornerScope square(0.0f);
            DrawLineEx(Vector2{face[0].x + 3, face[0].y + 1}, Vector2{face[3].x - 3, face[3].y + 1}, 1.0f, Fade(WHITE, 0.14f));
        }
        if (multiBoard()) {
            const int edge = area.frontAtTop ? 0 : 1;
            DrawLineEx(rim[edge], rim[3-edge], 2.4f, accent);
        }
    }

    void drawTableTerrain(int side, int lane, bool linked) {
        CornerScope corners(ui::kCardCorner);
        const auto& p = ui::pal();
        const auto& player = game_->player(side);
        const Lane& tile = player.lanes[us(lane)];
        const LandscapeType type = player.landscapes[us(lane)];
        const layout::TableArea area = laneBounds(side, lane);
        const layout::Rect ground = area.world;
        const auto labelAt = area.point(ground.x + ground.w * 0.5f, ground.y + 7.0f);
        const Quad rim = areaQuad(area);
        if (!tableLayerReady() || !tableLayerHasTerrains_) {
            drawTableTerrainStatic(side, lane);
        }
        const Vector2 mouse = ui::mouse();
        const LanePosition opposite = game_->opposingLane(side, lane);
        const bool hover = area.contains(mouse.x, mouse.y);
        if (linked) outlineTableQuad(rim, 2.4f, p.gold);

        // Keep lanes clean like 1x1 without seat/lane numbering overlays; only show a badge when face-down or eliminated.
        const std::string state = player.eliminated ? "Eliminado" : tile.faceDown ? "Virado" : "";
        Rectangle caption{};
        bool hasCaption = false;
        if (!state.empty()) {
            const float labelWidth = ui::textWidth(state, 11.5f, true) + 14;
            caption = Rectangle{labelAt.x - labelWidth / 2, labelAt.y - 8.5f, labelWidth, 17};
            ui::plank(caption, ui::Plank::Dark, 6.0f, false);
            ui::signLabel(state, caption, 11.5f, ui::Plank::Dark, true, Color{0, 0, 0, 0});
            hasCaption = true;
        }
        if (hover && overlay_ == Overlay::None && !target_.active && !drag_.active && selected_ < 0) {
            const bool freeTile = (!tile.creature || !creatureAreaAt(side, lane, false).contains(mouse.x, mouse.y)) &&
                                  (!tile.building || !buildingBounds(side, lane).contains(mouse.x, mouse.y));
            if (isMine(side) && game_->alive(side) && tile.frozen && freeTile && humanTurn() && myMainPhaseFree()) {
                ui::tooltip("Clique para descongelar (descarte " + std::to_string(game_->thawCost(side, lane)) + " carta(s))", mouse);
            } else if ((hasCaption && ui::mouseIn(caption)) || freeTile) {
                if (!player.eliminated) {
                    ui::tooltip(player.name + " • Faixa " + std::to_string(lane + 1) + " • " + ptName(type) +
                                " • Alvo: " + game_->player(opposite.side).name + " / faixa " + std::to_string(opposite.lane + 1), mouse);
                }
            }
        }
    }

    void drawFrozenLaneSnowflakes(const layout::TableArea& area, int side, int lane) {
        const layout::Rect ground = area.world;
        const double time = GetTime();
        constexpr int kFlakeCount = 10;
        for (int i = 0; i < kFlakeCount; ++i) {
            uint32_t seed = static_cast<uint32_t>((side * 4 + lane) * 41 + i * 19 + 73);
            auto rand01 = [&seed]() {
                seed = seed * 1664525u + 1013904223u;
                return static_cast<float>(seed & 0xFFFF) / 65535.0f;
            };

            const float xFrac = 0.12f + 0.76f * rand01();
            const float fallSpeed = 0.12f + 0.08f * rand01();
            const float swayFreq = 1.3f + 1.1f * rand01();
            const float swayAmp = 2.0f + 3.5f * rand01();
            const float timeOffset = rand01() * 100.0f;
            const float flakeSize = 1.1f + 1.1f * rand01();
            const int flakeType = i % 3;

            const float progress = std::fmod(static_cast<float>(time) * fallSpeed + timeOffset, 1.0f);
            const float yWorld = ground.y + progress * ground.h;
            const float sway = std::sin((static_cast<float>(time) + timeOffset) * swayFreq) * swayAmp;
            const float xWorld = ground.x + xFrac * ground.w + sway;

            const auto pt = area.point(xWorld, yWorld);
            const Vector2 pos{pt.x, pt.y};

            const float envelope = std::sin(progress * PI);
            const float alpha = std::min(1.0f, envelope * 1.8f);
            if (alpha <= 0.02f) continue;

            const float twinkle = 0.70f + 0.30f * std::sin(static_cast<float>(time) * 3.0f + timeOffset * 2.5f);
            const Color core = Fade(Color{240, 250, 255, 255}, alpha * twinkle * 0.90f);
            const Color glow = Fade(kIce, alpha * twinkle * 0.40f);

            if (flakeType == 0) {
                const float r = flakeSize * 1.4f;
                DrawLineEx({pos.x - r, pos.y}, {pos.x + r, pos.y}, 1.1f, core);
                DrawLineEx({pos.x, pos.y - r}, {pos.x, pos.y + r}, 1.1f, core);
                DrawCircleV(pos, flakeSize * 0.6f, core);
            } else if (flakeType == 1) {
                const float r = flakeSize * 1.1f;
                const float d = r * 0.7071f;
                DrawLineEx({pos.x - d, pos.y - d}, {pos.x + d, pos.y + d}, 1.0f, core);
                DrawLineEx({pos.x - d, pos.y + d}, {pos.x + d, pos.y - d}, 1.0f, core);
                DrawCircleV(pos, flakeSize * 0.5f, core);
            } else {
                DrawCircleV(pos, flakeSize + 1.2f, glow);
                DrawCircleV(pos, flakeSize, core);
            }
        }
    }

    void drawBoardCreature(int side, int lane, bool myTurn, bool linked) {
        CornerScope corners(ui::kCardCorner);
        const auto& p = ui::pal();
        const auto& l = game_->player(side).lanes[us(lane)];
        const layout::TableArea area = creatureBounds(side, lane);
        const bool compact = multiBoard();
        if (!l.creature || !game_->alive(side) || hasIncomingFlight(side, lane, false)) {
            if (flash_[side][lane] <= 0 || hasIncomingFlight(side, lane, false)) return;
            const Quad empty = areaQuad(area);
            const Color well = Fade(Color{4, 6, 12, 255}, compact ? 0.18f : 0.30f);
            drawTableQuad(empty, well, well);
            outlineTableQuad(empty, linked ? 2.0f : 1.2f, linked ? Fade(p.gold, 0.65f) : Fade(WHITE, 0.12f));
            if (flash_[side][lane] > 0) {
                const Color glow = Fade(p.danger, flash_[side][lane]);
                drawTableQuad(empty, glow, glow);
            }
            return;
        }
        if (!hadCreature_[side][lane]) {
            const bool wantHoriz = l.exhausted || lunge_[side][lane] > 0.0f;
            cardAngle_[side][lane] = wantHoriz ? (turnedSeat(side) ? -PI * 0.5f : PI * 0.5f) : 0.0f;
            prevCreatureId_[side][lane] = l.creature->id;
            hadCreature_[side][lane] = true;
        }
        const layout::TableArea card = creatureAreaAt(side, lane, true);
        const Quad surface = areaQuad(card);
        const float liftBoost = std::max(0.0f, cardScale(side, lane) - 1.0f) * 65.0f;
        Quad softShadow = surface;
        for (auto& pt : softShadow) { pt.x += 2.2f + liftBoost * 0.45f; pt.y += 3.4f + liftBoost * 0.72f; }
        drawTableQuad(softShadow, Fade(BLACK, 0.28f), Fade(BLACK, 0.36f));
#ifndef __ANDROID__
        Quad contactShadow = surface;
        for (auto& pt : contactShadow) { pt.x += 0.8f + liftBoost * 0.18f; pt.y += 1.4f + liftBoost * 0.28f; }
        drawTableQuad(contactShadow, Fade(BLACK, 0.24f), Fade(BLACK, 0.30f));
#endif
        const Color tint = Fade(WHITE, appear_[side][lane] > 0 ? ui::easeOutCubic(1-appear_[side][lane]/0.35f) : 1);
        {   // the card itself (scan, or art-only token on crowded tables); already alpha-rounded inside boardCards_ atlas!
            const auto source = atlasSource(side,lane);
            drawTableQuad(surface, tint, tint, &boardCards_.texture, &source, true, false, true);
        }
        if (lunge_[side][lane] > 0.0f) {
            const float t = 1.0f - lunge_[side][lane] / 0.40f;
            outlineTableQuad(surface, 3.0f, Fade(Color{255, 204, 78, 255}, 0.90f * std::sin(t * PI)));
        }
        const bool usable = isMine(side) && myTurn && myMainPhaseFree() && ruleCache_.valid && ruleCache_.canActCreature[us(lane)];
        const bool canAttack = isMine(side) && myTurn && game_->phase() == Phase::Fight && ruleCache_.valid && ruleCache_.canAttack[us(lane)];
        if (usable || canAttack)
            outlineTableQuad(surface, 1.7f, usable ? p.teal : p.danger);
        if (usable) {   // slow pulse around the card: it has an ability to use
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.0f);
            outlineTableQuad(areaQuad(card.sub({card.world.x - 2.0f, card.world.y - 2.0f, card.world.w + 4.0f, card.world.h + 4.0f})), 2.4f, Fade(p.teal, 0.30f + 0.55f * pulse));
        }
        if (hitFlash_[side][lane] > 0.0f) {
            const float hf = hitFlash_[side][lane] / 0.34f;
            const Color glow = Fade(Color{255, 76, 68, 255}, hf * 0.56f);
            drawTableQuad(surface, glow, glow);
        }
        if (healFlash_[side][lane] > 0.0f) {
            const float gf = healFlash_[side][lane] / 0.40f;
            const Color glow = Fade(Color{110, 236, 146, 255}, gf * 0.45f);
            drawTableQuad(surface, glow, glow);
        }
        if (flash_[side][lane] > 0) {
            const Color glow = Fade(WHITE, flash_[side][lane] * 0.7f);
            drawTableQuad(surface, glow, glow);
        }
        if (linked) outlineTableQuad(surface, 2.1f, p.gold);
        const Vector2 mouse = ui::mouse();
        const bool hover = screen_ == Screen::Playing && overlay_ == Overlay::None && creatureAreaAt(side, lane, false).contains(mouse.x, mouse.y);
        if (l.shielded) {
            const float rim = compact ? 2.0f : 4.0f;
            outlineTableQuad(areaQuad(card.sub({card.world.x-rim,card.world.y-rim,card.world.w+2*rim,card.world.h+2*rim})),
                             compact ? 1.6f : 3.0f, Fade(p.teal, 0.8f));
            if (hover) ui::tooltip("Caverna da Solidão: protegida até o próximo turno do dono.", mouse);
        }
        {   // counters kept by card scripts on this Creature (burn tokens, "attacked this turn"...): small round chips down the left edge, no words on the card;
            // the tooltip names them. Names starting with '_' stay hidden.
            int shownTag = 0;
            std::string names;
            for (const auto& [name, value] : l.tags) {
                if (value == 0 || name.empty() || name[0] == '_') continue;
                const auto at = card.point(card.world.x + 9.0f, card.world.y + 27.0f + 17.0f * static_cast<float>(shownTag++));
                const bool burning = name == "burn";
                const float radius = compact ? 6.5f : 7.5f;
                DrawCircleV({at.x + 0.6f, at.y + 1.1f}, radius, Fade(BLACK, 0.45f));
                DrawCircleV({at.x, at.y}, radius, burning ? Color{214, 96, 28, 255} : Color{104, 74, 34, 255});
                DrawCircleLinesV({at.x, at.y}, radius, burning ? Color{255, 206, 120, 255} : Fade(p.gold, 0.9f));
                ui::textCentered(std::to_string(value), at.x, at.y - radius * 0.72f, radius * 1.45f, WHITE, true);
                names += (names.empty() ? "" : " · ") + (burning ? std::string("queimadura") : name) + " " + std::to_string(value);
            }
            if (hover && !names.empty()) ui::tooltip("Marcadores: " + names, mouse);
        }
        if (usable && hover) ui::tooltip("Clique para usar a habilidade desta carta.", mouse);
    }

    void drawWholeTable(bool myTurn) {
        const auto& p = ui::pal();
        const auto focus = hoveredTableLane(tablePointer());
        std::optional<LanePosition> paired;
        if (focus) {
            const LanePosition other = game_->opposingLane(focus->side, focus->lane);
            if (game_->alive(other.side)) paired = other;
        }
        { Prof t(this, "table surface"); drawTableSurface(); }
        for (const bool wantNear : {false, true}) {
            for (int side = 0; side < game_->playerCount(); ++side) {
                if (!game_->alive(side)) continue;
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    if (laneBounds(side, lane).frontAtTop != wantNear) continue;
                    const LanePosition position{side, lane};
                    { Prof t(this, "terrain tiles"); drawTableTerrain(side, lane, position == focus || position == paired); }
                }
            }
        }
        for (int side = 0; side < game_->playerCount(); ++side) {
            if (!isMine(side)) { Prof t(this, "opponent bar"); drawTablePlayerBar(side); }
            if (!game_->alive(side)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const bool usable = isMine(side) && myTurn && myMainPhaseFree() && ruleCache_.valid && ruleCache_.canActBuilding[us(lane)];
                { Prof t(this, "buildings"); drawBuildingCard(side, lane, usable); }
                const LanePosition position{side, lane};
                { Prof t(this, "creatures"); drawBoardCreature(side, lane, myTurn, position == focus || position == paired); }
            }
        }
        for (const bool wantNear : {false, true}) {
            for (int side = 0; side < game_->playerCount(); ++side) {
                if (!game_->alive(side)) continue;
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    const auto area = laneBounds(side, lane);
                    if (area.frontAtTop != wantNear) continue;
                    if (game_->player(side).lanes[us(lane)].frozen) {
                        drawFrozenLaneSnowflakes(area, side, lane);
                    }
                }
            }
        }
        { Prof t(this, "piles"); drawPiles(); }
        { Prof t(this, "my bar"); drawLocalPlayerBar(); }
        // the match sign, hanging from the top of the screen by two cords: green on your turn, wood on the other player's
#ifdef CW_MOBILE_LAYOUT
        const Rectangle center = toRl(layout::vp().turnSign);
        const float titleX = center.x + center.width * 0.5f;
        std::string turn = "Mãos iniciais";
        bool mine = false;
        if (game_->started()) {
            const int active = game_->activePlayer();
            mine = isMine(active);
            turn = mine ? "SEU TURNO" : ("Turno: " + game_->player(active).name);
        }
        const ui::Plank signKind = mine ? ui::Plank::Moss : ui::Plank::Wood;
        ui::plank(center, signKind, 9.0f);
        ui::signTextCentered(std::string(formatName(game_->format())) + "  •  T" + std::to_string(game_->turnNumber()),
                             titleX, center.y + 4.0f, 13.0f, signKind, true, Color{255, 236, 178, 255});
        ui::signTextCentered(ui::fitWithEllipsis(turn, center.width - 14.0f, 19.0f, true), titleX, center.y + 23.0f, 19.0f, signKind, true);
#else
        const Rectangle center = multiBoard() ? Rectangle{12, 12, 182, 42} : Rectangle{18, 16, 168, 44};
        const float titleX = center.x + center.width / 2;
        std::string turn = "Aguardando mãos iniciais";
        bool mine = false;
        if (game_->started()) {
            const int active = game_->activePlayer();
            mine = isMine(active);
            turn = mine ? "Seu turno" : "Turno de " + game_->player(active).name;
        }
        ui::cord(Vector2{center.x + 24, -4}, Vector2{center.x + 24, center.y + 4});
        ui::cord(Vector2{center.x + center.width - 24, -4}, Vector2{center.x + center.width - 24, center.y + 4});
        ui::plank(center, mine ? ui::Plank::Moss : ui::Plank::Wood, 10.0f);
        ui::signTextCentered(formatName(game_->format()), titleX, center.y + 3, 12.5f, mine ? ui::Plank::Moss : ui::Plank::Wood, true, Color{255, 232, 168, 255});
        ui::signTextCentered(ui::fitWithEllipsis(turn, center.width - 18, 16, true), titleX, center.y + 20, 16, mine ? ui::Plank::Moss : ui::Plank::Wood);
#endif
        (void)p;
    }

    // ------------------------------------------------------------------ piles and reveals
    Rectangle readingRect() const {
        const Rectangle pr = toRl(layout::vp().previewCard);
        return Rectangle{pr.x + 14, pr.y + 44, pr.width - 28, pr.height - 44 - 46};
    }

    Rectangle pileSlot(int side, bool deck) const {
        const auto piles = layout::pilesFor(*game_, viewer_, side);
        return toRl(deck ? piles.deck : piles.discard);
    }

    static int pileLayers(int count) { return count <= 0 ? 0 : (count == 1 ? 1 : (count <= 10 ? 2 : 4)); }
    static float pileThickness(Rectangle slot) { return std::clamp(slot.width * 0.018f, 0.9f, 1.6f); }
    static float pileStackHeight(float slotWidth, int count) {
        if (count <= 0) return 0.0f;
        const float scale = std::clamp(slotWidth / 78.0f, 0.35f, 1.2f);
        return (count == 1 ? 1.0f : std::clamp(1.6f + static_cast<float>(count) * 0.11f, 1.8f, 5.8f)) * scale;
    }
    static Rectangle pileTop(Rectangle slot, int count) {
        slot.y -= pileStackHeight(slot.width, count);
        return slot;
    }

    // What the pile shows: the engine's count, except while a card revealed from it is lifted off the pile.
    int shownDeckCount(int side) const { return reveals_.shownDeckCount(side, static_cast<int>(game_->player(side).deck.size())); }

    // Same conditions as the "Comprar 1" button.
    bool canDrawFromPile() const {
        return screen_ == Screen::Playing && overlay_ == Overlay::None && humanTurn() && myMainPhaseFree() && game_->actionsLeft() >= 1 &&
               (!online() || !online_.awaiting());
    }

    // A stack of cards seen from the front and slightly above: the height follows the card count (one card is one card, none is
    // an empty marked position), the side shows the edges of the leaves, the top is the back (deck) or the public face (discard).
    Rectangle drawPileStack(Rectangle slot, int count, const Card* faceUp, bool rotated = false) {
        const auto& p = ui::pal();
        const float thick = pileThickness(slot);
        DrawRectangleRounded(Rectangle{slot.x + 2.5f, slot.y + 3.5f, slot.width, slot.height}, ui::kCardRoundness, 10, Fade(BLACK, count > 0 ? 0.30f : 0.10f));
        if (count <= 0) {
            DrawRectangleRounded(slot, ui::kCardRoundness, 10, Fade(BLACK, 0.16f));
            DrawRectangleRoundedLinesEx(slot, ui::kCardRoundness, 10, 1.6f, Fade(p.muted, 0.55f));
            return slot;
        }
        const int layers = pileLayers(count);
        for (int i = 0; i < layers - 1; ++i) {
            Rectangle leaf = slot;
            leaf.y -= static_cast<float>(i) * thick;
            DrawRectangleRounded(leaf, ui::kCardRoundness, 10, (i % 2 == 0) ? Color{232, 224, 200, 255} : Color{201, 191, 163, 255});
            DrawRectangleRoundedLinesEx(leaf, ui::kCardRoundness, 10, 1.0f, Fade(BLACK, 0.35f));
        }
        const Rectangle top = pileTop(slot, count);
        if (faceUp) {
            ui::CardView v;
            v.card = faceUp;
            v.rotated = rotated;
            ui::drawCard(*images_, v, top, ui::CardStyle::Mini);
        } else {
            ui::drawCardBack(top, rotated);
        }
        return top;
    }

    Rectangle drawTablePileStack(const layout::TableArea& area, int count, int side, bool faceUp, bool isDiscard, bool rotated = false) {
        const Quad base = areaQuad(area);
        const Rectangle slotBounds = toRl(area.midline());
        if (count <= 0) {
            drawRecessedSlot(area, isDiscard, true);
            return slotBounds;
        }
        CornerScope corners(ui::kCardCorner);
        const float stackH = pileStackHeight(slotBounds.width, count);
        const float cx = (base[0].x + base[1].x + base[2].x + base[3].x) * 0.25f;
        const float shiftX = (cx - layout::vp().tableCenterX) * stackH * 0.00045f;

        // Soft directional cast shadow + tight ambient occlusion on the felt
        {
            Quad soft = base;
            for (Vector2& pt : soft) { pt.x += 2.2f + stackH * 0.42f; pt.y += 2.4f + stackH * 0.48f; }
            drawTableQuad(soft, Fade(Color{24, 28, 18, 255}, 0.28f), Fade(Color{24, 28, 18, 255}, 0.36f));
#ifndef __ANDROID__
            Quad contact = base;
            for (Vector2& pt : contact) { pt.x += 0.9f + stackH * 0.16f; pt.y += 1.2f + stackH * 0.20f; }
            drawTableQuad(contact, Fade(Color{18, 22, 14, 255}, 0.30f), Fade(Color{18, 22, 14, 255}, 0.38f));
#endif
        }

        // Subtle layered cardstock edge steps (max ~5.8px total so the deck reads as stacked cards, not a thick block)
        if (count > 1) {
#ifdef __ANDROID__
            const int steps = count <= 10 ? 1 : 2;
#else
            const int steps = count <= 10 ? 2 : 3;
#endif
            for (int i = 0; i < steps; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(steps);
                Quad step = base;
                for (Vector2& pt : step) { pt.x += shiftX * t; pt.y -= stackH * t; }
                const Color edge = (i == 0) ? Color{176, 162, 134, 255}
                                 : (i == 1) ? Color{206, 194, 166, 255}
                                            : Color{230, 220, 194, 255};
                drawTableQuad(step, edge, ColorBrightness(edge, -0.05f));
                outlineTableQuad(step, 0.85f, Fade(Color{62, 48, 34, 255}, 0.48f));
            }
        }

        Quad topQuad = base;
        for (Vector2& pt : topQuad) { pt.x += shiftX; pt.y -= stackH; }
        if (faceUp) {
            const Rectangle src = discardAtlasSource(side);
            drawTableQuad(topQuad, WHITE, WHITE, &boardCards_.texture, &src, true, false, true);
        } else if (const Texture2D* tex = ui::cardBackTexture()) {
            const Rectangle src{0, 0, static_cast<float>(tex->width), static_cast<float>(tex->height)};
            drawTableQuad(topQuad, WHITE, WHITE, tex, &src, true, rotated);
        } else {
            drawTableQuad(topQuad, Color{236, 116, 30, 255}, Color{220, 100, 24, 255});
        }
        outlineTableQuad(topQuad, std::max(1.1f, slotBounds.width * 0.014f), Fade(Color{32, 22, 14, 255}, 0.72f));
        float left = topQuad[0].x, right = left, topY = topQuad[0].y, bottomY = topY;
        for (const Vector2& pt : topQuad) {
            left = std::min(left, pt.x); right = std::max(right, pt.x);
            topY = std::min(topY, pt.y); bottomY = std::max(bottomY, pt.y);
        }
        return Rectangle{left, topY, right - left, bottomY - topY};
    }

    void drawCountPill(float cx, float cy, int count) {
        const std::string text = std::to_string(count);
        const float w = std::max(24.0f, ui::textWidth(text, 14, true) + 14);
        const Rectangle pill{cx - w / 2, cy - 9, w, 18};
        ui::plank(pill, ui::Plank::Dark, 8.0f, false);
        ui::signLabel(text, pill, 14, ui::Plank::Dark);
    }

    void drawPileLabels(int /*side*/, const layout::SeatPiles& piles, Rectangle deckTop, Rectangle discardTop, int deckN, int discardN) {
        const Rectangle deckSlot = toRl(piles.deck), discardSlot = toRl(piles.discard);
        switch (piles.style) {
            case layout::PileStyle::DuelPlate:
                break;   // bars already show hand, deck and discard counts cleanly
            case layout::PileStyle::MarginBadge:
                drawCountPill(deckTop.x + deckTop.width / 2, deckTop.y + deckTop.height - 15, deckN);
                drawCountPill(discardTop.x + discardTop.width / 2, discardTop.y + discardTop.height - 15, discardN);
                break;
            case layout::PileStyle::StripBadge:
                drawCountPill(deckSlot.x + deckSlot.width + 20, deckSlot.y + deckSlot.height / 2, deckN);
                drawCountPill(discardSlot.x + discardSlot.width + 20, discardSlot.y + discardSlot.height / 2, discardN);
                break;
            case layout::PileStyle::BarBadge:
                drawCountPill(deckSlot.x + deckSlot.width + 15, deckSlot.y + deckSlot.height / 2, deckN);
                drawCountPill(discardSlot.x + discardSlot.width + 15, discardSlot.y + discardSlot.height / 2, discardN);
                break;
        }
    }

    void drawPiles() {
        const Vector2 mouse = ui::mouse();
        for (int side = 0; side < game_->playerCount(); ++side) {
            const Player& pl = game_->player(side);
            const auto piles = layout::pilesFor(*game_, viewer_, side);
#ifdef CW_MOBILE_LAYOUT
            if (!piles.onFelt) continue; // 3P/4P opponent cards in the Left Rail already show crisp inline counters & tappable Discard button
#endif
            const int deckN = shownDeckCount(side);
            const int discardN = static_cast<int>(pl.discard.size());
            const bool turned = turnedSeat(side);   // the opponents' piles face them
            const Rectangle deckTop = piles.onFelt
                ? drawTablePileStack(piles.deckArea, deckN, side, false, false, turned)
                : drawPileStack(toRl(piles.deck), deckN, nullptr, turned);
            const Rectangle discardTop = piles.onFelt
                ? drawTablePileStack(piles.discardArea, discardN, side, !pl.discard.empty(), true, turned)
                : drawPileStack(toRl(piles.discard), discardN, pl.discard.empty() ? nullptr : &pl.discard.back(), turned);
            const bool drawable = isMine(side) && deckN > 0 && canDrawFromPile();
            drawPileLabels(side, piles, deckTop, discardTop, deckN, discardN);
            // Resting hover shows counts only: nothing about a closed pile is revealed.
            if (screen_ == Screen::Playing && overlay_ == Overlay::None) {
                if (pointInPile(side, true, mouse)) {
                    ui::tooltip("Baralho de " + pl.name + ": " + std::to_string(deckN) + " carta(s)" + (drawable ? " • clique para comprar 1 (1 Ação)" : ""), mouse);
                } else if (pointInPile(side, false, mouse)) {
                    ui::tooltip("Descarte de " + pl.name + ": " + std::to_string(discardN) + " carta(s) • clique para ver", mouse);
                }
            }
        }
    }

    // Clicking your own draw pile is the "Comprar 1" button: same command, same checks in the engine.
    bool deckPileClickAt(Vector2 m) {
        for (int side = 0; side < game_->playerCount(); ++side) {
            if (!pointInPile(side, true, m)) continue;
            if (!isMine(side)) return true;
            if (!humanTurn()) toast("Não é o seu turno");
            else if (game_->phase() != Phase::Main) toast("Só dá para comprar na fase principal");
            else if (game_->actionsLeft() < 1) toast("Sem Ações restantes neste turno.");
            else {
                const ActionResult r = submit(Command::draw(1));
                if (!r.ok) toast(r.message);
            }
            return true;
        }
        return false;
    }

    static Rectangle scaledAround(Rectangle r, float s) {
        return Rectangle{r.x + r.width * (1 - s) / 2, r.y + r.height * (1 - s) / 2, r.width * s, r.height * s};
    }
    static Rectangle lerpRect(Rectangle a, Rectangle b, float k) {
        return Rectangle{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.width + (b.width - a.width) * k, a.height + (b.height - a.height) * k};
    }

    // `flip` is the visible fraction of the width while the card turns over (scaled via transform so internal card geometry stays crisp).
    void drawFlyingCard(const Card& card, Rectangle r, bool faceUp, float flip, float alpha, bool backTurned = false) {
        drawRotatedCardShadow(r, 0.0f, 0.72f, alpha, flip);
        drawTransformedCard(card, r, 0.0f, flip, faceUp, !faceUp && backTurned, alpha);
    }

    // The card rises from the pile it came from, turns over and goes to the reading panel; once resolved it goes where the
    // effect sent it (a Lane) or is covered again on top of its pile. Reading itself happens in the side panel.
    void drawRevealFlight() {
        const RevealQueue::Item* it = reveals_.current();
        if (!it || screen_ != Screen::Playing || it->stage == RevealQueue::Stage::Read || !game_->validSide(it->deckOwner)) return;
        const bool visible = it->faceVisibleTo(viewer_);
        const Rectangle slot = pileSlot(it->deckOwner, true);
        const Rectangle src = pileTop(slot, it->deckCountBefore);
        Rectangle hover = scaledAround(src, 1.3f);
        hover.y -= 30;
        const Rectangle reading = readingRect();
        const float k = RevealQueue::progress(*it);
        const float e = ui::easeOutCubic(k);
        switch (it->stage) {
            case RevealQueue::Stage::Lift:
                drawFlyingCard(it->card, lerpRect(src, hover, e), false, 1.0f, 1.0f, turnedSeat(it->deckOwner));
                break;
            case RevealQueue::Stage::Flip:
                drawFlyingCard(it->card, lerpRect(hover, reading, e), visible && k > 0.5f, std::fabs(std::cos(PI * k)), 1.0f);
                break;
            case RevealQueue::Stage::Resolve: {
                Rectangle dest = src;
                float fade = 1.0f, flip = 1.0f;
                bool faceUp = visible;
                if (RevealQueue::returnsToPile(*it)) {
                    if (k > 0.6f) {   // covered again just before it lands
                        const float q = (k - 0.6f) / 0.4f;
                        flip = std::fabs(std::cos(PI * q));
                        faceUp = visible && q < 0.5f;
                    }
                } else if (it->lane >= 0 && game_->validSide(it->actor)) {
                    dest = slotRect(it->actor, it->lane);
                } else {
                    const Rectangle mat = toRl(layout::tableMat(multiBoard()));
                    dest = Rectangle{mat.x + mat.width / 2 - 30, mat.y + mat.height / 2 - 42, 60, 84};
                    fade = 1.0f - k;
                }
                drawFlyingCard(it->card, lerpRect(reading, dest, e), faceUp, flip, fade, RevealQueue::returnsToPile(*it) && turnedSeat(it->deckOwner));
                break;
            }
            case RevealQueue::Stage::Read:
            case RevealQueue::Stage::Done: break;
        }
    }

    void drawRevealReading(Rectangle pr, const RevealQueue::Item& it) {
        const auto& p = ui::pal();
        ui::panel(pr, p.panel);
        const std::string owner = game_->player(it.deckOwner).name, actor = game_->player(it.actor).name;
        const bool visible = it.faceVisibleTo(viewer_);
        const float cx = pr.x + pr.width / 2;
        ui::textCentered(ui::fitWithEllipsis(visible ? RevealQueue::caption(owner) : actor + " olhou o topo do baralho de " + owner, pr.width - 14, 15, true), cx, pr.y + 5, 15, p.gold, true);
        ui::textCentered(ui::fitWithEllipsis(RevealQueue::causedBy(it, actor, owner), pr.width - 14, 12), cx, pr.y + 25, 12, p.muted);
        const Rectangle card = readingRect();
        if (visible) {
            ui::CardView v;
            v.card = &it.card;
            v.shadow = false;
            ui::drawCard(*images_, v, card, ui::CardStyle::Large);
        } else {
            ui::drawCardBack(card);
        }
        std::string outcome = RevealQueue::outcome(it, owner);
        if (it.fate == RevealFate::Pending) outcome = it.actor == viewer_ ? "Você decide: jogar de graça?" : actor + " está decidindo...";
        const Color color = it.fate == RevealFate::PlayedFree ? p.success : it.fate == RevealFate::Pending ? p.gold : p.muted;
        const bool showRainbowNote = it.becomesRainbow && visible && it.fate != RevealFate::PlayedFree;
        float y = pr.y + pr.height - (showRainbowNote ? 43.0f : 38.0f);
        for (const std::string& line : ui::wrap(outcome, pr.width - 14, 12.5f, true)) {
            ui::textCentered(line, cx, y, 12.5f, color, true);
            y += 14.5f;
        }
        if (showRainbowNote) ui::textCentered("Ao ser jogada, perde o terreno e vira Arco-Íris", cx, std::min(y, pr.y + pr.height - 17.0f), 11.5f, p.violet);
    }

    // Generic decision of a card script (name a card, choose a letter, vote, pick one of the revealed cards...).
    void drawPickChoice() {
        const PendingChoice* choice = game_ ? game_->pendingChoice() : nullptr;
        if (!choice || choice->kind != PendingChoice::Kind::Pick || screen_ != Screen::Playing || overlay_ != Overlay::None) return;
        const auto& p = ui::pal();
        const bool mine = myChoice();
        const int n = static_cast<int>(choice->options.size());
        bool anyCard = false;
        for (const PickOption& o : choice->options) anyCard = anyCard || o.cardId >= 0;
#ifdef CW_MOBILE_LAYOUT
        const int columns = anyCard ? std::min(5, std::max(1, n)) : (n > 16 ? 5 : n > 8 ? 4 : 2);
        const float cellW = anyCard ? 166.0f : (columns >= 5 ? 168.0f : columns == 4 ? 220.0f : 360.0f);
        const float cellH = anyCard ? 258.0f : 54.0f;
        const float titleFs = 23.0f, btnFs = 19.0f;
#else
        const int columns = anyCard ? std::min(6, std::max(1, n)) : (n > 16 ? 6 : n > 8 ? 4 : 2);
        const float cellW = anyCard ? 118.0f : (columns >= 6 ? 120.0f : columns == 4 ? 170.0f : 300.0f);
        const float cellH = anyCard ? 190.0f : 38.0f;
        const float titleFs = 18.0f, btnFs = 15.0f;
#endif
        const int rows = (n + columns - 1) / columns;
        const float width = std::max(460.0f, cellW * static_cast<float>(columns) + 40.0f);
        const float height = 94.0f + cellH * static_cast<float>(rows) + 10.0f * static_cast<float>(std::max(0, rows - 1)) + 74.0f;
        const Rectangle v = visibleArea();
        const float playCenter = layout::vp().tableCenterX;
        const Rectangle box{playCenter - width * 0.5f, std::max(10.0f, (720.0f - height) / 2 - 12.0f), width, height};
        DrawRectangle(static_cast<int>(v.x) - 2, static_cast<int>(v.y) - 2, static_cast<int>(layout::vp().sideX - v.x) + 4, static_cast<int>(v.height) + 4, Fade(BLACK, 0.45f));
        ui::panel(box, p.panel);
        ui::textCentered(ui::fitWithEllipsis(game_->player(choice->player).name + " · " + (choice->prompt.empty() ? std::string("Escolha") : choice->prompt), box.width - 30, titleFs, true),
                         box.x + box.width / 2, box.y + 14, titleFs, p.gold, true);
        if (!mine) {
            ui::textCentered(game_->player(choice->player).name + " está escolhendo...", box.x + box.width / 2, box.y + 56, btnFs + 1.0f, p.muted);
            return;
        }
        for (int i = 0; i < n; ++i) {
            const PickOption& o = choice->options[us(i)];
            const Rectangle cell{box.x + 20 + static_cast<float>(i % columns) * cellW, box.y + 56 + static_cast<float>(i / columns) * (cellH + 10), cellW - 8, cellH};
            if (anyCard) {
                const Card* card = nullptr;
                if (catalog_) for (const Card& c : catalog_->cards) if (c.id == o.cardId) { card = &c; break; }
                const bool hover = ui::mouseIn(cell);
                if (card) {
                    ui::CardView v;
                    v.card = card;
                    v.highlighted = hover;
                    ui::drawCard(*images_, v, Rectangle{cell.x, cell.y, cell.width, cell.height - 46}, ui::CardStyle::Large);
                }
                if (ui::button(Rectangle{cell.x, cell.y + cell.height - 42, cell.width, 40}, ui::fitWithEllipsis(o.label, cell.width - 10, btnFs - 1.5f, true), true, ui::ButtonStyle::Secondary, btnFs - 1.5f)) {
                    const ActionResult r = submit(Command::pick(i));
                    if (!r.ok) toast(r.message);
                }
                if (hover && card) ui::tooltip(card->displayName() + ": " + card->displayAbility(), ui::mouse());
            } else if (ui::button(cell, ui::fitWithEllipsis(o.label, cell.width - 14, btnFs, true), true, ui::ButtonStyle::Secondary, btnFs)) {
                const ActionResult r = submit(Command::pick(i));
                if (!r.ok) toast(r.message);
            }
        }
        if (choice->optional && ui::button(Rectangle{box.x + box.width - 190, box.y + box.height - 62, 168, 48}, "Recusar", true, ui::ButtonStyle::Danger, btnFs + 1.0f)) {
            const ActionResult r = submit(Command::decline());
            if (!r.ok) toast(r.message);
        }
    }

    // "Rever": shows the last reveal this seat was allowed to see again (the history keeps hidden faces out).
    void drawRevealReplayChip() {
#ifdef CW_MOBILE_LAYOUT
        return; // Mobile renders "Rever topo" cleanly on the right action rail inside drawSidePanel()
#else
        if (screen_ != Screen::Playing || reveals_.active() || overlay_ != Overlay::None) return;
        bool any = false;
        for (const auto& item : reveals_.history()) any = any || item.faceVisibleTo(viewer_);
        if (!any) return;
        const Rectangle lr = toRl(layout::vp().logArea);
        const Rectangle chip{lr.x + lr.width - 74, lr.y - 1, 74, 19};
        if (ui::button(chip, "Rever", true, ui::ButtonStyle::Secondary, 12.5f)) reveals_.replayLast(viewer_);
        if (ui::mouseIn(chip)) ui::tooltip("Rever a última revelação pública do topo de um baralho", ui::mouse());
#endif
    }

    void beginRevealedTargeting(int lane = -1) {
        TargetRequest req;
        req.source = TargetSource::Revealed;
        req.lane = lane;
        req.specs = game_->revealedPlaySpecs();
        beginTargeting(std::move(req));
    }

    void chooseRevealedLane(int lane) {
        if (game_->revealedPlaySpecs().empty()) {
            const ActionResult r = submit(Command::playRevealed(lane));
            if (!r.ok) toast(r.message);
            return;
        }
        beginRevealedTargeting(lane);
    }

    void handleRevealedPlay(Vector2 m) {
        if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || m.x >= layout::vp().sideX) return;
        if (target_.active) {
            for (const bool landscape : {false, true}) {
                for (const Target& target : target_.legal) {
                    if (target.isLandscape != landscape) continue;
                    const bool hit = target.isPlayer ? CheckCollisionPointRec(m, playerArea(target.side)) : targetOnTable(target).contains(m.x, m.y);
                    if (hit) { executeTarget(target); return; }
                }
            }
            toast("Esse não é um alvo válido");
            return;
        }
        if (game_->revealedNeedsLane()) {
            for (const int lane : game_->revealedPlayLanes()) {
                if (laneBounds(viewer_, lane).contains(m.x, m.y)) { chooseRevealedLane(lane); return; }
            }
            toast("Escolha uma faixa marcada em verde");
        }
    }

    void drawRevealChoiceButtons(const PendingChoice& ch) {
        const Rectangle primary = toRl(layout::vp().primaryBtn);
        const Rectangle d1 = toRl(layout::vp().drawOneBtn);
        const Rectangle d2 = toRl(layout::vp().drawTwoBtn);
#ifdef CW_MOBILE_LAYOUT
        const Rectangle decline{d1.x, d1.y, d1.width, (d2.y + d2.height) - d1.y};
        constexpr float primFs = 23.0f, decFs = 22.0f;
#else
        const Rectangle decline{d1.x, d1.y, (d2.x + d2.width) - d1.x, d1.height};
        constexpr float primFs = 19.0f, decFs = 16.0f;
#endif
        if (ch.kind == PendingChoice::Kind::RevealTop) {
            if (ui::button(primary, "Revelar o topo", true, ui::ButtonStyle::Primary, primFs, true)) {
                const ActionResult r = submit(Command::reveal());
                if (!r.ok) toast(r.message);
            }
        } else if (game_->revealedNeedsLane()) {
            ui::button(primary, "Escolha a faixa", false, ui::ButtonStyle::Primary, primFs - 2.0f);
        } else if (!game_->revealedPlaySpecs().empty()) {
            if (ui::button(primary, target_.active ? "Escolhendo alvo" : "Escolher alvo", !target_.active, ui::ButtonStyle::Primary, primFs, !target_.active)) beginRevealedTargeting();
        } else if (ui::button(primary, "Jogar de graça", true, ui::ButtonStyle::Primary, primFs, true)) {
            const ActionResult r = submit(Command::playRevealed(-1));
            if (!r.ok) toast(r.message);
        }
        if (ui::button(decline, "Recusar", true, ui::ButtonStyle::Danger, decFs)) {
            const ActionResult r = submit(Command::decline());
            if (!r.ok) toast(r.message);
        }
    }

    static void drawRotatedCardShadow(Rectangle r, float rotDeg, float altitude, float alpha = 1.0f, float flipScale = 1.0f) {
        const float ox = 3.0f + 16.0f * altitude;
        const float oy = 5.0f + 24.0f * altitude;
        const float cx = r.x + r.width * 0.5f + ox;
        const float cy = r.y + r.height * 0.5f + oy;
        const float a = std::clamp((0.30f - 0.10f * altitude) * alpha, 0.0f, 0.40f);
        rlPushMatrix();
        rlTranslatef(cx, cy, 0.0f);
        rlRotatef(rotDeg, 0.0f, 0.0f, 1.0f);
        rlScalef(std::max(0.05f, flipScale), 1.0f, 1.0f);
        const float padOuter = 5.0f + 7.0f * altitude;
        DrawRectangleRounded(Rectangle{-(r.width + padOuter * 2.0f) * 0.5f, -(r.height + padOuter * 2.0f) * 0.5f,
                                       r.width + padOuter * 2.0f, r.height + padOuter * 2.0f},
                             ui::kCardRoundness, 8, Fade(Color{16, 10, 6, 255}, a * 0.48f));
        const float padInner = 1.5f + 3.0f * altitude;
        DrawRectangleRounded(Rectangle{-(r.width + padInner * 2.0f) * 0.5f, -(r.height + padInner * 2.0f) * 0.5f,
                                       r.width + padInner * 2.0f, r.height + padInner * 2.0f},
                             ui::kCardRoundness, 8, Fade(Color{16, 10, 6, 255}, a * 0.72f));
        rlPopMatrix();
    }

    // Draws a card with true perspective-clean horizontal 3D flip (`flipScale` in 0..1) and rotation around its center,
    // without squashing internal card layout/fonts during mid-flip frames.
    void drawTransformedCard(const Card& card, Rectangle r, float rotDeg, float flipScale, bool faceUp, bool rotatedFace,
                             float alpha, bool highlighted = false, Color highlightColor = {255, 206, 86, 255}) {
        const float cx = r.x + r.width * 0.5f;
        const float cy = r.y + r.height * 0.5f;
        const float sx = std::max(0.04f, flipScale);
        rlPushMatrix();
        rlTranslatef(cx, cy, 0.0f);
        rlRotatef(rotDeg, 0.0f, 0.0f, 1.0f);
        rlScalef(sx, 1.0f, 1.0f);
        const Rectangle local{-r.width * 0.5f, -r.height * 0.5f, r.width, r.height};
        if (faceUp) {
            ui::CardView v;
            v.card = &card;
            v.rotated = rotatedFace;
            v.alpha = alpha;
            v.shadow = false;
            v.highlighted = highlighted;
            v.highlightColor = highlightColor;
            ui::drawCard(*images_, v, local, r.width > 135.0f ? ui::CardStyle::Large : ui::CardStyle::Mini);
        } else {
            ui::drawCardBack(local, rotatedFace);
        }
        rlPopMatrix();
    }

    void drawCardFlights() {
        for (const auto& f : flights_) {
            const float u = std::clamp(f.elapsed / std::max(0.001f, f.duration), 0.0f, 1.0f);
            if (f.kind == CardFlight::Kind::Spell) {
                Rectangle rect{};
                float rot = 0.0f, alpha = 1.0f, alt = 0.0f;
                const Color accent = ui::landscapeColor(f.card.landscape);
                if (u < 0.42f) {
                    const float k = ui::easeOutCubic(u / 0.42f);
                    alt = std::sin(k * PI * 0.5f);
                    rect = lerpRect(f.fromRect, f.toRect, k);
                    rect.y -= f.arcHeight * std::sin(k * PI);
                    rot = f.fromRot * (1.0f - k);
                } else if (u < 0.72f) {
                    const float q = (u - 0.42f) / 0.30f;
                    alt = 1.0f;
                    rect = f.toRect;
                    rect.y -= std::sin(q * PI) * 5.0f;
                    rot = std::sin(q * PI * 2.0f) * 1.5f;
                    // Magical pulsing halo behind the cast spell
                    const float pulse = 0.5f + 0.5f * std::sin(q * PI);
                    DrawRectangleRoundedLinesEx(grow(rect, 5.0f + 5.0f * pulse), ui::kCardRoundness, 10, 3.2f, Fade(accent, 0.72f * (1.0f - 0.3f * q)));
                } else {
                    const float k = ui::easeInOutCubic((u - 0.72f) / 0.28f);
                    alt = 1.0f - k;
                    rect = lerpRect(f.toRect, f.discardRect, k);
                    rect.y -= 28.0f * std::sin(k * PI);
                    rot = (f.discardRect.x < f.toRect.x ? -18.0f : 18.0f) * k;
                    alpha = 1.0f - k * k;
                }
                const bool showBack = f.flipFromBack && u < 0.14f;
                const float flip = f.flipFromBack && u < 0.28f ? std::max(0.05f, std::fabs(std::cos(PI * (u / 0.28f)))) : 1.0f;
                drawRotatedCardShadow(rect, rot, alt, alpha, flip);
                drawTransformedCard(f.card, rect, rot, flip, !showBack, f.rotatedFace, alpha, u >= 0.30f && u < 0.75f, accent);
                continue;
            }
            if (f.kind == CardFlight::Kind::Teamwork) {
                const Rectangle mat = toRl(layout::tableMat(multiBoard()));
                const Rectangle mid{mat.x + mat.width * 0.5f - 66.0f, mat.y + mat.height * 0.5f - 92.0f, 132.0f, 185.0f};
                Rectangle rect{};
                float rot = 0.0f, alpha = 1.0f, alt = 0.0f;
                if (u < 0.55f) {
                    const float k = ui::easeOutCubic(u / 0.55f);
                    rect = lerpRect(f.fromRect, mid, k);
                    alt = std::sin(k * PI * 0.5f);
                    rect.y -= 44.0f * std::sin(k * PI);
                    rot = f.fromRot * (1.0f - k);
                } else {
                    const float k = ui::easeInOutCubic((u - 0.55f) / 0.45f);
                    rect = lerpRect(mid, f.toRect, k);
                    alt = 1.0f - k;
                    alpha = 1.0f - 0.65f * k * k;
                }
                drawRotatedCardShadow(rect, rot, alt, alpha, 1.0f);
                drawTransformedCard(f.card, rect, rot, 1.0f, true, false, alpha, true, ui::pal().success);
                continue;
            }

            // Creature or Building: lifted hand-to-lane arc with altitude shadow & dynamic bank angle
            const float t = 0.32f * ui::easeOutCubic(u) + 0.68f * ui::easeInOutCubic(u);
            const float alt = std::sin(u * PI);
            const float fromCx = f.fromRect.x + f.fromRect.width * 0.5f;
            const float fromCy = f.fromRect.y + f.fromRect.height * 0.5f;
            const float toCx = f.toRect.x + f.toRect.width * 0.5f;
            const float toCy = f.toRect.y + f.toRect.height * 0.5f;
            const float sway = std::clamp((toCx - fromCx) * 0.09f, -26.0f, 26.0f) * alt;
            const float cx = fromCx + (toCx - fromCx) * t + sway;
            const float cy = fromCy + (toCy - fromCy) * t - f.arcHeight * alt;
            const float scaleBoost = 1.0f + 0.19f * std::pow(alt, 0.85f);
            const float w = (f.fromRect.width + (f.toRect.width - f.fromRect.width) * t) * scaleBoost;
            const float h = (f.fromRect.height + (f.toRect.height - f.fromRect.height) * t) * scaleBoost;
            const float bank = std::clamp((toCx - fromCx) * 0.032f, -13.0f, 13.0f) * alt;
            const float rot = f.fromRot * (1.0f - t) + f.toRot * t + bank;

            const bool flipping = f.flipFromBack && u < 0.36f;
            const float flipScale = flipping ? std::max(0.05f, std::fabs(std::cos(PI * (u / 0.36f)))) : 1.0f;
            const bool showBack = flipping && u < 0.18f;
            const Rectangle fullR{cx - w * 0.5f, cy - h * 0.5f, w, h};

            drawRotatedCardShadow(fullR, rot, alt, 1.0f, flipScale);
            drawTransformedCard(f.card, fullR, rot, flipScale, !showBack, f.rotatedFace, 1.0f, alt > 0.25f, ui::landscapeColor(f.card.landscape));
        }
    }

    void drawDrawFlights() {
        if (!game_) return;
        for (const auto& d : drawFlights_) {
            if (d.delay > 0.0f) continue;
            const float u = std::clamp(d.elapsed / std::max(0.001f, d.duration), 0.0f, 1.0f);
            const float t = ui::easeOutCubic(u);
            const float alt = std::sin(u * PI);
            Rectangle toRect{};
            float toRot = 0.0f;
            float alpha = 1.0f;
            if (d.side == viewer_ && game_->validSide(viewer_)) {
                const int n = static_cast<int>(game_->player(viewer_).hand.size());
                const int idx = std::clamp(d.handIndex, 0, std::max(0, n - 1));
                const layout::HandPose p = targetHandPose(idx, std::max(1, n));
                toRect = Rectangle{p.cx - p.w * 0.5f, p.cy - p.h * 0.5f, p.w, p.h};
                toRot = p.angleDeg;
            } else if (game_->validSide(d.side)) {
                const Rectangle bar = playerArea(d.side);
                toRect = Rectangle{bar.x + std::min(168.0f, bar.width * 0.42f) - 18.0f, bar.y + 4.0f, 36.0f, 50.0f};
                toRot = -5.0f;
                alpha = u < 0.68f ? 1.0f : (1.0f - (u - 0.68f) / 0.32f);
            }
            Rectangle r = lerpRect(d.fromRect, toRect, t);
            r.y -= (d.side == viewer_ ? 46.0f : 22.0f) * alt;
            const float rot = toRot * t + (d.side == viewer_ ? -8.0f : 5.0f) * alt;

            float flip = 1.0f;
            bool faceUp = false;
            if (d.faceUpEnd) {
                const float fu = std::clamp((u - 0.12f) / 0.56f, 0.0f, 1.0f);
                flip = std::max(0.05f, std::fabs(std::cos(PI * fu)));
                faceUp = fu >= 0.5f;
            }
            drawRotatedCardShadow(r, rot, alt * 0.85f, alpha, flip);
            drawTransformedCard(d.card, r, rot, flip, faceUp, d.backTurned && !faceUp, alpha);
        }
    }

    void drawDestroyAnims() {
        for (const auto& da : destroyAnims_) {
            const float u = std::clamp(da.elapsed / std::max(0.001f, da.duration), 0.0f, 1.0f);
            Rectangle r = da.fromRect;
            float rot = da.fromAngleDeg;
            float alpha = 1.0f;
            if (u < 0.28f) {
                const float q = u / 0.28f;
                r = scaledAround(da.fromRect, 1.0f + 0.08f * std::sin(q * PI));
                r.x += std::sin(q * 36.0f) * 5.0f * (1.0f - q);
                r.y += std::cos(q * 28.0f) * 3.0f * (1.0f - q);
            } else {
                const float k = ui::easeInOutCubic((u - 0.28f) / 0.72f);
                r = lerpRect(da.fromRect, da.toRect, k);
                r = scaledAround(r, 1.0f - 0.35f * k);
                r.y -= 36.0f * std::sin(k * PI);
                rot = da.fromAngleDeg + (da.toRect.x < da.fromRect.x ? -26.0f : 26.0f) * k;
                alpha = 1.0f - std::pow(k, 1.5f);
            }
            ui::CardView v;
            v.card = &da.card;
            v.rotationDeg = rot;
            v.rotated = da.rotated;
            v.alpha = alpha;
            v.shadow = false;
            ui::drawCard(*images_, v, r, ui::CardStyle::Mini);
            if (u < 0.35f) {
                const float flashA = (1.0f - u / 0.35f) * 0.65f;
                DrawRectangleRounded(r, ui::kCardRoundness, 8, Fade(Color{255, 110, 68, 255}, flashA));
            }
        }
    }

    void drawBoardVfx() {
        for (const auto& v : vfx_) {
            const float u = std::clamp(v.elapsed / std::max(0.001f, v.duration), 0.0f, 1.0f);
            const float e = ui::easeOutCubic(u);
            const float fade = 1.0f - u * u;
            switch (v.kind) {
                case BoardVfx::Kind::LandRing: {
                    const float expand = 4.0f + 26.0f * e;
                    const Rectangle ring{v.pos.x - v.size.x * 0.5f - expand, v.pos.y - v.size.y * 0.5f - expand * 0.75f,
                                         v.size.x + expand * 2.0f, v.size.y + expand * 1.5f};
                    DrawRectangleRoundedLinesEx(ring, 0.20f, 10, 3.6f * (1.0f - 0.65f * e), Fade(v.color, 0.85f * fade));
                    DrawRectangleRoundedLinesEx(grow(ring, -4.0f), 0.20f, 10, 1.8f, Fade(Color{255, 246, 200, 255}, 0.70f * fade));
                    for (int i = 0; i < 8; ++i) {
                        const float ang = v.seed + static_cast<float>(i) * (PI * 0.25f);
                        const float dist = 20.0f + 46.0f * e;
                        const Vector2 pt{v.pos.x + std::cos(ang) * dist, v.pos.y + std::sin(ang) * dist * 0.78f};
                        DrawCircleV(pt, 3.4f * (1.0f - 0.7f * u), Fade(i % 2 == 0 ? Color{255, 244, 192, 255} : v.color, 0.90f * fade));
                    }
                    break;
                }
                case BoardVfx::Kind::HitSlash: {
                    const float len = 26.0f + 24.0f * e;
                    const float thick = 4.5f * (1.0f - 0.75f * u);
                    DrawLineEx({v.pos.x - len, v.pos.y - len * 0.62f}, {v.pos.x + len, v.pos.y + len * 0.62f}, thick + 2.0f, Fade(v.color, 0.75f * fade));
                    DrawLineEx({v.pos.x - len * 0.85f, v.pos.y - len * 0.52f}, {v.pos.x + len * 0.85f, v.pos.y + len * 0.52f}, thick, Fade(WHITE, 0.95f * fade));
                    DrawCircleLinesV(v.pos, 14.0f + 34.0f * e, Fade(v.color, 0.72f * fade));
                    for (int i = 0; i < 8; ++i) {
                        const float ang = v.seed + static_cast<float>(i) * 0.7854f;
                        const float d0 = 8.0f + 28.0f * e;
                        const float d1 = d0 + 12.0f * (1.0f - u);
                        DrawLineEx({v.pos.x + std::cos(ang) * d0, v.pos.y + std::sin(ang) * d0},
                                   {v.pos.x + std::cos(ang) * d1, v.pos.y + std::sin(ang) * d1},
                                   2.2f, Fade(i % 2 == 0 ? Color{255, 224, 130, 255} : v.color, 0.92f * fade));
                    }
                    break;
                }
                case BoardVfx::Kind::HealSpark: {
                    DrawCircleLinesV(v.pos, 12.0f + 32.0f * e, Fade(v.color, 0.55f * fade));
                    for (int i = 0; i < 7; ++i) {
                        const float k = static_cast<float>(i) / 7.0f;
                        const float px = v.pos.x + std::sin(v.seed + k * 14.0f) * 28.0f;
                        const float py = v.pos.y + 18.0f - (24.0f + 46.0f * e) * (0.65f + 0.35f * k);
                        const float r = 4.2f * (1.0f - 0.5f * u);
                        DrawLineEx({px - r, py}, {px + r, py}, 2.0f, Fade(Color{198, 255, 214, 255}, 0.90f * fade));
                        DrawLineEx({px, py - r}, {px, py + r}, 2.0f, Fade(Color{198, 255, 214, 255}, 0.90f * fade));
                    }
                    break;
                }
                case BoardVfx::Kind::BuffGlow: {
                    const float rx = v.size.x * 0.45f + 24.0f * e;
                    const float ry = v.size.y * 0.40f + 20.0f * e;
                    DrawEllipseLines(static_cast<int>(v.pos.x), static_cast<int>(v.pos.y), rx, ry, Fade(v.color, 0.80f * fade));
                    for (int i = 0; i < 6; ++i) {
                        const float ang = v.seed + static_cast<float>(i) * (PI / 3.0f) + e * 0.8f;
                        const Vector2 pt{v.pos.x + std::cos(ang) * (16.0f + 24.0f * e), v.pos.y + std::sin(ang) * 14.0f - 34.0f * e};
                        DrawPoly(pt, 4, 4.5f * (1.0f - 0.5f * u), 0.0f, Fade(Color{255, 240, 160, 255}, 0.90f * fade));
                    }
                    break;
                }
                case BoardVfx::Kind::FloopSwirl: {
                    const float r = 20.0f + 34.0f * e;
                    const float start = v.seed * RAD2DEG + e * 210.0f;
                    DrawRing(v.pos, r - 3.5f, r, start, start + 130.0f, 16, Fade(v.color, 0.85f * fade));
                    DrawRing(v.pos, r - 3.5f, r, start + 180.0f, start + 310.0f, 16, Fade(ui::pal().gold, 0.85f * fade));
                    break;
                }
                case BoardVfx::Kind::FreezeBurst: {
                    const float r = 18.0f + 42.0f * e;
                    DrawCircleLinesV(v.pos, r, Fade(kIce, 0.85f * fade));
                    for (int i = 0; i < 6; ++i) {
                        const float ang = static_cast<float>(i) * (PI / 3.0f);
                        DrawLineEx({v.pos.x + std::cos(ang) * 8.0f, v.pos.y + std::sin(ang) * 8.0f},
                                   {v.pos.x + std::cos(ang) * r, v.pos.y + std::sin(ang) * r}, 2.4f, Fade(Color{226, 248, 255, 255}, 0.90f * fade));
                    }
                    break;
                }
                case BoardVfx::Kind::ThawShatter: {
                    for (int i = 0; i < 8; ++i) {
                        const float ang = v.seed + static_cast<float>(i) * 0.7854f;
                        const float dist = 12.0f + 48.0f * e;
                        const Vector2 pt{v.pos.x + std::cos(ang) * dist, v.pos.y + std::sin(ang) * dist * 0.85f};
                        DrawPoly(pt, 4, 5.5f * (1.0f - 0.7f * u), e * 140.0f, Fade(kIce, 0.90f * fade));
                    }
                    break;
                }
                case BoardVfx::Kind::SpellPulse: {
                    const float r1 = 36.0f + 115.0f * e;
                    const float r2 = 22.0f + 78.0f * e;
                    DrawRing(v.pos, r1 - 5.0f, r1, 0, 360, 32, Fade(v.color, 0.65f * fade));
                    DrawRing(v.pos, r2 - 3.0f, r2, 0, 360, 28, Fade(Color{255, 245, 200, 255}, 0.78f * fade));
                    for (int i = 0; i < 10; ++i) {
                        const float ang = v.seed + static_cast<float>(i) * (2.0f * PI / 10.0f) + e * 0.6f;
                        const Vector2 pt{v.pos.x + std::cos(ang) * r1 * 0.92f, v.pos.y + std::sin(ang) * r1 * 0.72f};
                        DrawPoly(pt, 4, 5.0f * (1.0f - 0.6f * u), e * 90.0f, Fade(Color{255, 246, 208, 255}, 0.90f * fade));
                    }
                    break;
                }
            }
        }
    }

    void drawTurnBanner() {
        if (turnBannerTimer_ <= 0.0f || !anim()) return;
        const float elapsed = turnBannerDur_ - turnBannerTimer_;
        const float u = std::clamp(elapsed / std::max(0.01f, turnBannerDur_), 0.0f, 1.0f);
        float alpha = 1.0f;
        float slideX = 0.0f;
        float liftY = 0.0f;
        if (u < 0.22f) {
            const float k = ui::easeOutBack(u / 0.22f);
            alpha = std::clamp(u / 0.14f, 0.0f, 1.0f);
            slideX = -90.0f * (1.0f - k);
        } else if (u > 0.74f) {
            const float k = ui::easeInQuad((u - 0.74f) / 0.26f);
            alpha = 1.0f - k;
            liftY = -18.0f * k;
        }
        const float cx = layout::vp().tableCenterX + slideX;
        const float cy = 248.0f + liftY;
        const float w = std::max(280.0f, ui::textWidth(turnBannerText_, 28.0f, true) + 96.0f);
        const float h = 66.0f;
        const Rectangle r{cx - w * 0.5f, cy - h * 0.5f, w, h};
        const Color ink = Fade(ui::cabin().ink, alpha);
        const Color top = Fade(turnBannerMine_ ? Color{144, 198, 114, 255} : Color{216, 166, 102, 255}, 0.96f * alpha);
        const Color bot = Fade(turnBannerMine_ ? Color{90, 140, 74, 255} : Color{156, 108, 62, 255}, 0.96f * alpha);
        ui::fillRounded(Rectangle{r.x + 2, r.y + 7, r.width, r.height}, 18.0f, Fade(BLACK, 0.30f * alpha), Fade(BLACK, 0.30f * alpha));
        ui::fillRounded(grow(r, 3.0f), 21.0f, ink, ink);
        ui::fillRounded(r, 18.0f, top, bot);
        ui::fillRounded(Rectangle{r.x + 4, r.y + 3, r.width - 8, r.height * 0.38f}, 14.0f, Fade(WHITE, 0.28f * alpha), Fade(WHITE, 0.02f * alpha));
        ui::textOutlinedCentered(turnBannerText_, cx, r.y + 8.0f, 27.0f, Fade(ui::cabin().cream, alpha), ink, 2.2f, true);
        ui::textOutlinedCentered(turnBannerSub_, cx, r.y + 41.0f, 13.5f, Fade(Color{255, 232, 168, 255}, alpha), ink, 1.2f, true);
    }

    void drawBoard() {
        ensureRuleCache();
#ifdef CW_MOBILE_LAYOUT
        const bool myTurn = humanTurn() && (!online() || !online_.awaiting()) && screen_ == Screen::Playing && overlay_ == Overlay::None && !zoomCard_ && !mobileChatOpen_;
#else
        const bool myTurn = humanTurn() && (!online() || !online_.awaiting()) && screen_ == Screen::Playing && overlay_ == Overlay::None;
#endif
        drawWholeTable(myTurn);

        { Prof t(this, "highlights"); drawPlayHighlights(myTurn); drawTargetHighlights(); drawFightLaneHighlights(myTurn); }
        drawDestroyAnims();
        drawBoardVfx();
        drawActionBeams();
        { Prof t(this, "hand"); drawHand(myTurn); }
        { Prof t(this, "side panel"); drawSidePanel(myTurn); }
        drawRevealReplayChip();

        for (const auto& f : floats_) {
            const float t = std::clamp(f.age / std::max(0.01f, f.duration), 0.0f, 1.0f);
            const float pop = t < 0.16f ? (0.72f + 0.34f * ui::easeOutBack(t / 0.16f)) : 1.0f;
            const float rise = 34.0f * ui::easeOutCubic(t);
            const float alpha = t < 0.65f ? 1.0f : (1.0f - (t - 0.65f) / 0.35f);
            const float sz = std::clamp(f.size * pop, 14.0f, 28.0f);
            const float fx = f.pos.x + f.driftX * ui::easeOutCubic(t);
            const float fy = f.pos.y - rise;
            ui::textOutlinedCentered(f.text, fx, fy, sz, Fade(f.color, alpha), Fade(ui::cabin().ink, alpha), std::max(1.4f, sz * 0.09f), true);
        }

        { Prof t(this, "banners+hints"); drawBanners(); }
        drawDrawFlights();
        drawCardFlights();
        drawRevealFlight();
        drawTurnBanner();
        drawPickChoice();
        drawDraggedCard();
        if (auto focus = inspectionLane()) drawMatchupInspector(*focus);
        if (scene_ == "backs") {   // card back at three sizes, upright and turned: checked by eye in the scene screenshot
            DrawRectangle(0, 0, 1000, 720, Color{40, 60, 40, 255});
            ui::drawCardBack(Rectangle{40, 40, 300, 420}, false);
            ui::drawCardBack(Rectangle{380, 40, 150, 210}, false);
            ui::drawCardBack(Rectangle{560, 40, 150, 210}, true);
            ui::drawCardBack(Rectangle{380, 290, 76, 106}, false);
            ui::drawCardBack(Rectangle{480, 290, 76, 106}, true);
            ui::drawCardBack(Rectangle{580, 290, 40, 56}, false);
        }
    }

    void drawPlayHighlights(bool myTurn) {
        CornerScope corners(ui::kCardCorner);
        if (!myTurn || selected_ < 0 || target_.active || game_->phase() != Phase::Main) return;
        const auto& p = ui::pal();
        const auto& hand = game_->player(viewer_).hand;
        if (selected_ >= static_cast<int>(hand.size())) return;
        const Card& c = hand[static_cast<std::size_t>(selected_)];
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.0f);
        if (c.type == CardType::Spell || c.type == CardType::Teamwork) {
            const auto r = game_->canPlay(selected_, 0);
            const Color tint = Fade(r.ok ? p.success : p.danger, 0.4f + 0.4f * pulse);
            {
                CornerScope square(0.0f);
                outlineTableQuad(tableQuad(layout::tableMat(multiBoard())), 3.0f, tint);
            }
            if (drag_.active) ui::textShadow(r.ok ? (c.type == CardType::Teamwork ? "Solte para jogar a carta Teamwork" : "Solte para lançar a magia") : r.message, 500, 200, 22, r.ok ? p.success : p.danger);
            return;
        }
        for (int i = 0; i < config::kLaneCount; ++i) {
            const auto area = laneBounds(viewer_, i);
            const Quad shape = areaQuad(area);
            const Vector2 mouse = ui::mouse();
            const auto r = game_->canPlay(selected_, i);
            const bool hover = onLane(viewer_, i, mouse);   // the tile, or the Building card beside it
            if (r.ok) {
                const auto mark = area.point(area.world.x+12,area.world.y+area.world.h/2);
                DrawCircleV({mark.x,mark.y},7,p.panel);
                DrawLineEx({mark.x-4,mark.y},{mark.x-1,mark.y+3},2,p.success);
                DrawLineEx({mark.x-1,mark.y+3},{mark.x+4,mark.y-4},2,p.success);
                const Color fill = Fade(p.success, hover ? 0.18f : 0.07f);
                drawTableQuad(shape, fill, fill);
                outlineTableQuad(shape, hover ? 3.0f : 2.0f, Fade(p.success, 0.5f + 0.4f * pulse));
                if (c.type == CardType::Building && !multiBoard()) {   // a Building goes on its own card place beside the tile: marked too
                    const Quad place = areaQuad(buildingBounds(viewer_, i));
                    drawTableQuad(place, fill, fill);
                    outlineTableQuad(place, hover ? 3.0f : 2.0f, Fade(p.success, 0.5f + 0.4f * pulse));
                }
                const Rectangle col = toRl(area.midline());
                if (hover) ui::textShadow(c.type == CardType::Building ? "Construir aqui" : "Jogar aqui", col.x + col.width / 2,
                                          col.y + col.height * 0.44f, multiBoard() ? 13 : 17, p.success);
            } else {
                const auto mark = area.point(area.world.x+12,area.world.y+area.world.h/2);
                DrawCircleV({mark.x,mark.y},7,p.panel);
                DrawLineEx({mark.x-4,mark.y},{mark.x+4,mark.y},2,p.danger);
                const Color fill = Fade(p.danger, hover ? 0.14f : 0.05f);
                drawTableQuad(shape, fill, fill);
                if (hover) ui::tooltip(r.message, mouse);
            }
        }
    }

    void drawDraggedCard() {
        if (!drag_.active || selected_ < 0) return;
        const auto& hand = game_->player(viewer_).hand;
        if (selected_ >= static_cast<int>(hand.size())) return;
        const Vector2 m = ui::mouse();
        ui::CardView v;
        v.card = &hand[static_cast<std::size_t>(selected_)];
        v.highlighted = true;
        v.rotationDeg = std::clamp(dragVelX_ * 0.032f, -10.0f, 10.0f);
        const float w = layout::vp().cardW * 1.1f, h = layout::vp().cardH * 1.1f;
        ui::drawCard(*images_, v, Rectangle{m.x - drag_.grab.x * 1.1f, m.y - drag_.grab.y * 1.1f, w, h}, ui::CardStyle::Mini);
    }

    void drawTargetHighlights() {
        CornerScope corners(ui::kCardCorner);
        const auto& p = ui::pal();
        const Vector2 mouse = ui::mouse();
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 6.0f);
        if (myChoice() && game_->pendingChoice()->kind == PendingChoice::Kind::FreezeOwnOrDecline) {
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                if (game_->player(viewer_).lanes[us(lane)].frozen) continue;
                const auto area = laneBounds(viewer_, lane);
                const Quad shape = areaQuad(area);
                const bool hover = area.contains(mouse.x, mouse.y);
                outlineTableQuad(shape, hover ? 4.0f : 2.5f, Fade(kIce, hover ? 1.0f : 0.4f + 0.5f * pulse));
                if (hover) drawTableQuad(shape, Fade(kIce, 0.15f), Fade(kIce, 0.15f));
            }
        }
        if (myChoice() && game_->pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && !target_.active && game_->revealedNeedsLane()) {
            for (const int lane : game_->revealedPlayLanes()) {
                const auto area = laneBounds(viewer_, lane);
                const Quad shape = areaQuad(area);
                const bool hover = area.contains(mouse.x, mouse.y);
                const Color fill = Fade(p.success, hover ? 0.34f : 0.18f);
                drawTableQuad(shape, fill, fill);
                outlineTableQuad(shape, hover ? 5.0f : 3.5f, Fade(p.success, 0.65f + 0.35f * pulse));
                const auto mark = area.point(area.world.x + 12, area.world.y + area.world.h / 2);
                DrawCircleV({mark.x, mark.y}, 8, p.panel);
                DrawLineEx({mark.x - 4, mark.y}, {mark.x - 1, mark.y + 3}, 2.2f, p.success);
                DrawLineEx({mark.x - 1, mark.y + 3}, {mark.x + 5, mark.y - 4}, 2.2f, p.success);
                if (hover) {
                    const Rectangle col = toRl(area.midline());
                    ui::textShadow("Jogar de graça aqui", col.x + col.width / 2, col.y + col.height * 0.44f, multiBoard() ? 13 : 17, p.success);
                }
            }
        }
        if (thaw_.active) {
            outlineTableQuad(areaQuad(laneBounds(viewer_, thaw_.lane)), 4.0f, Fade(kIce, 0.5f + 0.5f * pulse));
        }
        if (!target_.active) return;
        for (std::size_t ti = 0; ti < target_.legal.size(); ++ti) {
            const Target& t = target_.legal[ti];
            const bool mineHarmful = ti < target_.legalHarmful.size() && target_.legalHarmful[ti];
            const Color base = game_->opponents(viewer_, t.side) ? p.danger : (mineHarmful ? p.warning : p.success);
            const Color fill = Fade(base, 0.18f);
            if (t.isPlayer) {
                const Rectangle r = playerArea(t.side);
                const bool hover = ui::mouseIn(r);
                DrawRectangleRoundedLinesEx(grow(r, 3), 0.08f, 8, hover ? 5.0f : 3.0f, Fade(base, hover ? 1.0f : 0.45f + 0.5f * pulse));
                if (hover) DrawRectangleRounded(r, 0.08f, 8, fill);
            } else {
                const auto area = targetOnTable(t);
                const Quad shape = areaQuad(area);
                const bool hover = area.contains(mouse.x, mouse.y);
                outlineTableQuad(shape, hover ? 4.0f : 2.5f, Fade(base, hover ? 1.0f : 0.45f + 0.5f * pulse));
                if (hover) drawTableQuad(shape, fill, fill);
            }
        }
    }

    // Visual clarity during Fight phase: highlights directly on each lane when a ready creature will destroy its opponent or deal lethal HP damage.
    void drawFightLaneHighlights(bool /*myTurn*/) {
        if (!game_ || game_->phase() != Phase::Fight || game_->winner() || game_->isDraw()) return;
        const int active = game_->activePlayer();
        if (!game_->validSide(active) || !game_->alive(active)) return;
        const auto& p = ui::pal();
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 7.0f);
        const bool compact = multiBoard();

        // Check if combined direct damage across all ready creatures is lethal to any opponent
        std::array<int, kMaxPlayers> totalDirect{};
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& own = game_->player(active).lanes[us(lane)];
            if (!own.creature || own.exhausted) continue;
            const FightPreview fp = game_->previewFight(lane);
            if (!fp.valid || !fp.direct) continue;
            const LanePosition opp = game_->opposingLane(active, lane);
            if (game_->validSide(opp.side)) totalDirect[us(opp.side)] += fp.damageDealt;
        }

        CornerScope corners(ui::kCardCorner);
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& own = game_->player(active).lanes[us(lane)];
            if (!own.creature || own.exhausted) continue;
            const FightPreview fp = game_->previewFight(lane);
            if (!fp.valid) continue;
            const LanePosition opp = game_->opposingLane(active, lane);
            if (!game_->validSide(opp.side) || !game_->alive(opp.side)) continue;
            const int oppHp = game_->player(opp.side).hp;
            const bool singleLethal = fp.direct && fp.damageDealt >= oppHp && oppHp > 0;
            const bool combinedLethal = !singleLethal && fp.direct && fp.damageDealt > 0 && totalDirect[us(opp.side)] >= oppHp && oppHp > 0;
            const bool killsOpp = !fp.direct && fp.defenderDies;

            auto drawBadge = [&](Vector2 pos, const std::string& text, Color bg, Color fg) {
                const float fs = compact ? 10.5f : 12.5f;
                const float bw = ui::textWidth(text, fs, true) + (compact ? 12.0f : 18.0f);
                const float bh = compact ? 18.0f : 22.0f;
                const Rectangle pill{pos.x - bw * 0.5f, pos.y - bh * 0.5f, bw, bh};
                ui::fillRounded(grow(pill, 1.8f), bh * 0.48f, ui::cabin().ink, ui::cabin().ink);
                ui::fillRounded(pill, bh * 0.44f, ColorBrightness(bg, 0.12f), ColorBrightness(bg, -0.14f));
                ui::textOutlinedCentered(text, pos.x, pill.y + (bh - fs * 1.15f) * 0.5f, fs, fg, ui::cabin().ink, 1.1f, true);
            };

            if (singleLethal || combinedLethal) {
                const Quad atkQ = areaQuad(creatureBounds(active, lane));
                const Quad oppQ = areaQuad(laneBounds(opp.side, opp.lane));
                const Color goldRed = singleLethal ? Color{255, 72, 64, 255} : Color{255, 196, 56, 255};
                drawTableQuad(oppQ, Fade(goldRed, 0.16f + 0.12f * pulse), Fade(goldRed, 0.08f + 0.08f * pulse));
                outlineTableQuad(oppQ, 2.8f + 1.4f * pulse, Fade(p.gold, 0.72f + 0.28f * pulse));
                outlineTableQuad(atkQ, 2.6f + 1.2f * pulse, Fade(goldRed, 0.78f + 0.22f * pulse));
                const Rectangle oppMid = toRl(laneBounds(opp.side, opp.lane).midline());
                const std::string tag = singleLethal
                    ? ("LETAL! -" + std::to_string(fp.damageDealt) + " PV")
                    : ("LETAL -" + std::to_string(fp.damageDealt) + " PV");
                drawBadge({oppMid.x + oppMid.width * 0.5f, oppMid.y + oppMid.height * 0.48f}, tag,
                          singleLethal ? Color{216, 44, 52, 255} : Color{216, 138, 28, 255}, Color{255, 246, 200, 255});
            } else if (killsOpp) {
                const bool mutual = fp.attackerDies;
                const Quad defQ = areaQuad(creatureBounds(opp.side, opp.lane));
                const Color col = mutual ? p.warning : Color{242, 76, 72, 255};
                drawTableQuad(defQ, Fade(col, 0.12f + 0.10f * pulse), Fade(col, 0.06f + 0.06f * pulse));
                outlineTableQuad(defQ, 2.4f + 1.0f * pulse, Fade(col, 0.72f + 0.28f * pulse));
                const Rectangle defMid = toRl(creatureBounds(opp.side, opp.lane).midline());
                drawBadge({defMid.x + defMid.width * 0.5f, defMid.y + defMid.height * 0.48f},
                          mutual ? "TROCA" : "ABATE",
                          mutual ? Color{198, 120, 28, 255} : Color{206, 46, 54, 255}, WHITE);
            } else if (fp.direct && fp.damageDealt > 0) {
                const Rectangle oppMid = toRl(laneBounds(opp.side, opp.lane).midline());
                drawBadge({oppMid.x + oppMid.width * 0.5f, oppMid.y + oppMid.height * 0.50f},
                          "-" + std::to_string(fp.damageDealt) + " PV",
                          Color{174, 56, 52, 255}, Color{255, 232, 180, 255});
            }
        }
    }

    // Animated targeting beams linking a Spell, Floop, or Hero to its target(s) so Bot and opponent plays are clear at a glance.
    void drawActionBeams() {
        if (beams_.empty() || !anim()) return;
        for (const ActionBeam& b : beams_) {
            const float u = std::clamp(b.elapsed / std::max(0.01f, b.duration), 0.0f, 1.0f);
            const float growT = std::clamp(u / 0.22f, 0.0f, 1.0f);
            const float fade = u < 0.62f ? 1.0f : (1.0f - (u - 0.62f) / 0.38f);
            if (fade <= 0.01f) continue;

            const Vector2 mid{(b.from.x + b.to.x) * 0.5f, (b.from.y + b.to.y) * 0.5f};
            const float dx = b.to.x - b.from.x;
            const float dy = b.to.y - b.from.y;
            const float dist = std::max(1.0f, std::hypot(dx, dy));
            const float arc = std::clamp(dist * 0.16f, 22.0f, 68.0f);
            const Vector2 ctrl{mid.x - (dy / dist) * arc * 0.28f, mid.y - arc};

            auto eval = [&](float t) -> Vector2 {
                const float s = 1.0f - t;
                return {s * s * b.from.x + 2.0f * s * t * ctrl.x + t * t * b.to.x,
                        s * s * b.from.y + 2.0f * s * t * ctrl.y + t * t * b.to.y};
            };

            constexpr int kSegs = 18;
            const float maxT = ui::easeOutCubic(growT);
            Vector2 prev = b.from;
            for (int i = 1; i <= kSegs; ++i) {
                const float t = maxT * (static_cast<float>(i) / static_cast<float>(kSegs));
                const Vector2 cur = eval(t);
                DrawLineEx(prev, cur, 9.0f, Fade(b.color, 0.22f * fade));
                DrawLineEx(prev, cur, 4.6f, Fade(b.color, 0.84f * fade));
                DrawLineEx(prev, cur, 2.0f, Fade(Color{255, 252, 232, 255}, 0.92f * fade));
                prev = cur;
            }
            DrawCircleV(b.from, 7.0f, Fade(b.color, 0.72f * fade));
            DrawCircleV(b.from, 3.6f, Fade(WHITE, 0.90f * fade));

            const Vector2 tip = eval(maxT);
            const Vector2 back = eval(std::max(0.0f, maxT - 0.08f));
            const float adx = tip.x - back.x, ady = tip.y - back.y;
            const float alen = std::max(0.001f, std::hypot(adx, ady));
            const float ux = adx / alen, uy = ady / alen;
            const float head = 14.0f;
            const Vector2 p1{tip.x - ux * head - uy * (head * 0.55f), tip.y - uy * head + ux * (head * 0.55f)};
            const Vector2 p2{tip.x - ux * head + uy * (head * 0.55f), tip.y - uy * head - ux * (head * 0.55f)};
            DrawTriangle(tip, p1, p2, Fade(b.color, 0.92f * fade));
            DrawTriangle(tip, p2, p1, Fade(b.color, 0.92f * fade));
            DrawLineEx(p1, tip, 2.2f, Fade(WHITE, 0.92f * fade));
            DrawLineEx(p2, tip, 2.2f, Fade(WHITE, 0.92f * fade));

            if (growT > 0.85f) {
                const float rPulse = 14.0f + 20.0f * (1.0f - fade);
                DrawRing(b.to, rPulse - 3.0f, rPulse, 0, 360, 24, Fade(b.color, 0.72f * fade));
                DrawCircleLinesV(b.to, 11.0f, Fade(WHITE, 0.75f * fade));
            }
            if (!b.label.empty() && fade > 0.20f) {
                const Vector2 lp = eval(0.50f);
                const std::string tag = ui::fitWithEllipsis(b.label, 175.0f, 12.5f, true);
                const float lw = ui::textWidth(tag, 12.5f, true) + 18.0f;
                const Rectangle pill{lp.x - lw * 0.5f, lp.y - 12.0f, lw, 22.0f};
                ui::fillRounded(grow(pill, 1.5f), 9.0f, Fade(ui::cabin().ink, 0.92f * fade), Fade(ui::cabin().ink, 0.92f * fade));
                ui::fillRounded(pill, 8.0f, Fade(Color{34, 24, 48, 255}, 0.94f * fade), Fade(Color{22, 15, 34, 255}, 0.94f * fade));
                DrawRectangleRoundedLinesEx(pill, 0.55f, 8, 1.2f, Fade(b.color, 0.85f * fade));
                ui::textCentered(tag, lp.x, pill.y + 3.5f, 12.5f, Fade(WHITE, fade), true);
            }
        }
    }

    bool drawFightPreview(Rectangle box) {
        if (game_->phase() != Phase::Fight) return false;
        const auto& p = ui::pal();
        const Vector2 mouse = tablePointer();
        const auto focus = hoveredTableLane(mouse);
        if (!focus) return false;
        const int active = game_->activePlayer();
        const auto attacker = focus->side == active ? *focus : game_->opposingLane(focus->side,focus->lane);
        if (attacker.side != active) return false;
        const Lane& own = game_->player(active).lanes[us(attacker.lane)];
        if (!own.creature) return false;
        const FightPreview fp = game_->previewFight(attacker.lane);
        if (!fp.valid) {
            if (!own.exhausted && !fp.blockReason.empty()) {
                ui::text("Não pode atacar", box.x, box.y + 2, 16, p.warning, true);
                ui::wrapped(fp.blockReason, box.x, box.y + 28, box.width, 14, p.text, 3);
            } else {
                ui::text("Criatura cansada", box.x, box.y + 2, 16, p.gold, true);
                ui::wrapped(own.creature->displayName() + " já lutou ou está esgotada.", box.x, box.y + 28, box.width, 14, p.text, 3);
            }
            return true;
        }
        const LanePosition opposite = game_->opposingLane(active,attacker.lane);
        const Player& defender = game_->player(opposite.side);
        const Lane& land = defender.lanes[us(opposite.lane)];
        float y = box.y + 2;
        ui::text(ui::fitWithEllipsis(own.creature->displayName(), box.width, 16, true), box.x, y, 16, p.gold, true);
        y += 20;
        y += ui::wrapped(game_->player(active).name + " · faixa " + std::to_string(attacker.lane + 1), box.x, y, box.width, 13, p.text, 2) + 5;
        y += ui::wrapped("Alvo · " + defender.name + " · faixa " + std::to_string(opposite.lane + 1), box.x, y, box.width, 14, p.text, 2, true) + 8;
        const std::string recipient = land.creature && !fp.direct ? land.creature->displayName() : (game_->format() == MatchFormat::Doubles ? "Dano direto nos PV da dupla de " : "Dano direto nos PV de ") + defender.name;
        y += ui::wrapped(recipient, box.x, y, box.width, 13, p.muted, 2, false) + 14;
        if (land.shielded && !fp.direct) {
            ui::text("Defensora protegida", box.x, y, 15, p.teal, true);
            y += 22;
        }
        ui::text(fp.direct ? std::to_string(fp.damageDealt) + " de dano direto"
                           : "Causa " + std::to_string(fp.damageDealt) + "  •  Recebe " + std::to_string(fp.damageTaken),
                 box.x, y, 16, p.text, true);
        if (fp.defenderDies && fp.attackerDies) ui::text("As duas criaturas são destruídas", box.x, y + 25, 14, p.warning, true);
        else if (fp.defenderDies) ui::text("Destrói a defensora", box.x, y + 25, 14, p.success, true);
        else if (fp.attackerDies) ui::text("Sua criatura é destruída", box.x, y + 25, 14, p.danger, true);
        else if (!fp.direct) ui::text("As duas sobrevivem", box.x, y + 25, 14, p.muted, true);
        return true;
    }

    void drawHand(bool myTurn) {
        const auto& p = ui::pal();
        const Player& me = game_->player(viewer_);
        const int n = static_cast<int>(me.hand.size());
        const Vector2 mouse = ui::mouse();
        const int hovered = hoveredHand_;
        const PendingChoice* choice = game_->pendingChoice();
        const bool discarding = myChoice() && choice->kind != PendingChoice::Kind::FreezeOwnOrDecline;

        auto drawOne = [&](int i) {
            if (drag_.active && i == selected_) return;
            if (hasIncomingDraw(viewer_, i)) return;
            const layout::HandPose pose = currentHandPose(i, n);
            const Rectangle r{pose.cx - pose.w * 0.5f, pose.cy - pose.h * 0.5f, pose.w, pose.h};
            ui::CardView v;
            v.card = &me.hand[static_cast<std::size_t>(i)];
            const Card& card = me.hand[us(i)];
            const bool busy = discarding || thaw_.active || choice;
            const bool cachedOk = ruleCache_.valid && i >= 0 && static_cast<std::size_t>(i) < ruleCache_.whyNot.size();
            const std::string& why = (myTurn && !busy && game_->phase() == Phase::Main && cachedOk) ? ruleCache_.whyNot[us(i)] : std::string();
            v.shownCost = cachedOk ? ruleCache_.effCost[us(i)] : game_->effectiveCost(viewer_, i);
            v.rotationDeg = pose.angleDeg;
            v.dimmed = (myTurn && !busy && (game_->phase() != Phase::Main || !why.empty())) ||
                       (discarding && choice->onlyType && card.type != *choice->onlyType);
            const bool picked = thaw_.active && std::find(thaw_.picked.begin(), thaw_.picked.end(), i) != thaw_.picked.end();
            v.highlighted = selected_ == i || picked || ((discarding || thaw_.active) && hovered == i);
            if (discarding) v.highlightColor = p.danger;
            if (thaw_.active) v.highlightColor = kIce;
            ui::drawCard(*images_, v, r, ui::CardStyle::Mini);
            if (overlay_ == Overlay::None && hovered == i && !why.empty()) ui::tooltip("Não dá para jogar agora: " + why, mouse);
        };
        for (int i = 0; i < n; ++i) {
            if (hovered == i || selected_ == i) continue;
            drawOne(i);
        }
        if (hovered >= 0 && hovered < n && hovered != selected_) drawOne(hovered);
        if (selected_ >= 0 && selected_ < n) {
            drawOne(selected_);
#ifdef CW_MOBILE_LAYOUT
            // Floating "Ler carta" pill right above the lifted selected hand card (1 tap opens full-screen Giant Card Reader).
            if (screen_ == Screen::Playing && overlay_ == Overlay::None && !zoomCard_ && !mobileLogOpen_ && !mobileChatOpen_) {
                if (const auto btn = selectedHandInspectRect()) {
                    ui::plank(*btn, ui::Plank::Gold, 11.0f, true);
                    ui::signLabel("Ler carta", *btn, 18.5f, ui::Plank::Gold, true);
                }
            }
#endif
        }
    }

    void drawPhaseStepper() {
        const Rectangle r = toRl(layout::vp().phaseStepper);
        ui::plank(r, ui::Plank::Dark, 11.0f);
        const bool fight = game_->phase() == Phase::Fight;
        const bool over = game_->phase() == Phase::Over;
        const Rectangle a{r.x + 4, r.y + 4, r.width / 2 - 6, r.height - 8};
        const Rectangle b{r.x + r.width / 2 + 2, r.y + 4, r.width / 2 - 6, r.height - 8};
        const bool mainOn = !fight && !over;
        if (!over) {
            const float px = a.x + (b.x - a.x) * phasePillT_;
            const Rectangle pill{px, a.y, a.width, a.height};
            const ui::Plank kind = phasePillT_ >= 0.5f ? ui::Plank::Berry : ui::Plank::Gold;
            ui::plank(pill, kind, 8.0f, false);
        }
#ifdef CW_MOBILE_LAYOUT
        constexpr float stepFs = 16.0f;
#else
        constexpr float stepFs = 14.0f;
#endif
        ui::signLabel("Principal", a, stepFs, mainOn ? ui::Plank::Gold : ui::Plank::Dark, true, mainOn ? Color{0, 0, 0, 0} : Color{196, 172, 138, 255});
        ui::signLabel("Luta", b, stepFs, fight ? ui::Plank::Berry : ui::Plank::Dark, true, fight ? Color{0, 0, 0, 0} : Color{196, 172, 138, 255});
    }

    // The side panel's backing: dark wooden boards nailed side by side, the same wood as the table, with the cabin's shadow falling inward.
    static void drawWoodBoard(Rectangle r, bool shadowOnRight = false) {
        const auto& hud = ui::cabin();
        DrawRectangleGradientV(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width), static_cast<int>(r.height), Color{112, 80, 54, 255}, Color{76, 53, 38, 255});
        constexpr int kBoards = 4;
        const float bw = r.width / kBoards;
        std::uint32_t s = 0xC0FFEEu;
        const auto next = [&s]() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float>(s & 0xFFFFFF) / 16777215.0f; };
        for (int i = 0; i < kBoards; ++i) {
            const float x0 = r.x + bw * static_cast<float>(i);
            if (i % 2 == 1) DrawRectangle(static_cast<int>(x0), static_cast<int>(r.y), static_cast<int>(bw), static_cast<int>(r.height), Fade(BLACK, 0.06f));
            for (int k = 0; k < 7; ++k) {   // long grain strokes along the board
                const float gx = x0 + 6 + next() * (bw - 12), y0 = r.y + next() * r.height * 0.7f, len = 80 + next() * 260;
                DrawLineEx(Vector2{gx, y0}, Vector2{gx + (next() - 0.5f) * 3.0f, std::min(r.y + r.height, y0 + len)}, 1.2f, Fade(Color{58, 38, 26, 255}, 0.30f));
            }
            if (i > 0) {   // seam between boards
                DrawLineEx(Vector2{x0, r.y}, Vector2{x0, r.y + r.height}, 2.4f, Fade(hud.ink, 0.75f));
                DrawLineEx(Vector2{x0 + 2.2f, r.y}, Vector2{x0 + 2.2f, r.y + r.height}, 1.0f, Fade(WHITE, 0.08f));
            }
            for (const float ny : {r.y + 12, r.y + r.height - 12}) {   // nails
                const Vector2 c{x0 + bw * 0.5f, ny};
                DrawCircleV(Vector2{c.x + 0.8f, c.y + 1.2f}, 3.0f, Fade(BLACK, 0.3f));
                DrawCircleV(c, 2.8f, hud.ink);
                DrawCircleV(c, 1.9f, Color{160, 128, 96, 255});
            }
        }
        if (shadowOnRight) {
            const float rx = r.x + r.width;
            DrawRectangleGradientH(static_cast<int>(rx), static_cast<int>(r.y), 14, static_cast<int>(r.height), Fade(BLACK, 0.28f), Fade(BLACK, 0.0f));
            DrawLineEx(Vector2{rx, r.y}, Vector2{rx, r.y + r.height}, 3.0f, hud.ink);
        } else {
            DrawRectangleGradientH(static_cast<int>(r.x) - 16, static_cast<int>(r.y), 16, static_cast<int>(r.height), Fade(BLACK, 0.0f), Fade(BLACK, 0.30f));
            DrawLineEx(Vector2{r.x, r.y}, Vector2{r.x, r.y + r.height}, 3.0f, hud.ink);
        }
    }

    void drawSidePanel(bool myTurn) {
        const auto& p = ui::pal();
        const Rectangle vis = visibleArea();
        const float sideX = layout::vp().sideX;
        const float rightEdge = std::max(sideX + layout::vp().sideW, vis.x + vis.width);
        if (!tableLayerReady()) drawWoodBoard(Rectangle{sideX, std::min(0.0f, vis.y), rightEdge - sideX, std::max(720.0f, vis.height)}, false);

#ifdef CW_MOBILE_LAYOUT
        // Mobile Right Thumb Action Rail: Menu/Log/Som, Phase Pill, Lupa, Draw 1/2, Replay, and MASSIVE Primary CTA in the bottom thumb zone!
        // (Action Coins & Hero live ergonomically on the Left Player Rail right beside your hand!)
        const auto& vp = layout::vp();
        const bool uiFree = screen_ == Screen::Playing && overlay_ == Overlay::None && !zoomCard_ && !mobileChatOpen_;

        const Rectangle menuBtn = toRl(vp.menuBtn);
        ui::plank(menuBtn, ui::Plank::Wood, 10.0f);
        ui::gearIcon(menuBtn.x + menuBtn.width * 0.5f, menuBtn.y + menuBtn.height * 0.5f, 25.0f, ui::cabin().cream, 0.0f);
        if (uiFree && ui::mouseIn(menuBtn) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            mobileLogOpen_ = false;
            openOverlay(Overlay::Pause);
            audio_.play(ui::Sfx::Click);
        }

        const Rectangle logBtn = toRl(vp.logBtn);
        if (ui::button(logBtn, "Log", uiFree, mobileLogOpen_ ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 17.0f) && uiFree) {
            mobileLogOpen_ = !mobileLogOpen_;
        }

        const Rectangle sndBtn = toRl(vp.soundBtn);
        if (ui::button(sndBtn, settings_.musicEnabled ? "Som" : "Mudo", uiFree,
                       settings_.musicEnabled ? ui::ButtonStyle::Secondary : ui::ButtonStyle::Ghost, 15.5f) && uiFree) {
            settings_.musicEnabled = !settings_.musicEnabled;
            editing_.musicEnabled = settings_.musicEnabled;
            audio_.setMusicEnabled(settings_.musicEnabled);
            saveSettings(dataDir_ / "config.json", settings_);
            toast(settings_.musicEnabled ? "Música ativada" : "Música silenciada", false);
        }

        // Big high-contrast Phase pill
        {
            const Rectangle pr = toRl(vp.phaseStepper);
            const bool fight = game_->phase() == Phase::Fight;
            const bool over = game_->phase() == Phase::Over;
            const ui::Plank kind = over ? ui::Plank::Dark : (fight ? ui::Plank::Berry : ui::Plank::Gold);
            ui::plank(pr, kind, 11.0f);
            ui::signLabel(over ? "FIM DE JOGO" : (fight ? "FASE DE LUTA" : "PRINCIPAL"), pr, 19.0f, kind, true);
        }

        // Lupa / Inspect toggle (tap any card/building/landscape to open Giant Card Reader)
        {
            const Rectangle ib = toRl(vp.inspectBtn);
            const char* lbl = mobileInspectMode_ ? "Toque carta!" : "Lupa: Ler";
            if (ui::button(ib, lbl, uiFree && !mobileLogOpen_, mobileInspectMode_ ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 18.5f, mobileInspectMode_)) {
                mobileInspectMode_ = !mobileInspectMode_;
                if (mobileInspectMode_) toast("Toque em qualquer carta da mesa ou da mão para ler", false);
            }
        }

        if (screen_ == Screen::Playing || screen_ == Screen::Over) {
            const bool active = myTurn && screen_ == Screen::Playing && !mobileLogOpen_ && !mobileChatOpen_;
            const PendingChoice* ch = game_->pendingChoice();
            const bool pending = ch != nullptr;
            const bool main = game_->phase() == Phase::Main;
            const bool fight = game_->phase() == Phase::Fight;
            const bool canDecline = (!online() || !online_.awaiting()) && screen_ == Screen::Playing && overlay_ == Overlay::None && !mobileLogOpen_ && !mobileChatOpen_ &&
                                    myChoice() && ch->kind != PendingChoice::Kind::Discard && ch->kind != PendingChoice::Kind::Pick;
            const bool revealChoice = canDecline && (ch->kind == PendingChoice::Kind::RevealTop || ch->kind == PendingChoice::Kind::PlayRevealed);
            const Rectangle primaryRect = toRl(vp.primaryBtn);
            const Rectangle drawOneRect = toRl(vp.drawOneBtn);
            const Rectangle drawTwoRect = toRl(vp.drawTwoBtn);

            if (revealChoice) {
                drawRevealChoiceButtons(*ch);
            } else if (canDecline) {
                if (ui::button(primaryRect, "Recusar", true, ui::ButtonStyle::Danger, 24.0f, true)) {
                    const ActionResult r = submit(Command::decline());
                    if (!r.ok) toast(r.message);
                }
            } else {
                const std::string label = pending ? "Aguardando" : (main ? (game_->openingRestricted() ? "Passar turno" : "Ir para luta") : (fight ? "Lutar tudo" : "Fim de jogo"));
                const bool hot = active && !pending && (fight || (main && !hasSomethingToDo()));
                if (ui::button(primaryRect, label, active && !pending, ui::ButtonStyle::Primary, 23.0f, hot) && active) primaryAction();
            }
            if (!revealChoice) {
                const bool canDraw1 = active && main && !pending && !thaw_.active && game_->actionsLeft() >= 1;
                const bool canDraw2 = active && main && !pending && !thaw_.active && game_->actionsLeft() >= 2;
                if (ui::button(drawOneRect, "Comprar 1", canDraw1, ui::ButtonStyle::Secondary, 20.0f) && canDraw1) {
                    const auto r = submit(Command::draw(1));
                    if (!r.ok) toast(r.message);
                }
                if (ui::button(drawTwoRect, "Comprar 2", canDraw2, ui::ButtonStyle::Secondary, 20.0f) && canDraw2) {
                    const auto r = submit(Command::draw(2));
                    if (!r.ok) toast(r.message);
                }
            }
        }

        // Replay reveal button (if any visible reveal exists)
        if (uiFree && !reveals_.active() && !mobileLogOpen_) {
            bool any = false;
            for (const auto& item : reveals_.history()) any = any || item.faceVisibleTo(viewer_);
            if (any && ui::button(toRl(vp.replayBtn), "Rever topo", true, ui::ButtonStyle::Secondary, 18.0f)) {
                reveals_.replayLast(viewer_);
            }
        }

        // Compact contextual tip box filling the lower-mid right rail cleanly above the thumb CTA
        if (screen_ == Screen::Playing && settings_.showHints) {
            const Rectangle tipBox{vp.sideX + 8.0f, 412.0f, vp.sideW - 16.0f, 134.0f};
            ui::plank(tipBox, ui::Plank::Dark, 10.0f, false);
            const std::string tipMsg =
                mobileInspectMode_            ? "Toque em qualquer carta na mesa ou mão para ler."
                : !myTurn                     ? ("Turno de " + game_->player(game_->activePlayer()).name + ". Toque nas cartas dele para ler.")
                : game_->phase() == Phase::Fight ? "Toque nas suas criaturas prontas para atacar ou use Lutar tudo."
                : selected_ >= 0              ? "Toque numa faixa verde para jogar ou em Ler carta."
                : game_->openingRestricted()  ? "Turno 1: jogue suas cartas. Sem luta nem Floop agora."
                                              : "Arraste da mão para uma faixa ou toque para ampliar.";
            ui::wrapped(tipMsg, tipBox.x + 11.0f, tipBox.y + 12.0f, tipBox.width - 22.0f, 15.0f, Color{240, 224, 192, 255}, 6, false);
        }

        // Floating big card popup when reading a top-of-deck reveal or briefly showing opponent's played card
        const RevealQueue::Item* revealNow = reveals_.current();
        const bool readingReveal = revealNow && revealNow->stage == RevealQueue::Stage::Read && screen_ == Screen::Playing;
        if (readingReveal) {
            Rectangle pr = toRl(vp.previewCard);
            if (game_->revealedNeedsLane()) {
                pr = Rectangle{vp.boardX + 10.0f, 80.0f, 236.0f, 344.0f};
            }
            drawRevealReading(pr, *revealNow);
        } else if (reveal_ && revealTimer_ > 0.0f && screen_ == Screen::Playing && overlay_ == Overlay::None && !zoomCard_ && !mobileLogOpen_) {
            const Rectangle popR{vp.boardX + 8.0f, 84.0f, 198.0f, 294.0f};
            ui::plank(grow(popR, 5.0f), ui::Plank::Wood, 12.0f);
            ui::plank(popR, ui::Plank::Dark, 10.0f, false);
            ui::signTextCentered(ui::fitWithEllipsis(revealWho_ + " jogou", popR.width - 14.0f, 16.0f, true),
                                 popR.x + popR.width * 0.5f, popR.y + 4.0f, 16.0f, ui::Plank::Dark, true, p.gold);
            ui::CardView rv;
            rv.card = &*reveal_;
            rv.shadow = false;
            ui::drawCard(*images_, rv, Rectangle{popR.x + 8.0f, popR.y + 28.0f, popR.width - 16.0f, popR.height - 34.0f}, ui::CardStyle::Large);
            if (ui::mouseIn(popR) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) openCardZoom(*reveal_);
        }
        return;
#else
        drawPhaseStepper();
        const Rectangle menuBtn = toRl(layout::vp().menuBtn);
        const bool hoverMenu = ui::mouseIn(menuBtn) && overlay_ == Overlay::None && screen_ == Screen::Playing;
        const Rectangle menuDraw{menuBtn.x, menuBtn.y - 1.4f * menuGearHover_, menuBtn.width, menuBtn.height};
        ui::plank(menuDraw, ui::Plank::Wood, 10.0f);
        if (menuGearHover_ > 0.01f) {
            ui::fillRounded(menuDraw, 10.0f, Fade(WHITE, 0.24f * menuGearHover_), Fade(WHITE, 0.06f * menuGearHover_));
            ui::plankRing(menuDraw, 10.0f, Fade(ui::cabin().gold, 0.55f * menuGearHover_), 1.8f);
        }
        ui::gearIcon(menuDraw.x + menuDraw.width / 2, menuDraw.y + menuDraw.height / 2, 20, hoverMenu ? p.gold : ui::cabin().cream, 28.0f * menuGearHover_);
        if (hoverMenu) {
            ui::tooltip("Menu (Esc)", ui::mouse());
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                openOverlay(Overlay::Pause);
                audio_.play(ui::Sfx::Click);
            }
        }

        const Rectangle pr = toRl(layout::vp().previewCard);
        // the zoom sits in a wooden frame with a warm dark recessed mat
        ui::plank(grow(pr, 5), ui::Plank::Wood, 13.0f);
        ui::fillRounded(grow(pr, 1.5f), 10.0f, Color{38, 27, 20, 255}, Color{56, 40, 30, 255});
        DrawRectangleRoundedLinesEx(grow(pr, 1.0f), 0.06f, 10, 1.2f, Fade(ui::cabin().gold, 0.22f));
        // A top-of-deck reveal at reading size owns this panel until it is resolved: neither the card under the pointer nor
        // a "played" notice may replace it before it was seen.
        const RevealQueue::Item* revealNow = reveals_.current();
        const bool readingReveal = revealNow && revealNow->stage == RevealQueue::Stage::Read && screen_ == Screen::Playing;
        const Card* displayed = readingReveal ? (revealNow->faceVisibleTo(viewer_) ? &revealNow->card : nullptr) : (preview_ ? &*preview_ : nullptr);
        if (fightFreeze_ == 1 && !readingReveal) {
            if (const auto lane = selftestFightLane()) displayed = &*game_->player(viewer_).lanes[us(*lane)].creature;
        }
        const bool showReveal = !readingReveal && !displayed && reveal_ && revealTimer_ > 0 && screen_ == Screen::Playing;
        if (showReveal) {
            displayed = &*reveal_;
            ui::plank(pr, ui::Plank::Dark, 10.0f, false);
            ui::signTextCentered(ui::fitWithEllipsis(revealWho_ + " jogou", pr.width - 14, 14, true),
                                 pr.x + pr.width / 2, pr.y + 4, 14, ui::Plank::Dark, true, p.gold);
        }
        if (readingReveal) {
            drawRevealReading(pr, *revealNow);
        } else if (displayed) {
            ui::CardView v;
            v.card = displayed;
            v.shadow = false;
            if (previewOnBoard_ && !showReveal) {
                v.onBoard = true;
                v.shownAttack = previewAtk_;
                v.shownDefense = previewDef_;
                v.damage = previewDmg_;
                v.attackTokens = previewTokens_;
            }
            const Rectangle card = showReveal ? Rectangle{pr.x + 8, pr.y + 26, pr.width - 16, pr.height - 30}
                                              : Rectangle{pr.x + 2, pr.y + 2, pr.width - 4, pr.height - 4};
            ui::drawCard(*images_, v, card, ui::CardStyle::Large);
        } else {
            ui::cardsIcon(pr.x + pr.width / 2, pr.y + pr.height / 2 - 40, 48, Fade(ui::cabin().cream, 0.55f));
            ui::signTextCentered("Passe o mouse numa carta", pr.x + pr.width / 2, pr.y + pr.height / 2 + 8, 16, ui::Plank::Dark, false);
            ui::signTextCentered("para ver os detalhes", pr.x + pr.width / 2, pr.y + pr.height / 2 + 32, 16, ui::Plank::Dark, false);
        }

        if (screen_ == Screen::Playing || screen_ == Screen::Over) {
            const bool active = myTurn && screen_ == Screen::Playing;
            const PendingChoice* ch = game_->pendingChoice();
            const bool pending = ch != nullptr;
            const bool main = game_->phase() == Phase::Main;
            const bool fight = game_->phase() == Phase::Fight;
            const bool canDecline = (!online() || !online_.awaiting()) && screen_ == Screen::Playing && overlay_ == Overlay::None && myChoice() && ch->kind != PendingChoice::Kind::Discard && ch->kind != PendingChoice::Kind::Pick;
            const bool revealChoice = canDecline && (ch->kind == PendingChoice::Kind::RevealTop || ch->kind == PendingChoice::Kind::PlayRevealed);
            const Rectangle primaryRect = toRl(layout::vp().primaryBtn);
            const Rectangle drawOneRect = toRl(layout::vp().drawOneBtn);
            const Rectangle drawTwoRect = toRl(layout::vp().drawTwoBtn);
            constexpr float primFs = 19.0f, drawFs = 14.0f;
            if (revealChoice) {
                drawRevealChoiceButtons(*ch);
            } else if (canDecline) {
                if (ui::button(primaryRect, "Recusar", true, ui::ButtonStyle::Danger, primFs, true)) {
                    const ActionResult r = submit(Command::decline());
                    if (!r.ok) toast(r.message);
                }
            } else {
                const std::string label = pending ? "Aguardando escolha" : (main ? (game_->openingRestricted() ? "Passar o turno" : "Ir para a luta") : (fight ? "Lutar com as restantes" : "Fim de jogo"));
                const bool hot = active && !pending && (fight || (main && !hasSomethingToDo()));
                if (ui::button(primaryRect, label, active && !pending, ui::ButtonStyle::Primary, primFs, hot) && active) primaryAction();
            }
            if (!revealChoice) {
                const bool canDraw1 = active && main && !pending && !thaw_.active && game_->actionsLeft() >= 1;
                const bool canDraw2 = active && main && !pending && !thaw_.active && game_->actionsLeft() >= 2;
                if (ui::button(drawOneRect, "Comprar 1", canDraw1, ui::ButtonStyle::Secondary, drawFs) && canDraw1) {
                    const auto r = submit(Command::draw(1));
                    if (!r.ok) toast(r.message);
                }
                if (ui::button(drawTwoRect, "Comprar 2", canDraw2, ui::ButtonStyle::Secondary, drawFs) && canDraw2) {
                    const auto r = submit(Command::draw(2));
                    if (!r.ok) toast(r.message);
                }
                if (overlay_ == Overlay::None) {
                    if (active && main && !pending && (ui::mouseIn(drawOneRect) || ui::mouseIn(drawTwoRect)) && game_->actionsLeft() == 0) ui::tooltip("Sem Ações restantes neste turno.", ui::mouse());
                    if (ui::mouseIn(drawOneRect) && canDraw1) ui::tooltip("Gasta 1 Ação para comprar 1 carta.", ui::mouse());
                    if (ui::mouseIn(drawTwoRect) && canDraw2) ui::tooltip("Gasta 2 Ações para comprar 2 cartas.", ui::mouse());
                }
            }
        }

        const Rectangle lr = toRl(layout::vp().logArea);
        ui::panel(Rectangle{lr.x - 6, lr.y - 4, lr.width + 12, lr.height + 8}, p.panel, 0.04f, false);
        ui::fillRounded(Rectangle{lr.x - 3, lr.y - 1, lr.width + 6, lr.height + 2}, 7.0f, Color{42, 29, 21, 225}, Color{58, 40, 29, 225});
        if (drawFightPreview(lr)) return;
        if (displayed && ui::originalCards()) {
            drawCardExplanation(*displayed, lr);
            return;
        }
        constexpr float logFs = 12.5f, logStep = 15.5f;
        if (wrappedFor_ != log_.size()) {
            wrappedLog_.clear();
            const std::size_t from = log_.size() > 40 ? log_.size() - 40 : 0;
            for (std::size_t i = from; i < log_.size(); ++i) {
                const bool header = log_[i].rfind("---", 0) == 0;
                std::string line = log_[i];
                if (header) {
                    line.erase(0, line.find_first_not_of("- "));
                    while (!line.empty() && (line.back() == '-' || line.back() == ' ')) line.pop_back();
                }
                for (auto& l : ui::wrap(line, lr.width - 6, logFs, header)) wrappedLog_.push_back((header ? "#" : "") + l);
            }
            wrappedFor_ = log_.size();
        }
        const int maxLines = static_cast<int>(lr.height / logStep);
        const int total = static_cast<int>(wrappedLog_.size());
        float y = lr.y + 1;
        for (int i = std::max(0, total - maxLines); i < total; ++i) {
            std::string line = wrappedLog_[static_cast<std::size_t>(i)];
            const bool header = !line.empty() && line[0] == '#';
            if (header) line.erase(0, 1);
            const float alpha = 0.55f + 0.45f * static_cast<float>(i - std::max(0, total - maxLines) + 1) / static_cast<float>(std::min(total, maxLines));
            ui::text(line, lr.x, y, logFs, header ? p.gold : Fade(p.muted, alpha), header);
            y += logStep;
        }
#endif
    }

    // Portuguese explanation of a card (the board shows the original English scans).
    void drawCardExplanation(const Card& c, Rectangle r) {
        const auto& p = ui::pal();
        float y = r.y + 2;
        y += ui::wrapped(c.displayName(), r.x, y, r.width, 16, p.gold, 2, true) + 4;
        std::string kind = c.type == CardType::Hero ? std::string("Herói") : std::string(ptName(c.type)) + "  •  " + ptName(c.landscape);
        if (c.type != CardType::Hero) kind += "  •  custo " + std::to_string(c.cost.value_or(0));
        ui::text(ui::fitWithEllipsis(kind, r.width, 12.5f, true), r.x, y, 12.5f, p.text, true);
        y += 19;
        if (c.type == CardType::Creature) {
            ui::text("ATQ " + std::to_string(c.attack.value_or(0)) + "   •   DEF " + std::to_string(c.defense.value_or(0)), r.x, y, 12.5f, p.muted, true);
            y += 19;
        }
        DrawLineEx(Vector2{r.x, y}, Vector2{r.x + r.width, y}, 1.2f, Fade(p.line, 0.45f));
        y += 6;
        const std::string body = c.displayAbility().empty() ? std::string("Sem habilidade: só ATQ e DEF.") : c.displayAbility();
        const int lines = std::max(1, static_cast<int>((r.y + r.height - y - 18) / 17.0f));
        y += ui::wrapped(body, r.x, y, r.width, 13.5f, p.text, lines) + 4;
        if (c.abilityStatus == AbilityStatus::Unsupported) ui::text("Texto ainda não executado pelo jogo", r.x, r.y + r.height - 16, 12, p.warning, true);
    }

    std::string hintText() const {
        if (!game_) return "";
        if (screen_ != Screen::Playing) return "";
        if (myChoice()) {
            const PendingChoice* c = game_->pendingChoice();
            if (c->kind == PendingChoice::Kind::FreezeOwnOrDecline) return "Clique numa faixa sua (contorno azul) para congelar o terreno, ou em Recusar.";
            if (c->kind == PendingChoice::Kind::DiscardOrDecline) return "Clique numa carta da mão para descartar, ou em Recusar.";
            if (c->kind == PendingChoice::Kind::Pick) return c->optional ? "Escolha uma das opções na janela, ou recuse." : "Escolha uma das opções na janela.";
            if (c->kind == PendingChoice::Kind::RevealTop) return "Revele a carta do topo do baralho ou recuse (botões ao lado).";
            if (c->kind == PendingChoice::Kind::PlayRevealed)
                return game_->revealedNeedsLane() ? "Clique numa faixa marcada em verde para jogar a carta revelada de graça, ou em Recusar."
                                                  : "Escolha o alvo destacado para jogar a carta revelada de graça, ou recuse.";
            return "Clique numa carta da sua mão para descartar.";
        }
        if (game_->pendingChoice()) return game_->player(game_->pendingChoice()->player).name + " está escolhendo...";
        if (online() && !game_->started()) return "Aguardando todos confirmarem a mão inicial...";
        if (!game_->alive(viewer_)) return "Você foi eliminado. A partida continua.";
        if (online() && online_.awaiting() > 0) return "Enviando a jogada para o host...";
        if (multiBoard() && hoveredTableLane(tablePointer())) return "Segure Shift para ampliar as duas faixas deste confronto.";
        if (!humanTurn()) return "Turno de " + game_->player(game_->activePlayer()).name + (vsBot() && botThinker_.thinking() ? " (pensando...)" : "...");
        if (thaw_.active) return "Clique nas cartas da mão que vai descartar para descongelar. Botão direito cancela.";
        if (target_.active && multiBoard()) return "Escolha um alvo destacado na mesa. Botão direito cancela.";
        if (target_.active) return "Clique num alvo destacado (verde = seu, vermelho = do oponente). Botão direito cancela.";
        if (game_->phase() == Phase::Fight) return "Passe o mouse nas suas criaturas para ver a prévia e clique para lutar, na ordem que quiser.";
        if (selected_ >= 0) return "Solte ou clique numa faixa marcada para jogar. Botão direito cancela.";
        if (game_->openingRestricted()) return "Turno de abertura: jogue suas cartas. Não há luta nem Floop neste turno.";
        return "Arraste uma carta da mão até uma faixa. Contorno azul = habilidade. Espaço vai para a luta.";
    }

    void drawBanners() {
        const auto& p = ui::pal();
        const auto& hud = ui::cabin();
        const float cx = layout::vp().tableCenterX;

        const Rectangle hb = toRl(layout::vp().hintBar);
        const bool chatRow = (online() || scene_ == "desktop_online") && screen_ == Screen::Playing;
        const float toastLife = static_cast<float>(toastUntil_ - GetTime());
#ifdef CW_MOBILE_LAYOUT
        if (!toast_.empty() && toastLife > 0) {
            const float a = std::min(1.0f, toastLife * 3.0f);
            const float w = std::min(hb.width - 20.0f, ui::textWidth(toast_, 18.5f, true) + 38.0f);
            const Rectangle notice{cx - w / 2, hb.y + 2.0f, w, 40.0f};
            const bool good = toastColor_.g > 200;
            ui::plank(notice, good ? ui::Plank::Moss : ui::Plank::Berry, 10.0f, false);
            ui::signLabel(ui::fitWithEllipsis(toast_, w - 24.0f, 18.5f, true), notice, 18.5f, good ? ui::Plank::Moss : ui::Plank::Berry);
            if (a < 1.0f) ui::fillRounded(notice, 10.0f, Fade(hud.cream, 1.0f - a), Fade(hud.cream, 1.0f - a));
        }
        // Online Ping + Quick Chat live cleanly inside the Left Rail (vp.onlinePill) so they NEVER overlap hand cards or lanes!
        if (chatRow) {
            const Rectangle op = toRl(layout::vp().onlinePill);
            ui::plank(op, ui::Plank::Paper, 8.0f, false);
            const int ping = online() ? online_.pingMs() : 24;
            const Color pc = ping < 0 ? hud.paperMuted : (ping < 120 ? Color{44, 134, 72, 255} : (ping < 300 ? Color{192, 112, 20, 255} : Color{192, 52, 52, 255}));
            const float ocy = op.y + op.height * 0.5f;
            DrawCircle(static_cast<int>(op.x + 15.0f), static_cast<int>(ocy), 6.2f, hud.ink);
            DrawCircle(static_cast<int>(op.x + 15.0f), static_cast<int>(ocy), 4.6f, pc);
            ui::text(ping < 0 ? "online" : std::to_string(ping) + " ms", op.x + 26.0f, ocy - 9.0f, 16.0f, pc, true);
            const Rectangle chatBtn{op.x + op.width - 82.0f, op.y + 4.0f, 76.0f, op.height - 8.0f};
            if (ui::button(chatBtn, "Chat", !zoomCard_ && overlay_ == Overlay::None,
                           mobileChatOpen_ ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary, 16.0f)) {
                mobileChatOpen_ = !mobileChatOpen_;
                if (mobileChatOpen_) mobileLogOpen_ = false;
            }
        }
#else
        const float hintWidth = chatRow ? hb.width - 420 : hb.width - 28;
        const float hintX = chatRow ? hb.x + 90 + hintWidth / 2 : cx;
        if (chatRow) ui::plank(hb, ui::Plank::Paper, 9.0f);
        if (!toast_.empty() && toastLife > 0) {
            const float a = std::min(1.0f, toastLife * 3.0f);
            const float w = std::min(hintWidth, ui::textWidth(toast_, 13.5f, true) + 28);
            const Rectangle notice{hintX - w / 2, hb.y + 1, w, hb.height - 2};
            const bool good = toastColor_.g > 200;
            ui::plank(notice, good ? ui::Plank::Moss : ui::Plank::Berry, 9.0f, false);
            ui::signLabel(ui::fitWithEllipsis(toast_, w - 20, 13.5f, true), notice, 13.5f, good ? ui::Plank::Moss : ui::Plank::Berry);
            if (a < 1.0f) ui::fillRounded(notice, 9.0f, Fade(hud.cream, 1.0f - a), Fade(hud.cream, 1.0f - a));
            if (overlay_ == Overlay::None && ui::mouseIn(notice)) ui::tooltip(toast_, ui::mouse());
        }
        if (chatRow) {
            // connection quality
            const int ping = online() ? online_.pingMs() : 24;
            const Color pc = ping < 0 ? hud.paperMuted : (ping < 120 ? Color{44, 134, 72, 255} : (ping < 300 ? Color{192, 112, 20, 255} : Color{192, 52, 52, 255}));
            const float hcy = hb.y + hb.height * 0.5f;
            DrawCircle(static_cast<int>(hb.x + 14), static_cast<int>(hcy), 6.0f, hud.ink);
            DrawCircle(static_cast<int>(hb.x + 14), static_cast<int>(hcy), 4.4f, pc);
            ui::text(ping < 0 ? "online" : std::to_string(ping) + " ms", hb.x + 24, hb.y + 4.5f, 13, pc, true);
            // quick messages
            float bx = hb.x + hb.width - 4;
            for (int i = static_cast<int>(chatPhrases().size()) - 1; i >= 0; --i) {
                const std::string label = chatPhrases()[us(i)];
                const float w = ui::textWidth(label, 12.5f, true) + 18;
                bx -= w + 6;
                if (ui::button({bx, hb.y + 1, w, hb.height - 2}, label, online_.connected(), ui::ButtonStyle::Ghost, 12.5f)) {
                    online_.sendChat(i);
                    showChat(viewer_, i);
                }
            }
        }
#endif
        // chat bubbles next to each player's bar
        for (int s = 0; game_ && s < game_->playerCount(); ++s) {
            if (chatTimer_[us(s)] <= 0) continue;
            const Rectangle bar = playerArea(s);
            const float a = std::min(1.0f, chatTimer_[us(s)] * 2.0f);
            const std::string& t = chatText_[us(s)];
            const float w = ui::textWidth(t, 16, true) + 30;
#ifdef CW_MOBILE_LAYOUT
            const Rectangle r{layout::vp().playX + 12.0f, std::clamp(bar.y + 14.0f, 12.0f, 670.0f), w, 34.0f};
#else
            const Rectangle r{bar.x + (multiBoard() && !isMine(s) ? 10 : 150), isMine(s) ? bar.y - 44 : bar.y + bar.height + 12, w, 32};
#endif
            ui::speechBubble(r, r.x + 30, isMine(s), a);
            ui::textCentered(t, r.x + r.width / 2, r.y + (r.height - 16 * 1.2f) / 2 - 0.5f, 16, Fade(hud.paperInk, a), true);
        }
#ifdef CW_MOBILE_LAYOUT
        const Rectangle topBanner{layout::vp().boardX + 16.0f, 14.0f, layout::vp().boardW - 32.0f, 60.0f};
#else
        const Rectangle topBanner = multiBoard() ? Rectangle{202.0f, 10.0f, 778.0f, 50.0f} : Rectangle{195.0f, 10.0f, 709.0f, 50.0f};
#endif
        const float topCx = topBanner.x + topBanner.width * 0.5f;
        if (const PendingChoice* c = game_->pendingChoice(); c && screen_ == Screen::Playing) {
            if (myChoice()) {
                ui::plank(topBanner, ui::Plank::Dark, 10.0f);
                std::string line = c->prompt.empty() ? std::string("Faça a sua escolha") : c->prompt;
                line = game_->player(c->player).name + " · " + line;
                if (c->kind == PendingChoice::Kind::Discard && c->count > 1) line += "  (faltam " + std::to_string(c->count) + ")";
                const bool revealKind = c->kind == PendingChoice::Kind::RevealTop || c->kind == PendingChoice::Kind::PlayRevealed;
#ifdef CW_MOBILE_LAYOUT
                const float titleSize = 20.5f, subSize = 16.5f;
#else
                const float titleSize = multiBoard() ? 15.0f : 16.5f, subSize = 13.5f;
#endif
                ui::signTextCentered(ui::fitWithEllipsis(line, topBanner.width - 24, titleSize, true), topCx, topBanner.y + 4, titleSize, ui::Plank::Dark, true,
                                     c->kind == PendingChoice::Kind::FreezeOwnOrDecline ? kIce : (revealKind ? p.gold : Color{255, 142, 128, 255}));
                if (overlay_ == Overlay::None && ui::mouseIn(topBanner)) ui::tooltip(line, ui::mouse());
                std::string how = c->kind == PendingChoice::Kind::FreezeOwnOrDecline ? "Toque numa faixa sua com contorno azul"
                                  : c->kind == PendingChoice::Kind::RevealTop       ? "Use Revelar ou Recusar no painel ao lado"
                                  : c->kind == PendingChoice::Kind::PlayRevealed    ? (game_->revealedNeedsLane() ? "Toque numa faixa marcada em verde" : "Escolha o alvo destacado")
                                                                                    : "Toque numa carta da sua mão";
                if (c->onlyType) how += std::string(" (só ") + ptName(*c->onlyType) + ")";
                if (c->kind != PendingChoice::Kind::Discard && !revealKind) how += "  •  ou use Recusar ao lado";
                ui::signTextCentered(ui::fitWithEllipsis(how, topBanner.width - 24, subSize, false), topCx, topBanner.y + (topBanner.height * 0.54f), subSize, ui::Plank::Dark, false);
            } else {
                const Rectangle box{topBanner.x, topBanner.y, topBanner.width, 40.0f};
                ui::plank(box, ui::Plank::Dark, 10.0f);
                const std::string message = game_->player(c->player).name + " está fazendo uma escolha...";
                ui::signLabel(ui::fitWithEllipsis(message, box.width - 24, 18.0f, true), box, 18.0f, ui::Plank::Dark, true, p.gold);
            }
        }
        if (thaw_.active) {
            const std::string message = "Descongelar faixa " + std::to_string(thaw_.lane + 1) + " · Descarte (" +
                std::to_string(thaw_.picked.size()) + "/" + std::to_string(thaw_.cost) + ")";
            const Rectangle box{topBanner.x, topBanner.y, topBanner.width, 42.0f};
            ui::plank(box, ui::Plank::Dark, 10.0f);
            ui::signLabel(ui::fitWithEllipsis(message, box.width - 24, 18.5f, true), box, 18.5f, ui::Plank::Dark, true, kIce);
        }
        if (target_.active) {
            const bool hasPlayerTarget = std::any_of(target_.legal.begin(), target_.legal.end(), [](const Target& t) { return t.isPlayer; });
#ifdef CW_MOBILE_LAYOUT
            const std::string line = targetPrompt();
            const float lineFs = 19.0f;
#else
            const std::string line = targetPrompt() + "  •  botão direito cancela";
            const float lineFs = 15.5f;
#endif
            if (hasPlayerTarget) {
                // Keep every player card completely visible & clickable when a spell/ability can target a player
                const float w = std::min(hb.width - 12.0f, ui::textWidth(line, lineFs, true) + 40.0f);
                const Rectangle box{cx - w * 0.5f, hb.y, w, 40.0f};
                ui::plank(box, ui::Plank::Dark, 10.0f);
                ui::signLabel(ui::fitWithEllipsis(line, box.width - 20, lineFs, true), box, lineFs, ui::Plank::Dark, true, p.gold);
            } else {
                const Rectangle box{topBanner.x, topBanner.y, topBanner.width, 42.0f};
                ui::plank(box, ui::Plank::Dark, 10.0f);
                ui::signLabel(ui::fitWithEllipsis(line, box.width - 24, lineFs, true), box, lineFs, ui::Plank::Dark, true, p.gold);
            }
        }
    }

    struct SkinScope {
        ui::Skin prev;
        explicit SkinScope(ui::Skin s) : prev(ui::skin()) { ui::setSkin(s); }
        ~SkinScope() { ui::setSkin(prev); }
        SkinScope(const SkinScope&) = delete;
        SkinScope& operator=(const SkinScope&) = delete;
    };

    void drawModalBackdrop(float alphaScale = 1.0f) {
        const Rectangle v = visibleArea();
        DrawRectangle(static_cast<int>(v.x) - 4, static_cast<int>(v.y) - 4, static_cast<int>(v.width) + 8, static_cast<int>(v.height) + 8,
                      Fade(Color{14, 9, 24, 255}, 0.68f * alphaScale));
    }

#ifdef CW_MOBILE_LAYOUT
    void drawMobileChatPopover() {
        const auto& p = ui::pal();
        const auto& vp = layout::vp();
        SkinScope menuSkin(ui::Skin::Menu);
        const auto& phrases = chatPhrases();
        const float boxW = 300.0f;
        const float rowH = 52.0f;
        const float boxH = 68.0f + static_cast<float>(phrases.size()) * (rowH + 8.0f);
        const Rectangle box{vp.playX + 12.0f, std::clamp(vp.onlinePill.y - boxH * 0.45f, 16.0f, 704.0f - boxH), boxW, boxH};
        cartoonPanel(box, p.gold);
        ui::text("Chat rápido", box.x + 18.0f, box.y + 14.0f, 22.0f, p.gold, true);
        if (ui::button({box.x + box.width - 96.0f, box.y + 10.0f, 82.0f, 36.0f}, "Fechar", true, ui::ButtonStyle::Secondary, 16.0f) || backPressed() ||
            (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box) && !ui::mouseIn(toRl(vp.onlinePill)))) {
            mobileChatOpen_ = false;
            return;
        }
        float y = box.y + 56.0f;
        for (int i = 0; i < static_cast<int>(phrases.size()); ++i) {
            if (ui::button({box.x + 14.0f, y, box.width - 28.0f, rowH}, phrases[us(i)], online_.connected(), ui::ButtonStyle::Secondary, 19.0f)) {
                online_.sendChat(i);
                showChat(viewer_, i);
                mobileChatOpen_ = false;
                return;
            }
            y += rowH + 8.0f;
        }
    }

    void drawMobileLogDrawer() {
        const auto& p = ui::pal();
        drawModalBackdrop(0.55f);
        SkinScope menuSkin(ui::Skin::Menu);
        const Rectangle box = toRl(layout::vp().logArea);
        cartoonPanel(box, p.gold);
        ui::text("Histórico da Partida", box.x + 22.0f, box.y + 18.0f, 25.0f, p.gold, true);
        if (ui::button({box.x + box.width - 122.0f, box.y + 12.0f, 104.0f, 40.0f}, "Fechar", true, ui::ButtonStyle::Secondary, 18.0f) || backPressed() ||
            (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box) && ui::mouse().x < layout::vp().sideX)) {
            mobileLogOpen_ = false;
            return;
        }
        const Rectangle clip{box.x + 16.0f, box.y + 64.0f, box.width - 32.0f, box.height - 80.0f};
        ui::fillRounded(clip, 10.0f, Fade(BLACK, 0.28f), Fade(BLACK, 0.22f));
        constexpr float logFs = 19.5f, logStep = 24.5f;
        std::vector<std::pair<bool, std::string>> lines;
        const std::size_t from = log_.size() > 50 ? log_.size() - 50 : 0;
        for (std::size_t i = from; i < log_.size(); ++i) {
            const bool header = log_[i].rfind("---", 0) == 0;
            std::string s = log_[i];
            if (header) {
                s.erase(0, s.find_first_not_of("- "));
                while (!s.empty() && (s.back() == '-' || s.back() == ' ')) s.pop_back();
            }
            for (auto& l : ui::wrap(s, clip.width - 24.0f, logFs, header)) lines.emplace_back(header, std::move(l));
        }
        const float totalH = static_cast<float>(lines.size()) * logStep + 16.0f;
        const float maxScroll = std::max(0.0f, totalH - clip.height);
        mobileLogScroll_ = std::clamp(mobileLogScroll_ + touchScrollDelta(clip), 0.0f, maxScroll);
        ui::beginClip(clip);
        float y = clip.y + clip.height - 10.0f - static_cast<float>(lines.size()) * logStep + mobileLogScroll_;
        if (totalH < clip.height) y = clip.y + 10.0f;
        for (const auto& [hdr, ln] : lines) {
            if (y + logStep >= clip.y && y <= clip.y + clip.height) {
                ui::text(ln, clip.x + 12.0f, y, logFs, hdr ? p.gold : p.text, hdr);
            }
            y += logStep;
        }
        ui::endClip();
    }

    void drawCardZoomModal() {
        if (!zoomCard_) return;
        const auto& p = ui::pal();
        drawModalBackdrop(1.0f);
        SkinScope menuSkin(ui::Skin::Menu);

        const auto& vp = layout::vp();
        const float boxW = std::min(vp.safeW - 36.0f, 1140.0f);
        const float boxH = 648.0f;
        const Rectangle box{vp.safeL + (vp.safeW - boxW) * 0.5f, (ui::kVirtualH - boxH) * 0.5f, boxW, boxH};
        cartoonPanel(box, p.gold);

        const float cardH = box.height - 48.0f;
        const float cardW = cardH * (5.0f / 7.0f);
        const Rectangle cr{box.x + 24.0f, box.y + 24.0f, cardW, cardH};
        ui::CardView lv;
        lv.card = &*zoomCard_;
        lv.shadow = true;
        lv.showFallbackTitle = true;
        if (zoomOnBoard_) {
            lv.onBoard = true;
            lv.shownAttack = zoomAtk_;
            lv.shownDefense = zoomDef_;
            lv.damage = zoomDmg_;
            lv.attackTokens = zoomTokens_;
        }
        ui::drawCard(*images_, lv, cr, ui::CardStyle::Large);

        const float tx = cr.x + cr.width + 28.0f;
        const float tw = box.x + box.width - tx - 26.0f;
        float y = box.y + 28.0f;
        y += ui::wrapped(zoomCard_->displayName(), tx, y, tw, 34.0f, p.gold, 2, true) + 10.0f;
        std::string meta = zoomCard_->type == CardType::Hero ? std::string("Herói")
                         : (std::string(ptName(zoomCard_->type)) + "  •  " + ptName(zoomCard_->landscape) + "  •  Custo " + std::to_string(zoomCard_->cost.value_or(0)));
        y += ui::wrapped(meta, tx, y, tw, 22.0f, p.text, 2, true) + 8.0f;
        if (zoomCard_->type == CardType::Creature) {
            const int atk = (zoomOnBoard_ && zoomAtk_ >= 0) ? zoomAtk_ : zoomCard_->attack.value_or(0);
            const int def = (zoomOnBoard_ && zoomDef_ >= 0) ? zoomDef_ : zoomCard_->defense.value_or(0);
            std::string stats = "ATQ " + std::to_string(atk) + "   •   DEF " + std::to_string(def);
            if (zoomOnBoard_ && zoomDmg_ > 0) stats += "   (Vida " + std::to_string(std::max(0, def - zoomDmg_)) + ")";
            ui::text(stats, tx, y, 24.0f, p.teal, true);
            y += 34.0f;
        }
        DrawLineEx(Vector2{tx, y + 2.0f}, Vector2{tx + tw, y + 2.0f}, 1.8f, Fade(p.line, 0.55f));
        y += 16.0f;
        const std::string body = zoomCard_->displayAbility().empty() ? std::string("Sem habilidade: apenas ATQ e DEF.") : zoomCard_->displayAbility();
        ui::wrapped(body, tx, y, tw, 24.0f, p.text, 12, false);

        const Rectangle closeBtn{box.x + box.width - 234.0f, box.y + box.height - 78.0f, 208.0f, 58.0f};
        if (ui::button(closeBtn, "Fechar", true, ui::ButtonStyle::Primary, 24.0f) || backPressed() ||
            (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box))) {
            zoomCard_.reset();
            audio_.play(ui::Sfx::Click);
        }
    }
#endif

    std::string pauseMatchSummary() const {
        if (!game_) return "";
        std::string out = std::string(formatName(game_->format())) + "  •  Turno " + std::to_string(game_->turnNumber());
        if (game_->playerCount() == 2) {
            out += "  •  " + game_->player(0).name + " " + std::to_string(game_->player(0).hp) + " × " +
                   std::to_string(game_->player(1).hp) + " " + game_->player(1).name;
        } else if (game_->format() == MatchFormat::Doubles) {
            out += "  •  Duplas " + std::to_string(game_->player(0).hp) + " × " + std::to_string(game_->player(1).hp) + " PV";
        }
        return out;
    }

    void drawOverlay() {
        if (overlay_ == Overlay::None) {
            overlayOpenedThisFrame_ = false;
            if (pauseAudioDirty_) {
                pauseAudioDirty_ = false;
                if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
            }
            return;
        }
        const bool allowBackdropClose = !overlayOpenedThisFrame_;
        overlayOpenedThisFrame_ = false;
        const auto& p = ui::pal();
        const float ease = ui::easeOutCubic(overlayAnim_);
        drawModalBackdrop(ease);
        SkinScope menuSkin(ui::Skin::Menu);

        if (overlay_ == Overlay::Pause) {
#ifdef CW_MOBILE_LAYOUT
            const auto& vp = layout::vp();
            const float cx = vp.safeL + vp.safeW * 0.5f;
            const Rectangle box{cx - 330.0f, 38.0f, 660.0f, 644.0f};
            cartoonPanel(box, Color{92, 188, 120, 255});
            drawRibbon(cx, box.y + 4.0f, "Menu da Partida", Color{92, 188, 120, 255}, 25);

            const std::string summary = pauseMatchSummary();
            if (!summary.empty()) {
                const Rectangle pill{box.x + 28, box.y + 38, box.width - 56, 36};
                ui::fillRounded(pill, 9.0f, Color{28, 19, 42, 235}, Color{36, 25, 52, 235});
                DrawRectangleRoundedLinesEx(pill, 0.55f, 8, 1.0f, Fade(p.gold, 0.25f));
                ui::textCentered(ui::fitWithEllipsis(summary, pill.width - 16, 18.0f, true), cx, pill.y + 7.0f, 18.0f, p.gold, true);
            }

            const Rectangle audioCard{box.x + 28, box.y + 84, box.width - 56, 174};
            ui::fillRounded(audioCard, 12.0f, Color{28, 19, 42, 235}, Color{36, 25, 54, 240});
            DrawRectangleRoundedLinesEx(audioCard, 0.16f, 10, 1.2f, Fade(p.line, 0.45f));
            bool toggleChanged = false;
            bool sliderChanged = false;
            if (ui::toggle({audioCard.x + 8, audioCard.y + 8, audioCard.width - 16, 50}, "Música de fundo", settings_.musicEnabled)) toggleChanged = true;
            if (ui::toggle({audioCard.x + 8, audioCard.y + 62, audioCard.width - 16, 50}, "Efeitos sonoros", settings_.soundEffects)) toggleChanged = true;
            if (ui::slider({audioCard.x + 8, audioCard.y + 116, audioCard.width - 16, 50}, "Volume geral", settings_.masterVolume)) sliderChanged = true;
            if (toggleChanged || sliderChanged) {
                applyAudioSettings();
                pauseAudioDirty_ = true;
            }
            if (pauseAudioDirty_ && (toggleChanged || !IsMouseButtonDown(MOUSE_BUTTON_LEFT))) {
                pauseAudioDirty_ = false;
                if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
            }

            const float x = box.x + 28, w = box.width - 56;
            const float halfW = (w - 14.0f) * 0.5f;
            if (ui::button({x, box.y + 274, w, 62}, "Continuar partida", true, ui::ButtonStyle::Primary, 25, true)) overlay_ = Overlay::None;
            if (ui::button({x, box.y + 348, halfW, 56}, "Configurações", true, ui::ButtonStyle::Secondary, 21)) openSettings(Screen::Playing);
            if (ui::button({x + halfW + 14.0f, box.y + 348, halfW, 56}, "Como jogar", true, ui::ButtonStyle::Secondary, 21)) {
                rulesReturn_ = Screen::Playing;
                scrollY_ = 0;
                overlay_ = Overlay::None;
                screen_ = Screen::Rules;
            }
            DrawLineEx(Vector2{x + 8, box.y + 422}, Vector2{x + w - 8, box.y + 422}, 1.4f, Fade(p.line, 0.42f));
            if (ui::button({x, box.y + 438, w, 58}, "Desistir da partida", true, ui::ButtonStyle::Danger, 23)) openOverlay(Overlay::ConfirmForfeit);
            if (ui::button({x, box.y + 510, w, 54}, "Sair do jogo", true, ui::ButtonStyle::Ghost, 22)) quit_ = true;
            ui::textCentered("Toque fora para continuar", cx, box.y + 586, 17.5f, p.faint);

            if (allowBackdropClose && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box)) {
                overlay_ = Overlay::None;
            }
#else
            const Rectangle box{410, 102, 460, 516};
            const float cx = box.x + box.width * 0.5f;
            cartoonPanel(box, Color{92, 188, 120, 255});
            drawRibbon(cx, box.y + 4.0f, "Menu da Partida", Color{92, 188, 120, 255}, 21);

            const std::string summary = pauseMatchSummary();
            if (!summary.empty()) {
                const Rectangle pill{box.x + 28, box.y + 34, box.width - 56, 28};
                ui::fillRounded(pill, 9.0f, Color{28, 19, 42, 235}, Color{36, 25, 52, 235});
                DrawRectangleRoundedLinesEx(pill, 0.55f, 8, 1.0f, Fade(p.gold, 0.25f));
                ui::textCentered(ui::fitWithEllipsis(summary, pill.width - 16, 13.5f, true), cx, pill.y + 5.5f, 13.5f, p.gold, true);
            }

            // Quick inline audio controls (music, SFX, master volume) — applied immediately without leaving the match
            const Rectangle audioCard{box.x + 28, box.y + 74, box.width - 56, 136};
            ui::fillRounded(audioCard, 12.0f, Color{28, 19, 42, 235}, Color{36, 25, 54, 240});
            DrawRectangleRoundedLinesEx(audioCard, 0.16f, 10, 1.2f, Fade(p.line, 0.45f));
            bool toggleChanged = false;
            bool sliderChanged = false;
            if (ui::toggle({audioCard.x + 8, audioCard.y + 8, audioCard.width - 16, 38}, "Música de fundo", settings_.musicEnabled)) toggleChanged = true;
            if (ui::toggle({audioCard.x + 8, audioCard.y + 48, audioCard.width - 16, 38}, "Efeitos sonoros", settings_.soundEffects)) toggleChanged = true;
            if (ui::slider({audioCard.x + 8, audioCard.y + 88, audioCard.width - 16, 40}, "Volume geral", settings_.masterVolume)) sliderChanged = true;
            if (toggleChanged || sliderChanged) {
                applyAudioSettings();
                pauseAudioDirty_ = true;
            }
            if (pauseAudioDirty_ && (toggleChanged || !IsMouseButtonDown(MOUSE_BUTTON_LEFT))) {
                pauseAudioDirty_ = false;
                if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
            }

            const float x = box.x + 28, w = box.width - 56;
            const float halfW = (w - 12.0f) * 0.5f;
            if (ui::button({x, box.y + 226, w, 50}, "Continuar partida", true, ui::ButtonStyle::Primary, 20, true)) overlay_ = Overlay::None;
            if (ui::button({x, box.y + 288, halfW, 46}, "Configurações", true, ui::ButtonStyle::Secondary, 17)) openSettings(Screen::Playing);
            if (ui::button({x + halfW + 12.0f, box.y + 288, halfW, 46}, "Como jogar", true, ui::ButtonStyle::Secondary, 17)) {
                rulesReturn_ = Screen::Playing;
                scrollY_ = 0;
                overlay_ = Overlay::None;
                screen_ = Screen::Rules;
            }
            DrawLineEx(Vector2{x + 8, box.y + 349}, Vector2{x + w - 8, box.y + 349}, 1.2f, Fade(p.line, 0.42f));
            if (ui::button({x, box.y + 362, w, 46}, "Desistir da partida", true, ui::ButtonStyle::Danger, 18)) openOverlay(Overlay::ConfirmForfeit);
            if (ui::button({x, box.y + 420, w, 42}, "Sair do jogo", true, ui::ButtonStyle::Ghost, 17)) quit_ = true;
            ui::textCentered("Esc ou clique fora para continuar", cx, box.y + 480, 13.0f, p.faint);

            if (allowBackdropClose && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box)) {
                overlay_ = Overlay::None;
            }
#endif
        } else if (overlay_ == Overlay::ConfirmFight) {
#ifdef CW_MOBILE_LAYOUT
            const float cx = layout::vp().safeL + layout::vp().safeW * 0.5f;
            const Rectangle box{cx - 340.0f, 168.0f, 680.0f, 366.0f};
            cartoonPanel(box, p.gold);
            drawRibbon(cx, box.y + 4.0f, game_->openingRestricted() ? "Passar o turno?" : "Ir para a luta?", Color{236, 150, 52, 255}, 25);
            ui::wrapped(game_->openingRestricted() ? "Ainda há jogadas disponíveis. Passar entrega a vez ao próximo jogador." : "Você ainda pode jogar cartas, comprar ou usar habilidades neste turno. Depois da luta não dá para voltar.",
                        box.x + 34, box.y + 62, box.width - 68, 21.5f, p.text, 4);
            bool dontAsk = !settings_.confirmBeforeFight;
            if (ui::toggle(Rectangle{box.x + 24, box.y + 188, box.width - 48, 52}, "Não perguntar de novo", dontAsk)) {
                settings_.confirmBeforeFight = !dontAsk;
                if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
            }
            if (ui::button({box.x + 28, box.y + 272, 298, 62}, "Continuar jogando", true, ui::ButtonStyle::Secondary, 22)) overlay_ = Overlay::None;
            if (ui::button({box.x + 354, box.y + 272, 298, 62}, game_->openingRestricted() ? "Passar o turno" : "Ir para a luta", true, ui::ButtonStyle::Primary, 23, true)) {
                overlay_ = Overlay::None;
                primaryAction(true);
            }
#else
            const Rectangle box{380, 210, 520, 276};
            const float cx = box.x + box.width * 0.5f;
            cartoonPanel(box, p.gold);
            drawRibbon(cx, box.y + 4.0f, game_->openingRestricted() ? "Passar o turno?" : "Ir para a luta?", Color{236, 150, 52, 255}, 20);
            ui::wrapped(game_->openingRestricted() ? "Ainda há jogadas disponíveis. Passar entrega a vez ao próximo jogador." : "Você ainda pode jogar cartas, comprar ou usar habilidades neste turno. Depois da luta não dá para voltar.",
                        box.x + 34, box.y + 58, box.width - 68, 16.5f, p.text, 4);
            bool dontAsk = !settings_.confirmBeforeFight;
            if (ui::toggle(Rectangle{box.x + 24, box.y + 148, box.width - 48, 40}, "Não perguntar de novo", dontAsk)) {
                settings_.confirmBeforeFight = !dontAsk;
                if (!selftest_) saveSettings(dataDir_ / "config.json", settings_);
            }
            if (ui::button({box.x + 28, box.y + 206, 222, 46}, "Continuar jogando", true, ui::ButtonStyle::Secondary, 17)) overlay_ = Overlay::None;
            if (ui::button({box.x + 270, box.y + 206, 222, 46}, game_->openingRestricted() ? "Passar o turno" : "Ir para a luta", true, ui::ButtonStyle::Primary, 18, true)) {
                overlay_ = Overlay::None;
                primaryAction(true);
            }
#endif
        } else if (overlay_ == Overlay::ConfirmSelfHarm) {
#ifdef CW_MOBILE_LAYOUT
            const float cx = layout::vp().safeL + layout::vp().safeW * 0.5f;
            const Rectangle box{cx - 340.0f, 176.0f, 680.0f, 356.0f};
            cartoonPanel(box, p.warning);
            drawRibbon(cx, box.y + 4.0f, "Tem certeza?", Color{230, 128, 48, 255}, 25);
            ui::wrapped(selfHarmText_ + "Quer usar mesmo assim?", box.x + 34, box.y + 66, box.width - 68, 21.5f, p.text, 6);
            if (ui::button({box.x + 28, box.y + 264, 294, 62}, "Cancelar", true, ui::ButtonStyle::Secondary, 22)) {
                overlay_ = Overlay::None;
                pendingCmd_.reset();
                selected_ = -1;
            }
            if (ui::button({box.x + 348, box.y + 264, 304, 62}, "Usar mesmo assim", pendingCmd_.has_value(), ui::ButtonStyle::Danger, 22) && pendingCmd_) {
                overlay_ = Overlay::None;
                const ActionResult r = submit(*pendingCmd_);
                pendingCmd_.reset();
                if (!r.ok) toast(r.message);
                else selected_ = -1;
            }
#else
            const Rectangle box{380, 206, 520, 294};
            const float cx = box.x + box.width * 0.5f;
            cartoonPanel(box, p.warning);
            drawRibbon(cx, box.y + 4.0f, "Tem certeza?", Color{230, 128, 48, 255}, 20);
            ui::wrapped(selfHarmText_ + "Quer usar mesmo assim?", box.x + 32, box.y + 62, box.width - 64, 16.5f, p.text, 6);
            if (ui::button({box.x + 28, box.y + 224, 214, 46}, "Cancelar", true, ui::ButtonStyle::Secondary, 17)) {
                overlay_ = Overlay::None;
                pendingCmd_.reset();
                selected_ = -1;
            }
            if (ui::button({box.x + 260, box.y + 224, 232, 46}, "Usar mesmo assim", pendingCmd_.has_value(), ui::ButtonStyle::Danger, 17) && pendingCmd_) {
                overlay_ = Overlay::None;
                const ActionResult r = submit(*pendingCmd_);
                pendingCmd_.reset();
                if (!r.ok) toast(r.message);
                else selected_ = -1;
            }
#endif
        } else if (overlay_ == Overlay::ConfirmFrozenBuilding) {
#ifdef CW_MOBILE_LAYOUT
            const float cx = layout::vp().safeL + layout::vp().safeW * 0.5f;
            const Rectangle box{cx - 340.0f, 176.0f, 680.0f, 356.0f};
            cartoonPanel(box, kIce);
            drawRibbon(cx, box.y + 4.0f, "Faixa congelada", Color{74, 164, 226, 255}, 25);
            ui::wrapped("O terreno da faixa " + std::to_string(frozenBuildingLane_ + 1) +
                            " está congelado: nenhuma criatura pode ser jogada nela até você descongelar (descartando uma carta). "
                            "Tem certeza de que quer colocar a construção aqui?",
                        box.x + 34, box.y + 66, box.width - 68, 21.0f, p.text, 6);
            const bool valid = game_ && frozenBuildingHand_ >= 0 && frozenBuildingHand_ < static_cast<int>(game_->player(viewer_).hand.size());
            if (ui::button({box.x + 28, box.y + 264, 294, 62}, "Cancelar", true, ui::ButtonStyle::Secondary, 22)) {
                overlay_ = Overlay::None;
                selected_ = -1;
            }
            if (ui::button({box.x + 348, box.y + 264, 304, 62}, "Colocar mesmo assim", valid, ui::ButtonStyle::Primary, 21) && valid) {
                overlay_ = Overlay::None;
                selected_ = frozenBuildingHand_;
                tryPlaySelected(frozenBuildingLane_, true);
            }
#else
            const Rectangle box{380, 210, 520, 282};
            const float cx = box.x + box.width * 0.5f;
            cartoonPanel(box, kIce);
            drawRibbon(cx, box.y + 4.0f, "Faixa congelada", Color{74, 164, 226, 255}, 20);
            ui::wrapped("O terreno da faixa " + std::to_string(frozenBuildingLane_ + 1) +
                            " está congelado: nenhuma criatura pode ser jogada nela até você descongelar (descartando uma carta). "
                            "Tem certeza de que quer colocar a construção aqui?",
                        box.x + 32, box.y + 62, box.width - 64, 16.5f, p.text, 5);
            const bool valid = game_ && frozenBuildingHand_ >= 0 && frozenBuildingHand_ < static_cast<int>(game_->player(viewer_).hand.size());
            if (ui::button({box.x + 28, box.y + 212, 214, 46}, "Cancelar", true, ui::ButtonStyle::Secondary, 17)) {
                overlay_ = Overlay::None;
                selected_ = -1;
            }
            if (ui::button({box.x + 260, box.y + 212, 232, 46}, "Colocar mesmo assim", valid, ui::ButtonStyle::Primary, 17) && valid) {
                overlay_ = Overlay::None;
                selected_ = frozenBuildingHand_;
                tryPlaySelected(frozenBuildingLane_, true);
            }
#endif
        } else if (overlay_ == Overlay::ConfirmForfeit) {
#ifdef CW_MOBILE_LAYOUT
            const float cx = layout::vp().safeL + layout::vp().safeW * 0.5f;
            const Rectangle box{cx - 320.0f, 198.0f, 640.0f, 304.0f};
            cartoonPanel(box, p.danger);
            drawRibbon(cx, box.y + 4.0f, "Desistir da partida?", Color{216, 68, 76, 255}, 25);
            const bool freeForAll = game_->format() == MatchFormat::ThreeWay || game_->format() == MatchFormat::FourWay;
            const char* message = online() && freeForAll && !online_.isHost() ? "Você sairá da mesa e a partida continuará para os demais."
                                : online() && game_->format() == MatchFormat::Doubles ? "Sua desistência elimina a dupla. Você volta ao menu principal."
                                : "A partida atual será encerrada e você volta ao menu principal.";
            ui::wrapped(message, box.x + 34, box.y + 72, box.width - 68, 22.0f, p.text, 4);
            if (ui::button({box.x + 32, box.y + 210, 272, 62}, "Voltar", true, ui::ButtonStyle::Secondary, 23)) openOverlay(Overlay::Pause);
            if (ui::button({box.x + 336, box.y + 210, 272, 62}, "Desistir", true, ui::ButtonStyle::Danger, 24)) {
#else
            const Rectangle box{400, 232, 480, 238};
            const float cx = box.x + box.width * 0.5f;
            cartoonPanel(box, p.danger);
            drawRibbon(cx, box.y + 4.0f, "Desistir da partida?", Color{216, 68, 76, 255}, 20);
            const bool freeForAll = game_->format() == MatchFormat::ThreeWay || game_->format() == MatchFormat::FourWay;
            const char* message = online() && freeForAll && !online_.isHost() ? "Você sairá da mesa e a partida continuará para os demais."
                                : online() && game_->format() == MatchFormat::Doubles ? "Sua desistência elimina a dupla. Você volta ao menu principal."
                                : "A partida atual será encerrada e você volta ao menu principal.";
            ui::wrapped(message, box.x + 34, box.y + 68, box.width - 68, 17, p.text, 3);
            if (ui::button({box.x + 30, box.y + 166, 200, 46}, "Voltar", true, ui::ButtonStyle::Secondary, 17)) openOverlay(Overlay::Pause);
            if (ui::button({box.x + 250, box.y + 166, 200, 46}, "Desistir", true, ui::ButtonStyle::Danger, 18)) {
#endif
                overlay_ = Overlay::None;
                if (online()) {
                    submit(Command::forfeit(viewer_));
                    online_.leave();
                }
                saveAudit();
#ifdef CW_AUTOPILOT
                resetAutopilotState();
#endif
                game_.reset();
                screen_ = Screen::Menu;
            }
        } else if (overlay_ == Overlay::Discard) {
            const Player& pl = game_->player(discardViewSide_);
#ifdef CW_MOBILE_LAYOUT
            const auto& vp = layout::vp();
            const Rectangle box{vp.safeL + 16.0f, 24.0f, vp.safeW - 32.0f, 672.0f};
            const float cw = 172.0f, ch = 240.0f, gap = 16.0f;
            const bool uiLive = !zoomCard_;
#else
            const Rectangle box{90, 58, 1100, 604};
            const float cw = 96, ch = 134, gap = 12;
            const bool uiLive = true;
#endif
            const float cx = box.x + box.width * 0.5f;
            cartoonPanel(box, p.gold);
            drawRibbon(cx, box.y + 4.0f, "Pilha de descarte de " + pl.name + " (" + std::to_string(pl.discard.size()) + ")", Color{168, 110, 226, 255}, 23);
            const int perRow = std::max(1, static_cast<int>((box.width - 56 + gap) / (cw + gap)));
            const Rectangle clipBox{box.x + 14, box.y + 52, box.width - 36, box.height - 134};
            ui::beginClip(clipBox);
            const Card* hover = nullptr;
            for (std::size_t i = 0; i < pl.discard.size(); ++i) {
                const int row = static_cast<int>(i) / perRow, colI = static_cast<int>(i) % perRow;
                const Rectangle r{box.x + 22 + static_cast<float>(colI) * (cw + gap), box.y + 58 + static_cast<float>(row) * (ch + gap) + discardScroll_, cw, ch};
                ui::CardView v;
                v.card = &pl.discard[pl.discard.size() - 1 - i];
                ui::drawCard(*images_, v, r, cw > 150.0f ? ui::CardStyle::Large : ui::CardStyle::Mini);
                if (uiLive && ui::mouseIn(clipBox) && ui::mouseIn(r)) {
                    hover = v.card;
#ifdef CW_MOBILE_LAYOUT
                    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && std::fabs(touchScrollLastY_ - ui::mouse().y) < 10.0f) {
                        openCardZoom(*v.card);
                    }
#endif
                }
            }
            ui::endClip();
            const int rows = (static_cast<int>(pl.discard.size()) + perRow - 1) / perRow;
            const float maxScroll = std::max(0.0f, static_cast<float>(rows) * (ch + gap) - clipBox.height);
            discardScroll_ = std::clamp(discardScroll_ + (uiLive ? (GetMouseWheelMove() * 50.0f + touchScrollDelta(clipBox)) : 0.0f), -maxScroll, 0.0f);
            if (maxScroll > 0.0f) {
                const Rectangle track{box.x + box.width - 18, box.y + 54, 7, clipBox.height};
                ui::fillRounded(track, 3.5f, Fade(Color{20, 12, 32, 255}, 0.7f), Fade(Color{20, 12, 32, 255}, 0.7f));
                const float thumbH = std::max(36.0f, track.height * (clipBox.height / (clipBox.height + maxScroll)));
                const Rectangle thumb{track.x, track.y + (track.height - thumbH) * (-discardScroll_ / maxScroll), track.width, thumbH};
                ui::fillRounded(thumb, 3.5f, Color{255, 214, 102, 255}, Color{226, 158, 46, 255});
            }
            if (pl.discard.empty()) ui::textCentered("A pilha está vazia.", cx, box.y + 260, 24, p.muted);
            if (hover) ui::tooltip(hover->displayName() + ": " + (hover->displayAbility().empty() ? "sem texto" : hover->displayAbility()), ui::mouse());
#ifdef CW_MOBILE_LAYOUT
            if (uiLive && ui::button({cx - 120, box.y + box.height - 72, 240, 56}, "Fechar", true, ui::ButtonStyle::Secondary, 23)) overlay_ = Overlay::None;
            if (uiLive && allowBackdropClose && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box)) overlay_ = Overlay::None;
#else
            if (ui::button({cx - 100, box.y + box.height - 60, 200, 44}, "Fechar", true, ui::ButtonStyle::Secondary, 18)) overlay_ = Overlay::None;
            if (allowBackdropClose && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ui::mouseIn(box)) overlay_ = Overlay::None;
#endif
        }
    }

    std::string winnerNames() const {
        if (!game_->winner()) return {};
        const int winner = *game_->winner();
        std::string names = game_->player(winner).name;
        if (game_->format() == MatchFormat::Doubles) names += " e " + game_->player(winner + 2).name;
        return names;
    }

    void drawOver() {
        const auto& p = ui::pal();
        drawModalBackdrop();
        SkinScope menuSkin(ui::Skin::Menu);
        std::string headline;
        Color color = p.gold;
        if (game_->isDraw()) { headline = "Empate!"; color = p.text; }
        else headline = winnerNames() + (game_->format() == MatchFormat::Doubles ? " venceram!" : " venceu!");
#ifdef CW_MOBILE_LAYOUT
        const float cx = layout::vp().safeL + layout::vp().safeW * 0.5f;
        const float width = std::min(layout::vp().safeW - 60.0f, multiBoard() ? 980.0f : 820.0f);
        const Rectangle box{cx - width * 0.5f, 76.0f, width, 560.0f};
        cartoonPanel(box, p.gold);
        drawRibbon(cx, box.y + 4.0f, "Fim da Partida", Color{236, 150, 52, 255}, 25);
        const float titleSize = multiBoard() ? 44.0f : 56.0f;
        ui::textShadow(ui::fitWithEllipsis(headline, box.width - 64, titleSize, true), cx, box.y + 42, titleSize, color);
        ui::textCentered("A partida terminou no turno " + std::to_string(game_->turnNumber()) + ".", cx, box.y + 114, 22.0f, p.muted);
        if (online()) {
            if (const auto left = online_.forfeitedBy()) ui::textCentered(game_->player(*left).name + " saiu da partida.", cx, box.y + 144, 19.0f, p.warning, true);
        }

        const float tx = box.x + 52, tw = box.width - 104, ty = box.y + 180;
        const float cell = (tw - 270) / static_cast<float>(game_->playerCount());
        std::array<int, kMaxPlayers> hp{};
        for (int side = 0; side < game_->playerCount(); ++side) {
            const auto& player = game_->player(side);
            hp[us(side)] = player.hp;
            const float x = tx + 270 + cell * (static_cast<float>(side) + 0.5f);
            ui::textCentered(ui::fitWithEllipsis(player.name, cell - 8, 20.0f, true), x, ty, 20.0f, game_->won(side) ? p.gold : p.text, true);
        }
        const std::array<std::pair<const char*, std::array<int, kMaxPlayers>>, 4> rows = {{
            {game_->format() == MatchFormat::Doubles ? "PV da dupla no fim" : "Pontos de vida no fim", hp},
            {"Cartas jogadas", stats_.played},
            {"Dano recebido em PV", stats_.damageReceived},
            {"Criaturas perdidas", stats_.lostCreatures},
        }};
        float ry = ty + 34;
        for (const auto& [label, values] : rows) {
            ui::fillRounded(Rectangle{tx - 10, ry - 5, tw + 20, 38}, 7.0f, Fade(Color{255, 224, 150, 255}, 0.10f), Fade(Color{255, 224, 150, 255}, 0.05f));
            ui::text(label, tx, ry + 2, 19.5f, p.text);
            for (int side = 0; side < game_->playerCount(); ++side) {
                const float x = tx + 270 + cell * (static_cast<float>(side) + 0.5f);
                ui::textCentered(std::to_string(values[us(side)]), x, ry + 1, 21.0f, p.text, true);
            }
            ry += 44;
        }
        if (!selftest_) {
            const int seat = online() ? viewer_ : 0;
            const WinRecord dr = playerStats_.forDeck(deckIds_[us(seat)]);
            std::string statLine;
            if (dr.total() > 0) {
                statLine = "Histórico com " + deckNames_[us(seat)] + ": " + std::to_string(dr.wins) + "V · " +
                           std::to_string(dr.losses) + "D" + (dr.draws > 0 ? " · " + std::to_string(dr.draws) + "E" : "") +
                           " (" + std::to_string(dr.winPct()) + "%)";
            }
            if (!statLine.empty()) ui::textCentered(ui::fitWithEllipsis(statLine, box.width - 64, 18.0f, true), cx, box.y + 404, 18.0f, p.gold, true);
        }

        if (online()) {
            const bool asked = online_.rematchRequested();
            const bool can = online_.canRematch() && !asked;
            if (!online_.canRematch()) ui::textCentered("A revanche precisa de todos os jogadores na sala.", cx, box.y + 436, 18.5f, p.warning);
            else if (online_.rematchVotes() > 0) {
                const std::string votes = std::to_string(online_.rematchVotes()) + " / " + std::to_string(game_->playerCount());
                ui::textCentered("Revanche: " + votes + " confirmaram", cx, box.y + 436, 18.5f, p.muted, true);
            }
            if (ui::button({cx - 294, box.y + 474, 280, 62}, asked ? "Revanche pedida" : "Revanche", can, ui::ButtonStyle::Primary, 24,
                           can && online_.otherWantsRematch())) {
                online_.requestRematch();
            }
        } else if (ui::button({cx - 294, box.y + 474, 280, 62}, "Revanche", true, ui::ButtonStyle::Primary, 25, true)) {
            startMatch();
        }
        if (ui::button({cx + 14, box.y + 474, 280, 62}, "Menu principal", true, ui::ButtonStyle::Secondary, 24)) {
            if (online()) online_.leave();
            game_.reset();
            screen_ = Screen::Menu;
        }
#else
        const float width = multiBoard() ? 850.0f : 650.0f;
        const Rectangle box{(ui::kVirtualW - width) / 2, 126, width, 460};
        cartoonPanel(box, p.gold);
        drawRibbon(ui::kVirtualW / 2, box.y + 4.0f, "Fim da Partida", Color{236, 150, 52, 255}, 19);
        const float titleSize = multiBoard() ? 38.0f : 48.0f;
        ui::textShadow(ui::fitWithEllipsis(headline, box.width - 64, titleSize, true), ui::kVirtualW / 2, box.y + 38, titleSize, color);
        ui::textCentered("A partida terminou no turno " + std::to_string(game_->turnNumber()) + ".", ui::kVirtualW / 2, box.y + 104, 17.5f, p.muted);
        if (online()) {
            if (const auto left = online_.forfeitedBy()) ui::textCentered(game_->player(*left).name + " saiu da partida.", ui::kVirtualW / 2, box.y + 130, 15, p.warning, true);
        }

        // summary table
        const float tx = box.x + 60, tw = box.width - 120, ty = box.y + 160;
        const float cell = (tw - 200) / static_cast<float>(game_->playerCount());
        std::array<int, kMaxPlayers> hp{};
        for (int side = 0; side < game_->playerCount(); ++side) {
            const auto& player = game_->player(side);
            hp[us(side)] = player.hp;
            const float x = tx + 200 + cell * (static_cast<float>(side) + 0.5f);
            ui::textCentered(ui::fitWithEllipsis(player.name, cell - 8, 15, true), x, ty, 15, game_->won(side) ? p.gold : p.text, true);
        }
        const std::array<std::pair<const char*, std::array<int, kMaxPlayers>>, 4> rows = {{
            {game_->format() == MatchFormat::Doubles ? "PV da dupla no fim" : "Pontos de vida no fim", hp},
            {"Cartas jogadas", stats_.played},
            {"Dano recebido em PV", stats_.damageReceived},
            {"Criaturas perdidas", stats_.lostCreatures},
        }};
        float ry = ty + 28;
        for (const auto& [label, values] : rows) {
            ui::fillRounded(Rectangle{tx - 10, ry - 4, tw + 20, 28}, 7.0f, Fade(Color{255, 224, 150, 255}, 0.10f), Fade(Color{255, 224, 150, 255}, 0.05f));
            ui::text(label, tx, ry, 15, p.text);
            for (int side = 0; side < game_->playerCount(); ++side) {
                const float x = tx + 200 + cell * (static_cast<float>(side) + 0.5f);
                ui::textCentered(std::to_string(values[us(side)]), x, ry, 16, p.text, true);
            }
            ry += 34;
        }
        ui::textCentered("O registro das jogadas foi salvo em data/partidas.", ui::kVirtualW / 2, box.y + 314, 13.0f, p.faint);
        if (!selftest_) {
            const int seat = online() ? viewer_ : 0;
            const WinRecord dr = playerStats_.forDeck(deckIds_[us(seat)]);
            std::string statLine;
            if (dr.total() > 0) {
                statLine = "Histórico com " + deckNames_[us(seat)] + ": " + std::to_string(dr.wins) + "V · " +
                           std::to_string(dr.losses) + "D" + (dr.draws > 0 ? " · " + std::to_string(dr.draws) + "E" : "") +
                           " (" + std::to_string(dr.winPct()) + "%)";
            }
            if (vsBot()) {
                const WinRecord br = playerStats_.byBotDifficulty[us(static_cast<int>(currentBotLevel()))];
                if (br.total() > 0) {
                    if (!statLine.empty()) statLine += "   |   ";
                    statLine += std::string("vs Bot ") + botLevelLabel(currentBotLevel()) + ": " +
                                std::to_string(br.wins) + "V · " + std::to_string(br.losses) + "D";
                }
            }
            if (!statLine.empty()) ui::textCentered(ui::fitWithEllipsis(statLine, box.width - 64, 13.5f, true), ui::kVirtualW / 2, box.y + 336, 13.5f, p.gold, true);
        }

        if (online()) {
            const bool asked = online_.rematchRequested();
            const bool can = online_.canRematch() && !asked;
            if (!online_.canRematch()) ui::textCentered("A revanche precisa de todos os jogadores na sala.", ui::kVirtualW / 2, box.y + 350, 15, p.warning);
            else if (online_.rematchVotes() > 0) {
                const std::string votes = std::to_string(online_.rematchVotes()) + " / " + std::to_string(game_->playerCount());
                ui::textCentered("Revanche: " + votes + " confirmaram", ui::kVirtualW / 2, box.y + 350, 15, p.muted, true);
            }
            if (ui::button({ui::kVirtualW / 2 - 250, box.y + 378, 240, 52}, asked ? "Revanche pedida" : "Revanche", can, ui::ButtonStyle::Primary, 20,
                           can && online_.otherWantsRematch())) {
                online_.requestRematch();
            }
        } else if (ui::button({ui::kVirtualW / 2 - 250, box.y + 378, 240, 52}, "Revanche", true, ui::ButtonStyle::Primary, 21, true)) {
            startMatch();
        }
        if (ui::button({ui::kVirtualW / 2 + 10, box.y + 378, 240, 52}, "Menu principal", true, ui::ButtonStyle::Secondary, 20)) {
            if (online()) online_.leave();
#ifdef CW_AUTOPILOT
            resetAutopilotState();
#endif
            game_.reset();
            screen_ = Screen::Menu;
        }
#endif
    }

    // ------------------------------------------------------------------ scenes (--scene NAME): staged matches for screenshots
    // Deterministic boards for looking at the table: duel, empty, full (2x2 with every Lane occupied) and reveal (the acceptance
    // scene: an own reveal and a rival reveal with a known top card, then a normal draw by the rival). Cards that the scene
    // needs in hand are copied with cost 0 so the staged script does not depend on Landscapes or Actions; this is only
    // staging for the camera, the rules themselves are not touched.
    const Card* sceneCardAny(int id) const {
        for (const DeckOption& d : decks_) for (const Card& c : d.cards) if (c.id == id) return &c;
        if (catalog_) for (const Card& c : catalog_->cards) if (c.id == id) return &c;
        return nullptr;
    }
    const Card* sceneCreatureIn(const DeckOption& deck, bool sandy, int skipId = -1) const {
        for (const Card& c : deck.cards) {
            if (c.type == CardType::Creature && (c.landscape == LandscapeType::SandyLands) == sandy && c.id != skipId && !c.imagePath.empty()) return &c;
        }
        return nullptr;
    }

    int sceneDeckIndex(const std::string& id) const {
        for (int i = 0; i < static_cast<int>(decks_.size()); ++i) if (decks_[us(i)].def.id == id) return i;
        return -1;
    }

    // The selector scene walks the setup screen: all decks, the original collection, the Doubles tab, and a composition list.
    void sceneSelectorUpdate() {
        ++sceneFrame_;
        const int f = sceneFrame_;
        if (f == 25) sceneShot("selector_all");
        if (f == 30) { deckTab_[0] = 1; deckPage_[0] = 0; viewDeck_[0] = sceneDeckIndex("finn"); if (viewDeck_[0] >= 0) { chosen_[0] = viewDeck_[0]; } }
        if (f == 45) sceneShot("selector_originals");
        if (f == 50) { deckTab_[0] = 3; deckPage_[0] = 0; viewDeck_[0] = sceneDeckIndex("jake_doubles"); }
        if (f == 65) sceneShot("selector_doubles");
        if (f == 70) { deckTab_[0] = 4; viewDeck_[0] = sceneDeckIndex("golb"); }
        if (f == 85) sceneShot("selector_2026");
        if (f == 90) { deckTab_[0] = 1; deckPage_[0] = 1; viewDeck_[0] = sceneDeckIndex("cake"); }
        if (f == 105) sceneShot("selector_originals_page2");
        if (f == 110) { deckListSide_ = sceneDeckIndex("marceline"); deckListReturn_ = Screen::Setup; screen_ = Screen::DeckList; }
        if (f == 125) sceneShot("decklist_marceline");
        if (f == 130) { deckListSide_ = sceneDeckIndex("charlie"); }
        if (f == 145) sceneShot("decklist_charlie");
        if (f == 150) selftestDone_ = true;
    }

    // Walks Menu, Rules, Settings, and Lobby so every menu screen is visually verified.
    void sceneMenusUpdate() {
        ++sceneFrame_;
        const int f = sceneFrame_;
        if (f == 20) sceneShot("menu");
        if (f == 25) { scrollY_ = 0; rulesReturn_ = Screen::Menu; screen_ = Screen::Rules; }
        if (f == 40) sceneShot("rules");
        if (f == 45) openSettings(Screen::Menu);
        if (f == 60) sceneShot("settings");
        if (f == 65) gotoLobby();
        if (f == 80) sceneShot("lobby");
        if (f == 85) selftestDone_ = true;
    }

    // Walks all newly added / redesigned screens (Menu, Setup with lane order, Gallery, Deck Editor, Pass, Mulligan, Fight highlights + ActionBeam).
    void sceneNewUiUpdate() {
        ++sceneFrame_;
        const int f = sceneFrame_;
        if (f == 20) sceneShot("newui_menu");
        if (f == 24) { mode_ = Mode::Bot; gotoSetup(); laneSwapPick_[0] = 1; }
        if (f == 42) sceneShot("newui_setup");
        if (f == 46) { openGallery(); }
        if (f == 76) sceneShot("newui_gallery");
        if (f == 80) { openDeckEditor(Screen::Menu, ""); }
        if (f == 110) sceneShot("newui_editor");
        if (f == 114) {
            const DeckOption& d0 = decks_[0];
            const DeckOption& d1 = decks_[std::min<std::size_t>(1, decks_.size() - 1)];
            GameOptions o; o.seed = 42; o.firstPlayer = 0; o.unrestrictedMulligan = true;
            game_.emplace(PlayerSetup{"Finn", d0.cards, d0.landscapes, d0.hero},
                          PlayerSetup{"Jake", d1.cards, d1.landscapes, d1.hero}, o);
            deckNames_ = {d0.name, d1.name};
            resetMatchUi();
            savedAudit_ = true;
            passTarget_ = 0; afterPass_ = Screen::Mulligan; screen_ = Screen::Pass;
        }
        if (f == 130) sceneShot("newui_pass");
        if (f == 134) {
            viewer_ = 0; mulliganHover_ = 2; screen_ = Screen::Mulligan;
            for (const Card& c : game_->player(0).hand) ui::prefetchCard(*images_, c);
        }
        if (f == 176) sceneShot("newui_mulligan");
        if (f == 180) {
            game_->start();
            // Advance past turn 1 opening restriction so Fight phase is active
            game_->startFight();
            game_->startFight();
            if (game_->phase() == Phase::Fight) game_->endTurn();
            Player& p0 = game_->mutablePlayerForTests(0);
            Player& p1 = game_->mutablePlayerForTests(1);
            p1.hp = 4; // low HP to demonstrate lethal lane highlight
            int placed = 0;
            for (const Card& c : decks_[0].cards) {
                if (c.type == CardType::Creature && c.attack.value_or(0) >= 3 && placed < 3) {
                    p0.lanes[us(placed)].creature = c;
                    p0.lanes[us(placed)].exhausted = false;
                    ui::prefetchCard(*images_, c);
                    ++placed;
                }
            }
            for (const Card& c : decks_[std::min<std::size_t>(1, decks_.size() - 1)].cards) {
                if (c.type == CardType::Creature && c.defense.value_or(0) <= 3) {
                    p1.lanes[1].creature = c;
                    ui::prefetchCard(*images_, c);
                    break;
                }
            }
            game_->startFight();
            screen_ = Screen::Playing;
            ActionBeam b;
            b.from = centerOf(heroChipRect(1));
            b.to = centerOf(slotRect(0, 0));
            b.color = ui::pal().gold;
            b.label = "Herói Inimigo";
            b.elapsed = 0.25f;
            b.duration = 2.0f;
            beams_.push_back(b);
        }
        if (f == 220) sceneShot("newui_fight_beams");
        if (f == 226) selftestDone_ = true;
    }

    void startScene() {
        selftestStage_ = 100;
        if (decks_.empty()) { fatalMessage_ = "cena: nenhum deck carregado"; screen_ = Screen::Fatal; return; }
        if (scene_ == "menus" || scene_ == "newui") {
            screen_ = Screen::Menu;
            sceneFrame_ = 0;
            return;
        }
        if (scene_ == "selector") {
            mode_ = Mode::Bot;
            gotoSetup();
            sceneFrame_ = 0;
            return;
        }
        const MatchFormat format = (scene_ == "full" || scene_ == "doubles") ? MatchFormat::Doubles : selftestFormat_;
        const int seats = seatsFor(format);
        static const char* names[] = {"Finn", "Jake", "BMO", "Marceline"};
        // scene "doubles": the four Doubles Tournament decks, one per seat (seats 0+2 and 1+3 are the teams), each with its Teamwork card in front of the player
        auto deckForSeat = [&](int i) -> const DeckOption& {
            if (scene_ == "doubles") {
                static const char* ids[] = {"jake_doubles", "grand_prix", "charlie", "moniker"};
                for (const DeckOption& d : decks_) if (d.def.id == ids[i % 4] && !d.cards.empty()) return d;
            }
            return decks_[us(i % static_cast<int>(decks_.size()))];
        };
        std::vector<PlayerSetup> setups;
        for (int i = 0; i < seats; ++i) {
            const DeckOption& d = deckForSeat(i);
            for (const Card& c : d.cards) ui::prefetchCard(*images_, c);
            if (d.hero) ui::prefetchCard(*images_, *d.hero);
            setups.push_back(PlayerSetup{names[i], d.cards, d.landscapes, d.hero});
            deckNames_[us(i)] = d.name;
        }
        GameOptions options;
        options.seed = 11;
        options.format = format;
        options.firstPlayer = 0;
        try {
            game_.emplace(std::move(setups), options);
        } catch (const std::exception& e) {
            fatalMessage_ = e.what();
            screen_ = Screen::Fatal;
            return;
        }
        resetMatchUi();
        mode_ = Mode::HotSeat;
        savedAudit_ = true;   // a staged scene never writes a match record
        game_->start();
        (void)0;
        if (scene_ == "zoom") {   // every Hero of the loaded decks, then creatures, a spell and a building of the first decks
            std::set<int> seen;
            for (const DeckOption& d : decks_) {
                if (d.hero && !d.hero->imagePath.empty() && seen.insert(d.hero->id).second) zoomCards_.push_back(*d.hero);
            }
            for (std::size_t k = 0; k < std::min<std::size_t>(decks_.size(), 6); ++k) {
                int creatures = 0, others = 0;
                for (const Card& c : decks_[k].cards) {
                    if (c.imagePath.empty() || !seen.insert(c.id).second) continue;
                    if (c.type == CardType::Creature && creatures < 2) { zoomCards_.push_back(c); ++creatures; }
                    else if ((c.type == CardType::Spell || c.type == CardType::Building) && others < 1) { zoomCards_.push_back(c); ++others; }
                }
            }
            int teamworks = 0;
            for (const DeckOption& d : decks_) {
                for (const Card& c : d.cards) {
                    if (c.type == CardType::Teamwork && !c.imagePath.empty() && seen.insert(c.id).second) {
                        zoomCards_.push_back(c);
                        if (++teamworks >= 2) break;
                    }
                }
                if (teamworks >= 2) break;
            }
        }
        if (scene_ == "duel" || scene_ == "desktop_online" || scene_ == "mobile_audit" || scene_ == "full" || scene_ == "doubles" || scene_ == "zoom") {
            for (int side = 0; side < seats; ++side) {
                Player& pl = game_->mutablePlayerForTests(side);
                if (scene_ == "desktop_online" && side == 0) {
                    // Add 2 extra cards to hand (7 total) so outer rotated fan cards stress-test the bottom ping/chat bar clearance!
                    for (int extra = 0; extra < 2 && !pl.deck.empty(); ++extra) {
                        pl.hand.push_back(pl.deck.back());
                        pl.deck.pop_back();
                    }
                }
                if (scene_ == "doubles") {   // the Teamwork card the player has already played (Doubles rulebook p.6): it sits next to the player's bar, in no Lane
                    for (auto it = pl.deck.begin(); it != pl.deck.end(); ++it) {
                        if (it->type == CardType::Teamwork) { pl.teamwork = *it; pl.deck.erase(it); break; }
                    }
                }
                int lane = 0;
                for (auto it = pl.deck.begin(); it != pl.deck.end() && lane < config::kLaneCount;) {
                    if (it->type == CardType::Creature && !it->imagePath.empty()) {
                        pl.lanes[us(lane)].creature = *it;
                        pl.lanes[us(lane)].damage = lane % 2;
                        pl.lanes[us(lane)].exhausted = side % 2 == 1 && lane == 2;
                        ++lane;
                        it = pl.deck.erase(it);
                    } else {
                        ++it;
                    }
                }
                int built = 0;   // two Buildings per side, the second one used up (dimmed), so the Building cards and their states are in the shots
                for (auto it = pl.deck.begin(); it != pl.deck.end() && built < 2;) {
                    if (it->type == CardType::Building && !it->imagePath.empty()) {
                        const int at = built == 0 ? 1 : 3;
                        pl.lanes[us(at)].building = *it;
                        pl.lanes[us(at)].buildingFlooped = built == 1;
                        ++built;
                        it = pl.deck.erase(it);
                    } else {
                        ++it;
                    }
                }
                for (const DeckOption& d : decks_) {   // a deck that has no Building left in its library borrows one from the first deck that has one
                    if (built >= 2) break;
                    for (const Card& c : d.cards) {
                        if (built >= 2) break;
                        if (c.type != CardType::Building || c.imagePath.empty()) continue;
                        const int at = built == 0 ? 1 : 3;
                        pl.lanes[us(at)].building = c;
                        pl.lanes[us(at)].buildingFlooped = built == 1;
                        ++built;
                    }
                }
            }
        }
        if (scene_ == "anim") {
            settings_.animations = true;
            noAnimation_ = false;
            Player& me = game_->mutablePlayerForTests(0);
            Player& foe = game_->mutablePlayerForTests(1);
            // Place one ready creature + one spell at cost 0 in hand, plus an opponent creature on lane 1 for combat capture
            const Card* cHand = nullptr;
            const Card* sHand = nullptr;
            for (const Card& c : me.deck) {
                if (!cHand && c.type == CardType::Creature && !c.imagePath.empty()) cHand = &c;
                if (!sHand && c.type == CardType::Spell && !c.imagePath.empty() && c.id != cp8::GrimExchange) sHand = &c;
            }
            if (cHand) {
                Card cc = *cHand;
                cc.cost = 0;
                cc.owner = 0;
                me.hand.insert(me.hand.begin(), cc);
            }
            if (sHand) {
                Card sc = *sHand;
                sc.cost = 0;
                sc.owner = 0;
                me.hand.insert(me.hand.begin() + 1, sc);
            }
            for (auto it = me.deck.begin(); it != me.deck.end(); ++it) {
                if (it->type == CardType::Creature && !it->imagePath.empty()) {
                    me.lanes[1].creature = *it;
                    me.lanes[1].exhausted = false;
                    me.deck.erase(it);
                    break;
                }
            }
            for (auto it = foe.deck.begin(); it != foe.deck.end(); ++it) {
                if (it->type == CardType::Creature && !it->imagePath.empty()) {
                    foe.lanes[1].creature = *it;
                    foe.deck.erase(it);
                    break;
                }
            }
        }
        if (scene_ == "reveal") {
            Player& me = game_->mutablePlayerForTests(0);
            Player& rival = game_->mutablePlayerForTests(1);
            const DeckOption& own = decks_[0];
            const DeckOption& foe = decks_[us(1 % static_cast<int>(decks_.size()))];
            const Card* bugCard = sceneCardAny(cp8::DuneBugBuggie);
            const Card* grimCard = sceneCardAny(cp8::GrimExchange);
            if (!bugCard || !grimCard) { fatalMessage_ = "cena reveal: Besouro das Dunas / Troca Sinistra nao estao no catalogo"; screen_ = Screen::Fatal; return; }
            Card bug = *bugCard;
            Card grim = *grimCard;
            bug.cost = 0;
            grim.cost = 0;
            bug.owner = grim.owner = 0;
            me.hand.resize(3);
            me.hand.insert(me.hand.begin(), {bug, grim});
            // known tops: the player's own next card and the rival's
            if (const Card* c = sceneCreatureIn(own, false, bug.id)) { Card top = *c; top.owner = 0; me.deck.push_back(top); }
            if (const Card* c = sceneCreatureIn(foe, false)) { Card top = *c; top.owner = 1; rival.deck.push_back(top); }
        }
        screen_ = Screen::Playing;
        sceneFrame_ = 0;
    }

    int sceneHandIndex(int side, int cardId) const {
        const auto& hand = game_->player(side).hand;
        for (int i = 0; i < static_cast<int>(hand.size()); ++i) if (hand[us(i)].id == cardId) return i;
        return -1;
    }

    void sceneLog(const std::string& line) {
        std::ofstream out(outDir_ / "scene_log.txt", std::ios::app);
        out << "frame " << sceneFrame_ << ": " << line << "\n";
    }

    void sceneDo(const char* what, const ActionResult& r) { sceneLog(std::string(what) + " -> " + (r.ok ? "ok: " : "REFUSED: ") + r.message); }

    // Called every frame instead of the normal turn logic while a scene runs.
    void sceneUpdate() {
        ++sceneFrame_;
        const int f = sceneFrame_;
        if (scene_ == "reveal") {
            switch (f) {
                case 10: sceneDo("Finn joga Besouro das Dunas Buggie", applyCommand(*game_, Command::play(sceneHandIndex(0, cp8::DuneBugBuggie), 0))); break;
                case 40: sceneDo("Finn aceita revelar o topo", applyCommand(*game_, Command::reveal())); break;
                case 43: sceneShot("reveal_own_first_frames"); break;
                case 62: sceneShot("reveal_own_lift"); break;
                case 125: sceneShot("reveal_own_reading"); break;
                case 130: sceneDo("Finn joga a carta revelada na faixa 2", applyCommand(*game_, Command::playRevealed(1))); break;
                case 235: sceneShot("reveal_own_resolve"); break;
                case 300: sceneDo("Finn joga Troca Sinistra destruindo a propria criatura da faixa 1",
                                  applyCommand(*game_, Command::play(sceneHandIndex(0, cp8::GrimExchange), 0, {Target{0, 0, false, false, false}}))); break;
                case 313: sceneShot("reveal_rival_origin"); break;
                case 345: sceneShot("reveal_rival_lift"); break;
                case 430: sceneShot("reveal_rival_reading"); break;
                case 435: sceneDo("Finn recusa jogar a carta do Jake", applyCommand(*game_, Command::decline())); break;
                case 555: sceneShot("reveal_rival_return"); break;
                case 620: sceneShot("reveal_after"); break;
                case 630:
                    if (game_->phase() == Phase::Main) sceneDo("fim da fase principal", applyCommand(*game_, Command::startFight()));
                    if (game_->phase() == Phase::Fight) sceneDo("fim do turno", applyCommand(*game_, Command::endTurn()));
                    break;
                case 660: sceneDo("Jake compra uma carta normalmente", applyCommand(*game_, Command::draw(1))); break;
                case 700: sceneShot("reveal_observer"); break;
                case 710: selftestDone_ = true; break;
                default: break;
            }
        } else if (scene_ == "zoom") {
            constexpr int kStep = 20;   // frames per card: ask for the scans, wait for them, shoot
            const int i = f / kStep - 1;
            if (i >= 0 && i < static_cast<int>(zoomCards_.size())) {
                const Card& c = zoomCards_[static_cast<std::size_t>(i)];
                preview_ = c;
                if (f % kStep == 0) ui::prefetchCard(*images_, c);
                if (f % kStep == kStep - 2) {
                    char tag[48];
                    std::snprintf(tag, sizeof tag, "zoom_%02d_%d", i, c.id);
                    sceneShot(tag);
                }
            } else if (i >= static_cast<int>(zoomCards_.size())) {
                selftestDone_ = true;
            }
        } else if (scene_ == "anim") {
            if (f == 20) {
                selected_ = 0;
                sceneDo("Finn clica para jogar criatura na faixa 1", submit(Command::play(0, 0)));
                selected_ = -1;
            }
            if (f == 24) sceneShot("anim_play_lift");
            if (f == 32) sceneShot("anim_play_mid");
            if (f == 48) sceneShot("anim_play_land");
            if (f == 65) {
                sceneDo("Finn compra 1 carta", submit(Command::draw(1)));
            }
            if (f == 75) sceneShot("anim_draw_mid");
            if (f == 105) {
                if (game_->openingRestricted()) {
                    sceneDo("Passa turno 1", submit(Command::startFight()));
                    sceneDo("Bot passa", submit(Command::startFight()));
                    if (game_->phase() == Phase::Fight) sceneDo("Bot fim", submit(Command::endTurn()));
                }
                if (game_->phase() == Phase::Main) sceneDo("Vai para luta", submit(Command::startFight()));
            }
            if (f == 112) {
                sceneDo("Ataque faixa 2", submit(Command::fight(1)));
            }
            if (f == 121) sceneShot("anim_attack_mid");
            if (f == 140) selftestDone_ = true;
        } else if (scene_ == "pause") {   // the pause menu over the table
            if (f == 5) overlay_ = Overlay::Pause;
            if (f == 40) sceneShot("pause");
            if (f == 45) selftestDone_ = true;
        } else if (scene_ == "mobile_audit") {
            // Comprehensive visual audit of every key mobile screen in one run:
            // duel 1x1, selected lifted card, giant card zoom, pause, menu, setup, lobby, mulligan, gallery, editor, settings.
            if (f == 55) sceneShot("audit_01_duel");
            if (f == 62) { selected_ = 2; }
            if (f == 92) sceneShot("audit_02_duel_selected");
#ifdef CW_MOBILE_LAYOUT
            if (f == 98 && game_ && !game_->player(viewer_).hand.empty()) { openCardZoom(game_->player(viewer_).hand[0]); }
            if (f == 125) sceneShot("audit_03_card_zoom");
            if (f == 130) { zoomCard_.reset(); selected_ = -1; overlay_ = Overlay::Pause; }
#else
            if (f == 130) { selected_ = -1; overlay_ = Overlay::Pause; }
#endif
            if (f == 150) sceneShot("audit_04_pause");
            if (f == 156) { overlay_ = Overlay::None; screen_ = Screen::Mulligan; }
            if (f == 185) sceneShot("audit_05_mulligan");
            if (f == 192) { screen_ = Screen::Menu; }
            if (f == 220) sceneShot("audit_06_menu");
            if (f == 226) { mode_ = Mode::Bot; gotoSetup(); }
            if (f == 255) sceneShot("audit_07_setup");
            if (f == 262) { gotoLobby(); }
            if (f == 285) sceneShot("audit_08_lobby");
            if (f == 292) { openGallery(); }
            if (f == 330) sceneShot("audit_09_gallery");
            if (f == 336) { openDeckEditor(Screen::Menu, ""); }
            if (f == 370) sceneShot("audit_10_editor");
            if (f == 376) { openSettings(Screen::Menu); }
            if (f == 400) sceneShot("audit_11_settings");
            if (f == 406) selftestDone_ = true;
        } else if (f == 70) {
            sceneShot(scene_);
        } else if (f == 75) {
            selftestDone_ = true;
        }
    }

    void sceneShot(const std::string& tag) {
        const std::string name = "scene_" + tag + ".png";
        shotPending_ = name;
    }

    // ------------------------------------------------------------------ selftest
    void shot(const char* name) {
        shotThisFrame_ = true;
        rlDrawRenderBatchActive();
        Image img = LoadImageFromScreen();
        ExportImage(img, (outDir_ / name).string().c_str());
        UnloadImage(img);
    }

    void selftestMenu() {
        if (!scene_.empty()) {
            if (selftestStage_ < 100 && catalog_ && !decks_.empty() && ++stageFrames_ > 20) startScene();
            return;
        }
        ++stageFrames_;
        if (selftestStage_ == 0 && stageFrames_ > 150) {
            selftestStage_ = 1;
            stageFrames_ = 0;
        } else if (selftestStage_ == 2 && stageFrames_ > 5 && !onlineSelftest_.empty()) {
            gotoLobby();
            chosen_[0] = std::clamp(selftestDecks_[0], 0, static_cast<int>(decks_.size()) - 1);
            names_[0].value = selftestName_.empty() ? (onlineSelftest_ == "host" ? "Host" : "Amigo") : selftestName_;
            const int deckCount = officialDeckCount();
            if (onlineSelftest_ == "host") {
                online_.host(kDefaultPort, names_[0].value, chosen_[0], signature_, deckCount, "127.0.0.1");
                online_.setFormat(selftestFormat_);
            } else online_.join(onlineSelftestIp_, kDefaultPort, names_[0].value, chosen_[0], signature_, deckCount);
            selftestStage_ = 30;
        } else if (selftestStage_ == 2 && stageFrames_ > 5) {
            mode_ = Mode::Bot;
            gotoSetup();
            // Prismo vs The Lich when data/decks.json is present, so the screenshots show Heroes and mixed Landscapes.
            const int d0 = std::clamp(selftestDecks_[0], 0, static_cast<int>(decks_.size()) - 1);
            const int d1 = std::clamp(selftestDecks_[1], 0, static_cast<int>(decks_.size()) - 1);
            chosen_[0] = d0;
            laneOrder_[0] = decks_[us(d0)].landscapes;
            if (decks_.size() > 1) {
                chosen_[1] = d1;
                laneOrder_[1] = decks_[us(d1)].landscapes;
                botRandom_ = false;
            } else {
                botRandom_ = true;
            }
            selftestStage_ = 20;
            stageFrames_ = 0;
        }
    }

    void selftestSettings() { ++stageFrames_; }

    void selftestShots() {
        if (!scene_.empty()) {
            if (!shotPending_.empty()) {
                shot(shotPending_.c_str());
                shotPending_.clear();
            }
            if (GetTime() > 120.0) selftestDone_ = true;
            return;
        }
        if (screen_ == Screen::Loading && frame_ == 1) shot("shot_loading.png");
        if (screen_ == Screen::Menu && selftestStage_ == 1) {
            shot("shot_menu.png");
            openSettings(Screen::Menu);
            selftestStage_ = 10;
            stageFrames_ = 0;
        } else if (screen_ == Screen::Settings && selftestStage_ == 10 && stageFrames_ > 10) {
            shot("shot_settings.png");
            screen_ = Screen::Menu;
            selftestStage_ = 2;
            stageFrames_ = 0;
        }
        // the test client tries again while the host is still loading (a person just clicks "Entrar" again)
        if (screen_ == Screen::Lobby && selftestStage_ == 30 && onlineSelftest_ == "join" && online_.failed() && frame_ % 120 == 0) {
            online_.join(onlineSelftestIp_, kDefaultPort, names_[0].value, chosen_[0], signature_, officialDeckCount());
        }
        if (screen_ == Screen::Lobby && selftestStage_ == 30 && online_.netState() == NetPeer::State::Listening && ++stageFrames_ == 40) {
            shot("shot_lobby.png");
        }
        if (screen_ == Screen::Setup && selftestStage_ == 20 && stageFrames_ > 40) {
            shot("shot_setup.png");
            selftestStage_ = 3;
            startMatch();
        }
        if (screen_ == Screen::Playing && multiBoard() && !shotInitialFocus_) {
            if (shotInitial_) { shot("shot_initial_pair.png"); shotInitialFocus_ = true; }
            else { shot("shot_initial.png"); shotInitial_ = true; }
        }
        if (selftestFightLane()) {
            if (fightFreeze_ == 0) fightFreeze_ = 76;
            else if (fightFreeze_ == 1) {
                shot("shot_fight.png");
                shotFight_ = true;
            }
        }
        if (screen_ == Screen::Playing && !shotMid_ && game_ && game_->turnNumber() >= 6) {
            // show the explanation panel as if the mouse were over a card of the viewer's hand
            if (midFreeze_ > 0 && midFreeze_ < 200 && !game_->player(viewer_).hand.empty()) preview_ = game_->player(viewer_).hand.front();
            if (midFreeze_ == 0) midFreeze_ = 300;
            else if (midFreeze_ == 3 && inspectionLane()) shot("shot_ampliado.png");
            else if (midFreeze_ == 2) shot("shot_pair.png");
            else if (midFreeze_ == 1) {
                shot("shot_mid.png");
                shotMid_ = true;
            }
        }
        if (screen_ == Screen::Over && !shotOver_ && overFrames_ > 5) {
            shot("shot_over.png");
            shotOver_ = true;
        }
        if (screen_ == Screen::Over && shotOver_) {
            std::ofstream out(outDir_ / "selftest_result.txt");
            out << "finished turn " << game_->turnNumber() << " winner " << (game_->winner() ? *game_->winner() : -1) << " hash " << stateHash(*game_)
                << (online() ? (online_.isHost() ? " online-host" : " online-client") : "") << " format " << formatName(game_->format()) << "\n"
                << "cards " << catalog_->cards.size() << " source " << catalog_->source << " window " << GetScreenWidth() << "x" << GetScreenHeight()
                << " scale " << ui::scale() << "\n";
            selftestDone_ = true;
        }
        if (screen_ == Screen::Fatal) {
            std::ofstream out(outDir_ / "selftest_result.txt");
            out << "FATAL " << fatalMessage_ << "\n" << online_.trace();
            exitCode_ = 2;
            selftestDone_ = true;
        }
        if (GetTime() > 300.0) {
            std::ofstream out(outDir_ / "selftest_result.txt");
            out << "TIMEOUT screen " << static_cast<int>(screen_) << " stage " << selftestStage_ << " net " << static_cast<int>(online_.netState())
                << " started " << online_.started() << " error '" << online_.error() << "'"
                << (game_ ? " turn " + std::to_string(game_->turnNumber()) + " gameStarted " + std::to_string(game_->started()) : std::string(" no game"))
                << "\n" << online_.trace();
            exitCode_ = 4;
            selftestDone_ = true;
        }
    }
};

// Downloads and crops every artwork the starter decks, lanes and menu can show, so the game also works offline.
int precacheAll() {
    SetTraceLogLevel(LOG_WARNING);
#ifdef __ANDROID__
    const fs::path appDir = fs::path(cw::android::internalDataPath());
    const fs::path dataDir = appDir / "data";
    cw::vfs::initAndroid(appDir, cw::android::assetManager());
#else
    const fs::path dataDir = fs::path(GetApplicationDirectory()) / "data";
    cw::vfs::init(GetApplicationDirectory());
#endif
    std::string error;
    const auto catalog = loadCatalog(dataDir, error);
    std::ofstream report(dataDir / "precache.txt");
    if (!catalog) {
        report << "falhou: " << error << '\n';
        return 2;
    }
    ImageCache cache(dataDir / "img_cache", 4);
    int queued = 0;
    {
        std::string decksData;
        if (!vfs::readAsset("decks.json", decksData)) {
            std::ifstream in(dataDir / "decks.json", std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            decksData = ss.str();
        }
        std::vector<std::string> errors;
        for (const DeckDef& d : parseDeckDefs(decksData, errors)) {
            const BuiltDeck b = buildDeck(d, catalog->cards);
            for (const Card& c : b.cards) {
                cache.prefetch(c.imagePath);
                cache.prefetch(c.smallImagePath, ArtCrop::Full);
                cache.prefetch(c.imagePath, ArtCrop::Full);
                queued += 3;
            }
            if (b.hero) {
                cache.prefetch(b.hero->imagePath);
                cache.prefetch(b.hero->smallImagePath, ArtCrop::Full);
                cache.prefetch(b.hero->imagePath, ArtCrop::Full);
                queued += 3;
            }
        }
    }
    for (const Card& c : catalog->cards) {
        if (c.type == CardType::Landscape) { cache.prefetch(c.imagePath, ArtCrop::LandscapeArt); cache.prefetch(c.imagePath, ArtCrop::Full); queued += 2; }
        if (c.type == CardType::Creature && c.abilityStatus != AbilityStatus::Unsupported) { cache.prefetch(c.imagePath); ++queued; }
    }
    int done = 0;
    for (int guard = 0; guard < 6000; ++guard) { // at most ~20 minutes
        done += cache.discardDecoded();
        if (cache.pending() == 0) break;
        WaitTime(0.2);
    }
    done += cache.discardDecoded();
    report << "pedidos " << queued << " (com repetidos), imagens prontas " << done << ", pendentes " << cache.pending() << '\n';
    return cache.pending() == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--precache") return precacheAll();
    }
    bool selftest = false;
    bool noAnimation = false;
    bool nolimit = false;
    bool perf = false;
    bool showFps = false;
    bool autoplay = false;
    fs::path outDir = ".";
    std::optional<unsigned> seed;
    std::optional<Resolution> res;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--offline") disableHttpForProcess();
        if (a == "--scene") selftest = true;
        if (a == "--noanim") noAnimation = true;
        if (a == "--nolimit") nolimit = true;
        if (a == "--perf") perf = true;
        if (a == "--showfps") showFps = true;
#ifdef CW_AUTOPILOT
        if (a == "--autoplay") autoplay = true;
#endif
        if (a == "--selftest") {
            selftest = true;
            if (i + 1 < argc) outDir = argv[++i];
        } else if (a == "--seed" && i + 1 < argc) {
            seed = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
        } else if (a == "--res" && i + 1 < argc) {
            const std::string v = argv[++i];
            const auto x = v.find('x');
            if (x != std::string::npos) res = Resolution{std::atoi(v.substr(0, x).c_str()), std::atoi(v.substr(x + 1).c_str())};
        }
    }
    std::error_code ec;
    fs::create_directories(outDir, ec);
    App app(selftest, outDir, seed, res);
    app.noAnimation_ = noAnimation;
    app.noFrameLimit_ = nolimit;
    app.perfLog_ = perf;
    app.showFpsOverride_ = showFps;
#ifndef CW_AUTOPILOT
    (void)autoplay;   // only the autopilot build has --autoplay
#endif
#ifdef CW_AUTOPILOT
    if (autoplay) app.enableAutoplaySelftest();
#endif
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--online") {
            app.onlineSelftest_ = argv[i + 1];
            if (i + 2 < argc && argv[i + 2][0] != '-') app.onlineSelftestIp_ = argv[i + 2];
        }
        if (std::string(argv[i]) == "--name") app.selftestName_ = argv[i + 1];
        if (std::string(argv[i]) == "--scene") app.scene_ = argv[i + 1];
        if (std::string(argv[i]) == "--table") app.tableStyle_ = argv[i + 1];
        if (std::string(argv[i]) == "--gfx") app.gfxOverride_ = std::atoi(argv[i + 1]);
        if (std::string(argv[i]) == "--level") app.botLevelOverride_ = std::clamp(std::atoi(argv[i + 1]), 0, 2);
        if (std::string(argv[i]) == "--format") {
            for (const MatchFormat format : {MatchFormat::Duel, MatchFormat::ThreeWay, MatchFormat::FourWay, MatchFormat::Doubles})
                if (std::string(argv[i + 1]) == formatName(format)) app.selftestFormat_ = format;
        }
        if (std::string(argv[i]) == "--decks") {
            const std::string v = argv[i + 1];
            const auto c = v.find(',');
            if (c != std::string::npos) app.selftestDecks_ = {std::atoi(v.substr(0, c).c_str()), std::atoi(v.substr(c + 1).c_str())};
        }
    }
    return app.run();
}
