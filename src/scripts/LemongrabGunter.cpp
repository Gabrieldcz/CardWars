// Card scripts of the group LemongrabGunter (Collector's Pack "Lemongrab vs. Gunter"): the two Heroes and 43 cards. See CardScripts.hpp for the hooks
// and src/scripts/Groups.hpp for the group list.
//
// Mechanics used here that the engine got for this group (all additive, see the "Shared files" rules of src/scripts/README.md):
//   - Lane::faceDown is the "facedown Landscape" state (it has no Landscape type); "until the start of your next turn" is kept in
//     Lane::landscapeTags["faceDownUntil"] = seat + 1 (and ["typeUntil"] / ["typeOriginal"] for a temporary Landscape type); Game::beginTurn ends it.
//   - ScriptAccess::leavingTags(): the tags a Creature had when it left play, so "When X leaves play, flip it face up" remembers WHICH Landscape
//     it flipped ("_virou" = side * kLaneCount + lane + 1), even when X changed Lane meanwhile.
//   - ScriptAccess::moveCreatureTo: "move it to any empty Landscape" may be an opponent's Landscape; control follows the Landscape.
//   - Lane::under: cards underneath a Creature (Carmel Camel); Lane::landscapeTags["_entrou"] / tags_["_entrou"]: Creatures that entered play this turn.
//   - CardScript hooks selfCostReduction (Ska-pion), canPlayOnFrozen (Frosted Deanimator), cannotBeReplaced (Parrotroopers), doesNotReady
//     (Fatigued Librarian, Weakened Warrior) and a Hero's `aura` (Gunter).
//
// Readings of the printed texts (also listed in the final report of the group):
//   - "empty Landscape" = a Landscape with no Creature on it (a Building does not fill it); "any empty Landscape" (Parrotroopers) includes the opponents'.
//   - "target Landscape" / "a Landscape in this Lane" (Rock Out!, Sinkhole, Icy Intruder, Mantle Masher, Rock 'n Roller): the engine has no Landscape TargetKind
//     for them, so the player chooses with a Pick when the effect resolves (own and opposing Landscapes, only the legal ones; a single candidate is applied at once).
//   - Free Fall prints no duration: its +1 ATK lasts this turn, like the other "+N ATK" Spells. "Gain actions equal to its cost" = the printed cost.
//   - Silo of Freedom: the types to choose from are the seven Landscape types (not Rainbow, not "face down").
//   - Activations that would do nothing are refused (activationCheck): Sinkhole with both Landscapes already face down, Icy Intruder with every Landscape
//     frozen, Weary Trading Post with no exhausted Creature or an occupied Landscape, Lunchpad when no Creature entered onto its Landscape this turn.
//   - Lemongrab and Gunter are passive: `heroCanUse` says so (the Hero button is never usable).
#include <algorithm>
#include <cstdlib>
#include <functional>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

// ---------------------------------------------------------------- ids
constexpr int kLemongrab = 210, kGunter = 211;
constexpr int kMantleMasher = 216, kRockNRoller = 217, kQuakeMaker = 218, kEarthMover = 219, kCarmelCamel = 220, kSkaPion = 221;
constexpr int kSandmagus = 222, kGrandMummy = 223, kStaticParrot = 224, kJinxedParrot = 225;
constexpr int kSnowBaller = 227, kFrostedSnowwoman = 228, kTheCooler = 229, kGlacierRacer = 230, kFrostedDeanimator = 231, kIcyInfiltrator = 232;
constexpr int kIcyCommando = 233, kIcyIntruder = 234, kIndustrialAssassin = 235, kTiredWombat = 236, kFatiguedLibrarian = 237;
constexpr int kWoadicRingLeader = 238, kWeakenedWarrior = 239, kDrainedCleric = 240, kDragoonParrot = 241, kHuskyParrot = 242, kTNTimmy = 243;
constexpr int kRockOut = 244, kAmaizingAvalanche = 245, kQuickPickMeUp = 248, kSnowblower = 249, kSnowvalanche = 250, kTappedOut = 253;
constexpr int kMagenapping = 254, kFreeFall = 255, kCuteOverload = 256;
constexpr int kSinkhole = 257, kSiloOfFreedom = 258, kFloatingIcePalace = 260, kSnowTrainingCamp = 261, kFancySpa = 262, kWearyTradingPost = 263, kLunchpad = 264;

std::size_t us(int i) { return static_cast<std::size_t>(i); }

int ownerOf(const Card& c, int fallback) { return c.owner >= 0 ? c.owner : fallback; }

struct Spot {   // a Landscape (a Lane of a player)
    int side = 0;
    int lane = 0;
};

int codeOf(int side, int lane) { return side * config::kLaneCount + lane + 1; }   // stored in tags; 0 = nothing

// ---------------------------------------------------------------- queries on the board (const)

int faceDownLandscapes(const Game& g) {
    int n = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (const Lane& l : g.player(s).lanes) n += l.faceDown ? 1 : 0;
    }
    return n;
}

int frozenLandscapes(const Game& g) {
    int n = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (const Lane& l : g.player(s).lanes) n += l.frozen ? 1 : 0;
    }
    return n;
}

int creaturesOf(const Game& g, int side) {
    int n = 0;
    for (const Lane& l : g.player(side).lanes) n += l.creature ? 1 : 0;
    return n;
}

bool landscapeFrozenAt(const Game& g, int side, int lane) { return g.alive(side) && g.player(side).lanes[us(lane)].frozen; }

// Creatures that entered play this turn (counter kept by Game::putIntoPlay in a tag map together with the turn it belongs to).
int enteredThisTurn(const std::map<std::string, int>& tags, int turn) {
    const auto t = tags.find("_entrouT");
    const auto c = tags.find("_entrou");
    return t != tags.end() && c != tags.end() && t->second == turn ? c->second : 0;
}

std::string landscapeName(const Game& g, int viewer, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    std::string s = side == viewer ? "Seu terreno" : "Terreno de " + g.player(side).name;
    s += " da faixa " + std::to_string(lane + 1) + " (" + (l.faceDown ? std::string("virado") : std::string(ptName(g.player(side).landscapes[us(lane)])));
    if (l.frozen) s += ", congelado";
    return s + ")";
}

