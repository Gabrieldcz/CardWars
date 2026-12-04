#include "Bot.hpp"

#include <algorithm>
#include <random>
#include <numeric>
#include <set>
#include <vector>

#include "CardScripts.hpp"
#include "Scripted.hpp"

namespace cw {

namespace {
thread_local bool g_drawLeftover = false;       // set only inside the strong bot games: spare Actions are spent drawing
thread_local std::mt19937* g_noise = nullptr;
thread_local double g_noiseScale = 1.0;      // 1 = the full variation the strong bot uses to find candidates; less = a few human-like slips   // set only by the strong bot while it explores alternatives
bool noisy(double p) { return g_noise && std::uniform_real_distribution<double>(0.0, 1.0)(*g_noise) < p * g_noiseScale; }
} // namespace

void botSetNoise(std::mt19937* rng, double scale) { g_noise = rng; g_noiseScale = scale; }
void botSetDrawLeftover(bool on) { g_drawLeftover = on; }

namespace {

std::size_t us(int i) { return static_cast<std::size_t>(i); }

bool hasOwnCreature(const Player& p) {
    return std::any_of(p.lanes.begin(), p.lanes.end(), [](const Lane& l) { return l.creature.has_value(); });
}

bool hasDamagedOwnCreature(const Player& p) {
    return std::any_of(p.lanes.begin(), p.lanes.end(), [](const Lane& l) { return l.creature && l.damage > 0; });
}

bool hasExhaustedOwnCreature(const Player& p) {
    return std::any_of(p.lanes.begin(), p.lanes.end(), [](const Lane& l) { return l.creature && l.exhausted; });
}

int cardValue(const Card& c) {
    return c.attack.value_or(0) + c.defense.value_or(0) + c.cost.value_or(0) * 2 - (c.abilityStatus == AbilityStatus::Unsupported ? 8 : 0);
}

int playedNonType(const Player& p, LandscapeType t) {
    return static_cast<int>(std::count_if(p.playedThisTurn.begin(), p.playedThisTurn.end(), [t](LandscapeType x) { return x != t; }));
}

// Indices of the hand sorted from least to most valuable, optionally only one card type.
std::vector<int> worstFirst(const std::vector<Card>& hand, std::optional<CardType> only, int except = -1) {
    std::vector<int> idx;
    for (int i = 0; i < static_cast<int>(hand.size()); ++i) {
        if (i == except) continue;
        if (only && hand[us(i)].type != *only) continue;
        idx.push_back(i);
    }
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return cardValue(hand[us(a)]) < cardValue(hand[us(b)]); });
    return idx;
}

// Would this generic effect help the caster right now?
bool opAcceptable(const Game& g, int self, const Op& op) {
    const Player& me = g.player(self);
    switch (op.kind) {
        case OpKind::Draw:
        case OpKind::DrawPerEmptyLane:
        case OpKind::DrawPerBuilding:
        case OpKind::DrawPerFloopedCreature:
        case OpKind::EachPlayerDraws:
        case OpKind::TargetPlayerDraws:
        case OpKind::DrawThenDiscard:
        case OpKind::GainActions:
        case OpKind::DamageOpponent:
        case OpKind::DamageOpponentPerHandCard:
        case OpKind::DamageCreatureOrPlayer:
            return true;
        case OpKind::DamageEachOpposing:
        case OpKind::DebuffOpposingAtk:
        case OpKind::DamageCreature:
        case OpKind::DamageCreaturePerOwnLandscape:
        case OpKind::DamageCreaturePerDiscardGroup:
        case OpKind::DestroyCreature:
            for (int side = 0; side < g.playerCount(); ++side)
                if (g.alive(side) && g.opponents(self, side) && hasOwnCreature(g.player(side))) return true;
            return false;
        case OpKind::HealTargetCreature:
        case OpKind::HealEachOwnCreature:
        case OpKind::HealSelfCreature:
            return hasDamagedOwnCreature(me);
        case OpKind::HealSelfPlayer:
        case OpKind::HealEachPlayer:
        case OpKind::HealTargetPlayer:
        case OpKind::HealSelfPlayerPerDiscardGroup:
            return me.hp < g.maxHp();
        case OpKind::ReadyAllOwn: return hasExhaustedOwnCreature(me);
        case OpKind::BuffAllOwnAtk:
        case OpKind::BuffTargetAtk:
        case OpKind::BuffAdjacentAtk:
            return op.n > 0 && hasOwnCreature(me);
        case OpKind::LoseHp:
        case OpKind::BuffAllAtk:
        case OpKind::DestroyAllAtkAtLeast:
        case OpKind::ReturnOwnToHand:
            return false;
    }
    return false;
}

