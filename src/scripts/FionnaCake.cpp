// Card scripts of the group FionnaCake (Collector's Pack "Fionna vs. Cake"; decks fionna and cake). See CardScripts.hpp for the hooks and
// src/scripts/Groups.hpp for the group list. Every card follows its printed text; the places where the text needs an interpretation are
// marked "Interpretation" next to the code (and listed in the final report of the group).
//
// Conventions used by the whole file:
//   - A Lane has TWO halves (the owner's Landscape and the opposing one across it): "this Lane" in a Creature / Building text means both of
//     them (an opposing Creature "in this Lane" is the one across), exactly as Ability.cpp reads it (Aura::Scope::LaneAll).
//   - "Flooped" is Lane::flooped (the Creature used a Floop ability), "exhausted" is Lane::exhausted (it fought or floop-ed).
//   - "You may" and every choice the printed text leaves to the player is a ScriptAccess::pick (the bot takes the best botScore); a mandatory
//     choice with a single option is taken without asking. A card that is moved by an effect stays where it is until the last choice was made.
//   - "Put into play" (Harvest Moon, Deforestation) is not "play": the Building does not count as a card played this turn and does not
//     trigger "each time you play a Building" (Cake).
#include <algorithm>
#include <cstdlib>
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

// ---------------------------------------------------------------- ids of this group

constexpr int kFionna = 265, kCake = 266, kTheDog = 267, kLonelyPanda = 268, kInfantScholar = 269, kTinyElephant = 270, kPsionicSwashbuckler = 272,
              kBusinessDog = 273, kFiddlingFerret = 274, kWoadicWeirdo = 275, kVampireLord = 276, kEmboldenedRetriever = 277, kImpossiblePossum = 279,
              kWoadicEnchantress = 280, kLumbercaddy = 281, kHelpingHand = 282, kBurlyLumberjack = 285, kMrSlicer = 287, kToughLumberjill = 290,
              kArcherDanica = 291, kPiedPiper = 292, kFriendshipBracelet = 297, kSingingSword = 298, kSwordBouquet = 299, kPuppyParade = 302,
              kFuriousFuror = 304, kLogRhythm = 305, kHarvestMoon = 306, kDeforestation = 307, kCharmingCity = 308, kLearningCenter = 309,
              kBloodCastle = 310, kFarmhouse = 311, kCabinOfManyWoods = 312, kOilRefinery = 313;

// Set while an effect puts a Building into play (it is not "played": Cake does not react to it).
constexpr const char* kPutTag = "_fc_colocada";

// ---------------------------------------------------------------- small queries

const Lane& laneOf(const Game& g, int side, int lane) { return g.player(side).lanes[us(lane)]; }

// (side, lane) is one of the two halves of the Lane the card `src` stands in: its own Landscape or the opposing one across it.
bool inThisLane(const Game& g, const ScriptSource& src, int side, int lane) {
    if (side == src.side && lane == src.lane) return true;
    const LanePosition across = g.opposingLane(src.side, src.lane);
    return across.side == side && across.lane == lane;
}

int floopedCount(const Game& g, int side) {
    int n = 0;
    for (const Lane& l : g.player(side).lanes) if (l.creature && l.flooped) ++n;
    return n;
}

int creatureCount(const Game& g, int side) {
    int n = 0;
    for (const Lane& l : g.player(side).lanes) if (l.creature) ++n;
    return n;
}

// Every Building `side` controls, front and additional ones (Burly Lumberjack): (lane, slot).
struct BuildingRef {
    int lane = 0;
    int slot = 0;
};

const Card& buildingAt(const Lane& l, int slot) { return slot == 0 ? *l.building : l.extraBuildings[us(slot - 1)]; }

std::vector<BuildingRef> buildingsOf(const Game& g, int side) {
    std::vector<BuildingRef> out;
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = laneOf(g, side, i);
        if (!l.building) continue;
        for (int slot = 0; slot <= static_cast<int>(l.extraBuildings.size()); ++slot) out.push_back({i, slot});
    }
    return out;
}

// True when the only activated ability the card prints is NOT a Floop ability ("Pay 1 action >>>", "Discard a card >>>"...).
bool onlyNonFloopAbility(const Card& c) {
    if (isScriptedCard(c.id)) {
        const auto activation = scriptedActivation(c.id);
        return activation && !activation->floop;
    }
    return c.program && c.program->activated && !c.program->activated->floop;
}

std::string placeOf(ScriptAccess& a, int side, int lane) { return a.name(side) + ", faixa " + std::to_string(lane + 1); }

// A card changes its Landscape type only until the end of the turn: the rules put the printed type back (Game::finishTurn).
void becomeRainbowThisTurn(Card& c) {
    if (c.landscape == LandscapeType::Rainbow) return;
    if (!c.printedLandscape) c.printedLandscape = c.landscape;
    c.landscape = LandscapeType::Rainbow;
}

// Whether a Building from a pile can be put into play for free: every target it asks for must exist.
bool buildingCanEnter(ScriptAccess& a, int side, const Card& card) {
    for (const TargetSpec& spec : a.specsFor(card)) {
        if (a.enumerate(spec.kind, spec.filter, side).empty()) return false;
    }
    return true;
}

// One Target described for a choice list.
std::string describe(ScriptAccess& a, const Target& t) {
    if (t.isPlayer) return a.name(t.side);
    if (t.isLandscape) return "Terreno de " + placeOf(a, t.side, t.lane);
    const Lane& l = a.lane(t.side, t.lane);
    if (t.isBuilding) return (l.building ? l.building->displayName() : std::string("Construção")) + " (" + placeOf(a, t.side, t.lane) + ")";
    return (l.creature ? l.creature->displayName() : std::string("Criatura")) + " (" + placeOf(a, t.side, t.lane) + ")";
}

// Chooses the targets a card asks for when it enters play (one choice per TargetSpec, in order) and then runs `done`.
void askTargets(ScriptAccess& a, int actor, const Card& card, std::size_t index, std::vector<Target> chosen,
                std::function<void(ScriptAccess&, const std::vector<Target>&)> done) {
    const Specs specs = a.specsFor(card);
    if (index >= specs.size()) {
        done(a, chosen);
        return;
    }
    const std::vector<Target> legal = a.enumerate(specs[index].kind, specs[index].filter, actor);
    if (legal.empty()) return;
    std::vector<PickOption> options;
    for (const Target& t : legal) options.push_back(PickOption{describe(a, t), card.id, 0});
    const Card copy = card;
    a.pick(actor, specs[index].prompt.empty() ? "Escolha o alvo de " + card.displayName() : specs[index].prompt, std::move(options),
           [actor, copy, index, chosen, legal, done](ScriptAccess& x, int pickIndex) {
               std::vector<Target> next = chosen;
               next.push_back(legal[us(pickIndex)]);
               askTargets(x, actor, copy, index + 1, next, done);
           });
}

