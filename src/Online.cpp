#include "Online.hpp"

#include <algorithm>
#include <chrono>
#include <random>

#include <nlohmann/json.hpp>

namespace cw {
namespace {
using json = nlohmann::json;

double clockSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

MatchFormat readFormat(const json& message) {
    const int raw = message.at("format").get<int>();
    if (raw < static_cast<int>(MatchFormat::Duel) || raw > static_cast<int>(MatchFormat::Doubles)) {
        throw std::invalid_argument("formato inválido");
    }
    return static_cast<MatchFormat>(raw);
}

bool validName(const std::string& name) {
    return !name.empty() && name.size() <= 64 &&
           std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; });
}
} // namespace

void OnlineSession::reset() {
    leave();
    helloSent_ = startDone_ = waitingNewGame_ = admitted_ = false;
    start_.reset();
    mySide_ = 0;
    format_ = MatchFormat::Duel;
    partnerId_ = -1;
    nextGuestId_ = 1;
    roomNames_.clear();
    matchNames_.clear();
    matchDecks_.clear();
    notices_.clear();
    error_.clear();
    chats_.clear();
    pingMs_ = -1;
    lastPing_ = lastSeen_ = 0.0;
    rematchFirst_.reset();
    resetMatch();
}

void OnlineSession::resetMatch() {
    kept_.fill(false);
    rematchVotes_.fill(false);
    forfeited_.reset();
    rosterIntact_ = true;
    desync_ = false;
    pendingRequest_.reset();
    nextId_ = 0;
    applied_.clear();
}

bool OnlineSession::host(std::uint16_t port, const std::string& name, int deck, const std::string& signature, int deckCount,
                         const std::string& bindAddress) {
    reset();
    host_ = true;
    name_ = name;
    deck_ = deck;
    deckCount_ = deckCount;
    signature_ = signature;
    if (!net_.host(port, bindAddress)) return false;
    sendRoom();
    return true;
}

bool OnlineSession::join(const std::string& ip, std::uint16_t port, const std::string& name, int deck,
                         const std::string& signature, int deckCount) {
    reset();
    host_ = false;
    name_ = name;
    deck_ = deck;
    deckCount_ = deckCount;
    signature_ = signature;
    return net_.join(ip, port);
}

void OnlineSession::leave() {
    const std::string goodbye = json{{"t", "bye"}}.dump();
    if (host_) {
        for (Guest& guest : guests_) if (!guest.closing) guest.net->send(goodbye);
    } else net_.send(goodbye);
    net_.close();
    guests_.clear();
    error_.clear();
}

std::vector<LobbyGuest> OnlineSession::guests() const {
    std::vector<LobbyGuest> out;
    for (const Guest& guest : guests_)
        if (!guest.name.empty() && !guest.closing) out.push_back({guest.id, guest.name, guest.deck, guest.approved});
    return out;
}

int OnlineSession::approvedCount() const {
    return static_cast<int>(std::count_if(guests_.begin(), guests_.end(), [](const Guest& guest) {
        return guest.approved && !guest.closing && guest.net->state() == NetPeer::State::Connected;
    }));
}

bool OnlineSession::setFormat(MatchFormat format) {
    if (!host_ || startDone_ || approvedCount() >= seatsFor(format)) return false;
    format_ = format;
    sendRoom();
    return true;
}

bool OnlineSession::canStart() const {
    return host_ && net_.state() == NetPeer::State::Listening && !startDone_ && approvedCount() == seatsFor(format_) - 1;
}

bool OnlineSession::approve(int id) {
    if (!host_ || startDone_ || approvedCount() >= seatsFor(format_) - 1) return false;
    for (Guest& guest : guests_) {
        if (guest.id != id || guest.name.empty() || guest.closing || guest.approved ||
            guest.net->state() != NetPeer::State::Connected) continue;
        guest.approved = true;
        guest.net->send(json{{"t", "approved"}}.dump());
        sendRoom();
        return true;
    }
    return false;
}

void OnlineSession::refuse(Guest& guest, const std::string& message) {
    guest.net->send(json{{"t", "refuse"}, {"msg", message}}.dump());
    guest.closing = true;
}

void OnlineSession::reject(int id) {
    if (!host_ || startDone_) return;
    for (Guest& guest : guests_) {
        if (guest.id != id || guest.closing) continue;
        refuse(guest, guest.approved ? "o host removeu você da sala" : "o host recusou sua entrada");
        sendRoom();
        return;
    }
}

