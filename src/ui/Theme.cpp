#include "ui/Theme.hpp"

#include "AndroidBridge.hpp"
#include "rlgl.h"
#include "ui/Hud.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace cw::ui {

namespace {

float g_scale = 1.0f;              // draw pixels per canvas unit
Vector2 g_offset{0, 0};            // letterbox offset in draw pixels
float g_ss = 1.0f;                 // supersample factor
float g_winScale = 1.0f;           // window pixels per canvas unit (mouse mapping)
Vector2 g_winOffset{0, 0};
float g_fontScale = -1.0f;

std::unordered_map<int, Font> g_fonts;     // key: pixelSize * 2 + bold (O(1) lookup)
std::unordered_map<int, Font> g_cardFonts; // dedicated Comic Sans font cache for printed card lettering
std::unordered_map<int, float> g_cardHeights;
bool g_haveSystemFont = false;
bool g_haveCardFont = false;
int g_face = -1;             // the face asked for (the loaded one may be a fallback)
bool g_fontFaceLoaded = false;
std::string g_regularPath;
std::string g_boldPath;
std::string g_cardRegularPath;
std::string g_cardBoldPath;

#ifdef __ANDROID__
// Bundled APK TTF font buffers (5 distinct faces: Verdana, Tahoma, Segoe UI, Arial, Comic Sans), lazy-loaded once from
// assets/fonts/ via AAssetManager so LoadFontFromMemory works 100% reliably on every Android phone (no raylib android_fopen /system/fonts failure).
constexpr int kAndroidFaceCount = 5;
std::array<std::vector<unsigned char>, kAndroidFaceCount> g_androidRegBytes;
std::array<std::vector<unsigned char>, kAndroidFaceCount> g_androidBoldBytes;
std::array<bool, kAndroidFaceCount> g_androidFaceAttempted{};
int g_androidActiveFace = -1;
int g_androidCardFace = -1;

bool ensureAndroidFaceLoaded(int face) {
    if (face < 0 || face >= kAndroidFaceCount) return false;
    const auto idx = static_cast<std::size_t>(face);
    if (!g_androidFaceAttempted[idx]) {
        g_androidFaceAttempted[idx] = true;
        static const char* kRegAssets[kAndroidFaceCount] = {
            "fonts/verdana.ttf", "fonts/tahoma.ttf", "fonts/segoeui.ttf", "fonts/arial.ttf", "fonts/comic.ttf",
        };
        static const char* kBoldAssets[kAndroidFaceCount] = {
            "fonts/verdanab.ttf", "fonts/tahomabd.ttf", "fonts/segoeuib.ttf", "fonts/arialbd.ttf", "fonts/comicbd.ttf",
        };
        cw::android::readAsset(kRegAssets[idx], g_androidRegBytes[idx]);
        if (!cw::android::readAsset(kBoldAssets[idx], g_androidBoldBytes[idx])) {
            g_androidBoldBytes[idx] = g_androidRegBytes[idx];
        }
        // Fallback: if APK assets were absent (e.g. dev harness), read Roboto directly via std::ifstream (bypassing raylib android_fopen)
        if (g_androidRegBytes[idx].empty()) {
            auto readDisk = [](const char* path, std::vector<unsigned char>& dst) -> bool {
                std::ifstream in(path, std::ios::binary | std::ios::ate);
                if (!in) return false;
                const auto sz = in.tellg();
                if (sz <= 0 || sz > 32 * 1024 * 1024) return false;
                dst.resize(static_cast<std::size_t>(sz));
                in.seekg(0);
                return static_cast<bool>(in.read(reinterpret_cast<char*>(dst.data()), sz));
            };
            for (const char* p : {"/system/fonts/RobotoStatic-Regular.ttf", "/system/fonts/Roboto-Regular.ttf", "/system/fonts/DroidSans.ttf"}) {
                if (readDisk(p, g_androidRegBytes[idx])) break;
            }
            for (const char* p : {"/system/fonts/RobotoStatic-Bold.ttf", "/system/fonts/Roboto-Bold.ttf", "/system/fonts/DroidSans-Bold.ttf"}) {
                if (readDisk(p, g_androidBoldBytes[idx])) break;
            }
            if (g_androidBoldBytes[idx].empty()) g_androidBoldBytes[idx] = g_androidRegBytes[idx];
        }
    }
    return !g_androidRegBytes[idx].empty();
}

Font loadAndroidMemoryFont(int face, bool bold, int px, const std::vector<int>& cps) {
    if (face < 0 || face >= kAndroidFaceCount) return {};
    const auto idx = static_cast<std::size_t>(face);
    const auto& bytes = (bold && !g_androidBoldBytes[idx].empty()) ? g_androidBoldBytes[idx] : g_androidRegBytes[idx];
    if (bytes.empty()) return {};
    Font f = LoadFontFromMemory(".ttf", bytes.data(), static_cast<int>(bytes.size()), px,
                                const_cast<int*>(cps.data()), static_cast<int>(cps.size()));
    if (f.texture.id != 0) SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    return f;
}
#endif

std::string g_tooltip;
Vector2 g_tooltipAnchor{0, 0};
bool g_tooltipSet = false;
std::function<void()> g_click;
bool g_animEnabled = true;
float g_widgetDt = 1.0f / 60.0f;
std::unordered_map<std::uint64_t, float> g_widgetHover;
std::unordered_map<std::uint64_t, float> g_widgetPress;
std::unordered_map<std::uint64_t, float> g_togglePos;
bool g_hasAmbient = false;
Color g_ambientTop{70, 90, 170, 255};
Color g_ambientBottom{150, 80, 170, 255};

std::uint64_t widgetKey(Rectangle r, const std::string& label) {
    std::uint64_t h = 1469598103934665603ULL;
    auto mixInt = [&h](int v) {
        h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(v));
        h *= 1099511628211ULL;
    };
    mixInt(static_cast<int>(std::lround(r.x * 2.0f)));
    mixInt(static_cast<int>(std::lround(r.y * 2.0f)));
    mixInt(static_cast<int>(std::lround(r.width * 2.0f)));
    mixInt(static_cast<int>(std::lround(r.height * 2.0f)));
    for (const unsigned char c : label) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

float stepWidgetAnim(std::unordered_map<std::uint64_t, float>& map, std::uint64_t key, float target, float speed) {
    if (map.size() > 512) map.clear();
    auto it = map.find(key);
    if (it == map.end()) {
        map.emplace(key, target);
        return target;
    }
    if (!g_animEnabled) {
        it->second = target;
        return target;
    }
    const float k = std::min(1.0f, g_widgetDt * speed);
    it->second += (target - it->second) * k;
    if (std::fabs(target - it->second) < 0.003f) it->second = target;
    return it->second;
}

Color mixColor(Color a, Color b, float k) {
    k = std::clamp(k, 0.0f, 1.0f);
    const auto lerp = [k](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * k));
    };
    return Color{lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

const std::vector<int>& codepoints() {
    static const std::vector<int> cps = [] {
        std::vector<int> v;
        v.reserve(220);
        for (int c = 32; c <= 126; ++c) v.push_back(c);
        for (int c = 160; c <= 255; ++c) v.push_back(c);
        for (const int c : {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2190, 0x2192, 0x2191, 0x2193, 0x00D7, 0x25B6, 0x2605}) v.push_back(c);
        return v;
    }();
    return cps;
}

std::unordered_map<std::uint64_t, float> g_widths;           // width of a string at a size: measuring walks every glyph, and the HUD asks for the same strings each frame
std::unordered_map<std::uint64_t, float> g_cardWidths;
std::unordered_map<std::uint64_t, std::string> g_fitCache;
std::set<std::pair<int, bool>> g_used;                         // every (size x 100, bold) asked for: they are rebuilt in the background after a resize
std::vector<std::pair<int, bool>> g_rewarm;
std::vector<Font> g_retiredFonts; // deferred UnloadFont queue so GL texture IDs are never deleted/recycled mid-frame

void flushRetiredFonts() {
    for (Font& f : g_retiredFonts) UnloadFont(f);
    g_retiredFonts.clear();
}

void clearFonts() {
    if (!g_fonts.empty()) rlDrawRenderBatchActive();
    const unsigned defId = GetFontDefault().texture.id;
    for (auto& [key, f] : g_fonts) {
        if (f.texture.id != 0 && f.texture.id != defId) g_retiredFonts.push_back(f);
    }
    g_fonts.clear();
    g_widths.clear();
    g_fitCache.clear();
}

void clearCardFonts() {
    if (!g_cardFonts.empty()) rlDrawRenderBatchActive();
    const unsigned defId = GetFontDefault().texture.id;
    for (auto& [key, f] : g_cardFonts) {
        if (f.texture.id != 0 && f.texture.id != defId) g_retiredFonts.push_back(f);
    }
    g_cardFonts.clear();
    g_cardWidths.clear();
    g_cardHeights.clear();
}

FontStats g_stats;

const Font& fontFor(float size, bool bold) {
    const int px = std::max(6, static_cast<int>(std::lround(size * g_scale)));
    const int key = px * 2 + (bold ? 1 : 0);
    const auto it = g_fonts.find(key);
    if (it != g_fonts.end()) return it->second;
    if (g_fonts.size() > 160) { clearFonts(); ++g_stats.clears; } // keep the atlas count bounded
    g_used.insert({static_cast<int>(std::lround(size * 100.0f)), bold});

    const double t0 = GetTime();
    Font f{};
    if (g_haveSystemFont) {
        const auto& cps = codepoints();
#ifdef __ANDROID__
        f = loadAndroidMemoryFont(g_androidActiveFace, bold, px, cps);
#else
        f = LoadFontEx((bold ? g_boldPath : g_regularPath).c_str(), px, const_cast<int*>(cps.data()), static_cast<int>(cps.size()));
        if (f.texture.id != 0) SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
#endif
    }
    if (f.texture.id == 0) f = GetFontDefault();
    const double ms = (GetTime() - t0) * 1000.0;
    ++g_stats.loads;
    g_stats.totalMs += ms;
    g_stats.worstMs = std::max(g_stats.worstMs, ms);
    return g_fonts.emplace(key, f).first->second;
}

const Font& cardFontFor(float size, bool bold) {
    const int px = std::clamp(static_cast<int>(std::lround(size * g_scale)), 7, 192);
    const int key = px * 2 + (bold ? 1 : 0);
    const auto it = g_cardFonts.find(key);
    if (it != g_cardFonts.end()) return it->second;
    if (g_cardFonts.size() > 160) clearCardFonts();

    Font f{};
    if (g_haveCardFont) {
        const auto& cps = codepoints();
#ifdef __ANDROID__
        f = loadAndroidMemoryFont(g_androidCardFace, bold, px, cps);
#else
        f = LoadFontEx((bold ? g_cardBoldPath : g_cardRegularPath).c_str(), px, const_cast<int*>(cps.data()), static_cast<int>(cps.size()));
        if (f.texture.id != 0) SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
#endif
    }
    if (f.texture.id == 0) return fontFor(size, bold);
    return g_cardFonts.emplace(key, f).first->second;
}

constexpr float kSpacing = 0.3f;
constexpr float kCardSpacing = 0.35f;

} // namespace