// Puts a Building into play for free (it is not "played": no "each time you play a Building", not counted among the cards played this turn).
void putBuildingIntoPlay(ScriptAccess& a, int side, const Card& card, int lane, const std::vector<Target>& targets) {
    Player& p = a.player(side);
    const std::size_t before = p.playedThisTurn.size();
    a.gameTags()[kPutTag] = 1;
    a.putIntoPlay(side, card, lane, targets, false);
    a.gameTags().erase(kPutTag);
    if (before < p.playedThisTurn.size()) p.playedThisTurn.erase(p.playedThisTurn.begin() + static_cast<std::ptrdiff_t>(before));
    if (before < p.playedNamesThisTurn.size()) p.playedNamesThisTurn.erase(p.playedNamesThisTurn.begin() + static_cast<std::ptrdiff_t>(before));
}

// "Put a Building from <pile> into play": which Building, in which Lane, with which targets. `fromDeck` takes it from the deck (and shuffles at the
// end) instead of the discard pile. The card stays in its pile until the last choice is made.
void putChosenBuilding(ScriptAccess& a, int side, bool fromDeck) {
    const std::vector<Card>& pile = fromDeck ? a.player(side).deck : a.player(side).discard;
    std::vector<int> candidates;   // one entry per distinct Building id that can enter
    std::vector<int> seen;
    for (const Card& c : pile) {   // in pile order (oldest first), each Building once
        if (c.type != CardType::Building || std::find(seen.begin(), seen.end(), c.id) != seen.end()) continue;
        seen.push_back(c.id);
        if (buildingCanEnter(a, side, c)) candidates.push_back(c.id);
    }
    auto finish = [fromDeck](ScriptAccess& x, int who) { if (fromDeck) x.shuffleDeck(who); };
    if (candidates.empty()) {
        a.say(fromDeck ? "Nenhuma Construção no baralho de " + a.name(side) + "." : "Nenhuma Construção no descarte de " + a.name(side) + ".");
        finish(a, side);
        return;
    }
    // Step 3: the card and the Lane are known; ask for the targets, then take the card out of its pile and put it into play.
    auto place = [side, fromDeck, finish](ScriptAccess& x, int cardId, int lane) {
        std::vector<Card>& from = fromDeck ? x.player(side).deck : x.player(side).discard;
        auto it = std::find_if(from.rbegin(), from.rend(), [cardId](const Card& c) { return c.id == cardId; });
        if (it == from.rend()) { finish(x, side); return; }
        const Card card = *it;
        askTargets(x, side, card, 0, {}, [side, cardId, lane, fromDeck, finish](ScriptAccess& y, const std::vector<Target>& targets) {
            std::vector<Card>& pile2 = fromDeck ? y.player(side).deck : y.player(side).discard;
            auto at = std::find_if(pile2.rbegin(), pile2.rend(), [cardId](const Card& c) { return c.id == cardId; });
            if (at == pile2.rend()) { finish(y, side); return; }
            Card taken = *at;
            pile2.erase(std::next(at).base());
            y.say(y.name(side) + " coloca " + taken.displayName() + " em jogo" + (fromDeck ? " (vinda do baralho)." : " (vinda do descarte)."));
            putBuildingIntoPlay(y, side, taken, lane, targets);
            finish(y, side);
        });
    };
    // Step 2: the Lane (every one of your Lanes may hold the Building; with a Building already there it replaces it).
    auto chooseLane = [side, place](ScriptAccess& x, int cardId) {
        std::vector<PickOption> options;
        std::vector<int> lanes;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = x.lane(side, i);
            std::string label = "Faixa " + std::to_string(i + 1);
            int score = l.building ? 1 : 6;
            if (l.building) label += " (substitui " + l.building->displayName() + ")";
            if (l.creature) { label += " com " + l.creature->displayName(); score += 3; }
            options.push_back(PickOption{label, cardId, score});
            lanes.push_back(i);
        }
        x.pick(side, "Em que faixa a Construção entra em jogo?", std::move(options), [cardId, lanes, place](ScriptAccess& y, int index) { place(y, cardId, lanes[us(index)]); });
    };
    // Step 1: which Building.
    if (candidates.size() == 1) {
        chooseLane(a, candidates.front());
        return;
    }
    std::vector<PickOption> options;
    for (const int id : candidates) {
        const auto it = std::find_if(pile.begin(), pile.end(), [id](const Card& c) { return c.id == id; });
        options.push_back(PickOption{it->displayName(), id, it->cost.value_or(0)});
    }
    a.pick(side, fromDeck ? "Procure no baralho: qual Construção entra em jogo?" : "Qual Construção do descarte entra em jogo?", std::move(options),
           [candidates, chooseLane](ScriptAccess& x, int index) { chooseLane(x, candidates[us(index)]); });
}

// "Choose a Building you control" (Lumbercaddy, Archer Danica): taken without asking when there is only one.
void chooseOwnBuilding(ScriptAccess& a, int side, const std::string& prompt, bool toDestroy, std::function<void(ScriptAccess&, BuildingRef)> done) {
    const std::vector<BuildingRef> refs = buildingsOf(a.g, side);
    if (refs.empty()) return;
    if (refs.size() == 1) {
        done(a, refs.front());
        return;
    }
    std::vector<PickOption> options;
    for (const BuildingRef& r : refs) {
        const Card& b = buildingAt(a.lane(side, r.lane), r.slot);
        options.push_back(PickOption{b.displayName() + " (faixa " + std::to_string(r.lane + 1) + ")", b.id, toDestroy ? -b.cost.value_or(0) : 0});
    }
    a.pick(side, prompt, std::move(options), [refs, done](ScriptAccess& x, int index) { done(x, refs[us(index)]); });
}

// Moves a Building (front or additional) to a Lane of the same player that has none.
void moveBuilding(ScriptAccess& a, int side, BuildingRef from, int toLane) {
    Lane& src = a.lane(side, from.lane);
    Lane& dst = a.lane(side, toLane);
    if (!src.building || dst.building || from.slot > static_cast<int>(src.extraBuildings.size())) return;
    const std::string name = buildingAt(src, from.slot).displayName();
    if (from.slot == 0) {
        dst.building = std::move(src.building);
        dst.buildingFlooped = src.buildingFlooped;
        dst.buildingActivations = src.buildingActivations;
        dst.buildingOnceThisTurn = src.buildingOnceThisTurn;
        src.building.reset();
        src.buildingFlooped = false;
        src.buildingActivations = 0;
        src.buildingOnceThisTurn = false;
        if (!src.extraBuildings.empty()) {   // the most recent additional Building takes the front place
            src.building = std::move(src.extraBuildings.back());
            src.extraBuildings.pop_back();
        }
    } else {
        dst.building = std::move(src.extraBuildings[us(from.slot - 1)]);
        src.extraBuildings.erase(src.extraBuildings.begin() + (from.slot - 1));
        dst.buildingFlooped = false;
        dst.buildingActivations = 0;
        dst.buildingOnceThisTurn = false;
    }
    a.say(name + " muda da faixa " + std::to_string(from.lane + 1) + " para a faixa " + std::to_string(toLane + 1) + ".");
}