int OnlineSession::partnerId() const {
    if (format_ != MatchFormat::Doubles) return -1;
    int first = -1;
    for (const Guest& guest : guests_) {
        if (!guest.approved || guest.closing) continue;
        if (guest.id == partnerId_) return partnerId_;
        if (first < 0) first = guest.id;
    }
    return first;
}

void OnlineSession::choosePartner(int id) {
    if (!host_ || startDone_ || format_ != MatchFormat::Doubles) return;
    for (const Guest& guest : guests_) if (guest.id == id && guest.approved && !guest.closing) partnerId_ = id;
}

void OnlineSession::sendRoom() {
    roomNames_ = {name_};
    for (const Guest& guest : guests_)
        if (guest.approved && !guest.closing) roomNames_.push_back(guest.name);
    const std::string room = json{{"t", "room"}, {"format", static_cast<int>(format_)}, {"names", roomNames_}}.dump();
    for (Guest& guest : guests_)
        if (!guest.name.empty() && !guest.closing) guest.net->send(room);
}

void OnlineSession::broadcast(const std::string& line) {
    for (Guest& guest : guests_)
        if (guest.approved && !guest.closing) guest.net->send(line);
}

bool OnlineSession::startMatch() {
    if (!canStart()) return false;
    matchNames_ = {name_};
    matchDecks_ = {deck_};
    const int partner = partnerId();
    std::vector<Guest*> seats;
    for (Guest& guest : guests_) {
        if (guest.closing || guest.net->state() != NetPeer::State::Connected) continue;
        if (guest.approved) seats.push_back(&guest);
        else refuse(guest, "a partida começou sem você");
    }
    if (format_ == MatchFormat::Doubles) {
        const auto it = std::find_if(seats.begin(), seats.end(), [partner](const Guest* guest) { return guest->id == partner; });
        if (it != seats.end()) std::iter_swap(seats.begin() + 1, it);
    }
    for (Guest* guest : seats) {
        guest->side = static_cast<int>(matchNames_.size());
        std::string label = guest->name;
        for (int suffix = guest->side + 1; std::find(matchNames_.begin(), matchNames_.end(), label) != matchNames_.end(); ++suffix)
            label = guest->name + " (" + std::to_string(suffix) + ")";
        matchNames_.push_back(std::move(label));
        matchDecks_.push_back(guest->deck);
    }
    sendStart();
    return true;
}

void OnlineSession::sendStart() {
    resetMatch();
    OnlineStart s;
    std::random_device rd;
    s.seed = rd();
    s.firstPlayer = rematchFirst_.value_or(static_cast<int>(rd() % matchNames_.size()));
    rematchFirst_.reset();
    s.format = format_;
    s.names = matchNames_;
    s.decks = matchDecks_;
    start_ = s;
    startDone_ = waitingNewGame_ = true;
    for (Guest& guest : guests_) {
        if (!guest.approved || guest.closing) continue;
        guest.net->send(json{{"t", "start"}, {"seed", s.seed}, {"first", s.firstPlayer}, {"format", static_cast<int>(s.format)},
                             {"names", s.names}, {"decks", s.decks}, {"seat", guest.side}}.dump());
    }
}

std::optional<OnlineStart> OnlineSession::takeStart() {
    auto out = std::move(start_);
    start_.reset();
    if (out) waitingNewGame_ = false;
    return out;
}

std::vector<Command> OnlineSession::takeApplied() {
    std::vector<Command> out;
    out.swap(applied_);
    return out;
}

std::optional<std::string> OnlineSession::takeNotice() {
    if (notices_.empty()) return std::nullopt;
    std::string text = std::move(notices_.front());
    notices_.erase(notices_.begin());
    return text;
}

bool OnlineSession::connected() const {
    if (!host_) return net_.state() == NetPeer::State::Connected && error_.empty();
    return startDone_ && net_.state() == NetPeer::State::Listening && error_.empty();
}

void OnlineSession::startWhenReady(Game& game) {
    if (game.started() || game.phase() == Phase::Over) return;
    for (int seat = 0; seat < game.playerCount(); ++seat) {
        if (game.alive(seat) && !kept_[static_cast<std::size_t>(seat)]) return;
    }
    game.start();
}

ActionResult OnlineSession::applyHere(Game& game, const Command& cmd) {
    if (cmd.kind == Command::Kind::Keep || cmd.kind == Command::Kind::Mulligan) {
        if (!game.alive(cmd.a)) return {false, "jogador inválido ou eliminado"};
        if (game.started() || game.phase() == Phase::Over) return {false, "a fase da mão inicial terminou"};
        auto& kept = kept_[static_cast<std::size_t>(cmd.a)];
        if (kept) return {false, "a mão já foi mantida"};
        if (cmd.kind == Command::Kind::Keep) {
            kept = true;
            startWhenReady(game);
            return {true, "ok"};
        }
    } else if (cmd.kind != Command::Kind::Forfeit && !game.started()) {
        return {false, "a partida ainda não começou"};
    }
    const ActionResult result = applyCommand(game, cmd);
    if (result.ok && cmd.kind == Command::Kind::Forfeit) {
        forfeited_ = cmd.a;
        startWhenReady(game);
    }
    return result;
}

