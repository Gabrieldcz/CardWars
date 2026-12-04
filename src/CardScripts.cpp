#include "CardScripts.hpp"

#include <algorithm>
#include <stdexcept>

#include "DeterministicShuffle.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

const CardScript* scriptOf(int cardId) { return CardScripts::instance().find(cardId); }

std::size_t us(int i) { return static_cast<std::size_t>(i); }

const Card* buildingAtSlot(const Lane& l, int slot) {
    if (slot == 0) return l.building ? &*l.building : nullptr;
    return slot - 1 < static_cast<int>(l.extraBuildings.size()) ? &l.extraBuildings[us(slot - 1)] : nullptr;
}

// The Creature in (side, lane) lost all its abilities until end of turn (Schoolhouse): the effect writes the turn number in Lane::tags["_lost"], which
// moves with the Creature and goes away when it leaves play.
bool lostAbilities(const Game& game, int side, int lane) {
    if (!game.validSide(side) || lane < 0 || lane >= config::kLaneCount) return false;
    const Lane& l = game.player(side).lanes[us(lane)];
    if (!l.creature) return false;
    const auto it = l.tags.find("_lost");
    return it != l.tags.end() && it->second == game.turnNumber();
}

// A Creature (or Hero) that makes the Buildings of Lane (side, lane) lose all abilities (The Dog while it is Flooped). Looks only at Creatures and Heroes,
// so that Buildings can be left out of `cardsInPlay` without recursion.
bool suppressed(const Game& game, int side, int lane) {
    for (int s = 0; s < game.playerCount(); ++s) {
        if (!game.alive(s)) continue;
        const Player& p = game.player(s);
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = p.lanes[us(i)];
            if (!l.creature || lostAbilities(game, s, i)) continue;
            const CardScript* cs = scriptOf(l.creature->id);
            if (cs && cs->suppressesBuilding && cs->suppressesBuilding(game, ScriptSource{s, i, ScriptSource::Where::Creature, &*l.creature}, side, lane)) return true;
        }
    }
    return false;
}

// Every card in play that could react: Creatures, Buildings (all of a Lane with Burly Lumberjack, and the ones whose text a Learning Center has) and the
// Heroes of the players still in the match. A Building that lost its abilities (The Dog) is not listed.
std::vector<ScriptSource> cardsInPlay(const Game& game) {
    std::vector<ScriptSource> out;
    for (int side = 0; side < game.playerCount(); ++side) {
        if (!game.alive(side)) continue;
        const Player& p = game.player(side);
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& l = p.lanes[us(lane)];
            if (l.creature && !lostAbilities(game, side, lane)) out.push_back({side, lane, ScriptSource::Where::Creature, &*l.creature});   // Schoolhouse: no abilities, no reactions
            if (!l.building || suppressed(game, side, lane)) continue;
            for (int slot = 0; slot <= static_cast<int>(l.extraBuildings.size()); ++slot) {
                const Card* b = buildingAtSlot(l, slot);
                if (!b) continue;
                out.push_back({side, lane, ScriptSource::Where::Building, b, slot});
                const CardScript* bs = scriptOf(b->id);
                if (bs && bs->copiesAdjacentBuildings) {
                    for (const ScriptSource& borrowed : ScriptAccess::borrowedBuildings(game, side, lane, slot)) out.push_back(borrowed);
                }
            }
        }
        if (p.hero) out.push_back({side, -1, ScriptSource::Where::Hero, &*p.hero});
        if (p.teamwork) out.push_back({side, -1, ScriptSource::Where::Teamwork, &*p.teamwork});   // Teamwork card: in play, outside the Lanes
    }
    return out;
}

