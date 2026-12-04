#pragma once
#include <functional>
#include <random>

#include "Command.hpp"
#include "Game.hpp"

namespace cw {

// How the bot carries out what it decided: locally the command is applied to the game, online it is sent to the host.
using CommandExec = std::function<ActionResult(const Command&)>;

// Performs ONE action for `self` if a sensible one exists: resolves a choice it owes, uses Floop/Hero abilities,
// thaws a Landscape it needs, or plays a card. Returns false when there is nothing left to do in the Main phase;
// the caller should then go to the fight.
bool botTryPlay(const Game& game, int self, const CommandExec& exec);
bool botTryPlay(Game& game, int self);

// Resolves a pending choice that belongs to `self`, even during the other player's turn. Returns true if it did.
bool botResolveChoice(const Game& game, int self, const CommandExec& exec);
bool botResolveChoice(Game& game, int self);

// One full bot step: a choice it owes, else a card/ability, else going to the fight, fighting, or ending the turn.
// Returns false when it had nothing to do (e.g. waiting for the other player).
bool botStepCommand(const Game& game, int self, const CommandExec& exec);

// Makes botTryPlay vary its choices (order of cards, lanes, skipping an action) for the CURRENT THREAD; nullptr = deterministic again.
// Only the strong bot uses it, to get different candidate plays to compare.
void botSetNoise(std::mt19937* rng, double scale = 1.0);
// For the CURRENT THREAD: botTryPlay also spends spare Actions drawing cards. Used inside the strong bot simulated games.
void botSetDrawLeftover(bool on);

} // namespace cw
