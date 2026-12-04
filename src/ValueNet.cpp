#include "ValueNet.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <mutex>

namespace cw {

namespace {

#include "ValueWeights.inc"

std::size_t us(int i) { return static_cast<std::size_t>(i); }

} // namespace

void valueFeatures(const Game& g, int self, float* out) {
    std::fill(out, out + kValueInputs, 0.0f);
    const Player& me = g.player(self);
    // the opponents: everybody who is not on our team and still plays
    std::vector<int> foes;
    for (int s = 0; s < g.playerCount(); ++s)
        if (s != self && !g.teammates(s, self) && g.alive(s)) foes.push_back(s);
    if (foes.empty()) foes.push_back(g.opposingLane(self, 0).side);
    const double nf = static_cast<double>(foes.size());

    double hpFoe = 0, oppHand = 0, oppDeck = 0, oppDiscard = 0, oppBuildings = 0, oppFrozen = 0, oppHero = 0;
    for (const int s : foes) {
        const Player& o = g.player(s);
        hpFoe += o.hp;
        oppHand += static_cast<double>(o.hand.size());
        oppDeck += static_cast<double>(o.deck.size());
        oppDiscard += static_cast<double>(o.discard.size());
        oppHero += o.hero ? 1 : 0;
        for (const Lane& l : o.lanes) {
            oppBuildings += l.building ? 1 : 0;
            oppFrozen += l.frozen ? 1 : 0;
        }
    }
    hpFoe /= nf;

    double myCount = 0, oppCount = 0, myAtk = 0, myLife = 0, oppAtk = 0, oppLife = 0, myUnopposed = 0, oppUnopposed = 0;
    double myKills = 0, oppKills = 0, mutual = 0, myEmpty = 0, oppEmpty = 0, myReady = 0, oppReady = 0, myBuildings = 0, myFrozen = 0;
    double myBestAtk = 0, oppBestAtk = 0, myBestLife = 0, oppBestLife = 0, myDamaged = 0, oppDamaged = 0;
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& ml = me.lanes[us(i)];
        const LanePosition op = g.opposingLane(self, i);
        const Lane& ol = g.player(op.side).lanes[us(op.lane)];
        myBuildings += ml.building ? 1 : 0;
        myFrozen += ml.frozen ? 1 : 0;
        const bool mine = ml.creature.has_value(), theirs = ol.creature.has_value();
        double a = 0, l = 0, oa = 0, olf = 0;
        if (mine) {
            a = g.effectiveAttack(self, i);
            l = std::max(0, g.effectiveDefense(self, i) - ml.damage);
            ++myCount;
            myAtk += a;
            myLife += l;
            myReady += ml.exhausted ? 0 : 1;
            myBestAtk = std::max(myBestAtk, a);
            myBestLife = std::max(myBestLife, l);
            myDamaged += ml.damage > 0 ? 1 : 0;
        } else if (!ml.frozen) {
            ++myEmpty;
        }
        if (theirs) {
            oa = g.effectiveAttack(op.side, op.lane);
            olf = std::max(0, g.effectiveDefense(op.side, op.lane) - ol.damage);
            ++oppCount;
            oppAtk += oa;
            oppLife += olf;
            oppReady += ol.exhausted ? 0 : 1;
            oppBestAtk = std::max(oppBestAtk, oa);
            oppBestLife = std::max(oppBestLife, olf);
            oppDamaged += ol.damage > 0 ? 1 : 0;
        } else if (!ol.frozen) {
            ++oppEmpty;
        }
        if (mine && !theirs) myUnopposed += a;
        if (theirs && !mine) oppUnopposed += oa;
        if (mine && theirs) {
            const bool k = a >= olf, ok = oa >= l;
            myKills += k ? 1 : 0;
            oppKills += ok ? 1 : 0;
            mutual += (k && ok) ? 1 : 0;
        }
    }
    int creaturesInHand = 0, spellsInHand = 0;
    double atkInHand = 0;
    for (const Card& c : me.hand) {
        if (c.type == CardType::Creature) { ++creaturesInHand; atkInHand += c.attack.value_or(0); }
        else if (c.type == CardType::Spell) ++spellsInHand;
    }
    const bool myTurn = g.activePlayer() == self;
    int k = 0;
    auto put = [&](double v) { out[k++] = static_cast<float>(v); };
    put(me.hp / 25.0);
    put(hpFoe / 25.0);
    put((me.hp - hpFoe) / 25.0);
    put(myCount / 4.0);
    put(oppCount / 4.0);
    put(myAtk / 16.0);
    put(myLife / 24.0);
    put(oppAtk / 16.0);
    put(oppLife / 24.0);
    put(myUnopposed / 12.0);
    put(oppUnopposed / 12.0);
    put(myKills / 4.0);
    put(oppKills / 4.0);
    put(mutual / 4.0);
    put(myEmpty / 4.0);
    put(oppEmpty / 4.0);
    put(myReady / 4.0);
    put(oppReady / 4.0);
    put(static_cast<double>(me.hand.size()) / 8.0);
    put(oppHand / nf / 8.0);
    put(static_cast<double>(me.deck.size()) / 30.0);
    put(oppDeck / nf / 30.0);
    put(static_cast<double>(me.discard.size()) / 20.0);
    put(oppDiscard / nf / 20.0);
    put(myTurn ? 1.0 : 0.0);
    put(myTurn && g.phase() == Phase::Main ? 1.0 : 0.0);
    put(myTurn && g.phase() == Phase::Fight ? 1.0 : 0.0);
    put(myTurn ? g.actionsLeft() / 3.0 : 0.0);
    put(myBuildings / 4.0);
    put(oppBuildings / nf / 4.0);
    put(myFrozen / 4.0);
    put(oppFrozen / nf / 4.0);
    put(g.turnNumber() / 20.0);
    put(me.hero ? 1.0 : 0.0);
    put(oppHero / nf);
    put(creaturesInHand / 6.0);
    put(spellsInHand / 6.0);
    put(atkInHand / 20.0);
    put(myBestAtk / 4.0);
    put(oppBestAtk / 4.0);
    put(myBestLife / 6.0);
    put(oppBestLife / 6.0);
    put(myDamaged / 4.0);
    put(oppDamaged / 4.0);
}

