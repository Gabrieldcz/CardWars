// Card scripts of the group DoublesB (Doubles Tournament decks Grand Prix and Moniker). See CardScripts.hpp for the hooks and
// src/scripts/Groups.hpp for the group list. The Teamwork cards themselves (405-414) belong to the group Doubles.
//
// Rules used (Doubles Tournament rulebook, 2025):
//   * A Lane is made of two Landscapes that face each other; "this Lane" is the Lane a card occupies.
//   * "Free" only reduces the action cost to 0: the Landscapes that the printed cost asks for must still be controlled (p.9).
//   * Adjacent = the Lane immediately to the left or right on the same side. Friend = you and your teammate.
//   * A Flooped Creature is one that used a Floop ability (a Creature that fought is exhausted but not Flooped, p.4).
//   * "Target X": if there is no valid target the Spell or ability cannot be used; a triggered effect ("When X enters play, ...") just does not happen.
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

constexpr int kLanes = config::kLaneCount;

std::size_t us(int i) { return static_cast<std::size_t>(i); }
bool validLane(int l) { return l >= 0 && l < kLanes; }
int printedCost(const Card& c) { return c.cost.value_or(0); }

// ---------------------------------------------------------------- board queries

template <class F>
void forEachCreature(const Game& g, F&& fn) {
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int l = 0; l < kLanes; ++l) {
            const Lane& lane = g.player(s).lanes[us(l)];
            if (lane.creature) fn(s, l, lane);
        }
    }
}

bool friendly(const Game& g, int a, int b) { return a == b || g.teammates(a, b); }

int teammateOf(const Game& g, int side) {
    for (int s = 0; s < g.playerCount(); ++s) {
        if (g.alive(s) && g.teammates(side, s)) return s;
    }
    return -1;
}

int firstOpponent(const Game& g, int side) {
    for (int s = 0; s < g.playerCount(); ++s) {
        if (g.alive(s) && g.opponents(side, s)) return s;
    }
    return side;
}

// "Controls a frozen Landscape": the players that have at least one Landscape with a frozen token.
int frozenLandscapes(const Game& g) {
    int n = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int l = 0; l < kLanes; ++l) n += g.player(s).lanes[us(l)].frozen ? 1 : 0;
    }
    return n;
}

// Both Landscapes of the Lane (side, lane): the own one and the one that faces it.
std::vector<LanePosition> lanePair(const Game& g, int side, int lane) {
    std::vector<LanePosition> out{{side, lane}};
    const LanePosition o = g.opposingLane(side, lane);
    if (g.alive(o.side)) out.push_back(o);
    return out;
}

// ---------------------------------------------------------------- labels and bot scores

std::string laneName(const Game& g, int side, int lane) { return g.player(side).name + ", faixa " + std::to_string(lane + 1); }

std::string creatureLabel(const Game& g, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    return l.creature->displayName() + " (" + laneName(g, side, lane) + (l.damage > 0 ? ", dano " + std::to_string(l.damage) : "") + ")";
}

std::string landscapeLabel(const Game& g, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    std::string text = std::string("Terreno ") + ptName(g.player(side).landscapes[us(lane)]) + " (" + laneName(g, side, lane) + ")";
    if (l.frozen) text += " [congelado]";
    if (l.creature) text += " com " + l.creature->displayName();
    return text;
}

int worth(const Game& g, int side, int lane) {
    return g.effectiveAttack(side, lane) + g.effectiveDefense(side, lane) - g.player(side).lanes[us(lane)].damage;
}

// A choice that is mandatory and has a single option needs no question.
void choose(ScriptAccess& a, int chooser, const std::string& prompt, std::vector<PickOption> options, std::function<void(ScriptAccess&, int)> onPick,
            bool optional = false, std::function<void(ScriptAccess&)> onDecline = {}) {
    if (!optional && options.size() == 1) {
        onPick(a, 0);
        return;
    }
    a.pick(chooser, prompt, std::move(options), std::move(onPick), optional, std::move(onDecline));
}

void pickCreature(ScriptAccess& a, int chooser, const std::string& prompt, const std::vector<LanePosition>& cands,
                  const std::function<int(const Game&, LanePosition)>& score, std::function<void(ScriptAccess&, LanePosition)> onPick,
                  bool optional = false, std::function<void(ScriptAccess&)> onDecline = {}) {
    std::vector<PickOption> options;
    for (const LanePosition& p : cands) {
        options.push_back(PickOption{creatureLabel(a.g, p.side, p.lane), a.g.player(p.side).lanes[us(p.lane)].creature->id, score ? score(a.g, p) : 0});
    }
    choose(a, chooser, prompt, std::move(options), [cands, onPick](ScriptAccess& x, int i) { onPick(x, cands[us(i)]); }, optional, std::move(onDecline));
}

void pickLandscape(ScriptAccess& a, int chooser, const std::string& prompt, const std::vector<LanePosition>& cands,
                   const std::function<int(const Game&, LanePosition)>& score, std::function<void(ScriptAccess&, LanePosition)> onPick,
                   bool optional = false, std::function<void(ScriptAccess&)> onDecline = {}) {
    std::vector<PickOption> options;
    for (const LanePosition& p : cands) options.push_back(PickOption{landscapeLabel(a.g, p.side, p.lane), -1, score ? score(a.g, p) : 0});
    choose(a, chooser, prompt, std::move(options), [cands, onPick](ScriptAccess& x, int i) { onPick(x, cands[us(i)]); }, optional, std::move(onDecline));
}

// Bot: freezing an opposing Landscape is good (it cannot be replaced there, nobody can play there), freezing a friendly one is bad.
int freezeScore(const Game& g, int chooser, LanePosition p) {
    const Lane& l = g.player(p.side).lanes[us(p.lane)];
    if (l.frozen) return -50;
    return g.opponents(chooser, p.side) ? (l.creature ? 14 : 6) : (l.creature ? -4 : -12);
}

// ---------------------------------------------------------------- playing a card for free out of the hand

int findInHand(const Player& p, int cardId) {
    for (int i = static_cast<int>(p.hand.size()) - 1; i >= 0; --i) {
        if (p.hand[us(i)].id == cardId) return i;
    }
    return -1;
}

std::string targetLabel(const Game& g, const Target& t) {
    if (t.isPlayer) return g.player(t.side).name;
    if (t.isLandscape) return landscapeLabel(g, t.side, t.lane);
    const Lane& l = g.player(t.side).lanes[us(t.lane)];
    if (t.isBuilding && l.building) return l.building->displayName() + " (" + laneName(g, t.side, t.lane) + ")";
    if (l.creature) return creatureLabel(g, t.side, t.lane);
    return laneName(g, t.side, t.lane);
}

// Third step of a free play: the targets the card asks for, one choice at a time, then the card enters play.
void finishFreePlay(ScriptAccess& a, int side, int cardId, int lane, std::vector<Target> chosen, const std::function<void(ScriptAccess&, int)>& done) {
    const int idx = findInHand(a.g.player(side), cardId);
    if (idx < 0) {
        if (done) done(a, -1);
        return;
    }
    const Card card = a.g.player(side).hand[us(idx)];
    const std::vector<TargetSpec> specs = a.specsFor(card);
    if (chosen.size() < specs.size()) {
        const TargetSpec& spec = specs[chosen.size()];
        const std::vector<Target> legal = a.enumerate(spec.kind, spec.filter, side);
        if (legal.empty()) {
            a.say(card.displayName() + " não tem alvo válido: não é jogada.");
            if (done) done(a, -1);
            return;
        }
        std::vector<PickOption> options;
        for (const Target& t : legal) options.push_back(PickOption{targetLabel(a.g, t), -1, 0});
        choose(a, side, spec.prompt.empty() ? "Escolha o alvo de " + card.displayName() : spec.prompt, std::move(options),
               [side, cardId, lane, chosen, legal, done](ScriptAccess& x, int i) {
                   std::vector<Target> next = chosen;
                   next.push_back(legal[us(i)]);
                   finishFreePlay(x, side, cardId, lane, std::move(next), done);
               });
        return;
    }
    a.player(side).hand.erase(a.player(side).hand.begin() + idx);
    a.say(a.g.player(side).name + " joga " + card.displayName() + " de graça.");
    a.putIntoPlay(side, card, lane, chosen, true);
    a.settle();
    if (done) done(a, lane);
}

