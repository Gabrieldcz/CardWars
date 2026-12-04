#include "ui/CardRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

#include "CardPtLayout.hpp"
#include "rlgl.h"
#include "ui/RoundedCards.hpp"
#include "ui/Theme.hpp"

namespace cw::ui {

namespace {

bool g_highRes = true;
bool g_original = true;

Color darker(Color c, float f) { return ColorBrightness(c, -f); }
Color withAlpha(Color c, float a) { return Fade(c, (static_cast<float>(c.a) / 255.0f) * a); }

// Center-crop of an artwork texture so it fills `dest` without stretching.
Rectangle fillSource(const Texture2D& tex, Rectangle dest) {
    const float tw = static_cast<float>(tex.width), th = static_cast<float>(tex.height);
    const float destAspect = dest.width / dest.height;
    if (tw / th > destAspect) {
        const float w = th * destAspect;
        return Rectangle{(tw - w) / 2, 0, w, th};
    }
    const float h = tw / destAspect;
    return Rectangle{0, (th - h) * 0.35f, tw, h};
}

void badge(Vector2 c, float r, Color fill, Color ring, const std::string& value, float alpha) {
    DrawCircleV(Vector2{c.x + r * 0.08f, c.y + r * 0.14f}, r, withAlpha(Fade(BLACK, 0.45f), alpha));
    DrawCircleV(c, r, withAlpha(ring, alpha));
    DrawCircleV(c, r * 0.82f, withAlpha(fill, alpha));
    DrawCircleV(Vector2{c.x, c.y - r * 0.25f}, r * 0.55f, withAlpha(Fade(WHITE, 0.10f), alpha));
    const float fs = r * (value.size() > 1 ? 1.05f : 1.25f);
    textCentered(value, c.x, c.y - fs * 0.62f, fs, withAlpha(WHITE, alpha), true);
}

} // namespace

Color landscapeColor(LandscapeType t) {
    switch (t) {
        case LandscapeType::BluePlains: return {74, 134, 232, 255};
        case LandscapeType::Cornfield: return {224, 186, 52, 255};
        case LandscapeType::UselessSwamp: return {136, 96, 170, 255};
        case LandscapeType::SandyLands: return {216, 172, 112, 255};
        case LandscapeType::NiceLands: return {240, 146, 194, 255};
        case LandscapeType::IcyLands: return {140, 214, 240, 255};
        case LandscapeType::Rainbow: return {200, 206, 220, 255};
        case LandscapeType::LavaFlats: return {230, 86, 50, 255};
    }
    return WHITE;
}

void setHighResCards(bool on) { g_highRes = on; }
void setOriginalCards(bool on) { g_original = on; }
bool originalCards() { return g_original; }

void prefetchCard(ImageCache& images, const Card& c) {
    const ArtCrop crop = g_original ? ArtCrop::Full : ArtCrop::FullPt;
    if (!c.smallImagePath.empty()) images.prefetch(c.smallImagePath, crop);
    if (!c.imagePath.empty()) images.prefetch(c.imagePath, crop);
}

namespace {

// What changes during the game, drawn over any card face (scan, token or placeholder) WITHOUT writing names or rules text on it:
// the reduced cost, the live ATK / life of a creature in play, [ATTACK] tokens and the tired / floop mark.
// `d` is the card rectangle, `s` its size relative to a 120-unit-wide card, `badgeScale` makes the numbers bigger on small tokens.
void liveOverlays(const CardView& v, Rectangle d, float s, float a, float badgeScale) {
    const Card& c = *v.card;
    const Palette& p = pal();
    const bool turned = v.rotated;   // everything printed moved to the opposite corner; the digits stay upright

    // cost after reductions (only when it differs from the printed one)
    const int printedCost = c.cost.value_or(0);
    if (c.type != CardType::Hero && v.shownCost >= 0 && v.shownCost < printedCost) {
        const Vector2 gem = turned ? Vector2{d.x + d.width - 13 * s, d.y + d.height - 13 * s} : Vector2{d.x + 13 * s, d.y + 13 * s};
        DrawCircleV(gem, 11 * s, withAlpha(Color{70, 200, 110, 255}, a));
        DrawCircleV(gem, 8.6f * s, withAlpha(Color{20, 24, 38, 255}, a));
        textCentered(std::to_string(v.shownCost), gem.x, gem.y - 8 * s, 14.5f * s, withAlpha(Color{150, 255, 170, 255}, a), true);
    }

    // live numbers of a creature in play: on art-only tokens (and always on mobile phones for instant legibility)
    // draw crisp high-contrast ATK / life badges; on desktop scans only draw a badge when stats differ from printed
    if (v.onBoard && c.type == CardType::Creature) {
        const int printedAtk = c.attack.value_or(0), printedDef = c.defense.value_or(0);
        const int atk = v.shownAttack >= 0 ? v.shownAttack : printedAtk;
        const int def = v.shownDefense >= 0 ? v.shownDefense : printedDef;
        const int life = std::max(0, def - v.damage);
#if defined(__ANDROID__) || defined(CW_MOBILE_UI)
        const bool alwaysShow = true;
        const float effBadgeScale = std::max(badgeScale, 1.16f);
#else
        const bool alwaysShow = badgeScale > 1.05f;
        const float effBadgeScale = badgeScale;
#endif
        const float br = 11.5f * s * effBadgeScale;
        const Vector2 atkC = turned ? Vector2{d.x + d.width - br * 1.05f, d.y + br * 1.05f} : Vector2{d.x + br * 1.05f, d.y + d.height - br * 1.05f};
        const Vector2 defC = turned ? Vector2{d.x + br * 1.05f, d.y + br * 1.05f} : Vector2{d.x + d.width - br * 1.05f, d.y + d.height - br * 1.05f};
        if (alwaysShow || atk != printedAtk) {
            const Color atkFill = atk > printedAtk ? Color{40, 150, 80, 255} : (atk < printedAtk ? Color{120, 50, 50, 255} : Color{186, 50, 50, 255});
            badge(atkC, br, atkFill, Color{250, 220, 200, 255}, std::to_string(atk), a);
        }
        if (alwaysShow || def != printedDef || v.damage > 0) {
            const Color defFill = v.damage > 0 ? Color{204, 104, 36, 255} : (def > printedDef ? Color{40, 150, 80, 255} : Color{44, 96, 186, 255});
            badge(defC, br, defFill, Color{210, 225, 250, 255}, std::to_string(life), a);
        }
        if (v.attackTokens > 0) {
            const Vector2 tc{atkC.x, turned ? atkC.y + br * 2.05f : atkC.y - br * 2.05f};
            DrawPoly(tc, 4, br * 0.95f, 45.0f, withAlpha(Color{240, 190, 60, 255}, a));
            DrawPolyLinesEx(tc, 4, br * 0.95f, 45.0f, std::max(1.0f, 1.2f * s), withAlpha(Color{90, 60, 10, 255}, a));
            textCentered("+" + std::to_string(v.attackTokens), tc.x, tc.y - br * 0.55f, br * 0.95f, withAlpha(Color{50, 30, 4, 255}, a), true);
        }
    }

    if (v.exhausted) {   // on the board, the card turns 90° horizontal; keep a subtle dim and only a corner 'F' badge when Flooped
        DrawRectangleRounded(d, kCardRoundness, 12, Fade(BLACK, (v.onBoard ? 0.14f : 0.30f) * a));
        if (!v.onBoard || v.flooped) {
            const float mr = (v.onBoard ? 7.8f : 9.5f) * s * badgeScale;
            const Vector2 mc = v.onBoard
                ? Vector2{d.x + d.width - mr * 1.45f, d.y + (turned ? d.height - mr * 1.45f : mr * 1.45f)}
                : Vector2{d.x + d.width / 2, d.y + d.height * (turned ? 0.66f : 0.34f)};
            DrawCircleV(Vector2{mc.x + mr * 0.08f, mc.y + mr * 0.14f}, mr, withAlpha(Fade(BLACK, 0.45f), a));
            DrawCircleV(mc, mr, withAlpha(Color{26, 22, 12, 235}, a));
            DrawCircleLinesV(mc, mr, withAlpha(Fade(p.gold, 0.9f), a));
            const std::string mark = v.flooped ? "F" : "Zz";
            textCentered(mark, mc.x, mc.y - mr * 0.62f, mr * (v.flooped ? 1.25f : 1.1f), withAlpha(p.gold, a), true);
        }
    }
    if (v.dimmed) DrawRectangleRounded(d, kCardRoundness, 12, Fade(BLACK, 0.32f * a));
    if (v.canActivate) {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 5.0f);
        DrawRectangleRoundedLinesEx(Rectangle{d.x - 2, d.y - 2, d.width + 4, d.height + 4}, kCardRoundness, 12, 2.5f, Fade(p.teal, (0.35f + 0.55f * pulse) * a));
    }
    if (v.highlighted) {
        DrawRectangleRoundedLinesEx(Rectangle{d.x - 3, d.y - 3, d.width + 6, d.height + 6}, kCardRoundness, 12, 4.0f, withAlpha(Fade(v.highlightColor, 0.28f), a));
        DrawRectangleRoundedLinesEx(Rectangle{d.x - 1.5f, d.y - 1.5f, d.width + 3, d.height + 3}, kCardRoundness, 12, 2.0f, withAlpha(v.highlightColor, a));
    }
}

// A card whose picture is not here yet (or an art-only token): neutral, tinted by its Landscape, with a slow shimmer.
// No name and no rules text: the full card is one hover away (side panel) and the scan replaces this as soon as it is loaded.
void drawFaceless(const CardView& v, Rectangle d, float a) {
    const Card& c = *v.card;
    const float s = d.width / 120.0f;
    const Color tint = c.type == CardType::Hero ? Color{214, 170, 64, 255} : landscapeColor(c.landscape);
    if (v.shadow) DrawRectangleRounded(Rectangle{d.x + 1.5f * s, d.y + 4 * s, d.width, d.height}, kCardRoundness, 12, withAlpha(Fade(BLACK, 0.40f), a));
    DrawRectangleRounded(d, kCardRoundness, 12, withAlpha(darker(tint, 0.35f), a));
    const Rectangle inner{d.x + 6 * s, d.y + 6 * s, d.width - 12 * s, d.height - 12 * s};
    DrawRectangleRounded(inner, kCardRoundness * 0.8f, 12, withAlpha(darker(tint, 0.62f), a));
    const float shimmer = std::fmod(static_cast<float>(GetTime()) * 0.7f, 1.8f) - 0.4f;
    const float bandX = inner.x + inner.width * shimmer;
    const float bandW = inner.width * 0.34f;
    const float x0 = std::max(inner.x, bandX), x1 = std::min(inner.x + inner.width, bandX + bandW);
    if (x1 > x0) DrawRectangleGradientH(static_cast<int>(x0), static_cast<int>(inner.y + 2 * s), static_cast<int>(x1 - x0), static_cast<int>(inner.height - 4 * s),
                                        Fade(WHITE, 0.0f), Fade(WHITE, 0.10f * a));
    if (v.showFallbackTitle) {
        const float pad = 10.0f * s;
        // Cost orb top-left (except Hero)
        if (c.type != CardType::Hero) {
            const Vector2 orb{inner.x + 15.0f * s, inner.y + 15.0f * s};
            DrawCircleV(orb, 11.5f * s, withAlpha(Color{24, 18, 34, 240}, a));
            DrawCircleLinesV(orb, 11.5f * s, withAlpha(Color{255, 212, 108, 255}, a));
            textCentered(std::to_string(c.cost.value_or(0)), orb.x, orb.y - 7.5f * s, 14.0f * s, withAlpha(WHITE, a), true);
        }
        // Title header band
        const float titleX = inner.x + (c.type == CardType::Hero ? pad : 30.0f * s);
        const float titleW = inner.width - (titleX - inner.x) - 6.0f * s;
        const float titleSz = std::clamp(11.5f * s, 10.5f, 18.0f);
        wrapped(c.displayName(), titleX, inner.y + 7.0f * s, titleW, titleSz, withAlpha(WHITE, a), 2, true);
        // Subtle artwork window emblem + type/landscape strip
        const Rectangle typeBand{inner.x + 6.0f * s, inner.y + inner.height * 0.44f, inner.width - 12.0f * s, 18.0f * s};
        DrawRectangleRounded(typeBand, 0.35f, 6, withAlpha(Fade(BLACK, 0.34f), a));
        const std::string sub = c.type == CardType::Hero ? std::string("Herói") : (std::string(ptName(c.type)) + " · " + ptName(c.landscape));
        const float subSz = std::clamp(8.5f * s, 9.5f, 13.0f);
        textCentered(fitWithEllipsis(sub, typeBand.width - 8.0f * s, subSz, true),
                     typeBand.x + typeBand.width * 0.5f, typeBand.y + (typeBand.height - subSz * 1.15f) * 0.5f, subSz,
                     withAlpha(Color{255, 232, 178, 255}, a), true);
        // Rules preview box
        const float bodyY = typeBand.y + typeBand.height + 6.0f * s;
        const float bodySz = std::clamp(8.5f * s, 9.5f, 13.0f);
        const std::string body = c.displayAbility().empty() ? std::string("Sem habilidade.") : c.displayAbility();
        wrapped(body, inner.x + 8.0f * s, bodyY, inner.width - 16.0f * s, bodySz, withAlpha(Color{235, 228, 244, 240}, a), 4, false);
        // Printed ATK/DEF corners for creatures
        if (c.type == CardType::Creature) {
            const float br = 11.5f * s;
            badge({inner.x + br * 1.05f, inner.y + inner.height - br * 1.05f}, br, Color{186, 52, 52, 255}, Color{250, 220, 200, 255}, std::to_string(c.attack.value_or(0)), a);
            badge({inner.x + inner.width - br * 1.05f, inner.y + inner.height - br * 1.05f}, br, Color{44, 96, 186, 255}, Color{210, 225, 250, 255}, std::to_string(c.defense.value_or(0)), a);
        }
    }
    DrawRectangleRoundedLinesEx(d, kCardRoundness, 12, std::max(1.0f, 1.2f * s), withAlpha(Fade(BLACK, 0.55f), a));
}

PtCardLayout fallbackPtLayout(const Card& c) {
    PtCardLayout lay;
    lay.cardId = c.id;
    lay.lightRules = (c.landscape == LandscapeType::UselessSwamp);
    if (c.type == CardType::Hero) {
        lay.tpl = "hero";
        lay.hasTitle = !c.namePt.empty();
        lay.titleBox = {26, 20, 412, 50};
        lay.hasRules = true;
        lay.rulesBox = {26, 518, 428, 110};
    } else if (c.type == CardType::Teamwork) {
        lay.tpl = "teamwork";
        lay.hasTitle = !c.namePt.empty();
        lay.titleBox = {421, 134, 33, 412};
        lay.hasType = true;
        lay.typeBox = {122, 28, 32, 624};
        lay.hasRules = true;
        lay.rulesBox = {48, 30, 70, 620};
    } else if (c.type == CardType::Landscape) {
        lay.tpl = "landscape";
        lay.baked = true;
    } else {
        lay.tpl = "std";
        lay.hasTitle = !c.namePt.empty();
        lay.titleBox = {146, 26, 226, 39};
        lay.hasType = true;
        lay.typeBox = {28, 416, 424, 31};
        lay.hasRules = true;
        lay.rulesBox = {34, 451, 412, 160};
    }
    return lay;
}

struct RuleTok {
    std::string text;
    bool isAtkIcon = false;
    bool noSpaceBefore = false;
    bool lineBreak = false;
};

std::vector<RuleTok> tokenizeAbility(const std::string& src) {
    std::vector<RuleTok> out;
    std::size_t i = 0;
    const std::size_t n = src.size();
    while (i < n) {
        if (src[i] == '\n') {
            out.push_back({"", false, false, true});
            ++i;
            continue;
        }
        if (src[i] == ' ' || src[i] == '\t' || src[i] == '\r') {
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j < n && src[j] != ' ' && src[j] != '\t' && src[j] != '\r' && src[j] != '\n') ++j;
        const std::string chunk = src.substr(i, j - i);
        i = j;

        static constexpr const char* kTag = "[ATAQUE]";
        static constexpr std::size_t kTagLen = 8;
        std::size_t p = 0;
        bool firstPart = true;
        while (p < chunk.size()) {
            const std::size_t pos = chunk.find(kTag, p);
            if (pos == std::string::npos) {
                RuleTok t;
                t.text = chunk.substr(p);
                t.noSpaceBefore = !firstPart && (t.text[0] == '.' || t.text[0] == ',' || t.text[0] == ':' || t.text[0] == ';');
                out.push_back(std::move(t));
                break;
            }
            if (pos > p) {
                RuleTok pre;
                pre.text = chunk.substr(p, pos - p);
                pre.noSpaceBefore = !firstPart;
                out.push_back(std::move(pre));
                firstPart = false;
            }
            RuleTok ic;
            ic.isAtkIcon = true;
            ic.noSpaceBefore = !firstPart;
            out.push_back(std::move(ic));
            firstPart = false;
            p = pos + kTagLen;
        }
    }
    return out;
}

struct RuleLine {
    std::vector<std::size_t> tokIdx;
    float width = 0.0f;
};

float tokenWidth(const RuleTok& t, float sz) {
    if (t.isAtkIcon) return sz * 0.96f;
    return cardTextWidth(t.text, sz, false);
}

std::vector<RuleLine> layoutRuleTokens(const std::vector<RuleTok>& toks, float fullW, float narrowBottomW,
                                       bool hasDomes, float boxTopRef, float boxHRef, float refPerScreen,
                                       float sz, float lineStep) {
    const float spaceW = cardTextWidth(" ", sz, false);
    auto wrapPass = [&](float bottomStartLine) {
        std::vector<RuleLine> lines;
        RuleLine cur;
        auto pushLine = [&]() {
            if (!cur.tokIdx.empty()) {
                lines.push_back(std::move(cur));
                cur = RuleLine{};
            }
        };
        for (std::size_t idx = 0; idx < toks.size(); ++idx) {
            const RuleTok& t = toks[idx];
            if (t.lineBreak) {
                pushLine();
                continue;
            }
            const float curRefY = boxTopRef + (static_cast<float>(lines.size()) + 0.5f) * (lineStep / refPerScreen);
            const bool isNarrow = hasDomes && (static_cast<float>(lines.size()) >= bottomStartLine || curRefY >= 564.0f);
            const float maxW = isNarrow ? narrowBottomW : fullW;

            const float tw = tokenWidth(t, sz);
            const float gap = (cur.tokIdx.empty() || t.noSpaceBefore) ? 0.0f : spaceW;
            if (!cur.tokIdx.empty() && cur.width + gap + tw > maxW) pushLine();
            if (cur.tokIdx.empty()) {
                cur.tokIdx.push_back(idx);
                cur.width = tw;
            } else {
                const float g = t.noSpaceBefore ? 0.0f : spaceW;
                cur.tokIdx.push_back(idx);
                cur.width += g + tw;
            }
        }
        if (!cur.tokIdx.empty()) lines.push_back(std::move(cur));
        return lines;
    };

    std::vector<RuleLine> lines = wrapPass(9999.0f);
    if (!hasDomes || lines.empty()) return lines;
    const float totalRefH = static_cast<float>(lines.size()) * (lineStep / refPerScreen);
    const float startRefY = boxTopRef + std::max(0.0f, (boxHRef - totalRefH) * 0.5f);
    float firstNarrow = 9999.0f;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const float cy = startRefY + (static_cast<float>(i) + 0.5f) * (lineStep / refPerScreen);
        if (cy >= 564.0f) { firstNarrow = static_cast<float>(i); break; }
    }
    if (firstNarrow < 9999.0f) lines = wrapPass(firstNarrow);
    return lines;
}

