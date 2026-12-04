// Card scripts of the group PeppermintMagicMan (Collector's Pack Peppermint Butler vs. Magic Man, cp9). See CardScripts.hpp for the hooks and
// src/scripts/Groups.hpp for the group list. Every card follows its printed text; where the text leaves a choice open, the choice goes to the
// player who owns the effect (a TargetSpec chosen on the board, or a Pick for "a Creature" / "you may" decisions taken while the effect resolves),
// and the bot gets a `botScore` / `botSpell` / `botWantsActivation` / `botHero` so it plays the cards too.
//
// Interpretations (also listed in the final report of the group):
//   * "Friendly" = the caster and his teammate (not an opponent); "your" / "you control" = the caster only.
//   * "target X" is a TargetSpec (Cave of Solitude applies); "a / an X" without "target" is chosen with a Pick while the effect resolves.
//   * Bladespire Maelstrom: the non-damage tokens are [ATTACK] tokens, frozen tokens on Landscapes and every visible tag (burn tokens and the
//     tokens other scripts keep) on Creatures, Landscapes (landscapeTags) and players; hidden tags (name starting with "_") are not tokens.
//   * Spillith: every discarded Spell asks for its own "target Creature" (the sentence is repeated for each Spell).
//   * Trial by Fire: with a single card in the deck that card is the one discarded and nothing is played.
//   * Crystal Ball: the named card is chosen among the cards still in the deck (naming any other card could never match).
//   * Firefly Lamplighter: the "play" of the revealed card is its activated ability (no cost of its own; the card's cost plus 1 action for each
//     card already played this way this turn is paid when it is put into play); it is offered while the controller has 1 or fewer cards in hand.
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

// ---------------------------------------------------------------- ids
constexpr int kBulkunai = 576, kBladespire = 587, kBottlebeard = 589, kBoxingDay = 590, kBrightheartNexus = 591, kBullSigil = 593, kChalice = 594;
constexpr int kCheatSheet = 595, kErlenmeyer = 611, kInfernalSpade = 631, kMagicManHero = 634, kMoltenRitualist = 635, kMuckatana = 637;
constexpr int kMushkaginawa = 639, kMathPotion = 640, kPeppermintHero = 644, kQuaffius = 652, kYolkedPotion = 658, kSearingInsight = 663;
constexpr int kSummonSludge = 667, kSwordHorn = 668, kTimematron = 672, kTinderTyrant = 673, kTrialByFire = 676, kMarshuko = 711, kVial = 715;
constexpr int kAshKeeper = 722, kBrilliantFlare = 723, kLamprey = 726, kLamplighter = 727, kWastelandWizard = 728, kNecromagus = 729;
constexpr int kShearer = 730, kDuskama = 731, kFenunchaku = 732, kIncinerate = 734, kTripleThreat = 735, kTemple = 737, kPhialis = 739;
constexpr int kCanopic = 740, kEyeViner = 742, kHeartPotion = 743, kCrystalBall = 744, kTalisman = 745, kSpellstorm = 746, kConduit = 747, kSpillith = 861;

// ---------------------------------------------------------------- small helpers

std::size_t us(int i) { return static_cast<std::size_t>(i); }

bool isSpell(const Card& c) { return c.type == CardType::Spell; }
bool isPotion(const Card& c) { return c.name.find("Potion") != std::string::npos; }
bool smallHand(const Player& p) { return p.hand.size() <= 1; }   // "1 or fewer cards in hand"

int spellsIn(const std::vector<Card>& pile) {
    return static_cast<int>(std::count_if(pile.begin(), pile.end(), [](const Card& c) { return isSpell(c); }));
}

// How much the bot wants to keep a card (higher: better).
int worth(const Card& c) {
    const int cost = c.cost.value_or(0);
    if (c.type == CardType::Creature) return 3 * cost + c.attack.value_or(0) + c.defense.value_or(0) / 2;
    if (c.type == CardType::Building) return 6 + 2 * cost;
    return 4 + 3 * cost;
}

int tagOf(const std::map<std::string, int>& tags, const std::string& key) {
    const auto it = tags.find(key);
    return it == tags.end() ? 0 : it->second;
}

void setTag(std::map<std::string, int>& tags, const std::string& key, int value) {
    if (value == 0) tags.erase(key);
    else tags[key] = value;
}

bool hiddenTag(const std::string& key) { return !key.empty() && key[0] == '_'; }

std::string where(const Game& g, int side, int lane) { return "faixa " + std::to_string(lane + 1) + " de " + g.player(side).name; }

std::string creatureLabel(const Game& g, int side, int lane) {
    return g.player(side).lanes[us(lane)].creature->displayName() + " (" + where(g, side, lane) + ")";
}

struct Pos {
    int side = -1;
    int lane = -1;
};

std::vector<Pos> creaturesWhere(const Game& g, const std::function<bool(int, int)>& keep) {
    std::vector<Pos> out;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (g.player(s).lanes[us(i)].creature && keep(s, i)) out.push_back({s, i});
        }
    }
    return out;
}

// ---------------------------------------------------------------- bot scores
int harmScore(const Game& g, int actor, int side, int lane, int damage) {
    const int atk = g.effectiveAttack(side, lane);
    if (!g.opponents(actor, side)) return -60 - atk;
    const int left = g.effectiveDefense(side, lane) - g.player(side).lanes[us(lane)].damage;
    return 10 + 2 * atk + (damage >= left ? 40 : 0);
}

int boostScore(const Game& g, int actor, int side, int lane) {
    const int atk = g.effectiveAttack(side, lane);
    return g.opponents(actor, side) ? -60 - atk : 10 + atk;
}

bool harmfulKind(TargetKind k) {
    return k == TargetKind::OpposingCreature || k == TargetKind::OpposingPlayer || k == TargetKind::OpposingCreatureOrPlayer || k == TargetKind::OpposingLandscape;
}

// Whether a Spell mostly hurts the target it asks for (the bot, when the target kind is ambiguous: "target Creature").
bool harmfulSpell(const Card& c) {
    switch (c.id) {
        case kBladespire: case kInfernalSpade: case kSearingInsight: case kIncinerate: return true;
        case kBullSigil: case kYolkedPotion: case kHeartPotion: case kSwordHorn: case kTripleThreat: return false;
        default: break;
    }
    if (c.program) {
        for (const Op& op : c.program->spell) {
            if (op.kind == OpKind::DamageCreature || op.kind == OpKind::DamageCreatureOrPlayer || op.kind == OpKind::DestroyCreature) return true;
        }
    }
    return false;
}

std::string targetLabel(const Game& g, const Target& t) {
    if (t.isPlayer) return "Jogador " + g.player(t.side).name;
    if (t.isLandscape) return "Terreno da " + where(g, t.side, t.lane);
    if (t.isBuilding) return g.player(t.side).lanes[us(t.lane)].building->displayName() + " (" + where(g, t.side, t.lane) + ")";
    return creatureLabel(g, t.side, t.lane);
}

int targetCardId(const Game& g, const Target& t) {
    if (t.isPlayer || t.isLandscape) return -1;
    const Lane& l = g.player(t.side).lanes[us(t.lane)];
    if (t.isBuilding) return l.building ? l.building->id : -1;
    return l.creature ? l.creature->id : -1;
}

int targetScore(const Game& g, int actor, const Target& t, bool harmful, int damage = 0) {
    const bool mine = !g.opponents(actor, t.side);
    if (t.isPlayer) {
        if (harmful) return mine ? -100 : (g.player(t.side).hp <= 4 ? 100 : 6);
        return mine ? 8 : -100;
    }
    if (t.isLandscape) return mine ? -100 : 5;
    if (t.isBuilding) return mine ? -100 : 15;
    return harmful ? harmScore(g, actor, t.side, t.lane, damage) : boostScore(g, actor, t.side, t.lane);
}

// The best legal target for `spec` (nullopt when there is none worth using).
std::optional<Target> bestTarget(const Game& g, int actor, const std::vector<Target>& legal, bool harmful, int damage = 0) {
    std::optional<Target> best;
    int bestScore = 0;
    for (const Target& t : legal) {
        const int s = targetScore(g, actor, t, harmful, damage);
        if (s > bestScore) {
            bestScore = s;
            best = t;
        }
    }
    return best;
}

// ---------------------------------------------------------------- choices

using ScoreFn = std::function<int(const Game&, int side, int lane)>;
using PosFn = std::function<void(ScriptAccess&, int side, int lane)>;

// "A Creature" chosen while the effect resolves (not a TargetSpec). Mandatory choices with a single candidate are taken for the player.
void chooseCreature(ScriptAccess& a, int chooser, std::string prompt, std::vector<Pos> cands, bool optional, ScoreFn score, PosFn then) {
    if (cands.empty()) return;
    if (!optional && cands.size() == 1) {
        then(a, cands[0].side, cands[0].lane);
        return;
    }
    std::vector<PickOption> opts;
    for (const Pos& p : cands) opts.push_back(PickOption{creatureLabel(a.g, p.side, p.lane), a.g.player(p.side).lanes[us(p.lane)].creature->id, score(a.g, p.side, p.lane)});
    a.pick(chooser, std::move(prompt), std::move(opts),
           [cands, then](ScriptAccess& x, int i) {
               const Pos p = cands[us(i)];
               if (x.lane(p.side, p.lane).creature) then(x, p.side, p.lane);
           },
           optional);
}

