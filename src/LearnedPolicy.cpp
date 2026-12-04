#include "LearnedPolicy.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>

#include "Ability.hpp"
#include "NeuralPolicy.hpp"
#include "Scripted.hpp"

namespace cw {

namespace {

#include "PolicyWeights.inc"

std::size_t us(int i) { return static_cast<std::size_t>(i); }

class Feat {
public:
    explicit Feat(std::vector<PolicyFeature>& out) : out_(out) {}
    void add(std::initializer_list<int> parts, float value = 1.0f) {
        std::uint32_t h = 2166136261u;
        for (const int p : parts) {
            h ^= static_cast<std::uint32_t>(p) + 0x9e3779b9u;
            h *= 16777619u;
            h ^= h >> 13;
        }
        out_.push_back({h % static_cast<std::uint32_t>(kPolicyDim), value});
    }

private:
    std::vector<PolicyFeature>& out_;
};

int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

int cardTypeCode(const Card& c) {
    switch (c.type) {
        case CardType::Creature: return 0;
        case CardType::Spell: return 1;
        case CardType::Building: return 2;
        case CardType::Teamwork: return 3;
        default: return 4;
    }
}

bool hasFloop(const Card& c) { return scriptedHasFloop(c.id) || (c.program && c.program->activated); }
bool hasAbility(const Card& c) {
    if (isScriptedCard(c.id)) return true;
    return c.program && (c.program->activated || !c.program->triggers.empty() || !c.program->mods.empty() || !c.program->auras.empty() || !c.program->spell.empty());
}

// How a target looks: 0 own player, 1 other player, 2 landscape, 3 building, 4 own creature, 5 opposing creature (+ its stats when it is a creature)
void targetFeatures(Feat& f, const Game& g, int self, const Target& t, int salt, int cardId) {
    int code;
    if (t.isPlayer) code = t.side == self ? 0 : 1;
    else if (t.isLandscape) code = 2;
    else if (t.isBuilding) code = 3;
    else code = (t.side == self || g.teammates(t.side, self)) ? 4 : 5;
    f.add({100 + salt, code});
    f.add({101 + salt, code, cardId});
    if (code >= 4 && t.side >= 0 && t.side < g.playerCount() && t.lane >= 0 && t.lane < config::kLaneCount) {
        const Lane& l = g.player(t.side).lanes[us(t.lane)];
        if (l.creature) {
            const int life = g.effectiveDefense(t.side, t.lane) - l.damage;
            const int atk = g.effectiveAttack(t.side, t.lane);
            f.add({102 + salt, code, clampi(life, 0, 9)});
            f.add({103 + salt, code, clampi(atk, 0, 9)});
            f.add({104 + salt, code, l.exhausted ? 1 : 0, clampi(life, 0, 5)});
            f.add({105 + salt, code, cardId, clampi(life, 0, 6)});
        }
    }
}

} // namespace

void policyFeatures(const Game& g, int self, const Command& cmd, bool isPlain, int rank, std::vector<PolicyFeature>& out) {
    out.clear();
    Feat f(out);
    const Player& me = g.player(self);
    const int opp = g.opposingLane(self, 0).side;
    const Player& op = g.player(opp);
    const int a = clampi(g.actionsLeft(), 0, 3);
    const int hpDiff = clampi((me.hp - op.hp) / 4, -6, 6);
    const int turnB = std::min(g.turnNumber() / 3, 8);
    const int handB = std::min<int>(static_cast<int>(me.hand.size()), 9);
    int ready = 0, myCreatures = 0, oppCreatures = 0, freeLanes = 0;
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = me.lanes[us(i)];
        if (l.creature) { ++myCreatures; if (!l.exhausted) ++ready; }
        else if (!l.frozen) ++freeLanes;
        if (op.lanes[us(i)].creature) ++oppCreatures;
    }
    const int kind = static_cast<int>(cmd.kind);
    f.add({1, kind});
    f.add({2, kind, a});
    f.add({3, kind, hpDiff});
    f.add({4, kind, turnB});
    f.add({5, kind, handB});
    f.add({6, kind, myCreatures, oppCreatures});
    f.add({7, std::min(rank, 12)});
    if (isPlain) {
        f.add({8});
        f.add({9, kind});
        f.add({10, kind, a});
        f.add({11, kind, std::min(rank, 3)});
    }

