// Tests of the card scripts of the group BmoLady. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Decks: BMO (Useless Swamp) and Lady Rainicorn (SandyLands). Seat 0 plays first: its first turn cannot fight or Floop, so the tests of Floop
// abilities use seat 1 (blSecondSeat: seat 0 ends its turn and it is seat 1's turn 2).

struct BlCardInfo {
    int id;
    const char* name;
    CardType type;
    LandscapeType landscape;
    int cost, atk, def;
};

const BlCardInfo kBlCards[] = {
    {71, "Beach Mummy", CardType::Creature, LandscapeType::SandyLands, 1, 1, 6},
    {73, "Chest Burster", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 10},
    {75, "Dr. Death", CardType::Creature, LandscapeType::UselessSwamp, 2, 1, 7},
    {76, "Extraordinary Spider", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 7},
    {78, "Gray Eyebat", CardType::Creature, LandscapeType::UselessSwamp, 1, 2, 7},
    {80, "Green Mermaid", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 9},
    {81, "Green Merman", CardType::Creature, LandscapeType::UselessSwamp, 2, 0, 6},
    {82, "Hot Eyebat", CardType::Creature, LandscapeType::UselessSwamp, 1, 4, 4},
    {83, "Immortal Maize Walker", CardType::Creature, LandscapeType::UselessSwamp, 2, 2, 8},
    {84, "Lost Golem", CardType::Creature, LandscapeType::SandyLands, 3, 5, 6},
    {85, "Mace Stump", CardType::Creature, LandscapeType::UselessSwamp, 1, 3, 3},
    {87, "Ms. Mummy", CardType::Creature, LandscapeType::Rainbow, 0, 1, 4},
    {88, "Peach Djinni", CardType::Creature, LandscapeType::Rainbow, 0, 0, 6},
    {89, "Red Eyeling", CardType::Creature, LandscapeType::UselessSwamp, 1, 2, 6},
    {91, "Sand Eyebat", CardType::Creature, LandscapeType::SandyLands, 2, 1, 10},
    {93, "Sandhorn Devil", CardType::Creature, LandscapeType::SandyLands, 1, 3, 6},
    {94, "Sandsnake", CardType::Creature, LandscapeType::SandyLands, 1, 0, 9},
    {95, "SandWitch", CardType::Creature, LandscapeType::SandyLands, 1, 0, 12},
    {96, "Shark", CardType::Creature, LandscapeType::SandyLands, 2, 2, 10},
    {97, "Teeth Leaf", CardType::Creature, LandscapeType::UselessSwamp, 2, 3, 10},
    {98, "The Mariachi", CardType::Creature, LandscapeType::SandyLands, 2, 2, 9},
    {99, "Tree of Undeath", CardType::Creature, LandscapeType::UselessSwamp, 2, 2, 6},
    {100, "Wall of Sand", CardType::Creature, LandscapeType::SandyLands, 2, 1, 12},
    {101, "Wandering Bald Man", CardType::Creature, LandscapeType::Rainbow, 0, 0, 10},
    {102, "Abraca Amadeus", CardType::Spell, LandscapeType::UselessSwamp, 2, 0, 0},
    {103, "Bone Wand", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {104, "Magic Ring Ding", CardType::Spell, LandscapeType::UselessSwamp, 2, 0, 0},
    {105, "Ogre Gas", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {106, "Snake Eye Ring", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {108, "Unempty Coffin", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {109, "ZaZo's Magic Seeds", CardType::Spell, LandscapeType::Rainbow, 0, 0, 0},
    {110, "Palace of Bone", CardType::Building, LandscapeType::UselessSwamp, 1, 0, 0},
    {111, "Sand Sphinx", CardType::Building, LandscapeType::SandyLands, 2, 0, 0},
    {112, "Spirit Tower", CardType::Building, LandscapeType::UselessSwamp, 2, 0, 0},
};

constexpr std::array<LandscapeType, 4> kBlSwamp{LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp};
constexpr std::array<LandscapeType, 4> kBlSandy{LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands};
constexpr std::array<LandscapeType, 4> kBlCornSwamp{LandscapeType::Cornfield, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp};

Card blCard(int id) {
    for (const BlCardInfo& i : kBlCards)
        if (i.id == id) return scripted(i.id, i.name, i.type, i.landscape, i.cost, i.atk, i.def);
    return creature(id, "?", LandscapeType::Rainbow, 0, 0, 1);
}

// A card with no script of its own (id 7000...): `cost` and the Landscape type it has.
Card blPlain(int owner, int cost = 0, LandscapeType ls = LandscapeType::Rainbow, int id = 7000) {
    Card c = creature(id, "Plain", ls, cost, 1, 3);
    c.owner = owner;
    return c;
}

void blPut(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].creature = std::move(c);
}
void blPutId(Game& g, int side, int lane, int id) { blPut(g, side, lane, blCard(id)); }
void blBuild(Game& g, int side, int lane, int id) {
    Card c = blCard(id);
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].building = std::move(c);
}
void blSetHand(Game& g, int side, std::vector<Card> cards) {
    for (Card& c : cards) c.owner = side;
    g.mutablePlayerForTests(side).hand = std::move(cards);
}
void blFillDiscard(Game& g, int side, int n) {
    for (int i = 0; i < n; ++i) g.mutablePlayerForTests(side).discard.push_back(blPlain(side));
}
void blAddToDiscard(Game& g, int side, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).discard.push_back(std::move(c));
}
Target blTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}
Target blPlayer(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}
// Seat 0 ends its (restricted) first turn: it is seat 1's turn 2, with an empty hand.
Game blSecondSeat(std::array<LandscapeType, 4> a, std::array<LandscapeType, 4> b, std::optional<Card> heroA = std::nullopt,
                  std::optional<Card> heroB = std::nullopt) {
    Game g = mixedGame(a, b, std::move(heroA), std::move(heroB));
    CHECK(g.endTurn().ok);
    g.mutablePlayerForTests(1).hand.clear();
    return g;
}
// The same, but the board is staged first (start-of-turn effects of seat 1 run when its turn begins).
Game blSecondSeatWith(std::array<LandscapeType, 4> a, std::array<LandscapeType, 4> b, const std::function<void(Game&)>& stage) {
    Game g = mixedGame(a, b);
    stage(g);
    CHECK(g.endTurn().ok);
    return g;
}
Game blThreeWay() {
    std::vector<PlayerSetup> seats(3, setup("Mesa", LandscapeType::UselessSwamp));
    GameOptions options;
    options.format = MatchFormat::ThreeWay;
    options.shuffleDecks = false;
    options.firstPlayer = 0;
    Game g(std::move(seats), options);
    g.start();
    for (int s = 0; s < 3; ++s) g.mutablePlayerForTests(s).hand.clear();
    return g;
}
// The active player is eliminated mid-turn: its "at end of turn" effects run then, not at the end of the next player's turn.
void testBlEndOfTurnOfEliminatedPlayer() {
    Game g = blThreeWay();
    int ran = 0;
    int ranOnTurnOf = -1;
    ScriptAccess access(g);
    access.atEndOfTurn([&](ScriptAccess&) { ++ran; ranOnTurnOf = g.activePlayer(); });
    CHECK(g.activePlayer() == 0 && g.forfeit(0).ok);
    CHECK(ran == 1 && ranOnTurnOf == 0);
    CHECK(g.activePlayer() == 1);
    CHECK(g.endTurn().ok);
    CHECK(ran == 1);                                             // and it does not run a second time
}
int blHandCount(const Game& g, int side, int id) {
    int n = 0;
    for (const Card& c : g.player(side).hand) n += c.id == id;
    return n;
}
int blCreatureCount(const Game& g, int side) {
    int n = 0;
    for (const Lane& l : g.player(side).lanes) n += l.creature.has_value();
    return n;
}

// ---------------------------------------------------------------- Heroes

void testBlHeroBmo() {
    Game g = mixedGame(kBlSwamp, kBlSandy, hero(69, "BMO"), hero(70, "Lady"));
    CHECK(!g.canUseHero().ok);                                   // nothing in hand, nothing to hit
    blSetHand(g, 0, {blPlain(0), blPlain(0)});
    CHECK(!g.canUseHero().ok);                                   // a card to discard, but no Creature in play
    blPut(g, 1, 0, blPlain(1));
    CHECK(g.canUseHero().ok);
    CHECK(g.heroSpecs().size() == 1 && g.heroSpecs()[0].kind == TargetKind::AnyCreature);
    CHECK(!g.useHero({}).ok);                                    // the target is required
    const std::uint64_t before = stateHash(g);
    CHECK(g.useHero({blTarget(1, 0)}).ok);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 0 && pc->options.size() == 2 && !pc->optional);   // which card to discard
    CHECK(g.player(1).lanes[0].damage == 0 && g.player(0).discard.empty() && stateHash(g) != before);   // the cost comes first
    CHECK(!g.canUseHero().ok && !g.endTurn().ok);                // nothing else happens meanwhile
    Game preview = g;                                            // online clients replay the same command
    CHECK(applyCommand(preview, Command::pick(1)).ok);
    CHECK(g.pick(1).ok);
    CHECK(stateHash(g) == stateHash(preview));
    CHECK(g.player(0).hand.size() == 1 && g.player(0).discard.size() == 1 && g.player(1).lanes[0].damage == 1);
    CHECK(!g.canUseHero().ok);                                   // once per turn

    // a single card in hand is discarded at once; the damage can destroy; "target Creature" includes your own
    Game h = mixedGame(kBlSwamp, kBlSandy, hero(69, "BMO"), hero(70, "Lady"));
    blSetHand(h, 0, {blPlain(0)});
    blPut(h, 1, 0, blPlain(1));
    h.mutablePlayerForTests(1).lanes[0].damage = 2;
    CHECK(h.useHero({blTarget(1, 0)}).ok && !h.pendingChoice());
    CHECK(!h.player(1).lanes[0].creature && h.player(1).discard.size() == 1 && h.player(0).hand.empty() && h.player(0).discard.size() == 1);
    Game own = mixedGame(kBlSwamp, kBlSandy, hero(69, "BMO"));
    blSetHand(own, 0, {blPlain(0)});
    blPut(own, 0, 2, blPlain(0));
    CHECK(own.useHero({blTarget(0, 2)}).ok && own.player(0).lanes[2].damage == 1);

    // a Creature that cannot be targeted (Cave of Solitude) is not a target
    Game shield = mixedGame(kBlSwamp, kBlSandy, hero(69, "BMO"));
    blSetHand(shield, 0, {blPlain(0)});
    blPut(shield, 1, 0, blPlain(1));
    shield.mutablePlayerForTests(1).lanes[0].shielded = true;
    CHECK(!shield.canUseHero().ok);

    // the bot only spends a card to finish a Creature
    const CardScript* script = CardScripts::instance().find(69);
    CHECK(script && script->botHero);
    blSetHand(g, 1, {});
    Game bot = mixedGame(kBlSwamp, kBlSandy, hero(69, "BMO"));
    blSetHand(bot, 0, {blPlain(0), blPlain(0), blPlain(0)});
    blPut(bot, 1, 0, blPlain(1));
    CHECK(!script->botHero(bot, 0).has_value());                 // nothing is about to die
    bot.mutablePlayerForTests(1).lanes[0].damage = 2;
    const auto plan = script->botHero(bot, 0);
    CHECK(plan && plan->size() == 1 && plan->front().side == 1 && plan->front().lane == 0);
}

