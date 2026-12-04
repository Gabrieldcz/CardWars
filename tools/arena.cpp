// Head-to-head matches between two bots, many games at the same time (one game per thread), to measure how much stronger one is.
//   arena <data dir> <games> <specA> <specB> [threads, default all] [first seed] [mirror|cross]
// A spec is  plain  |  v1  |  v2:r=1000  |  v3:r=1000,peek=1  ...  with options  r=<games played per decision>  shape=  uct=  peek=  reseed=  tries=  engine=
// Every game gives each bot its own seat; the same deck is played on both sides (mirror, default) so only the skill differs, or two different decks (cross).
// Reports the win rate of A with a 95% interval, the Elo difference, and the average thinking time per decision of each bot.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include "Ability.hpp"
#include "Bot.hpp"
#include "BotLevels.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "Decisions.hpp"
#include "LearnedPolicy.hpp"
#include "StrongBot.hpp"
#include "ValueNet.hpp"

using namespace cw;

namespace {

struct Agent {
    std::string name = "plain";
    bool strong = false;
    bool learned = false;   // plays by the learned policy alone (no search)
    bool level = false;     // plays exactly as the difficulty level of the game does (spec "level:lv=1": 0 Easy, 1 Medium, 2 Hard)
    int levelNumber = 0;
    const PolicyModel* model = nullptr;
    double epsilon = 0.0;
    StrongConfig cfg;
};

const PolicyModel* loadModel(const std::string& path) {
    static std::map<std::string, std::unique_ptr<PolicyModel>> cache;
    auto it = cache.find(path);
    if (it != cache.end()) return it->second.get();
    auto m = std::make_unique<PolicyModel>();
    if (path == "builtin") *m = PolicyModel::builtin();
    else if (!m->load(path)) { std::cerr << "cannot load policy " << path << '\n'; std::exit(2); }
    return (cache[path] = std::move(m)).get();
}

Agent parseAgent(const std::string& spec) {
    Agent a;
    const auto colon = spec.find(':');
    a.name = spec.substr(0, colon);
    if (a.name == "plain") return a;
    a.level = a.name == "level";
    a.strong = a.name != "learned" && !a.level;
    a.learned = a.name == "learned";
    a.cfg.threads = 1;
    a.cfg.timeMs = 1000000000;   // limited by the number of games, not by the clock
    a.cfg.maxRollouts = 1000;
    if (a.name == "pilot") {   // the settings of the autopilot as shipped (but counted in simulated games, not seconds, and on one thread)
        a.cfg = pilotConfig();
        a.cfg.threads = 1;
        a.cfg.timeMs = 1000000000;
    }
    if (a.name == "hard") {
        a.cfg = botLevelConfig(BotLevel::Hard);
        a.cfg.threads = 1;
        a.cfg.timeMs = 1000000000;
    }
    if (a.name == "v1") a.cfg.legacy = true;
    if (a.name == "v2") a.cfg.engine = 2;
    if (a.name == "v3") a.cfg.engine = 3;
    if (colon == std::string::npos) return a;
    std::stringstream ss(spec.substr(colon + 1));
    std::string item;
    while (std::getline(ss, item, ',')) {
        const auto eq = item.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = item.substr(0, eq);
        const std::string sv = item.substr(eq + 1);
        const double v = std::atof(sv.c_str());
        if (key == "policy") { a.model = loadModel(sv); a.cfg.policy = a.model; }
        else if (key == "value") {
            static std::map<std::string, std::unique_ptr<ValueNet>> nets;
            auto it = nets.find(sv);
            if (it == nets.end()) {
                auto n = std::make_unique<ValueNet>();
                if (sv == "builtin") *n = ValueNet::builtin();
                else if (!n->load(sv)) { std::cerr << "cannot load value net " << sv << '\n'; std::exit(2); }
                it = nets.emplace(sv, std::move(n)).first;
            }
            a.cfg.value = it->second.get();
        }
        else if (key == "vturns") a.cfg.valueTurns = static_cast<int>(v);
        else if (key == "blend") a.cfg.blend = v;
        else if (key == "lv") a.levelNumber = static_cast<int>(v);
        else if (key == "novalue") { if (v != 0) a.cfg.value = nullptr; }
        else if (key == "nopolicy") { if (v != 0) { a.cfg.policy = nullptr; a.cfg.value = nullptr; } }
        else if (key == "eps") a.epsilon = v;
        else if (key == "temp") a.cfg.policyTemperature = v;
        else if (key == "r") a.cfg.maxRollouts = static_cast<long>(v);
        else if (key == "shape") a.cfg.shaping = v;
        else if (key == "uct") a.cfg.uct = v;
        else if (key == "peek") a.cfg.peek = v != 0;
        else if (key == "reseed") a.cfg.reseed = v != 0;
        else if (key == "engine") a.cfg.engine = static_cast<int>(v);
        else if (key == "fr") a.cfg.firstRound = static_cast<int>(v);
        else if (key == "maxc") a.cfg.maxCandidates = static_cast<int>(v);
        else if (key == "noiseme") a.cfg.noiseMe = v;
        else if (key == "noiseopp") a.cfg.noiseOpp = v;
        else if (key == "turns") a.cfg.turnsAhead = static_cast<int>(v);
        else if (key == "threads") a.cfg.threads = static_cast<int>(v);
        else if (key == "ms") a.cfg.timeMs = static_cast<int>(v);
        else if (key == "legacyr") a.cfg.legacyRollouts = static_cast<int>(v);
    }
    return a;
}

// ARENA_DIAG=1: how often the strong bot chooses something else than the plain bot would, by kind of action
std::mutex g_diagMutex;
std::map<std::string, std::pair<long, long>> g_diag;   // "phase kind -> chosen kind" -> {count, same as plain}
const char* kindName(Command::Kind k) {
    switch (k) {
        case Command::Kind::Play: return "play";
        case Command::Kind::Activate: return "activate";
        case Command::Kind::Hero: return "hero";
        case Command::Kind::Draw: return "draw";
        case Command::Kind::Thaw: return "thaw";
        case Command::Kind::Discard: return "discard";
        case Command::Kind::Decline: return "decline";
        case Command::Kind::ChooseLandscape: return "landscape";
        case Command::Kind::StartFight: return "startFight";
        case Command::Kind::Fight: return "fight";
        case Command::Kind::EndTurn: return "endTurn";
        case Command::Kind::Reveal: return "reveal";
        case Command::Kind::PlayRevealed: return "playRevealed";
        case Command::Kind::Pick: return "pick";
        default: return "other";
    }
}
bool sameCmd(const Command& a, const Command& b) { return a.kind == b.kind && a.a == b.a && a.b == b.b && a.flag == b.flag && a.list == b.list && a.targets == b.targets; }

struct Stats {
    std::mutex m;
    double aWins = 0;   // draws count half
    int games = 0, aOnly = 0, bOnly = 0, draws = 0;
    double usA = 0, usB = 0;
    long decA = 0, decB = 0;
};

// 1 = A wins
double playGame(const BuiltDeck& deckForA, const BuiltDeck& deckForB, bool aFirstSeat, std::uint32_t seed, const Agent& a, const Agent& b, double& usA, double& usB, long& decA, long& decB) {
    const BuiltDeck& d0 = aFirstSeat ? deckForA : deckForB;
    const BuiltDeck& d1 = aFirstSeat ? deckForB : deckForA;
    const int aSeat = aFirstSeat ? 0 : 1;
    PlayerSetup s0{"A", d0.cards, d0.landscapes, d0.hero};
    PlayerSetup s1{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(s0), std::move(s1), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();
    std::mt19937 rng(seed * 7919u + 13u);
    StrongMemory memory[2];
    int steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 200 && steps++ < 20000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        const bool isA = actor == aSeat;
        const Agent& who = isA ? a : b;
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        bool done = false;
        if (who.learned && !g.pendingChoice() && (g.phase() == Phase::Main || g.phase() == Phase::Fight)) {
            const auto t0 = std::chrono::steady_clock::now();
            const CommandList list = decisionList(g, actor);
            const int idx = !who.model ? -1 : who.cfg.policyTemperature > 0.0 ? who.model->sample(g, actor, list, rng, who.cfg.policyTemperature) : who.model->choose(g, actor, list, &rng, who.epsilon);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            if (idx >= 0) {
                (isA ? usA : usB) += us;
                ++(isA ? decA : decB);
                done = exec(list.items[static_cast<std::size_t>(idx)]).ok;
            }
        }
        if (!done && who.level) {
            const auto t0 = std::chrono::steady_clock::now();
            const auto cmd = botLevelChoose(g, actor, botLevelFromInt(who.levelNumber), rng, &memory[isA ? 0 : 1]);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            if (cmd) {
                (isA ? usA : usB) += us;
                ++(isA ? decA : decB);
                done = exec(*cmd).ok;
            }
        }
        if (!done && who.strong) {
            const auto t0 = std::chrono::steady_clock::now();
            StrongConfig cfgNow = who.cfg;
            cfgNow.memory = &memory[isA ? 0 : 1];
            const auto cmd = strongBotChoose(g, actor, rng, cfgNow);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            if (cmd) {
                (isA ? usA : usB) += us;
                ++(isA ? decA : decB);
                if (std::getenv("ARENA_DIAG")) {
                    std::optional<Command> plainCmd;
                    Game copy = g;
                    botStepCommand(copy, actor, [&](const Command& c) { if (!plainCmd) plainCmd = c; return applyCommand(copy, c); });
                    const std::string key = std::string(g.pendingChoice() ? "choice" : g.phase() == Phase::Fight ? "fight" : "main") + " -> " + kindName(cmd->kind);
                    std::lock_guard<std::mutex> lock(g_diagMutex);
                    auto& e = g_diag[key];
                    ++e.first;
                    if (plainCmd && sameCmd(*plainCmd, *cmd)) ++e.second;
                }
                done = exec(*cmd).ok;
                if (std::getenv("ARENA_TRACE") && steps > 700 && steps % 25 == 0)
                    std::cerr << "seed " << seed << " step " << steps << " turn " << g.turnNumber() << " actor " << actor << " cmd " << kindName(cmd->kind) << " a=" << cmd->a << " b=" << cmd->b << " ok=" << done << " actions " << g.actionsLeft() << " phase " << static_cast<int>(g.phase()) << ' '
                              << (cmd->kind == Command::Kind::Activate && cmd->a >= 0 && cmd->a < 4
                                      ? (cmd->flag ? (g.player(actor).lanes[static_cast<std::size_t>(cmd->a)].building ? g.player(actor).lanes[static_cast<std::size_t>(cmd->a)].building->name : std::string("?"))
                                                   : (g.player(actor).lanes[static_cast<std::size_t>(cmd->a)].creature ? g.player(actor).lanes[static_cast<std::size_t>(cmd->a)].creature->name : std::string("?")))
                                      : std::string())
                              << '\n';
            }
        }
        if (!done && !botStepCommand(g, actor, exec)) break;
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) return *g.winner() == aSeat ? 1.0 : 0.0;
    return 0.5;
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 5) {
        std::cerr << "usage: arena <data dir> <games> <specA> <specB> [threads] [first seed] [mirror|cross]\n";
        return 2;
    }
    const int games = std::max(1, std::atoi(argv[2]));
    const Agent a = parseAgent(argv[3]), b = parseAgent(argv[4]);
    int threads = argc > 5 ? std::atoi(argv[5]) : 0;
    if (threads <= 0) threads = static_cast<int>(std::thread::hardware_concurrency());
    const std::uint32_t firstSeed = argc > 6 ? static_cast<std::uint32_t>(std::atoi(argv[6])) : 1u;
    const bool cross = argc > 7 && std::string(argv[7]) == "cross";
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
    Stats st;
    std::atomic<int> next{0};
    const auto start = std::chrono::steady_clock::now();
    auto work = [&] {
        for (;;) {
            const int g = next.fetch_add(1);
            if (g >= games) break;
            const std::size_t i = static_cast<std::size_t>(g) % decks.size();
            const std::size_t j = cross ? (i + 5) % decks.size() : i;
            const bool aFirst = (g / static_cast<int>(decks.size())) % 2 == 0;
            double usA = 0, usB = 0;
            long decA = 0, decB = 0;
            double r = 0.5;
            try {
                r = playGame(decks[i], decks[j], aFirst, firstSeed + static_cast<std::uint32_t>(g), a, b, usA, usB, decA, decB);
            } catch (...) {
            }
            std::lock_guard<std::mutex> lock(st.m);
            st.aWins += r;
            ++st.games;
            if (r == 1.0) ++st.aOnly;
            else if (r == 0.0) ++st.bOnly;
            else ++st.draws;
            st.usA += usA;
            st.usB += usB;
            st.decA += decA;
            st.decB += decB;
            if (st.games % 20 == 0) {
                std::cerr << "  " << st.games << "/" << games << ": A " << st.aOnly << " - B " << st.bOnly << " (" << st.draws << " draws)\n";
            }
        }
    };
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (auto& th : pool) th.join();
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double n = st.games, p = st.aWins / n;
    // Wilson 95% interval
    const double z = 1.96, denom = 1 + z * z / n;
    const double centre = (p + z * z / (2 * n)) / denom, half = z * std::sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / denom;
    const double elo = p <= 0 ? -999 : (p >= 1 ? 999 : -400.0 * std::log10(1.0 / p - 1.0));
    std::cout << std::fixed;
    std::cout.precision(1);
    std::cout << argv[3] << "  vs  " << argv[4] << "  (" << (cross ? "different decks" : "same deck") << ", " << st.games << " games, " << secs << " s)\n";
    std::cout << "A wins " << st.aOnly << ", B wins " << st.bOnly << ", draws " << st.draws << "  ->  A scores " << p * 100 << "%  (95% interval " << (centre - half) * 100 << " to "
              << (centre + half) * 100 << "%), Elo difference " << elo << "\n";
    std::cout << "average thinking per decision: A " << (st.decA ? st.usA / st.decA / 1000.0 : 0.0) << " ms, B " << (st.decB ? st.usB / st.decB / 1000.0 : 0.0) << " ms\n";
    if (std::getenv("ARENA_DIAG")) {
        std::cout << "decisions of the strong bot: count, and how many were exactly what the plain bot would have done\n";
        for (const auto& [k, v] : g_diag) std::cout << "  " << k << ": " << v.first << ", same as plain " << v.second << "\n";
    }
    return 0;
}