std::vector<Spot> spotsWhere(const Game& g, const std::function<bool(int, int, const Lane&)>& wanted) {
    std::vector<Spot> out;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (!g.alive(s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            if (wanted(s, i, g.player(s).lanes[us(i)])) out.push_back({s, i});
        }
    }
    return out;
}

// The two Landscapes of a Lane: the player's own and the one facing it.
std::vector<Spot> landscapesOfLane(const Game& g, int side, int lane, const std::function<bool(const Lane&)>& wanted) {
    std::vector<Spot> out;
    if (wanted(g.player(side).lanes[us(lane)])) out.push_back({side, lane});
    const LanePosition o = g.opposingLane(side, lane);
    if (g.alive(o.side) && !(o.side == side && o.lane == lane) && wanted(g.player(o.side).lanes[us(o.lane)])) out.push_back({o.side, o.lane});
    return out;
}

// Empty Landscapes (no Creature): the player's own ones, or the ones of his opponents.
std::vector<Spot> emptyLanes(const Game& g, int side, bool ofOpponents) {
    return spotsWhere(g, [&](int s, int, const Lane& l) { return !l.creature && (ofOpponents ? g.opponents(side, s) : s == side); });
}

// ---------------------------------------------------------------- effects

void flipDown(ScriptAccess& a, int side, int lane) {
    Lane& l = a.lane(side, lane);
    if (l.faceDown) return;
    l.faceDown = true;
    a.say("O terreno da faixa " + std::to_string(lane + 1) + " de " + a.name(side) + " foi virado para baixo (não conta mais como nenhum tipo).");
}

void flipUp(ScriptAccess& a, int side, int lane) {
    Lane& l = a.lane(side, lane);
    if (!l.faceDown) return;
    l.faceDown = false;
    l.landscapeTags.erase("faceDownUntil");
    a.say("O terreno da faixa " + std::to_string(lane + 1) + " de " + a.name(side) + " foi virado para cima.");
}

// Asks `chooser` to pick one of the Landscapes in `spots`; with a single candidate there is no decision and it is applied at once.
void pickLandscape(ScriptAccess& a, int chooser, const std::string& prompt, std::vector<Spot> spots, const std::function<int(const Game&, const Spot&)>& score,
                   std::function<void(ScriptAccess&, const Spot&)> apply) {
    if (spots.empty()) return;
    if (spots.size() == 1) {
        apply(a, spots.front());
        return;
    }
    std::vector<PickOption> options;
    for (const Spot& s : spots) options.push_back(PickOption{landscapeName(a.g, chooser, s.side, s.lane), -1, score(a.g, s)});
    a.pick(chooser, prompt, std::move(options), [spots, apply](ScriptAccess& x, int index) {
        if (index >= 0 && index < static_cast<int>(spots.size())) apply(x, spots[us(index)]);
    });
}

// "Flip a Landscape ... face down" kept in the Creature (so that "when it leaves play, flip it face up" finds it, wherever the Creature went).
void rememberFlip(ScriptAccess& a, int creatureSide, int creatureLane, const Spot& landscape) {
    a.lane(creatureSide, creatureLane).tags["_virou"] = codeOf(landscape.side, landscape.lane);
}

void flipBackWhenLeaving(ScriptAccess& a) {
    const auto it = a.leavingTags().find("_virou");
    if (it == a.leavingTags().end() || it->second <= 0) return;
    const int code = it->second - 1;
    flipUp(a, code / config::kLaneCount, code % config::kLaneCount);
}

// ---------------------------------------------------------------- Mantle Masher / Rock 'n Roller

CardScript flipOnEnterScript(int id, const std::string& cardName) {
    CardScript s;
    s.onEnter = [id, cardName](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        const auto spots = landscapesOfLane(a.g, side, lane, [](const Lane& l) { return !l.faceDown; });
        if (spots.empty()) {
            a.say(cardName + ": nenhum terreno desta faixa pode ser virado para baixo.");
            return;
        }
        pickLandscape(
            a, side, cardName + ": escolha o Terreno desta Faixa que será virado para baixo", spots,
            [side](const Game&, const Spot& s) { return s.side == side ? 1 : 10; },
            [id, side, lane, cardName](ScriptAccess& x, const Spot& s) {
                const Lane& here = x.lane(side, lane);
                if (!here.creature || here.creature->id != id || x.lane(s.side, s.lane).faceDown) return;   // it already left, or the Landscape changed
                flipDown(x, s.side, s.lane);
                rememberFlip(x, side, lane, s);
            });
    };
    s.onLeave = [](ScriptAccess& a, int, int, const Card&) { flipBackWhenLeaving(a); };
    return s;
}

// ---------------------------------------------------------------- Parrotroopers

// "When X enters play, move it to any empty Landscape": every Lane without a Creature, an opponent's too (control follows the Landscape).
void parrotMove(ScriptAccess& a, int side, int lane, int id, const std::string& cardName, bool flipThere, bool adjacentMatters) {
    const auto spots = spotsWhere(a.g, [&](int, int, const Lane& l) { return !l.creature; });
    if (spots.empty()) {
        a.say(cardName + ": não há Terreno vazio para onde se mover.");
        return;
    }
    pickLandscape(
        a, side, cardName + ": escolha o Terreno vazio para onde ele se move", spots,
        [side, adjacentMatters](const Game& g, const Spot& s) {
            int score = s.side == side ? 1 : 10;
            if (adjacentMatters && s.side != side) {
                for (const int d : {-1, 1}) {
                    const int n = s.lane + d;
                    if (n >= 0 && n < config::kLaneCount && g.player(s.side).lanes[us(n)].creature) score += 2;
                }
            }
            return score;
        },
        [side, lane, id, flipThere](ScriptAccess& x, const Spot& s) {
            const Lane& here = x.lane(side, lane);
            if (!here.creature || here.creature->id != id || x.lane(s.side, s.lane).creature) return;   // changed meanwhile
            x.moveCreatureTo(side, lane, s.side, s.lane);
            if (flipThere && x.lane(s.side, s.lane).creature && x.lane(s.side, s.lane).creature->id == id) {
                flipDown(x, s.side, s.lane);
                rememberFlip(x, s.side, s.lane, s);
            }
        });
}

