#include "Decisions.hpp"

#include <optional>

namespace cw {

namespace {

std::size_t us(int i) { return static_cast<std::size_t>(i); }

// All the ways to fill the target slots (one list of legal targets per slot), at most `cap` of them.
std::vector<std::vector<Target>> targetCombos(const std::vector<std::vector<Target>>& perSlot, std::size_t cap) {
    std::vector<std::vector<Target>> out{{}};
    for (const auto& options : perSlot) {
        std::vector<std::vector<Target>> next;
        for (const auto& partial : out) {
            for (const Target& t : options) {
                auto extended = partial;
                extended.push_back(t);
                next.push_back(std::move(extended));
                if (next.size() >= cap) break;
            }
            if (next.size() >= cap) break;
        }
        out = std::move(next);
        if (out.empty()) break;
    }
    return out;
}

// Every legal action of `self` in the Main phase.
void enumerateMain(const Game& g, int self, CommandList& list) {
    const Player& me = g.player(self);
    constexpr std::size_t kCombos = 10;
    for (int h = 0; h < static_cast<int>(me.hand.size()); ++h) {
        if (g.effectiveCost(self, h) > g.actionsLeft()) continue;
        const Card& card = me.hand[us(h)];
        const auto specs = g.targetSpecs(h);
        std::vector<std::vector<Target>> perSlot;
        bool unplayable = false;
        for (int i = 0; i < static_cast<int>(specs.size()); ++i) {
            perSlot.push_back(g.legalTargetsFor(h, i));
            if (perSlot.back().empty()) unplayable = true;
        }
        const bool laneless = card.type == CardType::Spell || card.type == CardType::Teamwork;
        const int lanes = laneless ? 1 : config::kLaneCount;
        const auto combos = unplayable ? std::vector<std::vector<Target>>{{}} : targetCombos(perSlot, kCombos);
        for (int lane = 0; lane < lanes; ++lane) {
            for (const auto& combo : combos) {
                // All the targets of the combination: checking only the first one rejected every card with 2+ targets.
                if (!g.canPlayWithTargets(h, lane, combo).ok) continue;
                list.add(Command::play(h, lane, combo));
            }
        }
    }
    for (int lane = 0; lane < config::kLaneCount; ++lane) {
        for (const bool building : {false, true}) {
            if (!g.canActivate(lane, building).ok) continue;
            const auto specs = g.activateSpecs(lane, building);
            std::vector<std::vector<Target>> perSlot;
            for (int i = 0; i < static_cast<int>(specs.size()); ++i) perSlot.push_back(g.legalActivateTargetsFor(lane, building, i));
            for (const auto& combo : targetCombos(perSlot, kCombos)) list.add(Command::activate(lane, building, combo));
        }
    }
    if (g.canUseHero().ok) {
        const auto specs = g.heroSpecs();
        std::vector<std::vector<Target>> perSlot;
        for (int i = 0; i < static_cast<int>(specs.size()); ++i) perSlot.push_back(g.legalHeroTargets(i));
        for (const auto& combo : targetCombos(perSlot, kCombos)) list.add(Command::hero(combo));
    }
    if (!me.deck.empty() && g.actionsLeft() >= 1) list.add(Command::draw(1));
    list.add(Command::startFight());
}

// Every answer to a choice `self` owes.
void enumerateChoice(const Game& g, int self, const PendingChoice& c, CommandList& list) {
    const Player& me = g.player(self);
    switch (c.kind) {
        case PendingChoice::Kind::Discard:
        case PendingChoice::Kind::DiscardOrDecline:
            for (int i = 0; i < static_cast<int>(me.hand.size()); ++i) {
                if (c.onlyType && me.hand[us(i)].type != *c.onlyType) continue;
                list.add(Command::discard(i));
            }
            if (c.kind == PendingChoice::Kind::DiscardOrDecline) list.add(Command::decline());
            break;
        case PendingChoice::Kind::FreezeOwnOrDecline:
            for (int lane = 0; lane < config::kLaneCount; ++lane) if (!me.lanes[us(lane)].frozen) list.add(Command::chooseLandscape(lane));
            list.add(Command::decline());
            break;
        case PendingChoice::Kind::RevealTop:
            list.add(Command::reveal());
            list.add(Command::decline());
            break;
        case PendingChoice::Kind::Pick:
            for (int i = 0; i < static_cast<int>(c.options.size()); ++i) list.add(Command::pick(i));
            if (c.optional) list.add(Command::decline());
            break;
        case PendingChoice::Kind::PlayRevealed:
            if (!c.mandatory) list.add(Command::decline());
            break;   // where and against what it is played is the plain bot decision (added by the caller)
    }
}

} // namespace

bool sameCommand(const Command& a, const Command& b) {
    return a.kind == b.kind && a.a == b.a && a.b == b.b && a.flag == b.flag && a.list == b.list && a.targets == b.targets;
}

void CommandList::add(const Command& c) {
    for (const Command& have : items) if (sameCommand(have, c)) return;
    items.push_back(c);
}

// Every action `self` can take now, the plain bot choice first (so it wins ties); empty when it is not a decision of `self`.
CommandList decisionList(const Game& game, int self) {
    CommandList list;
    if (game.winner() || game.isDraw()) return list;
    std::optional<Command> plain;
    const CommandExec record = [&plain](const Command& c) {
        if (!plain) plain = c;
        return ActionResult{true, "ok"};
    };
    if (const PendingChoice* c = game.pendingChoice()) {
        if (c->player != self) return list;
        botResolveChoice(game, self, record);
        if (plain) { list.add(*plain); list.hasPlain = true; }
        enumerateChoice(game, self, *c, list);
        return list;
    }
    if (game.activePlayer() != self) return list;
    if (game.phase() == Phase::Fight) {
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const Lane& l = game.player(self).lanes[us(lane)];
            if (l.creature && !l.exhausted && game.previewFight(lane).valid) list.add(Command::fight(lane));
        }
        if (list.items.empty()) list.add(Command::endTurn());
    } else if (game.phase() == Phase::Main) {
        botTryPlay(game, self, record);
        if (plain) { list.add(*plain); list.hasPlain = true; }
        enumerateMain(game, self, list);
    }
    return list;
}

bool isDecisionOf(const Game& g, int self) {
    if (g.winner() || g.isDraw()) return false;
    if (const PendingChoice* c = g.pendingChoice()) return c->player == self;
    return g.activePlayer() == self && (g.phase() == Phase::Main || g.phase() == Phase::Fight);
}

} // namespace cw
