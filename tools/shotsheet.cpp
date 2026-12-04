// Contact sheet of screenshot regions: crops the same rectangle out of many PNGs and lays the crops out in a grid.
// Usage: shotsheet <out.png> <columns> <cell width> <x,y,w,h in source pixels | all> <image.png> [more images...]
// Needs no window. The crop rectangle is clamped to every image.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "raylib.h"

int main(int argc, char** argv) {
    if (argc < 6) {
        std::fprintf(stderr, "usage: shotsheet <out.png> <columns> <cell width> <x,y,w,h|all> <image> [images...]\n");
        return 2;
    }
    SetTraceLogLevel(LOG_NONE);
    const char* out = argv[1];
    const int columns = std::max(1, std::atoi(argv[2]));
    const int cellW = std::max(16, std::atoi(argv[3]));
    int cx = 0, cy = 0, cw = 0, ch = 0;
    const bool all = !std::strcmp(argv[4], "all");
    if (!all) std::sscanf(argv[4], "%d,%d,%d,%d", &cx, &cy, &cw, &ch);
    const int count = argc - 5;
    // the first image decides the cell height
    Image first = LoadImage(argv[5]);
    if (!first.data) return 1;
    if (all) { cw = first.width; ch = first.height; }
    const int cellH = static_cast<int>(static_cast<float>(cellW) * static_cast<float>(ch) / static_cast<float>(cw));
    UnloadImage(first);
    const int rows = (count + columns - 1) / columns;
    Image sheet = GenImageColor(columns * cellW, rows * cellH, Color{30, 30, 36, 255});
    for (int i = 0; i < count; ++i) {
        Image img = LoadImage(argv[5 + i]);
        if (!img.data) continue;
        Rectangle region{static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cw), static_cast<float>(ch)};
        region.width = std::min(region.width, static_cast<float>(img.width) - region.x);
        region.height = std::min(region.height, static_cast<float>(img.height) - region.y);
        ImageCrop(&img, region);
        ImageResize(&img, cellW, cellH);
        ImageDraw(&sheet, img, Rectangle{0, 0, static_cast<float>(cellW), static_cast<float>(cellH)},
                  Rectangle{static_cast<float>((i % columns) * cellW), static_cast<float>((i / columns) * cellH), static_cast<float>(cellW), static_cast<float>(cellH)}, WHITE);
        UnloadImage(img);
    }
    const bool ok = ExportImage(sheet, out);
    UnloadImage(sheet);
    return ok ? 0 : 1;
}
