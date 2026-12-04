// Card scripts of the group IceKingMarceline (Collector's Pack "Ice King vs. Marceline"). See CardScripts.hpp for the hooks and
// src/scripts/Groups.hpp for the group list. Every card follows its printed text; the few places where the text needs an
// interpretation are marked "Interpretation" next to the code (and listed in the final report of the group).
//
// Frozen Landscapes: Lane::frozen. A Lane holds TWO Landscapes (the owner's and the opposing player's one), "a Landscape in this
// Lane" is therefore a choice between them. "Adjacent" is the Lane next to this one in the owner's row (|lane difference| == 1).
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

using Where = ScriptSource::Where;
using Kind = ScriptEvent::Kind;
using Specs = std::vector<TargetSpec>;

std::size_t us(int i) { return static_cast<std::size_t>(i); }
bool validLane(int l) { return l >= 0 && l < config::kLaneCount; }
int printedCost(const Card& c) { return c.cost.value_or(0); }
int keepValue(const Card& c) { return c.attack.value_or(0) + c.defense.value_or(0) + printedCost(c) * 2; }   // same idea as the bot's cardValue

// ---------------------------------------------------------------- small queries

// Frozen Landscapes in play (all players), or only those of `onlySide`.
int frozenCount(const Game& g, int onlySide = -1) {
    int n = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s) || (onlySide >= 0 && s != onlySide)) continue;
        for (const Lane& l : g.player(s).lanes) n += l.frozen ? 1 : 0;
    }
    return n;
}

Target landscapeTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    t.isLandscape = true;
    return t;
}

Target creatureTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target playerTarget(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}

// Short on purpose: the Pick window shows the card's picture above the label.
std::string creatureLabel(const Game& g, int viewer, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    return "Faixa " + std::to_string(lane + 1) + " · " + (side == viewer ? std::string("sua") : g.player(side).name) +
           (l.damage > 0 ? " · " + std::to_string(l.damage) + " de dano" : std::string());
}

std::string landscapeLabel(const Game& g, int viewer, int side, int lane) {
    return std::string("Terreno ") + (side == viewer ? "seu" : "de " + g.player(side).name) + " (" + ptName(g.player(side).landscapes[us(lane)]) + ", faixa " +
           std::to_string(lane + 1) + ")";
}

// Creatures that `actor` may target (not hidden by Cave of Solitude), optionally only those standing on a frozen Landscape.
std::vector<Target> creatureTargets(const Game& g, int actor, bool onlyFrozen) {
    std::vector<Target> out;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = g.player(s).lanes[us(i)];
            if (!l.creature || (onlyFrozen && !l.frozen) || (l.shielded && g.opponents(actor, s))) continue;
            out.push_back(creatureTarget(s, i));
        }
    }
    return out;
}

// The Landscapes of one Lane: the owner's one and the opposing player's one.
std::vector<Target> landscapesOfLane(const Game& g, int side, int lane) {
    std::vector<Target> out{landscapeTarget(side, lane)};
    const LanePosition opp = g.opposingLane(side, lane);
    if (g.alive(opp.side) && !(opp.side == side && opp.lane == lane)) out.push_back(landscapeTarget(opp.side, opp.lane));
    return out;
}

bool laneHasUnfrozenLandscape(const Game& g, int side, int lane) {
    for (const Target& t : landscapesOfLane(g, side, lane)) {
        if (!g.player(t.side).lanes[us(t.lane)].frozen) return true;
    }
    return false;
}

bool laneHasUnfrozenOpposingLandscape(const Game& g, int side, int lane) {
    for (const Target& t : landscapesOfLane(g, side, lane)) {
        if (g.opponents(side, t.side) && !g.player(t.side).lanes[us(t.lane)].frozen) return true;
    }
    return false;
}

// Number of different Landscape types `side` controls (face-down Landscapes have no type).
int differentLandscapeTypes(const Game& g, int side) {
    std::vector<int> kinds;
    for (int i = 0; i < config::kLaneCount; ++i) {
        if (g.player(side).lanes[us(i)].faceDown) continue;
        const int k = static_cast<int>(g.player(side).landscapes[us(i)]);
        if (std::find(kinds.begin(), kinds.end(), k) == kinds.end()) kinds.push_back(k);
    }
    return static_cast<int>(kinds.size());
}

// The bot: an ability that costs an Action is only worth it when nothing in hand could use that Action.
bool spareAction(const Game& g, int self) {
    if (g.actionsLeft() < 1) return false;
    const Player& p = g.player(self);
    for (int i = 0; i < static_cast<int>(p.hand.size()); ++i) {
        const int cost = g.effectiveCost(self, i);
        if (cost >= 1 && cost <= g.actionsLeft()) return false;
    }
    return true;
}

// Opposing, still unfrozen Landscapes for the bot, the most useful first (an empty opposing Lane first: nothing can be played there next).
std::vector<Target> botFreezeTargets(const Game& g, int self) {
    std::vector<std::pair<int, Target>> scored;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s) || !g.opponents(self, s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = g.player(s).lanes[us(i)];
            if (l.frozen) continue;
            scored.push_back({l.creature ? 5 : 20, landscapeTarget(s, i)});
        }
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    std::vector<Target> out;
    for (const auto& s : scored) out.push_back(s.second);
    return out;
}

// ---------------------------------------------------------------- choices

// A mandatory choice with a single option needs no question: the effect just happens.
void choose(ScriptAccess& a, int chooser, const std::string& prompt, std::vector<PickOption> options, std::function<void(ScriptAccess&, int)> onPick) {
    if (options.size() == 1) {
        onPick(a, 0);
        return;
    }
    a.pick(chooser, prompt, std::move(options), std::move(onPick), false);
}

