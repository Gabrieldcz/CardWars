// Card scripts of the group FlameFern: Collector's Pack Flame Princess vs. Fern (cp7). See CardScripts.hpp for the hooks.
//
// Rules this box adds, and how the engine models them:
//  - Burn tokens (Lane::tags["burn"] on Creatures, Player::tags["burn"] on players): shared engine mechanic (ScriptAccess::burn / burnPlayer /
//    removeBurn, damage at the start of the owner's turn). Every burn written here passes the burning player as `actor` ("when YOU burn a Creature").
//  - Gobble (the five Cobnoblins) is an engine rule (Game::putIntoPlay): a replaced Gobble Creature goes under its replacement, which gains its
//    printed ATK / DEF and its tokens, damage included. The Cobnoblin scripts below only hold their FLOOP abilities.
//  - Whump is only a trait of the Armourdillos ("Your other Creatures with Whump cost 1 less": Polished Armourdillo): a card has it when its text starts with "Whump".
//
// Interpretations of printed text that can be read in more than one way:
//  - 789 Eloquent Armourdillo: "put an [ATTACK] on it" = on Eloquent Armourdillo itself (the replaced Creature has left play and cannot hold a token).
//  - 609 Flameingo Hotshot: "another Creature" = any Creature other than the burning one it attacks.
//  - 619 Herbal Hurlers: "deal damage" = combat damage dealt by a friendly Creature (to a Creature or to a player): the only damage the engine attributes to a Creature.
//  - 798 Ragepop Totem: "defeats another Creature" = the target Creature's combat damage leaves the Creature it hit with damage >= DEF (it dies right after).
//  - 801 Mossglen Retreat: the burn damage of the start of the turn is dealt before the Retreat's choice (the engine resolves burn first), so it can only
//    remove burn tokens that will hurt on the NEXT turn. Its "non-damage tokens" are the [ATTACK] tokens, the burn tokens and the frozen token of a Landscape.
//  - 579 / 795 Cobnoblins: the "non-damage tokens" of a Creature are its [ATTACK] and burn tokens.
//  - 718 Adored Cobnoblin: the discount has no "this turn": it waits (Player::tags["_adored"]) until the next Creature its player plays, even on a later turn.
//  - 786 Scorchstone Gateway / 788 Pyrovent Fortress / 780 Hot Wheel: the Creature is chosen when the ability resolves (a choice, not a target), so
//    the Floop / action is not wasted on an illegal target.
//  - 606 Flame Princess: the Hero cannot be used while no opposing Creature is in play (it would spend the once-per-game power on nothing).
//  - 605 Fern is passive: the Hero button only explains it. "The next Creature with cost 1" is decided by the PRINTED cost.
//  - 660 Refined Armourdillo: "a Creature with cost 2 or greater" is decided by the printed cost; "you may play it for free" is a cost of 0 (there is
//    never a reason to pay).
//  - 790 Gallant Armourdillo: "play the top card of your deck for free" is NOT optional (the choice cannot be declined); the card is skipped, and stays
//    on top, only when it has no legal Lane / target.
//
// Engine support these scripts rely on (all additive, written for this group): the attack that waits for "when X attacks" decisions and can be
// redirected (Game::fightWith / resolveAttack, ScriptAccess::redirectAttack*), burn on players, ScriptEvent::burnTokens / nth, the Gobble rule,
// ScriptAccess::enteredFromHand / enteredByReplacing / playTopOfDeckForFree, CardScript::attacksPlayerInstead.
#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

using Pos = LanePosition;

std::size_t us(int i) { return static_cast<std::size_t>(i); }

int burnOn(const Game& g, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    if (!l.creature) return 0;
    const auto it = l.tags.find("burn");
    return it == l.tags.end() ? 0 : it->second;
}

int totalBurn(const Game& g) {
    int n = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) n += burnOn(g, s, i);
    }
    return n;
}

bool friendly(const Game& g, int a, int b) { return a == b || g.teammates(a, b); }

bool creatureAt(const Game& g, int side, int lane) {
    return g.validSide(side) && lane >= 0 && lane < config::kLaneCount && g.alive(side) && g.player(side).lanes[us(lane)].creature.has_value();
}

// A Creature is "still there" after damage when it was not destroyed (state-based destruction is settled first by the caller).
bool alive(const Game& g, int side, int lane) {
    return creatureAt(g, side, lane) && g.player(side).lanes[us(lane)].damage < g.effectiveDefense(side, lane);
}

std::string nameAt(const Game& g, int side, int lane) {
    return creatureAt(g, side, lane) ? g.player(side).lanes[us(lane)].creature->displayName() : std::string("a criatura");
}

std::vector<Pos> allCreatures(const Game& g) {
    std::vector<Pos> out;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (g.player(s).lanes[us(i)].creature) out.push_back({s, i});
        }
    }
    return out;
}

// The Creatures standing in the Lane of (side, lane): the one there and the one in front of it.
std::vector<Pos> creaturesInLane(const Game& g, int side, int lane) {
    std::vector<Pos> out;
    if (creatureAt(g, side, lane)) out.push_back({side, lane});
    const LanePosition o = g.opposingLane(side, lane);
    if (creatureAt(g, o.side, o.lane)) out.push_back({o.side, o.lane});
    return out;
}

std::string describe(const Game& g, Pos p) {
    const Lane& l = g.player(p.side).lanes[us(p.lane)];
    std::string s = (l.creature ? l.creature->displayName() : std::string("?")) + " (" + g.player(p.side).name + ", faixa " + std::to_string(p.lane + 1);
    if (l.damage > 0) s += ", " + std::to_string(l.damage) + " de dano";
    if (const int b = burnOn(g, p.side, p.lane)) s += ", " + std::to_string(b) + " queimadura(s)";
    if (l.attackTokens > 0) s += ", " + std::to_string(l.attackTokens) + " [ATAQUE]";
    return s + ")";
}

// Bot score (the human decides by himself): how good it is for `chooser` to hurt that Creature with `power` damage.
int hurtScore(const Game& g, int chooser, Pos p, int power) {
    if (friendly(g, chooser, p.side)) return -1;
    const int left = g.effectiveDefense(p.side, p.lane) - g.player(p.side).lanes[us(p.lane)].damage;
    return 10 + g.effectiveAttack(p.side, p.lane) * 2 + (power >= left ? 20 : 0);
}

bool targetable(ScriptAccess& a, int actor, Pos p) {
    Target t;
    t.side = p.side;
    t.lane = p.lane;
    return a.legalTarget(TargetKind::AnyCreature, std::nullopt, actor, t);
}

// Asks `chooser` to choose one of the Creatures `cands` (`scores` are the bot's marks). A mandatory choice with a single candidate is taken
// without asking. An optional one ("you may ...") can be declined.
void chooseCreature(ScriptAccess& a, int chooser, const std::string& prompt, const std::vector<Pos>& cands, const std::vector<int>& scores, bool optional,
                    std::function<void(ScriptAccess&, Pos)> then) {
    if (cands.empty()) return;
    if (!optional && cands.size() == 1) {
        then(a, cands.front());
        return;
    }
    std::vector<PickOption> options;
    for (std::size_t i = 0; i < cands.size(); ++i) {
        const Lane& l = a.g.player(cands[i].side).lanes[us(cands[i].lane)];
        options.push_back(PickOption{describe(a.g, cands[i]), l.creature ? l.creature->id : -1, scores[i]});
    }
    a.pick(chooser, prompt, std::move(options), [cands, then](ScriptAccess& x, int index) { then(x, cands[us(index)]); }, optional);
}

