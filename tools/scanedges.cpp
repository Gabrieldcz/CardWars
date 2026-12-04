// Audits the cached card scans (img_cache/*__full1.qoi): how much of every picture is the scanner's surroundings around the printed card?
// Usage: scanedges <img_cache dir> [name filter] [-q]
// Prints, for every scan that findCardBox() (src/CardTrim.hpp, the same code the game uses while loading) trims, the box it keeps; with -q only the summary.
// Optional: scanedges <img_cache dir> <name filter> --out <dir> writes the before/after pictures of the matching scans as PNG side by side.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "CardTrim.hpp"
#include "raylib.h"

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) return 2;
    SetTraceLogLevel(LOG_NONE);
    std::string filter, outDir;
    bool quiet = false;
    for (int i = 2; i < argc; ++i) {
        if (!std::strcmp(argv[i], "-q")) quiet = true;
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) outDir = argv[++i];
        else filter = argv[i];
    }
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(argv[1])) {
        const std::string name = e.path().filename().string();
        if (name.find("__full1.qoi") == std::string::npos) continue;
        if (!filter.empty() && name.find(filter) == std::string::npos) continue;
        files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    int trimmed = 0;
    std::map<std::string, int> byShape;
    for (const auto& f : files) {
        Image img = LoadImage(f.string().c_str());
        if (!img.data) continue;
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        const cw::CardBox box = cw::findCardBox(img);
        const int w = img.width, h = img.height;
        const bool odd = box.trimmed(w, h);
        trimmed += odd;
        if (odd) {
            char shape[96];
            std::snprintf(shape, sizeof shape, "L%d T%d R%d B%d", box.x, box.y, w - box.x - box.w, h - box.y - box.h);
            ++byShape[shape];
            if (!quiet) std::printf("%-62s %dx%d -> x%d y%d w%d h%d  (%s)\n", f.filename().string().c_str(), w, h, box.x, box.y, box.w, box.h, shape);
        }
        if (!outDir.empty() && odd) {
            Image after = ImageCopy(img);
            cw::trimToCard(after);
            Image sheet = GenImageColor(w * 2 + 8, h, Color{255, 0, 255, 255});
            ImageDraw(&sheet, img, Rectangle{0, 0, static_cast<float>(w), static_cast<float>(h)}, Rectangle{0, 0, static_cast<float>(w), static_cast<float>(h)}, WHITE);
            ImageDraw(&sheet, after, Rectangle{0, 0, static_cast<float>(after.width), static_cast<float>(after.height)}, Rectangle{static_cast<float>(w + 8), 0, static_cast<float>(after.width), static_cast<float>(after.height)}, WHITE);
            std::error_code ec;
            fs::create_directories(outDir, ec);
            ExportImage(sheet, (fs::path(outDir) / (f.filename().string() + ".png")).string().c_str());
            UnloadImage(sheet);
            UnloadImage(after);
        }
        UnloadImage(img);
    }
    std::printf("%d images, %d trimmed\n", static_cast<int>(files.size()), trimmed);
    for (const auto& [shape, n] : byShape) std::printf("  %4d x  %s\n", n, shape.c_str());
    return 0;
}
