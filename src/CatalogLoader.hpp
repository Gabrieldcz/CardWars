#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "Ability.hpp"
#include "Card.hpp"
#include "CardCatalog.hpp"

namespace cw {

struct CatalogResult {
    std::vector<Card> cards;
    std::vector<std::string> warnings; // malformed records, API/cache fallbacks, tamper detection
    std::string source;                // "api" or "cache"
    CompileStats abilityStats;         // how many cards the engine fully executes
    TranslationStats translationStats;
    bool cacheTamperDetected = false;
};

// dataDir holds cards_cache.json, cards_cache.sig and pt_br.json.
// Tries the API first (all pages must arrive and match `total`, a partial fetch counts as failure),
// then falls back to the signed cache. A cache whose signature does not match is refused.
std::optional<CatalogResult> loadCatalog(const std::filesystem::path& dataDir, std::string& error);

} // namespace cw
