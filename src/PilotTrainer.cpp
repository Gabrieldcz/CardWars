#include "PilotTrainer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <fstream>
#include <random>
#include <sstream>
#include <utility>

#include "Bot.hpp"
#include "BotLevels.hpp"
#include "Decisions.hpp"
#include "Game.hpp"
#include "LearnedPolicy.hpp"
#include "Priority.hpp"
#include "StrongBot.hpp"
#include "ValueNet.hpp"

namespace cw {

namespace {

constexpr const char* kPolicyFile = "pilot_policy.bin";
constexpr const char* kValueFile = "pilot_value.bin";
constexpr const char* kStatsFile = "pilot_train_stats.txt";

constexpr int kTargetValueHidden = 96;   // 68-input x 96-hidden ValueNetEx (14,113 params)
constexpr int kFastGamesPerIter = 768;   // fast rollout-policy games for broad coverage (~3s)
constexpr int kStrongGamesPerIter = 24;  // real StrongBot vs StrongBot games (~5s)
constexpr int kGateStrongPairs = 24;     // 48 StrongBot duplicate-deal games (80r)
constexpr int kEvalPlainPairs = 20;      // 40 StrongBot vs Easy duplicate-deal games

constexpr std::size_t kMaxValueReplay = 8000000;   // ~2.85 GB max (68 floats + 40 u16 + 1 float = 356 B/sample)
constexpr std::size_t kMaxPolicyReplay = 350000;   // ~1.30 GB max
constexpr std::size_t kMaxOppPool = 32;
constexpr double kSoftTargetTemp = 0.08;

struct StoredPolicySample {
    std::vector<PolicyFeature> feats;
    std::vector<std::uint32_t> begin;
    std::vector<float> targetProb;
    float weight = 1.0f;
};

struct ValueSample {
    std::array<float, kValueExInputs> f{};
    ValueCards cards;
    int seat = 0;
};

struct TrialOut {
    std::vector<StoredPolicySample> distilled;
    std::vector<ValueSample> valSamples;
    int winner = -1;
};

struct ValueReplayBuffer {
    std::vector<float> x;
    std::vector<std::uint16_t> cards;
    std::vector<float> y;
    std::size_t writePos = 0;
    std::size_t count = 0;

    void push(const float* fx, const ValueCards& vc, float target) {
        if (y.size() < kMaxValueReplay) {
            x.insert(x.end(), fx, fx + kValueExInputs);
            cards.insert(cards.end(), vc.slot.begin(), vc.slot.end());
            y.push_back(target);
            count = y.size();
            writePos = count % kMaxValueReplay;
            return;
        }
        std::copy_n(fx, kValueExInputs, &x[writePos * kValueExInputs]);
        std::copy_n(vc.slot.begin(), kValueMaxActive, &cards[writePos * kValueMaxActive]);
        y[writePos] = target;
        writePos = (writePos + 1) % kMaxValueReplay;
    }

    // O(1) recent sample lookup without any extra memory structure
    std::size_t pickRecent(std::mt19937& rng) const {
        if (count == 0) return 0;
        const std::size_t span = std::max<std::size_t>(1, count / 4);
        const std::size_t offset = std::uniform_int_distribution<std::size_t>(1, span)(rng);
        const std::size_t head = (count < kMaxValueReplay) ? count : writePos;
        return (head + count - (offset % count)) % count;
    }

    std::size_t bytes() const {
        return x.capacity() * sizeof(float) + cards.capacity() * sizeof(std::uint16_t) + y.capacity() * sizeof(float);
    }
};

struct PolicyReplayBuffer {
    std::vector<StoredPolicySample> items;
    std::size_t writePos = 0;
    std::size_t totalBytes = 0;

    static std::size_t sampleBytes(const StoredPolicySample& s) {
        return s.feats.capacity() * sizeof(PolicyFeature) +
               s.begin.capacity() * sizeof(std::uint32_t) +
               s.targetProb.capacity() * sizeof(float) +
               sizeof(StoredPolicySample);
    }

    void push(StoredPolicySample s) {
        const std::size_t sz = sampleBytes(s);
        if (items.size() < kMaxPolicyReplay) {
            totalBytes += sz;
            items.push_back(std::move(s));
            writePos = items.size() % kMaxPolicyReplay;
            return;
        }
        const std::size_t oldSz = sampleBytes(items[writePos]);
        totalBytes = totalBytes >= oldSz ? (totalBytes - oldSz + sz) : sz;
        items[writePos] = std::move(s);
        writePos = (writePos + 1) % kMaxPolicyReplay;
    }