void drawInlineAtkIcon(Vector2 center, float size, float rotDeg, float alpha) {
    const float r = std::max(2.5f, size * 0.42f);
    DrawCircleV(center, r, withAlpha(WHITE, alpha));
    DrawCircleLinesV(center, r, withAlpha(Color{26, 22, 18, 255}, alpha));
    const float rad = rotDeg * (PI / 180.0f);
    const float cs = std::cos(rad), sn = std::sin(rad);
    auto rotPt = [&](float lx, float ly) -> Vector2 {
        return Vector2{center.x + lx * cs - ly * sn, center.y + lx * sn + ly * cs};
    };
    const Color crimson = withAlpha(Color{215, 48, 42, 255}, alpha);
    const float thick = std::max(1.2f, r * 0.34f);
    DrawLineEx(rotPt(0.0f, -r * 0.62f), rotPt(0.0f, r * 0.58f), thick, crimson);
    DrawLineEx(rotPt(-r * 0.44f, r * 0.16f), rotPt(r * 0.44f, r * 0.16f), std::max(1.0f, thick * 0.85f), crimson);
    DrawCircleV(rotPt(0.0f, -r * 0.58f), std::max(1.0f, thick * 0.55f), crimson);
}

struct CachedPtRun {
    std::string text;
    float lx = 0.0f;
    float ly = 0.0f;
};