// ---------------------------------------------------------------- Heroes

void registerHeroes(CardScripts& scripts) {
    {   // Fionna: "While you control only one Landscape type, your Rainbow Creatures have +1 ATK."
        // Interpretation: a Landscape type is "controlled" when one of your face-up Landscapes (or an extra Landscape such as Farmhouse's)
        // has it; a Creature is Rainbow when its printed type is Rainbow or a card in play makes it so (Tiny Elephant, Charming City, Puppy Parade).
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) -> int {
            if (src.where != Where::Hero || !wantAtk || side != src.side) return 0;
            if (g.controlledLandscapeTypes(src.side).size() != 1) return 0;
            return g.creatureHasType(side, lane, LandscapeType::Rainbow) ? 1 : 0;
        };
        s.heroCanUse = [](const Game&, int) { return ActionResult{false, "Fionna é passiva: com um só tipo de Terreno, suas Criaturas Arco-Íris têm +1 ATQ"}; };
        scripts.add(kFionna, std::move(s));
    }
    {   // Cake: "Each time you play a Building, heal 2 damage from each of your Creatures in a Lane with a Building you control."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Hero || e.kind != Kind::CardPlayed || e.side != src.side || !e.card || e.card->type != CardType::Building) return;
            if (a.gameTags().count(kPutTag)) return;   // put into play by an effect (Harvest Moon, Deforestation): not "played"
            bool any = false;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = a.lane(src.side, i);
                if (!l.creature || !l.building) continue;
                if (!any) a.say("Cake: " + a.name(src.side) + " jogou uma Construção e cura 2 de dano das Criaturas em faixas com Construção.");
                any = true;
                a.healCreature(src.side, i, 2);
            }
        };
        s.heroCanUse = [](const Game&, int) { return ActionResult{false, "Cake é passiva: ao jogar uma Construção, cura 2 de dano das suas Criaturas em faixas com Construção"}; };
        scripts.add(kCake, std::move(s));
    }
}

// ---------------------------------------------------------------- Creatures (Fionna)