Pos targetPos(const std::vector<Target>& t, std::size_t i) { return t.size() > i ? Pos{t[i].side, t[i].lane} : Pos{-1, -1}; }

bool isWhump(const Card& c) { return isWhumpCard(c); }

// ---------------------------------------------------------------- what the bot does with these cards (never the rules)

Target creatureTarget(Pos p) {
    Target t;
    t.side = p.side;
    t.lane = p.lane;
    return t;
}

int remainingDefense(const Game& g, Pos p) { return g.effectiveDefense(p.side, p.lane) - g.player(p.side).lanes[us(p.lane)].damage; }

// The opposing Creature that `power` damage hurts most: one it destroys (the strongest of them), else the strongest one (unless `needKill`).
std::optional<Pos> bestFoe(const Game& g, int self, int power, bool needKill) {
    std::optional<Pos> best;
    int bestScore = -1;
    for (const Pos p : allCreatures(g)) {
        if (!g.opponents(self, p.side) || g.player(p.side).lanes[us(p.lane)].shielded) continue;
        const bool kills = power >= remainingDefense(g, p);
        if (needKill && !kills) continue;
        const int score = (kills ? 100 : 0) + g.effectiveAttack(p.side, p.lane) * 5;
        if (score > bestScore) {
            bestScore = score;
            best = p;
        }
    }
    return best;
}

int foesBurning(const Game& g, int self) {
    int n = 0;
    for (const Pos p : allCreatures(g)) n += g.opponents(self, p.side) && burnOn(g, p.side, p.lane) > 0;
    return n;
}

// ---------------------------------------------------------------- Cobnoblins (Gobble is an engine rule)

// Cherished Cobnoblin: removes `left` more non-damage tokens from `from` (each one chosen by the player when there are two kinds), then puts
// that many [ATTACK] on `to`.
void cherishedStep(ScriptAccess& a, int chooser, Pos from, int left, int removed, Pos to) {
    const bool there = creatureAt(a.g, from.side, from.lane);
    const int attackTokens = there ? a.g.player(from.side).lanes[us(from.lane)].attackTokens : 0;
    const int burn = burnOn(a.g, from.side, from.lane);
    if (left <= 0 || attackTokens + burn == 0) {
        if (removed > 0 && creatureAt(a.g, to.side, to.lane)) a.addAttackTokens(to.side, to.lane, removed);
        return;
    }
    const auto take = [chooser, from, left, removed, to](ScriptAccess& x, bool attackToken) {
        if (attackToken) --x.lane(from.side, from.lane).attackTokens;
        else x.removeBurn(from.side, from.lane, 1);
        cherishedStep(x, chooser, from, left - 1, removed + 1, to);
    };
    if (attackTokens > 0 && burn > 0) {
        const bool own = friendly(a.g, chooser, from.side);
        a.pick(chooser, "Cobnoblin Estimado: que ficha remover?",
               {PickOption{"Remover uma ficha de [ATAQUE]", -1, own ? 0 : 2}, PickOption{"Remover uma ficha de queimadura", -1, own ? 2 : 0}},
               [take](ScriptAccess& x, int index) { take(x, index == 0); });
    } else {
        take(a, attackTokens > 0);
    }
}

void addCherished(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Cobnoblin Estimado: escolha a criatura de onde remover 1 ou 2 fichas que não são de dano"},
                                       TargetSpec{TargetKind::TeamCreature, std::nullopt, "Agora escolha a criatura aliada que recebe os [ATAQUE]"}};
    };
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
        const Pos from = targetPos(targets, 0), to = targetPos(targets, 1);
        if (!creatureAt(a.g, from.side, from.lane)) return;
        const int total = a.g.player(from.side).lanes[us(from.lane)].attackTokens + burnOn(a.g, from.side, from.lane);
        if (total == 0) {
            a.say("Cobnoblin Estimado: " + nameAt(a.g, from.side, from.lane) + " não tem fichas que não sejam de dano.");
            return;
        }
        if (total == 1) {
            cherishedStep(a, side, from, 1, 0, to);
            return;
        }
        a.pick(side, "Cobnoblin Estimado: remover 1 ou 2 fichas?", {PickOption{"Remover 1", -1, 1}, PickOption{"Remover 2", -1, 2}},
               [side, from, to](ScriptAccess& x, int index) { cherishedStep(x, side, from, index + 1, 0, to); });
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {   // only to turn burn tokens of my own Creatures into [ATTACK]
        for (const Pos p : allCreatures(g)) {
            if (!g.opponents(self, p.side) && burnOn(g, p.side, p.lane) > 0) return true;
        }
        return false;
    };
    scripts.add(579, std::move(s));
}

void addTreasured(CardScripts& scripts) {
    CardScript s;   // FLOOP >>> Draw a card.
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        a.say("Cobnoblin Valorizado: " + a.name(side) + " compra uma carta.");
        a.drawCards(side, 1);
    };
    scripts.add(675, std::move(s));
}

void addAdored(CardScripts& scripts) {
    CardScript s;   // FLOOP >>> Reduce the cost of the next Creature you play by 1.
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        ++a.player(side).tags["_adored"];
        a.say("Cobnoblin Adorado: a próxima criatura que " + a.name(side) + " jogar custa 1 a menos.");
    };
    // The discount outlives the Cobnoblin (it may be replaced by that very Creature): the script also runs "lingering", with side -1.
    s.lingering = true;
    s.costReduction = [](const Game& g, const ScriptSource& src, int player, const Card& card) {
        if (src.side != -1 || card.type != CardType::Creature || !g.validSide(player)) return 0;
        const auto& tags = g.player(player).tags;
        const auto it = tags.find("_adored");
        return it == tags.end() ? 0 : it->second;
    };
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.side != -1 || e.kind != ScriptEvent::Kind::CardPlayed || !e.card || e.card->type != CardType::Creature || !a.g.validSide(e.side)) return;
        auto& tags = a.player(e.side).tags;
        if (tags["_adored"] > 0) tags["_adored"] = 0;   // the next Creature was played: the discount is spent
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        for (const Card& c : g.player(self).hand) {
            if (c.type == CardType::Creature && c.cost.value_or(0) >= 1) return true;
        }
        return false;
    };
    scripts.add(718, std::move(s));
}

void addDarling(CardScripts& scripts) {
    CardScript s;   // FLOOP >>> Place an [ATTACK] on target friendly Creature.
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::TeamCreature, std::nullopt, "Cobnoblin Querido: escolha a criatura aliada que recebe um [ATAQUE]"}};
    };
    s.activate = [](ScriptAccess& a, int, int, bool, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (creatureAt(a.g, t.side, t.lane)) a.addAttackTokens(t.side, t.lane, 1);
    };
    scripts.add(794, std::move(s));
}