void OnlineSession::sendApplied(const Game& game, const Command& cmd, int side, int id) {
    broadcast(json{{"t", "do"}, {"by", side}, {"id", id}, {"h", std::to_string(stateHash(game))}, {"c", encodeCommand(cmd)}}.dump());
}

ActionResult OnlineSession::submit(Game& game, const Command& cmd) {
    if (!connected() || !started()) return {false, "sem conexão com a partida"};
    if (!game.alive(mySide_)) return {false, "você foi eliminado"};
    if (commandActor(game, cmd) != mySide_) return {false, "aguarde sua vez"};
    if (host_) {
        const ActionResult r = applyHere(game, cmd);
        if (r.ok) sendApplied(game, cmd, mySide_, -1);
        return r;
    }
    if (pendingRequest_ && cmd.kind != Command::Kind::Forfeit) return {false, "aguarde a resposta do host"};
    if (cmd.kind != Command::Kind::Keep && cmd.kind != Command::Kind::Forfeit) {
        Game probe = game;
        const ActionResult r = applyCommand(probe, cmd);
        if (!r.ok) return r;
    }
    const int id = nextId_++;
    pendingRequest_ = id;
    net_.send(json{{"t", "req"}, {"id", id}, {"h", std::to_string(stateHash(game))}, {"c", encodeCommand(cmd)}}.dump());
    return {true, "enviado ao host"};
}

bool OnlineSession::canRematch() const {
    return started() && connected() && rosterIntact_ && !forfeited_ && (!host_ || approvedCount() == seatsFor(format_) - 1);
}

int OnlineSession::rematchVotes() const {
    return static_cast<int>(std::count(rematchVotes_.begin(), rematchVotes_.end(), true));
}

void OnlineSession::publishVotes() { broadcast(json{{"t", "votes"}, {"votes", rematchVotes_}}.dump()); }

void OnlineSession::maybeStartRematch() {
    if (canRematch() && rematchVotes() == seatsFor(format_)) sendStart();
}

void OnlineSession::requestRematch() {
    if (!canRematch() || rematchRequested()) return;
    rematchVotes_[static_cast<std::size_t>(mySide_)] = true;
    if (host_) {
        publishVotes();
        maybeStartRematch();
    } else net_.send(json{{"t", "rematch"}}.dump());
}

void OnlineSession::sendChat(int message) {
    if (!started() || !connected() || message < 0 || message >= 4) return;
    const auto line = json{{"t", "chat"}, {"m", message}, {"by", mySide_}}.dump();
    if (host_) broadcast(line);
    else net_.send(line);
}

std::optional<OnlineChat> OnlineSession::takeChat() {
    if (chats_.empty()) return std::nullopt;
    const OnlineChat msg = chats_.front();
    chats_.erase(chats_.begin());
    return msg;
}

void OnlineSession::dropGuest(Guest& guest, Game* game) {
    if (guest.closing) return;
    guest.closing = true;
    if (guest.side >= 0 && rosterIntact_) {
        rosterIntact_ = false;
        broadcast(json{{"t", "rematch_closed"}}.dump());
    }
    if (!game || guest.side < 0 || game->phase() == Phase::Over || !game->alive(guest.side)) return;
    const Command cmd = Command::forfeit(guest.side);
    const auto result = applyHere(*game, cmd);
    if (result.ok) {
        sendApplied(*game, cmd, guest.side, -1);
        applied_.push_back(cmd);
    }
}