void registerFionnaCreatures(CardScripts& scripts) {
    {   // The Dog: "FLOOP >>> Opposing Buildings in this Lane lose all abilities while The Dog is Flooped."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.say(a.lane(side, lane).creature->displayName() + " fica floopado: as Construções adversárias nesta faixa perdem todas as habilidades enquanto ele estiver floopado.");
        };
        s.suppressesBuilding = [](const Game& g, const ScriptSource& src, int side, int lane) {
            if (src.where != Where::Creature || !laneOf(g, src.side, src.lane).flooped) return false;
            const LanePosition across = g.opposingLane(src.side, src.lane);
            return across.side == side && across.lane == lane && g.opponents(src.side, side);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {   // only worth the Creature's turn when there is an opposing Building to switch off
            const LanePosition across = g.opposingLane(self, lane);
            return g.alive(across.side) && laneOf(g, across.side, across.lane).building.has_value();
        };
        scripts.add(kTheDog, std::move(s));
    }
    {   // Lonely Panda: "If you do not control any other Creatures when Lonely Panda enters play, draw a card."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            for (int i = 0; i < config::kLaneCount; ++i) if (i != lane && a.lane(side, i).creature) return;
            a.say("Panda Solitário: " + a.name(side) + " não controla outras Criaturas e compra uma carta.");
            a.drawCards(side, 1);
        };
        scripts.add(kLonelyPanda, std::move(s));
    }
    {   // Infant Scholar: "+3 ATK if you played one or more Rainbow cards this turn."
        CardScript s;
        s.statSelf = [](const Game& g, int side, int, bool wantAtk) {
            if (!wantAtk) return 0;
            const auto& played = g.player(side).playedThisTurn;
            return std::find(played.begin(), played.end(), LandscapeType::Rainbow) != played.end() ? 3 : 0;
        };
        scripts.add(kInfantScholar, std::move(s));
    }
    {   // Tiny Elephant: "While in play, Tiny Elephant is both a Blue Plains and a Rainbow Creature."
        CardScript s;
        s.creatureTypes = [](const Game&, const ScriptSource& src, int side, int lane, std::vector<LandscapeType>& types) {
            if (src.where != Where::Creature || src.side != side || src.lane != lane) return;
            for (const LandscapeType t : {LandscapeType::BluePlains, LandscapeType::Rainbow}) {
                if (std::find(types.begin(), types.end(), t) == types.end()) types.push_back(t);
            }
        };
        scripts.add(kTinyElephant, std::move(s));
    }
    {   // Psionic Swashbuckler: "When Psionic Swashbuckler enters play, you may deal 3 damage to target Flooped Creature."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const std::string name = a.lane(side, lane).creature->displayName();
            std::vector<Target> flooped;
            std::vector<PickOption> options;
            for (const Target& t : a.enumerate(TargetKind::AnyCreature, std::nullopt, side)) {   // honours Cave of Solitude and the like
                const Lane& l = a.lane(t.side, t.lane);
                if (!l.flooped) continue;
                flooped.push_back(t);
                const bool foe = a.opponents(side, t.side);
                const int toKill = a.effectiveDefense(t.side, t.lane) - l.damage;
                int score = foe ? 5 : -10;
                if (foe && toKill <= 3) score += 10 + (l.creature->cost.value_or(0));   // a kill is worth a lot
                options.push_back(PickOption{describe(a, t), l.creature->id, score});
            }
            if (flooped.empty()) return;
            a.pick(side, name + ": você pode causar 3 de dano a uma Criatura floopada", std::move(options),
                   [side, name, flooped](ScriptAccess& x, int index) {
                       const Target t = flooped[us(index)];
                       const Lane& l = x.lane(t.side, t.lane);
                       if (!l.creature || !l.flooped) return;   // it is no longer a Flooped Creature
                       x.say(name + " causa 3 de dano a " + l.creature->displayName() + ".");
                       x.damageCreature(t.side, t.lane, 3, side);
                   },
                   true);
        };
        scripts.add(kPsionicSwashbuckler, std::move(s));
    }
    {   // Business Dog: "+2 ATK for each card you have played with "Dog" or "Puppy" in its title this turn."
        // Interpretation: it counts itself when it was played this turn (its own title has "Dog"), and any card whose English title contains the
        // letters "Dog" or "Puppy" (Dogboy and Hot Dog Princess included).
        CardScript s;
        s.statSelf = [](const Game& g, int side, int, bool wantAtk) {
            if (!wantAtk) return 0;
            int n = 0;
            for (const std::string& title : g.player(side).playedNamesThisTurn) {
                if (title.find("Dog") != std::string::npos || title.find("Puppy") != std::string::npos) ++n;
            }
            return 2 * n;
        };
        scripts.add(kBusinessDog, std::move(s));
    }
    {   // Fiddling Ferret: "FLOOP >>> Draw a card, then discard a card. If you discard a Rainbow card this way, gain 1 action."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const std::string name = a.lane(side, lane).creature->displayName();
            a.drawCards(side, 1);
            std::vector<PickOption> options;
            for (const Card& c : a.player(side).hand) {
                // the bot gives away a Rainbow card first (it pays an action back), then the cheapest one
                options.push_back(PickOption{c.displayName(), c.id, (c.landscape == LandscapeType::Rainbow ? 20 : 0) - c.cost.value_or(0)});
            }
            std::vector<int> ids;
            for (const Card& c : a.player(side).hand) ids.push_back(c.id);
            a.pick(side, name + ": descarte uma carta", std::move(options), [side, name, ids](ScriptAccess& x, int index) {
                const auto& hand = x.player(side).hand;
                if (index < 0 || index >= static_cast<int>(hand.size()) || hand[us(index)].id != ids[us(index)]) return;
                const bool rainbow = hand[us(index)].landscape == LandscapeType::Rainbow;
                x.discardFromHand(side, index);
                if (rainbow && x.active() == side) {
                    x.say(name + ": " + x.name(side) + " descartou uma carta Arco-Íris e ganha 1 Ação.");
                    x.actionsLeft() += 1;
                }
            });
        };
        scripts.add(kFiddlingFerret, std::move(s));
    }
    {   // Woadic Weirdo: "FLOOP >>> Reveal a card from your hand. That card becomes a Rainbow card until the end of your turn. (It has no Landscape type.)"
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int, bool) -> std::optional<std::string> {
            if (g.player(side).hand.empty()) return "você não tem cartas na mão para revelar";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const std::string name = a.lane(side, lane).creature->displayName();
            std::vector<PickOption> options;
            std::vector<int> ids;
            for (const Card& c : a.player(side).hand) {
                int score = 0;   // the bot wants the card it could not pay for otherwise: the dearest non-Rainbow one
                if (c.landscape != LandscapeType::Rainbow) score = 1 + c.cost.value_or(0);
                options.push_back(PickOption{c.displayName(), c.id, score});
                ids.push_back(c.id);
            }
            a.pick(side, name + ": revele uma carta da sua mão (ela vira Arco-Íris até o fim do turno)", std::move(options),
                   [side, name, ids](ScriptAccess& x, int index) {
                       auto& hand = x.player(side).hand;
                       if (index < 0 || index >= static_cast<int>(hand.size()) || hand[us(index)].id != ids[us(index)]) return;
                       Card& c = hand[us(index)];
                       x.say(name + ": " + x.name(side) + " revela " + c.displayName() + ", que vira uma carta Arco-Íris até o fim do turno.");
                       becomeRainbowThisTurn(c);
                   });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {   // only when a card in hand could not be paid for with its own Landscape type
            const Player& p = g.player(self);
            for (const Card& c : p.hand) {
                if (c.landscape == LandscapeType::Rainbow || c.cost.value_or(0) < 1) continue;
                int own = 0;
                for (int i = 0; i < config::kLaneCount; ++i) if (!p.lanes[us(i)].faceDown && p.landscapes[us(i)] == c.landscape) ++own;
                if (own < c.cost.value_or(0)) return true;
            }
            return false;
        };
        scripts.add(kWoadicWeirdo, std::move(s));
    }
    {   // Vampire Lord: "When Vampire Lord deals damage, it heals an equal amount of damage."
        // It deals damage only by fighting: to the Creature it fights (when it attacks or defends) or to the opponent when it attacks an empty Lane.
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature) return;
            int amount = 0;
            if (e.kind == Kind::CombatDamage && e.side == src.side && e.lane == src.lane) amount = e.amount;
            if (e.kind == Kind::PlayerDamaged && e.other == src.side && e.otherLane == src.lane) amount = e.amount;
            if (amount <= 0) return;
            a.say(a.lane(src.side, src.lane).creature->displayName() + " causou " + std::to_string(amount) + " de dano e cura a mesma quantidade.");
            a.healCreature(src.side, src.lane, amount);
        };
        scripts.add(kVampireLord, std::move(s));
    }
    {   // Emboldened Retriever: "Each time Emboldened Retriever attacks, you may draw a card."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature || e.kind != Kind::AttackDeclared || e.side != src.side || e.lane != src.lane) return;
            if (a.player(src.side).deck.empty()) return;   // nothing to draw
            const std::string name = a.lane(src.side, src.lane).creature->displayName();
            const int side = src.side;
            a.pick(side, name + " atacou: você pode comprar uma carta", {PickOption{"Comprar uma carta", -1, 5}},
                   [side, name](ScriptAccess& x, int) {
                       x.say(name + ": " + x.name(side) + " compra uma carta.");
                       x.drawCards(side, 1);
                   },
                   true);
        };
        scripts.add(kEmboldenedRetriever, std::move(s));
    }
    {   // Impossible Possum: "When this goes into your discard pile, you may discard a card to return Impossible Possum to your hand."
        // It goes into the discard pile when it is destroyed or replaced in play (onLeave), or when it is discarded from a hand or from the top
        // of a deck (onDiscarded). Returning to a hand is not going into the discard pile.
        auto offer = [](ScriptAccess& a, int owner, const Card& card) {
            const Player& p = a.player(owner);
            if (p.hand.empty()) return;
            std::vector<PickOption> options;
            std::vector<int> ids;
            for (const Card& c : p.hand) {
                options.push_back(PickOption{"Descartar " + c.displayName(), c.id, 8 - c.cost.value_or(0) * 2 - (c.type == CardType::Creature ? 1 : 0)});
                ids.push_back(c.id);
            }
            const std::string name = card.displayName();
            a.pick(owner, name + " foi para o descarte: descarte uma carta para devolvê-lo à sua mão?", std::move(options),
                   [owner, name, ids](ScriptAccess& x, int index) {
                       auto& pile = x.player(owner).discard;
                       auto possum = std::find_if(pile.rbegin(), pile.rend(), [](const Card& c) { return c.id == kImpossiblePossum; });
                       const auto& hand = x.player(owner).hand;
                       if (possum == pile.rend() || index < 0 || index >= static_cast<int>(hand.size()) || hand[us(index)].id != ids[us(index)]) return;
                       x.discardFromHand(owner, index);
                       auto again = std::find_if(pile.rbegin(), pile.rend(), [](const Card& c) { return c.id == kImpossiblePossum; });
                       if (again == pile.rend()) return;   // something took it away meanwhile
                       Card back = *again;
                       pile.erase(std::next(again).base());
                       x.say(name + " volta para a mão de " + x.name(owner) + ".");
                       x.player(owner).hand.push_back(std::move(back));
                   },
                   true);
        };
        CardScript s;
        s.onLeave = [offer](ScriptAccess& a, int side, int, const Card& card) {
            if (a.leftReason() != 0 && a.leftReason() != 1) return;   // destroyed or replaced: it went to the discard pile
            offer(a, card.owner >= 0 ? card.owner : side, card);
        };
        s.onDiscarded = [offer](ScriptAccess& a, int side, const Card& card) { offer(a, card.owner >= 0 ? card.owner : side, card); };
        scripts.add(kImpossiblePossum, std::move(s));
    }
    {   // Woadic Enchantress: "Creatures in this Land cannot use Floop abilities."
        // Interpretation: "this Land" is this Lane, both halves (the Enchantress's own Landscape and the opposing one across it; a Landscape holds a
        // single Creature, so the plural only makes sense for the Lane). Only Floop abilities are shut off; a Creature whose printed ability is not a
        // Floop ability ("Pay 1 action >>>") keeps it. A Creature that prints no ability at all is stopped too, because the only ability it could use is one
        // another card gives it (Finn: "FLOOP >>> Deal 1 damage"), and that is a Floop ability.
        CardScript s;
        s.actionBlocked = [](const Game& g, const ScriptSource& src, int side, int lane, bool attacking) -> std::optional<std::string> {
            if (attacking || src.where != Where::Creature || !inThisLane(g, src, side, lane)) return std::nullopt;
            const Lane& l = laneOf(g, side, lane);
            if (!l.creature || onlyNonFloopAbility(*l.creature)) return std::nullopt;
            return "as Criaturas nesta faixa não podem usar habilidades de Floop (Encantadora Woadic)";
        };
        scripts.add(kWoadicEnchantress, std::move(s));
    }
}