bool opsAcceptable(const Game& g, int self, const std::vector<Op>& ops) {
    return std::all_of(ops.begin(), ops.end(), [&](const Op& op) { return opAcceptable(g, self, op); });
}

// Scores a target for a spec: higher is better, <= 0 means "do not use".
int scoreTarget(const Game& g, int self, const TargetSpec& spec, const Target& t, bool harmful) {
    const bool mine = !g.opponents(self, t.side);
    if (t.isBuilding) return mine ? -100 : 15;
    if (t.isLandscape) {
        if (spec.kind == TargetKind::EmptyFriendlyLane) return mine ? 5 : -100;
        const Lane& l = g.player(t.side).lanes[us(t.lane)];
        if (mine || l.frozen) return -100;
        return l.creature ? 5 : 20; // freezing an empty Landscape blocks the opponent's next Creature there
    }
    if (t.isPlayer) {
        if (harmful) return mine ? -100 : (g.player(t.side).hp <= 4 ? 100 : 6);
        return mine ? 8 : -100;
    }
    const Lane& l = g.player(t.side).lanes[us(t.lane)];
    const int atk = g.effectiveAttack(t.side, t.lane);
    if (spec.kind == TargetKind::OwnedCreature) {
        if (!mine) return 35 + atk * 2;   // recover an owned Creature stolen by an opponent
        return l.damage > 0 ? 4 + l.damage : -10;
    }
    if (harmful) {
        if (mine) return -100;
        const int remaining = g.effectiveDefense(t.side, t.lane) - l.damage;
        return 10 + atk * 2 + (remaining <= 4 ? 20 : 0);
    }
    if (!mine) return -100;
    return 5 + atk + l.damage * 2;
}

std::optional<Target> bestFor(const Game& g, int self, const TargetSpec& spec, const std::vector<Target>& legal, bool harmful) {
    int best = 0;
    std::optional<Target> pick;
    for (const Target& t : legal) {
        const int s = scoreTarget(g, self, spec, t, harmful);
        if (s > best) {
            best = s;
            pick = t;
        }
    }
    return pick;
}

bool genericHarmful(const std::vector<Op>& ops) {
    for (const Op& op : ops) {
        switch (op.kind) {
            case OpKind::DamageCreature:
            case OpKind::DamageOpponent:
            case OpKind::DamageCreatureOrPlayer:
            case OpKind::DamageCreaturePerOwnLandscape:
            case OpKind::DamageCreaturePerDiscardGroup:
            case OpKind::DestroyCreature:
                return true;
            default:
                break;
        }
    }
    return false;
}

// Whether a scripted activated ability helps now. Abilities paid by discarding keep at least 3 cards in hand.
bool scriptedActivationWanted(const Game& g, int self, int lane, int id) {
    const Player& me = g.player(self);
    const LanePosition opposite = g.opposingLane(self, lane);
    const Player& foe = g.player(opposite.side);
    const Lane& l = me.lanes[us(lane)];
    const int hand = static_cast<int>(me.hand.size());
    const bool foeHere = foe.lanes[us(opposite.lane)].creature.has_value();
    switch (id) {
        case cp3::InfiniteFigure: return hand >= 4 && foeHere && !foe.lanes[us(opposite.lane)].shielded;
        case cp3::PinkMerwitch: {
            int n = 0;
            for (const Lane& o : foe.lanes) if (o.creature) ++n;
            return hand >= 4 && n >= 2;
        }
        case cp3::SquattingBaldMan: return hand >= 5 && l.damage > 0;
        case cp3::DragonFoot:
        case cp3::Herculeye:
        case cp3::Dogboy: return hand >= 5 && l.creature && !l.exhausted && !g.openingRestricted() && !foeHere;
        case cp3::CaveOfSolitude: return false;
        case cp3::TravelinSkeleton: return false;
        case cp3::Pyramidia: return false;
        case cp3::NightTower: return !foeHere && !foe.hand.empty();
        default: {
            const bool building = !l.creature || l.creature->id != id;   // a Building's own ability (the id belongs to the card in the slot)
            const CardScript* script = CardScripts::instance().find(id);
            return script && script->botWantsActivation ? script->botWantsActivation(g, self, lane, building) : true;
        }
    }
}

