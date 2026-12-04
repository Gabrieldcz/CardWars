// Card scripts of the group Doubles: the Teamwork cards of the Doubles Tournament, the two Heroes and the ordinary cards of the Jake and Charlie decks.
// See CardScripts.hpp for the hooks and src/scripts/Groups.hpp for the group list.
//
// RULES TAKEN FROM THE OFFICIAL "Doubles Tournament - Deluxe Edition" RULEBOOK (publisher PDF, ATCW.DOUBLES.TRNMNT.RULEBK-2025). Page numbers are the PRINTED ones
// (PDF page = printed page + 1), and the 2016 solicitation PDF is cited as "solicitation":
//   p.1  Objective: each team has 40 HP, the maximum; damage to either teammate reduces the shared total (Game already does it).
//   p.2  Setup: teammates sit across from each other, the opponents on both sides; "your middle 2 Landscapes are considered adjacent to each other";
//        solicitation p.2: "Each player may control one [Teamwork card] and they don't occupy a Lane. These cards give you AND your partner a benefit turn
//        after turn."
//   p.4/5 Turn sequence: turns go around the table (Grand Prix, Charlie, Moniker, Jake: the teams alternate) and "The first three players cannot Floop or
//        Fight during their first turns of the game" (Game::skipFight_), so there is no Fight Phase to trigger on in those turns.
//   p.6  Teamwork Cards: "Teamwork cards can be used by both players on a team. When you play a Teamwork card, place it in front of you ... Be sure to remind
//        your teammate on their turn that they can trigger your Teamwork card, too! Each player may have 1 Teamwork card in play at a time. A player can
//        replace a Teamwork card by playing a new one and moving the previous card to their discard pile. A Teamwork card may only be played during your turn
//        by paying the amount of actions listed in the upper-left corner."  => Game::putIntoPlay / Player::teamwork; "you" in a Teamwork card is whoever of the
//        two teammates is using it (the one whose turn it is); "your teammate" is the other one.
//   p.6  "Cost 0 cards ... may only be played during your turn" (the Teamwork cards that let the teammate play "out of turn" are the exception).
//   p.8  Frozen tokens: a Creature cannot be played onto a frozen Landscape, and a Creature standing on one cannot be replaced (Coordination only lifts the first).
//   p.9  Glossary: "Free: reduces the action cost of a card to 0. You must still control the required Landscapes ..." (free plays below check them);
//        "Friend: Creatures that you and your teammate control are friendly to both of you."; "Replace: ... it leaves play and is discarded (not destroyed)".
//   p.10 Card clarifications: Aeromancer swaps at the same time and the opponent keeps control; Family Gathering counts the other player's Creatures of the
//        chosen Landscape type; Giddy Giraffe/Huggable Hedgehog deal their Fight damage to the Creature's controller; Green/Grizzled/Shielded/Spiked ZebraCorn
//        resolve before Fight damage is dealt.
#include <algorithm>
#include <cstdlib>
#include <set>

#include "CardScripts.hpp"
#include "scripts/Groups.hpp"

