#pragma once
// Card scripts: the exact rules of one card, written by hand, registered by catalogue id.
//
//   - A script is a `CardScript`: a bundle of optional hooks (what the card does when played, when it enters play, an
//     activated ability, a static bonus, a reaction to something that happened in the match...).
//   - Scripts are written in src/scripts/<group>.cpp as `void registerXxx(CardScripts& scripts)` and listed in
//     src/scripts/Groups.hpp. A card with a script counts as fully executed (AbilityStatus::Supported).
//   - Hooks that change the match receive a `ScriptAccess`, the same operations the rules use (damage, draw, move, freeze,
//     choices...). Hooks that only look at the match receive `const Game&`.
//   - Captures in closures must be VALUES (card ids, numbers, strings): the Game, with its pending choices, is copied
//     (the UI previews commands on a copy) and applied identically on every online client.
//
// Per-card memory lives in `Lane::tags` (the Creature standing there, cleared when it leaves), `Lane::landscapeTags`,
// `Player::tags` and `ScriptAccess::gameTags()`; they are part of the state hash.
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "Game.hpp"
#include "Scripted.hpp"

namespace cw {

// A card in play that has a script, as seen by hooks that react to the match.
struct ScriptSource {
    enum class Where { Creature, Building, Hero, Teamwork };   // Teamwork: lane is -1, `card` is Player::teamwork of `side`
    int side = -1;
    int lane = -1;                 // -1 for a Hero
    Where where = Where::Creature;
    const Card* card = nullptr;    // valid only during the callback
    int slot = 0;                  // a Building: 0 = the front Building of the Lane, n = Lane::extraBuildings[n - 1] (Burly Lumberjack)
    // Learning Center: when >= 0, `card` is a Building standing in that OTHER Lane (slot `textSlot`) whose game text the Building at (side, lane) has.
    // `side` / `lane` stay those of the Learning Center, so "this Lane" in the copied text means the Learning Center's Lane.
    int textLane = -1;
    int textSlot = 0;
};

struct CardScript {
    // ----- targets, cost and legality (const: they only look)
    std::function<std::vector<TargetSpec>(const Game&, const Card&)> specs;           // chosen when the card is played
    std::function<std::vector<TargetSpec>(const Game&, const Card&)> activatedSpecs;  // chosen when its ability is used
    std::optional<ScriptActivation> activation;                                        // how the ability is paid (Floop, Actions, discards, uses per turn)
    // Extra conditions of the ability's cost ("remove a burn token >>>", "destroy a Creature >>>"): the reason it cannot be used now, if any.
    // The cost itself is paid by the `activate` hook (which only runs once the ability was accepted).
    std::function<std::optional<std::string>(const Game&, int side, int lane, bool building)> activationCheck;
    std::function<std::optional<std::string>(const Game&, int side, const Card&, int lane)> playRestriction;  // "To play this card, ..." (reason)
    std::function<int(const Game&, const ScriptSource&, int player, const Card&)> costReduction;  // cost change this card in play gives to `card`
    std::function<int(const Game&, int player, const Card&)> selfCostReduction;   // cost reduction this card (in hand, about to be played by `player`) gives to ITSELF (Ska-pion)
    std::function<bool(const Game&, int side, int lane)> canPlayOnFrozen;           // this Creature (being played onto Lane `lane` of `side`) may be played onto a frozen Landscape
    std::function<bool(const Game&, int side, int lane)> cannotBeReplaced;          // the Creature standing in that Lane cannot be replaced by another Creature
    // THIS card in play (a Teamwork card, a Building...) lets `player` play Creatures onto the EMPTY frozen Landscape of Lane `lane` of `player`
    // (Coordination). A Creature that already stands on a frozen Landscape still cannot be replaced (rulebook p.8).
    std::function<bool(const Game&, const ScriptSource&, int player, int lane)> allowsFrozenPlay;
    // THIS card in play lets `player` play Creatures in Lane `lane` of `player` even while its Landscape is frozen, a Creature standing there included:
    // that one may be replaced (Ice Base: "You may play Creatures in this Lane, even while a Landscape is frozen").
    std::function<bool(const Game&, const ScriptSource&, int player, int lane)> allowsFrozenReplace;
    // The Creature at (side, lane), when it DEFENDS, deals its Fight damage to the attacker's controller instead of to the attacking Creature (Giddy Giraffe).
    std::function<bool(const Game&, int side, int lane)> redirectsDefense;
    // The attack of the Creature at (side, lane) is aimed at the player in front of it, not at the Creature there (Flameingo Ignisbeak). Only for the fight
    // PREVIEW: the rules themselves apply it when the attack is declared (the script calls ScriptAccess::redirectAttackToPlayer in its `onEvent`).
    std::function<bool(const Game&, int side, int lane)> attacksPlayerInstead;
    // THIS card in play (or a lingering Spell) says that `actor` cannot target the Creature `target` through a card of that origin ("cannot be targeted by your
    // opponent's Spells or Creature abilities", Cloud Tower). The rules set the origin around their target checks; scripts choosing on their own are never restricted.
    std::function<bool(const Game&, const ScriptSource&, int actor, const Target& target, Game::TargetOrigin origin)> cannotBeTargeted;
    // A replacement of "leaves play" (Bale Out): asked, for every card in play and lingering Spell, before the Creature at (side, lane) is destroyed or returned to
    // hand. True means the script handled it and the Creature stays.
    std::function<bool(ScriptAccess&, int side, int lane)> replacesLeaving;
    std::function<bool(const Game&, int side, int lane)> doesNotReady;              // the Creature in that Lane does not ready at the start of its owner's turn
    // This card in play stops the Creature in (side, lane) from attacking (`attacking`) or from using its activated abilities (!attacking): the reason, if it does.
    std::function<std::optional<std::string>(const Game&, const ScriptSource&, int side, int lane, bool attacking)> actionBlocked;
    // This card in play says the Creature in (victimSide, victimLane) may not be attacked ("Your Creatures on adjacent Lanes may not be attacked"):
    // an attacker facing it fights nothing (it is still tired afterwards), exactly as against a Creature under Cave of Solitude.
    std::function<bool(const Game&, const ScriptSource&, int victimSide, int victimLane)> cannotBeAttacked;
    // ----- Landscape types (Tiny Elephant, Charming City), extra Landscapes (Farmhouse), lost abilities (The Dog), extra Buildings (Burly Lumberjack, Learning Center)
    // Called for every card in play that has it, once for each Creature asked about. `types` holds the Landscape types the Creature in (side, lane) has so
    // far (its own first); change it in place ("is both a Blue Plains and a Rainbow Creature": add, "lose their Landscape type and become Rainbow": replace).
    // The hooks of Creatures run first, then those of Buildings, then those of Heroes (a Building that says "lose their Landscape type" wins over a Creature's own text).
    std::function<void(const Game&, const ScriptSource&, int side, int lane, std::vector<LandscapeType>& types)> creatureTypes;
    // The Landscapes this card in play gives to its controller on top of the real ones ("counts as an additional Cornfield Landscape you control").
    std::function<std::vector<LandscapeType>(const Game&, const ScriptSource&)> extraLandscapes;
    // True while this Creature (in play) makes the Buildings in (side, lane) lose all their abilities ("Opposing Buildings in this Lane lose all abilities
    // while ..."). Such a Building has no static bonus, no reaction, no activated ability, no cost effect and no enter / start-of-turn effect.
    std::function<bool(const Game&, const ScriptSource&, int side, int lane)> suppressesBuilding;
    // True when this Creature (in play) lets its controller play additional Buildings in its Lane instead of replacing the one there (Burly Lumberjack).
    std::function<bool(const Game&, int side, int lane)> allowsExtraBuildings;
    // Learning Center: this Building also has the game text (every hook of the card) of the Buildings its controller has in the adjacent Lanes.
    bool copiesAdjacentBuildings = false;

