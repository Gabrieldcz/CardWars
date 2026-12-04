#include "BotLevels.hpp"

#include <algorithm>
#include <thread>

#include "Bot.hpp"
#include "Decisions.hpp"
#include "LearnedPolicy.hpp"
#include "ValueNet.hpp"

namespace cw {

namespace {

// The Medium bot plays by the trained policy with a lot of randomness (temperature 2): measured at about 72% of wins against the Easy bot, and it answers at once.
constexpr double kMediumTemperature = 2.0;

std::optional<Command> plainChoice(const Game& game, int self) {
    std::optional<Command> first;
    botStepCommand(game, self, [&first](const Command& c) {
        if (!first) first = c;
        return ActionResult{true, "ok"};
    });
    return first;
}

// An action that leaves the game exactly as it is, or goes back to a position already seen this turn, only makes a bot go round in circles (a card such as
// Cottonpult can be used again and again for free).
bool goesRoundInCircles(const Game& game, const Command& c, std::uint64_t nowHash, const StrongMemory* memory) {
    Game copy = game;
    if (!applyCommand(copy, c).ok) return true;
    const std::uint64_t h = stateHash(copy);
    if (h == nowHash) return true;
    return memory && std::find(memory->seen.begin(), memory->seen.end(), h) != memory->seen.end();
}

std::optional<Command> mediumChoice(const Game& game, int self, std::mt19937& rng, StrongMemory* memory) {
    const PolicyModel& model = PolicyModel::builtin();
    const bool decision = !game.pendingChoice() && game.activePlayer() == self && (game.phase() == Phase::Main || game.phase() == Phase::Fight);
    if (!model.ready() || !decision) return plainChoice(game, self);   // choices it owes (discard, "you may"...) are answered as the Easy bot does
    CommandList list = decisionList(game, self);
    const std::uint64_t nowHash = stateHash(game);
    if (memory) {
        if (memory->turn != game.turnNumber()) {
            memory->turn = game.turnNumber();
            memory->seen.clear();
        }
        memory->seen.push_back(nowHash);
    }
    for (int tries = 0; tries < 8 && !list.items.empty(); ++tries) {
        const int idx = model.sample(game, self, list, rng, kMediumTemperature);
        if (idx < 0) break;
        const Command c = list.items[static_cast<std::size_t>(idx)];
        if (!goesRoundInCircles(game, c, nowHash, memory)) return c;
        list.items.erase(list.items.begin() + idx);
        if (idx == 0) list.hasPlain = false;
    }
    return game.phase() == Phase::Main ? std::optional<Command>(Command::startFight()) : plainChoice(game, self);
}

} // namespace

const char* botLevelLabel(BotLevel level) {
    switch (level) {
        case BotLevel::Easy: return "Fácil";
        case BotLevel::Medium: return "Médio";
        case BotLevel::Hard: return "Difícil";
    }
    return "?";
}

const char* botLevelHint(BotLevel level) {
    switch (level) {
        case BotLevel::Easy: return "O bot de sempre: joga as cartas que pode, sem pensar à frente.";
        case BotLevel::Medium: return "Jogou milhares de partidas contra si mesmo e aprendeu o que funciona, mas ainda erra de vez em quando. Responde na hora.";
        case BotLevel::Hard: return "Testa todas as jogadas possíveis, centenas de vezes até o fim da partida. Demora um pouco para jogar.";
    }
    return "";
}

StrongConfig botLevelConfig(BotLevel level) {
    StrongConfig c;
    c.engine = 2;
    const int cores = std::max(2, static_cast<int>(std::thread::hardware_concurrency()));
    if (level == BotLevel::Medium) {
        // Only used when the trained policy is not available: two simulated games of every legal action, then the best one (about 71% against the Easy bot).
        c.firstRound = 2;
        c.maxRollouts = 1;
        c.timeMs = 500;
        c.threads = 1;
    } else {
        // Hard: the strength of the first pilot. More games per decision do not make it stronger (measured: 2000 games per decision against 300 is an even
        // match), so 400 are enough and it answers in a fraction of a second.
        c.maxRollouts = 400;
        c.timeMs = 1500;
        c.threads = std::min(4, cores);
    }
    return c;
}

StrongConfig pilotConfig(int playerCount, const PolicyModel* policyOverride, const ValueNet* valueOverride) {
    StrongConfig c;
    c.engine = 2;
    const int cores = std::max(2, static_cast<int>(std::thread::hardware_concurrency()));
    c.firstRound = 4;       // 4 determinizations before first halving: avoids dropping sharp lines from one bad shuffle
    c.maxRollouts = 2800;   // simulated games per decision: hidden inside the human-like autopilot delay
    c.timeMs = 3000;
    c.threads = std::max(2, cores - 1);
    c.reseed = true;   // every simulated game flips its own coins
    const PolicyModel& policy = (policyOverride && policyOverride->ready()) ? *policyOverride : PolicyModel::builtin();
    const ValueNet& value = (valueOverride && valueOverride->ready()) ? *valueOverride : ValueNet::builtin();
    if (playerCount == 2 && policy.ready() && value.ready()) {   // the simulated games follow the trained policy and stop after a few turns, when the position judge scores them
        c.policy = &policy;
        c.policyTemperature = 1.0;
        c.value = &value;
        c.valueTurns = (value.inputDim() == kValueExInputs) ? 4 : 3;
    } else {   // without the trained parts: plain simulated games with a little randomness (measured: a little stronger than the Hard bot)
        c.noiseMe = 0.4;
        c.noiseOpp = 0.4;
    }
    return c;
}

std::optional<Command> botLevelChoose(const Game& game, int self, BotLevel level, std::mt19937& rng, StrongMemory* memory) {
    if (level == BotLevel::Easy) return plainChoice(game, self);
    if (level == BotLevel::Medium && PolicyModel::builtin().ready()) return mediumChoice(game, self, rng, memory);
    StrongConfig cfg = botLevelConfig(level);
    cfg.memory = memory;
    return strongBotChoose(game, self, rng, cfg);
}

} // namespace cw
