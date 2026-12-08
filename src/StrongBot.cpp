#include "StrongBot.hpp"

#include "Decisions.hpp"
#include "LearnedPolicy.hpp"
#include "ValueNet.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <numeric>
#include <thread>

#include "Priority.hpp"

namespace cw {

namespace {

std::size_t us(int i) { return static_cast<std::size_t>(i); }

// Reshuffles what `self` cannot know: the opponents hands and decks (hand size kept) and its own deck order.
void determinize(Game& g, int self, std::mt19937& rng) {
    for (int s = 0; s < g.playerCount(); ++s) {
        if (s != self && g.teammates(s, self)) continue;
        Player& p = g.mutablePlayerForTests(s);
        if (s == self) {
            std::shuffle(p.deck.begin(), p.deck.end(), rng);
            continue;
        }
        std::vector<Card> pool = p.hand;
        pool.insert(pool.end(), p.deck.begin(), p.deck.end());
        std::shuffle(pool.begin(), pool.end(), rng);
        const std::size_t handSize = p.hand.size();
        p.hand.assign(pool.begin(), pool.begin() + static_cast<std::ptrdiff_t>(handSize));
        p.deck.assign(pool.begin() + static_cast<std::ptrdiff_t>(handSize), pool.end());
    }
}

// Plays the game on with the plain bot on every seat. 1 = the side of `self` wins, 0 = loses, in between = judged by life.
double rollout(Game g, int self, int untilTurn, double shaping = 0.0, double noiseMe = 0.0, double noiseOpp = 0.0, std::uint32_t noiseSeed = 1, const PolicyModel* policy = nullptr, double policyTemperature = 0.0) {
    std::mt19937 noiseRng(noiseSeed);
    int steps = 0, guardTurn = -1, guardSteps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < untilTurn && steps++ < 6000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        if (g.turnNumber() != guardTurn) { guardTurn = g.turnNumber(); guardSteps = 0; }
        const bool runaway = ++guardSteps > 150;   // a card that can be used again and again at no cost: the turn is simply ended
        const double level = (actor == self || g.teammates(actor, self)) ? noiseMe : noiseOpp;
        if (level > 0.0) botSetNoise(&noiseRng, level);
        bool learnedDone = false;
        if (!c && !runaway && policy && policy->ready() && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {   // the learned policy plays this decision
            const CommandList list = decisionList(g, actor);
            const int idx = policyTemperature > 0.0 ? policy->sample(g, actor, list, noiseRng, policyTemperature) : policy->choose(g, actor, list);
            learnedDone = idx >= 0 && applyCommand(g, list.items[us(idx)]).ok;
        }
        if (learnedDone) {
        } else if (c) {
            if (!botResolveChoice(g, actor)) break;
        } else if (runaway || !botTryPlay(g, actor)) {
            if (g.phase() == Phase::Main) {
                g.startFight();
            } else if (g.phase() == Phase::Fight) {
                bool fought = false;
                for (int l = 0; l < config::kLaneCount && !fought; ++l) {
                    const Lane& lane = g.player(actor).lanes[us(l)];
                    if (lane.creature && !lane.exhausted && g.previewFight(l).valid) { g.fightWith(l); fought = true; }
                }
                if (!fought) g.endTurn();
            } else {
                break;
            }
        }
        if (level > 0.0) botSetNoise(nullptr);
        g.takeLog();
        g.takeEvents();
    }
    double mine = g.player(self).hp, theirs = 0;
    int foes = 0;
    for (int s = 0; s < g.playerCount(); ++s) {
        if (s == self || g.teammates(s, self) || !g.alive(s)) continue;
        theirs += g.player(s).hp;
        ++foes;
    }
    if (foes) theirs /= foes;
    const double margin = 0.5 + std::clamp((mine - theirs) / 50.0, -0.5, 0.5);   // 0..1, life totals at the end of the game
    if (g.winner()) return (1.0 - shaping) * (g.won(self) ? 1.0 : 0.0) + shaping * margin;
    if (g.isDraw()) return 0.5;
    return (1.0 - shaping) * (0.5 + std::clamp((mine - theirs) / 60.0, -0.4, 0.4)) + shaping * margin;
}

// Plays on with the learned policy on every seat until `turnChanges` turns have passed, then lets the position judge say how good the game looks for `self`.
double rolloutValue(Game g, int self, int turnChanges, const PolicyModel& policy, const ValueNet& net, double temperature, std::uint32_t seed) {
    std::mt19937 rng(seed);
    int changes = 0, steps = 0, guardTurn = -1, guardSteps = 0;
    int lastActive = g.activePlayer();
    while (!g.winner() && !g.isDraw() && steps++ < 4000) {
        const PendingChoice* c = g.pendingChoice();
        if (!c && g.activePlayer() != lastActive) {
            lastActive = g.activePlayer();
            if (++changes >= turnChanges) break;
        }
        const int actor = c ? c->player : g.activePlayer();
        if (g.turnNumber() != guardTurn) { guardTurn = g.turnNumber(); guardSteps = 0; }
        const bool runaway = ++guardSteps > 150;
        bool done = false;
        if (!c && !runaway && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const CommandList list = decisionList(g, actor);
            const int idx = temperature > 0.0 ? policy.sample(g, actor, list, rng, temperature) : policy.choose(g, actor, list);
            done = idx >= 0 && applyCommand(g, list.items[us(idx)]).ok;
        }
        if (!done) {
            if (c) {
                if (!botResolveChoice(g, actor)) break;
            } else if (runaway || !botTryPlay(g, actor)) {
                if (g.phase() == Phase::Main) g.startFight();
                else if (g.phase() == Phase::Fight) {
                    bool fought = false;
                    for (int l = 0; l < config::kLaneCount && !fought; ++l) {
                        const Lane& lane = g.player(actor).lanes[us(l)];
                        if (lane.creature && !lane.exhausted && g.previewFight(l).valid) { g.fightWith(l); fought = true; }
                    }
                    if (!fought) g.endTurn();
                } else break;
            }
        }
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) return g.won(self) ? 1.0 : 0.0;
    if (g.isDraw()) return 0.5;
    return net.value(g, self);
}

// ------------------------------------------------------------------ the first version (kept to measure progress)

std::optional<Command> chooseLegacy(const Game& game, int self, std::mt19937& rng, const StrongConfig& cfg) {
    std::optional<Command> first;
    const CommandExec record = [&first](const Command& c) {
        if (!first) first = c;
        return ActionResult{true, "ok"};
    };
    if (const PendingChoice* c = game.pendingChoice()) {
        if (c->player != self) return std::nullopt;
        botResolveChoice(game, self, record);
        return first;
    }
    if (game.activePlayer() != self) return std::nullopt;
    CommandList candidates;
    if (game.phase() == Phase::Fight) {
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& l = game.player(self).lanes[us(lane)];
            if (l.creature && !l.exhausted && game.previewFight(lane).valid) candidates.add(Command::fight(lane));
        }
        if (candidates.items.empty()) return Command::endTurn();
        if (candidates.items.size() == 1) return candidates.items.front();
    } else if (game.phase() == Phase::Main) {
        Game probe = game;
        const CommandExec apply = [&](const Command& c) {
            if (!first) first = c;
            return applyCommand(probe, c);
        };
        if (botTryPlay(probe, self, apply) && first) candidates.add(*first);
        for (int i = 0; i < 24 && candidates.items.size() < 8; ++i) {
            Game variant = game;
            first.reset();
            const CommandExec applyVariant = [&](const Command& c) {
                if (!first) first = c;
                return applyCommand(variant, c);
            };
            botSetNoise(&rng);
            const bool did = botTryPlay(variant, self, applyVariant);
            botSetNoise(nullptr);
            if (did && first) candidates.add(*first);
        }
        candidates.add(Command::startFight());
        if (candidates.items.size() == 1) return candidates.items.front();
    } else {
        return std::nullopt;
    }
    const int untilTurn = game.turnNumber() + 16;
    double bestScore = -1.0;
    std::size_t best = 0;
    for (std::size_t i = 0; i < candidates.items.size(); ++i) {
        double total = 0;
        int runs = 0;
        for (int r = 0; r < cfg.legacyRollouts; ++r) {
            Game g = game;
            g.takeLog();
            g.takeEvents();
            if (!applyCommand(g, candidates.items[i]).ok) break;
            determinize(g, self, rng);
            total += rollout(std::move(g), self, untilTurn);
            ++runs;
        }
        if (!runs) continue;
        const double score = total / runs;
        if (score > bestScore + 1e-9) { bestScore = score; best = i; }
    }
    return candidates.items[best];
}

// ------------------------------------------------------------------ shared by the searches

// Gets a copy of the game ready for one simulated game: its own random stream and the cards nobody has seen reshuffled
// (unless `peek`: the real hands and deck orders are used).
void prepareSimulation(Game& g, int self, std::mt19937& local, const StrongConfig& cfg) {
    g.takeLog();
    g.takeEvents();
    if (cfg.reseed) g.reseedForSimulation(static_cast<std::uint32_t>(local()));
    if (!cfg.peek) determinize(g, self, local);
}

// ------------------------------------------------------------------ AlphaZero PUCT search tree over the actions of one turn (engine 3)

struct TreeNode;
struct TreeEdge {
    Command cmd;
    int visits = 0;
    double total = 0;
    double prior = 0;
    bool dead = false;
    std::unique_ptr<TreeNode> child;
};
struct TreeNode {
    bool expanded = false;
    int visits = 0;
    double total = 0;
    std::vector<TreeEdge> edges;
};

void assignPriors(const Game& g, int self, const StrongConfig& cfg, const std::vector<Command>& cmds, bool firstIsPlain, std::vector<TreeEdge>& edges) {
    edges.clear();
    edges.reserve(cmds.size());
    for (const Command& c : cmds) {
        TreeEdge e;
        e.cmd = c;
        edges.push_back(std::move(e));
    }
    if (edges.empty()) return;
    if (cfg.policy && cfg.policy->ready()) {
        std::vector<double> scores;
        cfg.policy->scoreCommands(g, self, cmds, firstIsPlain, scores);
        double mx = -1e300;
        for (double s : scores) mx = std::max(mx, s);
        double z = 0.0;
        for (std::size_t i = 0; i < edges.size(); ++i) {
            edges[i].prior = std::exp(scores[i] - mx);
            z += edges[i].prior;
        }
        if (z > 0.0) for (TreeEdge& e : edges) e.prior /= z;
        else for (TreeEdge& e : edges) e.prior = 1.0 / static_cast<double>(edges.size());
    } else {
        const double u = 1.0 / static_cast<double>(edges.size());
        for (TreeEdge& e : edges) e.prior = u;
    }
}

// One thread: its own PUCT tree, built from simulated games of the position, until the shared budget (games or milliseconds) is spent.
void growTree(const Game& rootGame, int self, const StrongConfig& cfg, const std::vector<Command>& rootActions, bool rootHasPlain,
              std::uint32_t seed, int untilTurn, std::atomic<long>& used,
              std::chrono::steady_clock::time_point deadline, TreeNode& root) {
    botSetDrawLeftover(true);   // the spare Actions of every player in the games are spent drawing
    std::mt19937 rng(seed);
    root.expanded = true;
    assignPriors(rootGame, self, cfg, rootActions, rootHasPlain, root.edges);
    const bool usePuct = cfg.policy && cfg.policy->ready();
    std::vector<std::uint64_t> simSeen;
    simSeen.reserve(16);

    for (;;) {
        if (cfg.cancel && cfg.cancel->load()) break;
        if (used.fetch_add(1) >= cfg.maxRollouts) break;
        if ((used.load() & 15) == 0 && std::chrono::steady_clock::now() > deadline) break;
        try {
            Game g = rootGame;
            prepareSimulation(g, self, rng, cfg);
            simSeen.clear();
            simSeen.push_back(stateHash(g));
            std::vector<TreeNode*> nodes;
            std::vector<TreeEdge*> path;
            TreeNode* node = &root;
            while (isDecisionOf(g, self) && path.size() < 14) {
                if (!node->expanded) {
                    const CommandList list = decisionList(g, self);
                    assignPriors(g, self, cfg, list.items, list.hasPlain, node->edges);
                    node->expanded = true;
                }
                TreeEdge* pick = nullptr;
                if (usePuct) {
                    const double parentQ = node->visits > 0 ? (node->total / static_cast<double>(node->visits)) : 0.5;
                    const double fpu = parentQ - (node == &root ? 0.04 : 0.09);
                    const double sqrtN = std::sqrt(static_cast<double>(node->visits) + 1.0);
                    double bestScore = -1e18;
                    for (TreeEdge& e : node->edges) {
                        if (e.dead) continue;
                        const double q = e.visits > 0 ? (e.total / static_cast<double>(e.visits)) : fpu;
                        const double score = q + cfg.uct * e.prior * sqrtN / (1.0 + static_cast<double>(e.visits));
                        if (score > bestScore) { bestScore = score; pick = &e; }
                    }
                } else {
                    for (TreeEdge& e : node->edges)
                        if (!e.dead && e.visits == 0) { pick = &e; break; }
                    if (!pick) {
                        double bestUcb = -1e18;
                        const double lg = std::log(static_cast<double>(node->visits) + 2.0);
                        for (TreeEdge& e : node->edges) {
                            if (e.dead) continue;
                            const double ucb = e.total / e.visits + cfg.uct * std::sqrt(lg / e.visits);
                            if (ucb > bestUcb) { bestUcb = ucb; pick = &e; }
                        }
                    }
                }
                if (!pick) break;
                if (!applyCommand(g, pick->cmd).ok) { pick->dead = true; continue; }
                const std::uint64_t h = stateHash(g);
                if (node != &root && std::find(simSeen.begin(), simSeen.end(), h) != simSeen.end()) {
                    pick->dead = true;
                    break;
                }
                simSeen.push_back(h);
                nodes.push_back(node);
                path.push_back(pick);
                const bool fresh = pick->visits == 0;
                if (!pick->child) pick->child = std::make_unique<TreeNode>();
                node = pick->child.get();
                if (fresh) break;   // a new action: evaluate leaf with ValueNet rolloutValue (or plain rollout)
            }
            double r = 0.5;
            if (g.winner()) r = g.won(self) ? 1.0 : 0.0;
            else if (g.isDraw()) r = 0.5;
            else if (cfg.value && cfg.value->ready() && cfg.policy && cfg.policy->ready()) {
                r = rolloutValue(std::move(g), self, cfg.valueTurns, *cfg.policy, *cfg.value,
                                 cfg.policyTemperature > 0.0 ? cfg.policyTemperature : 0.6, static_cast<std::uint32_t>(rng()));
            } else {
                r = rollout(std::move(g), self, untilTurn, cfg.shaping, cfg.noiseMe, cfg.noiseOpp,
                            static_cast<std::uint32_t>(rng()), cfg.policy, cfg.policyTemperature);
            }
            for (std::size_t i = 0; i < path.size(); ++i) {
                ++nodes[i]->visits;
                nodes[i]->total += r;
                ++path[i]->visits;
                path[i]->total += r;
            }
        } catch (...) {
        }
    }
    botSetDrawLeftover(false);
}

std::optional<Command> chooseTree(const Game& game, int self, std::mt19937& rng, const StrongConfig& cfg, const std::vector<Command>& cands,
                                  bool rootHasPlain, StrongReport* report, std::chrono::steady_clock::time_point started) {
    int threads = cfg.threads;
#ifdef __ANDROID__
    if (threads <= 0) threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 4);
    threads = std::min(threads, 4);
#else
    if (threads <= 0) threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    threads = std::min(threads, 16);
#endif
    const int untilTurn = game.turnNumber() + cfg.turnsAhead;
    const auto deadline = started + std::chrono::milliseconds(cfg.timeMs);
    std::atomic<long> used{0};
    std::vector<TreeNode> roots(us(threads));
    std::vector<std::thread> pool;
    const std::uint32_t baseSeed = static_cast<std::uint32_t>(rng());
    if (threads == 1) {
        growTree(game, self, cfg, cands, rootHasPlain, baseSeed + 7919u, untilTurn, used, deadline, roots[0]);
    } else {
        for (int t = 0; t < threads; ++t)
            pool.emplace_back([&, t] { lowerThreadPriority(); growTree(game, self, cfg, cands, rootHasPlain, baseSeed + 7919u * static_cast<std::uint32_t>(t + 1), untilTurn, used, deadline, roots[us(t)]); });
        for (auto& th : pool) th.join();
    }
    // add up the votes of the trees: the action the trees visited most (robust child selection)
    std::vector<long> visits(cands.size(), 0);
    std::vector<double> total(cands.size(), 0.0);
    long totalVisits = 0;
    for (const TreeNode& r : roots)
        for (std::size_t i = 0; i < r.edges.size() && i < cands.size(); ++i) {
            visits[i] += r.edges[i].visits;
            total[i] += r.edges[i].total;
            totalVisits += r.edges[i].visits;
        }
    std::size_t best = 0;
    for (std::size_t i = 1; i < cands.size(); ++i)
        if (visits[i] > visits[best] || (visits[i] == visits[best] && visits[i] > 0 && total[i] / static_cast<double>(visits[i]) > total[best] / static_cast<double>(visits[best]) + 1e-12)) best = i;
    if (report) {
        const long games = std::min(used.load(), cfg.maxRollouts);
        *report = StrongReport{static_cast<int>(cands.size()), games, visits[best] ? total[best] / static_cast<double>(visits[best]) : 0.0,
                               static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count())};
    }
    if (cfg.candidateScores) {
        cfg.candidateScores->clear();
        cfg.candidateScores->reserve(cands.size());
        for (std::size_t i = 0; i < cands.size(); ++i) {
            if (visits[i] > 0) cfg.candidateScores->emplace_back(cands[i], total[i] / static_cast<double>(visits[i]));
        }
    }
    if (cfg.mctsVisitProbs) {
        cfg.mctsVisitProbs->clear();
        cfg.mctsVisitProbs->reserve(cands.size());
        const double denom = totalVisits > 0 ? static_cast<double>(totalVisits) : 1.0;
        for (std::size_t i = 0; i < cands.size(); ++i) {
            cfg.mctsVisitProbs->emplace_back(cands[i], static_cast<double>(visits[i]) / denom);
        }
    }
    return cands[best];
}

