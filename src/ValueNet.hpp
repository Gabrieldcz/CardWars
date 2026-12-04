#pragma once
// A learned judge of positions: how likely is the player `self` to win from this game state? It is a small neural network (one hidden layer) over a few dozen
// numbers that describe the board (life totals, the creatures in every lane and who wins each fight, unopposed damage, cards in hand, whose turn...), plus a weight
// for every card that sits on the table or in the hand (a Creature with a strong Floop is worth more than its numbers say).
// It is trained on the outcomes of thousands of self-play games (tools/trainvalue.cpp), so it knows how games between GOOD players tend to end, which the
// plain bot cannot tell the strong bot. The strong bot uses it to score the position at the end of a simulated turn instead of playing every game to the end.
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "Game.hpp"

namespace cw {

constexpr int kValueInputs = 44;
constexpr int kValueExInputs = 68;
constexpr int kValueCardSlots = 1056;   // card ids 0..1025 each have a slot of their own (a higher id would share one)
constexpr int kValueSparseGroups = 7;   // my creatures, their creatures, my buildings, their buildings, my hand, my Hero, their Hero
constexpr int kValueSparse = kValueSparseGroups * kValueCardSlots;
constexpr int kValueMaxActive = 40;

// The numbers that describe `game` from the point of view of `self` (the opponents of self are added together in games with more than two players).
void valueFeatures(const Game& game, int self, float* out /* kValueInputs values */);
// Extended 68-feature board representation (first 44 match valueFeatures, plus 24 lane-matchup / lethal / tempo / landscape features).
void valueFeaturesEx(const Game& game, int self, float* out /* kValueExInputs values */);

// Which cards are where: the card slots that are "on" for `self` (each one adds its own weight to the score). Unused entries are 0xFFFF.
struct ValueCards {
    std::array<std::uint16_t, kValueMaxActive> slot;
    ValueCards() { slot.fill(0xFFFF); }
};
void valueCards(const Game& game, int self, ValueCards& out);

class ValueNet {
public:
    // layout: W1 (hidden x kValueInputs), b1 (hidden), w2 (hidden), b2, and then kValueSparse card weights (the first judge had none: it is still read)
    std::vector<float> params;

    static std::size_t paramCount(int hidden, bool withCards = true, int inputs = kValueInputs) {
        return static_cast<std::size_t>(hidden) * (inputs + 2) + 1 + (withCards ? static_cast<std::size_t>(kValueSparse) : 0);
    }
    int inputDim() const;               // kValueInputs (44) or kValueExInputs (68)
    int hidden() const;                 // 0 when `params` is not a valid size
    bool hasCards() const;
    bool ready() const { return hidden() > 0; }
    // Probability (0..1) that the player wins from this state.
    double predict(const float* features, const ValueCards& cards) const;
    double value(const Game& game, int self) const;
    // The weights compiled into the program (src/ValueWeights.inc); not ready when that file is empty.
    static const ValueNet& builtin();
    // Runtime-replaceable active model (defaults to builtin(); thread-safe snapshot for background play).
    static std::shared_ptr<const ValueNet> activeShared();
    static void setActive(ValueNet net);
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
};

} // namespace cw