void testBlHeroLady() {
    Game g = mixedGame(kBlSandy, kBlSwamp, hero(70, "Lady"));
    CHECK(!g.canUseHero().ok && !g.useHero({}).ok);              // passive
    g.mutablePlayerForTests(0).hp = 20;
    for (int lane = 0; lane < 3; ++lane) blPut(g, 0, lane, blPlain(0));
    ScriptAccess access(g);
    access.returnToHand(0, 0);
    CHECK(g.player(0).hp == 20);                                 // one Creature is not enough
    access.returnToHand(0, 1);
    CHECK(g.player(0).hp == 22);                                 // the second one heals 2 HP
    access.returnToHand(0, 2);
    CHECK(g.player(0).hp == 22);                                 // once per turn: "if you return 2 or more"
    CHECK(g.player(0).hand.size() == 3);

    // only during your own turn
    CHECK(g.endTurn().ok);                                       // seat 1's turn
    g.mutablePlayerForTests(0).hp = 20;
    blPut(g, 0, 0, blPlain(0));
    blPut(g, 0, 1, blPlain(0));
    ScriptAccess theirTurn(g);
    theirTurn.returnToHand(0, 0);
    theirTurn.returnToHand(0, 1);
    CHECK(g.player(0).hp == 20);
    // the count starts again on the next turn of Lady
    CHECK(g.endTurn().ok);
    CHECK(g.activePlayer() == 0);
    blPut(g, 0, 0, blPlain(0));
    blPut(g, 0, 1, blPlain(0));
    ScriptAccess again(g);
    again.returnToHand(0, 0);
    again.returnToHand(0, 1);
    CHECK(g.player(0).hp == 22);

    // an opposing Creature goes to ITS owner's hand: it is not returned "to your hand"
    Game o = mixedGame(kBlSandy, kBlSwamp, hero(70, "Lady"));
    o.mutablePlayerForTests(0).hp = 20;
    blPut(o, 0, 0, blPlain(0));
    blPut(o, 1, 0, blPlain(1));
    ScriptAccess oa(o);
    oa.returnToHand(1, 0);
    oa.returnToHand(0, 0);
    CHECK(o.player(0).hp == 20 && o.player(1).hand.size() == 1);

    // from the discard pile counts too: Snake Eye Ring (a Creature from the pile) plus one from play
    Game d = mixedGame(kBlSandy, kBlSwamp, hero(70, "Lady"));
    d.mutablePlayerForTests(0).hp = 20;
    blAddToDiscard(d, 0, blCard(73));
    blSetHand(d, 0, {blCard(106)});
    blPut(d, 0, 0, blPlain(0));
    CHECK(d.playCard(0, 0).ok);
    CHECK(blHandCount(d, 0, 73) == 1 && d.player(0).hp == 20);
    ScriptAccess da(d);
    da.returnToHand(0, 0);
    CHECK(d.player(0).hp == 22);

    // a card that is not a Creature returned from the pile does not count (Red Eyeling returns any card with cost 0)
    Game n = blSecondSeat(kBlSwamp, kBlSandy, std::nullopt, hero(70, "Lady"));
    n.mutablePlayerForTests(1).hp = 20;
    blPutId(n, 1, 0, 89);
    blPutId(n, 1, 1, 89);
    blAddToDiscard(n, 1, blCard(105));
    blAddToDiscard(n, 1, blCard(106));
    CHECK(n.activate(0, false).ok);
    CHECK(n.pendingChoice() && n.pick(0).ok);
    CHECK(n.activate(1, false).ok);
    if (n.pendingChoice()) CHECK(n.pick(0).ok);
    CHECK(n.player(1).hand.size() == 2 && n.player(1).hp == 20);
}

// ---------------------------------------------------------------- Creatures

void testBlBeachMummy() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 1, 71);
    blPut(g, 1, 0, blPlain(1));          // adjacent, yours
    blPut(g, 0, 2, blPlain(0));          // adjacent, the opponent's
    blPut(g, 0, 1, blPlain(0, 0, LandscapeType::Rainbow, 7001));   // across from the Mummy: not adjacent
    blPut(g, 0, 3, blPlain(0, 0, LandscapeType::Rainbow, 7002));   // two Lanes away
    CHECK(g.canActivate(1, false).ok);
    CHECK(g.activate(1, false).ok);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 1 && pc->options.size() == 2 && !pc->optional);
    CHECK(g.player(1).lanes[1].exhausted && !g.canActivate(1, false).ok);   // FLOOP
    Game preview = g;
    CHECK(applyCommand(preview, Command::pick(1)).ok);
    CHECK(g.pick(1).ok);                                         // the opponent's Creature goes to ITS owner's hand
    CHECK(stateHash(g) == stateHash(preview));
    CHECK(!g.player(0).lanes[2].creature && g.player(0).hand.size() == 1 && g.player(0).hand[0].owner == 0);
    CHECK(g.player(1).lanes[0].creature && g.player(0).lanes[1].creature && g.player(0).lanes[3].creature && g.player(1).hand.empty());

    // you may also return one of your own Creatures
    Game own = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(own, 1, 1, 71);
    blPut(own, 1, 0, blPlain(1));
    blPut(own, 0, 2, blPlain(0));
    CHECK(own.activate(1, false).ok && own.pendingChoice() && own.pick(0).ok);
    CHECK(!own.player(1).lanes[0].creature && own.player(1).hand.size() == 1 && own.player(0).lanes[2].creature);

    // a single candidate needs no choice; no candidate: nothing happens (the ability is not a target)
    Game one = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(one, 1, 0, 71);
    blPut(one, 0, 1, blPlain(0));
    CHECK(one.activate(0, false).ok && !one.pendingChoice() && !one.player(0).lanes[1].creature && one.player(0).hand.size() == 1);
    Game none = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(none, 1, 1, 71);
    blPut(none, 0, 3, blPlain(0));
    CHECK(none.activate(1, false).ok && !none.pendingChoice() && none.player(0).lanes[3].creature && none.player(1).lanes[1].exhausted);
    // it is a Floop: not in the first turn
    Game first = mixedGame(kBlSandy, kBlSwamp);
    blPutId(first, 0, 1, 71);
    CHECK(!first.canActivate(1, false).ok);
}

void testBlChestBurster() {
    Game g = blSecondSeatWith(kBlSandy, kBlSwamp, [](Game& s) {
        blPutId(s, 1, 0, 73);
        blPutId(s, 1, 1, 73);
    });
    CHECK(g.player(0).hp == 19);                                 // 3 damage from each, the opponent has no cards in hand
    Game full = blSecondSeatWith(kBlSandy, kBlSwamp, [](Game& s) {
        blPutId(s, 1, 0, 73);
        blSetHand(s, 0, {blPlain(0)});
    });
    CHECK(full.player(0).hp == 25);                              // the opponent holds a card
    // only at the start of YOUR turn
    Game mine = mixedGame(kBlSandy, kBlSwamp);
    blPutId(mine, 0, 0, 73);
    CHECK(mine.endTurn().ok);                                    // seat 1's turn begins
    CHECK(mine.player(1).hp == 25 && mine.player(0).hp == 25);
    mine.mutablePlayerForTests(1).hand.clear();
    CHECK(mine.endTurn().ok);                                    // seat 0's turn 3
    CHECK(mine.player(1).hp == 22);
    // each opponent who has no cards: in a 3-player game, only the empty-handed one
    Game three = blThreeWay();
    blPutId(three, 0, 0, 73);
    CHECK(three.endTurn().ok && three.endTurn().ok);             // seat 2's turn
    three.mutablePlayerForTests(1).hand.clear();
    blSetHand(three, 2, {blPlain(2)});
    CHECK(three.endTurn().ok);                                   // seat 0's turn 4
    CHECK(three.player(1).hp == 22 && three.player(2).hp == 25 && three.player(0).hp == 25);
}

void testBlDrDeath() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 0, 75);
    blPut(g, 1, 2, blPlain(1));
    blPut(g, 0, 0, blPlain(0));
    CHECK(g.canActivate(0, false).ok && g.activateSpecs(0, false).empty());
    CHECK(g.activate(0, false).ok);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 1 && pc->options.size() == 2 && !pc->optional);   // which Creature you control is destroyed
    CHECK(g.player(1).lanes[0].exhausted && g.player(0).lanes[0].creature);   // FLOOP paid, nothing destroyed yet
    CHECK(g.pick(1).ok);                                         // the Plain one
    CHECK(!g.player(1).lanes[2].creature && g.player(1).discard.size() == 1);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).discard.size() == 1);
    CHECK(g.player(1).lanes[0].creature && g.player(1).lanes[0].creature->id == 75);

    // Dr. Death may destroy himself
    Game self = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(self, 1, 0, 75);
    blPut(self, 1, 2, blPlain(1));
    blPut(self, 0, 0, blPlain(0));
    CHECK(self.activate(0, false).ok && self.pendingChoice() && self.pick(0).ok);
    CHECK(!self.player(1).lanes[0].creature && self.player(1).lanes[2].creature && !self.player(0).lanes[0].creature);
    // alone: he is the only Creature you control, so the cost needs no choice
    Game alone = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(alone, 1, 0, 75);
    blPut(alone, 0, 0, blPlain(0));
    CHECK(alone.activate(0, false).ok && !alone.pendingChoice());
    CHECK(!alone.player(1).lanes[0].creature && !alone.player(0).lanes[0].creature && alone.player(1).discard.size() == 1);

    // the target must be an opposing Creature in THIS Lane (and one that can be targeted)
    Game other = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(other, 1, 0, 75);
    blPut(other, 0, 1, blPlain(0));
    CHECK(!other.canActivate(0, false).ok);
    Game shield = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(shield, 1, 0, 75);
    blPut(shield, 0, 0, blPlain(0));
    shield.mutablePlayerForTests(0).lanes[0].shielded = true;
    CHECK(!shield.canActivate(0, false).ok);
    Game first = mixedGame(kBlSwamp, kBlSandy);                  // FLOOP: not in the first turn
    blPutId(first, 0, 0, 75);
    blPut(first, 1, 0, blPlain(1));
    CHECK(!first.canActivate(0, false).ok);
}

