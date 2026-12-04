// Card scripts of the group FinnJake (Collector's Pack "Finn vs. Jake"; decks finn and jake_duel). See CardScripts.hpp for the hooks and
// src/scripts/Groups.hpp for the group list. Every card follows its printed text; the places where the text needs an interpretation are
// marked "Interpretation" next to the code (and listed in the final report of the group).
//
// Conventions used by the whole file:
//   - A Lane holds TWO slots (the owner's and the opposing player's one): "this Lane" in a Creature / Building text is a choice between
//     them, exactly as Ability.cpp reads it (Aura::Scope::LaneAll). "Adjacent" is the Lane next to it in the owner's row (|difference| == 1).
//   - "Target ..." inside a Lane (Archer Dan, Uni-Knight, The Pig...) is chosen when the effect resolves (a.pick): the TargetSpecs of the
//     engine cannot know which Lane the card stands in. A mandatory choice with a single option is taken without asking.
//   - A Landscape that is face down has no Landscape type (Lane::faceDown): it does not count as Cornfield, as a type, or for requirements.
//   - "Changed Lanes this turn" is Lane::tags["_moved"] == the turn number (set by Game::moveCreature / moveCreatureTo / swapCreatures).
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
bool validLane(int l) { return l >= 0 && l < config::kLaneCount; }
int printedCost(const Card& c) { return c.cost.value_or(0); }

// ---------------------------------------------------------------- ids of this group

constexpr int kFinn = 22, kJake = 23, kAncientScholar = 24, kArcherDan = 25, kBigFoot = 26, kCoolDog = 27, kCornDog = 28, kCornRonin = 30,
              kCornataur = 31, kDragonClaw = 32, kFieldReaper = 36, kHeavenlyGazer = 38, kHuskerWorm = 40, kLegionOfEarlings = 41,
              kPatchy = 43, kPsionicArchitect = 45, kPunkCat = 46, kThePig = 48, kTravelinFarmer = 49, kUniKnight = 50, kWoadicMarauder = 53,
              kCrossPollination = 57, kReclaimLandscape = 60, kTeleport = 61, kWoadBlood = 62, kSchoolhouse = 66, kSiloOfTruth = 67,
              kWoadMobileHome = 68;

// ---------------------------------------------------------------- small queries

// Cornfield Landscapes `side` controls (a face-down Landscape has no type; a card in play may add one: "counts as an additional Cornfield Landscape").
int cornfields(const Game& g, int side) {
    int n = 0;
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = g.player(side).lanes[us(i)];
        if (!l.faceDown && g.player(side).landscapes[us(i)] == LandscapeType::Cornfield) ++n;
    }
    for (const LandscapeType extra : ScriptAccess::extraLandscapes(g, side)) n += extra == LandscapeType::Cornfield ? 1 : 0;
    return n;
}

bool cornfieldAt(const Game& g, int side, int lane) {
    return validLane(lane) && !g.player(side).lanes[us(lane)].faceDown && g.player(side).landscapes[us(lane)] == LandscapeType::Cornfield;
}

// Different Landscape types `side` controls (face-up Landscapes, plus the ones cards in play add).
int differentTypes(const Game& g, int side) { return static_cast<int>(g.controlledLandscapeTypes(side).size()); }

// The Creature at (side, lane) is a Cornfield Creature (its own type, as changed by cards in play).
bool isCornfieldCreature(const Game& g, int side, int lane) { return g.player(side).lanes[us(lane)].creature && g.creatureHasType(side, lane, LandscapeType::Cornfield); }

// The Creature at (side, lane) changed Lanes during the current turn.
bool movedThisTurn(const Game& g, int side, int lane) {
    if (!g.validSide(side) || !validLane(lane)) return false;
    const Lane& l = g.player(side).lanes[us(lane)];
    if (!l.creature) return false;
    const auto it = l.tags.find("_moved");
    return it != l.tags.end() && it->second == g.turnNumber();
}

struct Spot {
    int side;
    int lane;
};

// "This Lane": the slot of the owner and the slot of the player across from it.
std::vector<Spot> laneSpots(const Game& g, int side, int lane) {
    std::vector<Spot> out{{side, lane}};
    const LanePosition opp = g.opposingLane(side, lane);
    if (g.alive(opp.side) && !(opp.side == side && opp.lane == lane)) out.push_back({opp.side, opp.lane});
    return out;
}

// The Creatures in this Lane `actor` may target with an ability of a Creature (not hidden by Cave of Solitude, nor by "cannot be targeted by Creature abilities").
std::vector<Spot> creaturesInLane(const Game& g, int actor, int side, int lane) {
    std::vector<Spot> out;
    for (const Spot& s : laneSpots(g, side, lane)) {
        const Lane& l = g.player(s.side).lanes[us(s.lane)];
        if (!l.creature || (l.shielded && g.opponents(actor, s.side))) continue;
        Target t;
        t.side = s.side;
        t.lane = s.lane;
        if (ScriptAccess::cannotBeTargeted(g, actor, t, Game::TargetOrigin::Creature)) continue;
        out.push_back(s);
    }
    return out;
}

Target creatureTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target landscapeTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    t.isLandscape = true;
    return t;
}

std::string whose(const Game& g, int viewer, int side) { return side == viewer ? std::string("sua") : "de " + g.player(side).name; }

std::string creatureName(const Game& g, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    return l.creature ? l.creature->displayName() : std::string("Criatura");
}

std::string creatureLabel(const Game& g, int viewer, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    return creatureName(g, side, lane) + " (" + whose(g, viewer, side) + ", faixa " + std::to_string(lane + 1) +
           (l.damage > 0 ? ", " + std::to_string(l.damage) + " de dano" : std::string()) + ")";
}

std::string buildingLabel(const Game& g, int viewer, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    return (l.building ? l.building->displayName() : std::string("Construção")) + " (" + whose(g, viewer, side) + ", faixa " + std::to_string(lane + 1) + ")";
}

std::string landscapeLabel(const Game& g, int viewer, int side, int lane) {
    return std::string("Terreno ") + ptName(g.player(side).landscapes[us(lane)]) + " (" + whose(g, viewer, side) + ", faixa " + std::to_string(lane + 1) + ")";
}

std::string targetLabel(const Game& g, int viewer, const Target& t) {
    if (t.isPlayer) return g.player(t.side).name;
    if (t.isLandscape) return landscapeLabel(g, viewer, t.side, t.lane);
    if (t.isBuilding) return buildingLabel(g, viewer, t.side, t.lane);
    return creatureLabel(g, viewer, t.side, t.lane);
}

// Value of a Creature for the bot's choices of "which one": ATK plus what is left of its DEF.
int creatureValue(const Game& g, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    if (!l.creature) return 0;
    return g.effectiveAttack(side, lane) * 2 + std::max(0, g.effectiveDefense(side, lane) - l.damage);
}

// The bot: an ability that costs Actions is only worth it when nothing in hand could use them.
bool spareActions(const Game& g, int self, int needed) {
    if (g.actionsLeft() < needed) return false;
    const Player& p = g.player(self);
    for (int i = 0; i < static_cast<int>(p.hand.size()); ++i) {
        const int cost = g.effectiveCost(self, i);
        if (cost >= 1 && cost <= g.actionsLeft()) return false;
    }
    return true;
}