// Deterministic 1-turn lethal solver: checks if Fight ordering or a single non-Draw action + Fight wins
// across two distinct reseeded determinizations (100% safe against random draws or coin flips).
bool canFinishByFight(const Game& g, int self, std::optional<Command>* firstFight = nullptr, int depth = 0) {
    if (g.won(self)) return true;
    if (depth >= 8 || g.winner() || g.isDraw() || g.pendingChoice() || g.activePlayer() != self || g.phase() != Phase::Fight) return false;
    for (int l = 0; l < config::kLaneCount; ++l) {
        const Lane& lane = g.player(self).lanes[us(l)];
        if (!lane.creature || lane.exhausted || !g.previewFight(l).valid) continue;
        Game next = g;
        next.takeLog();
        next.takeEvents();
        if (!applyCommand(next, Command::fight(l)).ok) continue;
        if (next.won(self) || (!next.winner() && canFinishByFight(next, self, nullptr, depth + 1))) {
            if (firstFight) *firstFight = Command::fight(l);
            return true;
        }
    }
    return false;
}

bool verifiesLethalWithSeed(Game g, int self, const Command& firstCmd, std::uint32_t seed) {
    g.takeLog();
    g.takeEvents();
    g.reseedForSimulation(seed);
    std::mt19937 rng(seed);
    determinize(g, self, rng);
    if (!applyCommand(g, firstCmd).ok) return false;
    if (g.won(self)) return true;
    if (g.winner() || g.pendingChoice() || g.activePlayer() != self) return false;
    if (g.phase() == Phase::Main) {
        if (!applyCommand(g, Command::startFight()).ok) return false;
        if (g.won(self)) return true;
    }
    return g.phase() == Phase::Fight && canFinishByFight(g, self);
}