// "Freeze a Landscape in this Lane": one of the two Landscapes of the Lane (only unfrozen ones can be chosen).
// The player picks (a "you may" is optional); a lone option of a mandatory choice is taken without asking.
void freezeInLane(ScriptAccess& a, int chooser, int side, int lane, const std::string& title, bool optional) {
    std::vector<Target> spots;
    std::vector<PickOption> options;
    for (const Target& t : landscapesOfLane(a.g, side, lane)) {
        if (a.g.player(t.side).lanes[us(t.lane)].frozen) continue;
        spots.push_back(t);
        options.push_back(PickOption{landscapeLabel(a.g, chooser, t.side, t.lane), -1, a.opponents(chooser, t.side) ? 5 : -1});
    }
    if (spots.empty()) {
        a.say(title + ": os Terrenos desta faixa já estão congelados.");
        return;
    }
    auto apply = [spots, title](ScriptAccess& x, int i) {
        x.say(title + " congela um Terreno.");
        x.freezeLandscape(spots[us(i)].side, spots[us(i)].lane);
    };
    if (optional) a.pick(chooser, title + ": você pode congelar um Terreno desta faixa", std::move(options), apply, true);
    else choose(a, chooser, title + ": escolha o Terreno desta faixa que será congelado", std::move(options), apply);
}

// Discards the first card of `seat`'s hand with this id and at least this printed cost (the hand may have changed while the choice waited).
void discardById(ScriptAccess& a, int seat, int cardId, int minCost) {
    const auto& hand = a.player(seat).hand;
    for (int i = 0; i < static_cast<int>(hand.size()); ++i) {
        if (hand[us(i)].id == cardId && printedCost(hand[us(i)]) >= minCost) {
            a.discardFromHand(seat, i);
            return;
        }
    }
}

// "<victim> may discard a card [with cost minCost or greater]. If they do not, <penalty>." The victim decides; with nothing to discard the penalty happens.
void mayDiscardOr(ScriptAccess& a, int victim, int minCost, const std::string& title, int botBase, std::function<void(ScriptAccess&)> penalty) {
    std::vector<PickOption> options;
    std::vector<int> ids;
    for (const Card& c : a.player(victim).hand) {
        if (printedCost(c) < minCost) continue;
        options.push_back(PickOption{c.displayName() + " (custo " + std::to_string(printedCost(c)) + ")", c.id, botBase - keepValue(c)});
        ids.push_back(c.id);
    }
    if (options.empty()) {
        a.say(a.name(victim) + " não tem carta para descartar.");
        penalty(a);
        return;
    }
    a.pick(victim, title + ": descarte uma carta" + (minCost > 0 ? " com custo " + std::to_string(minCost) + " ou maior" : std::string()) + " ou sofra o efeito",
           std::move(options), [victim, ids, minCost](ScriptAccess& x, int i) { discardById(x, victim, ids[us(i)], minCost); }, true, penalty);
}

// "Heal exactly 1 HP (Max 25)": the printed cap is part of the text.
void healOneHp(ScriptAccess& a, int side, const std::string& title) {
    if (a.player(side).hp >= 25) {
        a.say(title + ": " + a.name(side) + " já está com 25 PV (máximo).");
        return;
    }
    a.healPlayer(side, 1);
}

CardScript passiveHero(const std::string& name) {
    CardScript s;
    // A Hero script that is not used from the player bar says why (see ScriptAccess::heroCanUse).
    s.heroCanUse = [name](const Game&, int) { return ActionResult{false, name + ": habilidade passiva, age sozinha."}; };
    return s;
}

ScriptActivation floopCost() { return ScriptActivation{true, 0, 0, 0}; }
ScriptActivation actionCost(int n) { return ScriptActivation{false, 0, 0, n}; }

// ---------------------------------------------------------------- Heroes

void heroes(CardScripts& scripts) {
    // 162 Ice King: "The first time one of your Creatures attacks your opponent during your turn, it has +1 ATK."
    // Interpretation: "attacks your opponent" = the attack hits the opponent (the Lane in front of the attacker has no Creature), like the
    // rulebook's "attack the opponent instead of the Creature". The first such attack each turn gets +1 ATK (before the damage is computed).
    CardScript king = passiveHero("Rei Gelado");
    king.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != Where::Hero || e.kind != Kind::AttackDeclared || e.side != src.side || a.active() != src.side) return;
        if (!validLane(e.lane) || !validLane(e.otherLane) || !a.alive(e.other) || !a.opponents(src.side, e.other)) return;
        if (a.lane(e.other, e.otherLane).creature || !a.lane(src.side, e.lane).creature) return;   // it attacks a Creature, not the opponent
        int& last = a.player(src.side).tags["_rei_gelado"];   // the turn of the last bonus
        if (last == a.turn()) return;
        last = a.turn();
        a.say("Rei Gelado: " + a.lane(src.side, e.lane).creature->displayName() + " ataca o oponente pela primeira vez neste turno e ganha +1 ATQ.");
        a.buffThisTurn(src.side, e.lane, 1);
    };
    scripts.add(162, std::move(king));

    // 163 Marceline: "Your Creatures with 5 or more damage on them have +1 ATK."
    CardScript marceline = passiveHero("Marceline");
    marceline.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
        if (!wantAtk || src.where != Where::Hero || side != src.side) return 0;
        return g.player(side).lanes[us(lane)].damage >= 5 ? 1 : 0;
    };
    scripts.add(163, std::move(marceline));
}

// ---------------------------------------------------------------- Creatures

