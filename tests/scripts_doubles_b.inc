// Tests of the card scripts of the group DoublesB. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Every test is a 2x2 game (MatchFormat::Doubles): seats 0 and 2 are one team, 1 and 3 the other. Seat 0 and seat 3 face each other in Lanes 0-1,
// seat 0 and seat 1 in Lanes 2-3: opposingLane(0, 0) = (3, 3), (0, 1) = (3, 2), (0, 2) = (1, 1), (0, 3) = (1, 0).
// The real stats of the cards come from the catalogue (id, name, type, Landscape, cost, ATK, DEF).

struct DblRow {
    int id;
    const char* name;
    CardType type;
    LandscapeType ls;
    int cost, atk, def;
};

const DblRow kDblRows[] = {
    {319, "FumiGator", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 6},
    {320, "InvestiGator", CardType::Creature, LandscapeType::UselessSwamp, 2, 3, 8},
    {321, "SubjuGator", CardType::Creature, LandscapeType::UselessSwamp, 2, 3, 7},
    {322, "Granary Weevil", CardType::Creature, LandscapeType::UselessSwamp, 2, 2, 6},
    {323, "TailGator", CardType::Creature, LandscapeType::UselessSwamp, 1, 2, 6},
    {324, "IrriGator", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 5},
    {325, "NaviGator", CardType::Creature, LandscapeType::UselessSwamp, 1, 2, 6},
    {326, "InstiGator", CardType::Creature, LandscapeType::UselessSwamp, 2, 5, 3},
    {327, "Sailing Sand Crab", CardType::Creature, LandscapeType::SandyLands, 1, 2, 6},
    {328, "Lifeguard Lobster", CardType::Creature, LandscapeType::SandyLands, 2, 2, 9},
    {329, "Shifty Sand Crab", CardType::Creature, LandscapeType::SandyLands, 1, 2, 7},
    {330, "Slashy Sand Crab", CardType::Creature, LandscapeType::SandyLands, 2, 2, 8},
    {332, "Repelling Rock Crab", CardType::Creature, LandscapeType::SandyLands, 1, 1, 5},
    {333, "The Cooper", CardType::Creature, LandscapeType::SandyLands, 2, 3, 8},
    {334, "Routing Rock Crab", CardType::Creature, LandscapeType::SandyLands, 2, 2, 10},
    {353, "Brigadier Banana Split", CardType::Creature, LandscapeType::IcyLands, 2, 3, 9},
    {354, "Chocolate TaCody", CardType::Creature, LandscapeType::IcyLands, 2, 2, 7},
    {355, "Four Star Fudge", CardType::Creature, LandscapeType::IcyLands, 2, 2, 9},
    {356, "Frozen BanaNancy", CardType::Creature, LandscapeType::IcyLands, 1, 1, 7},
    {357, "Ice Cream Captain", CardType::Creature, LandscapeType::IcyLands, 4, 4, 8},
    {358, "Ice Cream Sammy", CardType::Creature, LandscapeType::IcyLands, 1, 2, 7},
    {359, "Mint Chocouflage", CardType::Creature, LandscapeType::IcyLands, 1, 3, 3},
    {360, "Mocha Launcher", CardType::Creature, LandscapeType::IcyLands, 1, 0, 4},
    {361, "Patriot Popsicle", CardType::Creature, LandscapeType::IcyLands, 1, 1, 6},
    {362, "Smooth Eli", CardType::Creature, LandscapeType::IcyLands, 1, 2, 6},
    {363, "Softie Recruit", CardType::Creature, LandscapeType::IcyLands, 1, 2, 5},
    {364, "Ultra Dog", CardType::Creature, LandscapeType::IcyLands, 2, 3, 6},
    {377, "Staff of Frailty", CardType::Spell, LandscapeType::UselessSwamp, 1, 0, 0},
    {379, "Bail Out", CardType::Spell, LandscapeType::SandyLands, 1, 0, 0},
    {380, "Scorching Serve", CardType::Spell, LandscapeType::SandyLands, 1, 0, 0},
    {388, "Beach Blast", CardType::Spell, LandscapeType::Rainbow, 1, 0, 0},
    {389, "Duet", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {390, "Twinsies", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {391, "Matchy Matchy", CardType::Spell, LandscapeType::Rainbow, 1, 0, 0},
    {392, "Jinx", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {397, "Bomb Pop", CardType::Spell, LandscapeType::IcyLands, 1, 0, 0},
    {398, "Frozen Lemon Aid", CardType::Spell, LandscapeType::IcyLands, 1, 0, 0},
    {399, "Ice Sing", CardType::Spell, LandscapeType::IcyLands, 1, 0, 0},
    {400, "Slushie Salvo", CardType::Spell, LandscapeType::IcyLands, 1, 0, 0},
    {415, "Bayou Fountain", CardType::Building, LandscapeType::UselessSwamp, 1, 0, 0},
    {416, "Bog Palace", CardType::Building, LandscapeType::UselessSwamp, 2, 0, 0},
    {417, "Sand Castle", CardType::Building, LandscapeType::SandyLands, 1, 0, 0},
    {418, "Crab Skull Island", CardType::Building, LandscapeType::SandyLands, 1, 0, 0},
    {423, "Ice Base", CardType::Building, LandscapeType::IcyLands, 2, 0, 0},
    {424, "Snow Bank", CardType::Building, LandscapeType::IcyLands, 1, 0, 0},
};

using DblLands = std::array<LandscapeType, 4>;
constexpr DblLands kDblSandy{LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands};
constexpr DblLands kDblIcy{LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
constexpr DblLands kDblSwamp{LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp};

Card dblCard(int id, int owner = -1) {
    for (const DblRow& r : kDblRows) {
        if (r.id != id) continue;
        Card c = scripted(r.id, r.name, r.type, r.ls, r.cost, r.atk, r.def);
        c.owner = owner;
        return c;
    }
    throw std::logic_error("unknown DoublesB card " + std::to_string(id));
}

Card dblPlain(int id, const std::string& name, int atk, int def, LandscapeType ls = LandscapeType::Cornfield, int cost = 1) {
    return creature(id, name, ls, cost, atk, def);
}

// A 2x2 game at the start of the Main phase of seat 0's second turn (Floop and fighting are allowed), empty boards, empty hands.
Game dblGame(const std::array<DblLands, 4>& lands, std::array<std::optional<Card>, 4> heroes = {}) {
    std::vector<PlayerSetup> seats;
    const char* names[4] = {"Ana", "Beto", "Caio", "Duda"};
    for (int i = 0; i < 4; ++i) {
        PlayerSetup s{names[i], fillerDeck(i % 2 == 0 ? LandscapeType::BluePlains : LandscapeType::Cornfield), lands[i], heroes[i]};
        seats.push_back(std::move(s));
    }
    GameOptions o;
    o.format = MatchFormat::Doubles;
    o.shuffleDecks = false;
    o.firstPlayer = 0;
    Game g(std::move(seats), o);
    g.start();
    while (g.turnNumber() < 5) CHECK(g.endTurn().ok);
    for (int i = 0; i < 4; ++i) g.mutablePlayerForTests(i).hand.clear();
    return g;
}

Game dblGame(const DblLands& all, std::array<std::optional<Card>, 4> heroes = {}) { return dblGame(std::array<DblLands, 4>{all, all, all, all}, std::move(heroes)); }

// Puts a Creature straight into a Lane (it did not "enter play").
void dblPut(Game& g, int side, int lane, Card c, int damage = 0) {
    if (c.owner < 0) c.owner = side;
    Lane& l = g.mutablePlayerForTests(side).lanes[lane];
    l.creature = std::move(c);
    l.damage = damage;
    l.exhausted = false;
    l.flooped = false;
    l.tags.clear();
}

void dblBuild(Game& g, int side, int lane, Card b) {
    b.owner = side;
    g.mutablePlayerForTests(side).lanes[lane].building = std::move(b);
}

bool dblPicking(const Game& g) { return g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick; }

int dblOptions(const Game& g) { return dblPicking(g) ? static_cast<int>(g.pendingChoice()->options.size()) : -1; }

int dblIndexOf(const Game& g, const std::string& part) {
    if (!dblPicking(g)) return -1;
    const auto& options = g.pendingChoice()->options;
    for (int i = 0; i < static_cast<int>(options.size()); ++i) {
        if (options[i].label.find(part) != std::string::npos) return i;
    }
    return -1;
}

// Answers the pending Pick with the first option whose label contains `part`.
bool dblPick(Game& g, const std::string& part) {
    const int i = dblIndexOf(g, part);
    return i >= 0 && g.pick(i).ok;
}

int dblCountInDiscard(const Game& g, int side, int id) {
    int n = 0;
    for (const Card& c : g.player(side).discard) n += c.id == id;
    return n;
}

// ================================================================ Heroes

void testDblGrandPrix() {
    const std::array<std::optional<Card>, 4> heroes{hero(317, "Grand Prix"), std::nullopt, std::nullopt, std::nullopt};
    Game g = dblGame(kDblSandy, heroes);
    CHECK(!g.canUseHero().ok);                                              // no Creature was played this turn
    dblPut(g, 0, 1, dblPlain(9400, "Staged", 1, 6, LandscapeType::SandyLands));
    CHECK(!g.canUseHero().ok);                                              // put there, not played
    g.mutablePlayerForTests(0).hand = {dblPlain(9401, "Played", 2, 6, LandscapeType::SandyLands)};
    g.mutablePlayerForTests(0).hand[0].owner = 0;
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.canUseHero().ok);
    CHECK(g.useHero({}).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 1 && g.pendingChoice()->optional);   // only the Creature played this turn
    CHECK(g.pick(0).ok);
    CHECK(!g.player(0).lanes[0].creature.has_value() && g.player(0).hand.size() == 1);   // back in the hand
    CHECK(dblPicking(g) && dblOptions(g) == 4);                             // then played for free: any Lane (Lane 1 has the staged Creature)
    CHECK(dblPick(g, "Faixa 3"));
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 9401 && g.player(0).hand.empty());
    CHECK(g.player(0).lanes[2].damage == 3);                                // "put 3 damage on it"
    CHECK(g.actionsLeft() == 1);                                            // only the first play cost an action: the second one was free
    CHECK(!g.canUseHero().ok && !g.useHero({}).ok);                         // once during your turn

    // Declining cancels the use: the Hero can still be used.
    Game h = dblGame(kDblSandy, heroes);
    h.mutablePlayerForTests(0).hand = {dblPlain(9402, "Played", 2, 6, LandscapeType::SandyLands)};
    CHECK(h.playCard(0, 1).ok && h.useHero({}).ok && dblPicking(h));
    CHECK(h.declineChoice().ok && h.canUseHero().ok);
    CHECK(h.player(0).lanes[1].creature && h.player(0).lanes[1].damage == 0);

    // A Creature with 3 DEF or less dies from the 3 damage.
    Game k = dblGame(kDblSandy, heroes);
    k.mutablePlayerForTests(0).hand = {dblPlain(9403, "Fragile", 2, 3, LandscapeType::SandyLands)};
    k.mutablePlayerForTests(0).hand[0].owner = 0;
    CHECK(k.playCard(0, 1).ok && k.useHero({}).ok && k.pick(0).ok);
    CHECK(dblPick(k, "Faixa 1"));
    CHECK(!k.player(0).lanes[0].creature.has_value() && dblCountInDiscard(k, 0, 9403) == 1);

    // "Plays it for free" still needs the Landscapes of its cost: a cost-2 SandyLands Creature with a single SandyLands left cannot come back.
    Game m = dblGame(kDblSandy, heroes);
    m.mutablePlayerForTests(0).hand = {dblPlain(9404, "TwoCost", 2, 6, LandscapeType::SandyLands, 2)};
    CHECK(m.playCard(0, 0).ok);
    m.mutablePlayerForTests(0).landscapes = {LandscapeType::SandyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
    CHECK(m.useHero({}).ok && m.pick(0).ok);
    CHECK(!dblPicking(m) && m.player(0).hand.size() == 1 && !m.player(0).lanes[0].creature.has_value());   // it stays in the hand
}

void testDblMoniker() {
    const std::array<std::optional<Card>, 4> heroes{hero(318, "Moniker"), std::nullopt, std::nullopt, std::nullopt};
    Game g = dblGame(kDblSwamp, heroes);
    CHECK(!g.canUseHero().ok);                                              // no Flooped Creature
    dblPut(g, 0, 2, dblPlain(9410, "Tired", 1, 5));
    g.mutablePlayerForTests(0).lanes[2].exhausted = true;                   // it fought: exhausted, not Flooped
    CHECK(!g.canUseHero().ok);
    dblPut(g, 0, 0, dblCard(319));
    g.mutablePlayerForTests(0).lanes[0].exhausted = true;
    g.mutablePlayerForTests(0).lanes[0].flooped = true;
    dblPut(g, 1, 0, dblPlain(9411, "Foe", 1, 5));
    g.mutablePlayerForTests(1).lanes[0].exhausted = true;
    g.mutablePlayerForTests(1).lanes[0].flooped = true;
    CHECK(g.canUseHero().ok && g.useHero({}).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 2);                             // "a Flooped Creature": any Creature that is Flooped
    CHECK(dblPick(g, "Ana"));
    const Lane& ready = g.player(0).lanes[0];
    CHECK(!ready.exhausted && !ready.flooped);
    CHECK(g.player(0).lanes[2].exhausted);                                  // the other one is untouched
    CHECK(g.player(1).lanes[0].flooped);
    CHECK(!g.canUseHero().ok);                                              // once during your turn

    // Declining cancels the use.
    Game h = dblGame(kDblSwamp, heroes);
    dblPut(h, 0, 0, dblCard(319));
    h.mutablePlayerForTests(0).lanes[0].exhausted = true;
    h.mutablePlayerForTests(0).lanes[0].flooped = true;
    CHECK(h.useHero({}).ok && dblPicking(h) && h.declineChoice().ok && h.canUseHero().ok && h.player(0).lanes[0].flooped);

    // The point of the Hero: a Floop ability can be used twice.
    Game k = dblGame(kDblSwamp, heroes);
    dblPut(k, 0, 0, dblCard(319));
    dblPut(k, 1, 0, dblPlain(9412, "Foe", 1, 6));
    CHECK(k.activate(0, false).ok && k.player(1).lanes[0].damage == 1);
    CHECK(k.useHero({}).ok);
    CHECK(!dblPicking(k) || dblPick(k, "FumiGator"));                       // a single candidate needs no question... it is still asked: optional
    CHECK(k.activate(0, false).ok && k.player(1).lanes[0].damage == 2 && k.actionsLeft() == 0);
}

// ================================================================ Moniker deck: UselessSwamp Creatures

void testDblFumiGator() {
    Game g = dblGame(kDblSwamp);
    dblPut(g, 0, 0, dblCard(319));
    dblPut(g, 1, 0, dblPlain(9420, "FoeA", 1, 5));
    dblPut(g, 3, 0, dblPlain(9421, "FoeB", 1, 5));
    dblPut(g, 3, 3, dblPlain(9422, "FoeC", 1, 5));
    dblPut(g, 2, 0, dblPlain(9423, "Mate", 1, 5));
    dblPut(g, 0, 3, dblPlain(9424, "Mine", 1, 5));
    CHECK(g.actionsLeft() == 2 && g.activate(0, false).ok);
    CHECK(g.player(1).lanes[0].damage == 1 && g.player(3).lanes[0].damage == 1 && g.player(3).lanes[3].damage == 1);   // each opposing Creature, both opponents
    CHECK(g.player(2).lanes[0].damage == 0 && g.player(0).lanes[3].damage == 0);                                          // never friendly ones
    CHECK(g.actionsLeft() == 1 && g.player(0).lanes[0].flooped && g.player(0).lanes[0].exhausted);                        // FLOOP and pay 1 action
    CHECK(!g.activate(0, false).ok);                                                                                       // Flooped already

    Game h = dblGame(kDblSwamp);                                            // no action left: it cannot be used
    dblPut(h, 0, 0, dblCard(319));
    dblPut(h, 1, 0, dblPlain(9425, "Foe", 1, 5));
    ScriptAccess(h).actionsLeft() = 0;
    CHECK(!h.activate(0, false).ok && h.player(1).lanes[0].damage == 0);

    Game k = dblGame(kDblSwamp);                                            // damage that is enough destroys the Creature
    dblPut(k, 0, 0, dblCard(319));
    dblPut(k, 3, 3, dblPlain(9426, "Weak", 1, 2), 1);
    CHECK(k.activate(0, false).ok && !k.player(3).lanes[3].creature.has_value());
}

void testDblInvestiGator() {
    auto team = [](int id, int cost, int owner) {
        Card c = scripted(id, "Team" + std::to_string(id), CardType::Teamwork, LandscapeType::IcyLands, cost);
        c.owner = owner;
        return c;
    };
    auto stage = [&](Game& g, const std::vector<Card>& top3) {   // top3[0] ends on top of the deck
        auto& deck = g.mutablePlayerForTests(0).deck;
        for (int i = static_cast<int>(top3.size()) - 1; i >= 0; --i) deck.push_back(top3[i]);
    };
    const std::array<DblLands, 4> lands{DblLands{LandscapeType::UselessSwamp, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands}, kDblSwamp, kDblSwamp, kDblSwamp};
    Game g = dblGame(lands);
    dblPut(g, 0, 0, dblCard(320));
    stage(g, {dblPlain(9430, "Filler1", 1, 3), team(9431, 1, 0), dblPlain(9432, "Filler2", 1, 3)});
    const std::size_t deckBefore = g.player(0).deck.size();
    CHECK(g.activate(0, false).ok);
    CHECK(g.player(0).teamwork && g.player(0).teamwork->id == 9431);        // played for free (no action spent)
    CHECK(g.actionsLeft() == 2);
    CHECK(g.player(0).deck.size() == deckBefore - 3);                       // the 3 revealed cards left the deck
    CHECK(dblCountInDiscard(g, 0, 9430) == 1 && dblCountInDiscard(g, 0, 9432) == 1 && dblCountInDiscard(g, 0, 9431) == 0);   // the others are discarded
    CHECK(g.player(0).lanes[0].flooped);                                    // FLOOP

    Game h = dblGame(lands);                                                // no Teamwork card revealed: everything is discarded
    dblPut(h, 0, 0, dblCard(320));
    stage(h, {dblPlain(9433, "A", 1, 3), dblPlain(9434, "B", 1, 3), dblPlain(9435, "C", 1, 3)});
    CHECK(h.activate(0, false).ok && !h.player(0).teamwork.has_value());
    CHECK(dblCountInDiscard(h, 0, 9433) + dblCountInDiscard(h, 0, 9434) + dblCountInDiscard(h, 0, 9435) == 3);

    Game k = dblGame(lands);                                                // two Teamwork cards: "a revealed teamwork card" is chosen, the other one is discarded
    dblPut(k, 0, 0, dblCard(320));
    stage(k, {team(9436, 1, 0), team(9437, 1, 0), dblPlain(9438, "C", 1, 3)});
    CHECK(k.activate(0, false).ok && dblPicking(k) && dblOptions(k) == 2);
    CHECK(k.pick(1).ok);
    CHECK(k.player(0).teamwork && k.player(0).teamwork->id == 9437 && dblCountInDiscard(k, 0, 9436) == 1 && dblCountInDiscard(k, 0, 9438) == 1);

    Game m = dblGame(lands);                                                // free still needs the Landscapes: cost 4 IcyLands with 3 is not enough
    dblPut(m, 0, 0, dblCard(320));
    stage(m, {team(9439, 4, 0), dblPlain(9440, "B", 1, 3), dblPlain(9441, "C", 1, 3)});
    CHECK(m.activate(0, false).ok && !m.player(0).teamwork.has_value() && dblCountInDiscard(m, 0, 9439) == 1);

    Game n = dblGame(lands);                                                // an old Teamwork card is replaced (it goes to its owner's discard pile)
    dblPut(n, 0, 0, dblCard(320));
    n.mutablePlayerForTests(0).teamwork = team(9442, 1, 0);
    stage(n, {team(9443, 1, 0), dblPlain(9444, "B", 1, 3), dblPlain(9445, "C", 1, 3)});
    CHECK(n.activate(0, false).ok && n.player(0).teamwork->id == 9443 && dblCountInDiscard(n, 0, 9442) == 1);

    Game e = dblGame(lands);                                                // fewer than 3 cards in the deck
    dblPut(e, 0, 0, dblCard(320));
    e.mutablePlayerForTests(0).deck.clear();
    stage(e, {team(9446, 1, 0)});
    CHECK(e.activate(0, false).ok && e.player(0).teamwork && e.player(0).deck.empty());
}

void testDblSubjuGator() {
    Game g = dblGame(kDblSwamp);
    dblPut(g, 0, 0, dblCard(321));
    dblPut(g, 3, 3, dblPlain(9450, "Facing", 1, 8));
    dblPut(g, 1, 1, dblPlain(9451, "Other", 1, 8));                         // not in the Lane of SubjuGator
    dblPut(g, 3, 2, dblPlain(9452, "Next", 1, 8));
    auto& discard = g.mutablePlayerForTests(0).discard;
    for (int i = 0; i < 4; ++i) discard.push_back(dblPlain(9460 + i, "D", 1, 1));
    CHECK(g.effectiveDefense(3, 3) == 8);                                   // 4 cards: no -1 yet
    discard.push_back(dblPlain(9470, "D", 1, 1));
    CHECK(g.effectiveDefense(3, 3) == 7);                                   // 5 cards: -1 DEF
    for (int i = 0; i < 5; ++i) discard.push_back(dblPlain(9471 + i, "D", 1, 1));
    CHECK(g.effectiveDefense(3, 3) == 6);                                   // 10 cards: -2
    CHECK(g.effectiveDefense(1, 1) == 8 && g.effectiveDefense(3, 2) == 8);  // only the opposing Creature in this Lane
    CHECK(g.effectiveAttack(3, 3) == 1);                                    // DEF only
    CHECK(g.effectiveDefense(0, 0) == 7);                                   // and not itself

    // "A Creature with low enough DEF can be destroyed as it enters play."
    Game h = dblGame(kDblSwamp);
    for (int i = 0; i < 10; ++i) h.mutablePlayerForTests(0).discard.push_back(dblPlain(9480 + i, "D", 1, 1));
    dblPut(h, 3, 3, dblPlain(9490, "Frail", 1, 2));
    h.mutablePlayerForTests(0).hand = {dblCard(321, 0)};
    CHECK(h.playCard(0, 0).ok);
    CHECK(!h.player(3).lanes[3].creature.has_value() && dblCountInDiscard(h, 3, 9490) == 1);
}

void testDblGranaryWeevil() {
    Game g = dblGame(kDblSwamp);
    dblPut(g, 0, 0, dblCard(322));
    CHECK(!g.activate(0, false).ok);                                        // no opposing Creature in this Lane: no target
    dblPut(g, 3, 3, dblPlain(9500, "Twin", 1, 9));
    dblPut(g, 1, 0, dblPlain(9501, "Twin", 1, 9));                          // same name, the other opponent
    dblPut(g, 0, 3, dblPlain(9502, "Twin", 1, 9));                          // same name, one of mine
    dblPut(g, 2, 2, dblPlain(9503, "Twin", 1, 9));                          // same name, my teammate's
    dblPut(g, 1, 1, dblPlain(9504, "Other", 1, 9));
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.actionsLeft() == 2);
    CHECK(g.activate(0, false).ok);
    CHECK(!g.player(0).lanes[0].creature.has_value() && dblCountInDiscard(g, 0, 322) == 1);               // Destroy SELF
    CHECK(!g.player(3).lanes[3].creature && !g.player(1).lanes[0].creature && !g.player(0).lanes[3].creature && !g.player(2).lanes[2].creature);   // "any Creature with the same name in play"
    CHECK(g.player(1).lanes[1].creature.has_value());                       // another name stays
    CHECK(g.actionsLeft() == 2);                                            // no action cost, no Floop

    Game h = dblGame(kDblSwamp);                                            // a Creature of the same name only matters when it is in play
    dblPut(h, 0, 0, dblCard(322));
    dblPut(h, 3, 3, dblPlain(9505, "Solo", 1, 9));
    dblPut(h, 3, 2, dblPlain(9506, "Solo2", 1, 9));
    CHECK(h.activate(0, false).ok && !h.player(3).lanes[3].creature && h.player(3).lanes[2].creature);
}

void testDblTailGator() {
    Game g = dblGame(kDblSwamp);
    Player& me = g.mutablePlayerForTests(0);
    dblPut(g, 0, 1, dblPlain(9510, "Destroyed", 1, 3));
    ScriptAccess a(g);
    a.destroyCreature(0, 1);                                                // a Creature placed into my discard pile this turn
    me.hand = {dblCard(323, 0), dblPlain(9511, "Discarded", 1, 3), spell(9512, "NotACreature", LandscapeType::Rainbow, 0)};
    a.discardFromHand(0, 1);                                                // a Creature discarded from the hand also counts
    a.discardFromHand(0, 1);                                                // a Spell does not
    CHECK(g.player(0).hand.size() == 1);
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).hand.size() == 2);                                    // played TailGator, drew 2

    Game h = dblGame(kDblSwamp);                                            // Creatures that were in the discard pile before this turn do not count
    for (int i = 0; i < 3; ++i) h.mutablePlayerForTests(0).discard.push_back(dblPlain(9513 + i, "Old", 1, 1));
    h.mutablePlayerForTests(0).discardAtTurnStart = 3;
    h.mutablePlayerForTests(0).hand = {dblCard(323, 0)};
    CHECK(h.playCard(0, 0).ok && h.player(0).hand.empty());

    Game k = dblGame(kDblSwamp);                                            // replacing a Creature: the replaced Creature is discarded first
    dblPut(k, 0, 0, dblPlain(9517, "Replaced", 1, 3));
    k.mutablePlayerForTests(0).hand = {dblCard(323, 0)};
    CHECK(k.playCard(0, 0).ok && k.player(0).hand.size() == 1);

    Game m = dblGame(kDblSwamp);                                            // another player's Creature goes to ITS owner's discard pile, not mine
    dblPut(m, 1, 0, dblPlain(9518, "Theirs", 1, 3));
    ScriptAccess(m).destroyCreature(1, 0);
    m.mutablePlayerForTests(0).hand = {dblCard(323, 0)};
    CHECK(m.playCard(0, 0).ok && m.player(0).hand.empty());
}