void addPrecious(CardScripts& scripts) {
    CardScript s;   // FLOOP >>> Either heal 2 damage or remove 1 non-damage token from target friendly Creature.
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::TeamCreature, std::nullopt, "Cobnoblin Precioso: escolha a criatura aliada (cura 2 de dano ou remove 1 ficha)"}};
    };
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        const Lane& l = a.g.player(t.side).lanes[us(t.lane)];
        std::vector<PickOption> options;
        std::vector<int> kinds;   // 0 heal, 1 remove an [ATTACK], 2 remove a burn token
        if (l.damage > 0) {
            options.push_back(PickOption{"Curar 2 de dano", -1, 2 + std::min(l.damage, 2) * 2});
            kinds.push_back(0);
        }
        if (l.attackTokens > 0) {
            options.push_back(PickOption{"Remover uma ficha de [ATAQUE]", -1, 0});
            kinds.push_back(1);
        }
        if (burnOn(a.g, t.side, t.lane) > 0) {
            options.push_back(PickOption{"Remover uma ficha de queimadura", -1, 5 + burnOn(a.g, t.side, t.lane)});
            kinds.push_back(2);
        }
        if (options.empty()) {
            a.say("Cobnoblin Precioso: " + nameAt(a.g, t.side, t.lane) + " não tem dano nem fichas.");
            return;
        }
        const auto apply = [t](ScriptAccess& x, int kind) {
            if (!creatureAt(x.g, t.side, t.lane)) return;
            if (kind == 0) x.healCreature(t.side, t.lane, 2);
            else if (kind == 1) --x.lane(t.side, t.lane).attackTokens;
            else x.removeBurn(t.side, t.lane, 1);
        };
        if (options.size() == 1) {
            apply(a, kinds.front());
            return;
        }
        a.pick(side, "Cobnoblin Precioso: curar 2 de dano ou remover 1 ficha?", std::move(options), [kinds, apply](ScriptAccess& x, int index) { apply(x, kinds[us(index)]); });
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        for (const Pos p : allCreatures(g)) {
            if (friendly(g, self, p.side) && (g.player(p.side).lanes[us(p.lane)].damage > 0 || burnOn(g, p.side, p.lane) > 0)) return true;
        }
        return false;
    };
    scripts.add(795, std::move(s));
}

// ---------------------------------------------------------------- Armourdillos (Whump)

void addChivalrous(CardScripts& scripts) {
    CardScript s;   // When SELF enters play, you may heal 3 damage from another Creature. If that Creature still has damage on it, draw a card.
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : allCreatures(a.g)) {
            if (p.side == side && p.lane == lane) continue;
            const int damage = a.g.player(p.side).lanes[us(p.lane)].damage;
            cands.push_back(p);
            scores.push_back(friendly(a.g, side, p.side) && damage > 0 ? 3 + std::min(damage, 3) * 2 + (damage > 3 ? 3 : 0) : -1);
        }
        chooseCreature(a, side, "Armadilho Cavalheiresco: curar 3 de dano de outra criatura?", cands, scores, true, [side](ScriptAccess& x, Pos p) {
            if (!creatureAt(x.g, p.side, p.lane)) return;
            x.healCreature(p.side, p.lane, 3);
            if (creatureAt(x.g, p.side, p.lane) && x.g.player(p.side).lanes[us(p.lane)].damage > 0) {
                x.say("Armadilho Cavalheiresco: " + nameAt(x.g, p.side, p.lane) + " ainda tem dano: " + x.name(side) + " compra uma carta.");
                x.drawCards(side, 1);
            }
        });
    };
    scripts.add(580, std::move(s));
}

void addRefined(CardScripts& scripts) {
    CardScript s;   // If you played a Creature with cost 2 or greater this turn, you may play SELF for free.
    s.selfCostReduction = [](const Game& g, int player, const Card& card) {
        if (!g.validSide(player) || g.player(player).maxCreatureCostThisTurn < 2) return 0;
        return card.cost.value_or(0);   // free
    };
    scripts.add(660, std::move(s));
}

void addValiant(CardScripts& scripts) {
    CardScript s;   // Whump. When SELF is played from your hand, destroy an opposing Creature in its Lane.
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        if (!a.enteredFromHand()) return;
        const LanePosition o = a.opposingLane(side, lane);
        if (!creatureAt(a.g, o.side, o.lane) || !a.opponents(side, o.side)) return;
        a.say("Armadilho Valente destrói " + nameAt(a.g, o.side, o.lane) + ".");
        a.destroyCreature(o.side, o.lane);
    };
    scripts.add(714, std::move(s));
}

void addEloquent(CardScripts& scripts) {
    CardScript s;   // When SELF replaces a Creature, put an [ATTACK] on it (on SELF: see the interpretations at the top of the file).
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        if (a.enteredByReplacing()) a.addAttackTokens(side, lane, 1);
    };
    scripts.add(789, std::move(s));
}

void addGallant(CardScripts& scripts) {
    CardScript s;   // When SELF replaces a Creature, play the top card of your deck for free.
    s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        if (!a.enteredByReplacing()) return;
        a.say("Armourdillo Galante: " + a.name(side) + " joga a carta do topo do baralho de graça.");
        a.playTopOfDeckForFree(side);
    };
    scripts.add(790, std::move(s));
}

void addRhinoceros(CardScripts& scripts) {
    CardScript s;   // If SELF is the first card you played this turn, put an [ATTACK] on it.
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        if (a.player(side).playedThisTurn.size() != 1) return;   // the Landscape type of every card played this turn, this one included
        a.say("Rinoceronte é a primeira carta jogada no turno.");
        a.addAttackTokens(side, lane, 1);
    };
    scripts.add(791, std::move(s));
}

// Gracious / Genteel Armourdillo: When an opposing Creature attacks, you may choose to have it attack SELF instead.
void addGuard(CardScripts& scripts, int id, const char* cardName) {
    CardScript s;
    const std::string label = cardName;
    s.onEvent = [label](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::AttackDeclared) return;
        if (!a.opponents(src.side, e.side) || !creatureAt(a.g, e.side, e.lane) || !creatureAt(a.g, src.side, src.lane)) return;
        if (e.other == src.side && e.otherLane == src.lane) return;   // it already attacks this Creature
        if (a.lane(src.side, src.lane).shielded) return;              // Cave of Solitude: it cannot be attacked
        const int atk = a.effectiveAttack(e.side, e.lane);
        const int myLeft = a.effectiveDefense(src.side, src.lane) - a.lane(src.side, src.lane).damage;
        const bool survives = atk < myLeft;
        int score = -1;
        if (e.other == src.side && survives) {   // the attack was going to hit one of my Creatures or me
            if (creatureAt(a.g, e.other, e.otherLane)) {
                const int theirLeft = a.effectiveDefense(e.other, e.otherLane) - a.lane(e.other, e.otherLane).damage;
                score = atk >= theirLeft ? 10 : -1;
            } else {
                score = 6;
            }
            if (score > 0 && a.effectiveAttack(src.side, src.lane) >= a.effectiveDefense(e.side, e.lane) - a.lane(e.side, e.lane).damage) score += 5;
        }
        const std::string who = nameAt(a.g, e.side, e.lane);
        const int myLane = src.lane, mySide = src.side;
        a.pick(src.side, label + ": " + who + " ataca. Fazê-lo atacar " + label + " em vez disso?",
               {PickOption{"Sim: o ataque vai para " + label, a.lane(src.side, src.lane).creature->id, score}},
               [mySide, myLane, label](ScriptAccess& x, int) {
                   if (!creatureAt(x.g, mySide, myLane)) return;
                   x.say(label + " recebe o ataque no lugar.");
                   x.redirectAttack(mySide, myLane);
               },
               true);
    };
    scripts.add(id, std::move(s));
}

void addPolished(CardScripts& scripts) {
    CardScript s;   // Whump. Your other Creatures with Whump cost 1 less to play.
    s.costReduction = [](const Game&, const ScriptSource& src, int player, const Card& card) {
        if (src.where != ScriptSource::Where::Creature || src.side < 0 || player != src.side) return 0;
        return card.type == CardType::Creature && isWhump(card) ? 1 : 0;
    };
    scripts.add(802, std::move(s));
}