namespace cw {

namespace {

using Access = ScriptAccess;

std::size_t us(int i) { return static_cast<std::size_t>(i); }
constexpr int kLanes = config::kLaneCount;
bool laneOk(int lane) { return lane >= 0 && lane < kLanes; }
bool adjacent(int a, int b) { return std::abs(a - b) == 1; }   // the middle two Landscapes are adjacent too (rulebook p.2)

// ---------------------------------------------------------------- teams
// Teams exist only in 2x2 (seats 0+2 and 1+3). In the other formats a player is a team of one: "your teammate" does not exist.
int teammateOf(const Game& g, int side) {
    if (g.format() != MatchFormat::Doubles) return -1;
    const int mate = (side + 2) % 4;
    return g.alive(mate) ? mate : -1;
}
bool onTeam(const Game& g, int controller, int side) { return side == controller || g.teammates(controller, side); }
int teamworkCards(const Game& g, int side) {
    int n = 0;
    for (int seat = 0; seat < g.playerCount(); ++seat) if (g.alive(seat) && onTeam(g, side, seat) && g.player(seat).teamwork) ++n;
    return n;
}
int teamworkCost(const Game& g, int side) {
    int n = 0;
    for (int seat = 0; seat < g.playerCount(); ++seat)
        if (g.alive(seat) && onTeam(g, side, seat) && g.player(seat).teamwork) n += g.player(seat).teamwork->cost.value_or(0);
    return n;
}

// ---------------------------------------------------------------- labels and bot scores
std::string laneText(int lane) { return "faixa " + std::to_string(lane + 1); }

std::string creatureLabel(const Game& g, int viewer, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    if (!l.creature) return laneText(lane);
    return l.creature->displayName() + " (" + laneText(lane) + (side == viewer ? "" : " de " + g.player(side).name) + ")";
}

std::string describeTarget(const Game& g, int viewer, const Target& t) {
    if (t.isPlayer) return "jogador " + g.player(t.side).name;
    if (t.isLandscape) return "terreno da " + laneText(t.lane) + " de " + g.player(t.side).name;
    if (t.isBuilding) {
        const Lane& l = g.player(t.side).lanes[us(t.lane)];
        return (l.building ? l.building->displayName() : std::string("construção")) + " (" + laneText(t.lane) + " de " + g.player(t.side).name + ")";
    }
    return creatureLabel(g, viewer, t.side, t.lane);
}

int cardIdAt(const Game& g, const Target& t) {
    if (t.isPlayer || t.isLandscape || !laneOk(t.lane) || !g.validSide(t.side)) return -1;
    const Lane& l = g.player(t.side).lanes[us(t.lane)];
    if (t.isBuilding) return l.building ? l.building->id : -1;
    return l.creature ? l.creature->id : -1;
}

// What the bot should pick for a target of `kind`: helpful kinds want its own side, the rest want an enemy.
int targetScore(const Game& g, int actor, TargetKind kind, const Target& t) {
    const bool foe = g.opponents(actor, t.side);
    const bool wantMine = kind == TargetKind::FriendlyCreature || kind == TargetKind::TeamCreature || kind == TargetKind::EmptyFriendlyLane ||
                          kind == TargetKind::FriendlyCreatureOrPlayer;
    const int sign = wantMine ? (foe ? -1 : 1) : (foe ? 1 : -1);
    if (sign < 0) return -50;
    if (t.isPlayer) return wantMine ? 4 : (g.player(t.side).hp <= 8 ? 40 : 8);
    if (t.isLandscape || t.isBuilding) return 3;
    const Lane& l = g.player(t.side).lanes[us(t.lane)];
    return wantMine ? 5 + l.damage : 10 + g.effectiveAttack(t.side, t.lane);
}

int cardValue(const Card& c) { return c.attack.value_or(0) + c.defense.value_or(0) + c.cost.value_or(0) * 2; }

// The plush Creatures whose text switches on at 4 or more damage: damaging them on purpose helps.
bool plush(int id) { return id == 365 || id == 368 || id == 369 || id == 370 || id == 372 || id == 373 || id == 375 || id == 376; }

// Bot score of dealing 1 damage to one of its own Creatures on purpose (Fellowship, Doubles Jake).
int selfDamageScore(const Game& g, int side, int lane) {
    const Lane& l = g.player(side).lanes[us(lane)];
    if (!l.creature) return -100;
    if (l.damage + 1 >= g.effectiveDefense(side, lane)) return -100;   // it would die
    return plush(l.creature->id) && l.damage + 1 == 4 ? 10 : -1;
}

void offerDraw(Access& a, int chooser, const std::string& title) {
    if (!a.alive(chooser) || a.player(chooser).deck.empty()) return;
    a.pick(chooser, title + ": " + a.name(chooser) + " pode comprar uma carta", {PickOption{"Comprar uma carta", -1, 5}},
           [chooser, title](Access& x, int) {
               x.say(title + ": " + x.name(chooser) + " compra uma carta.");
               x.drawCards(chooser, 1);
           },
           true);
}

// "deal 1 damage to target Creature in one of your Lanes" (Fellowship, Doubles Jake): `chooser` picks one of their own Creatures, or declines.
void offerSelfDamage(Access& a, int chooser, const std::string& title, std::function<void(Access&)> after = {}) {
    std::vector<PickOption> options;
    std::vector<int> lanes;
    for (int lane = 0; lane < kLanes; ++lane) {
        if (!a.lane(chooser, lane).creature) continue;
        lanes.push_back(lane);
        options.push_back(PickOption{creatureLabel(a.g, chooser, chooser, lane), a.lane(chooser, lane).creature->id, selfDamageScore(a.g, chooser, lane)});
    }
    if (options.empty()) return;
    a.pick(chooser, title + ": 1 de dano em uma criatura sua?", options,
           [chooser, lanes, title, after](Access& x, int i) {
               const int lane = lanes[us(i)];
               if (!x.lane(chooser, lane).creature) return;
               x.say(title + ": 1 de dano em " + x.lane(chooser, lane).creature->displayName() + ".");
               x.damageCreature(chooser, lane, 1, chooser);
               if (after) after(x);
           },
           true);
}

// ---------------------------------------------------------------- playing a card for free, out of turn (Cooperation, Synchronization, Collaboration)
struct FreeRule {
    CardType type = CardType::Creature;
    int minCost = 0, maxCost = 99;
    bool rainbow = false;
};

int handIndexOf(const Player& p, int id) {
    for (std::size_t i = 0; i < p.hand.size(); ++i) if (p.hand[i].id == id) return static_cast<int>(i);
    return -1;
}

bool freePlayable(Access& a, int player, const Card& c, const FreeRule& r) {
    if (c.type != r.type) return false;
    const int cost = c.cost.value_or(0);                         // the printed cost is what "cost 1 or less" and "the same cost" look at
    if (cost < r.minCost || cost > r.maxCost) return false;
    if (r.rainbow && c.landscape != LandscapeType::Rainbow) return false;
    if (!a.meetsRequirement(player, c, cost)) return false;     // "Free" still needs the Landscapes (rulebook p.9)
    if (c.type == CardType::Creature && a.freePlayLanes(player, c).empty()) return false;
    return a.freePlayHasTargets(player, c) && !ScriptAccess::playRestriction(a.g, player, c, 0);
}

void freeTargets(Access& a, int player, int cardId, int lane, std::vector<Target> chosen, std::string title);

void freeFinish(Access& a, int player, int cardId, int lane, const std::vector<Target>& targets) {
    Player& p = a.player(player);
    const int idx = handIndexOf(p, cardId);
    if (idx < 0) return;
    const Card card = p.hand[us(idx)];
    bool ok = true;
    if (card.type == CardType::Creature) {   // the board may have changed while the choices waited
        const auto lanes = a.freePlayLanes(player, card);
        ok = std::find(lanes.begin(), lanes.end(), lane) != lanes.end();
    }
    const auto specs = a.specsFor(card);
    for (std::size_t i = 0; ok && i < specs.size(); ++i) ok = targets.size() > i && a.legalTarget(specs[i].kind, specs[i].filter, player, targets[i]);
    if (!ok) {
        a.say(card.displayName() + " já não pode ser jogada de graça.");
        return;
    }
    p.hand.erase(p.hand.begin() + idx);
    a.say(p.name + " joga " + card.displayName() + " de graça, fora do turno.");
    a.putIntoPlay(player, card, card.type == CardType::Creature ? lane : 0, targets, true);
    a.settle();
}

void freeTargets(Access& a, int player, int cardId, int lane, std::vector<Target> chosen, std::string title) {
    const int idx = handIndexOf(a.player(player), cardId);
    if (idx < 0) return;
    const auto specs = a.specsFor(a.player(player).hand[us(idx)]);
    if (chosen.size() >= specs.size()) {
        freeFinish(a, player, cardId, lane, chosen);
        return;
    }
    const TargetSpec spec = specs[chosen.size()];
    const std::vector<Target> legal = a.enumerate(spec.kind, spec.filter, player);
    if (legal.empty()) return;
    if (legal.size() == 1) {
        chosen.push_back(legal.front());
        freeTargets(a, player, cardId, lane, chosen, title);
        return;
    }
    std::vector<PickOption> options;
    for (const Target& t : legal) options.push_back(PickOption{describeTarget(a.g, player, t), cardIdAt(a.g, t), targetScore(a.g, player, spec.kind, t)});
    a.pick(player, title + ": " + spec.prompt, options,
           [player, cardId, lane, chosen, title, legal](Access& x, int i) {
               auto next = chosen;
               next.push_back(legal[us(i)]);
               freeTargets(x, player, cardId, lane, next, title);
           },
           true);
}

void freeLane(Access& a, int player, int cardId, const std::string& title) {
    const int idx = handIndexOf(a.player(player), cardId);
    if (idx < 0) return;
    const Card card = a.player(player).hand[us(idx)];
    const std::vector<int> lanes = a.freePlayLanes(player, card);
    if (lanes.empty()) return;
    if (lanes.size() == 1) {
        freeTargets(a, player, cardId, lanes.front(), {}, title);
        return;
    }
    std::vector<PickOption> options;
    for (const int lane : lanes) {
        const Lane& l = a.lane(player, lane);
        const LanePosition o = a.opposingLane(player, lane);
        const bool open = a.alive(o.side) && !a.lane(o.side, o.lane).creature;
        options.push_back(PickOption{laneText(lane) + (l.creature ? " (substitui " + l.creature->displayName() + ")" : std::string(" (vazia)")),
                                     l.creature ? l.creature->id : -1, l.creature ? -5 : (open ? 15 : 10)});
    }
    a.pick(player, title + ": escolha a faixa", options, [player, cardId, lanes, title](Access& x, int i) { freeTargets(x, player, cardId, lanes[us(i)], {}, title); }, true);
}

void offerFreePlay(Access& a, int player, const std::string& title, FreeRule rule) {
    if (!a.alive(player)) return;
    const Player& p = a.player(player);
    std::vector<PickOption> options;
    std::vector<int> ids;
    for (const Card& c : p.hand) {
        if (std::find(ids.begin(), ids.end(), c.id) != ids.end() || !freePlayable(a, player, c, rule)) continue;
        ids.push_back(c.id);
        options.push_back(PickOption{c.displayName() + " (custo " + std::to_string(c.cost.value_or(0)) + ")", c.id, c.type == CardType::Creature ? cardValue(c) : 5});
    }
    if (options.empty()) {
        a.say(title + ": " + p.name + " não tem carta que possa jogar de graça.");
        return;
    }
    a.pick(player, title + ": " + p.name + " pode jogar uma carta de graça, fora do turno", options,
           [player, ids, rule, title](Access& x, int i) {
               const int id = ids[us(i)];
               if (rule.type == CardType::Creature) freeLane(x, player, id, title);
               else freeTargets(x, player, id, 0, {}, title);
           },
           true);
}

// "may copy it and may choose new targets" (Communication): `player` resolves the Spell again as its caster; each target can stay or change.
void copyTargets(Access& a, int player, const Card& spell, const std::vector<Target>& original, std::vector<Target> chosen) {
    const auto specs = a.specsFor(spell);
    if (chosen.size() >= specs.size()) {
        a.say(a.name(player) + " copia " + spell.displayName() + ".");
        a.resolveSpell(spell, player, chosen);
        a.settle();
        return;
    }
    const std::size_t at = chosen.size();
    const TargetSpec spec = specs[at];
    std::vector<Target> legal = a.enumerate(spec.kind, spec.filter, player);
    if (legal.empty()) return;
    std::vector<PickOption> options;
    std::vector<Target> ordered;
    if (at < original.size() && a.legalTarget(spec.kind, spec.filter, player, original[at])) {
        ordered.push_back(original[at]);
        options.push_back(PickOption{"(alvo original) " + describeTarget(a.g, player, original[at]), cardIdAt(a.g, original[at]), 20});
    }
    for (const Target& t : legal) {
        if (!ordered.empty() && t == ordered.front()) continue;
        ordered.push_back(t);
        options.push_back(PickOption{describeTarget(a.g, player, t), cardIdAt(a.g, t), targetScore(a.g, player, spec.kind, t)});
    }
    if (ordered.size() == 1) {
        chosen.push_back(ordered.front());
        copyTargets(a, player, spell, original, chosen);
        return;
    }
    a.pick(player, spell.displayName() + " (cópia): " + spec.prompt, options,
           [player, spell, original, chosen, ordered](Access& x, int i) {
               auto next = chosen;
               next.push_back(ordered[us(i)]);
               copyTargets(x, player, spell, original, next);
           },
           true);
}

// ---------------------------------------------------------------- common shapes of the Teamwork cards
// "At the start of your or your teammate's Fight Phase": the Fight Phase of the player whose turn it is, when that player is on the team of the
// card's controller. `active` is "you", `mate` is "your teammate" (the other seat of the team).
struct FightCtx {
    int controller, active, mate;
};

std::optional<FightCtx> fightStart(Access& a, const ScriptSource& src, const ScriptEvent& e) {
    if (src.where != ScriptSource::Where::Teamwork || e.kind != ScriptEvent::Kind::FightStarted) return std::nullopt;
    if (!onTeam(a.g, src.side, e.side)) return std::nullopt;
    const int mate = teammateOf(a.g, e.side);
    if (mate < 0) return std::nullopt;
    return FightCtx{src.side, e.side, mate};
}

// "The first time you or your teammate play a Rainbow Spell during their turn": the Spell, who played it (the player whose turn it is) and the other seat.
struct RainbowPlay {
    Card spell;
    std::vector<Target> targets;
    int player, mate;
};

std::optional<RainbowPlay> rainbowSpellPlayed(Access& a, const ScriptSource& src, const ScriptEvent& e, int cardId) {
    if (src.where != ScriptSource::Where::Teamwork || e.kind != ScriptEvent::Kind::CardPlayed || !e.card) return std::nullopt;
    if (e.card->type != CardType::Spell || e.card->landscape != LandscapeType::Rainbow) return std::nullopt;
    if (!onTeam(a.g, src.side, e.side) || a.active() != e.side) return std::nullopt;   // "during their turn": an out-of-turn play does not count
    int& used = a.player(src.side).tags["_tw" + std::to_string(cardId)];
    if (used == a.turn()) return std::nullopt;                                         // only the first one each turn
    used = a.turn();
    const int mate = teammateOf(a.g, e.side);
    if (mate < 0) return std::nullopt;
    return RainbowPlay{*e.card, e.targets ? *e.targets : std::vector<Target>{}, e.side, mate};
}

// ---------------------------------------------------------------- Teamwork cards (405-414) and the Heroes
void registerTeamwork(CardScripts& scripts) {
    {   // 405 Camaraderie: "Each time an opposing Creature deals damage to your team, deal 1 damage to the opposing team."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Teamwork || e.kind != ScriptEvent::Kind::PlayerDamaged || e.amount <= 0) return;
            if (!onTeam(a.g, src.side, e.side)) return;                 // damage dealt to your team (either teammate: the HP are shared)
            if (e.other < 0 || !a.opponents(src.side, e.other)) return;   // by a Creature (attack or text) that an opponent controls
            a.say("Camaradagem: " + a.name(e.other) + " e sua dupla sofrem 1 de dano.");
            a.damagePlayer(e.other, 1, src.side);
        };
        scripts.add(405, std::move(s));
    }
    {   // 406 Coordination: "While you or your teammate controls a Creature on a frozen Landscape, your team may play Creatures onto frozen Landscapes."
        CardScript s;
        s.allowsFrozenPlay = [](const Game& g, const ScriptSource& src, int player, int) {
            if (src.where != ScriptSource::Where::Teamwork || !onTeam(g, src.side, player)) return false;
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat) || !onTeam(g, src.side, seat)) continue;
                for (const Lane& l : g.player(seat).lanes) if (l.creature && l.frozen) return true;
            }
            return false;
        };
        scripts.add(406, std::move(s));
    }
    {   // 407 Assistance: "At the start of your or your teammate's Fight Phase, if you or your teammate played a Creature with cost 2 or greater this turn,
        //  the other teammate may draw a card."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            const auto c = fightStart(a, src, e);
            if (!c) return;
            if (a.player(c->active).maxCreatureCostThisTurn >= 2) offerDraw(a, c->mate, "Assistência");
            if (a.player(c->mate).maxCreatureCostThisTurn >= 2) offerDraw(a, c->active, "Assistência");
        };
        scripts.add(407, std::move(s));
    }
    {   // 408 Fellowship: "During your and your teammate's Fight Phase, the first time damage is dealt to an opponent, the other teammate may deal 1 damage to
        //  target Creature in one of their Lanes."  ("their Lanes" = the other teammate's own Lanes, like the Doubles Jake Hero text "one of your Lanes".)
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Teamwork || e.kind != ScriptEvent::Kind::PlayerDamaged || e.amount <= 0 || a.phase() != Phase::Fight) return;
            const int active = a.active();
            if (!onTeam(a.g, src.side, active) || !a.opponents(active, e.side)) return;
            int& used = a.player(src.side).tags["_tw408"];
            if (used == a.turn()) return;                                // only the first time in this Fight Phase
            used = a.turn();
            const int mate = teammateOf(a.g, active);
            if (mate >= 0) offerSelfDamage(a, mate, "Companheirismo");
        };
        scripts.add(408, std::move(s));
    }
    {   // 409 Solidarity: "The first Creature that attacks another Creature during your team's turns has +1 ATK that turn."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Teamwork || e.kind != ScriptEvent::Kind::AttackDeclared) return;
            if (!onTeam(a.g, src.side, e.side) || a.active() != e.side) return;
            if (!laneOk(e.otherLane) || !a.alive(e.other) || !a.lane(e.other, e.otherLane).creature || a.lane(e.other, e.otherLane).shielded) return;   // another Creature
            int& used = a.player(src.side).tags["_tw409"];
            if (used == a.turn()) return;                                // only the first attack of the turn
            used = a.turn();
            a.say("Solidariedade: " + (a.lane(e.side, e.lane).creature ? a.lane(e.side, e.lane).creature->displayName() : std::string("a criatura")) + " recebe +1 ATQ.");
            a.buffThisTurn(e.side, e.lane, 1);
        };
        scripts.add(409, std::move(s));
    }
    {   // 410 Synchronization: "At the start of your team's Fight Phases, if you played no Spells during your turn, your teammate may play a Spell out of turn
        //  with cost 1 or less for free."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            const auto c = fightStart(a, src, e);
            if (c && a.player(c->active).spellsPlayedThisTurn == 0) offerFreePlay(a, c->mate, "Sincronização", FreeRule{CardType::Spell, 0, 1, false});
        };
        scripts.add(410, std::move(s));
    }
    {   // 411 Cooperation: "At the start of your team's Fight Phases, if you played no Creatures during your turn, your teammate may play a Creature out of turn
        //  with cost 1 or less for free."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            const auto c = fightStart(a, src, e);
            if (c && a.player(c->active).creaturesPlayedThisTurn == 0) offerFreePlay(a, c->mate, "Cooperação", FreeRule{CardType::Creature, 0, 1, false});
        };
        scripts.add(411, std::move(s));
    }
    {   // 412 Contribution: "At the start of your or your teammate's Fight Phase, if you or your teammate drew 3 or more cards this turn, the other teammate
        //  may draw a card."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            const auto c = fightStart(a, src, e);
            if (!c) return;
            if (a.player(c->active).drawnThisTurn >= 3) offerDraw(a, c->mate, "Contribuição");
            if (a.player(c->mate).drawnThisTurn >= 3) offerDraw(a, c->active, "Contribuição");
        };
        scripts.add(412, std::move(s));
    }
    {   // 413 Collaboration: "The first time you or your teammate play a Rainbow Spell during their turn, the other teammate may play a Rainbow Spell with the
        //  same cost for free."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            const auto p = rainbowSpellPlayed(a, src, e, 413);
            if (!p) return;
            const int cost = p->spell.cost.value_or(0);
            offerFreePlay(a, p->mate, "Colaboração", FreeRule{CardType::Spell, cost, cost, true});
        };
        scripts.add(413, std::move(s));
    }
    {   // 414 Communication: "The first time you or your teammate plays a Rainbow Spell with cost 0 during their turn, the other teammate may copy it and may
        //  choose new targets."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Teamwork || e.kind != ScriptEvent::Kind::CardPlayed || !e.card || e.card->cost.value_or(0) != 0) return;
            const auto p = rainbowSpellPlayed(a, src, e, 414);
            if (!p) return;
            const int mate = p->mate;
            const Card spell = p->spell;
            const std::vector<Target> original = p->targets;
            a.pick(mate, "Comunicação: " + a.name(mate) + " pode copiar " + spell.displayName() + " e escolher novos alvos", {PickOption{"Copiar " + spell.displayName(), spell.id, 6}},
                   [mate, spell, original](Access& x, int) { copyTargets(x, mate, spell, original, {}); }, true);
        };
        scripts.add(414, std::move(s));
    }
}