struct CachedPtIcon {
    float lx = 0.0f;
    float ly = 0.0f;
};

struct CachedPtLayout {
    bool hasTitle = false;
    std::string title;
    float titleSz = 0.0f;
    float titleLx = 0.0f;
    bool hasType = false;
    std::string typeText;
    float typeSz = 0.0f;
    bool hasRules = false;
    float rulesSz = 0.0f;
    std::vector<CachedPtRun> runs;
    std::vector<CachedPtIcon> icons;
};

std::unordered_map<std::uint64_t, CachedPtLayout> g_ptLayoutCache;
int g_ptLayoutCacheScale = -1;

const CachedPtLayout& getCachedPtLayout(const Card& c, const PtCardLayout& lay, float dWidth, float dHeight) {
    const int qScale = static_cast<int>(std::lround(scale() * 100.0f));
    if (qScale != g_ptLayoutCacheScale) {
        g_ptLayoutCache.clear();
        g_ptLayoutCacheScale = qScale;
    }
    const int qw = static_cast<int>(std::lround(dWidth * 2.0f));
    const int qh = static_cast<int>(std::lround(dHeight * 2.0f));
    const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(c.id)) << 32) ^
                              (static_cast<std::uint64_t>(static_cast<std::uint32_t>(qw)) << 16) ^
                              static_cast<std::uint64_t>(static_cast<std::uint32_t>(qh));
    if (const auto hit = g_ptLayoutCache.find(key); hit != g_ptLayoutCache.end()) return hit->second;
    if (g_ptLayoutCache.size() > 384) g_ptLayoutCache.clear();

    CachedPtLayout out;
    const float sx = dWidth / 480.0f;
    const float sy = dHeight / 680.0f;
    const float su = sx;
    const bool isTeamwork = (lay.tpl == "teamwork" || c.type == CardType::Teamwork);

    if (lay.hasTitle && !c.namePt.empty()) {
        out.hasTitle = true;
        const float maxW = (isTeamwork ? lay.titleBox.h * sy : lay.titleBox.w * sx) - 4.0f * su;
        const float maxH = (isTeamwork ? lay.titleBox.w * sx : lay.titleBox.h * sy);
        float sz = std::max(4.5f, maxH * 0.68f);
        const float minSz = std::max(4.0f, 5.5f * su);
        const std::string& disp = c.displayName();
        while (sz > minSz && cardTextWidth(disp, sz, true) > maxW) sz -= 0.45f * su;
        out.titleSz = sz;
        out.title = cardTextWidth(disp, sz, true) <= maxW + 1.0f ? disp : fitWithEllipsis(disp, maxW, sz, true);
        if (lay.tpl == "hero") {
            const float tw = cardTextWidth(out.title, sz, true);
            out.titleLx = -(maxW - tw) * 0.5f + 2.0f * su;
        }
    }

    if (lay.hasType && c.type != CardType::Hero && c.type != CardType::Landscape) {
        out.hasType = true;
        const std::string typeText = std::string(ptName(c.type)) + " \xE2\x80\xA2 " + ptName(c.landscape);
        const float maxW = (isTeamwork ? (lay.typeBox.h * sy - 44.0f * su) : (lay.typeBox.w * sx - 8.0f * su));
        const float maxH = (isTeamwork ? lay.typeBox.w * sx : lay.typeBox.h * sy);
        float sz = std::max(4.5f, maxH * 0.72f);
        const float minSz = std::max(4.0f, 5.0f * su);
        while (sz > minSz && cardTextWidth(typeText, sz, true) > maxW) sz -= 0.45f * su;
        out.typeSz = sz;
        out.typeText = cardTextWidth(typeText, sz, true) <= maxW + 1.0f ? typeText : fitWithEllipsis(typeText, maxW, sz, true);
    }

    if (lay.hasRules) {
        const std::string& ability = c.displayAbility();
        if (!ability.empty()) {
            out.hasRules = true;
            const bool hasDomes = (!isTeamwork && c.type == CardType::Creature);
            const float fullW = (isTeamwork ? (lay.rulesBox.h * sy - 64.0f * su) : (lay.rulesBox.w * sx - 10.0f * su));
            const float maxH = (isTeamwork ? (lay.rulesBox.w * sx - 6.0f * su) : (lay.rulesBox.h * sy - (hasDomes ? 12.0f : 4.0f) * su));
            const float narrowBottomW = std::max(40.0f * su, fullW - 182.0f * su);
            const std::vector<RuleTok> toks = tokenizeAbility(ability);

            float sz = (lay.tpl == "hero" ? 21.5f : (isTeamwork ? 18.0f : 20.5f)) * su;
            const float minSz = std::max(4.0f, 6.2f * su);
            std::vector<RuleLine> lines;
            float lineStep = sz * 1.15f;

            for (;;) {
                lineStep = sz * 1.15f;
                lines = layoutRuleTokens(toks, fullW, narrowBottomW, hasDomes,
                                         static_cast<float>(lay.rulesBox.y), static_cast<float>(lay.rulesBox.h),
                                         sy, sz, lineStep);
                bool wordTooWide = false;
                for (const RuleTok& t : toks) {
                    if (!t.lineBreak && tokenWidth(t, sz) > fullW) { wordTooWide = true; break; }
                }
                const float totalH = static_cast<float>(lines.size()) * lineStep;
                if ((!wordTooWide && totalH <= maxH) || sz <= minSz) break;
                sz = std::max(minSz, sz * 0.93f);
            }

            out.rulesSz = sz;
            const float totalH = static_cast<float>(lines.size()) * lineStep;
            const float startY = -totalH * 0.5f + lineStep * 0.5f;
            const float spaceW = cardTextWidth(" ", sz, false);

            for (std::size_t li = 0; li < lines.size(); ++li) {
                const RuleLine& ln = lines[li];
                const float dy = startY + static_cast<float>(li) * lineStep;
                float curX = -ln.width * 0.5f;
                std::string run;
                float runStartX = curX;

                auto flushRun = [&]() {
                    if (run.empty()) return;
                    const float rw = cardTextWidth(run, sz, false);
                    out.runs.push_back({std::move(run), runStartX + rw * 0.5f, dy});
                    run.clear();
                };

                for (std::size_t k = 0; k < ln.tokIdx.size(); ++k) {
                    const RuleTok& t = toks[ln.tokIdx[k]];
                    const float gap = (k == 0 || t.noSpaceBefore) ? 0.0f : spaceW;
                    if (t.isAtkIcon) {
                        flushRun();
                        curX += gap;
                        const float iw = tokenWidth(t, sz);
                        out.icons.push_back({curX + iw * 0.5f, dy});
                        curX += iw;
                        runStartX = curX;
                    } else {
                        curX += gap;
                        if (run.empty()) {
                            runStartX = curX;
                            run = t.text;
                        } else {
                            if (!t.noSpaceBefore) run.push_back(' ');
                            run += t.text;
                        }
                        curX += tokenWidth(t, sz);
                    }
                }
                flushRun();
            }
        }
    }
    return g_ptLayoutCache.emplace(key, std::move(out)).first->second;
}