void testDblIrriGator() {
    const std::array<DblLands, 4> lands{DblLands{LandscapeType::SandyLands, LandscapeType::IcyLands, LandscapeType::UselessSwamp, LandscapeType::IcyLands}, kDblSwamp, kDblSwamp, kDblSwamp};
    Game g = dblGame(lands);
    dblPut(g, 0, 0, dblCard(324));
    dblPut(g, 0, 1, dblCard(324));
    CHECK(g.effectiveAttack(0, 0) == 1 && g.effectiveAttack(0, 1) == 3);    // +2 ATK only on an IcyLands Landscape
    g.mutablePlayerForTests(0).lanes[1].faceDown = true;                    // a face-down Landscape has no type
    CHECK(g.effectiveAttack(0, 1) == 1);
    g.mutablePlayerForTests(0).lanes[1].faceDown = false;
    dblPut(g, 0, 3, dblCard(324));
    CHECK(g.effectiveAttack(0, 3) == 3 && g.effectiveDefense(0, 3) == 5);
}

void testDblNaviGator() {
    Game g = dblGame(kDblSwamp);
    dblPut(g, 0, 0, dblCard(325));
    CHECK(!g.activate(0, false).ok);                                        // needs a card to discard
    g.mutablePlayerForTests(0).hand = {dblPlain(9520, "TwoCost", 1, 1, LandscapeType::Cornfield, 2), dblPlain(9521, "Cheap", 1, 1, LandscapeType::Cornfield, 0)};
    CHECK(g.canActivate(0, false).ok && g.activate(0, false).ok);
    CHECK(g.pendingDiscard().has_value());
    CHECK(g.chooseDiscard(0).ok);
    CHECK(g.effectiveAttack(0, 0) == 2 + 2);                                // +ATK equal to the cost of the discarded card
    CHECK(g.actionsLeft() == 2);
    CHECK(!g.canActivate(0, false).ok && !g.activate(0, false).ok);         // Limit: once per turn
    CHECK(g.player(0).hand.size() == 1);

    Game h = dblGame(kDblSwamp);                                            // a cost-0 card adds nothing
    dblPut(h, 0, 0, dblCard(325));
    h.mutablePlayerForTests(0).hand = {dblPlain(9522, "Free", 1, 1, LandscapeType::Cornfield, 0)};
    CHECK(h.activate(0, false).ok && h.chooseDiscard(0).ok && h.effectiveAttack(0, 0) == 2);

    CHECK(g.endTurn().ok);                                                  // the bonus lasts this turn only
    while (g.activePlayer() != 0) CHECK(g.endTurn().ok);
    CHECK(g.effectiveAttack(0, 0) == 2);
}