// The card a source points at right now (nullptr when it left play, or when the slot holds another card).
const Card* cardAt(const Game& game, const ScriptSource& s) {
    if (!game.validSide(s.side)) return nullptr;
    const Player& p = game.player(s.side);
    if (s.where == ScriptSource::Where::Hero) return p.hero ? &*p.hero : nullptr;
    if (s.where == ScriptSource::Where::Teamwork) return p.teamwork ? &*p.teamwork : nullptr;
    if (s.lane < 0 || s.lane >= config::kLaneCount) return nullptr;
    if (s.where == ScriptSource::Where::Building) {
        if (s.textLane >= 0) {   // the text of a Building next to a Learning Center: both must still be there
            if (s.textLane >= config::kLaneCount) return nullptr;
            const Card* host = buildingAtSlot(p.lanes[us(s.lane)], s.slot);
            const CardScript* hs = host ? scriptOf(host->id) : nullptr;
            if (!hs || !hs->copiesAdjacentBuildings) return nullptr;
            return buildingAtSlot(p.lanes[us(s.textLane)], s.textSlot);
        }
        return buildingAtSlot(p.lanes[us(s.lane)], s.slot);
    }
    const Lane& l = p.lanes[us(s.lane)];
    return l.creature ? &*l.creature : nullptr;
}

} // namespace

// ---------------------------------------------------------------- registry

CardScripts& CardScripts::storage() {
    static CardScripts* scripts = [] {
        auto* s = new CardScripts();   // lives until the process ends, so hooks stay valid during static destruction
        registerAllScriptGroups(*s);
        return s;
    }();
    return *scripts;
}

const CardScripts& CardScripts::instance() { return storage(); }

void CardScripts::addForTests(int cardId, CardScript script) {
    CardScripts& s = storage();
    const bool lingering = script.lingering;
    s.scripts_[cardId] = std::move(script);
    if (lingering && std::find(s.lingering_.begin(), s.lingering_.end(), cardId) == s.lingering_.end()) s.lingering_.push_back(cardId);
}

const CardScript* CardScripts::find(int cardId) const {
    const auto it = scripts_.find(cardId);
    return it == scripts_.end() ? nullptr : &it->second;
}

void CardScripts::add(int cardId, CardScript script) {
    const bool lingering = script.lingering;
    if (!scripts_.emplace(cardId, std::move(script)).second) throw std::logic_error("duplicate card script for id " + std::to_string(cardId));
    if (lingering) lingering_.push_back(cardId);
}

std::vector<int> CardScripts::ids() const {
    std::vector<int> out;
    for (const auto& [id, script] : scripts_) {
        (void)script;
        out.push_back(id);
    }
    return out;
}

bool registryHasScript(int cardId) { return CardScripts::instance().has(cardId); }

std::optional<ScriptActivation> registryActivation(int cardId) {
    const CardScript* s = scriptOf(cardId);
    return s ? s->activation : std::nullopt;
}

// ---------------------------------------------------------------- primitives built on the rules

void ScriptAccess::shuffleDeck(int side) {
    Player& p = player(side);
    if (g.options_.shuffleDecks) deterministicShuffle(p.deck, g.rng_);
    g.emit(GameEvent::Type::Shuffle, side, -1, 0);
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::DeckShuffled;
    e.side = side;
    g.fireEvent(e);
}

void ScriptAccess::burn(int side, int laneIndex, int times, int actor) {
    if (actor < 0) actor = g.active_;   // nobody named ("when YOU burn a Creature" cards still work): the player whose turn it is
    for (int i = 0; i < times; ++i) {
        Lane& l = lane(side, laneIndex);
        if (!l.creature) return;
        ++l.tags["burn"];
        g.say(l.creature->displayName() + " queima (" + std::to_string(l.tags["burn"]) + " marcador(es) de queimadura).");
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::CreatureBurned;
        e.side = side;
        e.lane = laneIndex;
        e.amount = 1;
        e.actor = actor;
        e.card = &*l.creature;
        if (actor >= 0 && actor < g.playerCount()) {   // "the first time you burn a Creature each turn": the actor's burn tokens this turn, this one included
            auto& counters = player(actor).tags;
            if (counters["_burnT"] != g.turn_) { counters["_burnT"] = g.turn_; counters["_burnN"] = 0; }
            e.nth = ++counters["_burnN"];
        }
        const Card* victim = &*l.creature;
        g.fireEvent(e);
        // Publisher rulebook (CP7 rulebook p.8, "BURN TOKENS"): "When a burn token is placed on a target (player or Creature), it immediately takes 1 damage."
        // The damage has no source (like the start-of-turn damage, see burnTick); it is dealt once per token, unless a reaction removed the Creature.
        const Lane& after = lane(side, laneIndex);
        if (after.creature && &*after.creature == victim && !g.winner() && !g.isDraw()) {
            Game::SrcScope noCreature(g, -1, -1);      // not "damage dealt by a Creature or a Spell" (the Captain must not trigger itself)
            Game::SpellScope noSpell(g, -1);
            Game::CombatScope noCombat(g, -1, -1);
            g.damageCreature(side, laneIndex, 1, -1);
        }
    }
}

