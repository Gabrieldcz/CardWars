#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Card.hpp"

namespace cw {

struct ParseOutcome {
    std::vector<Card> cards;
    std::vector<std::string> errors; // malformed records; they are NOT added to cards
};

struct ApiPage {
    nlohmann::json data; // array of raw card objects
    std::string next;    // empty when there is no next page
    int total = 0;
};

// Pure: throws std::runtime_error on invalid JSON or a body without the paginated envelope.
ApiPage parseApiPage(const std::string& body);

// Pure: one malformed record never aborts the batch, it is reported in errors.
ParseOutcome parseCardArray(const nlohmann::json& array);

struct TranslationStats {
    int applied = 0;
    int missing = 0; // playable cards without a translation entry
};

// `table` is an object mapping the card id (as a string) to {"n": name, "a": rules text}. Pure.
TranslationStats applyTranslations(std::vector<Card>& cards, const nlohmann::json& table);

// Deterrent against editing the local card cache to cheat: the cache is stored with a signature
// (FNV-1a 64 over a private salt plus the content). It stops casual edits; it cannot stop someone who rebuilds the program.
std::string contentSignature(const std::string& content);

std::string contentSignature(const std::string& content);

} // namespace cw
