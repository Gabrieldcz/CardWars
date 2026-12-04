#pragma once
// Compiled card effects. The API gives rules text in English; compileAbility() turns the sentences it
// understands into data, and refuses the whole card (Unsupported) when any sentence is not understood.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Card.hpp"

namespace cw {

enum class TargetKind {
    None, AnyCreature, OpposingCreature, FriendlyCreature, Player, CreatureOrPlayer,
    OpposingLandscape,          // a Landscape of the opponent (side + lane)
    EmptyFriendlyLane,          // one of your Lanes with no Creature
    FriendlyCreatureOrPlayer,   // your or your teammate's Creature, or either of you
    OpposingCreatureOrPlayer,   // an opposing Creature or the opponent
    AnyBuilding,                // a Building in play (side + lane)
    TeamCreature,               // a friendly creature, including your teammate's
    OwnedCreature,              // a Creature you own (even if another player currently controls it)
    OpposingPlayer,
    OtherPlayer,                // any player except the one who plays the card ("another player", teammates included)
    AnyLandscape,               // any Landscape of any player (side + lane, isLandscape): "target Landscape"
};

enum class OpKind {
    Draw,                 // n cards, active player
    DrawPerEmptyLane,
    DrawPerBuilding,
    DrawPerFloopedCreature,
    EachPlayerDraws,      // n
    TargetPlayerDraws,    // n, target Player
    DrawThenDiscard,      // n = cards drawn, m = cards discarded (chosen by the player)
    DamageCreature,       // n, target creature
    DamageCreatureOrPlayer,
    DamageEachOpposing,   // n
    DamageOpponent,       // n
    HealTargetCreature,   // n, friendly creature
    HealEachOwnCreature,  // n
    HealSelfCreature,     // n, the creature that owns the ability
    HealSelfPlayer,       // n
    HealEachPlayer,       // n
    HealTargetPlayer,     // n, target Player
    DestroyCreature,      // target creature
    DestroyAllAtkAtLeast, // n
    ReadyAllOwn,
    BuffAllOwnAtk,        // +n this turn
    BuffTargetAtk,        // +n this turn, friendly creature
    BuffAdjacentAtk,      // +n this turn, around the source
    DebuffOpposingAtk,    // -n this turn on every opposing creature
    BuffAllAtk,           // +n this turn on every creature
    GainActions,          // n
    LoseHp,               // n, active player
    ReturnOwnToHand,      // target friendly creature
    HealSelfPlayerPerDiscardGroup, // n per m cards in the owner's discard pile
    DamageCreaturePerOwnLandscape, // n per own landscape of type `countLandscape`, target creature
    DamageCreaturePerDiscardGroup, // n per m cards in the owner's discard pile, target creature
    DamageOpponentPerHandCard,     // n per card in the opponent's hand
};

struct Op {
    OpKind kind = OpKind::Draw;
    int n = 0;
    int m = 0;
    TargetKind target = TargetKind::None;
    std::optional<LandscapeType> filterType;     // target creature must be of this landscape type
    std::optional<LandscapeType> countLandscape; // own landscape type counted by DamageCreaturePerOwnLandscape
};

// Bonus the card gives to ITSELF while it is in play.
struct Mod {
    enum class Count {
        Fixed, PerDamage, PerDifferentLandscape, PerLandscapeOfType, PerDiscardGroup, PerOtherOwnCreatureOfType,
        PerFloopedOwnCreature, PerSpellPlayedThisTurn, PerEmptyOwnLane, PerLandscapeInPlay, PerOwnCreatureOfType,
        PerOwnCreatureWithSameName,
    };
    enum class Cond {
        None, NoOpposingInLane, BuildingInLane, ExactDamage, NoDamage, DamageAtLeast, ControlLandscapeOfType, SelfFlooped,
        AttackingCreatureOnType,        // only while this creature attacks a creature standing on a landscape of `type`
        DefendingAgainstCreatureOnType, // only while this creature defends against an attacker standing on `type`
    };
    Count count = Count::Fixed;
    Cond cond = Cond::None;
    int atk = 0;           // per unit (or fixed) bonus
    int def = 0;
    int divisor = 1;       // PerDiscardGroup: one unit per `divisor` cards in the discard pile
    int threshold = 0;     // ExactDamage / DamageAtLeast
    LandscapeType type = LandscapeType::Rainbow;
};

// Bonus the card gives to OTHER creatures.
struct Aura {
    enum class Scope { Adjacent, LaneFriendly, LaneAll, LaneOpposing, AllFriendly };
    Scope scope = Scope::Adjacent;
    std::optional<LandscapeType> onlyType;
    std::optional<LandscapeType> exceptType;
    bool onlyFlooped = false;
    bool excludeSelf = false;
    std::optional<LandscapeType> whileAttackingCreatureOnType; // aura only applies while that creature attacks such a target
    int atk = 0;
    int def = 0;
};

enum class TriggerKind { EntersPlay, ReplacesCreature, StartOfYourTurn, AfterCombat, DefeatsOpposing, EntersPlayNotFromHand };

struct Trigger {
    TriggerKind kind = TriggerKind::EntersPlay;
    std::vector<Op> ops;
};

struct Activated {
    bool floop = false;     // FLOOP >>> ...
    int actionCost = 0;     // Pay N action >>> ...
    std::vector<Op> ops;
};

struct Ability {
    std::vector<Mod> mods;
    std::vector<Aura> auras;
    std::vector<Trigger> triggers;
    std::optional<Activated> activated;
    std::vector<Op> spell; // effects of a Spell when it is played

    // The one target the player must choose for these ops (None when no choice is needed).
    static TargetKind targetFor(const std::vector<Op>& ops);
};

struct CompileResult {
    AbilityStatus status = AbilityStatus::None;
    std::shared_ptr<const Ability> program;
    std::string reason; // first sentence that was not understood (Unsupported only)
};

// Pure. Understands a documented subset of the English rules text, see Ability.cpp.
CompileResult compileAbility(const Card& card);

// Pure. True when a card has the Whump keyword (Armourdillos whose rules text starts with "Whump").
bool isWhumpCard(const Card& card);

// Compiles every card in place and returns how many ended up Supported / Unsupported.
struct CompileStats {
    int none = 0, supported = 0, unsupported = 0;
};
CompileStats attachAbilities(std::vector<Card>& cards);

} // namespace cw