void ScriptAccess::burnPlayer(int side, int times, int actor) {
    for (int i = 0; i < times; ++i) {
        if (!g.alive(side)) return;
        Player& p = player(side);
        ++p.tags["burn"];
        g.say(p.name + " queima (" + std::to_string(p.tags["burn"]) + " marcador(es) de queimadura).");
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::PlayerBurned;
        e.side = side;
        e.amount = 1;
        e.actor = actor;
        g.fireEvent(e);
        if (g.alive(side) && !g.winner() && !g.isDraw()) {   // a burned player also takes 1 damage at once (same rulebook paragraph), from no source
            Game::SrcScope noCreature(g, -1, -1);
            Game::SpellScope noSpell(g, -1);
            Game::CombatScope noCombat(g, -1, -1);
            g.damagePlayer(side, 1, -1);
        }
    }
}

void ScriptAccess::playTopOfDeckForFree(int actor) {
    const std::size_t before = g.choices_.size();
    g.revealTopAndOffer(actor, actor, std::nullopt, false, false);
    if (g.choices_.size() > before && g.choices_.back().kind == PendingChoice::Kind::PlayRevealed) {
        PendingChoice& c = g.choices_.back();
        c.mandatory = true;
        if (c.revealed) c.prompt = "Você deve jogar " + c.revealed->displayName() + " de graça";
    }
}

void ScriptAccess::removeBurn(int side, int laneIndex, int tokens) {
    Lane& l = lane(side, laneIndex);
    auto it = l.tags.find("burn");
    if (!l.creature || it == l.tags.end()) return;
    it->second = std::max(0, it->second - tokens);
    if (it->second == 0) l.tags.erase(it);
}

bool ScriptAccess::flipCoin(int side) {
    const bool heads = coinFlip();
    g.say(player(side).name + " joga a moeda: " + (heads ? "cara." : "coroa."));
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::CoinFlipped;
    e.side = side;
    e.amount = heads ? 1 : 0;
    g.fireEvent(e);
    return heads;
}

bool ScriptAccess::timeOutTop(int side) {
    Player& p = player(side);
    if (p.deck.empty()) return false;
    Card c = std::move(p.deck.back());
    p.deck.pop_back();
    g.say(c.displayName() + " vai para o time-out de " + p.name + ".");
    p.timeout.push_back(std::move(c));
    return true;
}

bool ScriptAccess::discardTop(int side) {
    Player& p = player(side);
    if (p.deck.empty()) return false;
    Card c = std::move(p.deck.back());
    p.deck.pop_back();
    g.say(p.name + " descarta " + c.displayName() + " do topo do baralho.");
    player(c.owner >= 0 ? c.owner : side).discard.push_back(c);
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::CardDiscarded;
    e.side = side;
    e.card = &c;
    g.fireEvent(e);
    discarded(g, side, c);
    return true;
}

void ScriptAccess::resolveSpell(const Card& card, int actor, const std::vector<Target>& targets) {
    // The same two paths as playing a Spell (Game::putIntoPlay): a hand-written script, or the compiled text.
    const Game::SrcScope noCreature(g, -1, -1);   // damage meanwhile is the Spell's (Game::damageSource)
    const Game::SpellScope spellScope(g, actor);
    if (isScriptedCard(card.id)) g.scriptSpell(card, actor, targets);
    else if (card.program) g.runOps(card.program->spell, Game::Source{actor, -1, false}, targets.empty() ? std::nullopt : std::optional<Target>(targets.front()));
}

void ScriptAccess::discarded(Game& game, int side, const Card& card) {
    const CardScript* s = scriptOf(card.id);
    if (!s || !s->onDiscarded) return;
    ScriptAccess access(game);
    s->onDiscarded(access, side, card);
}

