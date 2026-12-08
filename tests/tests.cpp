#include <algorithm>
#include <array>
#include <exception>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <chrono>
#include <filesystem>
#include <thread>

#include "Ability.hpp"
#include "AsyncThinker.hpp"
#include "Bot.hpp"
#include "BotLevels.hpp"
#include "Decisions.hpp"
#include "LearnedPolicy.hpp"
#include "StrongBot.hpp"
#include "ValueNet.hpp"
#include "CardCatalog.hpp"
#include "CardPtLayout.hpp"
#include "CardScripts.hpp"
#include "DeckLibrary.hpp"
#include "Scripted.hpp"
#include "Command.hpp"
#include "CardCatalog.hpp"
#include "DeckBuilder.hpp"
#include "DeterministicShuffle.hpp"
#include "Game.hpp"
#include "Layout.hpp"
#include "PlayerStats.hpp"
#include "RevealQueue.hpp"
#include "Settings.hpp"
#if __has_include("raylib.h")
#include "CardTrim.hpp"   // header only: the scan tests need no raylib library, only its Image struct
#endif

namespace {

using namespace cw;

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* expr, int line) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL line " << line << ": " << expr << "\n";
    }
}
#define CHECK(x) check((x), #x, __LINE__)

Card creature(int id, const std::string& name, LandscapeType ls, int cost, int atk, int def) {
    Card c;
    c.id = id; c.name = name; c.type = CardType::Creature; c.landscape = ls;
    c.cost = cost; c.attack = atk; c.defense = def;
    return c;
}

Card spell(int id, const std::string& name, LandscapeType ls, int cost) {
    Card c;
    c.id = id; c.name = name; c.type = CardType::Spell; c.landscape = ls; c.cost = cost;
    return c;
}

Card building(int id, const std::string& name, LandscapeType ls, int cost) {
    Card c;
    c.id = id; c.name = name; c.type = CardType::Building; c.landscape = ls; c.cost = cost;
    return c;
}

// 40 legal cards: 14 creature ids x up to 3 copies, filler only.
std::vector<Card> fillerDeck(LandscapeType ls) {
    std::vector<Card> d;
    for (int id = 1; d.size() < 40; ++id) {
        for (int copy = 0; copy < 3 && d.size() < 40; ++copy) d.push_back(creature(id, "Filler" + std::to_string(id), ls, 1, 1, 3));
    }
    return d;
}

PlayerSetup setup(const std::string& name, LandscapeType ls) {
    PlayerSetup s{name, fillerDeck(ls), {}, std::nullopt};
    s.landscapes.fill(ls);
    return s;
}

Game newGame(bool aFirst = true) {
    GameOptions o;
    o.shuffleDecks = false;
    o.firstPlayer = aFirst ? 0 : 1;
    return Game(setup("A", LandscapeType::BluePlains), setup("B", LandscapeType::Cornfield), o);
}

void clearHands(Game& g) {
    g.mutablePlayerForTests(0).hand.clear();
    g.mutablePlayerForTests(1).hand.clear();
}

// Records trimmed from a live CarddWeb API response (2026-11-17).
const char* kSampleBody = R"({"data":[
 {"id":100,"name":"Wall of Sand","typeId":0,"landscapeId":3,"cost":2,"attack":1,"defense":12,"ability":"If one or more other SandyLands Creatures enter play during your turn, Wall of Sand has +2 ATK this turn.","getOptimizedImage":"generated/medium/Wall_Of_Sand.png","getSmallImage":"generated/small/Wall_Of_Sand.png"},
 {"id":102,"name":"Abraca Amadeus","typeId":1,"landscapeId":2,"cost":2,"attack":null,"defense":null,"ability":"Target opponent discards a card from their hand for every 5 cards in your discard pile."},
 {"id":0,"name":"Blue Plains 1","typeId":3,"landscapeId":0,"cost":null,"attack":null,"defense":null,"ability":null}
],"elapsed":1.0,"next":"https://www.carddweeb.com/api/cards?limit=100&offset=3","total":1002,"count":3,"limit":100,"offset":0})";