void drawLocalizedPtText(const Card& c, const CardView& v, Rectangle d, float alpha) {
    if (d.width < 32.0f || d.height < 42.0f) return;
    const auto reg = PtLayoutRegistry::global();
    const PtCardLayout* found = reg ? reg->findCard(c.id) : nullptr;
    PtCardLayout fallback;
    const PtCardLayout& lay = found ? *found : (fallback = fallbackPtLayout(c), fallback);
    if (lay.baked || lay.tpl == "landscape") return;

    const CachedPtLayout& cl = getCachedPtLayout(c, lay, d.width, d.height);
    const float sx = d.width / 480.0f;
    const float sy = d.height / 680.0f;
    const float su = sx;
    const bool isTeamwork = (lay.tpl == "teamwork" || c.type == CardType::Teamwork);
    const float rotDeg = (isTeamwork ? 90.0f : 0.0f) + (v.rotated ? 180.0f : 0.0f);
    const float rad = rotDeg * (PI / 180.0f);
    const float cs = std::cos(rad), sn = std::sin(rad);

    auto mapCenter = [&](PtRect b) -> Vector2 {
        float rx = static_cast<float>(b.x) + static_cast<float>(b.w) * 0.5f;
        float ry = static_cast<float>(b.y) + static_cast<float>(b.h) * 0.5f;
        if (v.rotated) {
            rx = 480.0f - rx;
            ry = 680.0f - ry;
        }
        return Vector2{d.x + rx * sx, d.y + ry * sy};
    };
    auto offsetPt = [&](Vector2 center, float lx, float ly) -> Vector2 {
        return Vector2{center.x + lx * cs - ly * sn, center.y + lx * sn + ly * cs};
    };

    const Color darkInk = withAlpha(Color{24, 21, 18, 255}, alpha);

    if (cl.hasTitle) {
        const Vector2 center = mapCenter(lay.titleBox);
        if (lay.tpl == "hero") {
            const Vector2 pos = offsetPt(center, cl.titleLx, 0.0f);
            cardTextCenteredAt(cl.title, pos.x, pos.y, cl.titleSz, darkInk, rotDeg, true);
        } else {
            cardTextCenteredAt(cl.title, center.x, center.y, cl.titleSz, darkInk, rotDeg, true);
        }
    }

    if (cl.hasType) {
        const Vector2 center = mapCenter(lay.typeBox);
        cardTextCenteredAt(cl.typeText, center.x, center.y, cl.typeSz, darkInk, rotDeg, true);
    }

    if (cl.hasRules) {
        const bool hasDomes = (!isTeamwork && c.type == CardType::Creature);
        const float boxTopOffset = hasDomes ? -5.0f * su : 0.0f;
        const Vector2 center = offsetPt(mapCenter(lay.rulesBox), 0.0f, boxTopOffset);
        const Color rulesInk = lay.lightRules ? withAlpha(Color{246, 246, 240, 255}, alpha) : darkInk;
        for (const auto& run : cl.runs) {
            const Vector2 pos = offsetPt(center, run.lx, run.ly);
            cardTextCenteredAt(run.text, pos.x, pos.y, cl.rulesSz, rulesInk, rotDeg, false);
        }
        for (const auto& ic : cl.icons) {
            drawInlineAtkIcon(offsetPt(center, ic.lx, ic.ly), cl.rulesSz, rotDeg, alpha);
        }
    }
}