// Decides whether to cast a scripted spell now and with which targets.
std::optional<std::vector<Target>> scriptedSpellPlan(const Game& g, int self, int handIndex, const Card& c) {
    using namespace cp8;
    const Player& me = g.player(self);
    const int other = g.opposingLane(self, config::kLaneCount - 1).side;
    const Player& foe = g.player(other);
    const auto specs = g.targetSpecs(handIndex);
    auto legal = [&](int i) { return g.legalTargetsFor(handIndex, i); };
    switch (c.id) {
        case KillerStilts: {
            int n = 0;
            for (const Lane& l : me.lanes) if (l.creature && l.creature->cost.value_or(0) == 1) ++n;
            if (n >= 2) return std::vector<Target>{};
            return std::nullopt;
        }
        case SandSynergy: {
            std::set<LandscapeType> kinds;
            for (const Player* p : {&me, &foe})
                for (const Lane& l : p->lanes)
                    if (l.creature) kinds.insert(l.creature->landscape);
            if (kinds.size() >= 2) return std::vector<Target>{};
            return std::nullopt;
        }
        case Cyclone: {
            int theirs = 0, ours = 0;
            for (const Lane& l : foe.lanes) if (l.creature && l.creature->cost.value_or(0) != 1) ++theirs;
            for (const Lane& l : me.lanes) if (l.creature && l.creature->cost.value_or(0) != 1) ++ours;
            if (theirs > ours) return std::vector<Target>{};
            return std::nullopt;
        }
        case WaterfallOfSwords: {
            int total = 0;
            for (int i = 0; i < config::kLaneCount; ++i) if (foe.lanes[us(i)].creature) total += g.effectiveAttack(other, i);
            if (total >= 3) return std::vector<Target>{};
            return std::nullopt;
        }
        case GossamerBeam:
            if (specs.empty() && !foe.hand.empty()) return std::vector<Target>{};
            for (const Target& target : legal(0)) if (!g.player(target.side).hand.empty()) return std::vector<Target>{target};
            return std::nullopt;
        case GaleBladeTornado: {
            const auto a = bestFor(g, self, specs[0], legal(0), false);
            const auto b = bestFor(g, self, specs[1], legal(1), true);
            if (!a || !b || g.effectiveAttack(b->side, b->lane) < 3) return std::nullopt;
            return std::vector<Target>{*a, *b};
        }
        case MireMadness: {
            const auto a = bestFor(g, self, specs[0], legal(0), true);
            std::optional<Target> b = bestFor(g, self, specs[1], legal(1), false);
            if (!a || !b) return std::nullopt;
            std::vector<Target> targets{*a, *b};
            if (specs.size() > 2) {
                const auto c = bestFor(g, self, specs[2], legal(2), true);
                if (!c) return std::nullopt;
                targets.push_back(*c);
            }
            return targets;
        }
        case cp3::Piestorm: {
            int n = 0;
            for (const Lane& l : me.lanes) if (l.creature && l.damage == 0 && !l.exhausted) ++n;
            if (n >= 2) return std::vector<Target>{};
            return std::nullopt;
        }
        case cp3::FallingStar: {
            int fights = 0;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const LanePosition opposite = g.opposingLane(self, i);
                if (me.lanes[us(i)].creature && !me.lanes[us(i)].exhausted && g.player(opposite.side).lanes[us(opposite.lane)].creature) ++fights;
            }
            if (fights >= 2 && !g.openingRestricted()) return std::vector<Target>{};
            return std::nullopt;
        }
        case cp3::RingOfFluffy:
        case cp3::SubliminalStrength:
        case cp3::ToiletOfDoom: {
            // the ready creature that gets the biggest bonus
            int best = -1, bestGain = 1;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = me.lanes[us(i)];
                if (!l.creature || l.exhausted) continue;
                const int gain = c.id == cp3::RingOfFluffy ? l.damage
                                 : c.id == cp3::SubliminalStrength ? 2 * (me.spellsPlayedThisTurn + 1)
                                                                   : static_cast<int>(me.discard.size()) / 5;
                if (gain > bestGain) { bestGain = gain; best = i; }
            }
            if (best < 0 || g.openingRestricted()) return std::nullopt;
            Target t;
            t.side = self;
            t.lane = best;
            return std::vector<Target>{t};
        }
        case cp3::GreenCandy: {
            // finishes an opposing creature with 1 life left
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = foe.lanes[us(i)];
                if (l.creature && !l.shielded && g.effectiveDefense(other, i) - l.damage == 1) {
                    Target t;
                    t.side = other;
                    t.lane = i;
                    return std::vector<Target>{t};
                }
            }
            return std::nullopt;
        }
        case cp3::Volcano: {
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (foe.lanes[us(i)].building) {
                    Target t;
                    t.side = other;
                    t.lane = i;
                    t.isBuilding = true;
                    return std::vector<Target>{t};
                }
            }
            return std::nullopt;
        }
        default:
            // Whiteout, Glacial Drift, Grim Exchange, Pants of Awesome: the bot does not use them. Registry scripts may plan their own cast.
            if (const CardScript* script = CardScripts::instance().find(c.id); script && script->botSpell) return script->botSpell(g, self, handIndex);
            return std::nullopt;
    }
}