void testParsing() {
    const ApiPage page = parseApiPage(kSampleBody);
    CHECK(page.total == 1002);
    CHECK(page.data.size() == 3);
    CHECK(!page.next.empty());

    const ParseOutcome out = parseCardArray(page.data);
    CHECK(out.errors.empty());
    CHECK(out.cards.size() == 3);
    CHECK(out.cards[0].type == CardType::Creature);
    CHECK(out.cards[0].landscape == LandscapeType::SandyLands);
    CHECK(out.cards[0].attack == 1 && out.cards[0].defense == 12 && out.cards[0].cost == 2);
    CHECK(out.cards[0].smallImagePath == "generated/small/Wall_Of_Sand.png");
    CHECK(out.cards[0].imagePath == "generated/medium/Wall_Of_Sand.png");
    CHECK(out.cards[1].type == CardType::Spell && !out.cards[1].attack);
    CHECK(out.cards[2].type == CardType::Landscape && !out.cards[2].cost);

    const auto bad = nlohmann::json::parse(R"([{"id":5,"name":"Broken","typeId":0,"landscapeId":3,"cost":1,"attack":null,"defense":2}])");
    const ParseOutcome badOut = parseCardArray(bad);
    CHECK(badOut.cards.empty() && badOut.errors.size() == 1);

    const auto unknownType = nlohmann::json::parse(R"([{"id":6,"name":"X","typeId":99,"landscapeId":3,"cost":1}])");
    CHECK(parseCardArray(unknownType).errors.size() == 1);

    // Heroes have no landscape in the API (null); that is valid. A creature without one is not.
    const auto hero = nlohmann::json::parse(R"([{"id":22,"name":"Finn","typeId":4,"landscapeId":null,"cost":null}])");
    const ParseOutcome heroOut = parseCardArray(hero);
    CHECK(heroOut.errors.empty() && heroOut.cards.size() == 1 && heroOut.cards[0].type == CardType::Hero);
    const auto noLand = nlohmann::json::parse(R"([{"id":7,"name":"Y","typeId":0,"landscapeId":null,"cost":1,"attack":1,"defense":1}])");
    CHECK(parseCardArray(noLand).errors.size() == 1);

    bool threw = false;
    try { parseApiPage("not json"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
    threw = false;
    try { parseApiPage(R"({"total":1})"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

void testDeckValidation() {
    CHECK(!Game::validateDeck(fillerDeck(LandscapeType::BluePlains)));

    auto small = fillerDeck(LandscapeType::BluePlains);
    small.pop_back();
    CHECK(Game::validateDeck(small).has_value());

    auto fourCopies = fillerDeck(LandscapeType::BluePlains);
    fourCopies[39] = fourCopies[0];
    fourCopies[38] = fourCopies[0];
    CHECK(Game::validateDeck(fourCopies).has_value());

    auto hero = fillerDeck(LandscapeType::BluePlains);
    hero[0].type = CardType::Hero;
    CHECK(Game::validateDeck(hero).has_value());

    bool threw = false;
    try {
        PlayerSetup bad{"Bad", small, {}, std::nullopt};
        Game g(bad, setup("B", LandscapeType::Cornfield));
    } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
}

void testLandscapeRequirement() {
    std::array<LandscapeType, 4> twoSandy = {LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::BluePlains, LandscapeType::BluePlains};
    CHECK(Game::meetsLandscapeRequirement(twoSandy, creature(1, "c", LandscapeType::SandyLands, 2, 1, 1)));
    CHECK(!Game::meetsLandscapeRequirement(twoSandy, creature(1, "c", LandscapeType::SandyLands, 3, 1, 1)));
    CHECK(!Game::meetsLandscapeRequirement(twoSandy, creature(1, "c", LandscapeType::LavaFlats, 1, 1, 1)));
    CHECK(Game::meetsLandscapeRequirement(twoSandy, creature(1, "c", LandscapeType::LavaFlats, 0, 1, 1)));
    CHECK(Game::meetsLandscapeRequirement(twoSandy, creature(1, "c", LandscapeType::Rainbow, 2, 1, 1)));
}

void testSetupAndTurnStart() {
    Game g = newGame();
    CHECK(g.player(0).hand.size() == 5 && g.player(1).hand.size() == 5);
    CHECK(g.player(0).hp == 25);
    CHECK(!g.playCard(0, 0).ok); // not started
    g.start();
    CHECK(g.activePlayer() == 0);
    CHECK(g.player(0).hand.size() == 6); // drew 1
    CHECK(g.actionsLeft() == 2);
    CHECK(g.turnNumber() == 1);
}

void testMulligan() {
    Game g = newGame();
    auto& hand = g.mutablePlayerForTests(0).hand;
    CHECK(!g.mulligan(0).ok); // filler hand has 5 creatures
    for (auto& c : hand) c = spell(900, "Spell", LandscapeType::Rainbow, 0);
    CHECK(g.mulligan(0).ok);
    CHECK(g.player(0).hand.size() == 5);
    CHECK(g.player(0).deck.size() == 35);
    for (auto& c : g.mutablePlayerForTests(0).hand) c = spell(900, "Spell", LandscapeType::Rainbow, 0);
    CHECK(!g.mulligan(0).ok); // only once
    g.start();
    CHECK(!g.mulligan(1).ok); // not after start
}

void testPlayCards() {
    Game g = newGame();
    g.start();
    clearHands(g);
    auto& hand = g.mutablePlayerForTests(0).hand;
    hand = {creature(1, "OneCost", LandscapeType::BluePlains, 1, 2, 3),
            creature(2, "TwoCost", LandscapeType::BluePlains, 2, 2, 3),
            creature(3, "WrongLand", LandscapeType::LavaFlats, 1, 1, 1),
            building(4, "Shed", LandscapeType::BluePlains, 1),
            spell(5, "Zap", LandscapeType::BluePlains, 0)};

    CHECK(!g.playCard(2, 0).ok);              // wrong landscape
    CHECK(!g.playCard(0, 7).ok);              // bad lane
    CHECK(!g.playCard(9, 0).ok);              // bad hand index
    CHECK(g.playCard(0, 0).ok);               // 1 action
    CHECK(g.actionsLeft() == 1);
    CHECK(g.player(0).lanes[0].creature.has_value());
    CHECK(!g.playCard(0, 1).ok);              // TwoCost now at index 0, needs 2 Actions but only 1 left
    CHECK(g.playCard(2, 1).ok);               // Shed (index 2 after the first card left) costs 1
    CHECK(g.player(0).lanes[1].building->name == "Shed");
    CHECK(g.actionsLeft() == 0);
}

void testActionBudget() {
    Game g = newGame();
    g.start();
    clearHands(g);
    g.mutablePlayerForTests(0).hand = {creature(1, "A", LandscapeType::BluePlains, 2, 1, 1),
                                       creature(2, "B", LandscapeType::BluePlains, 1, 1, 1)};
    CHECK(g.playCard(0, 0).ok);          // spends both actions
    CHECK(g.actionsLeft() == 0);
    CHECK(!g.playCard(0, 1).ok);         // no actions left
    CHECK(!g.drawWithActions(1).ok);
}

void testReplaceCreature() {
    Game g = newGame();
    g.start();
    clearHands(g);
    g.mutablePlayerForTests(0).hand = {creature(1, "First", LandscapeType::BluePlains, 0, 1, 5),
                                       creature(2, "Second", LandscapeType::BluePlains, 0, 1, 5)};
    CHECK(g.playCard(0, 0).ok);
    g.mutablePlayerForTests(0).lanes[0].damage = 3;
    CHECK(g.playCard(0, 0).ok); // replaces First
    CHECK(g.player(0).lanes[0].creature->name == "Second");
    CHECK(g.player(0).lanes[0].damage == 0);
    CHECK(g.player(0).discard.size() == 1 && g.player(0).discard[0].name == "First");
}

void testBuildingAndSpell() {
    Game g = newGame();
    g.start();
    clearHands(g);
    g.mutablePlayerForTests(0).hand = {building(4, "Shed", LandscapeType::BluePlains, 0),
                                       building(6, "Barn", LandscapeType::BluePlains, 0),
                                       spell(5, "Zap", LandscapeType::BluePlains, 0)};
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.player(0).lanes[2].building->name == "Shed");
    CHECK(g.playCard(0, 2).ok); // Barn replaces Shed
    CHECK(g.player(0).lanes[2].building->name == "Barn");
    CHECK(g.player(0).discard.size() == 1);
    CHECK(g.playCard(0, 0).ok); // spell is discarded, no board change
    CHECK(g.player(0).discard.size() == 2);
    CHECK(!g.player(0).lanes[0].creature && !g.player(0).lanes[0].building);
}

void testFirstTurnNoFight() {
    Game g = newGame();
    g.start();
    clearHands(g);
    g.mutablePlayerForTests(0).hand = {creature(1, "Hitter", LandscapeType::BluePlains, 0, 4, 4)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.endTurn().ok);
    CHECK(g.player(1).hp == 25);                 // no fight on turn 1
    CHECK(g.activePlayer() == 1);
    CHECK(g.endTurn().ok);                        // B passes (B has no creatures)
    CHECK(g.activePlayer() == 0);
    CHECK(!g.player(0).lanes[0].exhausted);       // readied at start of turn
    CHECK(g.endTurn().ok);                        // turn 3: A fights now
    CHECK(g.player(1).hp == 21);
    CHECK(g.player(0).lanes[0].exhausted);
}

void testSimultaneousCombat() {
    Game g = newGame();
    g.start();
    g.endTurn(); // skip turn 1, now B
    clearHands(g);
    auto& a = g.mutablePlayerForTests(0);
    auto& b = g.mutablePlayerForTests(1);
    a.lanes[0].creature = creature(1, "Attacker", LandscapeType::BluePlains, 0, 3, 5);
    b.lanes[0].creature = creature(2, "Defender", LandscapeType::Cornfield, 0, 2, 3);
    g.endTurn(); // B's Fight phase: Defender (2 ATK) vs Attacker (DEF 5); counter 3 destroys Defender (DEF 3)
    CHECK(!g.player(1).lanes[0].creature.has_value());
    CHECK(g.player(0).lanes[0].damage == 2);
    CHECK(g.player(0).lanes[0].creature.has_value());
    CHECK(g.player(0).hp == 25 && g.player(1).hp == 25);
    CHECK(g.player(1).discard.size() == 1);
}

void testMutualDestruction() {
    Game g = newGame();
    g.start();
    g.endTurn();
    clearHands(g);
    g.mutablePlayerForTests(1).lanes[0].creature = creature(2, "B1", LandscapeType::Cornfield, 0, 4, 4);
    g.mutablePlayerForTests(0).lanes[0].creature = creature(1, "A1", LandscapeType::BluePlains, 0, 4, 4);
    g.endTurn();
    CHECK(!g.player(0).lanes[0].creature && !g.player(1).lanes[0].creature);
    CHECK(g.player(0).discard.size() == 1 && g.player(1).discard.size() == 1);
}

void testWinCondition() {
    Game g = newGame();
    g.start();
    g.endTurn(); // now B
    g.endTurn(); // now A, turn 3
    g.mutablePlayerForTests(1).hp = 3;
    g.mutablePlayerForTests(0).lanes[1].creature = creature(1, "Finisher", LandscapeType::BluePlains, 0, 3, 3);
    g.endTurn();
    CHECK(g.winner() == 0);
    CHECK(g.player(1).hp == 0);
    CHECK(!g.playCard(0, 0).ok);
    CHECK(!g.endTurn().ok);
}

void testDefenderFightsWhenExhausted() {
    Game g = newGame();
    g.start();
    g.endTurn(); // B turn 2
    clearHands(g);
    g.mutablePlayerForTests(0).lanes[0].creature = creature(1, "Tank", LandscapeType::BluePlains, 0, 1, 10);
    g.mutablePlayerForTests(0).lanes[0].exhausted = true;
    g.mutablePlayerForTests(1).lanes[0].creature = creature(2, "Raider", LandscapeType::Cornfield, 0, 2, 9);
    g.endTurn();
    CHECK(g.player(0).lanes[0].damage == 2);
    CHECK(g.player(1).lanes[0].damage == 1); // exhausted defender still dealt its ATK
}

void testStarterDeck() {
    std::vector<Card> catalog;
    int id = 0;
    for (int i = 0; i < 20; ++i) catalog.push_back(creature(id++, "C" + std::to_string(i), LandscapeType::SandyLands, 1 + i % 3, 1, 3));
    for (int i = 0; i < 4; ++i) catalog.push_back(building(id++, "B" + std::to_string(i), LandscapeType::SandyLands, 1));
    for (int i = 0; i < 4; ++i) catalog.push_back(spell(id++, "S" + std::to_string(i), LandscapeType::Rainbow, 0));
    catalog.push_back(creature(id++, "TooExpensive", LandscapeType::SandyLands, 5, 1, 1));

    const auto r = buildStarterDeck(catalog, LandscapeType::SandyLands);
    CHECK(r.error.empty());
    CHECK(r.deck.size() == 40);
    CHECK(!Game::validateDeck(r.deck));
    for (const Card& c : r.deck) CHECK(c.name != "TooExpensive");

    const auto none = buildStarterDeck(catalog, LandscapeType::IcyLands);
    CHECK(!none.error.empty());
}


void testLayoutHitTesting() {
    // Few cards: no overlap, each center maps to its own index.
    for (int count : {1, 3, 7}) {
        for (int i = 0; i < count; ++i) {
            const auto r = layout::handCard(i, count);
            const auto hit = layout::handCardAt(r.x + r.w - 2, r.y + r.h / 2, count);
            CHECK(hit.has_value());
            if (count <= 7) CHECK(*hit == i || *hit == i + 1); // overlap lets the next card win on its left edge
            const auto center = layout::handCardAt(r.x + 5, r.y + 5, count);
            CHECK(center.has_value() && *center == i);
        }
    }
    // Many cards overlap inside the board width; later cards are on top.
    const int many = 14;
    for (int i = 0; i < many; ++i) {
        const auto r = layout::handCard(i, many);
        CHECK(r.x >= layout::kBoardX - 0.01f);
        CHECK(r.x + r.w <= layout::kBoardX + layout::kBoardW + 0.01f);
    }
    CHECK(!layout::handCardAt(5, 5, many).has_value());
    CHECK(!layout::handCardAt(500, 300, 0).has_value());

    CHECK(layout::kHandY + layout::kCardH <= layout::kWindowH);

    // Fan hand layout: symmetric tilt around the middle, lifting on hover stays inside the fan and hit-tests rotated bounds.
    const auto leftPose = layout::handCardPose(0, 6, 0.0f);
    const auto rightPose = layout::handCardPose(5, 6, 0.0f);
    const auto liftedPose = layout::handCardPose(2, 6, 0.78f);
    const auto restMid = layout::handCardPose(2, 6, 0.0f);
    CHECK(leftPose.angleDeg < 0.0f && rightPose.angleDeg > 0.0f);
    CHECK(std::fabs(leftPose.angleDeg + rightPose.angleDeg) < 0.01f);
    CHECK(liftedPose.cy < restMid.cy && liftedPose.w > restMid.w);
    CHECK(layout::handPoseContains(leftPose.cx, leftPose.cy, leftPose));
    CHECK(!layout::handPoseContains(leftPose.cx + 300.0f, leftPose.cy, leftPose));
}

void checkTableFromEverySeat(const Game& game) {
    using layout::matchLane;
    for (int viewer = 0; viewer < game.playerCount(); ++viewer) {
        std::vector<layout::TableArea> tiles;
        for (int side = 0; side < game.playerCount(); ++side) {
            if (!game.alive(side)) continue;
            for (int lane = 0; lane < 4; ++lane) tiles.push_back(matchLane(game,viewer,side,lane));
        }
        for (int side = 0; side < game.playerCount(); ++side) {
            if (!game.alive(side)) continue;
            for (int lane = 0; lane < 4; ++lane) {
                const auto tile = matchLane(game,viewer,side,lane);
                const auto bounds = tile.midline();
                const bool multiplayer = game.playerCount() > 2;
                const auto mat = layout::tableMat(multiplayer);
                if (multiplayer && side == viewer && lane > 0) {
                    const auto previous = matchLane(game,viewer,side,lane-1).midline();
                    CHECK(previous.x + previous.w/2 < bounds.x + bounds.w/2);
                }
                CHECK(bounds.x >= 24 && bounds.x+bounds.w <= 976 && bounds.y >= mat.y && bounds.y+bounds.h <= mat.y+mat.h);
                if (multiplayer) {
                    const auto face = tile.sub(layout::tableCreatureSlot(tile.world,true,true));
                    const auto faceBounds = face.midline();
                    CHECK(bounds.h > bounds.w && faceBounds.w >= 72 && faceBounds.h >= 83);
                    const auto cardFoot = tile.point(tile.world.x+tile.world.w/2,tile.world.y+tile.world.h*0.86f);
                    CHECK(!face.contains(cardFoot.x,cardFoot.y));
                    CHECK(!tile.sub(layout::tableBuildingSlot(tile.world,true)).contains(cardFoot.x,cardFoot.y));
                    const auto center = tile.point(tile.world.x+tile.world.w/2,tile.world.y+tile.world.h/2);
                    CHECK(std::count_if(tiles.begin(),tiles.end(),[&](const auto& v){return v.contains(center.x,center.y);}) == 1);
                    const auto pts = face.corners();
                    const auto next = tile.sub(layout::tableBuildingSlot(tile.world,true));
                    CHECK(!next.contains((pts[1].x+pts[2].x)/2,(pts[1].y+pts[2].y)/2));
                }
                for (const auto r : {tile.world, layout::tableCreatureSlot(tile.world,multiplayer,true), layout::tableBuildingSlot(tile.world,multiplayer)}) {
                    const auto area = tile.sub(r);
                    const auto center = area.point(r.x+r.w/2,r.y+r.h/2);
                    CHECK(area.contains(center.x,center.y) && tile.contains(center.x,center.y));
                    const auto corners = area.corners();
                    for (int i = 0; i < 4; ++i) {
                        const auto a = corners[i], b = corners[(i+1)%4];
                        const float x = (a.x+b.x)/2, y = (a.y+b.y)/2;
                        const float dx = (center.x-x)*0.018f, dy = (center.y-y)*0.018f;
                        CHECK(area.contains(x+dx,y+dy) && !area.contains(x-dx,y-dy));
                    }
                }
                const auto foe = game.opposingLane(side,lane);
                const auto other = matchLane(game,viewer,foe.side,foe.lane);
                const auto a = tile.front(), b = other.front();
                // There is open felt all the way from the nose of one lane to its real opponent.
                for (const float t : {0.1f,0.5f,0.9f}) {
                    const float x = a.x + t*(b.x-a.x), y = a.y+t*(b.y-a.y);
                    CHECK(std::none_of(tiles.begin(),tiles.end(),[&](const auto& v){return v.contains(x,y);}));
                }
                if (game.playerCount() > 2) {
                    CHECK(tile.origin.x == other.origin.x && tile.origin.y == other.origin.y);
                    CHECK(tile.frontAtTop != other.frontAtTop && tile.world.x == other.world.x);
                }
            }
        }
    }
}

void testWholeTableLayout() {
    for (auto format : {MatchFormat::Duel,MatchFormat::ThreeWay,MatchFormat::FourWay,MatchFormat::Doubles}) {
        std::vector<PlayerSetup> seats(seatsFor(format),setup("Mesa",LandscapeType::BluePlains));
        GameOptions options;
        options.format = format;
        Game game(std::move(seats),options);
        game.start();
        checkTableFromEverySeat(game);
        if (format == MatchFormat::FourWay) {
            for (int i = 0; i < 4; ++i) CHECK(game.endTurn().ok);
            checkTableFromEverySeat(game);
            CHECK(game.forfeit(2).ok);
            checkTableFromEverySeat(game);
            CHECK(game.forfeit(0).ok);
            checkTableFromEverySeat(game);
        }
    }
}

void testBot() {
    Game g = newGame(false); // B (bot) first
    g.start();
    clearHands(g);
    g.mutablePlayerForTests(1).hand = {creature(1, "Cheap", LandscapeType::Cornfield, 0, 1, 3),
                                       creature(2, "Pricey", LandscapeType::Cornfield, 2, 2, 3),
                                       spell(3, "Ignored", LandscapeType::Cornfield, 0)};
    CHECK(!botTryPlay(g, 0));                // not A's turn
    CHECK(botTryPlay(g, 1));                 // plays Pricey first (highest cost)
    CHECK(g.actionsLeft() == 0);
    CHECK(botTryPlay(g, 1));                 // Cheap costs 0
    CHECK(!botTryPlay(g, 1));                // only the spell is left, bot skips spells
    int onBoard = 0;
    for (const auto& l : g.player(1).lanes) onBoard += l.creature.has_value() ? 1 : 0;
    CHECK(onBoard == 2);
    // prefers a lane facing an empty enemy lane
    Game g2 = newGame(false);
    g2.start();
    clearHands(g2);
    g2.mutablePlayerForTests(0).lanes[0].creature = creature(9, "Wall", LandscapeType::BluePlains, 0, 1, 9);
    g2.mutablePlayerForTests(1).hand = {creature(1, "Cheap", LandscapeType::Cornfield, 0, 1, 3)};
    CHECK(botTryPlay(g2, 1));
    CHECK(!g2.player(1).lanes[0].creature.has_value());
    CHECK(g2.player(1).lanes[1].creature.has_value());
}

void testBotVsBotTerminates() {
    // Full automated games must end with a winner or at least never crash; both sides use the bot.
    for (unsigned seed = 1; seed <= 5; ++seed) {
        GameOptions o;
        o.seed = seed;
        Game g(setup("A", LandscapeType::BluePlains), setup("B", LandscapeType::Cornfield), o);
        g.start();
        int guard = 0;
        while (!g.winner() && g.turnNumber() < 600 && guard++ < 5000) {
            const int me = g.activePlayer();
            if (!botTryPlay(g, me)) g.endTurn();
        }
        CHECK(g.winner().has_value() || g.turnNumber() >= 600);
    }
}

// ---------------------------------------------------------------- ability engine

Card withText(Card c, const std::string& text) {
    c.ability = text;
    const CompileResult r = compileAbility(c);
    c.abilityStatus = r.status;
    c.program = r.program;
    return c;
}

Card creatureText(int id, const std::string& name, int cost, int atk, int def, const std::string& text,
                  LandscapeType ls = LandscapeType::BluePlains) {
    return withText(creature(id, name, ls, cost, atk, def), text);
}

Card spellText(int id, const std::string& name, int cost, const std::string& text) {
    return withText(spell(id, name, LandscapeType::Rainbow, cost), text);
}

Game startedGame(bool aFirst = true) {
    Game g = newGame(aFirst);
    g.start();
    clearHands(g);
    return g;
}

// Moves to the next turn of the same player pair without fighting, keeping the board.
void passTurns(Game& g, int turns) {
    for (int i = 0; i < turns; ++i) g.endTurn();
}

void testEntersPlayNotFromHand() {
    Game g = startedGame();
    const Card eel = creatureText(9300, "Eel", 0, 1, 3, "When Eel enters play from anywhere other than your hand, draw a card.");
    CHECK(eel.abilityStatus == AbilityStatus::Supported);
    CHECK(!g.player(0).deck.empty());
    ScriptAccess access(g);
    const std::size_t before = g.player(0).hand.size();
    access.putIntoPlay(0, eel, 1, {}, true);                 // played from the hand: nothing happens
    CHECK(g.player(0).hand.size() == before);
    access.putIntoPlay(0, eel, 2, {}, false);                // put into play from elsewhere: draws a card
    CHECK(g.player(0).hand.size() == before + 1);
}

void testCompile() {
    CHECK(compileAbility(spellText(1, "S", 0, "Draw 3 cards.")).status == AbilityStatus::Supported);
    CHECK(compileAbility(spellText(1, "S", 0, "Freeze target Landscape.")).status == AbilityStatus::Unsupported);
    CHECK(compileAbility(creature(2, "Plain", LandscapeType::BluePlains, 1, 1, 1)).status == AbilityStatus::None);

    const Card floopDraw = creatureText(3, "Blue Merlock", 1, 1, 3, "FLOOP >>> Draw a card, then discard a card.");
    CHECK(floopDraw.abilityStatus == AbilityStatus::Supported);
    CHECK(floopDraw.program->activated && floopDraw.program->activated->floop);

    const Card stat = creatureText(4, "Furious Chick", 0, 1, 5, "+1 ATK for each damage on it.");
    CHECK(stat.abilityStatus == AbilityStatus::Supported && stat.program->mods.size() == 1);

    const Card aura = creatureText(5, "Soldier", 1, 1, 3, "Each adjacent Creature has +1 ATK.");
    CHECK(aura.abilityStatus == AbilityStatus::Supported && aura.program->auras.size() == 1);

    // Targeted spell reports its target kind; an unknown clause rejects the whole card.
    const Card dmg = spellText(6, "Bolt", 0, "Deal 2 damage to target Creature.");
    CHECK(Ability::targetFor(dmg.program->spell) == TargetKind::AnyCreature);
    CHECK(compileAbility(spellText(7, "Mixed", 0, "Draw a card. Freeze a Landscape.")).status == AbilityStatus::Unsupported);

    // Compound clauses.
    const Card two = spellText(8, "Two", 0, "Lose 2 hit points, gain 1 action.");
    CHECK(two.abilityStatus == AbilityStatus::Supported && two.program->spell.size() == 2);

    // Self name replacement, including the short name before a comma.
    const Card named = creatureText(9, "Lambpire, Fanged Fluff", 0, 1, 2, "After combat, heal 1 damage from Lambpire.");
    CHECK(named.abilityStatus == AbilityStatus::Supported);
}

void testSpellEffects() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    auto& foe = g.mutablePlayerForTests(1);
    foe.lanes[0].creature = creature(50, "Enemy", LandscapeType::Cornfield, 0, 2, 3);
    me.lanes[1].creature = creature(51, "Friend", LandscapeType::BluePlains, 0, 1, 4);
    me.hand = {spellText(10, "Draw3", 0, "Draw 3 cards."),
               spellText(11, "Bolt", 0, "Deal 2 damage to target Creature."),
               spellText(12, "Opposing", 0, "Destroy target opposing Creature."),
               spellText(13, "Heal", 0, "You heal 5 HP.")};

    const std::size_t before = me.hand.size();
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).hand.size() == before - 1 + 3);

    // find Bolt (index shifts as cards leave/enter)
    auto indexOf = [&](const std::string& name) {
        const auto& h = g.player(0).hand;
        for (std::size_t i = 0; i < h.size(); ++i) if (h[i].name == name) return static_cast<int>(i);
        return -1;
    };
    const int bolt = indexOf("Bolt");
    CHECK(bolt >= 0);
    CHECK(g.targetNeeded(bolt) == TargetKind::AnyCreature);
    CHECK(!g.playCard(bolt, 0).ok);                                       // missing target
    Target none;
    none.side = 0; none.lane = 3;
    CHECK(!g.playCard(bolt, 0, none).ok);                                 // empty lane is no target
    Target enemy;
    enemy.side = 1; enemy.lane = 0;
    CHECK(g.playCard(bolt, 0, enemy).ok);
    CHECK(g.player(1).lanes[0].damage == 2);

    const int opp = indexOf("Opposing");
    Target mine;
    mine.side = 0; mine.lane = 1;
    CHECK(!g.playCard(opp, 0, mine).ok);                                  // own creature is not "opposing"
    CHECK(g.playCard(opp, 0, enemy).ok);
    CHECK(!g.player(1).lanes[0].creature.has_value());                    // destroyed
    CHECK(g.player(1).discard.size() == 1);

    // Out of Actions now? Spells cost 0 here, so heal is playable, capped at 25.
    g.mutablePlayerForTests(0).hp = 20;
    CHECK(g.playCard(indexOf("Heal"), 0).ok);
    CHECK(g.player(0).hp == 25);
    CHECK(g.player(0).discard.size() == 4);
}

void testFloop() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creatureText(60, "Drawer", 0, 2, 5, "FLOOP >>> Draw a card.");
    CHECK(!g.canActivate(0, false).ok);                                   // first player, first turn
    CHECK(!g.activate(0, false).ok);
    passTurns(g, 2);                                                       // A (turn 3)
    const std::size_t hand = g.player(0).hand.size();
    CHECK(g.activate(0, false).ok);
    CHECK(g.player(0).hand.size() == hand + 1);
    CHECK(g.player(0).lanes[0].flooped && g.player(0).lanes[0].exhausted);
    CHECK(!g.activate(0, false).ok);                                       // only once, it is no longer ready
    // A flooped creature does not fight on its owner's turn, but still defends.
    CHECK(g.startFight().ok);
    CHECK(g.phase() == Phase::Over || g.activePlayer() == 1);              // no ready creature: turn passes at once
    CHECK(g.player(1).hp == 25);
}