void testDblInstiGator() {
    Game g = dblGame(kDblSwamp);
    dblPut(g, 1, 1, dblPlain(9530, "FromBeto", 4, 6), 2);
    dblPut(g, 3, 0, dblPlain(9531, "FromDuda", 1, 6));
    g.mutablePlayerForTests(0).hand = {dblCard(326, 0)};
    CHECK(g.playCard(0, 0).ok);                                             // Lane 0 of seat 0 faces Duda's Lane 3 (empty)
    CHECK(dblPicking(g) && dblOptions(g) == 2);                             // "The opposing Creature can come from any opponent"
    CHECK(dblPick(g, "FromBeto"));
    CHECK(g.player(3).lanes[3].creature && g.player(3).lanes[3].creature->id == 9530);   // it is now on Duda's Landscape in InstiGator's Lane
    CHECK(g.player(3).lanes[3].damage == 2);                                // with its damage
    CHECK(!g.player(1).lanes[1].creature.has_value());
    CHECK(g.player(3).lanes[3].creature->owner == 1);                       // still owned by Beto

    Game h = dblGame(kDblSwamp);                                            // not when the Lane is not empty
    dblPut(h, 3, 3, dblPlain(9532, "Blocker", 1, 6));
    dblPut(h, 1, 1, dblPlain(9533, "Far", 1, 6));
    h.mutablePlayerForTests(0).hand = {dblCard(326, 0)};
    CHECK(h.playCard(0, 0).ok && !dblPicking(h) && h.player(1).lanes[1].creature.has_value() && h.player(3).lanes[3].creature->id == 9532);

    Game k = dblGame(kDblSwamp);                                            // one candidate: no question; same player: just moves
    dblPut(k, 3, 1, dblPlain(9534, "Only", 1, 6));
    k.mutablePlayerForTests(0).hand = {dblCard(326, 0)};
    CHECK(k.playCard(0, 0).ok && !dblPicking(k));
    CHECK(k.player(3).lanes[3].creature && k.player(3).lanes[3].creature->id == 9534 && !k.player(3).lanes[1].creature.has_value());

    Game m = dblGame(kDblSwamp);                                            // no opposing Creature: it simply enters play
    m.mutablePlayerForTests(0).hand = {dblCard(326, 0)};
    CHECK(m.playCard(0, 0).ok && m.player(0).lanes[0].creature.has_value());

    Game n = dblGame(kDblSwamp);                                            // my team's Creatures are not "opposing"
    dblPut(n, 2, 0, dblPlain(9535, "Mate", 1, 6));
    n.mutablePlayerForTests(0).hand = {dblCard(326, 0)};
    CHECK(n.playCard(0, 0).ok && n.player(2).lanes[0].creature.has_value() && !n.player(3).lanes[3].creature.has_value());
}

// ================================================================ Grand Prix deck: SandyLands Creatures

Card dblOwned(Card c, int owner) {
    c.owner = owner;
    return c;
}

void testDblSailingSandCrab() {
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(327, 0), dblOwned(dblPlain(9600, "OneA", 1, 4, LandscapeType::SandyLands, 1), 0),
                                       dblOwned(dblPlain(9601, "TwoA", 1, 4, LandscapeType::SandyLands, 2), 0), spell(9602, "OneSpell", LandscapeType::SandyLands, 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 1 && g.pendingChoice()->optional);   // only a Creature with cost 1 can be played
    CHECK(g.pick(0).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 4);                             // then the Lane is chosen (Lane 1 holds the Crab itself, which is ready)
    CHECK(dblPick(g, "Faixa 2"));
    CHECK(g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->id == 9600);
    CHECK(g.actionsLeft() == 1);                                            // the Crab cost 1; the Creature was free
    CHECK(g.player(0).hand.size() == 2);

    Game h = dblGame(kDblSandy);                                            // "you may": declining leaves the hand alone
    h.mutablePlayerForTests(0).hand = {dblCard(327, 0), dblOwned(dblPlain(9603, "OneA", 1, 4, LandscapeType::SandyLands, 1), 0)};
    CHECK(h.playCard(0, 0).ok && dblPicking(h) && h.declineChoice().ok);
    CHECK(h.player(0).hand.size() == 1 && !h.player(0).lanes[1].creature.has_value());

    Game k = dblGame(kDblSandy);                                            // no Creature with cost 1 in the hand: nothing to ask
    k.mutablePlayerForTests(0).hand = {dblCard(327, 0), dblOwned(dblPlain(9604, "TwoA", 1, 4, LandscapeType::SandyLands, 2), 0)};
    CHECK(k.playCard(0, 0).ok && !dblPicking(k));

    // Free still needs the Landscapes: no Cornfield Landscape, so a cornfield Creature with cost 1 cannot be played for free.
    Game m = dblGame(kDblSandy);
    m.mutablePlayerForTests(0).hand = {dblCard(327, 0), dblOwned(dblPlain(9605, "Corn", 1, 4, LandscapeType::Cornfield, 1), 0)};
    CHECK(m.playCard(0, 0).ok && !dblPicking(m) && m.player(0).hand.size() == 1);

    Game n = dblGame(kDblSandy);                                            // the played Creature's own text works (Sailing Sand Crab plays another one)
    n.mutablePlayerForTests(0).hand = {dblCard(327, 0), dblCard(327, 0), dblOwned(dblPlain(9606, "OneB", 1, 4, LandscapeType::SandyLands, 1), 0)};
    CHECK(n.playCard(0, 0).ok && dblPicking(n) && dblOptions(n) == 2);
    CHECK(dblPick(n, "Sailing") && dblPick(n, "Faixa 3"));
    CHECK(dblPicking(n) && dblOptions(n) == 1);                             // the second Crab asks too
}

void testDblLifeguardLobster() {
    Game g = dblGame(kDblSandy);
    dblPut(g, 0, 0, dblCard(328), 1);                                       // the Lobster itself is damaged: it cannot heal itself ("another")
    dblPut(g, 0, 1, dblPlain(9610, "Own", 1, 9), 2);
    dblPut(g, 3, 2, dblPlain(9611, "Foe", 1, 9), 1);
    dblPut(g, 2, 0, dblPlain(9612, "Mate", 1, 9), 1);
    g.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9613, "Newcomer", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(g.playCard(0, 2).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 3 && !g.pendingChoice()->optional);   // "you must": Own, Foe, Mate (not the Lobster)
    CHECK(dblPick(g, "Foe"));                                               // the rulebook allows a Creature you do not control
    CHECK(g.player(3).lanes[2].damage == 0 && g.player(0).lanes[1].damage == 2 && g.player(0).lanes[0].damage == 1);

    Game h = dblGame(kDblSandy);                                            // no damage anywhere: nothing to heal, nothing asked
    dblPut(h, 0, 0, dblCard(328));
    h.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9614, "Newcomer", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(h.playCard(0, 1).ok && !dblPicking(h));

    Game k = dblGame(kDblSandy);                                            // the Lobster entering is not "another Creature"
    dblPut(k, 0, 1, dblPlain(9615, "Hurt", 1, 9), 2);
    k.mutablePlayerForTests(0).hand = {dblCard(328, 0)};
    k.mutablePlayerForTests(0).landscapes = {LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands};
    CHECK(k.playCard(0, 0).ok && !dblPicking(k) && k.player(0).lanes[1].damage == 2);

    Game m = dblGame(kDblSandy);                                            // only "during your turn": a Creature that enters in Beto's turn does nothing
    CHECK(m.endTurn().ok && m.activePlayer() == 1);
    dblPut(m, 0, 0, dblCard(328));
    dblPut(m, 0, 1, dblPlain(9616, "Hurt", 1, 9), 2);
    m.mutablePlayerForTests(1).hand = {dblOwned(dblPlain(9617, "Newcomer", 1, 9, LandscapeType::SandyLands), 1)};
    CHECK(m.playCard(0, 0).ok && !dblPicking(m) && m.player(0).lanes[1].damage == 2);
}

void testDblShiftySandCrab() {
    Game g = dblGame(kDblSandy);
    dblPut(g, 0, 0, dblCard(329));
    g.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9620, "Newcomer", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(g.playCard(0, 2).ok);
    CHECK(dblPicking(g) && g.pendingChoice()->optional && dblOptions(g) == 1);
    CHECK(g.pick(0).ok);                                                    // swap positions with it and Shifty Sand Crab
    CHECK(g.player(0).lanes[0].creature->id == 9620 && g.player(0).lanes[2].creature->id == 329);

    Game h = dblGame(kDblSandy);                                            // "you may": declining keeps the positions
    dblPut(h, 0, 0, dblCard(329));
    h.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9621, "Newcomer", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(h.playCard(0, 2).ok && h.declineChoice().ok && h.player(0).lanes[0].creature->id == 329 && h.player(0).lanes[2].creature->id == 9621);

    Game k = dblGame(kDblSandy);                                            // damage and tiredness travel with each Creature
    dblPut(k, 0, 0, dblCard(329), 3);
    k.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9622, "Newcomer", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(k.playCard(0, 2).ok && k.pick(0).ok && k.player(0).lanes[2].damage == 3 && k.player(0).lanes[0].damage == 0);

    Game m = dblGame(kDblSandy);                                            // a Creature of another player cannot swap with it (not the same side)
    dblPut(m, 0, 0, dblCard(329));
    ScriptAccess(m).putIntoPlay(2, dblOwned(dblPlain(9623, "Mate", 1, 9, LandscapeType::SandyLands), 2), 1, {}, false);
    CHECK(!dblPicking(m) && m.player(0).lanes[0].creature->id == 329);

    Game n = dblGame(kDblSandy);                                            // only during your turn
    CHECK(n.endTurn().ok);
    dblPut(n, 0, 0, dblCard(329));
    n.mutablePlayerForTests(1).hand = {dblOwned(dblPlain(9624, "Newcomer", 1, 9, LandscapeType::SandyLands), 1)};
    CHECK(n.playCard(0, 0).ok && !dblPicking(n));
}

void testDblSlashySandCrab() {
    Game g = dblGame(kDblSandy);
    dblPut(g, 0, 1, dblCard(330));
    dblPut(g, 3, 2, dblPlain(9630, "Facing", 1, 20));                       // the Creature in Slashy's Lane
    dblPut(g, 3, 3, dblPlain(9631, "Elsewhere", 1, 20));
    g.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9632, "A", 1, 9, LandscapeType::SandyLands), 0), dblOwned(dblPlain(9633, "B", 1, 9, LandscapeType::SandyLands), 0),
                                       dblOwned(dblPlain(9634, "C", 1, 9, LandscapeType::SandyLands), 0), building(9635, "Hut", LandscapeType::SandyLands, 0)};
    ScriptAccess(g).actionsLeft() = 9;
    CHECK(g.playCard(0, 0).ok);                                             // Lane 0 is adjacent to Lane 1
    CHECK(g.player(3).lanes[2].damage == 2 && g.player(3).lanes[3].damage == 0);
    CHECK(g.playCard(0, 2).ok);                                             // Lane 2 is adjacent too
    CHECK(g.player(3).lanes[2].damage == 4);
    CHECK(g.playCard(0, 3).ok);                                             // Lane 3 is not adjacent to Lane 1
    CHECK(g.player(3).lanes[2].damage == 4);
    g.mutablePlayerForTests(0).hand = {building(9636, "Hut", LandscapeType::SandyLands, 0)};
    CHECK(g.playCard(0, 0).ok && g.player(3).lanes[2].damage == 4);         // a Building is not a Creature

    Game h = dblGame(kDblSandy);                                            // "you": a Creature that my teammate plays does not count
    dblPut(h, 0, 1, dblCard(330));
    dblPut(h, 3, 2, dblPlain(9637, "Facing", 1, 20));
    ScriptAccess(h).putIntoPlay(2, dblOwned(dblPlain(9638, "Mate", 1, 9, LandscapeType::SandyLands), 2), 0, {}, false);
    CHECK(h.player(3).lanes[2].damage == 0);

    Game k = dblGame(kDblSandy);                                            // nobody in Slashy's Lane: nothing happens
    dblPut(k, 0, 1, dblCard(330));
    k.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9639, "A", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(k.playCard(0, 0).ok);

    Game m = dblGame(kDblSandy);                                            // 2 damage can destroy the Creature
    dblPut(m, 0, 1, dblCard(330));
    dblPut(m, 3, 2, dblPlain(9640, "Frail", 1, 2));
    m.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9641, "A", 1, 9, LandscapeType::SandyLands), 0)};
    CHECK(m.playCard(0, 0).ok && !m.player(3).lanes[2].creature.has_value());
}

Card dblTeam(int id, int cost, int owner) {
    Card c = scripted(id, "Team" + std::to_string(id), CardType::Teamwork, LandscapeType::IcyLands, cost);
    c.owner = owner;
    return c;
}

void dblEndTurnsUntil(Game& g, int seat) {
    while (g.activePlayer() != seat) CHECK(g.endTurn().ok);
}

