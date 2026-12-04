// Card scripts of the group BmoLady (decks "BMO" and "Lady Rainicorn", Collector's Pack cp2). See CardScripts.hpp for the hooks and
// src/scripts/Groups.hpp for the group list. Every card below executes its whole printed text; where the text left a choice open, the
// reading used is written next to the script (and listed in the final report of the group).
//
// Vocabulary used by the rules of this group:
//   * "Lane" is the column of both players: the Creature "in this Lane" that is not yours is the one standing across (opposingLane).
//     "An adjacent Lane" is the column on either side of it, so the Creatures there may belong to either player.
//   * "enters play" is counted by the engine per Landscape (landscapeTags["_entrou"], "_entrouT" = the turn the count belongs to).
//   * "gains N DEF" is a counter that stays while the Creature stays in play: Lane::tags["+DEF"] (added by Game::statTotal).
#include <algorithm>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

constexpr int kHeroBmo = 69, kHeroLady = 70;
constexpr int kBeachMummy = 71, kChestBurster = 73, kDrDeath = 75, kExtraordinarySpider = 76, kGrayEyebat = 78, kGreenMermaid = 80,
              kGreenMerman = 81, kHotEyebat = 82, kImmortalMaizeWalker = 83, kLostGolem = 84, kMaceStump = 85, kMsMummy = 87,
              kPeachDjinni = 88, kRedEyeling = 89, kSandEyebat = 91, kSandhornDevil = 93, kSandsnake = 94, kSandWitch = 95, kShark = 96,
              kTeethLeaf = 97, kTheMariachi = 98, kTreeOfUndeath = 99, kWallOfSand = 100, kWanderingBaldMan = 101;
constexpr int kAbracaAmadeus = 102, kBoneWand = 103, kMagicRingDing = 104, kOgreGas = 105, kSnakeEyeRing = 106, kUnemptyCoffin = 108,
              kZazosMagicSeeds = 109;
constexpr int kPalaceOfBone = 110, kSandSphinx = 111, kSpiritTower = 112;

std::size_t us(int i) { return static_cast<std::size_t>(i); }
bool validLane(int l) { return l >= 0 && l < config::kLaneCount; }
std::string laneText(int lane) { return "faixa " + std::to_string(lane + 1); }

const Card* creatureAt(const Game& g, int side, int lane) {
    if (!g.validSide(side) || !validLane(lane)) return nullptr;
    const auto& c = g.player(side).lanes[us(lane)].creature;
    return c ? &*c : nullptr;
}

// How good a card is to keep (bot hints only).
int cardValue(const Card& c) { return c.cost.value_or(0) * 2 + c.attack.value_or(0) + c.defense.value_or(0) + (c.type == CardType::Creature ? 2 : 0); }
int lifeLeft(const Game& g, int side, int lane) { return g.effectiveDefense(side, lane) - g.player(side).lanes[us(lane)].damage; }

// ----- Creatures that entered play this turn (recorded by the engine on the Landscape of the Lane they entered)

int enteredOnLane(const Game& g, int side, int lane) {
    if (!g.validSide(side) || !validLane(lane)) return 0;
    const auto& tags = g.player(side).lanes[us(lane)].landscapeTags;
    const auto turn = tags.find("_entrouT");
    if (turn == tags.end() || turn->second != g.turnNumber()) return 0;
    const auto n = tags.find("_entrou");
    return n == tags.end() ? 0 : n->second;
}

int enteredByPlayer(const Game& g, int side) {
    int n = 0;
    for (int lane = 0; lane < config::kLaneCount; ++lane) n += enteredOnLane(g, side, lane);
    return n;
}

int enteredEverywhere(const Game& g) {
    int n = 0;
    for (int side = 0; side < g.playerCount(); ++side) n += enteredByPlayer(g, side);
    return n;
}

// ----- places

struct Spot {
    int side;
    int lane;
};

// The Creatures standing in the two Lanes next to `lane` (the slot of `side` and the one across from it).
std::vector<Spot> adjacentCreatures(const Game& g, int side, int lane) {
    std::vector<Spot> out;
    for (const int d : {-1, 1}) {
        const int next = lane + d;
        if (!validLane(next)) continue;
        if (creatureAt(g, side, next)) out.push_back({side, next});
        const LanePosition across = g.opposingLane(side, next);
        if (g.alive(across.side) && across.side != side && creatureAt(g, across.side, across.lane)) out.push_back({across.side, across.lane});
    }
    return out;
}

// "Target opposing Creature in this Lane": the one standing across from (side, lane), when it can be targeted (Cave of Solitude protects it).
std::optional<LanePosition> opposingTarget(const Game& g, int side, int lane) {
    if (!g.validSide(side) || !validLane(lane)) return std::nullopt;
    const LanePosition across = g.opposingLane(side, lane);
    if (!g.alive(across.side) || !g.opponents(side, across.side)) return std::nullopt;
    const Lane& l = g.player(across.side).lanes[us(across.lane)];
    if (!l.creature || l.shielded) return std::nullopt;
    return across;
}

bool anyTargetableCreature(const Game& g, int actor) {
    for (int side = 0; side < g.playerCount(); ++side) {
        if (!g.alive(side)) continue;
        for (const Lane& l : g.player(side).lanes)
            if (l.creature && !(l.shielded && g.opponents(actor, side))) return true;
    }
    return false;
}

// ----- events

bool startOfYourTurn(const ScriptSource& src, const ScriptEvent& e) {
    return src.where == ScriptSource::Where::Creature && e.kind == ScriptEvent::Kind::TurnStarted && e.side == src.side;
}

// ----- effects shared by several cards

// One decision with a list of options: a single option is taken without asking.
void chooseOne(ScriptAccess& a, int chooser, const std::string& prompt, std::vector<PickOption> options, std::function<void(ScriptAccess&, int)> onPick) {
    if (options.empty()) return;
    if (options.size() == 1) {
        onPick(a, 0);
        return;
    }
    a.pick(chooser, prompt, std::move(options), std::move(onPick));
}

int randomBelow(ScriptAccess& a, int n) { return static_cast<int>(a.rng()() % static_cast<unsigned>(n)); }

