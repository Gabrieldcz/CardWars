#pragma once
// Rules engine for a Card Wars match. Every public action validates the rules and returns a reason in
// Portuguese when it refuses; nothing here depends on the UI, so the same checks protect hot-seat and bot games.
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "Ability.hpp"
#include "Card.hpp"
#include "Config.hpp"

namespace cw {

inline constexpr int kMaxPlayers = 4;
inline constexpr int kDoublesHp = 40;

enum class MatchFormat { Duel, ThreeWay, FourWay, Doubles };

constexpr int seatsFor(MatchFormat format) {
    if (format == MatchFormat::Duel) return 2;
    if (format == MatchFormat::ThreeWay) return 3;
    return 4;
}

constexpr const char* formatName(MatchFormat format) {
    switch (format) {
        case MatchFormat::Duel: return "1x1";
        case MatchFormat::ThreeWay: return "1x1x1";
        case MatchFormat::FourWay: return "1x1x1x1";
        case MatchFormat::Doubles: return "2x2";
    }
    return "";
}

struct LanePosition {
    int side;
    int lane;
    bool operator==(const LanePosition&) const = default;
};

struct Lane {
    std::optional<Card> creature;
    int damage = 0;          // damage tokens on the creature
    bool exhausted = false;  // fought or floop-ed this turn
    bool flooped = false;    // used a Floop ability (stays until the owner's next Ready)
    int tempAtk = 0;         // "+N ATK this turn" effects
    int attackTokens = 0;    // [ATTACK] tokens: +1 ATK each while the creature stays in play
    bool onceThisTurn = false; // the creature's "once per turn" effect already happened (Lava Ants)
    std::optional<Card> building;
    bool buildingFlooped = false;
    bool buildingOnceThisTurn = false; // Scrappy's Salvage Bog
    bool frozen = false;     // a frozen token on this Landscape
    bool faceDown = false;   // Landscape turned face down: it has no Landscape type (Volcano)
    int activations = 0;     // non-Floop activated abilities of the creature used this turn
    int buildingActivations = 0;
    bool replaceDiscount = false; // Pyramidia: replacing the creature here costs 1 less this turn
    bool shielded = false;   // Cave of Solitude: cannot be targeted by the opponent or attacked until its owner's next turn
    // Counters that card scripts keep on the Creature standing here (burn tokens, "attacked this turn"...). Cleared when the Creature leaves.
    std::map<std::string, int> tags;
    // Counters that belong to the Landscape itself (they stay when a Creature leaves).
    std::map<std::string, int> landscapeTags;
    // Cards placed underneath the Creature standing here (Carmel Camel). They move with it, and go to their owners' discard piles when it leaves play.
    std::vector<Card> under;
    // Buildings played ADDITIONALLY in this Lane (Burly Lumberjack): `building` is always the most recent one, the older ones wait here.
    // Invariant: never non-empty while `building` is empty (Game::settle promotes the last one when the front Building leaves play).
    std::vector<Card> extraBuildings;
};

struct Player {
    std::string name;
    std::vector<Card> deck; // back() is the top of the deck
    std::vector<Card> hand;
    std::vector<Card> discard;
    std::array<LandscapeType, config::kLaneCount> landscapes{};
    std::array<Lane, config::kLaneCount> lanes{};
    std::optional<Card> hero;
    bool heroUsedThisTurn = false;
    int hp = config::kStartingHp;
    bool eliminated = false;
    int mulligansUsed = 0;
    int spellsPlayedThisTurn = 0;
    std::vector<LandscapeType> playedThisTurn; // Landscape type of every card this player played this turn
    std::vector<std::string> playedNamesThisTurn; // printed (English) name of every card this player played this turn, in order (Business Dog)
    int freeCostOneCredits = 0;                // Carrier Crab: the next card with cost 1 this turn is free
    int replacedThisTurn = 0;                  // creatures this player replaced on their own turn (Lumpy Space Princess)
    bool noCombatDamageThisTurn = false;       // Falling Star
    std::vector<Card> timeout;                 // the time-out zone: cards put there are out of the game until an effect returns them
    std::vector<Card> removedFromGame;         // "remove from the game": gone for good (never returned); kept only so that no card is ever lost from the books
    std::map<std::string, int> tags;           // counters kept by card scripts for this player
    // Teamwork (Doubles Tournament rulebook p.6): the Teamwork card this player controls. It sits in front of the player, between the
    // Landscapes, and occupies no Lane. A player has at most one; playing another replaces it (the old one goes to its owner's discard pile).
    std::optional<Card> teamwork;
    // Facts about this player's current turn, reset for every player at the start of every turn. Teamwork conditions read them
    // ("if you drew 3 or more cards this turn", "if you played a Creature with cost 2 or greater this turn").
    int drawnThisTurn = 0;
    int creaturesPlayedThisTurn = 0;
    int maxCreatureCostThisTurn = -1;          // printed cost of the most expensive Creature played this turn; -1 when none
    int discardAtTurnStart = 0;                // size of the discard pile when the current turn began: cards placed in it this turn are the ones after it (TailGator)
};

struct ActionResult {
    bool ok = false;
    std::string message;
};

struct Target {
    int side = -1;       // player index that owns the creature/Landscape, or the targeted player
    int lane = -1;       // lane (ignored when isPlayer)
    bool isPlayer = false;
    bool isLandscape = false; // the Landscape of that lane, not the Creature on it
    bool isBuilding = false;  // the Building of that lane
    bool operator==(const Target&) const = default;
};

struct TargetSpec {
    TargetKind kind = TargetKind::None;
    std::optional<LandscapeType> filter;
    std::string prompt; // shown to the player while choosing
};

struct PlayerSetup {
    std::string name;
    std::vector<Card> deck;
    std::array<LandscapeType, config::kLaneCount> landscapes{};
    std::optional<Card> hero;
};

struct GameOptions {
    std::uint32_t seed = 1;
    bool shuffleDecks = true;
    std::optional<int> firstPlayer; // random when empty
    MatchFormat format = MatchFormat::Duel;
    bool unrestrictedMulligan = false; // online games use the optional mulligan from the rulebook
};

enum class Phase { Main, Fight, Over };

struct PendingDiscard {
    int player = 0;
    int count = 0;
};

// One line of a Pick choice. `cardId` (catalogue id, -1 for none) lets the UI show that card next to the label.
struct PickOption {
    std::string label;
    int cardId = -1;
    int botScore = 0;   // the bot takes the highest score; an optional choice is declined when every score is negative
};

struct ScriptAccess;   // friend of Game, see CardScripts.hpp

// A decision the rules ask a player to make before anything else can happen. It can belong to the player
// whose turn it is NOT (an effect that makes the opponent discard), so the UI must ask the right person.
struct PendingChoice {
    enum class Kind {
        Discard,             // discard `count` cards (only `onlyType` if set)
        DiscardOrDecline,    // may discard a card; declining has a consequence (`then`)
        FreezeOwnOrDecline,  // may freeze one of their unfrozen Landscapes; declining has a consequence
        RevealTop,           // "you may reveal the top card of <deckOwner>'s deck": accept (Command::Reveal) or decline
        PlayRevealed,        // "you may play it for free": choose a Lane / the targets (Command::PlayRevealed) or decline
        Pick,                // choose one of `options` (Command::Pick) or, when `optional`, decline; the script continues in `onPick`
    };
    enum class Then { None, DrawIfDiscarded, DrawAfter, BuffSourceIfDeclined, DrawTwoIfDeclined, DestroySourceIfDeclined };
    Kind kind = Kind::Discard;
    int player = 0;
    int count = 1;
    std::optional<CardType> onlyType;
    std::string prompt;
    Then then = Then::None;
    int srcSide = -1;
    int srcLane = -1;
    int amount = 0;
    bool discardedAny = false;
    // RevealTop / PlayRevealed
    int deckOwner = -1;
    int revealId = -1;                              // links the Reveal and RevealResolved events
    std::optional<LandscapeType> excludedType;      // a revealed card of this type may not be played (Dune Bug: SandyLands)
    bool makeRainbow = false;                       // Grim Exchange: the revealed card becomes a Rainbow card when played
    std::optional<Card> revealed;                   // PlayRevealed: the card exactly as it was revealed
    // Pick: a generic decision made by `player` (name a card, choose a letter, vote, pick one of the revealed cards, yes/no...).
    std::vector<PickOption> options;
    bool optional = false;
    bool mandatory = false;   // PlayRevealed: the card MUST be played ("play the top card of your deck for free"): it cannot be declined
    // Runs when the player picks option `index`. Captures must be values (ids, numbers), never pointers: the Game is copied.
    std::function<void(ScriptAccess&, int)> onPick;
    std::function<void(ScriptAccess&)> onDecline;
};

// What a reveal looked like when it happened, so a presentation never has to look at the deck again.
enum class RevealKind { Public, Private };  // Public: everyone sees the face. Private: only `audience` does.
enum class RevealFate {
    Pending,          // the effect still waits for a decision
    StaysOnTop,       // the card remains on top of its deck, face down again
    PlayedFree,       // the card was put into play (lane in GameEvent::lane, or -1 for a Spell)
    Declined,         // the player who could play it chose not to
    NoPlacement,      // it could not be played: no free Lane, or no legal target
    ExcludedType,     // the effect forbids playing a card of that Landscape type
};

// What would happen if the active player's creature in `lane` fought now (computed with the same rules as fightWith).
struct FightPreview {
    bool valid = false;
    bool direct = false;
    int damageDealt = 0;
    int damageTaken = 0;
    bool defenderDies = false;
    bool attackerDies = false;
    std::string blockReason;
};

// Facts for the UI (animations, sounds). The rules never read them.
struct GameEvent {
    enum class Type { Damage, Heal, Draw, Destroy, Buff, Played, Floop, PlayerDamage, PlayerHeal, Attack, Freeze, Thaw, Token, Hero,
                      Reveal,          // the top card of a deck was revealed (see the reveal fields)
                      RevealResolved,  // what became of it (fate / lane)
                      Shuffle };       // a deck was shuffled (its pile loses any known top)
    Type type = Type::Damage;
    int side = 0;
    int lane = -1;
    int amount = 0;
    int cardId = -1; // Played: the card that entered play (for the UI to show it)