    // ----- the card's own life
    std::function<void(ScriptAccess&, const Card&, int actor, const std::vector<Target>&)> spell;                   // a Spell is played
    std::function<void(ScriptAccess&, int side, int lane, bool building, const std::vector<Target>&)> onEnter;      // it enters play
    std::function<void(ScriptAccess&, int side, int lane, const Card&)> onLeave;                                    // it leaves play
    std::function<bool(ScriptAccess&, int side, int lane, const Card&)> revive;                                     // true: it stays (Phoenix Pyre)
    std::function<void(ScriptAccess&, int side, int lane, bool building, const std::vector<Target>&)> activate;     // its ability is used

    // ----- static effects (const queries evaluated whenever stats or damage are computed)
    std::function<int(const Game&, int side, int lane, bool wantAtk)> statSelf;                                      // bonus to itself
    std::function<int(const Game&, const ScriptSource&, int side, int lane, bool wantAtk)> aura;                    // bonus to other Creatures
    std::function<bool(const Game&, int side, int lane)> doublesAttack;
    std::function<bool(const Game&, int side, int lane)> preventsCombatDamage;
    // The Creature's ATK value, after every other bonus, is multiplied by this ("its ATK value is tripled": 3). Values below 2 change nothing.
    std::function<int(const Game&, int side, int lane)> attackMultiplier;
    // "Opposing Creatures in this Lane do not trigger entering or leaving play effects" (Palace of Bone): true when this card in play mutes the
    // Creature standing in (victimSide, victimLane). A muted Creature runs none of its own enter / leave effects and fires no CreatureEntered / CreatureLeft / CreatureDestroyed event.
    std::function<bool(const Game&, const ScriptSource&, int victimSide, int victimLane)> mutesEnterLeave;
    // Damage about to be dealt to a Creature: return the new amount (never below 0). Called for every card in play that has it.
    std::function<int(const Game&, const ScriptSource&, int victimSide, int victimLane, int amount)> damageModifier;