void ScriptAccess::pick(int chooser, std::string prompt, std::vector<PickOption> options, std::function<void(ScriptAccess&, int)> onPick, bool optional,
                        std::function<void(ScriptAccess&)> onDecline) {
    PendingChoice c;
    c.kind = PendingChoice::Kind::Pick;
    c.player = chooser;
    c.prompt = std::move(prompt);
    c.options = std::move(options);
    c.optional = optional;
    // The decision is made later, but the effect goes on as the same Spell / Creature text: damage dealt then keeps its source (Game::damageSource).
    const int spellSide = g.spellSide_, srcSide = g.srcSide_, srcLane = g.srcLane_;
    c.onPick = [spellSide, srcSide, srcLane, onPick = std::move(onPick)](ScriptAccess& x, int index) {
        const Game::SrcScope creature(x.g, srcSide, srcLane);
        const Game::SpellScope spell(x.g, spellSide);
        if (onPick) onPick(x, index);
    };
    c.onDecline = [spellSide, srcSide, srcLane, onDecline = std::move(onDecline)](ScriptAccess& x) {
        const Game::SrcScope creature(x.g, srcSide, srcLane);
        const Game::SpellScope spell(x.g, spellSide);
        if (onDecline) onDecline(x);
    };
    g.pushChoice(std::move(c));
}

void Game::fireEvent(const ScriptEvent& e) { ScriptAccess::event(*this, e); }

// ---------------------------------------------------------------- dispatchers

std::vector<TargetSpec> ScriptAccess::specs(const Game& game, const Card& card) {
    const CardScript* s = scriptOf(card.id);
    return s && s->specs ? s->specs(game, card) : std::vector<TargetSpec>{};
}

std::vector<TargetSpec> ScriptAccess::activatedSpecs(const Game& game, const Card& card) {
    const CardScript* s = scriptOf(card.id);
    return s && s->activatedSpecs ? s->activatedSpecs(game, card) : std::vector<TargetSpec>{};
}

bool ScriptAccess::spell(Game& game, const Card& card, int actor, const std::vector<Target>& targets) {
    const CardScript* s = scriptOf(card.id);
    if (!s || !s->spell) return false;
    ScriptAccess access(game);
    s->spell(access, card, actor, targets);
    return true;
}

bool ScriptAccess::enter(Game& game, int side, int laneIndex, bool building, const std::vector<Target>& targets) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return false;
    const CardScript* s = scriptOf(slot->id);
    if (!s || !s->onEnter) return false;
    ScriptAccess access(game);
    Game::SrcScope scope(game, building ? -1 : side, building ? -1 : laneIndex);   // damage dealt meanwhile is the Creature's (see Game::srcSide_)
    s->onEnter(access, side, laneIndex, building, targets);
    return true;
}

bool ScriptAccess::leave(Game& game, int side, int laneIndex, const Card& card) {
    const CardScript* s = scriptOf(card.id);
    if (!s || !s->onLeave) return false;
    if (card.type == CardType::Creature) {   // Schoolhouse: a Creature without abilities has no leaving play effect (its tags were cleared: `leftTags_` has them)
        const auto lost = game.leftTags_.find("_lost");
        if (lost != game.leftTags_.end() && lost->second == game.turnNumber()) return false;
    }
    ScriptAccess access(game);
    Game::SrcScope scope(game, card.type == CardType::Creature ? side : -1, card.type == CardType::Creature ? laneIndex : -1);
    s->onLeave(access, side, laneIndex, card);
    return true;
}

bool ScriptAccess::revive(Game& game, int side, int laneIndex, const Card& card) {
    const CardScript* s = scriptOf(card.id);
    if (!s || !s->revive) return false;
    ScriptAccess access(game);
    return s->revive(access, side, laneIndex, card);
}

bool ScriptAccess::activate(Game& game, int side, int laneIndex, bool building, const std::vector<Target>& targets) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return false;
    const CardScript* s = scriptOf(building ? slot->id : game.abilityCardOf(side, laneIndex).id);   // Schoolhouse: the Floop ability it borrowed, if any
    if (!s || !s->activate) return false;
    ScriptAccess access(game);
    Game::SrcScope scope(game, building ? -1 : side, building ? -1 : laneIndex);
    s->activate(access, side, laneIndex, building, targets);
    return true;
}