bool botThaw(const Game& game, int self, const CommandExec& exec) {
    const Player& me = game.player(self);
    bool freeLane = false;
    for (const Lane& l : me.lanes) if (!l.creature && !l.frozen) freeLane = true;
    if (freeLane) return false;
    int creatureInHand = -1;
    for (int i = 0; i < static_cast<int>(me.hand.size()); ++i) {
        const Card& c = me.hand[us(i)];
        if (c.type == CardType::Creature && game.effectiveCost(self, i) <= game.actionsLeft()) { creatureInHand = i; break; }
    }
    if (creatureInHand < 0) return false;
    for (int lane = 0; lane < config::kLaneCount; ++lane) {
        const Lane& l = me.lanes[us(lane)];
        if (!l.frozen || l.creature) continue;
        const int cost = game.thawCost(self, lane);
        const auto order = worstFirst(me.hand, std::nullopt, creatureInHand);
        if (static_cast<int>(order.size()) < cost || static_cast<int>(me.hand.size()) < cost + 2) return false;
        std::vector<int> pick(order.begin(), order.begin() + cost);
        return exec(Command::thaw(lane, pick)).ok;
    }
    return false;
}

} // namespace

bool botResolveChoice(const Game& game, int self, const CommandExec& exec) {
    const PendingChoice* c = game.pendingChoice();
    if (!c || c->player != self) return false;
    const auto& hand = game.player(self).hand;
    switch (c->kind) {
        case PendingChoice::Kind::Discard: {
            const auto order = worstFirst(hand, c->onlyType);
            if (order.empty()) return false;
            return exec(Command::discard(order.front())).ok;
        }
        case PendingChoice::Kind::DiscardOrDecline: {
            if (static_cast<int>(hand.size()) >= 3 + c->count) {
                const auto order = worstFirst(hand, std::nullopt);
                return exec(Command::discard(order.front())).ok;
            }
            return exec(Command::decline()).ok;
        }
        case PendingChoice::Kind::FreezeOwnOrDecline: {
            const Player& me = game.player(self);
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& l = me.lanes[us(lane)];
                if (!l.frozen && l.creature) return exec(Command::chooseLandscape(lane)).ok; // freezing under a Creature costs little
            }
            return exec(Command::decline()).ok;
        }
        case PendingChoice::Kind::Pick: {
            // The script gives every option a score; the bot takes the highest and declines an optional pick when all are negative.
            int best = -1;
            for (int i = 0; i < static_cast<int>(c->options.size()); ++i) {
                if (best < 0 || c->options[us(i)].botScore > c->options[us(best)].botScore) best = i;
            }
            if (best < 0 || (c->optional && c->options[us(best)].botScore < 0)) return exec(Command::decline()).ok;
            return exec(Command::pick(best)).ok;
        }
        case PendingChoice::Kind::RevealTop:
            return exec(Command::reveal()).ok; // revealing costs nothing and may give a free card
        case PendingChoice::Kind::PlayRevealed: {
            const Card* card = game.pendingRevealedCard();
            if (!card) return exec(Command::decline()).ok;
            const Player& me = game.player(self);
            int lane = -1;
            if (game.revealedNeedsLane()) {
                int bestScore = -1;
                for (const int i : game.revealedPlayLanes()) {
                    const Lane& l = me.lanes[us(i)];
                    int score = 0;
                    if (card->type == CardType::Building) score = l.building ? 0 : 10;
                    else if (!l.creature) score = 20;
                    else {
                        // replacing only pays when the newcomer is clearly stronger than the creature it removes
                        const int oldPower = game.effectiveAttack(self, i) + game.effectiveDefense(self, i);
                        const int newPower = card->attack.value_or(0) + card->defense.value_or(0);
                        score = newPower > oldPower + 2 ? 5 : 0;
                    }
                    if (score > bestScore) { bestScore = score; lane = i; }
                }
                if (lane < 0 || (bestScore <= 0 && !c->mandatory)) return exec(Command::decline()).ok;   // a mandatory play (Gallant Armourdillo) cannot be declined
            }
            std::vector<Target> targets;
            const auto specs = game.revealedPlaySpecs();
            for (int i = 0; i < static_cast<int>(specs.size()); ++i) {
                const TargetSpec& spec = specs[us(i)];
                const bool harmful = spec.kind == TargetKind::OpposingCreature || spec.kind == TargetKind::OpposingPlayer ||
                                     spec.kind == TargetKind::OpposingCreatureOrPlayer || spec.kind == TargetKind::OpposingLandscape ||
                                     spec.kind == TargetKind::AnyBuilding || (card->program && genericHarmful(card->program->spell));
                auto t = bestFor(game, self, spec, game.revealedPlayTargets(i), harmful);
                if (!t && c->mandatory && !game.revealedPlayTargets(i).empty()) t = game.revealedPlayTargets(i).front();
                if (!t) return exec(Command::decline()).ok;
                targets.push_back(*t);
            }
            return exec(Command::playRevealed(lane, std::move(targets))).ok;
        }
    }
    return false;
}