// "Put the top card of your deck into your discard pile" (not a discard from the hand: no discard reaction runs). Returns the card, if any.
std::optional<Card> millTop(ScriptAccess& a, int side, const std::string& who) {
    Player& p = a.player(side);
    if (p.deck.empty()) return std::nullopt;
    Card c = std::move(p.deck.back());
    p.deck.pop_back();
    a.say(who + ": " + c.displayName() + " vai do topo do baralho de " + p.name + " para a pilha de descarte.");
    const Card copy = c;
    a.player(c.owner >= 0 ? c.owner : side).discard.push_back(std::move(c));
    return copy;
}

// Lady Rainicorn: a Creature went to `side`'s hand from play or from the discard pile. During the turn of `side`, the second one heals 2 HP
// (read as "once per turn, when the 2nd Creature is returned": the text says "if you return 2 or more", not "for each").
void noteReturnToHand(ScriptAccess& a, int side) {
    Player& p = a.player(side);
    if (!p.hero || p.hero->id != kHeroLady || a.active() != side) return;
    int& turn = p.tags["_lady_turno"];
    int& count = p.tags["_lady_devolvidas"];
    if (turn != a.turn()) {
        turn = a.turn();
        count = 0;
    }
    if (++count == 2) {
        a.say("Lady Rainicorn: " + p.name + " devolveu 2 Criaturas para a mão neste turno e cura 2 PV.");
        a.healPlayer(side, 2);
    }
}

// Moves a card of the discard pile to its owner's hand (the owner is `side`: every effect here says "your discard pile").
void returnFromDiscard(ScriptAccess& a, int side, int index, const std::string& who) {
    Player& p = a.player(side);
    if (index < 0 || index >= static_cast<int>(p.discard.size())) return;
    Card c = p.discard[us(index)];
    p.discard.erase(p.discard.begin() + index);
    a.say(who + ": " + c.displayName() + " volta da pilha de descarte para a mão de " + p.name + ".");
    const bool creature = c.type == CardType::Creature;
    p.hand.push_back(std::move(c));
    if (creature) noteReturnToHand(a, side);
}

// "Return a random <kind of card> from your discard pile to your hand."
void returnRandomFromDiscard(ScriptAccess& a, int side, const std::string& who, const std::function<bool(const Card&)>& wanted, const std::string& kind) {
    const Player& p = a.player(side);
    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(p.discard.size()); ++i)
        if (wanted(p.discard[us(i)])) candidates.push_back(i);
    if (candidates.empty()) {
        a.say(who + ": não há " + kind + " na pilha de descarte de " + p.name + ".");
        return;
    }
    returnFromDiscard(a, side, candidates[us(randomBelow(a, static_cast<int>(candidates.size())))], who);
}

bool hasInDiscard(const Game& g, int side, const std::function<bool(const Card&)>& wanted) {
    const auto& d = g.player(side).discard;
    return std::any_of(d.begin(), d.end(), wanted);
}

bool isSwampCreature(const Card& c) { return c.type == CardType::Creature && c.landscape == LandscapeType::UselessSwamp; }
bool isCreatureCard(const Card& c) { return c.type == CardType::Creature; }
bool costsNothing(const Card& c) { return c.cost && *c.cost == 0; }

// 1 damage (or `amount`) to every opposing Creature.
void damageEachOpposing(ScriptAccess& a, int side, int amount) {
    std::vector<Spot> spots;
    for (int seat = 0; seat < a.playerCount(); ++seat) {
        if (!a.alive(seat) || !a.opponents(side, seat)) continue;
        for (int lane = 0; lane < config::kLaneCount; ++lane)
            if (a.lane(seat, lane).creature) spots.push_back({seat, lane});
    }
    for (const Spot& s : spots) a.damageCreature(s.side, s.lane, amount, side);
}

// The opponent `target` discards `count` cards of their own choice.
void makeDiscard(ScriptAccess& a, int target, int count, const std::string& prompt) {
    if (count <= 0 || !a.alive(target)) return;
    PendingChoice c;
    c.kind = PendingChoice::Kind::Discard;
    c.player = target;
    c.count = count;
    c.prompt = prompt;
    a.pushChoice(std::move(c));
}

std::optional<Target> theOnlyOpponentOrBest(const Game& g, int self, int handIndex) {
    std::optional<Target> best;
    int bestHand = -1;
    for (const Target& t : g.legalTargetsFor(handIndex, 0)) {
        const int hand = static_cast<int>(g.player(t.side).hand.size());
        if (hand > bestHand) {
            bestHand = hand;
            best = t;
        }
    }
    (void)self;
    return best;
}

// ================================================================ Heroes

void addBmo(CardScripts& scripts) {
    CardScript s;
    s.heroCanUse = [](const Game& g, int side) -> ActionResult {
        if (g.player(side).hand.empty()) return {false, "BMO: você não tem carta na mão para descartar"};
        if (!anyTargetableCreature(g, side)) return {false, "BMO: não há Criatura que possa receber o dano"};
        return {true, "ok"};
    };
    s.heroSpecs = [](const Game&, int) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "BMO: escolha a Criatura que recebe 1 de dano"}};
    };
    // "Discard a card from your hand >>> Deal 1 damage to target Creature": the cost (which card) is chosen first, then the damage is dealt.
    s.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        const Target t = targets.front();
        const Player& me = a.player(side);
        std::vector<PickOption> options;
        for (const Card& c : me.hand) options.push_back(PickOption{c.displayName(), c.id, 100 - cardValue(c)});
        chooseOne(a, side, "BMO: descarte uma carta da mão (custo)", std::move(options), [side, t](ScriptAccess& x, int index) {
            if (index < 0 || index >= static_cast<int>(x.player(side).hand.size())) return;
            x.say("BMO: descarta uma carta e causa 1 de dano.");
            x.discardFromHand(side, index);
            x.damageCreature(t.side, t.lane, 1, side);
        });
    };
    s.botHero = [](const Game& g, int self) -> std::optional<std::vector<Target>> {
        if (g.player(self).hand.size() < 3) return std::nullopt;
        std::optional<Target> best;
        int bestScore = 0;
        for (int seat = 0; seat < g.playerCount(); ++seat) {
            if (!g.alive(seat) || !g.opponents(self, seat)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const Lane& l = g.player(seat).lanes[us(lane)];
                if (!l.creature || l.shielded || lifeLeft(g, seat, lane) > 1) continue;   // only to finish a Creature
                const int score = 10 + g.effectiveAttack(seat, lane) * 2;
                if (score > bestScore) {
                    bestScore = score;
                    Target t;
                    t.side = seat;
                    t.lane = lane;
                    best = t;
                }
            }
        }
        if (!best) return std::nullopt;
        return std::vector<Target>{*best};
    };
    scripts.add(kHeroBmo, std::move(s));
}

