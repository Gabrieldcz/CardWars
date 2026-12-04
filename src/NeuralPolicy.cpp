#include "NeuralPolicy.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <random>

namespace cw {

namespace {
std::size_t us(int i) { return static_cast<std::size_t>(i); }
} // namespace

void extractActionFeatures(const Game& g, int self, const Command& cmd, bool isPlain, int rank,
                           float* out24, int& outCardSlot) {
    std::fill(out24, out24 + kNeuralActionInputs, 0.0f);
    outCardSlot = -1;

    switch (cmd.kind) {
        case Command::Kind::Play: out24[0] = 1.0f; break;
        case Command::Kind::Activate: out24[1] = 1.0f; break;
        case Command::Kind::Hero: out24[2] = 1.0f; break;
        case Command::Kind::Draw: out24[3] = 1.0f; break;
        case Command::Kind::StartFight: out24[4] = 1.0f; break;
        case Command::Kind::Fight: out24[5] = 1.0f; break;
        default: out24[6] = 1.0f; break;
    }

    out24[7] = isPlain ? 1.0f : 0.0f;
    out24[8] = static_cast<float>(std::min(rank, 20)) / 20.0f;
    out24[9] = static_cast<float>(std::clamp(g.actionsLeft(), 0, 4)) / 4.0f;

    const Player& me = g.player(self);
    auto slotOf = [](int id) { return ((id % kNeuralCardSlots) + kNeuralCardSlots) % kNeuralCardSlots; };

    if (cmd.kind == Command::Kind::Play && cmd.a >= 0 && cmd.a < static_cast<int>(me.hand.size())) {
        const Card& c = me.hand[us(cmd.a)];
        outCardSlot = slotOf(c.id);
        const int cost = std::max(0, g.effectiveCost(self, cmd.a));
        out24[10] = static_cast<float>(cost) / 6.0f;
        out24[11] = static_cast<float>(c.attack.value_or(0)) / 10.0f;
        out24[12] = static_cast<float>(c.defense.value_or(0)) / 12.0f;
        out24[13] = c.type == CardType::Creature ? 1.0f : 0.0f;
        out24[14] = c.type == CardType::Spell ? 1.0f : 0.0f;
        out24[15] = c.type == CardType::Building ? 1.0f : 0.0f;
        out24[16] = static_cast<float>(g.actionsLeft() - cost) / 4.0f;
        if (cmd.b >= 0 && cmd.b < config::kLaneCount) {
            out24[17] = static_cast<float>(cmd.b) / 3.0f;
            const Lane& ml = me.lanes[us(cmd.b)];
            out24[18] = ml.creature ? 1.0f : 0.0f;
            const LanePosition op = g.opposingLane(self, cmd.b);
            const Lane& ol = g.player(op.side).lanes[us(op.lane)];
            if (ol.creature && c.type == CardType::Creature) {
                const int oppAtk = g.effectiveAttack(op.side, op.lane);
                const int oppLife = g.effectiveDefense(op.side, op.lane) - ol.damage;
                const int myAtk = c.attack.value_or(0);
                const int myDef = c.defense.value_or(0);
                out24[19] = 1.0f;
                out24[20] = myAtk >= oppLife ? 1.0f : 0.0f;
                out24[21] = oppAtk < myDef ? 1.0f : 0.0f;
            }
        }
    } else if (cmd.kind == Command::Kind::Activate && cmd.a >= 0 && cmd.a < config::kLaneCount) {
        const Lane& l = me.lanes[us(cmd.a)];
        const std::optional<Card>& slot = cmd.flag ? l.building : l.creature;
        if (slot) outCardSlot = slotOf(slot->id);
        out24[17] = static_cast<float>(cmd.a) / 3.0f;
        out24[22] = cmd.flag ? 1.0f : 0.0f;
    } else if (cmd.kind == Command::Kind::Hero) {
        if (me.hero) outCardSlot = slotOf(me.hero->id);
    } else if (cmd.kind == Command::Kind::Fight && cmd.a >= 0 && cmd.a < config::kLaneCount) {
        const Lane& l = me.lanes[us(cmd.a)];
        if (l.creature) outCardSlot = slotOf(l.creature->id);
        out24[17] = static_cast<float>(cmd.a) / 3.0f;
        const int atk = g.effectiveAttack(self, cmd.a);
        const int myLife = g.effectiveDefense(self, cmd.a) - l.damage;
        out24[11] = static_cast<float>(atk) / 10.0f;
        out24[12] = static_cast<float>(myLife) / 12.0f;
        const LanePosition op = g.opposingLane(self, cmd.a);
        const Lane& ol = g.player(op.side).lanes[us(op.lane)];
        if (ol.creature) {
            const int oppAtk = g.effectiveAttack(op.side, op.lane);
            const int oppLife = g.effectiveDefense(op.side, op.lane) - ol.damage;
            out24[19] = 1.0f;
            out24[20] = atk >= oppLife ? 1.0f : 0.0f;
            out24[21] = oppAtk < myLife ? 1.0f : 0.0f;
        }
    }

    if (!cmd.targets.empty()) {
        const Target& t = cmd.targets.front();
        out24[23] = (t.side != self && !g.teammates(t.side, self)) ? 1.0f : -1.0f;
    }
}

void NeuralPolicy::initZeroOutput(std::uint32_t seed) {
    params.assign(kNeuralParamCount, 0.0f);
    std::mt19937 rng(seed);
    auto fillNorm = [&](std::size_t offset, std::size_t len, float stdDev) {
        std::normal_distribution<float> nd(0.0f, stdDev);
        for (std::size_t i = 0; i < len; ++i) params[offset + i] = nd(rng);
    };
    fillNorm(kOffEState, static_cast<std::size_t>(kNeuralSparseSlots) * kNeuralStateEmbedDim, 0.04f);
    fillNorm(kOffWs, static_cast<std::size_t>(kNeuralStateHidden) * kNeuralStateInDim, 1.0f / std::sqrt(static_cast<float>(kNeuralStateInDim)));
    fillNorm(kOffEAct, static_cast<std::size_t>(kNeuralCardSlots) * kNeuralActionEmbedDim, 0.04f);
    fillNorm(kOffWhs, static_cast<std::size_t>(kNeuralActionHidden) * kNeuralStateHidden, 1.0f / std::sqrt(static_cast<float>(kNeuralStateHidden)));
    fillNorm(kOffWha, static_cast<std::size_t>(kNeuralActionHidden) * kNeuralActionInDim, 1.0f / std::sqrt(static_cast<float>(kNeuralActionInDim)));
    // w_out and b_out remain 0.0f so initial residual output is identically 0.
}

NeuralStateCache NeuralPolicy::prepareState(const Game& g, int self) const {
    float sx[kNeuralStateInputs];
    valueFeatures(g, self, sx);
    ValueCards vc;
    valueCards(g, self, vc);
    return prepareStateRaw(sx, vc);
}

NeuralStateCache NeuralPolicy::prepareStateRaw(const float* sx44, const ValueCards& cards) const {
    NeuralStateCache sc;
    std::copy_n(sx44, kNeuralStateInputs, sc.sx.begin());
    sc.stateCards = cards;
    if (!ready()) return sc;

    std::copy_n(sx44, kNeuralStateInputs, sc.stateIn.begin());
    std::fill(sc.stateIn.begin() + kNeuralStateInputs, sc.stateIn.end(), 0.0f);
    const float* eState = params.data() + kOffEState;
    for (const std::uint16_t slot : cards.slot) {
        if (slot == 0xFFFF) break;
        const float* emb = eState + static_cast<std::size_t>(slot) * kNeuralStateEmbedDim;
        for (int d = 0; d < kNeuralStateEmbedDim; ++d) sc.stateIn[static_cast<std::size_t>(kNeuralStateInputs + d)] += emb[d];
    }

    const float* ws = params.data() + kOffWs;
    const float* bs = params.data() + kOffBs;
    for (int j = 0; j < kNeuralStateHidden; ++j) {
        double s = bs[j];
        const float* row = ws + static_cast<std::size_t>(j) * kNeuralStateInDim;
        for (std::size_t i = 0; i < kNeuralStateInDim; ++i) s += static_cast<double>(row[i]) * sc.stateIn[i];
        sc.hState[static_cast<std::size_t>(j)] = static_cast<float>(std::tanh(s));
    }

    const float* whs = params.data() + kOffWhs;
    const float* ba = params.data() + kOffBa;
    for (int k = 0; k < kNeuralActionHidden; ++k) {
        double s = ba[k];
        const float* row = whs + static_cast<std::size_t>(k) * kNeuralStateHidden;
        for (int j = 0; j < kNeuralStateHidden; ++j) s += static_cast<double>(row[j]) * sc.hState[static_cast<std::size_t>(j)];
        sc.projState[static_cast<std::size_t>(k)] = static_cast<float>(s);
    }
    return sc;
}

float NeuralPolicy::scoreAction(const NeuralStateCache& sc, const float* ax24, int cardSlot) const {
    std::array<float, kNeuralActionHidden> dummy;
    return scoreActionWithAct(sc, ax24, cardSlot, dummy);
}

float NeuralPolicy::scoreActionWithAct(const NeuralStateCache& sc, const float* ax24, int cardSlot,
                                        std::array<float, kNeuralActionHidden>& outHAct) const {
    if (!ready()) return 0.0f;
    float actIn[kNeuralActionInDim];
    std::copy_n(ax24, kNeuralActionInputs, actIn);
    if (cardSlot >= 0 && cardSlot < kNeuralCardSlots) {
        const float* emb = params.data() + kOffEAct + static_cast<std::size_t>(cardSlot) * kNeuralActionEmbedDim;
        std::copy_n(emb, kNeuralActionEmbedDim, actIn + kNeuralActionInputs);
    } else {
        std::fill(actIn + kNeuralActionInputs, actIn + kNeuralActionInDim, 0.0f);
    }

    const float* wha = params.data() + kOffWha;
    const float* wout = params.data() + kOffWout;
    double out = params[kOffBout];
    for (int k = 0; k < kNeuralActionHidden; ++k) {
        double s = sc.projState[static_cast<std::size_t>(k)];
        const float* row = wha + static_cast<std::size_t>(k) * kNeuralActionInDim;
        for (std::size_t i = 0; i < kNeuralActionInDim; ++i) s += static_cast<double>(row[i]) * actIn[i];
        const float ha = static_cast<float>(std::tanh(s));
        outHAct[static_cast<std::size_t>(k)] = ha;
        out += static_cast<double>(wout[k]) * ha;
    }
    return static_cast<float>(out);
}

void NeuralPolicy::backwardDecision(const NeuralStateCache& sc,
                                    const float* axAll,
                                    const int* cardSlots,
                                    const float* dLogits,
                                    std::size_t n,
                                    std::vector<float>& grad) const {
    if (!ready() || n == 0) return;
    std::array<double, kNeuralStateHidden> dhState{};

    const float* eAct = params.data() + kOffEAct;
    const float* whs = params.data() + kOffWhs;
    const float* wout = params.data() + kOffWout;

    float* gEAct = grad.data() + kOffEAct;
    float* gWhs = grad.data() + kOffWhs;
    float* gWha = grad.data() + kOffWha;
    float* gBa = grad.data() + kOffBa;
    float* gWout = grad.data() + kOffWout;
    float* gBout = grad.data() + kOffBout;

    std::array<float, kNeuralActionHidden> hAct{};
    float actIn[kNeuralActionInDim];

    for (std::size_t c = 0; c < n; ++c) {
        const double dL = static_cast<double>(dLogits[c]);
        if (std::fabs(dL) < 1e-7) continue;

        const float* ax = axAll + c * kNeuralActionInputs;
        const int slot = cardSlots[c];
        scoreActionWithAct(sc, ax, slot, hAct);

        std::copy_n(ax, kNeuralActionInputs, actIn);
        if (slot >= 0 && slot < kNeuralCardSlots) {
            std::copy_n(eAct + static_cast<std::size_t>(slot) * kNeuralActionEmbedDim, kNeuralActionEmbedDim, actIn + kNeuralActionInputs);
        } else {
            std::fill(actIn + kNeuralActionInputs, actIn + kNeuralActionInDim, 0.0f);
        }

        *gBout += static_cast<float>(dL);
        for (int k = 0; k < kNeuralActionHidden; ++k) {
            const float ha = hAct[static_cast<std::size_t>(k)];
            gWout[k] += static_cast<float>(dL * ha);
            const double dPre = dL * static_cast<double>(wout[k]) * (1.0 - static_cast<double>(ha) * ha);
            if (std::fabs(dPre) < 1e-9) continue;

            gBa[k] += static_cast<float>(dPre);
            float* gWhaRow = gWha + static_cast<std::size_t>(k) * kNeuralActionInDim;
            for (std::size_t i = 0; i < kNeuralActionInDim; ++i) gWhaRow[i] += static_cast<float>(dPre * actIn[i]);

            if (slot >= 0 && slot < kNeuralCardSlots) {
                float* gEmb = gEAct + static_cast<std::size_t>(slot) * kNeuralActionEmbedDim;
                for (int d = 0; d < kNeuralActionEmbedDim; ++d) {
                    gEmb[d] += static_cast<float>(dPre * params[kOffWha + static_cast<std::size_t>(k) * kNeuralActionInDim + static_cast<std::size_t>(kNeuralActionInputs + d)]);
                }
            }

            float* gWhsRow = gWhs + static_cast<std::size_t>(k) * kNeuralStateHidden;
            const float* whsRow = whs + static_cast<std::size_t>(k) * kNeuralStateHidden;
            for (int j = 0; j < kNeuralStateHidden; ++j) {
                gWhsRow[j] += static_cast<float>(dPre * sc.hState[static_cast<std::size_t>(j)]);
                dhState[static_cast<std::size_t>(j)] += dPre * static_cast<double>(whsRow[j]);
            }
        }
    }

    // State tower backward pass ONCE for all candidates
    float* gEState = grad.data() + kOffEState;
    float* gWs = grad.data() + kOffWs;
    float* gBs = grad.data() + kOffBs;

    std::array<double, kNeuralStateEmbedDim> dEmbed{};
    for (int j = 0; j < kNeuralStateHidden; ++j) {
        const float hs = sc.hState[static_cast<std::size_t>(j)];
        const double dPre = dhState[static_cast<std::size_t>(j)] * (1.0 - static_cast<double>(hs) * hs);
        if (std::fabs(dPre) < 1e-9) continue;
        gBs[j] += static_cast<float>(dPre);
        float* gWsRow = gWs + static_cast<std::size_t>(j) * kNeuralStateInDim;
        for (std::size_t i = 0; i < kNeuralStateInDim; ++i) {
            gWsRow[i] += static_cast<float>(dPre * sc.stateIn[i]);
        }
        const float* wsRow = params.data() + kOffWs + static_cast<std::size_t>(j) * kNeuralStateInDim;
        for (int d = 0; d < kNeuralStateEmbedDim; ++d) {
            dEmbed[static_cast<std::size_t>(d)] += dPre * static_cast<double>(wsRow[kNeuralStateInputs + d]);
        }
    }

    for (const std::uint16_t slot : sc.stateCards.slot) {
        if (slot == 0xFFFF) break;
        float* gSlot = gEState + static_cast<std::size_t>(slot) * kNeuralStateEmbedDim;
        for (int d = 0; d < kNeuralStateEmbedDim; ++d) gSlot[d] += static_cast<float>(dEmbed[static_cast<std::size_t>(d)]);
    }
}

bool NeuralPolicy::load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamsize bytes = in.tellg();
    if (bytes != static_cast<std::streamsize>(kNeuralParamCount * sizeof(float))) return false;
    in.seekg(0);
    std::vector<float> p(kNeuralParamCount);
    in.read(reinterpret_cast<char*>(p.data()), bytes);
    if (!in) return false;
    params = std::move(p);
    return true;
}

bool NeuralPolicy::save(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::binary);
    if (!out || !ready()) return false;
    out.write(reinterpret_cast<const char*>(params.data()), static_cast<std::streamsize>(params.size() * sizeof(float)));
    return static_cast<bool>(out);
}

} // namespace cw