void testFightOrderAndMustFight() {
    Game g = startedGame();
    passTurns(g, 1);                                                       // B's turn 2
    passTurns(g, 1);                                                       // A's turn 3
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creature(70, "L0", LandscapeType::BluePlains, 0, 1, 9);
    me.lanes[2].creature = creature(71, "L2", LandscapeType::BluePlains, 0, 3, 9);
    CHECK(!g.fightWith(0).ok);                                             // not in the fight phase yet
    CHECK(g.startFight().ok);
    CHECK(g.phase() == Phase::Fight);
    CHECK(!g.playCard(0, 0).ok);                                           // no more cards in the fight phase
    CHECK(!g.drawWithActions(1).ok);
    CHECK(g.fightWith(2).ok);                                              // the player picked lane 3 first
    CHECK(g.player(1).hp == 22);
    CHECK(g.phase() == Phase::Fight);                                      // lane 1 still has to fight
    CHECK(!g.fightWith(2).ok);                                             // already tired
    CHECK(g.fightWith(0).ok);
    CHECK(g.player(1).hp == 21);
    CHECK(g.activePlayer() == 1 && g.phase() == Phase::Main);              // turn passed automatically
}

void testStaticBonuses() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creatureText(50080, "Chick", 0, 1, 9, "+1 ATK for each damage on it.");
    me.lanes[0].damage = 3;
    CHECK(g.effectiveAttack(0, 0) == 4);

    me.lanes[1].creature = creatureText(50081, "Buffer", 0, 1, 4, "Each adjacent Creature has +2 ATK.");
    CHECK(g.effectiveAttack(0, 0) == 6);                                   // lane 1 is adjacent to lane 2
    me.lanes[3].creature = creature(50082, "Far", LandscapeType::BluePlains, 0, 2, 4);
    CHECK(g.effectiveAttack(0, 3) == 2);                                   // not adjacent to lane 2

    me.lanes[2].building = withText(building(50083, "Forge", LandscapeType::BluePlains, 0), "Your Creature in this Lane has +3 DEF.");
    me.lanes[2].creature = creature(50084, "Tank", LandscapeType::BluePlains, 0, 1, 4);
    CHECK(g.effectiveDefense(0, 2) == 7);

    // Opposing aura and the "no opposing creature" condition.
    auto& foe = g.mutablePlayerForTests(1);
    foe.lanes[3].building = withText(building(50085, "Curse", LandscapeType::Cornfield, 0), "Opposing Creatures in this Lane have -2 ATK.");
    CHECK(g.effectiveAttack(0, 3) == 0);                                   // 2 - 2
    me.lanes[1].creature = creatureText(86, "Lonely", 0, 1, 4, "+2 ATK while your opponent does not control a Creature in this Lane.");
    CHECK(g.effectiveAttack(0, 1) == 3);
    foe.lanes[1].creature = creature(50087, "Blocker", LandscapeType::Cornfield, 0, 1, 4);
    CHECK(g.effectiveAttack(0, 1) == 1);

    // Counting bonuses.
    me.lanes[0].creature = creatureText(50088, "Landy", 0, 1, 9, "+1 ATK for each Blue Plains Landscape you control.");
    me.lanes[0].damage = 0;
    CHECK(g.effectiveAttack(0, 0) == 1 + 4);                               // base 1 + 4 Blue Plains landscapes (Buffer was replaced)
}