void registerHeroes(CardScripts& scripts) {
    {   // 315 Doubles Jake: "Once during your turn, when a Creature you control damages an opponent, you may deal 1 damage to target Creature in one of your Lanes."
        CardScript s;
        s.heroCanUse = [](const Game&, int) {
            return ActionResult{false, "passiva: quando uma criatura sua causa dano a um oponente no seu turno, você pode causar 1 de dano a uma criatura sua (1 vez por turno)"};
        };
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Hero || e.kind != ScriptEvent::Kind::PlayerDamaged || e.amount <= 0) return;
            const int me = src.side;
            if (a.active() != me || e.other != me || !laneOk(e.otherLane) || !a.opponents(me, e.side)) return;   // a Creature you control damages an opponent, in your turn
            if (a.player(me).heroUsedThisTurn) return;                                                         // once during your turn
            offerSelfDamage(a, me, "Doubles Jake", [me](Access& x) {
                x.player(me).heroUsedThisTurn = true;
                x.emit(GameEvent::Type::Hero, me, -1, 0);
            });
        };
        scripts.add(315, std::move(s));
    }
    {   // 316 Charlie: "Once during your turn, you may move a Creature you control to an adjacent empty Landscape."
        CardScript s;
        auto moves = [](const Game& g, int side) {
            std::vector<std::pair<int, int>> out;
            for (int lane = 0; lane < kLanes; ++lane) {
                if (!g.player(side).lanes[us(lane)].creature) continue;
                for (const int to : {lane - 1, lane + 1}) if (laneOk(to) && !g.player(side).lanes[us(to)].creature) out.push_back({lane, to});
            }
            return out;
        };
        s.heroCanUse = [moves](const Game& g, int side) {
            if (g.player(side).tags.count("_charlieNo") && g.player(side).tags.at("_charlieNo") >= 100 * g.turnNumber() + 3) return ActionResult{false, "você já recusou o movimento neste turno"};
            if (moves(g, side).empty()) return ActionResult{false, "nenhuma criatura sua tem um terreno adjacente vazio"};
            return ActionResult{true, "ok"};
        };
        s.heroUse = [moves](Access& a, int side, const std::vector<Target>&) {
            const auto pairs = moves(a.g, side);
            std::vector<PickOption> options;
            for (const auto& [from, to] : pairs) {
                const LanePosition now = a.opposingLane(side, from), next = a.opposingLane(side, to);
                const bool nowBlocked = a.alive(now.side) && a.lane(now.side, now.lane).creature;
                const bool nextBlocked = a.alive(next.side) && a.lane(next.side, next.lane).creature;
                options.push_back(PickOption{"Mover " + a.lane(side, from).creature->displayName() + ": " + laneText(from) + " -> " + laneText(to),
                                             a.lane(side, from).creature->id, (nowBlocked && !nextBlocked && !a.lane(side, from).exhausted) ? 6 : -1});
            }
            a.pick(side, "Charlie: mova uma criatura sua para um terreno adjacente vazio", options,
                   [side, pairs](Access& x, int i) {
                       const auto [from, to] = pairs[us(i)];
                       if (!x.lane(side, from).creature || x.lane(side, to).creature) return;
                       x.say("Charlie: " + x.lane(side, from).creature->displayName() + " muda da " + laneText(from) + " para a " + laneText(to) + ".");
                       x.moveCreature(side, from, to);
                   },
                   true,
                   [side](Access& x) {   // declined: the Hero was not used (a few refusals per turn, so a bot cannot loop on it)
                       x.player(side).heroUsedThisTurn = false;
                       int& no = x.player(side).tags["_charlieNo"];
                       no = (no / 100 == x.turn()) ? no + 1 : 100 * x.turn() + 1;
                   });
        };
        scripts.add(316, std::move(s));
    }
}

// ---------------------------------------------------------------- ordinary cards: Creatures
bool self(const ScriptSource& src, const ScriptEvent& e) { return src.where == ScriptSource::Where::Creature && e.side == src.side && e.lane == src.lane; }

// The Lane a Creature that changed Lanes ended in (LaneChanged: `other` is set only when it changed player).
bool arrivedHere(const ScriptSource& src, const ScriptEvent& e) {
    return src.where == ScriptSource::Where::Creature && e.kind == ScriptEvent::Kind::LaneChanged && (e.other >= 0 ? e.other : e.side) == src.side && e.otherLane == src.lane;
}

int ownLandscapes(const Game& g, int side, LandscapeType t) {
    int n = 0;
    for (int i = 0; i < kLanes; ++i) if (!g.player(side).lanes[us(i)].faceDown && g.player(side).landscapes[us(i)] == t) ++n;
    return n;
}

// "Your Creature in this Lane" of a Building, and Knit Kitty (371), which "is affected by Buildings on adjacent Landscapes".
bool buildingAffects(const Game& g, int srcSide, int srcLane, int side, int lane) {
    if (side != srcSide || !laneOk(lane)) return false;
    if (lane == srcLane) return true;
    const Lane& l = g.player(side).lanes[us(lane)];
    return adjacent(lane, srcLane) && l.creature && l.creature->id == 371;
}

// A Creature that "has 4 or more damage on it" (the plush Creatures).
bool hurt(const Game& g, int side, int lane) { return g.player(side).lanes[us(lane)].damage >= 4; }

void pyromancerPlaced(Access& a, int side, int lane) {
    std::vector<std::pair<int, int>> where;
    std::vector<PickOption> options;
    const LanePosition o = a.opposingLane(side, lane);
    if (a.alive(o.side) && a.lane(o.side, o.lane).creature) {
        where.push_back({o.side, o.lane});
        options.push_back(PickOption{"2 de dano em " + creatureLabel(a.g, side, o.side, o.lane), a.lane(o.side, o.lane).creature->id, 8});
    }
    where.push_back({side, lane});
    options.push_back(PickOption{"2 de dano no próprio Piromante", a.lane(side, lane).creature->id, -50});
    a.pick(side, "Piromante: causar 2 de dano a uma criatura desta faixa?", options,
           [side, where](Access& x, int i) {
               const auto [s, l] = where[us(i)];
               if (x.lane(s, l).creature) x.damageCreature(s, l, 2, side);
           },
           true);
}

// "If it leaves play during your Fight Phase, you may put it into your hand / on top of your deck" (Trained / Young ZebraCorn Husker).
void huskerLeaves(Access& a, int side, const Card& card, bool toHand) {
    if (a.phase() != Phase::Fight || a.active() != side) return;
    const int owner = card.owner >= 0 ? card.owner : side;
    const auto& discard = a.player(owner).discard;
    if (discard.empty() || discard.back().id != card.id) return;   // it did not go to the discard pile
    const int id = card.id;
    a.pick(side, card.displayName() + ": colocar na " + (toHand ? "mão?" : "topo do baralho?"), {PickOption{toHand ? "Colocar na mão" : "Colocar no topo do baralho", id, 8}},
           [side, owner, id, toHand](Access& x, int) {
               auto& pile = x.player(owner).discard;
               for (std::size_t i = pile.size(); i-- > 0;) {
                   if (pile[i].id != id) continue;
                   Card c = pile[i];
                   pile.erase(pile.begin() + static_cast<std::ptrdiff_t>(i));
                   x.say(c.displayName() + (toHand ? " volta para a mão." : " vai para o topo do baralho."));
                   if (toHand) x.player(side).hand.push_back(c);
                   else x.player(owner).deck.push_back(c);
                   return;
               }
           },
           true);
}

