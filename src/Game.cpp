#include "Game.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "CardScripts.hpp"
#include "DeterministicShuffle.hpp"
#include "Scripted.hpp"

namespace cw {

namespace {

int countCreatures(const std::vector<Card>& cards) {
    return static_cast<int>(std::count_if(cards.begin(), cards.end(), [](const Card& c) { return c.type == CardType::Creature; }));
}

bool validLane(int l) { return l >= 0 && l < config::kLaneCount; }
std::size_t us(int i) { return static_cast<std::size_t>(i); }

// Keyword headings printed at the start of a card's text ("Gobble. FLOOP >>> ...", "Whump. ...").
bool hasKeyword(const Card& card, const std::string& word) {
    return card.ability.size() >= word.size() && std::equal(word.begin(), word.end(), card.ability.begin()) &&
           (card.ability.size() == word.size() || !std::isalpha(static_cast<unsigned char>(card.ability[word.size()])));
}

std::string promptFor(TargetKind k) {
    switch (k) {
        case TargetKind::AnyCreature: return "Escolha uma criatura";
        case TargetKind::OpposingCreature: return "Escolha uma criatura do oponente";
        case TargetKind::FriendlyCreature: return "Escolha uma criatura sua";
        case TargetKind::TeamCreature: return "Escolha uma criatura aliada";
        case TargetKind::OwnedCreature: return "Escolha uma criatura sua (da qual você é dono)";
        case TargetKind::OpposingPlayer: return "Escolha um oponente";
        case TargetKind::Player: return "Escolha um jogador";
        case TargetKind::CreatureOrPlayer: return "Escolha uma criatura ou um jogador";
        case TargetKind::OpposingLandscape: return "Escolha um terreno do oponente";
        case TargetKind::EmptyFriendlyLane: return "Escolha uma faixa sua vazia";
        case TargetKind::FriendlyCreatureOrPlayer: return "Escolha uma criatura ou um jogador aliado";
        case TargetKind::OpposingCreatureOrPlayer: return "Escolha uma criatura do oponente ou o oponente";
        case TargetKind::AnyBuilding: return "Escolha uma construção";
        case TargetKind::OtherPlayer: return "Escolha outro jogador";
        case TargetKind::AnyLandscape: return "Escolha um terreno";
        case TargetKind::None: break;
    }
    return "";
}

std::string promptForOp(const Op& op) {
    switch (op.kind) {
        case OpKind::DamageCreature:
            return "Escolha a criatura que recebe " + std::to_string(op.n) + " de dano";
        case OpKind::DamageCreaturePerOwnLandscape:
            if (op.countLandscape) {
                return "Escolha a criatura que recebe " + std::to_string(op.n) + " de dano por " + std::string(ptName(*op.countLandscape)) + " seu";
            }
            break;
        case OpKind::DamageCreaturePerDiscardGroup:
            return "Escolha a criatura que recebe dano pelo seu descarte";
        case OpKind::DestroyCreature:
            return op.target == TargetKind::OpposingCreature ? "Escolha a criatura do oponente que será destruída"
                 : op.target == TargetKind::FriendlyCreature ? "Escolha a criatura sua que será destruída"
                                                             : "Escolha a criatura que será destruída";
        case OpKind::ReturnOwnToHand:
            return op.target == TargetKind::OwnedCreature ? "Escolha uma criatura sua (que você possui) para devolver à mão"
                 : op.target == TargetKind::FriendlyCreature ? "Escolha uma criatura que você controla para devolver à mão"
                                                             : "Escolha a criatura que volta para a mão do dono";
        case OpKind::BuffTargetAtk: {
            const std::string sign = op.n >= 0 ? "+" : "";
            return "Escolha a criatura que recebe " + sign + std::to_string(op.n) + " ATQ neste turno";
        }
        default: break;
    }
    return promptFor(op.target);
}

} // namespace

// ---------------------------------------------------------------- deck rules

std::optional<std::string> Game::validateDeck(const std::vector<Card>& deck) {
    if (deck.size() < static_cast<std::size_t>(config::kMinDeckSize)) {
        return "o baralho tem " + std::to_string(deck.size()) + " cartas, o mínimo é " + std::to_string(config::kMinDeckSize);
    }
    std::map<int, int> copies;
    for (const Card& c : deck) {
        if (!isPlayableType(c.type)) return c.displayName() + ": o tipo " + ptName(c.type) + " não é suportado por esta engine";
        if (!c.cost) return c.displayName() + ": carta sem custo";
        if (c.type == CardType::Creature && (!c.attack || !c.defense)) return c.displayName() + ": criatura sem ATQ/DEF";
        if (++copies[c.id] > config::kMaxCopiesPerCard) {
            return c.displayName() + ": mais de " + std::to_string(config::kMaxCopiesPerCard) + " cópias";
        }
    }
    return std::nullopt;
}

bool Game::meetsLandscapeRequirement(const std::array<LandscapeType, config::kLaneCount>& landscapes, const Card& card) {
    return meetsLandscapeRequirement(landscapes, card, card.cost.value_or(0));
}

bool Game::meetsLandscapeRequirement(const std::array<LandscapeType, config::kLaneCount>& landscapes, const Card& card, int cost) {
    if (cost <= 0) return true;
    if (card.landscape == LandscapeType::Rainbow) return static_cast<int>(landscapes.size()) >= cost;
    const int matching = static_cast<int>(std::count(landscapes.begin(), landscapes.end(), card.landscape));
    return matching >= cost;
}

// ---------------------------------------------------------------- setup

Game::Game(PlayerSetup a, PlayerSetup b, GameOptions options)
    : Game(std::vector<PlayerSetup>{std::move(a), std::move(b)}, options) {}

Game::Game(std::vector<PlayerSetup> setups, GameOptions options)
    : players_(setups.size()), options_(options), rng_(options.seed) {
    if (playerCount() != seatsFor(format())) throw std::invalid_argument("quantidade de jogadores inválida para o formato");
    for (int i = 0; i < playerCount(); ++i) {
        PlayerSetup& setup = setups[us(i)];
        if (const auto err = validateDeck(setup.deck)) {
            throw std::invalid_argument(setup.name + ": " + *err);
        }
        Player& p = players_[us(i)];
        p.name = std::move(setup.name);
        p.deck = std::move(setup.deck);
        p.hp = maxHp();
        for (Card& c : p.deck) c.owner = i;
        p.landscapes = setup.landscapes;
        p.hero = std::move(setup.hero);
        if (p.hero) p.hero->owner = i;
        if (options_.shuffleDecks) deterministicShuffle(p.deck, rng_);
        for (int n = 0; n < config::kStartingHandSize; ++n) drawOne(i);
    }
    events_.clear();
    first_ = options_.firstPlayer.value_or(static_cast<int>(rng_() % players_.size()));
    if (!validSide(first_)) throw std::invalid_argument("primeiro jogador inválido");
}

bool Game::teammates(int a, int b) const {
    return format() == MatchFormat::Doubles && a != b && validSide(a) && validSide(b) && a % 2 == b % 2;
}

int Game::nextAlive(int side, int direction) const {
    for (int step = 1; step < playerCount(); ++step) {
        const int seat = (side + step * direction + playerCount()) % playerCount();
        if (alive(seat)) return seat;
    }
    return side;
}

int Game::adjacentSeat(int side, int direction) const {
    if (format() == MatchFormat::FourWay && std::none_of(players_.begin(), players_.end(), [](const Player& p) { return p.eliminated; })) {
        // Each pair faces each other in two of the three rounds, while every player keeps two lanes per neighbor.
        constexpr std::array<std::array<int, 4>, 3> seating{{{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}}};
        const auto& order = seating[us(((std::max(1, turn_) - 1) / playerCount()) % 3)];
        const int column = static_cast<int>(std::find(order.begin(), order.end(), side) - order.begin());
        return order[us((column + direction + playerCount()) % playerCount())];
    }
    return (side + direction + playerCount()) % playerCount();
}

LanePosition Game::opposingLane(int side, int lane) const {
    if (format() == MatchFormat::Duel) return {1 - side, lane};
    const int direction = lane < config::kLaneCount / 2 ? -1 : 1;
    const int mirroredLane = config::kLaneCount - 1 - lane;
    const int neighbor = adjacentSeat(side, direction);
    if (format() != MatchFormat::Doubles) {
        for (int seat = neighbor; seat != side; seat = adjacentSeat(seat, direction)) {
            if (alive(seat)) return {seat, mirroredLane};
        }
    }
    return {neighbor, mirroredLane};
}

int Game::opponentOf(int side, int lane) const {
    if (format() == MatchFormat::Duel) return 1 - side;
    if (validLane(lane)) return opposingLane(side, lane).side;
    const int other = nextAlive(side);
    return other != side ? other : opposingLane(side, config::kLaneCount - 1).side;
}

bool Game::drawOne(int side) {
    Player& p = players_[us(side)];
    if (p.deck.empty()) return false;
    p.hand.push_back(std::move(p.deck.back()));
    p.deck.pop_back();
    ++p.drawnThisTurn;   // Contribution: "if you drew 3 or more cards this turn" (reset at the start of every turn)
    emit(GameEvent::Type::Draw, side, -1, 1);
    if (started_) {   // the opening hand is not a "draw" for card effects
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::CardsDrawn;
        e.side = side;
        e.amount = 1;
        fireEvent(e);
    }
    return true;
}

void Game::drawCards(int side, int n) {
    if (n <= 0) return;
    int got = 0;
    for (int i = 0; i < n; ++i) if (drawOne(side)) ++got;
    say(nameOf(side) + " compra " + std::to_string(got) + " carta(s).");
}

void Game::say(std::string line) { log_.push_back(std::move(line)); }

void Game::emit(GameEvent::Type type, int side, int lane, int amount, int cardId) {
    GameEvent e;
    e.type = type;
    e.side = side;
    e.lane = lane;
    e.amount = amount;
    e.cardId = cardId;
    events_.push_back(e);
}

void Game::audit(const std::string& line) { audit_.push_back("T" + std::to_string(turn_) + " " + line); }

std::vector<std::string> Game::takeLog() {
    std::vector<std::string> out;
    out.swap(log_);
    return out;
}

std::vector<GameEvent> Game::takeEvents() {
    std::vector<GameEvent> out;
    out.swap(events_);
    return out;
}

bool Game::canMulligan(int side) const {
    return !started_ && phase_ != Phase::Over && alive(side) && player(side).mulligansUsed < config::kMaxMulligansPerGame &&
           (options_.unrestrictedMulligan || format() != MatchFormat::Duel || countCreatures(player(side).hand) < config::kMulliganMinCreatures);
}

ActionResult Game::mulligan(int playerIndex) {
    if (started_ || phase_ == Phase::Over) return {false, "o mulligan só é permitido antes da partida começar"};
    if (!alive(playerIndex)) return {false, "jogador inválido ou eliminado"};
    Player& p = players_[us(playerIndex)];
    if (p.mulligansUsed >= config::kMaxMulligansPerGame) return {false, "o mulligan já foi usado"};
    if (!canMulligan(playerIndex)) {
        return {false, "o mulligan exige menos de " + std::to_string(config::kMulliganMinCreatures) + " criaturas na mão"};
    }
    for (Card& c : p.hand) p.deck.push_back(std::move(c));
    p.hand.clear();
    if (options_.shuffleDecks) deterministicShuffle(p.deck, rng_);
    emit(GameEvent::Type::Shuffle, playerIndex, -1, 0);
    for (int n = 0; n < config::kStartingHandSize; ++n) drawOne(playerIndex);
    ++p.mulligansUsed;
    say(p.name + " trocou a mão inicial (mulligan).");
    audit(p.name + " mulligan");
    return {true, "mulligan feito"};
}

void Game::start() {
    if (started_ || phase_ == Phase::Over) return;
    started_ = true;
    active_ = alive(first_) ? first_ : nextAlive(first_);
    beginTurn();
}

// ---------------------------------------------------------------- stats and costs

int Game::countOwnLandscapes(int side, LandscapeType t) const {
    const Player& p = players_[us(side)];
    int n = 0;
    for (int i = 0; i < config::kLaneCount; ++i) {
        if (!p.lanes[us(i)].faceDown && p.landscapes[us(i)] == t) ++n;
    }
    for (const LandscapeType extra : ScriptAccess::extraLandscapes(*this, side)) if (extra == t) ++n;   // "counts as an additional Cornfield Landscape" (Farmhouse)
    return n;
}

std::vector<LandscapeType> Game::controlledLandscapeTypes(int side) const {
    std::vector<LandscapeType> out;
    if (!validSide(side)) return out;
    const Player& p = players_[us(side)];
    auto add = [&out](LandscapeType t) { if (std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t); };
    for (int i = 0; i < config::kLaneCount; ++i) if (!p.lanes[us(i)].faceDown) add(p.landscapes[us(i)]);
    for (const LandscapeType extra : ScriptAccess::extraLandscapes(*this, side)) add(extra);
    return out;
}

std::vector<LandscapeType> Game::creatureTypes(int side, int lane) const { return ScriptAccess::creatureTypes(*this, side, lane); }

bool Game::creatureHasType(int side, int lane, LandscapeType t) const {
    const std::vector<LandscapeType> types = ScriptAccess::creatureTypes(*this, side, lane);
    return std::find(types.begin(), types.end(), t) != types.end();
}

int Game::buildingCount(int side) const {
    if (!validSide(side)) return 0;
    int n = 0;
    for (const Lane& l : players_[us(side)].lanes) if (l.building) n += 1 + static_cast<int>(l.extraBuildings.size());
    return n;
}

bool Game::meetsReq(int side, const Card& card, int cost) const {
    if (cost <= 0) return true;
    if (card.landscape == LandscapeType::Rainbow) {
        const auto& lanes = players_[us(side)].lanes;
        const int faceUp = static_cast<int>(std::count_if(lanes.begin(), lanes.end(), [](const Lane& l) { return !l.faceDown; }));
        return faceUp + static_cast<int>(ScriptAccess::extraLandscapes(*this, side).size()) >= cost;   // each extra Landscape counts too
    }
    return countOwnLandscapes(side, card.landscape) >= cost;
}

int Game::playCost(int handIndex, int lane) const {
    if (handIndex < 0 || handIndex >= static_cast<int>(players_[us(active_)].hand.size())) return -1;   // public API: same guard as effectiveCost
    const Card& card = players_[us(active_)].hand[us(handIndex)];
    int c = costOf(active_, card).cost;
    if (card.type == CardType::Creature && validLane(lane)) {
        const Lane& l = players_[us(active_)].lanes[us(lane)];
        if (l.creature) {
            if (l.replaceDiscount) c = std::max(0, c - 1);
            if (isWhumpCard(card)) c = std::max(0, c - l.creature->cost.value_or(0));
        }
    }
    return c;
}

int Game::modBonus(const Mod& mod, int side, int lane, bool wantAtk, const FightContext& ctx) const {
    const int per = wantAtk ? mod.atk : mod.def;
    if (per == 0) return 0;
    const Player& me = players_[us(side)];
    const LanePosition opposite = opposingLane(side, lane);
    const Player& foe = players_[us(opposite.side)];
    const Lane& l = me.lanes[us(lane)];

    switch (mod.cond) {
        case Mod::Cond::None: break;
        case Mod::Cond::NoOpposingInLane: if (alive(opposite.side) && foe.lanes[us(opposite.lane)].creature) return 0; break;
        case Mod::Cond::BuildingInLane: if (!l.building) return 0; break;
        case Mod::Cond::ExactDamage: if (l.damage != mod.threshold) return 0; break;
        case Mod::Cond::NoDamage: if (l.damage != 0) return 0; break;
        case Mod::Cond::DamageAtLeast: if (l.damage < mod.threshold) return 0; break;
        case Mod::Cond::ControlLandscapeOfType: if (countOwnLandscapes(side, mod.type) == 0) return 0; break;
        case Mod::Cond::SelfFlooped: if (!l.flooped) return 0; break;
        case Mod::Cond::AttackingCreatureOnType: if (!(ctx.attacking && ctx.otherLandscape == mod.type)) return 0; break;
        case Mod::Cond::DefendingAgainstCreatureOnType: if (!(ctx.defending && ctx.otherLandscape == mod.type)) return 0; break;
    }

    int units = 1;
    switch (mod.count) {
        case Mod::Count::Fixed: units = 1; break;
        case Mod::Count::PerDamage: units = l.damage; break;
        case Mod::Count::PerDifferentLandscape: {
            units = static_cast<int>(controlledLandscapeTypes(side).size());
            break;
        }
        case Mod::Count::PerLandscapeOfType: units = countOwnLandscapes(side, mod.type); break;
        case Mod::Count::PerDiscardGroup: units = static_cast<int>(me.discard.size()) / std::max(1, mod.divisor); break;
        case Mod::Count::PerOtherOwnCreatureOfType:
            units = 0;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& o = me.lanes[us(i)];
                if (i != lane && o.creature && creatureHasType(side, i, mod.type)) ++units;
            }
            break;
        case Mod::Count::PerFloopedOwnCreature:
            units = 0;
            for (const Lane& o : me.lanes) if (o.creature && o.flooped) ++units;
            break;
        case Mod::Count::PerSpellPlayedThisTurn: units = me.spellsPlayedThisTurn; break;
        case Mod::Count::PerEmptyOwnLane:
            units = 0;
            for (const Lane& o : me.lanes) if (!o.creature) ++units;
            break;
        case Mod::Count::PerLandscapeInPlay:
            units = 0;
            for (int s = 0; s < playerCount(); ++s) if (alive(s)) units += countOwnLandscapes(s, mod.type);
            break;
        case Mod::Count::PerOwnCreatureOfType:
            units = 0;
            for (int i = 0; i < config::kLaneCount; ++i) if (me.lanes[us(i)].creature && creatureHasType(side, i, mod.type)) ++units;
            break;
        case Mod::Count::PerOwnCreatureWithSameName:
            units = 0;
            for (const Lane& o : me.lanes) if (o.creature && o.creature->id == l.creature->id) ++units;
            break;
    }
    return per * units;
}