// ---------------------------------------------------------------- Flameingos and other burners

void addCozyKiln(CardScripts& scripts) {
    CardScript s;   // When an opposing burning Creature in this Lane leaves play, burn that Creature's owner.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::CreatureLeft || e.burnTokens <= 0) return;
        const LanePosition facing = a.opposingLane(src.side, src.lane);
        if (e.side != facing.side || e.lane != facing.lane || !a.opponents(src.side, e.side)) return;
        const int owner = e.card && e.card->owner >= 0 ? e.card->owner : e.side;
        a.say("Forno Aconchegante: o dono da criatura queimando que saiu de jogo queima.");
        a.burnPlayer(owner, 1, src.side);
    };
    scripts.add(582, std::move(s));
}

void addBroilsCoils(CardScripts& scripts) {
    CardScript s;   // Deal 3 damage to target Creature. If a Creature is destroyed this way, gain 1 action.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que recebe 3 de dano"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        a.damageCreature(t.side, t.lane, 3, actor);
        a.settle();
        if (!creatureAt(a.g, t.side, t.lane) && actor == a.active()) {
            a.actionsLeft() += 1;
            a.say("Espirais Ferventes destruiu a criatura: " + a.name(actor) + " ganha 1 Ação.");
        }
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        const auto foe = bestFoe(g, self, 3, true);   // only to destroy something: that is what pays the Action back
        if (!foe) return std::nullopt;
        return std::vector<Target>{creatureTarget(*foe)};
    };
    scripts.add(592, std::move(s));
}

void addBurnwarden(CardScripts& scripts) {
    CardScript s;   // Remove a burn token from an opposing Creature >>> Deal 1 damage to target opponent.
    s.activation = ScriptActivation{};   // no Floop, no Actions, no limit: the cost is the burn token
    s.activatedSpecs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Flameingo Guardião: escolha o oponente que recebe 1 de dano"}};
    };
    const auto burning = [](const Game& g, int side) {
        std::vector<Pos> out;
        for (const Pos p : allCreatures(g)) {
            if (g.opponents(side, p.side) && burnOn(g, p.side, p.lane) > 0) out.push_back(p);
        }
        return out;
    };
    s.activationCheck = [burning](const Game& g, int side, int, bool) -> std::optional<std::string> {
        if (burning(g, side).empty()) return std::string("nenhuma criatura adversária tem ficha de queimadura para remover");
        return std::nullopt;
    };
    s.activate = [burning](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
        if (targets.empty() || !targets.front().isPlayer) return;
        const int victim = targets.front().side;
        const std::vector<Pos> cands = burning(a.g, side);
        std::vector<int> scores;
        for (const Pos p : cands) scores.push_back(1 + burnOn(a.g, p.side, p.lane));   // spend the token of the least burning one
        for (int& v : scores) v = 20 - v;
        chooseCreature(a, side, "Flameingo Guardião: remover a ficha de queimadura de qual criatura adversária?", cands, scores, false, [side, victim](ScriptAccess& x, Pos p) {
            x.removeBurn(p.side, p.lane, 1);
            x.say("Flameingo Guardião: 1 de dano em " + x.name(victim) + ".");
            x.damagePlayer(victim, 1, side);
        });
    };
    scripts.add(607, std::move(s));
}

void addFlameweaver(CardScripts& scripts) {
    CardScript s;   // FLOOP >>> Burn each Creature in target Lane.
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) {   // a Lane is chosen by pointing at the opposing Landscape of that Lane
        return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingLandscape, std::nullopt, "Flameingo Tecelão: escolha a faixa (o terreno do oponente) cujas criaturas queimam"}};
    };
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        std::vector<Pos> victims;
        const Pos across{targets.front().side, targets.front().lane};
        if (creatureAt(a.g, across.side, across.lane)) victims.push_back(across);
        for (int i = 0; i < config::kLaneCount; ++i) {   // my own Creature in that same Lane
            const LanePosition o = a.opposingLane(side, i);
            if (o.side == across.side && o.lane == across.lane && creatureAt(a.g, side, i)) victims.push_back({side, i});
        }
        for (const Pos p : victims) a.burn(p.side, p.lane, 1, side);
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        for (const Pos p : allCreatures(g)) {
            if (g.opponents(self, p.side)) return true;
        }
        return false;
    };
    scripts.add(608, std::move(s));
}

void addHotshot(CardScripts& scripts) {
    CardScript s;   // When SELF attacks a burning Creature, you may deal 2 damage to another Creature. If that other Creature is not burning, burn it.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::AttackDeclared || e.side != src.side || e.lane != src.lane) return;
        if (burnOn(a.g, e.other, e.otherLane) <= 0) return;   // it must attack a burning Creature
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : allCreatures(a.g)) {
            if (p.side == e.other && p.lane == e.otherLane) continue;   // "another Creature"
            if (!targetable(a, src.side, p)) continue;
            cands.push_back(p);
            scores.push_back(p.side == src.side && p.lane == src.lane ? -1 : hurtScore(a.g, src.side, p, 2) + (burnOn(a.g, p.side, p.lane) == 0 ? 5 : 0));
        }
        const int owner = src.side;
        chooseCreature(a, owner, "Flameingo Atirador: causar 2 de dano a outra criatura?", cands, scores, true, [owner](ScriptAccess& x, Pos p) {
            if (!creatureAt(x.g, p.side, p.lane)) return;
            const Card* before = &*x.lane(p.side, p.lane).creature;
            x.damageCreature(p.side, p.lane, 2, owner);
            x.settle();
            if (creatureAt(x.g, p.side, p.lane) && &*x.lane(p.side, p.lane).creature == before && burnOn(x.g, p.side, p.lane) == 0) x.burn(p.side, p.lane, 1, owner);
        });
    };
    scripts.add(609, std::move(s));
}

void addCaptain(CardScripts& scripts) {
    CardScript s;   // When SELF damages an opponent, burn them.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::PlayerDamaged || e.amount <= 0) return;
        if (e.other != src.side || e.otherLane != src.lane || !a.opponents(src.side, e.side)) return;
        a.say("Flameingo Capitão queima " + a.name(e.side) + ".");
        a.burnPlayer(e.side, 1, src.side);
    };
    scripts.add(612, std::move(s));
}

void addFireplumeChief(CardScripts& scripts) {
    CardScript s;   // SELF costs 1 less for each Burn token on Creatures. When SELF damages a Creature, burn it.
    s.selfCostReduction = [](const Game& g, int, const Card&) { return totalBurn(g); };
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CombatDamage || e.side != src.side || e.lane != src.lane) return;
        if (!alive(a.g, e.other, e.otherLane)) return;
        a.burn(e.other, e.otherLane, 1, src.side);
    };
    scripts.add(613, std::move(s));
}

void addHeatEater(CardScripts& scripts) {
    CardScript s;   // The first time you burn a Creature each turn, draw a card.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureBurned || e.actor != src.side || e.nth != 1) return;
        a.say("Flameingo Devorador de Calor: " + a.name(src.side) + " compra uma carta.");
        a.drawCards(src.side, 1);
    };
    scripts.add(615, std::move(s));
}

