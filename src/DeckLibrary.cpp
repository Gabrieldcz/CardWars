#include "DeckLibrary.hpp"

#include <fstream>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

namespace cw {

namespace {

std::optional<LandscapeType> landscapeByName(const std::string& s) {
    static const std::map<std::string, LandscapeType> names = {
        {"BluePlains", LandscapeType::BluePlains}, {"Cornfield", LandscapeType::Cornfield}, {"UselessSwamp", LandscapeType::UselessSwamp},
        {"SandyLands", LandscapeType::SandyLands}, {"NiceLands", LandscapeType::NiceLands}, {"IcyLands", LandscapeType::IcyLands},
        {"LavaFlats", LandscapeType::LavaFlats},   {"Rainbow", LandscapeType::Rainbow},
    };
    const auto it = names.find(s);
    if (it == names.end()) return std::nullopt;
    return it->second;
}

std::string stringOr(const nlohmann::json& d, const char* key, const std::string& fallback = "") {
    const auto it = d.find(key);
    return it != d.end() && it->is_string() ? it->get<std::string>() : fallback;
}

} // namespace

std::vector<DeckDef> parseDeckDefs(const std::string& jsonText, std::vector<std::string>& errors) {
    std::vector<DeckDef> out;
    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonText);
    } catch (const std::exception& e) {
        errors.push_back(std::string("decks.json inválido: ") + e.what());
        return out;
    }
    const auto& list = root.is_object() && root.contains("decks") ? root["decks"] : root;
    if (!list.is_array()) {
        errors.push_back("decks.json: esperado uma lista em \"decks\"");
        return out;
    }
    for (const auto& d : list) {
        try {
            DeckDef def;
            def.id = d.at("id").get<std::string>();
            def.name = d.at("name").get<std::string>();
            def.set = stringOr(d, "set");
            def.note = stringOr(d, "note");
            def.verified = d.value("verified", false);
            def.heroId = d.contains("hero") && d["hero"].is_number_integer() ? d["hero"].get<int>() : -1;
            def.nameEn = stringOr(d, "name_en");
            def.character = stringOr(d, "character");
            def.product = stringOr(d, "product");
            def.edition = stringOr(d, "edition");
            def.collection = stringOr(d, "collection");
            def.format = stringOr(d, "format", "duel");
            def.status = stringOr(d, "status", "full-list");
            def.evidence = stringOr(d, "evidence", def.verified ? "publisher" : "none");
            def.conflict = stringOr(d, "conflict");
            def.expectedTotal = d.value("expected_total", 0);
            if (def.expectedTotal < 0) throw std::runtime_error("expected_total inválido");

            const auto& ls = d.at("landscapes");
            if (!ls.is_array()) throw std::runtime_error("terrenos: esperado uma lista");
            const bool listed = d.contains("cards") && d["cards"].is_array() && !d["cards"].empty();
            // a deck with a published list needs its four Landscapes; an announced one may have none
            if (ls.size() != static_cast<std::size_t>(config::kLaneCount) && (listed || !ls.empty())) throw std::runtime_error("precisa de 4 terrenos");
            for (std::size_t i = 0; i < ls.size(); ++i) {
                const auto t = landscapeByName(ls[i].get<std::string>());
                if (!t || *t == LandscapeType::Rainbow) throw std::runtime_error("terreno desconhecido: " + ls[i].get<std::string>());
                def.landscapes[i] = *t;
            }
            for (const auto& c : d.at("cards")) {
                const int id = c.at(0).get<int>();
                const int copies = c.at(1).get<int>();
                if (copies < 1) throw std::runtime_error("número de cópias inválido");
                def.cards.push_back({id, copies});
            }
            if (d.contains("teamwork") && d["teamwork"].is_array()) for (const auto& t : d["teamwork"]) def.teamwork.push_back(t.get<int>());
            if (d.contains("landscape_types_known") && d["landscape_types_known"].is_array()) {
                for (const auto& t : d["landscape_types_known"]) {
                    if (const auto type = landscapeByName(t.get<std::string>())) def.knownLandscapes.push_back(*type);
                }
            }
            if (d.contains("sources") && d["sources"].is_array()) {
                for (const auto& s : d["sources"]) def.sources.push_back({stringOr(s, "url"), stringOr(s, "page")});
            }
            out.push_back(std::move(def));
        } catch (const std::exception& e) {
            errors.push_back(std::string("deck ignorado: ") + e.what());
        }
    }
    return out;
}