    switch (cmd.kind) {
        case Command::Kind::Play: {
            if (cmd.a < 0 || cmd.a >= static_cast<int>(me.hand.size())) break;
            const Card& c = me.hand[us(cmd.a)];
            const int T = cardTypeCode(c);
            const int cost = clampi(g.effectiveCost(self, cmd.a), 0, 6);
            f.add({20, T});
            f.add({21, T, cost});
            f.add({22, T, cost, a});
            f.add({23, T, cost == g.actionsLeft() ? 1 : 0});
            f.add({24, c.id});
            f.add({25, c.id, a});
            f.add({26, c.id, oppCreatures > 0 ? 1 : 0, freeLanes > 0 ? 1 : 0});
            f.add({27, T, handB});
            f.add({28, T, freeLanes, myCreatures});
            f.add({29, T, oppCreatures});
            f.add({30, T, turnB});
            f.add({31, T, hpDiff});
            f.add({32, T, isScriptedCard(c.id) ? 1 : 0, hasFloop(c) ? 1 : 0, hasAbility(c) ? 1 : 0});
            f.add({33, T, static_cast<int>(c.landscape)});
            const int atk = c.attack.value_or(0), def = c.defense.value_or(0);
            if (T == 0) {
                f.add({40, clampi(atk, 0, 8), clampi(def, 0, 10)});
                f.add({41, clampi(atk, 0, 8)});
                f.add({42, clampi(def, 0, 10)});
                f.add({43, clampi(atk + def - 2 * cost, -4, 10)});
                f.add({44, clampi(atk + def, 0, 16), a});
            }
            if ((T == 0 || T == 2) && cmd.b >= 0 && cmd.b < config::kLaneCount) {
                const int lane = cmd.b;
                f.add({50, T, lane});
                const LanePosition opos = g.opposingLane(self, lane);
                const Lane& ol = g.player(opos.side).lanes[us(opos.lane)];
                const Lane& ml = me.lanes[us(lane)];
                if (T == 0) {
                    const bool replace = ml.creature.has_value();
                    f.add({51, ol.creature ? 1 : 0, replace ? 1 : 0});
                    if (ol.creature) {
                        const int oppAtk = g.effectiveAttack(opos.side, opos.lane);
                        const int oppLife = g.effectiveDefense(opos.side, opos.lane) - ol.damage;
                        const bool kill = atk >= oppLife, survive = oppAtk < def;
                        f.add({52, kill ? 1 : 0, survive ? 1 : 0});
                        f.add({53, clampi(atk - oppLife, -6, 6), clampi(def - oppAtk, -6, 6)});
                        f.add({54, kill ? 1 : 0, survive ? 1 : 0, ol.exhausted ? 1 : 0});
                        f.add({55, clampi(oppAtk, 0, 8), clampi(def, 0, 10)});
                    } else {
                        f.add({56, clampi(atk, 0, 8)});
                        f.add({57, clampi(atk, 0, 8), a});
                    }
                    if (replace) {
                        const int mineAtk = g.effectiveAttack(self, lane), mineLife = g.effectiveDefense(self, lane) - ml.damage;
                        f.add({58, clampi((atk + def) - (mineAtk + mineLife), -8, 8)});
                        f.add({59, ml.exhausted ? 1 : 0, clampi(mineLife, 0, 6)});
                    }
                } else {
                    f.add({60, ml.building ? 1 : 0, ol.creature ? 1 : 0});
                }
            }
            if (!cmd.targets.empty()) targetFeatures(f, g, self, cmd.targets.front(), 0, c.id);
            break;
        }
        case Command::Kind::Activate: {
            if (cmd.a < 0 || cmd.a >= config::kLaneCount) break;
            const Lane& l = me.lanes[us(cmd.a)];
            const std::optional<Card>& slot = cmd.flag ? l.building : l.creature;
            const int id = slot ? slot->id : -1;
            f.add({70, cmd.flag ? 1 : 0});
            f.add({71, id});
            f.add({72, id, a});
            const LanePosition opos = g.opposingLane(self, cmd.a);
            f.add({73, id, g.player(opos.side).lanes[us(opos.lane)].creature ? 1 : 0});
            if (!cmd.targets.empty()) targetFeatures(f, g, self, cmd.targets.front(), 10, id);
            break;
        }
        case Command::Kind::Hero: {
            const int id = me.hero ? me.hero->id : -1;
            f.add({80, id});
            f.add({81, id, turnB});
            f.add({82, id, static_cast<int>(cmd.targets.size())});
            if (!cmd.targets.empty()) targetFeatures(f, g, self, cmd.targets.front(), 20, id);
            break;
        }
        case Command::Kind::Draw: {
            f.add({90, std::min<int>(static_cast<int>(me.deck.size()) / 3, 12)});
            f.add({91, handB});
            f.add({92, a});
            break;
        }
        case Command::Kind::StartFight: {
            int playable = 0;
            for (int h = 0; h < static_cast<int>(me.hand.size()); ++h)
                if (g.effectiveCost(self, h) <= g.actionsLeft() && isPlayableType(me.hand[us(h)].type)) ++playable;
            f.add({95, std::min(playable, 5)});
            f.add({96, a, handB});
            f.add({97, ready});
            f.add({98, playable > 0 ? 1 : 0, freeLanes > 0 ? 1 : 0, a});
            break;
        }
        case Command::Kind::Fight: {
            if (cmd.a < 0 || cmd.a >= config::kLaneCount) break;
            const int atk = g.effectiveAttack(self, cmd.a);
            const LanePosition opos = g.opposingLane(self, cmd.a);
            const Lane& ol = g.player(opos.side).lanes[us(opos.lane)];
            f.add({110, clampi(atk, 0, 8), ol.creature ? 1 : 0});
            if (ol.creature) {
                const int oppLife = g.effectiveDefense(opos.side, opos.lane) - ol.damage;
                const int oppAtk = g.effectiveAttack(opos.side, opos.lane);
                const int myLife = g.effectiveDefense(self, cmd.a) - me.lanes[us(cmd.a)].damage;
                f.add({111, atk >= oppLife ? 1 : 0, oppAtk >= myLife ? 1 : 0});
            }
            break;
        }
        default:
            break;
    }
}

