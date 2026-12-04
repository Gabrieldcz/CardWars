// Trains the learned policy (src/LearnedPolicy.*) by playing: policy-gradient self-play (REINFORCE with Adam). Thousands of games per minute are played by the
// policy itself, half against itself and half against the plain bot; the decisions of the winner are made more likely and those of the loser less likely.
//   trainrl <data dir> <out weights.bin> [iterations, default 100] [games per iteration, default 8192] [threads, default all] [lr, default 0.03] [start weights.bin]
// Every few iterations the greedy policy plays the plain bot and the best weights so far are saved.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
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

using namespace cw;

namespace {

struct Decision {
    std::vector<PolicyFeature> feats;
    std::vector<std::uint32_t> begin;   // per candidate: first feature (size candidates + 1)
    std::vector<float> score;
    int chosen = 0;
    int seat = 0;
};

struct Trial {
    std::vector<Decision> decisions;
    int winner = -1;   // seat, -1 draw / unfinished
    int hp[2] = {0, 0};
};

// One game. `policySeat[s]` = the seat plays by the policy (sampling when `explore`, else greedy); the other plays the plain bot.
Trial playTrial(const std::vector<BuiltDeck>& decks, const std::vector<float>& w, std::uint32_t seed, bool policySeat0, bool policySeat1, bool explore, bool record) {
    std::mt19937 rng(seed * 2654435761u + 99u);
    const BuiltDeck& d0 = decks[rng() % decks.size()];
    const BuiltDeck& d1 = decks[rng() % decks.size()];
    PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero}, s1{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(s0), std::move(s1), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();
    Trial t;
    const bool usePolicy[2] = {policySeat0, policySeat1};
    int steps = 0;
    std::vector<PolicyFeature> feats;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 120 && steps++ < 20000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        bool done = false;
        if (!c && usePolicy[actor] && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const CommandList list = decisionList(g, actor);
            if (list.items.size() == 1) {
                done = exec(list.items.front()).ok;
            } else if (list.items.size() > 1) {
                Decision d;
                d.seat = actor;
                d.begin.push_back(0);
                double best = -1e300;
                int bestIdx = 0;
                for (std::size_t i = 0; i < list.items.size(); ++i) {
                    policyFeatures(g, actor, list.items[i], list.hasPlain && i == 0, static_cast<int>(i), feats);
                    double s = 0;
                    for (const PolicyFeature& x : feats) s += static_cast<double>(w[x.index]) * x.value;
                    d.feats.insert(d.feats.end(), feats.begin(), feats.end());
                    d.begin.push_back(static_cast<std::uint32_t>(d.feats.size()));
                    d.score.push_back(static_cast<float>(s));
                    if (s > best) { best = s; bestIdx = static_cast<int>(i); }
                }
                int pick = bestIdx;
                if (explore) {
                    double z = 0;
                    std::vector<double> p(d.score.size());
                    for (std::size_t i = 0; i < p.size(); ++i) { p[i] = std::exp(static_cast<double>(d.score[i]) - best); z += p[i]; }
                    double r = std::uniform_real_distribution<double>(0.0, z)(rng);
                    pick = static_cast<int>(p.size()) - 1;
                    for (std::size_t i = 0; i < p.size(); ++i) { r -= p[i]; if (r <= 0) { pick = static_cast<int>(i); break; } }
                }
                d.chosen = pick;
                if (exec(list.items[static_cast<std::size_t>(pick)]).ok) {
                    done = true;
                    if (record) t.decisions.push_back(std::move(d));
                }
            }
        }
        if (!done && !botStepCommand(g, actor, exec)) break;
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) t.winner = *g.winner();
    t.hp[0] = g.player(0).hp;
    t.hp[1] = g.player(1).hp;
    return t;
}