std::string serializeCustomDecks(const std::vector<DeckDef>& decks) {
    nlohmann::json root;
    nlohmann::json arr = nlohmann::json::array();
    for (const DeckDef& d : decks) {
        nlohmann::json j;
        j["id"] = d.id;
        j["name"] = d.name;
        j["set"] = d.set.empty() ? "Deck personalizado" : d.set;
        j["product"] = d.product.empty() ? "Meus Decks" : d.product;
        j["collection"] = "custom";
        j["format"] = d.format.empty() ? "duel" : d.format;
        j["status"] = "full-list";
        j["evidence"] = "custom";
        j["verified"] = false;
        if (d.heroId >= 0) j["hero"] = d.heroId;
        nlohmann::json lands = nlohmann::json::array();
        for (const LandscapeType t : d.landscapes) lands.push_back(toString(t));
        j["landscapes"] = std::move(lands);
        nlohmann::json cards = nlohmann::json::array();
        for (const auto& [id, copies] : d.cards) {
            if (copies > 0) cards.push_back(nlohmann::json::array({id, copies}));
        }
        j["cards"] = std::move(cards);
        arr.push_back(std::move(j));
    }
    root["decks"] = std::move(arr);
    return root.dump(2);
}

std::vector<DeckDef> loadCustomDecks(const std::filesystem::path& file, std::vector<std::string>& errors) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    auto defs = parseDeckDefs(ss.str(), errors);
    for (DeckDef& d : defs) {
        d.collection = "custom";
        d.verified = false;
        if (d.product.empty()) d.product = "Meus Decks";
    }
    return defs;
}

bool saveCustomDecks(const std::filesystem::path& file, const std::vector<DeckDef>& decks) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << serializeCustomDecks(decks);
    return static_cast<bool>(out);
}

BuiltDeck buildDeck(const DeckDef& def, const std::vector<Card>& catalog) {
    BuiltDeck out;
    out.landscapes = def.landscapes;
    std::map<int, const Card*> byId;
    for (const Card& c : catalog) byId[c.id] = &c;

    for (const auto& [id, copies] : def.cards) {
        const auto it = byId.find(id);
        if (it == byId.end()) {
            out.error = "a carta " + std::to_string(id) + " não existe no catálogo";
            return out;
        }
        const Card& card = *it->second;
        out.lines.push_back({card, copies});
        out.total += copies;
        if (card.abilityStatus == AbilityStatus::Unsupported) {
            out.unsupportedCopies += copies;
            out.unsupportedNames.push_back(card.displayName());
        }
        if (!isPlayableType(card.type) && out.blockedReason.empty()) {
            out.blockedReason = card.displayName() + " (" + ptName(card.type) + ") ainda não pode ser jogada";
        }
        if (copies > config::kMaxCopiesPerCard) {
            out.error = card.displayName() + ": mais de " + std::to_string(config::kMaxCopiesPerCard) + " cópias";
            return out;
        }
    }
    if (def.expectedTotal > 0 && out.total != def.expectedTotal) {
        out.error = "a lista publicada tem " + std::to_string(def.expectedTotal) + " cartas, mas a soma é " + std::to_string(out.total);
        return out;
    }
    if (out.total < config::kMinDeckSize) {
        out.error = "o deck tem " + std::to_string(out.total) + " cartas, o mínimo é " + std::to_string(config::kMinDeckSize);
        return out;
    }
    if (def.heroId >= 0) {
        const auto it = byId.find(def.heroId);
        if (it == byId.end() || it->second->type != CardType::Hero) {
            out.error = "o Herói " + std::to_string(def.heroId) + " não existe no catálogo";
            return out;
        }
        out.hero = *it->second;
    }
    if (!out.blockedReason.empty()) {
        out.error = out.blockedReason;   // the list is real, the engine just cannot play it yet
        return out;
    }
    for (const auto& [card, copies] : out.lines) {
        if (card.type == CardType::Creature && (!card.attack || !card.defense)) {
            out.error = card.displayName() + ": criatura sem ATQ/DEF";
            return out;
        }
        for (int i = 0; i < copies; ++i) out.cards.push_back(card);
    }
    return out;
}

DeckState deckState(const DeckDef& def, const BuiltDeck& built) {
    if (!def.hasList()) return DeckState::NoList;
    if (!built.error.empty()) return DeckState::Blocked;
    if (def.verified && def.evidence == "publisher" && built.unsupportedCopies == 0) return DeckState::Verified;
    return DeckState::Playable;
}

const char* deckStateLabel(DeckState state) {
    switch (state) {
        case DeckState::Verified: return "Jogável e verificado";
        case DeckState::Playable: return "Jogável, com ressalvas";
        case DeckState::Blocked: return "Ainda não jogável";
        case DeckState::NoList: return "Lista não publicada";
    }
    return "";
}

} // namespace cw