void valueFeaturesEx(const Game& g, int self, float* out) {
    valueFeatures(g, self, out);
    const Player& me = g.player(self);
    std::vector<int> foes;
    for (int s = 0; s < g.playerCount(); ++s)
        if (s != self && !g.teammates(s, self) && g.alive(s)) foes.push_back(s);
    if (foes.empty()) foes.push_back(g.opposingLane(self, 0).side);
    const double nf = static_cast<double>(foes.size());

    double hpFoe = 0, oppDeck = 0, oppBuildings = 0, oppFrozen = 0;
    for (const int s : foes) {
        const Player& o = g.player(s);
        hpFoe += o.hp;
        oppDeck += static_cast<double>(o.deck.size());
        for (const Lane& l : o.lanes) {
            oppBuildings += l.building ? 1 : 0;
            oppFrozen += l.frozen ? 1 : 0;
        }
    }
    hpFoe /= nf;
    oppDeck /= nf;

    double myUnopp = 0, oppUnopp = 0, myCount = 0, oppCount = 0;
    double myAtk = 0, oppAtk = 0, myLife = 0, oppLife = 0;
    double myReady = 0, oppReady = 0, myBuildings = 0, myFrozen = 0;
    std::array<double, config::kLaneCount> laneSwing{}, laneCtrl{};
    std::array<bool, 6> myLands{}, oppLands{};

    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& ml = me.lanes[us(i)];
        const LanePosition op = g.opposingLane(self, i);
        const Lane& ol = g.player(op.side).lanes[us(op.lane)];
        const int mlId = ml.faceDown ? -1 : static_cast<int>(me.landscapes[us(i)]);
        const int olId = ol.faceDown ? -1 : static_cast<int>(g.player(op.side).landscapes[us(op.lane)]);
        if (mlId >= 0 && mlId < 6) myLands[us(mlId)] = true;
        if (olId >= 0 && olId < 6) oppLands[us(olId)] = true;
        myBuildings += ml.building ? 1 : 0;
        myFrozen += ml.frozen ? 1 : 0;

        const bool mine = ml.creature.has_value(), theirs = ol.creature.has_value();
        double a = 0, l = 0, oa = 0, olf = 0;
        if (mine) {
            a = g.effectiveAttack(self, i);
            l = std::max(0, g.effectiveDefense(self, i) - ml.damage);
            ++myCount;
            myAtk += a;
            myLife += l;
            if (!ml.exhausted) ++myReady;
        }
        if (theirs) {
            oa = g.effectiveAttack(op.side, op.lane);
            olf = std::max(0, g.effectiveDefense(op.side, op.lane) - ol.damage);
            ++oppCount;
            oppAtk += oa;
            oppLife += olf;
            if (!ol.exhausted) ++oppReady;
        }
        if (mine && !theirs) {
            myUnopp += a;
            laneSwing[us(i)] = a / 10.0;
            laneCtrl[us(i)] = 1.0;
        } else if (theirs && !mine) {
            oppUnopp += oa;
            laneSwing[us(i)] = -oa / 10.0;
            laneCtrl[us(i)] = -1.0;
        } else if (mine && theirs) {
            const bool k = a >= olf, ok = oa >= l;
            laneSwing[us(i)] = ((a - oa) + (l - olf)) / 16.0;
            laneCtrl[us(i)] = (k && !ok) ? 0.6 : ((!k && ok) ? -0.6 : 0.0);
        }
    }

    int playable = 0;
    double costSum = 0;
    const int budget = (g.activePlayer() == self) ? g.actionsLeft() : 2;
    for (int h = 0; h < static_cast<int>(me.hand.size()); ++h) {
        const int c = g.effectiveCost(self, h);
        costSum += c;
        if (c <= budget && isPlayableType(me.hand[us(h)].type)) ++playable;
    }
    int myLandDiv = 0, oppLandDiv = 0;
    for (int t = 0; t < 6; ++t) {
        if (myLands[us(t)]) ++myLandDiv;
        if (oppLands[us(t)]) ++oppLandDiv;
    }

    int k = kValueInputs;
    auto put = [&](double v) { out[k++] = static_cast<float>(v); };
    put((myUnopp - hpFoe) / 25.0);
    put((oppUnopp - me.hp) / 25.0);
    put(hpFoe <= 6.0 ? 1.0 : 0.0);
    put(me.hp <= 6 ? 1.0 : 0.0);
    for (int i = 0; i < config::kLaneCount; ++i) put(laneSwing[us(i)]);
    for (int i = 0; i < config::kLaneCount; ++i) put(laneCtrl[us(i)]);
    put((myCount - oppCount) / 4.0);
    put((myAtk - oppAtk) / 16.0);
    put((myLife - oppLife) / 24.0);
    put((myReady - oppReady) / 4.0);
    put(static_cast<double>(playable) / 4.0);
    put(me.hand.empty() ? 0.0 : (costSum / static_cast<double>(me.hand.size())) / 3.0);
    put(me.deck.size() <= 4 ? 1.0 : 0.0);
    put(oppDeck <= 4.0 ? 1.0 : 0.0);
    put(static_cast<double>(myLandDiv) / 5.0);
    put(static_cast<double>(oppLandDiv) / 5.0);
    put((myBuildings - oppBuildings) / 4.0);
    put((oppFrozen - myFrozen) / 4.0);
}