void registerCreatures(CardScripts& scripts) {
    {   // 336 The Barrel: "The Barrel has +1 ATK and +1 DEF for each other The Barrel in play."
        CardScript s;
        s.statSelf = [](const Game& g, int side, int lane, bool) {
            int n = 0;
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat)) continue;
                for (int l = 0; l < kLanes; ++l) {
                    const auto& c = g.player(seat).lanes[us(l)].creature;
                    if (c && c->id == 336 && !(seat == side && l == lane)) ++n;
                }
            }
            return n;
        };
        scripts.add(336, std::move(s));
    }
    {   // 337 Aeromancer: "When Aeromancer enters play, you may swap the positions of 2 Creatures target player controls." (rulebook p.10: simultaneous, control stays)
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::Player, std::nullopt, "Aeromante: escolha o jogador cujas criaturas podem trocar de lugar"}}; };
        s.onEnter = [](Access& a, int side, int, bool, const std::vector<Target>& targets) {
            if (targets.empty() || !a.alive(targets.front().side)) return;
            const int victim = targets.front().side;
            std::vector<std::pair<int, int>> pairs;
            std::vector<PickOption> options;
            for (int i = 0; i < kLanes; ++i)
                for (int j = i + 1; j < kLanes; ++j) {
                    if (!a.lane(victim, i).creature || !a.lane(victim, j).creature) continue;
                    pairs.push_back({i, j});
                    options.push_back(PickOption{"Trocar " + creatureLabel(a.g, side, victim, i) + " com " + creatureLabel(a.g, side, victim, j), a.lane(victim, i).creature->id, -1});
                }
            if (options.empty()) return;
            a.pick(side, "Aeromante: trocar duas criaturas de " + a.name(victim) + " de lugar?", options,
                   [victim, pairs](Access& x, int k) {
                       const auto [i, j] = pairs[us(k)];
                       if (x.lane(victim, i).creature && x.lane(victim, j).creature) x.swapCreatures(victim, i, j);
                   },
                   true);
        };
        scripts.add(337, std::move(s));
    }
    {   // 338 Biomancer: "Whenever one of your Creatures changes Lanes, heal 2 damage from Biomancer."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::LaneChanged) return;
            if ((e.other >= 0 ? e.other : e.side) == src.side) a.healCreature(src.side, src.lane, 2);
        };
        scripts.add(338, std::move(s));
    }
    {   // 339 Chronomancer: "Each time Chronomancer changes Lanes, gain 1 action."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (!arrivedHere(src, e) || a.active() != src.side) return;   // actions only exist in the controller's turn
            a.say("Cronomante muda de faixa: " + a.name(src.side) + " ganha 1 Ação.");
            a.actionsLeft() += 1;
        };
        scripts.add(339, std::move(s));
    }
    {   // 340 Geomancer: "At the start of your turn, you may move Geomancer to an empty Landscape you control."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side) return;
            std::vector<int> lanes;
            std::vector<PickOption> options;
            for (int to = 0; to < kLanes; ++to) {
                if (a.lane(src.side, to).creature) continue;
                const LanePosition o = a.opposingLane(src.side, to);
                lanes.push_back(to);
                options.push_back(PickOption{"Mover para a " + laneText(to), a.lane(src.side, src.lane).creature->id, (a.alive(o.side) && !a.lane(o.side, o.lane).creature) ? 3 : -1});
            }
            if (options.empty()) return;
            const int side = src.side, from = src.lane;
            a.pick(side, "Geomante: mover para um terreno vazio seu?", options,
                   [side, from, lanes](Access& x, int i) {
                       const auto& c = x.lane(side, from).creature;
                       if (c && c->id == 340 && !x.lane(side, lanes[us(i)]).creature) x.moveCreature(side, from, lanes[us(i)]);
                   },
                   true);
        };
        scripts.add(340, std::move(s));
    }
    {   // 341 Hydromancer: "When Hydromancer enters play, you may reveal cards from the top of your deck until you reveal a teamwork card, then play it for free.
        //  Shuffle the other revealed cards into your deck."
        CardScript s;
        s.onEnter = [](Access& a, int side, int, bool, const std::vector<Target>&) {
            if (a.player(side).deck.empty()) return;
            a.pick(side, "Hidromante: revelar cartas do baralho até achar uma carta Teamwork?", {PickOption{"Revelar", 341, 5}},
                   [side](Access& x, int) {
                       Player& p = x.player(side);
                       std::vector<Card> revealed;
                       std::optional<Card> found;
                       while (!p.deck.empty() && !found) {
                           Card c = p.deck.back();
                           p.deck.pop_back();
                           x.say(p.name + " revela " + c.displayName() + ".");
                           if (c.type == CardType::Teamwork) found = c;
                           else revealed.push_back(c);
                       }
                       if (found && !x.meetsRequirement(side, *found, found->cost.value_or(0))) {   // "for free" still needs the Landscapes (rulebook p.9)
                           x.say(found->displayName() + " não pode ser jogada: faltam terrenos.");
                           revealed.push_back(*found);
                           found.reset();
                       }
                       for (Card& c : revealed) p.deck.push_back(std::move(c));
                       x.shuffleDeck(side);
                       if (found) {
                           x.say(p.name + " joga " + found->displayName() + " de graça.");
                           x.putIntoPlay(side, *found, 0, {}, false);
                       }
                   },
                   true);
        };
        scripts.add(341, std::move(s));
    }
    {   // 342 Necromancer: "Whenever one of your Creatures leaves play, you may move Necromancer to that Creature's empty Landscape."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::CreatureLeft || e.side != src.side || e.amount == 1) return;   // replaced: the Lane is not empty
            if (e.lane == src.lane || !laneOk(e.lane) || a.lane(src.side, e.lane).creature) return;
            const LanePosition o = a.opposingLane(src.side, e.lane);
            const int side = src.side, from = src.lane, to = e.lane;
            a.pick(side, "Necromante: mover para a " + laneText(to) + " (terreno vazio)?", {PickOption{"Mover para a " + laneText(to), 342, (a.alive(o.side) && !a.lane(o.side, o.lane).creature) ? 3 : -1}},
                   [side, from, to](Access& x, int) {
                       const auto& c = x.lane(side, from).creature;
                       if (c && c->id == 342 && !x.lane(side, to).creature) x.moveCreature(side, from, to);
                   },
                   true);
        };
        scripts.add(342, std::move(s));
    }
    {   // 343 Pyromancer: "Whenever Pyromancer is placed onto an empty Landscape, you may deal 2 damage to target Creature in that Lane. Pay 1 action >>> Move
        //  Pyromancer to an empty Landscape you control."   (placed = enters play without replacing, or is moved: the destination is empty by definition)
        CardScript s;
        s.activation = ScriptActivation{false, 0, 0, 1};
        s.activatedSpecs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::EmptyFriendlyLane, std::nullopt, "Piromante: escolha o terreno vazio para onde ele vai"}}; };
        s.activate = [](Access& a, int side, int lane, bool, const std::vector<Target>& targets) {
            if (!targets.empty() && a.lane(side, lane).creature && !a.lane(side, targets.front().lane).creature) a.moveCreature(side, lane, targets.front().lane);
        };
        s.botWantsActivation = [](const Game&, int, int, bool) { return false; };
        s.onEnter = [](Access& a, int side, int lane, bool, const std::vector<Target>&) {
            if (!a.enteredByReplacing()) pyromancerPlaced(a, side, lane);
        };
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (arrivedHere(src, e)) pyromancerPlaced(a, src.side, src.lane);
        };
        scripts.add(343, std::move(s));
    }
    {   // 344 Robomancer: "+1 ATK for each Creature that changed Lanes during your turn."  (counted in its controller's turn; the engine keeps Lane::tags["_moved"] = turn)
        CardScript s;
        s.statSelf = [](const Game& g, int side, int, bool wantAtk) {
            if (!wantAtk || g.activePlayer() != side) return 0;
            int n = 0;
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat)) continue;
                for (const Lane& l : g.player(seat).lanes) {
                    const auto it = l.tags.find("_moved");
                    if (l.creature && it != l.tags.end() && it->second == g.turnNumber()) ++n;
                }
            }
            return n;
        };
        scripts.add(344, std::move(s));
    }
    {   // 345 Feedman: "When Feedman enters play the next Creature you play this turn costs 1 less to play."   (lingering: the discount outlives Feedman)
        CardScript s;
        s.lingering = true;
        s.onEnter = [](Access& a, int side, int, bool, const std::vector<Target>&) {
            Player& p = a.player(side);
            if (p.tags["_feedT"] != a.turn()) {
                p.tags["_feedT"] = a.turn();
                p.tags["_feed"] = 0;
            }
            ++p.tags["_feed"];
            ++p.tags["_feedSkip"];   // the CardPlayed of this very Feedman must not use up its own discount
            a.say("Feedman: a próxima criatura de " + p.name + " neste turno custa 1 a menos.");
        };
        s.costReduction = [](const Game& g, const ScriptSource& src, int player, const Card& card) {
            if (src.card != nullptr || card.type != CardType::Creature) return 0;   // only the lingering call, once
            const auto& tags = g.player(player).tags;
            const auto t = tags.find("_feedT"), n = tags.find("_feed");
            return (t != tags.end() && n != tags.end() && t->second == g.turnNumber()) ? n->second : 0;
        };
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.card != nullptr || e.kind != ScriptEvent::Kind::CardPlayed || !e.card || e.card->type != CardType::Creature) return;
            Player& p = a.player(e.side);
            if (p.tags["_feedSkip"] > 0) {
                --p.tags["_feedSkip"];
                return;
            }
            p.tags["_feed"] = 0;   // the next Creature was played: the discount is used
        };
        scripts.add(345, std::move(s));
    }
    // 346 Green ZebraCorn / 347 Grizzled ZebraCorn: "When X attacks, immediately deal 1 / 2 damage to target opponent." (resolved before Fight damage, rulebook p.10;
    // in 2x2 both opponents share the HP, so "target opponent" is the one in front of the attacker.)
    for (const auto& [id, amount] : {std::pair<int, int>{346, 1}, std::pair<int, int>{347, 2}}) {
        CardScript s;
        const int n = amount;
        s.onEvent = [n](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::AttackDeclared || !self(src, e)) return;
            a.say(a.lane(src.side, src.lane).creature->displayName() + " ataca: " + std::to_string(n) + " de dano imediato no oponente.");
            a.damagePlayer(a.opponentOf(src.side, src.lane), n, src.side);
        };
        scripts.add(id, std::move(s));
    }
    {   // 348 King Baby: "FLOOP and pay 1 action >>> Deal 1 damage to target Creature for each Cornfield Landscape you control."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activatedSpecs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Rei Bebê: escolha a criatura que recebe 1 de dano por Milharal seu"}}; };
        s.activate = [](Access& a, int side, int, bool, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            a.damageCreature(targets.front().side, targets.front().lane, ownLandscapes(a.g, side, LandscapeType::Cornfield), side);
        };
        scripts.add(348, std::move(s));
    }
    {   // 349 Shielded ZebraCorn: "When Shielded ZebraCorn attacks, you may immediately heal 1 damage from an adjacent Creature."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::AttackDeclared || !self(src, e)) return;
            std::vector<int> lanes;
            std::vector<PickOption> options;
            for (const int l : {src.lane - 1, src.lane + 1}) {
                if (!laneOk(l) || !a.lane(src.side, l).creature || a.lane(src.side, l).damage <= 0) continue;
                lanes.push_back(l);
                options.push_back(PickOption{"Curar 1 de " + creatureLabel(a.g, src.side, src.side, l), a.lane(src.side, l).creature->id, 5 + a.lane(src.side, l).damage});
            }
            if (options.empty()) return;
            const int side = src.side;
            a.pick(side, "ZebraCorn Blindado: curar 1 de dano de uma criatura adjacente?", options, [side, lanes](Access& x, int i) { x.healCreature(side, lanes[us(i)], 1); }, true);
        };
        scripts.add(349, std::move(s));
    }
    {   // 350 Spiked ZebraCorn: "When Spiked ZebraCorn attacks, immediately deal 1 damage to each opposing Creature in adjacent Lanes."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::AttackDeclared || !self(src, e)) return;
            for (const int l : {src.lane - 1, src.lane + 1}) {
                if (!laneOk(l)) continue;
                const LanePosition o = a.opposingLane(src.side, l);
                if (a.alive(o.side) && a.lane(o.side, o.lane).creature) a.damageCreature(o.side, o.lane, 1, src.side);
            }
        };
        scripts.add(350, std::move(s));
    }
    {   // 351 Trained ZebraCorn Husker: "+1 ATK for each Teamwork card your team controls. If Trained ZebraCorn Husker leaves play during your Fight Phase, you may put it into your hand."
        CardScript s;
        s.statSelf = [](const Game& g, int side, int, bool wantAtk) { return wantAtk ? teamworkCards(g, side) : 0; };
        s.onLeave = [](Access& a, int side, int, const Card& card) { huskerLeaves(a, side, card, true); };
        scripts.add(351, std::move(s));
    }
    {   // 352 Young ZebraCorn Husker: "If Young ZebraCorn Husker leaves play during your Fight Phase, you may put it on top of your deck."
        CardScript s;
        s.onLeave = [](Access& a, int side, int, const Card& card) { huskerLeaves(a, side, card, false); };
        scripts.add(352, std::move(s));
    }
    {   // 365 Adorabunny: "At the start of your turn, if Adorabunny has 4 or more damage on it, deal 3 damage to target opponent."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || !hurt(a.g, src.side, src.lane)) return;
            a.say("Adorabunny: 3 de dano no oponente.");
            a.damagePlayer(a.opponentOf(src.side, src.lane), 3, src.side);
        };
        scripts.add(365, std::move(s));
    }
    {   // 367 Endearing Elephant: "Whenever Endearing Elephant is targeted by an opponent's Spell, deal 2 damage to target opponent."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::SpellCast || !e.targets || !a.opponents(src.side, e.side)) return;
            for (const Target& t : *e.targets) {
                if (t.isPlayer || t.isLandscape || t.isBuilding || t.side != src.side || t.lane != src.lane) continue;
                a.say("Elefante Cativante foi alvo de uma magia: 2 de dano em " + a.name(e.side) + ".");
                a.damagePlayer(e.side, 2, src.side);
                return;
            }
        };
        scripts.add(367, std::move(s));
    }
    {   // 368 Fluffy Fox: "While Fluffy Fox has 4 or more damage on it, it ignores the first 2 damage dealt to it by opposing Creatures."  (each time an opposing
        //  Creature deals damage to it, the first 2 points are ignored)
        CardScript s;
        s.damageModifier = [](const Game& g, const ScriptSource& src, int victimSide, int victimLane, int amount) {
            if (src.where != ScriptSource::Where::Creature || victimSide != src.side || victimLane != src.lane || !hurt(g, src.side, src.lane)) return amount;
            const Game::DamageSource from = g.damageSource();
            const bool byCreature = from.kind == Game::DamageSource::Kind::CreatureAbility || from.kind == Game::DamageSource::Kind::Combat;
            return byCreature && g.opponents(src.side, from.side) ? std::max(0, amount - 2) : amount;
        };
        scripts.add(368, std::move(s));
    }
    // 369 Giddy Giraffe / 370 Huggable Hedgehog: "While X has 4 or more damage on it, it targets your opponent instead of the opposing Creature." (rulebook p.10: instead of
    // dealing attacking or defending Fight damage to opposing Creatures, they deal it to that Creature's controller)
    for (const int id : {369, 370}) {
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (e.kind != ScriptEvent::Kind::AttackDeclared || !self(src, e) || !hurt(a.g, src.side, src.lane)) return;
            a.redirectAttackToPlayer();
        };
        s.redirectsDefense = [](const Game& g, int side, int lane) { return hurt(g, side, lane); };
        scripts.add(id, std::move(s));
    }
    {   // 371 Knit Kitty: "Knit Kitty is affected by Buildings on adjacent Landscapes."  The Buildings of this group list it in buildingAffects(); it has no text of its own.
        scripts.add(371, CardScript{});
    }
    {   // 372 Loveable Lamb: "At the start of your turn, if Loveable Lamb has 4 or more damage on it, deal 2 damage to the opposing Creature in this Lane."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || !hurt(a.g, src.side, src.lane)) return;
            const LanePosition o = a.opposingLane(src.side, src.lane);
            if (a.alive(o.side) && a.lane(o.side, o.lane).creature) a.damageCreature(o.side, o.lane, 2, src.side);
        };
        scripts.add(372, std::move(s));
    }
    {   // 373 Overstuffed Orangutan: "While Overstuffed Orangutan has 4 or more damage on it, its ATK value is doubled."
        CardScript s;
        s.doublesAttack = [](const Game& g, int side, int lane) { return hurt(g, side, lane); };
        scripts.add(373, std::move(s));
    }
    {   // 374 Patched Puppy: "Deal 3 damage to Patched Puppy >>> Patched Puppy has +2 ATK this turn."
        CardScript s;
        s.activation = ScriptActivation{false, 0, 0, 0};
        s.activate = [](Access& a, int side, int lane, bool, const std::vector<Target>&) {
            a.damageCreature(side, lane, 3, side);
            if (a.lane(side, lane).creature && a.lane(side, lane).damage < a.effectiveDefense(side, lane)) a.buffThisTurn(side, lane, 2);
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) { return g.player(self).lanes[us(lane)].damage + 3 + 2 < g.effectiveDefense(self, lane) && !g.openingRestricted(); };
        scripts.add(374, std::move(s));
    }
    {   // 375 Sewn Sloth: "Each adjacent Creature has +1 ATK. If Sewn Sloth has 4 or more damage on it, each adjacent Creature has +2 ATK instead."
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
            if (!wantAtk || side != src.side || !adjacent(lane, src.lane)) return 0;
            return hurt(g, src.side, src.lane) ? 2 : 1;
        };
        scripts.add(375, std::move(s));
    }
    {   // 376 Stitched Squirrel: "At the start of your turn, if Stitched Squirrel has 4 or more damage on it, destroy the opposing Building in this Lane."
        CardScript s;
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.where != ScriptSource::Where::Creature || e.kind != ScriptEvent::Kind::TurnStarted || e.side != src.side || !hurt(a.g, src.side, src.lane)) return;
            const LanePosition o = a.opposingLane(src.side, src.lane);
            if (a.alive(o.side) && a.lane(o.side, o.lane).building) {
                a.say("Esquilo Remendado destrói " + a.lane(o.side, o.lane).building->displayName() + ".");
                a.destroyBuilding(o.side, o.lane);
            }
        };
        scripts.add(376, std::move(s));
    }
}