void testBlExtraordinarySpider() {
    Game g = blSecondSeatWith(kBlSandy, kBlSwamp, [](Game& s) {
        blPutId(s, 1, 0, 76);
        blFillDiscard(s, 1, 12);
    });
    CHECK(g.player(0).hp == 23);                                 // 12 cards: 2 damage
    Game few = blSecondSeatWith(kBlSandy, kBlSwamp, [](Game& s) {
        blPutId(s, 1, 0, 76);
        blFillDiscard(s, 1, 4);
    });
    CHECK(few.player(0).hp == 25);
    Game exact = blSecondSeatWith(kBlSandy, kBlSwamp, [](Game& s) {
        blPutId(s, 1, 0, 76);
        blFillDiscard(s, 1, 5);
    });
    CHECK(exact.player(0).hp == 24);
    // only at the start of its owner's turn
    Game mine = mixedGame(kBlSandy, kBlSwamp);
    blPutId(mine, 0, 0, 76);
    blFillDiscard(mine, 0, 10);
    CHECK(mine.endTurn().ok);
    CHECK(mine.player(1).hp == 25 && mine.player(0).hp == 25);
    CHECK(mine.endTurn().ok);
    CHECK(mine.player(1).hp == 23);
    // "target opponent": with several opponents the player picks (and the bot takes the weakest)
    Game three = blThreeWay();
    blPutId(three, 0, 0, 76);
    blFillDiscard(three, 0, 10);
    three.mutablePlayerForTests(2).hp = 10;
    CHECK(three.endTurn().ok && three.endTurn().ok && three.endTurn().ok);
    const PendingChoice* pc = three.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 0 && pc->options.size() == 2 && !pc->optional);
    Game viaBot = three;
    CHECK(botResolveChoice(viaBot, 0) && viaBot.player(2).hp == 8 && viaBot.player(1).hp == 25);
    CHECK(three.pick(0).ok && three.player(1).hp == 23 && three.player(2).hp == 10);
}

void testBlGrayEyebat() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blPutId(g, 0, 0, 78);
    blAddToDiscard(g, 0, blCard(73));
    blAddToDiscard(g, 0, blCard(71));                            // SandyLands: not a Useless Swamp Creature
    blAddToDiscard(g, 0, blCard(105));                           // a Spell
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.activate(0, false).ok);
    CHECK(g.actionsLeft() == 1 && blHandCount(g, 0, 73) == 1 && g.player(0).hand.size() == 1 && g.player(0).discard.size() == 2);   // "Pay 1 action"
    CHECK(g.activate(0, false).ok);                              // nothing left to return: the Action is spent
    CHECK(g.actionsLeft() == 0 && g.player(0).hand.size() == 1 && g.player(0).discard.size() == 2);
    CHECK(!g.canActivate(0, false).ok);                          // no Actions left

    Game two = mixedGame(kBlSwamp, kBlSandy);
    blPutId(two, 0, 0, 78);
    blAddToDiscard(two, 0, blCard(73));
    blAddToDiscard(two, 0, blCard(75));
    CHECK(two.activate(0, false).ok);
    CHECK(two.player(0).hand.size() == 1 && (two.player(0).hand[0].id == 73 || two.player(0).hand[0].id == 75));   // a random one of the two
    CHECK(two.player(0).discard.size() == 1);
    CHECK(two.activate(0, false).ok && two.activate(0, false).ok == false);   // 2 Actions in the turn
    CHECK(two.player(0).hand.size() == 2 && two.player(0).discard.empty());   // it is not a Floop: usable again while Actions last

    // the choice is shared by every client: both draw the same random card
    Game a = mixedGame(kBlSwamp, kBlSandy), b = mixedGame(kBlSwamp, kBlSandy);
    for (Game* x : {&a, &b}) {
        blPutId(*x, 0, 0, 78);
        for (int id : {73, 75, 76, 80}) blAddToDiscard(*x, 0, blCard(id));
        CHECK(applyCommand(*x, Command::activate(0, false)).ok);
    }
    CHECK(stateHash(a) == stateHash(b));
}

void testBlGreenMermaid() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blPutId(g, 0, 0, 80);
    blPut(g, 0, 1, blPlain(0));
    blPut(g, 1, 0, blPlain(1));
    blPut(g, 1, 1, blPlain(1));
    g.mutablePlayerForTests(1).lanes[1].damage = 2;
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.activate(0, false).ok);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).discard.size() == 1 && g.player(0).discard[0].id == 80);   // destroyed as the cost
    CHECK(g.player(1).lanes[0].damage == 1);                     // 1 damage to each opposing Creature
    CHECK(!g.player(1).lanes[1].creature && g.player(1).discard.size() == 1);   // the one with 1 life left dies
    CHECK(g.player(0).lanes[1].damage == 0);                     // your own are safe
    // it has no Floop: usable in the first turn and as often as there are Mermaids
    Game two = mixedGame(kBlSwamp, kBlSandy);
    blPutId(two, 0, 0, 80);
    blPutId(two, 0, 1, 80);
    blPut(two, 1, 0, blPlain(1));
    CHECK(two.activate(0, false).ok && two.activate(1, false).ok && two.player(1).lanes[0].damage == 2);
}

void testBlGreenMerman() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 0, 81);
    blPut(g, 1, 1, blPlain(1));
    blPut(g, 0, 0, blCard(73));
    blPut(g, 0, 2, blPlain(0));
    g.mutablePlayerForTests(1).deck.push_back(creature(7100, "TopTwo", LandscapeType::Cornfield, 2, 1, 1));   // the top of the deck
    const std::size_t deckBefore = g.player(1).deck.size();
    CHECK(g.activate(0, false).ok);
    CHECK(g.player(1).deck.size() == deckBefore - 1 && g.player(1).discard.size() == 1 && g.player(1).discard[0].id == 7100);
    CHECK(g.player(0).lanes[0].damage == 2 && g.player(0).lanes[2].damage == 2);   // the discarded card's action cost
    CHECK(g.player(1).lanes[1].damage == 0);
    CHECK(g.player(1).lanes[0].exhausted && !g.canActivate(0, false).ok);

    Game zero = blSecondSeat(kBlSwamp, kBlSandy);               // cost 0: no damage (a Spell counts as well)
    blPutId(zero, 1, 0, 81);
    blPut(zero, 0, 0, blCard(73));
    Card spellOnTop = spell(7101, "TopSpell", LandscapeType::Rainbow, 3);
    zero.mutablePlayerForTests(1).deck.push_back(spellOnTop);
    CHECK(zero.activate(0, false).ok && zero.player(0).lanes[0].damage == 3);
    Game free = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(free, 1, 0, 81);
    blPut(free, 0, 0, blCard(73));
    free.mutablePlayerForTests(1).deck.push_back(creature(7102, "TopFree", LandscapeType::Rainbow, 0, 1, 1));
    CHECK(free.activate(0, false).ok && free.player(0).lanes[0].damage == 0 && free.player(1).discard.size() == 1);

    Game empty = blSecondSeat(kBlSwamp, kBlSandy);               // empty deck: nothing is discarded, no damage
    blPutId(empty, 1, 0, 81);
    blPut(empty, 0, 0, blCard(73));
    empty.mutablePlayerForTests(1).deck.clear();
    CHECK(empty.activate(0, false).ok && empty.player(0).lanes[0].damage == 0 && empty.player(1).discard.empty());
}

void testBlHotEyebat() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(82)});
    blFillDiscard(g, 0, 9);
    CHECK(!g.canPlay(0, 0).ok && !g.playCard(0, 0).ok && g.player(0).hand.size() == 1);
    blFillDiscard(g, 0, 1);
    CHECK(g.canPlay(0, 0).ok);
    CHECK(g.playCard(0, 0).ok && g.player(0).lanes[0].creature && g.player(0).lanes[0].creature->id == 82);
    // the pile of the opponent does not count
    Game o = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(o, 0, {blCard(82)});
    blFillDiscard(o, 1, 12);
    CHECK(!o.canPlay(0, 0).ok);
}

void testBlImmortalMaizeWalker() {
    Game g = mixedGame(kBlCornSwamp, kBlSandy);
    blPutId(g, 0, 0, 83);                                        // on the Cornfield
    blPutId(g, 0, 1, 83);                                        // on a Useless Swamp
    CHECK(g.effectiveAttack(0, 0) == 6 && g.effectiveAttack(0, 1) == 2);
    g.mutablePlayerForTests(0).lanes[0].tempAtk = 1;             // the whole value is tripled: (2 + 1) * 3
    g.mutablePlayerForTests(0).lanes[1].tempAtk = 1;
    CHECK(g.effectiveAttack(0, 0) == 9 && g.effectiveAttack(0, 1) == 3);
    g.mutablePlayerForTests(0).lanes[0].tempAtk = 0;
    g.mutablePlayerForTests(0).lanes[0].faceDown = true;         // a face-down Landscape has no type
    CHECK(g.effectiveAttack(0, 0) == 2);
    g.mutablePlayerForTests(0).lanes[0].faceDown = false;
    CHECK(g.effectiveAttack(0, 0) == 6 && g.effectiveDefense(0, 0) == 8);   // DEF is not touched
    // it matters in combat: seat 1's turn is not needed, seat 0 fights in its next turn
    blPut(g, 1, 0, blCard(73));
    CHECK(g.endTurn().ok && g.endTurn().ok);
    CHECK(g.player(1).lanes[0].damage == 6);
}