    // Reveal / RevealResolved. `card` is the identity at the instant of the reveal, recorded before anything moved or changed.
    int revealId = -1;
    int actor = -1;                 // who caused the effect
    int deckOwner = -1;             // whose deck it came from (== side)
    int deckCount = 0;              // cards in that deck at that instant, the revealed one included
    std::uint32_t audience = 0;     // bit n set: seat n may see the face
    RevealKind revealKind = RevealKind::Public;
    RevealFate fate = RevealFate::Pending;
    bool becomesRainbow = false;    // the effect turns the card into a Rainbow card once it is played
    std::optional<Card> card;

    bool visibleTo(int seat) const { return seat >= 0 && seat < 32 && ((audience >> seat) & 1u) != 0; }
};

// What happened in the match, offered to every card in play that has a script (see CardScripts.hpp). Nothing in the rules reads it.
struct ScriptEvent {
    enum class Kind {
        CardPlayed,         // side = who played it, card = the card (also a Spell)
        CreatureEntered,    // side/lane = where it entered, card
        CreatureLeft,       // destroyed, replaced or returned to hand: side/lane, card, amount = 0 destroyed / 1 replaced / 2 returned
        CreatureDamaged,    // side/lane = victim, amount = damage actually dealt, actor = who caused it (-1 unknown), other/otherLane = the Creature whose ability dealt it (-1 when none)
        CreatureHealed,     // side/lane, amount
        CreatureDestroyed,  // side/lane = where it stood, card
        PlayerDamaged,      // side = the player, amount, actor; other/otherLane = the Creature (side, Lane) whose attack or text dealt it, -1 when it came from something else
        PlayerHealed,       // side, amount
        CardsDrawn,         // side, amount
        CardDiscarded,      // side = whose hand, card
        TurnStarted,        // side = the active player
        TurnEnded,          // side
        FightStarted,       // side = the active player entering the Fight phase
        AttackDeclared,     // side/lane = the attacker, other/otherLane = the lane it attacks
        LaneChanged,        // side, lane = from, otherLane = to (other = the destination player, only set when the Creature changed player)
        LandscapeFrozen,    // side/lane
        LandscapeThawed,    // side/lane
        DeckShuffled,       // side
        CreatureBurned,     // side/lane = the Creature, amount = 1 (one event per burn token), actor
        CoinFlipped,        // side = who flipped, amount = 1 heads / 0 tails
        CombatDamage,       // a Creature dealt combat damage to a Creature: side/lane = the one that dealt it, other/otherLane = the victim, amount
        SpellCast,          // a Spell was cast, BEFORE its effects resolve: side = who cast it, card = the Spell, targets = what it targets (Endearing Elephant)
        PlayerBurned,       // side = the player that got a burn token (Player::tags["burn"]), amount = 1 (one event per token), actor
    };
    Kind kind = Kind::CardPlayed;
    int side = -1;
    int lane = -1;
    int other = -1;
    int otherLane = -1;
    int amount = 0;
    int actor = -1;
    const Card* card = nullptr;   // valid only during the callback
    const std::vector<Target>* targets = nullptr;   // CardPlayed: the targets the card was played with (valid only during the callback)
    int nth = 0;            // CreatureBurned: 1 for the first burn token `actor` put on a Creature this turn, 2 for the second...
    int burnTokens = 0;     // CreatureLeft / CreatureDestroyed: the burn tokens the Creature had when it left play
    int attackTokens = 0;   // CreatureLeft / CreatureDestroyed: the [ATTACK] tokens it had
};

class Game {
    friend std::uint64_t stateHash(const Game& game);
    friend struct ScriptAccess;

public:
    // Throws std::invalid_argument when a deck is illegal.
    Game(PlayerSetup a, PlayerSetup b, GameOptions options = {});
    Game(std::vector<PlayerSetup> setups, GameOptions options);