double PolicyModel::score(const std::vector<PolicyFeature>& features) const {
    if (weights.empty()) return 0.0;
    double s = 0;
    for (const PolicyFeature& x : features) s += static_cast<double>(weights[x.index]) * x.value;
    return s;
}

void PolicyModel::scoreCommands(const Game& game, int self, const std::vector<Command>& cmds, bool firstIsPlain, std::vector<double>& outScores) const {
    outScores.resize(cmds.size());
    if (cmds.empty()) return;
    std::vector<PolicyFeature> feats;
    feats.reserve(64);
    const bool useNeural = neural && neural->ready();
    NeuralStateCache sc;
    float ax[kNeuralActionInputs];
    if (useNeural) sc = neural->prepareState(game, self);
    for (int i = 0; i < static_cast<int>(cmds.size()); ++i) {
        double s = 0.0;
        if (!weights.empty()) {
            policyFeatures(game, self, cmds[us(i)], firstIsPlain && i == 0, i, feats);
            s = score(feats);
        }
        if (useNeural) {
            int cardSlot = -1;
            extractActionFeatures(game, self, cmds[us(i)], firstIsPlain && i == 0, i, ax, cardSlot);
            s += static_cast<double>(neural->scoreAction(sc, ax, cardSlot));
        }
        outScores[us(i)] = s;
    }
}

int PolicyModel::choose(const Game& game, int self, const CommandList& list, std::mt19937* rng, double epsilon) const {
    if (!ready() || list.items.empty()) return -1;
    if (rng && epsilon > 0.0 && std::uniform_real_distribution<double>(0.0, 1.0)(*rng) < epsilon) return static_cast<int>((*rng)() % list.items.size());
    std::vector<double> scores;
    scoreCommands(game, self, list.items, list.hasPlain, scores);
    int best = 0;
    double bestScore = scores[0];
    for (int i = 1; i < static_cast<int>(scores.size()); ++i) {
        if (scores[us(i)] > bestScore) { bestScore = scores[us(i)]; best = i; }
    }
    return best;
}

int PolicyModel::sample(const Game& game, int self, const CommandList& list, std::mt19937& rng, double temperature) const {
    if (!ready() || list.items.empty()) return -1;
    if (list.items.size() == 1) return 0;
    std::vector<double> s;
    scoreCommands(game, self, list.items, list.hasPlain, s);
    const double invT = 1.0 / std::max(1e-3, temperature);
    double best = -1e300;
    for (double& x : s) {
        x *= invT;
        best = std::max(best, x);
    }
    double z = 0;
    for (double& x : s) { x = std::exp(x - best); z += x; }
    double r = std::uniform_real_distribution<double>(0.0, z)(rng);
    for (std::size_t i = 0; i < s.size(); ++i) {
        r -= s[i];
        if (r <= 0) return static_cast<int>(i);
    }
    return static_cast<int>(s.size()) - 1;
}

const PolicyModel& PolicyModel::builtin() {
    static const PolicyModel model = [] {
        PolicyModel m;
        if (kBuiltinCount > 0) {
            m.weights.assign(kPolicyDim, 0.0f);
            for (std::size_t i = 0; i < kBuiltinCount; ++i) m.weights[kBuiltinIndex[i]] = kBuiltinValue[i];
        }
        return m;
    }();
    return model;
}

namespace {
std::mutex g_activePolicyMutex;
std::shared_ptr<const PolicyModel> g_activePolicy;
} // namespace

std::shared_ptr<const PolicyModel> PolicyModel::activeShared() {
    std::lock_guard<std::mutex> lock(g_activePolicyMutex);
    if (!g_activePolicy) g_activePolicy = std::make_shared<PolicyModel>(builtin());
    return g_activePolicy;
}

void PolicyModel::setActive(PolicyModel model) {
    std::lock_guard<std::mutex> lock(g_activePolicyMutex);
    g_activePolicy = std::make_shared<PolicyModel>(std::move(model));
}

bool PolicyModel::load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::vector<float> w(kPolicyDim);
    in.read(reinterpret_cast<char*>(w.data()), static_cast<std::streamsize>(kPolicyDim * sizeof(float)));
    if (!in) return false;
    weights = std::move(w);
    return true;
}

bool PolicyModel::save(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::binary);
    if (!out || weights.size() != kPolicyDim) return false;
    out.write(reinterpret_cast<const char*>(weights.data()), static_cast<std::streamsize>(kPolicyDim * sizeof(float)));
    return static_cast<bool>(out);
}

} // namespace cw