// The original scan (or localized original scan when g_original is false), fitted into `r`, plus live overlays.
// Returns false while the scan is not loaded yet (the caller then draws the faceless card, never a synthetic frame).
bool drawOriginal(ImageCache& images, const CardView& v, Rectangle r, CardStyle style, bool localized) {
    const Card& c = *v.card;
    const float px = r.width * scale();
    const ArtCrop crop = localized ? ArtCrop::FullPt : ArtCrop::Full;
    std::optional<Texture2D> tex;
    if ((g_highRes || style == CardStyle::Large || px > 240.0f) && !c.imagePath.empty()) tex = images.get(c.imagePath, crop);
    if (!tex && !c.smallImagePath.empty()) tex = images.get(c.smallImagePath, crop);
    if (!tex && !c.imagePath.empty()) tex = images.get(c.imagePath, crop);   // the large scan is already here: better than waiting for the small one
    if (!tex) return false;

    const float a = v.alpha;
    const float tw = static_cast<float>(tex->width), th = static_cast<float>(tex->height);
    const float k = std::min(r.width / tw, r.height / th);
    const Rectangle d{r.x + (r.width - tw * k) / 2, r.y + (r.height - th * k) / 2, tw * k, th * k};
    const float s = d.width / 120.0f;

    // Shadow, picture, outline and every overlay below share one corner radius (kCardCorner of the short side);
    // the picture is clipped by the mask, not just framed, so its square corners never show.
    if (v.shadow) {
#ifdef __ANDROID__
        DrawRectangleRounded(Rectangle{d.x + 1.8f * s, d.y + 3.8f * s, d.width, d.height}, kCardRoundness, 8, withAlpha(Fade(BLACK, 0.36f), a));
#else
        DrawRectangleRounded(Rectangle{d.x + 2.2f * s, d.y + 4.8f * s, d.width, d.height}, kCardRoundness, 12, withAlpha(Fade(BLACK, 0.24f), a));
        DrawRectangleRounded(Rectangle{d.x + 1.0f * s, d.y + 2.2f * s, d.width, d.height}, kCardRoundness, 12, withAlpha(Fade(BLACK, 0.28f), a));
#endif
    }
    beginRounded(d.width / d.height);
    DrawTexturePro(*tex, v.rotated ? Rectangle{0, 0, -tw, -th} : Rectangle{0, 0, tw, th}, d, Vector2{0, 0}, 0.0f, withAlpha(WHITE, a));   // negative size = flipped on both axes = a half turn
    endRounded();
    if (localized) drawLocalizedPtText(c, v, d, a);
    DrawRectangleRoundedLinesEx(d, kCardRoundness, 12, std::max(1.0f, 0.8f * s), withAlpha(Fade(BLACK, 0.55f), a));
    liveOverlays(v, d, s, a, 1.0f);
    return true;
}

