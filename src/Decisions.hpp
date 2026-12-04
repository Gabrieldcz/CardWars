#pragma once
// The actions a player can take at a decision of the game, listed one by one (used by the strong bot, the learned policy and the tools).
#include <vector>

#include "Bot.hpp"
#include "Command.hpp"
#include "Game.hpp"

namespace cw {

bool sameCommand(const Command& a, const Command& b);

struct CommandList {
    std::vector<Command> items;
    bool hasPlain = false;   // items[0] is the choice of the plain bot
    void add(const Command& c);   // ignores a command that is already in the list
};

// Every action `self` can take now (each card in each lane with each target, each Floop, the Hero, drawing, going to the fight; for a pending
// choice each discard / Pick option / yes-no), the plain bot choice FIRST. Empty when it is not a decision of `self`.
CommandList decisionList(const Game& game, int self);

// Is the game waiting for a decision of `self` (Main or Fight phase of its turn, or a choice it owes)?
bool isDecisionOf(const Game& g, int self);

} // namespace cw