void askYesNo(ScriptAccess& a, int chooser, std::string prompt, int yesScore, std::function<void(ScriptAccess&)> onYes,
              std::function<void(ScriptAccess&)> onNo = {}) {
    a.pick(chooser, std::move(prompt), {PickOption{"Sim", -1, yesScore}, PickOption{"Não", -1, 0}}, [onYes, onNo](ScriptAccess& x, int i) {
        if (i == 0) onYes(x);
        else if (onNo) onNo(x);
    });
}

// A player chosen among `cands` ("target player").
void choosePlayer(ScriptAccess& a, int chooser, std::string prompt, std::vector<int> cands, std::function<int(const Game&, int)> score,
                  std::function<void(ScriptAccess&, int)> then) {
    if (cands.empty()) return;
    std::vector<PickOption> opts;
    for (const int s : cands) opts.push_back(PickOption{a.g.player(s).name + " (PV " + std::to_string(a.g.player(s).hp) + ")", -1, score(a.g, s)});
    a.pick(chooser, std::move(prompt), std::move(opts), [cands, then](ScriptAccess& x, int i) {
        if (x.alive(cands[us(i)])) then(x, cands[us(i)]);
    });
}

std::vector<int> alivePlayers(const Game& g, const std::function<bool(int)>& keep) {
    std::vector<int> out;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (g.alive(s) && keep(s)) out.push_back(s);
    }
    return out;
}

enum class Zone { Hand, Discard };

std::vector<Card>& pileOf(Player& p, Zone z) { return z == Zone::Hand ? p.hand : p.discard; }

// A card of `owner`'s hand / discard pile chosen by `chooser` (the Pick shows the cards). `then` gets the index of the card at the moment it runs.
void chooseCard(ScriptAccess& a, int chooser, int owner, Zone zone, std::string prompt, std::function<bool(const Card&)> keep, bool optional,
                std::function<int(const Card&)> score, std::function<void(ScriptAccess&, int index)> then) {
    const std::vector<Card>& pile = pileOf(a.player(owner), zone);
    std::vector<int> idx, ids;
    std::vector<PickOption> opts;
    for (int i = 0; i < static_cast<int>(pile.size()); ++i) {
        if (!keep(pile[us(i)])) continue;
        idx.push_back(i);
        ids.push_back(pile[us(i)].id);
        opts.push_back(PickOption{pile[us(i)].displayName(), pile[us(i)].id, score(pile[us(i)])});
    }
    if (opts.empty()) return;
    if (!optional && opts.size() == 1) {
        then(a, idx[0]);
        return;
    }
    a.pick(chooser, std::move(prompt), std::move(opts),
           [owner, zone, idx, ids, then](ScriptAccess& x, int i) {
               const std::vector<Card>& cards = pileOf(x.player(owner), zone);
               int h = idx[us(i)];
               if (h >= static_cast<int>(cards.size()) || cards[us(h)].id != ids[us(i)]) {   // the pile changed while the choice waited
                   h = -1;
                   for (int k = 0; k < static_cast<int>(cards.size()); ++k) {
                       if (cards[us(k)].id == ids[us(i)]) {
                           h = k;
                           break;
                       }
                   }
               }
               if (h >= 0) then(x, h);
           },
           optional);
}

bool anyCard(const Card&) { return true; }

// Moves card `index` of the discard pile to the hand / the top of the deck of its owner `side`.
void discardToHand(ScriptAccess& a, int side, int index) {
    Player& p = a.player(side);
    if (index < 0 || index >= static_cast<int>(p.discard.size())) return;
    a.say(p.name + " coloca " + p.discard[us(index)].displayName() + " na mão.");
    p.hand.push_back(p.discard[us(index)]);
    p.discard.erase(p.discard.begin() + index);
}

// ---------------------------------------------------------------- playing a card for free / paying its own price
//
// Used when a card is played out of the discard pile (Marshuko, Summon Sludge) or off the top of the deck for actions (Firefly Lamplighter). The Lane
// and the targets are asked with Picks; `pay` runs right before the card enters play (take it out of its zone, pay actions...) and may refuse.
struct PlayHooks {
    std::function<bool(ScriptAccess&)> pay;
    std::function<void(ScriptAccess&)> declined;   // the player said no (or cancelled)
};

void freePlayTargets(ScriptAccess& a, int side, Card card, int lane, std::vector<Target> chosen, bool mayDecline, PlayHooks hooks) {
    const std::vector<TargetSpec> specs = a.specsFor(card);
    if (chosen.size() >= specs.size()) {
        if (hooks.pay && !hooks.pay(a)) return;
        a.putIntoPlay(side, card, lane, chosen, false);
        return;
    }
    const TargetSpec spec = specs[chosen.size()];
    const std::vector<Target> legal = a.enumerate(spec.kind, spec.filter, side);
    if (legal.empty()) {
        a.say(card.displayName() + " não tem alvo válido: não é jogada.");
        return;
    }
    const bool harmful = harmfulKind(spec.kind) || harmfulSpell(card);
    if (!mayDecline && legal.size() == 1) {
        chosen.push_back(legal[0]);
        freePlayTargets(a, side, card, lane, std::move(chosen), false, hooks);
        return;
    }
    std::vector<PickOption> opts;
    for (const Target& t : legal) opts.push_back(PickOption{targetLabel(a.g, t), targetCardId(a.g, t), targetScore(a.g, side, t, harmful)});
    a.pick(side, spec.prompt.empty() ? "Escolha o alvo de " + card.displayName() : spec.prompt, std::move(opts),
           [side, card, lane, chosen, legal, hooks](ScriptAccess& x, int i) {
               std::vector<Target> next = chosen;
               next.push_back(legal[us(i)]);
               freePlayTargets(x, side, card, lane, std::move(next), false, hooks);
           },
           mayDecline, [hooks](ScriptAccess& x) {
               if (hooks.declined) hooks.declined(x);
           });
}

void freePlayStart(ScriptAccess& a, int side, const Card& card, std::string prompt, PlayHooks hooks) {
    const bool needsLane = card.type == CardType::Creature || card.type == CardType::Building;
    const std::vector<int> lanes = needsLane ? a.freePlayLanes(side, card) : std::vector<int>{};
    if ((needsLane && lanes.empty()) || !a.freePlayHasTargets(side, card)) {
        a.say(card.displayName() + " não pode ser jogada agora (sem faixa ou sem alvo válido).");
        return;
    }
    const bool hasTargets = !a.specsFor(card).empty();
    if (!needsLane) {
        if (!hasTargets) {
            askYesNo(a, side, prompt, 20, [side, card, hooks](ScriptAccess& x) { freePlayTargets(x, side, card, 0, {}, false, hooks); },
                     [hooks](ScriptAccess& x) {
                         if (hooks.declined) hooks.declined(x);
                     });
            return;
        }
        freePlayTargets(a, side, card, 0, {}, true, hooks);   // the first Pick (the target) can be declined: that is the "may"
        return;
    }
    std::vector<PickOption> opts;
    for (const int i : lanes) {
        const Lane& l = a.g.player(side).lanes[us(i)];
        const std::optional<Card>& slot = card.type == CardType::Creature ? l.creature : l.building;
        int score = 20;
        if (slot) score = card.type == CardType::Creature && worth(card) > worth(*slot) + 4 ? 5 : -1;
        opts.push_back(PickOption{"Faixa " + std::to_string(i + 1) + (slot ? ": substitui " + slot->displayName() : ": vazia"), -1, score});
    }
    a.pick(side, std::move(prompt), std::move(opts),
           [side, card, lanes, hooks](ScriptAccess& x, int i) { freePlayTargets(x, side, card, lanes[us(i)], {}, false, hooks); }, true,
           [hooks](ScriptAccess& x) {
               if (hooks.declined) hooks.declined(x);
           });
}

// "When you discard SELF, you may play it for free" (Marshuko, Summon Sludge).
void offerPlayFromDiscard(ScriptAccess& a, int side, const Card& card) {
    const int owner = card.owner >= 0 ? card.owner : side;
    PlayHooks hooks;
    hooks.pay = [owner, id = card.id](ScriptAccess& x) {
        std::vector<Card>& pile = x.player(owner).discard;
        for (int i = static_cast<int>(pile.size()) - 1; i >= 0; --i) {
            if (pile[us(i)].id == id) {
                pile.erase(pile.begin() + i);
                return true;
            }
        }
        return false;   // it is not in the discard pile anymore
    };
    freePlayStart(a, side, card, "Você pode jogar " + card.displayName() + " de graça", hooks);
}

// ---------------------------------------------------------------- state kept by the Spells whose effect lasts

// Cheat Sheet: the next 2 cards with "Potion" in the name cost 1 less. `_cheat_2` counts the effects with 2 plays left, `_cheat_1` those with 1.
int cheatDiscount(const Game& g, int player) {
    const auto& tags = g.player(player).tags;
    if (tagOf(tags, "_cheat_turn") != g.turnNumber()) return 0;
    return tagOf(tags, "_cheat_1") + tagOf(tags, "_cheat_2");
}

// Firefly Lamplighter: cards played off the top of the deck this turn (each one costs 1 more Action than the one before).
int lampPlays(const Game& g, int side) {
    const auto& tags = g.player(side).tags;
    return tagOf(tags, "_lamp_turn") == g.turnNumber() ? tagOf(tags, "_lamp_n") : 0;
}