void testDblRepellingRockCrab() {
    // The Crab attacks: it takes the defender's counter-damage "from a Creature" and deals that much back.
    Game g = dblGame(kDblSandy);
    dblPut(g, 0, 0, dblCard(332));                                          // 1 ATK, 5 DEF
    dblPut(g, 3, 3, dblPlain(9650, "Foe", 2, 9));
    CHECK(g.startFight().ok && g.fightWith(0).ok);
    CHECK(g.player(0).lanes[0].damage == 2);                                // took 2
    CHECK(g.player(3).lanes[3].damage == 1 + 2);                            // 1 from the Crab's attack, 2 reflected

    // The Crab defends.
    Game h = dblGame(kDblSandy);
    dblEndTurnsUntil(h, 3);
    dblPut(h, 0, 0, dblCard(332));
    dblPut(h, 3, 3, dblPlain(9651, "Attacker", 4, 20));
    CHECK(h.startFight().ok && h.fightWith(3).ok);
    CHECK(h.player(0).lanes[0].damage == 4);
    CHECK(h.player(3).lanes[3].damage == 1 + 4);

    // Damage dealt by a Creature's ability: FumiGator of Beto hits the Crab for 1 and gets 1 back.
    Game k = dblGame(kDblSandy);
    CHECK(k.endTurn().ok && k.activePlayer() == 1);
    dblPut(k, 0, 2, dblCard(332));
    dblPut(k, 1, 0, dblCard(319));
    CHECK(k.activate(0, false).ok);
    CHECK(k.player(0).lanes[2].damage == 1 && k.player(1).lanes[0].damage == 1);

    // Damage from a Spell is not damage from a Creature.
    Game m = dblGame(std::array<DblLands, 4>{DblLands{LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp}, kDblSandy, kDblSandy, kDblSandy});
    dblPut(m, 0, 0, dblCard(332));
    dblPut(m, 3, 3, dblPlain(9652, "Foe", 2, 9));
    m.mutablePlayerForTests(0).hand = {dblCard(377, 0)};
    Target crab;
    crab.side = 0;
    crab.lane = 0;
    CHECK(m.playCard(0, 0, crab).ok);                                       // Staff of Frailty on the Crab: it keeps 1 DEF
    CHECK(m.player(0).lanes[0].damage == 4 && m.player(3).lanes[3].damage == 0);

    // The damage that is reflected comes from a Creature too: two Repelling Rock Crabs facing each other fight until the nesting limit ends it.
    Game n = dblGame(kDblSandy);
    dblPut(n, 0, 0, dblCard(332));
    dblPut(n, 3, 3, dblCard(332));
    CHECK(n.startFight().ok && n.fightWith(0).ok);
    CHECK(n.player(0).lanes[0].damage >= 5 || !n.player(0).lanes[0].creature.has_value());
}

void testDblRoutingRockCrab() {
    Game g = dblGame(kDblSandy);
    dblPut(g, 0, 1, dblCard(334));                                          // 2 ATK, 10 DEF
    dblPut(g, 3, 2, dblPlain(9660, "Foe", 3, 20));                          // faces Lane 1 of seat 0
    CHECK(g.startFight().ok && g.fightWith(1).ok);
    CHECK(g.player(0).lanes[1].damage == 3);
    CHECK(dblPicking(g) && g.pendingChoice()->optional && dblOptions(g) == 2 && g.pendingChoice()->player == 0);   // Lanes 2 and 4 of seat 3 are adjacent and empty
    CHECK(dblPick(g, "Faixa 4"));
    CHECK(!g.player(3).lanes[2].creature.has_value() && g.player(3).lanes[3].creature && g.player(3).lanes[3].creature->id == 9660);
    CHECK(g.player(3).lanes[3].damage == 2);                                // it keeps its damage

    Game h = dblGame(kDblSandy);                                            // "you may": declined
    dblPut(h, 0, 1, dblCard(334));
    dblPut(h, 3, 2, dblPlain(9661, "Foe", 3, 20));
    CHECK(h.startFight().ok && h.fightWith(1).ok && dblPicking(h) && h.declineChoice().ok);
    CHECK(h.player(3).lanes[2].creature.has_value());

    Game k = dblGame(kDblSandy);                                            // no adjacent empty Landscape: nothing to ask
    dblPut(k, 0, 1, dblCard(334));
    dblPut(k, 3, 2, dblPlain(9662, "Foe", 3, 20));
    dblPut(k, 3, 1, dblPlain(9663, "Left", 1, 20));
    dblPut(k, 3, 3, dblPlain(9664, "Right", 1, 20));
    CHECK(k.startFight().ok && k.fightWith(1).ok && !dblPicking(k));

    Game m = dblGame(kDblSandy);                                            // the attacker dies in the Fight: nobody to move
    dblPut(m, 0, 1, dblCard(334));
    dblPut(m, 3, 2, dblPlain(9665, "Weak", 3, 2));
    CHECK(m.startFight().ok && m.fightWith(1).ok && !dblPicking(m));

    Game n = dblGame(kDblSandy);                                            // damage from a Creature's ability also triggers it (rulebook)
    CHECK(n.endTurn().ok && n.activePlayer() == 1);
    dblPut(n, 0, 2, dblCard(334));
    dblPut(n, 1, 0, dblCard(319));
    CHECK(n.activate(0, false).ok);
    CHECK(dblPicking(n) && n.pendingChoice()->player == 0);                 // the Crab's controller decides, in Beto's turn
    CHECK(dblPick(n, "Faixa 2") && n.player(1).lanes[1].creature && n.player(1).lanes[1].creature->id == 319 && !n.player(1).lanes[0].creature.has_value());
}

void testDblTheCooper() {
    Game g = dblGame(kDblSandy);
    dblPut(g, 0, 0, dblCard(333));
    dblPut(g, 0, 1, dblPlain(9670, "Target", 1, 9));
    g.mutablePlayerForTests(0).teamwork = dblTeam(9671, 2, 0);
    g.mutablePlayerForTests(2).teamwork = dblTeam(9672, 1, 2);
    g.mutablePlayerForTests(1).teamwork = dblTeam(9673, 3, 1);              // the other team's does not count
    Target t;
    t.side = 0;
    t.lane = 1;
    CHECK(g.activate(0, false, t).ok);
    CHECK(g.effectiveAttack(0, 1) == 1 + 2 + 1);                            // "your team": mine and my teammate's
    CHECK(g.player(0).lanes[0].flooped);

    Game h = dblGame(kDblSandy);                                            // any Creature can be the target, an opposing one too
    dblPut(h, 0, 0, dblCard(333));
    dblPut(h, 3, 3, dblPlain(9674, "Foe", 1, 9));
    h.mutablePlayerForTests(2).teamwork = dblTeam(9675, 2, 2);
    Target foe;
    foe.side = 3;
    foe.lane = 3;
    CHECK(h.activate(0, false, foe).ok && h.effectiveAttack(3, 3) == 3);

    Game k = dblGame(kDblSandy);                                            // no Teamwork card: +0 ATK
    dblPut(k, 0, 0, dblCard(333));
    Target self;
    self.side = 0;
    self.lane = 0;
    CHECK(k.activate(0, false, self).ok && k.effectiveAttack(0, 0) == 3);
}

// ================================================================ IcyLands Creatures

void testDblBrigadierBananaSplit() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(353));                                          // 3 ATK
    dblPut(g, 3, 3, dblPlain(9680, "Frail", 5, 2));                         // faces it, on a frozen Landscape
    g.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(g.startFight().ok && g.fightWith(0).ok);
    CHECK(!g.player(3).lanes[3].creature.has_value());                      // destroyed by the 2 damage before the Fight damage...
    CHECK(g.player(0).lanes[0].damage == 0);                                // ...so there was no counter-damage
    CHECK(g.player(3).hp == kDoublesHp - 3);                                // ...and the attack went to the empty Lane

    Game h = dblGame(kDblIcy);                                              // not on a frozen Landscape: no target, the Fight goes on
    dblPut(h, 0, 0, dblCard(353));
    dblPut(h, 3, 3, dblPlain(9681, "Safe", 1, 9));
    CHECK(h.startFight().ok && h.fightWith(0).ok && h.player(3).lanes[3].damage == 3 && !dblPicking(h));

    Game k = dblGame(kDblIcy);                                              // any opposing Creature on a frozen Landscape: it is chosen
    dblPut(k, 0, 0, dblCard(353));
    dblPut(k, 3, 3, dblPlain(9682, "Facing", 1, 20));
    dblPut(k, 1, 1, dblPlain(9683, "Frozen", 1, 20));
    dblPut(k, 1, 0, dblPlain(9684, "NotFrozen", 1, 20));
    dblPut(k, 2, 0, dblPlain(9685, "MateFrozen", 1, 20));                   // not opposing
    k.mutablePlayerForTests(1).lanes[1].frozen = true;
    k.mutablePlayerForTests(2).lanes[0].frozen = true;
    k.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(k.startFight().ok && k.fightWith(0).ok);
    CHECK(dblPicking(k) && dblOptions(k) == 2);                             // Facing and Frozen
    CHECK(k.player(3).lanes[3].damage == 0 && k.player(0).lanes[0].exhausted);   // the Fight damage waits for the decision ("When SELF attacks")
    CHECK(dblPick(k, "Frozen"));
    CHECK(k.player(1).lanes[1].damage == 2 && k.player(2).lanes[0].damage == 0 && k.player(1).lanes[0].damage == 0);
    CHECK(k.player(3).lanes[3].damage == 3);                                // and then it happens
}

void testDblChocolateTaCody() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(354));
    dblPut(g, 1, 0, dblPlain(9690, "A", 1, 9));
    dblPut(g, 1, 3, dblPlain(9691, "B", 1, 9));
    dblPut(g, 3, 1, dblPlain(9692, "C", 1, 9));
    dblPut(g, 2, 2, dblPlain(9693, "Mate", 1, 9));
    CHECK(g.startFight().ok && !dblPicking(g));                             // nothing frozen in this Lane
    Game h = dblGame(kDblIcy);
    dblPut(h, 0, 0, dblCard(354));
    dblPut(h, 1, 0, dblPlain(9694, "A", 1, 9));
    dblPut(h, 1, 3, dblPlain(9695, "B", 1, 9));
    dblPut(h, 3, 1, dblPlain(9696, "C", 1, 9));
    dblPut(h, 2, 2, dblPlain(9697, "Mate", 1, 9));
    h.mutablePlayerForTests(3).lanes[3].frozen = true;                      // the Landscape that faces it counts ("any Landscape in this Lane")
    CHECK(h.startFight().ok);
    CHECK(dblPicking(h) && dblOptions(h) == 4);                             // "target player": any player
    CHECK(dblPick(h, "Beto"));
    CHECK(h.player(1).lanes[0].damage == 1 && h.player(1).lanes[3].damage == 1);   // each Creature Beto controls
    CHECK(h.player(3).lanes[1].damage == 0 && h.player(2).lanes[2].damage == 0);

    Game k = dblGame(kDblIcy);                                              // my own Landscape frozen; the targeted player may be my teammate
    dblPut(k, 0, 0, dblCard(354));
    dblPut(k, 2, 2, dblPlain(9698, "Mate", 1, 9));
    k.mutablePlayerForTests(0).lanes[0].frozen = true;
    CHECK(k.startFight().ok && dblPick(k, "Caio") && k.player(2).lanes[2].damage == 1);

    Game m = dblGame(kDblIcy);                                              // only at the start of MY Fight Phase; and a frozen Landscape in another Lane does not count
    dblPut(m, 0, 0, dblCard(354));
    dblPut(m, 1, 0, dblPlain(9699, "A", 1, 9));
    m.mutablePlayerForTests(0).lanes[1].frozen = true;
    CHECK(m.startFight().ok && !dblPicking(m));

    Game n = dblGame(kDblIcy);                                              // a Creature that cannot survive 1 damage dies at once
    dblPut(n, 0, 0, dblCard(354));
    dblPut(n, 1, 0, dblPlain(9700, "Weak", 1, 1));
    dblPut(n, 3, 3, dblPlain(9701, "Strong", 1, 9));
    dblPut(n, 3, 2, dblPlain(9702, "Strong2", 1, 9));
    n.mutablePlayerForTests(0).lanes[0].frozen = true;
    CHECK(n.startFight().ok && botResolveChoice(n, 0));
    CHECK(!n.player(1).lanes[0].creature.has_value() && n.player(3).lanes[3].damage == 0);   // the bot prefers the player whose Creature it kills

    Game q = dblGame(kDblIcy);                                              // the pick kills my only ready Creature: the turn must still end
    dblPut(q, 0, 0, dblCard(354), 6);
    q.mutablePlayerForTests(0).lanes[0].frozen = true;
    const int turnBefore = q.turnNumber();
    CHECK(q.startFight().ok && dblPick(q, "Ana"));
    CHECK(!q.player(0).lanes[0].creature.has_value());
    CHECK(q.activePlayer() != 0 && q.turnNumber() == turnBefore + 1);
}

void testDblFourStarFudge() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(355));
    ScriptAccess a(g);
    a.freezeLandscape(3, 0);                                                // any Landscape, any player's
    CHECK(g.player(0).hand.size() == 1);
    a.freezeLandscape(3, 0);                                                // it already has a token: it does not "become frozen" again
    CHECK(g.player(0).hand.size() == 1);
    a.freezeLandscape(0, 2);
    a.freezeLandscape(1, 1);
    CHECK(g.player(0).hand.size() == 3);                                    // one card per Landscape that becomes frozen

    Game h = dblGame(kDblIcy);                                              // the Creature's controller draws, whoever froze
    dblPut(h, 1, 0, dblCard(355));
    ScriptAccess(h).freezeLandscape(0, 0);
    CHECK(h.player(1).hand.size() == 1 && h.player(0).hand.empty());
}

void testDblFrozenBanaNancy() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(356));
    CHECK(g.startFight().ok && !dblPicking(g) && g.player(3).hp == kDoublesHp);   // no frozen token in this Lane

    Game h = dblGame(kDblIcy);
    dblPut(h, 0, 0, dblCard(356));
    h.mutablePlayerForTests(3).lanes[3].frozen = true;                      // the token on the facing Landscape counts
    CHECK(h.startFight().ok && dblPicking(h) && dblOptions(h) == 2);        // "target opponent": Beto or Duda, not my teammate
    CHECK(dblPick(h, "Beto"));
    CHECK(h.player(1).hp == kDoublesHp - 2 && h.player(3).hp == kDoublesHp - 2 && h.player(0).hp == kDoublesHp);   // team HP is shared

    Game k = dblGame(kDblIcy);                                              // two tokens in the Lane still mean 2 damage, once
    dblPut(k, 0, 0, dblCard(356));
    k.mutablePlayerForTests(0).lanes[0].frozen = true;
    k.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(k.startFight().ok && dblPick(k, "Duda") && k.player(3).hp == kDoublesHp - 2);

    Game m = dblGame(kDblIcy);                                              // a token in another Lane does not count
    dblPut(m, 0, 0, dblCard(356));
    m.mutablePlayerForTests(0).lanes[2].frozen = true;
    CHECK(m.startFight().ok && !dblPicking(m));
}