int Game::statTotal(int side, int lane, bool wantAtk, const FightContext& ctx) const {
    const Lane& l = players_[us(side)].lanes[us(lane)];
    if (!l.creature) return 0;
    const Card& c = *l.creature;
    int total = wantAtk ? c.attack.value_or(0) + l.tempAtk + l.attackTokens : c.defense.value_or(0);

    if (c.program && !ScriptAccess::abilitiesLost(*this, side, lane)) {   // Schoolhouse: a Creature that lost its abilities has no compiled bonus either
        for (const Mod& mod : c.program->mods) total += modBonus(mod, side, lane, wantAtk, ctx);
    }
    total += scriptStatSelf(side, lane, wantAtk);
    if (!wantAtk) {   // "gains N DEF" (Ms. Mummy, Sand Eyebat): a counter kept in Lane::tags["+DEF"], it stays while the Creature stays in play
        const auto gained = l.tags.find("+DEF");
        if (gained != l.tags.end()) total += gained->second;
    }
    {   // Gobble: the Creature gained the printed ATK / DEF of the Creatures it replaced (Lane::tags["_gobbleAtk"] / ["_gobbleDef"]; see putIntoPlay)
        const auto gobbled = l.tags.find(wantAtk ? "_gobbleAtk" : "_gobbleDef");
        if (gobbled != l.tags.end()) total += gobbled->second;
    }

    const LanePosition opposite = opposingLane(side, lane);
    // The compiled auras printed on a card standing in Lane (s, sl); for a Learning Center, those of the Building next to it that it copies.
    auto applyCompiled = [&](const Card& sc, int s, int sl, bool srcIsCreature) {
        if (!sc.program) return;
        for (const Aura& aura : sc.program->auras) {
            bool applies = false;
            switch (aura.scope) {
                case Aura::Scope::Adjacent: applies = (s == side && std::abs(sl - lane) == 1); break;
                case Aura::Scope::LaneFriendly: applies = (s == side && sl == lane); break;
                case Aura::Scope::LaneAll: applies = (s == side && sl == lane) || LanePosition{s, sl} == opposite; break;
                case Aura::Scope::LaneOpposing: applies = LanePosition{s, sl} == opposite; break;
                case Aura::Scope::AllFriendly: applies = (s == side); break;
            }
            if (!applies) continue;
            if (aura.excludeSelf && srcIsCreature && s == side && sl == lane) continue;
            if (aura.onlyType && !creatureHasType(side, lane, *aura.onlyType)) continue;
            if (aura.exceptType && creatureHasType(side, lane, *aura.exceptType)) continue;
            if (aura.onlyFlooped && !l.flooped) continue;
            if (aura.whileAttackingCreatureOnType && !(ctx.attacking && ctx.otherLandscape == *aura.whileAttackingCreatureOnType)) continue;
            total += wantAtk ? aura.atk : aura.def;
        }
    };
    for (int s = 0; s < playerCount(); ++s) {
        if (!alive(s)) continue;
        for (int sl = 0; sl < config::kLaneCount; ++sl) {
            const Lane& src = players_[us(s)].lanes[us(sl)];
            const int slots = 1 + (src.building ? 1 + static_cast<int>(src.extraBuildings.size()) : 0);   // the Creature, then every Building of the Lane
            for (int k = 0; k < slots; ++k) {
                const bool srcIsCreature = (k == 0);
                const Card* sc = srcIsCreature ? (src.creature ? &*src.creature : nullptr) : (k == 1 ? &*src.building : &src.extraBuildings[us(k - 2)]);
                if (!sc) continue;
                if (srcIsCreature && ScriptAccess::abilitiesLost(*this, s, sl)) continue;         // Schoolhouse: this Creature has no static bonus for others
                if (!srcIsCreature && ScriptAccess::buildingSuppressed(*this, s, sl)) continue;   // The Dog: this Building lost all its abilities
                if (isScriptedCard(sc->id)) total += scriptAura(s, sl, !srcIsCreature, side, lane, wantAtk, srcIsCreature ? 0 : k - 1);
                else applyCompiled(*sc, s, sl, srcIsCreature);
                if (!srcIsCreature) {   // Learning Center: the compiled text of the Buildings next to it (scripted ones are handled by ScriptAccess::aura)
                    for (const ScriptSource& borrowed : ScriptAccess::borrowedBuildings(*this, s, sl, k - 1)) {
                        if (!isScriptedCard(borrowed.card->id)) applyCompiled(*borrowed.card, s, sl, false);
                    }
                }
            }
        }
    }
    for (int s = 0; s < playerCount(); ++s) {
        if (alive(s)) total += ScriptAccess::heroAura(*this, s, side, lane, wantAtk);   // static bonuses printed on Hero cards
    }
    if (wantAtk && scriptDoublesAttack(side, lane)) total *= 2;
    if (wantAtk) total *= ScriptAccess::attackMultiplier(*this, side, lane);   // "its ATK value is tripled" (Immortal Maize Walker)
    return std::max(0, total);
}

int Game::effectiveAttack(int side, int lane) const {
    if (!validSide(side) || !validLane(lane)) return 0;
    return statTotal(side, lane, true, FightContext{});
}

int Game::effectiveDefense(int side, int lane) const {
    if (!validSide(side) || !validLane(lane)) return 0;
    return statTotal(side, lane, false, FightContext{});
}

Game::CostInfo Game::costOf(int playerIndex, const Card& card) const {
    CostInfo out;
    const int printed = card.cost.value_or(0);
    int c = std::max(0, printed - scriptCostReduction(playerIndex, card));
    const Player& p = players_[us(playerIndex)];
    if (printed == 1 && c > 0 && p.freeCostOneCredits > 0) {
        c = 0;
        out.usesFreeCredit = true;
    }
    out.cost = c;
    return out;
}

int Game::effectiveCost(int playerIndex, int handIndex) const {
    if (!validSide(playerIndex)) return -1;
    const Player& p = players_[us(playerIndex)];
    if (handIndex < 0 || handIndex >= static_cast<int>(p.hand.size())) return -1;
    return costOf(playerIndex, p.hand[us(handIndex)]).cost;
}

// ---------------------------------------------------------------- targets

bool Game::isLegalTarget(TargetKind kind, std::optional<LandscapeType> filter, int actor, const Target& t) const {
    if (kind == TargetKind::None || !alive(t.side)) return false;
    if (t.isBuilding != (kind == TargetKind::AnyBuilding)) return false;
    switch (kind) {
        case TargetKind::AnyBuilding:
            return !t.isPlayer && !t.isLandscape && validLane(t.lane) && players_[us(t.side)].lanes[us(t.lane)].building.has_value();
        case TargetKind::Player: return t.isPlayer && !t.isLandscape;
        case TargetKind::CreatureOrPlayer: if (t.isPlayer) return !t.isLandscape; break;
        case TargetKind::FriendlyCreatureOrPlayer: if (t.isPlayer) return !t.isLandscape && !opponents(actor, t.side); break;
        case TargetKind::OpposingCreatureOrPlayer: if (t.isPlayer) return !t.isLandscape && opponents(actor, t.side); break;
        case TargetKind::OpposingPlayer: return t.isPlayer && !t.isLandscape && opponents(actor, t.side);
        case TargetKind::OtherPlayer: return t.isPlayer && !t.isLandscape && t.side != actor;
        case TargetKind::OpposingLandscape: return t.isLandscape && !t.isPlayer && opponents(actor, t.side) && validLane(t.lane);
        case TargetKind::AnyLandscape: return t.isLandscape && !t.isPlayer && validLane(t.lane);
        case TargetKind::EmptyFriendlyLane:
            return t.isLandscape && !t.isPlayer && t.side == actor && validLane(t.lane) && !players_[us(actor)].lanes[us(t.lane)].creature &&
                   (!filter || (players_[us(actor)].landscapes[us(t.lane)] == *filter && !players_[us(actor)].lanes[us(t.lane)].faceDown));
        default: break;
    }
    if (t.isPlayer || t.isLandscape || !validLane(t.lane)) return false;
    const Lane& l = players_[us(t.side)].lanes[us(t.lane)];
    if (!l.creature) return false;
    if (l.shielded && opponents(actor, t.side)) return false; // Cave of Solitude
    if (targetOrigin_ != TargetOrigin::Unknown && ScriptAccess::cannotBeTargeted(*this, actor, t, targetOrigin_)) return false;   // Cloud Tower
    if ((kind == TargetKind::OpposingCreature || kind == TargetKind::OpposingCreatureOrPlayer) && !opponents(actor, t.side)) return false;
    if ((kind == TargetKind::TeamCreature || kind == TargetKind::FriendlyCreatureOrPlayer) && opponents(actor, t.side)) return false;
    if (kind == TargetKind::FriendlyCreature && t.side != actor) return false;
    if (kind == TargetKind::OwnedCreature) {
        const int owner = l.creature->owner >= 0 ? l.creature->owner : t.side;
        if (owner != actor) return false;
    }
    if (filter && !creatureHasType(t.side, t.lane, *filter)) return false;
    return true;
}

std::vector<Target> Game::enumerateTargets(TargetKind kind, std::optional<LandscapeType> filter, int actor) const {
    std::vector<Target> out;
    if (kind == TargetKind::None) return out;
    for (int side = 0; side < playerCount(); ++side) {
        if (!alive(side)) continue;
        Target pl;
        pl.side = side;
        pl.isPlayer = true;
        if (isLegalTarget(kind, filter, actor, pl)) out.push_back(pl);
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            Target land;
            land.side = side;
            land.lane = lane;
            land.isLandscape = true;
            if (isLegalTarget(kind, filter, actor, land)) out.push_back(land);
            Target cr;
            cr.side = side;
            cr.lane = lane;
            if (isLegalTarget(kind, filter, actor, cr)) out.push_back(cr);
            Target bu;
            bu.side = side;
            bu.lane = lane;
            bu.isBuilding = true;
            if (isLegalTarget(kind, filter, actor, bu)) out.push_back(bu);
        }
    }
    return out;
}

std::vector<TargetSpec> Game::specsForCard(const Card& card) const {
    if (isScriptedCard(card.id)) return scriptSpecs(card);
    std::vector<TargetSpec> out;
    if (!card.program) return out;
    auto fromOps = [&](const std::vector<Op>& ops) {
        for (const Op& op : ops) {
            if (op.target == TargetKind::None) continue;
            out.push_back(TargetSpec{op.target, op.filterType, promptForOp(op)});
            return;
        }
    };
    if (card.type == CardType::Spell) {
        fromOps(card.program->spell);
    } else {
        for (const Trigger& tr : card.program->triggers) {
            if (tr.kind == TriggerKind::EntersPlay && out.empty()) fromOps(tr.ops);
        }
    }
    return out;
}