std::optional<std::string> ScriptAccess::activationCheck(const Game& game, int side, int laneIndex, bool building) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return std::nullopt;
    const CardScript* s = scriptOf(building ? slot->id : game.abilityCardOf(side, laneIndex).id);
    return s && s->activationCheck ? s->activationCheck(game, side, laneIndex, building) : std::nullopt;
}

int ScriptAccess::statSelf(const Game& game, int side, int laneIndex, bool wantAtk) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature || lostAbilities(game, side, laneIndex)) return 0;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->statSelf ? s->statSelf(game, side, laneIndex, wantAtk) : 0;
}

int ScriptAccess::aura(const Game& game, int srcSide, int srcLane, bool srcBuilding, int side, int laneIndex, bool wantAtk, int buildingSlot) {
    const Lane& l = game.player(srcSide).lanes[us(srcLane)];
    const Card* slot = srcBuilding ? buildingAtSlot(l, buildingSlot) : (l.creature ? &*l.creature : nullptr);
    if (!slot || (!srcBuilding && lostAbilities(game, srcSide, srcLane))) return 0;
    const CardScript* s = scriptOf(slot->id);
    if (!s) return 0;
    int total = 0;
    if (s->aura) total += s->aura(game, ScriptSource{srcSide, srcLane, srcBuilding ? ScriptSource::Where::Building : ScriptSource::Where::Creature, slot, buildingSlot}, side, laneIndex, wantAtk);
    if (srcBuilding && s->copiesAdjacentBuildings) {   // Learning Center: the static bonuses printed on the Buildings next to it
        for (const ScriptSource& borrowed : borrowedBuildings(game, srcSide, srcLane, buildingSlot)) {
            const CardScript* bs = scriptOf(borrowed.card->id);
            if (bs && bs->aura) total += bs->aura(game, borrowed, side, laneIndex, wantAtk);
        }
    }
    return total;
}

std::vector<ScriptSource> ScriptAccess::borrowedBuildings(const Game& game, int side, int laneIndex, int slot) {
    std::vector<ScriptSource> out;
    if (!game.validSide(side) || laneIndex < 0 || laneIndex >= config::kLaneCount) return out;
    const Player& p = game.player(side);
    const Card* host = buildingAtSlot(p.lanes[us(laneIndex)], slot);
    const CardScript* hs = host ? scriptOf(host->id) : nullptr;
    if (!hs || !hs->copiesAdjacentBuildings || suppressed(game, side, laneIndex)) return out;
    for (const int other : {laneIndex - 1, laneIndex + 1}) {
        if (other < 0 || other >= config::kLaneCount || suppressed(game, side, other)) continue;
        const Lane& l = p.lanes[us(other)];
        for (int k = 0; k <= static_cast<int>(l.extraBuildings.size()); ++k) {
            const Card* b = buildingAtSlot(l, k);
            const CardScript* bs = b ? scriptOf(b->id) : nullptr;
            if (!b || (bs && bs->copiesAdjacentBuildings)) continue;   // another Learning Center only has its own printed text, nothing to copy twice
            ScriptSource src{side, laneIndex, ScriptSource::Where::Building, b, slot};
            src.textLane = other;
            src.textSlot = k;
            out.push_back(src);
        }
    }
    return out;
}

std::vector<LandscapeType> ScriptAccess::creatureTypes(const Game& game, int side, int laneIndex) {
    std::vector<LandscapeType> types;
    if (!game.validSide(side) || laneIndex < 0 || laneIndex >= config::kLaneCount || !game.player(side).lanes[us(laneIndex)].creature) return types;
    types.push_back(game.player(side).lanes[us(laneIndex)].creature->landscape);
    const std::vector<ScriptSource> sources = cardsInPlay(game);
    for (const ScriptSource::Where wanted : {ScriptSource::Where::Creature, ScriptSource::Where::Building, ScriptSource::Where::Hero}) {
        for (const ScriptSource& src : sources) {
            if (src.where != wanted) continue;
            const CardScript* s = scriptOf(src.card->id);
            if (s && s->creatureTypes) s->creatureTypes(game, src, side, laneIndex, types);
        }
    }
    return types;
}