    // ----- pure rule helpers -----
    static std::optional<std::string> validateDeck(const std::vector<Card>& deck);
    static bool meetsLandscapeRequirement(const std::array<LandscapeType, config::kLaneCount>& landscapes, const Card& card);
    static bool meetsLandscapeRequirement(const std::array<LandscapeType, config::kLaneCount>& landscapes, const Card& card, int cost);

    // ----- setup -----
    ActionResult mulligan(int playerIndex);
    bool canMulligan(int side) const;
    void start();
    ActionResult forfeit(int side);

    // ----- Main phase actions of the active player (lane is 0-based) -----
    // Targets are given in the order of targetSpecs(handIndex).
    ActionResult playCardWithTargets(int handIndex, int lane, const std::vector<Target>& targets);
    ActionResult playCard(int handIndex, int lane, std::optional<Target> target = std::nullopt);
    ActionResult canPlay(int handIndex, int lane, std::optional<Target> target = std::nullopt) const;
    ActionResult canPlayWithTargets(int handIndex, int lane, const std::vector<Target>& targets) const; // every target slot checked, not only the first
    std::vector<TargetSpec> targetSpecs(int handIndex) const;
    std::vector<Target> legalTargetsFor(int handIndex, int specIndex) const;
    int effectiveCost(int playerIndex, int handIndex) const; // after cost reductions
    int playCost(int handIndex, int lane) const;           // active player's effective cost when playing into `lane` (includes replace/Whump discounts)
    // Single-target conveniences (first spec), kept for the bot and older callers.
    TargetKind targetNeeded(int handIndex) const;
    std::optional<LandscapeType> targetFilter(int handIndex) const;
    std::vector<Target> legalTargets(int handIndex) const;

