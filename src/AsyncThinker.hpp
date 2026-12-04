#pragma once
// Lets a bot think on another thread while the window keeps drawing: the plan for the current position is made in the background, and the move is handed
// back only when it is ready AND the pause (so the bot does not play at machine speed) is over. A plan made for a position that has changed is thrown away.
#include <chrono>
#include <functional>
#include <future>
#include <optional>
#include <vector>

#include "Command.hpp"
#include "Game.hpp"
#include "Priority.hpp"

namespace cw {

class AsyncThinker {
public:
    using Planner = std::function<std::optional<Command>(const Game&)>;

    // Call every frame while it is the bot's move. `delay` is the pause in seconds: it counts down here, and the caller sets it again after the move is made.
    std::optional<Command> poll(const Game& game, float dt, float& delay, const Planner& planner) {
        drain();
        delay -= dt;
        if (idle_ > 0) idle_ -= dt;
        if (plan_.valid() && plan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            ready_ = plan_.get();
            if (!ready_) idle_ = 0.5f;   // nothing to do right now: look again in a moment
        }
        if (ready_) {
            if (stateHash(game) != hash_) {   // the game moved on while it was thinking
                ready_.reset();
                return std::nullopt;
            }
            if (delay > 0) return std::nullopt;
            const Command c = *ready_;
            ready_.reset();
            return c;
        }
        if (!plan_.valid() && idle_ <= 0) {
            hash_ = stateHash(game);
            plan_ = std::async(std::launch::async, [planner, copy = game]() mutable { lowerThreadPriority(); return planner(copy); });
        }
        return std::nullopt;
    }

    bool thinking() const { return plan_.valid() || ready_.has_value(); }

    // Forget the plan (new match, the other player's turn...). A plan that is still running finishes by itself.
    void cancel() {
        ready_.reset();
        if (plan_.valid()) dead_.push_back(std::move(plan_));
        plan_ = {};
    }

private:
    void drain() {
        for (std::size_t i = 0; i < dead_.size();) {
            if (dead_[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                dead_[i].get();
                dead_.erase(dead_.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }

    std::future<std::optional<Command>> plan_;
    std::vector<std::future<std::optional<Command>>> dead_;
    std::optional<Command> ready_;
    std::uint64_t hash_ = 0;
    float idle_ = 0;
};

} // namespace cw