std::vector<TargetSpec> Game::targetSpecs(int handIndex) const {
    if (!started_) return {};
    const Player& p = players_[us(active_)];
    if (handIndex < 0 || handIndex >= static_cast<int>(p.hand.size())) return {};
    return specsForCard(p.hand[us(handIndex)]);
}

std::vector<Target> Game::legalTargetsFor(int handIndex, int specIndex) const {
    const auto specs = targetSpecs(handIndex);
    if (specIndex < 0 || specIndex >= static_cast<int>(specs.size())) return {};
    const OriginScope origin(*this, originOf(players_[us(active_)].hand[us(handIndex)].type));
    return enumerateTargets(specs[us(specIndex)].kind, specs[us(specIndex)].filter, active_);
}

TargetKind Game::targetNeeded(int handIndex) const {
    const auto specs = targetSpecs(handIndex);
    return specs.empty() ? TargetKind::None : specs.front().kind;
}

std::optional<LandscapeType> Game::targetFilter(int handIndex) const {
    const auto specs = targetSpecs(handIndex);
    return specs.empty() ? std::nullopt : specs.front().filter;
}

std::vector<Target> Game::legalTargets(int handIndex) const { return legalTargetsFor(handIndex, 0); }

ActionResult Game::checkTargets(const std::vector<TargetSpec>& specs, const std::vector<Target>& targets, int actor, bool requireGiven) const {
    for (std::size_t i = 0; i < specs.size(); ++i) {
        if (enumerateTargets(specs[i].kind, specs[i].filter, actor).empty()) return {false, "não existe alvo válido para esta carta"};
        if (!requireGiven) continue;
        if (targets.size() <= i || !isLegalTarget(specs[i].kind, specs[i].filter, actor, targets[i])) return {false, "escolha um alvo válido"};
        if (specs[i].kind == TargetKind::AnyLandscape) {   // "2 target Landscapes" are two different Landscapes
            for (std::size_t j = 0; j < i; ++j) {
                if (specs[j].kind == TargetKind::AnyLandscape && targets[j] == targets[i]) return {false, "escolha Terrenos diferentes"};
            }
        }
    }
    return {true, "ok"};
}

// ---------------------------------------------------------------- playing cards

ActionResult Game::validatePlay(int handIndex, int lane, const std::vector<Target>& targets, bool requireTargets) const {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_ || phase_ == Phase::Over) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Main) return {false, "cartas só podem ser jogadas na fase principal, antes da luta"};

    const Player& p = players_[us(active_)];
    if (handIndex < 0 || handIndex >= static_cast<int>(p.hand.size())) return {false, "essa carta não está na sua mão"};
    const Card& card = p.hand[us(handIndex)];
    const int cost = playCost(handIndex, lane);

    if (cost > actionsLeft_) return {false, "ações insuficientes (restam " + std::to_string(actionsLeft_) + ", a carta custa " + std::to_string(cost) + ")"};
    if (!meetsReq(active_, card, cost)) {
        return {false, "você precisa de " + std::to_string(cost) + " terrenos " + ptName(card.landscape) + " desvirados para jogar esta carta"};
    }
    if (const auto reason = ScriptAccess::playRestriction(*this, active_, card, lane)) return {false, *reason};

    if (card.type == CardType::Creature || card.type == CardType::Building) {
        if (!validLane(lane)) return {false, "escolha uma das suas faixas"};
        const Lane& l = p.lanes[us(lane)];
        if (card.type == CardType::Creature) {
            if (l.frozen && !ScriptAccess::canPlayOnFrozen(*this, active_, card, lane)) return {false, "o terreno desta faixa está congelado: descongele (descartando uma carta) antes de jogar criaturas nele"};
            if (l.creature && l.exhausted) return {false, "só dá para substituir uma criatura pronta (a desta faixa está cansada)"};
            if (l.creature && ScriptAccess::cannotBeReplaced(*this, active_, lane)) return {false, l.creature->displayName() + " não pode ser substituída"};
        }
    }

    const auto specs = specsForCard(card);
    if (!specs.empty()) {
        const OriginScope origin(*this, originOf(card.type));
        const ActionResult r = checkTargets(specs, targets, active_, requireTargets);
        if (!r.ok) return r;
    }
    return {true, "ok"};
}

ActionResult Game::canPlay(int handIndex, int lane, std::optional<Target> target) const {
    if (target) return validatePlay(handIndex, lane, {*target}, true);
    return validatePlay(handIndex, lane, {}, false);
}

ActionResult Game::canPlayWithTargets(int handIndex, int lane, const std::vector<Target>& targets) const {
    if (targets.empty()) return validatePlay(handIndex, lane, {}, false);
    return validatePlay(handIndex, lane, targets, true);
}

ActionResult Game::playCard(int handIndex, int lane, std::optional<Target> target) {
    std::vector<Target> targets;
    if (target) targets.push_back(*target);
    return playCardWithTargets(handIndex, lane, targets);
}

ActionResult Game::playCardWithTargets(int handIndex, int laneIndex, const std::vector<Target>& targets) {
    const ActionResult check = validatePlay(handIndex, laneIndex, targets, true);
    if (!check.ok) return check;

    Player& p = players_[us(active_)];
    Card card = p.hand[us(handIndex)];
    const CostInfo ci = costOf(active_, card);
    const int cost = playCost(handIndex, laneIndex);
    p.hand.erase(p.hand.begin() + handIndex);
    actionsLeft_ -= cost;
    if (ci.usesFreeCredit) --p.freeCostOneCredits;
    if (cost < card.cost.value_or(0)) say(card.displayName() + " custou " + std::to_string(cost) + " Ação(ões) com a redução.");

    const std::string audited = card.name;
    putIntoPlay(active_, card, laneIndex, targets, true);
    settle();
    audit(p.name + " jogou " + audited + (card.type == CardType::Spell ? "" : " na faixa " + std::to_string(laneIndex + 1)));
    advanceEliminatedTurn();
    return {true, "jogou " + card.displayName()};
}

void Game::putIntoPlay(int side, Card card, int laneIndex, const std::vector<Target>& targets, bool fromHand) {
    enterFromHand_ = fromHand;
    Player& p = players_[us(side)];
    p.playedThisTurn.push_back(card.landscape);
    p.playedNamesThisTurn.push_back(card.name);
    if (card.type == CardType::Creature) {   // Teamwork conditions: "played a Creature with cost 2 or greater this turn", "played no Creatures"
        ++p.creaturesPlayedThisTurn;
        p.maxCreatureCostThisTurn = std::max(p.maxCreatureCostThisTurn, card.cost.value_or(0));
    }
    const Source src{side, laneIndex, card.type == CardType::Building};
    const std::optional<Target> first = targets.empty() ? std::nullopt : std::optional<Target>(targets.front());
    const int owner = card.owner >= 0 ? card.owner : side;

    if (card.type == CardType::Creature) {
        Lane& lane = p.lanes[us(laneIndex)];
        const bool replaced = lane.creature.has_value();
        // Gobble ("If that Creature is replaced, put it under the Creature that replaced it. The new Creature gains its ATK, DEF and any tokens,
        // including damage"): the replaced card does not go to the discard pile; removeCreature keeps it in gobbled_ until the new one is in place.
        const bool gobble = replaced && hasKeyword(*lane.creature, "Gobble");
        gobbled_ = GobbleCapture{};
        if (replaced) {
            say(p.name + " substitui " + lane.creature->displayName() + ".");
            removeCreature(side, laneIndex, gobble ? LeaveReason::Gobbled : LeaveReason::Replaced);
        }
        Lane& fresh = p.lanes[us(laneIndex)];
        fresh.replaceDiscount = false;
        fresh.activations = 0;
        fresh.creature = card;
        fresh.damage = 0;
        fresh.exhausted = false;
        fresh.flooped = false;
        fresh.tempAtk = 0;
        fresh.attackTokens = 0;
        fresh.onceThisTurn = false;
        if (gobbled_.card) {
            const Card& under = *gobbled_.card;
            fresh.damage = gobbled_.damage;
            fresh.attackTokens = gobbled_.attackTokens;
            for (const auto& [key, value] : gobbled_.tags) {   // burn tokens and the ATK / DEF the gobbled Creature had gained itself
                if (key == "burn" || key == "_gobbleAtk" || key == "_gobbleDef") fresh.tags[key] += value;
            }
            fresh.tags["_gobbleAtk"] += under.attack.value_or(0);
            fresh.tags["_gobbleDef"] += under.defense.value_or(0);
            fresh.under = std::move(gobbled_.under);
            fresh.under.push_back(std::move(*gobbled_.card));
            fresh.tags["gobble"] = static_cast<int>(fresh.under.size());   // shown on the Creature
            say(card.displayName() + " ganha o ATQ, a DEF e as fichas de " + fresh.under.back().displayName() + " (Gobble).");
            gobbled_ = GobbleCapture{};
        }
        // Creatures that entered play this turn, for the whole match (tags_["_entrou"]) and per Landscape (landscapeTags["_entrou"]): both
        // restart at 0 on the first entry of a new turn (key "_entrouT" holds the turn number the count belongs to).
        for (std::map<std::string, int>* counters : {&tags_, &fresh.landscapeTags}) {
            if ((*counters)["_entrouT"] != turn_) { (*counters)["_entrouT"] = turn_; (*counters)["_entrou"] = 0; }
            ++(*counters)["_entrou"];
        }
        say(p.name + " joga " + card.displayName() + " na faixa " + std::to_string(laneIndex + 1) + ".");
        emit(GameEvent::Type::Played, side, laneIndex, 0, card.id);
        enterReplaced_ = replaced;
        if (replaced && side == active_) {
            ++p.replacedThisTurn;
            if (p.replacedThisTurn == 1 && p.hero && p.hero->id == cp3::HeroLumpySpacePrincess) {
                say("Princesa Caroço: primeira substituição do turno, " + p.name + " compra uma carta.");
                emit(GameEvent::Type::Hero, side, -1, 0);
                drawCards(side, 1);
            }
        }
        // Palace of Bone: a Creature standing in the muted Lane triggers no entering play effects (its own, nor anyone's reaction to it)
        const bool muted = ScriptAccess::mutesEnterLeave(*this, side, laneIndex);
        if (muted) say(card.displayName() + ": os efeitos de entrar em jogo não acontecem nesta faixa.");
        if (replaced && !muted) runTriggers(TriggerKind::ReplacesCreature, card, src, first);
        if (!muted) {
            runTriggers(TriggerKind::EntersPlay, card, src, first);
            if (!fromHand) runTriggers(TriggerKind::EntersPlayNotFromHand, card, src, first);   // compiled, but nothing ran it before
            scriptOnEnter(side, laneIndex, false, targets);
            scriptOnCreatureEntersLane(side, laneIndex);
        }
        if (!muted) {
            ScriptEvent e;
            e.kind = ScriptEvent::Kind::CreatureEntered;
            e.side = side;
            e.lane = laneIndex;
            e.card = &card;
            fireEvent(e);
        }
    } else if (card.type == CardType::Building) {
        Lane& lane = p.lanes[us(laneIndex)];
        if (lane.building && ScriptAccess::extraBuildingsAllowed(*this, side, laneIndex)) {
            // "You may play additional Buildings in this Lane" (Burly Lumberjack): the Building already there stays; the new one becomes the front one.
            say(p.name + " joga uma construção adicional na faixa " + std::to_string(laneIndex + 1) + ": " + lane.building->displayName() + " continua em jogo.");
            lane.extraBuildings.push_back(std::move(*lane.building));
        } else if (lane.building) {
            say(p.name + " substitui a construção " + lane.building->displayName() + ".");
            const int oldOwner = lane.building->owner >= 0 ? lane.building->owner : side;
            const Card gone = *lane.building;
            players_[us(oldOwner)].discard.push_back(std::move(*lane.building));
            lane.building.reset();
            ScriptAccess::leave(*this, side, laneIndex, gone);   // "If X leaves play, ..." (Haybarn)
        }
        lane.building = card;
        lane.buildingFlooped = false;
        lane.buildingActivations = 0;
        lane.buildingOnceThisTurn = false;
        say(p.name + " constrói " + card.displayName() + " na faixa " + std::to_string(laneIndex + 1) + ".");
        emit(GameEvent::Type::Played, side, laneIndex, 0, card.id);
        if (ScriptAccess::buildingSuppressed(*this, side, laneIndex)) {   // The Dog: a Building without abilities has no enter effect either
            say(card.displayName() + " perdeu todas as habilidades: o efeito de entrar em jogo não acontece.");
        } else {
            runTriggers(TriggerKind::EntersPlay, card, src, first);
            if (!fromHand) runTriggers(TriggerKind::EntersPlayNotFromHand, card, src, first);
            scriptOnEnter(side, laneIndex, true, targets);
        }
    } else if (card.type == CardType::Teamwork) {
        // Doubles Tournament rulebook p.6 (Teamwork Cards): "place it in front of you ... Each player may have 1 Teamwork card in play at a time. A player can
        // replace a Teamwork card by playing a new one and moving the previous card to their discard pile." It occupies no Lane (solicitation p.2).
        if (p.teamwork) {
            say(p.name + " substitui a carta de Trabalho em equipe " + p.teamwork->displayName() + ".");
            const int oldOwner = p.teamwork->owner >= 0 ? p.teamwork->owner : side;
            players_[us(oldOwner)].discard.push_back(std::move(*p.teamwork));
            p.teamwork.reset();
        }
        p.teamwork = card;
        say(p.name + " joga a carta de Trabalho em equipe " + card.displayName() + ".");
        emit(GameEvent::Type::Played, side, -1, 0, card.id);
    } else {
        ++p.spellsPlayedThisTurn;
        say(p.name + " lança " + card.displayName() + ".");
        emit(GameEvent::Type::Played, side, -1, 0, card.id);
        {   // "Whenever X is targeted by a Spell" (Endearing Elephant): the cards in play see the cast before its effects resolve
            ScriptEvent cast;
            cast.kind = ScriptEvent::Kind::SpellCast;
            cast.side = side;
            cast.card = &card;
            cast.targets = &targets;
            fireEvent(cast);
        }
        const SrcScope noCreature(*this, -1, -1);   // a Spell's damage is not a Creature's, even when it resolves inside a Creature's ability
        const SpellScope spellScope(*this, side);
        if (isScriptedCard(card.id)) scriptSpell(card, side, targets);
        else if (card.program) runOps(card.program->spell, Source{side, -1, false}, first);
        else if (card.abilityStatus == AbilityStatus::Unsupported) say("  (o texto desta magia ainda não é executado pelo jogo)");
        players_[us(owner)].discard.push_back(card);
    }
    scriptOnCardPlayed(side, card);
    {
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::CardPlayed;
        e.side = side;
        e.lane = laneIndex;
        e.card = &card;
        e.targets = &targets;
        fireEvent(e);
    }
}