    ActionResult activateWithTargets(int lane, bool building, const std::vector<Target>& targets);
    ActionResult activate(int lane, bool building, std::optional<Target> target = std::nullopt);
    ActionResult canActivate(int lane, bool building) const;
    std::vector<TargetSpec> activateSpecs(int lane, bool building) const;
    std::vector<Target> legalActivateTargetsFor(int lane, bool building, int specIndex) const;
    TargetKind activateTargetNeeded(int lane, bool building) const;
    std::vector<Target> legalActivateTargets(int lane, bool building) const;

    ActionResult canUseHero() const;
    std::vector<TargetSpec> heroSpecs() const;
    std::vector<Target> legalHeroTargets(int specIndex) const;
    ActionResult useHero(const std::vector<Target>& targets);

    ActionResult drawWithActions(int actionsToSpend);
    int thawCost(int playerIndex, int lane) const;                      // cards to discard to remove a frozen token
    ActionResult thaw(int lane, const std::vector<int>& handIndices);   // active player, own frozen Landscape

    // ----- choices (may belong to either player) -----
    const PendingChoice* pendingChoice() const { return choices_.empty() ? nullptr : &choices_.front(); }
    std::optional<PendingDiscard> pendingDiscard() const;
    ActionResult chooseDiscard(int handIndex);
    ActionResult declineChoice();
    ActionResult chooseLandscape(int lane);
    ActionResult pick(int optionIndex);   // Pick choice: the player takes option `optionIndex`
    // Reveal effects ("you may reveal the top card ... you may play it for free"), decided by the player the card says.
    ActionResult acceptReveal();                                              // RevealTop: yes, reveal it
    ActionResult playRevealed(int lane, const std::vector<Target>& targets);  // PlayRevealed: play it for free (lane -1 for a Spell)
    const Card* pendingRevealedCard() const;                                  // the card a PlayRevealed choice is about
    bool revealedNeedsLane() const;                                           // Creature / Building: a Lane must be chosen
    std::vector<int> revealedPlayLanes() const;                               // legal Lanes of the choosing player
    std::vector<TargetSpec> revealedPlaySpecs() const;                        // targets the card asks for when played
    std::vector<Target> revealedPlayTargets(int specIndex) const;

