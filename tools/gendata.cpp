// Training data for the learned policy: the strong bot (the teacher, which searches) plays both seats of many games and every decision it makes is
// written down as "these were the candidate actions (their features), this is the one it chose".
//   gendata <data dir> <games> <out file> [teacher games per decision, default 120] [threads, default all] [first seed] [policy.bin: teacher rolls out with it]
// The output is appended to, so several runs with different seeds can be added up. Format: per decision  u16 candidates, u16 chosen, u8 phase (0 main, 1 fight),
// then for every candidate  u16 features, then (u32 slot, f32 value) pairs. At most 24 candidates are kept (the chosen one, the plain bot choice, random others).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "Decisions.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "LearnedPolicy.hpp"
#include "StrongBot.hpp"

using namespace cw;

namespace {

template <class T>
void put(std::vector<char>& buf, T v) {
    const char* p = reinterpret_cast<const char*>(&v);
    buf.insert(buf.end(), p, p + sizeof(T));
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 4) {
        std::cerr << "usage: gendata <data dir> <games> <out file> [teacher games] [threads] [first seed] [policy.bin]\n";
        return 2;
    }
    const int games = std::max(1, std::atoi(argv[2]));
    const std::string outPath = argv[3];
    const long teacherGames = argc > 4 ? std::atol(argv[4]) : 120;
    int threads = argc > 5 ? std::atoi(argv[5]) : 0;
    if (threads <= 0) threads = static_cast<int>(std::thread::hardware_concurrency());
    const std::uint32_t firstSeed = argc > 6 ? static_cast<std::uint32_t>(std::atol(argv[6])) : 100000u;
    PolicyModel teacherPolicy;
    const bool usePolicy = argc > 7 && teacherPolicy.load(argv[7]);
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
        BuiltDeck built = buildDeck(d, cards);
        const auto state = deckState(d, built);
        if (state == DeckState::Verified || state == DeckState::Playable) decks.push_back(std::move(built));
    }
    StrongConfig cfg;
    cfg.threads = 1;
    cfg.timeMs = 1000000000;
    cfg.maxRollouts = teacherGames;
    if (usePolicy) cfg.policy = &teacherPolicy;

    std::mutex fileMutex;
    std::ofstream out(outPath, std::ios::binary | std::ios::app);
    std::atomic<int> next{0}, finished{0};
    std::atomic<long> decisions{0};
    const auto start = std::chrono::steady_clock::now();
    auto work = [&] {
        for (;;) {
            const int gi = next.fetch_add(1);
            if (gi >= games) break;
            const std::uint32_t seed = firstSeed + static_cast<std::uint32_t>(gi);
            std::mt19937 rng(seed * 2654435761u + 5u);
            const BuiltDeck& d0 = decks[rng() % decks.size()];
            const BuiltDeck& d1 = decks[rng() % decks.size()];
            PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero}, s1{"B", d1.cards, d1.landscapes, d1.hero};
            GameOptions o;
            o.seed = seed;
            Game g(std::move(s0), std::move(s1), o);
            g.mulligan(0);
            g.mulligan(1);
            g.start();
            std::vector<char> buf;
            long count = 0;
            int steps = 0;
            std::vector<PolicyFeature> feats;
            try {
                while (!g.winner() && !g.isDraw() && g.turnNumber() < 120 && steps++ < 20000) {
                    const PendingChoice* c = g.pendingChoice();
                    const int actor = c ? c->player : g.activePlayer();
                    const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
                    const bool mainOrFight = !c && (g.phase() == Phase::Main || g.phase() == Phase::Fight);
                    CommandList list;
                    if (mainOrFight) list = decisionList(g, actor);
                    const auto cmd = strongBotChoose(g, actor, rng, cfg);
                    if (!cmd) {
                        if (!botStepCommand(g, actor, exec)) break;
                        g.takeLog();
                        g.takeEvents();
                        continue;
                    }
                    if (mainOrFight && list.items.size() >= 2) {
                        int chosen = -1;
                        for (std::size_t i = 0; i < list.items.size(); ++i) if (sameCommand(list.items[i], *cmd)) { chosen = static_cast<int>(i); break; }
                        if (chosen >= 0) {
                            std::vector<int> keep{0};
                            if (chosen != 0) keep.push_back(chosen);
                            std::vector<int> others;
                            for (int i = 1; i < static_cast<int>(list.items.size()); ++i) if (i != chosen) others.push_back(i);
                            std::shuffle(others.begin(), others.end(), rng);
                            for (const int i : others) { if (keep.size() >= 24) break; keep.push_back(i); }
                            std::sort(keep.begin(), keep.end());
                            put<std::uint16_t>(buf, static_cast<std::uint16_t>(keep.size()));
                            std::uint16_t pos = 0;
                            for (std::size_t k = 0; k < keep.size(); ++k) if (keep[k] == chosen) pos = static_cast<std::uint16_t>(k);
                            put<std::uint16_t>(buf, pos);
                            put<std::uint8_t>(buf, g.phase() == Phase::Fight ? 1 : 0);
                            for (const int i : keep) {
                                policyFeatures(g, actor, list.items[static_cast<std::size_t>(i)], list.hasPlain && i == 0, i, feats);
                                put<std::uint16_t>(buf, static_cast<std::uint16_t>(feats.size()));
                                for (const PolicyFeature& x : feats) { put<std::uint32_t>(buf, x.index); put<float>(buf, x.value); }
                            }
                            ++count;
                        }
                    }
                    if (!exec(*cmd).ok && !botStepCommand(g, actor, exec)) break;
                    g.takeLog();
                    g.takeEvents();
                }
            } catch (...) {
            }
            {
                std::lock_guard<std::mutex> lock(fileMutex);
                out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
                out.flush();
            }
            decisions += count;
            const int done = ++finished;
            if (done % 20 == 0) {
                const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                std::cerr << "  " << done << "/" << games << " games, " << decisions.load() << " decisions, " << static_cast<int>(secs) << " s\n";
            }
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (auto& th : pool) th.join();
    std::cout << games << " games, " << decisions.load() << " decisions written to " << outPath << "\n";
    return 0;
}
