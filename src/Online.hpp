#pragma once
// The host admits guests and assigns seats, then validates every command. All seats replay
// the same ordered commands on their local rules engines and verify the resulting state hash.
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Command.hpp"
#include "Net.hpp"

namespace cw {

inline constexpr int kOnlineProtocol = 4; // 4: all official cards scripted (Teamwork zone, burn damage, tags and counters in the state hash); 3: Reveal / PlayRevealed commands and the reveal choices
inline constexpr int kMaxRoomGuests = 6;

struct OnlineStart {
    std::uint32_t seed = 1;
    int firstPlayer = 0;
    MatchFormat format = MatchFormat::Duel;
    std::vector<std::string> names;
    std::vector<int> decks;
    int mySide = 0;
};

struct LobbyGuest {
    int id;
    std::string name;
    int deck;
    bool approved;
};

struct OnlineChat {
    int side;
    int message;
};

class OnlineSession {
public:
    bool isHost() const { return host_; }
    int mySide() const { return mySide_; }
    MatchFormat format() const { return format_; }
    bool host(std::uint16_t port, const std::string& name, int deck, const std::string& signature, int deckCount,
              const std::string& bindAddress = "0.0.0.0");
    bool join(const std::string& ip, std::uint16_t port, const std::string& name, int deck, const std::string& signature, int deckCount);
    void leave();

    std::vector<LobbyGuest> guests() const;
    const std::vector<std::string>& roomNames() const { return roomNames_; }
    bool admitted() const { return admitted_; }
    int approvedCount() const;
    bool setFormat(MatchFormat format);
    bool canStart() const;
    bool approve(int id);
    void reject(int id);
    int partnerId() const;
    void choosePartner(int id);
    bool startMatch();

    void poll(Game* game);
    std::optional<OnlineStart> takeStart();
    std::vector<Command> takeApplied();
    std::optional<std::string> takeNotice();
    ActionResult submit(Game& game, const Command& cmd);
    int awaiting() const { return pendingRequest_.has_value() ? 1 : 0; }
    bool started() const { return startDone_; }

    bool canRematch() const;
    void requestRematch();
    bool rematchRequested() const { return rematchVotes_[static_cast<std::size_t>(mySide_)]; }
    int rematchVotes() const;
    bool otherWantsRematch() const { return rematchVotes() > (rematchRequested() ? 1 : 0); }
    void sendChat(int message);
    std::optional<OnlineChat> takeChat();
    int pingMs() const { return pingMs_; }
    std::optional<int> forfeitedBy() const { return forfeited_; }
    bool desynced() const { return desync_; }
    bool connected() const;
    bool failed() const { return net_.state() == NetPeer::State::Failed || !error_.empty(); }
    std::string error() const { return error_.empty() ? net_.error() : error_; }
    NetPeer::State netState() const { return net_.state(); }
    std::string remoteAddress() const { return net_.remoteAddress(); }
    std::string trace() const;

private:
    struct Guest {
        int id = -1;
        std::unique_ptr<NetPeer> net;
        std::string name;
        int deck = -1;
        int side = -1;
        bool approved = false;
        bool closing = false;
        double lastSeen = 0.0;
        double connectedAt = 0.0; // a guest that never says hello is dropped 10 s after connecting
        int pingMs = -1;
    };

    NetPeer net_;
    std::vector<Guest> guests_;
    std::vector<std::string> roomNames_;
    std::vector<std::string> matchNames_;
    std::vector<int> matchDecks_;
    bool host_ = false;
    bool admitted_ = false;
    int mySide_ = 0;
    int partnerId_ = -1;
    int nextGuestId_ = 1;
    MatchFormat format_ = MatchFormat::Duel;
    std::string name_;
    int deck_ = 0;
    int deckCount_ = 0;
    std::string signature_;
    bool helloSent_ = false;
    bool startDone_ = false;
    bool waitingNewGame_ = false;
    bool rosterIntact_ = true;
    std::optional<OnlineStart> start_;
    std::vector<Command> applied_;
    std::vector<std::string> notices_;
    std::array<bool, kMaxPlayers> kept_{};
    std::array<bool, kMaxPlayers> rematchVotes_{};
    std::optional<int> rematchFirst_;
    std::optional<int> forfeited_;
    bool desync_ = false;
    std::string error_;
    int nextId_ = 0;
    std::optional<int> pendingRequest_;
    std::vector<OnlineChat> chats_;
    int pingMs_ = -1;
    double lastPing_ = 0.0, lastSeen_ = 0.0;

    void reset();
    void resetMatch();
    void sendStart();
    void pollHost(Game* game);
    void pollClient(Game* game);
    void handleGuest(Guest& guest, const std::string& line, Game* game);
    void handleHost(const std::string& line, Game* game);
    void sendRoom();
    void broadcast(const std::string& line);
    void dropGuest(Guest& guest, Game* game);
    void refuse(Guest& guest, const std::string& message);
    void sendApplied(const Game& game, const Command& cmd, int side, int id);
    void publishVotes();
    void maybeStartRematch();
    void startWhenReady(Game& game);
    ActionResult applyHere(Game& game, const Command& cmd);
};

} // namespace cw