    // ----- turn flow -----
    ActionResult startFight();
    ActionResult fightWith(int lane);
    ActionResult endTurn();
    FightPreview previewFight(int lane) const;
    int readyCreatureCount(int playerIndex) const;

    // ----- queries -----
    bool started() const { return started_; }
    int activePlayer() const { return active_; }
    int actionsLeft() const { return actionsLeft_; }
    int turnNumber() const { return turn_; }
    int gameTagsForTests(const std::string& key) const { const auto it = tags_.find(key); return it == tags_.end() ? 0 : it->second; }
    Phase phase() const { return phase_; }
    // Where the damage being dealt right now comes from: "damage from a Spell / from a Creature's ability" apart from combat, burn and Hero
    // abilities (Mint Chocouflage). A Creature is the one whose text or attack is resolving (srcSide_/srcLane_); a Spell is set while it resolves.
    struct DamageSource {
        enum class Kind { Unknown, Spell, CreatureAbility, Combat };   // Combat: the Fight damage of the Creature at (side, lane) to a Creature (side = its controller)
        Kind kind = Kind::Unknown;
        int side = -1;   // the player who controls the Spell / the Creature
        int lane = -1;   // the Lane of the Creature (-1 for a Spell)
    };
    DamageSource damageSource() const {
        if (srcSide_ >= 0) return {DamageSource::Kind::CreatureAbility, srcSide_, srcLane_};
        if (spellSide_ >= 0) return {DamageSource::Kind::Spell, spellSide_, -1};
        if (combatSide_ >= 0) return {DamageSource::Kind::Combat, combatSide_, combatLane_};
        return {};
    }
    std::optional<int> winner() const { return winner_; }
    bool isDraw() const { return draw_; }
    MatchFormat format() const { return options_.format; }
    int playerCount() const { return static_cast<int>(players_.size()); }
    bool validSide(int side) const { return side >= 0 && side < playerCount(); }
    bool alive(int side) const { return validSide(side) && !player(side).eliminated; }
    bool teammates(int a, int b) const;
    bool opponents(int a, int b) const { return a != b && !teammates(a, b); }
    bool won(int side) const { return winner_ && (side == *winner_ || teammates(side, *winner_)); }
    int maxHp() const { return format() == MatchFormat::Doubles ? kDoublesHp : config::kStartingHp; }
    bool openingRestricted() const { return skipFight_; }
    int adjacentSeat(int side, int direction) const;
    LanePosition opposingLane(int side, int lane) const;
    const Player& player(int index) const { return players_.at(static_cast<std::size_t>(index)); }
    Player& mutablePlayerForTests(int index) { return players_.at(static_cast<std::size_t>(index)); }
    // For simulations (the strong bot): copies of a game share the random stream, so every copy would flip the same coins; give each one its own.
    void reseedForSimulation(std::uint32_t seed) { rng_.seed(seed); }