const Palette& pal() {
    static const Palette p;
    return p;
}

const FontStats& fontStats() { return g_stats; }

// ---------------------------------------------------------------- transform

void beginFrame() {
    flushRetiredFonts();
    g_widgetDt = std::clamp(GetFrameTime(), 0.001f, 0.05f);
    const float w = static_cast<float>(GetScreenWidth());
    const float h = static_cast<float>(GetScreenHeight());
    g_winScale = std::max(0.25f, std::min(w / kVirtualW, h / kVirtualH));
    g_winOffset = Vector2{std::floor((w - kVirtualW * g_winScale) / 2), std::floor((h - kVirtualH * g_winScale) / 2)};
    g_scale = g_winScale * g_ss;
    g_offset = Vector2{g_winOffset.x * g_ss, g_winOffset.y * g_ss};
    if (std::fabs(g_scale - g_fontScale) > 0.001f) {
        clearFonts(); // new pixel sizes: the atlases come back as they are asked for, and the known ones are rebuilt a few per frame (pumpFonts)
        clearCardFonts();
        g_fontScale = g_scale;
        g_rewarm.assign(g_used.begin(), g_used.end());
    }
    g_tooltipSet = false;
}

float scale() { return g_scale; }
Vector2 offset() { return g_offset; }
void setSupersample(float factor) { g_ss = std::max(1.0f, std::min(factor, 4.0f)); }
float supersample() { return g_ss; }
Vector2 framebufferSize() { return Vector2{static_cast<float>(GetScreenWidth()) * g_ss, static_cast<float>(GetScreenHeight()) * g_ss}; }
ScaleScope::ScaleScope(float s) : saved(g_scale) { g_scale = s; }
ScaleScope::~ScaleScope() { g_scale = saved; }

Camera2D camera() {
    Camera2D cam{};
    cam.offset = g_offset;
    cam.target = Vector2{0, 0};
    cam.rotation = 0;
    cam.zoom = g_scale;
    return cam;
}

Vector2 mouse() {
    const Vector2 m = GetMousePosition();
    return Vector2{(m.x - g_winOffset.x) / g_winScale, (m.y - g_winOffset.y) / g_winScale};
}

bool mouseIn(Rectangle r) { return CheckCollisionPointRec(mouse(), r); }

void beginClip(Rectangle r) {
    BeginScissorMode(static_cast<int>(g_offset.x + r.x * g_scale), static_cast<int>(g_offset.y + r.y * g_scale),
                     static_cast<int>(r.width * g_scale), static_cast<int>(r.height * g_scale));
}

void endClip() { EndScissorMode(); }

// ---------------------------------------------------------------- fonts

int fontFace() { return g_face; }