double evaluate(const std::vector<BuiltDeck>& decks, const std::vector<float>& w, int games, int threads, std::uint32_t seed0) {
    std::atomic<int> next{0};
    std::atomic<long> score2{0};   // wins*2 + draws
    auto work = [&] {
        for (;;) {
            const int i = next.fetch_add(1);
            if (i >= games) break;
            const bool policyFirst = i % 2 == 0;
            const Trial t = playTrial(decks, w, seed0 + static_cast<std::uint32_t>(i), policyFirst, !policyFirst, false, false);
            const int mine = policyFirst ? 0 : 1;
            score2 += t.winner == mine ? 2 : (t.winner < 0 ? 1 : 0);
        }
    };
    std::vector<std::thread> pool;
    for (int k = 1; k < threads; ++k) pool.emplace_back(work);
    work();
    for (auto& th : pool) th.join();
    return static_cast<double>(score2.load()) / (2.0 * games);
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 3) {
        std::cerr << "usage: trainrl <data dir> <out weights.bin> [iterations] [games per iteration] [threads] [lr] [start weights.bin]\n";
        return 2;
    }
    const int iterations = argc > 3 ? std::atoi(argv[3]) : 100;
    const int perIter = argc > 4 ? std::atoi(argv[4]) : 8192;
    int threads = argc > 5 ? std::atoi(argv[5]) : 0;
    if (threads <= 0) threads = static_cast<int>(std::thread::hardware_concurrency());
    const double lr = argc > 6 ? std::atof(argv[6]) : 0.03;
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
    std::vector<float> w(kPolicyDim, 0.0f);
    PolicyModel start;
    if (argc > 7 && start.load(argv[7])) w = start.weights;
    else {   // start close to the plain bot: its own choice gets a big bonus
        w[policySlot({8})] = 5.0f;
        w[policySlot({1, static_cast<int>(Command::Kind::StartFight)})] = 2.0f;   // when the plain bot has nothing to do it goes to the fight
        for (int r = 0; r <= 12; ++r) w[policySlot({7, r})] = -0.1f * static_cast<float>(r);   // otherwise the earlier action of the list
    }
    std::vector<float> m(kPolicyDim, 0.0f), v(kPolicyDim, 0.0f);
    double bestRate = 0;
    const auto t0 = std::chrono::steady_clock::now();
    std::cout << "start: greedy policy against the plain bot " << evaluate(decks, w, 2000, threads, 777000) * 100 << "%\n" << std::flush;
    double baselinePlain = 0.0;
    for (int it = 1; it <= iterations; ++it) {
        std::vector<std::vector<float>> grads(static_cast<std::size_t>(threads), std::vector<float>(kPolicyDim, 0.0f));
        std::atomic<int> next{0};
        std::atomic<long> decisionsTotal{0};
        std::mutex statMutex;
        double plainReturn = 0;
        long plainGames = 0;
        auto work = [&](int tid) {
            std::vector<float>& grad = grads[static_cast<std::size_t>(tid)];
            for (;;) {
                const int i = next.fetch_add(1);
                if (i >= perIter) break;
                const std::uint32_t seed = static_cast<std::uint32_t>(it) * 1000003u + static_cast<std::uint32_t>(i) * 7u + 11u;
                const bool vsPlain = i % 2 == 1;
                const bool policyFirst = (i / 2) % 2 == 0;
                const Trial t = playTrial(decks, w, seed, vsPlain ? policyFirst : true, vsPlain ? !policyFirst : true, true, true);
                double ret[2];
                for (int s = 0; s < 2; ++s) {
                    const double result = t.winner < 0 ? 0.0 : (t.winner == s ? 1.0 : -1.0);
                    const double margin = std::clamp((t.hp[s] - t.hp[1 - s]) / 25.0, -1.0, 1.0);
                    ret[s] = t.winner < 0 ? 0.0 : 0.8 * result + 0.2 * margin;
                }
                const int policySeat = vsPlain ? (policyFirst ? 0 : 1) : -1;
                if (vsPlain) {
                    std::lock_guard<std::mutex> lock(statMutex);
                    plainReturn += ret[policySeat];
                    ++plainGames;
                }
                for (const Decision& d : t.decisions) {
                    const double adv = ret[d.seat] - (vsPlain ? baselinePlain : 0.0);
                    if (std::fabs(adv) < 1e-9) continue;
                    const std::size_t n = d.score.size();
                    double mx = -1e300;
                    for (float s : d.score) mx = std::max(mx, static_cast<double>(s));
                    std::vector<double> p(n);
                    double z = 0;
                    for (std::size_t c = 0; c < n; ++c) { p[c] = std::exp(static_cast<double>(d.score[c]) - mx); z += p[c]; }
                    for (double& x : p) x /= z;
                    for (std::size_t c = 0; c < n; ++c) {
                        const double coeff = adv * ((static_cast<int>(c) == d.chosen ? 1.0 : 0.0) - p[c]);
                        if (std::fabs(coeff) < 1e-7) continue;
                        for (std::uint32_t k = d.begin[c]; k < d.begin[c + 1]; ++k) grad[d.feats[k].index] += static_cast<float>(coeff) * d.feats[k].value;
                    }
                }
                decisionsTotal += static_cast<long>(t.decisions.size());
            }
        };
        std::vector<std::thread> pool;
        for (int k = 1; k < threads; ++k) pool.emplace_back(work, k);
        work(0);
        for (auto& th : pool) th.join();
        if (plainGames) baselinePlain = 0.9 * baselinePlain + 0.1 * (plainReturn / static_cast<double>(plainGames));
        // Adam step on the summed gradient (ascent)
        const double beta1 = 0.9, beta2 = 0.999, eps = 1e-8;
        const double scale = 1.0 / std::max(1, perIter);
        const double bc1 = 1.0 - std::pow(beta1, it), bc2 = 1.0 - std::pow(beta2, it);
        for (std::size_t j = 0; j < kPolicyDim; ++j) {
            double gsum = 0;
            for (int k = 0; k < threads; ++k) gsum += grads[static_cast<std::size_t>(k)][j];
            const double gr = gsum * scale - 1e-5 * static_cast<double>(w[j]);
            m[j] = static_cast<float>(beta1 * m[j] + (1 - beta1) * gr);
            v[j] = static_cast<float>(beta2 * v[j] + (1 - beta2) * gr * gr);
            w[j] += static_cast<float>(lr * (m[j] / bc1) / (std::sqrt(v[j] / bc2) + eps));
        }
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (it % 5 == 0 || it == iterations) {
            const double rate = evaluate(decks, w, 2000, threads, 777000);
            std::cout << "iteration " << it << " (" << static_cast<int>(secs) << " s, " << decisionsTotal.load() / std::max(1, perIter) << " decisions/game): greedy policy beats the plain bot "
                      << rate * 100 << "% of the time\n" << std::flush;
            if (rate > bestRate) {
                bestRate = rate;
                std::ofstream out(argv[2], std::ios::binary);
                out.write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size() * sizeof(float)));
            }
        } else {
            std::cout << "iteration " << it << " (" << static_cast<int>(secs) << " s)\n" << std::flush;
        }
    }
    std::cout << "best: " << bestRate * 100 << "% against the plain bot, weights in " << argv[2] << "\n";
    return 0;
}
