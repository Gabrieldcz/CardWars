// How long does a simulated game take, and what part is copying the Game? (speed of the strong bot is simulated games per second)
//   bench <data dir>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"

using namespace cw;
using Clock = std::chrono::steady_clock;

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    auto read = [&](const char* name) {
        std::ifstream in(fs::path(argv[1]) / name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = parseCardArray(nlohmann::json::parse(read("cards_cache.json"))).cards;
    attachAbilities(cards);
    applyTranslations(cards, nlohmann::json::parse(read("pt_br.json")));
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(read("decks.json"), errors);
    std::vector<BuiltDeck> decks;
    for (const auto& d : defs) {
        if (d.format == "doubles") continue;
        BuiltDeck b = buildDeck(d, cards);
        if (deckState(d, b) == DeckState::Verified || deckState(d, b) == DeckState::Playable) decks.push_back(std::move(b));
    }
    for (const int stopTurn : {1, 8, 16}) {
        double copyUs = 0, rolloutUs = 0, steps = 0;
        int n = 0;
        for (std::size_t i = 0; i < decks.size(); ++i) {
            const BuiltDeck& a = decks[i];
            const BuiltDeck& b = decks[(i + 5) % decks.size()];
            PlayerSetup s0{"A", a.cards, a.landscapes, a.hero}, s1{"B", b.cards, b.landscapes, b.hero};
            GameOptions o;
            o.seed = 100 + static_cast<std::uint32_t>(i);
            Game g(std::move(s0), std::move(s1), o);
            g.mulligan(0);
            g.mulligan(1);
            g.start();
            int guard = 0;
            while (!g.winner() && !g.isDraw() && g.turnNumber() < stopTurn && guard++ < 5000) {
                const PendingChoice* c = g.pendingChoice();
                if (!botStepCommand(g, c ? c->player : g.activePlayer(), [&g](const Command& cmd) { return applyCommand(g, cmd); })) break;
                g.takeLog();
                g.takeEvents();
            }
            if (g.winner() || g.isDraw()) continue;
            constexpr int kRuns = 60;
            auto t0 = Clock::now();
            for (int r = 0; r < kRuns; ++r) { Game copy = g; if (copy.turnNumber() < 0) std::cout << "x"; }
            copyUs += std::chrono::duration<double, std::micro>(Clock::now() - t0).count() / kRuns;
            botSetDrawLeftover(true);
            t0 = Clock::now();
            for (int r = 0; r < kRuns; ++r) {
                Game copy = g;
                int st = 0;
                while (!copy.winner() && !copy.isDraw() && copy.turnNumber() < g.turnNumber() + 18 && st++ < 6000) {
                    const PendingChoice* c = copy.pendingChoice();
                    const int actor = c ? c->player : copy.activePlayer();
                    if (c) { if (!botResolveChoice(copy, actor)) break; }
                    else if (!botTryPlay(copy, actor)) {
                        if (copy.phase() == Phase::Main) copy.startFight();
                        else if (copy.phase() == Phase::Fight) {
                            bool fought = false;
                            for (int l = 0; l < config::kLaneCount && !fought; ++l) {
                                const Lane& lane = copy.player(actor).lanes[static_cast<std::size_t>(l)];
                                if (lane.creature && !lane.exhausted && copy.previewFight(l).valid) { copy.fightWith(l); fought = true; }
                            }
                            if (!fought) copy.endTurn();
                        } else break;
                    }
                    copy.takeLog();
                    copy.takeEvents();
                }
                steps += st;
            }
            botSetDrawLeftover(false);
            rolloutUs += std::chrono::duration<double, std::micro>(Clock::now() - t0).count() / kRuns;
            ++n;
        }
        std::cout << "from turn " << stopTurn << ": copy " << copyUs / n << " us, whole simulated game " << rolloutUs / n << " us, " << steps / (n * 60.0) << " steps/game\n";
    }
    return 0;
}