CardScript parrotScript(int id, const std::string& cardName, bool flipThere, bool adjacentMatters) {
    CardScript s;
    s.onEnter = [id, cardName, flipThere, adjacentMatters](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        parrotMove(a, side, lane, id, cardName, flipThere, adjacentMatters);
    };
    s.cannotBeReplaced = [](const Game&, int, int) { return true; };   // "It cannot be replaced."
    if (flipThere) s.onLeave = [](ScriptAccess& a, int, int, const Card&) { flipBackWhenLeaving(a); };
    return s;
}

// ---------------------------------------------------------------- creatures that move at the start of their controller's turn

enum class Stuck { MoveToOpponent, Destroy, Discard };

void moverStep(ScriptAccess& a, int side, int lane, int id, const std::string& cardName, Stuck stuck);

void moveTo(ScriptAccess& a, int side, int lane, int id, const std::string& cardName, Stuck stuck, std::vector<Spot> spots) {
    pickLandscape(
        a, side, cardName + ": escolha o Terreno vazio para onde ele se move", std::move(spots),
        [side](const Game& g, const Spot& s) {
            // a lane whose opposing lane is empty lets it hit the opponent directly
            const LanePosition o = g.opposingLane(s.side, s.lane);
            return g.alive(o.side) && !g.player(o.side).lanes[us(o.lane)].creature ? 3 : 1;
        },
        [side, lane, id, cardName, stuck](ScriptAccess& x, const Spot& s) {
            const Lane& here = x.lane(side, lane);
            if (!here.creature || here.creature->id != id) return;
            if (x.lane(s.side, s.lane).creature) {   // somebody else took that Landscape while the choice waited: decide again
                moverStep(x, side, lane, id, cardName, stuck);
                return;
            }
            x.moveCreatureTo(side, lane, s.side, s.lane);
        });
}

void moverStep(ScriptAccess& a, int side, int lane, int id, const std::string& cardName, Stuck stuck) {
    const Lane& here = a.lane(side, lane);
    if (!here.creature || here.creature->id != id) return;
    const auto own = emptyLanes(a.g, side, false);
    if (!own.empty()) {
        moveTo(a, side, lane, id, cardName, stuck, own);
        return;
    }
    switch (stuck) {
        case Stuck::MoveToOpponent: {
            const auto theirs = emptyLanes(a.g, side, true);
            if (theirs.empty()) a.say(cardName + ": não há Terreno vazio para onde se mover.");
            else moveTo(a, side, lane, id, cardName, stuck, theirs);
            break;
        }
        case Stuck::Destroy:
            a.say(cardName + " não tem Terreno vazio seu e é destruído.");
            a.destroyCreature(side, lane);
            break;
        case Stuck::Discard: {
            a.say(cardName + " não tem Terreno vazio seu: " + a.name(side) + " descarta uma carta.");
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = side;
            c.prompt = cardName + ": descarte uma carta";
            a.pushChoice(std::move(c));
            break;
        }
    }
}

CardScript moverScript(int id, const std::string& cardName, Stuck stuck) {
    CardScript s;
    s.onEvent = [id, cardName, stuck](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || src.where != ScriptSource::Where::Creature) return;
        moverStep(a, src.side, src.lane, id, cardName, stuck);
    };
    return s;
}

// ---------------------------------------------------------------- Fatigued Librarian / Weakened Warrior

CardScript tiredScript(const std::string& cardName) {
    CardScript s;
    s.onEnter = [cardName](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        a.lane(side, lane).exhausted = true;
        a.say(cardName + " entra em jogo cansado(a).");
    };
    s.doesNotReady = [](const Game&, int, int) { return true; };
    s.onEvent = [cardName](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (e.kind != ScriptEvent::Kind::LaneChanged || src.where != ScriptSource::Where::Creature || e.card != src.card) return;
        Lane& l = a.lane(src.side, src.lane);
        l.exhausted = false;
        l.flooped = false;
        a.say(cardName + " mudou de Faixa e fica pronto(a).");
    };
    return s;
}

// ---------------------------------------------------------------- Sandmagus / Grand Mummy

CardScript returnAtStartScript(int id, const std::string& cardName, bool sandmagus) {
    CardScript s;
    s.onEvent = [id, cardName, sandmagus](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || src.where != ScriptSource::Where::Creature) return;
        const int side = src.side, lane = src.lane;
        int score = 0;
        if (sandmagus) {
            int others = 0;
            for (int i = 0; i < config::kLaneCount; ++i) others += i != lane && a.lane(side, i).creature && !a.lane(side, i).exhausted ? 1 : 0;
            score = others >= 2 ? 2 : -1;
        } else {
            score = a.player(side).hand.size() <= 6 ? 2 : -1;
        }
        const std::string effect = sandmagus ? "cada outra Criatura sua ganha +1 ATQ neste turno" : "compre 2 cartas";
        a.pick(
            side, cardName + ": devolver para a mão de seu dono? Se fizer isso, " + effect,
            {PickOption{"Devolver " + cardName + " para a mão (" + effect + ")", id, score}},
            [id, cardName, sandmagus, side, lane](ScriptAccess& x, int) {
                const Lane& here = x.lane(side, lane);
                if (!here.creature || here.creature->id != id) return;
                x.returnToHand(side, lane);
                if (sandmagus) {
                    for (int i = 0; i < config::kLaneCount; ++i) {
                        if (x.lane(side, i).creature) x.buffThisTurn(side, i, 1);
                    }
                } else {
                    x.drawCards(side, 2);
                }
            },
            true);
    };
    return s;
}

// ---------------------------------------------------------------- Carmel Camel