// ---------------------------------------------------------------- Creatures (Cake)

void registerCakeCreatures(CardScripts& scripts) {
    {   // Lumbercaddy: "FLOOP >>> Move target Building you control to any Lane without one."
        // Interpretation: "any Lane" is any of your own Lanes (a Building is always on its controller's Landscape).
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int, bool) -> std::optional<std::string> {
            if (g.buildingCount(side) == 0) return "você não controla nenhuma Construção";
            for (const Lane& l : g.player(side).lanes) if (!l.building) return std::nullopt;
            return "todas as suas faixas já têm uma Construção";
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            chooseOwnBuilding(a, side, "Lumbercaddy: qual Construção sua se muda?", false, [side](ScriptAccess& x, BuildingRef ref) {
                std::vector<PickOption> options;
                std::vector<int> lanes;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = x.lane(side, i);
                    if (l.building) continue;
                    options.push_back(PickOption{"Faixa " + std::to_string(i + 1) + (l.creature ? " (com " + l.creature->displayName() + ")" : ""), -1, l.creature ? 3 : 1});
                    lanes.push_back(i);
                }
                if (lanes.empty()) return;
                if (lanes.size() == 1) {
                    moveBuilding(x, side, ref, lanes.front());
                    return;
                }
                x.pick(side, "Para qual faixa sem Construção?", std::move(options), [side, ref, lanes](ScriptAccess& y, int index) { moveBuilding(y, side, ref, lanes[us(index)]); });
            });
        };
        s.botWantsActivation = [](const Game&, int, int, bool) { return false; };
        scripts.add(kLumbercaddy, std::move(s));
    }
    {   // Helping Hand: "FLOOP >>> Return a Building from your discard pile to your hand."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        auto buildingsInDiscard = [](const Game& g, int side) {
            std::vector<int> ids;
            for (const Card& c : g.player(side).discard) {
                if (c.type == CardType::Building && std::find(ids.begin(), ids.end(), c.id) == ids.end()) ids.push_back(c.id);
            }
            return ids;
        };
        s.activationCheck = [buildingsInDiscard](const Game& g, int side, int, bool) -> std::optional<std::string> {
            if (buildingsInDiscard(g, side).empty()) return "não há Construção no seu descarte";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const std::string name = a.lane(side, lane).creature->displayName();
            std::vector<int> ids;
            std::vector<PickOption> options;
            for (const Card& c : a.player(side).discard) {
                if (c.type != CardType::Building || std::find(ids.begin(), ids.end(), c.id) != ids.end()) continue;
                ids.push_back(c.id);
                options.push_back(PickOption{c.displayName(), c.id, c.cost.value_or(0)});
            }
            if (ids.empty()) return;
            auto bring = [side, name](ScriptAccess& x, int id) {
                auto& pile = x.player(side).discard;
                auto it = std::find_if(pile.rbegin(), pile.rend(), [id](const Card& c) { return c.id == id; });
                if (it == pile.rend()) return;
                Card back = *it;
                pile.erase(std::next(it).base());
                x.say(name + ": " + back.displayName() + " volta do descarte para a mão de " + x.name(side) + ".");
                x.player(side).hand.push_back(std::move(back));
            };
            if (ids.size() == 1) {
                bring(a, ids.front());
                return;
            }
            a.pick(side, name + ": qual Construção do descarte volta para a sua mão?", std::move(options), [ids, bring](ScriptAccess& x, int index) { bring(x, ids[us(index)]); });
        };
        s.botWantsActivation = [buildingsInDiscard](const Game& g, int self, int, bool) { return !buildingsInDiscard(g, self).empty(); };
        scripts.add(kHelpingHand, std::move(s));
    }
    {   // Burly Lumberjack: "You may play additional Buildings in this Lane."
        // Interpretation: while it stands in a Lane, a Building played there is ADDED to the Buildings already in the Lane (the newest is the front one,
        // Lane::extraBuildings keeps the others) instead of replacing the one there. The additional Buildings have every static, reactive and
        // start-of-turn effect of a Building; only their activated (Floop) abilities cannot be used, because an ability is addressed by Lane.
        CardScript s;
        s.allowsExtraBuildings = [](const Game&, int, int) { return true; };
        scripts.add(kBurlyLumberjack, std::move(s));
    }
    {   // Mr. Slicer: "FLOOP >>> Deal 2 damage to target opposing Creature in this Lane."
        // The only legal target is the Creature across the Lane, so there is nothing to choose.
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            const LanePosition across = g.opposingLane(side, lane);
            if (!g.alive(across.side) || !g.opponents(side, across.side) || !laneOf(g, across.side, across.lane).creature) return "não há Criatura adversária nesta faixa";
            if (laneOf(g, across.side, across.lane).shielded) return "a Criatura adversária está protegida e não pode ser alvo";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const LanePosition across = a.opposingLane(side, lane);
            const Lane& foe = a.lane(across.side, across.lane);
            if (!foe.creature) return;
            a.say(a.lane(side, lane).creature->displayName() + " causa 2 de dano a " + foe.creature->displayName() + ".");
            a.damageCreature(across.side, across.lane, 2, side);
        };
        scripts.add(kMrSlicer, std::move(s));
    }
    {   // Tough Lumberjill: "When Tough Lumberjill enters play, deal 1 damage to your opponent for each Building you control."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const int n = a.g.buildingCount(side);
            if (n <= 0) return;
            const int opponent = a.opponentOf(side, lane);
            a.say(a.lane(side, lane).creature->displayName() + ": " + std::to_string(n) + " Construção(ões) = " + std::to_string(n) + " de dano a " + a.name(opponent) + ".");
            a.damagePlayer(opponent, n, side);
        };
        scripts.add(kToughLumberjill, std::move(s));
    }
    {   // Archer Danica: "FLOOP and destroy a Building you control >>> Deal 3 damage to each opposing Creature."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int, bool) -> std::optional<std::string> {
            if (g.buildingCount(side) == 0) return "você não controla nenhuma Construção para destruir";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const std::string name = a.lane(side, lane).creature->displayName();
            chooseOwnBuilding(a, side, name + ": qual Construção sua é destruída?", true, [side, name](ScriptAccess& x, BuildingRef ref) {
                x.destroyBuilding(side, ref.lane, ref.slot);   // the cost is paid first
                x.say(name + " causa 3 de dano a cada Criatura adversária.");
                std::vector<LanePosition> hit;
                for (int seat = 0; seat < x.playerCount(); ++seat) {
                    if (!x.alive(seat) || !x.opponents(side, seat)) continue;
                    for (int i = 0; i < config::kLaneCount; ++i) if (x.lane(seat, i).creature) hit.push_back({seat, i});
                }
                for (const LanePosition& pos : hit) x.damageCreature(pos.side, pos.lane, 3, side);
            });
        };
        s.botWantsActivation = [](const Game& g, int self, int, bool) {   // worth a Building only when it kills something or hits several Creatures
            int hits = 0, kills = 0;
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat) || !g.opponents(self, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = laneOf(g, seat, i);
                    if (!l.creature) continue;
                    ++hits;
                    if (l.damage + 3 >= g.effectiveDefense(seat, i)) ++kills;
                }
            }
            return kills >= 1 || hits >= 2;
        };
        scripts.add(kArcherDanica, std::move(s));
    }
    {   // Pied Piper: "When Pied Piper attacks an opposing Creature, you may have a Flooped Creature you control attack it instead."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != Where::Creature || e.kind != Kind::AttackDeclared || e.side != src.side || e.lane != src.lane) return;
            if (!a.alive(e.other) || e.otherLane < 0 || !a.lane(e.other, e.otherLane).creature) return;   // it must attack an opposing Creature
            if (ScriptAccess::cannotBeAttacked(a.g, e.other, e.otherLane) || a.lane(e.other, e.otherLane).shielded) return;
            const int side = src.side;
            const int piperLane = src.lane;
            const std::string name = a.lane(side, piperLane).creature->displayName();
            const int defenseLeft = a.effectiveDefense(e.other, e.otherLane) - a.lane(e.other, e.otherLane).damage;
            const int counter = a.effectiveAttack(e.other, e.otherLane);
            // How good it is to have this Creature attack: damage dealt (a kill counts double), minus the counter damage when that kills it.
            auto worth = [&](int lane) {
                const int hit = a.effectiveAttack(side, lane);
                const int left = a.effectiveDefense(side, lane) - a.lane(side, lane).damage;
                return std::min(hit, defenseLeft) + (hit >= defenseLeft ? 10 : 0) - (counter >= left ? 15 : 0);
            };
            const int baseline = worth(piperLane);
            std::vector<int> lanes;
            std::vector<PickOption> options;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = a.lane(side, i);
                if (i == piperLane || !l.creature || !l.flooped || ScriptAccess::actionBlocked(a.g, side, i, true)) continue;
                lanes.push_back(i);
                options.push_back(PickOption{l.creature->displayName() + " (faixa " + std::to_string(i + 1) + ", ATQ " + std::to_string(a.effectiveAttack(side, i)) + ")",
                                             l.creature->id, worth(i) - baseline});
            }
            if (lanes.empty()) return;
            a.pick(side, name + " ataca: uma Criatura floopada sua pode atacar no lugar dele?", std::move(options),
                   [side, name, lanes](ScriptAccess& x, int index) {
                       const int lane = lanes[us(index)];
                       const Lane& l = x.lane(side, lane);
                       if (!l.creature || !l.flooped) return;
                       x.say(name + ": " + l.creature->displayName() + " ataca no lugar dele.");
                       x.substituteAttacker(lane);
                   },
                   true);
        };
        scripts.add(kPiedPiper, std::move(s));
    }
}