#if !defined(_WIN32) && !defined(__ANDROID__)
namespace {

struct LinuxFontPair {
    std::string regular;
    std::string bold;
};

struct LinuxFontCatalog {
    std::array<LinuxFontPair, 5> faces{};
    LinuxFontPair card{};
};

std::string lowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

const LinuxFontCatalog& linuxFonts() {
    static const LinuxFontCatalog cat = [] {
        namespace fs = std::filesystem;
        LinuxFontCatalog out{};
        struct Entry { std::string path; std::string stem; };
        std::vector<Entry> all;

        std::vector<fs::path> roots = {
#ifdef __ANDROID__
            "/system/fonts",
            "/product/fonts",
            "/system_ext/fonts",
#else
            "/usr/share/fonts",
            "/usr/local/share/fonts",
            "/run/current-system/sw/share/X11/fonts",
#endif
        };
        if (const char* home = std::getenv("HOME"); home && *home) {
            roots.push_back(fs::path(home) / ".local" / "share" / "fonts");
            roots.push_back(fs::path(home) / ".fonts");
        }
        if (const char* appDir = GetApplicationDirectory(); appDir && *appDir) {
            roots.push_back(fs::path(appDir) / "data" / "fonts");
            roots.push_back(fs::path(appDir) / "fonts");
        }

        std::error_code ec;
        for (const auto& root : roots) {
            if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) continue;
            auto opts = fs::directory_options::skip_permission_denied;
            for (fs::recursive_directory_iterator it(root, opts, ec), end; it != end && all.size() < 4000; it.increment(ec)) {
                if (ec) { ec.clear(); continue; }
                if (it.depth() > 6) { it.disable_recursion_pending(); continue; }
                if (!it->is_regular_file(ec)) continue;
                const std::string ext = lowerStr(it->path().extension().string());
                if (ext != ".ttf" && ext != ".otf") continue;
                const std::string stem = lowerStr(it->path().stem().string());
                if (stem.find("emoji") != std::string::npos || stem.find("symbol") != std::string::npos ||
                    stem.find("dingbat") != std::string::npos || stem.find("math") != std::string::npos ||
                    stem.find("braille") != std::string::npos || stem.find("awesome") != std::string::npos ||
                    stem.find("marvosym") != std::string::npos) continue;
                all.push_back({it->path().string(), stem});
            }
        }

        auto isItalic = [](const std::string& s) {
            return s.find("italic") != std::string::npos || s.find("oblique") != std::string::npos ||
                   s.ends_with("it") || s.ends_with("-i") || s.ends_with("_i");
        };
        auto isBold = [](const std::string& s) {
            return s.find("bold") != std::string::npos || s.ends_with("bd") ||
                   s.ends_with("-b") || s.ends_with("_b") || s.find("semibold") != std::string::npos;
        };
        auto isNarrowOrMono = [](const std::string& s) {
            return s.find("mono") != std::string::npos || s.find("condensed") != std::string::npos ||
                   s.find("narrow") != std::string::npos || s.find("thin") != std::string::npos ||
                   s.find("light") != std::string::npos || s.find("extralight") != std::string::npos ||
                   s.find("hairline") != std::string::npos || s.find("black") != std::string::npos;
        };
        auto isVariable = [](const std::string& s) {
            return s.find("vf") != std::string::npos || s.find("variable") != std::string::npos ||
                   s.find("flex") != std::string::npos;
        };

#ifdef __ANDROID__
        // On Android 12-15 / HyperOS, some system fonts (variable fonts or CJK subsets) fail stb_truetype or miss
        // Portuguese accented glyphs, causing a silent fallback to raylib's blurry 10px bitmap default font.
        // Probe candidate files once with a 2-glyph check ('A' and 'ã') so only crisp, PT-BR-capable TTFs are picked.
        std::unordered_map<std::string, bool> probeCache;
        auto probeFont = [&](const std::string& path) -> bool {
            if (path.empty()) return false;
            if (auto it = probeCache.find(path); it != probeCache.end()) return it->second;
            int probeCps[2] = { 'A', 0x00E3 }; // 'A' and 'ã'
            Font f = LoadFontEx(path.c_str(), 28, probeCps, 2);
            const unsigned defId = GetFontDefault().texture.id;
            const bool ok = (f.texture.id != 0 && f.texture.id != defId && f.glyphCount >= 2 && f.recs &&
                             f.recs[0].width > 1.0f && f.recs[1].width > 1.0f);
            if (f.texture.id != 0 && f.texture.id != defId) UnloadFont(f);
            probeCache.emplace(path, ok);
            return ok;
        };
#endif

        auto findFamily = [&](std::initializer_list<const char*> tokens) -> LinuxFontPair {
            for (const char* tok : tokens) {
                for (int allowVar = 0; allowVar < 2; ++allowVar) {
                    std::string reg, bld;
                    for (const auto& e : all) {
                        if (e.stem.find(tok) == std::string::npos) continue;
                        if (isItalic(e.stem) || isNarrowOrMono(e.stem)) continue;
                        if (allowVar == 0 && isVariable(e.stem)) continue;
#ifdef __ANDROID__
                        if (!probeFont(e.path)) continue;
#endif
                        if (isBold(e.stem)) {
                            if (bld.empty() || e.stem.size() < fs::path(bld).stem().string().size()) bld = e.path;
                        } else {
                            if (reg.empty() || e.stem.size() < fs::path(reg).stem().string().size()) reg = e.path;
                        }
                    }
                    if (!reg.empty()) return {reg, bld.empty() ? reg : bld};
                    if (!bld.empty()) return {bld, bld};
                }
            }
            return {};
        };

        LinuxFontPair anyFallback;
        for (int allowVar = 0; allowVar < 2 && anyFallback.regular.empty(); ++allowVar) {
            for (const auto& e : all) {
                if (isItalic(e.stem) || isNarrowOrMono(e.stem)) continue;
                if (allowVar == 0 && isVariable(e.stem)) continue;
#ifdef __ANDROID__
                if (!probeFont(e.path)) continue;
#endif
                if (!isBold(e.stem) && anyFallback.regular.empty()) anyFallback.regular = e.path;
                if (isBold(e.stem) && anyFallback.bold.empty()) anyFallback.bold = e.path;
                if (!anyFallback.regular.empty() && !anyFallback.bold.empty()) break;
            }
        }
#ifdef __ANDROID__
        if (anyFallback.regular.empty()) {
            for (const auto& e : all) {
                if (probeFont(e.path)) { anyFallback.regular = e.path; break; }
            }
        }
#else
        if (anyFallback.regular.empty() && !all.empty()) anyFallback.regular = all.front().path;
#endif
        if (anyFallback.bold.empty()) anyFallback.bold = anyFallback.regular;

        auto pick = [&](std::initializer_list<const char*> primary) {
            LinuxFontPair p = findFamily(primary);
            if (!p.regular.empty()) return p;
            p = findFamily({"robotostatic", "dejavusans", "liberationsans", "notosans", "ubuntu", "cantarell", "freesans", "arimo", "roboto", "droidsans", "opensans", "inter"});
            return !p.regular.empty() ? p : anyFallback;
        };

#ifdef __ANDROID__
        // Prefer crisp static sans-serif fonts with proper Regular + Bold weights over thin single-weight handwriting fonts
        out.faces[0] = pick({"robotostatic", "notosans", "roboto", "droidsans", "misans", "dejavusans"});
        out.faces[1] = pick({"notosans", "robotostatic", "roboto", "droidsans", "misans"});
        out.faces[2] = pick({"robotostatic", "roboto", "notosans", "misans", "droidsans"});
        out.faces[3] = pick({"droidsans", "robotostatic", "notosans", "roboto"});
        out.faces[4] = pick({"comic_sans", "comicneue", "comicrelief", "robotostatic", "notosans", "roboto", "droidsans", "misans"});
        out.card = pick({"comic_sans", "comicneue", "comicrelief", "robotostatic", "notosans", "roboto", "droidsans", "misans"});
#else
        out.faces[0] = pick({"verdana", "dejavusans", "bitstreamverasans", "freesans", "roboto", "notosans", "droidsans"});
        out.faces[1] = pick({"tahoma", "ubuntu", "cantarell", "adwaitasans", "dejavusans", "roboto", "notosans"});
        out.faces[2] = pick({"segoeui", "notosans", "inter", "roboto", "opensans", "cantarell", "droidsans"});
        out.faces[3] = pick({"arial", "liberationsans", "arimo", "carlito", "freesans", "roboto", "notosans"});
        out.faces[4] = pick({"comic_sans", "comicneue", "comicrelief", "comic", "comingsoon", "shantell", "patrickhand", "ubuntu", "notosans", "roboto", "dejavusans", "liberationsans"});
        out.card = pick({"comic_sans", "comicneue", "comicrelief", "comic", "comingsoon", "notosans", "roboto", "dejavusans", "liberationsans", "ubuntu", "freesans"});
#endif
        return out;
    }();
    return cat;
}

} // namespace
#endif

void setFontFace(int face) {
    constexpr int kFaces = 5;
    const int start = (face >= 0 && face < kFaces) ? face : 0;
    if (g_fontFaceLoaded && start == g_face) return;
    g_fontFaceLoaded = true;
    g_face = start;
    g_haveSystemFont = false;
#ifdef _WIN32
    namespace fs = std::filesystem;
    static const char* regular[kFaces] = {"C:/Windows/Fonts/verdana.ttf", "C:/Windows/Fonts/tahoma.ttf", "C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf",
                                          "C:/Windows/Fonts/comic.ttf"};
    static const char* bold[kFaces] = {"C:/Windows/Fonts/verdanab.ttf", "C:/Windows/Fonts/tahomabd.ttf", "C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf",
                                       "C:/Windows/Fonts/comicbd.ttf"};
    for (int k = 0; k < kFaces; ++k) {
        const int i = (start + k) % kFaces;
        std::error_code ec;
        if (fs::exists(regular[i], ec) && fs::exists(bold[i], ec)) {
            g_regularPath = regular[i];
            g_boldPath = bold[i];
            g_haveSystemFont = true;
            break;
        }
    }
#elif defined(__ANDROID__)
    g_androidActiveFace = -1;
    for (int k = 0; k < kFaces; ++k) {
        const int i = (start + k) % kFaces;
        if (ensureAndroidFaceLoaded(i)) {
            g_androidActiveFace = i;
            g_haveSystemFont = true;
            break;
        }
    }
#else
    const auto& cat = linuxFonts();
    for (int k = 0; k < kFaces; ++k) {
        const int i = (start + k) % kFaces;
        if (!cat.faces[static_cast<std::size_t>(i)].regular.empty()) {
            g_regularPath = cat.faces[static_cast<std::size_t>(i)].regular;
            g_boldPath = cat.faces[static_cast<std::size_t>(i)].bold;
            g_haveSystemFont = true;
            break;
        }
    }
#endif
    clearFonts();
}

