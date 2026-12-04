// findCardBox (src/CardTrim.hpp): the printed card is found inside a scan that comes with the scanner's surroundings.
// Included from tests.cpp (same namespace, same CHECK). The pictures are made here, pixel by pixel; no file and no window are involved.

struct ScanBuffer {
    int w, h;
    std::vector<unsigned char> px;
    ScanBuffer(int width, int height) : w(width), h(height), px(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 255) {}
    void rect(int x0, int y0, int x1, int y1, unsigned char r, unsigned char g, unsigned char b) {   // [x0, x1) x [y0, y1)
        for (int y = std::max(0, y0); y < std::min(h, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(w, x1); ++x) {
                unsigned char* p = &px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4];
                p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
            }
    }
    Image image() {
        Image img{};
        img.data = px.data();
        img.width = w;
        img.height = h;
        img.mipmaps = 1;
        img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        return img;
    }
};

// Some picture inside the card so no column or row is flat: stripes of a few colours.
void paintCardFace(ScanBuffer& s, int x0, int y0, int x1, int y1, unsigned char r, unsigned char g, unsigned char b) {
    s.rect(x0, y0, x1, y1, r, g, b);
    for (int y = y0 + 40; y < y1 - 40; y += 24) s.rect(x0 + 40, y, x1 - 40, y + 10, static_cast<unsigned char>(r / 2), static_cast<unsigned char>(g / 2), static_cast<unsigned char>(b / 2));
    for (int x = x0 + 40; x < x1 - 40; x += 36) s.rect(x, y0 + 60, x + 12, y1 - 60, 40, 90, 160);
}

void testCardTrimHeroScan() {
    // A Hero scan: flat black bars above (18 rows) and below (19), white paper (6 / 9 px) and then the card's black outline (4 px) at the sides.
    ScanBuffer s(480, 680);
    s.rect(0, 0, 480, 680, 0, 0, 0);
    s.rect(0, 18, 480, 680 - 19, 232, 232, 228);                       // paper
    s.rect(6, 18, 480 - 9, 680 - 19, 20, 20, 20);                      // the outline
    paintCardFace(s, 10, 18, 480 - 13, 680 - 19, 232, 212, 70);        // yellow card
    const CardBox box = findCardBox(s.image());
    CHECK(box.y == 18 && box.h == 680 - 18 - 19);
    CHECK(box.x >= 5 && box.x <= 7);                                   // starts at the outline, not at the paper
    CHECK(480 - (box.x + box.w) >= 8 && 480 - (box.x + box.w) <= 10);
    CHECK(box.trimmed(480, 680));
}

void testCardTrimTightScanUntouched() {
    // A normal card scan: coloured frame to the edge, a thin dark line and a white band inside it. Nothing around the card, so nothing is cut.
    ScanBuffer s(480, 680);
    s.rect(0, 0, 480, 680, 120, 190, 230);                             // light blue frame to the very edge
    s.rect(10, 10, 470, 670, 30, 40, 60);                              // dark line
    s.rect(14, 14, 466, 666, 250, 250, 250);                           // white band inside the frame
    paintCardFace(s, 24, 24, 456, 656, 90, 150, 210);
    const CardBox box = findCardBox(s.image());
    CHECK(!box.trimmed(480, 680));
    CHECK(box.x == 0 && box.y == 0 && box.w == 480 && box.h == 680);
}

void testCardTrimWhiteEdge() {
    // A card with a strip of blank paper on its right (9 px): that strip goes, the card is left as it is.
    ScanBuffer s(480, 680);
    s.rect(0, 0, 480, 680, 245, 245, 245);
    paintCardFace(s, 0, 0, 471, 680, 120, 190, 230);
    const CardBox box = findCardBox(s.image());
    CHECK(box.x == 0 && box.y == 0 && box.h == 680);
    CHECK(box.w >= 469 && box.w <= 472);
}

void testCardTrimIgnoresSmallBorders() {
    // 3 px of black above and below is not worth resampling the whole picture: left alone.
    ScanBuffer s(480, 680);
    s.rect(0, 0, 480, 680, 0, 0, 0);
    paintCardFace(s, 0, 3, 480, 677, 200, 120, 60);
    CHECK(!findCardBox(s.image()).trimmed(480, 680));
    // an image that is not RGBA8, too small, or without data is returned whole
    Image none{};
    CHECK(!findCardBox(none).trimmed(0, 0));
}