void testDblIceCreamCaptain() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(357, 0)};
    CHECK(g.effectiveCost(0, 0) == 4);
    g.mutablePlayerForTests(1).lanes[0].frozen = true;                      // one player controls a frozen Landscape
    CHECK(g.effectiveCost(0, 0) == 3);
    g.mutablePlayerForTests(1).lanes[2].frozen = true;                      // the same player twice: still one player
    CHECK(g.effectiveCost(0, 0) == 3);
    g.mutablePlayerForTests(3).lanes[1].frozen = true;
    g.mutablePlayerForTests(2).lanes[1].frozen = true;
    CHECK(g.effectiveCost(0, 0) == 1);                                      // Beto, Caio and Duda
    g.mutablePlayerForTests(0).lanes[3].frozen = true;                      // my own counts too: every player
    CHECK(g.effectiveCost(0, 0) == 0);
    CHECK(!g.playCard(0, 3).ok);                                            // Lane 3 of seat 0 is frozen: nobody can be played there
    CHECK(g.playCard(0, 1).ok && g.actionsLeft() == 2);                     // it costs nothing now

    Game h = dblGame(kDblIcy);                                              // two frozen Landscapes: 2 actions, the Landscape requirement uses the reduced cost
    h.mutablePlayerForTests(0).hand = {dblCard(357, 0)};
    h.mutablePlayerForTests(1).lanes[0].frozen = true;
    h.mutablePlayerForTests(3).lanes[0].frozen = true;
    h.mutablePlayerForTests(0).landscapes = {LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::SandyLands, LandscapeType::SandyLands};
    CHECK(h.effectiveCost(0, 0) == 2 && h.playCard(0, 0).ok && h.actionsLeft() == 0);
}

void testDblIceCreamSammy() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(358));
    CHECK(g.activate(0, false).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 8);                             // 8 Lanes on the table, each once
    CHECK(dblPick(g, "Beto (2) contra Ana (3)") || dblPick(g, "Ana (3) contra Beto (2)"));
    CHECK(g.player(0).lanes[2].frozen && g.player(1).lanes[1].frozen);      // both Landscapes of that Lane
    CHECK(!g.player(0).lanes[0].frozen && !g.player(3).lanes[3].frozen);
    CHECK(g.actionsLeft() == 1 && g.player(0).lanes[0].flooped);            // FLOOP and pay 1 action

    Game h = dblGame(kDblIcy);                                              // a Landscape that is already frozen simply stays
    dblPut(h, 0, 0, dblCard(358));
    h.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(h.activate(0, false).ok && dblPick(h, "Ana (1) contra Duda (4)"));
    CHECK(h.player(0).lanes[0].frozen && h.player(3).lanes[3].frozen);

    Game k = dblGame(kDblIcy);                                              // the bot freezes an opposing Lane rather than one of its own
    dblPut(k, 0, 0, dblCard(358));
    dblPut(k, 3, 3, dblPlain(9710, "Foe", 1, 9));
    CHECK(k.activate(0, false).ok && botResolveChoice(k, 0));
    int frozen = 0;
    for (int s = 0; s < 4; ++s) for (int l = 0; l < 4; ++l) frozen += k.player(s).lanes[l].frozen ? 1 : 0;
    CHECK(frozen == 2 && k.player(3).lanes[3].frozen);                     // the Lane of Sammy itself: it freezes the opposing Landscape with a Creature (a Landscape under its own Creature costs little)
}

void testDblMintChocouflage() {
    const Card bolt = spellText(9720, "Bolt", 0, "Deal 3 damage to target Creature.");
    Target mint;
    mint.side = 0;
    mint.lane = 0;
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(359));                                          // nothing faces it in Lane 0
    ScriptAccess a(g);
    a.resolveSpell(bolt, 3, {mint});                                        // a Spell of an opponent
    CHECK(g.player(0).lanes[0].damage == 0);
    a.resolveSpell(bolt, 1, {mint});
    CHECK(g.player(0).lanes[0].damage == 0);                                // the other opponent too
    for (const int caster : {2, 0}) {                                       // my teammate's Spell, and mine, are not "your opponent's": 3 damage destroys it (3 DEF)
        Game t = dblGame(kDblIcy);
        dblPut(t, 0, 0, dblCard(359));
        ScriptAccess(t).resolveSpell(bolt, caster, {mint});
        CHECK(!t.player(0).lanes[0].creature.has_value());
    }

    Game h = dblGame(kDblIcy);                                              // while an opposing Creature is in the Lane it is not protected
    dblPut(h, 0, 0, dblCard(359));
    dblPut(h, 3, 3, dblPlain(9721, "Facing", 1, 9));
    ScriptAccess(h).resolveSpell(bolt, 3, {mint});
    CHECK(!h.player(0).lanes[0].creature.has_value());

    Game k = dblGame(kDblIcy);                                              // damage that is not from a Spell or a Creature ability: burn, Heroes... (no source)
    dblPut(k, 0, 0, dblCard(359));
    ScriptAccess(k).damageCreature(0, 0, 1);
    CHECK(k.player(0).lanes[0].damage == 1);

    Game m = dblGame(kDblIcy);                                              // a Creature's ability: Duda's FumiGator in her own turn
    dblEndTurnsUntil(m, 3);
    dblPut(m, 0, 0, dblCard(359));
    dblPut(m, 3, 0, dblCard(319));                                          // not in Mint's Lane (it faces Lane 3 of Duda)
    CHECK(m.activate(0, false).ok);
    CHECK(m.player(0).lanes[0].damage == 0);
    CHECK(m.player(3).lanes[0].flooped);                                    // the ability was used, it just did no damage to it
}

void testDblMochaLauncher() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(360));
    dblPut(g, 3, 3, dblPlain(9730, "Frail", 1, 2));
    dblPut(g, 1, 1, dblPlain(9731, "Solid", 1, 9));
    Target frail;
    frail.side = 3;
    frail.lane = 3;
    Target solid;
    solid.side = 1;
    solid.lane = 1;
    CHECK(g.activate(0, false, frail).ok);
    CHECK(!g.player(3).lanes[3].creature.has_value() && g.player(3).lanes[3].frozen);   // destroyed this way: its Landscape freezes
    CHECK(g.actionsLeft() == 1 && g.player(0).lanes[0].flooped);

    Game h = dblGame(kDblIcy);                                              // not destroyed: no freezing
    dblPut(h, 0, 0, dblCard(360));
    dblPut(h, 1, 1, dblPlain(9732, "Solid", 1, 9));
    CHECK(h.activate(0, false, solid).ok);
    CHECK(h.player(1).lanes[1].damage == 2 && !h.player(1).lanes[1].frozen);

    Game k = dblGame(kDblIcy);                                              // any Creature can be the target, also one of mine
    dblPut(k, 0, 0, dblCard(360));
    dblPut(k, 0, 1, dblPlain(9733, "Mine", 1, 2), 1);
    Target mine;
    mine.side = 0;
    mine.lane = 1;
    CHECK(k.activate(0, false, mine).ok && !k.player(0).lanes[1].creature.has_value() && k.player(0).lanes[1].frozen);

    Game m = dblGame(kDblIcy);                                              // destroyed by earlier damage + 2: still "destroyed this way"
    dblPut(m, 0, 0, dblCard(360));
    dblPut(m, 1, 1, dblPlain(9734, "Hurt", 1, 5), 3);
    CHECK(m.activate(0, false, solid).ok && m.player(1).lanes[1].frozen);
}

void testDblPatriotPopsicle() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(361, 0)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(dblPicking(g) && g.pendingChoice()->optional && dblOptions(g) == 2);   // a Landscape in this Lane: mine or the one that faces it
    CHECK(dblPick(g, "Duda"));
    CHECK(g.player(3).lanes[3].frozen && !g.player(0).lanes[0].frozen);

    Game h = dblGame(kDblIcy);                                              // "you may"
    h.mutablePlayerForTests(0).hand = {dblCard(361, 0)};
    CHECK(h.playCard(0, 0).ok && h.declineChoice().ok && !h.player(0).lanes[0].frozen && !h.player(3).lanes[3].frozen);

    Game k = dblGame(kDblIcy);                                              // one is frozen already: only the other can be chosen
    k.mutablePlayerForTests(3).lanes[3].frozen = true;
    k.mutablePlayerForTests(0).hand = {dblCard(361, 0)};
    CHECK(k.playCard(0, 0).ok && dblPicking(k) && dblOptions(k) == 1 && dblPick(k, "Ana") && k.player(0).lanes[0].frozen);
}

void testDblSmoothEli() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(362));
    dblPut(g, 0, 3, dblCard(355));                                          // Four Star Fudge: the Landscape that receives the token "becomes frozen"
    CHECK(!g.activate(0, false).ok);                                        // no frozen token in play
    g.mutablePlayerForTests(3).lanes[1].frozen = true;
    CHECK(g.canActivate(0, false).ok && g.activate(0, false).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 15);                            // a new Landscape: any of the 16 without a token (15)
    CHECK(dblPick(g, "Ana, faixa 3"));
    CHECK(!g.player(3).lanes[1].frozen && g.player(0).lanes[2].frozen);
    CHECK(g.player(0).hand.size() == 1);                                    // Four Star Fudge drew for the new frozen Landscape
    CHECK(g.player(0).lanes[0].flooped && g.actionsLeft() == 2);            // FLOOP only

    Game h = dblGame(kDblIcy);                                              // several tokens: the token is chosen first
    dblPut(h, 0, 0, dblCard(362));
    h.mutablePlayerForTests(3).lanes[1].frozen = true;
    h.mutablePlayerForTests(1).lanes[2].frozen = true;
    CHECK(h.activate(0, false).ok && dblPicking(h) && dblOptions(h) == 2);
    CHECK(dblPick(h, "Beto, faixa 3") && dblPicking(h) && dblOptions(h) == 14);   // the Landscapes without a token
    CHECK(dblPick(h, "Caio, faixa 1"));
    CHECK(!h.player(1).lanes[2].frozen && h.player(2).lanes[0].frozen && h.player(3).lanes[1].frozen);

    Game k = dblGame(kDblIcy);                                              // every Landscape frozen: there is no new Landscape
    dblPut(k, 0, 0, dblCard(362));
    for (int s = 0; s < 4; ++s) for (int l = 0; l < 4; ++l) k.mutablePlayerForTests(s).lanes[l].frozen = true;
    CHECK(!k.activate(0, false).ok);
}

void testDblSoftieRecruit() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(363, 0)};
    CHECK(g.playCard(0, 0).ok && g.actionsLeft() == 2);                     // paid 1, gained 1: nobody faces it in this Lane

    Game h = dblGame(kDblIcy);                                              // an opposing Creature in the Lane: no action
    dblPut(h, 3, 3, dblPlain(9740, "Facing", 1, 9));
    h.mutablePlayerForTests(0).hand = {dblCard(363, 0)};
    CHECK(h.playCard(0, 0).ok && h.actionsLeft() == 1);

    Game k = dblGame(kDblIcy);                                              // an opposing Creature elsewhere does not matter
    dblPut(k, 3, 2, dblPlain(9741, "Elsewhere", 1, 9));
    k.mutablePlayerForTests(0).hand = {dblCard(363, 0)};
    CHECK(k.playCard(0, 0).ok && k.actionsLeft() == 2);

    Game m = dblGame(kDblIcy);                                              // a Creature of my teammate is not "your opponent's"
    dblPut(m, 2, 0, dblPlain(9742, "Mate", 1, 9));
    m.mutablePlayerForTests(0).hand = {dblCard(363, 0)};
    CHECK(m.playCard(0, 0).ok && m.actionsLeft() == 2);
}

void testDblUltraDog() {
    Game g = dblGame(kDblIcy);
    dblPut(g, 0, 0, dblCard(364));
    dblPut(g, 1, 1, dblPlain(9750, "Foe", 1, 9));
    dblPut(g, 2, 3, dblPlain(9751, "Mate", 1, 9));
    CHECK(g.activate(0, false).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 3);                             // Landscapes with a Creature: the Dog's own, Beto's and Caio's
    CHECK(dblPick(g, "Beto"));
    CHECK(g.player(1).lanes[1].frozen && !g.player(0).lanes[0].frozen && !g.player(2).lanes[3].frozen);
    CHECK(g.player(0).lanes[0].flooped && g.actionsLeft() == 2);

    Game h = dblGame(kDblIcy);                                              // alone: its own Landscape is the only one with a Creature (the target is mandatory)
    dblPut(h, 0, 0, dblCard(364));
    CHECK(h.activate(0, false).ok && h.player(0).lanes[0].frozen);

    Game k = dblGame(kDblIcy);                                              // an empty Landscape is not a legal target; the bot takes an opposing one
    dblPut(k, 0, 0, dblCard(364));
    dblPut(k, 3, 3, dblPlain(9752, "Foe", 1, 9));
    CHECK(k.activate(0, false).ok && botResolveChoice(k, 0) && k.player(3).lanes[3].frozen);
}

// ================================================================ Spells

Target dblTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target dblPlayer(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}

Target dblLandscape(int side, int lane) {
    Target t = dblTarget(side, lane);
    t.isLandscape = true;
    return t;
}

const std::array<DblLands, 4> kDblSwampSeat0{DblLands{LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::IcyLands, LandscapeType::IcyLands}, kDblSandy, kDblSandy, kDblSandy};

void testDblStaffOfFrailty() {
    Game g = dblGame(kDblSwampSeat0);
    g.mutablePlayerForTests(0).hand = {dblCard(377, 0)};
    CHECK(!g.canPlay(0, 0).ok);                                             // "target Creature": none in play, it cannot be played
    dblPut(g, 3, 3, dblPlain(9800, "Big", 1, 8), 2);
    CHECK(g.playCard(0, 0, dblTarget(3, 3)).ok);
    CHECK(g.player(3).lanes[3].damage == 7 && g.effectiveDefense(3, 3) - g.player(3).lanes[3].damage == 1);   // until it has 1 DEF remaining

    Game h = dblGame(kDblSwampSeat0);                                       // already at 1 remaining: nothing is added (it never heals)
    h.mutablePlayerForTests(0).hand = {dblCard(377, 0)};
    dblPut(h, 3, 3, dblPlain(9801, "Hurt", 1, 8), 7);
    CHECK(h.playCard(0, 0, dblTarget(3, 3)).ok && h.player(3).lanes[3].damage == 7);

    Game k = dblGame(kDblSwampSeat0);                                       // the DEF counts with bonuses; any Creature, mine too
    k.mutablePlayerForTests(0).hand = {dblCard(377, 0)};
    dblPut(k, 0, 0, dblCard(324));                                          // IrriGator on Swamp: no bonus (5 DEF)
    CHECK(k.playCard(0, 0, dblTarget(0, 0)).ok && k.player(0).lanes[0].damage == 4);
}

