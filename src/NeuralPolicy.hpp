#pragma once
// Two-Tower State x Action Residual Neural Network for Card Wars policy scoring.
// Computes the board State Tower ONCE per decision (44 continuous board features + active card embeddings -> 128 hidden -> 64 state projection),
// then evaluates each candidate action cheaply (~2,600 MACs) by combining the cached state projection with action features + card ID embedding.
// Output is initialized to 0 so adding it as a residual over PolicyModel's linear weights starts with zero regression.
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "Command.hpp"
#include "Game.hpp"
#include "ValueNet.hpp"

namespace cw {

constexpr int kNeuralStateInputs = kValueInputs;   // 44
constexpr int kNeuralStateEmbedDim = 32;
constexpr int kNeuralStateHidden = 128;
constexpr int kNeuralActionInputs = 24;
constexpr int kNeuralActionEmbedDim = 16;
constexpr int kNeuralActionHidden = 64;
constexpr int kNeuralCardSlots = kValueCardSlots;   // 1056
constexpr int kNeuralSparseSlots = kValueSparse;    // 7 * 1056 = 7392

constexpr std::size_t kNeuralStateInDim = static_cast<std::size_t>(kNeuralStateInputs + kNeuralStateEmbedDim);     // 76
constexpr std::size_t kNeuralActionInDim = static_cast<std::size_t>(kNeuralActionInputs + kNeuralActionEmbedDim); // 40

// Flat parameter offsets inside NeuralPolicy::params
constexpr std::size_t kOffEState = 0;
constexpr std::size_t kOffWs = kOffEState + static_cast<std::size_t>(kNeuralSparseSlots) * kNeuralStateEmbedDim;
constexpr std::size_t kOffBs = kOffWs + static_cast<std::size_t>(kNeuralStateHidden) * kNeuralStateInDim;
constexpr std::size_t kOffEAct = kOffBs + kNeuralStateHidden;
constexpr std::size_t kOffWhs = kOffEAct + static_cast<std::size_t>(kNeuralCardSlots) * kNeuralActionEmbedDim;
constexpr std::size_t kOffWha = kOffWhs + static_cast<std::size_t>(kNeuralActionHidden) * kNeuralStateHidden;
constexpr std::size_t kOffBa = kOffWha + static_cast<std::size_t>(kNeuralActionHidden) * kNeuralActionInDim;
constexpr std::size_t kOffWout = kOffBa + kNeuralActionHidden;
constexpr std::size_t kOffBout = kOffWout + kNeuralActionHidden;
constexpr std::size_t kNeuralParamCount = kOffBout + 1;   // 274,177 floats (~1.05 MB)

struct NeuralStateCache {
    std::array<float, kNeuralStateInputs> sx{};
    ValueCards stateCards;
    std::array<float, kNeuralStateInDim> stateIn{};
    std::array<float, kNeuralStateHidden> hState{};
    std::array<float, kNeuralActionHidden> projState{};
};

void extractActionFeatures(const Game& g, int self, const Command& cmd, bool isPlain, int rank,
                           float* out24, int& outCardSlot);

class NeuralPolicy {
public:
    std::vector<float> params;

    bool ready() const { return params.size() == kNeuralParamCount; }
    void initZeroOutput(std::uint32_t seed = 42u);

    NeuralStateCache prepareState(const Game& g, int self) const;
    NeuralStateCache prepareStateRaw(const float* sx44, const ValueCards& cards) const;

    float scoreAction(const NeuralStateCache& sc, const float* ax24, int cardSlot) const;
    float scoreActionWithAct(const NeuralStateCache& sc, const float* ax24, int cardSlot,
                             std::array<float, kNeuralActionHidden>& outHAct) const;

    // Accumulates gradients into `grad` (size kNeuralParamCount) for one decision of `n` candidates,
    // given pre-computed `sc`, per-candidate `ax` (`n * 24`), `cardSlots` (`n`), and loss gradient `dLogit[c] = p[c] - target[c]`.
    void backwardDecision(const NeuralStateCache& sc,
                          const float* axAll,
                          const int* cardSlots,
                          const float* dLogits,
                          std::size_t n,
                          std::vector<float>& grad) const;

    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
};

} // namespace cw