    // Burn: at the start of its owner's turn a burning Creature (Lane::tags["burn"] > 0) takes 1 damage per burn token. Each card in play
    // with this hook may change how many tokens deal damage (return the remaining number); it may also spend tokens for another effect.
    std::function<int(ScriptAccess&, const ScriptSource&, int victimSide, int victimLane, int tokens)> burnTick;

    // ----- reactions: called for EVERY event, for each card in play (Creature, Building or Hero) that has this hook
    std::function<void(ScriptAccess&, const ScriptSource&, const ScriptEvent&)> onEvent;
    // The card ITSELF was discarded ("When you discard SELF, you may play it for free"), from a hand or from the top of a deck (ScriptAccess::discardTop).
    // It already lies in its owner's discard pile; `side` is the player who discarded it.
    std::function<void(ScriptAccess&, int side, const Card&)> onDiscarded;
    // A Spell whose effect lasts ("this turn", "at end of turn") is never in play, so `onEvent` / `costReduction` cannot reach it. With `lingering`
    // set, this script's `onEvent` and `costReduction` ALSO run for every event / cost query with ScriptSource{side -1, lane -1, card nullptr}: the script
    // keeps its state in Player::tags / gameTags() (the turn number it was cast on...) and checks it itself. Only for Spells (a card in play would run twice).
    bool lingering = false;

    // ----- Hero abilities (the card is a Hero card; used from the player bar)
    std::function<ActionResult(const Game&, int side)> heroCanUse;
    std::function<std::vector<TargetSpec>(const Game&, int side)> heroSpecs;
    std::function<void(ScriptAccess&, int side, const std::vector<Target>&)> heroUse;
    bool heroRepeatable = false;   // the Hero ability has no once-per-turn limit (Finn: every Creature may use the Floop ability he gives it)