bool opposingCreatureInLane(const Game& g, int side, int lane) {
    const LanePosition opp = g.opposingLane(side, lane);
    return g.alive(opp.side) && g.player(opp.side).lanes[us(opp.lane)].creature.has_value();
}

// ---------------------------------------------------------------- choices

// A mandatory choice with a single option needs no question: the effect just happens.
void choose(ScriptAccess& a, int chooser, const std::string& prompt, std::vector<PickOption> options, std::function<void(ScriptAccess&, int)> onPick) {
    if (options.empty()) return;
    if (options.size() == 1) {
        onPick(a, 0);
        return;
    }
    a.pick(chooser, prompt, std::move(options), std::move(onPick), false);
}

// Mandatory choice of the targets `specs` ask for (a card played at no cost: the player picks its targets when it resolves).
void collectTargets(ScriptAccess& a, int chooser, Game::TargetOrigin origin, Specs specs, std::size_t index, std::vector<Target> chosen,
                    std::function<void(ScriptAccess&, std::vector<Target>)> done) {
    if (index >= specs.size()) {
        done(a, std::move(chosen));
        return;
    }
    const std::vector<Target> legal = a.enumerate(specs[index].kind, specs[index].filter, chooser, origin);
    if (legal.empty()) return;
    std::vector<PickOption> options;
    for (const Target& t : legal) {
        const bool foe = !t.isPlayer && a.opponents(chooser, t.side);
        const Lane* l = !t.isPlayer && !t.isLandscape && !t.isBuilding ? &a.g.player(t.side).lanes[us(t.lane)] : nullptr;
        const int cardId = l && l->creature ? l->creature->id : -1;
        options.push_back(PickOption{targetLabel(a.g, chooser, t), cardId, foe ? 5 : 1});
    }
    const std::string prompt = specs[index].prompt;
    choose(a, chooser, prompt, std::move(options), [legal, chooser, origin, specs, index, chosen, done](ScriptAccess& x, int i) {
        std::vector<Target> next = chosen;
        next.push_back(legal[us(i)]);
        collectTargets(x, chooser, origin, specs, index + 1, std::move(next), done);
    });
}

// ---------------------------------------------------------------- Heroes

void addFinn(CardScripts& scripts) {
    // "Creatures you control with no damage on them have 'FLOOP >>> Deal 1 damage to target Creature.'"
    // Interpretation: the Floop ability every undamaged Creature has is used from Finn's Hero button (the engine has no second activated
    // ability per Creature): the player picks the Creature that Floops (ready, no damage on it, not blocked from using abilities) and the
    // target of the damage. Each Creature may do it, so the Hero has no once-per-turn limit (CardScript::heroRepeatable). The Creature is
    // paid for exactly like any other Floop: it becomes tired and flooped, and Floop is not available in the opening turn.
    auto candidates = [](const Game& g, int side) {
        std::vector<int> lanes;
        if (g.openingRestricted()) return lanes;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = g.player(side).lanes[us(i)];
            if (!l.creature || l.damage != 0 || l.exhausted) continue;
            if (ScriptAccess::actionBlocked(g, side, i, false)) continue;
            if (ScriptAccess::abilitiesLost(g, side, i)) continue;   // a Creature that lost all its abilities (Schoolhouse) lost the one Finn gives it too
            lanes.push_back(i);
        }
        return lanes;
    };
    CardScript s;
    s.heroRepeatable = true;
    s.heroCanUse = [candidates](const Game& g, int side) -> ActionResult {
        if (g.openingRestricted()) return {false, "Floop indisponível neste turno de abertura"};
        if (candidates(g, side).empty()) return {false, "Finn: você não tem uma criatura pronta e sem dano para fazer Floop"};
        return {true, "ok"};
    };
    s.heroSpecs = [](const Game&, int) -> Specs { return {TargetSpec{TargetKind::AnyCreature, std::nullopt, "Finn: escolha a criatura que vai receber 1 de dano"}}; };
    s.heroUse = [candidates](ScriptAccess& a, int side, const std::vector<Target>& targets) {
        if (targets.empty()) return;
        const Target hit = targets.front();
        std::vector<int> lanes = candidates(a.g, side);
        std::vector<PickOption> options;
        for (const int i : lanes) {
            // the bot wastes the weakest Creature (it is the least useful in a fight)
            options.push_back(PickOption{"Fazer Floop com " + creatureLabel(a.g, side, side, i), a.player(side).lanes[us(i)].creature->id, 100 - creatureValue(a.g, side, i)});
        }
        choose(a, side, "Finn: escolha a criatura que faz Floop (1 de dano)", std::move(options), [lanes, side, hit](ScriptAccess& x, int index) {
            const int lane = lanes[us(index)];
            Lane& l = x.lane(side, lane);
            if (!l.creature || l.damage != 0 || l.exhausted) return;
            l.exhausted = true;
            l.flooped = true;
            x.emit(GameEvent::Type::Floop, side, lane, 0);
            x.say("Finn: " + l.creature->displayName() + " faz Floop e causa 1 de dano.");
            if (validLane(hit.lane) && x.lane(hit.side, hit.lane).creature) x.damageCreature(hit.side, hit.lane, 1, side);
        });
    };
    s.botHero = [candidates](const Game& g, int self) -> std::optional<std::vector<Target>> {
        // Only to finish a Creature that has 1 point of DEF left.
        for (int side = 0; side < g.playerCount(); ++side) {
            if (!g.alive(side) || !g.opponents(self, side)) continue;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = g.player(side).lanes[us(i)];
                if (l.creature && !l.shielded && g.effectiveDefense(side, i) - l.damage <= 1 && !candidates(g, self).empty()) {
                    return std::vector<Target>{creatureTarget(side, i)};
                }
            }
        }
        return std::nullopt;
    };
    scripts.add(kFinn, std::move(s));
}

void addJake(CardScripts& scripts) {
    // "Creatures on facedown Landscapes you control have +2 ATK."
    CardScript s;
    s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
        if (!wantAtk || src.where != Where::Hero || side != src.side || !validLane(lane)) return 0;
        return g.player(side).lanes[us(lane)].faceDown ? 2 : 0;
    };
    // Jake has no ability to use: the Hero button only explains it.
    s.heroCanUse = [](const Game&, int) -> ActionResult { return {false, "Jake é passivo: as suas criaturas em terrenos virados para baixo têm +2 ATQ"}; };
    s.heroUse = [](ScriptAccess&, int, const std::vector<Target>&) {};
    scripts.add(kJake, std::move(s));
}

// ---------------------------------------------------------------- Creatures