void testDblBailOut() {
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(379, 0)};
    CHECK(!g.canPlay(0, 0).ok);                                             // no Creature I own
    dblPut(g, 3, 3, dblPlain(9810, "Theirs", 1, 8));
    CHECK(!g.canPlay(0, 0).ok);
    dblPut(g, 0, 1, dblOwned(dblPlain(9811, "Foreign", 1, 8, LandscapeType::SandyLands), 2));   // I control it but my teammate owns it
    CHECK(!g.canPlay(0, 0).ok);
    dblPut(g, 0, 2, dblPlain(9812, "Hurt", 1, 8, LandscapeType::SandyLands), 4);
    CHECK(g.canPlay(0, 0).ok);
    CHECK(g.playCard(0, 0).ok);
    CHECK(!dblPicking(g) || dblOptions(g) == 4);                            // only one Creature I own: no question about it; then the Lane
    CHECK(dblPick(g, "Faixa 4"));
    CHECK(!g.player(0).lanes[2].creature.has_value() && g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->id == 9812);
    CHECK(g.player(0).lanes[3].damage == 0 && g.player(0).hand.empty());    // healed by leaving play
    CHECK(g.actionsLeft() == 1);                                            // only the Spell was paid

    Game h = dblGame(kDblSandy);                                            // "you own": a Creature of mine that stands on an opponent's Landscape counts
    h.mutablePlayerForTests(0).hand = {dblCard(379, 0)};
    dblPut(h, 3, 3, dblOwned(dblPlain(9813, "Lent", 1, 8, LandscapeType::SandyLands), 0));
    CHECK(h.canPlay(0, 0).ok && h.playCard(0, 0).ok);
    CHECK(!h.player(3).lanes[3].creature.has_value() && dblPicking(h) && dblPick(h, "Faixa 1"));
    CHECK(h.player(0).lanes[0].creature && h.player(0).lanes[0].creature->id == 9813);

    Game k = dblGame(kDblSandy);                                            // free still needs the Landscapes: a cost-2 SandyLands Creature with a single SandyLands stays in the hand
    k.mutablePlayerForTests(0).hand = {dblCard(379, 0)};
    dblPut(k, 0, 0, dblOwned(dblPlain(9814, "TwoCost", 1, 8, LandscapeType::SandyLands, 2), 0));
    k.mutablePlayerForTests(0).landscapes = {LandscapeType::SandyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
    CHECK(k.playCard(0, 0).ok == true && !dblPicking(k));
    CHECK(k.player(0).hand.size() == 1 && !k.player(0).lanes[0].creature.has_value());
}

void testDblScorchingServe() {
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(380, 0)};
    dblPut(g, 3, 3, dblPlain(9820, "Pricey", 1, 8, LandscapeType::Cornfield, 3));
    dblPut(g, 0, 0, dblPlain(9821, "Mine", 1, 8));
    CHECK(!g.playCard(0, 0, dblTarget(0, 0)).ok);                           // "opposing" only
    CHECK(g.playCard(0, 0, dblTarget(3, 3)).ok);
    CHECK(!g.player(3).lanes[3].creature.has_value());
    CHECK(g.player(1).hand.size() == 3 && g.player(3).hand.size() == 3);    // each opponent draws cards equal to its cost
    CHECK(g.player(0).hand.empty() && g.player(2).hand.empty());

    Game h = dblGame(kDblSandy);                                            // cost 0: nobody draws
    h.mutablePlayerForTests(0).hand = {dblCard(380, 0)};
    dblPut(h, 1, 1, dblPlain(9822, "Free", 1, 8, LandscapeType::Cornfield, 0));
    CHECK(h.playCard(0, 0, dblTarget(1, 1)).ok && h.player(1).hand.empty() && h.player(3).hand.empty());
}

void testDblBeachBlast() {
    auto stage = [](Game& g, const std::vector<Card>& top3) {
        auto& deck = g.mutablePlayerForTests(0).deck;
        for (int i = static_cast<int>(top3.size()) - 1; i >= 0; --i) deck.push_back(dblOwned(top3[i], 0));
    };
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(388, 0)};
    stage(g, {dblPlain(9830, "Top", 1, 3), dblPlain(9831, "Middle", 1, 3), dblPlain(9832, "Bottom", 1, 3)});
    const std::size_t deckBefore = g.player(0).deck.size();
    CHECK(g.playCard(0, 0).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 3 && !g.pendingChoice()->optional);   // reveal 3, draw 1
    CHECK(dblPick(g, "Bottom"));
    CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 9832);
    CHECK(g.player(0).deck.size() == deckBefore - 3);
    CHECK(dblCountInDiscard(g, 0, 9830) == 1 && dblCountInDiscard(g, 0, 9831) == 1);   // the rest is discarded
    CHECK(dblPicking(g) && g.pendingChoice()->optional && dblOptions(g) == 1);  // "After playing this, you may put it into your teammate's hand"
    CHECK(g.pick(0).ok);
    CHECK(g.player(2).hand.size() == 1 && g.player(2).hand[0].id == 388 && dblCountInDiscard(g, 0, 388) == 0);

    Game h = dblGame(kDblSandy);                                            // declined: it stays in the discard pile
    h.mutablePlayerForTests(0).hand = {dblCard(388, 0)};
    stage(h, {dblPlain(9833, "A", 1, 3), dblPlain(9834, "B", 1, 3), dblPlain(9835, "C", 1, 3)});
    CHECK(h.playCard(0, 0).ok && h.pick(0).ok && dblPicking(h) && h.declineChoice().ok);
    CHECK(h.player(2).hand.empty() && dblCountInDiscard(h, 0, 388) == 1 && h.player(0).hand[0].id == 9833);

    Game k = dblGame(kDblSandy);                                            // a single card left: it is drawn without asking
    k.mutablePlayerForTests(0).hand = {dblCard(388, 0)};
    k.mutablePlayerForTests(0).deck.clear();
    stage(k, {dblPlain(9836, "Only", 1, 3)});
    CHECK(k.playCard(0, 0).ok && k.player(0).hand.size() == 1 && k.player(0).deck.empty() && dblPicking(k));

    Game m = dblGame(kDblSandy);                                            // an empty deck: nothing is drawn
    m.mutablePlayerForTests(0).hand = {dblCard(388, 0)};
    m.mutablePlayerForTests(0).deck.clear();
    CHECK(m.playCard(0, 0).ok && m.player(0).hand.empty() && dblPicking(m));
}

void testDblDuet() {
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(389, 0)};
    dblPut(g, 0, 1, dblPlain(9840, "Mine", 1, 9), 2);
    dblPut(g, 3, 2, dblPlain(9841, "Foe", 1, 9), 1);
    dblPut(g, 2, 0, dblPlain(9842, "Mate", 1, 9), 3);
    CHECK(g.playCard(0, 0).ok);                                             // free (cost 0)
    CHECK(g.player(0).lanes[1].damage == 1);                                // the one Creature I control that has damage: no question
    CHECK(dblPicking(g) && dblOptions(g) == 2);                             // then a Creature I do not control: my teammate's or an opponent's
    CHECK(dblPick(g, "Caio"));
    CHECK(g.player(2).lanes[0].damage == 2 && g.player(3).lanes[2].damage == 1);

    Game h = dblGame(kDblSandy);                                            // none of mine is damaged: only the second heal happens
    h.mutablePlayerForTests(0).hand = {dblCard(389, 0)};
    dblPut(h, 0, 1, dblPlain(9843, "Mine", 1, 9));
    dblPut(h, 3, 2, dblPlain(9844, "Foe", 1, 9), 2);
    CHECK(h.playCard(0, 0).ok && h.player(3).lanes[2].damage == 1 && !dblPicking(h));

    Game k = dblGame(kDblSandy);                                            // two of mine: I choose
    k.mutablePlayerForTests(0).hand = {dblCard(389, 0)};
    dblPut(k, 0, 0, dblPlain(9845, "A", 1, 9), 1);
    dblPut(k, 0, 3, dblPlain(9846, "B", 1, 9), 4);
    CHECK(k.playCard(0, 0).ok && dblPicking(k) && dblOptions(k) == 2 && dblPick(k, "faixa 4"));
    CHECK(k.player(0).lanes[3].damage == 3 && k.player(0).lanes[0].damage == 1);
}

void testDblTwinsies() {
    auto topOf = [](Game& g, int seat, int cost, int id) {
        g.mutablePlayerForTests(seat).deck.push_back(dblOwned(dblPlain(id, "Top" + std::to_string(id), 1, 1, LandscapeType::Cornfield, cost), seat));
    };
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(390, 0)};
    CHECK(!g.playCard(0, 0, dblPlayer(0)).ok);                              // "another" player
    topOf(g, 0, 2, 9850);
    topOf(g, 2, 2, 9851);
    const std::size_t mateDeck = g.player(2).deck.size();
    CHECK(g.playCard(0, 0, dblPlayer(2)).ok);
    CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 9850);   // I draw a card
    CHECK(g.player(2).hand.size() == 1 && g.player(2).hand[0].id == 9851 && g.player(2).deck.size() == mateDeck - 1);   // the costs match: the targeted player draws it

    Game h = dblGame(kDblSandy);                                            // the costs differ: it stays on top of their deck; an opponent can be the target
    h.mutablePlayerForTests(0).hand = {dblCard(390, 0)};
    topOf(h, 0, 1, 9852);
    topOf(h, 1, 2, 9853);
    CHECK(h.playCard(0, 0, dblPlayer(1)).ok);
    CHECK(h.player(0).hand.size() == 1 && h.player(1).hand.empty() && h.player(1).deck.back().id == 9853);

    Game k = dblGame(kDblSandy);                                            // their deck is empty
    k.mutablePlayerForTests(0).hand = {dblCard(390, 0)};
    k.mutablePlayerForTests(3).deck.clear();
    CHECK(k.playCard(0, 0, dblPlayer(3)).ok && k.player(3).hand.empty() && k.player(0).hand.size() == 1);

    Game m = dblGame(kDblSandy);                                            // my deck is empty: nothing to compare with
    m.mutablePlayerForTests(0).hand = {dblCard(390, 0)};
    m.mutablePlayerForTests(0).deck.clear();
    topOf(m, 1, 0, 9854);
    CHECK(m.playCard(0, 0, dblPlayer(1)).ok && m.player(1).hand.empty() && m.player(0).hand.empty());
}

void testDblMatchyMatchy() {
    auto top2 = [](Game& g, int cost1, int cost2) {
        auto& deck = g.mutablePlayerForTests(0).deck;
        deck.push_back(dblOwned(dblPlain(9861, "Second", 1, 1, LandscapeType::Cornfield, cost2), 0));
        deck.push_back(dblOwned(dblPlain(9860, "First", 1, 1, LandscapeType::Cornfield, cost1), 0));
    };
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(391, 0)};
    top2(g, 2, 2);
    const std::size_t deckBefore = g.player(0).deck.size();
    CHECK(!g.playCard(0, 0, dblPlayer(2)).ok);                              // "target opponent"
    CHECK(g.playCard(0, 0, dblPlayer(1)).ok);
    CHECK(g.player(0).deck.size() == deckBefore - 2 && dblCountInDiscard(g, 0, 9860) == 1 && dblCountInDiscard(g, 0, 9861) == 1);
    CHECK(g.player(1).hp == kDoublesHp - 4 && g.player(3).hp == kDoublesHp - 4);   // same cost: damage equal to the combined cost
    CHECK(dblPicking(g) && g.pendingChoice()->optional && g.pick(0).ok);
    CHECK(g.player(2).hand.size() == 1 && g.player(2).hand[0].id == 391 && dblCountInDiscard(g, 0, 391) == 0);

    Game h = dblGame(kDblSandy);                                            // different costs: no damage; both are discarded anyway; the offer can be declined
    h.mutablePlayerForTests(0).hand = {dblCard(391, 0)};
    top2(h, 1, 2);
    CHECK(h.playCard(0, 0, dblPlayer(3)).ok && h.player(3).hp == kDoublesHp);
    CHECK(dblCountInDiscard(h, 0, 9860) + dblCountInDiscard(h, 0, 9861) == 2);
    CHECK(dblPicking(h) && h.declineChoice().ok && dblCountInDiscard(h, 0, 391) == 1 && h.player(2).hand.empty());

    Game k = dblGame(kDblSandy);                                            // only one card in the deck: there is no pair
    k.mutablePlayerForTests(0).hand = {dblCard(391, 0)};
    k.mutablePlayerForTests(0).deck.clear();
    k.mutablePlayerForTests(0).deck.push_back(dblOwned(dblPlain(9862, "Alone", 1, 1, LandscapeType::Cornfield, 3), 0));
    CHECK(k.playCard(0, 0, dblPlayer(1)).ok && k.player(1).hp == kDoublesHp && k.player(0).deck.empty());

    Game m = dblGame(kDblSandy);                                            // cost 0 and 0: combined cost 0
    m.mutablePlayerForTests(0).hand = {dblCard(391, 0)};
    top2(m, 0, 0);
    CHECK(m.playCard(0, 0, dblPlayer(1)).ok && m.player(1).hp == kDoublesHp);
}