void initFonts() {
    g_haveCardFont = false;
#ifdef _WIN32
    namespace fs = std::filesystem;
    const char* regOrder[] = {"C:/Windows/Fonts/comic.ttf", "C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"};
    const char* boldOrder[] = {"C:/Windows/Fonts/comicbd.ttf", "C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf"};
    for (int i = 0; i < 3; ++i) {
        std::error_code ec;
        if (fs::exists(regOrder[i], ec) && fs::exists(boldOrder[i], ec)) {
            g_cardRegularPath = regOrder[i];
            g_cardBoldPath = boldOrder[i];
            g_haveCardFont = true;
            break;
        }
    }
#elif defined(__ANDROID__)
    g_androidCardFace = -1;
    for (const int face : {4, 2, 3, 0, 1}) {
        if (ensureAndroidFaceLoaded(face)) {
            g_androidCardFace = face;
            g_haveCardFont = true;
            break;
        }
    }
#else
    const auto& cat = linuxFonts();
    if (!cat.card.regular.empty()) {
        g_cardRegularPath = cat.card.regular;
        g_cardBoldPath = cat.card.bold;
        g_haveCardFont = true;
    }
#endif
    setFontFace(4);
}

void unloadFonts() {
    clearFonts();
    clearCardFonts();
    flushRetiredFonts();
}

float textWidth(const std::string& s, float size, bool bold) {
    std::uint64_t key = 1469598103934665603ULL ^ (bold ? 0x9Eu : 0x31u);
    for (const unsigned char c : s) { key ^= c; key *= 1099511628211ULL; }
    std::uint32_t sizeBits;
    std::memcpy(&sizeBits, &size, sizeof sizeBits);
    key ^= static_cast<std::uint64_t>(sizeBits) * 0x9E3779B97F4A7C15ULL;
    key *= 1099511628211ULL;
    const auto hit = g_widths.find(key);
    if (hit != g_widths.end()) return hit->second;
    const Font& f = fontFor(size, bold);
    const float w = MeasureTextEx(f, s.c_str(), size, kSpacing).x;
    if (g_widths.size() > 8000) g_widths.clear();
    g_widths.emplace(key, w);
    return w;
}

void warmFonts(const std::vector<std::pair<float, bool>>& sizes) {
    for (const auto& [size, bold] : sizes) fontFor(size, bold);
}

void pumpFonts(int count) {
    while (count-- > 0 && !g_rewarm.empty()) {
        const auto [size100, bold] = g_rewarm.back();
        g_rewarm.pop_back();
        fontFor(static_cast<float>(size100) / 100.0f, bold);
    }
}

std::vector<std::pair<float, bool>> fontSizesUsed() {
    std::vector<std::pair<float, bool>> out;
    for (const auto& [size100, bold] : g_used) out.emplace_back(static_cast<float>(size100) / 100.0f, bold);
    return out;
}

void text(const std::string& s, float x, float y, float size, Color c, bool bold) {
    // Snap to whole window pixels so glyphs are not resampled.
    const float px = std::round((x * g_scale)) / g_scale;
    const float py = std::round((y * g_scale)) / g_scale;
    DrawTextEx(fontFor(size, bold), s.c_str(), Vector2{px, py}, size, kSpacing, c);
}

void textCentered(const std::string& s, float cx, float y, float size, Color c, bool bold) {
    text(s, cx - textWidth(s, size, bold) / 2, y, size, c, bold);
}

void textRight(const std::string& s, float rx, float y, float size, Color c, bool bold) {
    text(s, rx - textWidth(s, size, bold), y, size, c, bold);
}

void textShadow(const std::string& s, float cx, float y, float size, Color c, bool bold) {
    textCentered(s, cx + size * 0.04f, y + size * 0.06f, size, Fade(BLACK, 0.5f * (static_cast<float>(c.a) / 255.0f)), bold);
    textCentered(s, cx, y, size, c, bold);
}

void textOutlined(const std::string& s, float x, float y, float size, Color fill, Color outline, float thick, bool bold) {
    // 8 copies on a ring, or 4 when the lettering is small (and always 4 cardinal passes on Android to halve glyph draw volume)
    static const float kRing[8][2] = {{1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f}, {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}};
#ifdef __ANDROID__
    const int step = 2;
#else
    const int step = size < 13.0f ? 2 : 1;
#endif
    outline.a = static_cast<unsigned char>(static_cast<float>(outline.a) * (static_cast<float>(fill.a) / 255.0f));
    const Font& f = fontFor(size, bold);
    const char* cs = s.c_str();
    const float invScale = 1.0f / g_scale;
    for (int i = 0; i < 8; i += step) {
        const float px = std::round((x + kRing[i][0] * thick) * g_scale) * invScale;
        const float py = std::round((y + kRing[i][1] * thick) * g_scale) * invScale;
        DrawTextEx(f, cs, Vector2{px, py}, size, kSpacing, outline);
    }
    const float px = std::round(x * g_scale) * invScale;
    const float py = std::round(y * g_scale) * invScale;
    DrawTextEx(f, cs, Vector2{px, py}, size, kSpacing, fill);
}

void textOutlinedCentered(const std::string& s, float cx, float y, float size, Color fill, Color outline, float thick, bool bold) {
    textOutlined(s, cx - textWidth(s, size, bold) / 2, y, size, fill, outline, thick, bold);
}

std::vector<std::string> wrap(const std::string& s, float maxWidth, float size, bool bold) {
    std::vector<std::string> lines;
    std::istringstream words(s);
    std::string word, line;
    while (words >> word) {
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(candidate, size, bold) > maxWidth) {
            lines.push_back(line);
            line = word;
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

std::string fitWithEllipsis(const std::string& s, float maxWidth, float size, bool bold) {
    std::uint64_t key = 1469598103934665603ULL ^ (bold ? 0x7Fu : 0x25u);
    for (const unsigned char c : s) { key ^= c; key *= 1099511628211ULL; }
    key ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(std::lround(maxWidth * 2.0f))) * 0x9E3779B97F4A7C15ULL;
    key ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(std::lround(size * 20.0f))) << 24;
    if (const auto hit = g_fitCache.find(key); hit != g_fitCache.end()) return hit->second;
    std::string out;
    if (textWidth(s, size, bold) <= maxWidth) {
        out = s;
    } else {
        std::string cut = s;
        out = "…";
        while (!cut.empty()) {
            do { cut.pop_back(); } while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80);
            if (textWidth(cut + "…", size, bold) <= maxWidth) { out = cut + "…"; break; }
        }
    }
    if (g_fitCache.size() > 2048) g_fitCache.clear();
    g_fitCache.emplace(key, out);
    return out;
}

float wrapped(const std::string& s, float x, float y, float maxWidth, float size, Color c, int maxLines, bool bold) {
    auto lines = wrap(s, maxWidth, size, bold);
    const float step = size * 1.24f;
    int n = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (n >= maxLines) break;
        std::string line = lines[i];
        if (n == maxLines - 1 && i + 1 < lines.size()) line = fitWithEllipsis(line + " …", maxWidth, size, bold);
        text(line, x, y + step * static_cast<float>(n), size, c, bold);
        ++n;
    }
    return step * static_cast<float>(n);
}

float cardTextWidth(const std::string& s, float size, bool bold) {
    if (s.empty()) return 0.0f;
    std::uint64_t key = 1469598103934665603ULL ^ (bold ? 0x9Eu : 0x31u);
    for (const unsigned char c : s) { key ^= c; key *= 1099511628211ULL; }
    std::uint32_t sizeBits = 0;
    std::memcpy(&sizeBits, &size, sizeof sizeBits);
    key ^= static_cast<std::uint64_t>(sizeBits) * 0x9E3779B97F4A7C15ULL;
    key ^= static_cast<std::uint64_t>(std::clamp(static_cast<int>(std::lround(size * g_scale)), 7, 128)) << 40;
    const auto hit = g_cardWidths.find(key);
    if (hit != g_cardWidths.end()) return hit->second;
    const Font& f = cardFontFor(size, bold);
    const float w = MeasureTextEx(f, s.c_str(), size, kCardSpacing).x;
    if (g_cardWidths.size() > 16000) g_cardWidths.clear();
    g_cardWidths.emplace(key, w);
    return w;
}

float cardTextHeight(const std::string& /*s*/, float size, bool bold) {
    const int key = std::clamp(static_cast<int>(std::lround(size * 100.0f)), 100, 16000) * 2 + (bold ? 1 : 0);
    if (const auto hit = g_cardHeights.find(key); hit != g_cardHeights.end()) return hit->second;
    const Font& f = cardFontFor(size, bold);
    const float h = MeasureTextEx(f, "Ag", size, kCardSpacing).y;
    if (g_cardHeights.size() > 512) g_cardHeights.clear();
    g_cardHeights.emplace(key, h);
    return h;
}