int lampBaseCost(const Game& g, int side, const Card& top) { return std::max(0, top.cost.value_or(0) - ScriptAccess::costReduction(g, side, top)); }
int lampCost(const Game& g, int side, const Card& top) { return lampBaseCost(g, side, top) + lampPlays(g, side); }

// ---------------------------------------------------------------- shared effects

std::vector<TargetSpec> oneCreatureSpec(const std::string& prompt) { return {TargetSpec{TargetKind::AnyCreature, std::nullopt, prompt}}; }

bool spellPlayedBy(const ScriptEvent& e, int side) {
    return e.kind == ScriptEvent::Kind::CardPlayed && e.side == side && e.card && isSpell(*e.card);
}

// Brightheart Nexus / Spellfire Conduit "target player" when there is no Creature in the Lane.
std::vector<int> everyPlayer(const Game& g) {
    return alivePlayers(g, [](int) { return true; });
}

void putOnTopOfDeck(ScriptAccess& a, int side, int handIndex) {
    Player& p = a.player(side);
    if (handIndex < 0 || handIndex >= static_cast<int>(p.hand.size())) return;
    a.say(p.name + " coloca uma carta da mão no topo do baralho.");
    p.deck.push_back(p.hand[us(handIndex)]);
    p.hand.erase(p.hand.begin() + handIndex);
}

// Searing Insight / Incinerate / Triple Threat / ... : "discard a card" with the usual Discard choice (the player clicks the card in the hand).
void pushDiscard(ScriptAccess& a, int side, int count, const std::string& prompt) {
    PendingChoice c;
    c.kind = PendingChoice::Kind::Discard;
    c.player = side;
    c.count = count;
    c.prompt = prompt;
    a.pushChoice(std::move(c));
}

// Spillith: one "target Creature" per discarded Spell, 2 damage each.
void spillithRounds(ScriptAccess& a, int side, int rounds) {
    if (rounds <= 0) return;
    std::vector<Target> legal = a.enumerate(TargetKind::AnyCreature, std::nullopt, side);
    if (legal.empty()) return;
    auto hit = [side, rounds](ScriptAccess& x, const Target& t) {
        if (x.lane(t.side, t.lane).creature) x.damageCreature(t.side, t.lane, 2, side);
        spillithRounds(x, side, rounds - 1);
    };
    if (legal.size() == 1) {
        hit(a, legal[0]);
        return;
    }
    std::vector<PickOption> opts;
    for (const Target& t : legal) opts.push_back(PickOption{targetLabel(a.g, t), targetCardId(a.g, t), targetScore(a.g, side, t, true, 2)});
    a.pick(side, "Spillith, o Aleijador: escolha a Criatura alvo que recebe 2 de dano (" + std::to_string(rounds) + " restante(s))", std::move(opts),
           [legal, hit](ScriptAccess& x, int i) { hit(x, legal[us(i)]); });
}

// Phialis: reveal any Spells from the hand, one by one; then "target player heals 2 HP for each Spell revealed".
void phialisRound(ScriptAccess& a, int side, std::vector<int> revealedIdx) {
    const Player& p = a.g.player(side);
    std::vector<int> idx, ids;
    std::vector<PickOption> opts;
    for (int i = 0; i < static_cast<int>(p.hand.size()); ++i) {
        if (!isSpell(p.hand[us(i)]) || std::find(revealedIdx.begin(), revealedIdx.end(), i) != revealedIdx.end()) continue;
        idx.push_back(i);
        ids.push_back(p.hand[us(i)].id);
        opts.push_back(PickOption{p.hand[us(i)].displayName(), p.hand[us(i)].id, 10});
    }
    auto finish = [side](ScriptAccess& x, int count) {
        if (count <= 0) return;
        x.say("Phialis, a Cuidadora: " + std::to_string(count) + " Magia(s) revelada(s), o jogador alvo cura " + std::to_string(2 * count) + " PV.");
        choosePlayer(x, side, "Phialis, a Cuidadora: escolha o jogador que cura " + std::to_string(2 * count) + " PV", everyPlayer(x.g),
                     [side](const Game& g, int s) { return g.opponents(side, s) ? -1 : (s == side ? 10 : 5); },
                     [count](ScriptAccess& y, int s) { y.healPlayer(s, 2 * count); });
    };
    if (opts.empty()) {
        finish(a, static_cast<int>(revealedIdx.size()));
        return;
    }
    a.pick(side, revealedIdx.empty() ? "Phialis, a Cuidadora: você pode revelar Magias da sua mão" : "Phialis, a Cuidadora: revelar mais uma Magia?", std::move(opts),
           [side, idx, ids, revealedIdx, finish](ScriptAccess& x, int i) {
               const Player& q = x.g.player(side);
               const int h = idx[us(i)];
               if (h >= static_cast<int>(q.hand.size()) || q.hand[us(h)].id != ids[us(i)]) {
                   finish(x, static_cast<int>(revealedIdx.size()));
                   return;
               }
               x.say(q.name + " revela " + q.hand[us(h)].displayName() + " (Phialis, a Cuidadora).");
               std::vector<int> next = revealedIdx;
               next.push_back(h);
               phialisRound(x, side, std::move(next));
           },
           true, [revealedIdx, finish](ScriptAccess& x) { finish(x, static_cast<int>(revealedIdx.size())); });
}

// Duskama: "each player may discard 1 card to put an [ATTACK] on one of their Creatures".
void duskamaOffer(ScriptAccess& a, int seat) {
    const Player& p = a.g.player(seat);
    if (p.hand.empty() || creaturesWhere(a.g, [seat](int s, int) { return s == seat; }).empty()) return;
    const int handSize = static_cast<int>(p.hand.size());
    chooseCard(a, seat, seat, Zone::Hand, "Duskama, a Traidora: descarte 1 carta para pôr um [ATAQUE] em uma das suas Criaturas (ou recuse)", anyCard, true,
               [handSize](const Card& c) { return handSize >= 3 ? 50 - worth(c) : -1; },
               [seat](ScriptAccess& x, int h) {
                   x.discardFromHand(seat, h);
                   chooseCreature(x, seat, "Duskama, a Traidora: escolha a Criatura que recebe o [ATAQUE]", creaturesWhere(x.g, [seat](int s, int) { return s == seat; }), false,
                                  [](const Game& g, int s, int l) { return 10 + g.effectiveAttack(s, l); },
                                  [](ScriptAccess& y, int s, int l) { y.addAttackTokens(s, l, 1); });
               });
}

// Necromagus: each player puts a Creature from their discard pile into their hand.
void necromagusFor(ScriptAccess& a, int seat) {
    chooseCard(a, seat, seat, Zone::Discard, "Necromago: escolha uma Criatura da sua pilha de descarte para a mão",
               [](const Card& c) { return c.type == CardType::Creature; }, false, [](const Card& c) { return worth(c); },
               [seat](ScriptAccess& x, int d) { discardToHand(x, seat, d); });
}

// Bottlebeard: "up to 2" cards with "Potion" in their name, one optional Pick at a time.
void bottlebeardRound(ScriptAccess& a, int side, int left) {
    if (left <= 0) return;
    chooseCard(a, side, side, Zone::Discard,
               left == 2 ? "Barbagarrafa, o Descolado: você pode pôr até 2 cartas com \"Poção\" no nome na mão" : "Barbagarrafa, o Descolado: mais uma carta com \"Poção\"?",
               isPotion, true, [](const Card& c) { return 10 + worth(c); },
               [side, left](ScriptAccess& x, int d) {
                   discardToHand(x, side, d);
                   bottlebeardRound(x, side, left - 1);
               });
}

// Quaffius: the second resolution of the first Spell of the turn, targets chosen again.
void resolveAgain(ScriptAccess& a, int actor, Card spell, std::vector<Target> chosen) {
    const std::vector<TargetSpec> specs = a.specsFor(spell);
    if (chosen.size() >= specs.size()) {
        // The Spell is "being played": while its effects resolve it is not in the discard pile (Infernal Spade counts the Spells there).
        const int owner = spell.owner >= 0 ? spell.owner : actor;
        std::vector<Card>& pile = a.player(owner).discard;
        std::optional<Card> held;
        for (int i = static_cast<int>(pile.size()) - 1; i >= 0; --i) {
            if (pile[us(i)].id == spell.id) {
                held = pile[us(i)];
                pile.erase(pile.begin() + i);
                break;
            }
        }
        a.say("Quaffius, o Químico: " + spell.displayName() + " é resolvida uma segunda vez.");
        a.resolveSpell(spell, actor, chosen);
        if (held) a.player(owner).discard.push_back(*held);
        return;
    }
    const TargetSpec spec = specs[chosen.size()];
    const std::vector<Target> legal = a.enumerate(spec.kind, spec.filter, actor);
    if (legal.empty()) {
        a.say("Quaffius, o Químico: não há alvo válido para resolver " + spell.displayName() + " de novo.");
        return;
    }
    const bool harmful = harmfulKind(spec.kind) || harmfulSpell(spell);
    if (legal.size() == 1) {
        chosen.push_back(legal[0]);
        resolveAgain(a, actor, spell, std::move(chosen));
        return;
    }
    std::vector<PickOption> opts;
    for (const Target& t : legal) opts.push_back(PickOption{targetLabel(a.g, t), targetCardId(a.g, t), targetScore(a.g, actor, t, harmful)});
    a.pick(actor, spec.prompt.empty() ? "Quaffius, o Químico: escolha o alvo" : spec.prompt, std::move(opts),
           [actor, spell, chosen, legal](ScriptAccess& x, int i) {
               std::vector<Target> next = chosen;
               next.push_back(legal[us(i)]);
               resolveAgain(x, actor, spell, std::move(next));
           });
}