void testDblJinx() {
    Game g = dblGame(kDblSandy);
    g.mutablePlayerForTests(0).hand = {dblCard(392, 0)};
    g.mutablePlayerForTests(1).hand = {dblOwned(dblPlain(9870, "TwoCost", 1, 1, LandscapeType::Cornfield, 2), 1)};
    g.mutablePlayerForTests(3).hand = {dblOwned(dblPlain(9871, "OneCost", 1, 1, LandscapeType::Cornfield, 1), 3)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 4);                             // "Choose two players": any of the 4
    CHECK(dblPick(g, "Beto"));
    CHECK(dblPicking(g) && dblOptions(g) == 3);                             // a different one
    CHECK(dblPick(g, "Duda"));
    CHECK(g.player(1).hand.empty() && g.player(3).hand.empty());            // the costs do not match: both discard the revealed card
    CHECK(dblCountInDiscard(g, 1, 9870) == 1 && dblCountInDiscard(g, 3, 9871) == 1);

    Game h = dblGame(kDblSandy);                                            // the costs match: nobody discards
    h.mutablePlayerForTests(0).hand = {dblCard(392, 0)};
    h.mutablePlayerForTests(1).hand = {dblOwned(dblPlain(9872, "A", 1, 1, LandscapeType::Cornfield, 1), 1)};
    h.mutablePlayerForTests(2).hand = {dblOwned(dblPlain(9873, "B", 1, 1, LandscapeType::Cornfield, 1), 2)};
    CHECK(h.playCard(0, 0).ok && dblPick(h, "Beto") && dblPick(h, "Caio"));
    CHECK(h.player(1).hand.size() == 1 && h.player(2).hand.size() == 1);

    Game k = dblGame(kDblSandy);                                            // one of them has no card: the costs cannot match, the other card is discarded
    k.mutablePlayerForTests(0).hand = {dblCard(392, 0)};
    k.mutablePlayerForTests(3).hand = {dblOwned(dblPlain(9874, "Lonely", 1, 1, LandscapeType::Cornfield, 1), 3)};
    CHECK(k.playCard(0, 0).ok && dblPick(k, "Beto") && dblPick(k, "Duda"));
    CHECK(k.player(3).hand.empty() && dblCountInDiscard(k, 3, 9874) == 1);

    Game m = dblGame(kDblSandy);                                            // the caster may choose herself; the bot chooses two opponents
    m.mutablePlayerForTests(0).hand = {dblCard(392, 0), dblOwned(dblPlain(9875, "Mine", 1, 1, LandscapeType::Cornfield, 2), 0)};
    m.mutablePlayerForTests(1).hand = {dblOwned(dblPlain(9876, "Theirs", 1, 1, LandscapeType::Cornfield, 1), 1)};
    CHECK(m.playCard(0, 0).ok && dblPick(m, "Ana") && dblPick(m, "Beto"));
    CHECK(m.player(0).hand.empty() && m.player(1).hand.empty());
    Game n = dblGame(kDblSandy);
    n.mutablePlayerForTests(0).hand = {dblCard(392, 0)};
    n.mutablePlayerForTests(1).hand = {dblOwned(dblPlain(9877, "X", 1, 1, LandscapeType::Cornfield, 1), 1)};
    n.mutablePlayerForTests(3).hand = {dblOwned(dblPlain(9878, "Y", 1, 1, LandscapeType::Cornfield, 2), 3)};
    n.mutablePlayerForTests(2).hand = {dblOwned(dblPlain(9879, "Mate", 1, 1, LandscapeType::Cornfield, 2), 2)};
    CHECK(n.playCard(0, 0).ok && botResolveChoice(n, 0) && botResolveChoice(n, 0));
    CHECK(n.player(1).hand.empty() && n.player(3).hand.empty() && n.player(2).hand.size() == 1);
}

void testDblBombPop() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(397, 0)};
    dblPut(g, 3, 3, dblPlain(9880, "Cold", 1, 9));
    dblPut(g, 1, 1, dblPlain(9881, "Warm", 1, 9));
    CHECK(!g.canPlay(0, 0).ok);                                             // no Creature on a frozen Landscape: no target
    g.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(g.canPlay(0, 0).ok && g.playCard(0, 0).ok);
    CHECK(!g.player(3).lanes[3].creature.has_value() && g.player(1).lanes[1].creature.has_value());   // the only one: no question

    Game h = dblGame(kDblIcy);                                              // several: the player chooses, mine included
    h.mutablePlayerForTests(0).hand = {dblCard(397, 0)};
    dblPut(h, 0, 0, dblPlain(9882, "Mine", 1, 9));
    dblPut(h, 3, 3, dblPlain(9883, "Cold", 1, 9));
    h.mutablePlayerForTests(0).lanes[0].frozen = true;
    h.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(h.playCard(0, 1).ok && dblPicking(h) && dblOptions(h) == 2 && dblPick(h, "Duda"));
    CHECK(h.player(0).lanes[0].creature.has_value() && !h.player(3).lanes[3].creature.has_value());
}

void testDblFrozenLemonAid() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(398, 0)};
    dblPut(g, 0, 0, dblPlain(9890, "A", 1, 9), 3);
    dblPut(g, 0, 1, dblPlain(9891, "B", 1, 9), 1);
    dblPut(g, 2, 0, dblPlain(9892, "C", 1, 9), 2);
    dblPut(g, 2, 1, dblPlain(9893, "D", 1, 9), 1);
    dblPut(g, 3, 2, dblPlain(9894, "Foe", 1, 9), 4);
    for (const auto& [s, l] : std::vector<std::pair<int, int>>{{1, 0}, {3, 3}, {2, 2}}) g.mutablePlayerForTests(s).lanes[l].frozen = true;   // 3 frozen Landscapes
    CHECK(g.playCard(0, 0).ok);
    CHECK(dblPicking(g) && dblOptions(g) == 4);                             // my Creatures and my teammate's, not the opposing one
    CHECK(dblPick(g, "Ana, faixa 1") && dblPicking(g) && dblOptions(g) == 3);
    CHECK(dblPick(g, "Caio, faixa 1") && dblPicking(g) && dblOptions(g) == 2);
    CHECK(dblPick(g, "Ana, faixa 2"));
    CHECK(g.player(0).lanes[0].damage == 2 && g.player(2).lanes[0].damage == 1 && g.player(0).lanes[1].damage == 0);
    CHECK(g.player(2).lanes[1].damage == 1 && g.player(3).lanes[2].damage == 4);   // 3 Creatures healed: the 4th and the opposing one are not

    Game h = dblGame(kDblIcy);                                              // more frozen Landscapes than damaged Creatures: each is healed once
    h.mutablePlayerForTests(0).hand = {dblCard(398, 0)};
    dblPut(h, 0, 0, dblPlain(9895, "A", 1, 9), 3);
    dblPut(h, 2, 0, dblPlain(9896, "B", 1, 9), 3);
    for (int l = 0; l < 4; ++l) h.mutablePlayerForTests(1).lanes[l].frozen = true;
    CHECK(h.playCard(0, 0).ok && !dblPicking(h) && h.player(0).lanes[0].damage == 2 && h.player(2).lanes[0].damage == 2);

    Game k = dblGame(kDblIcy);                                              // no frozen Landscape: it heals nothing
    k.mutablePlayerForTests(0).hand = {dblCard(398, 0)};
    dblPut(k, 0, 0, dblPlain(9897, "A", 1, 9), 3);
    CHECK(k.playCard(0, 0).ok && k.player(0).lanes[0].damage == 3 && !dblPicking(k));
}

void testDblIceSing() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(399, 0)};
    CHECK(g.playCard(0, 0).ok);
    int picks = 0;
    while (dblPicking(g) && picks < 10) {
        CHECK(dblOptions(g) == 4);                                          // 4 unfrozen Landscapes of that player
        CHECK(g.pick(picks % 4).ok);
        ++picks;
    }
    CHECK(picks == 4);                                                      // one Landscape of each player
    for (int s = 0; s < 4; ++s) {
        int frozen = 0;
        for (const Lane& l : g.player(s).lanes) frozen += l.frozen ? 1 : 0;
        CHECK(frozen == 1);
    }
    CHECK(g.player(0).hand.size() == 1);                                    // then draw a card

    Game h = dblGame(kDblIcy);                                              // a player whose Landscapes are all frozen is skipped
    h.mutablePlayerForTests(0).hand = {dblCard(399, 0)};
    for (int l = 0; l < 4; ++l) h.mutablePlayerForTests(1).lanes[l].frozen = true;
    CHECK(h.playCard(0, 0).ok);
    picks = 0;
    while (dblPicking(h) && picks < 10) {
        CHECK(h.pick(0).ok);
        ++picks;
    }
    CHECK(picks == 3 && h.player(0).hand.size() == 1);
}

void testDblSlushieSalvo() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(400, 0)};
    g.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(g.playCard(0, 0, dblLandscape(1, 2)).ok);                         // freeze target Landscape (any player's)
    CHECK(g.player(1).lanes[2].frozen);
    CHECK(dblPicking(g) && g.pendingChoice()->optional && dblOptions(g) == 2);   // "you may move any number of frozen tokens": the new one and Duda's
    CHECK(dblPick(g, "Beto, faixa 3"));
    CHECK(dblPicking(g) && dblOptions(g) == 14);                            // "new Landscapes": the ones without a token
    CHECK(dblPick(g, "Ana, faixa 1"));
    CHECK(!g.player(1).lanes[2].frozen && g.player(0).lanes[0].frozen && g.player(3).lanes[3].frozen);
    CHECK(dblPicking(g) && dblOptions(g) == 1);                             // the token that was just moved cannot be moved again: only Duda's is left
    CHECK(dblPick(g, "Duda"));
    CHECK(dblPick(g, "Caio, faixa 2"));
    CHECK(!g.player(3).lanes[3].frozen && g.player(2).lanes[1].frozen && g.player(0).lanes[0].frozen);
    CHECK(!dblPicking(g));                                                  // no unmoved token left

    Game h = dblGame(kDblIcy);                                              // "any number": none
    h.mutablePlayerForTests(0).hand = {dblCard(400, 0)};
    CHECK(h.playCard(0, 0, dblLandscape(3, 0)).ok && dblPicking(h) && h.declineChoice().ok);
    CHECK(h.player(3).lanes[0].frozen && !dblPicking(h));

    Game k = dblGame(kDblIcy);                                              // the target may already be frozen: it just stays, and its token can still be moved
    k.mutablePlayerForTests(0).hand = {dblCard(400, 0)};
    k.mutablePlayerForTests(2).lanes[2].frozen = true;
    CHECK(k.playCard(0, 0, dblLandscape(2, 2)).ok && dblPicking(k) && dblOptions(k) == 1 && dblPick(k, "Caio") && dblPick(k, "Beto, faixa 1"));
    CHECK(!k.player(2).lanes[2].frozen && k.player(1).lanes[0].frozen);
}

// ================================================================ Buildings

void testDblBayouFountain() {
    Game g = dblGame(kDblSwamp);
    dblBuild(g, 0, 0, dblCard(415));
    dblPut(g, 0, 0, dblPlain(9900, "Mine", 2, 9));
    dblPut(g, 0, 1, dblPlain(9901, "Next", 2, 9));
    CHECK(!g.activate(0, true).ok);                                         // needs a card to discard
    g.mutablePlayerForTests(0).hand = {dblPlain(9902, "A", 1, 1), dblPlain(9903, "B", 1, 1)};
    CHECK(g.activate(0, true).ok && g.pendingDiscard().has_value() && g.chooseDiscard(0).ok);
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveAttack(0, 1) == 2);    // this Lane's Creature only
    CHECK(g.activate(0, true).ok && g.chooseDiscard(0).ok && g.effectiveAttack(0, 0) == 4);   // no limit: any number of times
    CHECK(g.actionsLeft() == 2 && g.player(0).hand.empty());

    Game h = dblGame(kDblSwamp);                                            // without a Creature in the Lane there is nothing to buff: the cost is still paid
    dblBuild(h, 0, 2, dblCard(415));
    h.mutablePlayerForTests(0).hand = {dblPlain(9904, "A", 1, 1)};
    CHECK(h.activate(2, true).ok && h.chooseDiscard(0).ok && h.player(0).hand.empty());

    CHECK(g.endTurn().ok);                                                  // this turn only
    while (g.activePlayer() != 0) CHECK(g.endTurn().ok);
    CHECK(g.effectiveAttack(0, 0) == 2);
}

void testDblBogPalace() {
    Game g = dblGame(kDblSwamp);
    dblBuild(g, 0, 0, dblCard(416));
    dblPut(g, 0, 0, dblPlain(9910, "Mine", 2, 30));
    dblPut(g, 0, 1, dblPlain(9911, "Next", 2, 30));
    dblPut(g, 3, 3, dblPlain(9912, "Facing", 2, 30));
    CHECK(g.effectiveAttack(0, 0) == 5);                                    // +3 ATK for my Creature in this Lane
    CHECK(g.effectiveAttack(0, 1) == 2 && g.effectiveAttack(3, 3) == 2);    // nobody else
    g.mutablePlayerForTests(0).hand = {dblPlain(9913, "Hand", 1, 1)};
    CHECK(g.endTurn().ok);
    CHECK(g.activePlayer() == 1 && !g.pendingChoice());                     // "each of YOUR turns": not at Beto's start
    while (g.activePlayer() != 0) CHECK(g.endTurn().ok);
    CHECK(g.pendingDiscard() && g.pendingDiscard()->player == 0 && g.pendingDiscard()->count == 1);   // at the start of my turn: discard a card
    const std::size_t hand = g.player(0).hand.size();
    CHECK(g.chooseDiscard(0).ok && g.player(0).hand.size() == hand - 1);

    Game h = dblGame(kDblSwamp);                                            // an empty hand: nothing to discard
    dblBuild(h, 1, 1, dblCard(416));
    dblPut(h, 1, 1, dblPlain(9914, "Beto", 1, 9));
    CHECK(h.effectiveAttack(1, 1) == 4 && h.effectiveAttack(3, 1) == 0);
}