void cardTextCenteredAt(const std::string& s, float cx, float cy, float size, Color c, float rotDeg, bool bold) {
    if (s.empty()) return;
    const Font& f = cardFontFor(size, bold);
    const float mw = cardTextWidth(s, size, bold);
    const float mh = cardTextHeight(s, size, bold);
    Vector2 pos{cx, cy};
    if (std::fabs(rotDeg) < 0.01f && g_scale > 0.01f) {
        pos.x = std::round((cx - mw * 0.5f) * g_scale) / g_scale + mw * 0.5f;
        pos.y = std::round((cy - mh * 0.5f) * g_scale) / g_scale + mh * 0.5f;
    }
    DrawTextPro(f, s.c_str(), pos, Vector2{mw * 0.5f, mh * 0.5f}, rotDeg, size, kCardSpacing, c);
}

void cardTextRotatedAt(const std::string& s, Vector2 pivot, Vector2 origin, float size, float rotDeg, Color c, bool bold) {
    if (s.empty()) return;
    const Font& f = cardFontFor(size, bold);
    DrawTextPro(f, s.c_str(), pivot, origin, rotDeg, size, kCardSpacing, c);
}

// ---------------------------------------------------------------- backgrounds and icons

void setAmbient(Color top, Color bottom) {
    g_hasAmbient = true;
    g_ambientTop = top;
    g_ambientBottom = bottom;
}

void clearAmbient() {
    g_hasAmbient = false;
    g_ambientTop = Color{70, 90, 170, 255};
    g_ambientBottom = Color{150, 80, 170, 255};
}

void screenBackground() {
    const Vector2 fb = framebufferSize();
    const int w = static_cast<int>(fb.x), h = static_cast<int>(fb.y);
    DrawRectangleGradientV(0, 0, w, h, pal().bgTop, pal().bgBottom);
    const float t = static_cast<float>(GetTime());
    const float strength = g_hasAmbient ? 0.26f : 0.18f;
    DrawCircleGradient(static_cast<int>(w * (0.18f + 0.03f * std::sin(t * 0.13f))), static_cast<int>(h * 0.2f), static_cast<float>(h) * 0.65f,
                       Fade(g_ambientTop, strength), Fade(g_ambientTop, 0.0f));
    DrawCircleGradient(static_cast<int>(w * (0.85f + 0.03f * std::cos(t * 0.11f))), static_cast<int>(h * 0.85f), static_cast<float>(h) * 0.6f,
                       Fade(g_ambientBottom, strength * 0.85f), Fade(g_ambientBottom, 0.0f));
    if (g_hasAmbient) {
        DrawRectangleGradientV(0, 0, w, h / 2, Fade(g_ambientTop, 0.10f), Fade(g_ambientTop, 0.0f));
        DrawRectangleGradientV(0, h / 2, w, h - h / 2, Fade(g_ambientBottom, 0.0f), Fade(g_ambientBottom, 0.12f));
    }
    // vignette
    const int band = h / 6;
    DrawRectangleGradientV(0, 0, w, band, Fade(BLACK, 0.35f), Fade(BLACK, 0.0f));
    DrawRectangleGradientV(0, h - band, w, band, Fade(BLACK, 0.0f), Fade(BLACK, 0.4f));
}

void panel(Rectangle r, Color fill, float roundness, bool shadow) {
    if (skin() == Skin::Cabin) {   // a match: dark wood with the ink outline of the table and a warm inner bevel
        const float rad = std::clamp(std::min(r.width, r.height) * roundness * 0.9f, 6.0f, 16.0f);
        plank(r, Plank::Dark, rad, shadow);
        if (r.width > 40 && r.height > 40) {
            const Rectangle inner{r.x + 3.5f, r.y + 3.5f, r.width - 7.0f, r.height - 7.0f};
            const float inRound = std::min(1.0f, std::max(0.02f, (rad - 3.0f) * 2.0f / std::max(1.0f, std::min(inner.width, inner.height))));
            DrawRectangleRoundedLinesEx(inner, inRound, 10, 1.0f, Fade(cabin().gold, 0.20f));
        }
        return;
    }
    const float rad = std::clamp(std::min(r.width, r.height) * roundness * 0.65f, 8.0f, 20.0f);
    const Color ink{28, 16, 44, 255};
    if (shadow) {
        fillRounded(Rectangle{r.x + 2.0f, r.y + 8.0f, r.width, r.height}, rad + 2.0f, Fade(Color{14, 6, 26, 255}, 0.34f), Fade(Color{14, 6, 26, 255}, 0.34f));
        fillRounded(Rectangle{r.x + 1.0f, r.y + 4.0f, r.width, r.height}, rad + 1.0f, Fade(Color{14, 6, 26, 255}, 0.26f), Fade(Color{14, 6, 26, 255}, 0.26f));
    }
    fillRounded(Rectangle{r.x - 2.6f, r.y - 2.6f, r.width + 5.2f, r.height + 5.2f}, rad + 2.6f, ink, ink);
    const Color top = mixColor(fill, Color{78, 56, 104, fill.a}, 0.32f);
    const Color bot = mixColor(fill, Color{24, 16, 36, fill.a}, 0.38f);
    fillRounded(r, rad, top, bot);
    if (r.height >= 28 && r.width >= 40) {
        fillRounded(Rectangle{r.x + 2.5f, r.y + 2.0f, r.width - 5.0f, std::min(28.0f, r.height * 0.22f)}, std::max(2.0f, rad - 2.0f),
                    Fade(WHITE, 0.09f), Fade(WHITE, 0.0f));
        const Rectangle inner{r.x + 1.5f, r.y + 1.5f, r.width - 3.0f, r.height - 3.0f};
        const float inRound = std::min(1.0f, std::max(0.02f, rad * 2.0f / std::max(1.0f, std::min(inner.width, inner.height))));
        DrawRectangleRoundedLinesEx(inner, inRound, 12, 1.2f, Fade(Color{255, 224, 152, 255}, 0.16f));
    }
}

void heart(float cx, float cy, float size, Color c) {
    const float r = size * 0.27f;
    DrawCircleV(Vector2{cx - r, cy - r * 0.5f}, r, c);
    DrawCircleV(Vector2{cx + r, cy - r * 0.5f}, r, c);
    DrawTriangle(Vector2{cx - size * 0.52f, cy - r * 0.1f}, Vector2{cx, cy + size * 0.5f}, Vector2{cx + size * 0.52f, cy - r * 0.1f}, c);
}

void swordIcon(float cx, float cy, float size, Color c) {
    const float s = size / 2;
    DrawLineEx(Vector2{cx - s * 0.75f, cy + s * 0.75f}, Vector2{cx + s * 0.8f, cy - s * 0.8f}, size * 0.16f, c);
    DrawLineEx(Vector2{cx - s * 0.55f, cy + s * 0.15f}, Vector2{cx - s * 0.15f, cy + s * 0.55f}, size * 0.16f, c);
    DrawCircleV(Vector2{cx - s * 0.82f, cy + s * 0.82f}, size * 0.11f, c);
}

void shieldIcon(float cx, float cy, float size, Color c) {
    const float s = size / 2;
    DrawRectangleRounded(Rectangle{cx - s * 0.8f, cy - s * 0.85f, s * 1.6f, s * 1.0f}, 0.25f, 6, c);
    DrawTriangle(Vector2{cx - s * 0.8f, cy + s * 0.05f}, Vector2{cx, cy + s * 0.95f}, Vector2{cx + s * 0.8f, cy + s * 0.05f}, c);
}

void cardsIcon(float cx, float cy, float size, Color c) {
    const float w = size * 0.55f, h = size * 0.75f;
    DrawRectangleRounded(Rectangle{cx - w * 0.8f, cy - h * 0.55f, w, h}, 0.2f, 4, Fade(c, 0.55f));
    DrawRectangleRounded(Rectangle{cx - w * 0.3f, cy - h * 0.45f, w, h}, 0.2f, 4, c);
}

