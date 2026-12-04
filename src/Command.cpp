#include "Command.hpp"

#include <nlohmann/json.hpp>

namespace cw {

using json = nlohmann::json;

Command Command::play(int hand, int lane, std::vector<Target> t) {
    Command c;
    c.kind = Kind::Play;
    c.a = hand;
    c.b = lane;
    c.targets = std::move(t);
    return c;
}
Command Command::activate(int lane, bool building, std::vector<Target> t) {
    Command c;
    c.kind = Kind::Activate;
    c.a = lane;
    c.flag = building;
    c.targets = std::move(t);
    return c;
}
Command Command::hero(std::vector<Target> t) {
    Command c;
    c.kind = Kind::Hero;
    c.targets = std::move(t);
    return c;
}
Command Command::draw(int actions) {
    Command c;
    c.kind = Kind::Draw;
    c.a = actions;
    return c;
}
Command Command::thaw(int lane, std::vector<int> handIndices) {
    Command c;
    c.kind = Kind::Thaw;
    c.a = lane;
    c.list = std::move(handIndices);
    return c;
}
Command Command::discard(int hand) {
    Command c;
    c.kind = Kind::Discard;
    c.a = hand;
    return c;
}
Command Command::decline() {
    Command c;
    c.kind = Kind::Decline;
    return c;
}
Command Command::chooseLandscape(int lane) {
    Command c;
    c.kind = Kind::ChooseLandscape;
    c.a = lane;
    return c;
}
Command Command::startFight() {
    Command c;
    c.kind = Kind::StartFight;
    return c;
}
Command Command::fight(int lane) {
    Command c;
    c.kind = Kind::Fight;
    c.a = lane;
    return c;
}
Command Command::endTurn() {
    Command c;
    c.kind = Kind::EndTurn;
    return c;
}
Command Command::mulligan(int player) {
    Command c;
    c.kind = Kind::Mulligan;
    c.a = player;
    return c;
}
Command Command::keep(int player) {
    Command c;
    c.kind = Kind::Keep;
    c.a = player;
    return c;
}
Command Command::forfeit(int player) {
    Command c;
    c.kind = Kind::Forfeit;
    c.a = player;
    return c;
}

Command Command::reveal() {
    Command c;
    c.kind = Kind::Reveal;
    return c;
}
Command Command::playRevealed(int lane, std::vector<Target> t) {
    Command c;
    c.kind = Kind::PlayRevealed;
    c.a = lane;
    c.targets = std::move(t);
    return c;
}

Command Command::pick(int index) {
    Command c;
    c.kind = Kind::Pick;
    c.a = index;
    return c;
}

ActionResult applyCommand(Game& g, const Command& c) {
    using K = Command::Kind;
    switch (c.kind) {
        case K::Play: return g.playCardWithTargets(c.a, c.b, c.targets);
        case K::Activate: return g.activateWithTargets(c.a, c.flag, c.targets);
        case K::Hero: return g.useHero(c.targets);
        case K::Draw: return g.drawWithActions(c.a);
        case K::Thaw: return g.thaw(c.a, c.list);
        case K::Discard: return g.chooseDiscard(c.a);
        case K::Decline: return g.declineChoice();
        case K::ChooseLandscape: return g.chooseLandscape(c.a);
        case K::StartFight: return g.startFight();
        case K::Fight: return g.fightWith(c.a);
        case K::EndTurn: return g.endTurn();
        case K::Mulligan: return g.mulligan(c.a);
        case K::Keep: return {g.alive(c.a), g.alive(c.a) ? "ok" : "jogador inválido"};
        case K::Forfeit: return g.forfeit(c.a);
        case K::Reveal: return g.acceptReveal();
        case K::PlayRevealed: return g.playRevealed(c.a, c.targets);
        case K::Pick: return g.pick(c.a);
    }
    return {false, "comando desconhecido"};
}

int commandActor(const Game& g, const Command& c) {
    using K = Command::Kind;
    switch (c.kind) {
        case K::Mulligan:
        case K::Keep:
        case K::Forfeit: return c.a;
        case K::Discard:
        case K::Decline:
        case K::ChooseLandscape:
        case K::Reveal:
        case K::PlayRevealed:
        case K::Pick:
            if (const PendingChoice* p = g.pendingChoice()) return p->player;
            return g.activePlayer();
        default: return g.activePlayer();
    }
}

namespace {

json targetJson(const Target& t) { return json::array({t.side, t.lane, t.isPlayer ? 1 : 0, t.isLandscape ? 1 : 0, t.isBuilding ? 1 : 0}); }

} // namespace

std::string encodeCommand(const Command& c) {
    json j;
    j["k"] = static_cast<int>(c.kind);
    j["a"] = c.a;
    j["b"] = c.b;
    j["f"] = c.flag ? 1 : 0;
    json ts = json::array();
    for (const Target& t : c.targets) ts.push_back(targetJson(t));
    j["t"] = ts;
    j["l"] = c.list;
    return j.dump();
}

std::optional<Command> decodeCommand(const std::string& text) {
    try {
        const json j = json::parse(text);
        Command c;
        const int k = j.at("k").get<int>();
        if (k < 0 || k > static_cast<int>(Command::Kind::Pick)) return std::nullopt;
        c.kind = static_cast<Command::Kind>(k);
        c.a = j.at("a").get<int>();
        c.b = j.at("b").get<int>();
        c.flag = j.at("f").get<int>() != 0;
        for (const auto& t : j.at("t")) {
            if (!t.is_array() || t.size() != 5) return std::nullopt;
            Target x;
            x.side = t[0].get<int>();
            x.lane = t[1].get<int>();
            x.isPlayer = t[2].get<int>() != 0;
            x.isLandscape = t[3].get<int>() != 0;
            x.isBuilding = t[4].get<int>() != 0;
            c.targets.push_back(x);
        }
        if (c.targets.size() > 8) return std::nullopt;
        c.list = j.at("l").get<std::vector<int>>();
        if (c.list.size() > 8) return std::nullopt;
        return c;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

namespace {

struct Hasher {
    std::uint64_t h = 1469598103934665603ULL;
    void add(std::int64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= static_cast<std::uint64_t>((v >> (i * 8)) & 0xFF);
            h *= 1099511628211ULL;
        }
    }
    void card(const Card& c) {
        add(c.id);
        add(c.owner);
        add(static_cast<int>(c.landscape));
        add(c.printedLandscape ? static_cast<int>(*c.printedLandscape) + 1 : 0);
    }
};

} // namespace

std::uint64_t stateHash(const Game& g) {
    Hasher x;
    x.add(static_cast<int>(g.format()));
    x.add(g.playerCount());
    x.add(g.first_);
    x.add(g.options_.seed);
    x.add(g.options_.unrestrictedMulligan);
    x.add(g.started());
    x.add(g.openingRestricted());
    x.add(g.turnEndRequested_);
    x.add(g.endOfTurnDone_);
    x.add(g.turnNumber());
    x.add(g.activePlayer());
    x.add(g.actionsLeft());
    x.add(static_cast<int>(g.phase()));
    x.add(g.winner() ? *g.winner() : -1);
    x.add(g.isDraw() ? 1 : 0);
    x.add(static_cast<std::int64_t>(g.choices_.size()));
    for (const auto& pending : g.choices_) {
        x.add(static_cast<int>(pending.kind));
        x.add(pending.player);
        x.add(pending.count);
        x.add(pending.onlyType ? static_cast<int>(*pending.onlyType) : -1);
        x.add(static_cast<int>(pending.then));
        x.add(pending.srcSide);
        x.add(pending.srcLane);
        x.add(pending.amount);
        x.add(pending.discardedAny);
        x.add(pending.deckOwner);
        x.add(pending.revealId);
        x.add(pending.excludedType ? static_cast<int>(*pending.excludedType) : -1);
        x.add(pending.makeRainbow);
        x.add(pending.revealed ? pending.revealed->id : -1);
        x.add(static_cast<std::int64_t>(pending.options.size()));
        for (const auto& option : pending.options) {
            x.add(option.cardId);
            x.add(option.botScore);
        }
        x.add(pending.optional);
    }
    x.add(g.nextRevealId_);
    for (const auto& [key, value] : g.tags_) {
        for (const unsigned char ch : key) x.add(ch);
        x.add(value);
    }
    for (int s = 0; s < g.playerCount(); ++s) {
        const Player& p = g.player(s);
        x.add(p.hp);
        x.add(p.eliminated);
        x.add(p.mulligansUsed);
        x.add(p.hero ? p.hero->id : -1);
        x.add(p.heroUsedThisTurn ? 1 : 0);
        x.add(p.spellsPlayedThisTurn);
        x.add(p.freeCostOneCredits);
        x.add(p.replacedThisTurn);
        x.add(p.noCombatDamageThisTurn);
        x.card(p.teamwork ? *p.teamwork : Card{});   // the Teamwork card in front of the player (a blank card when none)
        x.add(p.drawnThisTurn);
        x.add(p.creaturesPlayedThisTurn);
        x.add(p.maxCreatureCostThisTurn);
        x.add(static_cast<std::int64_t>(p.playedThisTurn.size()));
        for (const auto type : p.playedThisTurn) x.add(static_cast<int>(type));
        x.add(static_cast<std::int64_t>(p.playedNamesThisTurn.size()));
        for (const std::string& played : p.playedNamesThisTurn) for (const unsigned char ch : played) x.add(ch);
        for (const auto type : p.landscapes) x.add(static_cast<int>(type));
        for (const auto& [key, value] : p.tags) {
            for (const unsigned char ch : key) x.add(ch);
            x.add(value);
        }
        for (const Card& c : p.timeout) x.card(c);
        x.add(-6);
        for (const Card& c : p.removedFromGame) x.card(c);
        x.add(-7);
        for (const Card& c : p.deck) x.card(c);
        x.add(-1);
        for (const Card& c : p.hand) x.card(c);
        x.add(-2);
        for (const Card& c : p.discard) x.card(c);
        x.add(-3);
        for (const Lane& l : p.lanes) {
            if (l.creature) x.card(*l.creature);
            else x.add(-4);
            if (l.building) x.card(*l.building);
            else x.add(-5);
            x.add(l.damage);
            x.add(l.exhausted ? 1 : 0);
            x.add(l.flooped ? 1 : 0);
            x.add(l.tempAtk);
            x.add(l.attackTokens);
            x.add(l.frozen ? 1 : 0);
            x.add(l.faceDown ? 1 : 0);
            x.add(l.shielded ? 1 : 0);
            x.add(l.activations);
            x.add(l.buildingFlooped ? 1 : 0);
            x.add(l.buildingActivations);
            x.add(l.onceThisTurn);
            x.add(l.buildingOnceThisTurn);
            x.add(l.replaceDiscount);
            for (const Card& beneath : l.under) x.card(beneath);
            x.add(-9);
            for (const Card& extra : l.extraBuildings) x.card(extra);   // additional Buildings (Burly Lumberjack)
            x.add(-10);
            for (const auto& [key, value] : l.tags) {
                for (const unsigned char ch : key) x.add(ch);
                x.add(value);
            }
            x.add(-7);
            for (const auto& [key, value] : l.landscapeTags) {
                for (const unsigned char ch : key) x.add(ch);
                x.add(value);
            }
            x.add(-8);
        }
    }
    return x.h;
}

} // namespace cw