void addLady(CardScripts& scripts) {
    CardScript s;
    s.heroCanUse = [](const Game&, int) {
        return ActionResult{false, "Lady Rainicorn é passiva: cura 2 PV quando você devolve 2 ou mais Criaturas para a mão durante o seu turno"};
    };
    // Returns from play: every Creature that goes back to its owner's hand fires CreatureLeft with amount 2. Returns from the discard pile
    // are counted by returnFromDiscard (the cards of this group that do it).
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Hero || e.kind != ScriptEvent::Kind::CreatureLeft || e.amount != 2 || !e.card) return;
        if (e.card->type != CardType::Creature) return;
        const int owner = e.card->owner >= 0 ? e.card->owner : e.side;
        if (owner == src.side) noteReturnToHand(a, src.side);
    };
    scripts.add(kHeroLady, std::move(s));
}

// ================================================================ Creatures

// FLOOP >>> Return a Creature in an adjacent Lane to its owner's hand.
// "Return a Creature" is not a target: the player chooses when the ability resolves (any Creature of either player in either adjacent Lane).
void addBeachMummy(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const auto spots = adjacentCreatures(a.g, side, lane);
        std::vector<PickOption> options;
        for (const Spot& sp : spots) {
            const Card& c = *a.lane(sp.side, sp.lane).creature;
            const bool mine = !a.opponents(side, sp.side);
            options.push_back(PickOption{c.displayName() + " (" + a.name(sp.side) + ", " + laneText(sp.lane) + ")", c.id,
                                         (mine ? -40 : 10) + cardValue(c)});
        }
        if (options.empty()) {
            a.say("Múmia da Praia: não há Criatura em uma faixa adjacente.");
            return;
        }
        chooseOne(a, side, "Múmia da Praia: escolha a Criatura que volta para a mão do dono", std::move(options), [spots](ScriptAccess& x, int index) {
            const Spot sp = spots[us(index)];
            if (x.lane(sp.side, sp.lane).creature) x.returnToHand(sp.side, sp.lane);
        });
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        for (const Spot& sp : adjacentCreatures(g, self, lane))
            if (g.opponents(self, sp.side) && g.effectiveAttack(sp.side, sp.lane) >= 2) return true;
        return false;
    };
    scripts.add(kBeachMummy, std::move(s));
}

// At the start of your turn, deal 3 damage to each opponent who has no cards in hand.
void addChestBurster(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (!startOfYourTurn(src, e)) return;
        for (int seat = 0; seat < a.playerCount(); ++seat) {
            if (!a.alive(seat) || !a.opponents(src.side, seat) || !a.player(seat).hand.empty()) continue;
            a.say(src.card->displayName() + ": " + a.name(seat) + " não tem cartas na mão e recebe 3 de dano.");
            a.damagePlayer(seat, 3, src.side);
        }
    };
    scripts.add(kChestBurster, std::move(s));
}

// FLOOP and destroy a Creature you control >>> Destroy target opposing Creature in this Lane.
// The Creature that is destroyed as the cost is chosen among the ones you control (Dr. Death himself included). The target is the one across
// from him, so the ability cannot be used without one (and a Creature protected by Cave of Solitude is not a target).
void addDrDeath(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (!opposingTarget(g, side, lane)) return "não há Criatura adversária que possa ser alvo nesta faixa";
        return std::nullopt;
    };
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        std::vector<PickOption> options;
        std::vector<int> lanes;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const auto& c = a.lane(side, i).creature;
            if (!c) continue;
            lanes.push_back(i);
            options.push_back(PickOption{c.value().displayName() + " (" + laneText(i) + ")", c->id, 100 - cardValue(*c)});
        }
        chooseOne(a, side, "Dr. Morte: destrua uma Criatura que você controla", std::move(options), [side, lane, lanes](ScriptAccess& x, int index) {
            const int own = lanes[us(index)];
            if (x.lane(side, own).creature) {
                x.say("Dr. Morte: " + x.lane(side, own).creature->displayName() + " é destruída como custo.");
                x.destroyCreature(side, own);
            }
            if (const auto target = opposingTarget(x.g, side, lane)) {
                x.say("Dr. Morte destrói " + x.lane(target->side, target->lane).creature->displayName() + ".");
                x.destroyCreature(target->side, target->lane);
            }
        });
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        const auto target = opposingTarget(g, self, lane);
        if (!target) return false;
        int weakest = 1 << 20;
        for (int i = 0; i < config::kLaneCount; ++i)
            if (const Card* c = creatureAt(g, self, i)) weakest = std::min(weakest, cardValue(*c));
        const Card* foe = creatureAt(g, target->side, target->lane);
        return foe && cardValue(*foe) >= weakest + 3;
    };
    scripts.add(kDrDeath, std::move(s));
}

// At the start of your turn, deal 1 damage to target opponent for every 5 cards in your discard pile.
void addExtraordinarySpider(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (!startOfYourTurn(src, e)) return;
        const int n = static_cast<int>(a.player(src.side).discard.size()) / 5;
        if (n <= 0) return;
        std::vector<int> foes;
        for (int seat = 0; seat < a.playerCount(); ++seat)
            if (a.alive(seat) && a.opponents(src.side, seat)) foes.push_back(seat);
        const int side = src.side;
        const std::string who = src.card->displayName();
        std::vector<PickOption> options;
        for (const int seat : foes) options.push_back(PickOption{a.name(seat), -1, 100 - a.player(seat).hp});
        chooseOne(a, side, who + ": escolha o oponente que recebe " + std::to_string(n) + " de dano", std::move(options),
                  [side, n, who, foes](ScriptAccess& x, int index) {
                      const int seat = foes[us(index)];
                      x.say(who + ": " + std::to_string(n) + " de dano em " + x.name(seat) + " (1 para cada 5 cartas no descarte).");
                      x.damagePlayer(seat, n, side);
                  });
    };
    scripts.add(kExtraordinarySpider, std::move(s));
}