void addAncientScholar(CardScripts& scripts) {
    // "FLOOP >>> Return a random Rainbow card from your discard pile to your hand. If you control a Building in this Lane, gain 1 action."
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        auto& discard = a.player(side).discard;
        std::vector<int> rainbow;
        for (int i = 0; i < static_cast<int>(discard.size()); ++i) {
            if (discard[us(i)].landscape == LandscapeType::Rainbow) rainbow.push_back(i);
        }
        if (rainbow.empty()) {
            a.say("Erudito Ancião: não há carta Arco-Íris no descarte de " + a.name(side) + ".");
        } else {
            const int at = rainbow[a.rng()() % rainbow.size()];
            Card card = discard[us(at)];
            discard.erase(discard.begin() + at);
            a.say("Erudito Ancião devolve " + card.displayName() + " do descarte para a mão de " + a.name(side) + ".");
            a.player(side).hand.push_back(std::move(card));
        }
        // The second sentence does not depend on the first one having found a card.
        if (a.lane(side, lane).building) {
            ++a.actionsLeft();
            a.say("Erudito Ancião: " + a.name(side) + " controla uma Construção nesta faixa e ganha 1 ação.");
        }
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        const Player& p = g.player(self);
        const bool rainbow = std::any_of(p.discard.begin(), p.discard.end(), [](const Card& c) { return c.landscape == LandscapeType::Rainbow; });
        return rainbow || p.lanes[us(lane)].building.has_value();
    };
    scripts.add(kAncientScholar, std::move(s));
}

void addArcherDan(CardScripts& scripts) {
    // "FLOOP >>> Destroy target Building in Archer Dan's Lane."
    auto buildings = [](const Game& g, int side, int lane) {
        std::vector<Spot> out;
        for (const Spot& sp : laneSpots(g, side, lane)) {
            if (g.player(sp.side).lanes[us(sp.lane)].building) out.push_back(sp);
        }
        return out;
    };
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [buildings](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (buildings(g, side, lane).empty()) return std::string("não existe Construção nesta faixa");
        return std::nullopt;
    };
    s.activate = [buildings](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const std::vector<Spot> spots = buildings(a.g, side, lane);
        std::vector<PickOption> options;
        for (const Spot& sp : spots) {
            const Card& b = *a.player(sp.side).lanes[us(sp.lane)].building;
            options.push_back(PickOption{buildingLabel(a.g, side, sp.side, sp.lane), b.id, a.opponents(side, sp.side) ? 10 : -10});
        }
        choose(a, side, "Dan Arqueiro: escolha a Construção que será destruída", std::move(options), [spots, side](ScriptAccess& x, int i) {
            const Spot sp = spots[us(i)];
            if (!x.lane(sp.side, sp.lane).building) return;
            x.say("Dan Arqueiro destrói " + x.lane(sp.side, sp.lane).building->displayName() + ".");
            x.destroyBuilding(sp.side, sp.lane);
        });
    };
    s.botWantsActivation = [buildings](const Game& g, int self, int lane, bool) {
        for (const Spot& sp : buildings(g, self, lane)) {
            if (g.opponents(self, sp.side)) return true;
        }
        return false;
    };
    scripts.add(kArcherDan, std::move(s));
}

void addBigFoot(CardScripts& scripts) {
    // "FLOOP >>> Flip target facedown Landscape you control face up."
    auto facedown = [](const Game& g, int side) {
        std::vector<int> lanes;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (g.player(side).lanes[us(i)].faceDown) lanes.push_back(i);
        }
        return lanes;
    };
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [facedown](const Game& g, int side, int, bool) -> std::optional<std::string> {
        if (facedown(g, side).empty()) return std::string("você não controla nenhum Terreno virado para baixo");
        return std::nullopt;
    };
    s.activate = [facedown](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        const std::vector<int> lanes = facedown(a.g, side);
        std::vector<PickOption> options;
        for (const int i : lanes) {
            // the bot prefers the Landscape under a Creature (it gets its type back)
            options.push_back(PickOption{landscapeLabel(a.g, side, side, i), -1, a.player(side).lanes[us(i)].creature ? 10 : 1});
        }
        choose(a, side, "Pé Grande: escolha o Terreno virado para baixo que será desvirado", std::move(options), [lanes, side](ScriptAccess& x, int i) {
            const int lane = lanes[us(i)];
            if (!x.lane(side, lane).faceDown) return;
            x.lane(side, lane).faceDown = false;
            x.say("Pé Grande vira para cima o Terreno da faixa " + std::to_string(lane + 1) + " de " + x.name(side) + ".");
        });
    };
    s.botWantsActivation = [](const Game&, int, int, bool) { return true; };   // the Landscape facing up is always worth a Floop that costs nothing
    scripts.add(kBigFoot, std::move(s));
}

void addCoolDog(CardScripts& scripts) {
    // "Your Creatures on adjacent Lanes may not be attacked."
    CardScript s;
    s.cannotBeAttacked = [](const Game&, const ScriptSource& src, int victimSide, int victimLane) {
        return src.where == Where::Creature && victimSide == src.side && std::abs(victimLane - src.lane) == 1;
    };
    scripts.add(kCoolDog, std::move(s));
}

void addCornDog(CardScripts& scripts) {
    // "Corn Dog has +1 DEF for each Cornfield Landscape you control. If you control 3 or fewer Cornfield Landscapes, Corn Dog has +1 ATK."
    CardScript s;
    s.statSelf = [](const Game& g, int side, int, bool wantAtk) {
        const int n = cornfields(g, side);
        return wantAtk ? (n <= 3 ? 1 : 0) : n;
    };
    scripts.add(kCornDog, std::move(s));
}

void addCornRonin(CardScripts& scripts) {
    // "+1 ATK for each adjacent Cornfield Landscape."
    CardScript s;
    s.statSelf = [](const Game& g, int side, int lane, bool wantAtk) {
        if (!wantAtk) return 0;
        return (cornfieldAt(g, side, lane - 1) ? 1 : 0) + (cornfieldAt(g, side, lane + 1) ? 1 : 0);
    };
    scripts.add(kCornRonin, std::move(s));
}

void addCornataur(CardScripts& scripts) {
    // "When Cornataur enters play, deal 1 damage to your opponent for each Cornfield Landscape you control."
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const int n = cornfields(a.g, side);
        if (n <= 0) return;
        a.say("Milhotauro: " + std::to_string(n) + " Terreno(s) Milharal, " + std::to_string(n) + " de dano no oponente.");
        a.damagePlayer(a.opponentOf(side, lane), n, side);
    };
    scripts.add(kCornataur, std::move(s));
}

void addDragonClaw(CardScripts& scripts) {
    // "FLOOP >>> Move one of your Creatures to an empty Lane."
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activatedSpecs = [](const Game&, const Card&) -> Specs {
        return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Garra de Dragão: escolha uma das suas criaturas"},
                TargetSpec{TargetKind::EmptyFriendlyLane, std::nullopt, "Agora escolha a faixa vazia de destino"}};
    };
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
        if (targets.size() < 2) return;
        a.say("Garra de Dragão move " + creatureName(a.g, side, targets[0].lane) + " para a faixa " + std::to_string(targets[1].lane + 1) + ".");
        a.moveCreature(side, targets[0].lane, targets[1].lane);
    };
    s.botWantsActivation = [](const Game&, int, int, bool) { return false; };   // the bot does not plan Lane changes
    scripts.add(kDragonClaw, std::move(s));
}