void testBlLostGolem() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    const Card zero = creature(7001, "Zero", LandscapeType::SandyLands, 0, 1, 1);
    blSetHand(g, 0, {zero, zero, blCard(84)});
    CHECK(g.effectiveCost(0, 2) == 3 && !g.canPlay(2, 2).ok);    // 3 Actions: more than a turn has
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveCost(0, 1) == 2);                           // 1 less for the Creature played
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.effectiveCost(0, 0) == 1);
    CHECK(g.canPlay(0, 2).ok && g.playCard(0, 2).ok && g.actionsLeft() == 1);
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 84);

    // a Spell is not a Creature, and a new turn starts again at the printed cost
    Game t = mixedGame(kBlSandy, kBlSwamp);
    blSetHand(t, 0, {blCard(103), zero, blCard(84)});
    CHECK(t.effectiveCost(0, 2) == 3);
    blPutId(t, 0, 3, 75);                                        // Bone Wand needs a Useless Swamp Creature
    CHECK(t.playCard(0, 0, blPlayer(1)).ok);
    CHECK(t.effectiveCost(0, 1) == 3);                           // the Spell did not count
    CHECK(t.playCard(0, 0).ok && t.effectiveCost(0, 0) == 2);
    CHECK(t.endTurn().ok && t.endTurn().ok);                     // seat 0 again
    int golem = -1;
    for (int i = 0; i < static_cast<int>(t.player(0).hand.size()); ++i) if (t.player(0).hand[static_cast<std::size_t>(i)].id == 84) golem = i;
    CHECK(golem >= 0 && t.effectiveCost(0, golem) == 3);
    // replacing counts as playing a Creature
    Game r = mixedGame(kBlSandy, kBlSwamp);
    blSetHand(r, 0, {zero, zero, blCard(84)});
    blPut(r, 0, 0, blPlain(0));
    CHECK(r.playCard(0, 0).ok && r.effectiveCost(0, 1) == 2);
}

void testBlMaceStump() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blPutId(g, 0, 0, 85);
    blFillDiscard(g, 0, 9);                                      // 9 + Mace Stump itself (destroyed as the cost) = 10
    blSetHand(g, 1, {blPlain(1), blPlain(1), blPlain(1), blPlain(1)});
    CHECK(g.activateSpecs(0, false).size() == 1 && g.activateSpecs(0, false)[0].kind == TargetKind::OpposingPlayer);
    CHECK(!g.activate(0, false).ok);                             // the opponent is the target
    CHECK(!g.activate(0, false, blPlayer(0)).ok);                // an OPPONENT
    CHECK(g.activate(0, false, blPlayer(1)).ok);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).discard.size() == 10);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Discard && pc->player == 1 && pc->count == 2);   // the opponent chooses what to discard
    CHECK(g.chooseDiscard(0).ok && g.chooseDiscard(0).ok && !g.pendingChoice());
    CHECK(g.player(1).hand.size() == 2 && g.player(1).discard.size() == 2);

    Game few = mixedGame(kBlSwamp, kBlSandy);
    blPutId(few, 0, 0, 85);
    blFillDiscard(few, 0, 3);                                    // 3 + itself = 4: nothing to discard
    blSetHand(few, 1, {blPlain(1)});
    CHECK(few.activate(0, false, blPlayer(1)).ok && !few.pendingChoice() && few.player(1).hand.size() == 1 && !few.player(0).lanes[0].creature);
    Game one = mixedGame(kBlSwamp, kBlSandy);
    blPutId(one, 0, 0, 85);
    blFillDiscard(one, 0, 4);                                    // 4 + itself = 5: one card
    blSetHand(one, 1, {blPlain(1), blPlain(1)});
    CHECK(one.activate(0, false, blPlayer(1)).ok && one.pendingChoice() && one.pendingChoice()->count == 1);
    // a hand with fewer cards than asked: it discards what it has
    Game small = mixedGame(kBlSwamp, kBlSandy);
    blPutId(small, 0, 0, 85);
    blFillDiscard(small, 0, 14);
    blSetHand(small, 1, {blPlain(1)});
    CHECK(small.activate(0, false, blPlayer(1)).ok && small.pendingChoice() && small.pendingChoice()->count == 1);
    CHECK(small.chooseDiscard(0).ok && small.player(1).hand.empty() && !small.pendingChoice());
}

void testBlMsMummy() {
    auto stage = [](bool secondSandy, bool anySandy) {
        return [secondSandy, anySandy](Game& s) {
            blPutId(s, 1, 0, 87);
            if (anySandy) blPutId(s, 1, 1, 71);
            if (secondSandy) blPutId(s, 1, 3, 71);
            blPut(s, 1, 2, blPlain(1, 0, LandscapeType::BluePlains));
        };
    };
    Game g = blSecondSeatWith(kBlSwamp, kBlSandy, stage(false, true));
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 1 && pc->optional && pc->options.size() == 1);   // "you may"
    CHECK(pc && pc->options[0].botScore > 0);
    Game declined = g;
    CHECK(declined.declineChoice().ok && !declined.pendingChoice());
    CHECK(declined.player(1).lanes[0].creature && declined.player(1).lanes[0].creature->id == 87 && declined.effectiveDefense(1, 1) == 6);
    Game preview = g;
    CHECK(applyCommand(preview, Command::pick(0)).ok);
    CHECK(g.pick(0).ok && !g.pendingChoice());
    CHECK(stateHash(g) == stateHash(preview));
    CHECK(!g.player(1).lanes[0].creature && blHandCount(g, 1, 87) == 1);   // back to its owner's hand
    CHECK(g.effectiveDefense(1, 1) == 7);                        // the only SandyLands Creature gains 1 DEF
    CHECK(g.effectiveDefense(1, 2) == 3);                        // not the BluePlains one
    CHECK(g.endTurn().ok && g.endTurn().ok && g.effectiveDefense(1, 1) == 7);   // it stays
    ScriptAccess access(g);
    access.destroyCreature(1, 1);
    CHECK(g.player(1).lanes[1].tags.empty());                    // and ends with the Creature

    // two SandyLands Creatures: you choose which one (a mandatory choice)
    Game two = blSecondSeatWith(kBlSwamp, kBlSandy, stage(true, true));
    CHECK(two.pick(0).ok);
    const PendingChoice* second = two.pendingChoice();
    CHECK(second && second->player == 1 && !second->optional && second->options.size() == 2);
    CHECK(two.pick(1).ok);
    CHECK(two.effectiveDefense(1, 1) == 6 && two.effectiveDefense(1, 3) == 7);
    Game viaBot = blSecondSeatWith(kBlSwamp, kBlSandy, stage(true, true));
    CHECK(botResolveChoice(viaBot, 1) && viaBot.pendingChoice() && botResolveChoice(viaBot, 1) && !viaBot.pendingChoice());
    CHECK(viaBot.effectiveDefense(1, 1) + viaBot.effectiveDefense(1, 3) == 13);

    // no SandyLands Creature: it may still return, and nothing gains DEF
    Game none = blSecondSeatWith(kBlSwamp, kBlSandy, stage(false, false));
    CHECK(none.pendingChoice() && none.pendingChoice()->options[0].botScore < 0);
    CHECK(none.pick(0).ok && !none.pendingChoice() && !none.player(1).lanes[0].creature && none.effectiveDefense(1, 2) == 3);
    // it is only asked at the start of ITS owner's turn
    Game mine = mixedGame(kBlSandy, kBlSwamp);
    blPutId(mine, 0, 0, 87);
    CHECK(mine.endTurn().ok && !mine.pendingChoice());
}

void testBlPeachDjinni() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPutId(g, 0, 0, 88);
    blSetHand(g, 0, {blPlain(0, 0, LandscapeType::SandyLands), blPlain(0, 0, LandscapeType::BluePlains), blPlain(0, 0, LandscapeType::SandyLands)});
    CHECK(g.effectiveAttack(0, 0) == 0);
    CHECK(g.playCard(0, 1).ok && g.effectiveAttack(0, 0) == 1);  // a SandyLands Creature entered under your control
    CHECK(g.playCard(0, 2).ok && g.effectiveAttack(0, 0) == 1);  // BluePlains: nothing
    CHECK(g.playCard(0, 3).ok && g.effectiveAttack(0, 0) == 2);
    CHECK(g.endTurn().ok);                                       // seat 1's turn: the bonus lasted only this turn
    CHECK(g.effectiveAttack(0, 0) == 0);
    blSetHand(g, 1, {blPlain(1, 0, LandscapeType::SandyLands)});
    CHECK(g.playCard(0, 0).ok && g.effectiveAttack(0, 0) == 0);  // under the opponent's control: nothing
}

void testBlRedEyeling() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 0, 89);
    blAddToDiscard(g, 1, blCard(105));                           // Ogre Gas, cost 0
    blAddToDiscard(g, 1, blCard(73));                            // cost 1
    blAddToDiscard(g, 1, blCard(88));                            // Peach Djinni, cost 0
    CHECK(g.activate(0, false).ok);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 1 && pc->options.size() == 2 && !pc->optional);   // the player chooses
    CHECK(pc && pc->options[0].cardId == 105 && pc->options[1].cardId == 88);
    CHECK(g.player(1).lanes[0].exhausted);
    CHECK(g.pick(1).ok);
    CHECK(blHandCount(g, 1, 88) == 1 && g.player(1).discard.size() == 2 && !g.canActivate(0, false).ok);
    // a single card with cost 0 is taken without asking; a Spell qualifies
    Game one = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(one, 1, 0, 89);
    blAddToDiscard(one, 1, blCard(105));
    blAddToDiscard(one, 1, blCard(75));
    CHECK(one.activate(0, false).ok && !one.pendingChoice() && blHandCount(one, 1, 105) == 1);
    // none: the Floop is spent for nothing
    Game none = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(none, 1, 0, 89);
    blAddToDiscard(none, 1, blCard(75));
    CHECK(none.activate(0, false).ok && none.player(1).hand.empty() && none.player(1).lanes[0].exhausted);
}

void testBlSandEyebat() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPutId(g, 0, 0, 91);
    blSetHand(g, 0, {blPlain(0), blPlain(0, 0, LandscapeType::BluePlains), blPlain(0)});
    CHECK(g.effectiveDefense(0, 0) == 10);
    CHECK(g.playCard(0, 1).ok && g.effectiveDefense(0, 0) == 11);   // any Creature, under your control
    CHECK(g.playCard(0, 1).ok && g.effectiveDefense(0, 0) == 12);
    CHECK(g.playCard(0, 1).ok && g.effectiveDefense(0, 0) == 13);
    CHECK(g.endTurn().ok && g.effectiveDefense(0, 0) == 13);     // it keeps the DEF
    blSetHand(g, 1, {blPlain(1)});
    CHECK(g.playCard(0, 0).ok && g.effectiveDefense(0, 0) == 13);   // the opponent's Creature does not count
    // "another Creature": Sand Eyebat entering does not count for itself
    Game self = mixedGame(kBlSandy, kBlSwamp);
    blSetHand(self, 0, {blCard(91)});
    CHECK(self.playCard(0, 0).ok && self.effectiveDefense(0, 0) == 10);
    // it leaves play: the DEF is gone
    ScriptAccess access(self);
    access.returnToHand(0, 0);
    CHECK(self.player(0).lanes[0].tags.empty());
}