// Pay 1 action >>> Return a random Useless Swamp Creature from your discard pile to your hand.
// Not a target, so it may be used even when the pile has none (the Action is spent and nothing is returned); the bot does not.
void addGrayEyebat(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{false, 0, 0, 1};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        returnRandomFromDiscard(a, side, "Morcego-Olho Cinza", isSwampCreature, "Criatura do Pântano Inútil");
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) { return g.player(self).hand.size() < 7 && hasInDiscard(g, self, isSwampCreature); };
    scripts.add(kGrayEyebat, std::move(s));
}

// Destroy Green Mermaid >>> Deal 1 damage to each opposing Creature.
// Destroying her is the cost, paid first; the damage is dealt afterwards even though she is gone.
void addGreenMermaid(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{false, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        if (!a.lane(side, lane).creature) return;
        a.say("Sereia Verde se destrói: 1 de dano em cada Criatura adversária.");
        a.destroyCreature(side, lane);
        damageEachOpposing(a, side, 1);
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        int kills = 0;
        for (int seat = 0; seat < g.playerCount(); ++seat) {
            if (!g.alive(seat) || !g.opponents(self, seat)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane)
                if (creatureAt(g, seat, lane) && lifeLeft(g, seat, lane) <= 1) ++kills;
        }
        return kills >= 2;
    };
    scripts.add(kGreenMermaid, std::move(s));
}

// FLOOP >>> Put the top card of your deck into your discard pile. Deal damage to each opposing Creature equal to the discarded card's action cost.
// The action cost is the printed cost of the discarded card. With an empty deck nothing is discarded and no damage is dealt.
void addGreenMerman(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        const auto milled = millTop(a, side, "Tritão Verde");
        if (!milled) {
            a.say("Tritão Verde: o baralho de " + a.name(side) + " está vazio.");
            return;
        }
        const int cost = milled->cost.value_or(0);
        if (cost <= 0) {
            a.say("Tritão Verde: " + milled->displayName() + " custa 0, nenhum dano.");
            return;
        }
        a.say("Tritão Verde: " + std::to_string(cost) + " de dano em cada Criatura adversária (custo de " + milled->displayName() + ").");
        damageEachOpposing(a, side, cost);
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        if (g.player(self).deck.empty()) return false;
        for (int seat = 0; seat < g.playerCount(); ++seat)
            for (int lane = 0; g.alive(seat) && g.opponents(self, seat) && lane < config::kLaneCount; ++lane)
                if (creatureAt(g, seat, lane)) return true;
        return false;
    };
    scripts.add(kGreenMerman, std::move(s));
}

// Play Hot Eyebat only if you have 10 or more cards in your discard pile.
void addHotEyebat(CardScripts& scripts) {
    CardScript s;
    s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
        if (g.player(side).discard.size() < 10) return "Morcego-Olho Quente só pode ser jogado com 10 ou mais cartas na sua pilha de descarte";
        return std::nullopt;
    };
    scripts.add(kHotEyebat, std::move(s));
}

// While Immortal Maize Walker is on a Cornfield Landscape, its ATK value is tripled (after every other bonus; a face-down Landscape has no type).
void addImmortalMaizeWalker(CardScripts& scripts) {
    CardScript s;
    s.attackMultiplier = [](const Game& g, int side, int lane) {
        const bool onCornfield = !g.player(side).lanes[us(lane)].faceDown && g.player(side).landscapes[us(lane)] == LandscapeType::Cornfield;
        return onCornfield ? 3 : 1;
    };
    scripts.add(kImmortalMaizeWalker, std::move(s));
}

// Lost Golem costs 1 less to play for each other Creature you have played this turn.
void addLostGolem(CardScripts& scripts) {
    CardScript s;
    s.selfCostReduction = [](const Game& g, int player, const Card&) { return enteredByPlayer(g, player); };
    scripts.add(kLostGolem, std::move(s));
}

// Destroy Mace Stump >>> Target opponent discards a card for every 5 cards in your discard pile.
// Destroying it is the cost, paid first: Mace Stump itself is already in the discard pile when the cards are counted.
void addMaceStump(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{false, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Toco de Maça: escolha o oponente que descarta"}};
    };
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        a.destroyCreature(side, lane);
        const int n = static_cast<int>(a.player(side).discard.size()) / 5;
        a.say("Toco de Maça se destrói: " + a.name(targets.front().side) + " descarta " + std::to_string(n) + " carta(s).");
        makeDiscard(a, targets.front().side, n, "Toco de Maça: descarte " + std::to_string(n) + " carta(s)");
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        const int n = static_cast<int>(g.player(self).discard.size() + 1) / 5;
        if (n < 2) return false;
        for (int seat = 0; seat < g.playerCount(); ++seat)
            if (g.alive(seat) && g.opponents(self, seat) && g.player(seat).hand.size() >= 2) return true;
        return false;
    };
    scripts.add(kMaceStump, std::move(s));
}

// At the start of your turn, you may return Ms. Mummy to its owner's hand. If you do, target SandyLands Creature you control gains 1 DEF.
// "Target SandyLands Creature you control" is chosen once she is back in the hand (she is Rainbow, so she is never her own target);
// with no SandyLands Creature the return still happens and nothing gains DEF. The DEF stays while that Creature is in play.
void addMsMummy(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (!startOfYourTurn(src, e)) return;
        const int side = src.side, lane = src.lane;
        bool hasTarget = false;
        for (int i = 0; i < config::kLaneCount; ++i)
            if (creatureAt(a.g, side, i)) hasTarget = hasTarget || (i != lane && a.g.creatureHasType(side, i, LandscapeType::SandyLands));
        a.pick(side, "Sra. Múmia: devolver para a mão de seu dono? (uma Criatura das Terras Arenosas sua ganha 1 DEF)",
               {PickOption{"Devolver Sra. Múmia para a mão", kMsMummy, hasTarget ? 5 : -1}},
               [side, lane](ScriptAccess& x, int) {
                   const auto& here = x.lane(side, lane).creature;
                   if (!here || here->id != kMsMummy) return;
                   x.say("Sra. Múmia volta para a mão.");
                   x.returnToHand(side, lane);
                   std::vector<PickOption> options;
                   std::vector<int> lanes;
                   for (int i = 0; i < config::kLaneCount; ++i) {
                       const auto& c = x.lane(side, i).creature;
                       if (!c || !x.g.creatureHasType(side, i, LandscapeType::SandyLands)) continue;
                       lanes.push_back(i);
                       options.push_back(PickOption{c->displayName() + " (" + laneText(i) + ")", c->id, cardValue(*c) + x.lane(side, i).damage});
                   }
                   if (options.empty()) {
                       x.say("Sra. Múmia: você não controla Criatura das Terras Arenosas.");
                       return;
                   }
                   chooseOne(x, side, "Sra. Múmia: escolha a Criatura das Terras Arenosas que ganha 1 DEF", std::move(options), [side, lanes](ScriptAccess& y, int index) {
                       const int target = lanes[us(index)];
                       if (!y.lane(side, target).creature) return;
                       ++y.lane(side, target).tags["+DEF"];
                       y.say(y.lane(side, target).creature->displayName() + " ganha 1 DEF.");
                   });
               },
               true);
    };
    scripts.add(kMsMummy, std::move(s));
}