void addFieldReaper(CardScripts& scripts) {
    // "To play this card, you must discard a card. When Field Reaper enters play, move target Creature in this Lane to an adjacent empty Lane
    // you control."
    // Interpretation: "target Creature in this Lane" is Field Reaper or the Creature across from it (a Lane holds both slots); the Lane it is
    // moved to is one of the two Lanes next to this one on the Field Reaper's controller's row that have no Creature, so an opposing Creature
    // that is moved there changes sides (control follows the Landscape, as in Game::moveCreatureTo). The Creature and the Lane are chosen
    // together (one choice per pair). The discard is the cost: it is asked first and refused up front when the hand has no other card.
    struct Move {
        Spot from;
        int to;
    };
    auto moves = [](const Game& g, int side, int lane) {
        std::vector<Move> out;
        for (const Spot& sp : creaturesInLane(g, side, side, lane)) {
            for (const int d : {-1, 1}) {
                const int to = lane + d;
                if (validLane(to) && !g.player(side).lanes[us(to)].creature) out.push_back({sp, to});
            }
        }
        return out;
    };
    CardScript s;
    s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
        if (g.player(side).hand.size() < 2) return std::string("para jogar Ceifador do Campo é preciso descartar uma carta");
        return std::nullopt;
    };
    s.onEnter = [moves](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        PendingChoice cost;
        cost.kind = PendingChoice::Kind::Discard;
        cost.player = side;
        cost.count = 1;
        cost.prompt = "Ceifador do Campo: descarte uma carta (custo para jogá-lo)";
        a.pushChoice(cost);
        const std::vector<Move> options = moves(a.g, side, lane);
        if (options.empty()) {
            a.say("Ceifador do Campo: não há Criatura desta faixa que possa ir para uma faixa vazia ao lado.");
            return;
        }
        std::vector<PickOption> labels;
        for (const Move& m : options) {
            const bool steal = a.opponents(side, m.from.side);
            const Lane& l = a.player(m.from.side).lanes[us(m.from.lane)];
            labels.push_back(PickOption{"Mover " + creatureLabel(a.g, side, m.from.side, m.from.lane) + " para a faixa " + std::to_string(m.to + 1), l.creature->id,
                                        steal ? 20 + creatureValue(a.g, m.from.side, m.from.lane) : -1});
        }
        choose(a, side, "Ceifador do Campo: escolha a Criatura desta faixa e a faixa vazia ao lado para onde ela vai", std::move(labels),
               [options, side](ScriptAccess& x, int i) {
                   const Move m = options[us(i)];
                   if (!x.lane(m.from.side, m.from.lane).creature || x.lane(side, m.to).creature) return;   // the board changed while the discard was asked
                   x.say("Ceifador do Campo move " + creatureName(x.g, m.from.side, m.from.lane) + " para a faixa " + std::to_string(m.to + 1) + " de " + x.name(side) + ".");
                   x.moveCreatureTo(m.from.side, m.from.lane, side, m.to);
               });
    };
    scripts.add(kFieldReaper, std::move(s));
}

void addHeavenlyGazer(CardScripts& scripts) {
    // "FLOOP >>> Put a Spell from your discard pile on top of your deck."
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        const auto& discard = a.player(side).discard;
        std::vector<int> at;
        std::vector<PickOption> options;
        for (int i = 0; i < static_cast<int>(discard.size()); ++i) {
            if (discard[us(i)].type != CardType::Spell) continue;
            at.push_back(i);
            options.push_back(PickOption{discard[us(i)].displayName(), discard[us(i)].id, printedCost(discard[us(i)])});
        }
        if (at.empty()) {
            a.say("Observador Celestial: não há Magia no descarte de " + a.name(side) + ".");
            return;
        }
        std::vector<int> ids;
        for (const int i : at) ids.push_back(discard[us(i)].id);
        choose(a, side, "Observador Celestial: escolha a Magia que vai para o topo do baralho", std::move(options), [ids, side](ScriptAccess& x, int i) {
            auto& pile = x.player(side).discard;
            for (int k = static_cast<int>(pile.size()) - 1; k >= 0; --k) {
                if (pile[us(k)].id != ids[us(i)] || pile[us(k)].type != CardType::Spell) continue;
                Card card = pile[us(k)];
                pile.erase(pile.begin() + k);
                x.say("Observador Celestial coloca " + card.displayName() + " no topo do baralho de " + x.name(side) + ".");
                x.player(side).deck.push_back(std::move(card));
                return;
            }
        });
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        const Player& p = g.player(self);
        return !p.deck.empty() && std::any_of(p.discard.begin(), p.discard.end(), [](const Card& c) { return c.type == CardType::Spell && printedCost(c) >= 1; });
    };
    scripts.add(kHeavenlyGazer, std::move(s));
}

void addHuskerWorm(CardScripts& scripts) {
    // "When Husker Worm enters play, flip one of your Cornfield Landscapes face down."
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        std::vector<int> lanes;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (cornfieldAt(a.g, side, i)) lanes.push_back(i);
        }
        if (lanes.empty()) {
            a.say("Verme Debulhador: " + a.name(side) + " não tem Terreno Milharal para virar.");
            return;
        }
        std::vector<PickOption> options;
        for (const int i : lanes) {
            // the bot gives up the Landscape that supports the least: no Cornfield Creature on it
            const Lane& l = a.player(side).lanes[us(i)];
            options.push_back(PickOption{landscapeLabel(a.g, side, side, i), -1, l.creature && l.creature->landscape == LandscapeType::Cornfield ? 0 : 10});
        }
        choose(a, side, "Verme Debulhador: escolha o Terreno Milharal que será virado para baixo", std::move(options), [lanes, side](ScriptAccess& x, int i) {
            const int lane = lanes[us(i)];
            if (!cornfieldAt(x.g, side, lane)) return;
            x.lane(side, lane).faceDown = true;
            x.say("Verme Debulhador vira para baixo o Terreno Milharal da faixa " + std::to_string(lane + 1) + " de " + x.name(side) + ".");
        });
    };
    scripts.add(kHuskerWorm, std::move(s));
}

void addLegionOfEarlings(CardScripts& scripts) {
    // "When Legion of Earlings enters play, you may return target Creature in this Lane to its owner's hand."
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const std::vector<Spot> spots = creaturesInLane(a.g, side, side, lane);
        if (spots.empty()) return;
        std::vector<PickOption> options;
        for (const Spot& sp : spots) {
            const bool foe = a.opponents(side, sp.side);
            options.push_back(PickOption{creatureLabel(a.g, side, sp.side, sp.lane), a.player(sp.side).lanes[us(sp.lane)].creature->id,
                                         foe ? 10 + creatureValue(a.g, sp.side, sp.lane) : -5});
        }
        a.pick(side, "Legião de Earlings: você pode devolver uma Criatura desta faixa para a mão do dono", std::move(options), [spots](ScriptAccess& x, int i) {
            const Spot sp = spots[us(i)];
            if (!x.lane(sp.side, sp.lane).creature) return;
            x.say("Legião de Earlings devolve " + creatureName(x.g, sp.side, sp.lane) + " para a mão do dono.");
            x.returnToHand(sp.side, sp.lane);
        }, true);
    };
    scripts.add(kLegionOfEarlings, std::move(s));
}