// ---------------------------------------------------------------- bot helpers

std::optional<std::vector<Target>> oneTarget(const Game& g, int self, int handIndex, bool harmful, int damage = 0) {
    const auto t = bestTarget(g, self, g.legalTargetsFor(handIndex, 0), harmful, damage);
    if (!t) return std::nullopt;
    return std::vector<Target>{*t};
}

int ownCreatures(const Game& g, int self) {
    return static_cast<int>(creaturesWhere(g, [&](int s, int) { return !g.opponents(self, s); }).size());
}

int foeCreatures(const Game& g, int self) {
    return static_cast<int>(creaturesWhere(g, [&](int s, int) { return g.opponents(self, s); }).size());
}

// Tokens Bladespire Maelstrom would remove right now (the same count as the Spell), those on the opponents' side and those on `self`'s side.
void nonDamageTokens(const Game& g, int self, int& foe, int& own) {
    foe = own = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        int& n = g.opponents(self, s) ? foe : own;
        const Player& p = g.player(s);
        for (const auto& [key, value] : p.tags) {
            if (!hiddenTag(key) && value > 0) n += value;
        }
        for (const Lane& l : p.lanes) {
            if (l.creature) {
                n += l.attackTokens;
                for (const auto& [key, value] : l.tags) {
                    if (!hiddenTag(key) && value > 0) n += value;
                }
            }
            for (const auto& [key, value] : l.landscapeTags) {
                if (!hiddenTag(key) && value > 0) n += value;
            }
            if (l.frozen) ++n;
        }
    }
}

} // namespace

// ================================================================ registration