void addHerbalHurlers(CardScripts& scripts) {
    CardScript s;   // When friendly Creatures deal damage this turn, heal that much damage from them.
    s.lingering = true;
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        a.player(actor).tags["_hurlers"] = a.turn();
        a.say("Lançadores Herbais: neste turno, as criaturas de " + a.name(actor) + " curam o dano que causam.");
    };
    s.onEvent = [](ScriptAccess& a, const ScriptSource&, const ScriptEvent& e) {
        int from = -1, fromLane = -1;   // the friendly Creature that dealt the damage
        if (e.kind == ScriptEvent::Kind::CombatDamage) {
            from = e.side;
            fromLane = e.lane;
        } else if (e.kind == ScriptEvent::Kind::PlayerDamaged && e.other >= 0 && e.otherLane >= 0) {
            from = e.other;
            fromLane = e.otherLane;
        }
        if (from < 0 || e.amount <= 0 || !creatureAt(a.g, from, fromLane)) return;
        for (int p = 0; p < a.playerCount(); ++p) {
            const auto it = a.player(p).tags.find("_hurlers");
            if (it == a.player(p).tags.end() || it->second != a.turn() || !friendly(a.g, p, from)) continue;
            a.say("Lançadores Herbais: " + nameAt(a.g, from, fromLane) + " cura " + std::to_string(e.amount) + " de dano.");
            a.healCreature(from, fromLane, e.amount);
        }
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (g.openingRestricted()) return std::nullopt;
        int fighters = 0;
        for (int i = 0; i < config::kLaneCount; ++i) fighters += g.player(self).lanes[us(i)].creature && !g.player(self).lanes[us(i)].exhausted;
        if (fighters < 2) return std::nullopt;
        return std::vector<Target>{};
    };
    scripts.add(619, std::move(s));
}

void addHotShot(CardScripts& scripts) {
    CardScript s;   // Burn target Creature and then deal 1 additional damage to it.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que queima e recebe 1 de dano"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        a.burn(t.side, t.lane, 1, actor);
        a.damageCreature(t.side, t.lane, 1, actor);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        const auto foe = bestFoe(g, self, 2, false);
        if (!foe) return std::nullopt;
        return std::vector<Target>{creatureTarget(*foe)};
    };
    scripts.add(621, std::move(s));
}

// Kangaroo Bat / Cat: "When SELF damages an opponent, put an [ATTACK] on SELF" (the Cat: only the first time).
void addKangaroo(CardScripts& scripts, int id, bool firstTimeOnly) {
    CardScript s;
    s.onEvent = [firstTimeOnly](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::PlayerDamaged || e.amount <= 0) return;
        if (e.other != src.side || e.otherLane != src.lane || !a.opponents(src.side, e.side)) return;
        if (firstTimeOnly) {
            int& done = a.lane(src.side, src.lane).tags["_primeira"];
            if (done) return;
            done = 1;
        }
        a.addAttackTokens(src.side, src.lane, 1);
    };
    scripts.add(id, std::move(s));
}

void addLifewardTower(CardScripts& scripts) {
    CardScript s;   // At the start of your turn, heal 1 damage from friendly Creatures in this Lane.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side) return;
        for (const Pos p : creaturesInLane(a.g, src.side, src.lane)) {
            if (friendly(a.g, src.side, p.side)) a.healCreature(p.side, p.lane, 1);
        }
    };
    scripts.add(633, std::move(s));
}

void addResonantSpellhold(CardScripts& scripts) {
    CardScript s;   // When you play a Creature in this Lane, you may return a Spell of lesser cost in your discard pile to your hand.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::CreatureEntered || e.side != src.side || e.lane != src.lane || !e.card) return;
        const int cost = e.card->cost.value_or(0);
        std::vector<PickOption> options;
        std::vector<int> ids;
        for (const Card& c : a.player(src.side).discard) {
            if (c.type != CardType::Spell || c.cost.value_or(0) >= cost) continue;
            if (std::find(ids.begin(), ids.end(), c.id) != ids.end()) continue;
            ids.push_back(c.id);
            options.push_back(PickOption{c.displayName() + " (custo " + std::to_string(c.cost.value_or(0)) + ")", c.id, 1 + c.cost.value_or(0)});
        }
        if (options.empty()) return;
        const int owner = src.side;
        a.pick(owner, "Fortaleza de Magias Ressonante: devolver uma Magia de custo menor que " + std::to_string(cost) + " do descarte para a mão?", std::move(options),
               [owner, ids](ScriptAccess& x, int index) {
                   auto& pile = x.player(owner).discard;
                   for (std::size_t i = pile.size(); i-- > 0;) {
                       if (pile[i].id != ids[us(index)]) continue;
                       x.say("Fortaleza de Magias Ressonante devolve " + pile[i].displayName() + " para a mão de " + x.name(owner) + ".");
                       x.player(owner).hand.push_back(pile[i]);
                       pile.erase(pile.begin() + static_cast<std::ptrdiff_t>(i));
                       return;
                   }
               },
               true);
    };
    scripts.add(661, std::move(s));
}

void addTitanbane(CardScripts& scripts) {
    CardScript s;   // Destroy target Creature and lose HP equal to its ATK.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que será destruída"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        const int atk = a.effectiveAttack(t.side, t.lane);   // its ATK while it was still in play
        a.destroyCreature(t.side, t.lane);
        if (atk > 0) {
            a.say("Amuleto Mata-Titãs: " + a.name(actor) + " perde " + std::to_string(atk) + " PV.");
            a.damagePlayer(actor, atk, actor);
        }
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        std::optional<Pos> best;
        for (const Pos p : allCreatures(g)) {
            if (!g.opponents(self, p.side) || g.player(p.side).lanes[us(p.lane)].shielded) continue;
            const int atk = g.effectiveAttack(p.side, p.lane);
            if (atk < 2 || g.player(self).hp - atk < 8) continue;   // the HP it costs must be worth it
            if (!best || atk > g.effectiveAttack(best->side, best->lane)) best = p;
        }
        if (!best) return std::nullopt;
        return std::vector<Target>{creatureTarget(*best)};
    };
    scripts.add(674, std::move(s));
}

void addAscensionSilo(CardScripts& scripts) {
    CardScript s;   // Once per turn, when your Creature in this Lane leaves play, draw 1 card.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::CreatureLeft || e.side != src.side || e.lane != src.lane) return;
        Lane& here = a.lane(src.side, src.lane);
        if (here.buildingOnceThisTurn) return;
        here.buildingOnceThisTurn = true;
        a.say("Silo da Ascensão: " + a.name(src.side) + " compra uma carta.");
        a.drawCards(src.side, 1);
    };
    scripts.add(703, std::move(s));
}

void addScorchcrawler(CardScripts& scripts) {
    CardScript s;   // When an opposing burning Creature leaves play, you may burn target Creature once for each burn token on the Creature that left play.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureLeft || e.burnTokens <= 0 || !a.opponents(src.side, e.side)) return;
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : allCreatures(a.g)) {
            if (!targetable(a, src.side, p)) continue;
            cands.push_back(p);
            scores.push_back(hurtScore(a.g, src.side, p, 0));
        }
        const int owner = src.side, times = e.burnTokens;
        chooseCreature(a, owner, "Rastejador Chamuscante: queimar uma criatura " + std::to_string(times) + " vez(es)?", cands, scores, true, [owner, times](ScriptAccess& x, Pos p) {
            if (creatureAt(x.g, p.side, p.lane)) x.burn(p.side, p.lane, times, owner);
        });
    };
    scripts.add(717, std::move(s));
}

