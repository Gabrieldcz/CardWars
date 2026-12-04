// Stress test of the rules engine with the REAL catalog and the pre-built decks.
//   simulate <data dir> [games] [fuzz]
// Plays bot-vs-bot games: Prismo vs The Lich (data/decks.json) and the single-landscape training decks. In fuzz mode it
// also throws random (often illegal) calls at the engine and checks that refused actions never change the state, and that
// these invariants always hold:
//   - every player OWNS exactly 40 cards across all zones (a card played by the opponent still belongs to its owner)
//   - 0 <= HP <= 25, actions >= 0, damage on a creature < its effective DEF, attack tokens >= 0
//   - a pending choice belongs to a valid player and asks for no more cards than they can give
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "DeckBuilder.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"

namespace {

using namespace cw;

int g_violations = 0;

void fail(const std::string& what, int gameNo, int turn) {
    ++g_violations;
    if (g_violations <= 20) std::cerr << "VIOLATION game " << gameNo << " turn " << turn << ": " << what << "\n";
}

int owned(const Game& g, int owner) {
    int n = 0;
    for (int s = 0; s < 2; ++s) {
        const Player& p = g.player(s);
        for (const Card& c : p.deck) n += c.owner == owner;
        for (const Card& c : p.hand) n += c.owner == owner;
        for (const Card& c : p.discard) n += c.owner == owner;
        for (const Lane& l : p.lanes) {
            if (l.creature) n += l.creature->owner == owner;
            if (l.building) n += l.building->owner == owner;
            for (const Card& c : l.under) n += c.owner == owner;   // cards placed underneath a Creature (Carmel Camel)
            for (const Card& c : l.extraBuildings) n += c.owner == owner;   // additional Buildings (Burly Lumberjack)
        }
        for (const Card& c : p.timeout) n += c.owner == owner;      // the time-out zone
        for (const Card& c : p.removedFromGame) n += c.owner == owner;   // "removed from the game" (Blood Transfusion)
    }
    return n;
}

void checkInvariants(const Game& g, int gameNo) {
    for (int s = 0; s < 2; ++s) {
        const Player& p = g.player(s);
        if (owned(g, s) != config::kMinDeckSize) fail("player " + std::to_string(s) + " owns " + std::to_string(owned(g, s)) + " cards", gameNo, g.turnNumber());
        if (p.hp < 0 || p.hp > config::kStartingHp) fail("hp out of range: " + std::to_string(p.hp), gameNo, g.turnNumber());
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = p.lanes[static_cast<std::size_t>(i)];
            if (l.creature && !g.winner() && !g.isDraw() && l.damage >= g.effectiveDefense(s, i)) {
                fail("creature " + l.creature->name + " alive with damage >= DEF", gameNo, g.turnNumber());
            }
            if (!l.creature && (l.damage != 0 || l.exhausted || l.flooped || l.tempAtk != 0 || l.attackTokens != 0)) {
                fail("empty lane keeps creature state", gameNo, g.turnNumber());
            }
            if (l.attackTokens < 0) fail("negative attack tokens", gameNo, g.turnNumber());
        }
    }
    if (g.actionsLeft() < 0) fail("negative actions", gameNo, g.turnNumber());
    if (const PendingChoice* c = g.pendingChoice()) {
        if (c->player != 0 && c->player != 1) fail("choice for an invalid player", gameNo, g.turnNumber());
        if (c->kind == PendingChoice::Kind::Discard && c->count > static_cast<int>(g.player(c->player).hand.size())) {
            fail("pending discard larger than hand", gameNo, g.turnNumber());
        }
    }
}

std::string fingerprint(const Game& g) {
    std::ostringstream o;
    o << g.activePlayer() << '|' << g.actionsLeft() << '|' << g.turnNumber() << '|' << static_cast<int>(g.phase()) << '|' << (g.pendingChoice() != nullptr);
    if (const PendingChoice* c = g.pendingChoice()) o << ':' << c->player << ',' << c->count;
    for (int s = 0; s < 2; ++s) {
        const Player& p = g.player(s);
        o << '#' << p.hp << ',' << p.deck.size() << ',' << p.hand.size() << ',' << p.discard.size() << ',' << p.heroUsedThisTurn << ','
          << p.playedThisTurn.size() << ',' << p.freeCostOneCredits;
        for (const Lane& l : p.lanes) {
            o << ';' << (l.creature ? l.creature->id : -1) << ',' << l.damage << ',' << l.exhausted << ',' << l.flooped << ',' << l.tempAtk << ','
              << l.attackTokens << ',' << l.frozen << ',' << (l.building ? l.building->id : -1);
        }
    }
    return o.str();
}

Target randomTarget(std::mt19937& rng) {
    Target t;
    t.side = static_cast<int>(rng() % 4) - 1;
    t.lane = static_cast<int>(rng() % 6) - 1;
    t.isPlayer = rng() % 4 == 0;
    t.isLandscape = !t.isPlayer && rng() % 4 == 0;
    return t;
}

