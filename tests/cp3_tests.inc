// Tests of the "Princess Bubblegum vs Lumpy Space Princess" (cp3) mechanics. Included by tests.cpp after cp8_tests.inc.

constexpr std::array<LandscapeType, 4> kLspLands{LandscapeType::UselessSwamp, LandscapeType::BluePlains, LandscapeType::UselessSwamp,
                                                 LandscapeType::BluePlains};
constexpr std::array<LandscapeType, 4> kAllNice{LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands};

void testDiscardCostAbilities() {
    Game g = mixedGame(kLspLands, kAllCorn);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[0].creature = scripted(cp3::Herculeye, "Herculeye", CardType::Creature, LandscapeType::UselessSwamp, 2, 1, 6);
    a.lanes[1].creature = scripted(cp3::DragonFoot, "DragonFoot", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 5);
    CHECK(!g.canActivate(0, false).ok);           // costs a discard, hand is empty
    for (int i = 0; i < 8; ++i) a.hand.push_back(creature(200 + i, "x", LandscapeType::BluePlains, 0, 1, 1));
    CHECK(g.canActivate(0, false).ok);            // not a Floop: allowed on the first turn
    CHECK(g.activate(0, false).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->player == 0); // pay the cost
    CHECK(g.chooseDiscard(0).ok);
    CHECK(g.effectiveAttack(0, 0) == 5);
    CHECK(!g.player(0).lanes[0].exhausted);       // can still fight
    CHECK(!g.canActivate(0, false).ok);           // limit: once per turn
    for (int k = 0; k < 5; ++k) {
        CHECK(g.activate(1, false).ok);
        CHECK(g.chooseDiscard(0).ok);
    }
    CHECK(g.effectiveAttack(0, 1) == 6);
    CHECK(!g.canActivate(1, false).ok);           // limit: five times per turn
    CHECK(g.player(0).hand.size() == 2);
}

void testSteakchop() {
    Game g = mixedGame(kLspLands, kAllCorn);
    g.mutablePlayerForTests(0).lanes[0].creature = scripted(cp3::Steakchop, "Steakchop", CardType::Creature, LandscapeType::UselessSwamp, 1, 4, 4);
    for (int i = 0; i < 3; ++i) g.mutablePlayerForTests(0).hand.push_back(creature(9800 + i, "h", LandscapeType::BluePlains, 0, 1, 1));
    passTurns(g, 2);                              // A's turn 3: discard 2 or destroy
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->player == 0 && c->count == 2);
    CHECK(g.declineChoice().ok);
    CHECK(!g.player(0).lanes[0].creature);
    // with fewer than 2 cards it is destroyed automatically
    Game h = mixedGame(kLspLands, kAllCorn);
    h.mutablePlayerForTests(0).lanes[0].creature = scripted(cp3::Steakchop, "Steakchop", CardType::Creature, LandscapeType::UselessSwamp, 1, 4, 4);
    h.mutablePlayerForTests(0).deck.clear();
    passTurns(h, 2);
    CHECK(!h.pendingChoice());
    CHECK(!h.player(0).lanes[0].creature);
}