std::vector<LandscapeType> ScriptAccess::extraLandscapes(const Game& game, int side) {
    std::vector<LandscapeType> out;
    for (const ScriptSource& src : cardsInPlay(game)) {
        if (src.side != side) continue;
        const CardScript* s = scriptOf(src.card->id);
        if (!s || !s->extraLandscapes) continue;
        for (const LandscapeType t : s->extraLandscapes(game, src)) out.push_back(t);
    }
    return out;
}

bool ScriptAccess::buildingSuppressed(const Game& game, int side, int laneIndex) {
    return game.validSide(side) && laneIndex >= 0 && laneIndex < config::kLaneCount && suppressed(game, side, laneIndex);
}

bool ScriptAccess::extraBuildingsAllowed(const Game& game, int side, int laneIndex) {
    if (!game.validSide(side) || laneIndex < 0 || laneIndex >= config::kLaneCount) return false;
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->allowsExtraBuildings && s->allowsExtraBuildings(game, side, laneIndex);
}

int ScriptAccess::heroAura(const Game& game, int heroSide, int side, int laneIndex, bool wantAtk) {
    if (!game.validSide(heroSide)) return 0;
    const Player& p = game.player(heroSide);
    if (!p.hero) return 0;
    const CardScript* s = scriptOf(p.hero->id);
    if (!s || !s->aura) return 0;
    return s->aura(game, ScriptSource{heroSide, -1, ScriptSource::Where::Hero, &*p.hero}, side, laneIndex, wantAtk);
}

bool ScriptAccess::canPlayOnFrozen(const Game& game, int side, const Card& card, int laneIndex) {
    const CardScript* s = scriptOf(card.id);
    if (s && s->canPlayOnFrozen && s->canPlayOnFrozen(game, side, laneIndex)) return true;
    // A card in play that allows it (Coordination): only onto an EMPTY frozen Landscape, a Creature standing on it still cannot be replaced.
    if (game.validSide(side) && laneIndex >= 0 && laneIndex < config::kLaneCount && !game.player(side).lanes[us(laneIndex)].creature) {
        for (const ScriptSource& src : cardsInPlay(game)) {
            const CardScript* t = scriptOf(src.card->id);
            if (t && t->allowsFrozenPlay && t->allowsFrozenPlay(game, src, side, laneIndex)) return true;
        }
    }
    // A card in play that lifts the rule for the whole Lane (Ice Base): a Creature standing on the frozen Landscape may be replaced too.
    if (game.validSide(side) && laneIndex >= 0 && laneIndex < config::kLaneCount) {
        for (const ScriptSource& src : cardsInPlay(game)) {
            const CardScript* t = scriptOf(src.card->id);
            if (t && t->allowsFrozenReplace && t->allowsFrozenReplace(game, src, side, laneIndex)) return true;
        }
    }
    return false;
}

bool ScriptAccess::attacksPlayerInstead(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->attacksPlayerInstead && s->attacksPlayerInstead(game, side, laneIndex);
}

bool ScriptAccess::redirectsDefense(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->redirectsDefense && s->redirectsDefense(game, side, laneIndex);
}

bool ScriptAccess::cannotBeTargeted(const Game& game, int actor, const Target& target, Game::TargetOrigin origin) {
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (s && s->cannotBeTargeted && s->cannotBeTargeted(game, src, actor, target, origin)) return true;
    }
    for (const int id : CardScripts::instance().lingeringIds()) {
        const CardScript* s = scriptOf(id);
        if (s && s->cannotBeTargeted && s->cannotBeTargeted(game, ScriptSource{}, actor, target, origin)) return true;
    }
    return false;
}

bool ScriptAccess::replacesLeaving(Game& game, int side, int laneIndex) {
    ScriptAccess access(game);
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (s && s->replacesLeaving && s->replacesLeaving(access, side, laneIndex)) return true;
    }
    for (const int id : CardScripts::instance().lingeringIds()) {
        const CardScript* s = scriptOf(id);
        if (s && s->replacesLeaving && s->replacesLeaving(access, side, laneIndex)) return true;
    }
    return false;
}