// When a SandyLands Creature enters play under your control, Peach Djinni has +1 ATK this turn.
// "A SandyLands Creature" includes Peach Djinni herself if she were one (she is Rainbow, so in practice it never does).
void addPeachDjinni(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || e.side != src.side) return;
        if (!a.g.creatureHasType(e.side, e.lane, LandscapeType::SandyLands)) return;   // "a SandyLands Creature" (as it is in play)
        a.buffThisTurn(src.side, src.lane, 1);
    };
    scripts.add(kPeachDjinni, std::move(s));
}

// FLOOP >>> Return a card with cost 0 from your discard pile to your hand. The player chooses the card (nothing says random).
void addRedEyeling(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        const Player& p = a.player(side);
        std::vector<PickOption> options;
        std::vector<int> indices;
        for (int i = 0; i < static_cast<int>(p.discard.size()); ++i) {
            const Card& c = p.discard[us(i)];
            if (!costsNothing(c)) continue;
            indices.push_back(i);
            options.push_back(PickOption{c.displayName(), c.id, cardValue(c)});
        }
        if (options.empty()) {
            a.say("Olhinho Vermelho: não há carta com custo 0 na pilha de descarte de " + p.name + ".");
            return;
        }
        chooseOne(a, side, "Olhinho Vermelho: escolha a carta com custo 0 que volta para a mão", std::move(options), [side, indices](ScriptAccess& x, int index) {
            returnFromDiscard(x, side, indices[us(index)], "Olhinho Vermelho");
        });
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) { return g.player(self).hand.size() < 7 && hasInDiscard(g, self, costsNothing); };
    scripts.add(kRedEyeling, std::move(s));
}

// When another Creature enters play under your control, Sand Eyebat gains 1 DEF.
void addSandEyebat(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || e.side != src.side) return;
        if (e.lane == src.lane) return;   // another Creature
        ++a.lane(src.side, src.lane).tags["+DEF"];
        a.say(src.card->displayName() + " ganha 1 DEF.");
    };
    scripts.add(kSandEyebat, std::move(s));
}

// When Sandhorn Devil enters play, deal 1 damage to every Creature in play (including your own).
// "Every Creature in play" includes Sandhorn Devil himself, who is already in play when the damage is dealt.
void addSandhornDevil(CardScripts& scripts) {
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        std::vector<Spot> spots;
        for (int seat = 0; seat < a.playerCount(); ++seat) {
            if (!a.alive(seat)) continue;
            for (int lane = 0; lane < config::kLaneCount; ++lane)
                if (a.lane(seat, lane).creature) spots.push_back({seat, lane});
        }
        a.say("Demônio Chifre de Areia: 1 de dano em cada Criatura em jogo.");
        for (const Spot& sp : spots) a.damageCreature(sp.side, sp.lane, 1, side);
    };
    scripts.add(kSandhornDevil, std::move(s));
}

// When Sandsnake enters play, deal 4 damage to target opposing Creature in this Lane.
void addSandsnake(CardScripts& scripts) {
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const auto target = opposingTarget(a.g, side, lane);
        if (!target) return;
        a.say("Cobra-da-Areia: 4 de dano em " + a.lane(target->side, target->lane).creature->displayName() + ".");
        a.damageCreature(target->side, target->lane, 4, side);
    };
    scripts.add(kSandsnake, std::move(s));
}

// When SandWitch or another Creature enters play under your control, deal 1 damage to your opponent.
void addSandWitch(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || e.side != src.side) return;
        const int foe = a.opponentOf(src.side, src.lane);
        if (foe == src.side || !a.alive(foe)) return;
        a.say(src.card->displayName() + ": 1 de dano em " + a.name(foe) + ".");
        a.damagePlayer(foe, 1, src.side);
    };
    scripts.add(kSandWitch, std::move(s));
}

// When a SandyLands Creature enters play during your turn (including Shark), it has +1 ATK this turn. (Any Creature that enters during your turn.)
void addShark(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || a.active() != src.side) return;
        if (!a.g.creatureHasType(e.side, e.lane, LandscapeType::SandyLands)) return;
        a.buffThisTurn(e.side, e.lane, 1);
    };
    scripts.add(kShark, std::move(s));
}

// If you have 10 or more cards in your discard pile, pay 2 fewer Actions to play Teeth Leaf. (The engine's cost reductions also lower the
// Landscape requirement, like every other "costs N less" card.)
void addTeethLeaf(CardScripts& scripts) {
    CardScript s;
    s.selfCostReduction = [](const Game& g, int player, const Card&) { return g.player(player).discard.size() >= 10 ? 2 : 0; };
    scripts.add(kTeethLeaf, std::move(s));
}