ActionResult Game::drawWithActions(int actionsToSpend) {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Main) return {false, "só dá para comprar na fase principal"};
    if (actionsToSpend < 1 || actionsToSpend > 2) return {false, "gaste 1 ou 2 Ações"};
    if (actionsToSpend > actionsLeft_) return {false, "ações insuficientes"};
    int drawn = 0;
    const int wanted = actionsToSpend * config::kCardsPerActionSpentDrawing;
    for (int n = 0; n < wanted; ++n) {
        if (drawOne(active_)) ++drawn;
    }
    actionsLeft_ -= actionsToSpend;
    say(nameOf(active_) + " gasta " + std::to_string(actionsToSpend) + " Ação(ões) e compra " + std::to_string(drawn) + ".");
    audit(nameOf(active_) + " comprou com ações: " + std::to_string(drawn));
    return {true, "comprou " + std::to_string(drawn)};
}

// ---------------------------------------------------------------- frozen tokens

int Game::thawCost(int playerIndex, int lane) const {
    if (!validSide(playerIndex) || !validLane(lane)) return 1;
    const LanePosition pos = opposingLane(playerIndex, lane);
    if (!alive(pos.side)) return 1;
    const Lane& opposite = players_[us(pos.side)].lanes[us(pos.lane)];
    return 1 + ((opposite.building && opposite.building->id == cp8::CoolConeCafe && !ScriptAccess::buildingSuppressed(*this, pos.side, pos.lane)) ? 1 : 0);
}

ActionResult Game::thaw(int lane, const std::vector<int>& handIndices) {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Main) return {false, "só dá para descongelar na fase principal"};
    if (!validLane(lane)) return {false, "faixa inválida"};
    Player& p = players_[us(active_)];
    if (!p.lanes[us(lane)].frozen) return {false, "esse terreno não está congelado"};
    const int cost = thawCost(active_, lane);
    std::vector<int> idx = handIndices;
    std::sort(idx.begin(), idx.end());
    if (static_cast<int>(idx.size()) != cost || std::adjacent_find(idx.begin(), idx.end()) != idx.end()) {
        return {false, "para descongelar este terreno descarte exatamente " + std::to_string(cost) + " carta(s)"};
    }
    for (const int i : idx) if (i < 0 || i >= static_cast<int>(p.hand.size())) return {false, "essa carta não está na sua mão"};
    for (auto it = idx.rbegin(); it != idx.rend(); ++it) discardFromHand(active_, *it);
    say(p.name + " descongela o terreno da faixa " + std::to_string(lane + 1) + ".");
    thawLandscape(active_, lane);
    settle();
    audit(p.name + " descongelou a faixa " + std::to_string(lane + 1));
    advanceEliminatedTurn();
    return {true, "descongelado"};
}

void Game::freezeLandscape(int side, int lane) {
    if (!validSide(side) || !validLane(lane)) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    if (l.frozen) return;
    l.frozen = true;
    emit(GameEvent::Type::Freeze, side, lane, 0);
    say("O terreno da faixa " + std::to_string(lane + 1) + " de " + nameOf(side) + " foi congelado.");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::LandscapeFrozen;
    e.side = side;
    e.lane = lane;
    fireEvent(e);
}

void Game::thawLandscape(int side, int lane) {
    if (!validSide(side) || !validLane(lane)) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    if (!l.frozen) return;
    l.frozen = false;
    emit(GameEvent::Type::Thaw, side, lane, 0);
    scriptOnFrozenRemoved();
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::LandscapeThawed;
    e.side = side;
    e.lane = lane;
    fireEvent(e);
}

void Game::addAttackTokens(int side, int lane, int n) {
    if (n <= 0 || !validSide(side) || !validLane(lane)) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    if (!l.creature) return;
    l.attackTokens += n;
    emit(GameEvent::Type::Token, side, lane, n);
    say(l.creature->displayName() + " recebe " + std::to_string(n) + " marcador(es) de [ATAQUE].");
}

// ---------------------------------------------------------------- choices

std::optional<PendingDiscard> Game::pendingDiscard() const {
    if (choices_.empty()) return std::nullopt;
    const PendingChoice& c = choices_.front();
    if (c.kind == PendingChoice::Kind::FreezeOwnOrDecline || c.kind == PendingChoice::Kind::RevealTop ||
        c.kind == PendingChoice::Kind::PlayRevealed || c.kind == PendingChoice::Kind::Pick) return std::nullopt;
    return PendingDiscard{c.player, c.count};
}

int Game::eligibleDiscards(const PendingChoice& c) const {
    const auto& hand = players_[us(c.player)].hand;
    if (!c.onlyType) return static_cast<int>(hand.size());
    return static_cast<int>(std::count_if(hand.begin(), hand.end(), [&](const Card& k) { return k.type == *c.onlyType; }));
}

void Game::applyThen(const PendingChoice& c, bool declined) {
    switch (c.then) {
        case PendingChoice::Then::None: break;
        case PendingChoice::Then::DrawIfDiscarded: if (c.discardedAny) drawCards(c.player, 1); break;
        case PendingChoice::Then::DrawAfter: drawCards(c.player, c.amount); break;
        case PendingChoice::Then::BuffSourceIfDeclined:
            if (declined && validSide(c.srcSide) && validLane(c.srcLane)) {
                Lane& l = players_[us(c.srcSide)].lanes[us(c.srcLane)];
                if (l.creature) {
                    l.tempAtk += c.amount;
                    emit(GameEvent::Type::Buff, c.srcSide, c.srcLane, c.amount);
                    say(l.creature->displayName() + " recebe +" + std::to_string(c.amount) + " ATQ neste turno.");
                }
            }
            break;
        case PendingChoice::Then::DrawTwoIfDeclined:
            if (declined && validSide(c.srcSide)) drawCards(c.srcSide, 2);
            break;
        case PendingChoice::Then::DestroySourceIfDeclined:
            if (declined && validSide(c.srcSide) && validLane(c.srcLane) && players_[us(c.srcSide)].lanes[us(c.srcLane)].creature) {
                say(players_[us(c.srcSide)].lanes[us(c.srcLane)].creature->displayName() + " é destruída por falta de descarte.");
                destroyCreature(c.srcSide, c.srcLane);
            }
            break;
    }
}

void Game::pushChoice(PendingChoice c) {
    if (winner_ || draw_ || !alive(c.player)) return;
    const Player& p = players_[us(c.player)];
    switch (c.kind) {
        case PendingChoice::Kind::Discard: {
            const int eligible = eligibleDiscards(c);
            if (eligible == 0) {
                if (c.onlyType) {
                    std::string names;
                    for (const Card& k : p.hand) names += (names.empty() ? "" : ", ") + k.displayName();
                    say(p.name + " revela a mão sem nenhuma " + ptName(*c.onlyType) + (names.empty() ? " (mão vazia)." : ": " + names + "."));
                }
                applyThen(c, false);
                return;
            }
            c.count = std::min(c.count, eligible);
            break;
        }
        case PendingChoice::Kind::DiscardOrDecline:
            if (static_cast<int>(p.hand.size()) < std::max(1, c.count)) {
                applyThen(c, true);
                return;
            }
            break;
        case PendingChoice::Kind::FreezeOwnOrDecline: {
            const bool any = std::any_of(p.lanes.begin(), p.lanes.end(), [](const Lane& l) { return !l.frozen; });
            if (!any) {
                applyThen(c, true);
                return;
            }
            break;
        }
        case PendingChoice::Kind::RevealTop:
        case PendingChoice::Kind::PlayRevealed:
            break;
        case PendingChoice::Kind::Pick:
            if (c.options.empty()) {   // nothing to choose from: the effect goes on as if declined
                if (c.onDecline) {
                    ScriptAccess access(*this);
                    c.onDecline(access);
                }
                return;
            }
            break;
    }
    choices_.push_back(std::move(c));
}

void Game::resolveFront(bool declined) {
    const PendingChoice c = choices_.front();
    choices_.pop_front();
    applyThen(c, declined);
    normalizeFront();
    settle();
    advanceEliminatedTurn();
}

void Game::normalizeFront() {
    while (!choices_.empty() && !winner_ && !draw_) {
        PendingChoice& f = choices_.front();
        const Player& p = players_[us(f.player)];
        bool drop = false, declined = false;
        switch (f.kind) {
            case PendingChoice::Kind::Discard: {
                const int eligible = eligibleDiscards(f);
                if (eligible == 0) drop = true;
                else f.count = std::min(f.count, eligible);
                break;
            }
            case PendingChoice::Kind::DiscardOrDecline:
                if (static_cast<int>(p.hand.size()) < std::max(1, f.count)) drop = declined = true;
                break;
            case PendingChoice::Kind::FreezeOwnOrDecline:
                if (std::none_of(p.lanes.begin(), p.lanes.end(), [](const Lane& l) { return !l.frozen; })) drop = declined = true;
                break;
            case PendingChoice::Kind::RevealTop:
                if (!validSide(f.deckOwner) || players_[us(f.deckOwner)].deck.empty()) drop = declined = true;
                break;
            case PendingChoice::Kind::PlayRevealed:
                if (!revealStillValid(f)) drop = declined = true;
                break;
            case PendingChoice::Kind::Pick:
                break;
        }
        if (!drop) break;
        const PendingChoice c = f;
        choices_.pop_front();
        if (c.kind == PendingChoice::Kind::Discard) say(p.name + " não tem mais cartas para descartar.");
        if (c.kind == PendingChoice::Kind::PlayRevealed) {
            say("A carta revelada já não está no topo do baralho: ela não pode mais ser jogada.");
            emitRevealResolved(c, RevealFate::NoPlacement, -1);
        }
        applyThen(c, declined);
    }
}

ActionResult Game::chooseDiscard(int handIndex) {
    if (!hasPending()) return {false, "não há descarte pendente"};
    if (choices_.front().kind == PendingChoice::Kind::FreezeOwnOrDecline) return {false, "escolha um terreno para congelar ou recuse"};
    if (choices_.front().kind == PendingChoice::Kind::RevealTop) return {false, "revele a carta do topo ou recuse"};
    if (choices_.front().kind == PendingChoice::Kind::PlayRevealed) return {false, "escolha onde jogar a carta revelada ou recuse"};
    if (choices_.front().kind == PendingChoice::Kind::Pick) return {false, "escolha uma das opções"};
    const int who = choices_.front().player;
    Player& p = players_[us(who)];
    if (handIndex < 0 || handIndex >= static_cast<int>(p.hand.size())) return {false, "essa carta não está na sua mão"};
    if (choices_.front().onlyType && p.hand[us(handIndex)].type != *choices_.front().onlyType) {
        return {false, std::string("descarte uma carta do tipo ") + ptName(*choices_.front().onlyType)};
    }
    discardFromHand(who, handIndex);
    PendingChoice& f = choices_.front();
    f.discardedAny = true;
    --f.count;
    audit(p.name + " descartou uma carta");
    if (f.count <= 0 || eligibleDiscards(f) == 0) resolveFront(false);
    return {true, "descartou"};
}

ActionResult Game::declineChoice() {
    if (!hasPending()) return {false, "não há escolha pendente"};
    if (choices_.front().kind == PendingChoice::Kind::Discard) return {false, "este descarte é obrigatório"};
    if (choices_.front().kind == PendingChoice::Kind::PlayRevealed && choices_.front().mandatory) return {false, "esta carta precisa ser jogada (não é opcional)"};
    if (choices_.front().kind == PendingChoice::Kind::Pick) {
        if (!choices_.front().optional) return {false, "esta escolha é obrigatória"};
        const PendingChoice declined = choices_.front();
        choices_.pop_front();
        say(nameOf(declined.player) + " recusa.");
        audit(nameOf(declined.player) + " recusou a escolha");
        if (declined.onDecline) {
            ScriptAccess access(*this);
            declined.onDecline(access);
        }
        normalizeFront();
        settle();
        advanceEliminatedTurn();
        return {true, "recusou"};
    }
    const PendingChoice& front = choices_.front();
    if (front.kind == PendingChoice::Kind::PlayRevealed) {
        say(nameOf(front.player) + " recusa jogar " + (front.revealed ? front.revealed->displayName() : std::string("a carta revelada")) +
            ": ela fica no topo do baralho de " + nameOf(front.deckOwner) + ".");
        emitRevealResolved(front, RevealFate::Declined, -1);
    } else {
        say(nameOf(front.player) + " recusa.");
    }
    audit(nameOf(front.player) + " recusou a escolha");
    resolveFront(true);
    return {true, "recusou"};
}

ActionResult Game::pick(int optionIndex) {
    if (!hasPending() || choices_.front().kind != PendingChoice::Kind::Pick) return {false, "não há escolha para fazer agora"};
    if (optionIndex < 0 || optionIndex >= static_cast<int>(choices_.front().options.size())) return {false, "opção inválida"};
    const PendingChoice done = choices_.front();
    choices_.pop_front();
    audit(nameOf(done.player) + " escolheu: " + done.options[us(optionIndex)].label);
    if (done.onPick) {
        ScriptAccess access(*this);
        done.onPick(access, optionIndex);
    }
    normalizeFront();
    settle();
    advanceEliminatedTurn();
    return {true, "escolheu"};
}

ActionResult Game::chooseLandscape(int lane) {
    if (!hasPending() || choices_.front().kind != PendingChoice::Kind::FreezeOwnOrDecline) return {false, "não há terreno para escolher agora"};
    const int who = choices_.front().player;
    if (!validLane(lane)) return {false, "faixa inválida"};
    if (players_[us(who)].lanes[us(lane)].frozen) return {false, "esse terreno já está congelado"};
    freezeLandscape(who, lane);
    audit(nameOf(who) + " congelou a própria faixa " + std::to_string(lane + 1));
    resolveFront(false);
    return {true, "congelado"};
}

// ---------------------------------------------------------------- abilities

std::vector<TargetSpec> Game::activatedSpecsOf(const Card& card) const {
    if (isScriptedCard(card.id)) return scriptActivatedSpecs(card);
    std::vector<TargetSpec> out;
    if (!card.program || !card.program->activated) return out;
    for (const Op& op : card.program->activated->ops) {
        if (op.target == TargetKind::None) continue;
        out.push_back(TargetSpec{op.target, op.filterType, promptForOp(op)});
        break;
    }
    return out;
}