CardScript carmelCamelScript() {
    CardScript s;
    s.statSelf = [](const Game& g, int side, int lane, bool) { return static_cast<int>(g.player(side).lanes[us(lane)].under.size()); };   // +1 ATK and +1 DEF per card under it
    s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (e.kind != ScriptEvent::Kind::CreatureLeft || !e.card || src.where != ScriptSource::Where::Creature) return;
        if (ownerOf(*e.card, e.side) != src.side) return;   // "a Creature you own"
        const int cardId = e.card->id, owner = src.side, camelSide = src.side, camelLane = src.lane;
        const bool toHand = e.amount == 2;
        const std::string name = e.card->displayName();
        a.pick(
            src.side, "Camelo Caramelo: colocar " + name + " embaixo dele em vez de deixá-la sair de jogo?",
            {PickOption{"Colocar " + name + " embaixo do Camelo Caramelo", cardId, 5}},
            [cardId, owner, camelSide, camelLane, toHand, name](ScriptAccess& x, int) {
                Lane& camel = x.lane(camelSide, camelLane);
                if (!camel.creature || camel.creature->id != kCarmelCamel) return;
                auto take = [&](std::vector<Card>& pile) {
                    for (int i = static_cast<int>(pile.size()) - 1; i >= 0; --i) {
                        if (pile[us(i)].id != cardId) continue;
                        camel.under.push_back(std::move(pile[us(i)]));
                        pile.erase(pile.begin() + i);
                        return true;
                    }
                    return false;
                };
                Player& p = x.player(owner);
                const bool done = toHand ? (take(p.hand) || take(p.discard)) : (take(p.discard) || take(p.hand));
                if (!done) return;   // the card is not where it left to (something else moved it first)
                camel.tags["embaixo"] = static_cast<int>(camel.under.size());
                x.say(name + " fica embaixo do Camelo Caramelo (+1 ATQ e +1 DEF).");
            },
            true);
    };
    return s;
}

// ---------------------------------------------------------------- Spells

// Cute Overload: "Destroy any number of your Creatures. Draw a card for each Creature destroyed this way."
void overloadStep(ScriptAccess& a, int actor, int destroyed) {
    std::vector<PickOption> options;
    std::vector<int> lanes;
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = a.lane(actor, i);
        if (!l.creature) continue;
        const int value = a.effectiveAttack(actor, i) + a.effectiveDefense(actor, i);
        options.push_back(PickOption{"Destruir " + l.creature->displayName() + " (faixa " + std::to_string(i + 1) + ")", l.creature->id,
                                     6 - value / 2 + 2 * l.damage});
        lanes.push_back(i);
    }
    a.pick(
        actor, "Fofura em Excesso: escolha uma Criatura sua para destruir (" + std::to_string(destroyed) + " até agora), ou termine", std::move(options),
        [actor, destroyed, lanes](ScriptAccess& x, int index) {
            const int lane = lanes[us(index)];
            if (x.lane(actor, lane).creature) {
                x.destroyCreature(actor, lane);
                overloadStep(x, actor, destroyed + 1);
            } else {
                overloadStep(x, actor, destroyed);
            }
        },
        true,
        [actor, destroyed](ScriptAccess& x) {
            if (destroyed > 0) x.drawCards(actor, destroyed);
            else x.say("Fofura em Excesso: nenhuma Criatura foi destruída.");
        });
}

Target lgTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

int enteredThisTurnInGame(const Game& g) { return g.gameTagsForTests("_entrouT") == g.turnNumber() ? g.gameTagsForTests("_entrou") : 0; }

// ---------------------------------------------------------------- bot hints (the bot only: they never change the rules)

int readyCreatures(const Game& g, int side) {
    int n = 0;
    for (const Lane& l : g.player(side).lanes) n += l.creature && !l.exhausted ? 1 : 0;
    return n;
}

bool opponentHas(const Game& g, int self, const std::function<bool(int, int, const Lane&)>& wanted) {
    for (const Spot& s : spotsWhere(g, wanted)) {
        if (g.opponents(self, s.side)) return true;
    }
    return false;
}

// A card of my hand that its Landscape requirement keeps me from playing (not enough Landscapes of its type).
bool handHasUnplayable(const Game& g, int self) {
    for (const Card& c : g.player(self).hand) {
        if (c.cost.value_or(0) > 0 && !Game::meetsLandscapeRequirement(g.player(self).landscapes, c)) return true;
    }
    return false;
}