// ---------------------------------------------------------------- Spells

// Every card in `from` that is a Building, once per id.
std::vector<int> buildingIds(const std::vector<Card>& from) {
    std::vector<int> ids;
    for (const Card& c : from) if (c.type == CardType::Building && std::find(ids.begin(), ids.end(), c.id) == ids.end()) ids.push_back(c.id);
    return ids;
}

void registerSpells(CardScripts& scripts) {
    {   // Friendship Bracelet: "Swap any amount of damage between two of your Creatures."
        // Interpretation: you choose how much damage each of the two Creatures gives to the other; whatever the amounts, the result is the same total
        // damage split between them in any way. The player picks the split; a Creature whose damage reaches its DEF is destroyed.
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return Specs{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Pulseira da Amizade: escolha a primeira das suas Criaturas"},
                         TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Agora escolha a segunda (outra) das suas Criaturas"}};
        };
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.size() < 2) return;
            const Target first = targets[0], second = targets[1];
            if (first.side != actor || second.side != actor || first.lane == second.lane) {
                a.say(card.displayName() + ": é preciso escolher duas Criaturas suas diferentes; nada acontece.");
                return;
            }
            Lane& x = a.lane(actor, first.lane);
            Lane& y = a.lane(actor, second.lane);
            if (!x.creature || !y.creature) return;
            const int total = x.damage + y.damage;
            if (total == 0) {
                a.say(card.displayName() + ": as duas Criaturas não têm dano para trocar.");
                return;
            }
            const std::string nx = x.creature->displayName(), ny = y.creature->displayName();
            const int defX = a.effectiveDefense(actor, first.lane), defY = a.effectiveDefense(actor, second.lane);
            std::vector<PickOption> options;
            for (int onX = 0; onX <= total; ++onX) {
                const int onY = total - onX;
                // the bot spreads the damage so that neither Creature is destroyed and the weaker one keeps the most room
                int score = std::min(defX - 1 - onX, defY - 1 - onY);
                if (onX >= defX || onY >= defY) score -= 100;
                std::string label = nx + ": " + std::to_string(onX) + " de dano, " + ny + ": " + std::to_string(onY) + " de dano";
                if (onX == x.damage) label += " (como está)";
                options.push_back(PickOption{label, -1, score});
            }
            const int idX = x.creature->id, idY = y.creature->id;
            a.pick(actor, card.displayName() + ": como o dano total (" + std::to_string(total) + ") fica dividido?", std::move(options),
                   [actor, first, second, total, idX, idY, nx, ny](ScriptAccess& z, int onX) {
                       Lane& lx = z.lane(actor, first.lane);
                       Lane& ly = z.lane(actor, second.lane);
                       if (!lx.creature || !ly.creature || lx.creature->id != idX || ly.creature->id != idY || lx.damage + ly.damage != total) return;
                       if (lx.damage == onX) return;   // nothing changes
                       const int moved = std::abs(lx.damage - onX);
                       z.say(std::to_string(moved) + " de dano trocam de lugar entre " + nx + " e " + ny + ".");
                       lx.damage = onX;
                       ly.damage = total - onX;
                       z.settle();
                   });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int hurt = -1, fresh = -1;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = laneOf(g, self, i);
                if (!l.creature) continue;
                if (hurt < 0 || l.damage > laneOf(g, self, hurt).damage) hurt = i;
            }
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = laneOf(g, self, i);
                if (!l.creature || i == hurt) continue;
                if (fresh < 0 || l.damage < laneOf(g, self, fresh).damage) fresh = i;
            }
            if (hurt < 0 || fresh < 0) return std::nullopt;
            const int gap = laneOf(g, self, hurt).damage - laneOf(g, self, fresh).damage;
            if (gap < 2 || laneOf(g, self, hurt).damage < g.effectiveDefense(self, hurt) / 2) return std::nullopt;
            Target a, b;
            a.side = b.side = self;
            a.lane = hurt;
            b.lane = fresh;
            return std::vector<Target>{a, b};
        };
        scripts.add(kFriendshipBracelet, std::move(s));
    }
    {   // Singing Sword: "Target Creature has +1 ATK for every 2 cards you have drawn this turn."
        // Interpretation: the bonus is counted when the Spell resolves and lasts until the end of the turn (like the other "+ATK" Spells).
        CardScript s;
        s.specs = [](const Game&, const Card&) { return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Espada Cantora: escolha a Criatura"}}; };
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const int n = a.player(actor).drawnThisTurn / 2;
            a.say(card.displayName() + ": " + a.name(actor) + " comprou " + std::to_string(a.player(actor).drawnThisTurn) + " carta(s) neste turno.");
            a.buffThisTurn(targets[0].side, targets[0].lane, n);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).drawnThisTurn < 2) return std::nullopt;
            int best = -1;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = laneOf(g, self, i);
                if (l.creature && !l.exhausted && (best < 0 || g.effectiveAttack(self, i) > g.effectiveAttack(self, best))) best = i;
            }
            if (best < 0) return std::nullopt;
            Target t;
            t.side = self;
            t.lane = best;
            return std::vector<Target>{t};
        };
        scripts.add(kSingingSword, std::move(s));
    }
    {   // Sword Bouquet: "Deal 1 damage to target Creature for every card you have drawn this turn."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Buquê de Espadas: escolha a Criatura"}}; };
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const int n = a.player(actor).drawnThisTurn;
            a.say(card.displayName() + ": " + a.name(actor) + " comprou " + std::to_string(n) + " carta(s) neste turno: " + std::to_string(n) + " de dano.");
            a.damageCreature(targets[0].side, targets[0].lane, n, actor);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            const int n = g.player(self).drawnThisTurn;
            if (n < 1) return std::nullopt;
            int bestSeat = -1, bestLane = -1, bestValue = 0;
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat) || !g.opponents(self, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = laneOf(g, seat, i);
                    if (!l.creature || l.shielded || l.damage + n < g.effectiveDefense(seat, i)) continue;   // only a kill is worth the card
                    const int value = l.creature->cost.value_or(0) + g.effectiveAttack(seat, i);
                    if (bestSeat < 0 || value > bestValue) { bestSeat = seat; bestLane = i; bestValue = value; }
                }
            }
            if (bestSeat < 0) return std::nullopt;
            Target t;
            t.side = bestSeat;
            t.lane = bestLane;
            return std::vector<Target>{t};
        };
        scripts.add(kSwordBouquet, std::move(s));
    }
    {   // Puppy Parade: "Heal 2 damage from each of your Creatures. Your Creatures lose their Landscape type and become Rainbow Creatures this turn."
        // Interpretation: it changes the Creatures you control when it resolves (a Creature that enters later this turn keeps its type).
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>&) {
            for (int i = 0; i < config::kLaneCount; ++i) if (a.lane(actor, i).creature) a.healCreature(actor, i, 2);
            bool any = false;
            for (int i = 0; i < config::kLaneCount; ++i) {
                Lane& l = a.lane(actor, i);
                if (!l.creature) continue;
                any = true;
                becomeRainbowThisTurn(*l.creature);
            }
            if (any) a.say(card.displayName() + ": as Criaturas de " + a.name(actor) + " perdem o tipo de Terreno e viram Arco-Íris neste turno.");
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            int damage = 0;
            for (const Lane& l : g.player(self).lanes) if (l.creature) damage += std::min(l.damage, 2);
            if (damage < 2) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kPuppyParade, std::move(s));
    }
    {   // Furious Furor: "Target Creature has +2 ATK this turn for each Flooped Creature you control."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return Specs{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Fúria Furiosa: escolha a Criatura"}}; };
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets[0].side, targets[0].lane).creature) return;
            const int n = floopedCount(a.g, actor);
            a.say(card.displayName() + ": " + std::to_string(n) + " Criatura(s) floopada(s) = +" + std::to_string(2 * n) + " ATQ.");
            a.buffThisTurn(targets[0].side, targets[0].lane, 2 * n);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (floopedCount(g, self) < 1) return std::nullopt;
            int best = -1;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = laneOf(g, self, i);
                if (l.creature && !l.exhausted && (best < 0 || g.effectiveAttack(self, i) > g.effectiveAttack(self, best))) best = i;
            }
            if (best < 0) return std::nullopt;
            Target t;
            t.side = self;
            t.lane = best;
            return std::vector<Target>{t};
        };
        scripts.add(kFuriousFuror, std::move(s));
    }
    {   // Log Rhythm: "Each of your Creatures in a Lane with a Building you control has +2 ATK this turn."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>&) {
            bool any = false;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = a.lane(actor, i);
                if (!l.creature || !l.building) continue;
                any = true;
                a.buffThisTurn(actor, i, 2);
            }
            if (!any) a.say(card.displayName() + ": nenhuma Criatura sua está em uma faixa com Construção.");
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (const Lane& l : g.player(self).lanes) if (l.creature && l.building && !l.exhausted) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(kLogRhythm, std::move(s));
    }
    {   // Harvest Moon: "Put a Building from your discard pile into play."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>&) {
            a.say(card.displayName() + ": " + a.name(actor) + " procura uma Construção no descarte.");
            putChosenBuilding(a, actor, false);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (buildingIds(g.player(self).discard).empty()) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kHarvestMoon, std::move(s));
    }
    {   // Deforestation: "To play this card, you must exhaust one of your Creatures. Search your deck for a Building and put it into play. Then shuffle your deck."
        // The Creature to exhaust must be ready (an exhausted Creature cannot be exhausted again); it is chosen as the first thing the Spell does.
        CardScript s;
        s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
            for (const Lane& l : g.player(side).lanes) if (l.creature && !l.exhausted) return std::nullopt;
            return "para jogar esta carta é preciso cansar uma das suas Criaturas, e nenhuma está pronta";
        };
        s.spell = [](ScriptAccess& a, const Card& card, int actor, const std::vector<Target>&) {
            std::vector<int> lanes;
            std::vector<PickOption> options;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = a.lane(actor, i);
                if (!l.creature || l.exhausted) continue;
                lanes.push_back(i);
                // the bot tires the Creature that would do the least in the fight
                options.push_back(PickOption{l.creature->displayName() + " (faixa " + std::to_string(i + 1) + ")", l.creature->id, -a.effectiveAttack(actor, i)});
            }
            const std::string name = card.displayName();
            auto pay = [actor, name](ScriptAccess& x, int lane) {
                Lane& l = x.lane(actor, lane);
                if (!l.creature) return;
                l.exhausted = true;   // exhausted, not Flooped: nothing was Flooped
                x.say(name + ": " + l.creature->displayName() + " fica cansada para pagar o custo.");
                putChosenBuilding(x, actor, true);
            };
            if (lanes.empty()) return;   // the play restriction guarantees one; nothing to pay otherwise
            if (lanes.size() == 1) {
                pay(a, lanes.front());
                return;
            }
            a.pick(actor, name + ": escolha a Criatura que fica cansada", std::move(options), [lanes, pay](ScriptAccess& x, int index) { pay(x, lanes[us(index)]); });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (buildingIds(g.player(self).deck).empty()) return std::nullopt;
            return std::vector<Target>{};
        };
        scripts.add(kDeforestation, std::move(s));
    }
}