// ---------------------------------------------------------------- ordinary cards: Spells
// "After playing this, you may put it into your teammate's hand." The Spell is in its owner's discard pile by the time the player answers.
void offerToTeammate(Access& a, int actor, const Card& spell) {
    const int mate = teammateOf(a.g, actor);
    if (mate < 0) return;
    const int id = spell.id;
    a.pick(actor, spell.displayName() + ": colocar na mão de " + a.name(mate) + "?", {PickOption{"Colocar na mão de " + a.name(mate), id, 6}},
           [actor, mate, id](Access& x, int) {
               auto& pile = x.player(actor).discard;
               for (std::size_t i = pile.size(); i-- > 0;) {
                   if (pile[i].id != id) continue;
                   Card c = pile[i];
                   pile.erase(pile.begin() + static_cast<std::ptrdiff_t>(i));
                   x.say(c.displayName() + " vai para a mão de " + x.name(mate) + ".");
                   x.player(mate).hand.push_back(c);
                   return;
               }
           },
           true);
}

// "Heal or deal N damage": the player decides. `then` runs after the effect.
void healOrDeal(Access& a, int chooser, int side, int lane, int amount, const std::string& title, std::function<void(Access&, bool)> then) {
    const bool mine = !a.opponents(chooser, side);
    a.pick(chooser, title + ": curar ou causar dano?",
           {PickOption{"Curar " + std::to_string(amount) + " de dano", -1, mine ? 6 : -1}, PickOption{"Causar " + std::to_string(amount) + " de dano", -1, mine ? -1 : 6}},
           [chooser, side, lane, amount, then](Access& x, int i) {
               if (x.lane(side, lane).creature) {
                   if (i == 0) x.healCreature(side, lane, amount);
                   else x.damageCreature(side, lane, amount, chooser);
               }
               if (then) then(x, i == 0);
           });
}