void valueCards(const Game& g, int self, ValueCards& out) {
    out = ValueCards{};
    int n = 0;
    auto add = [&](int group, const Card& c) {
        if (n < kValueMaxActive) out.slot[us(n++)] = static_cast<std::uint16_t>(group * kValueCardSlots + ((c.id % kValueCardSlots) + kValueCardSlots) % kValueCardSlots);
    };
    const Player& me = g.player(self);
    for (const Lane& l : me.lanes) {
        if (l.creature) add(0, *l.creature);
        if (l.building) add(2, *l.building);
    }
    for (const Card& c : me.hand) add(4, c);
    if (me.hero) add(5, *me.hero);
    for (int s = 0; s < g.playerCount(); ++s) {
        if (s == self || g.teammates(s, self) || !g.alive(s)) continue;
        const Player& o = g.player(s);
        for (const Lane& l : o.lanes) {
            if (l.creature) add(1, *l.creature);
            if (l.building) add(3, *l.building);
        }
        if (o.hero) add(6, *o.hero);
    }
}

int ValueNet::inputDim() const {
    const std::size_t s = params.size();
    if (s > static_cast<std::size_t>(kValueSparse) + 1) {
        const std::size_t d = s - 1 - static_cast<std::size_t>(kValueSparse);
        if (d % (kValueInputs + 2) == 0) return kValueInputs;
        if (d % (kValueExInputs + 2) == 0) return kValueExInputs;
    }
    if (s > 1) {
        const std::size_t d = s - 1;
        if (d % (kValueInputs + 2) == 0) return kValueInputs;
        if (d % (kValueExInputs + 2) == 0) return kValueExInputs;
    }
    return kValueInputs;
}