void discardIcon(float cx, float cy, float size, Color c) {
    const float w = size * 0.6f, h = size * 0.8f;
    DrawRectangleRoundedLinesEx(Rectangle{cx - w / 2, cy - h / 2, w, h}, 0.2f, 4, size * 0.09f, c);
    DrawLineEx(Vector2{cx - w * 0.25f, cy - h * 0.2f}, Vector2{cx + w * 0.25f, cy + h * 0.2f}, size * 0.09f, c);
    DrawLineEx(Vector2{cx + w * 0.25f, cy - h * 0.2f}, Vector2{cx - w * 0.25f, cy + h * 0.2f}, size * 0.09f, c);
}

void gearIcon(float cx, float cy, float size, Color c, float rotDeg) {
    const float r = size * 0.32f;
    const float baseRad = rotDeg * DEG2RAD;
    for (int i = 0; i < 8; ++i) {
        const float a = baseRad + static_cast<float>(i) * PI / 4.0f;
        DrawLineEx(Vector2{cx + std::cos(a) * r * 0.6f, cy + std::sin(a) * r * 0.6f}, Vector2{cx + std::cos(a) * r * 1.45f, cy + std::sin(a) * r * 1.45f},
                   size * 0.16f, c);
    }
    DrawCircleV(Vector2{cx, cy}, r * 1.05f, c);
    DrawCircleV(Vector2{cx, cy}, r * 0.45f, skin() == Skin::Cabin ? Color{144, 102, 66, 255} : pal().panel);
}

void arrow(Vector2 from, Vector2 to, float thickness, Color c) {
    DrawLineEx(from, to, thickness, c);
    const float ang = std::atan2(to.y - from.y, to.x - from.x);
    const float head = thickness * 3.2f;
    const Vector2 left{to.x - head * std::cos(ang - 0.5f), to.y - head * std::sin(ang - 0.5f)};
    const Vector2 right{to.x - head * std::cos(ang + 0.5f), to.y - head * std::sin(ang + 0.5f)};
    DrawTriangle(to, left, right, c);
    DrawTriangle(to, right, left, c);
}

// ---------------------------------------------------------------- widgets

bool button(Rectangle r, const std::string& label, bool enabled, ButtonStyle style, float fontSize, bool hot) {
    const Palette& p = pal();
    const bool hover = enabled && mouseIn(r);
    const bool down = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const std::uint64_t key = widgetKey(r, label);
    const float ht = stepWidgetAnim(g_widgetHover, key, hover ? 1.0f : 0.0f, 18.0f);
    const float pt = stepWidgetAnim(g_widgetPress, key, down ? 1.0f : 0.0f, 26.0f);

    if (skin() == Skin::Cabin) {   // wooden / candy-gold sign with ink outline, bevel lift, and tactile press
        Rectangle d = r;
        d.y += -1.0f * ht + 1.8f * pt;
        const float rad = std::clamp(d.height * 0.32f, 5.0f, 12.0f);
        Plank kind = Plank::Wood;
        switch (style) {
            case ButtonStyle::Primary: kind = Plank::Gold; break;
            case ButtonStyle::Secondary: kind = Plank::Wood; break;
            case ButtonStyle::Danger: kind = Plank::Berry; break;
            case ButtonStyle::Ghost: kind = Plank::Dark; break;
        }
        if (!enabled) kind = Plank::Dark;
        plank(d, kind, rad, enabled);
        if (ht > 0.01f) {
            fillRounded(d, rad, Fade(WHITE, 0.24f * ht), Fade(WHITE, 0.06f * ht));
            plankRing(d, rad, Fade(cabin().gold, 0.58f * ht), 1.8f);
        }
        if (hot && enabled) {
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 4.2f);
            plankRing(d, rad, Fade(cabin().gold, 0.35f + 0.58f * pulse), 2.0f);
        }
        const std::string shown = fitWithEllipsis(label, d.width - 14, fontSize, true);
        signLabel(shown, d, fontSize, kind, true, enabled ? Color{0, 0, 0, 0} : Color{196, 176, 146, 255});
        const bool clicked = hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if (clicked && g_click) g_click();
        return clicked;
    }

    // Menu / Setup / Settings / Rules / Lobby / DeckList: cohesive Adventure Time twilight-plum & sunny-gold 3D cartoon buttons
    const Color ink{32, 18, 48, 255};
    Color top{}, bot{}, lip{}, textColor{}, rimColor{};
    bool outlineText = false;
    switch (style) {
        case ButtonStyle::Primary:
            top = Color{255, 226, 122, 255};
            bot = Color{242, 174, 52, 255};
            lip = Color{186, 114, 24, 255};
            textColor = Color{44, 24, 14, 255};
            rimColor = Color{255, 245, 200, 255};
            break;
        case ButtonStyle::Secondary:
            top = Color{86, 64, 116, 255};
            bot = Color{58, 42, 82, 255};
            lip = Color{38, 26, 56, 255};
            textColor = Color{255, 247, 234, 255};
            rimColor = Color{216, 186, 246, 255};
            break;
        case ButtonStyle::Danger:
            top = Color{246, 112, 106, 255};
            bot = Color{196, 54, 66, 255};
            lip = Color{134, 30, 42, 255};
            textColor = Color{255, 248, 244, 255};
            rimColor = Color{255, 198, 192, 255};
            outlineText = true;
            break;
        case ButtonStyle::Ghost:
            top = Color{52, 38, 72, 224};
            bot = Color{36, 25, 52, 232};
            lip = Color{24, 16, 38, 220};
            textColor = Color{244, 234, 252, 255};
            rimColor = p.gold;
            break;
    }
    if (!enabled) {
        top = Color{56, 48, 68, 235};
        bot = Color{42, 35, 52, 235};
        lip = Color{30, 24, 38, 235};
        textColor = Color{154, 144, 168, 255};
        rimColor = Color{110, 98, 126, 120};
        outlineText = false;
    } else {
        if (ht > 0.005f) {
            top = mixColor(top, WHITE, 0.16f * ht);
            bot = mixColor(bot, WHITE, 0.11f * ht);
        }
        if (pt > 0.005f) {
            top = mixColor(top, BLACK, 0.10f * pt);
            bot = mixColor(bot, BLACK, 0.08f * pt);
        }
    }

    const float rad = std::clamp(r.height * 0.34f, 6.0f, 14.0f);
    const float liftY = enabled ? (-1.8f * ht + 2.4f * pt) : 0.0f;
    const Rectangle d{r.x, r.y + liftY, r.width, r.height};
    const float lipH = (enabled && style != ButtonStyle::Ghost) ? (3.0f * (1.0f - pt * 0.78f)) : 0.0f;

    // Grounded soft shadow
    if (enabled) {
        const float shY = 5.0f + 1.8f * ht - 2.6f * pt;
        fillRounded(Rectangle{r.x + 1.0f, r.y + shY, r.width, r.height}, rad + 1.5f,
                    Fade(Color{14, 6, 26, 255}, 0.34f + 0.10f * ht), Fade(Color{14, 6, 26, 255}, 0.34f + 0.10f * ht));
    }
    // Cartoon ink outer border encompassing face + 3D bottom lip
    const float stroke = style == ButtonStyle::Ghost ? 1.8f : 2.1f;
    fillRounded(Rectangle{d.x - stroke, d.y - stroke, d.width + stroke * 2.0f, d.height + lipH + stroke * 2.0f}, rad + stroke,
                style == ButtonStyle::Ghost ? mixColor(Color{132, 108, 162, 235}, p.gold, ht) : ink,
                style == ButtonStyle::Ghost ? mixColor(Color{104, 84, 134, 235}, p.gold, ht) : ink);
    // 3D lower thickness lip
    if (lipH > 0.3f) {
        fillRounded(Rectangle{d.x, d.y + lipH, d.width, d.height}, rad, lip, lip);
    }
    // Main gradient body
    fillRounded(d, rad, top, bot);
    // Top specular gloss strip
    if (enabled && d.height >= 16.0f && d.width >= 20.0f) {
        const float glossA = (style == ButtonStyle::Ghost ? 0.12f : 0.28f) + 0.10f * ht;
        fillRounded(Rectangle{d.x + 2.5f, d.y + 2.0f, d.width - 5.0f, d.height * 0.38f}, std::max(2.0f, rad - 2.0f),
                    Fade(WHITE, glossA), Fade(WHITE, 0.02f));
    }
    // Subtle hover highlight rim
    if (enabled && ht > 0.01f && style != ButtonStyle::Ghost) {
        const float roundFrac = std::min(1.0f, rad * 2.0f / std::max(1.0f, std::min(d.width, d.height)));
        DrawRectangleRoundedLinesEx(Rectangle{d.x + 1.0f, d.y + 1.0f, d.width - 2.0f, d.height - 2.0f}, roundFrac, 10, 1.4f,
                                    Fade(mixColor(rimColor, p.gold, 0.5f), 0.72f * ht));
    }
    // Breathing attention halo when `hot`
    if (hot && enabled) {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 4.2f);
        const Rectangle halo{d.x - 3.4f, d.y - 3.4f, d.width + 6.8f, d.height + lipH + 6.8f};
        const float roundFrac = std::min(1.0f, (rad + 3.4f) * 2.0f / std::max(1.0f, std::min(halo.width, halo.height)));
        DrawRectangleRoundedLinesEx(halo, roundFrac, 12, 2.0f, Fade(p.gold, 0.35f + 0.55f * pulse));
    }

    const std::string shown = fitWithEllipsis(label, d.width - 14, fontSize, true);
    const float ty = d.y + (d.height - fontSize * 1.24f) * 0.5f;
    if (outlineText) {
        textOutlinedCentered(shown, d.x + d.width * 0.5f, ty, fontSize, textColor, Color{58, 18, 28, 255}, std::max(1.0f, fontSize * 0.07f), true);
    } else if (style == ButtonStyle::Secondary && enabled) {
        textCentered(shown, d.x + d.width * 0.5f + 0.8f, ty + 1.2f, fontSize, Fade(ink, 0.55f), true);
        textCentered(shown, d.x + d.width * 0.5f, ty, fontSize, textColor, true);
    } else {
        textCentered(shown, d.x + d.width * 0.5f, ty, fontSize, textColor, true);
    }
    const bool clicked = hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (clicked && g_click) g_click();
    return clicked;
}