// Plays the card `cardId` that lies in the hand of `side` without paying its actions. Lane and targets are chosen by `side`. The Landscapes
// the printed cost asks for must still be controlled, and the usual placement rules hold (frozen Landscape, only a ready Creature is replaced).
// `done(lane)` runs when the card was played (lane 0 for a Spell), or with -1 when it could not be (it stays in the hand).
void playFromHandFree(ScriptAccess& a, int side, int cardId, int fixedLane, std::function<void(ScriptAccess&, int)> done) {
    const int idx = findInHand(a.g.player(side), cardId);
    if (idx < 0) {
        if (done) done(a, -1);
        return;
    }
    const Card card = a.g.player(side).hand[us(idx)];
    auto fail = [&](const std::string& why) {
        a.say(card.displayName() + " não pode ser jogada de graça: " + why + ".");
        if (done) done(a, -1);
    };
    if (!a.meetsRequirement(side, card, printedCost(card))) return fail("faltam os terrenos que o custo exige");
    if (!a.g.alive(side)) return fail("jogador fora da partida");
    if (!a.freePlayHasTargets(side, card)) return fail("não há alvo válido");
    const bool needsLane = card.type == CardType::Creature || card.type == CardType::Building;
    if (!needsLane) {
        if (const auto why = ScriptAccess::playRestriction(a.g, side, card, 0)) return fail(*why);
        finishFreePlay(a, side, cardId, 0, {}, done);
        return;
    }
    std::vector<int> lanes = a.freePlayLanes(side, card);
    if (fixedLane >= 0) std::erase_if(lanes, [fixedLane](int l) { return l != fixedLane; });
    std::erase_if(lanes, [&](int l) { return ScriptAccess::playRestriction(a.g, side, card, l).has_value(); });
    if (lanes.empty()) return fail("não há faixa onde colocá-la");
    std::vector<PickOption> options;
    for (const int l : lanes) {
        const Lane& lane = a.g.player(side).lanes[us(l)];
        std::string label = "Faixa " + std::to_string(l + 1) + " (" + ptName(a.g.player(side).landscapes[us(l)]) + ")";
        int score = 10;
        if (card.type == CardType::Creature && lane.creature) {
            label += ", substitui " + lane.creature->displayName();
            score = worth(a.g, side, l) < card.attack.value_or(0) + card.defense.value_or(0) ? 2 : -10;
        } else if (card.type == CardType::Building && lane.building) {
            label += ", substitui " + lane.building->displayName();
            score = 0;
        } else {
            score = 20;
        }
        options.push_back(PickOption{label, -1, score});
    }
    choose(a, side, "Escolha a faixa onde jogar " + card.displayName() + " de graça", std::move(options),
           [side, cardId, lanes, done](ScriptAccess& x, int i) { finishFreePlay(x, side, cardId, lanes[us(i)], {}, done); });
}

// Puts a card that is not in any zone back on top of the deck and discards it, so the usual discard events fire for exactly that card.
void discardCard(ScriptAccess& a, int side, const Card& card) {
    a.player(side).deck.push_back(card);
    a.discardTop(side);
}

// "After playing this, you may put it into your teammate's hand": the Spell has just been put into its owner's discard pile.
void offerToTeammate(ScriptAccess& a, int actor, const Card& spell) {
    const int mate = teammateOf(a.g, actor);
    if (mate < 0) return;
    const int cardId = spell.id;
    const int owner = spell.owner >= 0 ? spell.owner : actor;
    a.pick(actor, "Colocar " + spell.displayName() + " na mão de " + a.g.player(mate).name + "?",
           {PickOption{"Colocar na mão de " + a.g.player(mate).name, cardId, 1}},
           [mate, owner, cardId](ScriptAccess& x, int) {
               auto& pile = x.player(owner).discard;
               for (int i = static_cast<int>(pile.size()) - 1; i >= 0; --i) {
                   if (pile[us(i)].id != cardId) continue;
                   Card c = pile[us(i)];
                   pile.erase(pile.begin() + i);
                   x.say(c.displayName() + " vai para a mão de " + x.g.player(mate).name + ".");
                   x.player(mate).hand.push_back(std::move(c));
                   return;
               }
           },
           true);
}

Target creatureTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target landscapeTarget(int side, int lane) {
    Target t = creatureTarget(side, lane);
    t.isLandscape = true;
    return t;
}

Target playerTarget(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}

// "Creature you own": the card came from your deck (Card::owner), wherever it stands.
bool ownedBy(const Card& c, int actor, int controller) { return c.owner >= 0 ? c.owner == actor : controller == actor; }

// "Heal 1 damage from that many friendly Creatures": one at a time, each Creature at most once.
void healSomeFriendly(ScriptAccess& a, int actor, int remaining, std::vector<LanePosition> done) {
    std::vector<LanePosition> cands;
    forEachCreature(a.g, [&](int s2, int l, const Lane& lane) {
        if (lane.damage <= 0 || !friendly(a.g, actor, s2)) return;
        if (std::find(done.begin(), done.end(), LanePosition{s2, l}) == done.end()) cands.push_back({s2, l});
    });
    if (remaining <= 0 || cands.empty()) return;
    if (static_cast<int>(cands.size()) <= remaining) {
        for (const LanePosition& p : cands) a.healCreature(p.side, p.lane, 1);
        return;
    }
    pickCreature(a, actor, "Limonada Congelada: escolha uma Criatura aliada para curar 1 de dano (faltam " + std::to_string(remaining) + ")", cands,
                 [](const Game& g, LanePosition p) { return g.player(p.side).lanes[us(p.lane)].damage; },
                 [actor, remaining, done](ScriptAccess& x, LanePosition p) {
                     x.healCreature(p.side, p.lane, 1);
                     std::vector<LanePosition> next = done;
                     next.push_back(p);
                     healSomeFriendly(x, actor, remaining - 1, std::move(next));
                 });
}

// "Freeze 1 Landscape controlled by each player": the caster picks one Landscape of every player, one player at a time.
void freezeOneOfEach(ScriptAccess& a, int actor, int seat) {
    if (seat >= a.playerCount()) {
        a.drawCards(actor, 1);
        return;
    }
    std::vector<LanePosition> cands;
    if (a.alive(seat)) {
        for (int l = 0; l < kLanes; ++l) if (!a.g.player(seat).lanes[us(l)].frozen) cands.push_back({seat, l});
    }
    if (cands.empty()) {
        freezeOneOfEach(a, actor, seat + 1);
        return;
    }
    pickLandscape(a, actor, "Canto de Gelo: escolha o Terreno de " + a.g.player(seat).name + " que congela", cands,
                  [actor](const Game& g, LanePosition p) { return freezeScore(g, actor, p); },
                  [actor, seat](ScriptAccess& x, LanePosition p) {
                      x.freezeLandscape(p.side, p.lane);
                      freezeOneOfEach(x, actor, seat + 1);
                  });
}

// "You may move any number of frozen tokens to new Landscapes (1 token per Landscape)": a token is moved at most once.
void moveFrozenTokens(ScriptAccess& a, int actor, std::vector<LanePosition> moved) {
    std::vector<LanePosition> sources;
    bool destination = false;
    for (int s2 = 0; s2 < a.playerCount(); ++s2) {
        if (!a.alive(s2)) continue;
        for (int l = 0; l < kLanes; ++l) {
            const bool frozen = a.g.player(s2).lanes[us(l)].frozen;
            destination = destination || !frozen;
            if (frozen && std::find(moved.begin(), moved.end(), LanePosition{s2, l}) == moved.end()) sources.push_back({s2, l});
        }
    }
    if (sources.empty() || !destination) return;
    pickLandscape(a, actor, "Salva de Raspadinha: mover um marcador de congelamento? (recuse para terminar)", sources,
                  [actor](const Game& g, LanePosition p) { return friendly(g, actor, p.side) ? 8 : -10; },
                  [actor, moved](ScriptAccess& x, LanePosition from) {
                      std::vector<LanePosition> dests;
                      for (int s2 = 0; s2 < x.playerCount(); ++s2) {
                          if (!x.alive(s2)) continue;
                          for (int l = 0; l < kLanes; ++l) if (!x.g.player(s2).lanes[us(l)].frozen) dests.push_back({s2, l});
                      }
                      pickLandscape(x, actor, "Salva de Raspadinha: escolha o novo Terreno do marcador", dests,
                                    [actor](const Game& g, LanePosition p) { return freezeScore(g, actor, p); },
                                    [actor, moved, from](ScriptAccess& y, LanePosition to) {
                                        y.say("Salva de Raspadinha move um marcador de congelamento.");
                                        y.thawLandscape(from.side, from.lane);
                                        y.freezeLandscape(to.side, to.lane);
                                        std::vector<LanePosition> next = moved;
                                        next.push_back(to);
                                        moveFrozenTokens(y, actor, std::move(next));
                                    });
                  },
                  true);
}

}  // namespace

// ================================================================ registration