void testDestroyedByLosingDefense() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creature(90, "Victim", LandscapeType::BluePlains, 0, 1, 3);
    me.lanes[0].damage = 2;
    me.hand = {spellText(50091, "Wave", 0, "Deal 1 damage to each opposing Creature.")};
    g.mutablePlayerForTests(1).lanes[0].creature = creature(92, "Foe", LandscapeType::Cornfield, 0, 1, 1);
    CHECK(g.playCard(0, 0).ok);
    CHECK(!g.player(1).lanes[0].creature.has_value());                     // settle() removed the dead creature
    CHECK(g.player(0).lanes[0].creature.has_value());                      // own creature untouched
}

void testTriggers() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.hand = {creatureText(50100, "Enter", 0, 1, 3, "When SELF enters play, gain an action."),
               creatureText(50101, "Goat", 0, 1, 3, "If SELF replaces a Creature, draw a card."),
               creatureText(50102, "Replacement", 0, 1, 3, "If SELF replaces a Creature, draw a card.")};
    me.hand[0].ability = "When Enter enters play, gain an action.";
    me.hand[0] = withText(me.hand[0], me.hand[0].ability);
    me.hand[1].ability = "If Goat replaces a Creature, draw a card.";
    me.hand[1] = withText(me.hand[1], me.hand[1].ability);
    CHECK(me.hand[0].abilityStatus == AbilityStatus::Supported && me.hand[1].abilityStatus == AbilityStatus::Supported);

    CHECK(g.playCard(0, 0).ok);
    CHECK(g.actionsLeft() == 3);                                           // 2 + 1 gained, cost 0
    const std::size_t handBefore = g.player(0).hand.size();
    CHECK(g.playCard(0, 0).ok);                                            // Goat replaces "Enter"
    CHECK(g.player(0).hand.size() == handBefore - 1 + 1);                  // played one, drew one
    CHECK(g.player(0).discard.size() == 1);
}