void addIgnisbeak(CardScripts& scripts) {
    CardScript s;   // When SELF attacks, if an opposing Creature in this Lane is burning, SELF targets your opponent instead of the opposing Creature.
    const auto burningInFront = [](const Game& g, int side, int lane) {   // "an opposing Creature in this Lane is burning"
        const LanePosition o = g.opposingLane(side, lane);
        return creatureAt(g, o.side, o.lane) && g.opponents(side, o.side) && burnOn(g, o.side, o.lane) > 0;
    };
    s.attacksPlayerInstead = burningInFront;   // (the fight preview)
    s.onEvent = [burningInFront](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::AttackDeclared || e.side != src.side || e.lane != src.lane) return;
        if (!burningInFront(a.g, src.side, src.lane)) return;
        const LanePosition o = a.opposingLane(src.side, src.lane);
        a.say("Flameingo Ignisbeak ataca o oponente em vez de " + nameAt(a.g, o.side, o.lane) + ".");
        a.redirectAttackToPlayer();
    };
    scripts.add(777, std::move(s));
}

void addBlazeling(CardScripts& scripts) {
    CardScript s;   // When SELF damages a Creature, burn that Creature if it wasn't burning.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CombatDamage || e.side != src.side || e.lane != src.lane) return;
        if (!alive(a.g, e.other, e.otherLane) || burnOn(a.g, e.other, e.otherLane) > 0) return;
        a.burn(e.other, e.otherLane, 1, src.side);
    };
    scripts.add(778, std::move(s));
}

void addHeatLeapers(CardScripts& scripts) {
    CardScript s;   // When you burn a Creature, put an [ATTACK] on SELF.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureBurned || e.actor != src.side) return;
        a.addAttackTokens(src.side, src.lane, 1);
    };
    scripts.add(779, std::move(s));
}

void addHotWheel(CardScripts& scripts) {
    CardScript s;   // Pay 1 action >>> Draw 1 card and reveal it. Then, burn a Creature in SELF's Lane as many times as the cost of the revealed card.
    s.activation = ScriptActivation{false, 0, 0, 1};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        if (!a.drawOne(side)) {
            a.say("Roda Quente: o baralho de " + a.name(side) + " está vazio.");
            return;
        }
        const Card& drawn = a.player(side).hand.back();
        const int cost = drawn.cost.value_or(0);
        a.say("Roda Quente: " + a.name(side) + " compra e revela " + drawn.displayName() + " (custo " + std::to_string(cost) + ").");
        if (cost <= 0) return;
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : creaturesInLane(a.g, side, lane)) {
            cands.push_back(p);
            scores.push_back(hurtScore(a.g, side, p, 0));
        }
        chooseCreature(a, side, "Roda Quente: queimar qual criatura da faixa " + std::to_string(cost) + " vez(es)?", cands, scores, false,
                       [side, cost](ScriptAccess& x, Pos p) { x.burn(p.side, p.lane, cost, side); });
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {   // it costs an Action: only with a Creature of theirs in the Lane to burn
        const LanePosition o = g.opposingLane(self, lane);
        return g.actionsLeft() >= 1 && g.player(self).hand.size() <= 4 && creatureAt(g, o.side, o.lane) && g.opponents(self, o.side);
    };
    scripts.add(780, std::move(s));
}

void addFuriousPhoenix(CardScripts& scripts) {
    CardScript s;   // SELF has +1 ATK for each burn token on Creatures.
    s.statSelf = [](const Game& g, int, int, bool wantAtk) { return wantAtk ? totalBurn(g) : 0; };
    scripts.add(781, std::move(s));
}

void addFireDog(CardScripts& scripts) {
    CardScript s;   // When SELF enters play, you may deal damage to target Creature equal to the number of burn tokens on all Creatures.
    s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        const int tokens = totalBurn(a.g);
        if (tokens <= 0) return;
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : allCreatures(a.g)) {
            if (!targetable(a, side, p)) continue;
            cands.push_back(p);
            scores.push_back(hurtScore(a.g, side, p, tokens));
        }
        chooseCreature(a, side, "Cão de Fogo: causar dano igual às fichas de queimadura a qual criatura?", cands, scores, true, [side](ScriptAccess& x, Pos p) {
            const int n = totalBurn(x.g);   // counted when the damage is dealt
            if (n > 0 && creatureAt(x.g, p.side, p.lane)) x.damageCreature(p.side, p.lane, n, side);
        });
    };
    scripts.add(782, std::move(s));
}

void addMoltenPotion(CardScripts& scripts) {
    CardScript s;   // Burn target Creature. Deal 2 damage to each opposing burning Creature.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que queima"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (creatureAt(a.g, t.side, t.lane)) a.burn(t.side, t.lane, 1, actor);
        std::vector<Pos> burning;
        for (const Pos p : allCreatures(a.g)) {
            if (a.opponents(actor, p.side) && burnOn(a.g, p.side, p.lane) > 0) burning.push_back(p);
        }
        for (const Pos p : burning) a.damageCreature(p.side, p.lane, 2, actor);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        const auto foe = bestFoe(g, self, 2, false);
        if (!foe) return std::nullopt;
        return std::vector<Target>{creatureTarget(*foe)};
    };
    scripts.add(783, std::move(s));
}

void addHampire(CardScripts& scripts) {
    CardScript s;   // When SELF attacks, you heal HP equal to its ATK.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::AttackDeclared || e.side != src.side || e.lane != src.lane) return;
        const int atk = a.effectiveAttack(src.side, src.lane);
        if (atk <= 0) return;
        a.say("Hampire ataca: " + a.name(src.side) + " cura " + std::to_string(atk) + " PV.");
        a.healPlayer(src.side, atk);
    };
    scripts.add(784, std::move(s));
}

void addVolcanicVitality(CardScripts& scripts) {
    CardScript s;   // Burn each opposing Creature once for each burn token they have on them.
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        std::vector<std::pair<Pos, int>> plan;   // the tokens each one has NOW: the new ones do not count
        for (const Pos p : allCreatures(a.g)) {
            if (a.opponents(actor, p.side) && burnOn(a.g, p.side, p.lane) > 0) plan.push_back({p, burnOn(a.g, p.side, p.lane)});
        }
        for (const auto& [p, times] : plan) a.burn(p.side, p.lane, times, actor);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (foesBurning(g, self) < 1) return std::nullopt;
        return std::vector<Target>{};
    };
    scripts.add(785, std::move(s));
}

void addScorchstoneGateway(CardScripts& scripts) {
    CardScript s;   // FLOOP and pay 1 action >>> Burn target Creature in this Lane.
    s.activation = ScriptActivation{true, 0, 0, 1};
    s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (creaturesInLane(g, side, lane).empty()) return std::string("não há criatura nesta faixa para queimar");
        return std::nullopt;
    };
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : creaturesInLane(a.g, side, lane)) {
            if (!targetable(a, side, p)) continue;
            cands.push_back(p);
            scores.push_back(hurtScore(a.g, side, p, 0));
        }
        chooseCreature(a, side, "Portal de Pedra-Brasa: queimar qual criatura da faixa?", cands, scores, false, [side](ScriptAccess& x, Pos p) { x.burn(p.side, p.lane, 1, side); });
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        const LanePosition o = g.opposingLane(self, lane);
        return g.actionsLeft() >= 1 && creatureAt(g, o.side, o.lane) && g.opponents(self, o.side);
    };
    scripts.add(786, std::move(s));
}

void addHotHuts(CardScripts& scripts) {
    CardScript s;   // When you burn an opposing Creature, deal 1 additional damage to it.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::CreatureBurned || e.actor != src.side || !a.opponents(src.side, e.side)) return;
        if (!creatureAt(a.g, e.side, e.lane)) return;
        a.say("Cabanas Quentes: 1 de dano a mais em " + nameAt(a.g, e.side, e.lane) + ".");
        a.damageCreature(e.side, e.lane, 1, src.side);
    };
    scripts.add(787, std::move(s));
}