ActionResult Game::canActivate(int lane, bool building) const {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Main) return {false, "habilidades só podem ser usadas na fase principal"};
    if (!validLane(lane)) return {false, "faixa inválida"};
    const Lane& l = players_[us(active_)].lanes[us(lane)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return {false, "não há carta nessa posição"};
    if (!building) {
        if (const auto why = ScriptAccess::actionBlocked(*this, active_, lane, false)) return {false, *why};   // "cannot use abilities"
    } else if (ScriptAccess::buildingSuppressed(*this, active_, lane)) {
        return {false, slot->displayName() + " perdeu todas as habilidades"};   // The Dog
    }
    const Card view = building ? *slot : abilityCardOf(active_, lane);   // a Creature may have lost its abilities, or borrowed a Floop ability (Schoolhouse)
    const std::optional<ScriptActivation> sa = isScriptedCard(view.id) ? scriptedActivation(view.id) : std::nullopt;
    if (!sa && (!view.program || !view.program->activated)) return {false, "esta carta não tem habilidade ativável"};
    const bool floop = sa ? sa->floop : view.program->activated->floop;
    const int cost = sa ? sa->actionCost : view.program->activated->actionCost;
    if (sa) {
        if (const auto reason = ScriptAccess::activationCheck(*this, active_, lane, building)) return {false, *reason};
    }
    if (floop) {
        if (skipFight_) return {false, "Floop indisponível neste turno de abertura"};
        if (building ? l.buildingFlooped : l.exhausted) return {false, "só cartas prontas podem usar Floop"};
    }
    if (sa && sa->discardCost > 0 && static_cast<int>(players_[us(active_)].hand.size()) < sa->discardCost) {
        return {false, "esta habilidade custa descartar " + std::to_string(sa->discardCost) + " carta(s) da mão"};
    }
    if (sa && sa->limit > 0 && (building ? l.buildingActivations : l.activations) >= sa->limit) {
        return {false, "esta habilidade já foi usada o máximo de vezes neste turno (" + std::to_string(sa->limit) + ")"};
    }
    if (cost > actionsLeft_) return {false, "ações insuficientes para esta habilidade"};
    const OriginScope origin(*this, building ? TargetOrigin::Building : TargetOrigin::Creature);
    for (const TargetSpec& spec : activatedSpecsOf(view)) {
        if (enumerateTargets(spec.kind, spec.filter, active_).empty()) return {false, "não existe alvo válido para esta habilidade"};
    }
    return {true, "ok"};
}

// The card whose activated ability the Creature in (side, lane) has right now (see Game.hpp). Lane::tags["_lost"] == the turn number: all printed abilities
// are gone; Lane::tags["_donor"] is the id of the card whose Floop ability it borrowed (a compiled one comes with the Creature as Card::borrowedProgram).
Card Game::abilityCardOf(int side, int lane) const {
    const Lane& l = players_[us(side)].lanes[us(lane)];
    Card card = *l.creature;
    if (!ScriptAccess::abilitiesLost(*this, side, lane)) return card;
    const auto donor = l.tags.find("_donor");
    card.id = donor != l.tags.end() && donor->second > 0 ? donor->second : -1;
    card.program = card.borrowedProgram;
    return card;
}

std::vector<TargetSpec> Game::activateSpecs(int lane, bool building) const {
    if (!started_ || !validLane(lane)) return {};
    const Lane& l = players_[us(active_)].lanes[us(lane)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return {};
    return activatedSpecsOf(building ? *slot : abilityCardOf(active_, lane));
}

std::vector<Target> Game::legalActivateTargetsFor(int lane, bool building, int specIndex) const {
    const auto specs = activateSpecs(lane, building);
    if (specIndex < 0 || specIndex >= static_cast<int>(specs.size())) return {};
    const OriginScope origin(*this, building ? TargetOrigin::Building : TargetOrigin::Creature);
    return enumerateTargets(specs[us(specIndex)].kind, specs[us(specIndex)].filter, active_);
}

TargetKind Game::activateTargetNeeded(int lane, bool building) const {
    const auto specs = activateSpecs(lane, building);
    return specs.empty() ? TargetKind::None : specs.front().kind;
}

std::vector<Target> Game::legalActivateTargets(int lane, bool building) const { return legalActivateTargetsFor(lane, building, 0); }

ActionResult Game::activate(int lane, bool building, std::optional<Target> target) {
    std::vector<Target> targets;
    if (target) targets.push_back(*target);
    return activateWithTargets(lane, building, targets);
}

ActionResult Game::activateWithTargets(int laneIndex, bool building, const std::vector<Target>& targets) {
    const ActionResult check = canActivate(laneIndex, building);
    if (!check.ok) return check;
    Player& p = players_[us(active_)];
    Lane& lane = p.lanes[us(laneIndex)];
    const Card card = building ? *lane.building : abilityCardOf(active_, laneIndex);   // Schoolhouse: the borrowed Floop ability, if it lost its own
    const auto specs = activatedSpecsOf(card);
    const OriginScope origin(*this, building ? TargetOrigin::Building : TargetOrigin::Creature);
    const ActionResult t = checkTargets(specs, targets, active_, true);
    if (!t.ok) return t;

    const std::optional<ScriptActivation> sa = isScriptedCard(card.id) ? scriptedActivation(card.id) : std::nullopt;
    const bool scripted = sa.has_value();
    if (card.id == cp3::TravelinSkeleton && !targets.empty() && targets.front().lane == laneIndex) return {false, "escolha outra criatura sua"};
    const bool floop = scripted ? sa->floop : card.program->activated->floop;
    const int cost = scripted ? sa->actionCost : card.program->activated->actionCost;
    actionsLeft_ -= cost;
    if (floop) {
        if (building) {
            lane.buildingFlooped = true;
        } else {
            lane.exhausted = true;
            lane.flooped = true;
        }
    } else if (building) {
        ++lane.buildingActivations;
    } else {
        ++lane.activations;
    }
    say(p.name + " usa a habilidade de " + card.displayName() + ".");
    emit(GameEvent::Type::Floop, active_, laneIndex, 0);
    if (scripted) {
        scriptActivate(active_, laneIndex, building, targets);
        if (sa->discardCost > 0) {
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = active_;
            c.count = sa->discardCost;
            c.prompt = "Custo da habilidade de " + card.displayName() + ": descarte " + std::to_string(sa->discardCost) + " carta(s)";
            pushChoice(c);
        }
        settle();
    } else {
        runOps(card.program->activated->ops, Source{active_, laneIndex, building}, targets.empty() ? std::nullopt : std::optional<Target>(targets.front()));
    }
    audit(p.name + " ativou " + card.name);
    advanceEliminatedTurn();
    return {true, "habilidade usada"};
}

// ----- Hero -----

ActionResult Game::canUseHero() const {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Main) return {false, "o Herói só pode ser usado na fase principal"};
    const Player& p = players_[us(active_)];
    if (!p.hero) return {false, "você não tem Herói"};
    if (p.heroUsedThisTurn && !ScriptAccess::heroRepeatable(*this, active_)) return {false, "o Herói já foi usado neste turno"};
    if (const auto scripted = ScriptAccess::heroCanUse(*this, active_)) return *scripted;
    if (p.hero->id == cp8::HeroPrismo) {
        if (distinctPlayedTypes(active_) < 2) return {false, "o Prismo exige ter jogado neste turno 2 cartas de tipos de Terreno diferentes"};
        if (enumerateTargets(TargetKind::FriendlyCreature, std::nullopt, active_).empty()) return {false, "você não tem criatura para receber o marcador"};
        return {true, "ok"};
    }
    if (p.hero->id == cp3::HeroPrincessBubblegum) {
        if (enumerateTargets(TargetKind::FriendlyCreature, std::nullopt, active_).empty()) return {false, "você não tem criatura para receber o dano"};
        return {true, "ok"};
    }
    if (p.hero->id == cp3::HeroLumpySpacePrincess) return {false, "a Princesa Caroço é automática: compra 1 carta na primeira vez que você substitui uma criatura no turno"};
    if (p.hero->id == cp8::HeroLich) {
        for (int side = 0; side < playerCount(); ++side) {
            if (alive(side) && opponents(active_, side) && p.hand.size() > player(side).hand.size()) return {true, "ok"};
        }
        return {false, "o Lich exige ter mais cartas na mão que o oponente"};
    }
    return {false, "a habilidade deste Herói ainda não foi implementada"};
}