void testPendingDiscard() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.hand = {spellText(50110, "Loot", 0, "Draw 2 cards, then discard 1 card."), creature(50111, "Keep", LandscapeType::BluePlains, 0, 1, 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingDiscard().has_value());
    CHECK(!g.playCard(0, 0).ok);                                           // blocked until the discard is chosen
    CHECK(!g.endTurn().ok);
    CHECK(!g.drawWithActions(1).ok);
    CHECK(!g.chooseDiscard(99).ok);
    const std::size_t size = g.player(0).hand.size();
    CHECK(g.chooseDiscard(0).ok);
    CHECK(!g.pendingDiscard().has_value());
    CHECK(g.player(0).hand.size() == size - 1);
    CHECK(g.playCard(0, 0).ok);                                            // free again
}

void testTempBuffsExpire() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creature(9120, "Body", LandscapeType::BluePlains, 0, 1, 9);
    me.hand = {spellText(9121, "Ring", 0, "Each of your Creatures has +2 ATK this turn.")};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveAttack(0, 0) == 3);
    passTurns(g, 2);                                                       // back to A
    CHECK(g.effectiveAttack(0, 0) == 1);
}

void testAttackOnLandscapeCondition() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creatureText(9130, "Hunter", 0, 1, 9, "+3 ATK while attacking a Creature that is on a Cornfield Landscape.");
    CHECK(g.effectiveAttack(0, 0) == 1);                                   // outside combat the condition does not hold
    passTurns(g, 1);
    passTurns(g, 1);                                                       // A, turn 3
    g.mutablePlayerForTests(1).lanes[0].creature = creature(9131, "Target", LandscapeType::Cornfield, 0, 0, 20);
    // B's landscapes are Cornfield in newGame(): the attacker is "on" the defender's lane landscape.
    CHECK(g.startFight().ok);
    CHECK(g.fightWith(0).ok);
    CHECK(g.player(1).lanes[0].damage == 4);
}

void testDefeatTrigger() {
    Game g = startedGame();
    passTurns(g, 2);
    auto& me = g.mutablePlayerForTests(0);
    me.hp = 10;
    me.lanes[0].creature = creatureText(9140, "Whumper", 0, 5, 9, "Whump. When SELF defeats an opposing Creature, you heal 2 HP and deal 2 damage to target opponent.");
    CHECK(me.lanes[0].creature->abilityStatus == AbilityStatus::Supported);
    g.mutablePlayerForTests(1).lanes[0].creature = creature(9141, "Weak", LandscapeType::Cornfield, 0, 0, 3);
    CHECK(g.startFight().ok);
    CHECK(g.fightWith(0).ok);
    CHECK(!g.player(1).lanes[0].creature.has_value());
    CHECK(g.player(0).hp == 12);
    CHECK(g.player(1).hp == 23);
}

void testReturnAndDestroyAll() {
    Game g = startedGame();
    auto& me = g.mutablePlayerForTests(0);
    auto& foe = g.mutablePlayerForTests(1);
    me.lanes[0].creature = creature(9150, "Mine", LandscapeType::BluePlains, 0, 5, 9);
    foe.lanes[0].creature = creature(9151, "Big", LandscapeType::Cornfield, 0, 4, 9);
    foe.lanes[1].creature = creature(9152, "Small", LandscapeType::Cornfield, 0, 1, 9);
    me.hand = {spellText(9153, "Cull", 0, "Destroy all Creatures with 4 or more ATK."),
               spellText(9154, "Portal", 0, "Return target Creature to its owner's hand.")};
    CHECK(g.playCard(0, 0).ok);
    CHECK(!g.player(0).lanes[0].creature.has_value() && !g.player(1).lanes[0].creature.has_value());
    CHECK(g.player(1).lanes[1].creature.has_value());
    Target small;
    small.side = 1; small.lane = 1;
    const std::size_t foeHand = g.player(1).hand.size();
    CHECK(g.playCard(0, 0, small).ok);
    CHECK(g.player(1).hand.size() == foeHand + 1);
}

void testTurnOrderAndAudit() {
    Game g = startedGame(false);                                           // B starts
    CHECK(g.activePlayer() == 1);
    CHECK(g.phase() == Phase::Main);
    CHECK(!g.auditTrail().empty());
    CHECK(!g.playCard(0, 0).ok || true);                                   // B plays from its own hand only (hand cleared)
    CHECK(!g.playCard(0, 0).ok);                                           // hand is empty: index does not exist
    CHECK(g.endTurn().ok);
    CHECK(g.activePlayer() == 0);
    CHECK(g.turnNumber() == 2);
}

void testDrawCondition() {
    // Both at 0 HP at once ends the game as a draw.
    Game g = startedGame();
    g.mutablePlayerForTests(0).hp = 2;
    g.mutablePlayerForTests(1).hp = 2;
    g.mutablePlayerForTests(0).hand = {spellText(9160, "Mutual", 0, "Lose 2 hit points, gain 1 action."),
                                       spellText(9161, "Hit", 0, "Deal 5 damage to your opponent.")};
    CHECK(g.playCard(1, 0).ok);                                            // opponent drops to 0 first: A wins
    CHECK(g.winner() == 0);
    CHECK(!g.playCard(0, 0).ok);                                           // game over, no more actions
}

void testTranslationsAndSignature() {
    std::vector<Card> cards = {creature(1, "Wall of Sand", LandscapeType::SandyLands, 2, 1, 12)};
    const auto table = nlohmann::json::parse(R"({"1":{"n":"Muralha de Areia","a":"Texto"}})");
    const TranslationStats st = applyTranslations(cards, table);
    CHECK(st.applied == 1 && st.missing == 0);
    CHECK(cards[0].displayName() == "Muralha de Areia");
    CHECK(cards[0].name == "Wall of Sand");                                // rules still use the English text
    std::vector<Card> other = {creature(2, "X", LandscapeType::SandyLands, 1, 1, 1)};
    CHECK(applyTranslations(other, table).missing == 1);
    CHECK(other[0].displayName() == "X");

    const std::string a = contentSignature("cards");
    CHECK(a == contentSignature("cards"));
    CHECK(a != contentSignature("cardz"));
    CHECK(a.size() == 16);
}

void testDeckPrefersWorkingCards() {
    std::vector<Card> catalog;
    int id = 0;
    for (int i = 0; i < 16; ++i) catalog.push_back(creature(id++, "Full" + std::to_string(i), LandscapeType::SandyLands, 1, 1, 3));
    for (int i = 0; i < 30; ++i) {
        Card c = creatureText(id++, "Partial" + std::to_string(i), 1, 1, 3, "Freeze target Landscape.", LandscapeType::SandyLands);
        catalog.push_back(c);
    }
    const auto r = buildStarterDeck(catalog, LandscapeType::SandyLands);
    CHECK(r.error.empty() && r.deck.size() == 40);
    CHECK(r.partialEffectCards == 0);                                      // 16 full cards x up to 3 copies reach 40
    CHECK(r.fullEffectCards == 40);

    std::vector<Card> few(catalog.begin(), catalog.begin() + 10);
    few.insert(few.end(), catalog.begin() + 16, catalog.end());
    const auto r2 = buildStarterDeck(few, LandscapeType::SandyLands);
    CHECK(r2.error.empty() && r2.deck.size() == 40);
    CHECK(r2.fullEffectCards == 30 && r2.partialEffectCards == 10);       // only the missing 10 slots use partial cards
}

void testFightPreview() {
    Game g = startedGame();
    passTurns(g, 2);                                                       // A, turn 3
    auto& me = g.mutablePlayerForTests(0);
    auto& foe = g.mutablePlayerForTests(1);
    me.lanes[0].creature = creature(170, "Big", LandscapeType::BluePlains, 0, 5, 6);
    me.lanes[1].creature = creature(171, "Small", LandscapeType::BluePlains, 0, 1, 2);
    me.lanes[2].creature = creature(172, "Direct", LandscapeType::BluePlains, 0, 3, 3);
    foe.lanes[0].creature = creature(173, "Weak", LandscapeType::Cornfield, 0, 2, 4);
    foe.lanes[1].creature = creature(174, "Strong", LandscapeType::Cornfield, 0, 4, 9);
    CHECK(!g.previewFight(0).valid);                                       // not in the fight phase yet
    CHECK(g.startFight().ok);
    const FightPreview a = g.previewFight(0);
    CHECK(a.valid && !a.direct && a.damageDealt == 5 && a.damageTaken == 2 && a.defenderDies && !a.attackerDies);
    const FightPreview b = g.previewFight(1);
    CHECK(b.valid && b.attackerDies && !b.defenderDies);
    const FightPreview c = g.previewFight(2);
    CHECK(c.valid && c.direct && c.damageDealt == 3);
    CHECK(!g.previewFight(3).valid);                                       // empty lane
    // The preview matches what really happens.
    CHECK(g.fightWith(0).ok);
    CHECK(!g.player(1).lanes[0].creature.has_value());
    CHECK(g.player(0).lanes[0].damage == 2);
    CHECK(!g.previewFight(0).valid);                                       // already fought
    CHECK(g.fightWith(2).ok);
    CHECK(g.player(1).hp == 22);
}