// "Deal 1 damage to target Creature", the next one of `remaining`, never twice to the same Creature (Patchy the Pumpkin).
void patchyStep(ScriptAccess& a, int side, int remaining, int total, std::vector<Spot> done) {
    if (remaining <= 0) return;
    std::vector<Target> candidates;
    for (const Target& t : a.enumerate(TargetKind::AnyCreature, std::nullopt, side, Game::TargetOrigin::Creature)) {
        const bool already = std::any_of(done.begin(), done.end(), [&](const Spot& d) { return d.side == t.side && d.lane == t.lane; });
        if (!already) candidates.push_back(t);
    }
    if (candidates.empty()) {
        a.say("Patchy, a Abóbora: não há mais Criaturas diferentes para atingir.");
        return;
    }
    std::vector<PickOption> options;
    for (const Target& t : candidates) {
        const Lane& l = a.player(t.side).lanes[us(t.lane)];
        const int left = a.effectiveDefense(t.side, t.lane) - l.damage;
        const int score = a.opponents(side, t.side) ? 10 + (left <= 1 ? 50 : 0) + a.effectiveAttack(t.side, t.lane) : -50;
        options.push_back(PickOption{creatureLabel(a.g, side, t.side, t.lane), l.creature->id, score});
    }
    const std::string prompt = "Patchy, a Abóbora: escolha a Criatura que recebe 1 de dano (" + std::to_string(total - remaining + 1) + " de " + std::to_string(total) + ")";
    choose(a, side, prompt, std::move(options), [candidates, side, remaining, total, done](ScriptAccess& x, int i) {
        const Target t = candidates[us(i)];
        std::vector<Spot> next = done;
        next.push_back({t.side, t.lane});
        if (x.lane(t.side, t.lane).creature) x.damageCreature(t.side, t.lane, 1, side);
        x.settle();   // a Creature the first point destroys cannot be the next target
        patchyStep(x, side, remaining - 1, total, std::move(next));
    });
}

void addPatchy(CardScripts& scripts) {
    // "FLOOP >>> Deal 1 damage to target Creature. Do this once for each Cornfield Landscape you control. (May only target each Creature once.)"
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        const int n = cornfields(a.g, side);
        if (n <= 0) {
            a.say("Patchy, a Abóbora: " + a.name(side) + " não controla Terreno Milharal, nada acontece.");
            return;
        }
        patchyStep(a, side, n, n, {});
    };
    s.botWantsActivation = [](const Game& g, int self, int, bool) {
        if (cornfields(g, self) <= 0) return false;
        for (int side = 0; side < g.playerCount(); ++side) {
            if (!g.alive(side) || !g.opponents(self, side)) continue;
            for (const Lane& l : g.player(side).lanes) {
                if (l.creature && !l.shielded) return true;
            }
        }
        return false;
    };
    scripts.add(kPatchy, std::move(s));
}

void addPsionicArchitect(CardScripts& scripts) {
    // "When Psionic Architect enters play, you may ready one of your Flooped Creatures."
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
        std::vector<int> lanes;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = a.player(side).lanes[us(i)];
            if (l.creature && l.flooped) lanes.push_back(i);
        }
        if (lanes.empty()) return;
        std::vector<PickOption> options;
        for (const int i : lanes) options.push_back(PickOption{creatureLabel(a.g, side, side, i), a.player(side).lanes[us(i)].creature->id, creatureValue(a.g, side, i)});
        a.pick(side, "Arquiteto Psiônico: você pode deixar pronta uma das suas Criaturas que fizeram Floop", std::move(options), [lanes, side](ScriptAccess& x, int i) {
            Lane& l = x.lane(side, lanes[us(i)]);
            if (!l.creature || !l.flooped) return;
            l.exhausted = false;
            l.flooped = false;
            x.say("Arquiteto Psiônico deixa " + l.creature->displayName() + " pronta.");
        }, true);
    };
    scripts.add(kPsionicArchitect, std::move(s));
}

void addPunkCat(CardScripts& scripts) {
    // "Each Creature that changed Lanes this turn has +2 ATK." (every Creature, of either player, itself included)
    CardScript s;
    s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
        if (!wantAtk || src.where != Where::Creature) return 0;
        return movedThisTurn(g, side, lane) ? 2 : 0;
    };
    scripts.add(kPunkCat, std::move(s));
}

void addThePig(CardScripts& scripts) {
    // "FLOOP >>> Flip target Cornfield Landscape in this Lane face down." The Landscape of either player in this Lane.
    auto cornfieldsHere = [](const Game& g, int side, int lane) {
        std::vector<Spot> out;
        for (const Spot& sp : laneSpots(g, side, lane)) {
            if (cornfieldAt(g, sp.side, sp.lane)) out.push_back(sp);
        }
        return out;
    };
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [cornfieldsHere](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (cornfieldsHere(g, side, lane).empty()) return std::string("não há Terreno Milharal desvirado nesta faixa");
        return std::nullopt;
    };
    s.activate = [cornfieldsHere](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const std::vector<Spot> spots = cornfieldsHere(a.g, side, lane);
        std::vector<PickOption> options;
        for (const Spot& sp : spots) options.push_back(PickOption{landscapeLabel(a.g, side, sp.side, sp.lane), -1, a.opponents(side, sp.side) ? 10 : -10});
        choose(a, side, "O Porco: escolha o Terreno Milharal desta faixa que será virado para baixo", std::move(options), [spots](ScriptAccess& x, int i) {
            const Spot sp = spots[us(i)];
            if (!cornfieldAt(x.g, sp.side, sp.lane)) return;
            x.lane(sp.side, sp.lane).faceDown = true;
            x.say("O Porco vira para baixo o Terreno Milharal da faixa " + std::to_string(sp.lane + 1) + " de " + x.name(sp.side) + ".");
        });
    };
    s.botWantsActivation = [cornfieldsHere](const Game& g, int self, int lane, bool) {
        for (const Spot& sp : cornfieldsHere(g, self, lane)) {
            if (g.opponents(self, sp.side)) return true;
        }
        return false;
    };
    scripts.add(kThePig, std::move(s));
}

void addTravelinFarmer(CardScripts& scripts) {
    // "When Travelin' Farmer leaves play, deal 1 damage to your opponent for each card in their hand."
    CardScript s;
    s.onLeave = [](ScriptAccess& a, int side, int lane, const Card&) {
        const int foe = a.opponentOf(side, lane);
        const int n = static_cast<int>(a.player(foe).hand.size());
        if (n <= 0) return;
        a.say("Fazendeiro Viajante: " + a.name(foe) + " tem " + std::to_string(n) + " carta(s) na mão e recebe " + std::to_string(n) + " de dano.");
        a.damagePlayer(foe, n, side);
    };
    scripts.add(kTravelinFarmer, std::move(s));
}