void registerDoublesB(CardScripts& scripts) {
    // ---------------------------------------------------------------- Heroes

    {   // 317 Grand Prix: "Once during your turn, you may put a Creature you played this turn back into your hand, then play it for free and put 3 damage on it."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            // Every Creature that enters play on the Hero's side remembers the turn it was played (hidden tag, it leaves with the Creature).
            if (src.where != ScriptSource::Where::Hero || e.kind != ScriptEvent::Kind::CreatureEntered || e.side != src.side || !validLane(e.lane)) return;
            if (a.lane(e.side, e.lane).creature) a.lane(e.side, e.lane).tags["_jogada"] = a.turn();
        };
        s.heroCanUse = [](const Game& g, int side) -> ActionResult {
            for (const Lane& l : g.player(side).lanes) {
                const auto it = l.tags.find("_jogada");
                if (l.creature && it != l.tags.end() && it->second == g.turnNumber()) return {true, "ok"};
            }
            return {false, "você não jogou nenhuma Criatura neste turno"};
        };
        s.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>&) {
            std::vector<LanePosition> cands;
            for (int l = 0; l < kLanes; ++l) {
                const Lane& lane = a.g.player(side).lanes[us(l)];
                const auto it = lane.tags.find("_jogada");
                if (lane.creature && it != lane.tags.end() && it->second == a.turn()) cands.push_back({side, l});
            }
            pickCreature(a, side, "Grand Prix: escolha a Criatura jogada neste turno que volta para a mão", cands,
                         [](const Game& g, LanePosition p) { return g.player(p.side).lanes[us(p.lane)].damage > 0 ? 5 : 0; },
                         [side](ScriptAccess& x, LanePosition p) {
                             const Card card = *x.lane(side, p.lane).creature;
                             x.say("Grand Prix: " + card.displayName() + " volta para a mão e será jogada de graça.");
                             x.returnToHand(side, p.lane);
                             playFromHandFree(x, side, card.id, -1, [side](ScriptAccess& y, int lane) {
                                 if (lane < 0 || !y.lane(side, lane).creature) return;
                                 y.lane(side, lane).damage += 3;   // "put 3 damage on it": tokens are placed, not dealt
                                 y.emit(GameEvent::Type::Damage, side, lane, 3);
                                 y.say("Grand Prix: 3 de dano são colocados em " + y.lane(side, lane).creature->displayName() + ".");
                                 y.settle();
                             });
                         },
                         true, [side](ScriptAccess& x) { x.player(side).heroUsedThisTurn = false; });   // declining cancels the use
        };
        s.botHero = [](const Game&, int) -> std::optional<std::vector<Target>> { return std::nullopt; };   // it costs the Creature 3 life: the bot does not use it
        scripts.add(317, std::move(s));
    }

    {   // 318 Moniker: "Once during your turn, you may ready a Flooped Creature."
        CardScript s;
        s.heroCanUse = [](const Game& g, int) -> ActionResult {
            bool any = false;
            forEachCreature(g, [&](int, int, const Lane& l) { any = any || l.flooped; });
            return any ? ActionResult{true, "ok"} : ActionResult{false, "não há nenhuma Criatura com Floop em jogo"};
        };
        s.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>&) {
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane) { if (lane.flooped) cands.push_back({s2, l}); });
            pickCreature(a, side, "Moniker: escolha a Criatura com Floop que fica pronta", cands,
                         [side](const Game& g, LanePosition p) { return friendly(g, side, p.side) ? (p.side == side ? 10 : 2) : -10; },
                         [](ScriptAccess& x, LanePosition p) {
                             Lane& l = x.lane(p.side, p.lane);
                             if (!l.creature) return;
                             l.exhausted = false;
                             l.flooped = false;
                             x.say("Moniker: " + l.creature->displayName() + " fica pronta.");
                         },
                         true, [side](ScriptAccess& x) { x.player(side).heroUsedThisTurn = false; });
        };
        s.botHero = [](const Game& g, int self) -> std::optional<std::vector<Target>> {
            for (const Lane& l : g.player(self).lanes) {
                if (l.creature && l.flooped) return std::vector<Target>{};
            }
            return std::nullopt;
        };
        scripts.add(318, std::move(s));
    }

    // ---------------------------------------------------------------- Moniker deck: UselessSwamp Creatures

    {   // 319 FumiGator: "FLOOP and pay 1 action >>> Deal 1 damage to each opposing Creature."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.say(a.g.player(side).lanes[us(lane)].creature->displayName() + ": 1 de dano em cada Criatura adversária.");
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || !a.opponents(side, seat)) continue;
                for (int l = 0; l < kLanes; ++l) a.damageCreature(seat, l, 1, side);
            }
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            int n = 0;
            forEachCreature(g, [&](int s2, int, const Lane&) { n += g.opponents(self, s2) ? 1 : 0; });
            return n >= 2;
        };
        scripts.add(319, std::move(s));
    }

    {   // 320 InvestiGator: "FLOOP >>> Reveal the top 3 cards of your deck. Play a revealed teamwork card for free, then discard the other cards."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const Player& p = a.g.player(side);
            std::vector<Card> revealed;   // top card first; they stay in the deck until the decision is made
            for (std::size_t i = 0; i < 3 && i < p.deck.size(); ++i) revealed.push_back(p.deck[p.deck.size() - 1 - i]);
            if (revealed.empty()) {
                a.say("InvestiGator: o baralho de " + p.name + " está vazio.");
                return;
            }
            std::string names;
            for (const Card& c : revealed) names += (names.empty() ? "" : ", ") + c.displayName();
            a.say("InvestiGator: " + p.name + " revela " + names + ".");
            std::vector<int> playable;   // indexes into `revealed`
            for (std::size_t i = 0; i < revealed.size(); ++i) {
                if (revealed[i].type == CardType::Teamwork && a.meetsRequirement(side, revealed[i], printedCost(revealed[i]))) playable.push_back(static_cast<int>(i));
            }
            // The chosen card is played, then every other revealed card is discarded (a card that cannot be played is "an other card").
            auto resolve = [revealed, side](ScriptAccess& x, int chosen) {
                auto& deck = x.player(side).deck;
                for (const Card& c : revealed) {   // the revealed cards leave the deck (they were its top cards)
                    for (int d = static_cast<int>(deck.size()) - 1; d >= 0; --d) {
                        if (deck[us(d)].id != c.id) continue;
                        deck.erase(deck.begin() + d);
                        break;
                    }
                }
                if (chosen >= 0) {
                    x.say("InvestiGator: " + revealed[us(chosen)].displayName() + " é jogada de graça.");
                    x.putIntoPlay(side, revealed[us(chosen)], 0, {}, false);
                }
                for (int i = 0; i < static_cast<int>(revealed.size()); ++i) {
                    if (i != chosen) discardCard(x, side, revealed[us(i)]);
                }
                x.settle();
            };
            if (playable.empty()) {
                resolve(a, -1);
                return;
            }
            std::vector<PickOption> options;
            for (const int i : playable) options.push_back(PickOption{revealed[us(i)].displayName(), revealed[us(i)].id, 0});
            choose(a, side, "InvestiGator: escolha a carta Teamwork revelada que será jogada de graça", std::move(options),
                   [playable, resolve](ScriptAccess& x, int i) { resolve(x, playable[us(i)]); });
        };
        scripts.add(320, std::move(s));
    }

    {   // 321 SubjuGator: "The opposing Creature in this Lane has -1 DEF for every 5 cards in your discard pile."
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
            if (wantAtk || src.where != ScriptSource::Where::Creature) return 0;
            const LanePosition opposite = g.opposingLane(src.side, src.lane);
            if (opposite.side != side || opposite.lane != lane) return 0;
            return -(static_cast<int>(g.player(src.side).discard.size()) / 5);
        };
        scripts.add(321, std::move(s));
    }

    {   // 322 Granary Weevil: "Destroy SELF >>> Destroy target opposing Creature in this Lane and any Creature with the same name in play."
        // The only target that fits "target opposing Creature in this Lane" is the Creature that faces it, so no target is asked.
        CardScript s;
        s.activation = ScriptActivation{false, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool building) -> std::optional<std::string> {
            if (building) return std::nullopt;
            const LanePosition o = g.opposingLane(side, lane);
            if (!g.alive(o.side) || !g.player(o.side).lanes[us(o.lane)].creature) return std::string("não há Criatura adversária nesta Faixa para destruir");
            if (g.player(o.side).lanes[us(o.lane)].shielded) return std::string("a Criatura adversária desta Faixa está protegida e não pode ser alvo");
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const LanePosition o = a.opposingLane(side, lane);
            if (!a.lane(o.side, o.lane).creature) return;
            const Card victim = *a.lane(o.side, o.lane).creature;
            a.say(a.g.player(side).lanes[us(lane)].creature->displayName() + " se destrói para eliminar " + victim.displayName() + " e as cópias dela.");
            a.destroyCreature(side, lane);   // the cost
            std::vector<LanePosition> doomed;
            const Lane& target = a.lane(o.side, o.lane);
            if (target.creature && target.creature->id == victim.id) doomed.push_back(o);
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane2) {
                if (lane2.creature->name == victim.name && !(s2 == o.side && l == o.lane)) doomed.push_back({s2, l});
            });
            for (const LanePosition& p : doomed) {
                if (a.lane(p.side, p.lane).creature) a.destroyCreature(p.side, p.lane);
            }
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            const LanePosition o = g.opposingLane(self, lane);
            return worth(g, o.side, o.lane) >= worth(g, self, lane) + 4;
        };
        scripts.add(322, std::move(s));
    }

    {   // 323 TailGator: "When TailGator enters play, draw a card for each Creature placed into your discard pile this turn."
        // Creature cards that went into the discard pile since the turn began (Player::discardAtTurnStart): destroyed, replaced, discarded from the hand or the deck.
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const Player& p = a.g.player(side);
            int n = 0;
            for (std::size_t i = static_cast<std::size_t>(std::max(0, p.discardAtTurnStart)); i < p.discard.size(); ++i) n += p.discard[i].type == CardType::Creature ? 1 : 0;
            if (n > 0) a.say("TailGator: " + p.name + " compra " + std::to_string(n) + " carta(s), uma por Criatura que foi para o descarte neste turno.");
            a.drawCards(side, n);
        };
        scripts.add(323, std::move(s));
    }

    {   // 324 IrriGator: "While IrriGator is on an Icylands Landscape, it has +2 ATK."
        CardScript s;
        s.statSelf = [](const Game& g, int side, int lane, bool wantAtk) {
            const Lane& l = g.player(side).lanes[us(lane)];
            return wantAtk && !l.faceDown && g.player(side).landscapes[us(lane)] == LandscapeType::IcyLands ? 2 : 0;
        };
        scripts.add(324, std::move(s));
    }

    {   // 325 NaviGator: "Discard a card >>> This turn, NaviGator gets +ATK equal to the cost of the discarded card. (Limit: Once per turn.)"
        // The engine asks for the discard right after the ability starts; the discarded card is seen through the CardDiscarded event.
        CardScript s;
        s.activation = ScriptActivation{false, 1, 1, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) { a.lane(side, lane).tags["_descartou"] = 1; };
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CardDiscarded || e.side != src.side || !e.card) return;
            Lane& l = a.lane(src.side, src.lane);
            const auto it = l.tags.find("_descartou");
            if (it == l.tags.end() || !l.creature) return;
            l.tags.erase(it);
            const int bonus = printedCost(*e.card);
            a.say(l.creature->displayName() + ": a carta descartada custa " + std::to_string(bonus) + ".");
            a.buffThisTurn(src.side, src.lane, bonus);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            const Player& p = g.player(self);
            const LanePosition o = g.opposingLane(self, lane);
            return p.hand.size() >= 4 && !p.lanes[us(lane)].exhausted && g.player(o.side).lanes[us(o.lane)].creature.has_value();
        };
        scripts.add(325, std::move(s));
    }

    {   // 326 InstiGator: "When InstiGator enters play, move target opposing Creature into InstiGator's Lane (if empty)."
        // Rulebook clarification: "You must move an available opposing Creature into InstiGator's Lane when it enters play if the Lane is empty.
        // The opposing Creature can come from any opponent." The Lane is empty when the Landscape facing InstiGator holds no Creature.
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const LanePosition dest = a.opposingLane(side, lane);
            if (!a.alive(dest.side) || a.lane(dest.side, dest.lane).creature) return;
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane2) {
                if (a.opponents(side, s2) && !lane2.shielded) cands.push_back({s2, l});
            });
            pickCreature(a, side, "InstiGator: escolha a Criatura adversária que será movida para esta Faixa", cands,
                         [](const Game& g, LanePosition p) { return worth(g, p.side, p.lane); },
                         [side, dest](ScriptAccess& x, LanePosition from) {
                             if (!x.lane(from.side, from.lane).creature || x.lane(dest.side, dest.lane).creature) return;
                             x.say("InstiGator puxa " + x.lane(from.side, from.lane).creature->displayName() + " para a Faixa dele.");
                             if (from.side == dest.side) x.moveCreature(from.side, from.lane, dest.lane);
                             else x.moveCreatureTo(from.side, from.lane, dest.side, dest.lane);
                         });
        };
        scripts.add(326, std::move(s));
    }

    // ---------------------------------------------------------------- Grand Prix deck: SandyLands Creatures

    {   // 327 Sailing Sand Crab: "When Sailing Sand Crab enters play, you may play a Creature with cost 1 for free."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const Player& p = a.g.player(side);
            std::vector<PickOption> options;
            std::vector<int> ids;
            for (const Card& c : p.hand) {
                if (c.type != CardType::Creature || printedCost(c) != 1) continue;
                if (!a.meetsRequirement(side, c, 1) || a.freePlayLanes(side, c).empty() || !a.freePlayHasTargets(side, c)) continue;
                options.push_back(PickOption{c.displayName(), c.id, c.attack.value_or(0) + c.defense.value_or(0)});
                ids.push_back(c.id);
            }
            if (options.empty()) return;
            a.pick(side, "Caranguejo de Areia Velejador: jogar de graça uma Criatura com custo 1?", std::move(options),
                   [side, ids](ScriptAccess& x, int i) { playFromHandFree(x, side, ids[us(i)], -1, {}); }, true);
        };
        scripts.add(327, std::move(s));
    }

    {   // 328 Lifeguard Lobster: "Whenever another Creature enters play during your turn, you must heal 1 damage from another Creature."
        // "Another Creature" is any other Creature in play, also an opposing one (rulebook: if your team's Creatures have no damage, you must heal
        // damage from a Creature you do not control). The player chooses; only Creatures that have damage can lose some.
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || a.active() != src.side) return;
            if (e.side == src.side && e.lane == src.lane) return;
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane) {
                if (lane.damage > 0 && !(s2 == src.side && l == src.lane)) cands.push_back({s2, l});
            });
            const int owner = src.side;
            pickCreature(a, owner, "Lagosta Salva-Vidas: escolha de qual outra Criatura curar 1 de dano", cands,
                         [owner](const Game& g, LanePosition p) { return (friendly(g, owner, p.side) ? 20 : -20) + g.player(p.side).lanes[us(p.lane)].damage; },
                         [](ScriptAccess& x, LanePosition p) { x.healCreature(p.side, p.lane, 1); });
        };
        scripts.add(328, std::move(s));
    }

    {   // 329 Shifty Sand Crab: "Whenever a Creature enters play during your turn, you may swap positions with it and Shifty Sand Crab."
        // Positions can only be swapped between two Creatures on the same side of the table.
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || a.active() != src.side) return;
            if (e.side != src.side || e.lane == src.lane || !a.lane(e.side, e.lane).creature) return;
            const int mine = src.lane, theirs = e.lane, side = src.side;
            const std::string newcomer = a.lane(side, theirs).creature->displayName();
            const int gain = worth(a.g, side, theirs) - worth(a.g, side, mine);
            a.pick(side, "Caranguejo de Areia Traiçoeiro: trocar de posição com " + newcomer + "?", {PickOption{"Trocar de posição", -1, gain > 0 ? 1 : -1}},
                   [side, mine, theirs](ScriptAccess& x, int) {
                       if (!x.lane(side, mine).creature || !x.lane(side, theirs).creature) return;
                       x.say(x.lane(side, mine).creature->displayName() + " troca de posição com " + x.lane(side, theirs).creature->displayName() + ".");
                       x.swapCreatures(side, mine, theirs);
                   },
                   true);
        };
        scripts.add(329, std::move(s));
    }

    {   // 330 Slashy Sand Crab: "Whenever you play a Creature on an adjacent Landscape, SELF deals 2 damage to the Creature in its Lane."
        // "The Creature in its Lane" is the opposing Creature (the one that shares the Lane with it).
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CardPlayed || e.side != src.side || !e.card) return;
            if (e.card->type != CardType::Creature || std::abs(e.lane - src.lane) != 1) return;
            const LanePosition o = a.opposingLane(src.side, src.lane);
            if (!a.alive(o.side) || !a.lane(o.side, o.lane).creature) return;
            a.say(a.g.player(src.side).lanes[us(src.lane)].creature->displayName() + " corta " + a.lane(o.side, o.lane).creature->displayName() + ": 2 de dano.");
            a.damageCreature(o.side, o.lane, 2, src.side);
        };
        scripts.add(330, std::move(s));
    }

    {   // 332 Repelling Rock Crab: "Whenever Repelling Rock Crab takes damage from a Creature, it deals that much damage to that Creature."
        // Damage from a Creature = combat damage (attacking or defending) and damage dealt by a Creature's ability.
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature) return;
            LanePosition from{-1, -1};
            if (e.kind == ScriptEvent::Kind::CombatDamage && e.other == src.side && e.otherLane == src.lane) from = {e.side, e.lane};
            else if (e.kind == ScriptEvent::Kind::CreatureDamaged && e.side == src.side && e.lane == src.lane && e.other >= 0) from = {e.other, e.otherLane};
            if (from.side < 0 || !validLane(from.lane) || !a.alive(from.side) || !a.lane(from.side, from.lane).creature) return;
            a.say(a.g.player(src.side).lanes[us(src.lane)].creature->displayName() + " devolve " + std::to_string(e.amount) + " de dano a " +
                  a.lane(from.side, from.lane).creature->displayName() + ".");
            a.damageCreature(from.side, from.lane, e.amount, src.side);
        };
        scripts.add(332, std::move(s));
    }

    {   // 333 The Cooper: "FLOOP >>> Target Creature gets +ATK this turn equal to the total cost of teamwork cards your team controls."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activatedSpecs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a Criatura que recebe +ATQ"}}; };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            int total = 0;
            for (int s2 = 0; s2 < a.playerCount(); ++s2) {
                if (a.alive(s2) && friendly(a.g, side, s2) && a.g.player(s2).teamwork) total += printedCost(*a.g.player(s2).teamwork);
            }
            a.say("O Tanoeiro: as cartas Teamwork da equipe custam " + std::to_string(total) + " no total.");
            a.buffThisTurn(targets.front().side, targets.front().lane, total);
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            for (int s2 = 0; s2 < g.playerCount(); ++s2) {
                if (g.alive(s2) && friendly(g, self, s2) && g.player(s2).teamwork && printedCost(*g.player(s2).teamwork) > 0) return true;
            }
            return false;
        };
        scripts.add(333, std::move(s));
    }

    {   // 334 Routing Rock Crab: "Whenever Routing Rock Crab takes damage from a Creature, you may move that Creature to an adjacent empty Landscape."
        // Triggers on combat damage (attacking or defending) and on damage from a Creature's ability (rulebook clarification).
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature) return;
            LanePosition from{-1, -1};
            if (e.kind == ScriptEvent::Kind::CombatDamage && e.other == src.side && e.otherLane == src.lane) from = {e.side, e.lane};
            else if (e.kind == ScriptEvent::Kind::CreatureDamaged && e.side == src.side && e.lane == src.lane && e.other >= 0) from = {e.other, e.otherLane};
            if (from.side < 0 || !validLane(from.lane) || !a.alive(from.side) || !a.lane(from.side, from.lane).creature) return;
            if (a.lane(from.side, from.lane).damage >= a.effectiveDefense(from.side, from.lane)) return;   // it is already destroyed: nothing to move
            const int owner = src.side;
            const int moverId = a.lane(from.side, from.lane).creature->id;
            const std::string moverName = a.lane(from.side, from.lane).creature->displayName();
            std::vector<PickOption> options;
            std::vector<int> dests;
            for (const int d : {from.lane - 1, from.lane + 1}) {
                if (!validLane(d) || a.lane(from.side, d).creature) continue;
                const LanePosition o = a.opposingLane(from.side, d);
                // Bot: send the Creature in front of a Creature of the Crab's team (it fights there), never in front of an empty Landscape of the team.
                const Lane& facing = a.g.player(o.side).lanes[us(o.lane)];
                const int score = friendly(a.g, owner, o.side) ? (facing.creature ? 2 + worth(a.g, o.side, o.lane) : -20) : -5;
                options.push_back(PickOption{"Faixa " + std::to_string(d + 1) + " de " + a.g.player(from.side).name, -1, score});
                dests.push_back(d);
            }
            if (options.empty()) return;
            a.pick(owner, "Caranguejo de Pedra Desviador: mover " + moverName + " para um Terreno vazio adjacente?", std::move(options),
                   [from, moverId, dests](ScriptAccess& x, int i) {
                       const Lane& l = x.lane(from.side, from.lane);
                       if (!l.creature || l.creature->id != moverId || x.lane(from.side, dests[us(i)]).creature) return;
                       x.moveCreature(from.side, from.lane, dests[us(i)]);
                   },
                   true);
        };
        scripts.add(334, std::move(s));
    }

    // ---------------------------------------------------------------- IcyLands Creatures (both decks)

    {   // 353 Brigadier Banana Split: "When SELF attacks, deal 2 damage to target opposing Creature on a frozen Landscape."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::AttackDeclared || e.side != src.side || e.lane != src.lane) return;
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane) {
                if (a.opponents(src.side, s2) && lane.frozen && !lane.shielded) cands.push_back({s2, l});
            });
            const int owner = src.side;
            pickCreature(a, owner, "Brigadeiro Banana Split: escolha a Criatura adversária em Terreno congelado que recebe 2 de dano", cands,
                         [](const Game& g, LanePosition p) {
                             const Lane& l = g.player(p.side).lanes[us(p.lane)];
                             return (g.effectiveDefense(p.side, p.lane) - l.damage <= 2 ? 50 : 0) + g.effectiveAttack(p.side, p.lane);
                         },
                         [owner](ScriptAccess& x, LanePosition p) {
                             x.damageCreature(p.side, p.lane, 2, owner);
                             x.settle();   // a Creature that dies from it is gone before the Fight damage
                         });
        };
        scripts.add(353, std::move(s));
    }

    {   // 354 Chocolate TaCody: "At the start of your Fight Phase, if any Landscape in this Lane is frozen, deal 1 damage to each Creature target player controls."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::FightStarted || e.side != src.side) return;
            bool frozen = false;
            for (const LanePosition& p : lanePair(a.g, src.side, src.lane)) frozen = frozen || a.g.player(p.side).lanes[us(p.lane)].frozen;
            if (!frozen) return;
            const int owner = src.side;
            std::vector<PickOption> options;
            std::vector<int> seats;
            for (int s2 = 0; s2 < a.playerCount(); ++s2) {
                if (!a.alive(s2)) continue;
                int theirs = 0, kills = 0;
                forEachCreature(a.g, [&](int cs, int cl, const Lane& lane) {
                    if (cs != s2) return;
                    ++theirs;
                    kills += a.g.effectiveDefense(cs, cl) - lane.damage <= 1 ? 1 : 0;
                });
                options.push_back(PickOption{a.g.player(s2).name + " (" + std::to_string(theirs) + " Criatura(s))", -1,
                                             a.opponents(owner, s2) ? 10 * theirs + 20 * kills : -100 - theirs});
                seats.push_back(s2);
            }
            a.pick(owner, "Chocolate TaCody: escolha o jogador cujas Criaturas recebem 1 de dano", std::move(options),
                   [owner, seats](ScriptAccess& x, int i) {
                       const int target = seats[us(i)];
                       x.say("Chocolate TaCody: 1 de dano em cada Criatura de " + x.g.player(target).name + ".");
                       for (int l = 0; l < kLanes; ++l) x.damageCreature(target, l, 1, owner);
                       x.settle();
                   });
        };
        scripts.add(354, std::move(s));
    }

    {   // 355 Four Star Fudge: "Each time a Landscape becomes frozen, draw a card."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::LandscapeFrozen) return;
            a.say(a.g.player(src.side).lanes[us(src.lane)].creature->displayName() + ": um Terreno congelou.");
            a.drawCards(src.side, 1);
        };
        scripts.add(355, std::move(s));
    }

    {   // 356 Frozen BanaNancy: "At the start of your Fight Phase, if there are 1 or more frozen tokens in this Lane, deal 2 damage to target opponent."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::FightStarted || e.side != src.side) return;
            int tokens = 0;
            for (const LanePosition& p : lanePair(a.g, src.side, src.lane)) tokens += a.g.player(p.side).lanes[us(p.lane)].frozen ? 1 : 0;
            if (tokens < 1) return;
            const int owner = src.side;
            std::vector<PickOption> options;
            std::vector<int> seats;
            for (int s2 = 0; s2 < a.playerCount(); ++s2) {
                if (!a.alive(s2) || !a.opponents(owner, s2)) continue;
                options.push_back(PickOption{a.g.player(s2).name, -1, -a.g.player(s2).hp});
                seats.push_back(s2);
            }
            choose(a, owner, "BanaNancy Congelada: escolha o oponente que recebe 2 de dano", std::move(options),
                   [owner, seats](ScriptAccess& x, int i) {
                       x.say("BanaNancy Congelada: 2 de dano em " + x.g.player(seats[us(i)]).name + ".");
                       x.damagePlayer(seats[us(i)], 2, owner);
                       x.settle();
                   });
        };
        scripts.add(356, std::move(s));
    }

    {   // 357 Ice Cream Captain: "Ice Cream Captain costs 1 less to play for each player that controls a frozen Landscape."
        CardScript s;
        s.selfCostReduction = [](const Game& g, int, const Card&) {
            int players = 0;
            for (int s2 = 0; s2 < g.playerCount(); ++s2) {
                if (!g.alive(s2)) continue;
                bool frozen = false;
                for (const Lane& l : g.player(s2).lanes) frozen = frozen || l.frozen;
                players += frozen ? 1 : 0;
            }
            return players;
        };
        scripts.add(357, std::move(s));
    }

    {   // 358 Ice Cream Sammy: "FLOOP and pay 1 action >>> Choose a Lane. Freeze both Landscapes in that Lane."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            std::vector<std::vector<LanePosition>> lanes;   // every Lane of the table once: its two Landscapes
            std::vector<PickOption> options;
            for (int s2 = 0; s2 < a.playerCount(); ++s2) {
                if (!a.alive(s2)) continue;
                for (int l = 0; l < kLanes; ++l) {
                    std::vector<LanePosition> pair = lanePair(a.g, s2, l);
                    if (pair.size() < 2) continue;
                    if (std::make_pair(pair[1].side, pair[1].lane) < std::make_pair(pair[0].side, pair[0].lane)) continue;   // each Lane once
                    int score = 0;
                    for (const LanePosition& p : pair) score += freezeScore(a.g, side, p);
                    lanes.push_back(pair);
                    options.push_back(PickOption{"Faixa de " + a.g.player(pair[0].side).name + " (" + std::to_string(pair[0].lane + 1) + ") contra " +
                                                     a.g.player(pair[1].side).name + " (" + std::to_string(pair[1].lane + 1) + ")",
                                                 -1, score});
                }
            }
            choose(a, side, "Ice Cream Sammy: escolha a Faixa cujos dois Terrenos congelam", std::move(options), [lanes](ScriptAccess& x, int i) {
                for (const LanePosition& p : lanes[us(i)]) x.freezeLandscape(p.side, p.lane);
            });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            for (int s2 = 0; s2 < g.playerCount(); ++s2) {
                if (!g.alive(s2) || !g.opponents(self, s2)) continue;
                for (const Lane& l : g.player(s2).lanes) if (!l.frozen && l.creature) return true;
            }
            return false;
        };
        scripts.add(358, std::move(s));
    }

    {   // 359 Mint Chocouflage: "While there is no opposing Creature in this Lane, SELF can't be damaged by your opponent's Spells or Creature abilities."
        // "Damage from your opponent's Spells or Creature abilities": Game::damageSource() says whose Spell / which Creature's text is dealing it. Combat damage,
        // burn and Hero abilities are not covered by the text, and while an opposing Creature stands in the Lane the protection is off.
        CardScript s;
        s.damageModifier = [](const Game& g, const ScriptSource& src, int victimSide, int victimLane, int amount) {
            if (src.where != ScriptSource::Where::Creature || victimSide != src.side || victimLane != src.lane) return amount;
            const LanePosition o = g.opposingLane(src.side, src.lane);
            if (g.alive(o.side) && g.player(o.side).lanes[us(o.lane)].creature) return amount;
            const Game::DamageSource& from = g.damageSource();
            const bool spellOrCreature = from.kind == Game::DamageSource::Kind::Spell || from.kind == Game::DamageSource::Kind::CreatureAbility;
            return spellOrCreature && g.opponents(src.side, from.side) ? 0 : amount;
        };
        scripts.add(359, std::move(s));
    }

    {   // 360 Mocha Launcher: "FLOOP and pay 1 action >>> Deal 2 damage to target Creature. If that Creature is destroyed this way, freeze the Landscape it is on."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activatedSpecs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a Criatura que recebe 2 de dano"}}; };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            const Target t = targets.front();
            const int victimId = a.lane(t.side, t.lane).creature->id;
            a.damageCreature(t.side, t.lane, 2, side);
            a.settle();   // the Creature is destroyed by the damage, not later
            const Lane& l = a.lane(t.side, t.lane);
            if (!l.creature || l.creature->id != victimId) {
                a.say("Mocha Launcher destruiu a Criatura: o Terreno dela congela.");
                a.freezeLandscape(t.side, t.lane);
            }
        };
        scripts.add(360, std::move(s));
    }

    {   // 361 Patriot Popsicle: "When Patriot Popsicle enters play, you may freeze a Landscape in this Lane."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            std::vector<LanePosition> cands;
            for (const LanePosition& p : lanePair(a.g, side, lane)) if (!a.g.player(p.side).lanes[us(p.lane)].frozen) cands.push_back(p);
            pickLandscape(a, side, "Picolé Patriota: congelar um Terreno desta Faixa?", cands, [side](const Game& g, LanePosition p) { return freezeScore(g, side, p); },
                          [](ScriptAccess& x, LanePosition p) { x.freezeLandscape(p.side, p.lane); }, true);
        };
        scripts.add(361, std::move(s));
    }

    {   // 362 Smooth Eli: "FLOOP >>> Move target frozen token to a new Landscape."
        // A Landscape never has more than one frozen token (rulebook), so a "new Landscape" is one without a token.
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int, int, bool) -> std::optional<std::string> {
            const int frozen = frozenLandscapes(g);
            int total = 0;
            for (int s2 = 0; s2 < g.playerCount(); ++s2) total += g.alive(s2) ? kLanes : 0;
            if (frozen == 0) return std::string("não há nenhum marcador de congelamento em jogo");
            if (frozen == total) return std::string("todos os Terrenos já estão congelados: não há Terreno novo");
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            std::vector<LanePosition> tokens;
            for (int s2 = 0; s2 < a.playerCount(); ++s2) {
                if (!a.alive(s2)) continue;
                for (int l = 0; l < kLanes; ++l) if (a.g.player(s2).lanes[us(l)].frozen) tokens.push_back({s2, l});
            }
            pickLandscape(a, side, "Smooth Eli: escolha o marcador de congelamento que será movido", tokens,
                          [side](const Game& g, LanePosition p) { return friendly(g, side, p.side) ? (g.player(p.side).lanes[us(p.lane)].creature ? 5 : 12) : -10; },
                          [side](ScriptAccess& x, LanePosition from) {
                              std::vector<LanePosition> dests;
                              for (int s2 = 0; s2 < x.playerCount(); ++s2) {
                                  if (!x.alive(s2)) continue;
                                  for (int l = 0; l < kLanes; ++l) if (!x.g.player(s2).lanes[us(l)].frozen) dests.push_back({s2, l});
                              }
                              pickLandscape(x, side, "Smooth Eli: escolha o novo Terreno do marcador", dests, [side](const Game& g, LanePosition p) { return freezeScore(g, side, p); },
                                            [from](ScriptAccess& y, LanePosition to) {
                                                y.say("Smooth Eli move o marcador de congelamento para outro Terreno.");
                                                y.thawLandscape(from.side, from.lane);
                                                y.freezeLandscape(to.side, to.lane);
                                            });
                          });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            for (int s2 = 0; s2 < g.playerCount(); ++s2) {
                if (!g.alive(s2) || !friendly(g, self, s2)) continue;
                for (const Lane& l : g.player(s2).lanes) if (l.frozen) return true;
            }
            return false;
        };
        scripts.add(362, std::move(s));
    }

    {   // 363 Softie Recruit: "When Softie Recruit enters play, if your opponent does not control a Creature in this Lane, gain 1 action."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const LanePosition o = a.opposingLane(side, lane);
            if ((a.alive(o.side) && a.lane(o.side, o.lane).creature) || a.active() != side) return;
            a.actionsLeft() += 1;
            a.say("Recruta Molenga: " + a.g.player(side).name + " ganha 1 Ação.");
        };
        scripts.add(363, std::move(s));
    }

    {   // 364 Ultra Dog: "FLOOP >>> Freeze target Landscape with a Creature on it."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int, int, bool) -> std::optional<std::string> {
            bool any = false;
            forEachCreature(g, [&](int, int, const Lane&) { any = true; });
            return any ? std::nullopt : std::optional<std::string>("não há nenhum Terreno com uma Criatura");
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane&) { cands.push_back({s2, l}); });
            pickLandscape(a, side, "Ultra Dog: escolha o Terreno com uma Criatura que será congelado", cands,
                          [side](const Game& g, LanePosition p) { return freezeScore(g, side, p); },
                          [](ScriptAccess& x, LanePosition p) { x.freezeLandscape(p.side, p.lane); });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {
            bool any = false;
            forEachCreature(g, [&](int s2, int, const Lane& lane) { any = any || (g.opponents(self, s2) && !lane.frozen); });
            return any;
        };
        scripts.add(364, std::move(s));
    }

    // ---------------------------------------------------------------- Spells

    {   // 377 Staff of Frailty: "Add damage to target Creature until it has 1 DEF remaining."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha a Criatura que fica com 1 de DEF restante"}}; };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            const Target t = targets.front();
            const int remaining = a.effectiveDefense(t.side, t.lane) - a.lane(t.side, t.lane).damage;
            if (remaining <= 1) {
                a.say(a.lane(t.side, t.lane).creature->displayName() + " já tem 1 ou menos de DEF restante.");
                return;
            }
            a.say("Cajado da Fragilidade: " + a.lane(t.side, t.lane).creature->displayName() + " fica com 1 de DEF restante.");
            a.damageCreature(t.side, t.lane, remaining - 1, actor);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int best = 0;
            std::optional<Target> pick;
            forEachCreature(g, [&](int s2, int l, const Lane& lane) {
                if (!g.opponents(self, s2) || lane.shielded) return;
                const int remaining = g.effectiveDefense(s2, l) - lane.damage;
                const int score = remaining >= 4 ? g.effectiveAttack(s2, l) + remaining : 0;
                if (score > best) { best = score; pick = creatureTarget(s2, l); }
            });
            if (!pick) return std::nullopt;
            return std::vector<Target>{*pick};
        };
        scripts.add(377, std::move(s));
    }

    {   // 379 Bail Out: "Put target Creature you own into your hand, then play it for free."
        // "Target": the Spell cannot be played without a Creature you own in play (playRestriction); it is chosen as the Spell resolves.
        CardScript s;
        s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
            bool any = false;
            forEachCreature(g, [&](int s2, int, const Lane& lane) { any = any || ownedBy(*lane.creature, side, s2); });
            return any ? std::nullopt : std::optional<std::string>("você não tem nenhuma Criatura sua em jogo");
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane) { if (ownedBy(*lane.creature, actor, s2) && !lane.shielded) cands.push_back({s2, l}); });
            pickCreature(a, actor, "Bail Out: escolha a sua Criatura que volta para a mão e é jogada de graça", cands,
                         [](const Game& g, LanePosition p) { return g.player(p.side).lanes[us(p.lane)].damage * 2; },
                         [actor](ScriptAccess& x, LanePosition p) {
                             const Card card = *x.lane(p.side, p.lane).creature;
                             x.returnToHand(p.side, p.lane);
                             playFromHandFree(x, actor, card.id, -1, {});
                         });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            bool hurt = false;
            for (const Lane& l : g.player(self).lanes) hurt = hurt || (l.creature && l.damage >= 3);
            if (!hurt) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(379, std::move(s));
    }

    {   // 380 Scorching Serve: "Destroy target opposing Creature. Each opponent draws cards equal to that Creature's cost."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingCreature, std::nullopt, "Escolha a Criatura adversária que é destruída"}}; };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            const Target t = targets.front();
            const int cost = printedCost(*a.lane(t.side, t.lane).creature);
            a.destroyCreature(t.side, t.lane);
            a.say("Saque Escaldante: cada oponente compra " + std::to_string(cost) + " carta(s).");
            for (int s2 = 0; s2 < a.playerCount(); ++s2) {
                if (a.alive(s2) && a.opponents(actor, s2)) a.drawCards(s2, cost);
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int best = 0;
            std::optional<Target> pick;
            forEachCreature(g, [&](int s2, int l, const Lane& lane) {
                if (!g.opponents(self, s2) || lane.shielded) return;
                const int score = worth(g, s2, l) - 3 * printedCost(*lane.creature);
                if (score > best) { best = score; pick = creatureTarget(s2, l); }
            });
            if (!pick || best < 6) return std::nullopt;
            return std::vector<Target>{*pick};
        };
        scripts.add(380, std::move(s));
    }

    {   // 388 Beach Blast: "Reveal the top 3 cards of your deck. Draw 1 card and discard the rest. After playing this, you may put it into your teammate's hand."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>&) {
            const Player& p = a.g.player(actor);
            const int n = std::min<int>(3, static_cast<int>(p.deck.size()));
            if (n == 0) {
                a.say("Explosão na Praia: o baralho de " + p.name + " está vazio.");
            } else {
                std::vector<PickOption> options;   // top card first
                std::string names;
                for (int i = 0; i < n; ++i) {
                    const Card& c = p.deck[p.deck.size() - 1 - us(i)];
                    names += (names.empty() ? "" : ", ") + c.displayName();
                    options.push_back(PickOption{c.displayName(), c.id, c.type == CardType::Creature ? c.attack.value_or(0) + c.defense.value_or(0) : 4 + printedCost(c)});
                }
                a.say("Explosão na Praia: " + p.name + " revela " + names + ".");
                choose(a, actor, "Explosão na Praia: escolha a carta revelada que você compra (as outras são descartadas)", std::move(options), [actor, n](ScriptAccess& x, int i) {
                    Player& pl = x.player(actor);
                    if (static_cast<int>(pl.deck.size()) < n) return;
                    std::swap(pl.deck[pl.deck.size() - 1 - us(i)], pl.deck.back());
                    x.drawOne(actor);
                    for (int k = 1; k < n; ++k) x.discardTop(actor);
                });
            }
            offerToTeammate(a, actor, card);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.empty()) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(388, std::move(s));
    }

    {   // 389 Duet: "Heal 1 damage from a Creature you control and 1 damage from a Creature you do not control."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            auto second = [actor](ScriptAccess& x) {
                std::vector<LanePosition> cands;
                forEachCreature(x.g, [&](int s2, int l, const Lane& lane) { if (s2 != actor && lane.damage > 0) cands.push_back({s2, l}); });
                pickCreature(x, actor, "Dueto: escolha a Criatura que você não controla para curar 1 de dano", cands,
                             [actor](const Game& g, LanePosition p) { return (friendly(g, actor, p.side) ? 30 : -30) + g.player(p.side).lanes[us(p.lane)].damage; },
                             [](ScriptAccess& y, LanePosition p) { y.healCreature(p.side, p.lane, 1); });
            };
            std::vector<LanePosition> mine;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane) { if (s2 == actor && lane.damage > 0) mine.push_back({s2, l}); });
            if (mine.empty()) {
                second(a);
                return;
            }
            pickCreature(a, actor, "Dueto: escolha a Criatura que você controla para curar 1 de dano", mine,
                         [](const Game& g, LanePosition p) { return g.player(p.side).lanes[us(p.lane)].damage; },
                         [second](ScriptAccess& x, LanePosition p) {
                             x.healCreature(p.side, p.lane, 1);
                             second(x);
                         });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int damaged = 0;
            forEachCreature(g, [&](int s2, int, const Lane& lane) { damaged += (friendly(g, self, s2) && lane.damage > 0) ? 1 : 0; });
            if (damaged < 1) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(389, std::move(s));
    }

    {   // 390 Twinsies: "Draw a card and reveal it. Another target player then reveals the top card of their deck. If their costs match, the targeted player draws it."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::OtherPlayer, std::nullopt, "Escolha o outro jogador que revela o topo do baralho"}}; };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const int who = targets.front().side;
            std::optional<Card> mine;
            if (a.drawOne(actor)) {
                mine = a.player(actor).hand.back();
                a.say("Gêmeos: " + a.g.player(actor).name + " compra e revela " + mine->displayName() + " (custo " + std::to_string(printedCost(*mine)) + ").");
            } else {
                a.say("Gêmeos: " + a.g.player(actor).name + " não tem carta para comprar.");
            }
            if (a.g.player(who).deck.empty()) {
                a.say("Gêmeos: o baralho de " + a.g.player(who).name + " está vazio.");
                return;
            }
            const Card theirs = a.g.player(who).deck.back();
            a.say("Gêmeos: " + a.g.player(who).name + " revela " + theirs.displayName() + " (custo " + std::to_string(printedCost(theirs)) + ").");
            if (mine && printedCost(*mine) == printedCost(theirs)) {
                a.say("Os custos coincidem: " + a.g.player(who).name + " compra a carta revelada.");
                a.drawOne(who);
            } else {
                a.say("Os custos não coincidem: a carta fica no topo do baralho.");
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.empty()) return std::nullopt;
            const int mate = teammateOf(g, self);
            return std::vector<Target>{playerTarget(mate >= 0 ? mate : (self + 1) % g.playerCount())};   // the targeted player is the one that benefits
        };
        scripts.add(390, std::move(s));
    }

    {   // 391 Matchy Matchy: "Discard the top 2 cards of your deck. If they have the same cost, deal damage equal to their combined cost to target opponent.
        //                    After playing this, you may put it into your teammate's hand."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Escolha o oponente que recebe o dano"}}; };
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>& targets) {
            std::vector<Card> got;
            for (int i = 0; i < 2 && !a.g.player(actor).deck.empty(); ++i) {
                got.push_back(a.g.player(actor).deck.back());
                a.discardTop(actor);
            }
            std::string names;
            for (const Card& c : got) names += (names.empty() ? "" : " e ") + c.displayName() + " (custo " + std::to_string(printedCost(c)) + ")";
            a.say("Matchy Matchy: " + a.g.player(actor).name + " descarta " + (names.empty() ? std::string("nada: o baralho está vazio") : names) + ".");
            if (got.size() == 2 && printedCost(got[0]) == printedCost(got[1]) && !targets.empty()) {
                const int damage = printedCost(got[0]) + printedCost(got[1]);
                a.say("Os custos são iguais: " + std::to_string(damage) + " de dano em " + a.g.player(targets.front().side).name + ".");
                a.damagePlayer(targets.front().side, damage, actor);
            }
            offerToTeammate(a, actor, card);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.size() < 2) return std::nullopt;
            return std::vector<Target>{playerTarget(firstOpponent(g, self))};
        };
        scripts.add(391, std::move(s));
    }

    {   // 392 Jinx: "Choose two players. Each reveals a random card from their hand. If their costs do not match, they discard those cards."
        // A player with an empty hand reveals nothing, so the costs cannot match: the other player's revealed card is discarded.
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            auto options = [](ScriptAccess& x, int actorSeat, int exclude, std::vector<int>& seats) {
                std::vector<PickOption> out;
                for (int s2 = 0; s2 < x.playerCount(); ++s2) {
                    if (!x.alive(s2) || s2 == exclude) continue;
                    const int hand = static_cast<int>(x.g.player(s2).hand.size());
                    out.push_back(PickOption{x.g.player(s2).name + " (" + std::to_string(hand) + " carta(s) na mão)", -1, x.opponents(actorSeat, s2) ? 10 + hand : -20});
                    seats.push_back(s2);
                }
                return out;
            };
            std::vector<int> firstSeats;
            std::vector<PickOption> firstOptions = options(a, actor, -1, firstSeats);
            choose(a, actor, "Mau Agouro: escolha o primeiro jogador", std::move(firstOptions), [actor, firstSeats, options](ScriptAccess& x, int i) {
                const int first = firstSeats[us(i)];
                std::vector<int> secondSeats;
                std::vector<PickOption> secondOptions = options(x, actor, first, secondSeats);
                choose(x, actor, "Mau Agouro: escolha o segundo jogador", std::move(secondOptions), [first, secondSeats](ScriptAccess& y, int j) {
                    const int second = secondSeats[us(j)];
                    int index[2] = {-1, -1};
                    const int seats[2] = {first, second};
                    for (int k = 0; k < 2; ++k) {
                        const auto& hand = y.g.player(seats[k]).hand;
                        if (hand.empty()) {
                            y.say("Mau Agouro: " + y.g.player(seats[k]).name + " não tem carta na mão para revelar.");
                            continue;
                        }
                        index[k] = static_cast<int>(y.rng()() % hand.size());
                        y.say("Mau Agouro: " + y.g.player(seats[k]).name + " revela " + hand[us(index[k])].displayName() + " (custo " +
                              std::to_string(printedCost(hand[us(index[k])])) + ").");
                    }
                    const bool match = index[0] >= 0 && index[1] >= 0 &&
                                       printedCost(y.g.player(first).hand[us(index[0])]) == printedCost(y.g.player(second).hand[us(index[1])]);
                    if (match) {
                        y.say("Os custos coincidem: ninguém descarta.");
                        return;
                    }
                    y.say("Os custos não coincidem: as cartas reveladas são descartadas.");
                    for (int k = 0; k < 2; ++k) if (index[k] >= 0) y.discardFromHand(seats[k], index[k]);
                });
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int foes = 0;
            for (int s2 = 0; s2 < g.playerCount(); ++s2) foes += (g.alive(s2) && g.opponents(self, s2) && !g.player(s2).hand.empty()) ? 1 : 0;
            if (foes < 2) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(392, std::move(s));
    }

    {   // 397 Bomb Pop: "Destroy target Creature on a frozen Landscape."
        CardScript s;
        s.playRestriction = [](const Game& g, int, const Card&, int) -> std::optional<std::string> {
            bool any = false;
            forEachCreature(g, [&](int, int, const Lane& lane) { any = any || (lane.frozen && !lane.shielded); });
            return any ? std::nullopt : std::optional<std::string>("não há nenhuma Criatura em um Terreno congelado");
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            std::vector<LanePosition> cands;
            forEachCreature(a.g, [&](int s2, int l, const Lane& lane) { if (lane.frozen && !(lane.shielded && a.opponents(actor, s2))) cands.push_back({s2, l}); });
            pickCreature(a, actor, "Bomb Pop: escolha a Criatura em Terreno congelado que é destruída", cands,
                         [actor](const Game& g, LanePosition p) { return g.opponents(actor, p.side) ? worth(g, p.side, p.lane) : -100; },
                         [](ScriptAccess& x, LanePosition p) { x.destroyCreature(p.side, p.lane); });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int best = 0;
            forEachCreature(g, [&](int s2, int l, const Lane& lane) { if (lane.frozen && g.opponents(self, s2)) best = std::max(best, worth(g, s2, l)); });
            if (best < 6) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(397, std::move(s));
    }

    {   // 398 Frozen Lemon Aid: "Count the number of frozen Landscapes, then heal 1 damage from that many friendly Creatures."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            const int n = frozenLandscapes(a.g);
            a.say("Limonada Congelada: há " + std::to_string(n) + " Terreno(s) congelado(s).");
            healSomeFriendly(a, actor, n, {});
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int damaged = 0;
            forEachCreature(g, [&](int s2, int, const Lane& lane) { damaged += (friendly(g, self, s2) && lane.damage > 0) ? 1 : 0; });
            if (frozenLandscapes(g) < 1 || damaged < 1) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(398, std::move(s));
    }

    {   // 399 Ice Sing: "Freeze 1 Landscape controlled by each player, then draw a card."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) { freezeOneOfEach(a, actor, 0); };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            bool lane = false;   // it freezes one of the caster's own Landscapes too: cheap when a Creature already stands on it
            for (const Lane& l : g.player(self).lanes) lane = lane || (!l.frozen && l.creature);
            return lane ? std::optional<std::vector<Target>>(std::vector<Target>{}) : std::nullopt;
        };
        scripts.add(399, std::move(s));
    }

    {   // 400 Slushie Salvo: "Freeze target Landscape. You may move any number of frozen tokens to new Landscapes (1 token per Landscape)."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyLandscape, std::nullopt, "Escolha o Terreno que congela"}}; };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (!targets.empty()) a.freezeLandscape(targets.front().side, targets.front().lane);
            moveFrozenTokens(a, actor, {});
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            std::optional<Target> pick;
            int best = 0;
            for (int s2 = 0; s2 < g.playerCount(); ++s2) {
                if (!g.alive(s2) || !g.opponents(self, s2)) continue;
                for (int l = 0; l < kLanes; ++l) {
                    const int score = freezeScore(g, self, {s2, l});
                    if (score > best) { best = score; pick = landscapeTarget(s2, l); }
                }
            }
            if (!pick) return std::nullopt;
            return std::vector<Target>{*pick};
        };
        scripts.add(400, std::move(s));
    }

    // ---------------------------------------------------------------- Buildings

    {   // 415 Bayou Fountain: "Discard a card >>> Your Creature in this Lane has +1 ATK this turn."
        CardScript s;
        s.activation = ScriptActivation{false, 1, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            if (a.lane(side, lane).creature) a.buffThisTurn(side, lane, 1);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            const Lane& l = g.player(self).lanes[us(lane)];
            const LanePosition o = g.opposingLane(self, lane);
            return l.creature && !l.exhausted && g.player(self).hand.size() >= 4 && g.player(o.side).lanes[us(o.lane)].creature.has_value();
        };
        scripts.add(415, std::move(s));
    }

    {   // 416 Bog Palace: "Your Creature in this Lane has +3 ATK. At the start of each of your turns, discard a card."
        CardScript s;
        s.aura = [](const Game&, const ScriptSource& src, int side, int lane, bool wantAtk) {
            return src.where == ScriptSource::Where::Building && wantAtk && side == src.side && lane == src.lane ? 3 : 0;
        };
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Building || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side) return;
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = src.side;
            c.count = 1;
            c.prompt = "Palácio do Pântano: descarte uma carta";
            a.pushChoice(std::move(c));
        };
        scripts.add(416, std::move(s));
    }

    {   // 417 Sand Castle: "Destroy Sand Castle >>> Put your Creature in this Lane into your hand and then play it for free."
        CardScript s;
        s.activation = ScriptActivation{false, 0, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.destroyBuilding(side, lane);   // the cost
            const Lane& l = a.lane(side, lane);
            if (!l.creature) {
                a.say("Castelo de Areia: não há Criatura sua nesta Faixa.");
                return;
            }
            const Card card = *l.creature;
            a.returnToHand(side, lane);
            playFromHandFree(a, side, card.id, -1, {});
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            const Lane& l = g.player(self).lanes[us(lane)];
            return l.creature && l.damage * 2 >= g.effectiveDefense(self, lane) && l.damage > 0;
        };
        scripts.add(417, std::move(s));
    }

    {   // 418 Crab Skull Island: "FLOOP and pay 1 action >>> If you do not control a Creature in this Lane, reveal cards from the top of your deck until you
        //                         reveal a Creature, then play it in this Lane for free. Shuffle the other revealed cards into your deck."
        // A revealed Creature that cannot be played (frozen Landscape, missing Landscapes, no target) stays on top of the deck.
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            if (a.lane(side, lane).creature) {
                a.say("Ilha da Caveira do Caranguejo: já há uma Criatura sua nesta Faixa.");
                return;
            }
            Player& p = a.player(side);
            std::vector<Card> others;
            std::optional<Card> found;
            std::string names;
            while (!p.deck.empty() && !found) {
                Card c = std::move(p.deck.back());
                p.deck.pop_back();
                names += (names.empty() ? "" : ", ") + c.displayName();
                if (c.type == CardType::Creature) found = std::move(c);
                else others.push_back(std::move(c));
            }
            a.say("Ilha da Caveira do Caranguejo: " + p.name + " revela " + (names.empty() ? std::string("nada (baralho vazio)") : names) + ".");
            // The other revealed cards wait at the BOTTOM of the deck (so nothing the Creature does can draw them) and are shuffled in once it was played.
            const bool hasOthers = !others.empty();
            p.deck.insert(p.deck.begin(), others.begin(), others.end());
            if (!found) {
                if (hasOthers) a.shuffleDeck(side);
                return;
            }
            const Card creature = *found;
            a.player(side).hand.push_back(creature);   // held here only while it is played; it never stays in the hand
            playFromHandFree(a, side, creature.id, lane, [side, creature, hasOthers](ScriptAccess& x, int played) {
                if (played < 0) {   // it could not be played: it goes back on top of the deck, after the other cards were shuffled in
                    auto& hand = x.player(side).hand;
                    for (int i = static_cast<int>(hand.size()) - 1; i >= 0; --i) {
                        if (hand[us(i)].id != creature.id) continue;
                        hand.erase(hand.begin() + i);
                        break;
                    }
                    if (hasOthers) x.shuffleDeck(side);
                    x.player(side).deck.push_back(creature);
                    return;
                }
                if (hasOthers) x.shuffleDeck(side);
            });
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return !g.player(self).lanes[us(lane)].creature.has_value(); };
        scripts.add(418, std::move(s));
    }

    {   // 423 Ice Base: "When Ice Base enters play, freeze both Landscapes in this Lane. You may play Creatures in this Lane, even while a Landscape is frozen."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.say("Base de Gelo congela os dois Terrenos desta Faixa.");
            for (const LanePosition& p : lanePair(a.g, side, lane)) a.freezeLandscape(p.side, p.lane);
        };
        // "You may play Creatures in this Lane, even while a Landscape is frozen": the Building's controller, on its own Landscape of this Lane. That includes
        // replacing a Creature that already stands there (the permission is for the whole Lane; without it the Creature could never be replaced).
        s.allowsFrozenReplace = [](const Game&, const ScriptSource& src, int player, int lane) {
            return src.where == ScriptSource::Where::Building && src.side == player && src.lane == lane;
        };
        scripts.add(423, std::move(s));
    }

    {   // 424 Snow Bank: "FLOOP and remove a frozen token in this Lane >>> Deal 3 damage to target opponent."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activatedSpecs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Escolha o oponente que recebe 3 de dano"}}; };
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            for (const LanePosition& p : lanePair(g, side, lane)) if (g.player(p.side).lanes[us(p.lane)].frozen) return std::nullopt;
            return std::string("não há marcador de congelamento nesta Faixa");
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const int who = targets.front().side;
            std::vector<LanePosition> cands;
            for (const LanePosition& p : lanePair(a.g, side, lane)) if (a.g.player(p.side).lanes[us(p.lane)].frozen) cands.push_back(p);
            pickLandscape(a, side, "Banco de Neve: escolha o marcador de congelamento desta Faixa que é removido", cands,
                          [side](const Game& g, LanePosition p) { return friendly(g, side, p.side) ? 5 : 1; },
                          [side, who](ScriptAccess& x, LanePosition p) {
                              x.thawLandscape(p.side, p.lane);
                              x.say("Banco de Neve: 3 de dano em " + x.g.player(who).name + ".");
                              x.damagePlayer(who, 3, side);
                          });
        };
        scripts.add(424, std::move(s));
    }
}

}  // namespace cw
