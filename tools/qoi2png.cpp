// Converts cached card images (.qoi) into one contact sheet PNG so they can be looked at.
// Usage: qoi2png <out.png> <columns> <cell width> <image.qoi> [more images...]
// Every image is scaled to fit its cell keeping its proportions (cell height = 1.42 x width). Needs no window.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "raylib.h"

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: qoi2png <out.png> <columns> <cell width> <image> [images...]\n");
        return 2;
    }
    SetTraceLogLevel(LOG_NONE);
    const char* out = argv[1];
    const int columns = std::max(1, std::atoi(argv[2]));
    const int cellW = std::max(16, std::atoi(argv[3]));
    const int cellH = static_cast<int>(cellW * 1.42f);
    const int count = argc - 4;
    const int rows = (count + columns - 1) / columns;
    Image sheet = GenImageColor(columns * cellW, rows * cellH, Color{40, 40, 48, 255});
    for (int i = 0; i < count; ++i) {
        Image img = LoadImage(argv[4 + i]);
        if (!img.data) {
            std::fprintf(stderr, "cannot load %s\n", argv[4 + i]);
            continue;
        }
        const float k = std::min(static_cast<float>(cellW) / static_cast<float>(img.width), static_cast<float>(cellH) / static_cast<float>(img.height));
        const int w = std::max(1, static_cast<int>(img.width * k)), h = std::max(1, static_cast<int>(img.height * k));
        ImageResize(&img, w, h);
        const int cx = (i % columns) * cellW + (cellW - w) / 2, cy = (i / columns) * cellH + (cellH - h) / 2;
        ImageDraw(&sheet, img, Rectangle{0, 0, static_cast<float>(w), static_cast<float>(h)}, Rectangle{static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(w), static_cast<float>(h)}, WHITE);
        UnloadImage(img);
    }
    const bool ok = ExportImage(sheet, out);
    UnloadImage(sheet);
    return ok ? 0 : 1;
}