    // ----- the bot only (never the rules). Without them: its abilities are used whenever they can be, its Spells are never cast.
    std::function<bool(const Game&, int self, int lane, bool building)> botWantsActivation;               // should the bot use this ability now?
    std::function<std::optional<std::vector<Target>>(const Game&, int self)> botHero;                    // (Hero) targets to use it with now (empty vector: none needed), nullopt: not now
    std::function<std::optional<std::vector<Target>>(const Game&, int self, int handIndex)> botSpell;     // targets to cast this Spell with now (empty vector: none needed), nullopt: keep it in hand
};

class CardScripts {
public:
    static const CardScripts& instance();      // registers every group on first use
    static void addForTests(int cardId, CardScript script);   // tests register throwaway scripts (ids >= 9000) here
    const CardScript* find(int cardId) const;
    bool has(int cardId) const { return find(cardId) != nullptr; }
    void add(int cardId, CardScript script);   // used by the register functions; a duplicate id is a programming error
    std::size_t size() const { return scripts_.size(); }
    std::vector<int> ids() const;
    const std::vector<int>& lingeringIds() const { return lingering_; }   // ids of the scripts with `lingering` set

private:
    static CardScripts& storage();
    CardScripts() = default;
    std::map<int, CardScript> scripts_;
    std::vector<int> lingering_;
};

enum class LeaveKind { Destroyed = 0, Replaced = 1, ReturnedToHand = 2 };

// The operations a script may use. It is a friend of Game, so every rule primitive is available; add a forwarder here when a
// script needs one that is missing (keep it a one-liner).
struct ScriptAccess {
    Game& g;
    explicit ScriptAccess(Game& game) : g(game) {}

    // ----- state
    Player& player(int side) { return g.players_[static_cast<std::size_t>(side)]; }
    Lane& lane(int side, int laneIndex) { return player(side).lanes[static_cast<std::size_t>(laneIndex)]; }
    std::map<std::string, int>& gameTags() { return g.tags_; }
    int playerCount() const { return g.playerCount(); }
    bool alive(int side) const { return g.alive(side); }
    bool teammates(int a, int b) const { return g.teammates(a, b); }
    bool opponents(int a, int b) const { return g.opponents(a, b); }
    int active() const { return g.active_; }
    int& actionsLeft() { return g.actionsLeft_; }
    int turn() const { return g.turn_; }
    Phase phase() const { return g.phase_; }
    std::mt19937& rng() { return g.rng_; }
    bool coinFlip() { return (g.rng_() & 1u) != 0; }
    LanePosition opposingLane(int side, int laneIndex) const { return g.opposingLane(side, laneIndex); }
    int adjacentSeat(int side, int direction) const { return g.adjacentSeat(side, direction); }
    int opponentOf(int side, int laneIndex = -1) const { return g.opponentOf(side, laneIndex); }
    int effectiveAttack(int side, int laneIndex) const { return g.effectiveAttack(side, laneIndex); }
    int effectiveDefense(int side, int laneIndex) const { return g.effectiveDefense(side, laneIndex); }
    const std::string& name(int side) { return player(side).name; }

    // ----- text and presentation
    void say(std::string line) { g.say(std::move(line)); }
    void audit(const std::string& line) { g.audit(line); }
    void emit(GameEvent::Type type, int side, int laneIndex, int amount, int cardId = -1) { g.emit(type, side, laneIndex, amount, cardId); }