void testBlSandhornDevil() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPut(g, 0, 1, blPlain(0));
    blPut(g, 1, 0, blPlain(1));
    blPut(g, 1, 2, blPlain(1));
    g.mutablePlayerForTests(1).lanes[2].damage = 2;
    blSetHand(g, 0, {blCard(93)});
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).lanes[1].damage == 1);                     // your own
    CHECK(g.player(1).lanes[0].damage == 1);
    CHECK(!g.player(1).lanes[2].creature);                       // 3 damage on 3 DEF
    CHECK(g.player(0).lanes[0].creature && g.player(0).lanes[0].damage == 1);   // "every Creature in play": the Devil too
    CHECK(g.player(0).hp == 25 && g.player(1).hp == 25);         // Creatures only
}

void testBlSandsnake() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPut(g, 1, 0, blCard(73));
    blPut(g, 1, 1, blCard(73));
    blSetHand(g, 0, {blCard(94), blCard(94), blCard(94)});
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(1).lanes[0].damage == 4 && g.player(1).lanes[1].damage == 0);   // only the opposing Creature in this Lane
    CHECK(g.player(0).lanes[0].damage == 0);
    CHECK(g.playCard(0, 2).ok && g.player(1).lanes[1].damage == 0);   // nothing across: no effect
    Game shield = mixedGame(kBlSandy, kBlSwamp);                  // Cave of Solitude: it cannot be targeted
    blPut(shield, 1, 0, blCard(73));
    shield.mutablePlayerForTests(1).lanes[0].shielded = true;
    blSetHand(shield, 0, {blCard(94)});
    CHECK(shield.playCard(0, 0).ok && shield.player(1).lanes[0].damage == 0);
    Game kill = mixedGame(kBlSandy, kBlSwamp);
    blPut(kill, 1, 3, blPlain(1));
    blSetHand(kill, 0, {blCard(94)});
    CHECK(kill.playCard(0, 3).ok && !kill.player(1).lanes[3].creature);
    // it triggers when it comes into play, not when it is already there
    Game later = mixedGame(kBlSandy, kBlSwamp);
    blPutId(later, 0, 0, 94);
    blPut(later, 1, 0, blCard(73));
    CHECK(later.endTurn().ok && later.endTurn().ok && later.player(1).lanes[0].damage <= 1);
}

void testBlSandWitch() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blSetHand(g, 0, {blCard(95), blPlain(0), blPlain(0, 0, LandscapeType::BluePlains)});
    CHECK(g.playCard(0, 0).ok && g.player(1).hp == 24);          // SandWitch herself
    CHECK(g.playCard(0, 1).ok && g.player(1).hp == 23);          // another Creature
    CHECK(g.playCard(0, 2).ok && g.player(1).hp == 22);          // of any type
    CHECK(g.player(0).hp == 25);
    CHECK(g.endTurn().ok);                                       // the opponent's Creatures do not count
    blSetHand(g, 1, {blPlain(1)});
    CHECK(g.playCard(0, 3).ok && g.player(1).hp == 22 && g.player(0).hp == 25);
    Game two = mixedGame(kBlSandy, kBlSwamp);                    // each SandWitch reacts
    blPutId(two, 0, 0, 95);
    blPutId(two, 0, 1, 95);
    blSetHand(two, 0, {blPlain(0)});
    CHECK(two.playCard(0, 2).ok && two.player(1).hp == 23);
}

void testBlShark() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPutId(g, 0, 0, 96);
    blSetHand(g, 0, {blPlain(0, 0, LandscapeType::SandyLands), blPlain(0, 0, LandscapeType::BluePlains), blPlain(0, 0, LandscapeType::SandyLands)});
    CHECK(g.playCard(0, 1).ok && g.effectiveAttack(0, 1) == 2);  // +1 ATK this turn
    CHECK(g.playCard(0, 2).ok && g.effectiveAttack(0, 2) == 1);  // BluePlains
    CHECK(g.playCard(0, 3).ok && g.effectiveAttack(0, 3) == 2);
    CHECK(g.effectiveAttack(0, 0) == 2);                         // Shark itself was already there
    CHECK(g.endTurn().ok && g.effectiveAttack(0, 1) == 1);       // this turn only
    // "(including Shark)": Shark entering gets it too
    Game self = mixedGame(kBlSandy, kBlSwamp);
    blSetHand(self, 0, {blCard(96)});
    CHECK(self.playCard(0, 0).ok && self.effectiveAttack(0, 0) == 3);
    // only during YOUR turn: the Creature that enters during the opponent's turn gets nothing
    Game turn = mixedGame(kBlSandy, kBlSwamp);
    blPutId(turn, 0, 0, 96);
    CHECK(turn.endTurn().ok);
    blSetHand(turn, 1, {blPlain(1, 0, LandscapeType::SandyLands)});
    CHECK(turn.playCard(0, 1).ok && turn.effectiveAttack(1, 1) == 1);
}

void testBlTeethLeaf() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(97)});
    blFillDiscard(g, 0, 9);
    CHECK(g.effectiveCost(0, 0) == 2);
    blFillDiscard(g, 0, 1);
    CHECK(g.effectiveCost(0, 0) == 0);                           // 2 fewer Actions
    CHECK(g.playCard(0, 0).ok && g.actionsLeft() == 2 && g.player(0).lanes[0].creature->id == 97);
    Game o = mixedGame(kBlSwamp, kBlSandy);                      // the opponent's pile does not count
    blSetHand(o, 0, {blCard(97)});
    blFillDiscard(o, 1, 12);
    CHECK(o.effectiveCost(0, 0) == 2);
}

void testBlMariachi() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 0, 98);
    blPut(g, 0, 0, blCard(73));
    blSetHand(g, 1, {blPlain(1), blPlain(1)});
    CHECK(g.playCard(0, 1).ok && g.playCard(0, 2).ok);           // two Creatures enter play this turn
    CHECK(g.activateSpecs(0, false).size() == 1 && g.activateSpecs(0, false)[0].kind == TargetKind::AnyCreature);
    CHECK(!g.activate(0, false).ok);                             // a target is required
    ScriptAccess access(g);
    access.putIntoPlay(0, blPlain(0, 0, LandscapeType::Rainbow, 7003), 3, {}, true);   // the opponent's Creatures count too
    CHECK(g.activate(0, false, blTarget(0, 0)).ok);
    CHECK(g.player(0).lanes[0].damage == 3);
    CHECK(g.player(1).lanes[0].exhausted);                       // FLOOP

    Game none = blSecondSeat(kBlSwamp, kBlSandy);                // none entered: 0 damage, the Floop is spent
    blPutId(none, 1, 0, 98);
    blPut(none, 0, 0, blCard(73));
    CHECK(none.activate(0, false, blTarget(0, 0)).ok && none.player(0).lanes[0].damage == 0 && none.player(1).lanes[0].exhausted);
    Game self = blSecondSeat(kBlSwamp, kBlSandy);                // the Mariachi itself, played this turn, counts; it can hit your own Creature
    blSetHand(self, 1, {blCard(98)});
    blPut(self, 1, 3, blCard(73));
    CHECK(self.playCard(0, 0).ok && self.activate(0, false, blTarget(1, 3)).ok && self.player(1).lanes[3].damage == 1);
    // "this turn": the next turn starts from zero
    Game next = blSecondSeat(kBlSwamp, kBlSandy);
    blSetHand(next, 1, {blPlain(1)});
    blPutId(next, 1, 0, 98);
    blPut(next, 0, 0, blCard(73));
    CHECK(next.playCard(0, 1).ok && next.endTurn().ok);
    CHECK(next.activePlayer() == 0 && next.player(0).lanes[0].damage <= 3);
    CHECK(next.endTurn().ok);                                    // seat 1 again, nothing entered
    const int damage = next.player(0).lanes[0].damage;
    CHECK(next.activate(0, false, blTarget(0, 0)).ok && next.player(0).lanes[0].damage == damage);
}

void testBlTreeOfUndeath() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 0, 99);
    blAddToDiscard(g, 1, blCard(73));
    blAddToDiscard(g, 1, blCard(71));
    blAddToDiscard(g, 1, blCard(105));                           // a Spell is not a Creature
    CHECK(g.activate(0, false).ok);
    CHECK(g.player(1).hand.size() == 1 && g.player(1).hand[0].type == CardType::Creature && g.player(1).discard.size() == 2);
    CHECK(g.player(1).lanes[0].exhausted && !g.canActivate(0, false).ok);
    int spells = 0;
    for (const Card& c : g.player(1).discard) spells += c.type == CardType::Spell;
    CHECK(spells == 1);
    Game none = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(none, 1, 0, 99);
    blAddToDiscard(none, 1, blCard(105));
    CHECK(none.activate(0, false).ok && none.player(1).hand.empty() && none.player(1).discard.size() == 1);
    // random, but the same on every client
    Game a = blSecondSeat(kBlSwamp, kBlSandy), b = blSecondSeat(kBlSwamp, kBlSandy);
    for (Game* x : {&a, &b}) {
        blPutId(*x, 1, 0, 99);
        for (int id : {73, 71, 75, 76, 80, 88}) blAddToDiscard(*x, 1, blCard(id));
        CHECK(applyCommand(*x, Command::activate(0, false)).ok);
    }
    CHECK(stateHash(a) == stateHash(b));
}