// Art-only card for crowded tables (3+ seats): the illustration in a Landscape-coloured frame, with the live numbers; nothing else.
void drawToken(ImageCache& images, const CardView& v, Rectangle d) {
    const Card& c = *v.card;
    const float s = d.width / 120.0f;
    const float a = v.alpha;
    // The art is cut out of the whole scan (the crop files are not always on disk, the whole scans always are): same region ImageCache::cropRect uses.
    std::optional<Texture2D> art;
    if (!c.imagePath.empty()) art = images.get(c.imagePath, ArtCrop::Full);
    if (!art && !c.smallImagePath.empty()) art = images.get(c.smallImagePath, ArtCrop::Full);
    if (!art) {
        drawFaceless(v, d, a);
        liveOverlays(v, d, s, a, 1.35f);
        return;
    }
    const Color tint = c.type == CardType::Hero ? Color{214, 170, 64, 255} : landscapeColor(c.landscape);
    DrawRectangleRounded(d, kCardRoundness, 12, withAlpha(darker(tint, 0.30f), a));
    const Rectangle inner{d.x + 4 * s, d.y + 4 * s, d.width - 8 * s, d.height - 8 * s};
    const float sw = static_cast<float>(art->width), sh = static_cast<float>(art->height);
    const Rectangle region{sw * 0.06f, sh * 0.14f, sw * 0.88f, sh * 0.375f};   // the illustration inside the printed card
    const float want = inner.width / inner.height;
    Rectangle src = region;
    if (region.width / region.height > want) { src.width = region.height * want; src.x = region.x + (region.width - src.width) / 2; }
    else { src.height = region.width / want; src.y = region.y + (region.height - src.height) * 0.35f; }
    if (v.rotated) { src.width = -src.width; src.height = -src.height; }
    DrawTexturePro(*art, src, inner, Vector2{0, 0}, 0.0f, withAlpha(WHITE, a));
    DrawRectangleRoundedLinesEx(d, kCardRoundness, 12, std::max(1.0f, 1.4f * s), withAlpha(Fade(BLACK, 0.6f), a));
    liveOverlays(v, d, s, a, 1.35f);
}

} // namespace