void testPrincessHeroes() {
    // Lumpy Space Princess: the first replacement of the turn draws a card, the second does not.
    Game g = mixedGame(kLspLands, kAllCorn, hero(cp3::HeroLumpySpacePrincess, "LSP"));
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[0].creature = creature(300, "old1", LandscapeType::BluePlains, 0, 1, 3);
    a.lanes[1].creature = creature(301, "old2", LandscapeType::BluePlains, 0, 1, 3);
    a.hand = {creature(302, "new1", LandscapeType::BluePlains, 0, 1, 3), creature(303, "new2", LandscapeType::BluePlains, 0, 1, 3)};
    CHECK(!g.canUseHero().ok);                    // passive
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).hand.size() == 2);          // played 1, drew 1
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.player(0).hand.size() == 1);
    // Princess Bubblegum: 1 damage to an own creature, +1 ATK this turn.
    Game h = mixedGame(kAllNice, kAllCorn, hero(cp3::HeroPrincessBubblegum, "PB"));
    h.mutablePlayerForTests(0).lanes[2].creature = creature(310, "Eyebat", LandscapeType::NiceLands, 1, 2, 7);
    Target t;
    t.side = 0;
    t.lane = 2;
    CHECK(h.useHero({t}).ok);
    CHECK(h.player(0).lanes[2].damage == 1);
    CHECK(h.effectiveAttack(0, 2) == 3);
    CHECK(!h.canUseHero().ok);
    // The case reported while playing: with Windmill of Health (+2 ATK while undamaged) the Hero makes the creature
    // weaker (2+2 -> 2+1). The UI warns before this (it compares ATK on a copy of the match, like here).
    Game w = mixedGame(kAllNice, kAllCorn, hero(cp3::HeroPrincessBubblegum, "PB"));
    w.mutablePlayerForTests(0).lanes[1].creature = creature(9311, "Body", LandscapeType::NiceLands, 1, 2, 7);
    w.mutablePlayerForTests(0).lanes[1].building = scripted(cp3::WindmillOfHealth, "Windmill", CardType::Building, LandscapeType::NiceLands, 1);
    CHECK(w.effectiveAttack(0, 1) == 4);
    Game copy = w;
    Target wt;
    wt.side = 0;
    wt.lane = 1;
    CHECK(applyCommand(copy, Command::hero({wt})).ok);
    CHECK(copy.effectiveAttack(0, 1) == 3);   // lower than before: the warning must show
    CHECK(w.effectiveAttack(0, 1) == 4);      // the real match is untouched by the simulation
}

void testVolcanoAndFaceDown() {
    Game g = mixedGame(kLspLands, kAllCorn);
    auto& a = g.mutablePlayerForTests(0);
    auto& b = g.mutablePlayerForTests(1);
    b.lanes[1].building = creature(400, "tmp", LandscapeType::Cornfield, 1, 0, 0);
    b.lanes[1].building->type = CardType::Building;
    b.lanes[1].building->owner = 1;
    b.lanes[1].creature = creature(401, "victim", LandscapeType::Cornfield, 1, 1, 3);
    a.hand = {scripted(cp3::Volcano, "Volcano", CardType::Spell, LandscapeType::Rainbow, 1),
              creature(402, "blue2", LandscapeType::BluePlains, 2, 1, 3)};
    Target creatureT;
    creatureT.side = 1;
    creatureT.lane = 1;
    CHECK(!g.playCardWithTargets(0, 0, {creatureT}).ok); // must target a Building
    Target bt = creatureT;
    bt.isBuilding = true;
    CHECK(g.playCardWithTargets(0, 0, {bt}).ok);
    CHECK(!g.player(1).lanes[1].building);
    CHECK(!g.player(1).lanes[1].creature);       // 3 damage to the creature in that lane
    CHECK(g.player(0).lanes[1].faceDown);        // A's Blue Plains in lane 2 is face down now
    CHECK(!g.canPlay(0, 0).ok);                   // only 1 Blue Plains counts: a cost-2 Blue card is no longer playable
}