void testBlWallOfSand() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPutId(g, 0, 0, 100);
    blSetHand(g, 0, {blPlain(0, 0, LandscapeType::SandyLands), blPlain(0, 0, LandscapeType::BluePlains), blPlain(0, 0, LandscapeType::SandyLands)});
    CHECK(g.effectiveAttack(0, 0) == 1);
    CHECK(g.playCard(1, 1).ok && g.effectiveAttack(0, 0) == 1);  // BluePlains: nothing
    CHECK(g.playCard(0, 2).ok && g.effectiveAttack(0, 0) == 3);  // "one or more other SandyLands Creatures": +2
    CHECK(g.playCard(0, 3).ok && g.effectiveAttack(0, 0) == 3);  // not +2 for each
    CHECK(g.endTurn().ok && g.effectiveAttack(0, 0) == 1);       // this turn only
    // Wall of Sand itself does not count, and neither does a Creature of the opponent's turn
    Game self = mixedGame(kBlSandy, kBlSwamp);
    blSetHand(self, 0, {blCard(100)});
    CHECK(self.playCard(0, 0).ok && self.effectiveAttack(0, 0) == 1);
    Game turn = mixedGame(kBlSandy, kBlSwamp);
    blPutId(turn, 0, 0, 100);
    CHECK(turn.endTurn().ok);
    blSetHand(turn, 1, {blPlain(1, 0, LandscapeType::SandyLands)});
    CHECK(turn.playCard(0, 1).ok && turn.effectiveAttack(0, 0) == 1);
    // during your next turn it works again
    CHECK(turn.endTurn().ok && turn.activePlayer() == 0);
    blSetHand(turn, 0, {blPlain(0, 0, LandscapeType::SandyLands)});
    CHECK(turn.playCard(0, 2).ok && turn.effectiveAttack(0, 0) == 3);
}

void testBlWanderingBaldMan() {
    Game g = blSecondSeatWith(kBlSandy, kBlSwamp, [](Game& s) { blPutId(s, 1, 0, 101); });
    CHECK(g.player(1).discard.size() == 1);                      // one card milled at the start of seat 1's turn
    CHECK(g.player(1).deck.size() == 40 - 5 - 1 - 1);            // 5 opening cards, the draw of the turn, the milled card
    CHECK(g.player(0).discard.empty());
    CHECK(g.endTurn().ok && g.endTurn().ok);                     // seat 0's turn and seat 1's turn again
    CHECK(g.player(1).discard.size() == 2 && g.player(0).discard.empty());
    Game own = mixedGame(kBlSandy, kBlSwamp);                    // not at the start of the opponent's turn
    blPutId(own, 0, 0, 101);
    CHECK(own.endTurn().ok && own.player(0).discard.empty());
    CHECK(own.endTurn().ok && own.player(0).discard.size() == 1);
    Game empty = mixedGame(kBlSandy, kBlSwamp);                  // an empty deck: nothing happens
    blPutId(empty, 1, 0, 101);
    empty.mutablePlayerForTests(1).deck.clear();
    CHECK(empty.endTurn().ok && empty.player(1).discard.empty());
}

// ---------------------------------------------------------------- Spells

void testBlAbracaAmadeus() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(102)});
    blFillDiscard(g, 0, 9);                                      // 9 cards: the Spell itself is not in the pile yet
    blSetHand(g, 1, {blPlain(1), blPlain(1), blPlain(1)});
    CHECK(g.targetSpecs(0).size() == 1 && g.targetSpecs(0)[0].kind == TargetKind::OpposingPlayer);
    CHECK(!g.playCard(0, 0).ok && !g.playCard(0, 0, blPlayer(0)).ok);
    CHECK(g.playCard(0, 0, blPlayer(1)).ok);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Discard && pc->player == 1 && pc->count == 1);   // 9 / 5 = 1 card of THEIR choice
    CHECK(g.chooseDiscard(2).ok && g.player(1).hand.size() == 2 && g.player(0).discard.size() == 10);
    Game two = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(two, 0, {blCard(102)});
    blFillDiscard(two, 0, 10);
    blSetHand(two, 1, {blPlain(1), blPlain(1), blPlain(1)});
    CHECK(two.playCard(0, 0, blPlayer(1)).ok && two.pendingChoice() && two.pendingChoice()->count == 2);
    Game few = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(few, 0, {blCard(102)});
    blFillDiscard(few, 0, 4);
    blSetHand(few, 1, {blPlain(1)});
    CHECK(few.playCard(0, 0, blPlayer(1)).ok && !few.pendingChoice() && few.player(1).hand.size() == 1);
    Game empty = mixedGame(kBlSwamp, kBlSandy);                  // an empty hand discards nothing
    blSetHand(empty, 0, {blCard(102)});
    blFillDiscard(empty, 0, 10);
    CHECK(empty.playCard(0, 0, blPlayer(1)).ok && !empty.pendingChoice());
}

void testBlBoneWand() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(103)});
    blSetHand(g, 1, {blPlain(1), blPlain(1)});
    CHECK(!g.canPlay(0, 0, blPlayer(1)).ok);                     // no Useless Swamp Creature
    blPutId(g, 0, 1, 71);                                        // SandyLands: not enough
    CHECK(!g.canPlay(0, 0, blPlayer(1)).ok);
    blPutId(g, 0, 2, 73);
    CHECK(g.canPlay(0, 0, blPlayer(1)).ok);
    CHECK(!g.playCard(0, 0).ok);                                 // the opponent is the target
    CHECK(g.playCard(0, 0, blPlayer(1)).ok && g.actionsLeft() == 2);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Discard && pc->player == 1 && pc->count == 1);
    CHECK(g.chooseDiscard(0).ok && g.player(1).hand.size() == 1 && g.player(1).discard.size() == 1);
    // the opponent's Creatures do not count, and it is checked again when it is played
    Game o = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(o, 0, {blCard(103)});
    blPutId(o, 1, 0, 73);
    CHECK(!o.canPlay(0, 0, blPlayer(1)).ok);
    Game free = mixedGame(kBlSwamp, kBlSandy);                   // an empty hand: nothing to discard
    blSetHand(free, 0, {blCard(103)});
    blPutId(free, 0, 0, 75);
    CHECK(free.playCard(0, 0, blPlayer(1)).ok && !free.pendingChoice());
}

void testBlMagicRingDing() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(104)});
    blFillDiscard(g, 0, 10);
    blPut(g, 0, 0, blPlain(0));
    blPut(g, 0, 2, blPlain(0));
    blPut(g, 1, 0, blPlain(1));
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveAttack(0, 2) == 3);   // +1 for every 5 cards: +2
    CHECK(g.effectiveAttack(1, 0) == 1);                         // only yours
    CHECK(g.endTurn().ok && g.effectiveAttack(0, 0) == 1);       // this turn only
    Game few = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(few, 0, {blCard(104)});
    blFillDiscard(few, 0, 4);
    blPut(few, 0, 0, blPlain(0));
    CHECK(few.playCard(0, 0).ok && few.effectiveAttack(0, 0) == 1);
    Game exact = mixedGame(kBlSwamp, kBlSandy);                  // the Spell itself is not in the pile when it counts
    blSetHand(exact, 0, {blCard(104)});
    blFillDiscard(exact, 0, 4);
    blAddToDiscard(exact, 0, blPlain(0));
    blPut(exact, 0, 0, blPlain(0));
    CHECK(exact.playCard(0, 0).ok && exact.effectiveAttack(0, 0) == 2);
}

void testBlOgreGas() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(105)});
    auto& deck = g.mutablePlayerForTests(0).deck;
    deck.clear();
    for (int id : {71, 73, 75, 76, 78}) { Card c = blCard(id); c.owner = 0; deck.push_back(c); }   // 78 is the top, then 76, 75; 73, 71 below
    CHECK(g.playCard(0, 0).ok);
    const PendingChoice* pc = g.pendingChoice();
    CHECK(pc && pc->kind == PendingChoice::Kind::Pick && pc->player == 0 && !pc->optional && pc->options.size() == 3);
    CHECK(pc && pc->options[0].cardId == 78 && pc->options[1].cardId == 76 && pc->options[2].cardId == 75);   // the top 3, in order
    CHECK(!g.canUseHero().ok && !g.endTurn().ok);
    Game preview = g;
    CHECK(applyCommand(preview, Command::pick(1)).ok);
    CHECK(g.pick(1).ok);
    CHECK(stateHash(g) == stateHash(preview));
    CHECK(g.player(0).deck.size() == 3 && g.player(0).deck.front().id == 76);   // chosen: the bottom of the deck
    CHECK(g.player(0).deck.back().id == 73);                     // the next card is now the top
    int discarded78 = 0, discarded75 = 0;
    for (const Card& c : g.player(0).discard) { discarded78 += c.id == 78; discarded75 += c.id == 75; }
    CHECK(discarded78 == 1 && discarded75 == 1 && g.player(0).discard.size() == 3);   // the Spell itself and the other two

    Game two = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(two, 0, {blCard(105)});
    auto& d2 = two.mutablePlayerForTests(0).deck;
    d2.clear();
    for (int id : {71, 73}) { Card c = blCard(id); c.owner = 0; d2.push_back(c); }
    CHECK(two.playCard(0, 0).ok && two.pendingChoice() && two.pendingChoice()->options.size() == 2 && two.pick(0).ok);
    CHECK(two.player(0).deck.size() == 1 && two.player(0).deck.front().id == 73 && two.player(0).discard.size() == 2);
    Game one = mixedGame(kBlSwamp, kBlSandy);                    // a single card: it goes to the bottom (where it already was)
    blSetHand(one, 0, {blCard(105)});
    one.mutablePlayerForTests(0).deck.assign(1, blPlain(0));
    CHECK(one.playCard(0, 0).ok && !one.pendingChoice() && one.player(0).deck.size() == 1 && one.player(0).discard.size() == 1);
    Game empty = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(empty, 0, {blCard(105)});
    empty.mutablePlayerForTests(0).deck.clear();
    CHECK(empty.playCard(0, 0).ok && !empty.pendingChoice() && empty.player(0).discard.size() == 1);
    // the discarded cards are really discarded: a reaction to a discard sees them
    CardScript onDiscard;
    onDiscard.onDiscarded = [](ScriptAccess& a, int side, const Card&) { a.gameTags()["bl_descartada"] += 1; (void)side; };
    CardScripts::addForTests(9210, onDiscard);
    Game react = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(react, 0, {blCard(105)});
    auto& d3 = react.mutablePlayerForTests(0).deck;
    d3.clear();
    for (int id : {9210, 9210, 9210}) { Card c = scripted(id, "Reaction", CardType::Creature, LandscapeType::Rainbow, 0, 1, 1); c.owner = 0; d3.push_back(c); }
    CHECK(react.playCard(0, 0).ok && react.pendingChoice() && react.pick(0).ok);
    CHECK(react.gameTagsForTests("bl_descartada") == 2);
}