    std::size_t bytes() const { return totalBytes; }
};

void saveStatsFile(const std::filesystem::path& file, const PilotTrainStats& s) {
    std::ofstream out(file, std::ios::trunc);
    if (!out) return;
    out << s.generation << " " << s.iterations << " " << s.totalGames << " "
        << s.vsChampionRate << " " << s.vsPlainRate << " " << s.valueLoss << "\n";
}

bool loadStatsFile(const std::filesystem::path& file, PilotTrainStats& s) {
    std::ifstream in(file);
    if (!in) return false;
    int gen = 0;
    long long iters = 0, games = 0;
    double vsChamp = 0.5, vsPlain = 0.0, vLoss = 0.0;
    if (!(in >> gen >> iters >> games >> vsChamp >> vsPlain >> vLoss)) return false;
    s.generation = gen;
    s.iterations = iters;
    s.totalGames = games;
    s.vsChampionRate = vsChamp;
    s.vsPlainRate = vsPlain;
    s.valueLoss = vLoss;
    return true;
}

// Function-preserving expansion from ValueNet (44 or 68 inputs) -> kValueExInputs (68) x targetHidden (96).
ValueNet widenValueNetEx(const ValueNet& src, int targetHidden) {
    if (!src.ready() || !src.hasCards()) {
        ValueNet fresh;
        const std::size_t P = ValueNet::paramCount(targetHidden, true, kValueExInputs);
        fresh.params.assign(P, 0.0f);
        std::mt19937 rng(99);
        std::normal_distribution<float> nd(0.0f, 0.3f);
        for (int j = 0; j < targetHidden; ++j) {
            for (int i = 0; i < kValueExInputs; ++i) {
                fresh.params[static_cast<std::size_t>(j) * kValueExInputs + static_cast<std::size_t>(i)] =
                    nd(rng) / std::sqrt(static_cast<float>(kValueExInputs)) * 2.0f;
            }
        }
        return fresh;
    }
    const int oldIn = src.inputDim();
    const int oldH = src.hidden();
    if (oldIn == kValueExInputs && oldH >= targetHidden) return src;

    ValueNet dst;
    const std::size_t newP = ValueNet::paramCount(targetHidden, true, kValueExInputs);
    dst.params.assign(newP, 0.0f);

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
    dw2[targetHidden] = sw2[oldH];   // b2
    std::copy_n(sSparse, static_cast<std::size_t>(kValueSparse), dSparse);

    std::mt19937 rng(2026);
    std::normal_distribution<float> nd(0.0f, 0.25f / std::sqrt(static_cast<float>(kValueExInputs)));
    for (int j = oldH; j < targetHidden; ++j) {
        float* row = dw1 + static_cast<std::size_t>(j) * kValueExInputs;
        for (int i = 0; i < kValueExInputs; ++i) row[i] = nd(rng);
        // dw2[j] starts at 0.0f so initial predictions remain identical to `src`
    }
    return dst;
}

TrialOut playFastValueGame(const std::vector<BuiltDeck>& decks,
                           const PolicyModel& p0,
                           const PolicyModel& p1,
                           std::uint32_t seed,
                           std::uint32_t d0Idx,
                           std::uint32_t d1Idx,
                           const std::atomic<bool>& stopFlag) {
    std::mt19937 rng(seed * 2654435761u + 99u);
    const BuiltDeck& d0 = decks[d0Idx % decks.size()];
    const BuiltDeck& d1 = decks[d1Idx % decks.size()];
    PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero};
    PlayerSetup s1{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(s0), std::move(s1), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();

    TrialOut out;
    const PolicyModel* seatP[2] = {&p0, &p1};
    auto noteValue = [&](int seat) {
        ValueSample vs;
        valueFeaturesEx(g, seat, vs.f.data());
        valueCards(g, seat, vs.cards);
        vs.seat = seat;
        out.valSamples.push_back(vs);
    };

    int lastActive = -1;
    int steps = 0;
    while (!stopFlag.load() && !g.winner() && !g.isDraw() && g.turnNumber() < 80 && steps++ < 4000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        if (!c && g.activePlayer() != lastActive) {
            lastActive = g.activePlayer();
            noteValue(0);
            noteValue(1);
        }
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        bool done = false;
        const PolicyModel* pm = seatP[actor];
        if (!c && pm && pm->ready() && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const CommandList list = decisionList(g, actor);
            if (list.items.size() == 1) {
                done = exec(list.items.front()).ok;
            } else if (list.items.size() > 1) {
                noteValue(actor);
                const int idx = pm->sample(g, actor, list, rng, 1.0);
                done = idx >= 0 && exec(list.items[static_cast<std::size_t>(idx)]).ok;
            }
        }
        if (!done && !botStepCommand(g, actor, exec)) break;
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) out.winner = *g.winner();
    return out;
}

TrialOut playStrongSelfPlayGame(const std::vector<BuiltDeck>& decks,
                                const PolicyModel& p0,
                                const ValueNet& v0,
                                const PolicyModel& p1,
                                const ValueNet& v1,
                                std::uint32_t seed,
                                std::uint32_t d0Idx,
                                std::uint32_t d1Idx,
                                const std::atomic<bool>& stopFlag) {
    std::mt19937 rng(seed * 2654435761u + 313u);
    const BuiltDeck& d0 = decks[d0Idx % decks.size()];
    const BuiltDeck& d1 = decks[d1Idx % decks.size()];
    PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero};
    PlayerSetup s1{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(s0), std::move(s1), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();

    std::vector<std::pair<Command, double>> candScores;
    StrongConfig cfg[2];
    for (int s = 0; s < 2; ++s) {
        cfg[s].engine = 2;
        cfg[s].threads = 1;
        cfg[s].firstRound = 3;
        cfg[s].maxRollouts = 64;
        cfg[s].timeMs = 400;
        cfg[s].reseed = true;
        cfg[s].cancel = &stopFlag;
        cfg[s].policy = (s == 0 ? &p0 : &p1);
        cfg[s].policyTemperature = 1.0;
        const ValueNet& vn = (s == 0 ? v0 : v1);
        if (vn.ready()) {
            cfg[s].value = &vn;
            cfg[s].valueTurns = (vn.inputDim() == kValueExInputs) ? 4 : 3;
        }
    }
    cfg[0].candidateScores = &candScores;

    TrialOut out;
    StrongMemory mem[2];
    std::vector<PolicyFeature> feats;
    feats.reserve(64);

    auto noteValue = [&](int seat) {
        ValueSample vs;
        valueFeaturesEx(g, seat, vs.f.data());
        valueCards(g, seat, vs.cards);
        vs.seat = seat;
        out.valSamples.push_back(vs);
    };

    int lastActive = -1;
    int steps = 0;
    while (!stopFlag.load() && !g.winner() && !g.isDraw() && g.turnNumber() < 45 && steps++ < 800) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        if (!c && g.activePlayer() != lastActive) {
            lastActive = g.activePlayer();
            noteValue(0);
            noteValue(1);
        }
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        const bool mainOrFight = !c && (g.phase() == Phase::Main || g.phase() == Phase::Fight);
        CommandList list;
        if (mainOrFight) list = decisionList(g, actor);
        if (mainOrFight && list.items.size() > 1) noteValue(actor);

        candScores.clear();
        cfg[actor].memory = &mem[actor];
        const auto cmd = strongBotChoose(g, actor, rng, cfg[actor]);
        if (stopFlag.load()) break;

        if (mainOrFight && actor == 0 && list.items.size() > 1 && !candScores.empty()) {
            const std::size_t n = list.items.size();
            std::vector<double> qVals(n, -1.0);
            double minQ = 1.0, maxQ = -1.0;
            bool anyQ = false;
            for (std::size_t i = 0; i < n; ++i) {
                for (const auto& [cc, q] : candScores) {
                    if (sameCommand(list.items[i], cc)) {
                        qVals[i] = q;
                        minQ = std::min(minQ, q);
                        maxQ = std::max(maxQ, q);
                        anyQ = true;
                        break;
                    }
                }
            }
            if (anyQ && (maxQ - minQ) >= 0.05) {
                StoredPolicySample sp;
                sp.begin.push_back(0);
                sp.targetProb.resize(n, 0.0f);
                double zt = 0.0;
                std::vector<double> tp(n, 0.0);
                for (std::size_t i = 0; i < n; ++i) {
                    const double qi = (qVals[i] < -0.5) ? (minQ - 0.15) : qVals[i];
                    tp[i] = std::exp((qi - maxQ) / kSoftTargetTemp);
                    zt += tp[i];
                }
                for (std::size_t i = 0; i < n; ++i) sp.targetProb[i] = static_cast<float>(tp[i] / zt);
                for (std::size_t i = 0; i < n; ++i) {
                    policyFeatures(g, actor, list.items[i], list.hasPlain && i == 0, static_cast<int>(i), feats);
                    sp.feats.insert(sp.feats.end(), feats.begin(), feats.end());
                    sp.begin.push_back(static_cast<std::uint32_t>(sp.feats.size()));
                }
                sp.weight = 1.0f;
                out.distilled.push_back(std::move(sp));
            }
        }
        if (!cmd || !exec(*cmd).ok) {
            if (!botStepCommand(g, actor, exec)) break;
        }
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) out.winner = *g.winner();
    return out;
}

void accumulatePolicyGradKL(const std::vector<PolicyFeature>& feats,
                            const std::vector<std::uint32_t>& begin,
                            const double* scores,
                            const float* targetProb,
                            std::size_t n,
                            double weight,
                            std::vector<float>& grad,
                            std::vector<double>& pBuf) {
    if (std::fabs(weight) < 1e-6 || n == 0) return;
    double mx = -1e300;
    for (std::size_t c = 0; c < n; ++c) mx = std::max(mx, scores[c]);
    pBuf.resize(n);
    double z = 0.0;
    for (std::size_t c = 0; c < n; ++c) {
        pBuf[c] = std::exp(scores[c] - mx);
        z += pBuf[c];
    }
    for (double& x : pBuf) x /= z;
    for (std::size_t c = 0; c < n; ++c) {
        const double coeff = weight * (static_cast<double>(targetProb[c]) - pBuf[c]);
        if (std::fabs(coeff) < 1e-7) continue;
        for (std::uint32_t k = begin[c]; k < begin[c + 1]; ++k) {
            grad[feats[k].index] += static_cast<float>(coeff) * feats[k].value;
        }
    }
}

double evaluateStrongPaired(const std::vector<BuiltDeck>& decks,
                            const PolicyModel& candPol,
                            const ValueNet& candVal,
                            const PolicyModel* oppPol,
                            const ValueNet* oppVal,
                            int pairs,
                            int threads,
                            std::uint32_t seedBase,
                            const std::atomic<bool>& stopFlag) {
    std::atomic<int> next{0};
    std::atomic<long> score2{0};
    std::atomic<long> totalGames{0};
    auto work = [&] {
        lowerThreadPriority();
        for (;;) {
            if (stopFlag.load()) break;
            const int p = next.fetch_add(1);
            if (p >= pairs) break;
            std::mt19937 pairRng(seedBase + static_cast<std::uint32_t>(p) * 2654435761u);
            const std::uint32_t d0 = static_cast<std::uint32_t>(pairRng() % decks.size());
            const std::uint32_t d1 = static_cast<std::uint32_t>(pairRng() % decks.size());
            const std::uint32_t dealSeed = seedBase + static_cast<std::uint32_t>(p) * 31u;
            for (int swap = 0; swap < 2; ++swap) {
                if (stopFlag.load()) break;
                const int candSeat = swap;
                const BuiltDeck& deckA = decks[swap == 0 ? d0 : d1];
                const BuiltDeck& deckB = decks[swap == 0 ? d1 : d0];
                PlayerSetup s0{"A", deckA.cards, deckA.landscapes, deckA.hero};
                PlayerSetup s1{"B", deckB.cards, deckB.landscapes, deckB.hero};
                GameOptions o;
                o.seed = dealSeed;
                Game g(std::move(s0), std::move(s1), o);
                g.mulligan(0);
                g.mulligan(1);
                g.start();

                StrongConfig cCfg;
                cCfg.engine = 2;
                cCfg.threads = 1;
                cCfg.firstRound = 3;
                cCfg.maxRollouts = (oppPol == nullptr) ? 160 : 80;
                cCfg.timeMs = 500;
                cCfg.reseed = true;
                cCfg.cancel = &stopFlag;
                cCfg.policy = &candPol;
                cCfg.policyTemperature = 1.0;
                if (candVal.ready()) {
                    cCfg.value = &candVal;
                    cCfg.valueTurns = (candVal.inputDim() == kValueExInputs) ? 4 : 3;
                }

                StrongConfig oCfg;
                if (oppPol && oppVal) {
                    oCfg = cCfg;
                    oCfg.policy = oppPol;
                    oCfg.value = oppVal->ready() ? oppVal : nullptr;
                }

                StrongMemory mem[2];
                std::mt19937 rng(dealSeed + 777u);
                int steps = 0;
                while (!stopFlag.load() && !g.winner() && !g.isDraw() && g.turnNumber() < 55 && steps++ < 1000) {
                    const PendingChoice* c = g.pendingChoice();
                    const int actor = c ? c->player : g.activePlayer();
                    std::optional<Command> cmd;
                    if (actor == candSeat) {
                        cCfg.memory = &mem[actor];
                        cmd = strongBotChoose(g, actor, rng, cCfg);
                    } else if (oppPol && oppVal) {
                        oCfg.memory = &mem[actor];
                        cmd = strongBotChoose(g, actor, rng, oCfg);
                    } else {
                        cmd = botLevelChoose(g, actor, BotLevel::Easy, rng, &mem[actor]);
                    }
                    if (stopFlag.load()) break;
                    if (!cmd || !applyCommand(g, *cmd).ok) {
                        if (!botStepCommand(g, actor, [&g](const Command& cm) { return applyCommand(g, cm); })) break;
                    }
                    g.takeLog();
                    g.takeEvents();
                }
                if (stopFlag.load()) break;
                const int w = g.winner() ? *g.winner() : -1;
                score2.fetch_add(w == candSeat ? 2 : (w < 0 ? 1 : 0));
                totalGames.fetch_add(1);
            }
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (auto& th : pool) th.join();
    const long tot = totalGames.load();
    return tot > 0 ? static_cast<double>(score2.load()) / (2.0 * static_cast<double>(tot)) : 0.5;
}

double evalValueHoldout(const ValueReplayBuffer& rb, const ValueNet& net) {
    if (rb.count < 10 || !net.ready()) return 0.0;
    const std::size_t totalHoldout = rb.count / 10;
    const std::size_t step = std::max<std::size_t>(10, (totalHoldout / 4096) * 10);
    double loss = 0.0;
    std::size_t n = 0;
    for (std::size_t i = 0; i < rb.count; i += step) {
        ValueCards vc;
        std::copy_n(&rb.cards[i * kValueMaxActive], kValueMaxActive, vc.slot.begin());
        const double p = std::clamp(net.predict(&rb.x[i * kValueExInputs], vc), 1e-6, 1.0 - 1e-6);
        const double y = rb.y[i];
        loss += -(y * std::log(p) + (1.0 - y) * std::log(1.0 - p));
        ++n;
    }
    return n > 0 ? loss / static_cast<double>(n) : 0.0;
}

int threadsForMode(TrainCpuMode mode) {
    const int hw = std::max(2, static_cast<int>(std::thread::hardware_concurrency()));
    switch (mode) {
        case TrainCpuMode::Eco: return std::max(1, (hw * 2) / 5);
        case TrainCpuMode::Balanced: return std::max(1, (hw * 2) / 3);
        case TrainCpuMode::Max: return std::max(1, hw - 1);
    }
    return std::max(1, hw / 2);
}

} // namespace

struct PilotTrainer::Buffers {
    ValueReplayBuffer valueReplay;
    PolicyReplayBuffer policyReplay;
    std::deque<PolicyModel> oppPool;
    PolicyModel currentModel;
    PolicyModel championModel;
    PolicyModel anchorModel;
    std::vector<float> mR, vR;
    std::vector<float> mV, vV;
    ValueNet valueNet;
    ValueNet championValueNet;
    ValueNet bestValueNet;
    ValueNet anchorValueNet;
    double bestHoldoutLoss = 1e9;
    long replayStep = 0;
    long valStep = 0;
    bool initialized = false;
};

PilotTrainer::PilotTrainer() = default;

PilotTrainer::~PilotTrainer() {
    stop();
    buffers_.reset();
}

void PilotTrainer::loadSaved(const std::filesystem::path& dataDir) {
    PolicyModel pol;
    if (pol.load(dataDir / kPolicyFile) && pol.ready()) {
        PolicyModel::setActive(std::move(pol));
    }
    ValueNet val;
    if (val.load(dataDir / kValueFile) && val.ready()) {
        ValueNet::setActive(std::move(val));
    }
    PilotTrainStats s = stats();
    if (loadStatsFile(dataDir / kStatsFile, s)) {
        updateStats(s);
    }
}

void PilotTrainer::start(const std::filesystem::path& dataDir, std::vector<BuiltDeck> decks, TrainCpuMode cpuMode) {
    if (running_.load() || decks.empty()) return;
    stop();
    if (!buffers_) buffers_ = std::make_unique<Buffers>();
    stopRequested_.store(false);
    running_.store(true);
    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        stats_.running = true;
        stats_.cpuMode = cpuMode;
        stats_.status = "Iniciando auto-treino...";
    }
    worker_ = std::thread(&PilotTrainer::runLoop, this, dataDir, std::move(decks), cpuMode);
}

void PilotTrainer::requestStop() {
    stopRequested_.store(true);
    std::lock_guard<std::mutex> lock(statsMutex_);
    if (running_.load()) stats_.status = "Parando e salvando...";
}

void PilotTrainer::stop() {
    stopRequested_.store(true);
    if (worker_.joinable()) worker_.join();
    running_.store(false);
    std::lock_guard<std::mutex> lock(statsMutex_);
    stats_.running = false;
    if (stats_.status.rfind("Treinando", 0) == 0 || stats_.status.rfind("Avaliando", 0) == 0 ||
        stats_.status.rfind("Validando", 0) == 0 || stats_.status.rfind("Iniciando", 0) == 0 ||
        stats_.status.rfind("Medindo", 0) == 0 || stats_.status.rfind("Parando", 0) == 0) {
        stats_.status = "Treino pausado (pesos salvos)";
    }
}

void PilotTrainer::releaseRam() {
    stop();
    buffers_.reset();
    std::lock_guard<std::mutex> lock(statsMutex_);
    stats_.ramMb = 0;
}

void PilotTrainer::resetWeights(const std::filesystem::path& dataDir) {
    releaseRam();
    std::error_code ec;
    std::filesystem::remove(dataDir / kPolicyFile, ec);
    std::filesystem::remove(dataDir / kValueFile, ec);
    std::filesystem::remove(dataDir / kStatsFile, ec);
    PolicyModel::setActive(PolicyModel::builtin());
    ValueNet::setActive(ValueNet::builtin());
    PilotTrainStats fresh;
    fresh.status = "Pesos restaurados ao padrão";
    updateStats(fresh);
}

PilotTrainStats PilotTrainer::stats() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return stats_;
}