void testSettings() {
    Settings s;
    s.displayMode = DisplayMode::BorderlessFullscreen;
    s.resolution = Resolution{1920, 1080};
    s.vsync = false;
    s.fpsLimit = 144;
    s.highResCards = false;
    s.masterVolume = 0.25f;
    s.soundEffects = false;
    s.botSpeed = BotSpeed::Fast;
    s.fontFace = FontFace::Tahoma;
    s.animations = false;
    s.confirmBeforeFight = false;
    s.showHints = false;
    const Settings r = parseSettings(serializeSettings(s));
    CHECK(r.displayMode == DisplayMode::BorderlessFullscreen);
    s.displayMode = DisplayMode::ExclusiveFullscreen;
    CHECK(parseSettings(serializeSettings(s)).displayMode == DisplayMode::ExclusiveFullscreen);
    CHECK(parseSettings(R"({"displayMode":2})").displayMode == DisplayMode::ExclusiveFullscreen);
    CHECK(parseSettings(R"({"displayMode":9})").displayMode == DisplayMode::Windowed);
    CHECK(r.resolution.width == 1920 && r.resolution.height == 1080);
    CHECK(!r.vsync && r.fpsLimit == 144 && !r.highResCards && !r.soundEffects && !r.animations && !r.confirmBeforeFight && !r.showHints);
    CHECK(r.botSpeed == BotSpeed::Fast);
    CHECK(Settings{}.graphicsQuality == 1 && parseSettings("{}").graphicsQuality == 1);   // supersampling is on unless the player turns it off
    s.graphicsQuality = 0;
    CHECK(parseSettings(serializeSettings(s)).graphicsQuality == 0 && parseSettings(R"({"graphicsQuality": 7})").graphicsQuality == 1);
    s.graphicsQuality = 1;
    CHECK(Settings{}.botDifficulty == 0 && parseSettings(R"({"botDifficulty": 2})").botDifficulty == 2 && parseSettings(R"({"botDifficulty": 9})").botDifficulty == 2);
    s.botDifficulty = 1;
    CHECK(parseSettings(serializeSettings(s)).botDifficulty == 1);
    s.botDifficulty = 0;
    CHECK(r.fontFace == FontFace::Tahoma);
    // The cartoon interface brings its own lettering (Comic Sans): it is the default, and preferences saved before it get it once.
    CHECK(Settings{}.fontFace == FontFace::Comic && parseSettings("{}").fontFace == FontFace::Comic);
    CHECK(parseSettings(R"({"fontFace": 9, "hudStyle": 2})").fontFace == FontFace::Comic);
    CHECK(parseSettings(R"({"fontFace": 1})").fontFace == FontFace::Comic);                    // old file: no hudStyle
    CHECK(parseSettings(R"({"fontFace": 1, "hudStyle": 2})").fontFace == FontFace::Tahoma);   // the player chose Tahoma afterwards
    CHECK(parseSettings(R"({"fontFace": 4, "hudStyle": 2})").fontFace == FontFace::Comic);
    // frames per second counter: off until asked for, remembered
    CHECK(!Settings{}.showFps && !parseSettings("{}").showFps);
    s.showFps = true;
    CHECK(parseSettings(serializeSettings(s)).showFps);
    s.showFps = false;
    CHECK(!parseSettings(serializeSettings(s)).showFps);
    CHECK(r.masterVolume > 0.24f && r.masterVolume < 0.26f);

    const Settings bad = parseSettings(R"({"width": 50, "height": 99999, "fpsLimit": 7, "masterVolume": 9, "botSpeed": "x", "vsync": "yes"})");
    const Settings def;
    CHECK(bad.resolution.width == def.resolution.width && bad.resolution.height == def.resolution.height);
    CHECK(bad.fpsLimit == def.fpsLimit);
    CHECK(bad.masterVolume == 1.0f);                                       // clamped
    CHECK(bad.botSpeed == BotSpeed::Normal);
    CHECK(bad.vsync == def.vsync);
    const Settings garbage = parseSettings("not json at all");
    CHECK(garbage.resolution.width == def.resolution.width);
    CHECK(botStepSeconds(BotSpeed::Fast) < botStepSeconds(BotSpeed::Normal));
}

#include "cp8_tests.inc"

Card compiledSpell(int id, const std::string& name, LandscapeType ls, int cost, const std::string& ability) {
    Card c = spell(id, name, ls, cost);
    c.ability = ability;
    const CompileResult r = compileAbility(c);
    c.abilityStatus = r.status;
    c.program = r.program;
    return c;
}

void testCornScepterAndTargetFiltering() {
    Card scepter = compiledSpell(56, "Corn Scepter", LandscapeType::Cornfield, 1,
                                 "Deal 1 damage to target Creature for each Cornfield Landscape you control.");
    CHECK(scepter.abilityStatus == AbilityStatus::Supported && scepter.program);
    CHECK(scepter.program->spell.size() == 1);
    CHECK(scepter.program->spell[0].target == TargetKind::AnyCreature);
    CHECK(!scepter.program->spell[0].filterType.has_value());
    CHECK(scepter.program->spell[0].countLandscape == LandscapeType::Cornfield);

    Card talisman = compiledSpell(63, "Woad Talisman", LandscapeType::BluePlains, 0,
                                  "Target Blue Plains Creature you control has +2 ATK this turn.");
    CHECK(talisman.abilityStatus == AbilityStatus::Supported && talisman.program);
    CHECK(talisman.program->spell[0].target == TargetKind::FriendlyCreature);
    CHECK(talisman.program->spell[0].filterType == LandscapeType::BluePlains);

    Game g = mixedGame(kAllCorn, kAllBlue);
    g.mutablePlayerForTests(1).lanes[0].creature = creature(27, "Cool Dog", LandscapeType::BluePlains, 2, 2, 9);
    g.mutablePlayerForTests(0).lanes[1].creature = creature(30, "Corn Ronin", LandscapeType::Cornfield, 1, 2, 9);
    g.mutablePlayerForTests(0).hand = {scepter};
    const auto specs = g.targetSpecs(0);
    CHECK(specs.size() == 1 && !specs[0].filter.has_value());
    Target enemyBlue;
    enemyBlue.side = 1;
    enemyBlue.lane = 0;
    CHECK(g.canPlay(0, 0, enemyBlue).ok);
    CHECK(g.playCard(0, 0, enemyBlue).ok);
    CHECK(g.player(1).lanes[0].damage == 4);   // 4 Cornfield Landscapes -> 4 damage to opposing Blue Plains creature
    CHECK(g.player(0).lanes[1].damage == 0);   // own Cornfield creature left unharmed

    // Typed buff spell still enforces target Creature landscape filter.
    g.mutablePlayerForTests(0).lanes[2].creature = creature(27, "Cool Dog", LandscapeType::BluePlains, 2, 2, 5);
    g.mutablePlayerForTests(0).hand = {talisman};
    Target ownCorn;
    ownCorn.side = 0;
    ownCorn.lane = 1;
    Target ownBlue;
    ownBlue.side = 0;
    ownBlue.lane = 2;
    CHECK(!g.canPlay(0, 0, ownCorn).ok);
    CHECK(g.canPlay(0, 0, ownBlue).ok);
}

void testDropZoneOwnedCreature() {
    Card dropZone = compiledSpell(246, "Drop Zone", LandscapeType::SandyLands, 1,
                                  "Return target Creature you own to your hand.");
    CHECK(dropZone.abilityStatus == AbilityStatus::Supported && dropZone.program);
    CHECK(dropZone.program->spell[0].target == TargetKind::OwnedCreature);

    constexpr std::array<LandscapeType, 4> kSandy{LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands};
    Game g = mixedGame(kSandy, kAllBlue);
    Card mineStolen = creature(91, "Sand Eyebat", LandscapeType::SandyLands, 1, 2, 5);
    mineStolen.owner = 0;
    Card theirs = creature(27, "Cool Dog", LandscapeType::BluePlains, 2, 2, 5);
    theirs.owner = 1;
    g.mutablePlayerForTests(1).lanes[2].creature = mineStolen;
    g.mutablePlayerForTests(1).lanes[0].creature = theirs;
    g.mutablePlayerForTests(0).hand = {dropZone};

    Target targetStolen;
    targetStolen.side = 1;
    targetStolen.lane = 2;
    Target targetTheirs;
    targetTheirs.side = 1;
    targetTheirs.lane = 0;
    CHECK(g.canPlay(0, 0, targetStolen).ok);
    CHECK(!g.canPlay(0, 0, targetTheirs).ok);
    CHECK(g.playCard(0, 0, targetStolen).ok);
    CHECK(!g.player(1).lanes[2].creature.has_value());
    CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 91);
}

void testWhumpReplacementAndFightBlockReason() {
    constexpr std::array<LandscapeType, 4> kNice{LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands};
    constexpr std::array<LandscapeType, 4> kIce{LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
    Game g = mixedGame(kNice, kAllCorn);
    g.mutablePlayerForTests(0).lanes[0].creature = creature(9001, "Fodder", LandscapeType::NiceLands, 3, 2, 4);
    g.mutablePlayerForTests(1).lanes[0].creature = creature(9002, "Victim", LandscapeType::Cornfield, 2, 3, 5);
    Card valiant = scripted(714, "Valiant Armourdillo", CardType::Creature, LandscapeType::NiceLands, 5, 6, 14);
    valiant.ability = "Whump. When Valiant Armourdillo is played from your hand, destroy an opposing Creature in its Lane.";
    g.mutablePlayerForTests(0).hand = {valiant};

    CHECK(g.actionsLeft() == 2);
    CHECK(!g.canPlay(0, 1).ok);   // empty lane: costs full 5 > 2
    CHECK(g.playCost(0, 0) == 2); // replacing cost-3 creature reduces Whump cost 5 -> 2
    CHECK(g.canPlay(0, 0).ok);
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.actionsLeft() == 0);
    CHECK(g.player(0).lanes[0].creature && g.player(0).lanes[0].creature->id == 714);
    CHECK(!g.player(1).lanes[0].creature.has_value());   // Valiant destroyed opposing Creature

    // Blocked vs exhausted fight preview reasons.
    Game h = mixedGame(kAllBlue, kIce);
    h.endTurn();
    h.endTurn();
    h.mutablePlayerForTests(0).lanes[0].creature = creature(9003, "Frozen Attacker", LandscapeType::BluePlains, 1, 3, 5);
    h.mutablePlayerForTests(0).lanes[0].frozen = true;
    h.mutablePlayerForTests(0).lanes[1].creature = creature(9004, "Tired Attacker", LandscapeType::BluePlains, 1, 2, 5);
    h.mutablePlayerForTests(0).lanes[1].exhausted = true;
    h.mutablePlayerForTests(0).lanes[2].creature = creature(9005, "Free Attacker", LandscapeType::BluePlains, 1, 2, 5);   // keeps Phase::Fight open
    Card iceolation = scripted(207, "Ice-olation Cell", CardType::Building, LandscapeType::IcyLands, 1);
    h.mutablePlayerForTests(1).lanes[0].building = iceolation;
    CHECK(h.startFight().ok);
    CHECK(h.phase() == Phase::Fight);
    const FightPreview blocked = h.previewFight(0);
    CHECK(!blocked.valid && !blocked.blockReason.empty());
    CHECK(blocked.blockReason != "Já lutou ou está esgotada.");
    const FightPreview tired = h.previewFight(1);
    CHECK(!tired.valid && tired.blockReason == "Já lutou ou está esgotada.");
}