void drawLandscapeArt(ImageCache& images, const Card& landscapeCard, Rectangle r, Color tint) {
    auto tex = images.get(landscapeCard.imagePath, ArtCrop::LandscapeArt);
    if (!tex) {
        DrawRectangleRec(r, Fade(landscapeColor(landscapeCard.landscape), 0.18f));
        return;
    }
    DrawTexturePro(*tex, fillSource(*tex, r), r, Vector2{0, 0}, 0.0f, tint);
}

void drawCard(ImageCache& images, const CardView& v, Rectangle r, CardStyle style) {
    if (!v.card) return;
    const bool spin = std::fabs(v.rotationDeg) > 0.01f;
    if (spin) {
        const float cx = r.x + r.width * 0.5f, cy = r.y + r.height * 0.5f;
        rlPushMatrix();
        rlTranslatef(cx, cy, 0.0f);
        rlRotatef(v.rotationDeg, 0.0f, 0.0f, 1.0f);
        rlTranslatef(-cx, -cy, 0.0f);
    }
    const auto restore = [spin]() {
        if (spin) rlPopMatrix();
    };
    if (style == CardStyle::Token) {
        drawToken(images, v, r);
        restore();
        return;
    }
    if (!drawOriginal(images, v, r, style, !g_original)) {   // scan still downloading: neutral card until clean scan + text are ready
        drawFaceless(v, r, v.alpha);
        liveOverlays(v, r, r.width / 120.0f, v.alpha, 1.0f);
    }
    restore();
}

} // namespace cw::ui