void addUniKnight(CardScripts& scripts) {
    // "Pay 1 action >>> Target Creature in this Lane has -10 ATK this turn."
    CardScript s;
    s.activation = ScriptActivation{false, 0, 0, 1};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const std::vector<Spot> spots = creaturesInLane(a.g, side, side, lane);
        std::vector<PickOption> options;
        for (const Spot& sp : spots) {
            options.push_back(PickOption{creatureLabel(a.g, side, sp.side, sp.lane), a.player(sp.side).lanes[us(sp.lane)].creature->id,
                                         a.opponents(side, sp.side) ? 10 + a.effectiveAttack(sp.side, sp.lane) : -10});
        }
        choose(a, side, "Uni-Cavaleiro: escolha a Criatura desta faixa que recebe -10 ATQ", std::move(options), [spots, side](ScriptAccess& x, int i) {
            const Spot sp = spots[us(i)];
            if (!x.lane(sp.side, sp.lane).creature) return;
            x.say("Uni-Cavaleiro: " + creatureName(x.g, sp.side, sp.lane) + " tem -10 ATQ neste turno.");
            x.buffThisTurn(sp.side, sp.lane, -10);
        });
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        // worth an Action only against a Creature across from it that would hurt, and only when no card in hand needs the Action
        const LanePosition opp = g.opposingLane(self, lane);
        if (!g.alive(opp.side) || !g.player(opp.side).lanes[us(opp.lane)].creature || g.player(opp.side).lanes[us(opp.lane)].shielded) return false;
        return g.effectiveAttack(opp.side, opp.lane) >= 2 && spareActions(g, self, 1);
    };
    scripts.add(kUniKnight, std::move(s));
}

void addWoadicMarauder(CardScripts& scripts) {
    // "When Woadic Marauder changes Lanes during a turn, draw a card."
    CardScript s;
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != Where::Creature || e.kind != Kind::LaneChanged || e.card != src.card) return;
        a.say("Saqueador Woadic mudou de faixa: " + a.name(src.side) + " compra uma carta.");
        a.drawCards(src.side, 1);
    };
    scripts.add(kWoadicMarauder, std::move(s));
}

// ---------------------------------------------------------------- Spells

void addCrossPollination(CardScripts& scripts) {
    // "Each of your Cornfield Creatures has +1 ATK this turn for each different Landscape type you control."
    CardScript s;
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        const int n = differentTypes(a.g, actor);
        a.say("Polinização Cruzada: " + a.name(actor) + " controla " + std::to_string(n) + " tipo(s) diferente(s) de Terreno.");
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (isCornfieldCreature(a.g, actor, i)) a.buffThisTurn(actor, i, n);
        }
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (g.openingRestricted()) return std::nullopt;
        int ready = 0;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (!g.player(self).lanes[us(i)].exhausted && isCornfieldCreature(g, self, i)) ++ready;
        }
        if (ready >= 1 && ready * differentTypes(g, self) >= 4) return std::vector<Target>{};
        return std::nullopt;
    };
    scripts.add(kCrossPollination, std::move(s));
}

// "You may move one of your Buildings to any of your Lanes without one." (the second half of Reclaim Landscape)
void reclaimMoveBuilding(ScriptAccess& a, int actor) {
    struct Move {
        int from;
        int to;
    };
    std::vector<Move> moves;
    for (int i = 0; i < config::kLaneCount; ++i) {
        if (!a.player(actor).lanes[us(i)].building) continue;
        for (int j = 0; j < config::kLaneCount; ++j) {
            if (j != i && !a.player(actor).lanes[us(j)].building) moves.push_back({i, j});
        }
    }
    if (moves.empty()) return;
    std::vector<PickOption> options;
    for (const Move& m : moves) {
        // the bot moves a Building next to a Creature of its own that has none, from a Lane without a Creature
        const bool useful = a.player(actor).lanes[us(m.to)].creature && !a.player(actor).lanes[us(m.from)].creature;
        options.push_back(PickOption{"Mover " + a.player(actor).lanes[us(m.from)].building->displayName() + " da faixa " + std::to_string(m.from + 1) + " para a faixa " +
                                         std::to_string(m.to + 1),
                                     a.player(actor).lanes[us(m.from)].building->id, useful ? 5 : -1});
    }
    a.pick(actor, "Recuperar Terreno: você pode mover uma das suas Construções para uma faixa sem Construção", std::move(options), [moves, actor](ScriptAccess& x, int i) {
        const Move m = moves[us(i)];
        Lane& from = x.lane(actor, m.from);
        Lane& to = x.lane(actor, m.to);
        if (!from.building || to.building) return;
        x.say("Recuperar Terreno move " + from.building->displayName() + " para a faixa " + std::to_string(m.to + 1) + ".");
        to.building = std::move(from.building);
        from.building.reset();
        to.buildingFlooped = from.buildingFlooped;
        to.buildingOnceThisTurn = from.buildingOnceThisTurn;
        to.buildingActivations = from.buildingActivations;
        from.buildingFlooped = false;
        from.buildingOnceThisTurn = false;
        from.buildingActivations = 0;
        x.settle();   // a Building that waited under the one that left takes its place
    }, true);
}

void addReclaimLandscape(CardScripts& scripts) {
    // "You may flip one of your Landscapes face up, and you may move one of your Buildings to any of your Lanes without one."
    // The two "may" are independent: the player is asked about the Landscape first, then about the Building.
    CardScript s;
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        std::vector<int> down;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (a.player(actor).lanes[us(i)].faceDown) down.push_back(i);
        }
        if (down.empty()) {
            reclaimMoveBuilding(a, actor);
            return;
        }
        std::vector<PickOption> options;
        for (const int i : down) options.push_back(PickOption{landscapeLabel(a.g, actor, actor, i), -1, a.player(actor).lanes[us(i)].creature ? 10 : 1});
        a.pick(actor, "Recuperar Terreno: você pode virar para cima um dos seus Terrenos", std::move(options), [down, actor](ScriptAccess& x, int i) {
            const int lane = down[us(i)];
            if (x.lane(actor, lane).faceDown) {
                x.lane(actor, lane).faceDown = false;
                x.say("Recuperar Terreno vira para cima o Terreno da faixa " + std::to_string(lane + 1) + " de " + x.name(actor) + ".");
            }
            reclaimMoveBuilding(x, actor);
        }, true, [actor](ScriptAccess& x) { reclaimMoveBuilding(x, actor); });
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        const Player& p = g.player(self);
        if (std::any_of(p.lanes.begin(), p.lanes.end(), [](const Lane& l) { return l.faceDown; })) return std::vector<Target>{};
        return std::nullopt;
    };
    scripts.add(kReclaimLandscape, std::move(s));
}