void registerPeppermintMagicMan(CardScripts& scripts) {
    // ---------------------------------------------------------------- Heroes
    {
        CardScript s;   // Magic Man KS2: "Discard a Spell >>> Draw a card. (Limit: Once per turn.)"
        s.heroCanUse = [](const Game& g, int side) -> ActionResult {
            const auto& hand = g.player(side).hand;
            if (std::none_of(hand.begin(), hand.end(), [](const Card& c) { return isSpell(c); })) return {false, "você não tem uma Magia na mão para descartar"};
            return {true, "ok"};
        };
        s.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>&) {
            PendingChoice c;   // the cost (discarding a Spell) is paid first; the card is drawn once it was discarded
            c.kind = PendingChoice::Kind::Discard;
            c.player = side;
            c.count = 1;
            c.onlyType = CardType::Spell;
            c.then = PendingChoice::Then::DrawIfDiscarded;
            c.prompt = "Magic Man KS2: descarte uma Magia para comprar uma carta";
            a.pushChoice(std::move(c));
        };
        s.botHero = [](const Game& g, int self) -> std::optional<std::vector<Target>> {
            const Player& p = g.player(self);
            if (p.deck.empty() || p.hand.size() < 2) return std::nullopt;   // keep the last card of the hand
            const auto weakest = std::min_element(p.hand.begin(), p.hand.end(), [](const Card& x, const Card& y) { return (isSpell(x) ? worth(x) : 1000) < (isSpell(y) ? worth(y) : 1000); });
            if (weakest == p.hand.end() || !isSpell(*weakest) || worth(*weakest) > 8) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kMagicManHero, std::move(s));
    }
    {
        CardScript s;   // Peppermint Butler KS2: "Once per turn, if you have 1 or fewer cards in hand, you may deal 2 damage to a Creature."
        s.heroCanUse = [](const Game& g, int side) -> ActionResult {
            if (!smallHand(g.player(side))) return {false, "o Herói só funciona com 1 ou menos cartas na sua mão"};
            if (creaturesWhere(g, [](int, int) { return true; }).empty()) return {false, "não há nenhuma Criatura em jogo"};
            return {true, "ok"};
        };
        s.heroSpecs = [](const Game&, int) { return oneCreatureSpec("Peppermint Butler KS2: escolha a Criatura que recebe 2 de dano"); };
        s.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            a.say("Peppermint Butler KS2: 2 de dano em " + a.lane(targets[0].side, targets[0].lane).creature->displayName() + ".");
            a.damageCreature(targets[0].side, targets[0].lane, 2, side);
        };
        s.botHero = [](const Game& g, int self) -> std::optional<std::vector<Target>> {
            const auto t = bestTarget(g, self, g.legalHeroTargets(0), true, 2);
            if (!t) return std::nullopt;
            return std::vector<Target>{*t};
        };
        scripts.add(kPeppermintHero, std::move(s));
    }

    // ---------------------------------------------------------------- Creatures: Peppermint Butler (Useless Swamp / Lava Flats)
    {
        CardScript s;   // Bulkunai, the Leech: "Discard a card >>> Heal 3 damage from Bulkunai. (Limit: Once per turn.)"
        s.activation = ScriptActivation{false, 1, 1, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.say("Bulkunai, a Sanguessuga: cura 3 de dano de si mesmo.");
            a.healCreature(side, lane, 3);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            return g.player(self).lanes[us(lane)].damage >= 3 && g.player(self).hand.size() >= 3;
        };
        scripts.add(kBulkunai, std::move(s));
    }
    {
        CardScript s;   // Molten Ritualist: "FLOOP >>> Each player with 1 or fewer cards in hand draws a card."
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            a.say("Ritualista Derretido: cada jogador com 1 ou menos cartas na mão compra uma carta.");
            for (int step = 0; step < a.playerCount(); ++step) {
                const int who = (side + step) % a.playerCount();
                if (a.alive(who) && smallHand(a.player(who))) a.drawCards(who, 1);
            }
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) { return smallHand(g.player(self)); };
        scripts.add(kMoltenRitualist, std::move(s));
    }
    {
        CardScript s;   // Muckatana, the Exploiter: "Muckatana has +2 ATK for each player with 1 or fewer cards in hand."
        s.statSelf = [](const Game& g, int, int, bool wantAtk) {
            if (!wantAtk) return 0;
            int n = 0;
            for (int p = 0; p < g.playerCount(); ++p) {
                if (g.alive(p) && smallHand(g.player(p))) ++n;
            }
            return 2 * n;
        };
        scripts.add(kMuckatana, std::move(s));
    }
    {
        CardScript s;   // Mushkaginawa, the Free: "Mushkaginawa costs 2 less to play if you have no other cards in hand."
        s.selfCostReduction = [](const Game& g, int player, const Card& card) {
            const auto& hand = g.player(player).hand;
            bool inHand = std::any_of(hand.begin(), hand.end(), [&](const Card& c) { return &c == &card; });
            if (!inHand) inHand = std::any_of(hand.begin(), hand.end(), [&](const Card& c) { return c.id == card.id; });   // a copy of the card is being played
            const std::size_t others = hand.size() - (inHand ? 1 : 0);
            return others == 0 ? 2 : 0;
        };
        scripts.add(kMushkaginawa, std::move(s));
    }
    {
        CardScript s;   // Timematron: "When Timematron enters play, discard 2 cards. When Timematron leaves play, draw 2 cards."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) { pushDiscard(a, side, 2, "Timematron: descarte 2 cartas"); };
        s.onLeave = [](ScriptAccess& a, int side, int, const Card&) {
            a.say("Timematron saiu de jogo: " + a.name(side) + " compra 2 cartas.");
            a.drawCards(side, 2);
        };
        scripts.add(kTimematron, std::move(s));
    }
    {
        CardScript s;   // Tinder Tyrant: "If you have 1 or fewer cards in hand, double Tinder Tyrant's ATK."
        s.doublesAttack = [](const Game& g, int side, int) { return smallHand(g.player(side)); };
        scripts.add(kTinderTyrant, std::move(s));
    }
    {
        CardScript s;   // Marshuko, the Stalker: "When you discard Marshuko, you may play it for free."
        s.onDiscarded = [](ScriptAccess& a, int side, const Card& card) { offerPlayFromDiscard(a, side, card); };
        scripts.add(kMarshuko, std::move(s));
    }
    {
        CardScript s;   // Flameingo Ash Keeper: "When Flameingo Ash Keeper enters play, you may discard a card to burn an opposing Creature."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const Player& p = a.g.player(side);
            const auto foes = creaturesWhere(a.g, [&](int s, int) { return a.opponents(side, s); });
            if (p.hand.empty() || foes.empty()) return;
            const int handSize = static_cast<int>(p.hand.size());
            chooseCard(a, side, side, Zone::Hand, "Flameingo Guardião das Cinzas: descarte uma carta para queimar uma Criatura adversária (ou recuse)", anyCard, true,
                       [handSize](const Card& c) { return handSize >= 3 ? 50 - worth(c) : -1; },
                       [side](ScriptAccess& x, int h) {
                           x.discardFromHand(side, h);
                           chooseCreature(x, side, "Flameingo Guardião das Cinzas: escolha a Criatura adversária que será queimada",
                                          creaturesWhere(x.g, [&](int s, int) { return x.opponents(side, s); }), false,
                                          [side](const Game& g, int s, int l) { return harmScore(g, side, s, l, 1); },
                                          [side](ScriptAccess& y, int s, int l) { y.burn(s, l, 1, side); });
                       });
        };
        scripts.add(kAshKeeper, std::move(s));
    }
    {
        CardScript s;   // Lava Lamprey Eels: "Discard a card >>> Burn target Creature."
        s.activation = ScriptActivation{false, 1, 0, 0};
        s.activatedSpecs = [](const Game&, const Card&) { return oneCreatureSpec("Enguias Lampreia de Lava: escolha a Criatura que será queimada"); };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            a.burn(targets[0].side, targets[0].lane, 1, side);
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) { return g.player(self).hand.size() >= 3 && foeCreatures(g, self) > 0; };
        scripts.add(kLamprey, std::move(s));
    }
    {
        CardScript s;   // Firefly Lamplighter (see the interpretation at the top of the file)
        s.activation = ScriptActivation{false, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int, bool) -> std::optional<std::string> {
            const Player& p = g.player(side);
            if (!smallHand(p)) return "só funciona enquanto você tem 1 ou menos cartas na mão";
            if (p.deck.empty()) return "o baralho está vazio";
            const Card& top = p.deck.back();
            const int cost = lampCost(g, side, top);
            if (cost > g.actionsLeft()) return top.displayName() + " custaria " + std::to_string(cost) + " Ação(ões)";
            if (!ScriptAccess::meetsRequirementOf(g, side, top, lampBaseCost(g, side, top))) return "faltam terrenos para jogar " + top.displayName();
            const bool needsLane = top.type == CardType::Creature || top.type == CardType::Building;
            if ((needsLane && ScriptAccess::freePlayLanesOf(g, side, top).empty()) || !ScriptAccess::freePlayHasTargetsOf(g, side, top)) {
                return "não há onde jogar " + top.displayName();
            }
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            Player& p = a.player(side);
            if (!smallHand(p) || p.deck.empty()) return;
            const Card top = p.deck.back();
            const int cost = lampCost(a.g, side, top);
            a.say(p.name + " revela " + top.displayName() + " (topo do baralho) com Acendedor de Lampiões Vaga-lume.");
            PlayHooks hooks;
            hooks.pay = [side, id = top.id](ScriptAccess& x) {
                Player& q = x.player(side);
                if (!smallHand(q) || q.deck.empty() || q.deck.back().id != id) return false;
                const int price = lampCost(x.g, side, q.deck.back());
                if (price > x.actionsLeft()) {
                    x.say("Ações insuficientes para jogar a carta revelada.");
                    return false;
                }
                x.actionsLeft() -= price;
                setTag(q.tags, "_lamp_n", lampPlays(x.g, side) + 1);
                setTag(q.tags, "_lamp_turn", x.turn());
                q.deck.pop_back();   // the card leaves the deck as it enters play
                if (price > 0) x.say(q.name + " paga " + std::to_string(price) + " Ação(ões) pela carta revelada.");
                return true;
            };
            hooks.declined = [side](ScriptAccess& x) { setTag(x.player(side).tags, "_lamp_stop", x.turn()); };   // the bot does not ask again this turn
            freePlayStart(a, side, top, "Jogar " + top.displayName() + " (custa " + std::to_string(cost) + " Ação(ões))?", hooks);
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) { return tagOf(g.player(self).tags, "_lamp_stop") != g.turnNumber(); };
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent&) {
            // "Reveal the top card of your deck" while the hand has 1 or fewer cards: announce it whenever it changes.
            if (src.where != ScriptSource::Where::Creature) return;
            Lane& l = a.lane(src.side, src.lane);
            const Player& p = a.g.player(src.side);
            if (!smallHand(p) || p.deck.empty()) {
                setTag(l.tags, "_visto", 0);
                return;
            }
            const int key = p.deck.back().id * 100 + std::min<int>(99, static_cast<int>(p.deck.size()));
            if (tagOf(l.tags, "_visto") == key) return;
            setTag(l.tags, "_visto", key);
            a.say("Acendedor de Lampiões Vaga-lume revela " + p.deck.back().displayName() + " (topo do baralho de " + p.name + ").");
        };
        scripts.add(kLamplighter, std::move(s));
    }
    {
        CardScript s;   // Wasteland Wizard: "When Wasteland Wizard enters play, discard a card."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) { pushDiscard(a, side, 1, "Mago do Ermo: descarte uma carta"); };
        scripts.add(kWastelandWizard, std::move(s));
    }
    {
        CardScript s;   // Necromagus: "When Necromagus enters play, each player puts a Creature from their discard pile into their hand."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            for (int step = 0; step < a.playerCount(); ++step) {
                const int who = (side + step) % a.playerCount();
                if (a.alive(who)) necromagusFor(a, who);
            }
        };
        scripts.add(kNecromagus, std::move(s));
    }
    {
        CardScript s;   // Surprised Shearer: "FLOOP >>> Deal 2 damage to another Creature. The controller of that Creature draws a card."
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (creaturesWhere(g, [&](int s, int l) { return !(s == side && l == lane); }).empty()) return "não há outra Criatura em jogo";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            chooseCreature(a, side, "Tosquiador Surpreso: escolha a outra Criatura que recebe 2 de dano",
                           creaturesWhere(a.g, [&](int s, int l) { return !(s == side && l == lane); }), false,
                           [side](const Game& g, int s, int l) {
                               // an own Creature that survives is a fair price for a card; an enemy gets the card too, so only kills are worth it
                               const int left = g.effectiveDefense(s, l) - g.player(s).lanes[us(l)].damage;
                               if (!g.opponents(side, s)) return left > 2 ? 6 : -50;
                               return left <= 2 ? 30 + g.effectiveAttack(s, l) : -3;
                           },
                           [side](ScriptAccess& x, int s, int l) {
                               x.say("Tosquiador Surpreso: 2 de dano em " + x.lane(s, l).creature->displayName() + "; " + x.name(s) + " compra uma carta.");
                               x.damageCreature(s, l, 2, side);
                               x.drawCards(s, 1);
                           });
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            for (const Pos& p : creaturesWhere(g, [&](int s, int l) { return g.opponents(self, s) && !(s == self && l == lane); })) {
                if (g.effectiveDefense(p.side, p.lane) - g.player(p.side).lanes[us(p.lane)].damage <= 2) return true;
            }
            return false;
        };
        scripts.add(kShearer, std::move(s));
    }
    {
        CardScript s;   // Duskama, the Betrayer: "When Duskama enters play, each player may discard 1 card to put an [ATTACK] on one of their Creatures."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            for (int step = 0; step < a.playerCount(); ++step) {
                const int who = (side + step) % a.playerCount();
                if (a.alive(who)) duskamaOffer(a, who);
            }
        };
        scripts.add(kDuskama, std::move(s));
    }
    {
        CardScript s;   // Fenunchaku, the Renegade: "When Fenunchaku enters play, discard your hand."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            const int n = static_cast<int>(a.player(side).hand.size());
            if (n > 0) a.say("Fenunchaku, o Renegado: " + a.name(side) + " descarta a mão inteira.");
            for (int i = 0; i < n && !a.player(side).hand.empty(); ++i) a.discardFromHand(side, 0);
        };
        scripts.add(kFenunchaku, std::move(s));
    }

    // ---------------------------------------------------------------- Creatures: Magic Man (Sandy Lands / Nice Lands)
    {
        CardScript s;   // Bottlebeard, the Cool: "... you may put up to 2 cards with "Potion" in their name into your hand from your discard pile."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) { bottlebeardRound(a, side, 2); };
        scripts.add(kBottlebeard, std::move(s));
    }
    {
        CardScript s;   // Chalice, the Cruel: "After you play a Spell, deal 2 damage to an opposing Creature."
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || !spellPlayedBy(e, src.side)) return;
            const int side = src.side;
            chooseCreature(a, side, "Cálice, o Cruel: escolha a Criatura adversária que recebe 2 de dano",
                           creaturesWhere(a.g, [&](int s, int) { return a.opponents(side, s); }), false,
                           [side](const Game& g, int s, int l) { return harmScore(g, side, s, l, 2); },
                           [side](ScriptAccess& x, int s, int l) {
                               x.say("Cálice, o Cruel: 2 de dano em " + x.lane(s, l).creature->displayName() + ".");
                               x.damageCreature(s, l, 2, side);
                           });
        };
        scripts.add(kChalice, std::move(s));
    }
    {
        CardScript s;   // Erlenmeyer, the Calm: "The second Spell you play each turn costs 1 less."
        s.costReduction = [](const Game& g, const ScriptSource& src, int player, const Card& card) {
            return src.card && player == src.side && isSpell(card) && g.player(player).spellsPlayedThisTurn == 1 ? 1 : 0;
        };
        scripts.add(kErlenmeyer, std::move(s));
    }
    {
        CardScript s;   // Quaffius, the Chemist: "When you play your first Spell each turn, you may resolve its effects a second time."
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || !spellPlayedBy(e, src.side) || a.player(src.side).spellsPlayedThisTurn != 1) return;
            const int side = src.side;
            const Card spell = *e.card;
            for (const TargetSpec& spec : a.specsFor(spell)) {
                if (a.enumerate(spec.kind, spec.filter, side).empty()) return;   // nothing to aim the second resolution at
            }
            askYesNo(a, side, "Quaffius, o Químico: resolver " + spell.displayName() + " uma segunda vez?", 10,
                     [side, spell](ScriptAccess& x) { resolveAgain(x, side, spell, {}); });
        };
        scripts.add(kQuaffius, std::move(s));
    }
    {
        CardScript s;   // Phialis, the Caretaker: "... you may reveal any Spells from your hand. Target player heals 2 HP for each Spell revealed in this way."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) { phialisRound(a, side, {}); };
        scripts.add(kPhialis, std::move(s));
    }
    {
        CardScript s;   // Canopic, the Ceremonial: "When Canopic enters play, put a Spell from your discard pile on top of your deck."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            chooseCard(a, side, side, Zone::Discard, "Canopic, o Cerimonial: escolha a Magia da sua pilha de descarte que vai para o topo do baralho",
                       [](const Card& c) { return isSpell(c); }, false, [](const Card& c) { return worth(c); },
                       [side](ScriptAccess& x, int d) {
                           Player& p = x.player(side);
                           if (d < 0 || d >= static_cast<int>(p.discard.size())) return;
                           x.say(p.name + " coloca " + p.discard[us(d)].displayName() + " no topo do baralho.");
                           p.deck.push_back(p.discard[us(d)]);
                           p.discard.erase(p.discard.begin() + d);
                       });
        };
        scripts.add(kCanopic, std::move(s));
    }
    {
        CardScript s;   // Eye Viner: "... if you have 3 or more Spells in your discard pile, put 3 [ATTACK] on Eye Viner."
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            if (spellsIn(a.player(side).discard) < 3) return;
            a.say("Videira dos Olhos: 3 ou mais Magias no descarte, ela recebe 3 [ATAQUE].");
            a.addAttackTokens(side, lane, 3);
        };
        scripts.add(kEyeViner, std::move(s));
    }
    {
        CardScript s;   // Spillith, the Crippler: "... discard the top 3 cards of your deck. For each discarded Spell, deal 2 damage to target Creature."
        s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            int spells = 0;
            for (int i = 0; i < 3 && !a.player(side).deck.empty(); ++i) {
                if (isSpell(a.player(side).deck.back())) ++spells;
                a.discardTop(side);
            }
            spillithRounds(a, side, spells);
        };
        scripts.add(kSpillith, std::move(s));
    }

    // ---------------------------------------------------------------- Buildings
    {
        CardScript s;   // Temple of the Torch: "FLOOP >>> Burn a Creature in this Lane. Burn it again if you have 1 or fewer cards in hand."
        s.activation = ScriptActivation{true, 0, 0, 0};
        auto inLane = [](const Game& g, int side, int lane) {
            std::vector<Pos> out;
            if (g.player(side).lanes[us(lane)].creature) out.push_back({side, lane});
            const LanePosition opp = g.opposingLane(side, lane);
            if (opp.side != side && g.alive(opp.side) && g.player(opp.side).lanes[us(opp.lane)].creature) out.push_back({opp.side, opp.lane});
            return out;
        };
        s.activationCheck = [inLane](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (inLane(g, side, lane).empty()) return "não há Criatura nesta faixa";
            return std::nullopt;
        };
        s.activate = [inLane](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            chooseCreature(a, side, "Templo da Tocha: escolha a Criatura desta faixa que será queimada", inLane(a.g, side, lane), false,
                           [side](const Game& g, int s, int l) { return harmScore(g, side, s, l, 1); },
                           [side](ScriptAccess& x, int s, int l) {
                               const int times = smallHand(x.player(side)) ? 2 : 1;
                               x.say("Templo da Tocha: " + x.lane(s, l).creature->displayName() + " queima" + (times == 2 ? " duas vezes (1 ou menos cartas na mão)." : "."));
                               x.burn(s, l, times, side);
                           });
        };
        s.botWantsActivation = [inLane](const Game& g, int self, int lane, bool) {
            for (const Pos& p : inLane(g, self, lane)) {
                if (g.opponents(self, p.side)) return true;
            }
            return false;
        };
        scripts.add(kTemple, std::move(s));
    }
    {
        CardScript s;   // Brightheart Nexus: "When you play a Spell, heal 1 damage from friendly Creatures in this Lane. If you have no Creatures in this Lane, target player gains 1 HP instead."
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Building || !spellPlayedBy(e, src.side)) return;
            const int side = src.side;
            if (a.lane(side, src.lane).creature) {
                a.say("Nexo Coração Brilhante: cura 1 de dano de " + a.lane(side, src.lane).creature->displayName() + ".");
                a.healCreature(side, src.lane, 1);
                return;
            }
            choosePlayer(a, side, "Nexo Coração Brilhante: escolha o jogador que ganha 1 PV", everyPlayer(a.g),
                         [side](const Game& g, int s) { return g.opponents(side, s) ? -1 : (s == side ? 10 : 5); },
                         [](ScriptAccess& x, int s) { x.healPlayer(s, 1); });
        };
        scripts.add(kBrightheartNexus, std::move(s));
    }
    {
        CardScript s;   // Spellfire Conduit: "When you play a Spell, deal 1 damage to each opposing Creature in this Lane. If there are no opposing Creatures in this Lane, deal 1 damage to target player instead."
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Building || !spellPlayedBy(e, src.side)) return;
            const int side = src.side;
            const LanePosition opp = a.opposingLane(side, src.lane);
            if (a.alive(opp.side) && a.opponents(side, opp.side) && a.lane(opp.side, opp.lane).creature) {
                a.say("Conduto do Fogo Mágico: 1 de dano em " + a.lane(opp.side, opp.lane).creature->displayName() + ".");
                a.damageCreature(opp.side, opp.lane, 1, side);
                return;
            }
            choosePlayer(a, side, "Conduto do Fogo Mágico: escolha o jogador que recebe 1 de dano", everyPlayer(a.g),
                         [side](const Game& g, int s) { return g.opponents(side, s) ? (g.player(s).hp <= 4 ? 100 : 6) : -100; },
                         [side](ScriptAccess& x, int s) { x.damagePlayer(s, 1, side); });
        };
        scripts.add(kConduit, std::move(s));
    }

    // ---------------------------------------------------------------- Spells: Peppermint Butler
    {
        CardScript s;   // Boxing Day: "Put an [ATTACK] on each friendly Creature."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            a.say("Dia do Boxe: um [ATAQUE] em cada Criatura aliada.");
            for (int side = 0; side < a.playerCount(); ++side) {
                if (!a.alive(side) || a.opponents(actor, side)) continue;
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    if (a.lane(side, lane).creature) a.addAttackTokens(side, lane, 1);
                }
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (ownCreatures(g, self) >= 2) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kBoxingDay, std::move(s));
    }
    {
        CardScript s;   // Searing Insight: "Burn target Creature. If you have 1 or fewer cards in hand, draw 3 cards."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Percepção Escaldante: escolha a Criatura que será queimada"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (!targets.empty() && a.lane(targets[0].side, targets[0].lane).creature) a.burn(targets[0].side, targets[0].lane, 1, actor);
            if (smallHand(a.player(actor))) {
                a.say("Percepção Escaldante: 1 ou menos cartas na mão, " + a.name(actor) + " compra 3 cartas.");
                a.drawCards(actor, 3);
            }
        };
        s.botSpell = [](const Game& g, int self, int h) { return oneTarget(g, self, h, true, 1); };
        scripts.add(kSearingInsight, std::move(s));
    }
    {
        CardScript s;   // Summon Sludge: "Deal 2 damage to each opposing Creature. When you discard Summon Sludge, you may play it for free."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            a.say("Invocar Lodo: 2 de dano em cada Criatura adversária.");
            for (const Pos& p : creaturesWhere(a.g, [&](int s, int) { return a.opponents(actor, s); })) a.damageCreature(p.side, p.lane, 2, actor);
        };
        s.onDiscarded = [](ScriptAccess& a, int side, const Card& card) { offerPlayFromDiscard(a, side, card); };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (foeCreatures(g, self) >= 2 && foeCreatures(g, self) > ownCreatures(g, self) - 1) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kSummonSludge, std::move(s));
    }
    {
        CardScript s;   // Trial by Fire: "Reveal the top 2 cards of your deck. Discard 1 and play the other for free. If you have 1 or fewer cards in hand, you may put the discarded card into your hand instead."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            Player& p = a.player(actor);
            const int n = std::min<int>(2, static_cast<int>(p.deck.size()));
            if (n == 0) {
                a.say("Provação pelo Fogo: o baralho está vazio.");
                return;
            }
            std::vector<PickOption> opts;
            std::string names;
            for (int i = 0; i < n; ++i) {   // index 0 = the top card
                const Card& c = p.deck[p.deck.size() - 1 - us(i)];
                names += (names.empty() ? "" : " e ") + c.displayName();
                opts.push_back(PickOption{c.displayName(), c.id, 100 - worth(c)});   // the bot discards the weaker card and plays the better one
            }
            a.say(p.name + " revela " + names + " (topo do baralho).");
            // `chosen` is the card that is discarded; the other one is played for free
            auto resolve = [actor, n](ScriptAccess& x, int chosen) {
                Player& q = x.player(actor);
                if (static_cast<int>(q.deck.size()) < n) return;
                if (chosen == 1) std::swap(q.deck[q.deck.size() - 1], q.deck[q.deck.size() - 2]);   // bring the card to discard to the top
                auto finish = [actor, n](ScriptAccess& y, bool toHand) {
                    Player& r = y.player(actor);
                    if (r.deck.empty()) return;
                    if (toHand) {
                        y.say(r.name + " coloca " + r.deck.back().displayName() + " na mão em vez de descartá-la.");
                        r.hand.push_back(r.deck.back());
                        r.deck.pop_back();
                    } else {
                        y.discardTop(actor);
                    }
                    if (n == 2) y.playTopOfDeckForFree(actor);
                };
                if (smallHand(q)) {   // "you may put the discarded card into your hand instead"
                    const Card keep = q.deck.back();
                    x.pick(actor, "Provação pelo Fogo: pôr " + keep.displayName() + " na mão em vez de descartá-la?",
                           {PickOption{"Colocar na mão", keep.id, 10}, PickOption{"Descartar", -1, 0}}, [finish](ScriptAccess& y, int i) { finish(y, i == 0); });
                    return;
                }
                finish(x, false);
            };
            if (n == 1) {   // a single card: it is the one discarded, there is no other to play
                resolve(a, 0);
                return;
            }
            a.pick(actor, "Provação pelo Fogo: escolha a carta revelada que será descartada (a outra é jogada de graça)", std::move(opts),
                   [resolve](ScriptAccess& x, int i) { resolve(x, i); });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.empty()) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kTrialByFire, std::move(s));
    }
    {
        CardScript s;   // Brilliant Flare: "Draw 5 cards. At end of turn, discard all but 1 card."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            a.drawCards(actor, 5);
            a.atEndOfTurn([actor](ScriptAccess& x) {
                Player& p = x.player(actor);
                if (!x.alive(actor) || p.hand.size() <= 1 || tagOf(p.tags, "_flare") == x.turn()) return;
                setTag(p.tags, "_flare", x.turn());   // a second Flare this turn does not ask again
                x.say("Clarão Brilhante: fim do turno, " + p.name + " descarta todas as cartas da mão menos 1.");
                chooseCard(x, actor, actor, Zone::Hand, "Clarão Brilhante: escolha a carta que fica na mão (as outras são descartadas)", anyCard, false,
                           [](const Card& c) { return worth(c); },
                           [actor](ScriptAccess& y, int keep) {
                               setTag(y.player(actor).tags, "_flare", 0);
                               for (int i = static_cast<int>(y.player(actor).hand.size()) - 1; i >= 0; --i) {
                                   if (i != keep && i < static_cast<int>(y.player(actor).hand.size())) y.discardFromHand(actor, i);
                               }
                           });
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).hand.size() <= 2 && g.actionsLeft() >= 2 && g.player(self).deck.size() >= 6) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kBrilliantFlare, std::move(s));
    }
    {
        CardScript s;   // Incinerate: "Deal 2 damage to target Creature. If you have 1 or fewer cards in hand, deal 5 damage instead."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Incinerar: escolha a Criatura que recebe o dano"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const int damage = smallHand(a.player(actor)) ? 5 : 2;
            a.say("Incinerar: " + std::to_string(damage) + " de dano em " + a.lane(targets[0].side, targets[0].lane).creature->displayName() + ".");
            a.damageCreature(targets[0].side, targets[0].lane, damage, actor);
        };
        s.botSpell = [](const Game& g, int self, int h) { return oneTarget(g, self, h, true, g.player(self).hand.size() <= 2 ? 5 : 2); };
        scripts.add(kIncinerate, std::move(s));
    }
    {
        CardScript s;   // Triple Threat: "Put 3 [ATTACK] on target Creature. Discard a card."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Ameaça Tripla: escolha a Criatura que recebe 3 [ATAQUE]"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (!targets.empty() && a.lane(targets[0].side, targets[0].lane).creature) a.addAttackTokens(targets[0].side, targets[0].lane, 3);
            pushDiscard(a, actor, 1, "Ameaça Tripla: descarte uma carta");
        };
        s.botSpell = [](const Game& g, int self, int h) -> std::optional<std::vector<Target>> {
            if (g.player(self).hand.size() < 2) return std::nullopt;
            return oneTarget(g, self, h, false);
        };
        scripts.add(kTripleThreat, std::move(s));
    }

    // ---------------------------------------------------------------- Spells: Magic Man
    {
        CardScript s;   // Bladespire Maelstrom
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Maelstrom Espinho-Lâmina: escolha a Criatura que recebe 2 de dano por ficha removida"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            int removed = 0;
            for (int side = 0; side < a.playerCount(); ++side) {
                if (!a.alive(side)) continue;
                Player& p = a.player(side);
                for (auto it = p.tags.begin(); it != p.tags.end();) {
                    if (!hiddenTag(it->first) && it->second > 0) {
                        removed += it->second;
                        it = p.tags.erase(it);
                    } else {
                        ++it;
                    }
                }
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    Lane& l = p.lanes[us(lane)];
                    if (l.creature) {
                        removed += l.attackTokens;
                        l.attackTokens = 0;
                        for (auto it = l.tags.begin(); it != l.tags.end();) {
                            if (!hiddenTag(it->first) && it->second > 0) {
                                removed += it->second;
                                it = l.tags.erase(it);
                            } else {
                                ++it;
                            }
                        }
                    }
                    for (auto it = l.landscapeTags.begin(); it != l.landscapeTags.end();) {
                        if (!hiddenTag(it->first) && it->second > 0) {
                            removed += it->second;
                            it = l.landscapeTags.erase(it);
                        } else {
                            ++it;
                        }
                    }
                    if (l.frozen) {
                        ++removed;
                        a.thawLandscape(side, lane);
                    }
                }
            }
            a.say("Maelstrom Espinho-Lâmina: " + std::to_string(removed) + " ficha(s) removida(s).");
            if (removed > 0 && !targets.empty() && a.lane(targets[0].side, targets[0].lane).creature) a.damageCreature(targets[0].side, targets[0].lane, 2 * removed, actor);
        };
        s.botSpell = [](const Game& g, int self, int h) -> std::optional<std::vector<Target>> {
            int foe = 0, own = 0;
            nonDamageTokens(g, self, foe, own);
            if (foe + own < 3 || foe < own) return std::nullopt;   // it would strip its own tokens more than the opponent's
            return oneTarget(g, self, h, true, 2 * (foe + own));
        };
        scripts.add(kBladespire, std::move(s));
    }
    {
        CardScript s;   // Bull Sigil: "Put an [ATTACK] on target Creature. If the Creature has 2 or more [ATTACK] on it, you may draw a card."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Selo do Touro: escolha a Criatura que recebe um [ATAQUE]"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            a.addAttackTokens(targets[0].side, targets[0].lane, 1);
            if (a.lane(targets[0].side, targets[0].lane).attackTokens >= 2) {
                askYesNo(a, actor, "Selo do Touro: a Criatura tem 2 ou mais [ATAQUE]. Comprar uma carta?", 10, [actor](ScriptAccess& x) { x.drawCards(actor, 1); });
            }
        };
        s.botSpell = [](const Game& g, int self, int h) { return oneTarget(g, self, h, false); };
        scripts.add(kBullSigil, std::move(s));
    }
    {
        CardScript s;   // Cheat Sheet: "Draw a card. The next 2 cards you play with "Potion" in their name cost 1 less this turn."
        s.lingering = true;   // the discount lives on after the Spell is discarded
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            a.drawCards(actor, 1);
            Player& p = a.player(actor);
            if (tagOf(p.tags, "_cheat_turn") != a.turn()) {
                setTag(p.tags, "_cheat_1", 0);
                setTag(p.tags, "_cheat_2", 0);
            }
            setTag(p.tags, "_cheat_turn", a.turn());
            setTag(p.tags, "_cheat_2", tagOf(p.tags, "_cheat_2") + 1);
            a.say("Cola: as próximas 2 cartas com \"Poção\" no nome custam 1 a menos neste turno.");
        };
        s.costReduction = [](const Game& g, const ScriptSource&, int player, const Card& card) { return isPotion(card) ? cheatDiscount(g, player) : 0; };
        s.onEvent = [](ScriptAccess& a, const ScriptSource&, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::CardPlayed || !e.card || !isPotion(*e.card) || !a.alive(e.side)) return;
            Player& p = a.player(e.side);
            if (tagOf(p.tags, "_cheat_turn") != a.turn()) return;
            const int two = tagOf(p.tags, "_cheat_2");
            setTag(p.tags, "_cheat_1", two);   // one play used: the effects with 2 left now have 1, the ones with 1 left are over
            setTag(p.tags, "_cheat_2", 0);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            const auto& hand = g.player(self).hand;
            if (std::any_of(hand.begin(), hand.end(), [](const Card& c) { return isPotion(c); }) || hand.size() <= 2) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kCheatSheet, std::move(s));
    }
    {
        CardScript s;   // Infernal Spade: "Deal 1 damage to target Creature for each Spell in your discard pile."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Pá Infernal: escolha a Criatura que recebe 1 de dano por Magia no seu descarte"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const int spells = spellsIn(a.player(actor).discard);
            a.say("Pá Infernal: " + std::to_string(spells) + " Magia(s) no descarte.");
            a.damageCreature(targets[0].side, targets[0].lane, spells, actor);
        };
        s.botSpell = [](const Game& g, int self, int h) -> std::optional<std::vector<Target>> {
            const int spells = spellsIn(g.player(self).discard);
            if (spells < 2) return std::nullopt;
            return oneTarget(g, self, h, true, spells);
        };
        scripts.add(kInfernalSpade, std::move(s));
    }
    {
        CardScript s;   // Math Potion: "Draw 3 cards, then put 1 card from your hand on top of your deck."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            a.drawCards(actor, 3);
            chooseCard(a, actor, actor, Zone::Hand, "Poção de Matemática: escolha a carta da mão que vai para o topo do baralho", anyCard, false,
                       [](const Card& c) { return 100 - worth(c); }, [actor](ScriptAccess& x, int h) { putOnTopOfDeck(x, actor, h); });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.size() < 4) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kMathPotion, std::move(s));
    }
    {
        CardScript s;   // Yolked Potion: "Heal 2 damage from target Creature and put 2 [ATTACK] on it. Then, if that Creature has at least 5 ATK, draw a card."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Poção Gemada: escolha a Criatura que cura 2 de dano e recebe 2 [ATAQUE]"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const Target t = targets[0];
            a.healCreature(t.side, t.lane, 2);
            a.addAttackTokens(t.side, t.lane, 2);
            if (a.lane(t.side, t.lane).creature && a.effectiveAttack(t.side, t.lane) >= 5) {
                a.say("Poção Gemada: a Criatura tem pelo menos 5 ATQ, " + a.name(actor) + " compra uma carta.");
                a.drawCards(actor, 1);
            }
        };
        s.botSpell = [](const Game& g, int self, int h) { return oneTarget(g, self, h, false); };
        scripts.add(kYolkedPotion, std::move(s));
    }
    {
        CardScript s;   // Sword Horn: "Put an [ATTACK] on target Creature. Do this again for every 2 Spells in your discard pile."
        s.specs = [](const Game&, const Card&) { return oneCreatureSpec("Chifre-Espada: escolha a Criatura que recebe [ATAQUE]"); };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const int times = 1 + spellsIn(a.player(actor).discard) / 2;
            a.say("Chifre-Espada: " + std::to_string(times) + " [ATAQUE] em " + a.lane(targets[0].side, targets[0].lane).creature->displayName() + ".");
            a.addAttackTokens(targets[0].side, targets[0].lane, times);
        };
        s.botSpell = [](const Game& g, int self, int h) { return oneTarget(g, self, h, false); };
        scripts.add(kSwordHorn, std::move(s));
    }
    {
        CardScript s;   // Vial of Vengeance: "Move all damage from one of your Creatures onto target opposing Creature. Then return your Creature to your hand."
        s.specs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Frasco da Vingança: escolha a sua Criatura que perde todo o dano e volta para a mão"},
                                           TargetSpec{TargetKind::OpposingCreature, std::nullopt, "Agora escolha a Criatura adversária que recebe o dano"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>& targets) {
            if (targets.size() < 2) return;
            const Target own = targets[0], foe = targets[1];
            Lane& mine = a.lane(own.side, own.lane);
            Lane& theirs = a.lane(foe.side, foe.lane);
            if (!mine.creature || !theirs.creature) return;
            const int moved = mine.damage;
            if (moved > 0) {
                mine.damage = 0;
                theirs.damage += moved;
                a.emit(GameEvent::Type::Heal, own.side, own.lane, moved);
                a.emit(GameEvent::Type::Damage, foe.side, foe.lane, moved);
            }
            a.say("Frasco da Vingança: " + std::to_string(moved) + " de dano passa de " + mine.creature->displayName() + " para " + theirs.creature->displayName() + ".");
            a.settle();
            if (a.lane(own.side, own.lane).creature) a.returnToHand(own.side, own.lane);
        };
        s.botSpell = [](const Game& g, int self, int h) -> std::optional<std::vector<Target>> {
            // the own Creature with the most damage (at least 3) goes to the strongest opposing Creature
            std::optional<Target> mine;
            int most = 2;
            for (const Target& t : g.legalTargetsFor(h, 0)) {
                if (g.player(t.side).lanes[us(t.lane)].damage > most) {
                    most = g.player(t.side).lanes[us(t.lane)].damage;
                    mine = t;
                }
            }
            const auto foe = bestTarget(g, self, g.legalTargetsFor(h, 1), true, most);
            if (!mine || !foe) return std::nullopt;
            return std::vector<Target>{*mine, *foe};
        };
        scripts.add(kVial, std::move(s));
    }
    {
        CardScript s;   // Heart Potion: "Heal 5 damage from target Creature or have target player heal 5 HP. Then, if that Creature has no damage or that player is at max HP, draw a card."
        s.specs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::CreatureOrPlayer, std::nullopt, "Poção do Coração: escolha a Criatura que cura 5 de dano ou o jogador que cura 5 PV"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const Target t = targets[0];
            bool full = false;
            if (t.isPlayer) {
                a.healPlayer(t.side, 5);
                full = a.player(t.side).hp >= a.g.maxHp();
            } else {
                if (!a.lane(t.side, t.lane).creature) return;
                a.healCreature(t.side, t.lane, 5);
                full = a.lane(t.side, t.lane).creature && a.lane(t.side, t.lane).damage == 0;
            }
            if (full) {
                a.say("Poção do Coração: " + a.name(actor) + " compra uma carta.");
                a.drawCards(actor, 1);
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            // the own Creature with the most damage (at least 3), or the own player when hurt
            std::optional<Target> best;
            int most = 2;
            for (const Pos& p : creaturesWhere(g, [&](int s, int) { return s == self; })) {
                if (g.player(p.side).lanes[us(p.lane)].damage > most) {
                    most = g.player(p.side).lanes[us(p.lane)].damage;
                    Target t;
                    t.side = p.side;
                    t.lane = p.lane;
                    best = t;
                }
            }
            if (!best && g.player(self).hp <= g.maxHp() - 3) {
                Target t;
                t.side = self;
                t.isPlayer = true;
                best = t;
            }
            if (!best) return std::nullopt;
            return std::vector<Target>{*best};
        };
        scripts.add(kHeartPotion, std::move(s));
    }
    {
        CardScript s;   // Crystal Ball: "Name a card and reveal the top card of your deck. If it is the named card, play it for free."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            const Player& p = a.g.player(actor);
            if (p.deck.empty()) {
                a.say("Bola de Cristal: o baralho está vazio.");
                return;
            }
            std::map<int, int> copies;
            std::map<int, Card> sample;
            for (const Card& c : p.deck) {
                ++copies[c.id];
                sample.emplace(c.id, c);
            }
            std::vector<std::pair<std::string, int>> byName;
            for (const auto& [id, card] : sample) byName.push_back({card.displayName(), id});
            std::sort(byName.begin(), byName.end());
            std::vector<PickOption> opts;
            std::vector<int> ids;
            std::vector<std::string> names;
            for (const auto& [name, id] : byName) {
                ids.push_back(id);
                names.push_back(name);
                opts.push_back(PickOption{name, id, 10 * copies[id] + static_cast<int>(a.rng()() % 10)});   // the bot names the card it has most copies of left
            }
            a.pick(actor, "Bola de Cristal: nomeie uma carta", std::move(opts), [actor, ids, names](ScriptAccess& x, int i) {
                Player& q = x.player(actor);
                if (q.deck.empty()) return;
                const Card top = q.deck.back();
                const int named = ids[us(i)];
                x.say(q.name + " nomeia " + names[us(i)] + " e revela " + top.displayName() + " (topo do baralho).");
                if (top.id != named) {
                    x.say("Bola de Cristal: não é a carta nomeada, ela fica no topo do baralho.");
                    return;
                }
                x.say("Bola de Cristal: é a carta nomeada, " + q.name + " a joga de graça.");
                x.playTopOfDeckForFree(actor);
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.empty()) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kCrystalBall, std::move(s));
    }
    {
        CardScript s;   // Phoenix Talisman: "When a friendly Creature is destroyed this turn, return it to its owner's hand."
        s.lingering = true;   // the effect outlives the Spell: the turn it was cast on is kept in a Player tag
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            setTag(a.player(actor).tags, "_talisman", a.turn());
            a.say("Talismã da Fênix: neste turno, as Criaturas aliadas destruídas voltam para a mão de seus donos.");
        };
        s.onEvent = [](ScriptAccess& a, const ScriptSource&, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::CreatureDestroyed || !e.card) return;
            bool covered = false;
            for (int side = 0; side < a.playerCount() && !covered; ++side) {
                covered = a.alive(side) && !a.opponents(side, e.side) && tagOf(a.player(side).tags, "_talisman") == a.turn();
            }
            if (!covered) return;
            const int owner = e.card->owner >= 0 ? e.card->owner : e.side;
            Player& o = a.player(owner);
            if (o.discard.empty() || o.discard.back().id != e.card->id) return;   // it is not where the destruction put it (Phoenix Pyre brought it back...)
            a.say("Talismã da Fênix: " + e.card->displayName() + " volta para a mão de " + o.name + ".");
            o.hand.push_back(o.discard.back());
            o.discard.pop_back();
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (ownCreatures(g, self) >= 2) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kTalisman, std::move(s));
    }
    {
        CardScript s;   // Spellstorm: "Deal 2 damage to each opposing Creature. Discard the top 3 cards of your deck and gain 1 action for each Spell discarded."
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            a.say("Tempestade de Magias: 2 de dano em cada Criatura adversária.");
            for (const Pos& p : creaturesWhere(a.g, [&](int s, int) { return a.opponents(actor, s); })) a.damageCreature(p.side, p.lane, 2, actor);
            int spells = 0;
            for (int i = 0; i < 3 && !a.player(actor).deck.empty(); ++i) {
                if (isSpell(a.player(actor).deck.back())) ++spells;
                a.discardTop(actor);
            }
            if (spells > 0 && actor == a.active()) {
                a.actionsLeft() += spells;
                a.say("Tempestade de Magias: " + a.name(actor) + " ganha " + std::to_string(spells) + " Ação(ões).");
            }
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (foeCreatures(g, self) >= 2) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kSpellstorm, std::move(s));
    }
}

} // namespace cw
