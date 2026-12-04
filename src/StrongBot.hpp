#pragma once
// A much stronger player than Bot.cpp, built on top of it. It does not learn: it searches, with every core of the machine.
//   1. It lists EVERY legal action of the moment (each card in each lane with each target, each Floop, the Hero, drawing, going to the fight; for
//      a pending choice, each discard / Pick option / yes-no) plus whatever the plain bot would do.
//   2. Each action is played out to the end of the game many times. The plain bot (that also spends spare Actions drawing cards) plays both sides
//      in those games; the cards nobody has seen (the opponent hand and deck, and its own deck order) are reshuffled in every game, so it never
//      peeks. All actions face the same shuffles, which makes the comparison between them precise.
//   3. The weak actions are dropped round after round (successive halving) and the rest get more and more games until the thinking time is used.
// A decision takes about `timeMs` milliseconds.
#include <atomic>
#include <cstdint>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "Bot.hpp"
#include "Command.hpp"
#include "Game.hpp"

namespace cw {

class PolicyModel;
class ValueNet;

// What the bot remembers of the current turn so it never goes round in circles: a position it already reached this turn is not reached again. (A card such as Cottonpult
// can be used again and again at no cost and leave the game exactly as it was; without this the bot would repeat it for ever.)
struct StrongMemory {
    int turn = -1;
    std::vector<std::uint64_t> seen;
};

// Called by whoever PLAYS a chosen command (never by the thread that thinks, so a plan that is thrown away leaves no trace): the position the game was in when the
// command was sent.
inline void rememberPosition(StrongMemory& memory, const Game& game) {
    if (memory.turn != game.turnNumber()) {
        memory.turn = game.turnNumber();
        memory.seen.clear();
    }
    memory.seen.push_back(stateHash(game));
}

struct StrongReport {
    int candidates = 0;     // legal actions found
    long rollouts = 0;      // games played out
    double bestScore = 0;   // win rate estimated for the chosen action
    long ms = 0;
};

struct StrongConfig {
    int timeMs = 3000;          // thinking time per decision
    int threads = 0;            // 0 = all cores but one
    int turnsAhead = 18;        // a game that has not ended after this many turns is scored by the life totals
    int maxCandidates = 120;    // more legal actions than this: the first ones found plus a random sample
    int firstRound = 3;         // games per action in the first round
    long maxRollouts = 60000;   // hard cap per decision
    double shaping = 0.2;       // weight of the life-total margin added to the win/lose result of a game (less noisy comparisons)
    int engine = 2;             // 2 = the first strong search (try each action, drop the worse half); 3 = search tree over the actions of the turn
    bool peek = false;          // use the REAL hidden cards (the other hands and the deck orders) instead of reshuffling them: the pilot cheat mode
    bool reseed = false;        // every simulated game gets its own random stream (coin flips differ from game to game)
    double noiseMe = 0.0;       // slips (skipped or reordered plays) added to the plain policy of the seats of our side inside the simulated games (0 = none)
    double noiseOpp = 0.0;      // the same for the opponents: the real ones are not the plain bot
    double uct = 0.7;           // engine 3: exploration constant
    bool legacy = false;        // the first version (24 games per variation of the plain bot, one thread): kept to measure progress
    int legacyRollouts = 24;
    double policyTemperature = 0.0;        // 0: the simulated games follow the policy greedily; > 0: they draw from it (variety, like the real players)
    const ValueNet* value = nullptr;       // when set (with a policy), a simulated game stops after `valueTurns` turn changes and the position judge scores it
    double blend = 0.0;                    // 0..1: with a position judge, how much of every score comes from a plain game played to the very end (the rest is the judge)
    int valueTurns = 2;                    // 1 = until the opponent's turn begins, 2 = until our next turn begins
    const PolicyModel* policy = nullptr;   // when set, the simulated games are played with this learned policy instead of the plain bot
    StrongMemory* memory = nullptr;        // optional: the positions already seen this turn (one per bot seat)
    StrongReport* report = nullptr;
    std::vector<std::pair<Command, double>>* candidateScores = nullptr;   // optional: per-candidate average win score (engine 2/3)
    std::vector<std::pair<Command, double>>* mctsVisitProbs = nullptr;    // optional: root visit distribution for AlphaZero (engine 3)
    const std::atomic<bool>* cancel = nullptr;   // optional external cancellation flag
};

// The command `self` should send now (nullopt when it has nothing to do, e.g. it is the other player turn).
std::optional<Command> strongBotChoose(const Game& game, int self, std::mt19937& rng, const StrongConfig& cfg = {});

// Same, applied through `exec` like botStepCommand.
bool strongBotStep(const Game& game, int self, const CommandExec& exec, std::mt19937& rng, const StrongConfig& cfg = {});

} // namespace cw