    int effectiveAttack(int side, int lane) const;
    int effectiveDefense(int side, int lane) const;
    // Landscape types of the Creature standing in a Lane: its own type, changed by cards in play ("is both Blue Plains and Rainbow", "become Rainbow").
    std::vector<LandscapeType> creatureTypes(int side, int lane) const;
    bool creatureHasType(int side, int lane, LandscapeType t) const;
    // Landscape types `side` controls: its face-up Landscapes plus the extra ones cards in play give it (Farmhouse). Without duplicates.
    std::vector<LandscapeType> controlledLandscapeTypes(int side) const;
    // Buildings `side` controls (including the additional ones of a Lane with Burly Lumberjack).
    int buildingCount(int side) const;

    std::vector<std::string> takeLog();
    std::vector<GameEvent> takeEvents();
    const std::vector<std::string>& auditTrail() const { return audit_; }

private:
    struct FightContext {
        bool attacking = false;
        bool defending = false;
        LandscapeType otherLandscape = LandscapeType::Rainbow;
    };
    struct Source {
        int side = 0;
        int lane = -1;
        bool building = false;
    };
    enum class LeaveReason { Destroyed, Replaced, ReturnedToHand, Gobbled };   // Gobbled: replaced, but the card goes under its replacement (Gobble)

    // stats and costs
    int statTotal(int side, int lane, bool wantAtk, const FightContext& ctx) const;
    int modBonus(const Mod& mod, int side, int lane, bool wantAtk, const FightContext& ctx) const;
    int countOwnLandscapes(int side, LandscapeType t) const;
    struct CostInfo {
        int cost = 0;
        bool usesFreeCredit = false;
    };
    CostInfo costOf(int playerIndex, const Card& card) const;

    // targets
    bool isLegalTarget(TargetKind kind, std::optional<LandscapeType> filter, int actor, const Target& t) const;
    std::vector<Target> enumerateTargets(TargetKind kind, std::optional<LandscapeType> filter, int actor) const;
    std::vector<TargetSpec> specsForCard(const Card& card) const;
    ActionResult checkTargets(const std::vector<TargetSpec>& specs, const std::vector<Target>& targets, int actor, bool requireGiven) const;
    ActionResult validatePlay(int handIndex, int lane, const std::vector<Target>& targets, bool requireTargets) const;
    std::vector<TargetSpec> activatedSpecsOf(const Card& card) const;
    // The card whose activated ability the Creature in (side, lane) has right now: the Creature itself, unless it lost all its abilities until end of
    // turn (Schoolhouse): then a copy without abilities, or one that carries the Floop ability it borrowed (id / program of the donor).
    Card abilityCardOf(int side, int lane) const;

    // flow
    void beginTurn();
    void finishTurn();
    int nextAlive(int side, int direction = 1) const;
    int opponentOf(int side, int lane = -1) const;
    void updateEliminations();
    void advanceEliminatedTurn();
    void requestTurnEnd();
    bool hasPending() const { return !choices_.empty(); }
    void pushChoice(PendingChoice c);
    void resolveFront(bool declined);
    void normalizeFront(); // re-checks the next choice: the hand may have changed while it waited in the queue
    void applyThen(const PendingChoice& c, bool declined);
    int eligibleDiscards(const PendingChoice& c) const;

    // board changes
    bool drawOne(int side);
    void drawCards(int side, int n);
    void putIntoPlay(int side, Card card, int lane, const std::vector<Target>& targets, bool fromHand);
    void runOps(const std::vector<Op>& ops, const Source& src, const std::optional<Target>& target);
    void runTriggers(TriggerKind kind, const Card& card, const Source& src, const std::optional<Target>& target);
    void damageCreature(int side, int lane, int amount, int actor = -1);
    void healCreature(int side, int lane, int amount);
    void damagePlayer(int side, int amount, int actor = -1);
    void healPlayer(int side, int amount);
    void destroyCreature(int side, int lane);
    void removeCreature(int side, int lane, LeaveReason reason);
    void returnToHand(int side, int lane);
    void moveCreature(int side, int from, int to);
    void moveCreatureTo(int fromSide, int from, int toSide, int to);   // control follows the Landscape: the Creature changes player
    void discardFromHand(int player, int handIndex);
    void freezeLandscape(int side, int lane);
    void thawLandscape(int side, int lane);
    void addAttackTokens(int side, int lane, int n);
    void settle();
    void say(std::string line);
    void emit(GameEvent::Type type, int side, int lane, int amount, int cardId = -1);
    void audit(const std::string& line);
    std::string nameOf(int side) const { return players_[static_cast<std::size_t>(side)].name; }

