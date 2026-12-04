#pragma once
// A fast learned player. It does not search: for every action available at a decision it computes a few dozen features (which card, which lane, what stands
// in front of it, how many actions are left...) and plays the action with the best weighted sum. The weights are trained (tools/trainpolicy.cpp) to copy the
// decisions of the strong bot, which searches; the result plays in a fraction of a millisecond and is used as the "easy+" player and as the model of how
// both players will go on playing inside the simulated games of the strong bot.
#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <vector>

#include "Decisions.hpp"
#include "Game.hpp"

namespace cw {

class NeuralPolicy;

struct PolicyFeature {
    std::uint32_t index;
    float value;
};

constexpr std::size_t kPolicyDim = 1u << 15;   // hashed feature slots

// The slot a feature made of these numbers falls in (the same hash policyFeatures uses; the trainers set the starting weights with it).
inline std::uint32_t policySlot(std::initializer_list<int> parts) {
    std::uint32_t h = 2166136261u;
    for (const int p : parts) {
        h ^= static_cast<std::uint32_t>(p) + 0x9e3779b9u;
        h *= 16777619u;
        h ^= h >> 13;
    }
    return h % static_cast<std::uint32_t>(kPolicyDim);
}

// The features of "`self` does `cmd` now". `isPlain` marks the choice of the plain bot (so the model can learn when to deviate from it) and `rank` is the
// position of the action in the decision list.
void policyFeatures(const Game& game, int self, const Command& cmd, bool isPlain, int rank, std::vector<PolicyFeature>& out);

class PolicyModel {
public:
    std::vector<float> weights;   // kPolicyDim values; empty = no model
    std::shared_ptr<const NeuralPolicy> neural;   // optional Two-Tower residual neural network
    bool ready() const { return !weights.empty() || (neural != nullptr); }
    double score(const std::vector<PolicyFeature>& features) const;
    // Scores every command in `cmds` (computing the NeuralPolicy State Tower only once when present).
    void scoreCommands(const Game& game, int self, const std::vector<Command>& cmds, bool firstIsPlain, std::vector<double>& outScores) const;
    // Index in `list` of the action with the best score (-1 when the model is not ready). `epsilon` > 0 picks a random action now and then, with `rng`.
    int choose(const Game& game, int self, const CommandList& list, std::mt19937* rng = nullptr, double epsilon = 0.0) const;
    // Draws an action with probability proportional to exp(score / temperature) (the way the policy was trained): human-like variety instead of always the best.
    int sample(const Game& game, int self, const CommandList& list, std::mt19937& rng, double temperature = 1.0) const;
    // The weights compiled into the program (src/PolicyWeights.inc); not ready when that file is empty.
    static const PolicyModel& builtin();
    // Runtime-replaceable active model (defaults to builtin(); thread-safe snapshot for background play).
    static std::shared_ptr<const PolicyModel> activeShared();
    static void setActive(PolicyModel model);
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
};

} // namespace cw
