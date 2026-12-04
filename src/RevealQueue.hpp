#pragma once
// What the player sees when a deck's top card is revealed, as pure data and timing (no window needed to test it).
//
// The engine emits a Reveal event the instant a card is revealed (with the card's identity recorded before anything moves) and a
// RevealResolved event once the effect decided where it goes. This queue shows them one after another, in resolution order:
//   Lift     the card rises from its pile
//   Flip     it turns face up
//   Read     it rests at reading size; stays here while the effect still waits for a decision and for at least kMinRead seconds
//   Resolve  it goes where the effect sent it (a Lane, or back under a face-down cover on top of its pile)
// With animations off the card is shown face up at once and the same information stays for the same reading time.
#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "Game.hpp"

namespace cw {

class RevealQueue {
public:
    enum class Stage { Lift, Flip, Read, Resolve, Done };

    struct Item {
        int revealId = -1;
        int actor = -1;
        int deckOwner = -1;
        int deckCountBefore = 0;         // cards in the pile at the instant of the reveal, the revealed one included
        std::uint32_t audience = 0;      // seats that may see the face
        RevealKind kind = RevealKind::Public;
        bool becomesRainbow = false;
        Card card;                       // identity at the instant of the reveal
        RevealFate fate = RevealFate::Pending;
        int lane = -1;
        bool replay = false;             // shown again from the history: the piles are not touched
        Stage stage = Stage::Lift;
        float t = 0;                     // seconds spent in the current stage
        float readTime = 0;

        bool faceVisibleTo(int seat) const { return seat >= 0 && seat < 32 && ((audience >> seat) & 1u) != 0; }
    };

    static constexpr float kLift = 0.45f;
    static constexpr float kFlip = 0.35f;
    static constexpr float kMinRead = 2.2f;
    static constexpr float kResolve = 0.60f;
    static constexpr std::size_t kHistory = 12;

    void setAnimated(bool on) { animated_ = on; }
    bool animated() const { return animated_; }

    void onEvent(const GameEvent& e) {
        if (e.type == GameEvent::Type::Reveal && e.card) {
            Item item;
            item.revealId = e.revealId;
            item.actor = e.actor;
            item.deckOwner = e.deckOwner;
            item.deckCountBefore = e.deckCount;
            item.audience = e.audience;
            item.kind = e.revealKind;
            item.becomesRainbow = e.becomesRainbow;
            item.card = *e.card;
            start(item);
            queue_.push_back(std::move(item));
        } else if (e.type == GameEvent::Type::RevealResolved) {
            for (Item& item : queue_) {
                if (item.revealId == e.revealId && !item.replay) {
                    item.fate = e.fate;
                    item.lane = e.lane;
                    break;
                }
            }
        }
    }

    void update(float dt) {
        if (queue_.empty()) return;
        Item& it = queue_.front();
        it.t += dt;
        if (it.stage == Stage::Read) it.readTime += dt;
        for (int guard = 0; guard < 4; ++guard) {   // a long frame may cross several stages
            if (it.stage == Stage::Lift && it.t >= kLift) advance(it, Stage::Flip);
            else if (it.stage == Stage::Flip && it.t >= kFlip) advance(it, Stage::Read);
            else if (it.stage == Stage::Read && it.fate != RevealFate::Pending && it.readTime >= kMinRead) advance(it, animated_ ? Stage::Resolve : Stage::Done);
            else if (it.stage == Stage::Resolve && it.t >= kResolve) advance(it, Stage::Done);
            else break;
        }
        if (it.stage == Stage::Done) {
            if (!it.replay) {
                history_.push_back(it);
                if (history_.size() > kHistory) history_.erase(history_.begin());
            }
            queue_.pop_front();
        }
    }

    const Item* current() const { return queue_.empty() ? nullptr : &queue_.front(); }
    bool active() const { return !queue_.empty(); }
    std::size_t waiting() const { return queue_.size(); }
    const std::vector<Item>& history() const { return history_; }

    // Newest finished reveal that `seat` is allowed to look at again; queues it for another showing.
    bool replayLast(int seat) {
        for (auto it = history_.rbegin(); it != history_.rend(); ++it) {
            if (!it->faceVisibleTo(seat)) continue;
            Item again = *it;
            again.replay = true;
            again.stage = Stage::Lift;
            again.t = 0;
            again.readTime = 0;
            start(again);
            queue_.push_back(std::move(again));
            return true;
        }
        return false;
    }

    void clear() {
        queue_.clear();
        history_.clear();
    }

    // Cards a pile should show while a reveal from it is on screen: the lifted card is not in the pile until it returns.
    int shownDeckCount(int deckOwner, int engineCount) const {
        if (queue_.empty()) return engineCount;
        const Item& it = queue_.front();
        if (it.replay || it.deckOwner != deckOwner || it.stage == Stage::Done) return engineCount;
        return std::max(0, it.deckCountBefore - 1);
    }

    // 0..1 inside the current stage.
    static float progress(const Item& it) {
        const float length = it.stage == Stage::Lift ? kLift : it.stage == Stage::Flip ? kFlip : it.stage == Stage::Resolve ? kResolve : 1.0f;
        return std::clamp(it.t / length, 0.0f, 1.0f);
    }

    // "Topo do baralho de Jake" (and who caused it when it is someone else).
    static std::string caption(const std::string& ownerName) { return "Topo do baralho de " + ownerName; }

    static std::string causedBy(const Item& it, const std::string& actorName, const std::string& ownerName) {
        return it.actor == it.deckOwner ? actorName + " revelou o próprio baralho" : actorName + " revelou o baralho de " + ownerName;
    }

    static std::string outcome(const Item& it, const std::string& ownerName) {
        switch (it.fate) {
            case RevealFate::Pending: return "Aguardando a decisão...";
            case RevealFate::StaysOnTop: return "Fica no topo do baralho de " + ownerName;
            case RevealFate::PlayedFree: return it.lane >= 0 ? "Jogada de graça na faixa " + std::to_string(it.lane + 1) : "Lançada de graça";
            case RevealFate::Declined: return "Não foi jogada: fica no topo do baralho de " + ownerName;
            case RevealFate::NoPlacement: return "Não dá para jogá-la: fica no topo do baralho de " + ownerName;
            case RevealFate::ExcludedType: return std::string("É de ") + ptName(it.card.landscape) + ": fica no topo do baralho de " + ownerName;
        }
        return "";
    }

    // true when the card ends up back on top of its pile (the face-down cover returns), false when it left the pile.
    static bool returnsToPile(const Item& it) { return it.fate != RevealFate::PlayedFree && it.fate != RevealFate::Pending; }

private:
    void start(Item& item) const {
        item.stage = animated_ ? Stage::Lift : Stage::Read;
        item.t = 0;
        item.readTime = 0;
    }
    static void advance(Item& it, Stage next) {
        it.stage = next;
        it.t = 0;
    }

    bool animated_ = true;
    std::deque<Item> queue_;
    std::vector<Item> history_;
};

} // namespace cw