    // ----- rule primitives (they fire the matching ScriptEvents and GameEvents themselves)
    void damageCreature(int side, int laneIndex, int amount, int actor = -1) { g.damageCreature(side, laneIndex, amount, actor); }
    void healCreature(int side, int laneIndex, int amount) { g.healCreature(side, laneIndex, amount); }
    void damagePlayer(int side, int amount, int actor = -1) { g.damagePlayer(side, amount, actor); }
    void healPlayer(int side, int amount) { g.healPlayer(side, amount); }
    void destroyCreature(int side, int laneIndex) { g.destroyCreature(side, laneIndex); }
    void destroyBuilding(int side, int laneIndex, int slot = 0) { g.destroyBuilding(side, laneIndex, slot); }   // slot 0: the front Building, n: Lane::extraBuildings[n - 1]
    void returnToHand(int side, int laneIndex) { g.returnToHand(side, laneIndex); }
    void moveCreature(int side, int from, int to) { g.moveCreature(side, from, to); }
    // Moves a Creature with everything on it (damage, tokens, tags) to an empty Lane of ANOTHER player: control follows the Landscape.
    void moveCreatureTo(int fromSide, int from, int toSide, int to) { g.moveCreatureTo(fromSide, from, toSide, to); }
    // The tags the Creature that is leaving play had (only meaningful inside `onLeave`, which runs after the Lane's tags were cleared).
    const std::map<std::string, int>& leavingTags() const { return g.leftTags_; }
    // Whether the Creature that is leaving play was ready (not exhausted) when it left (only meaningful inside `onLeave`): "if it leaves play while ready".
    bool leftWhileReady() const { return g.leaveReady_; }
    // Why the Creature that is leaving play left (only meaningful inside `onLeave`): 0 destroyed, 1 replaced, 2 returned to hand, 3 gobbled (put under its replacement).
    int leftReason() const { return g.leaveReason_; }
    void swapCreatures(int side, int a, int b) { g.swapCreatures(side, a, b); }
    void discardFromHand(int side, int handIndex) { g.discardFromHand(side, handIndex); }
    void freezeLandscape(int side, int laneIndex) { g.freezeLandscape(side, laneIndex); }
    void thawLandscape(int side, int laneIndex) { g.thawLandscape(side, laneIndex); }
    void addAttackTokens(int side, int laneIndex, int n) { g.addAttackTokens(side, laneIndex, n); }
    void buffThisTurn(int side, int laneIndex, int n) { g.buffThisTurn(side, laneIndex, n); }
    void drawCards(int side, int n) { g.drawCards(side, n); }
    bool drawOne(int side) { return g.drawOne(side); }
    void putIntoPlay(int side, Card card, int laneIndex, const std::vector<Target>& targets, bool fromHand) { g.putIntoPlay(side, std::move(card), laneIndex, targets, fromHand); }
    void settle() { g.settle(); }
    void shuffleDeck(int side);
    void revealTopAndOffer(int actor, int deckOwner, std::optional<LandscapeType> excluded, bool makeRainbow, bool askFirst) {
        g.revealTopAndOffer(actor, deckOwner, excluded, makeRainbow, askFirst);
    }
    // Burn: puts one burn token (Lane::tags["burn"]) on the Creature in that Lane, `times` times (one CreatureBurned event per token), and the Creature takes
    // 1 damage at once for each token (publisher rulebook, CP7 p.8; the damage comes from no Creature or Spell). `actor` is the
    // player who burns ("when YOU burn a Creature" cards compare it; -1 = the player whose turn it is); the event also carries `nth`, the actor's burn count this turn.
    void burn(int side, int laneIndex, int times = 1, int actor = -1);
    int burnTokens(int side, int laneIndex) { return lane(side, laneIndex).creature ? lane(side, laneIndex).tags["burn"] : 0; }
    void removeBurn(int side, int laneIndex, int tokens = 1);
    // Burn on a PLAYER (Cozy Kiln, Flameingo Captain): Player::tags["burn"], one PlayerBurned event per token and 1 damage at once per token; at the start
    // of that player's turn they take 1 damage for each burn token (see burnTick).
    void burnPlayer(int side, int times = 1, int actor = -1);
    int playerBurnTokens(int side) { return player(side).tags["burn"]; }
    // Attacks: a reaction to AttackDeclared (or the choice it raises) may point the attack somewhere else; the damage is dealt afterwards.
    void redirectAttack(int side, int laneIndex) { g.attackRedirect_ = Game::AttackRedirect{false, side, laneIndex}; }   // it attacks that Creature instead
    void substituteAttacker(int laneIndex) { g.substituteAttacker(laneIndex); }                                         // that Creature of the attacker's side attacks the same target instead (Pied Piper)
    void redirectAttackToPlayer() { g.attackRedirect_ = Game::AttackRedirect{true, -1, -1}; }                            // it attacks the player in front instead
    // Entering play (meaningful inside `onEnter`): played from its owner's hand (not revealed / put into play by an effect), and replacing a Creature.
    bool enteredFromHand() const { return g.enterFromHand_; }
    bool enteredByReplacing() const { return g.enterReplaced_; }
    // "Play the top card of your deck for free": not optional (the choice cannot be declined), unless it has no legal Lane / target.
    void playTopOfDeckForFree(int actor);
    // Flips a coin (shared deterministic randomness) and fires CoinFlipped; true = heads.
    bool flipCoin(int side);
    // Puts the top card of `side`'s deck into the time-out zone (out of the game until an effect returns it); false when the deck is empty.
    bool timeOutTop(int side);
    // Discards the top card of `side`'s deck (it goes to its owner's discard pile; fires CardDiscarded and the card's `onDiscarded`); false when the deck is empty.
    bool discardTop(int side);
    // Resolves the effects of a Spell once more, exactly as when it is played (Quaffius), with `targets` chosen for it. Does not move the card anywhere.
    void resolveSpell(const Card& card, int actor, const std::vector<Target>& targets);
    // Playing a card for free out of a hand (Teamwork): the Landscapes `side` must still control for a card of printed cost `cost` (rulebook p.9 "Free"),
    // the Lanes of `side` where the Creature/Building could be put, and whether every target the card asks for exists.
    bool meetsRequirement(int side, const Card& card, int cost) const { return g.meetsReq(side, card, cost); }
    std::vector<int> freePlayLanes(int side, const Card& card) const { return g.freePlayLanes(side, card); }
    bool freePlayHasTargets(int side, const Card& card) const { return g.freePlayHasTargets(side, card); }
    // The same three questions, and the targets a card asks for, for hooks that only get a `const Game&` (a legality check of an ability that plays a card).
    static bool meetsRequirementOf(const Game& game, int side, const Card& card, int cost) { return game.meetsReq(side, card, cost); }
    static std::vector<int> freePlayLanesOf(const Game& game, int side, const Card& card) { return game.freePlayLanes(side, card); }
    static bool freePlayHasTargetsOf(const Game& game, int side, const Card& card) { return game.freePlayHasTargets(side, card); }
    // Runs `fn` at the end of the current turn (when the active player ends it, before the TurnEnded event): "At end of turn, return it to its owner's side".
    // The effect does not depend on the card that queued it staying in play. Captures must be values.
    void atEndOfTurn(std::function<void(ScriptAccess&)> fn) { g.endOfTurn_.push_back(std::move(fn)); }