void OnlineSession::pollHost(Game* game) {
    const double now = clockSeconds();
    if (game && game->phase() == Phase::Over && game->format() == MatchFormat::Doubles) rematchFirst_ = game->winner();
    for (int i = 0; i < kMaxRoomGuests; ++i) {
        auto net = net_.acceptGuest();
        if (!net) break;
        if (startDone_ || guests_.size() >= kMaxRoomGuests) {
            net->send(json{{"t", "refuse"}, {"msg", startDone_ ? "a partida já começou" : "a fila da sala está cheia"}}.dump());
            continue;
        }
        Guest guest;
        guest.id = nextGuestId_++;
        guest.net = std::move(net);
        guest.lastSeen = now;
        guest.connectedAt = now;
        guests_.push_back(std::move(guest));
    }
    if (waitingNewGame_ || (startDone_ && !game)) return;

    const bool sendPing = now - lastPing_ >= 2.0;
    if (sendPing) lastPing_ = now;
    pingMs_ = -1;
    bool roomChanged = false;
    for (Guest& guest : guests_) {
        if (guest.closing) continue;
        guest.net->poll();
        while (!guest.closing && !waitingNewGame_) {
            auto line = guest.net->receive();
            if (!line) break;
            guest.lastSeen = now;
            try {
                handleGuest(guest, *line, game);
            } catch (const std::exception&) {
                if (startDone_) dropGuest(guest, game);
                else refuse(guest, "mensagem inválida recebida");
            }
        }
        if (!waitingNewGame_ && (guest.net->state() != NetPeer::State::Connected || now - guest.lastSeen > 20.0 ||
            (guest.name.empty() && now - guest.connectedAt > 10.0))) dropGuest(guest, game);
        if (guest.approved && !guest.closing) {
            if (sendPing) guest.net->send(json{{"t", "ping"}, {"s", now}}.dump());
            pingMs_ = std::max(pingMs_, guest.pingMs);
        }
        roomChanged = roomChanged || guest.closing;
    }
    std::erase_if(guests_, [](const Guest& guest) { return guest.closing; });
    if (roomChanged && !startDone_) sendRoom();
}

void OnlineSession::handleGuest(Guest& guest, const std::string& line, Game* game) {
    const json j = json::parse(line);
    const std::string t = j.at("t").get<std::string>();
    if (t == "bye") {
        dropGuest(guest, game);
        return;
    }
    if (t == "ping") {
        guest.net->send(json{{"t", "pong"}, {"s", j.at("s").get<double>()}}.dump());
        return;
    }
    if (t == "pong") {
        guest.pingMs = static_cast<int>(std::clamp((clockSeconds() - j.at("s").get<double>()) * 1000.0, 0.0, 20000.0));
        return;
    }
    if (t == "hello" && !startDone_ && guest.name.empty()) {
        if (j.value("v", -1) != kOnlineProtocol || j.value("sig", "") != signature_) {
            refuse(guest, "versões diferentes do jogo ou dos decks: usem a mesma pasta do jogo");
            return;
        }
        const auto name = j.at("name").get<std::string>();
        const int deck = j.at("deck").get<int>();
        if (!validName(name) || deck < 0 || deck >= deckCount_) {
            refuse(guest, "nome ou deck inválido");
            return;
        }
        guest.name = name;
        guest.deck = deck;
        sendRoom();
        return;
    }
    if (!game || !guest.approved || !game->validSide(guest.side)) return;

    if (t == "req") {
        const int id = j.at("id").get<int>();
        const auto cmd = decodeCommand(j.at("c").get<std::string>());
        const auto rejectCommand = [&](const std::string& message) {
            guest.net->send(json{{"t", "err"}, {"id", id}, {"msg", message}}.dump());
        };
        if (!cmd || !game->alive(guest.side)) { rejectCommand("jogada ou jogador inválido"); return; }
        const bool simultaneousSetup = !game->started() && (cmd->kind == Command::Kind::Keep || cmd->kind == Command::Kind::Mulligan);
        if (!simultaneousSetup && cmd->kind != Command::Kind::Forfeit && j.at("h").get<std::string>() != std::to_string(stateHash(*game))) {
            rejectCommand("a jogada chegou depois de outra mudança no jogo; tente de novo");
            return;
        }
        if (commandActor(*game, *cmd) != guest.side) { rejectCommand("aguarde sua vez"); return; }
        const ActionResult result = applyHere(*game, *cmd);
        if (!result.ok) { rejectCommand(result.message); return; }
        sendApplied(*game, *cmd, guest.side, id);
        applied_.push_back(*cmd);
    } else if (t == "chat") {
        const int message = j.value("m", -1);
        if (message < 0 || message >= 4) return;
        chats_.push_back({guest.side, message});
        broadcast(json{{"t", "chat"}, {"by", guest.side}, {"m", message}}.dump());
    } else if (t == "rematch" && game->phase() == Phase::Over && canRematch()) {
        rematchVotes_[static_cast<std::size_t>(guest.side)] = true;
        publishVotes();
        maybeStartRematch();
    }
}