std::vector<TargetSpec> Game::heroSpecs() const {
    if (!started_) return {};
    if (const auto scripted = ScriptAccess::heroSpecs(*this, active_)) return *scripted;
    const Player& p = players_[us(active_)];
    if (p.hero && p.hero->id == cp8::HeroPrismo) {
        return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Escolha uma criatura sua para receber o marcador de [ATAQUE]"}};
    }
    if (p.hero && p.hero->id == cp3::HeroPrincessBubblegum) {
        return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Princesa Jujuba: escolha uma criatura sua (1 de dano, +1 ATQ neste turno)"}};
    }
    if (p.hero && p.hero->id == cp8::HeroLich && format() != MatchFormat::Duel) {
        return {TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Escolha um oponente com menos cartas na mão"}};
    }
    return {};
}

std::vector<Target> Game::legalHeroTargets(int specIndex) const {
    const auto specs = heroSpecs();
    if (specIndex < 0 || specIndex >= static_cast<int>(specs.size())) return {};
    auto targets = enumerateTargets(specs[us(specIndex)].kind, specs[us(specIndex)].filter, active_);
    if (specs[us(specIndex)].kind == TargetKind::OpposingPlayer) {
        std::erase_if(targets, [this](const Target& t) { return player(active_).hand.size() <= player(t.side).hand.size(); });
    }
    return targets;
}

ActionResult Game::useHero(const std::vector<Target>& targets) {
    const ActionResult can = canUseHero();
    if (!can.ok) return can;
    const ActionResult t = checkTargets(heroSpecs(), targets, active_, true);
    if (!t.ok) return t;
    if (ScriptAccess::heroUse(*this, active_, targets)) {
        Player& hp = players_[us(active_)];
        if (!ScriptAccess::heroRepeatable(*this, active_)) hp.heroUsedThisTurn = true;
        say(hp.name + " usa o Herói " + hp.hero->displayName() + ".");
        emit(GameEvent::Type::Hero, active_, -1, 0);
        settle();
        audit(hp.name + " usou o Herói");
        advanceEliminatedTurn();
        return {true, "Herói usado"};
    }
    Player& p = players_[us(active_)];
    // Targets are only meaningful (and only validated above) when the Hero asks for them: the duel Lich picks nobody, so a
    // stray target from a client must be ignored instead of indexing a seat that does not exist.
    const bool takesTarget = !heroSpecs().empty();
    const Target* chosen = takesTarget && !targets.empty() ? &targets.front() : nullptr;
    if (p.hero->id == cp8::HeroLich && chosen && p.hand.size() <= player(chosen->side).hand.size()) {
        return {false, "escolha um oponente com menos cartas na mão"};
    }
    p.heroUsedThisTurn = true;
    say(p.name + " usa o Herói " + p.hero->displayName() + ".");
    emit(GameEvent::Type::Hero, active_, -1, 0);
    if (p.hero->id == cp8::HeroPrismo) {
        addAttackTokens(targets.front().side, targets.front().lane, 1);
    } else if (p.hero->id == cp8::HeroLich) {
        damagePlayer(chosen ? chosen->side : opponentOf(active_), 1);
        healPlayer(active_, 1);
    } else if (p.hero->id == cp3::HeroPrincessBubblegum) {
        Lane& l = p.lanes[us(targets.front().lane)];
        l.tempAtk += 1;
        emit(GameEvent::Type::Buff, active_, targets.front().lane, 1);
        damageCreature(active_, targets.front().lane, 1);
    }
    settle();
    audit(p.name + " usou o Herói");
    advanceEliminatedTurn();
    return {true, "Herói usado"};
}

// ---------------------------------------------------------------- generic effects

void Game::runTriggers(TriggerKind kind, const Card& card, const Source& src, const std::optional<Target>& target) {
    if (!card.program) return;
    if (card.type == CardType::Creature && !src.building && ScriptAccess::abilitiesLost(*this, src.side, src.lane)) return;   // Schoolhouse
    const auto program = card.program;
    SrcScope scope(*this, card.type == CardType::Creature ? src.side : -1, card.type == CardType::Creature ? src.lane : -1);   // a Creature's own text
    for (const Trigger& tr : program->triggers) {
        if (tr.kind == kind) runOps(tr.ops, src, target);
    }
}

void Game::runOps(const std::vector<Op>& ops, const Source& src, const std::optional<Target>& target) {
    const int actor = src.side;
    const int other = opponentOf(actor, src.lane);
    for (const Op& op : ops) {
        Player& me = players_[us(actor)];
        auto targetCreature = [&]() -> bool {
            return target && !target->isPlayer && !target->isLandscape && validSide(target->side) && validLane(target->lane) &&
                   players_[us(target->side)].lanes[us(target->lane)].creature.has_value();
        };

        switch (op.kind) {
            case OpKind::Draw: drawCards(actor, op.n); break;
            case OpKind::DrawPerEmptyLane: {
                int n = 0;
                for (const Lane& l : me.lanes) if (!l.creature) ++n;
                drawCards(actor, n);
                break;
            }
            case OpKind::DrawPerBuilding: {
                int n = 0;
                n = buildingCount(actor);   // every Building you control, the additional ones of a Lane too (Burly Lumberjack)
                drawCards(actor, n);
                break;
            }
            case OpKind::DrawPerFloopedCreature: {
                int n = 0;
                for (const Lane& l : me.lanes) if (l.creature && l.flooped) ++n;
                drawCards(actor, n);
                break;
            }
            case OpKind::EachPlayerDraws:
                for (int seat = 0; seat < playerCount(); ++seat) if (alive(seat)) drawCards(seat, op.n);
                break;
            case OpKind::TargetPlayerDraws:
                if (target && target->isPlayer && validSide(target->side)) drawCards(target->side, op.n);
                break;
            case OpKind::DrawThenDiscard: {
                drawCards(actor, op.n);
                PendingChoice c;
                c.kind = PendingChoice::Kind::Discard;
                c.player = actor;
                c.count = op.m;
                c.prompt = "Descarte " + std::to_string(op.m) + " carta(s)";
                pushChoice(c);
                break;
            }
            case OpKind::DamageCreature:
                if (targetCreature()) damageCreature(target->side, target->lane, op.n, actor);
                break;
            case OpKind::DamageCreatureOrPlayer:
                if (target && target->isPlayer && validSide(target->side)) damagePlayer(target->side, op.n, actor);
                else if (targetCreature()) damageCreature(target->side, target->lane, op.n, actor);
                break;
            case OpKind::DamageEachOpposing:
                for (int seat = 0; seat < playerCount(); ++seat) {
                    if (!alive(seat) || !opponents(actor, seat)) continue;
                    for (int i = 0; i < config::kLaneCount; ++i) damageCreature(seat, i, op.n, actor);
                }
                break;
            case OpKind::DamageOpponent: damagePlayer(target && target->isPlayer ? target->side : other, op.n, actor); break;
            case OpKind::HealTargetCreature:
                if (targetCreature()) healCreature(target->side, target->lane, op.n);
                break;
            case OpKind::HealEachOwnCreature:
                for (int i = 0; i < config::kLaneCount; ++i) {
                    if (me.lanes[us(i)].creature) healCreature(actor, i, op.n);
                }
                break;
            case OpKind::HealSelfCreature:
                if (!src.building && validLane(src.lane) && me.lanes[us(src.lane)].creature) healCreature(actor, src.lane, op.n);
                break;
            case OpKind::HealSelfPlayer: healPlayer(actor, op.n); break;
            case OpKind::HealEachPlayer:
                for (int seat = 0; seat < playerCount(); ++seat) if (alive(seat)) healPlayer(seat, op.n);
                break;
            case OpKind::HealTargetPlayer:
                if (target && target->isPlayer && validSide(target->side)) healPlayer(target->side, op.n);
                break;
            case OpKind::DestroyCreature:
                if (targetCreature()) destroyCreature(target->side, target->lane);
                break;
            case OpKind::DestroyAllAtkAtLeast: {
                std::vector<std::pair<int, int>> doomed;
                for (int s = 0; s < playerCount(); ++s) {
                    if (!alive(s)) continue;
                    for (int i = 0; i < config::kLaneCount; ++i) {
                        if (players_[us(s)].lanes[us(i)].creature && effectiveAttack(s, i) >= op.n) doomed.push_back({s, i});
                    }
                }
                for (const auto& d : doomed) destroyCreature(d.first, d.second);
                break;
            }
            case OpKind::ReadyAllOwn:
                for (Lane& l : me.lanes) {
                    if (l.creature) {
                        l.exhausted = false;
                        l.flooped = false;
                    }
                }
                say(me.name + " deixa todas as suas criaturas prontas.");
                break;
            case OpKind::BuffAllOwnAtk:
                for (int i = 0; i < config::kLaneCount; ++i) {
                    Lane& l = me.lanes[us(i)];
                    if (l.creature) { l.tempAtk += op.n; emit(GameEvent::Type::Buff, actor, i, op.n); }
                }
                say("Suas criaturas ganham +" + std::to_string(op.n) + " ATQ neste turno.");
                break;
            case OpKind::BuffTargetAtk:
                if (targetCreature()) {
                    Lane& l = players_[us(target->side)].lanes[us(target->lane)];
                    l.tempAtk += op.n;
                    emit(GameEvent::Type::Buff, target->side, target->lane, op.n);
                    say(l.creature->displayName() + " recebe " + (op.n >= 0 ? "+" : "") + std::to_string(op.n) + " ATQ neste turno.");
                }
                break;
            case OpKind::BuffAdjacentAtk:
                for (const int d : {-1, 1}) {
                    const int i = src.lane + d;
                    if (!validLane(i)) continue;
                    Lane& l = me.lanes[us(i)];
                    if (l.creature) { l.tempAtk += op.n; emit(GameEvent::Type::Buff, actor, i, op.n); }
                }
                break;
            case OpKind::DebuffOpposingAtk:
                for (int seat = 0; seat < playerCount(); ++seat) {
                    if (!alive(seat) || !opponents(actor, seat)) continue;
                    for (int i = 0; i < config::kLaneCount; ++i) {
                        Lane& l = players_[us(seat)].lanes[us(i)];
                        if (l.creature) { l.tempAtk -= op.n; emit(GameEvent::Type::Buff, seat, i, -op.n); }
                    }
                }
                break;
            case OpKind::BuffAllAtk:
                for (int s = 0; s < playerCount(); ++s) {
                    if (!alive(s)) continue;
                    for (int i = 0; i < config::kLaneCount; ++i) {
                        Lane& l = players_[us(s)].lanes[us(i)];
                        if (l.creature) { l.tempAtk += op.n; emit(GameEvent::Type::Buff, s, i, op.n); }
                    }
                }
                break;
            case OpKind::GainActions:
                if (actor == active_) {
                    actionsLeft_ += op.n;
                    say(me.name + " ganha " + std::to_string(op.n) + " Ação(ões).");
                }
                break;
            case OpKind::LoseHp: damagePlayer(actor, op.n, actor); break;
            case OpKind::ReturnOwnToHand:
                if (targetCreature()) returnToHand(target->side, target->lane);
                break;
            case OpKind::HealSelfPlayerPerDiscardGroup:
                healPlayer(actor, op.n * (static_cast<int>(me.discard.size()) / std::max(1, op.m)));
                break;
            case OpKind::DamageCreaturePerOwnLandscape:
                if (targetCreature() && op.countLandscape) damageCreature(target->side, target->lane, op.n * countOwnLandscapes(actor, *op.countLandscape), actor);
                break;
            case OpKind::DamageCreaturePerDiscardGroup:
                if (targetCreature()) damageCreature(target->side, target->lane, op.n * (static_cast<int>(me.discard.size()) / std::max(1, op.m)), actor);
                break;
            case OpKind::DamageOpponentPerHandCard:
                damagePlayer(other, op.n * static_cast<int>(player(other).hand.size()), actor);
                break;
        }
    }
    settle();
}

// ---------------------------------------------------------------- damage and board changes

void Game::damageCreature(int side, int lane, int amount, int actor) {
    if (amount <= 0 || !alive(side) || !validLane(lane)) return;
    if (!players_[us(side)].lanes[us(lane)].creature) return;
    amount = ScriptAccess::damageModifier(*this, side, lane, amount);   // prevention and reduction written on cards in play
    if (amount <= 0) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    l.damage += amount;
    emit(GameEvent::Type::Damage, side, lane, amount);
    say(l.creature->displayName() + " recebe " + std::to_string(amount) + " de dano.");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::CreatureDamaged;
    e.side = side;
    e.lane = lane;
    e.amount = amount;
    e.actor = actor;
    e.other = srcSide_;       // the Creature whose text is dealing it (the Rock Crabs); -1 when it is not a Creature's
    e.otherLane = srcLane_;
    e.card = &*l.creature;
    fireEvent(e);
}

void Game::healCreature(int side, int lane, int amount) {
    if (amount <= 0 || !alive(side) || !validLane(lane)) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    if (!l.creature || l.damage == 0) return;
    const int healed = std::min(l.damage, amount);
    l.damage -= healed;
    emit(GameEvent::Type::Heal, side, lane, healed);
    say(l.creature->displayName() + " cura " + std::to_string(healed) + " de dano.");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::CreatureHealed;
    e.side = side;
    e.lane = lane;
    e.amount = healed;
    fireEvent(e);
}

void Game::damagePlayer(int side, int amount, int actor) {
    if (amount <= 0 || !alive(side)) return;
    Player& p = players_[us(side)];
    p.hp -= amount;
    if (format() == MatchFormat::Doubles) players_[us((side + 2) % 4)].hp = p.hp;
    emit(GameEvent::Type::PlayerDamage, side, -1, amount);
    say(p.name + " perde " + std::to_string(amount) + " PV (restam " + std::to_string(std::max(0, p.hp)) + ").");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::PlayerDamaged;
    e.side = side;
    e.amount = amount;
    e.actor = actor;
    e.other = srcSide_;       // the Creature whose attack or text is dealing it (Camaraderie, Doubles Jake); -1 when it is not a Creature's
    e.otherLane = srcLane_;
    fireEvent(e);
}

void Game::healPlayer(int side, int amount) {
    if (amount <= 0 || !alive(side)) return;
    Player& p = players_[us(side)];
    const int healed = std::min(amount, maxHp() - p.hp);
    if (healed <= 0) return;
    p.hp += healed;
    if (format() == MatchFormat::Doubles) players_[us((side + 2) % 4)].hp = p.hp;
    emit(GameEvent::Type::PlayerHeal, side, -1, healed);
    say(p.name + " recupera " + std::to_string(healed) + " PV.");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::PlayerHealed;
    e.side = side;
    e.amount = healed;
    fireEvent(e);
}

void Game::destroyCreature(int side, int lane) { removeCreature(side, lane, LeaveReason::Destroyed); }
void Game::returnToHand(int side, int lane) { removeCreature(side, lane, LeaveReason::ReturnedToHand); }

void Game::removeCreature(int side, int lane, LeaveReason reason) {
    Player& p = players_[us(side)];
    Lane& l = p.lanes[us(lane)];
    if (!l.creature) return;
    if (reason != LeaveReason::Replaced && reason != LeaveReason::Gobbled && ScriptAccess::replacesLeaving(*this, side, lane)) return;   // Bale Out: it stays
    Card card = std::move(*l.creature);
    leaveReason_ = static_cast<int>(reason);
    leaveReady_ = !l.exhausted;   // "leaves play while ready": onLeave scripts read it (the state below is reset first)
    const int burnTokens = l.tags.count("burn") ? l.tags["burn"] : 0;   // for the CreatureLeft event: "when a burning Creature leaves play"
    const int attackTokens = l.attackTokens;
    if (reason == LeaveReason::Gobbled) {   // Gobble: everything the Creature had goes to its replacement (putIntoPlay), the card itself goes under it
        gobbled_.card = card;
        gobbled_.damage = l.damage;
        gobbled_.attackTokens = l.attackTokens;
        gobbled_.tags = l.tags;
        gobbled_.under = std::move(l.under);
        l.under.clear();
    }
    l.creature.reset();
    l.damage = 0;
    l.exhausted = false;
    l.flooped = false;
    l.tempAtk = 0;
    l.attackTokens = 0;
    l.onceThisTurn = false;
    l.activations = 0;
    leftTags_ = std::move(l.tags);   // `onLeave` scripts read them through ScriptAccess::leavingTags()
    l.tags.clear();
    for (Card& beneath : l.under) {   // cards underneath the Creature (Carmel Camel) are discarded when it leaves play
        const int beneathOwner = beneath.owner >= 0 ? beneath.owner : side;
        say(beneath.displayName() + " vai para o descarte de " + nameOf(beneathOwner) + ".");
        players_[us(beneathOwner)].discard.push_back(std::move(beneath));
    }
    l.under.clear();
    const int owner = card.owner >= 0 ? card.owner : side;
    if (reason == LeaveReason::ReturnedToHand) {
        say(card.displayName() + " volta para a mão de " + nameOf(owner) + ".");
        players_[us(owner)].hand.push_back(card);
    } else if (reason == LeaveReason::Gobbled) {
        say(card.displayName() + " fica embaixo da criatura que a substituiu.");
    } else {
        if (reason == LeaveReason::Destroyed) {
            say(card.displayName() + " foi destruída.");
            emit(GameEvent::Type::Destroy, side, lane, 0);
        }
        players_[us(owner)].discard.push_back(card);
    }
    const bool muted = ScriptAccess::mutesEnterLeave(*this, side, lane);   // Palace of Bone: no leaving play effects for a Creature in the muted Lane
    if (!muted) scriptOnLeave(side, lane, card);
    if (reason == LeaveReason::Destroyed) scriptPhoenixRevive(side, lane, card);
    if (muted) return;
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::CreatureLeft;
    e.side = side;
    e.lane = lane;
    e.amount = reason == LeaveReason::Destroyed ? 0 : reason == LeaveReason::ReturnedToHand ? 2 : 1;   // Replaced and Gobbled both report 1
    e.card = &card;
    e.burnTokens = burnTokens;
    e.attackTokens = attackTokens;
    fireEvent(e);
    if (reason == LeaveReason::Destroyed) {
        e.kind = ScriptEvent::Kind::CreatureDestroyed;
        fireEvent(e);
    }
}

void Game::moveCreature(int side, int from, int to) {
    if (!validLane(from) || !validLane(to) || from == to) return;
    Player& p = players_[us(side)];
    Lane& a = p.lanes[us(from)];
    Lane& b = p.lanes[us(to)];
    if (!a.creature || b.creature) return;
    b.creature = std::move(a.creature);
    b.damage = a.damage;
    b.exhausted = a.exhausted;
    b.flooped = a.flooped;
    b.tempAtk = a.tempAtk;
    b.attackTokens = a.attackTokens;
    b.onceThisTurn = a.onceThisTurn;
    b.activations = a.activations;
    b.tags = std::move(a.tags);
    b.under = std::move(a.under);
    a.under.clear();
    a.tags.clear();
    a.activations = 0;
    a.creature.reset();
    a.damage = 0;
    a.exhausted = false;
    a.flooped = false;
    a.tempAtk = 0;
    a.attackTokens = 0;
    a.onceThisTurn = false;
    b.tags["_moved"] = turn_;   // "changed Lanes this turn" (Punk Cat, Woad Blood): the turn number it happened in
    say(b.creature->displayName() + " muda da faixa " + std::to_string(from + 1) + " para a faixa " + std::to_string(to + 1) + ".");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::LaneChanged;
    e.side = side;
    e.lane = from;
    e.otherLane = to;
    e.card = &*b.creature;
    fireEvent(e);
}

// Control follows the Landscape: the Creature (with its damage, tokens, tags and the cards under it) goes to an empty Lane of another player.
void Game::moveCreatureTo(int fromSide, int from, int toSide, int to) {
    if (fromSide == toSide) {
        moveCreature(fromSide, from, to);
        return;
    }
    if (!validSide(fromSide) || !validSide(toSide) || !validLane(from) || !validLane(to)) return;
    Lane& a = players_[us(fromSide)].lanes[us(from)];
    Lane& b = players_[us(toSide)].lanes[us(to)];
    if (!a.creature || b.creature) return;
    b.creature = std::move(a.creature);
    b.damage = a.damage;
    b.exhausted = a.exhausted;
    b.flooped = a.flooped;
    b.tempAtk = a.tempAtk;
    b.attackTokens = a.attackTokens;
    b.onceThisTurn = a.onceThisTurn;
    b.activations = a.activations;
    b.tags = std::move(a.tags);
    b.under = std::move(a.under);
    a.under.clear();
    a.tags.clear();
    a.activations = 0;
    a.creature.reset();
    a.damage = 0;
    a.exhausted = false;
    a.flooped = false;
    a.tempAtk = 0;
    a.attackTokens = 0;
    a.onceThisTurn = false;
    b.tags["_moved"] = turn_;   // "changed Lanes this turn" (Punk Cat, Woad Blood)
    say(b.creature->displayName() + " passa para a faixa " + std::to_string(to + 1) + " de " + nameOf(toSide) + ".");
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::LaneChanged;
    e.side = fromSide;
    e.lane = from;
    e.other = toSide;
    e.otherLane = to;
    e.card = &*b.creature;
    fireEvent(e);
}

void Game::swapCreatures(int side, int a, int b) {
    if (!validLane(a) || !validLane(b) || a == b) return;
    Lane& x = players_[us(side)].lanes[us(a)];
    Lane& y = players_[us(side)].lanes[us(b)];
    std::swap(x.creature, y.creature);
    std::swap(x.damage, y.damage);
    std::swap(x.exhausted, y.exhausted);
    std::swap(x.flooped, y.flooped);
    std::swap(x.tempAtk, y.tempAtk);
    std::swap(x.attackTokens, y.attackTokens);
    std::swap(x.onceThisTurn, y.onceThisTurn);
    std::swap(x.activations, y.activations);
    std::swap(x.tags, y.tags);
    std::swap(x.under, y.under);
    say("As criaturas das faixas " + std::to_string(a + 1) + " e " + std::to_string(b + 1) + " trocam de lugar.");
    // Both Creatures changed Lanes: remember it for the turn and tell the cards in play (Woadic Marauder).
    for (Lane* arrived : {&x, &y}) {
        if (!arrived->creature) continue;
        arrived->tags["_moved"] = turn_;
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::LaneChanged;
        e.side = side;
        e.lane = arrived == &x ? b : a;
        e.otherLane = arrived == &x ? a : b;
        e.card = &*arrived->creature;
        fireEvent(e);
    }
}

void Game::destroyBuilding(int side, int lane, int slot) {
    if (!validSide(side) || !validLane(lane)) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    if (!l.building) return;
    if (slot > 0) {   // one of the additional Buildings of the Lane (Burly Lumberjack)
        if (slot > static_cast<int>(l.extraBuildings.size())) return;
        Card extra = std::move(l.extraBuildings[us(slot - 1)]);
        l.extraBuildings.erase(l.extraBuildings.begin() + (slot - 1));
        say(extra.displayName() + " foi destruída.");
        emit(GameEvent::Type::Destroy, side, lane, 1);
        const Card gone = extra;
        players_[us(extra.owner >= 0 ? extra.owner : side)].discard.push_back(std::move(extra));
        ScriptAccess::leave(*this, side, lane, gone);   // an additional Building leaving play also says so (Haybarn), like the front one
        return;
    }
    const int owner = l.building->owner >= 0 ? l.building->owner : side;
    say(l.building->displayName() + " foi destruída.");
    emit(GameEvent::Type::Destroy, side, lane, 1);
    const Card gone = *l.building;
    players_[us(owner)].discard.push_back(std::move(*l.building));
    l.building.reset();
    l.buildingFlooped = false;
    l.buildingActivations = 0;
    if (!l.extraBuildings.empty()) {   // the most recent additional Building takes the front place
        l.building = std::move(l.extraBuildings.back());
        l.extraBuildings.pop_back();
    }
    ScriptAccess::leave(*this, side, lane, gone);   // "If X leaves play, ..." (Haybarn)
}

void Game::discardFromHand(int player, int handIndex) {
    Player& p = players_[us(player)];
    if (handIndex < 0 || handIndex >= static_cast<int>(p.hand.size())) return;
    Card c = p.hand[us(handIndex)];
    p.hand.erase(p.hand.begin() + handIndex);
    say(p.name + " descarta " + c.displayName() + ".");
    const int owner = c.owner >= 0 ? c.owner : player;
    players_[us(owner)].discard.push_back(c);
    scriptOnDiscardFromHand(player);
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::CardDiscarded;
    e.side = player;
    e.card = &c;
    fireEvent(e);
    ScriptAccess::discarded(*this, player, c);   // "When you discard SELF" (the card's own script)
}

void Game::settle() {
    if (winner_ || draw_) return;
    for (Player& pl : players_) {   // additional Buildings never stand alone: when the front one left play by another path, the last one takes its place
        for (Lane& l : pl.lanes) {
            if (!l.building && !l.extraBuildings.empty()) {
                l.building = std::move(l.extraBuildings.back());
                l.extraBuildings.pop_back();
            }
        }
    }
    for (int guard = 0; guard < 64; ++guard) {
        bool changed = false;
        for (int s = 0; s < playerCount(); ++s) {
            if (!alive(s)) continue;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = players_[us(s)].lanes[us(i)];
                if (l.creature && l.damage >= effectiveDefense(s, i)) {
                    destroyCreature(s, i);
                    changed = true;
                }
            }
        }
        if (!changed) break;
    }
    updateEliminations();
}

