// Tests of the card scripts of the group LemongrabGunter. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Helpers are prefixed `lg` because every group's tests share one namespace.

constexpr std::array<LandscapeType, 4> kLgIcy{LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
constexpr std::array<LandscapeType, 4> kLgSandy{LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands, LandscapeType::SandyLands};

// A card with the real catalogue id (its script is the one under test), owned by `owner`.
Card lgCard(int id, const std::string& name, CardType type, LandscapeType ls, int cost, int atk = 0, int def = 0, int owner = -1) {
    Card c = scripted(id, name, type, ls, cost, atk, def);
    c.owner = owner;
    return c;
}

Card lgCreature(int id, const std::string& name, LandscapeType ls, int cost, int atk, int def, int owner = -1) { return lgCard(id, name, CardType::Creature, ls, cost, atk, def, owner); }

void lgPut(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].creature = std::move(c);
}

void lgPutBuilding(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].building = std::move(c);
}

Lane& lgLane(Game& g, int side, int lane) { return g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)]; }

void lgFire(Game& g, ScriptEvent::Kind kind, int side) {
    ScriptEvent e;
    e.kind = kind;
    e.side = side;
    ScriptAccess::event(g, e);
}

// Plays the two turns that end the opening turn (no Fight Phase, no Floop): back to A in turn 3, hands empty, no board.
void lgSecondTurn(Game& g) {
    CHECK(g.endTurn().ok);
    CHECK(g.endTurn().ok);
    CHECK(g.activePlayer() == 0 && g.turnNumber() == 3 && !g.openingRestricted());
    g.mutablePlayerForTests(0).hand.clear();
    g.mutablePlayerForTests(1).hand.clear();
}

Target lgCreatureTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target lgLandscapeTarget(int side, int lane) {
    Target t = lgCreatureTarget(side, lane);
    t.isLandscape = true;
    return t;
}

// The bot answers every pending choice of `side`; returns how many it answered.
int lgBotAnswers(Game& g, int side) {
    int n = 0;
    while (g.pendingChoice() && g.pendingChoice()->player == side && n < 20) {
        if (!botResolveChoice(g, side)) break;
        ++n;
    }
    return n;
}

int lgOwned(const Game& g, int owner) {
    int n = ownedCards(g, owner);
    for (int s = 0; s < 2; ++s) {
        for (const Lane& l : g.player(s).lanes) {
            for (const Card& c : l.under) n += c.owner == owner;
        }
    }
    return n;
}

// ---------------------------------------------------------------- Heroes

void testLgHeroes() {
    // Lemongrab: "At the start of your Fight Phase, gain 1 HP if you have 1 or more empty Landscapes. (Can't go over 25.)"
    Game g = mixedGame(kAllCorn, kAllCorn, hero(210, "Lemongrab"));
    g.mutablePlayerForTests(0).hp = 20;
    CHECK(!g.canUseHero().ok);                                    // passive
    CHECK(g.startFight().ok && g.player(0).hp == 20);             // the opening turn has no Fight Phase (the turn just ends)
    CHECK(g.activePlayer() == 1);
    CHECK(g.startFight().ok && g.player(0).hp == 20);             // B's Fight Phase: A's hero does not react to it
    CHECK(g.activePlayer() == 0 && g.turnNumber() == 3);
    CHECK(g.startFight().ok && g.player(0).hp == 21);             // four empty Landscapes: +1
    // not with every Landscape occupied
    Game full = mixedGame(kAllCorn, kAllCorn, hero(210, "Lemongrab"));
    lgSecondTurn(full);
    full.mutablePlayerForTests(0).hp = 20;
    for (int i = 0; i < 4; ++i) lgPut(full, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    CHECK(full.startFight().ok && full.player(0).hp == 20);
    full.mutablePlayerForTests(0).hp = 20;
    // one empty Landscape is enough, and the maximum is respected
    Game one = mixedGame(kAllCorn, kAllCorn, hero(210, "Lemongrab"));
    lgSecondTurn(one);
    for (int i = 0; i < 3; ++i) lgPut(one, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    CHECK(one.player(0).hp == 25);
    CHECK(one.startFight().ok && one.player(0).hp == 25);

    // Gunter: "Creatures you control on Landscapes with frozen tokens have +1 ATK."
    Game h = mixedGame(kAllCorn, kAllCorn, hero(211, "Gunter"));
    lgPut(h, 0, 0, creature(1, "Mine", LandscapeType::Cornfield, 0, 2, 5));
    lgPut(h, 0, 1, creature(2, "Mine2", LandscapeType::Cornfield, 0, 2, 5));
    lgPut(h, 1, 0, creature(3, "Theirs", LandscapeType::Cornfield, 0, 2, 5));
    CHECK(h.effectiveAttack(0, 0) == 2);
    lgLane(h, 0, 0).frozen = true;
    CHECK(h.effectiveAttack(0, 0) == 3 && h.effectiveAttack(0, 1) == 2);   // only the Creature on the frozen Landscape
    lgLane(h, 1, 0).frozen = true;
    CHECK(h.effectiveAttack(1, 0) == 2);                                   // the opponent's Creature gets nothing from my Hero
    lgLane(h, 0, 0).frozen = false;
    CHECK(h.effectiveAttack(0, 0) == 2);
    CHECK(!h.canUseHero().ok);
    // both Heroes work together: each one affects only its own Creatures
    Game both = mixedGame(kAllCorn, kAllCorn, hero(211, "Gunter"), hero(211, "Gunter"));
    lgPut(both, 0, 0, creature(1, "Mine", LandscapeType::Cornfield, 0, 2, 5));
    lgPut(both, 1, 0, creature(3, "Theirs", LandscapeType::Cornfield, 0, 2, 5));
    lgLane(both, 0, 0).frozen = true;
    lgLane(both, 1, 0).frozen = true;
    CHECK(both.effectiveAttack(0, 0) == 3 && both.effectiveAttack(1, 0) == 3);
}

// ---------------------------------------------------------------- Lemongrab: face down Landscapes

void testLgMantleMasherAndRockNRoller() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->options.size() == 2 && !g.pendingChoice()->optional);
    CHECK(!g.declineChoice().ok && !g.playCard(0, 0).ok);                  // a decision that cannot be skipped
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && bot.player(1).lanes[1].faceDown && !bot.player(0).lanes[1].faceDown);   // the bot flips the opponent's Landscape
    CHECK(g.pick(1).ok && g.player(1).lanes[1].faceDown && !g.player(0).lanes[1].faceDown && !g.pendingChoice());   // "a Landscape in this Lane": the opposing one
    ScriptAccess x(g);
    x.destroyCreature(0, 1);                                               // "When Mantle Masher leaves play, flip it face up"
    CHECK(!g.player(1).lanes[1].faceDown);

    // own Landscape; a face down Landscape cannot be flipped again, so only the other one is offered
    Game own = mixedGame(kAllCorn, kAllCorn);
    own.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6), lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(own.playCard(0, 0).ok && own.pick(0).ok && own.player(0).lanes[0].faceDown && !own.player(1).lanes[0].faceDown);
    CHECK(lgLane(own, 0, 0).tags["_virou"] > 0);
    CHECK(own.playCard(0, 3).ok && own.pick(1).ok);
    lgLane(own, 1, 3).faceDown = false;
    lgLane(own, 0, 3).faceDown = true;
    ScriptAccess ox(own);
    ox.destroyCreature(0, 3);                                              // flips up what the Masher flipped (the opposing one is already up)
    CHECK(own.player(0).lanes[0].faceDown);                                // the other Masher's Landscape is untouched
    // both Landscapes already face down: nothing happens, nothing is asked
    Game none = mixedGame(kAllCorn, kAllCorn);
    lgLane(none, 0, 2).faceDown = true;
    lgLane(none, 1, 2).faceDown = true;
    none.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(none.playCard(0, 2).ok && !none.pendingChoice());
    // only one candidate: no decision is needed
    Game single = mixedGame(kAllCorn, kAllCorn);
    lgLane(single, 1, 2).faceDown = true;
    single.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(single.playCard(0, 2).ok && !single.pendingChoice() && single.player(0).lanes[2].faceDown);

    // the Landscape it flipped is the one flipped back up, even after the Creature changed Lane
    Game mv = mixedGame(kAllCorn, kAllCorn);
    mv.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(mv.playCard(0, 1).ok && mv.pick(1).ok && mv.player(1).lanes[1].faceDown);
    ScriptAccess mvx(mv);
    mvx.moveCreature(0, 1, 3);
    mvx.destroyCreature(0, 3);
    CHECK(!mv.player(1).lanes[1].faceDown && !mv.player(1).lanes[3].faceDown);
    // replaced by another Creature: it leaves play too
    Game rep = mixedGame(kAllCorn, kAllCorn);
    rep.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6), creature(1, "Other", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(rep.playCard(0, 1).ok && rep.pick(1).ok && rep.player(1).lanes[1].faceDown);
    CHECK(rep.playCard(0, 1).ok && !rep.player(1).lanes[1].faceDown);

    // Rock 'n Roller: same text, cost 2
    Game r = mixedGame(kAllCorn, kAllCorn);
    r.mutablePlayerForTests(0).hand = {lgCreature(217, "Rock 'n Roller", LandscapeType::Cornfield, 2, 2, 8)};
    CHECK(r.playCard(0, 2).ok && r.pendingChoice() && r.pendingChoice()->options.size() == 2);
    CHECK(r.pick(0).ok && r.player(0).lanes[2].faceDown && !r.player(1).lanes[2].faceDown);
    ScriptAccess rx(r);
    rx.returnToHand(0, 2);                                                  // returning to the hand is leaving play as well
    CHECK(!r.player(0).lanes[2].faceDown);
    // a face down Landscape stops counting as a Landscape of its type: 4 Cornfield - 1
    CHECK(Game::meetsLandscapeRequirement(r.player(0).landscapes, lgCreature(1, "x", LandscapeType::Cornfield, 4, 1, 1)));
}

void testLgQuakeMakerAndEarthMover() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    lgPut(g, 0, 0, lgCreature(218, "Quake Maker", LandscapeType::Cornfield, 1, 1, 7));
    lgPut(g, 0, 1, lgCreature(219, "Earth Mover", LandscapeType::Cornfield, 2, 2, 10));
    lgPut(g, 1, 0, lgCreature(218, "Quake Maker", LandscapeType::Cornfield, 1, 1, 7));
    CHECK(g.effectiveAttack(0, 0) == 1 && g.effectiveAttack(0, 1) == 2);
    lgLane(g, 0, 3).faceDown = true;
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveAttack(0, 1) == 4 && g.effectiveAttack(1, 0) == 3);   // +2 per facedown Landscape of ANY player
    lgLane(g, 1, 2).faceDown = true;
    CHECK(g.effectiveAttack(0, 0) == 5 && g.effectiveAttack(0, 1) == 6);
    CHECK(g.effectiveDefense(0, 0) == 7 && g.effectiveDefense(0, 1) == 10);                                 // only ATK
    lgLane(g, 0, 3).faceDown = false;
    lgLane(g, 1, 2).faceDown = false;
    CHECK(g.effectiveAttack(0, 0) == 1);
}