std::optional<Command> findDeterministicLethal(const Game& game, int self, const std::vector<Command>& cands, const std::vector<Game>& after) {
    if (game.playerCount() != 2 || game.pendingChoice() || game.activePlayer() != self) return std::nullopt;
    if (game.phase() == Phase::Fight) {
        std::optional<Command> first;
        if (canFinishByFight(game, self, &first) && first &&
            verifiesLethalWithSeed(game, self, *first, 101u) &&
            verifiesLethalWithSeed(game, self, *first, 202u)) {
            return first;
        }
        return std::nullopt;
    }
    if (game.phase() != Phase::Main) return std::nullopt;
    for (std::size_t i = 0; i < cands.size(); ++i) {
        if (cands[i].kind == Command::Kind::Draw) continue;
        const Game& g = after[i];
        bool ok = g.won(self);
        if (!ok && !g.winner() && !g.pendingChoice() && g.activePlayer() == self) {
            if (g.phase() == Phase::Fight) {
                ok = canFinishByFight(g, self);
            } else if (g.phase() == Phase::Main) {
                Game gf = g;
                gf.takeLog();
                gf.takeEvents();
                if (applyCommand(gf, Command::startFight()).ok) {
                    ok = gf.won(self) || canFinishByFight(gf, self);
                }
            }
        }
        if (ok && verifiesLethalWithSeed(game, self, cands[i], 101u) && verifiesLethalWithSeed(game, self, cands[i], 202u)) {
            return cands[i];
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<Command> strongBotChoose(const Game& game, int self, std::mt19937& rng, const StrongConfig& cfg) {
    if (game.winner() || game.isDraw()) return std::nullopt;
    if (cfg.legacy) return chooseLegacy(game, self, rng, cfg);

    const auto started = std::chrono::steady_clock::now();
    auto elapsedMs = [&] { return static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count()); };

    const CommandList list = decisionList(game, self);
    if (list.items.empty()) return std::nullopt;
    if (list.items.size() == 1 && list.items.front().kind == Command::Kind::EndTurn) return list.items.front();

    // each action applied to a copy of the game; the ones the rules refuse are dropped, and so are the ones that leave the game exactly as it is or that bring back a
    // position already seen this turn (they would only make the bot go round in circles)
    const std::uint64_t nowHash = stateHash(game);
    if (cfg.memory) {
        if (cfg.memory->turn != game.turnNumber()) {
            cfg.memory->turn = game.turnNumber();
            cfg.memory->seen.clear();
        }
        cfg.memory->seen.push_back(nowHash);
    }
    std::vector<Command> cands;
    std::vector<Game> after;
    for (int pass = 0; pass < 2 && cands.empty(); ++pass) {   // the second pass (only if the first left nothing) does without the circle filter: the bot must always be able to move on
        for (const Command& c : list.items) {
            Game g = game;
            g.takeLog();
            g.takeEvents();
            if (!applyCommand(g, c).ok) continue;
            if (pass == 0) {
                const std::uint64_t h = stateHash(g);
                if (h == nowHash) continue;
                if (cfg.memory && std::find(cfg.memory->seen.begin(), cfg.memory->seen.end(), h) != cfg.memory->seen.end()) continue;
            }
            cands.push_back(c);
            after.push_back(std::move(g));
        }
    }
    if (cands.empty()) return std::nullopt;
    if (static_cast<int>(cands.size()) > cfg.maxCandidates) {   // keep the plain choice and the rest of the list head, sample the tail
        // The head is 8 moves, or fewer when maxCandidates is smaller (the size_t subtraction used to wrap around and throw).
        const std::size_t keep = static_cast<std::size_t>(std::max(cfg.maxCandidates, 1));
        const std::size_t head = std::min<std::size_t>(8, keep);
        std::vector<std::size_t> idx(cands.size() - head);
        std::iota(idx.begin(), idx.end(), head);
        std::shuffle(idx.begin(), idx.end(), rng);
        idx.resize(keep - head);
        std::sort(idx.begin(), idx.end());
        std::vector<Command> c2;
        std::vector<Game> a2;
        for (std::size_t i = 0; i < head; ++i) { c2.push_back(cands[i]); a2.push_back(std::move(after[i])); }
        for (const std::size_t i : idx) { c2.push_back(cands[i]); a2.push_back(std::move(after[i])); }
        cands = std::move(c2);
        after = std::move(a2);
    }
    if (cands.size() == 1) {
        if (cfg.report) *cfg.report = StrongReport{1, 0, 0.0, elapsedMs()};
        return cands.front();
    }
    if (!cfg.legacy) {
        if (const auto lethal = findDeterministicLethal(game, self, cands, after)) {
            if (cfg.report) *cfg.report = StrongReport{static_cast<int>(cands.size()), 0, 1.0, elapsedMs()};
            if (cfg.candidateScores) {
                cfg.candidateScores->clear();
                cfg.candidateScores->emplace_back(*lethal, 1.0);
            }
            return lethal;
        }
    }
    if (cfg.engine >= 3) {
        after.clear();
        const bool rootHasPlain = list.hasPlain && !list.items.empty() && sameCommand(cands.front(), list.items.front());
        return chooseTree(game, self, rng, cfg, cands, rootHasPlain, cfg.report, started);
    }

    const int untilTurn = game.turnNumber() + cfg.turnsAhead;
    int threads = cfg.threads;
#ifdef __ANDROID__
    if (threads <= 0) threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 4);
    threads = std::min(threads, 4);
#else
    if (threads <= 0) threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    threads = std::min(threads, 16);
#endif
    const std::uint32_t baseSeed = static_cast<std::uint32_t>(rng());

    std::vector<double> sum(cands.size(), 0.0);
    std::vector<int> candSamples(cands.size(), 0);
    std::vector<int> alive(cands.size());
    std::iota(alive.begin(), alive.end(), 0);
    int samples = 0;
    long rollouts = 0;
    int batch = std::max(1, cfg.firstRound);
    while (true) {
        struct Job { int cand, sample; };
        std::vector<Job> jobs;
        for (const int c : alive)
            for (int s = samples; s < samples + batch; ++s) jobs.push_back({c, s});
        std::vector<double> result(jobs.size(), 0.5);
        std::atomic<std::size_t> next{0};
        const long roundStart = elapsedMs();
        auto work = [&] {
            // the spare Actions of every player in the games are spent drawing, like a careful person would
            botSetDrawLeftover(true);
            for (;;) {
                if (cfg.cancel && cfg.cancel->load()) break;
                const std::size_t j = next.fetch_add(1);
                if (j >= jobs.size()) break;
                try {
                    Game g = after[us(jobs[j].cand)];
                    std::mt19937 local(baseSeed * 2654435761u + static_cast<std::uint32_t>(jobs[j].sample) * 40503u + 17u);   // same shuffles for every action
                    prepareSimulation(g, self, local, cfg);
                    if (cfg.value && cfg.value->ready() && cfg.policy && cfg.policy->ready()) {
                        std::optional<Game> plainWorld;
                        if (cfg.blend > 0.0) plainWorld = g;   // the same shuffled world for both estimates
                        double score = rolloutValue(std::move(g), self, cfg.valueTurns, *cfg.policy, *cfg.value, cfg.policyTemperature > 0.0 ? cfg.policyTemperature : 1.0, static_cast<std::uint32_t>(local()));
                        if (plainWorld) {
                            const double plain = rollout(std::move(*plainWorld), self, untilTurn, cfg.shaping, cfg.noiseMe, cfg.noiseOpp, static_cast<std::uint32_t>(local()));
                            score = (1.0 - cfg.blend) * score + cfg.blend * plain;
                        }
                        result[j] = score;
                    } else
                        result[j] = rollout(std::move(g), self, untilTurn, cfg.shaping, cfg.noiseMe, cfg.noiseOpp, static_cast<std::uint32_t>(local()), cfg.policy, cfg.policyTemperature);
                } catch (...) {
                    result[j] = 0.5;
                }
            }
            botSetDrawLeftover(false);
        };
        std::vector<std::thread> pool;
        for (int t = 1; t < threads; ++t) pool.emplace_back([&work] { lowerThreadPriority(); work(); });
        work();
        for (auto& th : pool) th.join();
        for (std::size_t j = 0; j < jobs.size(); ++j) {
            sum[us(jobs[j].cand)] += result[j];
            ++candSamples[us(jobs[j].cand)];
        }
        rollouts += static_cast<long>(jobs.size());
        samples += batch;

        if ((cfg.cancel && cfg.cancel->load()) || alive.size() == 1 || rollouts >= cfg.maxRollouts) break;
        // drop the worse half (never fewer than 2 actions until the end), by average result
        std::stable_sort(alive.begin(), alive.end(), [&](int a, int b) { return sum[us(a)] > sum[us(b)]; });
        const std::size_t keep = std::max<std::size_t>(alive.size() <= 3 ? alive.size() : 3, (alive.size() + 1) / 2);
        if (alive.size() > 2) alive.resize(std::min(alive.size(), keep));
        batch = std::max(batch, samples);   // the survivors get as many new games as they have had so far
        // would the next round fit in the time left? (its cost is estimated from the one that just ran)
        const long roundMs = std::max<long>(1, elapsedMs() - roundStart);
        const double perJob = static_cast<double>(roundMs) / static_cast<double>(jobs.size());
        const double nextMs = perJob * static_cast<double>(alive.size()) * batch;
        if (elapsedMs() + nextMs > cfg.timeMs * 1.15) {
            const long left = cfg.timeMs - elapsedMs();
            const int fit = left > 0 ? static_cast<int>(static_cast<double>(left) / (perJob * static_cast<double>(alive.size()))) : 0;
            if (fit < 2) break;
            batch = fit;
        }
    }
    std::size_t best = static_cast<std::size_t>(alive.front());
    for (const int c : alive)
        if (sum[us(c)] > sum[best] + 1e-9 || (std::fabs(sum[us(c)] - sum[best]) <= 1e-9 && us(c) < best)) best = us(c);   // the survivors all had the same games; ties go to the earlier action (the plain bot choice)
    if (cfg.report) *cfg.report = StrongReport{static_cast<int>(cands.size()), rollouts, sum[best] / std::max(1, samples), elapsedMs()};
    if (cfg.candidateScores) {
        cfg.candidateScores->clear();
        cfg.candidateScores->reserve(cands.size());
        for (std::size_t c = 0; c < cands.size(); ++c) {
            if (candSamples[c] > 0) cfg.candidateScores->emplace_back(cands[c], sum[c] / static_cast<double>(candSamples[c]));
        }
    }
    return cands[best];
}

bool strongBotStep(const Game& game, int self, const CommandExec& exec, std::mt19937& rng, const StrongConfig& cfg) {
    const auto c = strongBotChoose(game, self, rng, cfg);
    return c && exec(*c).ok;
}

} // namespace cw