void OnlineSession::pollClient(Game* game) {
    net_.poll();
    const double now = clockSeconds();
    if (net_.state() == NetPeer::State::Connected) {
        if (!helloSent_) {
            helloSent_ = true;
            lastSeen_ = now;
            net_.send(json{{"t", "hello"}, {"v", kOnlineProtocol}, {"sig", signature_}, {"name", name_}, {"deck", deck_}}.dump());
        }
        if (now - lastPing_ > 2.0) {
            lastPing_ = now;
            net_.send(json{{"t", "ping"}, {"s", now}}.dump());
        }
        if (now - lastSeen_ > 20.0 && error_.empty()) error_ = "sem resposta do host há 20 segundos";
    }
    while (error_.empty() && !waitingNewGame_ && (!startDone_ || game)) {
        auto line = net_.receive();
        if (!line) break;
        lastSeen_ = now;
        try {
            handleHost(*line, game);
        } catch (const std::exception&) {
            error_ = "mensagem inválida do host";
        }
    }
}

void OnlineSession::handleHost(const std::string& line, Game* game) {
    const json j = json::parse(line);
    const std::string t = j.at("t").get<std::string>();
    if (t == "bye") {
        error_ = "o host fechou a sala";
    } else if (t == "refuse") {
        error_ = j.value("msg", std::string("o host recusou a entrada"));
    } else if (t == "ping") {
        net_.send(json{{"t", "pong"}, {"s", j.at("s").get<double>()}}.dump());
    } else if (t == "pong") {
        const double sent = j.at("s").get<double>();
        pingMs_ = static_cast<int>(std::clamp((clockSeconds() - sent) * 1000.0, 0.0, 20000.0));
    } else if (t == "room" && !startDone_) {
        const MatchFormat newFormat = readFormat(j);
        auto names = j.at("names").get<std::vector<std::string>>();
        if (names.empty() || names.size() > static_cast<std::size_t>(seatsFor(newFormat))) throw std::invalid_argument("sala inválida");
        format_ = newFormat;
        roomNames_ = std::move(names);
    } else if (t == "approved" && !startDone_) {
        admitted_ = true;
    } else if (t == "start" && admitted_ && (!startDone_ || (game && game->phase() == Phase::Over && rematchRequested()))) {
        OnlineStart s;
        s.format = readFormat(j);
        s.seed = j.at("seed").get<std::uint32_t>();
        s.firstPlayer = j.at("first").get<int>();
        s.mySide = j.at("seat").get<int>();
        s.names = j.at("names").get<std::vector<std::string>>();
        s.decks = j.at("decks").get<std::vector<int>>();
        const int count = seatsFor(s.format);
        if (s.names.size() != static_cast<std::size_t>(count) || s.decks.size() != s.names.size() ||
            s.firstPlayer < 0 || s.firstPlayer >= count || s.mySide < 1 || s.mySide >= count ||
            std::any_of(s.decks.begin(), s.decks.end(), [this](int deck) { return deck < 0 || deck >= deckCount_; })) {
            throw std::invalid_argument("partida inválida");
        }
        resetMatch();
        mySide_ = s.mySide;
        format_ = s.format;
        start_ = std::move(s);
        startDone_ = waitingNewGame_ = true;
    } else if (game && t == "do") {
        const int id = j.at("id").get<int>(), side = j.at("by").get<int>();
        if (side == mySide_ && pendingRequest_ == id) pendingRequest_.reset();
        const auto cmd = decodeCommand(j.at("c").get<std::string>());
        if (!cmd || commandActor(*game, *cmd) != side || !applyHere(*game, *cmd).ok ||
            j.at("h").get<std::string>() != std::to_string(stateHash(*game))) {
            desync_ = true;
            error_ = "os jogos ficaram diferentes (dessincronização); comecem outra partida";
            return;
        }
        applied_.push_back(*cmd);
    } else if (game && t == "err") {
        if (pendingRequest_ == j.at("id").get<int>()) pendingRequest_.reset();
        notices_.push_back(j.value("msg", std::string("jogada recusada pelo host")));
    } else if (game && t == "chat") {
        const int side = j.value("by", -1), message = j.value("m", -1);
        if (game->validSide(side) && side != mySide_ && message >= 0 && message < 4) chats_.push_back({side, message});
    } else if (game && t == "votes") {
        rematchVotes_ = j.at("votes").get<std::array<bool, kMaxPlayers>>();
    } else if (game && t == "rematch_closed") {
        rosterIntact_ = false;
    }
}

void OnlineSession::poll(Game* game) {
    if (host_) pollHost(game);
    else pollClient(game);
}

std::string OnlineSession::trace() const {
    std::string text = net_.trace();
    for (const Guest& guest : guests_) text += "Guest " + std::to_string(guest.id) + ":\n" + guest.net->trace();
    return text;
}

} // namespace cw