bool ScriptAccess::cannotBeReplaced(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature || lostAbilities(game, side, laneIndex)) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->cannotBeReplaced && s->cannotBeReplaced(game, side, laneIndex);
}

bool ScriptAccess::doesNotReady(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature || lostAbilities(game, side, laneIndex)) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->doesNotReady && s->doesNotReady(game, side, laneIndex);
}

std::optional<std::string> ScriptAccess::actionBlocked(const Game& game, int side, int laneIndex, bool attacking) {
    if (!game.validSide(side) || laneIndex < 0 || laneIndex >= config::kLaneCount || !game.player(side).lanes[us(laneIndex)].creature) return std::nullopt;
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (!s || !s->actionBlocked) continue;
        if (auto why = s->actionBlocked(game, src, side, laneIndex, attacking)) return why;
    }
    return std::nullopt;
}

bool ScriptAccess::abilitiesLost(const Game& game, int side, int laneIndex) { return lostAbilities(game, side, laneIndex); }

bool ScriptAccess::cannotBeAttacked(const Game& game, int side, int laneIndex) {
    if (!game.validSide(side) || laneIndex < 0 || laneIndex >= config::kLaneCount || !game.player(side).lanes[us(laneIndex)].creature) return false;
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (s && s->cannotBeAttacked && s->cannotBeAttacked(game, src, side, laneIndex)) return true;
    }
    return false;
}

bool ScriptAccess::heroRepeatable(const Game& game, int side) {
    if (!game.validSide(side) || !game.player(side).hero) return false;
    const CardScript* s = scriptOf(game.player(side).hero->id);
    return s && s->heroUse && s->heroRepeatable;
}

bool ScriptAccess::doublesAttack(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature || lostAbilities(game, side, laneIndex)) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->doublesAttack && s->doublesAttack(game, side, laneIndex);
}

int ScriptAccess::attackMultiplier(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature || lostAbilities(game, side, laneIndex)) return 1;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->attackMultiplier ? std::max(1, s->attackMultiplier(game, side, laneIndex)) : 1;
}

bool ScriptAccess::mutesEnterLeave(const Game& game, int side, int laneIndex) {
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (s && s->mutesEnterLeave && s->mutesEnterLeave(game, src, side, laneIndex)) return true;
    }
    return false;
}

bool ScriptAccess::preventsCombatDamage(const Game& game, int side, int laneIndex) {
    const Lane& l = game.player(side).lanes[us(laneIndex)];
    if (!l.creature || lostAbilities(game, side, laneIndex)) return false;
    const CardScript* s = scriptOf(l.creature->id);
    return s && s->preventsCombatDamage && s->preventsCombatDamage(game, side, laneIndex);
}

int ScriptAccess::costReduction(const Game& game, int playerIndex, const Card& card) {
    int total = 0;
    if (const CardScript* own = scriptOf(card.id); own && own->selfCostReduction) total += own->selfCostReduction(game, playerIndex, card);
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (s && s->costReduction) total += s->costReduction(game, src, playerIndex, card);
    }
    for (const int id : CardScripts::instance().lingeringIds()) {   // Spells whose effect lasts (they are not in play)
        const CardScript* s = scriptOf(id);
        if (s && s->costReduction) total += s->costReduction(game, ScriptSource{}, playerIndex, card);
    }
    return total;
}

int ScriptAccess::damageModifier(const Game& game, int victimSide, int victimLane, int amount) {
    for (const ScriptSource& src : cardsInPlay(game)) {
        const CardScript* s = scriptOf(src.card->id);
        if (!s || !s->damageModifier) continue;
        amount = std::max(0, s->damageModifier(game, src, victimSide, victimLane, amount));
        if (amount == 0) break;
    }
    return amount;
}

std::optional<std::string> ScriptAccess::playRestriction(const Game& game, int side, const Card& card, int laneIndex) {
    const CardScript* s = scriptOf(card.id);
    return s && s->playRestriction ? s->playRestriction(game, side, card, laneIndex) : std::nullopt;
}