void testDblSandCastle() {
    Game g = dblGame(kDblSandy);
    dblBuild(g, 0, 1, dblCard(417));
    dblPut(g, 0, 1, dblPlain(9920, "Hurt", 1, 9, LandscapeType::SandyLands), 3);
    CHECK(g.activate(1, true).ok);
    CHECK(!g.player(0).lanes[1].building.has_value() && dblCountInDiscard(g, 0, 417) == 1);   // Destroy SELF
    CHECK(!g.player(0).lanes[1].creature.has_value() && g.player(0).hand.size() == 1);        // into the hand...
    CHECK(dblPicking(g) && dblOptions(g) == 4 && dblPick(g, "Faixa 4"));                      // ...then played for free
    CHECK(g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->id == 9920 && g.player(0).lanes[3].damage == 0);
    CHECK(g.player(0).hand.empty() && g.actionsLeft() == 2);

    Game h = dblGame(kDblSandy);                                            // no Creature of mine in the Lane: the cost is paid, nothing else happens
    dblBuild(h, 0, 0, dblCard(417));
    dblPut(h, 3, 3, dblPlain(9921, "Theirs", 1, 9));
    CHECK(h.activate(0, true).ok && !h.player(0).lanes[0].building.has_value() && h.player(3).lanes[3].creature.has_value() && !dblPicking(h));

    Game k = dblGame(kDblSandy);                                            // it needs the Landscapes of its cost
    dblBuild(k, 0, 0, dblCard(417));
    dblPut(k, 0, 0, dblPlain(9922, "TwoCost", 1, 9, LandscapeType::SandyLands, 2));
    k.mutablePlayerForTests(0).landscapes = {LandscapeType::SandyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
    CHECK(k.activate(0, true).ok && !dblPicking(k) && k.player(0).hand.size() == 1 && !k.player(0).lanes[0].creature.has_value());
}

void testDblCrabSkullIsland() {
    auto stage = [](Game& g, const std::vector<Card>& cards) {   // cards[0] ends on top
        auto& deck = g.mutablePlayerForTests(0).deck;
        for (int i = static_cast<int>(cards.size()) - 1; i >= 0; --i) deck.push_back(dblOwned(cards[i], 0));
    };
    Game g = dblGame(kDblSandy);
    dblBuild(g, 0, 0, dblCard(418));
    stage(g, {spell(9930, "A", LandscapeType::Rainbow, 0), building(9931, "B", LandscapeType::SandyLands, 0), dblPlain(9932, "Creature", 2, 7, LandscapeType::SandyLands),
              dblPlain(9933, "Below", 1, 1)});
    const std::size_t deckBefore = g.player(0).deck.size();
    CHECK(g.activate(0, true).ok);
    CHECK(g.player(0).lanes[0].creature && g.player(0).lanes[0].creature->id == 9932);    // the first Creature revealed, played in THIS Lane
    CHECK(g.actionsLeft() == 1 && g.player(0).lanes[0].buildingFlooped);                  // FLOOP and pay 1 action
    CHECK(g.player(0).deck.size() == deckBefore - 1);                                     // the Creature left the deck, the other revealed cards went back in
    int back = 0;
    for (const Card& c : g.player(0).deck) back += (c.id == 9930 || c.id == 9931);
    CHECK(back == 2 && g.player(0).hand.empty());                                         // shuffled into the deck, not discarded

    Game h = dblGame(kDblSandy);                                            // "if you do not control a Creature in this Lane": a Creature there stops it (the cost is paid)
    dblBuild(h, 0, 0, dblCard(418));
    dblPut(h, 0, 0, dblPlain(9934, "Here", 1, 9));
    stage(h, {dblPlain(9935, "Top", 2, 7, LandscapeType::SandyLands)});
    const std::size_t hDeck = h.player(0).deck.size();
    CHECK(h.activate(0, true).ok && h.player(0).deck.size() == hDeck && h.player(0).lanes[0].creature->id == 9934 && h.actionsLeft() == 1);

    Game k = dblGame(kDblSandy);                                            // no Creature in the deck: the revealed cards are shuffled back
    dblBuild(k, 0, 0, dblCard(418));
    auto& deck = k.mutablePlayerForTests(0).deck;
    deck.clear();
    deck.push_back(dblOwned(spell(9936, "A", LandscapeType::Rainbow, 0), 0));
    deck.push_back(dblOwned(spell(9937, "B", LandscapeType::Rainbow, 0), 0));
    CHECK(k.activate(0, true).ok && k.player(0).deck.size() == 2 && !k.player(0).lanes[0].creature.has_value());

    Game m = dblGame(kDblSandy);                                            // a Creature that cannot be played (the Landscape is frozen) stays on top of the deck
    dblBuild(m, 0, 0, dblCard(418));
    m.mutablePlayerForTests(0).lanes[0].frozen = true;
    stage(m, {spell(9938, "A", LandscapeType::Rainbow, 0), dblPlain(9939, "Creature", 2, 7, LandscapeType::SandyLands)});
    CHECK(m.activate(0, true).ok && !m.player(0).lanes[0].creature.has_value());
    CHECK(m.player(0).deck.back().id == 9939 && m.player(0).hand.empty());
}

void testDblIceBase() {
    Game g = dblGame(kDblIcy);
    g.mutablePlayerForTests(0).hand = {dblCard(423, 0), dblOwned(dblPlain(9940, "Newcomer", 1, 9, LandscapeType::IcyLands), 0), dblOwned(dblPlain(9941, "Other", 1, 9, LandscapeType::IcyLands), 0)};
    dblPut(g, 3, 3, dblPlain(9942, "Foe", 1, 9));
    ScriptAccess(g).actionsLeft() = 9;
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).lanes[0].frozen && g.player(3).lanes[3].frozen);      // both Landscapes in this Lane
    CHECK(!g.player(0).lanes[1].frozen && !g.player(3).lanes[2].frozen);
    CHECK(g.canPlay(0, 0).ok && g.playCard(0, 0).ok);                       // "You may play Creatures in this Lane, even while a Landscape is frozen"
    CHECK(g.player(0).lanes[0].creature && g.player(0).lanes[0].creature->id == 9940);
    g.mutablePlayerForTests(0).lanes[2].frozen = true;                      // another frozen Landscape: the usual rule
    CHECK(!g.canPlay(0, 2).ok);

    Game m = dblGame(kDblIcy);                                              // a Creature already standing there can be replaced: the whole Lane is open
    m.mutablePlayerForTests(0).hand = {dblCard(423, 0), dblOwned(dblPlain(9944, "Newcomer", 1, 9, LandscapeType::IcyLands), 0)};
    dblPut(m, 0, 0, dblPlain(9945, "Old", 1, 9, LandscapeType::IcyLands));
    ScriptAccess(m).actionsLeft() = 9;
    CHECK(m.playCard(0, 0).ok && m.player(0).lanes[0].frozen);
    CHECK(m.playCard(0, 0).ok && m.player(0).lanes[0].creature && m.player(0).lanes[0].creature->id == 9944 && dblCountInDiscard(m, 0, 9945) == 1);
    m.mutablePlayerForTests(0).lanes[0].exhausted = true;                   // the usual rule still holds: only a ready Creature is replaced
    m.mutablePlayerForTests(0).hand = {dblOwned(dblPlain(9946, "Another", 1, 9, LandscapeType::IcyLands), 0)};
    CHECK(!m.playCard(0, 0).ok);

    Game h = dblGame(kDblIcy);                                              // only for the Ice Base's controller, only in its Lane
    dblBuild(h, 0, 0, dblCard(423));
    h.mutablePlayerForTests(0).lanes[0].frozen = true;
    h.mutablePlayerForTests(3).lanes[3].frozen = true;
    const Card creatureCard = dblPlain(9943, "Newcomer", 1, 9, LandscapeType::IcyLands);
    CHECK(ScriptAccess::canPlayOnFrozen(h, 0, creatureCard, 0));
    CHECK(!ScriptAccess::canPlayOnFrozen(h, 3, creatureCard, 3));           // the opposing player is not "you"
    CHECK(!ScriptAccess::canPlayOnFrozen(h, 0, creatureCard, 1));
    CHECK(!ScriptAccess::canPlayOnFrozen(h, 2, creatureCard, 0));           // not my teammate either
    h.mutablePlayerForTests(0).lanes[0].building.reset();                   // without the Building: the Landscape blocks again
    CHECK(!ScriptAccess::canPlayOnFrozen(h, 0, creatureCard, 0));
}

void testDblSnowBank() {
    Game g = dblGame(kDblIcy);
    dblBuild(g, 0, 0, dblCard(424));
    CHECK(!g.activate(0, true, dblPlayer(1)).ok);                           // no frozen token in this Lane
    g.mutablePlayerForTests(0).lanes[2].frozen = true;                      // a token in another Lane does not count
    CHECK(!g.canActivate(0, true).ok);
    g.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(!g.activate(0, true, dblPlayer(2)).ok);                           // "target opponent"
    CHECK(g.activate(0, true, dblPlayer(1)).ok);
    CHECK(!g.player(3).lanes[3].frozen && g.player(0).lanes[2].frozen);     // the token of this Lane was removed
    CHECK(g.player(1).hp == kDoublesHp - 3 && g.player(3).hp == kDoublesHp - 3);
    CHECK(g.player(0).lanes[0].buildingFlooped && g.actionsLeft() == 2);   // FLOOP only
    CHECK(!g.canActivate(0, true).ok);                                      // Flooped

    Game h = dblGame(kDblIcy);                                              // both Landscapes of the Lane frozen: the token to remove is chosen
    dblBuild(h, 0, 0, dblCard(424));
    h.mutablePlayerForTests(0).lanes[0].frozen = true;
    h.mutablePlayerForTests(3).lanes[3].frozen = true;
    CHECK(h.activate(0, true, dblPlayer(3)).ok && dblPicking(h) && dblOptions(h) == 2 && dblPick(h, "Ana"));
    CHECK(!h.player(0).lanes[0].frozen && h.player(3).lanes[3].frozen && h.player(1).hp == kDoublesHp - 3);
}

// ================================================================ the two official decks, played by bots

std::string dblReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int dblOwnedCards(const Game& g, int owner) {
    int n = 0;
    auto count = [&](const Card& c) { n += c.owner == owner; };
    for (int s = 0; s < g.playerCount(); ++s) {
        const Player& p = g.player(s);
        for (const Card& c : p.deck) count(c);
        for (const Card& c : p.hand) count(c);
        for (const Card& c : p.discard) count(c);
        for (const Card& c : p.timeout) count(c);
        if (p.teamwork) count(*p.teamwork);
        for (const Lane& l : p.lanes) {
            if (l.creature) count(*l.creature);
            if (l.building) count(*l.building);
            for (const Card& c : l.under) count(c);
            for (const Card& c : l.extraBuildings) count(c);
        }
    }
    return n;
}

// Grand Prix and Moniker on both teams (seats 0+2 and 1+3), played by the bot: every step the bot takes is legal, nothing gets stuck, every player keeps
// owning exactly 40 cards, the team HP stays shared and no Creature keeps damage equal to its DEF.
void testDblDeckMatches() {
    const std::string cardsText = dblReadFile("build/data/cards_cache.json"), decksText = dblReadFile("build/data/decks.json"), ptText = dblReadFile("build/data/pt_br.json");
    if (cardsText.empty() || decksText.empty()) return;
    auto cards = parseCardArray(nlohmann::json::parse(cardsText)).cards;
    attachAbilities(cards);
    if (!ptText.empty()) applyTranslations(cards, nlohmann::json::parse(ptText));
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(decksText, errors);
    std::map<std::string, BuiltDeck> built;
    for (const char* id : {"grand_prix", "moniker"}) {
        const DeckDef* def = nullptr;
        for (const DeckDef& d : defs) if (d.id == id) def = &d;
        CHECK(def != nullptr);
        if (!def) return;
        BuiltDeck b = buildDeck(*def, cards);
        CHECK(b.error.empty() && b.cards.size() == 40 && b.unsupportedCopies == 0 && b.hero.has_value());   // every card of both decks is executed
        built[id] = std::move(b);
    }
    std::set<int> played;
    int finished = 0;
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        const char* layout[4] = {"grand_prix", "moniker", "moniker", "grand_prix"};
        std::vector<PlayerSetup> setups;
        for (int i = 0; i < 4; ++i) {
            const BuiltDeck& b = built[layout[i]];
            setups.push_back(PlayerSetup{"Jogador " + std::to_string(i), b.cards, b.landscapes, b.hero});
        }
        GameOptions o;
        o.seed = seed;
        o.format = MatchFormat::Doubles;
        Game g(setups, o);
        for (int i = 0; i < 4; ++i) g.mulligan(i);
        g.start();
        bool bad = false;
        auto exec = [&g](const Command& c) { return applyCommand(g, c); };
        int steps = 0;
        while (!g.winner() && !g.isDraw() && g.turnNumber() < 120 && steps++ < 40000 && !bad) {
            const PendingChoice* pc = g.pendingChoice();
            const int who = pc ? pc->player : g.activePlayer();
            if (!botStepCommand(g, who, exec)) { CHECK(false); bad = true; break; }
            for (const GameEvent& e : g.takeEvents()) if (e.type == GameEvent::Type::Played && e.cardId >= 0) played.insert(e.cardId);
            for (int s = 0; s < 4; ++s) {
                const Player& p = g.player(s);
                if (dblOwnedCards(g, s) != 40) { CHECK(dblOwnedCards(g, s) == 40); bad = true; }
                if (p.hp != g.player((s + 2) % 4).hp || p.hp < 0 || p.hp > 40) { CHECK(p.hp == g.player((s + 2) % 4).hp && p.hp >= 0 && p.hp <= 40); bad = true; }
                for (int l = 0; l < config::kLaneCount; ++l) {
                    const Lane& lane = p.lanes[static_cast<std::size_t>(l)];
                    if (lane.creature && !g.winner() && !g.isDraw() && lane.damage >= g.effectiveDefense(s, l)) { CHECK(false); bad = true; }
                    if (!lane.creature && (lane.damage != 0 || lane.exhausted || lane.tempAtk != 0)) { CHECK(false); bad = true; }
                }
            }
            if (g.actionsLeft() < 0) { CHECK(false); bad = true; }
        }
        finished += (g.winner() || g.isDraw()) ? 1 : 0;
        CHECK(!bad);
    }
    CHECK(finished >= 6);
    int mine = 0;
    for (const DblRow& r : kDblRows) mine += played.count(r.id) ? 1 : 0;
    std::cout << "DoublesB bot matches: " << finished << "/12 finished, " << mine << " of " << (sizeof(kDblRows) / sizeof(kDblRows[0])) << " cards of the group were played\n";
}

// @@TESTS@@

void testScriptsDoublesB() {
    testDblGrandPrix();
    testDblMoniker();
    testDblFumiGator();
    testDblInvestiGator();
    testDblSubjuGator();
    testDblGranaryWeevil();
    testDblTailGator();
    testDblIrriGator();
    testDblNaviGator();
    testDblInstiGator();
    testDblSailingSandCrab();
    testDblLifeguardLobster();
    testDblShiftySandCrab();
    testDblSlashySandCrab();
    testDblRepellingRockCrab();
    testDblRoutingRockCrab();
    testDblTheCooper();
    testDblBrigadierBananaSplit();
    testDblChocolateTaCody();
    testDblFourStarFudge();
    testDblFrozenBanaNancy();
    testDblIceCreamCaptain();
    testDblIceCreamSammy();
    testDblMintChocouflage();
    testDblMochaLauncher();
    testDblPatriotPopsicle();
    testDblSmoothEli();
    testDblSoftieRecruit();
    testDblUltraDog();
    testDblStaffOfFrailty();
    testDblBailOut();
    testDblScorchingServe();
    testDblBeachBlast();
    testDblDuet();
    testDblTwinsies();
    testDblMatchyMatchy();
    testDblJinx();
    testDblBombPop();
    testDblFrozenLemonAid();
    testDblIceSing();
    testDblSlushieSalvo();
    testDblBayouFountain();
    testDblBogPalace();
    testDblSandCastle();
    testDblCrabSkullIsland();
    testDblIceBase();
    testDblSnowBank();
    testDblDeckMatches();
    // @@CALLS@@
}
