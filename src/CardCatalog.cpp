#include "CardCatalog.hpp"

#include <stdexcept>
#include <string>

namespace cw {

namespace {

using nlohmann::json;

std::optional<int> readOptionalInt(const json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) return std::nullopt;
    if (!it->is_number_integer()) throw std::runtime_error(std::string("field '") + key + "' is not an integer");
    return it->get<int>();
}

int readRequiredInt(const json& obj, const char* key) {
    const auto v = readOptionalInt(obj, key);
    if (!v) throw std::runtime_error(std::string("missing field '") + key + "'");
    return *v;
}

std::string readOptionalString(const json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) return {};
    if (!it->is_string()) throw std::runtime_error(std::string("field '") + key + "' is not a string");
    return it->get<std::string>();
}

Card parseCard(const json& obj) {
    if (!obj.is_object()) throw std::runtime_error("record is not an object");

    Card c;
    c.id = readRequiredInt(obj, "id");
    c.name = readOptionalString(obj, "name");
    if (c.name.empty()) throw std::runtime_error("missing name");

    const int typeId = readRequiredInt(obj, "typeId");
    const auto type = cardTypeFromId(typeId);
    if (!type) throw std::runtime_error("unknown typeId " + std::to_string(typeId));
    c.type = *type;

    // SOURCE A: Hero cards (typeId 4) arrive with landscapeId null. Only playable types need a landscape.
    const auto landscapeId = readOptionalInt(obj, "landscapeId");
    if (landscapeId) {
        const auto landscape = landscapeFromId(*landscapeId);
        if (!landscape) throw std::runtime_error("unknown landscapeId " + std::to_string(*landscapeId));
        c.landscape = *landscape;
    } else if (isPlayableType(c.type) || c.type == CardType::Landscape) {
        throw std::runtime_error("missing field 'landscapeId'");
    }

    c.cost = readOptionalInt(obj, "cost");
    c.attack = readOptionalInt(obj, "attack");
    c.defense = readOptionalInt(obj, "defense");
    c.ability = readOptionalString(obj, "ability");
    c.imagePath = readOptionalString(obj, "getOptimizedImage");
    c.smallImagePath = readOptionalString(obj, "getSmallImage");

    if (isPlayableType(c.type)) {
        if (!c.cost || *c.cost < 0) throw std::runtime_error("playable card without a valid cost");
    }
    if (c.type == CardType::Creature) {
        if (!c.attack || *c.attack < 0) throw std::runtime_error("creature without valid attack");
        // 0 is a printed value (Husker Knight 0/0 gets its stats from its text); only a missing or negative DEF is malformed
        if (!c.defense || *c.defense < 0) throw std::runtime_error("creature without valid defense");
    }
    return c;
}

} // namespace

ApiPage parseApiPage(const std::string& body) {
    json root;
    try {
        root = json::parse(body);
    } catch (const json::parse_error& e) {
        throw std::runtime_error(std::string("invalid JSON: ") + e.what());
    }
    if (!root.is_object()) throw std::runtime_error("response is not an object");

    const auto data = root.find("data");
    if (data == root.end() || !data->is_array()) throw std::runtime_error("response has no 'data' array");

    ApiPage page;
    page.data = *data;
    page.total = readRequiredInt(root, "total");
    page.next = readOptionalString(root, "next");
    return page;
}

ParseOutcome parseCardArray(const json& array) {
    ParseOutcome out;
    if (!array.is_array()) {
        out.errors.emplace_back("card list is not an array");
        return out;
    }
    out.cards.reserve(array.size());
    for (const auto& rec : array) {
        try {
            out.cards.push_back(parseCard(rec));
        } catch (const std::exception& e) {
            std::string label = "?";
            if (rec.is_object() && rec.contains("id") && rec["id"].is_number_integer()) label = std::to_string(rec["id"].get<int>());
            out.errors.push_back("card id " + label + ": " + e.what());
        }
    }
    return out;
}

TranslationStats applyTranslations(std::vector<Card>& cards, const nlohmann::json& table) {
    TranslationStats stats;
    for (Card& c : cards) {
        if (!isPlayableType(c.type) && c.type != CardType::Hero) continue;
        const auto it = table.is_object() ? table.find(std::to_string(c.id)) : table.end();
        if (table.is_object() && it != table.end() && it->is_object()) {
            const auto n = it->find("n");
            const auto a = it->find("a");
            if (n != it->end() && n->is_string()) c.namePt = n->get<std::string>();
            if (a != it->end() && a->is_string()) c.abilityPt = a->get<std::string>();
            ++stats.applied;
        } else if (isPlayableType(c.type)) {
            ++stats.missing;
        }
    }
    return stats;
}

std::string contentSignature(const std::string& content) {
    // Salt is part of the program on purpose; see the header comment for what this does and does not stop.
    static const std::string salt = "cw-proto/2026/scholar-tamper-guard/";
    std::uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](unsigned char c) {
        h ^= c;
        h *= 1099511628211ULL;
    };
    for (const unsigned char c : salt) mix(c);
    for (const unsigned char c : content) mix(c);
    static const char* hex = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = hex[h & 0xF];
        h >>= 4;
    }
    return out;
}

} // namespace cw
