#pragma once
// Every build/source-dependent value lives here, with where it came from.
//
// SOURCE A = CarddWeb API, probed live on 2026-11-17
//            (/api/cards, /api/cards/cardtypes, /api/cards/landscapes).
// SOURCE B = RulesPal summary of the "Finn vs. Jake" rulebook, fetched 2026-11-17.
//            It is a summary produced by a fetch tool, NOT the printed rulebook.
//            Re-check every SOURCE B value against the physical rulebook.
// ASSUMPTION = not stated by any source I read; change it here if the rulebook says otherwise.

namespace cw::config {

// SOURCE A
inline constexpr const char* kApiCardsFirstPageUrl = "https://www.carddweeb.com/api/cards?limit=100&offset=0";
inline constexpr const char* kApiAllowedUrlPrefix = "https://www.carddweeb.com/api/";
inline constexpr const wchar_t* kUserAgent = L"CardWarsSchoolProto/1.0"; // API rejects an empty User-Agent
inline constexpr int kMaxPages = 50;             // 1002 cards / 100 per page = 11 pages at probe time
inline constexpr int kMaxCatalogCards = 20000;   // sanity bound, not an API value
inline constexpr const char* kCacheFileName = "cards_cache.json";
inline constexpr const char* kCacheSignatureFileName = "cards_cache.sig";
inline constexpr const char* kTranslationFileName = "pt_br.json"; // card names and rules text in Portuguese
// SOURCE A: probed 2026-11-17, GET <base>generated/medium/Wall_Of_Sand.png -> 200 image/png.
// The API returns paths like "generated/small/Wall_Of_Sand.png" (small is ~150 KB, medium ~1 MB).
inline constexpr const char* kImageBaseUrl = "https://www.carddweeb.com/CardImages/";

// SOURCE A: typeId values from /api/cards/cardtypes
inline constexpr int kTypeIdCreature = 0;
inline constexpr int kTypeIdSpell = 1;
inline constexpr int kTypeIdBuilding = 2;
inline constexpr int kTypeIdLandscape = 3;
inline constexpr int kTypeIdHero = 4;
inline constexpr int kTypeIdTeamwork = 5;
inline constexpr int kTypeIdOverlord = 6;
inline constexpr int kTypeIdCurse = 7;
inline constexpr int kTypeIdBarrier = 8;

// SOURCE A: landscapeId values from /api/cards/landscapes
inline constexpr int kLandscapeIdBluePlains = 0;
inline constexpr int kLandscapeIdCornfield = 1;
inline constexpr int kLandscapeIdUselessSwamp = 2;
inline constexpr int kLandscapeIdSandyLands = 3;
inline constexpr int kLandscapeIdNiceLands = 4;
inline constexpr int kLandscapeIdIcyLands = 5;
inline constexpr int kLandscapeIdRainbow = 6;   // cost-0 cards in the sample use this id
inline constexpr int kLandscapeIdLavaFlats = 7;

// SOURCE B
inline constexpr int kStartingHp = 25;
inline constexpr int kMinDeckSize = 40;
inline constexpr int kMaxCopiesPerCard = 3;
inline constexpr int kLaneCount = 4;
inline constexpr int kStartingHandSize = 5;
inline constexpr int kDrawPerTurn = 1;
inline constexpr int kActionsPerTurn = 2;
inline constexpr int kMulliganMinCreatures = 2;     // fewer than this in opening hand allows one mulligan
inline constexpr int kMaxMulligansPerGame = 1;

// SOURCE B (section heading): 1 Action draws 1 card. Spending 2 Actions is treated as drawing 2 cards (not stated explicitly).
inline constexpr int kCardsPerActionSpentDrawing = 1;

// SOURCE B: a player whose deck runs out does NOT lose; nothing else is stated, so the draw is simply skipped.
// (The engine logs it and keeps playing.)

// Starter-deck composition used by DeckBuilder (my choice for the demo, not a game rule).
inline constexpr int kStarterCreatureQuota = 28;
inline constexpr int kStarterBuildingQuota = 6;
inline constexpr int kStarterSpellQuota = 6;
inline constexpr int kStarterMaxCost = 4;  // 4 landscapes of one type can pay up to 4

} // namespace cw::config