void addBotHints(int id, CardScript& s) {
    using Plan = std::optional<std::vector<Target>>;
    switch (id) {
        case kIcyIntruder:   // costs a Floop and an Action: only when the Actions have nothing better to do
            s.botWantsActivation = [](const Game& g, int self, int, bool) { return g.actionsLeft() >= 2 && g.player(self).hand.size() <= 3; };
            break;
        case kIndustrialAssassin: s.botWantsActivation = [](const Game&, int, int, bool) { return false; }; break;   // it would only destroy its own Creatures
        case kSinkhole:
            s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
                const LanePosition o = g.opposingLane(self, lane);
                return g.player(self).hand.size() >= 4 && g.alive(o.side) && !g.player(o.side).lanes[us(o.lane)].faceDown;
            };
            break;
        case kSiloOfFreedom: s.botWantsActivation = [](const Game& g, int self, int, bool) { return g.player(self).hand.size() >= 4 && handHasUnplayable(g, self); }; break;
        case kSnowTrainingCamp: s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return g.player(self).lanes[us(lane)].creature.has_value(); }; break;
        case kWearyTradingPost:   // takes a tired Creature out of a Lane where it faces an enemy, into a Lane nobody opposes
            s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
                const LanePosition o = g.opposingLane(self, lane);
                return g.alive(o.side) && !g.player(o.side).lanes[us(o.lane)].creature;
            };
            break;
        case kRockOut:
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                return opponentHas(g, self, [](int, int, const Lane& l) { return !l.faceDown; }) ? Plan(std::vector<Target>{}) : std::nullopt;
            };
            break;
        case kAmaizingAvalanche:
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                return faceDownLandscapes(g) >= 1 && readyCreatures(g, self) >= 1 && !g.openingRestricted() ? Plan(std::vector<Target>{}) : std::nullopt;
            };
            break;
        case kQuickPickMeUp:   // a hurt Creature that costs something comes back healed, and its cost is refunded
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = g.player(self).lanes[us(i)];
                    if (l.creature && l.creature->cost.value_or(0) >= 1 && l.damage * 2 >= g.effectiveDefense(self, i)) return Plan(std::vector<Target>{lgTarget(self, i)});
                }
                return std::nullopt;
            };
            break;
        case kSnowblower:
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const LanePosition o = g.opposingLane(self, i);
                    if (g.alive(o.side) && !g.player(o.side).lanes[us(o.lane)].frozen && g.player(o.side).lanes[us(o.lane)].creature) return Plan(std::vector<Target>{});
                }
                return std::nullopt;
            };
            break;
        case kSnowvalanche:
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                return opponentHas(g, self, [](int, int, const Lane& l) { return l.creature && l.frozen; }) ? Plan(std::vector<Target>{}) : std::nullopt;
            };
            break;
        case kTappedOut:
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                int tired = 0, best = -1;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = g.player(self).lanes[us(i)];
                    if (!l.creature) continue;
                    tired += l.exhausted ? 1 : 0;
                    if (!l.exhausted && (best < 0 || g.effectiveAttack(self, i) > g.effectiveAttack(self, best))) best = i;
                }
                if (tired < 1 || best < 0 || g.openingRestricted()) return std::nullopt;
                return Plan(std::vector<Target>{lgTarget(self, best)});
            };
            break;
        case kMagenapping:   // steals the strongest opposing Creature when the printed restrictions allow it
            s.botSpell = [](const Game& g, int self, int handIndex) -> Plan {
                const auto victims = g.legalTargetsFor(handIndex, 0);
                const auto lanes = g.legalTargetsFor(handIndex, 1);
                const Target* best = nullptr;
                for (const Target& t : victims) {
                    if (g.opponents(self, t.side) && (!best || g.effectiveAttack(t.side, t.lane) > g.effectiveAttack(best->side, best->lane))) best = &t;
                }
                if (!best || lanes.empty() || g.effectiveAttack(best->side, best->lane) < 3 || !g.canPlay(handIndex, 0).ok) return std::nullopt;
                return Plan(std::vector<Target>{*best, lanes.front()});
            };
            break;
        case kFreeFall:
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                int creatures = 0;
                for (const Lane& l : g.player(self).lanes) creatures += l.creature ? 1 : 0;
                return creatures >= 2 && enteredThisTurnInGame(g) >= 2 && !g.openingRestricted() ? Plan(std::vector<Target>{}) : std::nullopt;
            };
            break;
        case kCuteOverload:   // trades a nearly dead Creature for a card
            s.botSpell = [](const Game& g, int self, int) -> Plan {
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = g.player(self).lanes[us(i)];
                    if (l.creature && g.effectiveDefense(self, i) - l.damage <= 2) return Plan(std::vector<Target>{});
                }
                return std::nullopt;
            };
            break;
        default: break;
    }
}


} // namespace

