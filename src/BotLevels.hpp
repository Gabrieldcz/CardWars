#pragma once
// The three difficulty levels of the bot of "Jogar contra o Bot".
//   Easy   the original bot (rules written by hand, no thinking ahead).
//   Medium plays by a policy trained on millions of self-play games (instant, makes mistakes); without it, a very short search.
//   Hard   the strong bot: it tries every legal action many times to the end of the game, on several cores.
#include <optional>
#include <random>

#include "Command.hpp"
#include "Game.hpp"
#include "StrongBot.hpp"

namespace cw {

enum class BotLevel { Easy = 0, Medium = 1, Hard = 2 };

inline BotLevel botLevelFromInt(int v) { return v <= 0 ? BotLevel::Easy : (v == 1 ? BotLevel::Medium : BotLevel::Hard); }
const char* botLevelLabel(BotLevel level);   // Portuguese: "Fácil", "Médio", "Difícil"
const char* botLevelHint(BotLevel level);    // one sentence for the tooltip

// How much the level thinks (Easy: unused).
StrongConfig botLevelConfig(BotLevel level);

// The settings of the autopilot: the strongest player the program has (trained policy and position judge when they are compiled in). The trained parts learned
// from games between two players, so in matches with more seats the pilot falls back to plain simulated games (with a little randomness).
StrongConfig pilotConfig(int playerCount = 2, const PolicyModel* policyOverride = nullptr, const ValueNet* valueOverride = nullptr);

// The move of the bot seat `self` right now (a choice it owes, a card, the fight...); nullopt when it has nothing to do. Safe to call from another thread
// on a COPY of the game; Medium and Hard take from a few hundredths of a second to a couple of seconds.
// `memory` (one per bot seat, kept between calls) stops a bot from repeating a card that changes nothing for ever.
std::optional<Command> botLevelChoose(const Game& game, int self, BotLevel level, std::mt19937& rng, StrongMemory* memory = nullptr);

} // namespace cw