void ScriptAccess::event(Game& game, const ScriptEvent& e) {
    constexpr int kMaxDepth = 8;   // an effect that triggers itself must end
    if (game.eventDepth_ >= kMaxDepth || game.winner() || game.isDraw()) return;
    ++game.eventDepth_;
    const std::vector<ScriptSource> sources = cardsInPlay(game);
    for (const ScriptSource& src : sources) {
        const Card* here = cardAt(game, src);
        if (!here || here != src.card) continue;   // it left play, or the slot now holds another card, while earlier reactions ran
        const CardScript* s = scriptOf(here->id);
        if (!s || !s->onEvent) continue;
        ScriptAccess access(game);
        Game::SrcScope scope(game, src.where == ScriptSource::Where::Creature ? src.side : -1, src.where == ScriptSource::Where::Creature ? src.lane : -1);
        s->onEvent(access, src, e);
    }
    for (const int id : CardScripts::instance().lingeringIds()) {   // Spells whose effect lasts (they are not in play)
        const CardScript* s = scriptOf(id);
        if (!s || !s->onEvent) continue;
        ScriptAccess access(game);
        s->onEvent(access, ScriptSource{}, e);
    }
    --game.eventDepth_;
}

void ScriptAccess::burnTick(Game& game, int side) {
    for (int laneIndex = 0; laneIndex < config::kLaneCount; ++laneIndex) {
        if (game.winner() || game.isDraw()) return;
        ScriptAccess access(game);
        Lane& l = access.lane(side, laneIndex);
        const auto it = l.tags.find("burn");
        if (!l.creature || it == l.tags.end() || it->second <= 0) continue;
        int tokens = it->second;
        const Card* victim = &*l.creature;
        for (const ScriptSource& src : cardsInPlay(game)) {
            const CardScript* s = scriptOf(src.card->id);
            if (s && s->burnTick) tokens = std::max(0, s->burnTick(access, src, side, laneIndex, tokens));
            if (!game.player(side).lanes[us(laneIndex)].creature || &*game.player(side).lanes[us(laneIndex)].creature != victim) break;   // it left play meanwhile
        }
        const Lane& after = game.player(side).lanes[us(laneIndex)];
        if (after.creature && &*after.creature == victim && tokens > 0) {
            game.say(after.creature->displayName() + " sofre " + std::to_string(tokens) + " de dano de queimadura.");
            game.damageCreature(side, laneIndex, tokens, -1);
        }
    }
    // a burning PLAYER (Cozy Kiln, Flameingo Captain) takes 1 damage for each burn token at the start of their turn
    if (game.winner() || game.isDraw() || !game.alive(side)) return;
    const auto burning = game.players_[us(side)].tags.find("burn");
    if (burning != game.players_[us(side)].tags.end() && burning->second > 0) {
        game.say(game.nameOf(side) + " sofre " + std::to_string(burning->second) + " de dano de queimadura.");
        game.damagePlayer(side, burning->second, -1);
    }
}

std::optional<ActionResult> ScriptAccess::heroCanUse(const Game& game, int side) {
    const Player& p = game.player(side);
    if (!p.hero) return std::nullopt;
    const CardScript* s = scriptOf(p.hero->id);
    if (!s || (!s->heroUse && !s->heroCanUse)) return std::nullopt;   // a Hero script is recognised by its `heroUse` (or by a `heroCanUse` that explains a passive Hero)
    return s->heroCanUse ? s->heroCanUse(game, side) : ActionResult{true, "ok"};
}

std::optional<std::vector<TargetSpec>> ScriptAccess::heroSpecs(const Game& game, int side) {
    const Player& p = game.player(side);
    if (!p.hero) return std::nullopt;
    const CardScript* s = scriptOf(p.hero->id);
    if (!s || !s->heroUse) return std::nullopt;   // a Hero script is recognised by its `heroUse`
    return s->heroSpecs ? s->heroSpecs(game, side) : std::vector<TargetSpec>{};
}

bool ScriptAccess::heroUse(Game& game, int side, const std::vector<Target>& targets) {
    const Player& p = game.player(side);
    if (!p.hero) return false;
    const CardScript* s = scriptOf(p.hero->id);
    if (!s || !s->heroUse) return false;
    ScriptAccess access(game);
    s->heroUse(access, side, targets);
    return true;
}

} // namespace cw