void addTeleport(CardScripts& scripts) {
    // "Move one of your Creatures to one of your empty Landscapes."
    CardScript s;
    s.specs = [](const Game&, const Card&) -> Specs {
        return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Teletransporte: escolha uma das suas criaturas"},
                TargetSpec{TargetKind::EmptyFriendlyLane, std::nullopt, "Agora escolha um dos seus terrenos vazios"}};
    };
    s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
        if (targets.size() < 2) return;
        a.say("Teletransporte move " + creatureName(a.g, actor, targets[0].lane) + " para a faixa " + std::to_string(targets[1].lane + 1) + ".");
        a.moveCreature(actor, targets[0].lane, targets[1].lane);
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        // a ready Creature that is blocked moves in front of an empty Lane to hit the player directly
        if (g.openingRestricted()) return std::nullopt;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = g.player(self).lanes[us(i)];
            if (!l.creature || l.exhausted || !opposingCreatureInLane(g, self, i)) continue;
            for (int j = 0; j < config::kLaneCount; ++j) {
                if (g.player(self).lanes[us(j)].creature || opposingCreatureInLane(g, self, j)) continue;
                return std::vector<Target>{creatureTarget(self, i), landscapeTarget(self, j)};
            }
        }
        return std::nullopt;
    };
    scripts.add(kTeleport, std::move(s));
}

// Woad Blood keeps its state in the game tags: "_woadBloodTurn" = the turn it was last played in, "_woadBloodCasts" = how many were played that turn;
// every Creature that has changed Lanes this turn carries "_wbTurn" / "_wbCount" = how many of them it already got its +2 ATK from.
void woadBloodSync(ScriptAccess& a, int side, int lane) {
    if (!a.alive(side) || !validLane(lane) || !movedThisTurn(a.g, side, lane)) return;
    auto& game = a.gameTags();
    const auto turn = game.find("_woadBloodTurn");
    if (turn == game.end() || turn->second != a.turn()) return;
    Lane& l = a.lane(side, lane);
    const int applied = l.tags["_wbTurn"] == a.turn() ? l.tags["_wbCount"] : 0;
    const int casts = game["_woadBloodCasts"];
    if (applied >= casts) return;
    l.tags["_wbTurn"] = a.turn();
    l.tags["_wbCount"] = casts;
    a.buffThisTurn(side, lane, 2 * (casts - applied));
}

void addWoadBlood(CardScripts& scripts) {
    // "Each Creature that changed Lanes this turn has +2 ATK."
    // Interpretation: the sentence is read like Punk Cat's, for the rest of the turn it is played in: every Creature (of either player) that has changed
    // Lanes this turn, before or after the Spell, has +2 ATK until end of turn (once for each Woad Blood played this turn). The Spell is not in play, so it
    // is `lingering`: its `onEvent` hears every Lane change of that turn.
    CardScript s;
    s.lingering = true;
    s.spell = [](ScriptAccess& a, const Card&, int, const std::vector<Target>&) {
        auto& game = a.gameTags();
        if (game["_woadBloodTurn"] != a.turn()) {
            game["_woadBloodTurn"] = a.turn();
            game["_woadBloodCasts"] = 0;
        }
        ++game["_woadBloodCasts"];
        for (int side = 0; side < a.playerCount(); ++side) {
            for (int i = 0; i < config::kLaneCount; ++i) woadBloodSync(a, side, i);
        }
    };
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.card != nullptr || e.kind != Kind::LaneChanged) return;   // only the Spell's lasting effect (it is not in play)
        woadBloodSync(a, e.other >= 0 ? e.other : e.side, e.otherLane);   // the Creature now stands in the Lane it moved to
    };
    s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
        if (g.openingRestricted()) return std::nullopt;
        int mine = 0, theirs = 0;
        for (int side = 0; side < g.playerCount(); ++side) {
            if (!g.alive(side)) continue;
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (!movedThisTurn(g, side, i)) continue;
                if (!g.opponents(self, side)) mine += g.player(side).lanes[us(i)].exhausted ? 0 : 1;
                else theirs += 1;
            }
        }
        if (mine >= 1 && mine > theirs) return std::vector<Target>{};
        return std::nullopt;
    };
    scripts.add(kWoadBlood, std::move(s));
}

// ---------------------------------------------------------------- Buildings

// Plays a card stolen from the opponent's hand at no cost: the player picks the Lane and the targets it asks for. The stolen card waits in the
// thief's hand while those choices are made (it is never "nowhere") and stays there when it cannot be played (no Lane, no legal target).
void playStolenCard(ScriptAccess& a, int side, Card card) {
    a.player(side).hand.push_back(card);
    const bool needsLane = card.type == CardType::Creature || card.type == CardType::Building;
    const std::vector<int> lanes = needsLane ? a.freePlayLanes(side, card) : std::vector<int>{};
    if ((needsLane && lanes.empty()) || !a.freePlayHasTargets(side, card)) {
        a.say("Silo da Verdade: " + card.displayName() + " não pode ser jogada e fica na mão de " + a.name(side) + ".");
        return;
    }
    const Specs specs = a.specsFor(card);
    const Game::TargetOrigin origin = card.type == CardType::Spell ? Game::TargetOrigin::Spell : card.type == CardType::Creature ? Game::TargetOrigin::Creature : Game::TargetOrigin::Building;
    auto finish = [side, card, needsLane, specs, origin](ScriptAccess& x, int lane) {
        collectTargets(x, side, origin, specs, 0, {}, [side, card, needsLane, lane](ScriptAccess& y, std::vector<Target> targets) {
            auto& hand = y.player(side).hand;
            int at = -1;
            for (int k = static_cast<int>(hand.size()) - 1; k >= 0 && at < 0; --k) {
                if (hand[us(k)].id == card.id && hand[us(k)].owner == card.owner) at = k;
            }
            if (at < 0) return;   // it left the hand while the choices were made
            Card played = hand[us(at)];
            hand.erase(hand.begin() + at);
            y.say("Silo da Verdade: " + y.name(side) + " joga " + played.displayName() + " sem custo.");
            y.putIntoPlay(side, std::move(played), needsLane ? lane : 0, targets, false);
        });
    };
    if (!needsLane) {
        finish(a, 0);
        return;
    }
    std::vector<PickOption> options;
    for (const int i : lanes) {
        const Lane& l = a.player(side).lanes[us(i)];
        const bool free = card.type == CardType::Creature ? !l.creature.has_value() : !l.building.has_value();
        options.push_back(PickOption{"Faixa " + std::to_string(i + 1) + " (" + ptName(a.player(side).landscapes[us(i)]) + ")" +
                                         (card.type == CardType::Creature && l.creature ? ": substitui " + l.creature->displayName() : std::string()) +
                                         (card.type == CardType::Building && l.building ? ": substitui " + l.building->displayName() : std::string()),
                                     -1, free ? 20 : 0});
    }
    choose(a, side, "Silo da Verdade: escolha a faixa onde jogar " + card.displayName(), std::move(options), [lanes, finish](ScriptAccess& x, int i) { finish(x, lanes[us(i)]); });
}

// A Creature card with a Floop ability (a hand-written one, or a compiled one).
bool hasFloopAbility(const Card& c) {
    if (c.type != CardType::Creature) return false;
    if (const auto sa = scriptedActivation(c.id); sa && sa->floop) return true;
    return c.program && c.program->activated && c.program->activated->floop;
}