    // ----- hand-written rules of the cp8 cards (GameScripts.cpp) -----
    int playedNonType(int side, LandscapeType t) const;
    int distinctPlayedTypes(int side) const;
    std::vector<TargetSpec> scriptSpecs(const Card& card) const;          // targets chosen when the card is played
    std::vector<TargetSpec> scriptActivatedSpecs(const Card& card) const;
    bool scriptHasActivated(const Card& card) const;
    void scriptSpell(const Card& card, int actor, const std::vector<Target>& targets);
    void scriptOnEnter(int side, int lane, bool building, const std::vector<Target>& targets);
    void scriptOnLeave(int side, int lane, const Card& card);
    bool scriptPhoenixRevive(int side, int lane, const Card& card);
    void scriptOnCardPlayed(int side, const Card& played);
    void scriptOnCreatureEntersLane(int side, int lane);
    void scriptStartOfTurn(int side);
    void scriptEndOfTurn(int side);
    void scriptOnAttack(int side, int lane);
    void scriptOnDamagesOpponent(int side, int lane);
    void scriptOnDiscardFromHand(int discarder);
    void scriptOnFrozenRemoved();
    void scriptActivate(int side, int lane, bool building, const std::vector<Target>& targets);
    int scriptStatSelf(int side, int lane, bool wantAtk) const;
    int scriptAura(int srcSide, int srcLane, bool srcBuilding, int side, int lane, bool wantAtk, int buildingSlot = 0) const;
    bool scriptDoublesAttack(int side, int lane) const;
    bool scriptPreventsCombatDamage(int side, int lane) const;
    int scriptCostReduction(int playerIndex, const Card& card) const;
    // Reveals the top card of deckOwner's deck for `actor`. With askFirst the actor must accept the reveal ("you may reveal").
    void revealTopAndOffer(int actor, int deckOwner, std::optional<LandscapeType> excludedType, bool makeRainbow, bool askFirst);
    void revealNow(int actor, int deckOwner, std::optional<LandscapeType> excludedType, bool makeRainbow);
    void emitRevealResolved(const PendingChoice& c, RevealFate fate, int lane);
    std::vector<int> freePlayLanes(int actor, const Card& card) const;
    bool freePlayHasTargets(int actor, const Card& card) const;
    bool revealStillValid(const PendingChoice& c) const;