bool toggle(Rectangle r, const std::string& label, bool& value) {
    const Palette& p = pal();
    const bool inCabin = skin() == Skin::Cabin;
    const Color ink = inCabin ? cabin().ink : Color{28, 16, 44, 255};
    const bool hover = mouseIn(r);
    const std::uint64_t key = widgetKey(r, "tgl_" + label);
    const float ht = stepWidgetAnim(g_widgetHover, key, hover ? 1.0f : 0.0f, 18.0f);
    const float vt = stepWidgetAnim(g_togglePos, key, value ? 1.0f : 0.0f, 16.0f);

    if (ht > 0.01f) {
        fillRounded(r, 10.0f, Fade(Color{255, 224, 150, 255}, 0.09f * ht), Fade(Color{255, 224, 150, 255}, 0.04f * ht));
    }
#if defined(__ANDROID__) || defined(CW_MOBILE_UI)
    constexpr float lblFs = 21.0f;
    constexpr float swW = 68.0f, swH = 34.0f;
    text(fitWithEllipsis(label, std::max(120.0f, r.width - swW - 32.0f), lblFs, false), r.x + 12, r.y + (r.height - lblFs * 1.18f) * 0.5f, lblFs, p.text);
    const Rectangle sw{r.x + r.width - swW - 10.0f, r.y + (r.height - swH) * 0.5f, swW, swH};
#else
    text(label, r.x + 12, r.y + (r.height - 20) / 2, 16, p.text);

    const Rectangle sw{r.x + r.width - 66, r.y + (r.height - 28) / 2, 54, 28};
#endif
    const float rad = sw.height * 0.5f;
    const Color offTop = inCabin ? Color{68, 48, 34, 255} : Color{32, 23, 46, 255};
    const Color offBot = inCabin ? Color{88, 64, 46, 255} : Color{46, 34, 66, 255};
    const Color onTop{106, 224, 134, 255};
    const Color onBot{60, 178, 96, 255};

    fillRounded(Rectangle{sw.x - 1.8f, sw.y - 1.8f, sw.width + 3.6f, sw.height + 3.6f}, rad + 1.8f,
                ht > 0.01f ? mixColor(ink, p.gold, 0.45f * ht) : ink, ht > 0.01f ? mixColor(ink, p.gold, 0.45f * ht) : ink);
    fillRounded(sw, rad, mixColor(offTop, onTop, vt), mixColor(offBot, onBot, vt));
    fillRounded(Rectangle{sw.x + 3.0f, sw.y + 2.0f, sw.width - 6.0f, sw.height * 0.38f}, rad * 0.6f,
                Fade(WHITE, 0.16f + 0.12f * vt), Fade(WHITE, 0.0f));

    const float knobPad = sw.height * 0.5f;
    const float knobX = (sw.x + knobPad) + (sw.width - knobPad * 2.0f) * vt;
    const float knobY = sw.y + sw.height * 0.5f;
    const float knobR = sw.height * 0.375f + 0.8f * ht;
    DrawCircleV(Vector2{knobX + 0.8f, knobY + 1.8f}, knobR + 0.8f, Fade(BLACK, 0.34f));
    DrawCircleV(Vector2{knobX, knobY}, knobR + 1.6f, ink);
    DrawCircleV(Vector2{knobX, knobY}, knobR, Color{255, 249, 236, 255});
    DrawCircleV(Vector2{knobX - knobR * 0.28f, knobY - knobR * 0.30f}, knobR * 0.32f, WHITE);

    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        value = !value;
        if (g_click) g_click();
        return true;
    }
    return false;
}

bool selector(Rectangle r, const std::string& label, const std::vector<std::string>& options, int& index) {
    const Palette& p = pal();
    if (options.empty()) return false;
    index = std::clamp(index, 0, static_cast<int>(options.size()) - 1);
    const bool inCabin = skin() == Skin::Cabin;
    const Color ink = inCabin ? cabin().ink : Color{28, 16, 44, 255};
    const bool rowHover = mouseIn(r);
    const std::uint64_t key = widgetKey(r, "sel_" + label);
    const float ht = stepWidgetAnim(g_widgetHover, key, rowHover ? 1.0f : 0.0f, 18.0f);

    if (ht > 0.01f) {
        fillRounded(r, 10.0f, Fade(Color{255, 224, 150, 255}, 0.09f * ht), Fade(Color{255, 224, 150, 255}, 0.04f * ht));
    }
#if defined(__ANDROID__) || defined(CW_MOBILE_UI)
    constexpr float lblFs = 21.0f, valFs = 19.0f;
    const float w = std::clamp(r.width * 0.48f, 270.0f, 348.0f);
    const float boxH = std::min(r.height - 4.0f, 44.0f);
    const float capW = 46.0f;
    text(fitWithEllipsis(label, std::max(100.0f, r.width - w - 28.0f), lblFs, false), r.x + 12, r.y + (r.height - lblFs * 1.18f) * 0.5f, lblFs, p.text);
    const Rectangle box{r.x + r.width - w - 10, r.y + (r.height - boxH) * 0.5f, w, boxH};
#else
    constexpr float valFs = 15.5f;
    const float capW = 32.0f;
    text(label, r.x + 12, r.y + (r.height - 20) / 2, 16, p.text);

    const float w = 244.0f;
    const Rectangle box{r.x + r.width - w - 10, r.y + (r.height - 34) / 2, w, 34};
#endif
    const float rad = 10.0f;
    const Color wellTop = inCabin ? Color{56, 40, 28, 255} : Color{26, 18, 40, 255};
    const Color wellBot = inCabin ? Color{76, 54, 38, 255} : Color{38, 27, 56, 255};
    fillRounded(Rectangle{box.x - 1.8f, box.y - 1.8f, box.width + 3.6f, box.height + 3.6f}, rad + 1.8f,
                ht > 0.01f ? mixColor(ink, p.gold, 0.38f * ht) : ink, ht > 0.01f ? mixColor(ink, p.gold, 0.38f * ht) : ink);
    fillRounded(box, rad, wellTop, wellBot);

    const Rectangle left{box.x + 3.0f, box.y + 3.0f, capW, box.height - 6.0f};
    const Rectangle right{box.x + box.width - capW - 3.0f, box.y + 3.0f, capW, box.height - 6.0f};
    const bool hl = mouseIn(left), hr = mouseIn(right);
    const bool dl = hl && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const bool dr = hr && IsMouseButtonDown(MOUSE_BUTTON_LEFT);

    auto drawCap = [&](Rectangle cap, bool capHover, bool capDown, bool isLeft) {
        if (capDown) cap.y += 1.0f;
        const Color cTop = capHover ? Color{255, 220, 110, 255} : (inCabin ? Color{122, 86, 56, 255} : Color{74, 54, 102, 255});
        const Color cBot = capHover ? Color{234, 164, 46, 255} : (inCabin ? Color{88, 60, 40, 255} : Color{52, 37, 74, 255});
        fillRounded(cap, 7.0f, cTop, cBot);
        const Color arrowCol = capHover ? Color{40, 22, 14, 255} : Color{255, 245, 224, 255};
        const float cx = cap.x + cap.width * 0.5f;
        const float cy = cap.y + cap.height * 0.5f;
        const float dir = isLeft ? -1.0f : 1.0f;
        DrawLineEx(Vector2{cx - dir * 3.5f, cy - 6.5f}, Vector2{cx + dir * 4.0f, cy}, 2.6f, arrowCol);
        DrawLineEx(Vector2{cx + dir * 4.0f, cy}, Vector2{cx - dir * 3.5f, cy + 6.5f}, 2.6f, arrowCol);
    };
    drawCap(left, hl, dl, true);
    drawCap(right, hr, dr, false);

    textCentered(fitWithEllipsis(options[static_cast<std::size_t>(index)], w - capW * 2.0f - 16.0f, valFs, true), box.x + box.width * 0.5f, box.y + (box.height - valFs * 1.18f) * 0.5f, valFs, p.text, true);

    bool changed = false;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hl) { index = (index + static_cast<int>(options.size()) - 1) % static_cast<int>(options.size()); changed = true; }
        if (hr) { index = (index + 1) % static_cast<int>(options.size()); changed = true; }
        if (changed && g_click) g_click();
    }
    return changed;
}

