// Exercises the online room and complete matches over real loopback TCP sockets.
// nettest <data dir> [matches per format]
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Online.hpp"
#include "Scripted.hpp"

using namespace cw;

namespace {

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

std::string readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    check(in.good(), "can't read " + path.string());
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

Game makeGame(const OnlineStart& start, const std::vector<BuiltDeck>& decks) {
    std::vector<PlayerSetup> seats;
    for (std::size_t side = 0; side < start.decks.size(); ++side) {
        const auto& deck = decks.at(static_cast<std::size_t>(start.decks[side]));
        seats.push_back({start.names.at(side), deck.cards, deck.landscapes, deck.hero});
    }
    GameOptions options;
    options.seed = start.seed;
    options.firstPlayer = start.firstPlayer;
    options.format = start.format;
    options.unrestrictedMulligan = true;
    return Game(std::move(seats), options);
}

struct Table {
    const std::vector<BuiltDeck>& decks;
    std::uint16_t port;
    std::vector<std::unique_ptr<OnlineSession>> sessions;
    std::vector<std::optional<Game>> games;

    Table(const std::vector<BuiltDeck>& decks, std::uint16_t port, MatchFormat format) : decks(decks), port(port) {
        sessions.push_back(std::make_unique<OnlineSession>());
        games.emplace_back();
        check(host().host(port, "Host", 0, "application-and-decks", static_cast<int>(decks.size()), "127.0.0.1"), "host opens room");
        check(host().setFormat(format), "host sets format");
    }

    OnlineSession& host() { return *sessions.front(); }
    Game& game() { return *games.front(); }

    void join(const std::string& name, int deck, const char* signature = "application-and-decks") {
        auto peer = std::make_unique<OnlineSession>();
        check(peer->join("127.0.0.1", port, name, deck, signature, static_cast<int>(decks.size())), "client starts connecting");
        sessions.push_back(std::move(peer));
        games.emplace_back();
    }

    void tick() {
        for (std::size_t i = 0; i < sessions.size(); ++i) {
            auto& peer = *sessions[i];
            peer.poll(games[i] ? &*games[i] : nullptr);
            if (auto start = peer.takeStart()) games[i].emplace(makeGame(*start, decks));
            peer.takeApplied();
        }
    }