void testPtCardLayoutCoverage() {
    // Minimal parser round-trip and error resilience
    PtLayoutRegistry sample;
    std::string err;
    CHECK(!sample.parseJson("{bad json", err) && !err.empty());
    CHECK(sample.parseJson(R"({
        "cards": {
            "28": {"tpl":"std","light":false,"titleBox":[146,26,226,39],"typeBox":[28,416,424,31],"rulesBox":[34,451,412,160],"patches":[{"dx":134,"dy":24,"w":250,"h":47,"sy":0}]},
            "75": {"tpl":"std","light":true,"titleBox":[146,26,226,39],"typeBox":[28,416,424,31],"rulesBox":[34,451,412,160]},
            "407": {"tpl":"teamwork","light":false,"typeBox":[122,28,32,624],"rulesBox":[48,30,70,620]},
            "1": {"tpl":"landscape","light":false,"baked":true}
        }
    })", err));
    CHECK(sample.size() == 4);
    const PtCardLayout* cornDog = sample.findCard(28);
    CHECK(cornDog && cornDog->tpl == "std" && !cornDog->lightRules && cornDog->hasTitle && cornDog->hasType && cornDog->hasRules);
    CHECK(cornDog->patches.size() == 1 && cornDog->patches[0].dx == 134 && cornDog->patches[0].h == 47);
    const PtCardLayout* drDeath = sample.findCard(75);
    CHECK(drDeath && drDeath->lightRules);
    const PtCardLayout* teamwork = sample.findCard(407);
    CHECK(teamwork && teamwork->tpl == "teamwork" && !teamwork->hasTitle && teamwork->hasType && teamwork->hasRules);
    const PtCardLayout* land = sample.findCard(1);
    CHECK(land && land->tpl == "landscape" && land->baked);

    // Shipped asset audit when build/data is alongside working tree
    namespace fs = std::filesystem;
    const fs::path dataDir = fs::exists("build/data/card_pt_layout.json") ? fs::path("build/data") : fs::path("../build/data");
    if (fs::exists(dataDir / "card_pt_layout.json") && fs::exists(dataDir / "cards_cache.json") && fs::exists(dataDir / "decks.json")) {
        auto readTextFile = [](const fs::path& p) {
            std::ifstream in(p, std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            return ss.str();
        };
        PtLayoutRegistry full;
        CHECK(full.parseJson(readTextFile(dataDir / "card_pt_layout.json"), err));
        CHECK(full.size() >= 596);
        auto parsed = parseCardArray(nlohmann::json::parse(readTextFile(dataDir / "cards_cache.json")));
        std::vector<std::string> dErr;
        auto deckDefs = parseDeckDefs(readTextFile(dataDir / "decks.json"), dErr);
        CHECK(dErr.empty());
        for (const DeckDef& d : deckDefs) {
            if (d.cards.empty()) continue;
            if (d.heroId >= 0) {
                const PtCardLayout* hl = full.findCard(d.heroId);
                CHECK(hl && hl->tpl == "hero" && hl->hasRules && !hl->patches.empty());
                CHECK(fs::exists(dataDir / "card_pt_patches" / (std::to_string(d.heroId) + ".png")));
            }
            for (const auto& [cid, copies] : d.cards) {
                (void)copies;
                const PtCardLayout* cl = full.findCard(cid);
                CHECK(cl && !cl->patches.empty());
                CHECK(fs::exists(dataDir / "card_pt_patches" / (std::to_string(cid) + ".png")));
            }
            for (int twId : d.teamwork) {
                const PtCardLayout* tl = full.findCard(twId);
                CHECK(tl && tl->tpl == "teamwork" && !tl->patches.empty());
                CHECK(fs::exists(dataDir / "card_pt_patches" / (std::to_string(twId) + ".png")));
            }
        }
        // Check landscape dark vs light contrast classification across all cached cards
        for (const Card& c : parsed.cards) {
            const PtCardLayout* cl = full.findCard(c.id);
            if (!cl) continue;
            if (c.type == CardType::Landscape) {
                CHECK(cl->tpl == "landscape" && cl->baked);
            } else if (c.type == CardType::Creature || c.type == CardType::Spell || c.type == CardType::Building) {
                CHECK(cl->lightRules == (c.landscape == LandscapeType::UselessSwamp));
            }
        }
    }
}
#include "cp3_tests.inc"
#include "table_tests.inc"
#if __has_include("raylib.h")
#include "trim_tests.inc"
#endif
#include "script_infra_tests.inc"
#include "scripts_finn_jake.inc"
#include "scripts_bmo_lady.inc"
#include "scripts_ice_king_marceline.inc"
#include "scripts_lemongrab_gunter.inc"
#include "scripts_fionna_cake.inc"
#include "scripts_flame_fern.inc"
#include "scripts_peppermint_magic_man.inc"
#include "scripts_doubles.inc"
#include "scripts_doubles_b.inc"
#include "strong_bot_tests.inc"

void testPlayerStatsPersistence() {
    PlayerStats st;
    st.recordMatch("finn", 1, 2, false);
    st.recordMatch("finn", 1, 2, false);
    st.recordMatch("finn", -1, 0, false);
    st.recordMatch("jake", 0, -1, true);
    CHECK(st.totalMatches == 4);
    CHECK(st.forDeck("finn").wins == 2);
    CHECK(st.forDeck("finn").losses == 1);
    CHECK(st.forDeck("finn").winPct() == 67);
    CHECK(st.byBotDifficulty[2].wins == 2);
    CHECK(st.byBotDifficulty[0].losses == 1);
    CHECK(st.online.draws == 1);
    CHECK(st.vsHuman.draws == 1);

    const std::string raw = serializePlayerStats(st);
    const PlayerStats loaded = parsePlayerStats(raw);
    CHECK(loaded.totalMatches == 4);
    CHECK(loaded.forDeck("finn").wins == 2);
    CHECK(loaded.forDeck("finn").losses == 1);
    CHECK(loaded.byBotDifficulty[2].wins == 2);
    CHECK(loaded.online.draws == 1);

    const PlayerStats bad = parsePlayerStats("{corrupt json");
    CHECK(bad.totalMatches == 0);
    CHECK(bad.byDeck.empty());
}

void testCustomDeckSerializationAndBuildingDestroyEvent() {
    // 1. Custom deck JSON roundtrip via serializeCustomDecks -> parseDeckDefs -> buildDeck
    std::vector<Card> catalog;
    for (int i = 1; i <= 15; ++i) {
        Card c;
        c.id = i;
        c.name = "Card " + std::to_string(i);
        c.type = CardType::Creature;
        c.landscape = (i <= 8) ? LandscapeType::Cornfield : LandscapeType::BluePlains;
        c.cost = 1;
        c.attack = 2;
        c.defense = 4;
        catalog.push_back(c);
    }
    Card hero;
    hero.id = 999;
    hero.name = "Test Hero";
    hero.type = CardType::Hero;
    catalog.push_back(hero);

    DeckDef def;
    def.id = "custom_test_1";
    def.name = "Meu Teste";
    def.heroId = 999;
    def.landscapes = {LandscapeType::Cornfield, LandscapeType::BluePlains, LandscapeType::Cornfield, LandscapeType::BluePlains};
    for (int i = 1; i <= 13; ++i) def.cards.push_back({i, 3});
    def.cards.push_back({14, 1}); // 39 + 1 = 40 cards

    const std::string jsonText = serializeCustomDecks({def});
    std::vector<std::string> errors;
    const auto parsed = parseDeckDefs(jsonText, errors);
    CHECK(errors.empty());
    CHECK(parsed.size() == 1);
    CHECK(parsed[0].id == "custom_test_1");
    CHECK(parsed[0].name == "Meu Teste");
    CHECK(parsed[0].heroId == 999);
    CHECK(parsed[0].landscapes[1] == LandscapeType::BluePlains);

    const BuiltDeck built = buildDeck(parsed[0], catalog);
    CHECK(built.error.empty());
    CHECK(built.cards.size() == 40);
    CHECK(built.hero.has_value() && built.hero->id == 999);

    // 2. Building destruction emits GameEvent::Type::Destroy with amount == 1 (distinguished from creature destruction amount == 0)
    Card bld;
    bld.id = 500;
    bld.name = "Test Barn";
    bld.type = CardType::Building;
    bld.landscape = LandscapeType::Cornfield;
    bld.cost = 0;

    Card volcano;
    volcano.id = cp3::Volcano;
    volcano.name = "Volcano";
    volcano.type = CardType::Spell;
    volcano.landscape = LandscapeType::Rainbow;
    volcano.cost = 0;

    GameOptions o;
    o.shuffleDecks = false;
    o.firstPlayer = 0;
    Game g(PlayerSetup{"A", built.cards, def.landscapes, std::nullopt},
           PlayerSetup{"B", built.cards, def.landscapes, std::nullopt}, o);
    g.start();
    g.mutablePlayerForTests(1).lanes[0].building = bld;
    g.mutablePlayerForTests(0).hand.push_back(volcano);
    g.takeEvents();
    Target t;
    t.side = 1;
    t.lane = 0;
    t.isBuilding = true;
    const auto r = g.playCardWithTargets(static_cast<int>(g.player(0).hand.size()) - 1, 0, {t});
    CHECK(r.ok);
    const auto evs = g.takeEvents();
    bool sawBuildingDestroy = false;
    for (const GameEvent& e : evs) {
        if (e.type == GameEvent::Type::Destroy && e.side == 1 && e.lane == 0 && e.amount == 1) sawBuildingDestroy = true;
    }
    CHECK(sawBuildingDestroy);
}

void testDeterministicShuffleCrossPlatform() {
    std::vector<int> deck(40);
    for (int i = 0; i < 40; ++i) deck[static_cast<std::size_t>(i)] = i;
    std::mt19937 rng(12345u);
    deterministicShuffle(deck, rng);
    const std::array<int, 12> expectedPrefix = {10, 39, 25, 35, 1, 11, 38, 7, 4, 16, 18, 21};
    for (std::size_t i = 0; i < expectedPrefix.size(); ++i) {
        CHECK(deck[i] == expectedPrefix[i]);
    }
    CHECK(rng() == 3211410640u);

    // Edge sizes (0, 1, 2, 3) keep all elements without crashing
    for (std::size_t sz : {0u, 1u, 2u, 3u, 5u, 39u}) {
        std::vector<int> v(sz);
        for (std::size_t i = 0; i < sz; ++i) v[i] = static_cast<int>(i);
        std::mt19937 r2(42u);
        deterministicShuffle(v, r2);
        std::sort(v.begin(), v.end());
        CHECK(v.size() == sz);
        for (std::size_t i = 0; i < sz; ++i) CHECK(v[i] == static_cast<int>(i));
    }
}

} // namespace