void addPyroventFortress(CardScripts& scripts) {
    CardScript s;   // FLOOP and remove a burn token from a Creature >>> Deal 3 damage to that Creature.
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [](const Game& g, int, int, bool) -> std::optional<std::string> {
        if (totalBurn(g) <= 0) return std::string("nenhuma criatura tem ficha de queimadura para remover");
        return std::nullopt;
    };
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        std::vector<Pos> cands;
        std::vector<int> scores;
        for (const Pos p : allCreatures(a.g)) {
            if (burnOn(a.g, p.side, p.lane) <= 0) continue;
            cands.push_back(p);
            scores.push_back(hurtScore(a.g, side, p, 3));
        }
        chooseCreature(a, side, "Fortaleza Pyrovent: remover a ficha de queimadura de qual criatura (ela leva 3 de dano)?", cands, scores, false, [side](ScriptAccess& x, Pos p) {
            if (burnOn(x.g, p.side, p.lane) <= 0) return;
            x.removeBurn(p.side, p.lane, 1);
            x.damageCreature(p.side, p.lane, 3, side);
        });
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {   // a burning foe to finish off
        for (const Pos p : allCreatures(g)) {
            if (g.opponents(self, p.side) && burnOn(g, p.side, p.lane) > 0 && remainingDefense(g, p) <= 6) return true;
        }
        return false;
    };
    scripts.add(788, std::move(s));
}

void addChampionsEmblem(CardScripts& scripts) {
    CardScript s;   // Heal 3 damage from target Creature. If that Creature still has damage on it, gain 1 action.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que cura 3 de dano"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        a.healCreature(t.side, t.lane, 3);
        if (creatureAt(a.g, t.side, t.lane) && a.g.player(t.side).lanes[us(t.lane)].damage > 0 && actor == a.active()) {
            a.actionsLeft() += 1;
            a.say("Emblema do Campeão: a criatura ainda tem dano, " + a.name(actor) + " ganha 1 Ação.");
        }
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        std::optional<Pos> best;
        for (const Pos p : allCreatures(g)) {
            if (!friendly(g, self, p.side) || g.player(p.side).lanes[us(p.lane)].damage < 3) continue;
            if (!best || g.player(p.side).lanes[us(p.lane)].damage > g.player(best->side).lanes[us(best->lane)].damage) best = p;
        }
        if (!best) return std::nullopt;
        return std::vector<Target>{creatureTarget(*best)};
    };
    scripts.add(797, std::move(s));
}

void addRagepopTotem(CardScripts& scripts) {
    CardScript s;   // Target friendly Creature has +2 ATK this turn. If that Creature defeats another Creature this turn, draw a card.
    s.lingering = true;
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::TeamCreature, std::nullopt, "Escolha a criatura aliada que ganha +2 ATQ neste turno"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        a.buffThisTurn(t.side, t.lane, 2);
        a.lane(t.side, t.lane).tags["_ragepop"] = a.turn();   // stays with the Creature (and goes away with it)
    };
    s.onEvent = [](ScriptAccess& a, const ScriptSource&, const ScriptEvent& e) {
        if (e.kind != ScriptEvent::Kind::CombatDamage || e.amount <= 0 || !creatureAt(a.g, e.side, e.lane) || !creatureAt(a.g, e.other, e.otherLane)) return;
        Lane& hero = a.lane(e.side, e.lane);
        const auto mark = hero.tags.find("_ragepop");
        if (mark == hero.tags.end() || mark->second != a.turn() || e.side != a.active()) return;
        if (a.g.player(e.other).lanes[us(e.otherLane)].damage < a.effectiveDefense(e.other, e.otherLane)) return;   // the Creature it hit survives
        hero.tags.erase(mark);   // once
        a.say("Totem Ragepop: " + nameAt(a.g, e.side, e.lane) + " derrotou " + nameAt(a.g, e.other, e.otherLane) + ": " + a.name(e.side) + " compra uma carta.");
        a.drawCards(e.side, 1);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (g.openingRestricted()) return std::nullopt;
        for (int i = 0; i < config::kLaneCount; ++i) {   // a ready Creature whose attack the +2 turns into a defeat
            const Lane& mine = g.player(self).lanes[us(i)];
            if (!mine.creature || mine.exhausted) continue;
            const LanePosition o = g.opposingLane(self, i);
            if (!creatureAt(g, o.side, o.lane) || !g.opponents(self, o.side)) continue;
            const int atk = g.effectiveAttack(self, i);
            const int left = remainingDefense(g, Pos{o.side, o.lane});
            if (atk < left && atk + 2 >= left) return std::vector<Target>{creatureTarget(Pos{self, i})};
        }
        return std::nullopt;
    };
    scripts.add(798, std::move(s));
}

void addKernelRenewal(CardScripts& scripts) {
    CardScript s;   // Deal damage to target Creature equal to the damage on one of your Creatures.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que recebe o dano"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        std::vector<Pos> mine;
        std::vector<int> scores;
        for (const Pos p : allCreatures(a.g)) {
            if (p.side != actor) continue;
            mine.push_back(p);
            scores.push_back(a.g.player(p.side).lanes[us(p.lane)].damage);
        }
        if (mine.empty()) {
            a.say("Renovação do Grão: " + a.name(actor) + " não controla criaturas, nada acontece.");
            return;
        }
        chooseCreature(a, actor, "Renovação do Grão: o dano de qual das suas criaturas conta?", mine, scores, false, [t, actor](ScriptAccess& x, Pos p) {
            const int damage = x.g.player(p.side).lanes[us(p.lane)].damage;
            if (damage > 0 && creatureAt(x.g, t.side, t.lane)) x.damageCreature(t.side, t.lane, damage, actor);
        });
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        int most = 0;
        for (const Pos p : allCreatures(g)) {
            if (p.side == self) most = std::max(most, g.player(p.side).lanes[us(p.lane)].damage);
        }
        if (most < 3) return std::nullopt;
        const auto foe = bestFoe(g, self, most, true);
        if (!foe) return std::nullopt;
        return std::vector<Target>{creatureTarget(*foe)};
    };
    scripts.add(799, std::move(s));
}

void addSacredScythe(CardScripts& scripts) {
    CardScript s;   // Destroy target Creature. Its owner heals 5 HP.
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a criatura que será destruída"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>& targets) {
        const Pos t = targetPos(targets, 0);
        if (!creatureAt(a.g, t.side, t.lane)) return;
        const Card& victim = *a.g.player(t.side).lanes[us(t.lane)].creature;
        const int owner = victim.owner >= 0 ? victim.owner : t.side;
        a.destroyCreature(t.side, t.lane);
        a.say("Foice Sagrada: " + a.name(owner) + " cura 5 PV.");
        a.healPlayer(owner, 5);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        std::optional<Pos> best;
        for (const Pos p : allCreatures(g)) {
            if (!g.opponents(self, p.side) || g.player(p.side).lanes[us(p.lane)].shielded || g.effectiveAttack(p.side, p.lane) < 3) continue;
            if (!best || g.effectiveAttack(p.side, p.lane) > g.effectiveAttack(best->side, best->lane)) best = p;
        }
        if (!best) return std::nullopt;
        return std::vector<Target>{creatureTarget(*best)};
    };
    scripts.add(800, std::move(s));
}