void PilotTrainer::updateStats(const PilotTrainStats& next) {
    std::lock_guard<std::mutex> lock(statsMutex_);
    stats_ = next;
}

void PilotTrainer::runLoop(std::filesystem::path dataDir, std::vector<BuiltDeck> decks, TrainCpuMode cpuMode) {
    lowerThreadPriority();
    const int threads = threadsForMode(cpuMode);

    Buffers& B = *buffers_;
    if (!B.initialized) {
        B.anchorModel = PolicyModel::builtin();
        B.anchorValueNet = ValueNet::builtin();

        B.currentModel.weights = PolicyModel::activeShared()->weights;
        if (B.currentModel.weights.size() != kPolicyDim) B.currentModel.weights.assign(kPolicyDim, 0.0f);
        B.championModel = B.currentModel;
        B.oppPool.clear();
        B.oppPool.push_back(B.championModel);

        B.valueNet = widenValueNetEx(*ValueNet::activeShared(), kTargetValueHidden);
        B.championValueNet = B.valueNet;
        B.bestValueNet = B.valueNet;
        B.bestHoldoutLoss = 1e9;

        const std::size_t valP = B.valueNet.params.size();
        B.mR.assign(kPolicyDim, 0.0f);
        B.vR.assign(kPolicyDim, 0.0f);
        B.mV.assign(valP, 0.0f);
        B.vV.assign(valP, 0.0f);
        B.initialized = true;
    }

    const int hidden = B.valueNet.hidden();
    const std::size_t valP = B.valueNet.params.size();

    PilotTrainStats cur = stats();
    cur.running = true;
    cur.cpuMode = cpuMode;
    cur.threads = threads;
    if (cur.vsPlainRate <= 0.0 && !stopRequested_.load()) {
        cur.status = "Medindo StrongBot inicial vs Bot Fácil...";
        updateStats(cur);
        cur.vsPlainRate = evaluateStrongPaired(decks, B.championModel, B.championValueNet, nullptr, nullptr, 12, threads, 777000u, stopRequested_);
        updateStats(cur);
    }

    const auto tStart = std::chrono::steady_clock::now();
    long long sessionGames = 0;

    const int totalBatchGames = kFastGamesPerIter + kStrongGamesPerIter;

    while (!stopRequested_.load()) {
        ++cur.iterations;
        cur.status = "Treinando geração #" + std::to_string(cur.generation) + " (" + std::to_string(threads) + " threads)...";
        updateStats(cur);

        struct ValBatch {
            std::vector<float> x;
            std::vector<std::uint16_t> cards;
            std::vector<float> y;
        };

        std::vector<ValBatch> valBatches(static_cast<std::size_t>(threads));
        std::vector<std::vector<StoredPolicySample>> distilledBatches(static_cast<std::size_t>(threads));
        std::atomic<int> next{0};
        std::atomic<long long> gamesDone{0};

        std::vector<PolicyModel> poolSnap(B.oppPool.begin(), B.oppPool.end());
        const PolicyModel candSnap = B.currentModel;
        const ValueNet valSnap = B.valueNet;
        const std::uint32_t iterSeed = static_cast<std::uint32_t>(cur.iterations) * 1000003u + 17u;

        auto work = [&](int tid) {
            lowerThreadPriority();
            ValBatch& vb = valBatches[static_cast<std::size_t>(tid)];
            std::vector<StoredPolicySample>& db = distilledBatches[static_cast<std::size_t>(tid)];
            std::mt19937 trng(iterSeed + static_cast<std::uint32_t>(tid) * 7919u);

            for (;;) {
                if (stopRequested_.load()) break;
                const int i = next.fetch_add(1);
                if (i >= totalBatchGames) break;

                const std::uint32_t seed = iterSeed + static_cast<std::uint32_t>(i) * 13u;
                const std::uint32_t d0 = static_cast<std::uint32_t>(trng() % decks.size());
                const std::uint32_t d1 = static_cast<std::uint32_t>(trng() % decks.size());

                TrialOut t;
                if (i < kStrongGamesPerIter) {
                    const PolicyModel& oppP = (i % 3 == 0 && !poolSnap.empty()) ? poolSnap[trng() % poolSnap.size()] : B.championModel;
                    const ValueNet& oppV = (i % 2 == 0) ? valSnap : B.championValueNet;
                    t = playStrongSelfPlayGame(decks, candSnap, valSnap, oppP, oppV, seed, d0, d1, stopRequested_);
                    if (stopRequested_.load()) break;
                    for (auto& sp : t.distilled) db.push_back(std::move(sp));
                    for (const ValueSample& vs : t.valSamples) {
                        for (int rep = 0; rep < 2; ++rep) {
                            vb.x.insert(vb.x.end(), vs.f.begin(), vs.f.end());
                            vb.cards.insert(vb.cards.end(), vs.cards.slot.begin(), vs.cards.slot.end());
                            vb.y.push_back(t.winner < 0 ? 0.5f : (t.winner == vs.seat ? 1.0f : 0.0f));
                        }
                    }
                } else {
                    const PolicyModel& oppP = (i % 4 == 0) ? B.anchorModel : ((i % 3 == 0 && !poolSnap.empty()) ? poolSnap[trng() % poolSnap.size()] : candSnap);
                    t = playFastValueGame(decks, candSnap, oppP, seed, d0, d1, stopRequested_);
                    if (stopRequested_.load()) break;
                    for (const ValueSample& vs : t.valSamples) {
                        vb.x.insert(vb.x.end(), vs.f.begin(), vs.f.end());
                        vb.cards.insert(vb.cards.end(), vs.cards.slot.begin(), vs.cards.slot.end());
                        vb.y.push_back(t.winner < 0 ? 0.5f : (t.winner == vs.seat ? 1.0f : 0.0f));
                    }
                }
                gamesDone.fetch_add(1);
            }
        };

        std::vector<std::thread> pool;
        for (int t = 1; t < threads; ++t) pool.emplace_back(work, t);
        work(0);
        for (auto& th : pool) th.join();

        const long long gBatch = gamesDone.load();
        sessionGames += gBatch;
        cur.totalGames += gBatch;
        const double elapsed = std::max(0.05, std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count());
        cur.gamesPerSec = static_cast<double>(sessionGames) / elapsed;

        if (stopRequested_.load()) {
            updateStats(cur);
            break;
        }

        // ---- 1) Gentle Local-SGD Soft-KL Policy Distillation (preserves T=1.0 calibration)
        for (auto& db : distilledBatches) {
            for (auto& sp : db) B.policyReplay.push(std::move(sp));
            db.clear();
        }
        if (B.policyReplay.items.size() >= 128 && !stopRequested_.load()) {
            constexpr int kLocalBatchesPerThread = 2;
            constexpr std::size_t kBatchSize = 128;
            constexpr double kLrReplay = 0.0004;
            constexpr double kBeta1 = 0.9, kBeta2 = 0.999, kEps = 1e-8;
            const std::size_t totalP = B.policyReplay.items.size();
            const std::size_t recentStart = (totalP * 3) / 4;
            const long baseStep = B.replayStep;

            std::vector<std::vector<float>> workerW(static_cast<std::size_t>(threads), B.currentModel.weights);
            std::vector<std::vector<float>> workerMR(static_cast<std::size_t>(threads), B.mR);
            std::vector<std::vector<float>> workerVR(static_cast<std::size_t>(threads), B.vR);

            auto replayWork = [&](int tid) {
                lowerThreadPriority();
                std::vector<float>& w = workerW[static_cast<std::size_t>(tid)];
                std::vector<float>& m = workerMR[static_cast<std::size_t>(tid)];
                std::vector<float>& v = workerVR[static_cast<std::size_t>(tid)];
                std::vector<float> rGrad(kPolicyDim, 0.0f);
                std::vector<double> pBuf, sBuf;
                pBuf.reserve(64);
                sBuf.reserve(64);
                std::mt19937 rrng(iterSeed * 31u + static_cast<std::uint32_t>(tid) * 104729u + 7u);
                std::uniform_int_distribution<std::size_t> allDist(0, totalP - 1);
                std::uniform_int_distribution<std::size_t> recDist(recentStart, totalP - 1);
                long step = baseStep;

                for (int b = 0; b < kLocalBatchesPerThread && !stopRequested_.load(); ++b) {
                    std::fill(rGrad.begin(), rGrad.end(), 0.0f);
                    for (std::size_t bi = 0; bi < kBatchSize; ++bi) {
                        const std::size_t idx = (bi % 2 == 0) ? recDist(rrng) : allDist(rrng);
                        const StoredPolicySample& sp = B.policyReplay.items[idx];
                        const std::size_t n = sp.targetProb.size();
                        if (n < 2) continue;
                        sBuf.resize(n);
                        for (std::size_t c = 0; c < n; ++c) {
                            double s = 0.0;
                            for (std::uint32_t k = sp.begin[c]; k < sp.begin[c + 1]; ++k) {
                                s += static_cast<double>(w[sp.feats[k].index]) * sp.feats[k].value;
                            }
                            sBuf[c] = s;
                        }
                        accumulatePolicyGradKL(sp.feats, sp.begin, sBuf.data(), sp.targetProb.data(), n, sp.weight, rGrad, pBuf);
                    }
                    ++step;
                    const double bc1 = 1.0 - std::pow(kBeta1, static_cast<double>(step));
                    const double bc2 = 1.0 - std::pow(kBeta2, static_cast<double>(step));
                    const double invBatch = 1.0 / static_cast<double>(kBatchSize);
                    for (std::size_t j = 0; j < kPolicyDim; ++j) {
                        if (rGrad[j] == 0.0f && m[j] == 0.0f) continue;
                        const double gr = rGrad[j] * invBatch - 1e-5 * static_cast<double>(w[j]);
                        m[j] = static_cast<float>(kBeta1 * m[j] + (1.0 - kBeta1) * gr);
                        v[j] = static_cast<float>(kBeta2 * v[j] + (1.0 - kBeta2) * gr * gr);
                        w[j] += static_cast<float>(kLrReplay * (m[j] / bc1) / (std::sqrt(v[j] / bc2) + kEps));
                    }
                }
            };

            std::vector<std::thread> rPool;
            for (int t = 1; t < threads; ++t) rPool.emplace_back(replayWork, t);
            replayWork(0);
            for (auto& th : rPool) th.join();

            B.replayStep += kLocalBatchesPerThread;
            const double invT = 1.0 / static_cast<double>(threads);
            for (std::size_t j = 0; j < kPolicyDim; ++j) {
                double sw = 0.0, sm = 0.0, sv = 0.0;
                for (int t = 0; t < threads; ++t) {
                    sw += workerW[static_cast<std::size_t>(t)][j];
                    sm += workerMR[static_cast<std::size_t>(t)][j];
                    sv += workerVR[static_cast<std::size_t>(t)][j];
                }
                B.currentModel.weights[j] = static_cast<float>(sw * invT);
                B.mR[j] = static_cast<float>(sm * invT);
                B.vR[j] = static_cast<float>(sv * invT);
            }
        }

        // ---- 2) Parallel Local-SGD ValueNetEx (68 x 96) on 8M RAM ReplayBuffer
        for (auto& vb : valBatches) {
            const std::size_t n = vb.y.size();
            for (std::size_t i = 0; i < n; ++i) {
                ValueCards vc;
                std::copy_n(&vb.cards[i * kValueMaxActive], kValueMaxActive, vc.slot.begin());
                B.valueReplay.push(&vb.x[i * kValueExInputs], vc, vb.y[i]);
            }
            vb = ValBatch{};
        }

        if (B.valueReplay.count >= 1024 && !stopRequested_.load()) {
            const double curBestLoss = evalValueHoldout(B.valueReplay, B.bestValueNet);
            const double builtinLoss = ValueNet::builtin().ready() ? evalValueHoldout(B.valueReplay, ValueNet::builtin()) : 1e9;
            B.bestHoldoutLoss = std::min(curBestLoss, builtinLoss);

            const std::size_t sparseBase = valP - static_cast<std::size_t>(kValueSparse);
            constexpr std::size_t kBatch = 128;
            constexpr int kLocalStepsPerThread = 24;
            constexpr double kLrVal = 0.0005;
            constexpr double kSparseDecay = 3e-5;
            const long baseValStep = B.valStep;

            std::vector<std::vector<float>> workerP(static_cast<std::size_t>(threads), B.valueNet.params);
            std::vector<std::vector<float>> workerMV(static_cast<std::size_t>(threads), B.mV);
            std::vector<std::vector<float>> workerVV(static_cast<std::size_t>(threads), B.vV);

            auto valWork = [&](int tid) {
                lowerThreadPriority();
                std::vector<float>& params = workerP[static_cast<std::size_t>(tid)];
                std::vector<float>& mV = workerMV[static_cast<std::size_t>(tid)];
                std::vector<float>& vV = workerVV[static_cast<std::size_t>(tid)];
                std::vector<float> gradV(valP, 0.0f);
                std::mt19937 vrng(iterSeed * 53u + static_cast<std::uint32_t>(tid) * 1299709u + 19u);
                std::uniform_int_distribution<std::size_t> globalDist(0, B.valueReplay.count - 1);
                long step = baseValStep;

                for (int sIter = 0; sIter < kLocalStepsPerThread && !stopRequested_.load(); ++sIter) {
                    std::fill(gradV.begin(), gradV.end(), 0.0f);
                    for (std::size_t bi = 0; bi < kBatch; ++bi) {
                        std::size_t idx = (bi % 2 == 0) ? B.valueReplay.pickRecent(vrng) : globalDist(vrng);
                        if (idx % 10 == 0) idx = (idx + 1) % B.valueReplay.count;
                        const float* x = &B.valueReplay.x[idx * kValueExInputs];
                        const std::uint16_t* cs = &B.valueReplay.cards[idx * kValueMaxActive];
                        const float* w1 = params.data();
                        const float* b1 = w1 + static_cast<std::size_t>(hidden) * kValueExInputs;
                        const float* w2 = b1 + hidden;
                        const float* sparse = w2 + hidden + 1;

                        float h[512];
                        double out = w2[hidden];
                        for (int j = 0; j < hidden; ++j) {
                            double s = b1[j];
                            const float* row = w1 + static_cast<std::size_t>(j) * kValueExInputs;
                            for (int k = 0; k < kValueExInputs; ++k) s += static_cast<double>(row[k]) * x[k];
                            h[j] = static_cast<float>(std::tanh(s));
                            out += static_cast<double>(w2[j]) * h[j];
                        }
                        for (int k = 0; k < kValueMaxActive && cs[k] != 0xFFFF; ++k) out += sparse[cs[k]];
                        const double p = 1.0 / (1.0 + std::exp(-out));
                        const double dOut = p - B.valueReplay.y[idx];

                        float* gw1 = gradV.data();
                        float* gb1 = gw1 + static_cast<std::size_t>(hidden) * kValueExInputs;
                        float* gw2 = gb1 + hidden;
                        gw2[hidden] += static_cast<float>(dOut);
                        for (int j = 0; j < hidden; ++j) {
                            gw2[j] += static_cast<float>(dOut * h[j]);
                            const double dh = dOut * w2[j] * (1.0 - static_cast<double>(h[j]) * h[j]);
                            gb1[j] += static_cast<float>(dh);
                            float* grow = gw1 + static_cast<std::size_t>(j) * kValueExInputs;
                            for (int k = 0; k < kValueExInputs; ++k) grow[k] += static_cast<float>(dh * x[k]);
                        }
                        float* gs = gw2 + hidden + 1;
                        for (int k = 0; k < kValueMaxActive && cs[k] != 0xFFFF; ++k) gs[cs[k]] += static_cast<float>(dOut);
                    }
                    ++step;
                    const double bc1 = 1.0 - std::pow(0.9, static_cast<double>(step));
                    const double bc2 = 1.0 - std::pow(0.999, static_cast<double>(step));
                    for (std::size_t j = 0; j < valP; ++j) {
                        const double decay = j >= sparseBase ? kSparseDecay : 1e-6;
                        const double g = gradV[j] / static_cast<double>(kBatch) + decay * params[j];
                        mV[j] = static_cast<float>(0.9 * mV[j] + 0.1 * g);
                        vV[j] = static_cast<float>(0.999 * vV[j] + 0.001 * g * g);
                        params[j] -= static_cast<float>(kLrVal * (mV[j] / bc1) / (std::sqrt(vV[j] / bc2) + 1e-8));
                    }
                }
            };

            std::vector<std::thread> vPool;
            for (int t = 1; t < threads; ++t) vPool.emplace_back(valWork, t);
            valWork(0);
            for (auto& th : vPool) th.join();

            B.valStep += kLocalStepsPerThread;
            const double invT = 1.0 / static_cast<double>(threads);
            for (std::size_t j = 0; j < valP; ++j) {
                double sp = 0.0, sm = 0.0, sv = 0.0;
                for (int t = 0; t < threads; ++t) {
                    sp += workerP[static_cast<std::size_t>(t)][j];
                    sm += workerMV[static_cast<std::size_t>(t)][j];
                    sv += workerVV[static_cast<std::size_t>(t)][j];
                }
                B.valueNet.params[j] = static_cast<float>(sp * invT);
                B.mV[j] = static_cast<float>(sm * invT);
                B.vV[j] = static_cast<float>(sv * invT);
            }

            const double holdLoss = evalValueHoldout(B.valueReplay, B.valueNet);
            if (holdLoss <= B.bestHoldoutLoss) {
                B.bestHoldoutLoss = holdLoss;
                B.bestValueNet = B.valueNet;
                cur.valueLoss = holdLoss;
            } else {
                cur.valueLoss = B.bestHoldoutLoss;
                for (std::size_t j = 0; j < valP; ++j) {
                    B.valueNet.params[j] = 0.5f * B.valueNet.params[j] + 0.5f * B.bestValueNet.params[j];
                }
            }
        }

        cur.ramMb = (B.valueReplay.bytes() + B.policyReplay.bytes()) / (1024u * 1024u);

        if (stopRequested_.load()) {
            updateStats(cur);
            break;
        }

        // ---- 3) TRUE StrongBot Head-to-Head Gate (every 2 iterations)
        bool promoted = false;
        if (cur.iterations % 2 == 0) {
            cur.status = "Avaliando StrongBot candidato vs campeão...";
            updateStats(cur);
            const std::uint32_t evalSeed = 900000u + static_cast<std::uint32_t>(cur.iterations) * 401u;
            const double vsChamp = evaluateStrongPaired(decks, B.currentModel, B.bestValueNet, &B.championModel, &B.championValueNet,
                                                        kGateStrongPairs, threads, evalSeed, stopRequested_);
            cur.vsChampionRate = vsChamp;
            cur.totalGames += kGateStrongPairs * 2;
            sessionGames += kGateStrongPairs * 2;

            if (stopRequested_.load()) {
                updateStats(cur);
                break;
            }

            if (vsChamp >= 0.52) {
                cur.status = "Validando StrongBot contra base builtin...";
                updateStats(cur);
                const double vsAnchor = evaluateStrongPaired(decks, B.currentModel, B.bestValueNet, &B.anchorModel, &B.anchorValueNet,
                                                             kGateStrongPairs, threads, 555000u + static_cast<std::uint32_t>(cur.iterations) * 19u, stopRequested_);
                cur.totalGames += kGateStrongPairs * 2;
                sessionGames += kGateStrongPairs * 2;

                if (!stopRequested_.load() && vsAnchor >= 0.51) {
                    if (B.oppPool.size() >= kMaxOppPool) B.oppPool.pop_front();
                    B.oppPool.push_back(B.championModel);
                    B.championModel = B.currentModel;
                    B.championValueNet = B.bestValueNet;
                    ++cur.generation;
                    cur.vsPlainRate = evaluateStrongPaired(decks, B.championModel, B.championValueNet, nullptr, nullptr, kEvalPlainPairs, threads, 777000u, stopRequested_);

                    B.championModel.save(dataDir / kPolicyFile);
                    PolicyModel::setActive(B.championModel);
                    B.championValueNet.save(dataDir / kValueFile);
                    ValueNet::setActive(B.championValueNet);
                    saveStatsFile(dataDir / kStatsFile, cur);
                    cur.status = "Novo StrongBot campeão! (Geração #" + std::to_string(cur.generation) + ")";
                    promoted = true;
                }
            }

            if (!promoted && vsChamp < 0.47) {
                for (std::size_t j = 0; j < kPolicyDim; ++j) {
                    B.currentModel.weights[j] = 0.5f * B.currentModel.weights[j] + 0.5f * B.championModel.weights[j];
                }
            }
        }

        if (!promoted && cur.iterations % 3 == 0 && B.championValueNet.ready()) {
            saveStatsFile(dataDir / kStatsFile, cur);
        }
        updateStats(cur);
    }

    if (B.championValueNet.ready()) {
        B.championValueNet.save(dataDir / kValueFile);
        ValueNet::setActive(B.championValueNet);
    }
    saveStatsFile(dataDir / kStatsFile, cur);
    running_.store(false);
    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        stats_.running = false;
        if (stats_.status.rfind("Parando", 0) == 0 || stats_.status.rfind("Treinando", 0) == 0 ||
            stats_.status.rfind("Avaliando", 0) == 0 || stats_.status.rfind("Validando", 0) == 0) {
            stats_.status = "Treino pausado (pesos salvos)";
        }
    }
}

} // namespace cw