void fuzzOnce(Game& g, std::mt19937& rng, int gameNo) {
    const int kind = static_cast<int>(rng() % 11);
    const int idx = static_cast<int>(rng() % 14) - 2;
    const int lane = static_cast<int>(rng() % 7) - 2;
    std::vector<Target> targets;
    const int nt = static_cast<int>(rng() % 3);
    for (int i = 0; i < nt; ++i) targets.push_back(randomTarget(rng));

    const std::string before = fingerprint(g);
    ActionResult r;
    switch (kind) {
        case 0: r = g.playCardWithTargets(idx, lane, targets); break;
        case 1: r = g.activateWithTargets(lane, rng() % 2 == 0, targets); break;
        case 2: r = g.drawWithActions(idx); break;
        case 3: r = g.chooseDiscard(idx); break;
        case 4: r = g.fightWith(lane); break;
        case 5: r = g.startFight(); break;
        case 6: r = g.mulligan(idx); break;
        case 7: r = g.thaw(lane, {idx, static_cast<int>(rng() % 6)}); break;
        case 8: r = g.useHero(targets); break;
        case 9: r = g.declineChoice(); break;
        default: r = g.chooseLandscape(lane); break;
    }
    if (!r.ok && fingerprint(g) != before) fail("a refused action changed the state (kind " + std::to_string(kind) + "): " + r.message, gameNo, g.turnNumber());
    checkInvariants(g, gameNo);
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) return 2;
    const int games = argc > 2 ? std::atoi(argv[2]) : 50;
    const bool fuzz = argc > 3;

    auto readText = [](const fs::path& p) {
        std::ifstream in(p, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = parseCardArray(nlohmann::json::parse(readText(fs::path(argv[1]) / "cards_cache.json"))).cards;
    attachAbilities(cards);
    std::vector<std::string> errors;
    const auto allDefs = parseDeckDefs(readText(fs::path(argv[1]) / "decks.json"), errors);
    for (const auto& e : errors) std::cerr << e << "\n";
    // Only decks the engine can play take part: announced lists and Teamwork (2x2) decks are catalogued but not playable yet.
    std::vector<DeckDef> defs;
    for (const auto& d : allDefs) {
        const auto state = deckState(d, buildDeck(d, cards));
        if (d.format == "doubles") continue;   // 2x2 decks play in 4-player games (tests/scripts_doubles.inc plays them), not in the 1x1 pool
        if (state == DeckState::Verified || state == DeckState::Playable) defs.push_back(d);
    }

    struct Entry {
        std::string name;
        BuiltDeck deck;
    };
    std::vector<Entry> pool;
    for (const auto& d : defs) {
        BuiltDeck b = buildDeck(d, cards);
        if (!b.error.empty()) { std::cerr << d.name << ": " << b.error << "\n"; return 3; }
        pool.push_back({d.name, b});
    }
    for (const LandscapeType t : {LandscapeType::BluePlains, LandscapeType::Cornfield, LandscapeType::UselessSwamp, LandscapeType::SandyLands,
                                  LandscapeType::NiceLands, LandscapeType::IcyLands, LandscapeType::LavaFlats}) {
        BuiltDeck b;
        b.cards = buildStarterDeck(cards, t).deck;
        b.landscapes.fill(t);
        pool.push_back({std::string("treino ") + toString(t), b});
    }

    std::mt19937 rng(12345);
    int finished = 0, drawn = 0, capped = 0, prismoLich = 0;
    std::map<std::string, int> wins;
    long totalTurns = 0;

    for (int n = 0; n < games; ++n) {
        // Half of the games are Prismo vs The Lich.
        // Half of the games use only the official decks (each pair in turn).
        const std::size_t nOfficial = defs.size();
        const bool official = n % 2 == 0 && nOfficial >= 2;
        const std::size_t ia = official ? (n / 2) % nOfficial : rng() % pool.size();
        std::size_t ib = official ? (ia + 1 + (n / 2 / nOfficial) % (nOfficial - 1)) % nOfficial : rng() % pool.size();
        PlayerSetup a{"A", pool[ia].deck.cards, pool[ia].deck.landscapes, pool[ia].deck.hero};
        PlayerSetup b{"B", pool[ib].deck.cards, pool[ib].deck.landscapes, pool[ib].deck.hero};
        GameOptions o;
        o.seed = static_cast<std::uint32_t>(rng());
        Game g(std::move(a), std::move(b), o);
        g.mulligan(0);
        g.mulligan(1);
        g.start();
        checkInvariants(g, n);

        int steps = 0;
        while (!g.winner() && !g.isDraw() && g.turnNumber() < 300 && steps++ < 30000) {
            const int self = g.activePlayer();
            if (const PendingChoice* c = g.pendingChoice()) {
                if (!botResolveChoice(g, c->player)) fail("bot could not resolve a choice", n, g.turnNumber());
            } else if (!botTryPlay(g, self)) {
                if (g.phase() == Phase::Main) g.startFight();
                else if (g.phase() == Phase::Fight) {
                    bool fought = false;
                    for (int l = 0; l < config::kLaneCount && !fought; ++l) {
                        const Lane& lane = g.player(self).lanes[static_cast<std::size_t>(l)];
                        if (lane.creature && !lane.exhausted && g.previewFight(l).valid) { g.fightWith(l); fought = true; }   // not one that cannot attack (Ice-olation Cell)
                    }
                    if (!fought) g.endTurn();
                }
            }
            checkInvariants(g, n);
            if (fuzz) for (int k = 0; k < 3; ++k) fuzzOnce(g, rng, n);
        }
        totalTurns += g.turnNumber();
        if (g.winner()) ++finished;
        else if (g.isDraw()) ++drawn;
        else ++capped;
        if (official) {
            ++prismoLich;
            if (g.winner()) ++wins[pool[*g.winner() == 0 ? ia : ib].name];
        }
    }
    std::cout << games << " games: " << finished << " decided, " << drawn << " draws, " << capped << " hit the turn cap, avg turns "
              << (games ? totalTurns / games : 0) << ", violations " << g_violations << (fuzz ? " (fuzz on)" : "") << "\n"
              << "official-deck games: " << prismoLich << "; wins:";
    for (const auto& [name, w] : wins) std::cout << " " << name << "=" << w;
    std::cout << "\n";
    return g_violations == 0 ? 0 : 1;
}