void addMossglenRetreat(CardScripts& scripts) {
    CardScript s;   // At the start of your turn, you may remove 1 non-damage token from a friendly Creature or a Landscape you control.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side) return;
        struct Choice { int kind; int side; int lane; };   // 0: an [ATTACK] token, 1: a burn token, 2: the frozen token of a Landscape
        std::vector<Choice> choices;
        std::vector<PickOption> options;
        for (const Pos p : allCreatures(a.g)) {
            if (!friendly(a.g, src.side, p.side)) continue;
            const Lane& l = a.g.player(p.side).lanes[us(p.lane)];
            if (l.attackTokens > 0) {
                choices.push_back({0, p.side, p.lane});
                options.push_back(PickOption{"Remover um [ATAQUE] de " + describe(a.g, p), l.creature->id, -1});
            }
            if (burnOn(a.g, p.side, p.lane) > 0) {
                choices.push_back({1, p.side, p.lane});
                options.push_back(PickOption{"Remover uma queimadura de " + describe(a.g, p), l.creature->id, 10 + burnOn(a.g, p.side, p.lane)});
            }
        }
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (!a.g.player(src.side).lanes[us(i)].frozen) continue;
            choices.push_back({2, src.side, i});
            options.push_back(PickOption{"Remover o congelamento do terreno da faixa " + std::to_string(i + 1), -1, 6});
        }
        if (options.empty()) return;
        std::vector<std::array<int, 3>> packed;
        for (const Choice& c : choices) packed.push_back({c.kind, c.side, c.lane});
        const int owner = src.side;
        a.pick(owner, "Refúgio de Mossglen: remover 1 ficha que não seja de dano?", std::move(options), [packed](ScriptAccess& x, int index) {
            const auto& c = packed[us(index)];
            if (c[0] == 2) {
                x.thawLandscape(c[1], c[2]);
            } else if (creatureAt(x.g, c[1], c[2])) {
                if (c[0] == 0 && x.lane(c[1], c[2]).attackTokens > 0) --x.lane(c[1], c[2]).attackTokens;
                if (c[0] == 1) x.removeBurn(c[1], c[2], 1);
            }
        }, true);
    };
    scripts.add(801, std::move(s));
}

// ---------------------------------------------------------------- Heroes

void addFern(CardScripts& scripts) {
    CardScript s;   // Once per turn, when you replace a Creature, the next Creature with cost 1 you play this turn is free.
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Hero) return;
        auto& tags = a.player(src.side).tags;
        if (e.kind == ScriptEvent::Kind::CreatureLeft && e.amount == 1 && e.side == src.side && a.active() == src.side) {
            if (tags["_fernT"] == a.turn()) return;   // once per turn
            tags["_fernT"] = a.turn();
            tags["_fernFree"] = a.turn();
            tags["_fernDepois"] = static_cast<int>(a.player(src.side).playedThisTurn.size());   // the Creature that replaces is already counted
            a.say("Fern: a próxima criatura de custo 1 que " + a.name(src.side) + " jogar neste turno é de graça.");
        } else if (e.kind == ScriptEvent::Kind::CardPlayed && e.side == src.side && e.card && e.card->type == CardType::Creature && e.card->cost.value_or(0) == 1 &&
                   tags["_fernFree"] == a.turn() && static_cast<int>(a.player(src.side).playedThisTurn.size()) > tags["_fernDepois"]) {
            tags["_fernFree"] = 0;   // the free Creature was played
        }
    };
    s.costReduction = [](const Game& g, const ScriptSource& src, int player, const Card& card) {
        if (src.where != ScriptSource::Where::Hero || player != src.side || card.type != CardType::Creature || card.cost.value_or(0) != 1) return 0;
        const auto& tags = g.player(src.side).tags;
        const auto it = tags.find("_fernFree");
        return it != tags.end() && it->second == g.turnNumber() ? 1 : 0;
    };
    // A Hero with a script is recognised by `heroUse`: Fern is passive, so the button only explains it.
    s.heroCanUse = [](const Game&, int) { return ActionResult{false, "Fern é passivo: ao substituir uma criatura, a próxima criatura de custo 1 do turno é de graça"}; };
    s.heroUse = [](ScriptAccess&, int, const std::vector<Target>&) {};
    scripts.add(605, std::move(s));
}

void addFlamePrincess(CardScripts& scripts) {
    CardScript s;   // Burn all opposing Creatures. (Limit: Once per game.)
    s.heroCanUse = [](const Game& g, int side) {
        const auto& tags = g.player(side).tags;
        const auto used = tags.find("_fpUsada");
        if (used != tags.end() && used->second > 0) return ActionResult{false, "a Princesa Chama só pode usar o poder uma vez por partida"};
        for (const Pos p : allCreatures(g)) {
            if (g.opponents(side, p.side)) return ActionResult{true, "ok"};
        }
        return ActionResult{false, "não há criaturas adversárias para queimar"};
    };
    s.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>&) {
        a.player(side).tags["_fpUsada"] = 1;
        std::vector<Pos> victims;
        for (const Pos p : allCreatures(a.g)) {
            if (a.opponents(side, p.side)) victims.push_back(p);
        }
        for (const Pos p : victims) a.burn(p.side, p.lane, 1, side);
    };
    s.botHero = [](const Game& g, int self) -> std::optional<std::vector<Target>> {
        int foes = 0;
        for (const Pos p : allCreatures(g)) foes += g.opponents(self, p.side);
        if (foes < 2 && g.turnNumber() < 8) return std::nullopt;   // once per game: wait for a crowd
        return std::vector<Target>{};
    };
    scripts.add(606, std::move(s));
}

} // namespace

void registerFlameFern(CardScripts& scripts) {
    // Cobnoblins (Gobble)
    addCherished(scripts);
    addTreasured(scripts);
    addAdored(scripts);
    addDarling(scripts);
    addPrecious(scripts);
    // Armourdillos (Whump) and Rhinoceros
    addChivalrous(scripts);
    addRefined(scripts);
    addValiant(scripts);
    addEloquent(scripts);
    addGallant(scripts);
    addRhinoceros(scripts);
    addGuard(scripts, 792, "Armourdillo Gracioso");
    addGuard(scripts, 793, "Armourdillo Cavalheiro");
    addPolished(scripts);
    // Burn
    addCozyKiln(scripts);
    addBroilsCoils(scripts);
    addBurnwarden(scripts);
    addFlameweaver(scripts);
    addHotshot(scripts);
    addCaptain(scripts);
    addFireplumeChief(scripts);
    addHeatEater(scripts);
    addHerbalHurlers(scripts);
    addHotShot(scripts);
    addKangaroo(scripts, 623, false);
    addKangaroo(scripts, 632, true);
    addLifewardTower(scripts);
    addResonantSpellhold(scripts);
    addTitanbane(scripts);
    addAscensionSilo(scripts);
    addScorchcrawler(scripts);
    addIgnisbeak(scripts);
    addBlazeling(scripts);
    addHeatLeapers(scripts);
    addHotWheel(scripts);
    addFuriousPhoenix(scripts);
    addFireDog(scripts);
    addMoltenPotion(scripts);
    addHampire(scripts);
    addVolcanicVitality(scripts);
    addScorchstoneGateway(scripts);
    addHotHuts(scripts);
    addPyroventFortress(scripts);
    addChampionsEmblem(scripts);
    addRagepopTotem(scripts);
    addKernelRenewal(scripts);
    addSacredScythe(scripts);
    addMossglenRetreat(scripts);
    // Heroes
    addFern(scripts);
    addFlamePrincess(scripts);
}

} // namespace cw