// 165 Ban-She Princess / 166 Ban-She Queen: "When SELF enters play, you may remove a token from an adjacent Landscape."
// Interpretation: the only token a Landscape can hold in this game is the frozen token, so "a token" is a frozen token.
CardScript banShe() {
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        std::vector<int> lanes;
        std::vector<PickOption> options;
        for (const int d : {-1, 1}) {
            const int i = lane + d;
            if (!validLane(i) || !a.lane(side, i).frozen) continue;
            lanes.push_back(i);
            options.push_back(PickOption{landscapeLabel(a.g, side, side, i) + ": remover o marcador de congelado", -1, 5});
        }
        if (options.empty()) return;
        const std::string name = a.lane(side, lane).creature ? a.lane(side, lane).creature->displayName() : std::string("Ban-She");
        a.pick(side, name + ": você pode remover um marcador de um Terreno adjacente", std::move(options),
               [side, lanes, name](ScriptAccess& x, int i) {
                   x.say(name + " remove o marcador de congelado da faixa " + std::to_string(lanes[us(i)] + 1) + ".");
                   x.thawLandscape(side, lanes[us(i)]);
               },
               true);
    };
    return s;
}

void creatures(CardScripts& scripts) {
    scripts.add(165, banShe());
    scripts.add(166, banShe());

    // 167 Boarder Collie: "FLOOP >>> Move Boarder Collie to any of your empty Landscapes. If either Landscape in that Lane is frozen, gain 1 action."
    {
        CardScript s;
        s.activation = floopCost();
        s.activatedSpecs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::EmptyFriendlyLane, std::nullopt, "Colie Fronteiro: escolha um dos seus Terrenos vazios"}};
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& t) {
            if (t.empty() || !t[0].isLandscape || t[0].side != side || !validLane(t[0].lane)) return;
            const int to = t[0].lane;
            if (to == lane || a.lane(side, to).creature) return;
            a.moveCreature(side, lane, to);
            bool frozen = false;   // "either Landscape in that Lane": the owner's one or the opposing one
            for (const Target& l : landscapesOfLane(a.g, side, to)) frozen = frozen || a.g.player(l.side).lanes[us(l.lane)].frozen;
            if (frozen && a.active() == side) {
                a.say("Colie Fronteiro: há um Terreno congelado nesta faixa, " + a.name(side) + " ganha 1 Ação.");
                a.actionsLeft() += 1;
            }
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (g.player(self).lanes[us(i)].creature) continue;
                for (const Target& l : landscapesOfLane(g, self, i)) {
                    if (g.player(l.side).lanes[us(l.lane)].frozen) return true;
                }
            }
            return false;
        };
        scripts.add(167, std::move(s));
    }

    // 168 Bog Ban-She Angel: "Pay 1 action >>> Move all damage on this Creature to target Creature."
    {
        CardScript s;
        s.activation = actionCost(1);
        s.activatedSpecs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Anjo Ban-She do Pântano: escolha a Criatura que receberá todo o dano desta"}};
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& t) {
            if (t.empty() || !validLane(t[0].lane) || !a.lane(t[0].side, t[0].lane).creature) return;
            Lane& from = a.lane(side, lane);
            Lane& to = a.lane(t[0].side, t[0].lane);
            const int n = from.damage;
            if (n <= 0 || (t[0].side == side && t[0].lane == lane)) {
                a.say("Anjo Ban-She do Pântano: não há dano para mover.");
                return;
            }
            from.damage = 0;   // the damage tokens are moved, not healed and dealt again: nothing prevents or reacts to a move
            to.damage += n;
            a.emit(GameEvent::Type::Heal, side, lane, n);
            a.emit(GameEvent::Type::Damage, t[0].side, t[0].lane, n);
            a.say("Anjo Ban-She do Pântano move " + std::to_string(n) + " de dano para " + to.creature->displayName() + ".");
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return g.player(self).lanes[us(lane)].damage >= 3 && spareAction(g, self); };
        scripts.add(168, std::move(s));
    }

    // 169 Bog Bum: "If Bog Bum leaves play while ready, each opponent discards a random card."
    {
        CardScript s;
        s.onLeave = [](ScriptAccess& a, int side, int, const Card& card) {
            if (!a.leftWhileReady()) return;
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || !a.opponents(side, seat) || a.player(seat).hand.empty()) continue;
                const int i = static_cast<int>(a.rng()() % a.player(seat).hand.size());
                a.say(card.displayName() + ": " + a.name(seat) + " descarta uma carta aleatória.");
                a.discardFromHand(seat, i);
            }
        };
        scripts.add(169, std::move(s));
    }

    // 170 Bog Frog Bomb: "If Bog Frog Bomb leaves play while ready, deal 2 damage to each opposing Creature."
    {
        CardScript s;
        s.onLeave = [](ScriptAccess& a, int side, int, const Card& card) {
            if (!a.leftWhileReady()) return;
            a.say(card.displayName() + " explode: 2 de dano em cada Criatura adversária.");
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || !a.opponents(side, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) a.damageCreature(seat, i, 2, side);
            }
        };
        scripts.add(170, std::move(s));
    }

    // 172 Cottonpult: "FLOOP >>> Deal 1 damage to target Creature. If Cottonpult has 5 or more damage on it, ready it and heal 1 damage."
    {
        CardScript s;
        s.activation = floopCost();
        s.activatedSpecs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Catapulta de Algodão: escolha a Criatura que recebe 1 de dano"}};
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& t) {
            if (!t.empty()) a.damageCreature(t[0].side, t[0].lane, 1, side);
            Lane& l = a.lane(side, lane);
            if (!l.creature || l.damage < 5) return;
            l.exhausted = false;   // "ready it": it can use its Floop (or fight) again
            l.flooped = false;
            a.say(l.creature->displayName() + " tem 5 ou mais de dano: fica pronta e cura 1 de dano.");
            a.healCreature(side, lane, 1);
        };
        scripts.add(172, std::move(s));
    }

    // 173 Dr. Stuffenstein: "FLOOP >>> Heal 2 damage from a Creature on an adjacent Landscape. If Dr. Stuffenstein has 5 or more damage on it,
    // heal 2 damage from each of your Creatures instead."
    {
        CardScript s;
        s.activation = floopCost();
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (g.player(side).lanes[us(lane)].damage >= 5) return std::nullopt;
            for (const int d : {-1, 1}) {
                if (validLane(lane + d) && g.player(side).lanes[us(lane + d)].creature) return std::nullopt;
            }
            return std::string("Dr. Stuffenstein: não há Criatura em um Terreno adjacente.");
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            if (a.lane(side, lane).damage >= 5) {
                a.say("Dr. Stuffenstein tem 5 ou mais de dano: cura 2 de dano de cada Criatura de " + a.name(side) + ".");
                for (int i = 0; i < config::kLaneCount; ++i) {
                    if (a.lane(side, i).creature) a.healCreature(side, i, 2);
                }
                return;
            }
            std::vector<int> lanes;
            std::vector<PickOption> options;
            for (const int d : {-1, 1}) {
                const int i = lane + d;
                if (!validLane(i) || !a.lane(side, i).creature) continue;
                lanes.push_back(i);
                options.push_back(PickOption{creatureLabel(a.g, side, side, i), a.lane(side, i).creature->id, a.lane(side, i).damage});
            }
            choose(a, side, "Dr. Stuffenstein: escolha a Criatura (em um Terreno adjacente) que será curada em 2", std::move(options),
                   [side, lanes](ScriptAccess& x, int i) { x.healCreature(side, lanes[us(i)], 2); });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            for (const Lane& l : g.player(self).lanes) {
                if (l.creature && l.damage > 0) return true;
            }
            return false;
        };
        scripts.add(173, std::move(s));
    }

    // 174 Emperor Penguin: "Creatures on frozen Landscapes have -1 ATK." (every Creature, its own included, on a Lane whose Landscape is frozen)
    {
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource&, int side, int lane, bool wantAtk) { return wantAtk && g.player(side).lanes[us(lane)].frozen ? -1 : 0; };
        scripts.add(174, std::move(s));
    }

    // 175 Fly Swatter: "FLOOP >>> Each opponent discards a card with cost O or reveals a hand with none." ("O" is a zero: cost 0, the printed cost.)
    {
        CardScript s;
        s.activation = floopCost();
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            for (int step = 1; step <= a.playerCount(); ++step) {
                const int seat = (side + step) % a.playerCount();
                if (!a.alive(seat) || !a.opponents(side, seat)) continue;
                std::vector<PickOption> options;
                std::vector<int> ids;
                std::string names;
                for (const Card& c : a.player(seat).hand) {
                    names += (names.empty() ? "" : ", ") + c.displayName();
                    if (printedCost(c) != 0) continue;
                    options.push_back(PickOption{c.displayName(), c.id, 100 - keepValue(c)});
                    ids.push_back(c.id);
                }
                if (options.empty()) {
                    a.say("Mata-Moscas: " + a.name(seat) + " não tem carta de custo 0 e revela a mão: " + (names.empty() ? std::string("(vazia)") : names) + ".");
                    continue;
                }
                choose(a, seat, "Mata-Moscas: descarte uma carta de custo 0", std::move(options),
                       [seat, ids](ScriptAccess& x, int i) { discardById(x, seat, ids[us(i)], 0); });
            }
        };
        scripts.add(175, std::move(s));
    }

    // 176 Frost Dragon: "Pay 1 action >>> Freeze a Landscape in this Lane."
    {
        CardScript s;
        s.activation = actionCost(1);
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (laneHasUnfrozenLandscape(g, side, lane)) return std::nullopt;
            return std::string("Dragão de Gelo: os Terrenos desta faixa já estão congelados.");
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) { freezeInLane(a, side, side, lane, "Dragão de Gelo", false); };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return laneHasUnfrozenOpposingLandscape(g, self, lane) && spareAction(g, self); };
        scripts.add(176, std::move(s));
    }

    // 177 Frozen Fish: "When Frozen Fish deals damage to a Creature, you may freeze a Landscape in this Lane." (combat damage, to a Creature)
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature || e.kind != Kind::CombatDamage || e.side != src.side || e.lane != src.lane) return;
            freezeInLane(a, src.side, src.side, src.lane, "Peixe Congelado", true);
        };
        scripts.add(177, std::move(s));
    }

    // 181 Icemeister: "At the start of your turn, deal 1 damage to each Creature on a frozen Landscape."
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature || e.kind != Kind::TurnStarted || e.side != src.side) return;
            std::vector<Target> hit;
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    if (a.lane(seat, i).creature && a.lane(seat, i).frozen) hit.push_back(creatureTarget(seat, i));
                }
            }
            if (hit.empty()) return;
            a.say("Icemeister: 1 de dano em cada Criatura sobre um Terreno congelado.");
            for (const Target& t : hit) a.damageCreature(t.side, t.lane, 1, src.side);
        };
        scripts.add(181, std::move(s));
    }

    // 182 Man-Witch: "When an opponent discards a card, deal 1 damage to them."
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature || e.kind != Kind::CardDiscarded || !a.alive(e.side) || !a.opponents(src.side, e.side)) return;
            a.say("Homem-Bruxa: " + a.name(e.side) + " descartou uma carta e sofre 1 de dano.");
            a.damagePlayer(e.side, 1, src.side);
        };
        scripts.add(182, std::move(s));
    }

    // 183 Music Mallard: "FLOOP >>> Draw a card. If Music Mallard has 5 or more damage on it, draw an additional card."
    {
        CardScript s;
        s.activation = floopCost();
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.drawCards(side, 1);
            if (a.lane(side, lane).creature && a.lane(side, lane).damage >= 5) {
                a.say("Pato Músico tem 5 ou mais de dano: compra uma carta adicional.");
                a.drawCards(side, 1);
            }
        };
        scripts.add(183, std::move(s));
    }

    // 185 Reign Deer: "FLOOP >>> Draw a card for each frozen Landscape." (every frozen Landscape in play)
    {
        CardScript s;
        s.activation = floopCost();
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const int n = frozenCount(a.g);
            if (n == 0) {
                a.say("Rena Reinante: não há Terreno congelado.");
                return;
            }
            a.drawCards(side, n);
        };
        s.botWantsActivation = [](const Game& g, int, int, bool) { return frozenCount(g) > 0; };
        scripts.add(185, std::move(s));
    }

    // 186 Slay Rider: "FLOOP >>> Deal 3 damage to target Creature on a frozen Landscape."
    // The target is chosen when the ability resolves (a list of the Creatures on frozen Landscapes): a TargetSpec cannot name that restriction.
    {
        CardScript s;
        s.activation = floopCost();
        s.activationCheck = [](const Game& g, int side, int, bool) -> std::optional<std::string> {
            if (!creatureTargets(g, side, true).empty()) return std::nullopt;
            return std::string("Cavaleiro do Trenó: não há Criatura sobre um Terreno congelado.");
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            std::vector<Target> targets = creatureTargets(a.g, side, true);
            std::vector<PickOption> options;
            for (const Target& t : targets) {
                const Lane& l = a.lane(t.side, t.lane);
                const int left = a.effectiveDefense(t.side, t.lane) - l.damage;
                const int score = a.opponents(side, t.side) ? 10 + a.effectiveAttack(t.side, t.lane) + (left <= 3 ? 30 : 0) : -100;
                options.push_back(PickOption{creatureLabel(a.g, side, t.side, t.lane), l.creature->id, score});
            }
            choose(a, side, "Cavaleiro do Trenó: escolha a Criatura (em Terreno congelado) que recebe 3 de dano", std::move(options),
                   [side, targets](ScriptAccess& x, int i) { x.damageCreature(targets[us(i)].side, targets[us(i)].lane, 3, side); });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            for (const Target& t : creatureTargets(g, self, true)) {
                if (g.opponents(self, t.side)) return true;
            }
            return false;
        };
        scripts.add(186, std::move(s));
    }

    // 187 Snow Angel: "FLOOP >>> Heal 1 damage from each of your Creatures for each frozen Landscape."
    {
        CardScript s;
        s.activation = floopCost();
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const int n = frozenCount(a.g);
            if (n == 0) {
                a.say("Anjo da Neve: não há Terreno congelado.");
                return;
            }
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (a.lane(side, i).creature) a.healCreature(side, i, n);
            }
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            if (frozenCount(g) == 0) return false;
            for (const Lane& l : g.player(self).lanes) {
                if (l.creature && l.damage > 0) return true;
            }
            return false;
        };
        scripts.add(187, std::move(s));
    }

    // 188 Snow Bunny: "Destroy Snow Bunny >>> Freeze target Landscape." (the cost is destroying it; no Floop, usable on the turn it enters)
    {
        CardScript s;
        s.activation = ScriptActivation{false, 0, 0, 0};
        s.activatedSpecs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyLandscape, std::nullopt, "Coelho da Neve: escolha o Terreno que será congelado"}};
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& t) {
            a.say("Coelho da Neve é destruído como custo da habilidade.");
            a.destroyCreature(side, lane);
            if (!t.empty() && t[0].isLandscape && validLane(t[0].lane) && a.alive(t[0].side)) a.freezeLandscape(t[0].side, t[0].lane);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {   // only when it is about to die anyway
            const Lane& l = g.player(self).lanes[us(lane)];
            return l.creature && l.damage >= g.effectiveDefense(self, lane) - 2 && !botFreezeTargets(g, self).empty();
        };
        scripts.add(188, std::move(s));
    }

    // 191 Sprucy Lucy: "+1 ATK for each frozen Landscape." (every frozen Landscape in play)
    {
        CardScript s;
        s.statSelf = [](const Game& g, int, int, bool wantAtk) { return wantAtk ? frozenCount(g) : 0; };
        scripts.add(191, std::move(s));
    }

    // 192 Unicyclops: "At the start of your turn, each player draws a card and then discards a card."
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature || e.kind != Kind::TurnStarted || e.side != src.side) return;
            a.say("Unicíclope: cada jogador compra uma carta e depois descarta uma carta.");
            for (int step = 0; step < a.playerCount(); ++step) {
                const int who = (src.side + step) % a.playerCount();
                if (a.alive(who)) a.drawCards(who, 1);
            }
            for (int step = 0; step < a.playerCount(); ++step) {
                const int who = (src.side + step) % a.playerCount();
                if (!a.alive(who)) continue;
                PendingChoice c;
                c.kind = PendingChoice::Kind::Discard;
                c.player = who;
                c.count = 1;
                c.prompt = "Unicíclope: descarte uma carta";
                a.pushChoice(c);
            }
        };
        scripts.add(192, std::move(s));
    }
}