void addSchoolhouse(CardScripts& scripts) {
    // "FLOOP >>> Your Creature in this Lane loses all abilities and gains the Floop ability of a random Creature (with a Floop ability) in your discard pile
    // until end of turn."
    // How it is kept: Lane::tags["_lost"] = the turn number (the engine treats the Creature as having no abilities for that turn: static bonuses, reactions,
    // activated ability, enter / leave effects), Lane::tags["_donor"] = the id of the Creature it borrowed the Floop ability from and Card::borrowedProgram
    // its compiled form; Game::abilityCardOf makes the activation rules use the donor. The donor stays in the discard pile. Interpretation: with no
    // Creature with a Floop ability in the discard pile the Creature still loses its abilities and gains none. The Creature itself is not tired by the
    // Building's Floop, so it can use the borrowed ability right away (if it is ready).
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (!g.player(side).lanes[us(lane)].creature) return std::string("você não controla uma Criatura nesta faixa");
        return std::nullopt;
    };
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        Lane& l = a.lane(side, lane);
        if (!l.creature) return;
        const auto& discard = a.player(side).discard;
        std::vector<int> donors;
        for (int i = 0; i < static_cast<int>(discard.size()); ++i) {
            if (hasFloopAbility(discard[us(i)])) donors.push_back(i);
        }
        l.tags["_lost"] = a.turn();
        l.tags.erase("_donor");
        l.creature->borrowedProgram.reset();
        if (donors.empty()) {
            a.say("Escola: " + l.creature->displayName() + " perde todas as habilidades e não há Criatura com Floop no descarte de " + a.name(side) + ".");
            return;
        }
        const Card& donor = discard[us(donors[a.rng()() % donors.size()])];
        l.tags["_donor"] = donor.id;
        l.creature->borrowedProgram = donor.program;
        a.say("Escola: " + l.creature->displayName() + " perde todas as habilidades e ganha a habilidade de Floop de " + donor.displayName() + " até o fim do turno.");
    };
    s.botWantsActivation = [](const Game&, int, int, bool) { return false; };   // the bot does not plan a borrowed ability
    scripts.add(kSchoolhouse, std::move(s));
}

void addSiloOfTruth(CardScripts& scripts) {
    // "Pay 2 actions >>> Steal a random card from your opponent's hand and play it at no cost."
    // Interpretation: "no cost" ignores the Action cost and the Landscape requirement (as every other free play of the engine); the stolen card
    // keeps its owner, so it goes to the owner's discard pile when it leaves play. With an empty opposing hand nothing happens (the Actions are paid).
    CardScript s;
    s.activation = ScriptActivation{false, 0, 0, 2};
    s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const int foe = a.opponentOf(side, lane);
        auto& hand = a.player(foe).hand;
        if (hand.empty()) {
            a.say("Silo da Verdade: a mão de " + a.name(foe) + " está vazia.");
            return;
        }
        const int at = static_cast<int>(a.rng()() % hand.size());
        Card card = hand[us(at)];
        hand.erase(hand.begin() + at);
        a.say("Silo da Verdade: " + a.name(side) + " rouba " + card.displayName() + " da mão de " + a.name(foe) + ".");
        playStolenCard(a, side, std::move(card));
    };
    s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
        return !g.player(g.opposingLane(self, lane).side).hand.empty() && spareActions(g, self, 2);
    };
    scripts.add(kSiloOfTruth, std::move(s));
}

void addWoadMobileHome(CardScripts& scripts) {
    // "FLOOP >>> Move a Creature in an adjacent Lane to this Lane (if empty)."
    // Interpretation: "a Creature" is a Creature of either player; it moves along its own player's row, into this Lane, if that player has
    // no Creature there.
    struct Move {
        int side;
        int from;
    };
    auto moves = [](const Game& g, int side, int lane) {
        std::vector<Move> out;
        for (const Spot& sp : laneSpots(g, side, lane)) {   // the two players this Lane belongs to
            if (g.player(sp.side).lanes[us(lane)].creature) continue;
            for (const int d : {-1, 1}) {
                const int from = lane + d;
                if (validLane(from) && g.player(sp.side).lanes[us(from)].creature) out.push_back({sp.side, from});
            }
        }
        return out;
    };
    CardScript s;
    s.activation = ScriptActivation{true, 0, 0, 0};
    s.activationCheck = [moves](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
        if (moves(g, side, lane).empty()) return std::string("não há Criatura numa faixa ao lado que possa vir para esta faixa vazia");
        return std::nullopt;
    };
    s.activate = [moves](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const std::vector<Move> options = moves(a.g, side, lane);
        std::vector<PickOption> labels;
        for (const Move& m : options) {
            const Lane& l = a.player(m.side).lanes[us(m.from)];
            // the bot brings its own Creature in front of an empty Lane (a direct attack), or the foe's out of its way
            int score = a.opponents(side, m.side) ? -5 : 1;
            if (!a.opponents(side, m.side) && !opposingCreatureInLane(a.g, m.side, lane) && !l.exhausted) score = 20;
            labels.push_back(PickOption{"Trazer " + creatureLabel(a.g, side, m.side, m.from) + " para a faixa " + std::to_string(lane + 1), l.creature->id, score});
        }
        choose(a, side, "Casa Móvel Woad: escolha a Criatura de uma faixa ao lado que vem para esta faixa", std::move(labels), [options, lane](ScriptAccess& x, int i) {
            const Move m = options[us(i)];
            if (!x.lane(m.side, m.from).creature || x.lane(m.side, lane).creature) return;
            x.moveCreature(m.side, m.from, lane);
        });
    };
    s.botWantsActivation = [moves](const Game& g, int self, int lane, bool) {
        // only to bring one of its own ready Creatures in front of an Empty Lane
        if (g.openingRestricted()) return false;
        for (const Move& m : moves(g, self, lane)) {
            if (!g.opponents(self, m.side) && !opposingCreatureInLane(g, m.side, lane) && !g.player(m.side).lanes[us(m.from)].exhausted) return true;
        }
        return false;
    };
    scripts.add(kWoadMobileHome, std::move(s));
}

} // namespace

void registerFinnJake(CardScripts& scripts) {
    addFinn(scripts);
    addJake(scripts);
    addAncientScholar(scripts);
    addArcherDan(scripts);
    addBigFoot(scripts);
    addCoolDog(scripts);
    addCornDog(scripts);
    addCornRonin(scripts);
    addCornataur(scripts);
    addDragonClaw(scripts);
    addFieldReaper(scripts);
    addHeavenlyGazer(scripts);
    addHuskerWorm(scripts);
    addLegionOfEarlings(scripts);
    addPatchy(scripts);
    addPsionicArchitect(scripts);
    addPunkCat(scripts);
    addThePig(scripts);
    addTravelinFarmer(scripts);
    addUniKnight(scripts);
    addWoadicMarauder(scripts);
    addCrossPollination(scripts);
    addReclaimLandscape(scripts);
    addTeleport(scripts);
    addWoadBlood(scripts);
    addSiloOfTruth(scripts);
    addWoadMobileHome(scripts);
    addSchoolhouse(scripts);
}

} // namespace cw
