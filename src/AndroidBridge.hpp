#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace cw::android {

struct TextInputResult {
    int fieldId = -1;
    std::string text;
    bool accepted = false;
};

#ifdef __ANDROID__
// Writable app-private data root (e.g. /data/user/0/com.cardwars.game/files).
std::string internalDataPath();
// AAssetManager* from raylib's android_app for zero-copy streaming of assets/data.pak.
void* assetManager();
// Reads an APK asset (relative to assets/, e.g. "fonts/comic.ttf") directly into RAM via AAssetManager.
bool readAsset(const char* assetPath, std::vector<unsigned char>& out);

// Native Android UI text dialog (reliable with Gboard/Samsung Keyboard/PT-BR accents & clipboard).
void promptTextInput(int fieldId, const std::string& title, const std::string& current, bool ipOnly, int maxLen);
bool pollTextInput(TextInputResult& out);

// Android ClipboardManager bridge (raylib 5.5 Android stubs SetClipboardText/GetClipboardText).
void setClipboardText(const std::string& text);
std::string getClipboardText();

// Android HttpURLConnection bridge (uses system TLS trust store, zero libcurl dependency).
std::optional<std::string> httpGet(const std::string& url, const std::string& userAgent, std::size_t maxBytes, std::string& error);
#else
inline std::string internalDataPath() { return {}; }
inline void* assetManager() { return nullptr; }
inline bool readAsset(const char*, std::vector<unsigned char>&) { return false; }
inline void promptTextInput(int, const std::string&, const std::string&, bool, int) {}
inline bool pollTextInput(TextInputResult&) { return false; }
inline void setClipboardText(const std::string&) {}
inline std::string getClipboardText() { return {}; }
inline std::optional<std::string> httpGet(const std::string&, const std::string&, std::size_t, std::string& error) {
    error = "not Android";
    return std::nullopt;
}
#endif

} // namespace cw::android