// ---------------------------------------------------------------- Spells

void spells(CardScripts& scripts) {
    // 193 Black Hole Pendant: "Target Creature has +X ATK this turn, where X is the number of different Landscape types your opponent controls."
    // Interpretation: "your opponent" is the opponent the engine uses for a player-wide effect (the only one in a duel; the next player otherwise).
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Pingente de Buraco Negro: escolha a Criatura que ganha +X ATQ neste turno"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& t) {
            if (t.empty()) return;
            const int x = differentLandscapeTypes(a.g, a.opponentOf(actor));
            a.say("Pingente de Buraco Negro: o oponente controla " + std::to_string(x) + " tipo(s) diferente(s) de Terreno.");
            a.buffThisTurn(t[0].side, t[0].lane, x);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.openingRestricted() || differentLandscapeTypes(g, g.opposingLane(self, config::kLaneCount - 1).side) < 2) return std::nullopt;
            int best = -1;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = g.player(self).lanes[us(i)];
                if (l.creature && !l.exhausted && (best < 0 || g.effectiveAttack(self, i) > g.effectiveAttack(self, best))) best = i;
            }
            if (best < 0) return std::nullopt;
            return std::vector<Target>{creatureTarget(self, best)};
        };
        scripts.add(193, std::move(s));
    }

    // 194 Blood Bath: "Target opponent may discard a card with cost 2 or greater. If they do not, deal 5 damage to them."
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Banho de Sangue: escolha o oponente"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& t) {
            if (t.empty() || !t[0].isPlayer) return;
            const int victim = t[0].side;
            const int base = a.player(victim).hp <= 10 ? 100 : -1;   // the bot pays the card only when 5 damage would hurt
            mayDiscardOr(a, victim, 2, "Banho de Sangue", base, [actor, victim](ScriptAccess& x) { x.damagePlayer(victim, 5, actor); });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (g.alive(seat) && g.opponents(self, seat)) return std::vector<Target>{playerTarget(seat)};
            }
            return std::nullopt;
        };
        scripts.add(194, std::move(s));
    }

    // 195 Blood Transfusion: "Remove a card in any player's discard pile from the game. Heal target Creature X damage, where X is the cost of the removed card."
    // The Creature is the target of the Spell; the card is chosen from all the discard piles when the Spell resolves (the Spell itself is not in a pile yet).
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Transfusão de Sangue: escolha a Criatura que será curada"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& t) {
            if (t.empty()) return;
            struct Slot { int side, index, id; };
            std::vector<Slot> slots;
            std::vector<PickOption> options;
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat)) continue;
                const auto& pile = a.player(seat).discard;
                for (int i = 0; i < static_cast<int>(pile.size()); ++i) {
                    slots.push_back({seat, i, pile[us(i)].id});
                    options.push_back(PickOption{"Custo " + std::to_string(printedCost(pile[us(i)])) + " · " + (seat == actor ? std::string("seu descarte") : "descarte de " + a.name(seat)),
                                                 pile[us(i)].id, printedCost(pile[us(i)]) * 2 + (a.opponents(actor, seat) ? 1 : 0)});
                }
            }
            if (options.empty()) {
                a.say("Transfusão de Sangue: não há carta em nenhuma pilha de descarte; a cura é de 0.");
                return;
            }
            const Target target = t[0];
            auto apply = [slots, target](ScriptAccess& x, int i) {
                const Slot sl = slots[us(i)];
                auto& pile = x.player(sl.side).discard;
                int at = sl.index;
                if (at >= static_cast<int>(pile.size()) || pile[us(at)].id != sl.id) {   // the pile changed while the choice waited: find the card again
                    at = -1;
                    for (int k = static_cast<int>(pile.size()) - 1; k >= 0; --k) {
                        if (pile[us(k)].id == sl.id) { at = k; break; }
                    }
                }
                if (at < 0) return;
                const Card removed = pile[us(at)];
                pile.erase(pile.begin() + at);
                x.player(sl.side).removedFromGame.push_back(removed);   // out of the game for good (a zone of its own, never returned by any effect)
                const int amount = printedCost(removed);
                x.say("Transfusão de Sangue remove " + removed.displayName() + " do jogo (custo " + std::to_string(amount) + ").");
                if (x.lane(target.side, target.lane).creature) x.healCreature(target.side, target.lane, amount);
            };
            choose(a, actor, "Transfusão de Sangue: escolha a carta (de qualquer descarte) que será removida do jogo", std::move(options), apply);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            bool anyCost = false;
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                for (const Card& c : g.player(seat).discard) anyCost = anyCost || printedCost(c) >= 2;
            }
            int best = -1;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = g.player(self).lanes[us(i)];
                if (l.creature && l.damage >= 3 && (best < 0 || l.damage > g.player(self).lanes[us(best)].damage)) best = i;
            }
            if (!anyCost || best < 0) return std::nullopt;
            return std::vector<Target>{creatureTarget(self, best)};
        };
        scripts.add(195, std::move(s));
    }

    // 196 Bums Away!: "Target opponent may discard a card. If they do not, deal 2 damage to each of their Creatures."
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Fora, Mendigos!: escolha o oponente"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& t) {
            if (t.empty() || !t[0].isPlayer) return;
            const int victim = t[0].side;
            int creatures = 0;
            for (int i = 0; i < config::kLaneCount; ++i) creatures += a.lane(victim, i).creature ? 1 : 0;
            const int base = creatures >= 2 ? 100 : -1;   // the bot gives up a card to save two or more Creatures
            mayDiscardOr(a, victim, 0, "Fora, Mendigos!", base, [actor, victim](ScriptAccess& x) {
                x.say("Fora, Mendigos!: 2 de dano em cada Criatura de " + x.name(victim) + ".");
                for (int i = 0; i < config::kLaneCount; ++i) x.damageCreature(victim, i, 2, actor);
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat) || !g.opponents(self, seat)) continue;
                int creatures = 0;
                for (const Lane& l : g.player(seat).lanes) creatures += l.creature ? 1 : 0;
                if (creatures >= 2) return std::vector<Target>{playerTarget(seat)};
            }
            return std::nullopt;
        };
        scripts.add(196, std::move(s));
    }

    // 197 Freeze Ray: "Freeze target Landscape, then draw a card."
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyLandscape, std::nullopt, "Raio Congelante: escolha o Terreno que será congelado"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& t) {
            if (!t.empty() && t[0].isLandscape) a.freezeLandscape(t[0].side, t[0].lane);
            a.drawCards(actor, 1);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            const auto targets = botFreezeTargets(g, self);
            if (targets.empty()) return std::nullopt;
            return std::vector<Target>{targets.front()};
        };
        scripts.add(197, std::move(s));
    }

    // 198 Freezing Point: "Freeze each of your opponent's Landscapes." (every Landscape of every opposing player)
    {
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || !a.opponents(actor, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) a.freezeLandscape(seat, i);
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (botFreezeTargets(g, self).size() < 3) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(198, std::move(s));
    }

    // 199 Frosty Frolic: "Target player discards 1 card from their hand for each frozen Landscape they control."
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::Player, std::nullopt, "Brincadeira Gelada: escolha o jogador que descarta"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>& t) {
            if (t.empty() || !t[0].isPlayer) return;
            const int victim = t[0].side;
            const int n = frozenCount(a.g, victim);
            if (n == 0) {
                a.say("Brincadeira Gelada: " + a.name(victim) + " não controla Terreno congelado.");
                return;
            }
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = victim;
            c.count = n;
            c.prompt = "Brincadeira Gelada: descarte " + std::to_string(n) + " carta(s) da mão";
            a.pushChoice(c);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (g.alive(seat) && g.opponents(self, seat) && frozenCount(g, seat) >= 2 && !g.player(seat).hand.empty()) return std::vector<Target>{playerTarget(seat)};
            }
            return std::nullopt;
        };
        scripts.add(199, std::move(s));
    }

    // 200 Frozen Heart: "Deal 1 damage to target Creature. If that Creature is on a frozen Landscape, deal 3 damage instead."
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Coração Congelado: escolha a Criatura (3 de dano se estiver em Terreno congelado, senão 1)"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& t) {
            if (t.empty() || !a.lane(t[0].side, t[0].lane).creature) return;
            const bool frozen = a.lane(t[0].side, t[0].lane).frozen;
            a.damageCreature(t[0].side, t[0].lane, frozen ? 3 : 1, actor);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            std::optional<Target> best;
            int bestScore = 0;
            for (const Target& t : creatureTargets(g, self, false)) {
                if (!g.opponents(self, t.side)) continue;
                const Lane& l = g.player(t.side).lanes[us(t.lane)];
                const int left = g.effectiveDefense(t.side, t.lane) - l.damage;
                const int dmg = l.frozen ? 3 : 1;
                const int score = (dmg >= left ? 50 : 0) + (l.frozen ? 10 : 0) + g.effectiveAttack(t.side, t.lane);
                if (score > bestScore && (dmg >= left || l.frozen)) {
                    bestScore = score;
                    best = t;
                }
            }
            if (!best) return std::nullopt;
            return std::vector<Target>{*best};
        };
        scripts.add(200, std::move(s));
    }

    // 201 Pentaid: "Heal exactly 5 damage from target Creature you control (no more and no less)."
    // The Creature must have at least 5 damage (otherwise exactly 5 cannot be healed), so the Spell cannot be played without such a Creature
    // and the target is chosen from the Creatures that qualify when it resolves.
    {
        CardScript s;
        s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
            for (const Lane& l : g.player(side).lanes) {
                if (l.creature && l.damage >= 5) return std::nullopt;
            }
            return std::string("Pentaid: você precisa controlar uma Criatura com 5 ou mais de dano (a cura é de exatamente 5).");
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            std::vector<int> lanes;
            std::vector<PickOption> options;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = a.lane(actor, i);
                if (!l.creature || l.damage < 5) continue;
                lanes.push_back(i);
                options.push_back(PickOption{creatureLabel(a.g, actor, actor, i), l.creature->id, l.damage});
            }
            choose(a, actor, "Pentaid: escolha a Criatura sua que cura exatamente 5 de dano", std::move(options), [actor, lanes](ScriptAccess& x, int i) {
                const int lane = lanes[us(i)];
                if (x.lane(actor, lane).creature && x.lane(actor, lane).damage >= 5) x.healCreature(actor, lane, 5);
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (const Lane& l : g.player(self).lanes) {
                if (l.creature && l.damage >= 5) return std::vector<Target>{};
            }
            return std::nullopt;
        };
        scripts.add(201, std::move(s));
    }

    // 202 Snow Way: "Freeze 2 target Landscapes." (two different Landscapes: the rules refuse the same Landscape twice)
    {
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::AnyLandscape, std::nullopt, "Snow Way: escolha o primeiro Terreno a congelar"},
                         TargetSpec{TargetKind::AnyLandscape, std::nullopt, "Snow Way: escolha o segundo Terreno a congelar"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>& t) {
            for (const Target& target : t) {
                if (target.isLandscape) a.freezeLandscape(target.side, target.lane);
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            const auto targets = botFreezeTargets(g, self);
            if (targets.size() < 2) return std::nullopt;
            return std::vector<Target>{targets[0], targets[1]};
        };
        scripts.add(202, std::move(s));
    }
}

