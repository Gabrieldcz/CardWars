// Trains the position judge (src/ValueNet.*): plays thousands of games with the learned policy (against itself and against the plain bot), writes down the board
// at every decision and at the start of every turn, and teaches the network to predict who won from there.
//   trainvalue <data dir> <policy.bin> <out value.bin> [games, default 30000] [epochs, default 25] [threads] [lr, default 0.003] [start value.bin or -] [hidden units, default 32]
// The weights with the best loss on games kept aside (one in ten) are the ones saved.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "Decisions.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "LearnedPolicy.hpp"
#include "ValueNet.hpp"

using namespace cw;

namespace {

struct Samples {
    std::vector<float> x;                      // kValueInputs per sample
    std::vector<std::uint16_t> cards;          // kValueMaxActive per sample (0xFFFF ends the list)
    std::vector<float> y;                      // 0, 0.5, 1
    std::vector<std::uint32_t> game;
    std::size_t size() const { return y.size(); }
};

void playOne(const std::vector<BuiltDeck>& decks, const PolicyModel& policy, std::uint32_t seed, std::uint32_t gameId, Samples& out) {
    std::mt19937 rng(seed * 2654435761u + 7u);
    const BuiltDeck& d0 = decks[rng() % decks.size()];
    const BuiltDeck& d1 = decks[rng() % decks.size()];
    PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero}, s1{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(s0), std::move(s1), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();
    const bool vsPlain = rng() % 10 < 3;
    const int plainSeat = vsPlain ? static_cast<int>(rng() % 2) : -1;
    struct Pending {
        std::array<float, kValueInputs> f;
        ValueCards cards;
        int seat;
    };
    std::vector<Pending> pending;
    auto note = [&](int seat) {
        Pending p;
        valueFeatures(g, seat, p.f.data());
        valueCards(g, seat, p.cards);
        p.seat = seat;
        pending.push_back(p);
    };
    int lastActive = -1, steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 120 && steps++ < 20000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        if (!c && g.activePlayer() != lastActive) {   // a new turn: the board from both points of view
            lastActive = g.activePlayer();
            note(0);
            note(1);
        }
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        bool done = false;
        if (!c && actor != plainSeat && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const CommandList list = decisionList(g, actor);
            if (list.items.size() > 1) note(actor);
            const int idx = policy.sample(g, actor, list, rng, 1.0);
            done = idx >= 0 && exec(list.items[static_cast<std::size_t>(idx)]).ok;
        }
        if (!done && !botStepCommand(g, actor, exec)) break;
        g.takeLog();
        g.takeEvents();
    }
    const int winner = g.winner() ? *g.winner() : -1;
    for (const Pending& p : pending) {
        out.x.insert(out.x.end(), p.f.begin(), p.f.end());
        out.cards.insert(out.cards.end(), p.cards.slot.begin(), p.cards.slot.end());
        out.y.push_back(winner < 0 ? 0.5f : (winner == p.seat ? 1.0f : 0.0f));
        out.game.push_back(gameId);
    }
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 4) {
        std::cerr << "usage: trainvalue <data dir> <policy.bin> <out value.bin> [games] [epochs] [threads] [lr] [start value.bin or -] [hidden units]\n";
        return 2;
    }
    const int games = argc > 4 ? std::atoi(argv[4]) : 30000;
    const int epochs = argc > 5 ? std::atoi(argv[5]) : 25;
    int threads = argc > 6 ? std::atoi(argv[6]) : 0;
    if (threads <= 0) threads = static_cast<int>(std::thread::hardware_concurrency());
    const double lr0 = argc > 7 ? std::atof(argv[7]) : 0.003;
    const int hidden = argc > 9 ? std::max(4, std::atoi(argv[9])) : 32;
    PolicyModel policy;
    if (!policy.load(argv[2])) { std::cerr << "cannot read the policy " << argv[2] << "\n"; return 1; }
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
    // ---- self-play games
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<Samples> perThread(static_cast<std::size_t>(threads));
    std::atomic<int> next{0};
    auto work = [&](int tid) {
        for (;;) {
            const int i = next.fetch_add(1);
            if (i >= games) break;
            playOne(decks, policy, 424242u + static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(i), perThread[static_cast<std::size_t>(tid)]);
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work, t);
    work(0);
    for (auto& th : pool) th.join();
    Samples all;
    for (auto& s : perThread) {
        all.x.insert(all.x.end(), s.x.begin(), s.x.end());
        all.cards.insert(all.cards.end(), s.cards.begin(), s.cards.end());
        all.y.insert(all.y.end(), s.y.begin(), s.y.end());
        all.game.insert(all.game.end(), s.game.begin(), s.game.end());
        s = Samples{};
    }
    std::cout << games << " games played in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s: " << all.size() << " positions\n" << std::flush;

    // ---- split by game, train
    std::vector<std::size_t> train, valid;
    for (std::size_t i = 0; i < all.size(); ++i) (all.game[i] % 10 == 0 ? valid : train).push_back(i);
    ValueNet net;
    const std::size_t P = ValueNet::paramCount(hidden, true);
    std::mt19937 rng(99);
    if (argc > 8 && std::string(argv[8]) != "-") net.load(argv[8]);
    if (!net.ready() || net.hidden() != hidden || !net.hasCards()) {
        net.params.assign(P, 0.0f);
        std::normal_distribution<float> nd(0.0f, 0.3f);
        for (int i = 0; i < hidden * kValueInputs; ++i) net.params[static_cast<std::size_t>(i)] = nd(rng) / std::sqrt(static_cast<float>(kValueInputs)) * 2.0f;
    }
    const std::size_t sparseBase = P - static_cast<std::size_t>(kValueSparse);
    std::vector<float> m(P, 0.0f), v(P, 0.0f), grad(P);
    auto evaluate = [&](const std::vector<std::size_t>& ids, double& loss, double& acc) {
        loss = 0;
        long hit = 0, n = 0;
        for (const std::size_t i : ids) {
            ValueCards vc;
            std::copy_n(&all.cards[i * kValueMaxActive], kValueMaxActive, vc.slot.begin());
            const double p = std::clamp(net.predict(&all.x[i * kValueInputs], vc), 1e-6, 1 - 1e-6);
            const double y = all.y[i];
            loss += -(y * std::log(p) + (1 - y) * std::log(1 - p));
            if (y != 0.5f) { ++n; hit += (p > 0.5) == (y > 0.5); }
        }
        loss /= static_cast<double>(std::max<std::size_t>(1, ids.size()));
        acc = n ? static_cast<double>(hit) / static_cast<double>(n) : 0;
    };
    double l, a;
    evaluate(valid, l, a);
    std::cout << "holdout " << valid.size() << " positions, " << hidden << " hidden units, " << P << " weights: untrained loss " << l << ", accuracy " << a * 100 << "%\n" << std::flush;
    double bestLoss = 1e9;
    std::vector<float> best = net.params;
    long step = 0;
    const std::size_t batch = 256;
    constexpr double kSparseDecay = 3e-5;
    for (int e = 0; e < epochs; ++e) {
        std::shuffle(train.begin(), train.end(), rng);
        const double lr = lr0 * (e < epochs / 2 ? 1.0 : (e < epochs * 3 / 4 ? 0.4 : 0.15));
        for (std::size_t b0 = 0; b0 + batch <= train.size(); b0 += batch) {
            std::fill(grad.begin(), grad.end(), 0.0f);
            for (std::size_t bi = 0; bi < batch; ++bi) {
                const std::size_t idx = train[b0 + bi];
                const float* x = &all.x[idx * kValueInputs];
                const std::uint16_t* cs = &all.cards[idx * kValueMaxActive];
                const float* w1 = net.params.data();
                const float* b1 = w1 + static_cast<std::size_t>(hidden) * kValueInputs;
                const float* w2 = b1 + hidden;
                const float* sparse = w2 + hidden + 1;
                float h[512];
                double out = w2[hidden];
                for (int j = 0; j < hidden; ++j) {
                    double s = b1[j];
                    const float* row = w1 + static_cast<std::size_t>(j) * kValueInputs;
                    for (int i = 0; i < kValueInputs; ++i) s += static_cast<double>(row[i]) * x[i];
                    h[j] = static_cast<float>(std::tanh(s));
                    out += static_cast<double>(w2[j]) * h[j];
                }
                for (int k = 0; k < kValueMaxActive && cs[k] != 0xFFFF; ++k) out += sparse[cs[k]];
                const double p = 1.0 / (1.0 + std::exp(-out));
                const double dOut = p - all.y[idx];   // d loss / d out
                float* gw1 = grad.data();
                float* gb1 = gw1 + static_cast<std::size_t>(hidden) * kValueInputs;
                float* gw2 = gb1 + hidden;
                gw2[hidden] += static_cast<float>(dOut);
                for (int j = 0; j < hidden; ++j) {
                    gw2[j] += static_cast<float>(dOut * h[j]);
                    const double dh = dOut * w2[j] * (1.0 - static_cast<double>(h[j]) * h[j]);
                    gb1[j] += static_cast<float>(dh);
                    float* grow = gw1 + static_cast<std::size_t>(j) * kValueInputs;
                    for (int i = 0; i < kValueInputs; ++i) grow[i] += static_cast<float>(dh * x[i]);
                }
                float* gs = gw2 + hidden + 1;
                for (int k = 0; k < kValueMaxActive && cs[k] != 0xFFFF; ++k) gs[cs[k]] += static_cast<float>(dOut);
            }
            ++step;
            const double bc1 = 1.0 - std::pow(0.9, static_cast<double>(step)), bc2 = 1.0 - std::pow(0.999, static_cast<double>(step));
            for (std::size_t j = 0; j < P; ++j) {
                const double decay = j >= sparseBase ? kSparseDecay : 1e-6;
                const double g = grad[j] / static_cast<double>(batch) + decay * net.params[j];
                m[j] = static_cast<float>(0.9 * m[j] + 0.1 * g);
                v[j] = static_cast<float>(0.999 * v[j] + 0.001 * g * g);
                net.params[j] -= static_cast<float>(lr * (m[j] / bc1) / (std::sqrt(v[j] / bc2) + 1e-8));
            }
        }
        evaluate(valid, l, a);
        if (l < bestLoss) { bestLoss = l; best = net.params; }
        std::cout << "epoch " << e + 1 << ": holdout loss " << l << ", accuracy " << a * 100 << "%" << (l <= bestLoss ? "  (best)" : "") << "\n" << std::flush;
    }
    net.params = best;
    net.save(argv[3]);
    std::cout << "saved " << argv[3] << " (holdout loss " << bestLoss << ")\n";
    return 0;
}