// FLOOP >>> Deal 1 damage to target Creature for each Creature that entered play this turn. (Every Creature of every player, counted when it resolves.)
void addTheMariachi(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "O Mariachi: escolha a Criatura que recebe o dano"}};
    };
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        const int n = enteredEverywhere(a.g);
        if (n <= 0 || !a.lane(targets.front().side, targets.front().lane).creature) {
            a.say("O Mariachi: nenhuma Criatura entrou em jogo neste turno.");
            return;
        }
        a.say("O Mariachi: " + std::to_string(n) + " de dano (Criaturas que entraram em jogo neste turno).");
        a.damageCreature(targets.front().side, targets.front().lane, n, side);
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        if (enteredEverywhere(g) < 2) return false;
        for (int seat = 0; seat < g.playerCount(); ++seat)
            for (int lane = 0; g.alive(seat) && g.opponents(self, seat) && lane < config::kLaneCount; ++lane)
                if (creatureAt(g, seat, lane)) return true;
        return false;
    };
    scripts.add(kTheMariachi, std::move(s));
}

// FLOOP >>> Return a random Creature from your discard pile to your hand.
void addTreeOfUndeath(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        returnRandomFromDiscard(a, side, "Árvore da Não-Morte", isCreatureCard, "Criatura");
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) { return g.player(self).hand.size() < 7 && hasInDiscard(g, self, isCreatureCard); };
    scripts.add(kTreeOfUndeath, std::move(s));
}

// If one or more other SandyLands Creatures enter play during your turn, Wall of Sand has +2 ATK this turn. (+2 once per turn, not per Creature.)
void addWallOfSand(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureEntered || a.active() != src.side) return;
        if (e.side == src.side && e.lane == src.lane) return;   // other Creatures
        if (!a.g.creatureHasType(e.side, e.lane, LandscapeType::SandyLands)) return;
        int& done = a.lane(src.side, src.lane).tags["_muralha"];
        if (done == a.turn()) return;
        done = a.turn();
        a.buffThisTurn(src.side, src.lane, 2);
    };
    scripts.add(kWallOfSand, std::move(s));
}

// At the start of your turn, put the top card of your deck into your discard pile.
void addWanderingBaldMan(CardScripts& scripts) {
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (!startOfYourTurn(src, e)) return;
        millTop(a, src.side, src.card->displayName());
    };
    scripts.add(kWanderingBaldMan, std::move(s));
}

// ================================================================ Spells

// Target opponent discards a card from their hand for every 5 cards in your discard pile.
// (Counted when the Spell resolves, before the Spell itself goes to the discard pile.)
void addAbracaAmadeus(CardScripts& scripts) {
    CardScript s;
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Abraca Amadeus: escolha o oponente que descarta"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        const int n = static_cast<int>(a.player(actor).discard.size()) / 5;
        a.say("Abraca Amadeus: " + a.name(targets.front().side) + " descarta " + std::to_string(n) + " carta(s).");
        makeDiscard(a, targets.front().side, n, "Abraca Amadeus: descarte " + std::to_string(n) + " carta(s)");
    };
    s.botSpell = [](const Game& g, int self, int handIndex) -> std::optional<std::vector<Target>> {
        if (g.player(self).discard.size() < 5) return std::nullopt;
        const auto t = theOnlyOpponentOrBest(g, self, handIndex);
        if (!t || g.player(t->side).hand.empty()) return std::nullopt;
        return std::vector<Target>{*t};
    };
    scripts.add(kAbracaAmadeus, std::move(s));
}

// Play only if you control a Useless Swamp Creature. Target opponent discards a card from their hand.
void addBoneWand(CardScripts& scripts) {
    CardScript s;
    s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
        for (int lane = 0; lane < config::kLaneCount; ++lane)
            if (g.player(side).lanes[us(lane)].creature && g.creatureHasType(side, lane, LandscapeType::UselessSwamp)) return std::nullopt;
        return "Varinha de Osso só pode ser jogada se você controlar uma Criatura do Pântano Inútil";
    };
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Varinha de Osso: escolha o oponente que descarta"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        a.say("Varinha de Osso: " + a.name(targets.front().side) + " descarta uma carta.");
        makeDiscard(a, targets.front().side, 1, "Varinha de Osso: descarte uma carta");
    };
    s.botSpell = [](const Game& g, int self, int handIndex) -> std::optional<std::vector<Target>> {
        const auto t = theOnlyOpponentOrBest(g, self, handIndex);
        if (!t || g.player(t->side).hand.empty()) return std::nullopt;
        return std::vector<Target>{*t};
    };
    scripts.add(kBoneWand, std::move(s));
}

// Each of your Creatures has +1 ATK this turn for every 5 cards in your discard pile.
void addMagicRingDing(CardScripts& scripts) {
    CardScript s;
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        const int n = static_cast<int>(a.player(actor).discard.size()) / 5;
        a.say("Anel Mágico Ding: cada Criatura de " + a.name(actor) + " ganha +" + std::to_string(n) + " ATQ neste turno.");
        if (n <= 0) return;
        for (int lane = 0; lane < config::kLaneCount; ++lane)
            if (a.lane(actor, lane).creature) a.buffThisTurn(actor, lane, n);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (g.openingRestricted() || g.player(self).discard.size() < 5) return std::nullopt;
        int ready = 0;
        for (const Lane& l : g.player(self).lanes) ready += l.creature && !l.exhausted;
        if (ready == 0) return std::nullopt;
        return std::vector<Target>{};
    };
    scripts.add(kMagicRingDing, std::move(s));
}