bool landscapesOk(const Game& g, int side, const Card& c) {   // "Free" still needs the Landscapes (rulebook p.9)
    const int cost = c.cost.value_or(0);
    int n = 0;
    for (int i = 0; i < kLanes; ++i) {
        const Lane& l = g.player(side).lanes[us(i)];
        if (!l.faceDown && (c.landscape == LandscapeType::Rainbow || g.player(side).landscapes[us(i)] == c.landscape)) ++n;
    }
    return cost <= 0 || n >= cost;
}

void tandemChoosePlayer(Access& a, int actor);

// One Creature `chooser` controls goes back to its owner's hand (Tandem Bike); `viaActor` then lets the caster choose another player.
void tandemBounce(Access& a, int chooser, bool viaActor, int actor) {
    std::vector<int> lanes;
    std::vector<PickOption> options;
    for (int lane = 0; lane < kLanes; ++lane) {
        if (!a.lane(chooser, lane).creature) continue;
        lanes.push_back(lane);
        options.push_back(PickOption{creatureLabel(a.g, chooser, chooser, lane), a.lane(chooser, lane).creature->id, -cardValue(*a.lane(chooser, lane).creature) + a.lane(chooser, lane).damage * 2});
    }
    if (options.empty()) {
        a.say("Bicicleta Dupla: " + a.name(chooser) + " não controla criaturas.");
        if (viaActor) tandemChoosePlayer(a, actor);
        return;
    }
    a.pick(chooser, "Bicicleta Dupla: escolha uma criatura sua para voltar à mão", options,
           [chooser, viaActor, actor, lanes](Access& x, int i) {
               if (x.lane(chooser, lanes[us(i)]).creature) x.returnToHand(chooser, lanes[us(i)]);
               if (viaActor) tandemChoosePlayer(x, actor);
           });
}

void tandemChoosePlayer(Access& a, int actor) {
    std::vector<int> seats;
    std::vector<PickOption> options;
    for (int seat = 0; seat < a.playerCount(); ++seat) {
        if (seat == actor || !a.alive(seat)) continue;
        seats.push_back(seat);
        options.push_back(PickOption{"Outro jogador: " + a.name(seat), -1, a.opponents(actor, seat) ? 10 : 0});
    }
    if (options.empty()) return;
    a.pick(actor, "Bicicleta Dupla: escolha outro jogador, que devolve uma criatura sua à mão", options,
           [seats](Access& x, int i) { tandemBounce(x, seats[us(i)], false, -1); });
}

// Convey Wisdom: put the top cards back one by one, the first picked ends on top.
void conveyStep(Access& a, int actor, int target, std::vector<Card> cards, std::vector<int> remaining, std::vector<int> order) {
    if (remaining.size() == 1) {
        order.push_back(remaining.front());
        remaining.clear();
    }
    if (remaining.empty()) {
        Player& p = a.player(target);
        for (std::size_t k = 0; k < order.size() && k < p.deck.size(); ++k) p.deck[p.deck.size() - 1 - k] = cards[us(order[k])];
        a.say("Transmitir Sabedoria: " + a.name(actor) + " reorganiza o topo do baralho de " + a.name(target) + ".");
        a.drawCards(actor, 1);
        return;
    }
    const bool own = !a.opponents(actor, target);
    std::vector<PickOption> options;
    for (const int k : remaining) options.push_back(PickOption{cards[us(k)].displayName(), cards[us(k)].id, own ? cardValue(cards[us(k)]) : -cardValue(cards[us(k)])});
    a.pick(actor, "Transmitir Sabedoria: escolha a carta que fica na posição " + std::to_string(order.size() + 1) + " (1 = topo)", options,
           [actor, target, cards, remaining, order](Access& x, int i) {
               auto rest = remaining;
               auto next = order;
               next.push_back(rest[us(i)]);
               rest.erase(rest.begin() + i);
               conveyStep(x, actor, target, cards, rest, next);
           });
}

// Patchwork: move one damage at a time between your Creatures until you stop; no Creature may hold more damage than its DEF.
void patchworkStep(Access& a, int actor) {
    struct Move { int from, to; };
    std::vector<Move> moves;
    std::vector<PickOption> options{PickOption{"Terminar a redistribuição", -1, 1}};
    for (int from = 0; from < kLanes; ++from) {
        if (!a.lane(actor, from).creature || a.lane(actor, from).damage <= 0) continue;
        for (int to = 0; to < kLanes; ++to) {
            if (to == from || !a.lane(actor, to).creature || a.lane(actor, to).damage + 1 > a.effectiveDefense(actor, to)) continue;
            moves.push_back({from, to});
            options.push_back(PickOption{"Mover 1 de dano de " + creatureLabel(a.g, actor, actor, from) + " para " + creatureLabel(a.g, actor, actor, to), a.lane(actor, to).creature->id, 0});
        }
    }
    if (moves.empty()) return;
    std::vector<std::pair<int, int>> pairs;
    for (const Move& m : moves) pairs.push_back({m.from, m.to});
    a.pick(actor, "Colcha de Retalhos: mova 1 de dano entre criaturas suas, ou termine", options, [actor, pairs](Access& x, int i) {
        if (i == 0) return;
        const auto [from, to] = pairs[us(i - 1)];
        if (!x.lane(actor, from).creature || !x.lane(actor, to).creature || x.lane(actor, from).damage <= 0) return;
        --x.lane(actor, from).damage;
        ++x.lane(actor, to).damage;
        x.emit(GameEvent::Type::Heal, actor, from, 1);
        x.emit(GameEvent::Type::Damage, actor, to, 1);
        patchworkStep(x, actor);
    });
}

bool nameInPlay(const Game& g, const std::string& name) {
    for (int seat = 0; seat < g.playerCount(); ++seat) {
        if (!g.alive(seat)) continue;
        for (const Lane& l : g.player(seat).lanes) if ((l.creature && l.creature->name == name) || (l.building && l.building->name == name)) return true;
    }
    return false;
}

