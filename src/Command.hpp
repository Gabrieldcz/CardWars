#pragma once
// Every action a player can take, as data. The UI and the bot build Commands; local games apply them at once, online games
// send them to the host, which validates them with the rules engine and has both computers apply them in the same order.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Game.hpp"

namespace cw {

struct Command {
    enum class Kind {
        Play,            // a = hand index, b = lane, targets
        Activate,        // a = lane, flag = building, targets
        Hero,            // targets
        Draw,            // a = actions to spend
        Thaw,            // a = lane, list = hand indices to discard
        Discard,         // a = hand index (pending choice)
        Decline,         // pending choice
        ChooseLandscape, // a = lane (pending choice)
        StartFight,
        Fight,           // a = lane
        EndTurn,
        Mulligan,        // a = player
        Keep,            // a = player keeps the opening hand (online: the game starts when both kept)
        Forfeit,         // a = player gives up
        Reveal,          // accept a pending "you may reveal the top card"
        PlayRevealed,    // a = lane (-1 for a Spell), targets: play the revealed card for free (pending choice)
        Pick,            // a = index of the chosen option (pending Pick choice)
    };
    Kind kind = Kind::EndTurn;
    int a = -1;
    int b = -1;
    bool flag = false;
    std::vector<Target> targets;
    std::vector<int> list;

    static Command play(int hand, int lane, std::vector<Target> t = {});
    static Command activate(int lane, bool building, std::vector<Target> t = {});
    static Command hero(std::vector<Target> t = {});
    static Command draw(int actions);
    static Command thaw(int lane, std::vector<int> handIndices);
    static Command discard(int hand);
    static Command decline();
    static Command chooseLandscape(int lane);
    static Command startFight();
    static Command fight(int lane);
    static Command endTurn();
    static Command mulligan(int player);
    static Command keep(int player);
    static Command forfeit(int player);
    static Command reveal();
    static Command playRevealed(int lane, std::vector<Target> t = {});
    static Command pick(int index);
};

// Runs the command on the engine. The online session collects Keep before starting the match.
ActionResult applyCommand(Game& game, const Command& cmd);

// The player who is allowed to issue this command right now (online, the host refuses commands from the other one).
int commandActor(const Game& game, const Command& cmd);

// One line of JSON, and back. decode returns nothing for malformed input.
std::string encodeCommand(const Command& cmd);
std::optional<Command> decodeCommand(const std::string& json);

// Fingerprint of everything the rules depend on; equal on both computers while they are in sync.
std::uint64_t stateHash(const Game& game);

} // namespace cw