void testBlSnakeEyeRing() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(106)});
    blAddToDiscard(g, 0, blCard(73));
    blAddToDiscard(g, 0, blCard(71));                            // SandyLands
    blAddToDiscard(g, 0, blCard(102));                           // a Spell of the Useless Swamp
    CHECK(g.playCard(0, 0).ok);
    CHECK(blHandCount(g, 0, 73) == 1 && g.player(0).hand.size() == 1 && g.player(0).discard.size() == 3);   // the Swamp Creature is the only one that qualifies
    Game two = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(two, 0, {blCard(106)});
    blAddToDiscard(two, 0, blCard(73));
    blAddToDiscard(two, 0, blCard(75));
    CHECK(two.playCard(0, 0).ok && two.player(0).hand.size() == 1 && two.player(0).discard.size() == 2);   // one of the two (random)
    Game none = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(none, 0, {blCard(106)});
    blAddToDiscard(none, 0, blCard(71));
    CHECK(none.playCard(0, 0).ok && none.player(0).hand.empty());
}

void testBlUnemptyCoffin() {
    Game g = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(g, 0, {blCard(108), blCard(75), blCard(73), blCard(102)});
    CHECK(g.effectiveCost(0, 1) == 2 && g.effectiveCost(0, 2) == 1 && g.effectiveCost(0, 3) == 2);
    CHECK(g.playCard(0, 0).ok);                                  // Unempty Coffin (hand: Dr. Death, Chest Burster, Abraca Amadeus)
    CHECK(g.effectiveCost(0, 0) == 0 && g.effectiveCost(0, 1) == 0);   // the next Creature: 2 actions less
    CHECK(g.effectiveCost(0, 2) == 2);                           // a Spell is not a Creature
    CHECK(g.playCard(1, 1).ok && g.actionsLeft() == 2);          // Chest Burster: free
    CHECK(g.effectiveCost(0, 0) == 2);                           // only the NEXT Creature
    CHECK(g.playCard(0, 2).ok && g.actionsLeft() == 0);          // Dr. Death at full price

    Game two = mixedGame(kBlSwamp, kBlSandy);                    // two Coffins add up
    blSetHand(two, 0, {blCard(108), blCard(108), blCard(84)});
    CHECK(two.playCard(0, 0).ok && two.playCard(0, 0).ok);
    CHECK(two.effectiveCost(0, 0) == 0);                         // Lost Golem: 3 - 4
    // cast after a Creature was played: the discount is for the one after that
    Game late = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(late, 0, {blPlain(0, 1, LandscapeType::UselessSwamp), blCard(108), blCard(75), blCard(73)});
    CHECK(late.playCard(0, 0).ok && late.playCard(0, 0).ok);
    CHECK(late.effectiveCost(0, 0) == 0 && late.effectiveCost(0, 1) == 0);
    CHECK(late.playCard(0, 1).ok && late.effectiveCost(0, 0) == 1);   // Dr. Death was the next Creature; Chest Burster pays its price
    // it only lasts this turn
    Game turn = mixedGame(kBlSwamp, kBlSandy);
    blSetHand(turn, 0, {blCard(108), blCard(75)});
    CHECK(turn.playCard(0, 0).ok && turn.effectiveCost(0, 0) == 0);
    CHECK(turn.endTurn().ok && turn.endTurn().ok);
    int index = -1;
    for (int i = 0; i < static_cast<int>(turn.player(0).hand.size()); ++i) if (turn.player(0).hand[static_cast<std::size_t>(i)].id == 75) index = i;
    CHECK(index >= 0 && turn.effectiveCost(0, index) == 2);
    // it belongs to the player who cast it
    Game mine = blSecondSeat(kBlSwamp, kBlSandy);
    blSetHand(mine, 1, {blCard(108), blCard(75)});
    blSetHand(mine, 0, {blCard(75)});
    CHECK(mine.playCard(0, 0).ok && mine.effectiveCost(1, 0) == 0 && mine.effectiveCost(0, 0) == 2);
}

void testBlZazosMagicSeeds() {
    Game g = mixedGame(kBlSandy, kBlSwamp);
    blPutId(g, 0, 1, 71);                                        // the SandyLands target
    blSetHand(g, 0, {blPlain(0), blPlain(0), blPlain(0), blCard(109)});
    CHECK(g.playCard(0, 0).ok && g.playCard(0, 2).ok);           // Lanes 1 and 3 (indexes 0 and 2) are next to Lane 2 (index 1)
    CHECK(g.targetSpecs(1).size() == 1 && g.targetSpecs(1)[0].kind == TargetKind::AnyCreature && g.targetSpecs(1)[0].filter == LandscapeType::SandyLands);
    blSetHand(g, 0, {blCard(109)});
    CHECK(!g.canPlay(0, 0, blTarget(0, 0)).ok);                  // the Plain Creature is not a SandyLands one
    ScriptAccess access(g);
    access.putIntoPlay(1, blPlain(1, 0, LandscapeType::Rainbow, 7004), 0, {}, true);   // the opponent's Creature in an adjacent Lane counts too
    blPut(g, 0, 3, blPlain(0, 0, LandscapeType::SandyLands));
    CHECK(g.playCard(0, 0, blTarget(0, 1)).ok);
    CHECK(g.effectiveAttack(0, 1) == 1 + 2 * 3);                 // lanes 0 (ours), 2 (ours) and 0 (theirs): 3 Creatures; the one on lane 3 did not enter
    // Creatures that entered into a Lane that is not adjacent do not count
    Game far = mixedGame(kBlSandy, kBlSwamp);
    blPutId(far, 0, 0, 71);
    blSetHand(far, 0, {blPlain(0), blPlain(0), blCard(109)});
    CHECK(far.playCard(0, 2).ok && far.playCard(0, 3).ok);       // lanes 3 and 4: two Lanes away from lane 1
    blSetHand(far, 0, {blCard(109)});
    CHECK(far.playCard(0, 0, blTarget(0, 0)).ok && far.effectiveAttack(0, 0) == 1);
    // only this turn
    Game turn = mixedGame(kBlSandy, kBlSwamp);
    blPutId(turn, 0, 1, 71);
    blSetHand(turn, 0, {blPlain(0)});
    CHECK(turn.playCard(0, 0).ok && turn.endTurn().ok && turn.endTurn().ok);
    blSetHand(turn, 0, {blCard(109)});
    CHECK(turn.playCard(0, 0, blTarget(0, 1)).ok && turn.effectiveAttack(0, 1) == 1);
}

// ---------------------------------------------------------------- Buildings

void testBlPalaceOfBone() {
    CardScript watcher;   // counts the entering / leaving reactions every card in play gets to see
    watcher.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature) return;
        if (e.kind == ScriptEvent::Kind::CreatureEntered) a.gameTags()["bl_entrou"] += 1;
        if (e.kind == ScriptEvent::Kind::CreatureLeft) a.gameTags()["bl_saiu"] += 1;
        if (e.kind == ScriptEvent::Kind::CreatureDestroyed) a.gameTags()["bl_destruida"] += 1;
    };
    CardScripts::addForTests(9201, watcher);

    Game g = mixedGame(kBlSwamp, kBlSandy);
    blBuild(g, 0, 0, 110);
    blPut(g, 0, 0, blCard(73));
    blPut(g, 0, 1, blCard(73));
    blPut(g, 0, 3, scripted(9201, "Watcher", CardType::Creature, LandscapeType::Rainbow, 0, 1, 9));
    CHECK(g.endTurn().ok);                                       // seat 1's turn
    blSetHand(g, 1, {blCard(94), blCard(94)});
    CHECK(g.playCard(0, 0).ok);                                  // Sandsnake across from the Palace: no entering effect
    CHECK(g.player(0).lanes[0].damage == 0 && g.gameTagsForTests("bl_entrou") == 0);
    CHECK(g.playCard(0, 1).ok);                                  // across from nothing: it works
    CHECK(g.player(0).lanes[1].damage == 4 && g.gameTagsForTests("bl_entrou") == 1);
    ScriptAccess access(g);                                      // leaving play: no reaction for the muted Lane
    access.destroyCreature(1, 0);
    CHECK(g.gameTagsForTests("bl_saiu") == 0 && g.gameTagsForTests("bl_destruida") == 0 && g.player(1).discard.size() == 1);
    access.destroyCreature(1, 1);
    CHECK(g.gameTagsForTests("bl_saiu") == 1 && g.gameTagsForTests("bl_destruida") == 1);
    access.putIntoPlay(1, blPlain(1), 0, {}, true);
    access.returnToHand(1, 0);
    CHECK(g.gameTagsForTests("bl_entrou") == 1 && g.gameTagsForTests("bl_saiu") == 1);
    // the Palace gone: the Lane is not muted anymore
    access.destroyBuilding(0, 0);
    access.putIntoPlay(1, blPlain(1), 0, {}, true);
    CHECK(g.gameTagsForTests("bl_entrou") == 2);

    // the owner's own Creature in the Palace's Lane is not an opposing Creature
    Game own = mixedGame(kBlSandy, kBlSwamp);
    blBuild(own, 0, 0, 110);
    blPut(own, 1, 0, blCard(73));
    blSetHand(own, 0, {blCard(94)});
    CHECK(own.playCard(0, 0).ok && own.player(1).lanes[0].damage == 4);
    // and the Palace works on the Creatures of whoever is the opponent of its owner
    Game mirror = mixedGame(kBlSandy, kBlSwamp);
    blBuild(mirror, 1, 2, 110);
    blPut(mirror, 1, 2, blCard(73));
    blSetHand(mirror, 0, {blCard(94), blCard(94)});
    CHECK(mirror.playCard(0, 2).ok && mirror.player(1).lanes[2].damage == 0);   // seat 0's Sandsnake is muted
    CHECK(mirror.playCard(0, 0).ok);
}

void testBlSandSphinx() {
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(g, 1, 1, 111);
    blPut(g, 1, 1, blPlain(1));
    blPut(g, 1, 2, blPlain(1));
    CHECK(g.canActivate(1, true).ok && g.activateSpecs(1, true).empty());
    CHECK(g.activate(1, true).ok);
    CHECK(!g.player(1).lanes[1].creature && g.player(1).hand.size() == 1 && g.player(1).lanes[2].creature);   // only the one in this Lane
    CHECK(g.player(1).lanes[1].buildingFlooped && !g.canActivate(1, true).ok);   // FLOOP
    // no Creature of yours in this Lane (the opponent's across does not count): nothing happens
    Game none = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(none, 1, 1, 111);
    blPut(none, 0, 1, blPlain(0));
    CHECK(none.activate(1, true).ok && none.player(0).lanes[1].creature && none.player(0).hand.empty() && none.player(1).hand.empty());
    // the first turn cannot Floop
    Game first = mixedGame(kBlSandy, kBlSwamp);
    blBuild(first, 0, 1, 111);
    blPut(first, 0, 1, blPlain(0));
    CHECK(!first.canActivate(1, true).ok);
}