void testLgCarmelCamel() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    lgPut(g, 0, 0, lgCreature(220, "Carmel Camel", LandscapeType::SandyLands, 1, 0, 4));
    lgPut(g, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 1, 2, 5));
    lgPut(g, 1, 1, creature(2, "Theirs", LandscapeType::Cornfield, 1, 2, 5));
    ScriptAccess x(g);
    x.destroyCreature(1, 1);                                              // an opposing Creature: not "a Creature you own"
    CHECK(!g.pendingChoice());
    x.destroyCreature(0, 1);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->optional && g.pendingChoice()->player == 0);
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && bot.player(0).lanes[0].under.size() == 1);
    CHECK(g.declineChoice().ok && g.player(0).discard.size() == 1 && g.player(0).lanes[0].under.empty());   // declined: it stays in the discard pile
    // accepted
    lgPut(g, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 1, 2, 5));
    g.mutablePlayerForTests(0).discard.clear();
    x.destroyCreature(0, 1);
    CHECK(g.pick(0).ok);
    Lane& camel = lgLane(g, 0, 0);
    CHECK(camel.under.size() == 1 && camel.under[0].id == 1 && g.player(0).discard.empty());              // "instead": not in the discard pile
    CHECK(camel.tags["embaixo"] == 1);
    CHECK(g.effectiveAttack(0, 0) == 1 && g.effectiveDefense(0, 0) == 5);                                  // +1 ATK and +1 DEF per card under
    CHECK(camel.under[0].owner == 0);                                                                       // the card still belongs to its owner
    // two of them
    lgPut(g, 0, 2, creature(7, "Seven", LandscapeType::Cornfield, 1, 2, 5));
    x.destroyCreature(0, 2);
    CHECK(g.pick(0).ok && lgLane(g, 0, 0).under.size() == 2 && g.effectiveAttack(0, 0) == 2 && g.effectiveDefense(0, 0) == 6);
    // it moves with the Camel
    x.moveCreature(0, 0, 3);
    CHECK(lgLane(g, 0, 3).under.size() == 2 && lgLane(g, 0, 0).under.empty() && g.effectiveAttack(0, 3) == 2);
    // "When this card leaves play, discard all cards under it."
    const std::size_t before = g.player(0).discard.size();
    const int ownedBefore = lgOwned(g, 0);
    x.destroyCreature(0, 3);
    CHECK(lgLane(g, 0, 3).under.empty() && g.player(0).discard.size() == before + 3);                       // the 2 cards under it and the Camel
    CHECK(lgOwned(g, 0) == ownedBefore);                                                                    // no card was lost on the way
    // a card returned to the hand can be put under it as well (it never reaches the hand)
    Game h = mixedGame(kAllCorn, kAllCorn);
    lgPut(h, 0, 0, lgCreature(220, "Carmel Camel", LandscapeType::SandyLands, 1, 0, 4));
    lgPut(h, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 1, 2, 5));
    ScriptAccess hx(h);
    hx.returnToHand(0, 1);
    CHECK(h.player(0).hand.size() == 1 && h.pendingChoice());
    CHECK(h.pick(0).ok && h.player(0).hand.empty() && lgLane(h, 0, 0).under.size() == 1);
    // a Creature I own that stands on an opponent's Landscape leaves play: I am asked, the opponent's Camel is not
    Game o = mixedGame(kAllCorn, kAllCorn);
    lgPut(o, 0, 0, lgCreature(220, "Carmel Camel", LandscapeType::SandyLands, 1, 0, 4));
    lgPut(o, 1, 0, lgCreature(220, "Carmel Camel", LandscapeType::SandyLands, 1, 0, 4));
    lgPut(o, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 1, 2, 5));
    ScriptAccess ox(o);
    ox.moveCreatureTo(0, 1, 1, 2);
    CHECK(o.player(1).lanes[2].creature && o.player(1).lanes[2].creature->owner == 0);
    ox.destroyCreature(1, 2);
    CHECK(o.pendingChoice() && o.pendingChoice()->player == 0 && o.pendingChoice()->options.size() == 1);   // only my Camel asks
    CHECK(o.pick(0).ok && lgLane(o, 0, 0).under.size() == 1 && lgLane(o, 1, 0).under.empty() && o.player(1).discard.empty());
}

void testLgSkaPion() {
    Game g = mixedGame(kLgSandy, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCreature(221, "Ska-pion", LandscapeType::SandyLands, 1, 3, 3)};
    CHECK(g.effectiveCost(0, 0) == 1);
    lgPut(g, 1, 0, creature(1, "TheirOwn", LandscapeType::Cornfield, 1, 1, 1));       // owned by the opponent: no discount
    CHECK(g.effectiveCost(0, 0) == 1);
    lgPut(g, 0, 1, creature(2, "MineAtHome", LandscapeType::Cornfield, 1, 1, 1));     // mine, but I control it: no discount
    CHECK(g.effectiveCost(0, 0) == 1);
    ScriptAccess x(g);
    x.moveCreatureTo(0, 1, 1, 2);                                                       // a Creature I own is now controlled by the opponent
    CHECK(g.player(1).lanes[2].creature && g.player(1).lanes[2].creature->owner == 0);
    CHECK(g.effectiveCost(0, 0) == 0);
    const int actions = g.actionsLeft();
    CHECK(g.playCard(0, 0).ok && g.actionsLeft() == actions);                          // played for free
    // the discount belongs to the player who owns the Creature, not to the opponent
    Game o = mixedGame(kAllCorn, kLgSandy);
    lgPut(o, 0, 1, creature(2, "Mine", LandscapeType::Cornfield, 1, 1, 1));
    o.mutablePlayerForTests(0).hand = {lgCreature(221, "Ska-pion", LandscapeType::SandyLands, 1, 3, 3)};
    CHECK(o.effectiveCost(0, 0) == 1);                                                  // (needs Sandy lands to be playable, only the cost is checked)
}