void Game::updateEliminations() {
    int survivors = 0, last = -1;
    for (int side = 0; side < playerCount(); ++side) {
        Player& p = players_[us(side)];
        if (p.hp <= 0 && !p.eliminated) {
            p.hp = 0;
            p.eliminated = true;
            if (format() != MatchFormat::Doubles) say(p.name + " foi eliminado.");
        }
        if (!p.eliminated && (format() != MatchFormat::Doubles || side < 2)) {
            ++survivors;
            last = side;
        }
    }
    std::erase_if(choices_, [this](const PendingChoice& choice) { return !alive(choice.player); });
    if (survivors == 0) {
        draw_ = true;
        phase_ = Phase::Over;
        choices_.clear();
        say("Todos chegaram a 0 PV: empate!");
    } else if (survivors == 1) {
        winner_ = last;
        phase_ = Phase::Over;
        choices_.clear();
        const std::string winnerName = format() == MatchFormat::Doubles ? nameOf(last) + " e " + nameOf(last + 2) : nameOf(last);
        say(winnerName + (format() == MatchFormat::Doubles ? " venceram a partida!" : " venceu a partida!"));
    }
}

void Game::advanceEliminatedTurn() {
    if (!started_ || phase_ == Phase::Over) return;
    if (pendingAttackLane_ >= 0 && !hasPending()) resolveAttack(pendingAttackLane_);   // the attack that waited for "when X attacks" decisions
    if (phase_ == Phase::Over) return;
    if (!alive(active_)) {
        if (!endOfTurnDone_ && !endOfTurn_.empty()) {
            // "At end of turn" effects of the eliminated player's turn (Spirit Tower giving the borrowed Creature back) end with
            // that turn; skipping them left the queue to run only at the end of the NEXT player's turn.
            std::vector<std::function<void(ScriptAccess&)>> queued;
            queued.swap(endOfTurn_);
            ScriptAccess access(*this);
            for (const auto& fn : queued) fn(access);
            settle();
            if (phase_ == Phase::Over || winner_ || draw_) return;
        }
        endOfTurnDone_ = true;
        phase_ = Phase::Fight;
        requestTurnEnd();
    } else if (turnEndRequested_ && !hasPending()) {
        finishTurn();
    } else if (phase_ == Phase::Fight && pendingAttackLane_ < 0 && !hasPending() && readyCreatureCount(active_) == 0) {
        // A decision made after the fight started (e.g. a "FightStarted" reaction) removed the last
        // Creature that still had to fight: nobody else would end the turn and the match got stuck.
        requestTurnEnd();
    }
}

ActionResult Game::forfeit(int side) {
    if (phase_ == Phase::Over || !alive(side)) return {false, "jogador fora da partida"};
    players_[us(side)].hp = 0;
    if (format() == MatchFormat::Doubles) players_[us((side + 2) % 4)].hp = 0;
    say(nameOf(side) + " desistiu da partida.");
    audit(nameOf(side) + " desistiu");
    updateEliminations();
    advanceEliminatedTurn();
    return {true, "desistiu"};
}

// ---------------------------------------------------------------- turn flow

void Game::beginTurn() {
    ++turn_;
    for (Player& pl : players_) {
        pl.playedThisTurn.clear();
        pl.playedNamesThisTurn.clear();
        pl.drawnThisTurn = 0;
        pl.creaturesPlayedThisTurn = 0;
        pl.maxCreatureCostThisTurn = -1;
        pl.discardAtTurnStart = static_cast<int>(pl.discard.size());
        pl.freeCostOneCredits = 0;
        pl.replacedThisTurn = 0;
        pl.noCombatDamageThisTurn = false;
        for (Lane& lane : pl.lanes) {
            lane.onceThisTurn = false;
            lane.buildingOnceThisTurn = false;
            lane.activations = 0;
            lane.buildingActivations = 0;
            lane.replaceDiscount = false;
        }
    }
    Player& p = players_[us(active_)];
    std::array<std::optional<std::pair<bool, bool>>, config::kLaneCount> staysTired;   // "does not ready at the start of your turn" (Fatigued Librarian)
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& lane = p.lanes[us(i)];
        if (lane.creature && ScriptAccess::doesNotReady(*this, active_, i)) staysTired[us(i)] = std::make_pair(lane.exhausted, lane.flooped);
    }
    for (Lane& lane : p.lanes) {
        lane.exhausted = false;
        lane.flooped = false;
        lane.buildingFlooped = false;
        lane.shielded = false; // Cave of Solitude lasts until its owner's next turn
    }
    for (int i = 0; i < config::kLaneCount; ++i) {
        if (!staysTired[us(i)]) continue;
        p.lanes[us(i)].exhausted = staysTired[us(i)]->first;
        p.lanes[us(i)].flooped = staysTired[us(i)]->second;
    }
    // Landscape effects that last "until the start of your next turn" (set by card scripts in Lane::landscapeTags): "faceDownUntil" = seat + 1 of
    // the player whose turn ends it; "typeUntil" = same, with "typeOriginal" = the Landscape type to restore.
    for (int s = 0; s < playerCount(); ++s) {
        for (int i = 0; i < config::kLaneCount; ++i) {
            Lane& l = players_[us(s)].lanes[us(i)];
            if (const auto it = l.landscapeTags.find("faceDownUntil"); it != l.landscapeTags.end() && it->second == active_ + 1) {
                l.landscapeTags.erase(it);
                if (l.faceDown) {
                    l.faceDown = false;
                    say("O terreno da faixa " + std::to_string(i + 1) + " de " + nameOf(s) + " foi virado para cima de novo.");
                }
            }
            if (const auto it = l.landscapeTags.find("typeUntil"); it != l.landscapeTags.end() && it->second == active_ + 1) {
                players_[us(s)].landscapes[us(i)] = static_cast<LandscapeType>(l.landscapeTags["typeOriginal"]);
                l.landscapeTags.erase("typeUntil");
                l.landscapeTags.erase("typeOriginal");
                say("O terreno da faixa " + std::to_string(i + 1) + " de " + nameOf(s) + " volta a ser " + ptName(players_[us(s)].landscapes[us(i)]) + ".");
            }
        }
    }
    p.spellsPlayedThisTurn = 0;
    p.heroUsedThisTurn = false;
    phase_ = Phase::Main;
    pendingAttackLane_ = -1;
    attackRedirect_ = AttackRedirect{};
    turnEndRequested_ = false;
    endOfTurnDone_ = false;
    say("--- Turno " + std::to_string(turn_) + ": " + p.name + " ---");
    if (format() == MatchFormat::FourWay && turn_ > 1 && (turn_ - 1) % playerCount() == 0 &&
        std::none_of(players_.begin(), players_.end(), [](const Player& p) { return p.eliminated; })) {
        say("Nova rodada: as faixas em frente foram alternadas.");
    }
    for (int n = 0; n < config::kDrawPerTurn; ++n) {
        if (!drawOne(active_)) say(p.name + " não tem cartas para comprar (baralho vazio não faz ninguém perder).");
    }
    actionsLeft_ = config::kActionsPerTurn;
    skipFight_ = turn_ < playerCount();
    if (skipFight_) say(p.name + " não pode lutar nem usar Floop neste primeiro turno.");

    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& lane = p.lanes[us(i)];
        if (lane.creature) runTriggers(TriggerKind::StartOfYourTurn, *lane.creature, Source{active_, i, false}, std::nullopt);
        if (phase_ == Phase::Over) return;
        const Lane& again = p.lanes[us(i)];
        if (again.building && !ScriptAccess::buildingSuppressed(*this, active_, i)) {   // The Dog: a Building without abilities has no start-of-turn effect
            runTriggers(TriggerKind::StartOfYourTurn, *again.building, Source{active_, i, true}, std::nullopt);
            const std::vector<Card> extras = again.extraBuildings;   // additional Buildings of the Lane (Burly Lumberjack)
            for (const Card& extra : extras) runTriggers(TriggerKind::StartOfYourTurn, extra, Source{active_, i, true}, std::nullopt);
            for (const ScriptSource& borrowed : ScriptAccess::borrowedBuildings(*this, active_, i, 0)) {   // Learning Center: the text of the Buildings next to it
                const Card text = *borrowed.card;
                runTriggers(TriggerKind::StartOfYourTurn, text, Source{active_, i, true}, std::nullopt);
            }
        }
    }
    scriptStartOfTurn(active_);
    ScriptAccess::burnTick(*this, active_);
    {
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::TurnStarted;
        e.side = active_;
        fireEvent(e);
    }
    settle();
    audit("início do turno de " + p.name);
    advanceEliminatedTurn();
}

void Game::requestTurnEnd() {
    if (hasPending()) {
        turnEndRequested_ = true;
        return;
    }
    finishTurn();
}