void testCaveShieldAndFallingStar() {
    Game g = mixedGame(kAllNice, kAllCorn);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[0].creature = creature(500, "me", LandscapeType::NiceLands, 1, 2, 7);
    a.lanes[0].building = scripted(cp3::CaveOfSolitude, "Cave", CardType::Building, LandscapeType::NiceLands, 2);
    a.hand = {creature(501, "c", LandscapeType::NiceLands, 0, 1, 1)};
    CHECK(g.activate(0, true).ok);
    CHECK(g.chooseDiscard(0).ok);
    CHECK(g.player(0).lanes[0].shielded);
    passTurns(g, 1);                              // B's turn: cannot target nor attack it
    auto& b = g.mutablePlayerForTests(1);
    b.hand = {spellText(502, "Bolt", 0, "Deal 1 damage to target Creature.")};
    Target t;
    t.side = 0;
    t.lane = 0;
    CHECK(!g.playCard(0, 0, t).ok);
    b.lanes[0].creature = creature(503, "atk", LandscapeType::Cornfield, 0, 5, 5);
    CHECK(g.startFight().ok);
    CHECK(g.fightWith(0).ok);
    CHECK(g.player(0).lanes[0].damage == 0 && g.player(1).lanes[0].damage == 0);
    // back on A's turn the protection is gone
    CHECK(g.activePlayer() == 0);
    CHECK(!g.player(0).lanes[0].shielded);

    Game h = mixedGame(kAllNice, kAllCorn);
    passTurns(h, 2);
    h.mutablePlayerForTests(0).lanes[0].creature = creature(510, "me", LandscapeType::NiceLands, 0, 2, 3);
    h.mutablePlayerForTests(1).lanes[0].creature = creature(511, "big", LandscapeType::Cornfield, 0, 9, 9);
    h.mutablePlayerForTests(0).hand = {scripted(cp3::FallingStar, "Star", CardType::Spell, LandscapeType::NiceLands, 0)};
    CHECK(h.playCard(0, 0).ok);
    CHECK(h.startFight().ok);
    CHECK(h.previewFight(0).damageTaken == 0);
    CHECK(h.fightWith(0).ok);
    CHECK(h.player(0).lanes[0].creature && h.player(0).lanes[0].damage == 0);
}

void testReplaceEffectsAndPyramidia() {
    Game g = mixedGame(kLspLands, kAllCorn);
    passTurns(g, 2);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[1].creature = creature(600, "old", LandscapeType::BluePlains, 0, 1, 3);
    a.lanes[1].building = scripted(cp3::Pyramidia, "Pyramidia", CardType::Building, LandscapeType::BluePlains, 1);
    g.mutablePlayerForTests(1).lanes[1].creature = creature(601, "foe", LandscapeType::Cornfield, 0, 1, 5);
    a.hand = {scripted(cp3::HeadphoneJerk, "Jerk", CardType::Creature, LandscapeType::BluePlains, 2, 2, 7)};
    CHECK(g.effectiveCost(0, 0) == 2);
    CHECK(g.activate(1, true).ok);                // Pyramidia: Floop
    CHECK(g.playCard(0, 1).ok);                   // replaces for 1 Action
    CHECK(g.actionsLeft() == 1);
    CHECK(g.player(1).lanes[1].damage == 3);      // Headphone Jerk replaced a creature
    // a Brain Gooey played into an empty lane gets nothing
    a.hand = {scripted(cp3::BrainGooey, "Gooey", CardType::Creature, LandscapeType::BluePlains, 0, 1, 7)};
    CHECK(g.playCard(0, 3).ok);
    CHECK(g.effectiveAttack(0, 3) == 1);
}

void testSkeletonSwapAndSnakemint() {
    Game g = mixedGame(kLspLands, kAllCorn);
    passTurns(g, 2);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[0].creature = scripted(cp3::TravelinSkeleton, "Skeleton", CardType::Creature, LandscapeType::BluePlains, 1, 0, 8);
    a.lanes[3].creature = creature(700, "friend", LandscapeType::BluePlains, 0, 4, 4);
    a.lanes[3].damage = 2;
    Target self;
    self.side = 0;
    self.lane = 0;
    CHECK(!g.activateWithTargets(0, false, {self}).ok); // must be another creature
    Target other = self;
    other.lane = 3;
    CHECK(g.activateWithTargets(0, false, {other}).ok);
    CHECK(g.player(0).lanes[0].creature->name == "friend" && g.player(0).lanes[0].damage == 2);
    CHECK(g.player(0).lanes[3].creature->name == "Skeleton" && g.player(0).lanes[3].exhausted);

    Game h = mixedGame(kAllNice, kAllCorn);
    passTurns(h, 2);
    h.mutablePlayerForTests(0).hp = 10;
    h.mutablePlayerForTests(0).lanes[0].creature = scripted(cp3::Snakemint, "Snakemint", CardType::Creature, LandscapeType::NiceLands, 1, 3, 7);
    CHECK(h.startFight().ok);
    CHECK(h.fightWith(0).ok);
    CHECK(h.player(0).hp == 13);
}