    // The Creature whose attack or text is being resolved: damage to a player dealt meanwhile is "dealt by a Creature" (Camaraderie,
    // Doubles Jake). Set by the attack, by Creature triggers and by the script dispatchers; always restored.
    int srcSide_ = -1;
    int srcLane_ = -1;
    struct SrcScope {
        Game& g;
        int side, lane;
        SrcScope(Game& game, int s, int l) : g(game), side(game.srcSide_), lane(game.srcLane_) { g.srcSide_ = s; g.srcLane_ = l; }
        ~SrcScope() { g.srcSide_ = side; g.srcLane_ = lane; }
        SrcScope(const SrcScope&) = delete;
        SrcScope& operator=(const SrcScope&) = delete;
    };
    void fireEvent(const ScriptEvent& e);
    int eventDepth_ = 0;
    int spellSide_ = -1;   // the player whose Spell is resolving (-1 when none): damage meanwhile is "from a Spell" unless a Creature's text is resolving inside it
    struct SpellScope {
        Game& g;
        int side;
        SpellScope(Game& game, int s) : g(game), side(game.spellSide_) { g.spellSide_ = s; }
        ~SpellScope() { g.spellSide_ = side; }
        SpellScope(const SpellScope&) = delete;
        SpellScope& operator=(const SpellScope&) = delete;
    };
    // The Creature whose Fight damage is being worked out (Fluffy Fox ignores the first 2 damage "dealt to it by opposing Creatures", combat included).
    int combatSide_ = -1;
    int combatLane_ = -1;
    struct CombatScope {
        Game& g;
        int side, lane;
        CombatScope(Game& game, int s, int l) : g(game), side(game.combatSide_), lane(game.combatLane_) { g.combatSide_ = s; g.combatLane_ = l; }
        ~CombatScope() { g.combatSide_ = side; g.combatLane_ = lane; }
        CombatScope(const CombatScope&) = delete;
        CombatScope& operator=(const CombatScope&) = delete;
    };
    // What a card that is being played or used wants to target, so that "cannot be targeted by your opponent's Spells or Creature abilities" (Cloud Tower) can tell
    // them apart. Set by the rules around every target check; Unknown (scripts picking on their own) is never restricted.
public:
    enum class TargetOrigin { Unknown, Spell, Creature, Building, Hero };
private:
    mutable TargetOrigin targetOrigin_ = TargetOrigin::Unknown;
    struct OriginScope {
        const Game& g;
        TargetOrigin prev;
        OriginScope(const Game& game, TargetOrigin o) : g(game), prev(game.targetOrigin_) { game.targetOrigin_ = o; }
        ~OriginScope() { g.targetOrigin_ = prev; }
        OriginScope(const OriginScope&) = delete;
        OriginScope& operator=(const OriginScope&) = delete;
    };
    static TargetOrigin originOf(CardType t) { return t == CardType::Spell ? TargetOrigin::Spell : t == CardType::Creature ? TargetOrigin::Creature : t == CardType::Building ? TargetOrigin::Building : TargetOrigin::Unknown; }
    std::map<std::string, int> tags_;   // counters kept by card scripts for the whole match
    std::map<std::string, int> leftTags_;   // tags of the Creature that just left play (read by its `onLeave` through ScriptAccess::leavingTags)
    std::vector<std::function<void(ScriptAccess&)>> endOfTurn_;   // effects queued by ScriptAccess::atEndOfTurn, run (and emptied) when the turn ends
    int nextRevealId_ = 0;
    std::vector<Player> players_;
    GameOptions options_;
    std::mt19937 rng_;
    int first_ = 0;
    int active_ = 0;
    int actionsLeft_ = 0;
    int turn_ = 0;
    bool started_ = false;
    bool skipFight_ = false;
    bool draw_ = false;
    bool turnEndRequested_ = false;
    bool endOfTurnDone_ = false;
    bool enterReplaced_ = false;  // the creature being put into play replaced another one
    bool enterFromHand_ = false;  // ... and it was played from its owner's hand (not revealed, not put into play by an effect)
    // Gobble: the Creature that was just replaced goes UNDER its replacement, which gains its ATK, DEF and tokens (removeCreature fills it, putIntoPlay applies it).
    struct GobbleCapture { std::optional<Card> card; int damage = 0; int attackTokens = 0; std::map<std::string, int> tags; std::vector<Card> under; };
    GobbleCapture gobbled_;
    // The attack being declared: a script that reacts to AttackDeclared may change its target (ScriptAccess::redirectAttack / redirectAttackToPlayer).
    struct AttackRedirect { bool toPlayer = false; int side = -1; int lane = -1; };
    AttackRedirect attackRedirect_;
    int pendingAttackLane_ = -1;  // the active player's attack from this Lane waits for the choices "when X attacks" effects raised (damage comes after them)
    void resolveAttack(int laneIndex);
    void substituteAttacker(int newLane);   // another Creature of the attacker's side attacks the same target instead (Pied Piper)
    int leaveReason_ = 0;         // why the Creature that is leaving play (removeCreature) left: 0 destroyed, 1 replaced, 2 returned to hand, 3 gobbled (read by onLeave scripts)
    bool leaveReady_ = false;     // the Creature that is leaving play (removeCreature) was ready (not exhausted); read by onLeave scripts
    int lastDirectDamage_ = 0;    // damage of the last direct attack (Snakemint)
    bool meetsReq(int side, const Card& card, int cost) const;
    void swapCreatures(int side, int a, int b);
    void destroyBuilding(int side, int lane, int slot = 0);   // slot 0: the front Building, n: Lane::extraBuildings[n - 1]
    void buffThisTurn(int side, int lane, int n);
    Phase phase_ = Phase::Main;
    std::optional<int> winner_;
    std::deque<PendingChoice> choices_;
    std::vector<std::string> log_;
    std::vector<GameEvent> events_;
    std::vector<std::string> audit_;
};

} // namespace cw