    // ----- choices
    void pushChoice(PendingChoice c) { g.pushChoice(std::move(c)); }
    // Asks `chooser` to pick one of `options`. `onPick(access, index)` continues the effect; `onDecline` runs when an optional pick is declined.
    void pick(int chooser, std::string prompt, std::vector<PickOption> options, std::function<void(ScriptAccess&, int)> onPick, bool optional = false,
              std::function<void(ScriptAccess&)> onDecline = {});

    // ----- targets
    std::vector<TargetSpec> specsFor(const Card& card) const { return g.specsForCard(card); }
    // `origin`: what is asking (a Spell, a Creature's text...), so "cannot be targeted by an opponent's Spells or Creature abilities" applies; Unknown = unrestricted.
    std::vector<Target> enumerate(TargetKind kind, std::optional<LandscapeType> filter, int actor, Game::TargetOrigin origin = Game::TargetOrigin::Unknown) const {
        const Game::OriginScope scope(g, origin);
        return g.enumerateTargets(kind, filter, actor);
    }
    bool legalTarget(TargetKind kind, std::optional<LandscapeType> filter, int actor, const Target& t, Game::TargetOrigin origin = Game::TargetOrigin::Unknown) const {
        const Game::OriginScope scope(g, origin);
        return g.isLegalTarget(kind, filter, actor, t);
    }

