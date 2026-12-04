#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <thread>
#include <vector>

#include "Ability.hpp"
#include "Bot.hpp"
#include "BotLevels.hpp"
#include "CardCatalog.hpp"
#include "Decisions.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "LearnedPolicy.hpp"
#include "NeuralPolicy.hpp"
#include "PilotTrainer.hpp"
#include "StrongBot.hpp"
#include "ValueNet.hpp"

using namespace cw;

namespace {

std::string readFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

double benchPilotVsBot(const std::vector<BuiltDeck>& decks,
                       const PolicyModel& pol,
                       const ValueNet& val,
                       int engine,
                       long maxRollouts,
                       int timeMs,
                       BotLevel oppLevel,
                       int pairs,
                       std::uint32_t seedBase) {
    std::atomic<int> next{0};
    std::atomic<long> score2{0};
    std::atomic<long> done{0};
    const int threads = 4;

    auto work = [&] {
        for (;;) {
            const int p = next.fetch_add(1);
            if (p >= pairs) break;
            std::mt19937 pairRng(seedBase + static_cast<std::uint32_t>(p) * 2654435761u);
            const std::uint32_t d0 = static_cast<std::uint32_t>(pairRng() % decks.size());
            const std::uint32_t d1 = static_cast<std::uint32_t>(pairRng() % decks.size());
            const std::uint32_t dealSeed = seedBase + static_cast<std::uint32_t>(p) * 31u;
            for (int swap = 0; swap < 2; ++swap) {
                const int pilotSeat = swap;
                const BuiltDeck& deckA = decks[swap == 0 ? d0 : d1];
                const BuiltDeck& deckB = decks[swap == 0 ? d1 : d0];
                PlayerSetup s0{"Pilot", deckA.cards, deckA.landscapes, deckA.hero};
                PlayerSetup s1{"Opp", deckB.cards, deckB.landscapes, deckB.hero};
                GameOptions o;
                o.seed = dealSeed;
                Game g(std::move(s0), std::move(s1), o);
                g.mulligan(0);
                g.mulligan(1);
                g.start();

                StrongConfig pCfg = pilotConfig(2, &pol, &val);
                pCfg.engine = engine;
                pCfg.uct = 1.25;
                pCfg.maxRollouts = maxRollouts;
                pCfg.timeMs = timeMs;
                pCfg.threads = 2;
                StrongMemory pMem, oMem;
                std::mt19937 rng(dealSeed + 777u);
                int steps = 0;
                while (!g.winner() && !g.isDraw() && g.turnNumber() < 100 && steps++ < 10000) {
                    const PendingChoice* c = g.pendingChoice();
                    const int actor = c ? c->player : g.activePlayer();
                    std::optional<Command> cmd;
                    if (actor == pilotSeat) {
                        pCfg.memory = &pMem;
                        cmd = strongBotChoose(g, actor, rng, pCfg);
                    } else {
                        cmd = botLevelChoose(g, actor, oppLevel, rng, &oMem);
                    }
                    if (!cmd || !applyCommand(g, *cmd).ok) {
                        if (!botStepCommand(g, actor, [&g](const Command& cm) { return applyCommand(g, cm); })) break;
                    }
                    g.takeLog();
                    g.takeEvents();
                }
                const int w = g.winner() ? *g.winner() : -1;
                score2.fetch_add(w == pilotSeat ? 2 : (w < 0 ? 1 : 0));
                done.fetch_add(1);
            }
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (auto& th : pool) th.join();
    return done.load() > 0 ? static_cast<double>(score2.load()) / (2.0 * static_cast<double>(done.load())) : 0.5;
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) {
        std::cerr << "usage: train_pilot_cli <data dir> [train seconds, default 240] [bench pairs, default 20]\n";
        return 2;
    }
    const fs::path dataDir = argv[1];
    const int trainSecs = argc > 2 ? std::atoi(argv[2]) : 240;
    const int benchPairs = argc > 3 ? std::atoi(argv[3]) : 20;

    auto cards = parseCardArray(nlohmann::json::parse(readFile(dataDir / "cards_cache.json"))).cards;
    attachAbilities(cards);
    applyTranslations(cards, nlohmann::json::parse(readFile(dataDir / "pt_br.json")));
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(readFile(dataDir / "decks.json"), errors);
    std::vector<BuiltDeck> decks;
    for (const auto& d : defs) {
        if (d.format == "doubles") continue;
        BuiltDeck built = buildDeck(d, cards);
        const auto st = deckState(d, built);
        if (st == DeckState::Verified || st == DeckState::Playable) decks.push_back(std::move(built));
    }
    std::cout << "Loaded " << decks.size() << " decks.\n" << std::flush;

    PilotTrainer trainer;
    trainer.loadSaved(dataDir);

    auto printBench = [&](const char* label) {
        const auto pol = PolicyModel::activeShared();
        const auto val = ValueNet::activeShared();
        const double vsEasy2 = benchPilotVsBot(decks, *pol, *val, 2, 1000, 1200, BotLevel::Easy, benchPairs, 12345u);
        const double vsHard2 = benchPilotVsBot(decks, *pol, *val, 2, 1000, 1200, BotLevel::Hard, benchPairs, 67890u);
        const double vsEasyBuiltin = benchPilotVsBot(decks, PolicyModel::builtin(), ValueNet::builtin(), 2, 1000, 1200, BotLevel::Easy, benchPairs, 12345u);
        const double vsHardBuiltin = benchPilotVsBot(decks, PolicyModel::builtin(), ValueNet::builtin(), 2, 1000, 1200, BotLevel::Hard, benchPairs, 67890u);
        std::cout << "[BENCH " << label << "] Trained engine=2(1000r) vs Easy: " << vsEasy2 * 100.0
                  << "% (builtin: " << vsEasyBuiltin * 100.0 << "%) | vs Hard: " << vsHard2 * 100.0
                  << "% (builtin: " << vsHardBuiltin * 100.0 << "%)\n" << std::flush;
    };

    if (benchPairs > 0) printBench("BEFORE");

    if (trainSecs > 0) {
        trainer.start(dataDir, decks, TrainCpuMode::Max);
        const auto t0 = std::chrono::steady_clock::now();
        while (std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count() < trainSecs) {
            std::this_thread::sleep_for(std::chrono::seconds(15));
            const PilotTrainStats st = trainer.stats();
            std::cout << "[TRAIN] gen=" << st.generation << " iter=" << st.iterations
                      << " games=" << st.totalGames << " (" << static_cast<int>(st.gamesPerSec) << "/s)"
                      << " vsChamp=" << st.vsChampionRate * 100.0 << "%"
                      << " vsPlain=" << st.vsPlainRate * 100.0 << "%"
                      << " valLoss=" << st.valueLoss
                      << " ram=" << st.ramMb << "MB | " << st.status << "\n" << std::flush;
        }
        trainer.stop();
    }

    if (benchPairs > 0) printBench("AFTER");
    return 0;
}