// ---------------------------------------------------------------- Buildings

void buildings(CardScripts& scripts) {
    // 203 Auto-Plucker: "FLOOP >>> Heal or deal 1 damage to your Creature in this Lane." (the player chooses which)
    {
        CardScript s;
        s.activation = floopCost();
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (g.player(side).lanes[us(lane)].creature) return std::nullopt;
            return std::string("Depenador Automático: não há Criatura sua nesta faixa.");
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const Lane& l = a.lane(side, lane);
            if (!l.creature) return;
            const int id = l.creature->id;
            const int damage = l.damage;
            const int left = a.effectiveDefense(side, lane) - damage;
            std::vector<PickOption> options{PickOption{"Curar 1 de dano", id, damage > 0 ? 10 : 0},
                                            PickOption{"Causar 1 de dano", id, left <= 1 ? -10 : (damage == 4 ? 12 : 1)}};
            a.pick(side, "Depenador Automático: curar ou causar 1 de dano à sua Criatura nesta faixa", std::move(options),
                   [side, lane, id](ScriptAccess& x, int i) {
                       if (!x.lane(side, lane).creature || x.lane(side, lane).creature->id != id) return;
                       if (i == 0) x.healCreature(side, lane, 1);
                       else x.damageCreature(side, lane, 1, side);
                   },
                   false);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return g.player(self).lanes[us(lane)].damage > 0; };
        scripts.add(203, std::move(s));
    }

    // 204 Cardboard Mansion: "Cardboard Mansion costs 1 less to play for every 5 cards in your discard pile. FLOOP >>> Gain 1 action."
    {
        CardScript s;
        s.selfCostReduction = [](const Game& g, int player, const Card&) { return static_cast<int>(g.player(player).discard.size()) / 5; };
        s.activation = floopCost();
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            if (a.active() != side) return;
            a.say("Mansão de Papelão: " + a.name(side) + " ganha 1 Ação.");
            a.actionsLeft() += 1;
        };
        scripts.add(204, std::move(s));
    }

    // 205 Crystal Palace: "When a Landscape in this Lane becomes frozen, deal 2 damage to target Creature." (either Landscape of the Lane)
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Building || e.kind != Kind::LandscapeFrozen || !validLane(src.lane)) return;
            bool here = false;
            for (const Target& t : landscapesOfLane(a.g, src.side, src.lane)) here = here || (t.side == e.side && t.lane == e.lane);
            if (!here) return;
            const std::vector<Target> targets = creatureTargets(a.g, src.side, false);
            std::vector<PickOption> options;
            for (const Target& t : targets) {
                const Lane& l = a.lane(t.side, t.lane);
                const bool enemy = a.opponents(src.side, t.side);
                const int left = a.effectiveDefense(t.side, t.lane) - l.damage;
                options.push_back(PickOption{creatureLabel(a.g, src.side, t.side, t.lane), l.creature->id,
                                             enemy ? 10 + a.effectiveAttack(t.side, t.lane) + (left <= 2 ? 30 : 0) : -50});
            }
            if (options.empty()) return;
            const int owner = src.side;
            choose(a, owner, "Palácio de Cristal: escolha a Criatura que recebe 2 de dano", std::move(options),
                   [owner, targets](ScriptAccess& x, int i) { x.damageCreature(targets[us(i)].side, targets[us(i)].lane, 2, owner); });
        };
        scripts.add(205, std::move(s));
    }

    // 206 Funeral Home: "When an opponent discards a card, your Creature in this Lane has +1 ATK until end of turn."
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Building || e.kind != Kind::CardDiscarded || !a.alive(e.side) || !a.opponents(src.side, e.side)) return;
            if (!validLane(src.lane) || !a.lane(src.side, src.lane).creature) return;
            a.say("Casa Funerária: " + a.lane(src.side, src.lane).creature->displayName() + " ganha +1 ATQ até o fim do turno.");
            a.buffThisTurn(src.side, src.lane, 1);
        };
        scripts.add(206, std::move(s));
    }

    // 207 Ice-olation Cell: "Creatures on frozen Landscapes in this Lane cannot attack or use abilities."
    // "In this Lane" = both positions of the Lane (the owner's and the opposing one); a Creature is "on" the Landscape of its own position.
    {
        CardScript s;
        s.actionBlocked = [](const Game& g, const ScriptSource& src, int side, int lane, bool attacking) -> std::optional<std::string> {
            if (src.where != Where::Building || !validLane(src.lane) || !g.player(side).lanes[us(lane)].frozen) return std::nullopt;
            const LanePosition opp = g.opposingLane(src.side, src.lane);
            const bool inLane = (side == src.side && lane == src.lane) || (side == opp.side && lane == opp.lane);
            if (!inLane) return std::nullopt;
            return std::string(attacking ? "Cela de Ice-olamento: uma Criatura sobre um Terreno congelado desta faixa não pode atacar."
                                         : "Cela de Ice-olamento: uma Criatura sobre um Terreno congelado desta faixa não pode usar habilidades.");
        };
        scripts.add(207, std::move(s));
    }

    // 208 Snow Business: "Pay 1 action >>> Freeze target Landscape in this Lane." (one of the two Landscapes of the Lane, chosen when it resolves)
    {
        CardScript s;
        s.activation = actionCost(1);
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (laneHasUnfrozenLandscape(g, side, lane)) return std::nullopt;
            return std::string("Negócios na Neve: os Terrenos desta faixa já estão congelados.");
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) { freezeInLane(a, side, side, lane, "Negócios na Neve", false); };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return laneHasUnfrozenOpposingLandscape(g, self, lane) && spareAction(g, self); };
        scripts.add(208, std::move(s));
    }

    // 209 The Big Hen House: "At the start of your turn, deal 1 or 2 damage to your Creature in this Lane, then you heal 1 HP (Max 25)."
    // Interpretation: the owner chooses 1 or 2 damage; with no Creature in this Lane the damage simply does not happen and the HP is still healed
    // ("then you heal" is not conditioned on the damage). "(Max 25)" caps the heal at 25 HP.
    {
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Building || e.kind != Kind::TurnStarted || e.side != src.side || !validLane(src.lane)) return;
            const int side = src.side;
            const int lane = src.lane;
            const Lane& l = a.lane(side, lane);
            if (!l.creature) {
                healOneHp(a, side, "O Grande Galinheiro");
                return;
            }
            const int id = l.creature->id;
            const int damage = l.damage;
            const int def = a.effectiveDefense(side, lane);
            std::vector<PickOption> options{PickOption{"1 de dano", id, damage + 1 >= def ? -10 : 3}, PickOption{"2 de dano", id, damage + 2 >= def ? -20 : 1}};
            a.pick(side, "O Grande Galinheiro: causar 1 ou 2 de dano à sua Criatura nesta faixa (depois você cura 1 PV)", std::move(options),
                   [side, lane, id](ScriptAccess& x, int i) {
                       if (x.lane(side, lane).creature && x.lane(side, lane).creature->id == id) x.damageCreature(side, lane, i == 0 ? 1 : 2, side);
                       healOneHp(x, side, "O Grande Galinheiro");
                   },
                   false);
        };
        scripts.add(209, std::move(s));
    }
}

} // namespace

void registerIceKingMarceline(CardScripts& scripts) {
    heroes(scripts);
    creatures(scripts);
    spells(scripts);
    buildings(scripts);
}

} // namespace cw