    // ----- dispatchers called by the rules (not by scripts)
    static std::vector<TargetSpec> specs(const Game& game, const Card& card);
    static std::vector<TargetSpec> activatedSpecs(const Game& game, const Card& card);
    static bool spell(Game& game, const Card& card, int actor, const std::vector<Target>& targets);
    static bool enter(Game& game, int side, int laneIndex, bool building, const std::vector<Target>& targets);
    static bool leave(Game& game, int side, int laneIndex, const Card& card);
    static bool revive(Game& game, int side, int laneIndex, const Card& card);
    static bool activate(Game& game, int side, int laneIndex, bool building, const std::vector<Target>& targets);
    static std::optional<std::string> activationCheck(const Game& game, int side, int laneIndex, bool building);
    static int statSelf(const Game& game, int side, int laneIndex, bool wantAtk);
    static int aura(const Game& game, int srcSide, int srcLane, bool srcBuilding, int side, int laneIndex, bool wantAtk, int buildingSlot = 0);
    static std::vector<LandscapeType> creatureTypes(const Game& game, int side, int laneIndex);   // the Landscape types of the Creature there (empty: no Creature)
    static std::vector<LandscapeType> extraLandscapes(const Game& game, int side);                // Landscapes cards in play give `side` on top of its own
    static bool buildingSuppressed(const Game& game, int side, int laneIndex);                    // the Buildings of that Lane have lost all abilities (The Dog)
    static bool extraBuildingsAllowed(const Game& game, int side, int laneIndex);                 // a Building played there is added instead of replacing (Burly Lumberjack)
    // The Buildings whose game text the Building at (side, laneIndex, slot) also has (Learning Center): those of the adjacent Lanes, with their positions.
    static std::vector<ScriptSource> borrowedBuildings(const Game& game, int side, int laneIndex, int slot);
    static int heroAura(const Game& game, int heroSide, int side, int laneIndex, bool wantAtk);   // a Hero's static bonus (its `aura` hook, ScriptSource::Where::Hero)
    static bool canPlayOnFrozen(const Game& game, int side, const Card& card, int laneIndex);
    static bool cannotBeReplaced(const Game& game, int side, int laneIndex);
    static bool redirectsDefense(const Game& game, int side, int laneIndex);
    static bool attacksPlayerInstead(const Game& game, int side, int laneIndex);
    static bool cannotBeTargeted(const Game& game, int actor, const Target& target, Game::TargetOrigin origin);
    static bool replacesLeaving(Game& game, int side, int laneIndex);
    static bool doesNotReady(const Game& game, int side, int laneIndex);
    static std::optional<std::string> actionBlocked(const Game& game, int side, int laneIndex, bool attacking);
    static bool abilitiesLost(const Game& game, int side, int laneIndex);         // the Creature there lost all its abilities until end of turn (Schoolhouse: Lane::tags["_lost"])
    static bool cannotBeAttacked(const Game& game, int side, int laneIndex);      // a card in play says the Creature standing there may not be attacked
    static bool heroRepeatable(const Game& game, int side);                       // the Hero of `side` may use its ability any number of times per turn
    static bool doublesAttack(const Game& game, int side, int laneIndex);
    static int attackMultiplier(const Game& game, int side, int laneIndex);       // >= 1
    static bool mutesEnterLeave(const Game& game, int side, int laneIndex);       // a card in play mutes the Creature standing there (Palace of Bone)
    static bool preventsCombatDamage(const Game& game, int side, int laneIndex);
    static int costReduction(const Game& game, int player, const Card& card);
    static int damageModifier(const Game& game, int victimSide, int victimLane, int amount);
    static std::optional<std::string> playRestriction(const Game& game, int side, const Card& card, int laneIndex);
    static void event(Game& game, const ScriptEvent& e);
    static void discarded(Game& game, int side, const Card& card);   // runs the card's own `onDiscarded` (called by the rules after a discard)
    static void burnTick(Game& game, int side);
    static std::optional<ActionResult> heroCanUse(const Game& game, int side);
    static std::optional<std::vector<TargetSpec>> heroSpecs(const Game& game, int side);
    static bool heroUse(Game& game, int side, const std::vector<Target>& targets);
};

} // namespace cw