void registerSpells(CardScripts& scripts) {
    {   // 381 Clone: "Play your next Creature or Building for free if a Creature or Building with that name is in play."  (lingering: it waits for that next card)
        CardScript s;
        s.lingering = true;
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>&) {
            a.player(actor).tags["_clone"] = 1;
            a.say("Clone: a próxima criatura ou construção de " + a.name(actor) + " é de graça se houver uma com o mesmo nome em jogo.");
        };
        s.costReduction = [](const Game& g, const ScriptSource& src, int player, const Card& card) {
            if (src.card != nullptr || (card.type != CardType::Creature && card.type != CardType::Building)) return 0;
            const auto& tags = g.player(player).tags;
            const auto it = tags.find("_clone");
            return (it != tags.end() && it->second > 0 && nameInPlay(g, card.name)) ? card.cost.value_or(0) : 0;
        };
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.card != nullptr || e.kind != ScriptEvent::Kind::CardPlayed || !e.card || (e.card->type != CardType::Creature && e.card->type != CardType::Building)) return;
            auto& tags = a.player(e.side).tags;
            if (tags["_clone"] > 0) tags["_clone"] = 0;   // that was the next one
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (const Card& c : g.player(self).hand)
                if ((c.type == CardType::Creature || c.type == CardType::Building) && c.cost.value_or(0) > 0 && nameInPlay(g, c.name)) return std::vector<Target>{};
            return std::nullopt;
        };
        scripts.add(381, std::move(s));
    }
    {   // 382 Extreme High Five: "Heal or deal 1 damage to target Creature. After playing this, you may put it into your teammate's hand."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Toca Aqui Extremo: escolha a criatura"}}; };
        s.spell = [](Access& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const Target t = targets.front();
            healOrDeal(a, actor, t.side, t.lane, 1, "Toca Aqui Extremo", [actor, card](Access& x, bool) { offerToTeammate(x, actor, card); });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int lane = 0; lane < kLanes; ++lane)
                if (g.player(self).lanes[us(lane)].creature && g.player(self).lanes[us(lane)].damage > 0) {
                    Target t;
                    t.side = self;
                    t.lane = lane;
                    return std::vector<Target>{t};
                }
            return std::nullopt;
        };
        scripts.add(382, std::move(s));
    }
    {   // 383 Royal Revelry: "If target Creature you control deals 1 or more damage to an opponent this turn, deal 2 damage to that opponent. After playing this, you
        //  may put it into your teammate's hand."   (lingering for the rest of the turn; the Creature is marked in its Lane tags)
        CardScript s;
        s.lingering = true;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Festança Real: escolha uma criatura sua"}}; };
        s.spell = [](Access& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            a.lane(targets.front().side, targets.front().lane).tags["_revelry"] = a.turn();
            a.say("Festança Real: se " + a.lane(targets.front().side, targets.front().lane).creature->displayName() + " causar dano a um oponente neste turno, ele sofre 2 de dano a mais.");
            offerToTeammate(a, actor, card);
        };
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.card != nullptr || e.kind != ScriptEvent::Kind::PlayerDamaged || e.amount <= 0 || e.other < 0 || !laneOk(e.otherLane)) return;
            Lane& l = a.lane(e.other, e.otherLane);
            const auto it = l.tags.find("_revelry");
            if (!l.creature || it == l.tags.end() || it->second != a.turn() || !a.opponents(e.other, e.side)) return;
            l.tags.erase(it);   // only once
            a.say("Festança Real: " + a.name(e.side) + " sofre 2 de dano a mais.");
            a.damagePlayer(e.side, 2, e.other);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int lane = 0; lane < kLanes; ++lane) {
                const Lane& l = g.player(self).lanes[us(lane)];
                const LanePosition o = g.opposingLane(self, lane);
                if (l.creature && !l.exhausted && g.alive(o.side) && !g.player(o.side).lanes[us(o.lane)].creature && !g.openingRestricted()) {
                    Target t;
                    t.side = self;
                    t.lane = lane;
                    return std::vector<Target>{t};
                }
            }
            return std::nullopt;
        };
        scripts.add(383, std::move(s));
    }
    {   // 384 Family Gathering: "Choose another player and a Landscape you control. Draw a card for each of their Creatures that match that Landscape type."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::OtherPlayer, std::nullopt, "Reunião de Família: escolha outro jogador"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const int other = targets.front().side;
            std::vector<LandscapeType> types;
            std::vector<PickOption> options;
            for (int i = 0; i < kLanes; ++i) {
                const LandscapeType t = a.player(actor).landscapes[us(i)];
                if (a.lane(actor, i).faceDown || std::find(types.begin(), types.end(), t) != types.end()) continue;
                int n = 0;
                for (int l = 0; l < kLanes; ++l) if (a.lane(other, l).creature && a.lane(other, l).creature->landscape == t) ++n;
                types.push_back(t);
                options.push_back(PickOption{std::string(ptName(t)) + ": " + std::to_string(n) + " criatura(s) de " + a.name(other), -1, n});
            }
            if (options.empty()) return;
            a.pick(actor, "Reunião de Família: escolha um terreno seu", options, [actor, other, types](Access& x, int i) {
                int n = 0;
                for (int l = 0; l < kLanes; ++l) if (x.lane(other, l).creature && x.lane(other, l).creature->landscape == types[us(i)]) ++n;
                x.say("Reunião de Família: " + std::to_string(n) + " criatura(s) de " + x.name(other) + " combinam com " + ptName(types[us(i)]) + ".");
                x.drawCards(actor, n);
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (seat == self || !g.alive(seat)) continue;
                for (const Lane& l : g.player(seat).lanes) {
                    if (!l.creature) continue;
                    for (int i = 0; i < kLanes; ++i)
                        if (!g.player(self).lanes[us(i)].faceDown && g.player(self).landscapes[us(i)] == l.creature->landscape) {
                            Target t;
                            t.side = seat;
                            t.isPlayer = true;
                            return std::vector<Target>{t};
                        }
                }
            }
            return std::nullopt;
        };
        scripts.add(384, std::move(s));
    }
    {   // 385 Enchanted Celebration: "Move target Creature to an adjacent empty Landscape its owner controls. After playing this, you may put it into your teammate's hand."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Celebração Encantada: escolha a criatura que muda de terreno"}}; };
        s.spell = [](Access& a, const Card& card, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const Target t = targets.front();
            std::vector<int> lanes;
            std::vector<PickOption> options;
            if (a.lane(t.side, t.lane).creature) {
                for (const int to : {t.lane - 1, t.lane + 1}) {
                    if (!laneOk(to) || a.lane(t.side, to).creature) continue;
                    lanes.push_back(to);
                    options.push_back(PickOption{"Mover para a " + laneText(to), a.lane(t.side, t.lane).creature->id, a.opponents(actor, t.side) ? 1 : 0});
                }
            }
            if (options.empty()) {
                a.say("Celebração Encantada: não há terreno adjacente vazio.");
                offerToTeammate(a, actor, card);
                return;
            }
            a.pick(actor, "Celebração Encantada: para onde vai a criatura?", options, [t, lanes, actor, card](Access& x, int i) {
                if (x.lane(t.side, t.lane).creature && !x.lane(t.side, lanes[us(i)]).creature) x.moveCreature(t.side, t.lane, lanes[us(i)]);
                offerToTeammate(x, actor, card);
            });
        };
        scripts.add(385, std::move(s));
    }
    {   // 386 Tandem Bike: "Choose a Creature you control and put it into its owner's hand. Then choose another player. That player chooses a Creature they control
        //  and puts it into its owner's hand."
        CardScript s;
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>&) { tandemBounce(a, actor, true, actor); };
        scripts.add(386, std::move(s));
    }
    {   // 387 Firm Handshake: "Deal 5 damage to yourself and target opponent."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::OpposingPlayer, std::nullopt, "Aperto de Mão Firme: escolha o oponente"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            a.damagePlayer(actor, 5, actor);
            a.damagePlayer(targets.front().side, 5, actor);
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int seat = 0; seat < g.playerCount(); ++seat) {
                if (!g.alive(seat) || !g.opponents(self, seat)) continue;
                if (g.player(self).hp > 12 && g.player(self).hp >= g.player(seat).hp) {
                    Target t;
                    t.side = seat;
                    t.isPlayer = true;
                    return std::vector<Target>{t};
                }
            }
            return std::nullopt;
        };
        scripts.add(387, std::move(s));
    }
    {   // 393 Convey Wisdom: "Look at the top 4 cards of target player's deck and put them back in any order. Then draw a card."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::Player, std::nullopt, "Transmitir Sabedoria: escolha o jogador cujo baralho será olhado"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const int target = targets.front().side;
            const Player& p = a.player(target);
            std::vector<Card> cards;
            std::vector<int> remaining;
            for (std::size_t k = 0; k < 4 && k < p.deck.size(); ++k) {
                remaining.push_back(static_cast<int>(k));
                cards.push_back(p.deck[p.deck.size() - 1 - k]);
            }
            conveyStep(a, actor, target, cards, remaining, {});
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            if (g.player(self).deck.size() < 2) return std::nullopt;
            Target t;
            t.side = self;
            t.isPlayer = true;
            return std::vector<Target>{t};
        };
        scripts.add(393, std::move(s));
    }
    {   // 394 Redirect Danger: "Move up to 3 damage on one of your Creatures to the opposing Creature in its Lane."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Redirecionar Perigo: escolha uma criatura sua com dano"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty()) return;
            const int lane = targets.front().lane;
            const LanePosition o = a.opposingLane(actor, lane);
            const int max = std::min(3, a.lane(actor, lane).damage);
            if (!a.lane(actor, lane).creature || max <= 0 || !a.alive(o.side) || !a.lane(o.side, o.lane).creature) {
                a.say("Redirecionar Perigo: não há dano para mover ou criatura na frente.");
                return;
            }
            std::vector<PickOption> options;
            for (int n = max; n >= 1; --n) options.push_back(PickOption{"Mover " + std::to_string(n) + " de dano", -1, n});
            a.pick(actor, "Redirecionar Perigo: quanto dano mover?", options, [actor, lane, o, max](Access& x, int i) {
                const int n = max - i;
                if (!x.lane(actor, lane).creature || !x.lane(o.side, o.lane).creature) return;
                x.lane(actor, lane).damage -= std::min(n, x.lane(actor, lane).damage);
                x.lane(o.side, o.lane).damage += n;
                x.emit(GameEvent::Type::Heal, actor, lane, n);
                x.emit(GameEvent::Type::Damage, o.side, o.lane, n);
                x.say("Redirecionar Perigo: " + std::to_string(n) + " de dano passa para " + x.lane(o.side, o.lane).creature->displayName() + ".");
            });
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int lane = 0; lane < kLanes; ++lane) {
                const Lane& l = g.player(self).lanes[us(lane)];
                const LanePosition o = g.opposingLane(self, lane);
                if (l.creature && l.damage >= 2 && g.alive(o.side) && g.player(o.side).lanes[us(o.lane)].creature) {
                    Target t;
                    t.side = self;
                    t.lane = lane;
                    return std::vector<Target>{t};
                }
            }
            return std::nullopt;
        };
        scripts.add(394, std::move(s));
    }
    {   // 395 Bale Out: "When target Creature attacks this turn, if it would leave play during the Fight Phase, remove all damage from it instead."
        //  (lingering: the Creature is marked, once it has attacked the engine asks replacesLeaving before it would leave play)
        CardScript s;
        s.lingering = true;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Bale Out: escolha a criatura"}}; };
        s.spell = [](Access& a, const Card&, int, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            a.lane(targets.front().side, targets.front().lane).tags["_baleT"] = a.turn();
            a.say("Bale Out: se " + a.lane(targets.front().side, targets.front().lane).creature->displayName() + " atacar neste turno, não sai de jogo na luta: perde todo o dano.");
        };
        s.onEvent = [](Access& a, const ScriptSource& src, const ScriptEvent& e) {
            if (src.card != nullptr || e.kind != ScriptEvent::Kind::AttackDeclared || !laneOk(e.lane)) return;
            Lane& l = a.lane(e.side, e.lane);
            const auto it = l.tags.find("_baleT");
            if (l.creature && it != l.tags.end() && it->second == a.turn()) l.tags["_baleOn"] = a.turn();   // it attacked
        };
        s.replacesLeaving = [](Access& a, int side, int lane) {
            Lane& l = a.lane(side, lane);
            const auto it = l.tags.find("_baleOn");
            if (!l.creature || it == l.tags.end() || it->second != a.turn() || a.phase() != Phase::Fight) return false;
            a.say("Bale Out: " + l.creature->displayName() + " perde todo o dano em vez de sair de jogo.");
            l.damage = 0;
            return true;
        };
        s.botSpell = [](const Game& g, int self, int) -> std::optional<std::vector<Target>> {
            for (int lane = 0; lane < kLanes; ++lane) {
                const Lane& l = g.player(self).lanes[us(lane)];
                if (l.creature && !l.exhausted && l.damage > 0 && !g.openingRestricted()) {
                    Target t;
                    t.side = self;
                    t.lane = lane;
                    return std::vector<Target>{t};
                }
            }
            return std::nullopt;
        };
        scripts.add(395, std::move(s));
    }
    {   // 396 Infinite Haymaker: "Deal damage to yourself equal to target Creature's remaining DEF, then destroy it."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::AnyCreature, std::nullopt, "Haymaker Infinito: escolha a criatura a destruir"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(targets.front().side, targets.front().lane).creature) return;
            const Target t = targets.front();
            const int remaining = std::max(0, a.effectiveDefense(t.side, t.lane) - a.lane(t.side, t.lane).damage);
            a.damagePlayer(actor, remaining, actor);
            a.destroyCreature(t.side, t.lane);
        };
        scripts.add(396, std::move(s));
    }
    {   // 401 Cuddle Puddle: "All Creatures deal damage equal to their ATK to the opposing Creature in their Lane. Friendly Creatures have +1 ATK."
        //  (the +1 ATK lasts this turn, for the Creatures in play when the Spell resolves)
        CardScript s;
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>&) {
            struct Hit { int side, lane, amount; };
            std::vector<Hit> hits;
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat)) continue;
                for (int lane = 0; lane < kLanes; ++lane) {
                    if (!a.lane(seat, lane).creature) continue;
                    const LanePosition o = a.opposingLane(seat, lane);
                    if (a.alive(o.side) && a.lane(o.side, o.lane).creature && a.effectiveAttack(seat, lane) > 0) hits.push_back({o.side, o.lane, a.effectiveAttack(seat, lane)});
                }
            }
            for (const Hit& h : hits) a.damageCreature(h.side, h.lane, h.amount, actor);
            for (int seat = 0; seat < a.playerCount(); ++seat) {
                if (!a.alive(seat) || a.opponents(actor, seat)) continue;
                for (int lane = 0; lane < kLanes; ++lane) if (a.lane(seat, lane).creature) a.buffThisTurn(seat, lane, 1);
            }
        };
        scripts.add(401, std::move(s));
    }
    {   // 402 Hug It Out: "Destroy target Creature you control, then destroy the opposing Creature in its Lane."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Abraço Resolve: escolha uma criatura sua"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(actor, targets.front().lane).creature) return;
            const int lane = targets.front().lane;
            const LanePosition o = a.opposingLane(actor, lane);
            a.destroyCreature(actor, lane);
            if (a.alive(o.side) && a.lane(o.side, o.lane).creature) a.destroyCreature(o.side, o.lane);
        };
        scripts.add(402, std::move(s));
    }
    {   // 403 Patchwork: "Redistribute the damage on Creatures you control (no Creature can have more damage than DEF)."
        CardScript s;
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>&) { patchworkStep(a, actor); };
        scripts.add(403, std::move(s));
    }
    {   // 404 Stuffed: "Choose a Creature you control and deal damage to it equal to its ATK. Then, its ATK value is doubled this turn."
        CardScript s;
        s.specs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Recheado: escolha uma criatura sua"}}; };
        s.spell = [](Access& a, const Card&, int actor, const std::vector<Target>& targets) {
            if (targets.empty() || !a.lane(actor, targets.front().lane).creature) return;
            const int lane = targets.front().lane;
            a.damageCreature(actor, lane, a.effectiveAttack(actor, lane), actor);
            if (a.lane(actor, lane).creature && a.lane(actor, lane).damage < a.effectiveDefense(actor, lane)) a.buffThisTurn(actor, lane, a.effectiveAttack(actor, lane));
        };
        scripts.add(404, std::move(s));
    }
}