void Game::finishTurn() {
    if (!endOfTurnDone_) {
        endOfTurnDone_ = true;
        scriptEndOfTurn(active_);
        {   // "At end of turn, ..." effects queued by scripts (ScriptAccess::atEndOfTurn)
            std::vector<std::function<void(ScriptAccess&)>> queued;
            queued.swap(endOfTurn_);
            ScriptAccess access(*this);
            for (const auto& fn : queued) fn(access);
        }
        {
            ScriptEvent e;
            e.kind = ScriptEvent::Kind::TurnEnded;
            e.side = active_;
            fireEvent(e);
        }
        settle();
        if (winner_ || draw_) return;
    }
    if (hasPending()) {
        turnEndRequested_ = true;
        return;
    }
    for (Player& p : players_) {
        for (Lane& l : p.lanes) l.tempAtk = 0;
    }
    for (Player& p : players_) {   // "until the end of the turn" Landscape type changes of cards (Woadic Weirdo, Puppy Parade): every card goes back to its printed type
        auto restore = [](Card& c) {
            if (!c.printedLandscape) return;
            c.landscape = *c.printedLandscape;
            c.printedLandscape.reset();
        };
        for (std::vector<Card>* pile : {&p.deck, &p.hand, &p.discard, &p.timeout}) for (Card& c : *pile) restore(c);
        for (Lane& l : p.lanes) {
            if (l.creature) restore(*l.creature);
            if (l.building) restore(*l.building);
            for (Card& c : l.extraBuildings) restore(c);
            for (Card& c : l.under) restore(c);
        }
    }
    active_ = nextAlive(active_);
    beginTurn();
}

int Game::readyCreatureCount(int playerIndex) const {
    if (!validSide(playerIndex)) return 0;
    int n = 0;
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = players_[us(playerIndex)].lanes[us(i)];
        if (l.creature && !l.exhausted && !ScriptAccess::actionBlocked(*this, playerIndex, i, true)) ++n;   // a Creature that cannot attack is not required to fight
    }
    return n;
}

ActionResult Game::startFight() {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Main) return {false, "a luta já começou"};
    audit(nameOf(active_) + " foi para a luta");
    if (skipFight_) {
        say(nameOf(active_) + " passa o turno sem lutar.");
        phase_ = Phase::Fight;
        requestTurnEnd();
        return {true, "turno de abertura passado sem luta"};
    }
    phase_ = Phase::Fight;
    say(nameOf(active_) + " entra na fase de luta: toda criatura pronta precisa lutar.");
    {
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::FightStarted;
        e.side = active_;
        fireEvent(e);
    }
    if (readyCreatureCount(active_) == 0) requestTurnEnd();
    return {true, "fase de luta"};
}

ActionResult Game::fightWith(int laneIndex) {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ != Phase::Fight) return {false, "a luta só acontece na fase de luta"};
    if (!validLane(laneIndex)) return {false, "faixa inválida"};
    Player& me = players_[us(active_)];
    if (!me.lanes[us(laneIndex)].creature) return {false, "não há criatura nessa faixa"};
    if (me.lanes[us(laneIndex)].exhausted) return {false, "essa criatura já está cansada e não pode lutar"};
    if (const auto why = ScriptAccess::actionBlocked(*this, active_, laneIndex, true)) return {false, *why};

    me.lanes[us(laneIndex)].exhausted = true;
    emit(GameEvent::Type::Attack, active_, laneIndex, 0);
    scriptOnAttack(active_, laneIndex);
    attackRedirect_ = AttackRedirect{};
    pendingAttackLane_ = -1;   // (a stale wait, e.g. its chooser was eliminated, never resumes into a later fight)
    {
        const LanePosition target = opposingLane(active_, laneIndex);
        ScriptEvent e;
        e.kind = ScriptEvent::Kind::AttackDeclared;
        e.side = active_;
        e.lane = laneIndex;
        e.other = target.side;
        e.otherLane = target.lane;
        e.card = players_[us(active_)].lanes[us(laneIndex)].creature ? &*players_[us(active_)].lanes[us(laneIndex)].creature : nullptr;
        fireEvent(e);
    }
    // "When X attacks, you may ..." effects (Gracious Armourdillo, Hotshot) wait for the player's decision BEFORE any damage: the attack resumes in
    // advanceEliminatedTurn() once no choice is pending. They may redirect it (ScriptAccess::redirectAttack / redirectAttackToPlayer).
    if (hasPending() && !winner_ && !draw_) {
        pendingAttackLane_ = laneIndex;
        return {true, "lutou"};
    }
    resolveAttack(laneIndex);
    return {true, "lutou"};
}

// "When X attacks an opposing Creature, you may have another Creature attack it instead" (Pied Piper): called by a script that was asked while the attack
// waits for decisions. The new attacker is declared (its own "when attacks" effects happen, and may raise choices the attack waits for) and, once nothing
// is pending, hits the same target in place of the original one.
void Game::substituteAttacker(int newLane) {
    if (pendingAttackLane_ < 0 || !validLane(newLane) || newLane == pendingAttackLane_ || !players_[us(active_)].lanes[us(newLane)].creature) return;
    LanePosition target = opposingLane(active_, pendingAttackLane_);
    if (!attackRedirect_.toPlayer && validSide(attackRedirect_.side) && validLane(attackRedirect_.lane)) target = {attackRedirect_.side, attackRedirect_.lane};
    attackRedirect_ = AttackRedirect{false, target.side, target.lane};
    pendingAttackLane_ = newLane;
    emit(GameEvent::Type::Attack, active_, newLane, 0);
    scriptOnAttack(active_, newLane);
    ScriptEvent e;
    e.kind = ScriptEvent::Kind::AttackDeclared;
    e.side = active_;
    e.lane = newLane;
    e.other = target.side;
    e.otherLane = target.lane;
    const Lane& l = players_[us(active_)].lanes[us(newLane)];
    e.card = l.creature ? &*l.creature : nullptr;
    fireEvent(e);
}

void Game::resolveAttack(int laneIndex) {
    pendingAttackLane_ = -1;
    Player& me = players_[us(active_)];
    LanePosition opposite = opposingLane(active_, laneIndex);
    bool direct = false;   // redirected to the player: the attack hits the opponent, not the Creature in front
    if (attackRedirect_.toPlayer) {
        direct = true;
    } else if (validSide(attackRedirect_.side) && alive(attackRedirect_.side) && validLane(attackRedirect_.lane) &&
               players_[us(attackRedirect_.side)].lanes[us(attackRedirect_.lane)].creature) {
        opposite = {attackRedirect_.side, attackRedirect_.lane};
    }
    attackRedirect_ = AttackRedirect{};
    Player& foe = players_[us(opposite.side)];
    Lane& mine = me.lanes[us(laneIndex)];
    if (!mine.creature) {   // the attacker left play while the player decided
        if (!winner_ && !draw_) {
            if (!alive(active_)) advanceEliminatedTurn();
            else if (readyCreatureCount(active_) == 0) requestTurnEnd();
        }
        return;
    }
    const FightContext attackerCtx{true, false, foe.landscapes[us(opposite.lane)]};
    const int atk = statTotal(active_, laneIndex, true, attackerCtx);
    const Card attackerCard = *mine.creature;
    const std::string attacker = attackerCard.displayName();
    Lane& theirs = foe.lanes[us(opposite.lane)];
    bool defenderDied = false;

    if (direct || !theirs.creature) {
        say(direct && theirs.creature ? attacker + " ataca diretamente o oponente." : attacker + " ataca a faixa vazia.");
        {
            SrcScope scope(*this, active_, laneIndex);   // the attacking Creature deals this damage (Camaraderie, Doubles Jake)
            damagePlayer(opposite.side, atk);
        }
        lastDirectDamage_ = atk;
        if (atk > 0) scriptOnDamagesOpponent(active_, laneIndex);
    } else if (theirs.shielded) {
        say(theirs.creature->displayName() + " está protegida pela Caverna da Solidão e não pode ser atacada.");
    } else if (ScriptAccess::cannotBeAttacked(*this, opposite.side, opposite.lane)) {
        say(theirs.creature->displayName() + " não pode ser atacada.");
    } else {
        const std::string defender = theirs.creature->displayName();
        const FightContext defenderCtx{false, true, me.landscapes[us(laneIndex)]};
        const int counter = statTotal(opposite.side, opposite.lane, true, defenderCtx);
        // Combat damage is damage like any other: what cards in play add to it or take from it (Blood Castle) applies here too.
        // The Creature whose damage is being modified is known (Fluffy Fox ignores the first 2 damage "dealt to it by opposing Creatures"): Game::damageSource().
        const int dealt = [&] {
            const CombatScope scope(*this, active_, laneIndex);
            return scriptPreventsCombatDamage(opposite.side, opposite.lane) || atk <= 0 ? 0 : ScriptAccess::damageModifier(*this, opposite.side, opposite.lane, atk);
        }();
        const int taken = [&] {
            const CombatScope scope(*this, opposite.side, opposite.lane);
            return scriptPreventsCombatDamage(active_, laneIndex) || counter <= 0 ? 0 : ScriptAccess::damageModifier(*this, active_, laneIndex, counter);
        }();
        // Giddy Giraffe / Huggable Hedgehog defending deal their Fight damage to the attacker's controller instead of to the attacking Creature (rulebook p.10).
        const bool counterToController = ScriptAccess::redirectsDefense(*this, opposite.side, opposite.lane);
        const int takenByCreature = counterToController ? 0 : taken;
        say(attacker + " ataca " + defender + ": causa " + std::to_string(dealt) + " de dano e recebe " + std::to_string(takenByCreature) +
            " da defensora no mesmo golpe (regra oficial: dano simultâneo).");
        theirs.damage += dealt;
        mine.damage += takenByCreature;
        if (dealt > 0) emit(GameEvent::Type::Damage, opposite.side, opposite.lane, dealt);
        if (takenByCreature > 0) emit(GameEvent::Type::Damage, active_, laneIndex, takenByCreature);
        if (counterToController && taken > 0) {
            say(defender + " dá o dano da defesa em " + nameOf(active_) + ", não na criatura que atacou.");
            const SrcScope scope(*this, opposite.side, opposite.lane);
            damagePlayer(active_, taken);
        }
        defenderDied = theirs.damage >= effectiveDefense(opposite.side, opposite.lane);
        for (int k = 0; k < 2; ++k) {   // "when X deals damage to a Creature": both Creatures are still in their Lanes here
            const int amount = k == 0 ? dealt : takenByCreature;
            if (amount <= 0) continue;
            ScriptEvent e;
            e.kind = ScriptEvent::Kind::CombatDamage;
            e.side = k == 0 ? active_ : opposite.side;
            e.lane = k == 0 ? laneIndex : opposite.lane;
            e.other = k == 0 ? opposite.side : active_;
            e.otherLane = k == 0 ? opposite.lane : laneIndex;
            e.amount = amount;
            e.actor = e.side;
            const Lane& source = players_[us(e.side)].lanes[us(e.lane)];
            e.card = source.creature ? &*source.creature : nullptr;
            fireEvent(e);
        }
    }
    settle();

    const Source src{active_, laneIndex, false};
    if (!winner_ && !draw_) {
        if (defenderDied) runTriggers(TriggerKind::DefeatsOpposing, attackerCard, src, std::nullopt);
        if (me.lanes[us(laneIndex)].creature) runTriggers(TriggerKind::AfterCombat, attackerCard, src, std::nullopt);
        settle();
    }
    audit(me.name + " lutou com a faixa " + std::to_string(laneIndex + 1));
    if (!winner_ && !draw_) {
        if (!alive(active_)) advanceEliminatedTurn();
        else if (readyCreatureCount(active_) == 0) requestTurnEnd();
    }
}

FightPreview Game::previewFight(int laneIndex) const {
    FightPreview out;
    if (!started_ || winner_ || draw_ || phase_ != Phase::Fight || !validLane(laneIndex)) return out;
    const Player& me = players_[us(active_)];
    const LanePosition opposite = opposingLane(active_, laneIndex);
    const Player& foe = players_[us(opposite.side)];
    const Lane& mine = me.lanes[us(laneIndex)];
    if (!mine.creature) { out.blockReason = "Não há criatura nesta faixa."; return out; }
    if (mine.exhausted) { out.blockReason = "Já lutou ou está esgotada."; return out; }
    if (const auto why = ScriptAccess::actionBlocked(*this, active_, laneIndex, true)) {
        out.blockReason = *why;
        return out;
    }
    out.valid = true;
    const FightContext attackerCtx{true, false, foe.landscapes[us(opposite.lane)]};
    out.damageDealt = statTotal(active_, laneIndex, true, attackerCtx);
    const Lane& theirs = foe.lanes[us(opposite.lane)];
    if (!theirs.creature || ScriptAccess::attacksPlayerInstead(*this, active_, laneIndex)) {
        out.direct = true;
        return out;
    }
    if (theirs.shielded || ScriptAccess::cannotBeAttacked(*this, opposite.side, opposite.lane)) {
        out.damageDealt = 0;
        return out;
    }
    const FightContext defenderCtx{false, true, me.landscapes[us(laneIndex)]};
    out.damageTaken = statTotal(opposite.side, opposite.lane, true, defenderCtx);
    if (scriptPreventsCombatDamage(opposite.side, opposite.lane)) out.damageDealt = 0;
    if (scriptPreventsCombatDamage(active_, laneIndex) || ScriptAccess::redirectsDefense(*this, opposite.side, opposite.lane)) out.damageTaken = 0;   // a defending Giraffe hits the controller
    out.defenderDies = theirs.damage + out.damageDealt >= effectiveDefense(opposite.side, opposite.lane);
    out.attackerDies = mine.damage + out.damageTaken >= effectiveDefense(active_, laneIndex);
    return out;
}

ActionResult Game::endTurn() {
    if (!started_) return {false, "a partida ainda não começou"};
    if (winner_ || draw_) return {false, "a partida já terminou"};
    if (hasPending()) return {false, "resolva a escolha pendente primeiro"};
    if (phase_ == Phase::Main) {
        const ActionResult r = startFight();
        if (!r.ok) return r;
    }
    const int me = active_;
    int guard = 0;
    while (active_ == me && phase_ == Phase::Fight && !winner_ && !draw_ && !hasPending() && guard++ < 16) {
        bool fought = false;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = players_[us(active_)].lanes[us(i)];
            if (l.creature && !l.exhausted && !ScriptAccess::actionBlocked(*this, active_, i, true)) {
                fightWith(i);
                fought = true;
                break;
            }
        }
        if (!fought) break;
    }
    if (active_ == me && phase_ == Phase::Fight && !winner_ && !draw_ && !hasPending() && pendingAttackLane_ < 0 &&
        readyCreatureCount(active_) == 0)
        requestTurnEnd();   // nothing left to fight: never answer "turno encerrado" while the turn stays open
    return {true, "turno encerrado"};
}

} // namespace cw