// ---------------------------------------------------------------- Buildings

void registerBuildings(CardScripts& scripts) {
    {   // Charming City: "All Creatures in this Lane lose their Landscape type and become Rainbow Creatures."
        // Both halves of the Lane: your Creature and the opposing one across it.
        CardScript s;
        s.creatureTypes = [](const Game& g, const ScriptSource& src, int side, int lane, std::vector<LandscapeType>& types) {
            if (src.where != Where::Building || !inThisLane(g, src, side, lane)) return;
            types.assign(1, LandscapeType::Rainbow);
        };
        scripts.add(kCharmingCity, std::move(s));
    }
    {   // Learning Center: "Learning Center gains the game text of Buildings you control in adjacent Lanes (but not their names)."
        // The rules (CardScripts.cpp) hand it every hook of the Buildings in the adjacent Lanes, evaluated as if it stood where the Learning Center
        // stands. It does not gain the text of another Learning Center, and the abilities that need a click (Floop) of the copied Buildings are not copied
        // (see the report: an ability is addressed by Lane, and a Lane has one front Building).
        CardScript s;
        s.copiesAdjacentBuildings = true;
        scripts.add(kLearningCenter, std::move(s));
    }
    {   // Blood Castle: "Each time an opposing Creature in this Lane takes damage, increase the amount by 1."
        CardScript s;
        s.damageModifier = [](const Game& g, const ScriptSource& src, int victimSide, int victimLane, int amount) {
            if (src.where != Where::Building || amount <= 0) return amount;
            const LanePosition across = g.opposingLane(src.side, src.lane);
            if (across.side != victimSide || across.lane != victimLane || !g.opponents(src.side, victimSide)) return amount;
            return amount + 1;
        };
        scripts.add(kBloodCastle, std::move(s));
    }
    {   // Farmhouse: "Farmhouse counts as an additional Cornfield Landscape you control."
        CardScript s;
        s.extraLandscapes = [](const Game&, const ScriptSource& src) { return src.where == Where::Building ? std::vector<LandscapeType>{LandscapeType::Cornfield} : std::vector<LandscapeType>{}; };
        scripts.add(kFarmhouse, std::move(s));
    }
    {   // Cabin of Many Woods: "Cabin of Many Woods costs 1 less to play for each Flooped Creature you control. Your Creature in this Lane has +5 DEF."
        CardScript s;
        s.selfCostReduction = [](const Game& g, int player, const Card&) { return floopedCount(g, player); };
        s.aura = [](const Game&, const ScriptSource& src, int side, int lane, bool wantAtk) {
            return !wantAtk && src.where == Where::Building && side == src.side && lane == src.lane ? 5 : 0;
        };
        scripts.add(kCabinOfManyWoods, std::move(s));
    }
    {   // Oil Refinery: "Your Creature in this Lane has +2 DEF for each Oil Refinery you control."
        // Counted by name: only real Oil Refinery cards, not a Learning Center that copies the text.
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
            if (wantAtk || src.where != Where::Building || side != src.side || lane != src.lane) return 0;
            int refineries = 0;
            for (const BuildingRef& r : buildingsOf(g, src.side)) {
                if (buildingAt(laneOf(g, src.side, r.lane), r.slot).id == kOilRefinery) ++refineries;
            }
            return 2 * refineries;
        };
        scripts.add(kOilRefinery, std::move(s));
    }
}

} // namespace

void registerFionnaCake(CardScripts& scripts) {
    registerHeroes(scripts);
    registerFionnaCreatures(scripts);
    registerCakeCreatures(scripts);
    registerSpells(scripts);
    registerBuildings(scripts);
}

} // namespace cw