// ---------------------------------------------------------------- ordinary cards: Buildings
// The Creature a Building of `side` in `lane` acts on: "your Creature in this Lane", or a Knit Kitty standing next to it.
std::vector<int> buildingTargets(const Game& g, int side, int lane) {
    std::vector<int> out;
    for (int l = 0; l < kLanes; ++l) if (g.player(side).lanes[us(l)].creature && buildingAffects(g, side, lane, side, l)) out.push_back(l);
    return out;
}

void registerBuildings(CardScripts& scripts) {
    {   // 419 Cloud Tower: "Your Creature in this Lane cannot be targeted by your opponent's Spells or Creature abilities. FLOOP >>> Move a Creature you control to
        //  your Landscape in this Lane."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (g.player(side).lanes[us(lane)].creature) return "o terreno desta faixa precisa estar vazio para receber uma criatura";
            return std::nullopt;
        };
        s.activatedSpecs = [](const Game&, const Card&) { return std::vector<TargetSpec>{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Torre de Nuvens: escolha a criatura sua que vai para esta faixa"}}; };
        s.activate = [](Access& a, int side, int lane, bool, const std::vector<Target>& targets) {
            if (targets.empty() || a.lane(side, lane).creature || !a.lane(side, targets.front().lane).creature) return;
            a.moveCreature(side, targets.front().lane, lane);
        };
        s.cannotBeTargeted = [](const Game& g, const ScriptSource& src, int actor, const Target& t, Game::TargetOrigin origin) {
            if (src.where != ScriptSource::Where::Building || t.isPlayer || t.isLandscape || t.isBuilding || !g.opponents(src.side, actor)) return false;
            return (origin == Game::TargetOrigin::Spell || origin == Game::TargetOrigin::Creature) && buildingAffects(g, src.side, src.lane, t.side, t.lane);
        };
        s.botWantsActivation = [](const Game&, int, int, bool) { return false; };
        scripts.add(419, std::move(s));
    }
    {   // 420 Domed Stronghold: "Your Creature in this Lane has +2 DEF and cannot be damaged by your opponent's Spells."
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool wantAtk) {
            return (!wantAtk && src.where == ScriptSource::Where::Building && buildingAffects(g, src.side, src.lane, side, lane)) ? 2 : 0;
        };
        s.damageModifier = [](const Game& g, const ScriptSource& src, int victimSide, int victimLane, int amount) {
            if (src.where != ScriptSource::Where::Building || !buildingAffects(g, src.side, src.lane, victimSide, victimLane)) return amount;
            const Game::DamageSource from = g.damageSource();
            return from.kind == Game::DamageSource::Kind::Spell && g.opponents(src.side, from.side) ? 0 : amount;
        };
        scripts.add(420, std::move(s));
    }
    {   // 421 Haybarn: "FLOOP and pay 1 action >>> If your Landscape in this Lane is empty, play a Feedman from your discard pile onto it for free. If Haybarn leaves
        //  play, destroy the Feedman in this Lane."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (g.player(side).lanes[us(lane)].creature) return "o terreno desta faixa não está vazio";
            for (const Card& c : g.player(side).discard) if (c.id == 345 && landscapesOk(g, side, c)) return std::nullopt;
            return "não há um Feedman no seu descarte que você possa jogar";
        };
        s.activate = [](Access& a, int side, int lane, bool, const std::vector<Target>&) {
            auto& pile = a.player(side).discard;
            if (a.lane(side, lane).creature || a.player(side).lanes[us(lane)].frozen) return;
            for (std::size_t i = pile.size(); i-- > 0;) {
                if (pile[i].id != 345) continue;
                Card feedman = pile[i];
                pile.erase(pile.begin() + static_cast<std::ptrdiff_t>(i));
                a.say("Celeiro de Feno: " + a.name(side) + " joga Feedman do descarte de graça na " + laneText(lane) + ".");
                a.putIntoPlay(side, feedman, lane, {}, false);
                return;
            }
        };
        s.onLeave = [](Access& a, int side, int lane, const Card&) {
            if (a.lane(side, lane).creature && a.lane(side, lane).creature->id == 345) {
                a.say("Celeiro de Feno saiu de jogo: o Feedman desta faixa é destruído.");
                a.destroyCreature(side, lane);
            }
        };
        scripts.add(421, std::move(s));
    }
    {   // 422 Husker Garrison: "Your Creature in this Lane has +1 ATK and +1 DEF for each Cornfield Creature you control."
        CardScript s;
        s.aura = [](const Game& g, const ScriptSource& src, int side, int lane, bool) {
            if (src.where != ScriptSource::Where::Building || !buildingAffects(g, src.side, src.lane, side, lane)) return 0;
            int n = 0;
            for (const Lane& l : g.player(src.side).lanes) if (l.creature && l.creature->landscape == LandscapeType::Cornfield) ++n;
            return n;
        };
        scripts.add(422, std::move(s));
    }
    {   // 425 Bean Ball Bomba: "FLOOP >>> Heal or deal damage to your Creature in this Lane until it has 4 damage on it."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 0};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (buildingTargets(g, side, lane).empty()) return "não há criatura sua nesta faixa";
            return std::nullopt;
        };
        s.activate = [](Access& a, int side, int lane, bool, const std::vector<Target>&) {
            const auto lanes = buildingTargets(a.g, side, lane);
            auto apply = [](Access& x, int s, int l) {
                if (!x.lane(s, l).creature) return;
                const int d = x.lane(s, l).damage;
                if (d < 4) x.damageCreature(s, l, 4 - d, s);
                else if (d > 4) x.healCreature(s, l, d - 4);
            };
            if (lanes.size() == 1) {
                apply(a, side, lanes.front());
                return;
            }
            std::vector<PickOption> options;
            for (const int l : lanes) options.push_back(PickOption{creatureLabel(a.g, side, side, l), a.lane(side, l).creature->id, 5 - std::abs(a.lane(side, l).damage - 4)});
            a.pick(side, "Bean Ball Bomba: escolha a criatura (a da faixa ou o Gatinho de Tricô ao lado)", options, [side, lanes, apply](Access& x, int i) { apply(x, side, lanes[us(i)]); });
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            for (const int l : buildingTargets(g, self, lane)) {
                const Lane& c = g.player(self).lanes[us(l)];
                if (c.damage > 4 || (c.damage < 4 && plush(c.creature->id) && 4 < g.effectiveDefense(self, l))) return true;
            }
            return false;
        };
        scripts.add(425, std::move(s));
    }
    {   // 426 Pillow Fortress: "FLOOP and pay 1 action >> Heal or deal 2 damage to a Creature you control in this Lane. Then do the same to a friendly Creature."
        CardScript s;
        s.activation = ScriptActivation{true, 0, 0, 1};
        s.activationCheck = [](const Game& g, int side, int lane, bool) -> std::optional<std::string> {
            if (buildingTargets(g, side, lane).empty()) return "não há criatura sua nesta faixa";
            return std::nullopt;
        };
        s.activate = [](Access& a, int side, int lane, bool, const std::vector<Target>&) {
            const auto lanes = buildingTargets(a.g, side, lane);
            // the second half: the same effect (heal or deal) on a friendly Creature of the player or the teammate
            auto second = [side](Access& x, bool heal) {
                std::vector<std::pair<int, int>> where;
                std::vector<PickOption> options;
                for (int seat = 0; seat < x.playerCount(); ++seat) {
                    if (!x.alive(seat) || x.opponents(side, seat)) continue;
                    for (int l = 0; l < kLanes; ++l) {
                        if (!x.lane(seat, l).creature) continue;
                        where.push_back({seat, l});
                        options.push_back(PickOption{creatureLabel(x.g, side, seat, l), x.lane(seat, l).creature->id, heal ? x.lane(seat, l).damage * 2 : -x.lane(seat, l).damage - 1});
                    }
                }
                if (options.empty()) return;
                x.pick(side, std::string("Fortaleza de Travesseiros: agora ") + (heal ? "cure" : "cause") + " 2 de dano em uma criatura aliada", options, [side, where, heal](Access& y, int i) {
                    const auto [s, l] = where[us(i)];
                    if (!y.lane(s, l).creature) return;
                    if (heal) y.healCreature(s, l, 2);
                    else y.damageCreature(s, l, 2, side);
                });
            };
            auto first = [side, second](Access& x, int l) {
                if (!x.lane(side, l).creature) return;
                healOrDeal(x, side, side, l, 2, "Fortaleza de Travesseiros", [second](Access& y, bool heal) { second(y, heal); });
            };
            if (lanes.size() == 1) {
                first(a, lanes.front());
                return;
            }
            std::vector<PickOption> options;
            for (const int l : lanes) options.push_back(PickOption{creatureLabel(a.g, side, side, l), a.lane(side, l).creature->id, a.lane(side, l).damage});
            a.pick(side, "Fortaleza de Travesseiros: escolha a criatura da faixa (ou o Gatinho de Tricô ao lado)", options, [lanes, first](Access& x, int i) { first(x, lanes[us(i)]); });
        };
        s.botWantsActivation = [](const Game& g, int self, int lane, bool) {
            for (const int l : buildingTargets(g, self, lane)) if (g.player(self).lanes[us(l)].damage >= 2) return true;
            return false;
        };
        scripts.add(426, std::move(s));
    }
}

} // namespace

void registerDoubles(CardScripts& scripts) {
    registerTeamwork(scripts);
    registerHeroes(scripts);
    registerCreatures(scripts);
    registerSpells(scripts);
    registerBuildings(scripts);
}

} // namespace cw
