#pragma once
#include <memory>
#include <optional>
#include <string>

#include "Config.hpp"

namespace cw {

struct Ability; // defined in Ability.hpp

enum class CardType : int {
    Creature = config::kTypeIdCreature,
    Spell = config::kTypeIdSpell,
    Building = config::kTypeIdBuilding,
    Landscape = config::kTypeIdLandscape,
    Hero = config::kTypeIdHero,
    Teamwork = config::kTypeIdTeamwork,
    Overlord = config::kTypeIdOverlord,
    Curse = config::kTypeIdCurse,
    Barrier = config::kTypeIdBarrier,
};

enum class LandscapeType : int {
    BluePlains = config::kLandscapeIdBluePlains,
    Cornfield = config::kLandscapeIdCornfield,
    UselessSwamp = config::kLandscapeIdUselessSwamp,
    SandyLands = config::kLandscapeIdSandyLands,
    NiceLands = config::kLandscapeIdNiceLands,
    IcyLands = config::kLandscapeIdIcyLands,
    Rainbow = config::kLandscapeIdRainbow,
    LavaFlats = config::kLandscapeIdLavaFlats,
};

// None: the card has no rules text. Supported: the engine executes the whole text.
// Unsupported: the text exists but at least one sentence is not implemented, so the card plays as its bare stats.
enum class AbilityStatus { None, Supported, Unsupported };

struct Card {
    int id = -1;
    std::string name;
    CardType type = CardType::Creature;
    LandscapeType landscape = LandscapeType::Rainbow;
    std::optional<int> cost;
    std::optional<int> attack;
    std::optional<int> defense;
    std::string ability;
    std::string imagePath;      // API "getOptimizedImage" (medium), relative to config::kImageBaseUrl
    std::string smallImagePath; // API "getSmallImage", relative to config::kImageBaseUrl

    std::string namePt;     // Portuguese name from data/pt_br.json, empty when missing
    std::string abilityPt;  // Portuguese rules text, empty when missing
    AbilityStatus abilityStatus = AbilityStatus::None;
    std::shared_ptr<const Ability> program; // compiled effects, set when abilityStatus == Supported
    // Schoolhouse: the compiled form of the Floop ability this Creature borrowed until end of turn. It only counts while the Lane's tags say so
    // (Lane::tags["_lost"] == the turn number); a scripted donor is found by Lane::tags["_donor"] (its card id).
    std::shared_ptr<const Ability> borrowedProgram;
    int owner = -1; // player index that owns this physical card (cards always return to their owner's hand/discard)
    // Set while an effect changed `landscape` only until the end of the turn ("becomes a Rainbow card until the end of your turn"): the
    // printed type to go back to. The rules restore every card in every zone when the turn ends (Game::finishTurn).
    std::optional<LandscapeType> printedLandscape;

    const std::string& displayName() const { return namePt.empty() ? name : namePt; }
    const std::string& displayAbility() const { return abilityPt.empty() ? ability : abilityPt; }
};

inline std::optional<CardType> cardTypeFromId(int id) {
    if (id >= config::kTypeIdCreature && id <= config::kTypeIdBarrier) return static_cast<CardType>(id);
    return std::nullopt;
}

inline std::optional<LandscapeType> landscapeFromId(int id) {
    if (id >= config::kLandscapeIdBluePlains && id <= config::kLandscapeIdLavaFlats) return static_cast<LandscapeType>(id);
    return std::nullopt;
}

inline const char* toString(CardType t) {
    switch (t) {
        case CardType::Creature: return "Creature";
        case CardType::Spell: return "Spell";
        case CardType::Building: return "Building";
        case CardType::Landscape: return "Landscape";
        case CardType::Hero: return "Hero";
        case CardType::Teamwork: return "Teamwork";
        case CardType::Overlord: return "Overlord";
        case CardType::Curse: return "Curse";
        case CardType::Barrier: return "Barrier";
    }
    return "?";
}

inline const char* toString(LandscapeType t) {
    switch (t) {
        case LandscapeType::BluePlains: return "BluePlains";
        case LandscapeType::Cornfield: return "Cornfield";
        case LandscapeType::UselessSwamp: return "UselessSwamp";
        case LandscapeType::SandyLands: return "SandyLands";
        case LandscapeType::NiceLands: return "NiceLands";
        case LandscapeType::IcyLands: return "IcyLands";
        case LandscapeType::Rainbow: return "Rainbow";
        case LandscapeType::LavaFlats: return "LavaFlats";
    }
    return "?";
}

// Portuguese display names (glossary shared with the card translations).
inline const char* ptName(CardType t) {
    switch (t) {
        case CardType::Creature: return "Criatura";
        case CardType::Spell: return "Magia";
        case CardType::Building: return "Construção";
        case CardType::Landscape: return "Terreno";
        case CardType::Hero: return "Herói";
        case CardType::Teamwork: return "Trabalho em equipe";
        case CardType::Overlord: return "Senhor supremo";
        case CardType::Curse: return "Maldição";
        case CardType::Barrier: return "Barreira";
    }
    return "?";
}

inline const char* ptName(LandscapeType t) {
    switch (t) {
        case LandscapeType::BluePlains: return "Planícies Azuis";
        case LandscapeType::Cornfield: return "Milharal";
        case LandscapeType::UselessSwamp: return "Pântano Inútil";
        case LandscapeType::SandyLands: return "Terras Arenosas";
        case LandscapeType::NiceLands: return "Terras Gentis";
        case LandscapeType::IcyLands: return "Terras Geladas";
        case LandscapeType::Rainbow: return "Arco-Íris";
        case LandscapeType::LavaFlats: return "Planícies de Lava";
    }
    return "?";
}

// Types the engine can play. Teamwork cards are played from the hand like any card (Doubles Tournament rulebook p.6) but stay in front of
// the player instead of in a Lane. Hero/Overlord/Curse/Barrier rules are UNKNOWN to me, so they are excluded.
inline bool isPlayableType(CardType t) {
    return t == CardType::Creature || t == CardType::Spell || t == CardType::Building || t == CardType::Teamwork;
}

} // namespace cw