bool slider(Rectangle r, const std::string& label, float& value) {
    const Palette& p = pal();
    const bool inCabin = skin() == Skin::Cabin;
    const Color ink = inCabin ? cabin().ink : Color{28, 16, 44, 255};
    const bool rowHover = mouseIn(r);
    const std::uint64_t key = widgetKey(r, "sld_" + label);
    const float ht = stepWidgetAnim(g_widgetHover, key, rowHover ? 1.0f : 0.0f, 18.0f);

    if (ht > 0.01f) {
        fillRounded(r, 10.0f, Fade(Color{255, 224, 150, 255}, 0.09f * ht), Fade(Color{255, 224, 150, 255}, 0.04f * ht));
    }
#if defined(__ANDROID__) || defined(CW_MOBILE_UI)
    constexpr float lblFs = 21.0f, pctFs = 19.5f;
    const float w = std::clamp(r.width * 0.48f, 270.0f, 348.0f);
    const float trackH = 14.0f, baseKr = 13.5f;
    text(fitWithEllipsis(label, std::max(100.0f, r.width - w - 28.0f), lblFs, false), r.x + 12, r.y + (r.height - lblFs * 1.18f) * 0.5f, lblFs, p.text);
    const Rectangle track{r.x + r.width - w - 10, r.y + r.height * 0.5f - trackH * 0.5f, w - 68.0f, trackH};
#else
    constexpr float pctFs = 15.5f;
    const float w = 244.0f, baseKr = 9.5f;
    text(label, r.x + 12, r.y + (r.height - 20) / 2, 16, p.text);

    const Rectangle track{r.x + r.width - w - 10, r.y + r.height * 0.5f - 5.0f, w - 56.0f, 10.0f};
#endif
    const Rectangle hit{track.x - 14, r.y, track.width + 28, r.height};
    const bool dragging = mouseIn(hit) && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const float trackRad = track.height * 0.5f;

    fillRounded(Rectangle{track.x - 1.6f, track.y - 1.6f, track.width + 3.2f, track.height + 3.2f}, trackRad + 1.6f, ink, ink);
    fillRounded(track, trackRad, inCabin ? Color{56, 40, 28, 255} : Color{26, 18, 40, 255}, inCabin ? Color{78, 56, 40, 255} : Color{40, 29, 58, 255});
    if (value > 0.005f) {
        const float fw = std::max(track.height, track.width * value);
        fillRounded(Rectangle{track.x, track.y, fw, track.height}, trackRad, Color{255, 224, 114, 255}, Color{238, 168, 46, 255});
        fillRounded(Rectangle{track.x + 2.0f, track.y + 1.4f, std::max(2.0f, fw - 4.0f), track.height * 0.36f}, 2.0f, Fade(WHITE, 0.38f), Fade(WHITE, 0.0f));
    }
    const float kx = track.x + track.width * value;
    const float ky = track.y + track.height * 0.5f;
    const float kr = baseKr + (dragging ? 2.0f : 1.0f * ht);
    DrawCircleV(Vector2{kx + 0.8f, ky + 1.8f}, kr + 1.0f, Fade(BLACK, 0.35f));
    DrawCircleV(Vector2{kx, ky}, kr + 1.8f, ink);
    DrawCircleV(Vector2{kx, ky}, kr, dragging ? Color{255, 224, 118, 255} : Color{255, 248, 232, 255});
    DrawCircleV(Vector2{kx - kr * 0.28f, ky - kr * 0.28f}, kr * 0.32f, WHITE);

    textRight(std::to_string(static_cast<int>(std::lround(value * 100))) + "%", r.x + r.width - 10, r.y + (r.height - pctFs * 1.18f) * 0.5f, pctFs, p.gold, true);
    if (dragging) {
        const float v = std::clamp((mouse().x - track.x) / track.width, 0.0f, 1.0f);
        if (std::fabs(v - value) > 0.001f) {
            value = v;
            return true;
        }
    }
    return false;
}

void tooltip(const std::string& t, Vector2 anchor) {
    g_tooltip = t;
    g_tooltipAnchor = anchor;
    g_tooltipSet = true;
}

void flushTooltip() {
    if (!g_tooltipSet || g_tooltip.empty()) return;
    const Palette& p = pal();
    const float maxW = 300;
    const auto lines = wrap(g_tooltip, maxW, 15);
    float w = 0;
    for (const auto& l : lines) w = std::max(w, textWidth(l, 15));
    const float h = static_cast<float>(lines.size()) * 15 * 1.24f + 16;
    float x = g_tooltipAnchor.x + 16, y = g_tooltipAnchor.y - h - 8;
    if (x + w + 20 > kVirtualW - 4) x = kVirtualW - w - 24;
    if (y < 4) y = g_tooltipAnchor.y + 22;
    const Rectangle box{x, y, w + 20, h};
    if (skin() == Skin::Cabin) {   // a paper note
        plank(box, Plank::Paper, 8.0f, true);
        float py = box.y + 8;
        for (const auto& l : lines) {
            text(l, box.x + 10, py, 15, cabin().paperInk);
            py += 15 * 1.24f;
        }
        return;
    }
    fillRounded(Rectangle{box.x + 2, box.y + 5, box.width, box.height}, 10.0f, Fade(Color{14, 6, 26, 255}, 0.44f), Fade(Color{14, 6, 26, 255}, 0.44f));
    fillRounded(Rectangle{box.x - 1.8f, box.y - 1.8f, box.width + 3.6f, box.height + 3.6f}, 11.8f, Color{28, 16, 44, 255}, Color{28, 16, 44, 255});
    fillRounded(box, 10.0f, Color{42, 29, 60, 248}, Color{28, 19, 42, 248});
    DrawRectangleRoundedLinesEx(box, 0.22f, 8, 1.4f, Fade(p.gold, 0.65f));
    float ly = box.y + 8;
    for (const auto& l : lines) {
        text(l, box.x + 10, ly, 15, p.text);
        ly += 15 * 1.24f;
    }
}

void setClickSound(std::function<void()> fn) { g_click = std::move(fn); }
void setAnimationsEnabled(bool on) { g_animEnabled = on; }
bool animationsEnabled() { return g_animEnabled; }

float easeOutCubic(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

float easeInOutCubic(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

float easeOutBack(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    return 1.0f + c3 * std::pow(t - 1.0f, 3.0f) + c1 * std::pow(t - 1.0f, 2.0f);
}

float easeOutQuint(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float u = 1.0f - t;
    return 1.0f - u * u * u * u * u;
}

float easeInQuad(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t;
}

} // namespace cw::ui