// Reveal the top 3 cards of your deck. Put one of them on the bottom of your deck and discard the rest.
// The cards stay on top of the deck (shown in the log and in the choice) while the player chooses the one that goes to the bottom; the rest are
// discarded (a real discard: CardDiscarded and the cards' own "when discarded" effects run). With fewer than 3 cards, the ones there are used.
void addOgreGas(CardScripts& scripts) {
    CardScript s;
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        const Player& p = a.player(actor);
        const int n = std::min(3, static_cast<int>(p.deck.size()));
        if (n == 0) {
            a.say("Gás de Ogro: o baralho de " + p.name + " está vazio.");
            return;
        }
        std::vector<int> ids;
        std::vector<PickOption> options;
        std::string names;
        for (int k = 0; k < n; ++k) {
            const Card& c = p.deck[p.deck.size() - 1 - us(k)];
            ids.push_back(c.id);
            options.push_back(PickOption{c.displayName(), c.id, cardValue(c)});
            names += (names.empty() ? "" : ", ") + c.displayName();
        }
        a.say("Gás de Ogro: " + p.name + " revela " + names + ".");
        chooseOne(a, actor, "Gás de Ogro: escolha a carta que vai para o fundo do baralho (as outras são descartadas)", std::move(options),
                  [actor, ids](ScriptAccess& x, int index) {
                      Player& q = x.player(actor);
                      const int m = std::min(static_cast<int>(ids.size()), static_cast<int>(q.deck.size()));
                      if (m == 0) return;
                      // nothing can touch the deck while the choice waits, so the chosen card is where it was revealed (looked up by id if not)
                      int keep = std::min(index, m - 1);
                      if (q.deck[q.deck.size() - 1 - us(keep)].id != ids[us(index)]) {
                          for (int k = 0; k < m; ++k)
                              if (q.deck[q.deck.size() - 1 - us(k)].id == ids[us(index)]) {
                                  keep = k;
                                  break;
                              }
                      }
                      std::vector<Card> top;
                      for (int k = 0; k < m; ++k) {
                          top.push_back(std::move(q.deck.back()));
                          q.deck.pop_back();
                      }
                      for (int k = 0; k < m; ++k) {
                          Card c = std::move(top[us(k)]);
                          if (k == keep) {
                              x.say("Gás de Ogro: " + c.displayName() + " vai para o fundo do baralho de " + x.name(actor) + ".");
                              q.deck.insert(q.deck.begin(), std::move(c));
                              continue;
                          }
                          x.say("Gás de Ogro: " + x.name(actor) + " descarta " + c.displayName() + ".");
                          x.player(c.owner >= 0 ? c.owner : actor).discard.push_back(c);
                          ScriptEvent ev;
                          ev.kind = ScriptEvent::Kind::CardDiscarded;
                          ev.side = actor;
                          ev.card = &c;
                          ScriptAccess::event(x.g, ev);
                          ScriptAccess::discarded(x.g, actor, c);
                      }
                  });
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (g.player(self).deck.empty() || g.player(self).hand.size() > 8) return std::nullopt;
        return std::vector<Target>{};
    };
    scripts.add(kOgreGas, std::move(s));
}

// Return a random Useless Swamp Creature from your discard pile to your hand.
void addSnakeEyeRing(CardScripts& scripts) {
    CardScript s;
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        returnRandomFromDiscard(a, actor, "Anel Olho de Cobra", isSwampCreature, "Criatura do Pântano Inútil");
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (!hasInDiscard(g, self, isSwampCreature)) return std::nullopt;
        return std::vector<Target>{};
    };
    scripts.add(kSnakeEyeRing, std::move(s));
}

// Reduce the cost of the next Creature you play this turn by 2 actions.
// The Spell is never in play, so it is `lingering`: it remembers (in the caster's tags) the turn and how many Creatures the caster had already
// played; the discount applies to the Creature played right after that, and is gone once one more Creature entered. Several copies add up.
void addUnemptyCoffin(CardScripts& scripts) {
    CardScript s;
    s.lingering = true;
    s.costReduction = [](const Game& g, const ScriptSource&, int player, const Card& card) {
        if (card.type != CardType::Creature || !g.validSide(player)) return 0;
        const auto& tags = g.player(player).tags;
        const auto turn = tags.find("_caixao_turno");
        if (turn == tags.end() || turn->second != g.turnNumber()) return 0;
        const auto n = tags.find("_caixao_" + std::to_string(enteredByPlayer(g, player)));
        return n == tags.end() ? 0 : 2 * n->second;
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        auto& tags = a.player(actor).tags;
        if (tags["_caixao_turno"] != a.turn()) {   // left over from an earlier turn: forget it
            for (auto it = tags.begin(); it != tags.end();) it = it->first.rfind("_caixao_", 0) == 0 ? tags.erase(it) : std::next(it);
            tags["_caixao_turno"] = a.turn();
        }
        ++tags["_caixao_" + std::to_string(enteredByPlayer(a.g, actor))];
        a.say("Caixão Não Vazio: a próxima Criatura de " + a.name(actor) + " neste turno custa 2 ações a menos.");
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        for (const Card& c : g.player(self).hand)
            if (c.type == CardType::Creature && c.cost.value_or(0) >= 1) return std::vector<Target>{};
        return std::nullopt;
    };
    scripts.add(kUnemptyCoffin, std::move(s));
}

// Target SandyLands Creature has +2 ATK for each Creature that entered play into an adjacent Lane this turn.
// The adjacent Lanes are the two columns next to the target's Lane; a Creature of either player that entered into them this turn counts.
void addZazosMagicSeeds(CardScripts& scripts) {
    auto countAdjacent = [](const Game& g, int side, int lane) {
        std::vector<LanePosition> seen;
        int n = 0;
        for (const int d : {-1, 1}) {
            const int next = lane + d;
            if (!validLane(next)) continue;
            for (const LanePosition pos : {LanePosition{side, next}, g.opposingLane(side, next)}) {
                if (std::find(seen.begin(), seen.end(), pos) != seen.end()) continue;
                seen.push_back(pos);
                n += enteredOnLane(g, pos.side, pos.lane);
            }
        }
        return n;
    };
    CardScript s;
    s.specs = [](const Game&, const Card&) {
        return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, LandscapeType::SandyLands, "Sementes Mágicas de ZaZo: escolha uma Criatura das Terras Arenosas"}};
    };
    s.spell = [countAdjacent](ScriptAccess& a, const Card&, int, const std::vector<Target>& targets) {
        if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
        const Target t = targets.front();
        const int n = countAdjacent(a.g, t.side, t.lane);
        a.say("Sementes Mágicas de ZaZo: " + std::to_string(n) + " Criatura(s) entraram em faixas adjacentes neste turno.");
        if (n > 0) a.buffThisTurn(t.side, t.lane, 2 * n);
    };
    s.botSpell = [countAdjacent](const Game& g, int self, int handIndex) -> std::optional<std::vector<Target>> {
        if (g.openingRestricted()) return std::nullopt;
        std::optional<Target> best;
        int bestGain = 0;
        for (const Target& t : g.legalTargetsFor(handIndex, 0)) {
            const Lane& l = g.player(t.side).lanes[us(t.lane)];
            if (g.opponents(self, t.side) || l.exhausted) continue;
            const int gain = countAdjacent(g, t.side, t.lane);
            if (gain > bestGain) {
                bestGain = gain;
                best = t;
            }
        }
        if (!best) return std::nullopt;
        return std::vector<Target>{*best};
    };
    scripts.add(kZazosMagicSeeds, std::move(s));
}