void testBlSpiritTower() {
    const Card stolen = creature(7005, "Stolen", LandscapeType::Cornfield, 1, 2, 5);
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(g, 1, 1, 112);
    blPut(g, 0, 1, stolen);
    g.mutablePlayerForTests(0).lanes[1].damage = 1;
    g.mutablePlayerForTests(0).lanes[1].exhausted = true;
    CHECK(g.canActivate(1, true).ok && g.activateSpecs(1, true).empty());
    CHECK(g.activate(1, true).ok);
    CHECK(g.actionsLeft() == 1 && g.player(1).lanes[1].buildingFlooped);   // FLOOP and 1 action
    CHECK(g.player(1).lanes[1].creature && g.player(1).lanes[1].creature->id == 7005 && !g.player(0).lanes[1].creature);
    CHECK(g.player(1).lanes[1].damage == 1 && !g.player(1).lanes[1].exhausted);   // keeps its damage, and it is ready
    CHECK(!g.canActivate(1, true).ok);
    const int hpBefore = g.player(0).hp;
    CHECK(g.endTurn().ok);                                       // the stolen Creature must fight: nothing across, so it hits the player
    CHECK(g.player(0).hp == hpBefore - 2);
    CHECK(g.activePlayer() == 0 && g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->id == 7005);   // returned at the end of the turn
    CHECK(!g.player(1).lanes[1].creature && g.player(0).lanes[1].tags.count("_emprestada") == 0 && g.player(1).lanes[1].building);   // no mark of the loan is left
    CHECK(g.player(0).lanes[1].damage == 1 && g.player(0).hand.size() == 1);   // (the card drawn for the turn)

    // a Creature of yours in this Lane: the cost is paid and nothing happens
    Game mine = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(mine, 1, 1, 112);
    blPut(mine, 0, 1, stolen);
    blPut(mine, 1, 1, blPlain(1));
    CHECK(mine.activate(1, true).ok && mine.player(0).lanes[1].creature && mine.player(1).lanes[1].creature->id == 7000 && mine.actionsLeft() == 1);
    // the target must exist, be in this Lane and be targetable; one Action must be left
    Game empty = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(empty, 1, 1, 112);
    blPut(empty, 0, 2, stolen);
    CHECK(!empty.canActivate(1, true).ok);
    Game shield = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(shield, 1, 1, 112);
    blPut(shield, 0, 1, stolen);
    shield.mutablePlayerForTests(0).lanes[1].shielded = true;
    CHECK(!shield.canActivate(1, true).ok);
    Game tired = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(tired, 1, 1, 112);
    blPut(tired, 0, 1, stolen);
    CHECK(tired.drawWithActions(2).ok && !tired.canActivate(1, true).ok);
    Game first = mixedGame(kBlSwamp, kBlSandy);                  // FLOOP: not in the first turn
    blBuild(first, 0, 1, 112);
    blPut(first, 1, 1, stolen);
    CHECK(!first.canActivate(1, true).ok);

    // the return does not depend on the Tower staying in play
    Game gone = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(gone, 1, 1, 112);
    blPut(gone, 0, 1, stolen);
    CHECK(gone.activate(1, true).ok);
    ScriptAccess access(gone);
    access.destroyBuilding(1, 1);
    CHECK(gone.endTurn().ok && gone.player(0).lanes[1].creature && gone.player(0).lanes[1].creature->id == 7005);
    // its Lane taken meanwhile: another free Lane, else its owner's hand
    Game busy = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(busy, 1, 1, 112);
    blPut(busy, 0, 1, stolen);
    CHECK(busy.activate(1, true).ok);
    ScriptAccess busyAccess(busy);
    busyAccess.putIntoPlay(0, blPlain(0), 1, {}, true);
    CHECK(busy.endTurn().ok && busy.player(0).lanes[0].creature && busy.player(0).lanes[0].creature->id == 7005 && busy.player(0).lanes[1].creature->id == 7000);
    Game full = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(full, 1, 1, 112);
    blPut(full, 0, 1, stolen);
    CHECK(full.activate(1, true).ok);
    ScriptAccess fullAccess(full);
    for (int lane : {0, 1, 2, 3}) fullAccess.putIntoPlay(0, blPlain(0), lane, {}, true);
    CHECK(full.endTurn().ok && blCreatureCount(full, 0) == 4 && blHandCount(full, 0, 7005) == 1 && !full.player(1).lanes[1].creature);
    // a Creature that left play while borrowed has nothing to return
    Game dead = blSecondSeat(kBlSwamp, kBlSandy);
    blBuild(dead, 1, 1, 112);
    blPut(dead, 0, 1, stolen);
    CHECK(dead.activate(1, true).ok);
    ScriptAccess deadAccess(dead);
    deadAccess.destroyCreature(1, 1);
    CHECK(dead.endTurn().ok && !dead.player(0).lanes[1].creature && !dead.player(1).lanes[1].creature && dead.player(0).discard.size() == 1);
}

// "Play X only if ..." still applies when the card is played for free (revealed from a deck): Hot Eyebat and Bone Wand.
void testBlRestrictionsOnFreePlay() {
    CardScript reveal;   // reveals the top card of the caster's deck and offers to play it for free
    reveal.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) { a.revealTopAndOffer(actor, actor, std::nullopt, false, false); };
    CardScripts::addForTests(9211, reveal);
    auto stage = [](int discarded, int topId, bool swampCreature) {
        Game g = mixedGame(kBlSwamp, kBlSandy);
        blSetHand(g, 0, {scripted(9211, "Reveal", CardType::Spell, LandscapeType::Rainbow, 0)});
        Card top = blCard(topId);
        top.owner = 0;
        g.mutablePlayerForTests(0).deck.push_back(top);
        blFillDiscard(g, 0, discarded);
        if (swampCreature) blPutId(g, 0, 3, 75);
        blPut(g, 1, 0, blPlain(1));
        return g;
    };
    Game few = stage(9, 82, false);
    CHECK(few.playCard(0, 0).ok && !few.pendingChoice() && few.player(0).deck.back().id == 82);   // Hot Eyebat with 9 cards in the pile: not offered
    Game enough = stage(10, 82, false);
    CHECK(enough.playCard(0, 0).ok && enough.pendingChoice() && enough.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed);
    CHECK(enough.playRevealed(0, {}).ok && enough.player(0).lanes[0].creature && enough.player(0).lanes[0].creature->id == 82);
    Game wandless = stage(0, 103, false);
    CHECK(wandless.playCard(0, 0).ok && !wandless.pendingChoice() && wandless.player(0).deck.back().id == 103);   // Bone Wand without a Useless Swamp Creature
    blSetHand(wandless, 1, {blPlain(1)});
    Game wand = stage(0, 103, true);
    blSetHand(wand, 1, {blPlain(1)});
    CHECK(wand.playCard(0, 0).ok && wand.pendingChoice() && wand.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed);
    CHECK(wand.playRevealed(-1, {blPlayer(1)}).ok && wand.pendingChoice() && wand.pendingChoice()->kind == PendingChoice::Kind::Discard);
}

// ---------------------------------------------------------------- the bot and coverage

void testBlBotAndCoverage() {
    for (const int id : {69, 70}) CHECK(CardScripts::instance().has(id));
    for (const BlCardInfo& info : kBlCards) CHECK(CardScripts::instance().has(info.id) && isScriptedCard(info.id));
    // the bot answers the choices these cards ask
    Game g = blSecondSeat(kBlSwamp, kBlSandy);
    blPutId(g, 1, 1, 71);
    blPut(g, 1, 0, blPlain(1));
    blPut(g, 0, 2, blCard(73));
    CHECK(g.activate(1, false).ok && g.pendingChoice());
    CHECK(botResolveChoice(g, 1) && !g.pendingChoice() && !g.player(0).lanes[2].creature);   // it returns the opponent's Creature, not its own
    // and plays the Spells of the group when they pay off (seat 1, turn 2: its Creatures can fight)
    Game s = blSecondSeat(kBlSandy, kBlSwamp);
    blSetHand(s, 1, {blCard(104), blCard(105), blCard(103)});
    blFillDiscard(s, 1, 10);
    blPutId(s, 1, 0, 75);
    blSetHand(s, 0, {blPlain(0), blPlain(0)});
    for (int step = 0; step < 20 && !s.winner(); ++step) {
        if (s.pendingChoice()) {
            if (!botResolveChoice(s, s.pendingChoice()->player)) break;
        } else if (!botTryPlay(s, 1)) {
            break;
        }
    }
    int played = 0;
    for (const Card& c : s.player(1).discard) played += c.id == 104 || c.id == 105 || c.id == 103;
    CHECK(played == 3);                                          // Magic Ring Ding, Ogre Gas and Bone Wand were all cast
    CHECK(s.player(0).hand.size() == 1);                         // Bone Wand took a card (the opponent chose which)
}

void testScriptsBmoLady() {
    testBlHeroBmo();
    testBlHeroLady();
    testBlBeachMummy();
    testBlChestBurster();
    testBlDrDeath();
    testBlExtraordinarySpider();
    testBlGrayEyebat();
    testBlGreenMermaid();
    testBlGreenMerman();
    testBlHotEyebat();
    testBlImmortalMaizeWalker();
    testBlLostGolem();
    testBlMaceStump();
    testBlMsMummy();
    testBlPeachDjinni();
    testBlRedEyeling();
    testBlSandEyebat();
    testBlSandhornDevil();
    testBlSandsnake();
    testBlSandWitch();
    testBlShark();
    testBlTeethLeaf();
    testBlMariachi();
    testBlTreeOfUndeath();
    testBlWallOfSand();
    testBlWanderingBaldMan();
    testBlAbracaAmadeus();
    testBlBoneWand();
    testBlMagicRingDing();
    testBlOgreGas();
    testBlSnakeEyeRing();
    testBlUnemptyCoffin();
    testBlZazosMagicSeeds();
    testBlPalaceOfBone();
    testBlSandSphinx();
    testBlSpiritTower();
    testBlEndOfTurnOfEliminatedPlayer();
    testBlRestrictionsOnFreePlay();
    testBlBotAndCoverage();
}