bool botTryPlay(const Game& game, int self, const CommandExec& exec) {
    if (game.winner() || game.isDraw()) return false;
    if (botResolveChoice(game, self, exec)) return true;
    if (game.pendingChoice() || game.activePlayer() != self || game.phase() != Phase::Main) return false;

    const Player& me = game.player(self);

    // Floop abilities first: they cost no Actions.
    for (int lane = 0; lane < config::kLaneCount; ++lane) {
        for (const bool building : {false, true}) {
            const Lane& l = me.lanes[us(lane)];
            const std::optional<Card>& slot = building ? l.building : l.creature;
            if (!slot || !game.canActivate(lane, building).ok) continue;
            std::vector<Target> targets;
            if (isScriptedCard(slot->id)) {
                if (slot->id == cp8::DuplicastSorcerer && playedNonType(me, LandscapeType::BluePlains) < 2) continue;
                if (!scriptedActivationWanted(game, self, lane, slot->id)) continue;
                const auto specs = game.activateSpecs(lane, building);
                bool ok = true;
                for (int i = 0; i < static_cast<int>(specs.size()) && ok; ++i) {
                    const TargetKind kind = specs[us(i)].kind;   // "target friendly Creature" abilities help: aim them at one of its own
                    const bool helps = kind == TargetKind::FriendlyCreature || kind == TargetKind::TeamCreature || kind == TargetKind::FriendlyCreatureOrPlayer;
                    const auto t = bestFor(game, self, specs[us(i)], game.legalActivateTargetsFor(lane, building, i), !helps);
                    if (t) targets.push_back(*t);
                    else ok = false;
                }
                if (!ok) continue;
            } else {
                if (!slot->program || !slot->program->activated) continue;
                const Activated& act = *slot->program->activated;
                if (!act.floop || !opsAcceptable(game, self, act.ops)) continue;
                if (std::any_of(act.ops.begin(), act.ops.end(), [](const Op& o) { return o.kind == OpKind::BuffAdjacentAtk; })) continue;
                const auto specs = game.activateSpecs(lane, building);
                if (!specs.empty()) {
                    const auto t = bestFor(game, self, specs.front(), game.legalActivateTargetsFor(lane, building, 0), genericHarmful(act.ops));
                    if (!t) continue;
                    targets.push_back(*t);
                }
            }
            if (noisy(0.3)) continue;
            if (exec(Command::activate(lane, building, targets)).ok) return true;
        }
    }

    // Hero
    if (!noisy(0.3)) {
    if (game.canUseHero().ok && me.hero && me.hero->id == cp3::HeroPrincessBubblegum) {
        int best = -1, bestScore = 0;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = me.lanes[us(i)];
            if (!l.creature || l.exhausted || l.shielded) continue;
            const int left = game.effectiveDefense(self, i) - l.damage;
            if (left < 3) continue;
            bool exactBonus = false;
            if (l.creature->program)
                for (const Mod& m : l.creature->program->mods)
                    if (m.cond == Mod::Cond::ExactDamage && m.threshold == l.damage + 1) exactBonus = true;
            const int score = 1 + left + (exactBonus ? 20 : 0);
            if (score > bestScore) { bestScore = score; best = i; }
        }
        if (best >= 0 && !game.openingRestricted()) {
            Target t;
            t.side = self;
            t.lane = best;
            if (exec(Command::hero({t})).ok) return true;
        }
    } else if (const CardScript* heroScript = game.canUseHero().ok && me.hero ? CardScripts::instance().find(me.hero->id) : nullptr; heroScript && heroScript->botHero) {
        // A Hero script that plans its own use: which targets, or not now.
        if (const auto plan = heroScript->botHero(game, self); plan && exec(Command::hero(*plan)).ok) return true;
    } else if (game.canUseHero().ok) {
        const auto specs = game.heroSpecs();
        std::vector<Target> targets;
        bool ok = true;
        for (int i = 0; i < static_cast<int>(specs.size()) && ok; ++i) {
            const auto t = bestFor(game, self, specs[us(i)], game.legalHeroTargets(i), specs[us(i)].kind == TargetKind::OpposingPlayer);
            if (t) targets.push_back(*t);
            else ok = false;
        }
        if (ok && exec(Command::hero(targets)).ok) return true;
    }
    }

    if (botThaw(game, self, exec)) return true;

    std::vector<int> order(me.hand.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return game.effectiveCost(self, a) > game.effectiveCost(self, b); });
    if (noisy(0.6)) std::shuffle(order.begin(), order.end(), *g_noise);

    for (const int h : order) {
        const Card& card = me.hand[us(h)];
        const bool maybeWhump = card.type == CardType::Creature && isWhumpCard(card);
        if (!maybeWhump && game.effectiveCost(self, h) > game.actionsLeft()) continue;
        if (noisy(0.25)) continue;

        if (card.type == CardType::Spell) {
            std::vector<Target> targets;
            if (isScriptedCard(card.id)) {
                const auto plan = scriptedSpellPlan(game, self, h, card);
                if (!plan) continue;
                targets = *plan;
            } else {
                if (card.abilityStatus != AbilityStatus::Supported || !card.program) continue;
                if (!opsAcceptable(game, self, card.program->spell)) continue;
                const auto specs = game.targetSpecs(h);
                if (!specs.empty()) {
                    const auto t = bestFor(game, self, specs.front(), game.legalTargetsFor(h, 0), genericHarmful(card.program->spell));
                    if (!t) continue;
                    targets.push_back(*t);
                }
            }
            if (exec(Command::play(h, 0, targets)).ok) return true;
            continue;
        }

        // A Teamwork card goes in front of the player, in no Lane (Doubles rulebook p.6): the bot keeps the one it has instead of replacing it.
        if (card.type == CardType::Teamwork) {
            if (me.teamwork) continue;
            if (exec(Command::play(h, 0, {})).ok) return true;
            continue;
        }

        std::vector<int> lanes;
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& l = me.lanes[us(lane)];
            const bool free = card.type == CardType::Creature ? (!l.creature.has_value() && !l.frozen) : !l.building.has_value();
            if (free && game.canPlay(h, lane).ok) lanes.push_back(lane);
        }
        std::stable_sort(lanes.begin(), lanes.end(), [&](int a, int b) {
            const LanePosition aOpposite = game.opposingLane(self, a);
            const LanePosition bOpposite = game.opposingLane(self, b);
            const bool aOpen = !game.player(aOpposite.side).lanes[us(aOpposite.lane)].creature;
            const bool bOpen = !game.player(bOpposite.side).lanes[us(bOpposite.lane)].creature;
            return aOpen && !bOpen;
        });
        // No affordable free lane: replace a ready creature when the new one is clearly better, affordable via Whump, or when replacing is rewarded
        // ("If X replaces a Creature" cards, Lumpy Space Princess). Replacing is legal only over a ready creature.
        if (lanes.empty() && card.type == CardType::Creature) {
            bool rewards = me.hero && me.hero->id == cp3::HeroLumpySpacePrincess && me.replacedThisTurn == 0;
            if (card.program) {
                for (const Trigger& tr : card.program->triggers) rewards = rewards || tr.kind == TriggerKind::ReplacesCreature;
            }
            rewards = rewards || card.id == cp3::BrainGooey || card.id == cp3::GrapeDjinni || card.id == cp3::HeadphoneJerk;
            int pick = -1, worst = 1 << 30;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& l = me.lanes[us(lane)];
                if (!l.creature || l.exhausted || l.frozen || !game.canPlay(h, lane).ok) continue;
                const int value = cardValue(*l.creature) - l.damage * 2 + l.attackTokens * 2;
                if (value < worst) { worst = value; pick = lane; }
            }
            const bool whumpSavings = pick >= 0 && isWhumpCard(card) && game.playCost(h, pick) < game.effectiveCost(self, h);
            if (pick >= 0 && (rewards || whumpSavings || cardValue(card) > worst + 4)) lanes.push_back(pick);
        }

        if (noisy(0.5)) std::shuffle(lanes.begin(), lanes.end(), *g_noise);
        std::vector<Target> targets;
        const auto specs = game.targetSpecs(h);
        bool ok = true;
        for (int i = 0; i < static_cast<int>(specs.size()) && ok; ++i) {
            bool harmful = specs[us(i)].kind == TargetKind::OpposingLandscape;
            if (card.program) {
                for (const Trigger& tr : card.program->triggers)
                    if (tr.kind == TriggerKind::EntersPlay) harmful = harmful || genericHarmful(tr.ops);
            }
            const auto t = bestFor(game, self, specs[us(i)], game.legalTargetsFor(h, i), harmful);
            if (t) targets.push_back(*t);
            else ok = false;
        }
        if (!ok) continue;
        for (const int lane : lanes) {
            if (exec(Command::play(h, lane, targets)).ok) return true; // hand changed, do not touch `card` again
        }
    }
    // Nothing else worth doing: spare Actions draw cards (only for the strong bot games; the plain bot keeps its old behaviour).
    if (g_drawLeftover && game.actionsLeft() > 0 && !me.deck.empty() && exec(Command::draw(1)).ok) return true;
    return false;
}

bool botTryPlay(Game& game, int self) {
    return botTryPlay(static_cast<const Game&>(game), self, [&game](const Command& c) { return applyCommand(game, c); });
}

bool botResolveChoice(Game& game, int self) {
    return botResolveChoice(static_cast<const Game&>(game), self, [&game](const Command& c) { return applyCommand(game, c); });
}

bool botStepCommand(const Game& game, int self, const CommandExec& exec) {
    if (game.winner() || game.isDraw()) return false;
    if (const PendingChoice* c = game.pendingChoice()) {
        if (c->player != self) return false;
        return botResolveChoice(game, self, exec);
    }
    if (game.activePlayer() != self) return false;
    if (botTryPlay(game, self, exec)) return true;
    if (game.phase() == Phase::Main) return exec(Command::startFight()).ok;
    if (game.phase() == Phase::Fight) {
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& l = game.player(self).lanes[us(lane)];
            if (l.creature && !l.exhausted && game.previewFight(lane).valid) return exec(Command::fight(lane)).ok;   // previewFight: not blocked from attacking
        }
        return exec(Command::endTurn()).ok;
    }
    return false;
}

} // namespace cw