// ================================================================ Buildings

// Opposing Creatures in this Lane do not trigger entering or leaving play effects.
// Read literally: a Creature standing across from this Building runs none of its own "enters play" / "leaves play" effects, and no other card
// reacts to it entering or leaving (the engine fires no CreatureEntered / CreatureLeft / CreatureDestroyed event for it).
void addPalaceOfBone(CardScripts& scripts) {
    CardScript s;
    s.mutesEnterLeave = [](const Game& g, const ScriptSource& src, int victimSide, int victimLane) {
        if (src.where != ScriptSource::Where::Building || !g.opponents(src.side, victimSide)) return false;
        return g.opposingLane(src.side, src.lane) == LanePosition{victimSide, victimLane} ||
               g.opposingLane(victimSide, victimLane) == LanePosition{src.side, src.lane};
    };
    scripts.add(kPalaceOfBone, std::move(s));
}

// FLOOP >>> Return a Creature you control in this Lane to its owner's hand.
void addSandSphinx(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        if (!a.lane(side, lane).creature) {
            a.say("Esfinge de Areia: você não controla Criatura nesta faixa.");
            return;
        }
        a.say("Esfinge de Areia devolve " + a.lane(side, lane).creature->displayName() + " para a mão.");
        a.returnToHand(side, lane);
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        const Card* c = creatureAt(g, self, lane);
        return c && lifeLeft(g, self, lane) <= 2 && g.player(self).lanes[us(lane)].damage >= 3;
    };
    scripts.add(kSandSphinx, std::move(s));
}

// Brings a Creature borrowed with Spirit Tower back to the side it came from (its Lane if free, else another free Lane, else its owner's hand).
void returnBorrowed(ScriptAccess& a, int holder, int lane) {
    Lane& l = a.lane(holder, lane);
    if (!l.creature || l.tags.find("_emprestada") == l.tags.end()) return;
    const int owner = l.tags["_dono"] - 1;
    const int home = l.tags["_faixa"] - 1;
    l.tags.erase("_emprestada");
    l.tags.erase("_dono");
    l.tags.erase("_faixa");
    if (!a.alive(owner) || owner == holder) return;
    int target = -1;
    if (validLane(home) && !a.lane(owner, home).creature) target = home;
    for (int i = 0; i < config::kLaneCount && target < 0; ++i)
        if (!a.lane(owner, i).creature) target = i;
    if (target < 0) {
        a.say("Torre Espiritual: não há faixa livre para " + l.creature->displayName() + ", que volta para a mão do dono.");
        a.returnToHand(holder, lane);
        return;
    }
    a.say("Torre Espiritual: " + l.creature->displayName() + " volta para o lado de " + a.name(owner) + ".");
    a.moveCreatureTo(holder, lane, owner, target);
}

// FLOOP and pay 1 action >>> If you control no Creatures in this Lane, move target Creature in this Lane to your side and ready it.
// At end of turn, return it to its owner's side.
// "Target Creature in this Lane" can only be the one across from the Building (you control none in this Lane when the effect works), so it is
// not chosen by the player; the ability needs it to exist (and not be protected by Cave of Solitude) to be used. If you do control a Creature in
// this Lane the cost is paid and nothing else happens (the printed condition). The Creature is returned at the end of the turn to the Lane it
// came from, else to any free Lane of that side, else to its owner's hand; it also goes back if the Building left play meanwhile.
void addSpiritTower(CardScripts& scripts) {
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 1};
    s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (!opposingTarget(g, side, lane)) return "não há Criatura nesta faixa que possa ser alvo";
        return std::nullopt;
    };
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const auto target = opposingTarget(a.g, side, lane);
        if (!target) return;
        if (a.lane(side, lane).creature) {
            a.say("Torre Espiritual: você controla uma Criatura nesta faixa, nada acontece.");
            return;
        }
        a.moveCreatureTo(target->side, target->lane, side, lane);
        Lane& moved = a.lane(side, lane);
        if (!moved.creature) return;
        moved.exhausted = false;
        moved.flooped = false;
        moved.tags["_emprestada"] = 1;
        moved.tags["_dono"] = target->side + 1;
        moved.tags["_faixa"] = target->lane + 1;
        a.say("Torre Espiritual: " + moved.creature->displayName() + " passa para o lado de " + a.name(side) + " e fica pronta.");
        a.atEndOfTurn([side](ScriptAccess& x) {
            for (int i = 0; i < config::kLaneCount; ++i) returnBorrowed(x, side, i);
        });
        a.settle();
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        const auto target = opposingTarget(g, self, lane);
        return target && !creatureAt(g, self, lane) && !g.openingRestricted() && g.effectiveAttack(target->side, target->lane) >= 1;
    };
    scripts.add(kSpiritTower, std::move(s));
}

} // namespace

void registerBmoLady(CardScripts& scripts) {
    addBmo(scripts);
    addLady(scripts);
    addBeachMummy(scripts);
    addChestBurster(scripts);
    addDrDeath(scripts);
    addExtraordinarySpider(scripts);
    addGrayEyebat(scripts);
    addGreenMermaid(scripts);
    addGreenMerman(scripts);
    addHotEyebat(scripts);
    addImmortalMaizeWalker(scripts);
    addLostGolem(scripts);
    addMaceStump(scripts);
    addMsMummy(scripts);
    addPeachDjinni(scripts);
    addRedEyeling(scripts);
    addSandEyebat(scripts);
    addSandhornDevil(scripts);
    addSandsnake(scripts);
    addSandWitch(scripts);
    addShark(scripts);
    addTeethLeaf(scripts);
    addTheMariachi(scripts);
    addTreeOfUndeath(scripts);
    addWallOfSand(scripts);
    addWanderingBaldMan(scripts);
    addAbracaAmadeus(scripts);
    addBoneWand(scripts);
    addMagicRingDing(scripts);
    addOgreGas(scripts);
    addSnakeEyeRing(scripts);
    addUnemptyCoffin(scripts);
    addZazosMagicSeeds(scripts);
    addPalaceOfBone(scripts);
    addSandSphinx(scripts);
    addSpiritTower(scripts);
}

} // namespace cw