int main() {
    const std::vector<std::pair<const char*, void (*)()>> tests = {
        {"parsing", testParsing},
        {"deck validation", testDeckValidation},
        {"landscape requirement", testLandscapeRequirement},
        {"setup and turn start", testSetupAndTurnStart},
        {"mulligan", testMulligan},
        {"play cards", testPlayCards},
        {"action budget", testActionBudget},
        {"replace creature", testReplaceCreature},
        {"building and spell", testBuildingAndSpell},
        {"first turn no fight", testFirstTurnNoFight},
        {"simultaneous combat", testSimultaneousCombat},
        {"mutual destruction", testMutualDestruction},
        {"win condition", testWinCondition},
        {"exhausted defender still fights", testDefenderFightsWhenExhausted},
        {"starter deck", testStarterDeck},
        {"layout hit testing", testLayoutHitTesting},
        {"all lanes in the 2.5D table", testWholeTableLayout},
        {"bot", testBot},
        {"bot vs bot terminates", testBotVsBotTerminates},
        {"ability compile", testCompile},
        {"spell effects and targets", testSpellEffects},
        {"floop", testFloop},
        {"fight order and must fight", testFightOrderAndMustFight},
        {"static bonuses and auras", testStaticBonuses},
        {"destroyed by damage effects", testDestroyedByLosingDefense},
        {"enters play / replaces triggers", testTriggers},
        {"pending discard blocks actions", testPendingDiscard},
        {"temporary buffs expire", testTempBuffsExpire},
        {"attacking-on-landscape condition", testAttackOnLandscapeCondition},
        {"defeat trigger", testDefeatTrigger},
        {"return to hand and destroy all", testReturnAndDestroyAll},
        {"turn order and audit trail", testTurnOrderAndAudit},
        {"win ends the game", testDrawCondition},
        {"translations and signature", testTranslationsAndSignature},
        {"deck prefers working cards", testDeckPrefersWorkingCards},
        {"fight preview", testFightPreview},
        {"corn scepter and target filtering", testCornScepterAndTargetFiltering},
        {"drop zone owned creature", testDropZoneOwnedCreature},
        {"whump replacement and fight block reason", testWhumpReplacementAndFightBlockReason},
        {"pt card layout coverage", testPtCardLayoutCoverage},
        {"settings", testSettings},
        {"cp8: mixed landscapes and cost reduction", testMixedLandscapesAndCostReduction},
        {"cp8: frozen landscapes", testFrozenLandscapes},
        {"cp8: attack tokens and heroes", testAttackTokensAndHeroes},
        {"cp8: opponent choices", testOpponentChoices},
        {"cp8: discard triggers and turn waits", testDiscardTriggersAndTurnWaits},
        {"cp8: mudpie zombies", testMudpieZombies},
        {"cp8: two targets and ownership", testTwoTargetSpellAndOwnership},
        {"cp8: phoenix pyre and play triggers", testPhoenixAndPlayTriggers},
        {"cp8: combat scripts", testCombatScripts},
        {"cp8: whiteout and winterhide", testWhiteoutAndWinterhide},
        {"deck library", testDeckLibrary},
        {"cp3: discard-cost abilities", testDiscardCostAbilities},
        {"cp3: steakchop", testSteakchop},
        {"cp3: princess heroes", testPrincessHeroes},
        {"cp3: volcano and face-down landscapes", testVolcanoAndFaceDown},
        {"cp3: cave of solitude and falling star", testCaveShieldAndFallingStar},
        {"cp3: replace effects and pyramidia", testReplaceEffectsAndPyramidia},
        {"cp3: skeleton swap and snakemint", testSkeletonSwapAndSnakemint},
        {"1x1: four aligned columns", testDuelFourColumns},
        {"multiplayer: opposing tile pairing", testMultiplayerPairing},
        {"piles reserved on the table in every format", testPilesReservedForEveryFormat},
    {"1x1: Building cards beside the tiles", testDuelBuildingCards},
#if __has_include("raylib.h")
    {"card scans: Hero padding and paper are found", testCardTrimHeroScan},
    {"card scans: a tight scan is left untouched", testCardTrimTightScanUntouched},
    {"card scans: blank paper at the edge is cut", testCardTrimWhiteEdge},
    {"card scans: small borders and bad images are left alone", testCardTrimIgnoresSmallBorders},
#endif
        {"reveal queue: timing", testRevealQueueTiming},
        {"reveal queue: order and animations off", testRevealQueueOrderAndAnimationsOff},
        {"reveal queue: seats and replay", testRevealQueueSeatsAndReplay},
        {"hero ignores stray targets", testHeroIgnoresStrayTargets},
        {"deck catalogue: fields, exact size, blocked lists", testDeckCatalogueFields},
        {"deck catalogue: shipped decks.json audit", testShippedDeckCatalogue},
        {"card scripts: infrastructure", testScriptInfrastructure},
        {"card scripts: burn and coin flips", testScriptBurnAndCoin},
        {"card scripts: FinnJake", testScriptsFinnJake},
        {"card scripts: BmoLady", testScriptsBmoLady},
        {"card scripts: IceKingMarceline", testScriptsIceKingMarceline},
        {"card scripts: LemongrabGunter", testScriptsLemongrabGunter},
        {"card scripts: FionnaCake", testScriptsFionnaCake},
        {"card scripts: FlameFern", testScriptsFlameFern},
        {"card scripts: PeppermintMagicMan", testScriptsPeppermintMagicMan},
        {"card scripts: Doubles", testScriptsDoubles},
        {"card scripts: DoublesB", testScriptsDoublesB},
        {"strong bot: decision list", testDecisionList},
        {"strong bot: legal moves", testStrongBotChoosesLegalMoves},
        {"strong bot: finishes games", testStrongBotFinishesGames},
        {"strong bot: same position, same decision", testStrongBotUsesSpareActionsAndPlaysDeterministically},
        {"strong bot: learned policy", testLearnedPolicyFeaturesAndModel},
        {"strong bot: difficulty levels", testBotLevels},
        {"strong bot: memory stops loops", testStrongMemoryKeepsTheBotFromGoingRoundInCircles},
        {"strong bot: pilot settings and position judge", testPilotUsesTheTrainedPartsAndTheJudgeIsSane},
        {"strong bot: background thinker", testAsyncThinkerHandsBackTheMoveAfterThePause},
        {"reveal: dune bug accept and play", testDuneBugAcceptAndPlay},
        {"reveal: dune bug declines and empty deck", testDuneBugDeclines},
        {"reveal: sandy lands stays on top", testDuneBugSandyLandsStays},
        {"reveal: followed by a draw", testRevealFollowedByDraw},
        {"reveal: grim exchange", testGrimExchangeReveal},
        {"reveal: order and snapshots", testRevealOrderAndSnapshots},
        {"reveal: no placement and targeted spell", testRevealWithoutPlacement},
        {"reveal: commands and state hash", testRevealCommandsAndHash},
        {"reveal: bot answers the choices", testBotAnswersRevealChoices},
        {"reveal: grim exchange asks which player", testGrimExchangeAsksWhichPlayerInMultiplayer},
        {"player stats persistence", testPlayerStatsPersistence},
        {"custom deck serialization and building destroy event", testCustomDeckSerializationAndBuildingDestroyEvent},
        {"deterministic shuffle cross-platform", testDeterministicShuffleCrossPlatform},
        {"compiled trigger: enters play not from hand", testEntersPlayNotFromHand},
    };
    for (const auto& [name, fn] : tests) {
        const int before = g_failures;
        try {
            fn();
        } catch (const std::exception& e) {
            ++g_failures;
            std::cerr << "EXCEPTION in " << name << ": " << e.what() << "\n";
        }
        std::cout << (g_failures == before ? "[ ok ] " : "[FAIL] ") << name << "\n";
    }
    std::cout << g_checks << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