void testLgSandmagusAndGrandMummy() {
    Game g = mixedGame(kLgSandy, kAllCorn);
    lgPut(g, 0, 0, lgCreature(222, "Sandmagus", LandscapeType::SandyLands, 1, 2, 4));
    lgPut(g, 0, 1, creature(1, "A", LandscapeType::Cornfield, 1, 2, 5));
    lgPut(g, 0, 2, creature(2, "B", LandscapeType::Cornfield, 1, 2, 5));
    lgPut(g, 1, 0, creature(3, "Theirs", LandscapeType::Cornfield, 1, 2, 5));
    lgFire(g, ScriptEvent::Kind::TurnStarted, 1);                                       // the opponent's turn: nothing
    CHECK(!g.pendingChoice());
    lgFire(g, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(g.pendingChoice() && g.pendingChoice()->optional && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->options.size() == 1);
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && bot.player(0).hand.size() == 1);                 // two other Creatures: the bot takes the +1 ATK
    CHECK(g.declineChoice().ok && g.player(0).lanes[0].creature && g.player(0).hand.empty());   // "you may": declining keeps it in play
    CHECK(g.effectiveAttack(0, 1) == 2);
    lgFire(g, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(g.pick(0).ok);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 222);   // back to its owner's hand
    CHECK(g.effectiveAttack(0, 1) == 3 && g.effectiveAttack(0, 2) == 3 && g.effectiveAttack(1, 0) == 2);       // each OTHER Creature I control, this turn
    // with no other Creature the bot declines
    Game alone = mixedGame(kLgSandy, kAllCorn);
    lgPut(alone, 0, 0, lgCreature(222, "Sandmagus", LandscapeType::SandyLands, 1, 2, 4));
    lgFire(alone, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(botResolveChoice(alone, 0) && alone.player(0).lanes[0].creature && alone.player(0).hand.empty());

    // Grand Mummy: draw 2 cards
    Game m = mixedGame(kLgSandy, kAllCorn);
    lgPut(m, 0, 3, lgCreature(223, "Grand Mummy", LandscapeType::SandyLands, 1, 3, 3));
    lgFire(m, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(m.pendingChoice() && m.pendingChoice()->optional);
    CHECK(m.declineChoice().ok && m.player(0).lanes[3].creature && m.player(0).hand.empty());
    lgFire(m, ScriptEvent::Kind::TurnStarted, 0);
    const std::size_t deck = m.player(0).deck.size();
    CHECK(m.pick(0).ok && !m.player(0).lanes[3].creature && m.player(0).hand.size() == 3 && m.player(0).deck.size() == deck - 2);
    // only one card left in the deck: it draws what there is
    Game d = mixedGame(kLgSandy, kAllCorn);
    lgPut(d, 0, 3, lgCreature(223, "Grand Mummy", LandscapeType::SandyLands, 1, 3, 3));
    d.mutablePlayerForTests(0).deck.resize(1);
    lgFire(d, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(d.pick(0).ok && d.player(0).hand.size() == 2 && d.player(0).deck.empty());
    // at the real start of the turn, through the turn flow
    Game t = mixedGame(kLgSandy, kAllCorn);
    lgPut(t, 0, 3, lgCreature(223, "Grand Mummy", LandscapeType::SandyLands, 1, 3, 3));
    lgLane(t, 0, 3).exhausted = true;                                                    // so that it does not fight at the end of this turn
    CHECK(t.endTurn().ok && t.endTurn().ok && t.activePlayer() == 0);
    CHECK(t.pendingChoice() && t.pendingChoice()->player == 0);
}

// ---------------------------------------------------------------- Parrotroopers

void testLgStaticAndJinxedParrotrooper() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCreature(224, "Static Parrotrooper", LandscapeType::Rainbow, 0, 0, 6, 0)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && !g.pendingChoice()->optional && g.pendingChoice()->options.size() == 7);   // every empty Landscape
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && !bot.player(0).lanes[0].creature);              // the bot hands it to the opponent
    CHECK(g.pick(4).ok);                                                              // A1 A2 A3 B0 [B1] ...
    CHECK(!g.player(0).lanes[0].creature && g.player(1).lanes[1].creature && g.player(1).lanes[1].creature->id == 224 && g.player(1).lanes[1].creature->owner == 0);
    CHECK(g.player(0).hp == 25 && g.player(1).hp == 25);
    lgFire(g, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(g.player(0).hp == 25);                                                       // I do not control it any more
    lgFire(g, ScriptEvent::Kind::TurnStarted, 1);
    CHECK(g.player(1).hp == 24);                                                       // "At the start of your turn, lose 1 hit point": its controller
    // it cannot be replaced
    Game r = mixedGame(kAllCorn, kAllCorn);
    lgPut(r, 0, 1, lgCreature(224, "Static Parrotrooper", LandscapeType::Rainbow, 0, 0, 6));
    r.mutablePlayerForTests(0).hand = {creature(1, "Other", LandscapeType::Cornfield, 0, 1, 1)};
    const ActionResult refused = r.canPlay(0, 1);
    CHECK(!refused.ok && refused.message.find("substitu") != std::string::npos);
    CHECK(r.canPlay(0, 2).ok);
    CHECK(!r.playCard(0, 1).ok && r.player(0).lanes[1].creature->id == 224);
    lgFire(r, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(r.player(0).hp == 24);                                                       // my own turn: I lose 1
    // no empty Landscape anywhere: it stays where it entered
    Game full = mixedGame(kAllCorn, kAllCorn);
    for (int i = 1; i < 4; ++i) lgPut(full, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    for (int i = 0; i < 4; ++i) lgPut(full, 1, i, creature(2, "Body", LandscapeType::Cornfield, 0, 1, 5));
    full.mutablePlayerForTests(0).hand = {lgCreature(224, "Static Parrotrooper", LandscapeType::Rainbow, 0, 0, 6)};
    CHECK(full.playCard(0, 0).ok && !full.pendingChoice() && full.player(0).lanes[0].creature && full.player(0).lanes[0].creature->id == 224);

    // Jinxed Parrotrooper: "At the start of your turn, discard a card."
    Game j = mixedGame(kAllCorn, kAllCorn);
    lgPut(j, 0, 0, lgCreature(225, "Jinxed Parrotrooper", LandscapeType::Rainbow, 1, 1, 5));
    j.mutablePlayerForTests(0).hand = {creature(1, "A", LandscapeType::Cornfield, 1, 1, 1), creature(2, "B", LandscapeType::Cornfield, 1, 1, 1)};
    lgFire(j, ScriptEvent::Kind::TurnStarted, 1);
    CHECK(!j.pendingChoice());
    lgFire(j, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(j.pendingChoice() && j.pendingChoice()->kind == PendingChoice::Kind::Discard && j.pendingChoice()->player == 0);
    CHECK(j.chooseDiscard(0).ok && j.player(0).hand.size() == 1 && j.player(0).discard.size() == 1 && !j.pendingChoice());
    j.mutablePlayerForTests(0).hand.clear();
    lgFire(j, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(!j.pendingChoice());                                                          // nothing to discard
    // the move on entering, and moved to the opponent's side it makes THEM discard
    Game e = mixedGame(kAllCorn, kAllCorn);
    e.mutablePlayerForTests(0).hand = {lgCreature(225, "Jinxed Parrotrooper", LandscapeType::Rainbow, 1, 1, 5)};
    CHECK(e.playCard(0, 0).ok && e.pendingChoice() && e.pendingChoice()->options.size() == 7 && e.pick(3).ok);   // B0
    CHECK(e.player(1).lanes[0].creature && e.player(1).lanes[0].creature->id == 225);
    e.mutablePlayerForTests(1).hand = {creature(1, "X", LandscapeType::Cornfield, 1, 1, 1)};
    lgFire(e, ScriptEvent::Kind::TurnStarted, 1);
    CHECK(e.pendingChoice() && e.pendingChoice()->player == 1 && e.pendingChoice()->kind == PendingChoice::Kind::Discard);
}

void testLgDragoonAndHuskyParrotrooper() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    lgPut(g, 0, 1, lgCreature(241, "Dragoon Parrotrooper", LandscapeType::Rainbow, 2, 1, 8));
    lgPut(g, 0, 0, creature(1, "L", LandscapeType::Cornfield, 0, 3, 5));
    lgPut(g, 0, 2, creature(2, "R", LandscapeType::Cornfield, 0, 3, 5));
    lgPut(g, 0, 3, creature(3, "Far", LandscapeType::Cornfield, 0, 3, 5));
    lgPut(g, 1, 1, creature(4, "Opposing", LandscapeType::Cornfield, 0, 3, 5));
    lgPut(g, 1, 0, creature(5, "OpposingNeighbour", LandscapeType::Cornfield, 0, 3, 5));
    CHECK(g.effectiveAttack(0, 0) == 2 && g.effectiveAttack(0, 2) == 2);              // adjacent: -1 ATK
    CHECK(g.effectiveAttack(0, 3) == 3 && g.effectiveAttack(0, 1) == 1);              // not adjacent / itself
    CHECK(g.effectiveAttack(1, 1) == 3 && g.effectiveAttack(1, 0) == 3);              // the Lanes of the opponent are not adjacent to it
    CHECK(g.effectiveDefense(0, 0) == 5);
    lgPut(g, 0, 0, creature(6, "Weak", LandscapeType::Cornfield, 0, 0, 5));
    CHECK(g.effectiveAttack(0, 0) == 0);                                               // never below 0
    lgPut(g, 0, 3, lgCreature(241, "Dragoon Parrotrooper", LandscapeType::Rainbow, 2, 1, 8));
    CHECK(g.effectiveAttack(0, 2) == 1);                                               // two of them: -2
    // it moves on entering and cannot be replaced
    Game e = mixedGame(kAllCorn, kAllCorn);
    e.mutablePlayerForTests(0).hand = {lgCreature(241, "Dragoon Parrotrooper", LandscapeType::Rainbow, 0, 1, 8), creature(1, "Other", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(e.playCard(0, 0).ok && e.pendingChoice() && e.pick(0).ok);                  // A1
    CHECK(!e.player(0).lanes[0].creature && e.player(0).lanes[1].creature && e.player(0).lanes[1].creature->id == 241);
    CHECK(!e.canPlay(0, 1).ok && e.canPlay(0, 0).ok);

    // Husky Parrotrooper: "move it to any empty Landscape, then flip that Landscape face down. When it leaves play, flip it face up."
    Game h = mixedGame(kAllCorn, kAllCorn);
    h.mutablePlayerForTests(0).hand = {lgCreature(242, "Husky Parrotrooper", LandscapeType::Rainbow, 0, 2, 4)};
    CHECK(h.playCard(0, 0).ok && h.pendingChoice() && h.pendingChoice()->options.size() == 7 && h.pick(5).ok);   // B2
    CHECK(h.player(1).lanes[2].creature && h.player(1).lanes[2].creature->id == 242 && h.player(1).lanes[2].faceDown);
    CHECK(!h.player(0).lanes[0].faceDown);                                              // the Landscape it left is untouched
    ScriptAccess hx(h);
    hx.moveCreature(1, 2, 3);                                                           // it changes Lane: the flipped Landscape is still the one it moved to
    hx.destroyCreature(1, 3);
    CHECK(!h.player(1).lanes[2].faceDown && !h.player(1).lanes[3].faceDown);
    // own Landscape
    Game own = mixedGame(kAllCorn, kAllCorn);
    own.mutablePlayerForTests(0).hand = {lgCreature(242, "Husky Parrotrooper", LandscapeType::Rainbow, 0, 2, 4)};
    CHECK(own.playCard(0, 0).ok && own.pick(1).ok);                                    // [A1] A2 A3 ... : the second one is A2
    CHECK(own.player(0).lanes[2].creature && own.player(0).lanes[2].faceDown);
    ScriptAccess ox(own);
    ox.returnToHand(0, 2);
    CHECK(!own.player(0).lanes[2].faceDown);
    // no empty Landscape: it cannot move, so there is no "that Landscape" to flip
    Game full = mixedGame(kAllCorn, kAllCorn);
    for (int i = 1; i < 4; ++i) lgPut(full, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    for (int i = 0; i < 4; ++i) lgPut(full, 1, i, creature(2, "Body", LandscapeType::Cornfield, 0, 1, 5));
    full.mutablePlayerForTests(0).hand = {lgCreature(242, "Husky Parrotrooper", LandscapeType::Rainbow, 0, 2, 4)};
    CHECK(full.playCard(0, 0).ok && !full.pendingChoice() && full.player(0).lanes[0].creature && !full.player(0).lanes[0].faceDown);
    CHECK(full.player(0).lanes[0].tags.find("_virou") == full.player(0).lanes[0].tags.end());
    // a Husky that left play while the choice was pending does not flip anything afterwards
    Game gone = mixedGame(kAllCorn, kAllCorn);
    gone.mutablePlayerForTests(0).hand = {lgCreature(242, "Husky Parrotrooper", LandscapeType::Rainbow, 0, 2, 4)};
    CHECK(gone.playCard(0, 0).ok && gone.pendingChoice());
    { ScriptAccess gx(gone); gx.destroyCreature(0, 0); }
    CHECK(gone.pick(5).ok && !gone.player(1).lanes[2].faceDown && !gone.player(1).lanes[2].creature);
}

void testLgTNTimmy() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    lgPut(g, 0, 0, lgCreature(243, "TNTimmy", LandscapeType::Rainbow, 0, 0, 5));
    lgPut(g, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 1, 0, creature(2, "T1", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 1, 2, creature(3, "T2", LandscapeType::Cornfield, 0, 1, 2));
    lgPut(g, 1, 3, creature(4, "T3", LandscapeType::Cornfield, 0, 1, 1));
    ScriptAccess x(g);
    x.destroyCreature(0, 0);
    CHECK(g.player(1).lanes[0].damage == 1 && g.player(1).lanes[2].damage == 1 && g.player(0).lanes[1].damage == 0);
    g.mutablePlayerForTests(0).lanes[0].creature.reset();
    { ScriptAccess sx(g); sx.settle(); }
    CHECK(!g.player(1).lanes[3].creature);                                              // 1 damage on a 1 DEF Creature destroys it
    // returned to the hand also leaves play
    lgPut(g, 0, 0, lgCreature(243, "TNTimmy", LandscapeType::Rainbow, 0, 0, 5));
    x.returnToHand(0, 0);
    CHECK(g.player(1).lanes[0].damage == 2);
    // replaced by another Creature: it leaves play
    lgPut(g, 0, 0, lgCreature(243, "TNTimmy", LandscapeType::Rainbow, 0, 0, 5));
    g.mutablePlayerForTests(0).hand = {creature(5, "Other", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(g.playCard(0, 0).ok && g.player(1).lanes[0].damage == 3);
}

// ---------------------------------------------------------------- Gunter: frozen Landscapes

void testLgSnowBaller() {
    Game g = mixedGame(kLgIcy, kAllCorn);
    lgPut(g, 0, 0, lgCreature(227, "Snow Baller", LandscapeType::IcyLands, 1, 2, 7));
    lgPut(g, 1, 1, creature(1, "Target", LandscapeType::Cornfield, 0, 1, 10));
    CHECK(!g.canActivate(0, false).ok);                                                  // no frozen token to remove
    lgLane(g, 0, 0).frozen = true;
    CHECK(g.canActivate(0, false).ok);                                                   // not a Floop: usable on the opening turn
    CHECK(!g.activate(0, false).ok);                                                     // needs a target
    CHECK(g.activate(0, false, lgCreatureTarget(1, 1)).ok);
    CHECK(g.player(1).lanes[1].damage == 3 && !g.player(0).lanes[0].frozen && !g.player(0).lanes[0].exhausted);
    CHECK(!g.canActivate(0, false).ok);
    lgLane(g, 0, 0).frozen = true;                                                       // frozen again: it can fire again in the same turn
    CHECK(g.activate(0, false, lgCreatureTarget(1, 1)).ok && g.player(1).lanes[1].damage == 6);
    lgLane(g, 0, 0).frozen = true;
    lgPut(g, 0, 2, creature(2, "Mine", LandscapeType::Cornfield, 0, 1, 10));
    CHECK(g.activate(0, false, lgCreatureTarget(0, 2)).ok && g.player(0).lanes[2].damage == 3);   // "target Creature": any Creature
    lgLane(g, 0, 0).frozen = true;
    lgLane(g, 1, 1).creature->defense = 4;
    CHECK(g.activate(0, false, lgCreatureTarget(1, 1)).ok && !g.player(1).lanes[1].creature);     // and it can destroy
    // the frozen token of ANOTHER Landscape does not pay the cost
    Game o = mixedGame(kLgIcy, kAllCorn);
    lgPut(o, 0, 0, lgCreature(227, "Snow Baller", LandscapeType::IcyLands, 1, 2, 7));
    lgLane(o, 0, 1).frozen = true;
    lgLane(o, 1, 0).frozen = true;
    CHECK(!o.canActivate(0, false).ok);
}

void testLgFreezingCreatures() {
    // Frosted Snowwoman: both Landscapes of its Lane
    Game g = mixedGame(kLgIcy, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCreature(228, "Frosted Snowwoman", LandscapeType::IcyLands, 2, 3, 5)};
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.player(0).lanes[2].frozen && g.player(1).lanes[2].frozen);
    CHECK(!g.player(0).lanes[1].frozen && !g.player(1).lanes[1].frozen && !g.player(0).lanes[3].frozen && !g.player(1).lanes[3].frozen);

    // Icy Infiltrator: only its own Landscape
    Game i = mixedGame(kLgIcy, kAllCorn);
    i.mutablePlayerForTests(0).hand = {lgCreature(232, "Icy Infiltrator", LandscapeType::Rainbow, 0, 1, 5)};
    CHECK(i.playCard(0, 1).ok && i.player(0).lanes[1].frozen && !i.player(1).lanes[1].frozen);

    // The Cooler: "When The Cooler leaves play, freeze its Landscape."
    Game c = mixedGame(kLgIcy, kAllCorn);
    lgPut(c, 0, 1, lgCreature(229, "The Cooler", LandscapeType::IcyLands, 2, 4, 7));
    lgPut(c, 0, 2, lgCreature(229, "The Cooler", LandscapeType::IcyLands, 2, 4, 7));
    lgPut(c, 0, 3, lgCreature(229, "The Cooler", LandscapeType::IcyLands, 2, 4, 7));
    CHECK(!c.player(0).lanes[1].frozen);
    ScriptAccess cx(c);
    cx.destroyCreature(0, 1);
    CHECK(c.player(0).lanes[1].frozen && !c.player(1).lanes[1].frozen);
    cx.returnToHand(0, 2);
    CHECK(c.player(0).lanes[2].frozen);
    c.mutablePlayerForTests(0).hand = {creature(1, "Other", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(c.playCard(0, 3).ok && c.player(0).lanes[3].frozen);                          // replaced
    CHECK(!c.player(0).lanes[0].frozen);
}

void testLgGlacierRacerCommandoDeanimator() {
    Game g = mixedGame(kLgIcy, kAllCorn);
    lgPut(g, 0, 0, lgCreature(230, "Glacier Racer", LandscapeType::IcyLands, 1, 2, 6));
    CHECK(g.effectiveAttack(0, 0) == 2);
    lgLane(g, 0, 0).frozen = true;
    CHECK(g.effectiveAttack(0, 0) == 2);                                                // only its own Landscape
    lgLane(g, 1, 0).frozen = true;
    CHECK(g.effectiveAttack(0, 0) == 6 && g.effectiveDefense(0, 0) == 6);               // both: +4 ATK
    lgLane(g, 0, 0).frozen = false;
    CHECK(g.effectiveAttack(0, 0) == 2);                                                // only the opposing one
    lgLane(g, 1, 1).frozen = true;
    CHECK(g.effectiveAttack(0, 0) == 2);                                                // frozen Landscapes of other Lanes do not count

    // Icy Commando: +1 ATK for each frozen Landscape (any player)
    Game c = mixedGame(kLgIcy, kAllCorn);
    lgPut(c, 0, 0, lgCreature(233, "Icy Commando", LandscapeType::IcyLands, 1, 1, 7));
    CHECK(c.effectiveAttack(0, 0) == 1);
    lgLane(c, 0, 0).frozen = true;
    lgLane(c, 0, 3).frozen = true;
    lgLane(c, 1, 2).frozen = true;
    CHECK(c.effectiveAttack(0, 0) == 4 && c.effectiveDefense(0, 0) == 7);
    lgLane(c, 1, 2).frozen = false;
    CHECK(c.effectiveAttack(0, 0) == 3);

    // Frosted Deanimator may be played onto a frozen Landscape; other Creatures may not
    Game d = mixedGame(kLgIcy, kAllCorn);
    lgLane(d, 0, 2).frozen = true;
    d.mutablePlayerForTests(0).hand = {lgCreature(231, "Frosted Deanimator", LandscapeType::IcyLands, 1, 2, 6), lgCreature(233, "Icy Commando", LandscapeType::IcyLands, 1, 1, 7)};
    CHECK(!d.canPlay(1, 2).ok && d.canPlay(1, 1).ok);
    CHECK(d.canPlay(0, 2).ok && d.playCard(0, 2).ok);
    CHECK(d.player(0).lanes[2].creature && d.player(0).lanes[2].creature->id == 231 && d.player(0).lanes[2].frozen);   // the Landscape stays frozen
    // it can also replace a Creature standing on a frozen Landscape, but nothing else can
    d.mutablePlayerForTests(0).hand = {creature(1, "Plain", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(!d.canPlay(0, 2).ok);
}

void testLgIcyIntruder() {
    Game g = mixedGame(kLgIcy, kAllCorn);
    lgPut(g, 0, 0, lgCreature(234, "Icy Intruder", LandscapeType::IcyLands, 1, 1, 8));
    CHECK(!g.canActivate(0, false).ok);                                                  // Floop: not on the opening turn
    lgSecondTurn(g);
    lgPut(g, 0, 0, lgCreature(234, "Icy Intruder", LandscapeType::IcyLands, 1, 1, 8));
    CHECK(g.canActivate(0, false).ok && g.actionsLeft() == 2);
    CHECK(g.activate(0, false).ok);
    CHECK(g.actionsLeft() == 1 && g.player(0).lanes[0].exhausted);                       // FLOOP and pay 1 action
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && !g.pendingChoice()->optional && g.pendingChoice()->options.size() == 8);
    Game bot = g;
    CHECK(botResolveChoice(bot, 1) == false && botResolveChoice(bot, 0));
    int frozen = 0;
    for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) frozen += bot.player(s).lanes[static_cast<std::size_t>(i)].frozen ? 1 : 0;
    CHECK(frozen == 1 && !bot.player(0).lanes[0].frozen && !bot.player(0).lanes[1].frozen);     // the bot freezes an opponent's Landscape
    CHECK(g.pick(0).ok && g.player(0).lanes[0].frozen);                                  // "target Landscape": mine is a legal target too
    CHECK(!g.canActivate(0, false).ok);                                                  // already exhausted
    // not enough actions
    Game a = mixedGame(kLgIcy, kAllCorn);
    lgSecondTurn(a);
    lgPut(a, 0, 0, lgCreature(234, "Icy Intruder", LandscapeType::IcyLands, 1, 1, 8));
    a.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1)};
    a.drawWithActions(2);
    CHECK(a.actionsLeft() == 0 && !a.canActivate(0, false).ok);
    // every Landscape already frozen: no target
    Game f = mixedGame(kLgIcy, kAllCorn);
    lgSecondTurn(f);
    lgPut(f, 0, 0, lgCreature(234, "Icy Intruder", LandscapeType::IcyLands, 1, 1, 8));
    for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) lgLane(f, s, i).frozen = true;
    CHECK(!f.canActivate(0, false).ok);
    lgLane(f, 1, 3).frozen = false;
    CHECK(f.canActivate(0, false).ok && f.activate(0, false).ok && !f.pendingChoice() && lgLane(f, 1, 3).frozen);   // a single candidate: applied at once
}

void testLgIndustrialAssassin() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(g);
    lgPut(g, 0, 0, lgCreature(235, "Industrial Assassin", LandscapeType::BluePlains, 1, 2, 6));
    lgPut(g, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 0, 1, 1));
    lgPut(g, 1, 0, creature(2, "Theirs", LandscapeType::Cornfield, 0, 1, 1));
    CHECK(!g.activate(0, false, lgCreatureTarget(1, 0)).ok && g.player(1).lanes[0].creature);   // "one of YOUR Creatures"
    CHECK(!g.activate(0, false).ok);
    const std::size_t hand = g.player(0).hand.size();
    CHECK(g.activate(0, false, lgCreatureTarget(0, 1)).ok);
    CHECK(!g.player(0).lanes[1].creature && g.player(0).hand.size() == hand + 1 && g.player(0).lanes[0].exhausted);
    CHECK(!g.canActivate(0, false).ok);                                                  // FLOOP: once
    // it may destroy itself
    Game s = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(s);
    lgPut(s, 0, 2, lgCreature(235, "Industrial Assassin", LandscapeType::BluePlains, 1, 2, 6));
    CHECK(s.activate(2, false, lgCreatureTarget(0, 2)).ok);
    CHECK(!s.player(0).lanes[2].creature && s.player(0).hand.size() == 1 && s.player(0).discard.size() == 1);
    // not on the opening turn
    Game o = mixedGame(kAllBlue, kAllCorn);
    lgPut(o, 0, 0, lgCreature(235, "Industrial Assassin", LandscapeType::BluePlains, 1, 2, 6));
    CHECK(!o.canActivate(0, false).ok);
}

// "At the start of your turn, move SELF to an empty Landscape you control." and the three different ways it can fail.
void testLgMovers() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    lgPut(g, 0, 0, lgCreature(236, "Tired Wombat", LandscapeType::BluePlains, 2, 4, 5));
    lgPut(g, 0, 1, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(g, ScriptEvent::Kind::TurnStarted, 1);
    CHECK(!g.pendingChoice() && g.player(0).lanes[0].creature);                        // only at the start of MY turn
    lgFire(g, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(g.pendingChoice() && g.pendingChoice()->options.size() == 2 && !g.pendingChoice()->optional);   // lanes 3 and 4: a decision
    CHECK(g.pick(1).ok && !g.player(0).lanes[0].creature && g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->id == 236);
    // one empty Landscape: no decision
    lgPut(g, 0, 0, creature(2, "Body2", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(g, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(!g.pendingChoice() && !g.player(0).lanes[3].creature && g.player(0).lanes[3].tags.empty());
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 236);
    // none empty: "move it to an opponent's empty Landscape"
    Game w = mixedGame(kAllBlue, kAllCorn);
    lgPut(w, 0, 0, lgCreature(236, "Tired Wombat", LandscapeType::BluePlains, 2, 4, 5));
    for (int i = 1; i < 4; ++i) lgPut(w, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    for (int i = 0; i < 4; ++i) if (i != 2) lgPut(w, 1, i, creature(2, "Body", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(w, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(!w.pendingChoice() && !w.player(0).lanes[0].creature && w.player(1).lanes[2].creature && w.player(1).lanes[2].creature->id == 236);
    CHECK(w.player(1).lanes[2].creature->owner == 0);                                  // still mine to discard, controlled by the opponent
    // none anywhere: it stays
    Game s = mixedGame(kAllBlue, kAllCorn);
    lgPut(s, 0, 0, lgCreature(236, "Tired Wombat", LandscapeType::BluePlains, 2, 4, 5));
    for (int i = 1; i < 4; ++i) lgPut(s, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    for (int i = 0; i < 4; ++i) lgPut(s, 1, i, creature(2, "Body", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(s, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(!s.pendingChoice() && s.player(0).lanes[0].creature && s.player(0).lanes[0].creature->id == 236);

    // Woadic Ring Leader: "If you cannot, destroy it."
    Game r = mixedGame(kAllBlue, kAllCorn);
    lgPut(r, 0, 0, lgCreature(238, "Woadic Ring Leader", LandscapeType::BluePlains, 1, 3, 4));
    lgFire(r, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(r.pendingChoice() && r.pendingChoice()->options.size() == 3);
    CHECK(botResolveChoice(r, 0) && !r.player(0).lanes[0].creature && r.player(0).discard.empty());   // it moved
    int found = 0;
    for (const Lane& l : r.player(0).lanes) found += l.creature && l.creature->id == 238 ? 1 : 0;
    CHECK(found == 1);
    Game r2 = mixedGame(kAllBlue, kAllCorn);
    lgPut(r2, 0, 0, lgCreature(238, "Woadic Ring Leader", LandscapeType::BluePlains, 1, 3, 4));
    for (int i = 1; i < 4; ++i) lgPut(r2, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(r2, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(!r2.player(0).lanes[0].creature && r2.player(0).discard.size() == 1 && r2.player(0).discard[0].id == 238);   // destroyed, no opponent Landscape needed
    for (int i = 0; i < 4; ++i) lgPut(r2, 1, i, creature(2, "Body", LandscapeType::Cornfield, 0, 1, 5));
    Game r3 = mixedGame(kAllBlue, kAllCorn);
    lgPut(r3, 0, 0, lgCreature(238, "Woadic Ring Leader", LandscapeType::BluePlains, 1, 3, 4));
    for (int i = 1; i < 4; ++i) lgPut(r3, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(r3, ScriptEvent::Kind::TurnStarted, 1);
    CHECK(r3.player(0).lanes[0].creature.has_value());                                              // not on the opponent's turn

    // Drained Cleric: "If you cannot, discard a card."
    Game c = mixedGame(kAllBlue, kAllCorn);
    lgPut(c, 0, 0, lgCreature(240, "Drained Cleric", LandscapeType::BluePlains, 1, 3, 5));
    c.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1)};
    lgFire(c, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(c.pendingChoice() && c.pendingChoice()->kind == PendingChoice::Kind::Pick);   // it can move: no discard
    CHECK(c.pick(0).ok && c.player(0).hand.size() == 1 && !c.pendingChoice());
    Game c2 = mixedGame(kAllBlue, kAllCorn);
    lgPut(c2, 0, 0, lgCreature(240, "Drained Cleric", LandscapeType::BluePlains, 1, 3, 5));
    for (int i = 1; i < 4; ++i) lgPut(c2, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    c2.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1), creature(2, "Y", LandscapeType::Cornfield, 0, 1, 1)};
    lgFire(c2, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(c2.pendingChoice() && c2.pendingChoice()->kind == PendingChoice::Kind::Discard && c2.player(0).lanes[0].creature);
    CHECK(c2.chooseDiscard(1).ok && c2.player(0).hand.size() == 1 && c2.player(0).lanes[0].creature);   // it stays where it is
    // two movers that want the same Landscape: the second decides again
    Game two = mixedGame(kAllBlue, kAllCorn);
    lgPut(two, 0, 0, lgCreature(238, "Woadic Ring Leader", LandscapeType::BluePlains, 1, 3, 4));
    lgPut(two, 0, 1, lgCreature(238, "Woadic Ring Leader", LandscapeType::BluePlains, 1, 3, 4));
    lgFire(two, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(two.pendingChoice() && two.pendingChoice()->options.size() == 2);             // both asked at once: Lanes 3 and 4
    CHECK(two.pick(0).ok);                                                               // the first goes to Lane 3
    CHECK(two.player(0).lanes[2].creature && two.pendingChoice() && two.pendingChoice()->options.size() == 2);   // the second one's list is old: it is asked again
    CHECK(two.pick(0).ok);                                                               // "Lane 3" is taken now: it decides again, with the current Landscapes (1 and 4)
    CHECK(two.pendingChoice() && two.pendingChoice()->options.size() == 2 && two.player(0).lanes[1].creature);
    CHECK(two.pick(1).ok && two.player(0).lanes[3].creature && !two.player(0).lanes[1].creature && !two.pendingChoice());
}

void lgTiredCheck(int id, const std::string& name, int cost, int atk, int def) {
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCreature(id, name, LandscapeType::BluePlains, cost, atk, def)};
    CHECK(g.playCard(0, 0).ok && g.player(0).lanes[0].exhausted);                       // "enters play exhausted"
    CHECK(g.endTurn().ok && g.activePlayer() == 1 && g.player(1).hp == 25);              // so it does not fight
    CHECK(g.endTurn().ok && g.activePlayer() == 0 && g.player(0).lanes[0].exhausted);    // "does not ready at the start of your turn"
    lgPut(g, 0, 2, creature(1, "Plain", LandscapeType::Cornfield, 0, 1, 5));
    lgLane(g, 0, 2).exhausted = true;
    CHECK(g.endTurn().ok && g.endTurn().ok && g.activePlayer() == 0);
    CHECK(g.player(0).lanes[0].exhausted && !g.player(0).lanes[2].exhausted && g.player(1).hp == 25);   // turn after turn; other Creatures do ready
    CHECK(g.endTurn().ok && g.activePlayer() == 1);
    // "Whenever it changes Lanes, ready it."
    ScriptAccess x(g);
    x.moveCreature(0, 0, 3);
    CHECK(!g.player(0).lanes[3].exhausted && g.player(0).lanes[3].creature->id == id);
    // being ready, it is not made exhausted again at the start of the next turn
    CHECK(g.endTurn().ok && g.activePlayer() == 0 && !g.player(0).lanes[3].exhausted);
    // exhausted again (it fought): it stays so, turn after turn
    lgLane(g, 0, 3).exhausted = true;
    CHECK(g.endTurn().ok && g.endTurn().ok && g.activePlayer() == 0 && g.player(0).lanes[3].exhausted);
    // a Floop-ed state is kept too
    lgLane(g, 0, 3).flooped = true;
    CHECK(g.endTurn().ok && g.endTurn().ok && g.player(0).lanes[3].exhausted && g.player(0).lanes[3].flooped);
    // changing Lane for another player (control changes) readies it too
    ScriptAccess y(g);
    y.moveCreatureTo(0, 3, 1, 1);
    CHECK(g.player(1).lanes[1].creature && !g.player(1).lanes[1].exhausted && !g.player(1).lanes[1].flooped);
    // the Creature that replaces it is not affected
    Game r = mixedGame(kAllBlue, kAllCorn);
    lgPut(r, 0, 0, lgCreature(id, name, LandscapeType::BluePlains, cost, atk, def));
    r.mutablePlayerForTests(0).hand = {creature(1, "Fresh", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(r.playCard(0, 0).ok && !r.player(0).lanes[0].exhausted);
}

void testLgExhaustedCreatures() {
    lgTiredCheck(237, "Fatigued Librarian", 1, 3, 4);
    lgTiredCheck(239, "Weakened Warrior", 2, 5, 6);
}

// ---------------------------------------------------------------- Spells

void testLgRockOut() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCard(244, "Rock Out!", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->options.size() == 8);
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && !bot.player(0).lanes[0].faceDown);                // the bot flips an opponent's Landscape
    CHECK(g.pick(5).ok && g.player(1).lanes[1].faceDown && lgLane(g, 1, 1).landscapeTags["faceDownUntil"] == 1);   // A0 A1 A2 A3 B0 [B1]
    // "until the start of your next turn"
    CHECK(g.endTurn().ok && g.activePlayer() == 1 && g.player(1).lanes[1].faceDown);   // still face down during the opponent's turn
    CHECK(g.endTurn().ok && g.activePlayer() == 0 && !g.player(1).lanes[1].faceDown);
    CHECK(g.player(1).lanes[1].landscapeTags.count("faceDownUntil") == 0);
    // my own Landscape too; a face down Landscape cannot be chosen again
    Game o = mixedGame(kAllCorn, kAllCorn);
    for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) if (!(s == 0 && i == 2)) lgLane(o, s, i).faceDown = true;
    o.mutablePlayerForTests(0).hand = {lgCard(244, "Rock Out!", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(o.playCard(0, 0).ok && !o.pendingChoice() && o.player(0).lanes[2].faceDown);   // the only face up Landscape: no decision
    CHECK(o.player(0).discard.size() == 1);
    // nothing face up: it does nothing
    Game n = mixedGame(kAllCorn, kAllCorn);
    for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) lgLane(n, s, i).faceDown = true;
    n.mutablePlayerForTests(0).hand = {lgCard(244, "Rock Out!", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(n.playCard(0, 0).ok && !n.pendingChoice());
    // it is free (cost 0)
    CHECK(g.actionsLeft() == 2);
}

void testLgAmaizingAvalanche() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    lgPut(g, 0, 0, creature(1, "A", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 0, 2, creature(2, "B", LandscapeType::Cornfield, 0, 2, 5));
    lgPut(g, 1, 0, creature(3, "Theirs", LandscapeType::Cornfield, 0, 2, 5));
    lgLane(g, 0, 3).faceDown = true;
    lgLane(g, 1, 1).faceDown = true;
    lgLane(g, 1, 3).faceDown = true;
    g.mutablePlayerForTests(0).hand = {lgCard(245, "Amaizing Avalanche", CardType::Spell, LandscapeType::Cornfield, 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveAttack(0, 0) == 4 && g.effectiveAttack(0, 2) == 5 && g.effectiveAttack(1, 0) == 2);   // +1 per facedown Landscape in play (3), only mine
    CHECK(g.endTurn().ok && g.effectiveAttack(0, 0) == 1);                                                 // "this turn"
    // nothing face down: no bonus
    Game n = mixedGame(kAllCorn, kAllCorn);
    lgPut(n, 0, 0, creature(1, "A", LandscapeType::Cornfield, 0, 1, 5));
    n.mutablePlayerForTests(0).hand = {lgCard(245, "Amaizing Avalanche", CardType::Spell, LandscapeType::Cornfield, 1)};
    CHECK(n.playCard(0, 0).ok && n.effectiveAttack(0, 0) == 1);
}

void testLgQuickPickMeUp() {
    Game g = mixedGame(kLgSandy, kAllCorn);
    lgPut(g, 0, 0, creature(1, "Cost2", LandscapeType::Cornfield, 2, 2, 5));
    lgPut(g, 1, 0, creature(2, "Theirs", LandscapeType::Cornfield, 2, 2, 5));
    g.mutablePlayerForTests(0).hand = {lgCard(248, "Quick Pick Me Up", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(!g.playCard(0, 0, lgCreatureTarget(1, 0)).ok);                                 // only a Creature I control
    CHECK(!g.playCard(0, 0).ok);
    CHECK(g.playCard(0, 0, lgCreatureTarget(0, 0)).ok);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 1);
    CHECK(g.actionsLeft() == 2 - 1 + 2);                                                 // the spell cost 1, then +2 (its cost)
    // cost 0: no actions
    Game z = mixedGame(kLgSandy, kAllCorn);
    lgPut(z, 0, 0, creature(1, "Free", LandscapeType::Cornfield, 0, 2, 5));
    z.mutablePlayerForTests(0).hand = {lgCard(248, "Quick Pick Me Up", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(z.playCard(0, 0, lgCreatureTarget(0, 0)).ok && z.actionsLeft() == 1 && z.player(0).hand.size() == 1);
    // the damage on it goes away with the card
    Game d = mixedGame(kLgSandy, kAllCorn);
    lgPut(d, 0, 0, creature(1, "Hurt", LandscapeType::Cornfield, 1, 2, 5));
    lgLane(d, 0, 0).damage = 3;
    d.mutablePlayerForTests(0).hand = {lgCard(248, "Quick Pick Me Up", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(d.playCard(0, 0, lgCreatureTarget(0, 0)).ok && d.actionsLeft() == 2);
    // the card goes to its OWNER's hand: a Creature of mine that the opponent controls cannot be chosen (not "you control")
}

void testLgSnowblowerAndSnowvalanche() {
    Game g = mixedGame(kLgIcy, kAllCorn);
    g.mutablePlayerForTests(0).hand = {lgCard(249, "Snowblower", CardType::Spell, LandscapeType::IcyLands, 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->options.size() == 4 && !g.pendingChoice()->optional);
    Game bot = g;
    CHECK(botResolveChoice(bot, 0));
    int frozen = 0;
    for (int s = 0; s < 2; ++s) for (int i = 0; i < 4; ++i) frozen += bot.player(s).lanes[static_cast<std::size_t>(i)].frozen ? 1 : 0;
    CHECK(frozen == 2);                                                                  // both Landscapes of the chosen Lane
    CHECK(g.pick(2).ok);
    CHECK(g.player(0).lanes[2].frozen && g.player(1).lanes[2].frozen);
    for (const int i : {0, 1, 3}) CHECK(!g.player(0).lanes[static_cast<std::size_t>(i)].frozen && !g.player(1).lanes[static_cast<std::size_t>(i)].frozen);
    // a Lane that is already half frozen
    Game h = mixedGame(kLgIcy, kAllCorn);
    lgLane(h, 1, 0).frozen = true;
    h.mutablePlayerForTests(0).hand = {lgCard(249, "Snowblower", CardType::Spell, LandscapeType::IcyLands, 1)};
    CHECK(h.playCard(0, 0).ok && h.pick(0).ok && h.player(0).lanes[0].frozen && h.player(1).lanes[0].frozen);

    // Snowvalanche: "Deal 2 damage to each opposing Creature on a frozen Landscape."
    Game v = mixedGame(kLgIcy, kAllCorn);
    lgPut(v, 1, 0, creature(1, "Frozen", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(v, 1, 1, creature(2, "Warm", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(v, 1, 2, creature(3, "FrozenWeak", LandscapeType::Cornfield, 0, 1, 2));
    lgPut(v, 0, 0, creature(4, "MineFrozen", LandscapeType::Cornfield, 0, 1, 5));
    lgLane(v, 1, 0).frozen = true;
    lgLane(v, 1, 2).frozen = true;
    lgLane(v, 0, 0).frozen = true;                                                       // my own frozen Landscape: my Creature is not opposing
    lgLane(v, 0, 3).frozen = true;                                                       // frozen Landscape of mine facing an opposing Creature: does not count
    lgPut(v, 1, 3, creature(5, "FacingMyFrozen", LandscapeType::Cornfield, 0, 1, 5));
    v.mutablePlayerForTests(0).hand = {lgCard(250, "Snowvalanche", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(v.playCard(0, 0).ok);
    CHECK(v.player(1).lanes[0].damage == 2 && v.player(1).lanes[1].damage == 0 && !v.player(1).lanes[2].creature);   // FrozenWeak dies
    CHECK(v.player(0).lanes[0].damage == 0 && v.player(1).lanes[3].damage == 0);
    CHECK(v.actionsLeft() == 2);                                                          // cost 0
}

void testLgTappedOut() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    lgPut(g, 0, 0, creature(1, "Target", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 0, 1, creature(2, "Tired1", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 0, 2, creature(3, "Tired2", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 1, 0, creature(4, "TheirTired", LandscapeType::Cornfield, 0, 1, 5));
    lgLane(g, 0, 1).exhausted = true;
    lgLane(g, 0, 2).exhausted = true;
    lgLane(g, 1, 0).exhausted = true;
    g.mutablePlayerForTests(0).hand = {lgCard(253, "Tapped Out", CardType::Spell, LandscapeType::BluePlains, 1)};
    CHECK(!g.playCard(0, 0, lgCreatureTarget(1, 0)).ok);                                 // a Creature I control
    CHECK(g.playCard(0, 0, lgCreatureTarget(0, 0)).ok);
    CHECK(g.effectiveAttack(0, 0) == 1 + 2 * 2 && g.effectiveAttack(0, 1) == 1);          // +2 per exhausted Creature of MINE (2)
    CHECK(g.endTurn().ok && g.effectiveAttack(0, 0) == 1);                                // this turn only
    // the target counts itself when it is exhausted; none exhausted: +0
    Game h = mixedGame(kAllBlue, kAllCorn);
    lgPut(h, 0, 0, creature(1, "Target", LandscapeType::Cornfield, 0, 1, 5));
    h.mutablePlayerForTests(0).hand = {lgCard(253, "Tapped Out", CardType::Spell, LandscapeType::BluePlains, 1), lgCard(253, "Tapped Out", CardType::Spell, LandscapeType::BluePlains, 1)};
    CHECK(h.playCard(0, 0, lgCreatureTarget(0, 0)).ok && h.effectiveAttack(0, 0) == 1);
    lgLane(h, 0, 0).exhausted = true;
    h.mutablePlayerForTests(0).hand = {lgCard(253, "Tapped Out", CardType::Spell, LandscapeType::BluePlains, 1)};
    h.actionsLeft();
    CHECK(h.playCard(0, 0, lgCreatureTarget(0, 0)).ok && h.effectiveAttack(0, 0) == 3);
}

void testLgMagenapping() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hp = 15;
    lgPut(g, 0, 0, creature(1, "Mine", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 1, 2, creature(2, "Stolen", LandscapeType::Cornfield, 0, 3, 5));
    g.mutablePlayerForTests(0).hand = {lgCard(254, "Magenapping", CardType::Spell, LandscapeType::BluePlains, 2)};
    CHECK(!g.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(0, 0)}).ok);    // not an EMPTY Landscape
    CHECK(!g.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(1, 3)}).ok);    // not a Landscape I control
    CHECK(g.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(0, 3)}).ok);
    CHECK(!g.player(1).lanes[2].creature && g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->id == 2 && g.player(0).lanes[3].creature->owner == 1);
    CHECK(g.actionsLeft() == 0);
    // the stolen Creature is controlled by me now: it fights for me, and goes to its owner's discard pile when destroyed
    ScriptAccess x(g);
    x.destroyCreature(0, 3);
    CHECK(g.player(1).discard.size() == 1 && g.player(0).discard.size() == 1);                           // it goes to its OWNER's discard pile (the spell itself is in mine)
    // more than 15 hit points
    Game h = mixedGame(kAllBlue, kAllCorn);
    h.mutablePlayerForTests(0).hp = 16;
    lgPut(h, 1, 2, creature(2, "Stolen", LandscapeType::Cornfield, 0, 3, 5));
    h.mutablePlayerForTests(0).hand = {lgCard(254, "Magenapping", CardType::Spell, LandscapeType::BluePlains, 2)};
    const ActionResult hp = h.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(0, 3)});
    CHECK(!hp.ok && hp.message.find("15") != std::string::npos);
    h.mutablePlayerForTests(0).hp = 15;
    CHECK(h.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(0, 3)}).ok);      // exactly 15 and no Creature: allowed
    // more than 1 Creature
    Game m = mixedGame(kAllBlue, kAllCorn);
    m.mutablePlayerForTests(0).hp = 10;
    lgPut(m, 0, 0, creature(1, "One", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(m, 0, 1, creature(3, "Two", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(m, 1, 2, creature(2, "Stolen", LandscapeType::Cornfield, 0, 3, 5));
    m.mutablePlayerForTests(0).hand = {lgCard(254, "Magenapping", CardType::Spell, LandscapeType::BluePlains, 2)};
    const ActionResult many = m.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(0, 3)});
    CHECK(!many.ok && many.message.find("1 Criatura") != std::string::npos);
    m.mutablePlayerForTests(0).lanes[1].creature.reset();
    CHECK(m.playCardWithTargets(0, 0, {lgCreatureTarget(1, 2), lgLandscapeTarget(0, 3)}).ok);
    // my own Creature to another empty Landscape of mine
    Game s = mixedGame(kAllBlue, kAllCorn);
    s.mutablePlayerForTests(0).hp = 15;
    lgPut(s, 0, 0, creature(1, "One", LandscapeType::Cornfield, 0, 1, 5));
    s.mutablePlayerForTests(0).hand = {lgCard(254, "Magenapping", CardType::Spell, LandscapeType::BluePlains, 2)};
    CHECK(s.playCardWithTargets(0, 0, {lgCreatureTarget(0, 0), lgLandscapeTarget(0, 2)}).ok && !s.player(0).lanes[0].creature && s.player(0).lanes[2].creature);
    // no Creature in play, or no empty Landscape: cannot be played
    Game e = mixedGame(kAllBlue, kAllCorn);
    e.mutablePlayerForTests(0).hand = {lgCard(254, "Magenapping", CardType::Spell, LandscapeType::BluePlains, 2)};
    CHECK(!e.canPlay(0, 0).ok);
}

void testLgFreeFall() {
    Game g = mixedGame(kLgSandy, kAllCorn);
    lgPut(g, 0, 3, creature(9, "Old", LandscapeType::Cornfield, 0, 1, 5));              // entered earlier (not this turn)
    g.mutablePlayerForTests(0).hand = {creature(1, "New1", LandscapeType::Cornfield, 0, 1, 5), creature(2, "New2", LandscapeType::Cornfield, 0, 2, 5),
                                       lgCard(255, "Free Fall", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(g.playCard(0, 0).ok && g.playCard(0, 1).ok);
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.effectiveAttack(0, 0) == 1 + 2 && g.effectiveAttack(0, 1) == 2 + 2 && g.effectiveAttack(0, 3) == 1 + 2);   // +1 ATK for each Creature that entered (2)
    // Creatures of the opponent that entered this turn count too (the counter is for the whole match)
    Game h = mixedGame(kLgSandy, kAllCorn);
    h.mutablePlayerForTests(0).hand = {creature(1, "New1", LandscapeType::Cornfield, 0, 1, 5), lgCard(255, "Free Fall", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(h.playCard(0, 0).ok && h.playCard(0, 1).ok && h.effectiveAttack(0, 0) == 2);
    // the count restarts every turn
    Game t = mixedGame(kLgSandy, kAllCorn);
    t.mutablePlayerForTests(0).hand = {creature(1, "New1", LandscapeType::Cornfield, 0, 1, 5)};
    CHECK(t.playCard(0, 0).ok);
    lgLane(t, 0, 0).exhausted = true;
    CHECK(t.endTurn().ok && t.endTurn().ok && t.activePlayer() == 0);
    t.mutablePlayerForTests(0).hand = {lgCard(255, "Free Fall", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(t.playCard(0, 0).ok && t.effectiveAttack(0, 0) == 1);                           // nothing entered this turn
    // a free play (not from the hand) counts as entering play as well
    Game none = mixedGame(kLgSandy, kAllCorn);
    lgPut(none, 0, 0, creature(1, "Old", LandscapeType::Cornfield, 0, 1, 5));
    none.mutablePlayerForTests(0).hand = {lgCard(255, "Free Fall", CardType::Spell, LandscapeType::SandyLands, 1)};
    CHECK(none.playCard(0, 0).ok && none.effectiveAttack(0, 0) == 1);
}

void testLgCuteOverload() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    for (int i = 0; i < 3; ++i) lgPut(g, 0, i, creature(10 + i, "C" + std::to_string(i), LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 1, 0, creature(20, "Theirs", LandscapeType::Cornfield, 0, 1, 5));
    g.mutablePlayerForTests(0).hand = {lgCard(256, "Cute Overload", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->optional && g.pendingChoice()->options.size() == 3);   // only MY Creatures
    CHECK(g.pick(0).ok);                                                                  // destroy C0
    CHECK(!g.player(0).lanes[0].creature && g.pendingChoice() && g.pendingChoice()->options.size() == 2 && g.player(0).hand.empty());
    CHECK(g.pick(1).ok);                                                                  // destroy C2 (the second option)
    CHECK(!g.player(0).lanes[2].creature && g.player(0).lanes[1].creature && g.pendingChoice() && g.pendingChoice()->options.size() == 1);
    CHECK(g.declineChoice().ok && !g.pendingChoice());                                    // "any number": stop
    CHECK(g.player(0).hand.size() == 2 && g.player(1).lanes[0].creature);                 // one card for each Creature destroyed
    // all of them
    Game a = mixedGame(kAllCorn, kAllCorn);
    for (int i = 0; i < 2; ++i) lgPut(a, 0, i, creature(10 + i, "C", LandscapeType::Cornfield, 0, 1, 5));
    a.mutablePlayerForTests(0).hand = {lgCard(256, "Cute Overload", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(a.playCard(0, 0).ok && a.pick(0).ok && a.pick(0).ok);
    CHECK(!a.pendingChoice() && a.player(0).hand.size() == 2 && !a.player(0).lanes[0].creature && !a.player(0).lanes[1].creature);
    // none
    Game z = mixedGame(kAllCorn, kAllCorn);
    lgPut(z, 0, 0, creature(10, "C", LandscapeType::Cornfield, 0, 1, 5));
    z.mutablePlayerForTests(0).hand = {lgCard(256, "Cute Overload", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(z.playCard(0, 0).ok && z.declineChoice().ok && z.player(0).lanes[0].creature && z.player(0).hand.empty());
    // no Creature at all
    Game e = mixedGame(kAllCorn, kAllCorn);
    e.mutablePlayerForTests(0).hand = {lgCard(256, "Cute Overload", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(e.playCard(0, 0).ok && !e.pendingChoice() && e.player(0).hand.empty());
    // the deck can run out: draw what is there
    Game d = mixedGame(kAllCorn, kAllCorn);
    lgPut(d, 0, 0, creature(10, "C", LandscapeType::Cornfield, 0, 1, 5));
    d.mutablePlayerForTests(0).deck.clear();
    d.mutablePlayerForTests(0).hand = {lgCard(256, "Cute Overload", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(d.playCard(0, 0).ok && d.pick(0).ok && !d.pendingChoice() && d.player(0).hand.empty());
    // the bot answers it without getting stuck
    Game b = mixedGame(kAllCorn, kAllCorn);
    for (int i = 0; i < 3; ++i) lgPut(b, 0, i, creature(10 + i, "C", LandscapeType::Cornfield, 0, 1, 5));
    b.mutablePlayerForTests(0).hand = {lgCard(256, "Cute Overload", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(b.playCard(0, 0).ok);
    CHECK(lgBotAnswers(b, 0) >= 1 && !b.pendingChoice());
}

// ---------------------------------------------------------------- Buildings

void testLgSinkholeAndSilo() {
    // Sinkhole: "FLOOP and discard a card >>> Flip target Landscape in this Lane face down until the start of your next turn."
    Game g = mixedGame(kAllCorn, kAllCorn);
    lgPutBuilding(g, 0, 1, lgCard(257, "Sinkhole", CardType::Building, LandscapeType::Cornfield, 2));
    CHECK(!g.canActivate(1, true).ok);                                                   // opening turn: no Floop
    lgSecondTurn(g);
    lgPutBuilding(g, 0, 1, lgCard(257, "Sinkhole", CardType::Building, LandscapeType::Cornfield, 2));
    CHECK(!g.canActivate(1, true).ok);                                                   // nothing to discard
    g.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1), creature(2, "Y", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(g.canActivate(1, true).ok && g.activate(1, true).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->options.size() == 2);   // the two Landscapes of this Lane
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && bot.player(1).lanes[1].faceDown && !bot.player(0).lanes[1].faceDown);
    CHECK(g.pick(0).ok && g.player(0).lanes[1].faceDown);                                // my own Landscape is a legal target
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Discard);
    CHECK(g.chooseDiscard(0).ok && g.player(0).hand.size() == 1 && g.player(0).discard.size() == 1);
    CHECK(g.player(0).lanes[1].buildingFlooped && !g.canActivate(1, true).ok);
    // until the start of MY next turn
    CHECK(g.endTurn().ok && g.activePlayer() == 1 && g.player(0).lanes[1].faceDown);
    CHECK(g.endTurn().ok && g.activePlayer() == 0 && !g.player(0).lanes[1].faceDown);
    // both Landscapes of the Lane already face down: nothing to flip
    lgLane(g, 0, 1).faceDown = true;
    lgLane(g, 1, 1).faceDown = true;
    g.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(!g.canActivate(1, true).ok);
    // opposing Landscape, one candidate: no decision
    lgLane(g, 1, 1).faceDown = false;
    CHECK(g.canActivate(1, true).ok && g.activate(1, true).ok && g.player(1).lanes[1].faceDown && g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Discard);

    // Silo of Freedom: "Discard a card >>> Your Landscape in this Lane loses its type and becomes the type of your choice (except face down) until the
    // start of your next turn."
    Game s = mixedGame(kAllCorn, kAllCorn);
    lgPutBuilding(s, 0, 2, lgCard(258, "Silo of Freedom", CardType::Building, LandscapeType::Cornfield, 1));
    CHECK(!s.canActivate(2, true).ok);                                                   // no card to discard
    s.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1), creature(2, "Y", LandscapeType::Cornfield, 0, 1, 1),
                                       creature(3, "Z", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(s.canActivate(2, true).ok && s.activate(2, true).ok);                          // not a Floop: usable on the opening turn
    CHECK(s.pendingChoice() && s.pendingChoice()->kind == PendingChoice::Kind::Pick && s.pendingChoice()->options.size() == 7 && !s.pendingChoice()->optional);
    CHECK(s.pick(5).ok);                                                                 // IcyLands (BluePlains, Cornfield, UselessSwamp, SandyLands, NiceLands, IcyLands, LavaFlats)
    CHECK(s.player(0).landscapes[2] == LandscapeType::IcyLands && s.player(0).landscapes[1] == LandscapeType::Cornfield && s.player(1).landscapes[2] == LandscapeType::Cornfield);
    CHECK(s.pendingChoice() && s.pendingChoice()->kind == PendingChoice::Kind::Discard && s.chooseDiscard(0).ok);
    CHECK(s.actionsLeft() == 2);
    // the new type is what counts for playing cards: a 1-cost IcyLands Creature can be played now
    s.mutablePlayerForTests(0).hand = {lgCreature(233, "Icy Commando", LandscapeType::IcyLands, 1, 1, 7)};
    CHECK(s.canPlay(0, 0).ok);
    // a second use in the same turn keeps the ORIGINAL type to restore
    s.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(s.activate(2, true).ok && s.pick(3).ok && s.chooseDiscard(0).ok);
    CHECK(s.player(0).landscapes[2] == LandscapeType::SandyLands);
    CHECK(s.endTurn().ok && s.activePlayer() == 1 && s.player(0).landscapes[2] == LandscapeType::SandyLands);
    CHECK(s.endTurn().ok && s.activePlayer() == 0 && s.player(0).landscapes[2] == LandscapeType::Cornfield);   // restored at the start of my next turn
    CHECK(s.player(0).lanes[2].landscapeTags.empty());
    // the bot picks the type of the cards it holds
    Game b = mixedGame(kAllCorn, kAllCorn);
    lgPutBuilding(b, 0, 0, lgCard(258, "Silo of Freedom", CardType::Building, LandscapeType::Cornfield, 1));
    b.mutablePlayerForTests(0).hand = {creature(1, "X", LandscapeType::Cornfield, 0, 1, 1), creature(2, "Y", LandscapeType::LavaFlats, 2, 1, 1), creature(3, "Z", LandscapeType::LavaFlats, 2, 1, 1)};
    CHECK(b.activate(0, true).ok && botResolveChoice(b, 0) && b.player(0).landscapes[0] == LandscapeType::LavaFlats);
}

void testLgFloatingIcePalaceAndSnowTrainingCamp() {
    Game g = mixedGame(kLgIcy, kAllCorn);
    lgPutBuilding(g, 0, 0, lgCard(260, "Floating Ice Palace", CardType::Building, LandscapeType::IcyLands, 2));
    lgPut(g, 0, 0, creature(1, "Mine", LandscapeType::Cornfield, 0, 2, 5));
    lgPut(g, 0, 1, creature(2, "Other", LandscapeType::Cornfield, 0, 2, 5));
    lgPut(g, 1, 0, creature(3, "Theirs", LandscapeType::Cornfield, 0, 2, 5));
    CHECK(g.effectiveAttack(0, 0) == 2);
    lgLane(g, 0, 1).frozen = true;
    lgLane(g, 1, 3).frozen = true;
    CHECK(g.effectiveAttack(0, 0) == 4 && g.effectiveAttack(0, 1) == 2 && g.effectiveAttack(1, 0) == 2);   // "your Creature in this Lane", all frozen Landscapes
    CHECK(g.endTurn().ok && g.activePlayer() == 1 && g.effectiveAttack(0, 0) == 2);                          // only during MY turn
    CHECK(g.endTurn().ok && g.activePlayer() == 0 && g.effectiveAttack(0, 0) == 4);
    // no Creature of mine in that Lane
    Game e = mixedGame(kLgIcy, kAllCorn);
    lgPutBuilding(e, 0, 0, lgCard(260, "Floating Ice Palace", CardType::Building, LandscapeType::IcyLands, 2));
    lgPut(e, 1, 0, creature(3, "Theirs", LandscapeType::Cornfield, 0, 2, 5));
    lgLane(e, 0, 2).frozen = true;
    CHECK(e.effectiveAttack(1, 0) == 2);

    // Snow Training Camp
    Game c = mixedGame(kAllCorn, kAllCorn);
    lgPutBuilding(c, 0, 1, lgCard(261, "Snow Training Camp", CardType::Building, LandscapeType::Rainbow, 0));
    CHECK(!c.canActivate(1, true).ok);                                                   // FLOOP: not on the opening turn
    lgSecondTurn(c);
    lgPutBuilding(c, 0, 1, lgCard(261, "Snow Training Camp", CardType::Building, LandscapeType::Rainbow, 0));
    lgPutBuilding(c, 0, 3, lgCard(261, "Snow Training Camp", CardType::Building, LandscapeType::Rainbow, 0));
    CHECK(c.canActivate(1, true).ok && c.activate(1, true).ok);
    CHECK(c.player(0).lanes[1].frozen && c.player(1).lanes[1].frozen && !c.player(0).lanes[0].frozen && !c.player(1).lanes[3].frozen);
    CHECK(!c.canActivate(3, true).ok);                                                   // "May only be used if no frozen tokens are in play"
    CHECK(!c.canActivate(1, true).ok);
    lgLane(c, 0, 1).frozen = false;
    CHECK(!c.canActivate(3, true).ok);                                                   // the opponent's frozen token counts too
    lgLane(c, 1, 1).frozen = false;
    CHECK(c.canActivate(3, true).ok);
    lgLane(c, 1, 0).frozen = true;                                                       // any token in play, even a far one
    CHECK(!c.canActivate(3, true).ok);
}

void testLgFancySpa() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(g);
    lgPutBuilding(g, 0, 1, lgCard(262, "Fancy Spa", CardType::Building, LandscapeType::BluePlains, 1));
    lgPut(g, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 0, 1, 5));
    CHECK(g.startFight().ok && g.player(0).hand.empty());                                 // the Creature is ready: nothing
    Game e = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(e);
    lgPutBuilding(e, 0, 1, lgCard(262, "Fancy Spa", CardType::Building, LandscapeType::BluePlains, 1));
    lgPut(e, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(e, 0, 2, creature(2, "Neighbour", LandscapeType::Cornfield, 0, 1, 5));
    lgLane(e, 0, 1).exhausted = true;
    lgLane(e, 0, 2).exhausted = true;
    const std::size_t deck = e.player(0).deck.size();
    CHECK(e.startFight().ok && e.player(0).hand.size() == 1 && e.player(0).deck.size() == deck - 1);   // an exhausted Creature in THIS Lane: draw a card
    // a Creature of the opponent in this Lane does not count, nor does an empty Lane
    Game o = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(o);
    lgPutBuilding(o, 0, 1, lgCard(262, "Fancy Spa", CardType::Building, LandscapeType::BluePlains, 1));
    lgPut(o, 1, 1, creature(1, "Theirs", LandscapeType::Cornfield, 0, 1, 5));
    lgLane(o, 1, 1).exhausted = true;
    CHECK(o.startFight().ok && o.player(0).hand.empty());
    // the opponent's Fight Phase does not make me draw
    Game t = mixedGame(kAllBlue, kAllCorn);
    lgPutBuilding(t, 0, 1, lgCard(262, "Fancy Spa", CardType::Building, LandscapeType::BluePlains, 1));
    lgPut(t, 0, 1, creature(1, "Mine", LandscapeType::Cornfield, 0, 1, 5));
    lgLane(t, 0, 1).exhausted = true;
    CHECK(t.endTurn().ok && t.activePlayer() == 1);                                       // the opening turn has no Fight Phase
    t.mutablePlayerForTests(0).hand.clear();
    CHECK(t.startFight().ok && t.player(0).hand.size() == 1);
}

void testLgWearyTradingPost() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    lgPutBuilding(g, 0, 2, lgCard(263, "Weary Trading Post", CardType::Building, LandscapeType::Rainbow, 0));
    CHECK(!g.canActivate(2, true).ok);                                                   // FLOOP: not on the opening turn
    lgSecondTurn(g);
    lgPutBuilding(g, 0, 2, lgCard(263, "Weary Trading Post", CardType::Building, LandscapeType::Rainbow, 0));
    CHECK(!g.canActivate(2, true).ok);                                                   // no exhausted Creature
    lgPut(g, 0, 0, creature(1, "Ready", LandscapeType::Cornfield, 0, 1, 5));
    CHECK(!g.canActivate(2, true).ok);                                                   // a ready Creature does not count
    lgPut(g, 0, 1, creature(2, "Tired", LandscapeType::Cornfield, 0, 3, 5));
    lgLane(g, 0, 1).exhausted = true;
    lgLane(g, 0, 1).damage = 2;
    CHECK(g.canActivate(2, true).ok && g.activate(2, true).ok);                          // one candidate: no decision
    CHECK(!g.player(0).lanes[1].creature && g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 2);
    CHECK(g.player(0).lanes[2].exhausted && g.player(0).lanes[2].damage == 2);            // it arrives with its state
    CHECK(g.player(0).lanes[0].creature->id == 1 && g.player(0).lanes[2].buildingFlooped);
    CHECK(!g.canActivate(2, true).ok);
    // two candidates: choose
    Game h = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(h);
    lgPutBuilding(h, 0, 3, lgCard(263, "Weary Trading Post", CardType::Building, LandscapeType::Rainbow, 0));
    lgPut(h, 0, 0, creature(1, "T1", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(h, 0, 1, creature(2, "T2", LandscapeType::Cornfield, 0, 4, 5));
    lgLane(h, 0, 0).exhausted = true;
    lgLane(h, 0, 1).exhausted = true;
    CHECK(h.activate(3, true).ok && h.pendingChoice() && h.pendingChoice()->options.size() == 2 && !h.pendingChoice()->optional);
    Game bot = h;
    CHECK(botResolveChoice(bot, 0) && bot.player(0).lanes[3].creature && bot.player(0).lanes[3].creature->id == 2);   // the bot moves the strongest
    CHECK(h.pick(0).ok && h.player(0).lanes[3].creature->id == 1 && !h.player(0).lanes[0].creature && h.player(0).lanes[1].creature);
    // "(if empty)": a Landscape with a Creature on it
    Game f = mixedGame(kAllBlue, kAllCorn);
    lgSecondTurn(f);
    lgPutBuilding(f, 0, 0, lgCard(263, "Weary Trading Post", CardType::Building, LandscapeType::Rainbow, 0));
    lgPut(f, 0, 0, creature(1, "Here", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(f, 0, 1, creature(2, "Tired", LandscapeType::Cornfield, 0, 3, 5));
    lgLane(f, 0, 1).exhausted = true;
    CHECK(!f.canActivate(0, true).ok);
}

void testLgLunchpad() {
    Game g = mixedGame(kLgSandy, kAllCorn);
    lgPutBuilding(g, 0, 1, lgCard(264, "Lunchpad", CardType::Building, LandscapeType::SandyLands, 2));
    g.mutablePlayerForTests(0).hand = {creature(1, "A", LandscapeType::Cornfield, 0, 1, 5), creature(2, "B", LandscapeType::Cornfield, 0, 1, 5), creature(3, "C", LandscapeType::Cornfield, 0, 1, 5),
                                       creature(4, "D", LandscapeType::Cornfield, 0, 1, 5)};
    CHECK(g.playCard(0, 1).ok);                                                           // entered onto the Landscape of this Lane
    CHECK(g.playCard(0, 1).ok);                                                           // replacing: a second Creature that entered there
    CHECK(g.playCard(0, 2).ok);                                                           // another Lane: does not count
    CHECK(!g.canActivate(1, true).ok);                                                   // FLOOP: not on the opening turn
    // next turn the Creatures of this turn do not count anymore
    CHECK(g.endTurn().ok && g.endTurn().ok && g.activePlayer() == 0 && g.turnNumber() == 3);
    CHECK(!g.canActivate(1, true).ok);                                                   // nothing entered this turn
    g.mutablePlayerForTests(0).hand = {creature(1, "A", LandscapeType::Cornfield, 0, 1, 5), creature(2, "B", LandscapeType::Cornfield, 0, 1, 5), creature(3, "C", LandscapeType::Cornfield, 0, 1, 5)};
    lgLane(g, 0, 1).creature.reset();
    CHECK(g.playCard(0, 1).ok && g.playCard(0, 1).ok && g.playCard(0, 3).ok);
    g.mutablePlayerForTests(0).hand.clear();
    const std::size_t deck = g.player(0).deck.size();
    CHECK(g.canActivate(1, true).ok && g.activate(1, true).ok);
    CHECK(g.player(0).hand.size() == 2 && g.player(0).deck.size() == deck - 2);           // a card for each Creature that entered onto THIS Lane's Landscape (2)
    CHECK(g.player(0).lanes[1].buildingFlooped && !g.canActivate(1, true).ok);
    // a Creature that entered onto the opponent's Landscape of this Lane does not count
    Game o = mixedGame(kLgSandy, kAllCorn);
    lgSecondTurn(o);
    lgPutBuilding(o, 0, 1, lgCard(264, "Lunchpad", CardType::Building, LandscapeType::SandyLands, 2));
    o.mutablePlayerForTests(0).hand = {lgCreature(224, "Static Parrotrooper", LandscapeType::Rainbow, 0, 0, 6)};
    CHECK(o.playCard(0, 1).ok && o.pendingChoice() && o.pick(0).ok);                     // it entered onto my Landscape of Lane 2, then moved to Lane 1
    CHECK(o.canActivate(1, true).ok);                                                    // it still "entered play onto" this Landscape
    CHECK(o.activate(1, true).ok && o.player(0).hand.size() == 1);
}

// ---------------------------------------------------------------- the engine pieces the cards rely on, and the bot

void testLgEngineSupport() {
    // control follows the Landscape: damage, tokens and tags travel; the events say where
    Game g = mixedGame(kAllBlue, kAllCorn);
    lgPut(g, 0, 0, creature(1, "Mine", LandscapeType::Cornfield, 0, 2, 8));
    lgLane(g, 0, 0).damage = 3;
    lgLane(g, 0, 0).attackTokens = 2;
    lgLane(g, 0, 0).tags["burn"] = 1;
    lgLane(g, 0, 0).exhausted = true;
    ScriptAccess x(g);
    x.moveCreatureTo(0, 0, 1, 2);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).lanes[0].damage == 0 && g.player(0).lanes[0].attackTokens == 0 && g.player(0).lanes[0].tags.empty() && !g.player(0).lanes[0].exhausted);
    CHECK(g.player(1).lanes[2].creature && g.player(1).lanes[2].damage == 3 && g.player(1).lanes[2].attackTokens == 2 && lgLane(g, 1, 2).tags["burn"] == 1 && g.player(1).lanes[2].exhausted);
    x.moveCreatureTo(1, 2, 1, 2);                                                         // nowhere to go: nothing happens
    x.moveCreatureTo(1, 2, 0, 9);
    CHECK(g.player(1).lanes[2].creature.has_value());
    lgPut(g, 0, 3, creature(2, "Blocker", LandscapeType::Cornfield, 0, 1, 1));
    x.moveCreatureTo(1, 2, 0, 3);                                                         // occupied destination: nothing happens
    CHECK(g.player(1).lanes[2].creature && g.player(0).lanes[3].creature->id == 2);
    // the state hash notices what was added (cards under a Creature, "until" timers on a Landscape)
    Game h = mixedGame(kAllBlue, kAllCorn);
    const auto before = stateHash(h);
    lgLane(h, 0, 0).under.push_back(creature(1, "U", LandscapeType::Cornfield, 0, 1, 1));
    CHECK(stateHash(h) != before);
    Game k = mixedGame(kAllBlue, kAllCorn);
    lgLane(k, 0, 0).landscapeTags["faceDownUntil"] = 1;
    CHECK(stateHash(k) != before);
    // a command applied on a copy gives the same hash as on the original (picks are replayed by online clients)
    Game p = mixedGame(kAllCorn, kAllCorn);
    p.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(p.playCard(0, 1).ok);
    Game q = p;
    CHECK(applyCommand(p, Command::pick(1)).ok && applyCommand(q, Command::pick(1)).ok && stateHash(p) == stateHash(q));
}


// A top card revealed and played for free follows the same placement rules as one played from the hand.
void testLgRevealedPlacement() {
    Game g = mixedGame(kLgIcy, kAllCorn);
    for (int i = 0; i < 4; ++i) lgLane(g, 0, i).frozen = true;
    g.mutablePlayerForTests(0).deck.push_back(lgCreature(231, "Frosted Deanimator", LandscapeType::IcyLands, 1, 2, 6, 0));
    ScriptAccess x(g);
    x.revealTopAndOffer(0, 0, std::nullopt, false, false);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && g.revealedPlayLanes().size() == 4);   // every Landscape is frozen
    CHECK(g.playRevealed(2, {}).ok && g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 231 && g.player(0).lanes[2].frozen);
    // a Creature that cannot be replaced takes its Lane out of the list; other Creatures cannot use frozen Landscapes at all
    Game h = mixedGame(kLgIcy, kAllCorn);
    lgPut(h, 0, 1, lgCreature(224, "Static Parrotrooper", LandscapeType::Rainbow, 0, 0, 6));
    lgPut(h, 0, 0, creature(1, "Plain", LandscapeType::Cornfield, 0, 1, 1));
    lgPut(h, 0, 2, creature(1, "Plain", LandscapeType::Cornfield, 0, 1, 1));
    lgPut(h, 0, 3, creature(1, "Plain", LandscapeType::Cornfield, 0, 1, 1));
    lgLane(h, 0, 0).frozen = true;
    h.mutablePlayerForTests(0).deck.push_back(creature(2, "Top", LandscapeType::Cornfield, 0, 1, 1));
    ScriptAccess hx(h);
    hx.revealTopAndOffer(0, 0, std::nullopt, false, false);
    CHECK(h.pendingChoice() && h.revealedPlayLanes() == std::vector<int>({2, 3}));
}

// Heroes of both players, and the 1x1x1 format ("opposing" is not always the other player).
void testLgOtherFormats() {
    Game b = mixedGame(kAllCorn, kAllCorn, std::nullopt, hero(210, "Lemongrab"));
    b.mutablePlayerForTests(1).hp = 20;
    CHECK(b.endTurn().ok && b.activePlayer() == 1 && b.startFight().ok && b.player(1).hp == 21 && b.player(0).hp == 25);

    GameOptions o;
    o.shuffleDecks = false;
    o.firstPlayer = 0;
    o.format = MatchFormat::ThreeWay;
    std::vector<PlayerSetup> setups;
    for (const char* name : {"A", "B", "C"}) setups.push_back(PlayerSetup{name, fillerDeck(LandscapeType::Cornfield), kAllCorn, std::nullopt});
    Game g(setups, o);
    g.start();
    for (int s = 0; s < 3; ++s) g.mutablePlayerForTests(s).hand.clear();
    const LanePosition opp = g.opposingLane(0, 0);
    CHECK(opp.side != 0);
    // Mantle Masher flips the Landscape that faces its Lane, whoever owns it
    g.mutablePlayerForTests(0).hand = {lgCreature(216, "Mantle Masher", LandscapeType::Cornfield, 1, 1, 6)};
    CHECK(g.playCard(0, 0).ok && g.pendingChoice() && g.pendingChoice()->options.size() == 2 && g.pick(1).ok);
    CHECK(g.player(opp.side).lanes[static_cast<std::size_t>(opp.lane)].faceDown && !g.player(0).lanes[0].faceDown);
    // Snowblower freezes the same pair of Landscapes
    g.mutablePlayerForTests(0).hand = {lgCard(249, "Snowblower", CardType::Spell, LandscapeType::IcyLands, 1)};
    g.mutablePlayerForTests(0).landscapes[1] = LandscapeType::IcyLands;
    CHECK(g.playCard(0, 0).ok && g.pendingChoice() && g.pendingChoice()->options.size() == 4 && g.pick(2).ok);
    const LanePosition opp2 = g.opposingLane(0, 2);
    CHECK(g.player(0).lanes[2].frozen && g.player(opp2.side).lanes[static_cast<std::size_t>(opp2.lane)].frozen);
    // TNTimmy hits the opposing Creatures of EVERY opponent
    lgPut(g, 0, 3, lgCreature(243, "TNTimmy", LandscapeType::Rainbow, 0, 0, 5));
    lgPut(g, 1, 0, creature(1, "B0", LandscapeType::Cornfield, 0, 1, 5));
    lgPut(g, 2, 1, creature(2, "C1", LandscapeType::Cornfield, 0, 1, 5));
    ScriptAccess x(g);
    x.destroyCreature(0, 3);
    CHECK(g.player(1).lanes[0].damage == 1 && g.player(2).lanes[1].damage == 1);
    // Tired Wombat: its own empty Landscapes first, then an opponent's
    Game w(setups, o);
    w.start();
    for (int s = 0; s < 3; ++s) w.mutablePlayerForTests(s).hand.clear();
    lgPut(w, 0, 0, lgCreature(236, "Tired Wombat", LandscapeType::BluePlains, 2, 4, 5));
    for (int i = 1; i < 4; ++i) lgPut(w, 0, i, creature(1, "Body", LandscapeType::Cornfield, 0, 1, 5));
    for (int i = 0; i < 4; ++i) if (i != 2) lgPut(w, 1, i, creature(2, "Body", LandscapeType::Cornfield, 0, 1, 5));
    lgFire(w, ScriptEvent::Kind::TurnStarted, 0);
    CHECK(w.pendingChoice() && w.pendingChoice()->options.size() == 5);                 // B has one empty Landscape, C all four
    CHECK(w.pick(0).ok && w.player(1).lanes[2].creature && w.player(1).lanes[2].creature->id == 236);
}

void testLgBotPlaysTheDecks() {
    // every pending choice of these cards can be answered by the bot, and the games still end
    for (const int id : {216, 217, 224, 225, 241, 242}) {
        Game g = mixedGame(kAllCorn, kAllCorn);
        g.mutablePlayerForTests(0).hand = {lgCreature(id, "C", LandscapeType::Rainbow, 0, 1, 5)};
        CHECK(g.playCard(0, 0).ok);
        CHECK(lgBotAnswers(g, 0) >= 1 && !g.pendingChoice());
    }
}

void testScriptsLemongrabGunter() {
    testLgHeroes();
    testLgMantleMasherAndRockNRoller();
    testLgQuakeMakerAndEarthMover();
    testLgCarmelCamel();
    testLgSkaPion();
    testLgSandmagusAndGrandMummy();
    testLgStaticAndJinxedParrotrooper();
    testLgDragoonAndHuskyParrotrooper();
    testLgTNTimmy();
    testLgSnowBaller();
    testLgFreezingCreatures();
    testLgGlacierRacerCommandoDeanimator();
    testLgIcyIntruder();
    testLgIndustrialAssassin();
    testLgMovers();
    testLgExhaustedCreatures();
    testLgRockOut();
    testLgAmaizingAvalanche();
    testLgQuickPickMeUp();
    testLgSnowblowerAndSnowvalanche();
    testLgTappedOut();
    testLgMagenapping();
    testLgFreeFall();
    testLgCuteOverload();
    testLgSinkholeAndSilo();
    testLgFloatingIcePalaceAndSnowTrainingCamp();
    testLgFancySpa();
    testLgWearyTradingPost();
    testLgLunchpad();
    testLgEngineSupport();
    testLgRevealedPlacement();
    testLgOtherFormats();
    testLgBotPlaysTheDecks();
}