int ValueNet::hidden() const {
    const std::size_t s = params.size();
    if (s > static_cast<std::size_t>(kValueSparse) + 1) {
        const std::size_t d = s - 1 - static_cast<std::size_t>(kValueSparse);
        if (d % (kValueInputs + 2) == 0) return static_cast<int>(d / (kValueInputs + 2));
        if (d % (kValueExInputs + 2) == 0) return static_cast<int>(d / (kValueExInputs + 2));
    }
    if (s > 1) {
        const std::size_t d = s - 1;
        if (d % (kValueInputs + 2) == 0) return static_cast<int>(d / (kValueInputs + 2));
        if (d % (kValueExInputs + 2) == 0) return static_cast<int>(d / (kValueExInputs + 2));
    }
    return 0;
}

bool ValueNet::hasCards() const {
    const int h = hidden();
    const int inDim = inputDim();
    return h > 0 && params.size() == paramCount(h, true, inDim);
}

double ValueNet::predict(const float* x, const ValueCards& cards) const {
    const int hid = hidden();
    if (hid <= 0) return 0.5;
    const int inDim = inputDim();
    const float* w1 = params.data();
    const float* b1 = w1 + static_cast<std::size_t>(hid) * inDim;
    const float* w2 = b1 + hid;
    const float* sparse = w2 + hid + 1;
    double out = w2[hid];
    for (int h = 0; h < hid; ++h) {
        double s = b1[h];
        const float* row = w1 + static_cast<std::size_t>(h) * inDim;
        for (int i = 0; i < inDim; ++i) s += static_cast<double>(row[i]) * x[i];
        out += static_cast<double>(w2[h]) * std::tanh(s);
    }
    if (hasCards()) {
        for (const std::uint16_t slot : cards.slot) {
            if (slot == 0xFFFF) break;
            out += sparse[slot];
        }
    }
    return 1.0 / (1.0 + std::exp(-out));
}

double ValueNet::value(const Game& game, int self) const {
    const int inDim = inputDim();
    float x[kValueExInputs];
    if (inDim == kValueExInputs) valueFeaturesEx(game, self, x);
    else valueFeatures(game, self, x);
    ValueCards cards;
    if (hasCards()) valueCards(game, self, cards);
    return predict(x, cards);
}

const ValueNet& ValueNet::builtin() {
    static const ValueNet net = [] {
        ValueNet n;
        if (kBuiltinValueCount > 1) n.params.assign(kBuiltinValueParams, kBuiltinValueParams + kBuiltinValueCount);
        if (!n.ready()) n.params.clear();
        return n;
    }();
    return net;
}

namespace {
std::mutex g_activeValueMutex;
std::shared_ptr<const ValueNet> g_activeValue;
} // namespace

std::shared_ptr<const ValueNet> ValueNet::activeShared() {
    std::lock_guard<std::mutex> lock(g_activeValueMutex);
    if (!g_activeValue) g_activeValue = std::make_shared<ValueNet>(builtin());
    return g_activeValue;
}

void ValueNet::setActive(ValueNet net) {
    std::lock_guard<std::mutex> lock(g_activeValueMutex);
    g_activeValue = std::make_shared<ValueNet>(std::move(net));
}

bool ValueNet::load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamsize bytes = in.tellg();
    if (bytes <= 0 || bytes % static_cast<std::streamsize>(sizeof(float)) != 0) return false;
    in.seekg(0);
    std::vector<float> p(static_cast<std::size_t>(bytes) / sizeof(float));
    in.read(reinterpret_cast<char*>(p.data()), bytes);
    if (!in) return false;
    ValueNet candidate;
    candidate.params = std::move(p);
    if (!candidate.ready()) return false;
    params = std::move(candidate.params);
    return true;
}

bool ValueNet::save(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::binary);
    if (!out || !ready()) return false;
    out.write(reinterpret_cast<const char*>(params.data()), static_cast<std::streamsize>(params.size() * sizeof(float)));
    return static_cast<bool>(out);
}

} // namespace cw
