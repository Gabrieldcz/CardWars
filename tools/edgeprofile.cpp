// Prints, for one cached card scan, mean / spread / chroma of the outer 24 lines on the left and right sides (central 80 % of the side only,
// so the rounded corners do not count). Usage: edgeprofile <image.qoi>
#include <cmath>
#include <cstdio>

#include "CardTrim.hpp"
#include "raylib.h"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    SetTraceLogLevel(LOG_NONE);
    Image img = LoadImage(argv[1]);
    if (!img.data) return 1;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const auto* px = static_cast<const unsigned char*>(img.data);
    const int w = img.width, h = img.height;
    std::printf("%dx%d  (mean/sd/chroma per line, outermost first)\n", w, h);
    for (const bool right : {false, true}) {
        std::printf("%s:", right ? "right" : "left ");
        for (int i = 0; i < 24; ++i) {
            const cw::cardtrim::Line l = cw::cardtrim::colLine(px, w, right ? w - 1 - i : i, h / 10 + 20, h - h / 10 - 20);
            std::printf(" %3.0f/%2.0f/%2.0f", l.mean, l.sd, l.chroma);
        }
        std::printf("\n");
    }
    UnloadImage(img);
    return 0;
}