    template <typename Predicate>
    void until(Predicate predicate, const std::string& description) {
        for (int attempt = 0; attempt < 1100; ++attempt) {
            tick();
            if (predicate()) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        std::string errors;
        for (const auto& peer : sessions) if (peer->failed()) errors += " [" + peer->error() + "]";
        throw std::runtime_error("timeout: " + description + errors);
    }

    std::size_t connectionFor(int side) {
        for (std::size_t i = 0; i < sessions.size(); ++i)
            if (games[i] && sessions[i]->mySide() == side) return i;
        throw std::runtime_error("seat has no matching connection");
    }

    void checkHashes() {
        const auto hash = stateHash(game());
        until([&] {
            for (std::size_t i = 1; i < sessions.size(); ++i) {
                if (!games[i] || sessions[i]->failed() || stateHash(*games[i]) != hash) return false;
            }
            return true;
        }, "same rules state on every computer");
    }
};

void testAdmission(const std::vector<BuiltDeck>& decks) {
    Table table(decks, 47900, MatchFormat::Duel);
    table.join("Outra versão", 0, "old");
    table.until([&] { return table.sessions[1]->failed(); }, "incompatible guest refused");
    check(table.sessions[1]->error().find("vers") != std::string::npos, "guest gets the version error");
    check(!table.host().failed() && table.host().guests().empty(), "a refusal leaves the room open");

    table.join("Recusar", 1);
    table.until([&] { return table.host().guests().size() == 1; }, "host sees entry request");
    check(!table.host().canStart() && !table.host().startMatch(), "host cannot start without admission");
    check(!table.sessions[2]->admitted(), "a request is not an approval");
    table.host().reject(table.host().guests().front().id);
    table.until([&] { return table.sessions[2]->failed(); }, "rejected guest gets the refusal");
    check(table.sessions[2]->error().find("recusou") != std::string::npos, "explicit denial is shown");
    check(table.host().guests().empty(), "denied guest removed");

    table.join("Aceitar", 1);
    table.join("Outro pedido", 2);
    table.until([&] { return table.host().guests().size() == 2; }, "requests can coexist");
    const auto lineup = table.host().guests();
    const auto invited = std::find_if(lineup.begin(), lineup.end(), [](const LobbyGuest& guest) { return guest.name == "Aceitar"; });
    const auto waiting = std::find_if(lineup.begin(), lineup.end(), [](const LobbyGuest& guest) { return guest.name == "Outro pedido"; });
    check(invited != lineup.end() && waiting != lineup.end(), "host sees both names");
    check(table.host().approve(invited->id), "host approves the chosen name");
    check(!table.host().approve(waiting->id) && table.host().canStart(), "format capacity limits approvals");
    check(table.host().startMatch(), "host starts deliberately");
    table.until([&] { return table.games[0] && table.games[3] && table.sessions[4]->failed(); }, "only the approved guest receives the match");
    check(!table.games[4] && table.game().player(1).name == "Aceitar", "seat belongs to the approved guest");
    table.sessions[3]->leave();
    table.until([&] { return table.game().winner() == 0; }, "leaving during setup concedes the duel");
    std::cout << "Lobby admission, refusal, version and capacity OK\n";
}

Game testGame(const std::vector<BuiltDeck>& decks, MatchFormat format) {
    OnlineStart start;
    start.format = format;
    for (int side = 0; side < seatsFor(format); ++side) {
        start.decks.push_back(0);
        start.names.push_back("Seat " + std::to_string(side));
    }
    return makeGame(start, decks);
}

void checkPairs(const Game& game, int side) {
    const auto left = game.opposingLane(side, 0);
    const auto right = game.opposingLane(side, 3);
    check(left.side == game.opposingLane(side, 1).side, "both left lanes face the same player");
    check(right.side == game.opposingLane(side, 2).side, "both right lanes face the same player");
    check(left.side != right.side && left.side != side && right.side != side, "two different opponents");
    for (int lane = 0; lane < config::kLaneCount; ++lane) {
        const LanePosition opposite = game.opposingLane(side, lane);
        check(game.opposingLane(opposite.side, opposite.lane) == LanePosition{side, lane}, "reciprocal lane mapping");
        check(game.opponents(side, opposite.side), "no lane faces a teammate");
    }
}

void testRules(const std::vector<BuiltDeck>& decks) {
    {
        Game game = testGame(decks, MatchFormat::ThreeWay);
        check(game.canMulligan(0) && game.mulligan(0).ok && !game.mulligan(0).ok, "optional mulligan once");
        game.start();
        for (int side = 0; side < 3; ++side) checkPairs(game, side);
        check(game.forfeit(0).ok && !game.alive(0) && game.activePlayer() == 1 && !game.winner(), "eliminated active seat is skipped");
        for (int lane = 0; lane < config::kLaneCount; ++lane) {
            const auto opposite = game.opposingLane(1, lane);
            check(opposite.side == 2 && game.opposingLane(opposite.side, opposite.lane) == LanePosition{1, lane}, "two survivors face off in all four lanes");
        }
        check(game.forfeit(2).ok && game.winner() == 1, "last survivor wins");
    }
    {
        Game game = testGame(decks, MatchFormat::FourWay);
        game.start();
        std::array<std::array<int, 4>, 4> encounters{};
        for (int round = 0; round < 3; ++round) {
            for (int side = 0; side < 4; ++side) {
                checkPairs(game, side);
                ++encounters[side][game.opposingLane(side, 0).side];
                ++encounters[side][game.opposingLane(side, 3).side];
            }
            for (int turn = 0; turn < 4; ++turn) check(game.endTurn().ok, "advance whole round");
        }
        for (int side = 0; side < 4; ++side)
            for (int foe = 0; foe < 4; ++foe)
                check(encounters[side][foe] == (side == foe ? 0 : 2), "four-way rotation treats every matchup equally");
    }
    {
        Game game = testGame(decks, MatchFormat::Doubles);
        game.start();
        Card attacker;
        attacker.id = 987654;
        attacker.name = "Lane attacker";
        attacker.type = CardType::Creature;
        attacker.attack = 5;
        attacker.defense = 7;
        Card defender = attacker;
        defender.name = "Lane defender";
        defender.attack = 2;
        game.mutablePlayerForTests(3).lanes[0].creature = attacker;
        game.mutablePlayerForTests(3).lanes[2].creature = attacker;
        auto blocker = game.opposingLane(3, 0);
        game.mutablePlayerForTests(blocker.side).lanes[blocker.lane].creature = defender;
        for (int i = 0; i < 4; ++i) {
            checkPairs(game, i);
            check(game.player(i).hp == kDoublesHp, "each team begins with 40 HP");
        }
        check(game.teammates(0, 2) && game.teammates(1, 3), "opposite seats are teammates");
        Card discardSpell;
        discardSpell.id = cp8::GossamerBeam;
        discardSpell.type = CardType::Spell;
        discardSpell.cost = 0;
        discardSpell.landscape = LandscapeType::Rainbow;
        auto& hand = game.mutablePlayerForTests(0).hand;
        hand.push_back(discardSpell);
        const int spellIndex = static_cast<int>(hand.size()) - 1;
        const std::vector<Target> eligible = game.legalTargetsFor(spellIndex, 0);
        check(eligible == std::vector<Target>{{1, -1, true}, {3, -1, true}}, "choose either opponent, but never your teammate");
        check(!game.playCardWithTargets(spellIndex, 0, {{2, -1, true}}).ok, "engine rejects a hostile target on your team");
        for (int i = 0; i < 3; ++i) {
            check(game.openingRestricted() && game.activePlayer() == i, "first three turns restrict fighting and Floop");
            check(game.startFight().ok, "opening passes without a fight");
        }
        check(!game.openingRestricted() && game.activePlayer() == 3 && game.startFight().ok, "fourth turn may fight");
        const FightPreview guarded = game.previewFight(0);
        check(guarded.valid && !guarded.direct && guarded.damageDealt == 5 && guarded.damageTaken == 2, "preview finds the real opposing lane");
        check(game.fightWith(0).ok && game.player(blocker.side).lanes[blocker.lane].damage == 5 &&
              game.player(3).lanes[0].damage == 2, "both creatures take damage in the correct lanes");
        check(game.fightWith(2).ok && game.player(0).hp == 35 && game.player(2).hp == 35 &&
              game.player(1).hp == 40 && game.player(3).hp == 40, "one direct hit updates both opposing teammates' shared HP");
        check(game.forfeit(2).ok && game.won(1) && game.won(3) && !game.won(0), "a team wins together");
    }
    std::cout << "Seat rotation, opening rules, paired combat, shared HP and elimination OK\n";
}

void testMatch(const std::vector<BuiltDeck>& decks, MatchFormat format, std::uint16_t port, int gameOffset) {
    const int seats = seatsFor(format);
    Table table(decks, port, format);
    for (int side = 1; side < seats; ++side) table.join("Guest " + std::to_string(side), (side + gameOffset) % static_cast<int>(decks.size()));
    table.until([&] { return table.host().guests().size() == static_cast<std::size_t>(seats - 1); }, "all guests are visible");
    const auto guests = table.host().guests();
    for (const auto& guest : guests) check(table.host().approve(guest.id), "admit guest");
    if (format == MatchFormat::Doubles) {
        table.host().choosePartner(guests.back().id);
        check(table.host().partnerId() == guests.back().id, "host selects partner");
    }
    check(table.host().canStart() && !table.host().started(), "approval alone doesn't start the match");
    check(table.host().startMatch(), "start match");
    table.until([&] { return std::all_of(table.games.begin(), table.games.end(), [](const auto& game) { return game.has_value(); }); }, "every approved guest receives seating");
    if (format == MatchFormat::Doubles) check(table.game().player(2).name == guests.back().name, "chosen partner occupies opposite seat");
    check(table.game().playerCount() == seats && table.game().format() == format, "host-selected format is respected");
    table.checkHashes();

    check(!table.sessions[1]->submit(*table.games[1], Command::keep(0)).ok, "a guest can't act for host");
    if (seats > 2) {
        check(table.sessions[1]->submit(*table.games[1], Command::mulligan(table.sessions[1]->mySide())).ok, "first guest asks to mulligan");
        check(table.sessions[2]->submit(*table.games[2], Command::mulligan(table.sessions[2]->mySide())).ok, "second guest may ask concurrently");
        table.until([&] {
            return table.game().player(table.sessions[1]->mySide()).mulligansUsed == 1 &&
                   table.game().player(table.sessions[2]->mySide()).mulligansUsed == 1;
        }, "both initial choices accepted");
        table.checkHashes();
    }
    for (std::size_t i = 0; i < table.sessions.size(); ++i) {
        auto& peer = *table.sessions[i];
        check(peer.submit(*table.games[i], Command::keep(peer.mySide())).ok, "everyone keeps their hand");
    }
    table.until([&] { return table.game().started(); }, "last keep starts the game");
    table.checkHashes();

    if (seats > 2) {
        const int from = table.sessions[1]->mySide();
        table.sessions[1]->sendChat(2);
        std::optional<OnlineChat> hostMessage;
        std::optional<OnlineChat> guestMessage;
        table.until([&] {
            if (!hostMessage) hostMessage = table.host().takeChat();
            if (!guestMessage) guestMessage = table.sessions[2]->takeChat();
            return hostMessage && guestMessage;
        }, "chat reaches host and a different guest");
        check(hostMessage->side == from && guestMessage->side == from && guestMessage->message == 2, "chat shows the correct sender");
    }

    int actions = 0;
    bool triedStale = false;
    while (table.game().phase() != Phase::Over && table.game().turnNumber() < 420 && actions < 4500) {
        const PendingChoice* choice = table.game().pendingChoice();
        const int actor = choice ? choice->player : table.game().activePlayer();
        const std::size_t connection = table.connectionFor(actor);
        if (!triedStale && actor != 0 && !choice && table.game().phase() == Phase::Main) {
            triedStale = true;
            Game stale = *table.games[connection];
            stale.mutablePlayerForTests(actor).hp -= 1;
            check(table.sessions[connection]->submit(stale, Command::draw(1)).ok, "test client sends a stale move");
            table.until([&] { return table.sessions[connection]->awaiting() == 0; }, "stale move answered");
            check(table.sessions[connection]->takeNotice().has_value(), "stale state refused");
        }
        check(botStepCommand(*table.games[connection], actor, [&](const Command& command) {
            return table.sessions[connection]->submit(*table.games[connection], command);
        }), "bot must find a legal move");
        ++actions;
        table.tick();
        if (connection != 0) table.until([&] { return table.sessions[connection]->awaiting() == 0; }, "author receives an acknowledgement");
        table.checkHashes();
    }
    check(triedStale, "stale validation was exercised");
    check(table.game().phase() == Phase::Over, std::string(formatName(format)) + " finished with the current decks");
    std::cout << formatName(format) << " finished after " << table.game().turnNumber() << " turns and " << actions << " synchronized moves\n";

    const auto oldHash = stateHash(table.game());
    const auto winner = table.game().winner();
    for (auto& peer : table.sessions) peer->requestRematch();
    table.until([&] { return !table.game().started() && stateHash(table.game()) != oldHash; }, "everyone agrees to a new deal");
    table.checkHashes();
    if (format == MatchFormat::Doubles && winner) {
        for (std::size_t i = 0; i < table.sessions.size(); ++i) {
            auto& peer = *table.sessions[i];
            check(peer.submit(*table.games[i], Command::keep(peer.mySide())).ok, "keep in second doubles match");
        }
        table.until([&] { return table.game().started(); }, "doubles rematch starts");
        check(table.game().activePlayer() % 2 == *winner, "a previous winning teammate opens the doubles rematch");
    }
    if (format == MatchFormat::FourWay) {
        const int leaver = table.sessions[1]->mySide();
        table.sessions[1]->leave();
        table.until([&] { return !table.game().alive(leaver) && !table.games[2]->alive(leaver) && !table.games[3]->alive(leaver); },
                    "a departing guest is eliminated on all remaining peers");
        check(!table.game().winner() && table.host().connected(), "the remaining players can continue");
        check(!table.host().canRematch() && !table.sessions[2]->canRematch() && !table.sessions[3]->canRematch(),
              "every remaining player knows the original lineup cannot rematch");
        check(stateHash(table.game()) == stateHash(*table.games[2]) && stateHash(table.game()) == stateHash(*table.games[3]),
              "remaining games are identical after a departure");
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    try {
        const int repeats = argc > 2 ? std::clamp(std::atoi(argv[2]), 1, 12) : 1;
        const std::filesystem::path dir = argv[1];
        auto cards = parseCardArray(nlohmann::json::parse(readText(dir / "cards_cache.json"))).cards;
        attachAbilities(cards);
        std::vector<std::string> errors;
        std::vector<BuiltDeck> decks;
        for (const auto& def : parseDeckDefs(readText(dir / "decks.json"), errors)) {
            auto deck = buildDeck(def, cards);
            if (Game::validateDeck(deck.cards)) continue;
            decks.push_back(std::move(deck));
        }
        check(decks.size() >= 4, "the current four decks are available");
        testAdmission(decks);
        testRules(decks);
        std::uint16_t port = 47910;
        for (int i = 0; i < repeats; ++i) {
            for (const MatchFormat format : {MatchFormat::Duel, MatchFormat::ThreeWay, MatchFormat::FourWay, MatchFormat::Doubles})
                testMatch(decks, format, port++, i);
        }
        std::cout << "All online checks passed on 127.0.0.1\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
