// Trains an upgraded ValueNetEx (68 features x 96 hidden units + 7392 sparse card weights) on millions of
// positions from mixed fast Policy self-play + real StrongBot self-play, initialized via function-preserving
// Net2WiderNet from ValueNet::builtin().
//   train_strong_value <data dir> <out value.bin> [fastGames=40000] [strongGames=3000] [epochs=22] [threads=0]
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <thread>
#include <vector>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "Decisions.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "LearnedPolicy.hpp"
#include "Priority.hpp"
#include "StrongBot.hpp"
#include "ValueNet.hpp"

using namespace cw;

namespace {

struct Samples {
    std::vector<float> x;                      // kValueExInputs per sample
    std::vector<std::uint16_t> cards;          // kValueMaxActive per sample
    std::vector<float> y;                      // 0, 0.5, 1
    std::vector<std::uint32_t> game;
    std::size_t size() const { return y.size(); }
};

ValueNet widenFromBuiltin(int targetHidden) {
    const ValueNet& src = ValueNet::builtin();
    ValueNet dst;
    const std::size_t newP = ValueNet::paramCount(targetHidden, true, kValueExInputs);
    dst.params.assign(newP, 0.0f);
    if (!src.ready() || !src.hasCards()) return dst;

    const int oldIn = src.inputDim();
    const int oldH = src.hidden();
    const float* sw1 = src.params.data();
    const float* sb1 = sw1 + static_cast<std::size_t>(oldH) * oldIn;
    const float* sw2 = sb1 + oldH;
    const float* sSparse = sw2 + oldH + 1;

    float* dw1 = dst.params.data();
    float* db1 = dw1 + static_cast<std::size_t>(targetHidden) * kValueExInputs;
    float* dw2 = db1 + targetHidden;
    float* dSparse = dw2 + targetHidden + 1;

    for (int j = 0; j < std::min(oldH, targetHidden); ++j) {
        std::copy_n(sw1 + static_cast<std::size_t>(j) * oldIn, std::min(oldIn, kValueExInputs),
                    dw1 + static_cast<std::size_t>(j) * kValueExInputs);
    }
    std::copy_n(sb1, std::min(oldH, targetHidden), db1);
    std::copy_n(sw2, std::min(oldH, targetHidden), dw2);
    dw2[targetHidden] = sw2[oldH];
    std::copy_n(sSparse, static_cast<std::size_t>(kValueSparse), dSparse);

    std::mt19937 rng(2026);
    std::normal_distribution<float> nd(0.0f, 0.22f / std::sqrt(static_cast<float>(kValueExInputs)));
    for (int j = oldH; j < targetHidden; ++j) {
        float* row = dw1 + static_cast<std::size_t>(j) * kValueExInputs;
        for (int i = 0; i < kValueExInputs; ++i) row[i] = nd(rng);
    }
    return dst;
}

void playFast(const std::vector<BuiltDeck>& decks, const PolicyModel& policy, std::uint32_t seed, std::uint32_t gameId, Samples& out) {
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

    const bool vsPlain = rng() % 10 < 2;
    const int plainSeat = vsPlain ? static_cast<int>(rng() % 2) : -1;
    const double temp = (rng() % 2 == 0) ? 1.0 : 0.85;

    struct Pending {
        std::array<float, kValueExInputs> f{};
        ValueCards cards;
        int seat = 0;
    };
    std::vector<Pending> pending;
    auto note = [&](int seat) {
        Pending p;
        valueFeaturesEx(g, seat, p.f.data());
        valueCards(g, seat, p.cards);
        p.seat = seat;
        pending.push_back(p);
    };

    int lastActive = -1, steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 100 && steps++ < 8000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        if (!c && g.activePlayer() != lastActive) {
            lastActive = g.activePlayer();
            note(0);
            note(1);
        }
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        bool done = false;
        if (!c && actor != plainSeat && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const CommandList list = decisionList(g, actor);
            if (list.items.size() > 1) note(actor);
            const int idx = policy.sample(g, actor, list, rng, temp);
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

void playStrong(const std::vector<BuiltDeck>& decks, const PolicyModel& policy, const ValueNet& value,
                std::uint32_t seed, std::uint32_t gameId, Samples& out) {
    std::mt19937 rng(seed * 2654435761u + 313u);
    const BuiltDeck& d0 = decks[rng() % decks.size()];
    const BuiltDeck& d1 = decks[rng() % decks.size()];
    PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero}, s1{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(s0), std::move(s1), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();

    StrongConfig cfg;
    cfg.engine = 2;
    cfg.threads = 1;
    cfg.firstRound = 3;
    cfg.maxRollouts = 72;
    cfg.timeMs = 600;
    cfg.reseed = true;
    cfg.policy = &policy;
    cfg.policyTemperature = 1.0;
    if (value.ready()) {
        cfg.value = &value;
        cfg.valueTurns = 3;
    }

    struct Pending {
        std::array<float, kValueExInputs> f{};
        ValueCards cards;
        int seat = 0;
    };
    std::vector<Pending> pending;
    auto note = [&](int seat) {
        Pending p;
        valueFeaturesEx(g, seat, p.f.data());
        valueCards(g, seat, p.cards);
        p.seat = seat;
        pending.push_back(p);
    };

    StrongMemory mem[2];
    int lastActive = -1, steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 60 && steps++ < 1200) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        if (!c && g.activePlayer() != lastActive) {
            lastActive = g.activePlayer();
            note(0);
            note(1);
        }
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        if (!c && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const CommandList list = decisionList(g, actor);
            if (list.items.size() > 1) note(actor);
        }
        cfg.memory = &mem[actor];
        const auto cmd = strongBotChoose(g, actor, rng, cfg);
        if (!cmd || !exec(*cmd).ok) {
            if (!botStepCommand(g, actor, exec)) break;
        }
        g.takeLog();
        g.takeEvents();
    }
    const int winner = g.winner() ? *g.winner() : -1;
    for (const Pending& p : pending) {
        // Weight StrongBot high-level board positions 2x
        for (int rep = 0; rep < 2; ++rep) {
            out.x.insert(out.x.end(), p.f.begin(), p.f.end());
            out.cards.insert(out.cards.end(), p.cards.slot.begin(), p.cards.slot.end());
            out.y.push_back(winner < 0 ? 0.5f : (winner == p.seat ? 1.0f : 0.0f));
            out.game.push_back(gameId);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 3) {
        std::cerr << "usage: train_strong_value <data dir> <out value.bin> [fastGames=40000] [strongGames=3000] [epochs=22] [threads=0]\n";
        return 2;
    }
    const fs::path dataDir = argv[1];
    const fs::path outPath = argv[2];
    const int fastGames = argc > 3 ? std::atoi(argv[3]) : 40000;
    const int strongGames = argc > 4 ? std::atoi(argv[4]) : 3000;
    const int epochs = argc > 5 ? std::atoi(argv[5]) : 22;
    int threads = argc > 6 ? std::atoi(argv[6]) : 0;
    if (threads <= 0) threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);

    auto read = [&](const char* name) {
        std::ifstream in(dataDir / name, std::ios::binary);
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
        const auto st = deckState(d, built);
        if (st == DeckState::Verified || st == DeckState::Playable) decks.push_back(std::move(built));
    }

    const PolicyModel& policy = PolicyModel::builtin();
    const ValueNet& builtinVal = ValueNet::builtin();
    const int totalGames = fastGames + strongGames;
    std::cout << "Generating " << fastGames << " fast + " << strongGames << " StrongBot games across " << threads << " threads...\n" << std::flush;

    const auto t0 = std::chrono::steady_clock::now();
    std::vector<Samples> perThread(static_cast<std::size_t>(threads));
    std::atomic<int> next{0};
    auto work = [&](int tid) {
        lowerThreadPriority();
        Samples& out = perThread[static_cast<std::size_t>(tid)];
        for (;;) {
            const int i = next.fetch_add(1);
            if (i >= totalGames) break;
            if (i < strongGames) {
                playStrong(decks, policy, builtinVal, 800000u + static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(i), out);
            } else {
                playFast(decks, policy, 424242u + static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(i), out);
            }
            if ((i + 1) % 2000 == 0) {
                const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::cout << "  " << (i + 1) << "/" << totalGames << " games (" << static_cast<int>(s) << "s)\n" << std::flush;
            }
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
    const double genSecs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "Generated " << all.size() << " positions in " << static_cast<int>(genSecs) << "s (~"
              << (all.x.size() * sizeof(float) + all.cards.size() * sizeof(std::uint16_t)) / (1024 * 1024) << " MB RAM).\n" << std::flush;

    std::vector<std::size_t> train, valid;
    for (std::size_t i = 0; i < all.size(); ++i) (all.game[i] % 10 == 0 ? valid : train).push_back(i);

    constexpr int hidden = 96;
    ValueNet net = widenFromBuiltin(hidden);
    const std::size_t P = net.params.size();
    const std::size_t sparseBase = P - static_cast<std::size_t>(kValueSparse);

    auto evalHoldout = [&](const ValueNet& candidate) {
        double loss = 0.0;
        long hit = 0, n = 0;
        for (const std::size_t i : valid) {
            ValueCards vc;
            std::copy_n(&all.cards[i * kValueMaxActive], kValueMaxActive, vc.slot.begin());
            const double p = std::clamp(candidate.predict(&all.x[i * kValueExInputs], vc), 1e-6, 1.0 - 1e-6);
            const double y = all.y[i];
            loss += -(y * std::log(p) + (1.0 - y) * std::log(1.0 - p));
            if (y != 0.5f) { ++n; hit += (p > 0.5) == (y > 0.5); }
        }
        return std::pair<double, double>{loss / static_cast<double>(std::max<std::size_t>(1, valid.size())),
                                         n ? static_cast<double>(hit) / static_cast<double>(n) : 0.0};
    };

    const auto [initLoss, initAcc] = evalHoldout(net);
    std::cout << "Holdout " << valid.size() << " positions | initial builtin baseline loss=" << initLoss
              << ", acc=" << initAcc * 100.0 << "%\n" << std::flush;

    double bestLoss = initLoss;
    std::vector<float> best = net.params;
    std::vector<float> m(P, 0.0f), v(P, 0.0f), grad(P);
    std::mt19937 rng(99);
    long step = 0;
    constexpr std::size_t batch = 512;
    constexpr double kSparseDecay = 3e-5;
    constexpr double lr0 = 0.0022;

    for (int e = 0; e < epochs; ++e) {
        std::shuffle(train.begin(), train.end(), rng);
        const double lr = lr0 * (e < epochs / 2 ? 1.0 : (e < epochs * 3 / 4 ? 0.35 : 0.12));
        for (std::size_t b0 = 0; b0 + batch <= train.size(); b0 += batch) {
            std::fill(grad.begin(), grad.end(), 0.0f);
            for (std::size_t bi = 0; bi < batch; ++bi) {
                const std::size_t idx = train[b0 + bi];
                const float* x = &all.x[idx * kValueExInputs];
                const std::uint16_t* cs = &all.cards[idx * kValueMaxActive];
                const float* w1 = net.params.data();
                const float* b1 = w1 + static_cast<std::size_t>(hidden) * kValueExInputs;
                const float* w2 = b1 + hidden;
                const float* sparse = w2 + hidden + 1;
                float h[512];
                double out = w2[hidden];
                for (int j = 0; j < hidden; ++j) {
                    double s = b1[j];
                    const float* row = w1 + static_cast<std::size_t>(j) * kValueExInputs;
                    for (int i = 0; i < kValueExInputs; ++i) s += static_cast<double>(row[i]) * x[i];
                    h[j] = static_cast<float>(std::tanh(s));
                    out += static_cast<double>(w2[j]) * h[j];
                }
                for (int k = 0; k < kValueMaxActive && cs[k] != 0xFFFF; ++k) out += sparse[cs[k]];
                const double p = 1.0 / (1.0 + std::exp(-out));
                const double dOut = p - all.y[idx];
                float* gw1 = grad.data();
                float* gb1 = gw1 + static_cast<std::size_t>(hidden) * kValueExInputs;
                float* gw2 = gb1 + hidden;
                gw2[hidden] += static_cast<float>(dOut);
                for (int j = 0; j < hidden; ++j) {
                    gw2[j] += static_cast<float>(dOut * h[j]);
                    const double dh = dOut * w2[j] * (1.0 - static_cast<double>(h[j]) * h[j]);
                    gb1[j] += static_cast<float>(dh);
                    float* grow = gw1 + static_cast<std::size_t>(j) * kValueExInputs;
                    for (int i = 0; i < kValueExInputs; ++i) grow[i] += static_cast<float>(dh * x[i]);
                }
                float* gs = gw2 + hidden + 1;
                for (int k = 0; k < kValueMaxActive && cs[k] != 0xFFFF; ++k) gs[cs[k]] += static_cast<float>(dOut);
            }
            ++step;
            const double bc1 = 1.0 - std::pow(0.9, static_cast<double>(step));
            const double bc2 = 1.0 - std::pow(0.999, static_cast<double>(step));
            for (std::size_t j = 0; j < P; ++j) {
                const double decay = j >= sparseBase ? kSparseDecay : 2e-6;
                const double g = grad[j] / static_cast<double>(batch) + decay * net.params[j];
                m[j] = static_cast<float>(0.9 * m[j] + 0.1 * g);
                v[j] = static_cast<float>(0.999 * v[j] + 0.001 * g * g);
                net.params[j] -= static_cast<float>(lr * (m[j] / bc1) / (std::sqrt(v[j] / bc2) + 1e-8));
            }
        }
        const auto [l, a] = evalHoldout(net);
        const bool isBest = l < bestLoss;
        if (isBest) { bestLoss = l; best = net.params; }
        std::cout << "epoch " << e + 1 << "/" << epochs << ": holdout loss=" << l << ", acc=" << a * 100.0
                  << "%" << (isBest ? "  (best!)" : "") << "\n" << std::flush;
    }
    net.params = best;
    net.save(outPath);
    std::cout << "Saved " << outPath.string() << " (best holdout loss=" << bestLoss << " vs baseline " << initLoss << ")\n";
    return 0;
}