void registerLemongrabGunter(CardScripts& scripts) {
    auto addCard = [&scripts](int id, CardScript s) {
        addBotHints(id, s);
        scripts.add(id, std::move(s));
    };
    // ======================================================== Heroes
    {
        // "At the start of your Fight Phase, gain 1 HP if you have 1 or more empty Landscapes. (Can't go over 25.)" (empty = no Creature on it)
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Hero || e.kind != ScriptEvent::Kind::FightStarted || e.side != src.side) return;
            if (creaturesOf(a.g, src.side) >= config::kLaneCount) return;
            a.say("Lemongrab: " + a.name(src.side) + " tem um Terreno vazio e ganha 1 PV.");
            a.healPlayer(src.side, 1);
        };
        s.heroCanUse = [](const Game&, int) { return ActionResult{false, "Lemongrab é passivo: no início da sua Fase de Luta ele cura 1 PV se você tiver um Terreno vazio"}; };
        s.heroUse = [](ScriptAccess&, int, const std::vector<Target>&) {};
        addCard(kLemongrab, std::move(s));
    }
    {
        // "Creatures you control on Landscapes with frozen tokens have +1 ATK."
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
            return wantAtk && side == src.side && g.player(side).lanes[us(lane)].frozen ? 1 : 0;
        };
        s.heroCanUse = [](const Game&, int) { return ActionResult{false, "Gunter é passivo: suas Criaturas em Terrenos congelados têm +1 ATQ"}; };
        s.heroUse = [](ScriptAccess&, int, const std::vector<Target>&) {};
        addCard(kGunter, std::move(s));
    }

    // ======================================================== Lemongrab: face down Landscapes
    addCard(kMantleMasher, flipOnEnterScript(kMantleMasher, "Esmagador de Manto"));
    addCard(kRockNRoller, flipOnEnterScript(kRockNRoller, "Roqueiro Rolante"));
    for (const int id : {kQuakeMaker, kEarthMover}) {   // "+2 ATK for each facedown Landscape in play."
        CardScript s;
        s.statSelf = [](const Game& g, int, int, bool wantAtk) { return wantAtk ? 2 * faceDownLandscapes(g) : 0; };
        addCard(id, std::move(s));
    }
    addCard(kCarmelCamel, carmelCamelScript());
    {
        // "Ska-pion costs 1 less to play while an opponent controls a Creature you own."
        CardScript s;
        s.selfCostReduction = [](const Game& g, int player, const Card&) {
            for (int side = 0; side < g.playerCount(); ++side) {
                if (!g.alive(side) || !g.opponents(player, side)) continue;
                for (const Lane& l : g.player(side).lanes) {
                    if (l.creature && ownerOf(*l.creature, side) == player) return 1;
                }
            }
            return 0;
        };
        addCard(kSkaPion, std::move(s));
    }
    addCard(kSandmagus, returnAtStartScript(kSandmagus, "Sandmagus", true));
    addCard(kGrandMummy, returnAtStartScript(kGrandMummy, "Grande Múmia", false));

    // ======================================================== Parrotroopers
    {
        CardScript s = parrotScript(kStaticParrot, "Papagaio-Soldado Estático", false, false);
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {   // "At the start of your turn, lose 1 hit point."
            if (e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || src.where != ScriptSource::Where::Creature) return;
            a.say("Papagaio-Soldado Estático: " + a.name(src.side) + " perde 1 ponto de vida.");
            a.damagePlayer(src.side, 1);
        };
        addCard(kStaticParrot, std::move(s));
    }
    {
        CardScript s = parrotScript(kJinxedParrot, "Papagaio-Soldado Azarado", false, false);
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {   // "At the start of your turn, discard a card."
            if (e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || src.where != ScriptSource::Where::Creature) return;
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = src.side;
            c.prompt = "Papagaio-Soldado Azarado: descarte uma carta";
            a.pushChoice(std::move(c));
        };
        addCard(kJinxedParrot, std::move(s));
    }
    {
        CardScript s = parrotScript(kDragoonParrot, "Papagaio-Soldado Dragão", false, true);
        s.aura = [](const Game&, const ScriptSource& src, int side, int lane, bool wantAtk) {   // "Adjacent Creatures have -1 ATK."
            return wantAtk && side == src.side && std::abs(lane - src.lane) == 1 ? -1 : 0;
        };
        addCard(kDragoonParrot, std::move(s));
    }
    addCard(kHuskyParrot, parrotScript(kHuskyParrot, "Papagaio-Soldado Husky", true, false));
    {
        // "When TNTimmy leaves play, deal 1 damage to each opposing Creature."
        CardScript s;
        s.onLeave = [](ScriptAccess& a, int side, int, const Card&) {
            a.say("TNTimmy explode: 1 de dano em cada Criatura adversária.");
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || !a.opponents(side, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) a.damageCreature(seat, i, 1, side);
            }
        };
        addCard(kTNTimmy, std::move(s));
    }

    // ======================================================== Gunter: frozen Landscapes
    {
        // "Remove a frozen token from Snow Baller's Landscape >>> Deal 3 damage to target Creature."
        CardScript s;
        s.activation = ScriptActivation{};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (!g.player(side).lanes[us(lane)].frozen) return "o Terreno do Atirador de Bolas de Neve não tem marcador de congelado para remover";
            return std::nullopt;
        };
        s.activatedSpecs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Atirador de Bolas de Neve: escolha a Criatura que recebe 3 de dano"}};
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>& targets) {
            a.thawLandscape(side, lane);   // the cost
            if (targets.empty()) return;
            a.damageCreature(targets.front().side, targets.front().lane, 3, side);
        };
        addCard(kSnowBaller, std::move(s));
    }
    {
        // "When Frosted Snowwoman enters play, freeze both Landscapes in its Lane."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.freezeLandscape(side, lane);
            const LanePosition o = a.opposingLane(side, lane);
            if (a.alive(o.side)) a.freezeLandscape(o.side, o.lane);
        };
        addCard(kFrostedSnowwoman, std::move(s));
    }
    {
        // "When The Cooler leaves play, freeze its Landscape."
        CardScript s;
        s.onLeave = [](ScriptAccess& a, int side, int lane, const Card&) { a.freezeLandscape(side, lane); };
        addCard(kTheCooler, std::move(s));
    }
    {
        // "+4 ATK if both Landscapes in this Lane are frozen."
        CardScript s;
        s.statSelf = [](const Game& g, int side, int lane, bool wantAtk) {
            const LanePosition o = g.opposingLane(side, lane);
            return wantAtk && landscapeFrozenAt(g, side, lane) && landscapeFrozenAt(g, o.side, o.lane) ? 4 : 0;
        };
        addCard(kGlacierRacer, std::move(s));
    }
    {
        // "Frosted Deanimator may be played onto a frozen Landscape."
        CardScript s;
        s.canPlayOnFrozen = [](const Game&, int, int) { return true; };
        addCard(kFrostedDeanimator, std::move(s));
    }
    {
        // "When Icy Infiltrator enters play, freeze its Landscape."
        CardScript s;
        s.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) { a.freezeLandscape(side, lane); };
        addCard(kIcyInfiltrator, std::move(s));
    }
    {
        // "+1 ATK for each frozen Landscape."
        CardScript s;
        s.statSelf = [](const Game& g, int, int, bool wantAtk) { return wantAtk ? frozenLandscapes(g) : 0; };
        addCard(kIcyCommando, std::move(s));
    }
    {
        // "FLOOP and pay 1 action >>> Freeze target Landscape."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activationCheck = [](const Game& g, int, int, bool) -> std::optional<std::string> {
            if (spotsWhere(g, [](int, int, const Lane& l) { return !l.frozen; }).empty()) return "todos os Terrenos já estão congelados";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>&) {
            pickLandscape(
                a, side, "Intruso Gélido: escolha o Terreno que será congelado", spotsWhere(a.g, [](int, int, const Lane& l) { return !l.frozen; }),
                [side](const Game& g, const Spot& s) {
                    if (s.side == side) return -5;
                    const Lane& l = g.player(s.side).lanes[us(s.lane)];
                    return l.creature ? 5 : 20;   // freezing an empty Landscape stops a Creature from being played there
                },
                [](ScriptAccess& x, const Spot& s) { x.freezeLandscape(s.side, s.lane); });
        };
        addCard(kIcyIntruder, std::move(s));
    }
    {
        // "FLOOP and destroy one of your Creatures >>> Draw a card."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activatedSpecs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Assassino Industrial: escolha uma Criatura sua para destruir (custo)"}};
        };
        s.activate = [](ScriptAccess& a, int side, int, bool, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            a.destroyCreature(targets.front().side, targets.front().lane);   // the cost (it may be Industrial Assassin itself)
            a.drawCards(side, 1);
        };
        addCard(kIndustrialAssassin, std::move(s));
    }
    addCard(kTiredWombat, moverScript(kTiredWombat, "Vombate Cansado", Stuck::MoveToOpponent));
    addCard(kWoadicRingLeader, moverScript(kWoadicRingLeader, "Líder Woadic", Stuck::Destroy));
    addCard(kDrainedCleric, moverScript(kDrainedCleric, "Clérigo Exausto", Stuck::Discard));
    addCard(kFatiguedLibrarian, tiredScript("Bibliotecária Fatigada"));
    addCard(kWeakenedWarrior, tiredScript("Guerreiro Enfraquecido"));

    // ======================================================== Spells
    {
        // "Flip target Landscape face down until the start of your next turn."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            pickLandscape(
                a, actor, "Rock Out!: escolha o Terreno que será virado para baixo até o início do seu próximo turno",
                spotsWhere(a.g, [](int, int, const Lane& l) { return !l.faceDown; }),
                [actor](const Game& g, const Spot& s) {
                    if (s.side == actor) return -5;
                    return g.player(s.side).lanes[us(s.lane)].creature ? 6 : 3;
                },
                [actor](ScriptAccess& x, const Spot& s) {
                    flipDown(x, s.side, s.lane);
                    x.lane(s.side, s.lane).landscapeTags["faceDownUntil"] = actor + 1;
                });
        };
        addCard(kRockOut, std::move(s));
    }
    {
        // "Each of your Creatures has +1 ATK this turn for each facedown Landscape in play."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            const int n = faceDownLandscapes(a.g);
            a.say("Avalanche Milhosa: " + std::to_string(n) + " Terreno(s) virado(s) para baixo em jogo.");
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (a.lane(actor, i).creature) a.buffThisTurn(actor, i, n);
            }
        };
        addCard(kAmaizingAvalanche, std::move(s));
    }
    {
        // "Return target Creature you control to its owner's hand. Gain actions equal to its cost."
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Recarga Rápida: escolha uma Criatura sua que volta para a mão"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const Target& t = targets.front();
            const Lane& l = a.lane(t.side, t.lane);
            if (!l.creature) return;
            const int cost = l.creature->cost.value_or(0);
            a.returnToHand(t.side, t.lane);
            if (cost > 0 && a.active() == actor) {
                a.actionsLeft() += cost;
                a.say("Recarga Rápida: " + a.name(actor) + " ganha " + std::to_string(cost) + " Ação(ões).");
            }
        };
        addCard(kQuickPickMeUp, std::move(s));
    }
    {
        // "Choose a Lane and freeze both of its Landscapes."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            std::vector<PickOption> options;
            for (int i = 0; i < config::kLaneCount; ++i) {
                const LanePosition o = a.opposingLane(actor, i);
                const bool ownFree = !a.lane(actor, i).frozen;
                const bool theirFree = a.alive(o.side) && !a.lane(o.side, o.lane).frozen;
                const bool theirCreature = a.alive(o.side) && a.lane(o.side, o.lane).creature;
                options.push_back(PickOption{"Faixa " + std::to_string(i + 1) + ": " + landscapeName(a.g, actor, actor, i) +
                                                 (a.alive(o.side) ? " e " + landscapeName(a.g, actor, o.side, o.lane) : std::string()),
                                             -1, (theirFree ? 4 : 0) + (theirCreature ? 2 : 0) - (ownFree ? 3 : 0)});
            }
            a.pick(actor, "Soprador de Neve: escolha uma Faixa para congelar os dois Terrenos", std::move(options), [actor](ScriptAccess& x, int index) {
                x.freezeLandscape(actor, index);
                const LanePosition o = x.opposingLane(actor, index);
                if (x.alive(o.side)) x.freezeLandscape(o.side, o.lane);
            });
        };
        addCard(kSnowblower, std::move(s));
    }
    {
        // "Deal 2 damage to each opposing Creature on a frozen Landscape."
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            std::vector<Spot> hit;
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || !a.opponents(actor, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = a.lane(seat, i);
                    if (l.creature && l.frozen) hit.push_back({seat, i});
                }
            }
            for (const Spot& s : hit) a.damageCreature(s.side, s.lane, 2, actor);
        };
        addCard(kSnowvalanche, std::move(s));
    }
    {
        // "This turn, target Creature you control has +2 ATK for each of your exhausted Creatures (at the time you play this)."
        CardScript s;
        s.specs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Esgotado: escolha a Criatura sua que ganha o ATQ"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            int exhausted = 0;
            for (int i = 0; i < config::kLaneCount; ++i) exhausted += a.lane(actor, i).creature && a.lane(actor, i).exhausted ? 1 : 0;
            a.buffThisTurn(targets.front().side, targets.front().lane, 2 * exhausted);
        };
        addCard(kTappedOut, std::move(s));
    }
    {
        // "Move target Creature to target empty Landscape you control. You cannot play this if you control more than 1 Creature or have more than 15 hit points."
        CardScript s;
        s.playRestriction = [](const Game& g, int side, const Card&, int) -> std::optional<std::string> {
            if (creaturesOf(g, side) > 1) return "Magenapping não pode ser jogada se você controla mais de 1 Criatura";
            if (g.player(side).hp > 15) return "Magenapping não pode ser jogada se você tem mais de 15 pontos de vida";
            return std::nullopt;
        };
        s.specs = [](const Game&, const Card&) {
            return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Magenapping: escolha a Criatura que será movida"},
                                           TargetSpec{TargetKind::EmptyFriendlyLane, std::nullopt, "Agora escolha o Terreno vazio seu para onde ela vai"}};
        };
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.size() < 2) return;
            a.moveCreatureTo(targets[0].side, targets[0].lane, actor, targets[1].lane);
        };
        addCard(kMagenapping, std::move(s));
    }
    {
        // "Each of your Creatures has +1 ATK for each Creature that entered play this turn." (no duration is printed: it lasts this turn, like the other
        // "+N ATK" Spells; a Creature that enters later is not affected, the Spell resolves once.)
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
            const int n = enteredThisTurn(a.gameTags(), a.turn());
            a.say("Queda Livre: " + std::to_string(n) + " Criatura(s) entraram em jogo neste turno.");
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (a.lane(actor, i).creature) a.buffThisTurn(actor, i, n);
            }
        };
        addCard(kFreeFall, std::move(s));
    }
    {
        CardScript s;
        s.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) { overloadStep(a, actor, 0); };
        addCard(kCuteOverload, std::move(s));
    }

    // ======================================================== Buildings
    {
        // "FLOOP and discard a card >>> Flip target Landscape in this Lane face down until the start of your next turn."
        CardScript s;
        s.activation = ScriptActivation{true, 1, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (landscapesOfLane(g, side, lane, [](const Lane& l) { return !l.faceDown; }).empty()) return "os Terrenos desta Faixa já estão virados para baixo";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            pickLandscape(
                a, side, "Sumidouro: escolha o Terreno desta Faixa que será virado para baixo", landscapesOfLane(a.g, side, lane, [](const Lane& l) { return !l.faceDown; }),
                [side](const Game&, const Spot& s) { return s.side == side ? -5 : 10; },
                [side](ScriptAccess& x, const Spot& s) {
                    flipDown(x, s.side, s.lane);
                    x.lane(s.side, s.lane).landscapeTags["faceDownUntil"] = side + 1;
                });
        };
        addCard(kSinkhole, std::move(s));
    }
    {
        // "Discard a card >>> Your Landscape in this Lane loses its type and becomes the type of your choice (except face down) until the start of your
        // next turn." The chosen type replaces Player::landscapes[lane]; the printed type is restored by Game::beginTurn (typeUntil / typeOriginal).
        // A Landscape that is already face down only changes the type it will show when flipped up again.
        CardScript s;
        s.activation = ScriptActivation{false, 1, 0, 0};
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            constexpr LandscapeType kTypes[] = {LandscapeType::BluePlains, LandscapeType::Cornfield, LandscapeType::UselessSwamp, LandscapeType::SandyLands,
                                                LandscapeType::NiceLands, LandscapeType::IcyLands, LandscapeType::LavaFlats};
            std::vector<PickOption> options;
            std::vector<int> types;
            for (const LandscapeType t : kTypes) {
                int score = 0;
                for (const Card& c : a.player(side).hand) score += c.landscape == t && c.cost.value_or(0) > 0 ? 2 : 0;
                if (t == a.player(side).landscapes[us(lane)]) score -= 3;
                options.push_back(PickOption{std::string("Virar ") + ptName(t), -1, score});
                types.push_back(static_cast<int>(t));
            }
            a.pick(side, "Silo da Liberdade: escolha o tipo do seu Terreno nesta Faixa até o início do seu próximo turno", std::move(options),
                   [side, lane, types](ScriptAccess& x, int index) {
                       Lane& l = x.lane(side, lane);
                       if (l.landscapeTags.find("typeUntil") == l.landscapeTags.end()) l.landscapeTags["typeOriginal"] = static_cast<int>(x.player(side).landscapes[us(lane)]);
                       l.landscapeTags["typeUntil"] = side + 1;
                       x.player(side).landscapes[us(lane)] = static_cast<LandscapeType>(types[us(index)]);
                       x.say("Silo da Liberdade: o Terreno da faixa " + std::to_string(lane + 1) + " de " + x.name(side) + " agora é " + ptName(x.player(side).landscapes[us(lane)]) +
                             " até o início do próximo turno.");
                   });
        };
        addCard(kSiloOfFreedom, std::move(s));
    }
    {
        // "Your Creature in this Lane has +1 ATK during your turn for each frozen Landscape."
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
            return wantAtk && side == src.side && lane == src.lane && g.activePlayer() == src.side ? frozenLandscapes(g) : 0;
        };
        addCard(kFloatingIcePalace, std::move(s));
    }
    {
        // "FLOOP >>> Freeze both Landscapes in this Lane. May only be used if no frozen tokens are in play."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int, int, bool) -> std::optional<std::string> {
            if (frozenLandscapes(g) > 0) return "só pode ser usado se não houver marcadores de congelado em jogo";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            a.freezeLandscape(side, lane);
            const LanePosition o = a.opposingLane(side, lane);
            if (a.alive(o.side)) a.freezeLandscape(o.side, o.lane);
        };
        addCard(kSnowTrainingCamp, std::move(s));
    }
    {
        // "At the start of your Fight Phase, if you control an exhausted Creature in this Lane, draw a card."
        CardScript s;
        s.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::FightStarted || e.side != src.side || src.where != ScriptSource::Where::Building) return;
            const Lane& l = a.lane(src.side, src.lane);
            if (!l.creature || !l.exhausted) return;
            a.say("Spa Chique: " + a.name(src.side) + " tem uma Criatura cansada nesta Faixa e compra uma carta.");
            a.drawCards(src.side, 1);
        };
        addCard(kFancySpa, std::move(s));
    }
    {
        // "FLOOP >>> Move an exhausted Creature you control to the Landscape in this Lane (if empty)."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (g.player(side).lanes[us(lane)].creature) return "o Terreno desta Faixa não está vazio";
            for (const Lane& l : g.player(side).lanes) {
                if (l.creature && l.exhausted) return std::nullopt;
            }
            return "você não controla nenhuma Criatura cansada";
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            if (a.lane(side, lane).creature) return;
            const auto movers = spotsWhere(a.g, [side](int s, int, const Lane& l) { return s == side && l.creature && l.exhausted; });
            pickLandscape(
                a, side, "Posto de Troca Cansado: escolha a Criatura cansada que se move para esta Faixa", movers,
                [](const Game& g, const Spot& s) { const Lane& l = g.player(s.side).lanes[us(s.lane)]; return g.effectiveAttack(s.side, s.lane) - l.damage; },
                [side, lane](ScriptAccess& x, const Spot& from) {
                    if (x.lane(side, lane).creature || !x.lane(from.side, from.lane).creature) return;
                    x.moveCreature(side, from.lane, lane);
                });
        };
        addCard(kWearyTradingPost, std::move(s));
    }
    {
        // "FLOOP >>> Draw a card for each Creature that entered play onto your Landscape in this Lane this turn."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (enteredThisTurn(g.player(side).lanes[us(lane)].landscapeTags, g.turnNumber()) == 0) return "nenhuma Criatura entrou em jogo no seu Terreno desta Faixa neste turno";
            return std::nullopt;
        };
        s.activate = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
            const int n = enteredThisTurn(a.lane(side, lane).landscapeTags, a.turn());
            if (n > 0) a.drawCards(side, n);
        };
        addCard(kLunchpad, std::move(s));
    }
}

} // namespace cw
