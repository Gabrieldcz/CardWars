// Tests of the card scripts of the group FinnJake. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Every card of the group has its main effect and the edge cases its printed text has. Helpers are prefixed with fj.

namespace fjids {
constexpr int Finn = 22, Jake = 23, AncientScholar = 24, ArcherDan = 25, BigFoot = 26, CoolDog = 27, CornDog = 28, CornRonin = 30, Cornataur = 31,
              DragonClaw = 32, FieldReaper = 36, HeavenlyGazer = 38, HuskerWorm = 40, LegionOfEarlings = 41, Patchy = 43, PsionicArchitect = 45,
              PunkCat = 46, ThePig = 48, TravelinFarmer = 49, UniKnight = 50, WoadicMarauder = 53, CrossPollination = 57, ReclaimLandscape = 60,
              Teleport = 61, WoadBlood = 62, Schoolhouse = 66, SiloOfTruth = 67, WoadMobileHome = 68;
}

constexpr LandscapeType fjCorn = LandscapeType::Cornfield;
constexpr LandscapeType fjBlue = LandscapeType::BluePlains;
constexpr LandscapeType fjSand = LandscapeType::SandyLands;

// A Game at the start of turn `turns` + 1 (2 passes: player A's turn 3; 3 passes: player B's turn 4): no opening restriction, hands emptied.
Game fjGame(std::array<LandscapeType, 4> la, std::array<LandscapeType, 4> lb, int passes = 2, std::optional<Card> ha = std::nullopt, std::optional<Card> hb = std::nullopt) {
    Game g = mixedGame(la, lb, ha, hb);
    for (int i = 0; i < passes; ++i) g.endTurn();
    g.mutablePlayerForTests(0).hand.clear();
    g.mutablePlayerForTests(1).hand.clear();
    return g;
}

Card fjCreature(int id, const std::string& name, LandscapeType ls, int cost, int atk, int def) { return scripted(id, name, CardType::Creature, ls, cost, atk, def); }

void fjPut(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].creature = c;
}

void fjPutBuilding(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].building = c;
}

Card fjPlain(const std::string& name, LandscapeType ls, int atk, int def) { return creature(1, name, ls, 0, atk, def); }

Target fjT(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target fjLand(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    t.isLandscape = true;
    return t;
}

bool fjPickPending(const Game& g, std::size_t options) {
    const PendingChoice* c = g.pendingChoice();
    return c && c->kind == PendingChoice::Kind::Pick && c->options.size() == options;
}

bool fjPick(Game& g, int i) { return applyCommand(g, Command::pick(i)).ok; }

int fjCountId(const std::vector<Card>& pile, int id) {
    int n = 0;
    for (const Card& c : pile) n += c.id == id;
    return n;
}

bool fjHasLabel(const Game& g, const std::string& part) {
    const PendingChoice* c = g.pendingChoice();
    if (!c) return false;
    for (const PickOption& o : c->options) {
        if (o.label.find(part) != std::string::npos) return true;
    }
    return false;
}

constexpr std::array<LandscapeType, 4> fjMixedLands{fjCorn, fjBlue, fjCorn, fjSand};

// ---------------------------------------------------------------- Heroes

void testFinnHero() {
    // Finn: every Creature of his player with no damage on it has "FLOOP >>> Deal 1 damage to target Creature."
    Game g = fjGame(kAllBlue, kAllCorn, 2, hero(fjids::Finn, "Finn"));
    fjPut(g, 0, 0, fjPlain("X", fjBlue, 2, 6));
    fjPut(g, 0, 1, fjPlain("Y", fjBlue, 2, 6));
    fjPut(g, 1, 0, fjPlain("Z", fjCorn, 2, 6));
    CHECK(g.canUseHero().ok);
    const auto specs = g.heroSpecs();
    CHECK(specs.size() == 1 && specs[0].kind == TargetKind::AnyCreature);
    CHECK(!g.useHero({}).ok);                                                   // the target is required
    const auto before = stateHash(g);
    CHECK(!g.useHero({fjT(0, 3)}).ok && stateHash(g) == before);               // an empty Lane is not a Creature
    // two Creatures qualify: the player says which one Floops
    CHECK(g.useHero({fjT(1, 0)}).ok);
    CHECK(fjPickPending(g, 2) && g.pendingChoice()->player == 0);
    CHECK(fjPick(g, 1));                                                        // Y Floops
    CHECK(g.player(1).lanes[0].damage == 1 && g.player(0).lanes[1].exhausted && g.player(0).lanes[1].flooped && !g.player(0).lanes[0].exhausted);
    CHECK(!g.player(0).heroUsedThisTurn);                                       // no once-per-turn limit: each Creature has the ability
    CHECK(g.canUseHero().ok);
    CHECK(g.useHero({fjT(1, 0)}).ok);                                           // only X is left: no question
    CHECK(!g.pendingChoice() && g.player(1).lanes[0].damage == 2 && g.player(0).lanes[0].exhausted);
    CHECK(!g.canUseHero().ok);                                                  // nobody is ready any more
    CHECK(!g.useHero({fjT(1, 0)}).ok);
}

void testFinnHeroRestrictions() {
    // damaged Creatures, tired Creatures, the opening turn, and "cannot use abilities" effects
    Game g = fjGame(kAllBlue, kAllCorn, 2, hero(fjids::Finn, "Finn"));
    fjPut(g, 0, 0, fjPlain("Hurt", fjBlue, 2, 6));
    g.mutablePlayerForTests(0).lanes[0].damage = 1;
    fjPut(g, 0, 1, fjPlain("Tired", fjBlue, 2, 6));
    g.mutablePlayerForTests(0).lanes[1].exhausted = true;
    fjPut(g, 1, 0, fjPlain("Z", fjCorn, 2, 6));
    CHECK(!g.canUseHero().ok);
    g.mutablePlayerForTests(0).lanes[0].damage = 0;
    CHECK(g.canUseHero().ok);
    // a Creature that damages itself with the ability no longer qualifies for the next use
    CHECK(g.useHero({fjT(0, 0)}).ok);
    CHECK(g.player(0).lanes[0].damage == 1 && g.player(0).lanes[0].exhausted && !g.canUseHero().ok);

    // an effect in play says the Creature cannot use abilities: it cannot use the ability Finn gives either
    CardScript blocker;
    blocker.actionBlocked = [](const Game&, const ScriptSource&, int side, int lane, bool attacking) -> std::optional<std::string> {
        if (!attacking && side == 0 && lane == 0) return std::string("não pode usar habilidades");
        return std::nullopt;
    };
    CardScripts::addForTests(8801, blocker);
    Game h = fjGame(kAllBlue, kAllCorn, 2, hero(fjids::Finn, "Finn"));
    fjPut(h, 0, 0, fjPlain("Silenced", fjBlue, 2, 6));
    fjPut(h, 1, 3, fjCreature(8801, "Blocker", fjCorn, 0, 1, 5));
    fjPut(h, 1, 0, fjPlain("Z", fjCorn, 2, 6));
    CHECK(!h.canUseHero().ok);
    fjPut(h, 0, 2, fjPlain("Free", fjBlue, 2, 6));
    CHECK(h.canUseHero().ok && h.useHero({fjT(1, 0)}).ok && !h.pendingChoice() && h.player(0).lanes[2].exhausted && !h.player(0).lanes[0].exhausted);

    // Floop is not available in the opening turn
    Game o = mixedGame(kAllBlue, kAllCorn, hero(fjids::Finn, "Finn"));
    fjPut(o, 0, 0, fjPlain("X", fjBlue, 2, 6));
    fjPut(o, 1, 0, fjPlain("Z", fjCorn, 2, 6));
    CHECK(!o.canUseHero().ok);
    // a Hero of the other player does nothing for this one
    Game p = fjGame(kAllBlue, kAllCorn);
    fjPut(p, 0, 0, fjPlain("X", fjBlue, 2, 6));
    CHECK(!p.canUseHero().ok);
}

void testFinnHeroBot() {
    // the bot only uses Finn's ability to finish a Creature, and it answers the choice of who Floops
    Game g = fjGame(kAllBlue, kAllCorn, 2, hero(fjids::Finn, "Finn"));
    fjPut(g, 0, 0, fjPlain("X", fjBlue, 3, 6));
    fjPut(g, 0, 1, fjPlain("Y", fjBlue, 1, 6));
    fjPut(g, 1, 0, fjPlain("Healthy", fjCorn, 2, 6));
    CHECK(botTryPlay(g, 0) == false || g.player(1).lanes[0].damage == 0);        // nothing to finish: the bot keeps its Creatures for the fight
    CHECK(g.player(0).lanes[0].exhausted == false && g.player(0).lanes[1].exhausted == false);
    g.mutablePlayerForTests(1).lanes[0].damage = 5;                              // 1 point of DEF left
    CHECK(botTryPlay(g, 0));
    CHECK(g.pendingChoice() && botResolveChoice(g, 0));
    CHECK(!g.player(1).lanes[0].creature);                                       // finished
    CHECK(g.player(0).lanes[1].exhausted && !g.player(0).lanes[0].exhausted);    // the weakest Creature paid the Floop
}

void testJakeHero() {
    // Jake: Creatures on facedown Landscapes you control have +2 ATK.
    Game g = fjGame(kAllBlue, kAllCorn, 2, std::nullopt, hero(fjids::Jake, "Jake"));
    g.mutablePlayerForTests(1).lanes[1].faceDown = true;
    g.mutablePlayerForTests(0).lanes[1].faceDown = true;                         // the other player's Landscape: no bonus for them
    fjPut(g, 1, 0, fjPlain("FaceUp", fjCorn, 3, 6));
    fjPut(g, 1, 1, fjPlain("FaceDown", fjCorn, 3, 6));
    fjPut(g, 0, 1, fjPlain("Theirs", fjBlue, 3, 6));
    CHECK(g.effectiveAttack(1, 0) == 3);
    CHECK(g.effectiveAttack(1, 1) == 5);
    CHECK(g.effectiveAttack(0, 1) == 3);                                         // Jake belongs to player B only
    g.mutablePlayerForTests(1).lanes[1].faceDown = false;                        // flipped back: the bonus is gone
    CHECK(g.effectiveAttack(1, 1) == 3);
    // the Hero button explains that Jake has nothing to use
    Game h = fjGame(kAllBlue, kAllCorn, 3, std::nullopt, hero(fjids::Jake, "Jake"));
    CHECK(!h.canUseHero().ok && h.canUseHero().message.find("Jake") != std::string::npos);
    // an empty facedown Lane gives nothing; a Creature that arrives there gets the bonus
    h.mutablePlayerForTests(1).lanes[2].faceDown = true;
    fjPut(h, 1, 2, fjPlain("Late", fjCorn, 1, 4));
    CHECK(h.effectiveAttack(1, 2) == 3);
}

// ---------------------------------------------------------------- Creatures: stats and entering play

void testCornDogAndCornRonin() {
    Game g = fjGame(kAllCorn, kAllCorn);
    fjPut(g, 0, 0, fjCreature(fjids::CornDog, "Corn Dog", fjCorn, 1, 0, 12));
    CHECK(g.effectiveDefense(0, 0) == 16 && g.effectiveAttack(0, 0) == 0);       // 4 Cornfields: +4 DEF, no ATK bonus (more than 3)
    g.mutablePlayerForTests(0).landscapes[3] = fjBlue;
    CHECK(g.effectiveDefense(0, 0) == 15 && g.effectiveAttack(0, 0) == 1);       // 3 Cornfields: +3 DEF and +1 ATK
    g.mutablePlayerForTests(0).lanes[0].faceDown = true;                         // a facedown Landscape is no Cornfield
    CHECK(g.effectiveDefense(0, 0) == 14 && g.effectiveAttack(0, 0) == 1);
    for (int i = 0; i < 3; ++i) g.mutablePlayerForTests(0).landscapes[static_cast<std::size_t>(i)] = fjBlue;
    CHECK(g.effectiveDefense(0, 0) == 12 && g.effectiveAttack(0, 0) == 1);       // none: no DEF, still +1 ATK ("3 or fewer")
    fjPut(g, 1, 0, fjCreature(fjids::CornDog, "Foe Dog", fjCorn, 1, 0, 12));
    CHECK(g.effectiveDefense(1, 0) == 16);                                       // only YOUR Cornfields count: B has 4

    Game r = fjGame(fjMixedLands, kAllBlue);   // Cornfield, Blue, Cornfield, Sandy
    fjPut(r, 0, 1, fjCreature(fjids::CornRonin, "Corn Ronin", fjCorn, 1, 1, 6));
    CHECK(r.effectiveAttack(0, 1) == 3);                                         // both neighbours are Cornfields
    r.mutablePlayerForTests(0).lanes[0].faceDown = true;
    CHECK(r.effectiveAttack(0, 1) == 2);                                         // a facedown one does not count
    r.mutablePlayerForTests(0).landscapes[2] = fjBlue;
    CHECK(r.effectiveAttack(0, 1) == 1);
    fjPut(r, 0, 3, fjCreature(fjids::CornRonin, "Corn Ronin 2", fjCorn, 1, 1, 6));
    r.mutablePlayerForTests(0).landscapes[2] = fjCorn;
    CHECK(r.effectiveAttack(0, 3) == 2);                                         // the edge Lane has one neighbour: Lane 2 is Cornfield
    r.mutablePlayerForTests(0).landscapes[0] = fjCorn;
    r.mutablePlayerForTests(0).lanes[0].faceDown = false;
    fjPut(r, 0, 0, fjCreature(fjids::CornRonin, "Corn Ronin 3", fjCorn, 1, 1, 6));
    CHECK(r.effectiveAttack(0, 0) == 1 + 0);                                     // Lane 1 is Blue: no bonus; Lane 2 is not adjacent
}

void testCornataur() {
    Game g = fjGame(kAllCorn, kAllBlue);
    g.mutablePlayerForTests(0).hand = {fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(1).hp == 21);                                                 // 4 Cornfield Landscapes: 4 damage
    Game h = fjGame(fjMixedLands, kAllBlue);
    h.mutablePlayerForTests(0).hand = {fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10)};
    CHECK(h.playCard(0, 1).ok);
    CHECK(h.player(1).hp == 23 && h.player(0).hp == 25);                         // 2 Cornfields: 2 damage, only to the opponent
    Game f = fjGame(kAllCorn, kAllBlue);
    f.mutablePlayerForTests(0).lanes[3].faceDown = true;
    f.mutablePlayerForTests(0).hand = {fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10)};
    CHECK(f.playCard(0, 0).ok && f.player(1).hp == 22);                          // a facedown Landscape does not count
    Game n = fjGame(kAllBlue, kAllBlue);
    ScriptAccess access(n);
    access.putIntoPlay(0, fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10), 0, {}, false);
    CHECK(n.player(1).hp == 25);                                                 // no Cornfield Landscape: nothing
    // played in the opening turn and from a replaced Lane works the same
    Game o = mixedGame(kAllCorn, kAllBlue);
    o.mutablePlayerForTests(0).hand = {fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10)};
    CHECK(o.playCard(0, 2).ok && o.player(1).hp == 21);
}

void testHuskerWorm() {
    Game g = fjGame(kAllCorn, kAllBlue);
    fjPut(g, 0, 2, fjCreature(fjids::CornDog, "Corn Dog", fjCorn, 1, 0, 12));
    g.mutablePlayerForTests(0).hand = {fjCreature(fjids::HuskerWorm, "Husker Worm", fjCorn, 1, 5, 4)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(fjPickPending(g, 4));                                                  // one of your Cornfield Landscapes: the player chooses
    CHECK(g.effectiveDefense(0, 2) == 16);
    CHECK(fjPick(g, 3));
    CHECK(g.player(0).lanes[3].faceDown && !g.player(0).lanes[0].faceDown && !g.player(0).lanes[1].faceDown && !g.player(0).lanes[2].faceDown);
    CHECK(g.effectiveDefense(0, 2) == 15);                                       // Corn Dog feels the missing Cornfield
    // a facedown Landscape is not a Cornfield: it cannot be chosen again
    g.mutablePlayerForTests(0).hand = {fjCreature(fjids::HuskerWorm, "Husker Worm", fjCorn, 1, 5, 4)};
    CHECK(g.playCard(0, 1).ok && fjPickPending(g, 2 + 1));                       // lanes 0, 1, 2 (3 is facedown)
    CHECK(fjPick(g, 0) && g.player(0).lanes[0].faceDown);
    // the only Cornfield left: no question
    Game h = fjGame(fjMixedLands, kAllBlue);
    h.mutablePlayerForTests(0).lanes[2].faceDown = true;
    h.mutablePlayerForTests(0).hand = {fjCreature(fjids::HuskerWorm, "Husker Worm", fjCorn, 0, 5, 4)};
    CHECK(h.playCard(0, 1).ok && !h.pendingChoice() && h.player(0).lanes[0].faceDown);
    // no Cornfield Landscape: nothing happens
    Game n = fjGame(kAllBlue, kAllBlue);
    ScriptAccess access(n);
    access.putIntoPlay(0, fjCreature(fjids::HuskerWorm, "Husker Worm", fjCorn, 1, 5, 4), 0, {}, false);
    CHECK(!n.pendingChoice() && !n.player(0).lanes[0].faceDown);
    // the opponent's Landscapes are never touched
    CHECK(!g.player(1).lanes[0].faceDown);
}

void testTravelinFarmer() {
    // "When Travelin' Farmer leaves play" (destroyed, replaced or returned to hand): 1 damage per card in the opponent's hand
    auto setup = [](int handSize) {
        Game g = fjGame(kAllCorn, kAllBlue);
        fjPut(g, 0, 0, fjCreature(fjids::TravelinFarmer, "Travelin' Farmer", fjCorn, 2, 2, 12));
        std::vector<Card> hand;
        for (int i = 0; i < handSize; ++i) hand.push_back(creature(1, "Card", fjBlue, 1, 1, 1));
        g.mutablePlayerForTests(1).hand = hand;
        return g;
    };
    Game g = setup(3);
    ScriptAccess a(g);
    a.destroyCreature(0, 0);
    CHECK(g.player(1).hp == 22 && g.player(0).hp == 25);
    Game h = setup(2);
    ScriptAccess b(h);
    b.returnToHand(0, 0);
    CHECK(h.player(1).hp == 23);
    Game r = setup(4);
    r.mutablePlayerForTests(0).hand = {creature(2, "Other", fjCorn, 1, 1, 1)};
    CHECK(r.playCard(0, 0).ok);                                                  // replacing it also makes it leave play
    CHECK(r.player(1).hp == 21);
    Game e = setup(0);
    ScriptAccess c(e);
    c.destroyCreature(0, 0);
    CHECK(e.player(1).hp == 25);                                                 // empty hand: nothing
    // dying in combat counts as well
    Game f = fjGame(kAllCorn, kAllBlue, 3);
    fjPut(f, 1, 0, fjPlain("Hitter", fjBlue, 20, 30));
    fjPut(f, 0, 0, fjCreature(fjids::TravelinFarmer, "Travelin' Farmer", fjCorn, 2, 2, 12));
    f.mutablePlayerForTests(1).hand = {creature(1, "Card", fjBlue, 1, 1, 1), creature(1, "Card", fjBlue, 1, 1, 1)};
    CHECK(f.startFight().ok && f.fightWith(0).ok);
    CHECK(!f.player(0).lanes[0].creature && f.player(1).hp == 23);
}

// ---------------------------------------------------------------- Creatures with Floop abilities

void testAncientScholar() {
    // FLOOP >>> Return a random Rainbow card from your discard pile to your hand. If you control a Building in this Lane, gain 1 action.
    auto setup = [](int burn) {
        Game g = fjGame(kAllBlue, kAllCorn);
        fjPut(g, 0, 0, fjCreature(fjids::AncientScholar, "Ancient Scholar", fjBlue, 1, 1, 7));
        g.mutablePlayerForTests(0).discard = {creature(9101, "RainbowA", LandscapeType::Rainbow, 1, 1, 1), creature(9103, "Blue", fjBlue, 1, 1, 1),
                                              spell(9102, "RainbowSpell", LandscapeType::Rainbow, 1)};
        ScriptAccess a(g);
        for (int i = 0; i < burn; ++i) a.rng()();
        return g;
    };
    Game g = setup(0);
    const int actions = g.actionsLeft();
    CHECK(g.activateWithTargets(0, false, {}).ok);
    CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].landscape == LandscapeType::Rainbow && g.player(0).discard.size() == 2);
    CHECK(fjCountId(g.player(0).discard, 9103) == 1);              // the card that is not Rainbow never comes back
    CHECK(g.actionsLeft() == actions);                              // no Building in this Lane: no action
    CHECK(g.player(0).lanes[0].exhausted && !g.canActivate(0, false).ok);   // it is a Floop: once
    // random: over several shuffles both Rainbow cards come back
    bool sawCreature = false, sawSpell = false;
    for (int burn = 0; burn < 24; ++burn) {
        Game t = setup(burn);
        CHECK(t.activateWithTargets(0, false, {}).ok);
        sawCreature = sawCreature || t.player(0).hand[0].id == 9101;
        sawSpell = sawSpell || t.player(0).hand[0].id == 9102;
    }
    CHECK(sawCreature && sawSpell);
    // a Building of yours in this Lane: +1 action
    Game b = setup(0);
    fjPutBuilding(b, 0, 0, building(9110, "Hut", fjBlue, 1));
    const int before = b.actionsLeft();
    CHECK(b.activateWithTargets(0, false, {}).ok && b.actionsLeft() == before + 1 && b.player(0).hand.size() == 1);
    // the second sentence does not need the first one to find a card
    Game e = setup(0);
    e.mutablePlayerForTests(0).discard = {creature(9103, "Blue", fjBlue, 1, 1, 1)};
    fjPutBuilding(e, 0, 0, building(9110, "Hut", fjBlue, 1));
    const int e0 = e.actionsLeft();
    CHECK(e.activateWithTargets(0, false, {}).ok && e.player(0).hand.empty() && e.actionsLeft() == e0 + 1);
    // a Building in another Lane, or the opponent's Building in this one, does not count
    Game o = setup(0);
    fjPutBuilding(o, 0, 1, building(9110, "Hut", fjBlue, 1));
    fjPutBuilding(o, 1, 0, building(9111, "Foe Hut", fjCorn, 1));
    const int o0 = o.actionsLeft();
    CHECK(o.activateWithTargets(0, false, {}).ok && o.actionsLeft() == o0);
    // not in the opening turn
    Game opening = mixedGame(kAllBlue, kAllCorn);
    fjPut(opening, 0, 0, fjCreature(fjids::AncientScholar, "Ancient Scholar", fjBlue, 1, 1, 7));
    CHECK(!opening.activateWithTargets(0, false, {}).ok);
}

void testArcherDan() {
    // FLOOP >>> Destroy target Building in Archer Dan's Lane.
    Game g = fjGame(kAllCorn, kAllBlue);
    fjPut(g, 0, 1, fjCreature(fjids::ArcherDan, "Archer Dan", fjCorn, 2, 2, 6));
    CHECK(!g.canActivate(1, false).ok);                             // no Building in this Lane
    fjPutBuilding(g, 1, 0, building(9111, "Elsewhere", fjBlue, 1));
    fjPutBuilding(g, 0, 2, building(9112, "Mine elsewhere", fjCorn, 1));
    CHECK(!g.canActivate(1, false).ok);                             // Buildings in other Lanes are not eligible
    fjPutBuilding(g, 1, 1, building(9113, "Foe Hut", fjBlue, 1));
    CHECK(g.activateWithTargets(1, false, {}).ok && !g.pendingChoice());   // the only Building: no question
    CHECK(!g.player(1).lanes[1].building && fjCountId(g.player(1).discard, 9113) == 1);   // it goes to its owner's discard pile
    CHECK(g.player(1).lanes[0].building && g.player(0).lanes[2].building);
    CHECK(g.player(0).lanes[1].exhausted);
    // both Buildings of the Lane: the player chooses (own first)
    Game h = fjGame(kAllCorn, kAllBlue);
    fjPut(h, 0, 1, fjCreature(fjids::ArcherDan, "Archer Dan", fjCorn, 2, 2, 6));
    fjPutBuilding(h, 0, 1, building(9112, "My Hut", fjCorn, 1));
    fjPutBuilding(h, 1, 1, building(9113, "Foe Hut", fjBlue, 1));
    CHECK(h.activateWithTargets(1, false, {}).ok && fjPickPending(h, 2));
    CHECK(fjPick(h, 0));                                            // it may destroy its own Building
    CHECK(!h.player(0).lanes[1].building && h.player(1).lanes[1].building);
    // the bot picks the opposing one
    Game b = fjGame(kAllCorn, kAllBlue);
    fjPut(b, 0, 1, fjCreature(fjids::ArcherDan, "Archer Dan", fjCorn, 2, 2, 6));
    fjPutBuilding(b, 0, 1, building(9112, "My Hut", fjCorn, 1));
    fjPutBuilding(b, 1, 1, building(9113, "Foe Hut", fjBlue, 1));
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0));
    CHECK(b.player(0).lanes[1].building && !b.player(1).lanes[1].building);
    // not in the opening turn
    Game o = mixedGame(kAllCorn, kAllBlue);
    fjPut(o, 0, 1, fjCreature(fjids::ArcherDan, "Archer Dan", fjCorn, 2, 2, 6));
    fjPutBuilding(o, 1, 1, building(9113, "Foe Hut", fjBlue, 1));
    CHECK(!o.activateWithTargets(1, false, {}).ok);
}

void testBigFoot() {
    // FLOOP >>> Flip target facedown Landscape you control face up.
    Game g = fjGame(kAllCorn, kAllBlue);
    fjPut(g, 0, 0, fjCreature(fjids::BigFoot, "Big Foot", LandscapeType::Rainbow, 0, 1, 4));
    CHECK(!g.canActivate(0, false).ok);                             // nothing is facedown
    g.mutablePlayerForTests(1).lanes[2].faceDown = true;            // the opponent's Landscape is not "you control"
    CHECK(!g.canActivate(0, false).ok);
    g.mutablePlayerForTests(0).lanes[1].faceDown = true;
    g.mutablePlayerForTests(0).lanes[3].faceDown = true;
    CHECK(g.activateWithTargets(0, false, {}).ok && fjPickPending(g, 2));
    CHECK(fjPick(g, 1));
    CHECK(g.player(0).lanes[1].faceDown && !g.player(0).lanes[3].faceDown && g.player(1).lanes[2].faceDown);
    CHECK(g.player(0).lanes[0].exhausted && !g.canActivate(0, false).ok);
    // a single facedown Landscape needs no question
    Game h = fjGame(kAllCorn, kAllBlue, 3);                         // player B's turn
    fjPut(h, 1, 0, fjCreature(fjids::BigFoot, "Big Foot", LandscapeType::Rainbow, 0, 1, 4));
    h.mutablePlayerForTests(1).lanes[3].faceDown = true;
    CHECK(h.activateWithTargets(0, false, {}).ok && !h.pendingChoice() && !h.player(1).lanes[3].faceDown);
    // the bot uses it when it has something to flip
    Game b = fjGame(kAllCorn, kAllBlue);
    fjPut(b, 0, 0, fjCreature(fjids::BigFoot, "Big Foot", LandscapeType::Rainbow, 0, 1, 4));
    b.mutablePlayerForTests(0).lanes[2].faceDown = true;
    CHECK(botTryPlay(b, 0) && !b.player(0).lanes[2].faceDown);
}

void testCoolDog() {
    // Your Creatures on adjacent Lanes may not be attacked.
    Game g = fjGame(kAllBlue, kAllCorn, 3);                         // player B attacks
    for (int i = 0; i < 4; ++i) fjPut(g, 0, i, fjPlain("Wall" + std::to_string(i), fjBlue, 1, 9));
    fjPut(g, 0, 1, fjCreature(fjids::CoolDog, "Cool Dog", fjBlue, 2, 2, 7));
    for (int i = 0; i < 4; ++i) fjPut(g, 1, i, fjPlain("Attacker" + std::to_string(i), fjCorn, 3, 9));
    CHECK(g.startFight().ok);
    CHECK(g.previewFight(0).damageDealt == 0);                      // Lane 0 is next to Cool Dog
    CHECK(g.previewFight(1).damageDealt == 3);                      // Cool Dog itself can be attacked
    CHECK(g.previewFight(2).damageDealt == 0);                      // Lane 2 is next to it
    CHECK(g.previewFight(3).damageDealt == 3);                      // Lane 3 is not adjacent
    CHECK(g.fightWith(0).ok);
    CHECK(g.player(0).lanes[0].damage == 0 && g.player(1).lanes[0].damage == 0 && g.player(1).lanes[0].exhausted);   // nothing was fought, the attacker is tired
    CHECK(g.fightWith(1).ok);
    CHECK(g.player(0).lanes[1].damage == 3 && g.player(1).lanes[1].damage == 2);
    // an empty Lane across from the attacker is not protected: Cool Dog only protects Creatures
    Game h = fjGame(kAllBlue, kAllCorn, 3);
    fjPut(h, 0, 1, fjCreature(fjids::CoolDog, "Cool Dog", fjBlue, 2, 2, 7));
    fjPut(h, 1, 0, fjPlain("Attacker", fjCorn, 3, 9));
    CHECK(h.startFight().ok && h.previewFight(0).direct && h.fightWith(0).ok && h.player(0).hp == 22);
    // it protects the Creatures of ITS controller only: player A attacks the Creatures next to B's Cool Dog
    Game p = fjGame(kAllBlue, kAllCorn, 2);
    fjPut(p, 1, 1, fjCreature(fjids::CoolDog, "Cool Dog", fjCorn, 2, 2, 7));
    fjPut(p, 1, 0, fjPlain("Guarded", fjCorn, 1, 9));
    fjPut(p, 0, 0, fjPlain("Attacker", fjBlue, 3, 9));
    CHECK(p.startFight().ok && p.previewFight(0).damageDealt == 0 && p.fightWith(0).ok && p.player(1).lanes[0].damage == 0);
    // ... and a Cool Dog of the attacker's own side protects nothing of the defender's
    Game q = fjGame(kAllBlue, kAllCorn, 2);
    fjPut(q, 0, 1, fjCreature(fjids::CoolDog, "Cool Dog", fjBlue, 2, 2, 7));
    fjPut(q, 1, 0, fjPlain("Open", fjCorn, 1, 9));
    fjPut(q, 0, 0, fjPlain("Attacker", fjBlue, 3, 9));
    CHECK(q.startFight().ok && q.previewFight(0).damageDealt == 3);
}

void testDragonClaw() {
    // FLOOP >>> Move one of your Creatures to an empty Lane.
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8));
    fjPut(g, 0, 1, fjPlain("Other", fjBlue, 2, 6));
    const auto specs = g.activateSpecs(0, false);
    CHECK(specs.size() == 2 && specs[0].kind == TargetKind::FriendlyCreature && specs[1].kind == TargetKind::EmptyFriendlyLane);
    const auto before = stateHash(g);
    CHECK(!g.activateWithTargets(0, false, {fjT(0, 1), fjLand(0, 1)}).ok && stateHash(g) == before);   // the Lane must be empty
    CHECK(!g.activateWithTargets(0, false, {fjT(1, 0), fjLand(0, 2)}).ok && stateHash(g) == before);   // one of YOUR Creatures
    CHECK(g.activateWithTargets(0, false, {fjT(0, 1), fjLand(0, 3)}).ok);
    CHECK(!g.player(0).lanes[1].creature && g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->name == "Other");
    CHECK(g.player(0).lanes[0].exhausted && !g.canActivate(0, false).ok);                              // it Floops: once
    // it may move itself (the Floop state goes with it)
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPut(h, 0, 0, fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8));
    CHECK(h.activateWithTargets(0, false, {fjT(0, 0), fjLand(0, 2)}).ok);
    CHECK(!h.player(0).lanes[0].creature && h.player(0).lanes[2].creature && h.player(0).lanes[2].exhausted && h.player(0).lanes[2].flooped);
    // no empty Lane: it cannot be used
    Game f = fjGame(kAllBlue, kAllCorn);
    for (int i = 0; i < 4; ++i) fjPut(f, 0, i, fjPlain("Full" + std::to_string(i), fjBlue, 1, 6));
    fjPut(f, 0, 0, fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8));
    CHECK(!f.canActivate(0, false).ok);
    // not in the opening turn
    Game o = mixedGame(kAllBlue, kAllCorn);
    fjPut(o, 0, 0, fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8));
    CHECK(!o.canActivate(0, false).ok);
}

void testFieldReaper() {
    // To play this card, you must discard a card. When Field Reaper enters play, move target Creature in this Lane to an adjacent empty Lane you control.
    auto setup = [] {
        Game g = fjGame(kAllCorn, kAllBlue);
        g.mutablePlayerForTests(0).hand = {fjCreature(fjids::FieldReaper, "Field Reaper", fjCorn, 2, 1, 4), creature(9120, "Fodder", fjBlue, 1, 1, 1)};
        return g;
    };
    // the cost: at least one OTHER card must be discardable
    Game lone = fjGame(kAllCorn, kAllBlue);
    lone.mutablePlayerForTests(0).hand = {fjCreature(fjids::FieldReaper, "Field Reaper", fjCorn, 2, 1, 4)};
    CHECK(!lone.canPlay(0, 1).ok);
    Game g = setup();
    fjPut(g, 1, 1, fjPlain("Foe", fjBlue, 4, 9));
    CHECK(g.canPlay(0, 1).ok && g.playCard(0, 1).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Discard && g.pendingChoice()->player == 0);   // the cost comes first
    CHECK(applyCommand(g, Command::discard(0)).ok);
    CHECK(fjCountId(g.player(0).discard, 9120) == 1 && g.player(0).hand.empty());
    CHECK(fjPickPending(g, 4));                                     // {Reaper, Foe} x {Lane 1, Lane 3}
    CHECK(fjHasLabel(g, "Foe") && fjHasLabel(g, "Field Reaper"));
    // pick "Foe -> Lane 1" (index 2: pairs are ordered Reaper->0, Reaper->2, Foe->0, Foe->2 for lane index 1; labels carry the Lane number)
    int foeToFirst = -1;
    for (int i = 0; i < 4; ++i) {
        const std::string& label = g.pendingChoice()->options[static_cast<std::size_t>(i)].label;
        if (label.find("Foe") != std::string::npos && label.find("para a faixa 1") != std::string::npos) foeToFirst = i;
    }
    CHECK(foeToFirst >= 0 && fjPick(g, foeToFirst));
    CHECK(!g.player(1).lanes[1].creature && g.player(0).lanes[0].creature && g.player(0).lanes[0].creature->name == "Foe");   // it changed sides
    CHECK(g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->name == "Field Reaper");
    // the Reaper itself can be the one that moves
    Game h = setup();
    fjPut(h, 1, 1, fjPlain("Foe", fjBlue, 4, 9));
    CHECK(h.playCard(0, 1).ok && applyCommand(h, Command::discard(0)).ok && fjPickPending(h, 4));
    int reaperToThird = -1;
    for (int i = 0; i < 4; ++i) {
        const std::string& label = h.pendingChoice()->options[static_cast<std::size_t>(i)].label;
        if (label.find("Field Reaper") != std::string::npos && label.find("para a faixa 3") != std::string::npos) reaperToThird = i;
    }
    CHECK(reaperToThird >= 0 && fjPick(h, reaperToThird));
    CHECK(!h.player(0).lanes[1].creature && h.player(0).lanes[2].creature && h.player(0).lanes[2].creature->name == "Field Reaper" && h.player(1).lanes[1].creature);
    // nothing across from it: only the Reaper can move
    Game e = setup();
    CHECK(e.playCard(0, 0).ok && applyCommand(e, Command::discard(0)).ok);
    CHECK(!e.pendingChoice() && e.player(0).lanes[1].creature && e.player(0).lanes[1].creature->name == "Field Reaper");   // one adjacent Lane only: no question
    // no adjacent empty Lane: the discard is still paid and nothing moves
    Game n = setup();
    fjPut(n, 0, 0, fjPlain("Left", fjBlue, 1, 5));
    fjPut(n, 0, 2, fjPlain("Right", fjBlue, 1, 5));
    fjPut(n, 1, 1, fjPlain("Foe", fjBlue, 4, 9));
    CHECK(n.playCard(0, 1).ok && applyCommand(n, Command::discard(0)).ok && !n.pendingChoice());
    CHECK(n.player(1).lanes[1].creature && n.player(0).lanes[1].creature->name == "Field Reaper");
    // a Creature hidden by Cave of Solitude cannot be chosen
    Game s = setup();
    fjPut(s, 1, 1, fjPlain("Hidden", fjBlue, 4, 9));
    s.mutablePlayerForTests(1).lanes[1].shielded = true;
    CHECK(s.playCard(0, 1).ok && applyCommand(s, Command::discard(0)).ok && fjPickPending(s, 2) && !fjHasLabel(s, "Hidden"));
    // the bot takes the opposing Creature
    Game b = setup();
    fjPut(b, 1, 1, fjPlain("Foe", fjBlue, 4, 9));
    CHECK(b.playCard(0, 1).ok && botResolveChoice(b, 0) && botResolveChoice(b, 0));
    CHECK(b.player(0).lanes[0].creature && b.player(0).lanes[0].creature->name == "Foe");
}

void testHeavenlyGazer() {
    // FLOOP >>> Put a Spell from your discard pile on top of your deck.
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjCreature(fjids::HeavenlyGazer, "Heavenly Gazer", fjBlue, 1, 2, 5));
    g.mutablePlayerForTests(0).discard = {creature(9130, "NotASpell", fjBlue, 1, 1, 1), spell(9131, "SpellA", fjBlue, 1), spell(9132, "SpellB", fjBlue, 3)};
    const std::size_t deck = g.player(0).deck.size();
    CHECK(g.activateWithTargets(0, false, {}).ok && fjPickPending(g, 2));   // only the Spells are offered
    CHECK(!fjHasLabel(g, "NotASpell"));
    CHECK(fjPick(g, 0));
    CHECK(g.player(0).deck.size() == deck + 1 && g.player(0).deck.back().type == CardType::Spell && g.player(0).discard.size() == 2);
    CHECK(g.player(0).lanes[0].exhausted && !g.canActivate(0, false).ok);
    // one Spell: no question; and it is the next card drawn
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPut(h, 0, 0, fjCreature(fjids::HeavenlyGazer, "Heavenly Gazer", fjBlue, 1, 2, 5));
    h.mutablePlayerForTests(0).discard = {spell(9131, "SpellA", fjBlue, 1)};
    CHECK(h.activateWithTargets(0, false, {}).ok && !h.pendingChoice() && h.player(0).deck.back().id == 9131 && h.player(0).discard.empty());
    CHECK(h.drawWithActions(1).ok && fjCountId(h.player(0).hand, 9131) == 1);   // it is the next card drawn
    // no Spell in the discard pile: nothing to put (the Floop is spent)
    Game n = fjGame(kAllBlue, kAllCorn);
    fjPut(n, 0, 0, fjCreature(fjids::HeavenlyGazer, "Heavenly Gazer", fjBlue, 1, 2, 5));
    n.mutablePlayerForTests(0).discard = {creature(9130, "NotASpell", fjBlue, 1, 1, 1)};
    const std::size_t nd = n.player(0).deck.size();
    CHECK(n.activateWithTargets(0, false, {}).ok && n.player(0).deck.size() == nd && n.player(0).lanes[0].exhausted);
}



void testLegionOfEarlings() {
    // When Legion of Earlings enters play, you may return target Creature in this Lane to its owner's hand.
    auto setup = [] {
        Game g = fjGame(kAllCorn, kAllBlue);
        g.mutablePlayerForTests(0).hand = {fjCreature(fjids::LegionOfEarlings, "Legion of Earlings", fjCorn, 2, 2, 8)};
        return g;
    };
    Game g = setup();
    fjPut(g, 1, 0, fjPlain("Foe", fjBlue, 3, 9));
    CHECK(g.playCard(0, 0).ok && fjPickPending(g, 2) && g.pendingChoice()->optional);
    CHECK(fjPick(g, 1));                                             // the Creature across from it goes back to ITS owner's hand
    CHECK(!g.player(1).lanes[0].creature && fjCountId(g.player(1).hand, 1) == 1 && g.player(0).lanes[0].creature);
    // it is a "may": declining leaves everything
    Game h = setup();
    fjPut(h, 1, 0, fjPlain("Foe", fjBlue, 3, 9));
    CHECK(h.playCard(0, 0).ok && applyCommand(h, Command::decline()).ok);
    CHECK(h.player(1).lanes[0].creature && h.player(0).lanes[0].creature && !h.pendingChoice());
    // the Legion itself is a Creature in this Lane
    Game s = setup();
    CHECK(s.playCard(0, 0).ok && fjPickPending(s, 1) && fjPick(s, 0));
    CHECK(!s.player(0).lanes[0].creature && s.player(0).hand.size() == 1);
    // a Creature that is mine standing across from it (owned by me) returns to MY hand
    Game o = setup();
    Card mine = fjPlain("Mine", fjBlue, 3, 9);
    mine.owner = 0;
    o.mutablePlayerForTests(1).lanes[0].creature = mine;
    CHECK(o.playCard(0, 0).ok && fjPick(o, 1));
    CHECK(fjCountId(o.player(0).hand, 1) == 1 && fjCountId(o.player(1).hand, 1) == 0);
    // a Creature hidden by Cave of Solitude cannot be targeted
    Game c = setup();
    fjPut(c, 1, 0, fjPlain("Hidden", fjBlue, 3, 9));
    c.mutablePlayerForTests(1).lanes[0].shielded = true;
    CHECK(c.playCard(0, 0).ok && fjPickPending(c, 1) && !fjHasLabel(c, "Hidden"));
    // a Creature in another Lane is not "in this Lane"
    Game l = setup();
    fjPut(l, 1, 2, fjPlain("Far", fjBlue, 3, 9));
    CHECK(l.playCard(0, 0).ok && fjPickPending(l, 1) && !fjHasLabel(l, "Far"));
    // the bot returns the foe but keeps its own Legion
    Game b = setup();
    CHECK(b.playCard(0, 0).ok && botResolveChoice(b, 0) && b.player(0).lanes[0].creature);
    Game d = setup();
    fjPut(d, 1, 0, fjPlain("Foe", fjBlue, 3, 9));
    CHECK(d.playCard(0, 0).ok && botResolveChoice(d, 0) && !d.player(1).lanes[0].creature && d.player(0).lanes[0].creature);
}

void testPatchyThePumpkin() {
    // FLOOP >>> Deal 1 damage to target Creature. Do this once for each Cornfield Landscape you control. (May only target each Creature once.)
    auto setup = [](std::array<LandscapeType, 4> lands) {
        Game g = fjGame(lands, kAllBlue);
        fjPut(g, 0, 0, fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5));
        fjPut(g, 0, 1, fjPlain("Ally", fjBlue, 1, 9));
        fjPut(g, 1, 0, fjPlain("Foe0", fjBlue, 1, 9));
        fjPut(g, 1, 1, fjPlain("Foe1", fjBlue, 1, 9));
        fjPut(g, 1, 2, fjPlain("Foe2", fjBlue, 1, 9));
        return g;
    };
    auto damageOf = [](const Game& g) {
        int total = 0, hit = 0;
        for (int s = 0; s < 2; ++s) {
            for (const Lane& l : g.player(s).lanes) {
                total += l.damage;
                hit += l.damage > 0;
            }
        }
        return std::make_pair(total, hit);
    };
    Game g = setup({fjCorn, fjCorn, fjCorn, fjBlue});               // 3 Cornfields: three points of damage, on three different Creatures
    CHECK(g.activateWithTargets(0, false, {}).ok);
    CHECK(fjPickPending(g, 5) && fjPick(g, 1));                     // 5 Creatures in play
    CHECK(fjPickPending(g, 4) && fjPick(g, 1));                     // the one just hit cannot be chosen again
    CHECK(fjPickPending(g, 3) && fjPick(g, 1));
    CHECK(!g.pendingChoice() && damageOf(g).first == 3 && damageOf(g).second == 3);
    CHECK(g.player(0).lanes[0].exhausted && !g.canActivate(0, false).ok);
    // one Cornfield: one point
    Game h = setup({fjCorn, fjBlue, fjBlue, fjBlue});
    CHECK(h.activateWithTargets(0, false, {}).ok && fjPickPending(h, 5) && fjPick(h, 0));
    CHECK(!h.pendingChoice() && damageOf(h) == std::make_pair(1, 1));
    // no Cornfield Landscape: the Floop is spent and nothing is hit
    Game n = setup({fjBlue, fjBlue, fjBlue, fjBlue});
    CHECK(n.activateWithTargets(0, false, {}).ok && !n.pendingChoice() && damageOf(n).first == 0 && n.player(0).lanes[0].exhausted);
    // facedown Cornfields do not count
    Game f = setup({fjCorn, fjCorn, fjCorn, fjCorn});
    f.mutablePlayerForTests(0).lanes[2].faceDown = true;
    f.mutablePlayerForTests(0).lanes[3].faceDown = true;
    CHECK(f.activateWithTargets(0, false, {}).ok && fjPick(f, 0) && fjPick(f, 0) && !f.pendingChoice() && damageOf(f) == std::make_pair(2, 2));
    // more Cornfields than Creatures: it stops when every Creature was hit once
    Game m = fjGame(kAllCorn, kAllBlue);
    fjPut(m, 0, 0, fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5));
    fjPut(m, 1, 0, fjPlain("Foe", fjBlue, 1, 9));
    CHECK(m.activateWithTargets(0, false, {}).ok && fjPickPending(m, 2) && fjPick(m, 0));
    CHECK(!m.pendingChoice() && damageOf(m) == std::make_pair(2, 2));   // the last one was the only option: no question
    // a Creature destroyed by a point is not a target of the next one
    Game k = fjGame({fjCorn, fjCorn, fjBlue, fjBlue}, kAllBlue);
    fjPut(k, 0, 0, fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5));
    fjPut(k, 1, 0, fjPlain("Fragile", fjBlue, 1, 1));
    fjPut(k, 1, 1, fjPlain("Sturdy", fjBlue, 1, 9));
    CHECK(k.activateWithTargets(0, false, {}).ok && fjPickPending(k, 3));
    int fragile = -1;
    for (int i = 0; i < 3; ++i) if (k.pendingChoice()->options[static_cast<std::size_t>(i)].label.find("Fragile") != std::string::npos) fragile = i;
    CHECK(fragile >= 0 && fjPick(k, fragile));
    CHECK(!k.player(1).lanes[0].creature && fjPickPending(k, 2) && !fjHasLabel(k, "Fragile"));
    // a Creature hidden by Cave of Solitude is not offered
    Game c = setup({fjCorn, fjBlue, fjBlue, fjBlue});
    c.mutablePlayerForTests(1).lanes[0].shielded = true;
    CHECK(c.activateWithTargets(0, false, {}).ok && fjPickPending(c, 4));
    // not in the opening turn; the bot uses it only when something can be hit
    Game o = mixedGame(kAllCorn, kAllBlue);
    fjPut(o, 0, 0, fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5));
    CHECK(!o.activateWithTargets(0, false, {}).ok);
    Game b = setup({fjCorn, fjCorn, fjBlue, fjBlue});
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0) && botResolveChoice(b, 0));
    CHECK(damageOf(b) == std::make_pair(2, 2) && b.player(0).lanes[0].damage == 0 && b.player(0).lanes[1].damage == 0);   // it hits the foes
}

void testPsionicArchitect() {
    // When Psionic Architect enters play, you may ready one of your Flooped Creatures.
    auto setup = [] {
        Game g = fjGame(kAllBlue, kAllCorn);
        fjPut(g, 0, 0, fjPlain("Flooped", fjBlue, 2, 6));
        fjPut(g, 0, 1, fjPlain("Fought", fjBlue, 2, 6));
        g.mutablePlayerForTests(0).lanes[0].exhausted = true;
        g.mutablePlayerForTests(0).lanes[0].flooped = true;
        g.mutablePlayerForTests(0).lanes[1].exhausted = true;          // tired from a fight: not "Flooped"
        g.mutablePlayerForTests(0).hand = {fjCreature(fjids::PsionicArchitect, "Psionic Architect", fjBlue, 1, 2, 6)};
        return g;
    };
    Game g = setup();
    CHECK(g.playCard(0, 2).ok && fjPickPending(g, 1) && g.pendingChoice()->optional);
    CHECK(fjPick(g, 0));
    CHECK(!g.player(0).lanes[0].exhausted && !g.player(0).lanes[0].flooped && g.player(0).lanes[1].exhausted);
    Game h = setup();
    CHECK(h.playCard(0, 2).ok && applyCommand(h, Command::decline()).ok);
    CHECK(h.player(0).lanes[0].exhausted && h.player(0).lanes[0].flooped);
    Game two = setup();
    fjPut(two, 0, 3, fjPlain("Floop2", fjBlue, 2, 6));
    two.mutablePlayerForTests(0).lanes[3].exhausted = true;
    two.mutablePlayerForTests(0).lanes[3].flooped = true;
    CHECK(two.playCard(0, 2).ok && fjPickPending(two, 2) && fjPick(two, 1));
    CHECK(two.player(0).lanes[0].flooped && !two.player(0).lanes[3].flooped);
    // nothing flooped: no question; the opponent's Flooped Creatures are not eligible
    Game n = fjGame(kAllBlue, kAllCorn);
    fjPut(n, 1, 0, fjPlain("FoeFlooped", fjCorn, 2, 6));
    n.mutablePlayerForTests(1).lanes[0].exhausted = true;
    n.mutablePlayerForTests(1).lanes[0].flooped = true;
    n.mutablePlayerForTests(0).hand = {fjCreature(fjids::PsionicArchitect, "Psionic Architect", fjBlue, 1, 2, 6)};
    CHECK(n.playCard(0, 0).ok && !n.pendingChoice() && n.player(1).lanes[0].flooped);
    // it may be used to Floop again
    Game r = setup();
    r.mutablePlayerForTests(0).lanes[0].creature = fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5);
    CHECK(r.playCard(0, 2).ok && fjPick(r, 0) && r.canActivate(0, false).ok);
}

void testPunkCatAndWoadBlood() {
    // Punk Cat: Each Creature that changed Lanes this turn has +2 ATK. Woad Blood: the same, once, as a Spell.
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjPlain("Walker", fjBlue, 2, 9));
    fjPut(g, 0, 1, fjPlain("Stayer", fjBlue, 2, 9));
    fjPut(g, 1, 0, fjPlain("FoeWalker", fjCorn, 3, 9));
    ScriptAccess a(g);
    a.moveCreature(0, 0, 3);                                         // moved BEFORE Punk Cat is in play: still counts
    a.moveCreature(1, 0, 2);
    CHECK(g.effectiveAttack(0, 3) == 2 && g.effectiveAttack(1, 2) == 3);
    fjPut(g, 0, 2, fjCreature(fjids::PunkCat, "Punk Cat", fjBlue, 1, 2, 6));
    CHECK(g.effectiveAttack(0, 3) == 4);                             // the Creature that changed Lanes
    CHECK(g.effectiveAttack(0, 1) == 2);                             // the one that did not
    CHECK(g.effectiveAttack(1, 2) == 5);                             // every Creature, the opponent's too
    CHECK(g.effectiveAttack(0, 2) == 2);                             // Punk Cat itself did not move
    a.moveCreature(0, 2, 0);                                         // now it moves itself
    CHECK(g.effectiveAttack(0, 0) == 4);
    a.swapCreatures(0, 1, 3);                                        // a swap moves both
    CHECK(g.effectiveAttack(0, 1) == 4 && g.effectiveAttack(0, 3) == 4);
    // the bonus lasts for the turn the Creature moved in
    g.endTurn();
    while (g.activePlayer() != 0) g.endTurn();
    CHECK(g.effectiveAttack(0, 1) == 2 && g.effectiveAttack(1, 2) == 3);
    // without a Punk Cat nothing happens
    Game n = fjGame(kAllBlue, kAllCorn);
    fjPut(n, 0, 0, fjPlain("Walker", fjBlue, 2, 9));
    ScriptAccess b(n);
    b.moveCreature(0, 0, 1);
    CHECK(n.effectiveAttack(0, 1) == 2);
    // two Punk Cats: +2 each
    fjPut(n, 0, 2, fjCreature(fjids::PunkCat, "Punk Cat", fjBlue, 1, 2, 6));
    fjPut(n, 0, 3, fjCreature(fjids::PunkCat, "Punk Cat", fjBlue, 1, 2, 6));
    CHECK(n.effectiveAttack(0, 1) == 6);

    // Woad Blood
    Game w = fjGame(kAllBlue, kAllCorn);
    fjPut(w, 0, 0, fjPlain("Walker", fjBlue, 2, 9));
    fjPut(w, 0, 1, fjPlain("Stayer", fjBlue, 2, 9));
    fjPut(w, 1, 0, fjPlain("FoeWalker", fjCorn, 3, 9));
    fjPut(w, 1, 1, fjPlain("FoeStayer", fjCorn, 3, 9));
    ScriptAccess c(w);
    c.moveCreature(0, 0, 2);
    c.moveCreature(1, 0, 2);
    w.mutablePlayerForTests(0).hand = {scripted(fjids::WoadBlood, "Woad Blood", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(w.playCard(0, 0).ok);
    CHECK(w.effectiveAttack(0, 2) == 4 && w.effectiveAttack(0, 1) == 2 && w.effectiveAttack(1, 2) == 5 && w.effectiveAttack(1, 1) == 3);
    CHECK(w.player(0).lanes[2].tempAtk == 2 && w.player(0).lanes[1].tempAtk == 0);
    w.endTurn();
    CHECK(w.player(0).lanes[2].tempAtk == 0);                        // for the rest of the turn only
    // nothing moved: nothing happens; a Creature that moved in an EARLIER turn is not affected
    Game z = fjGame(kAllBlue, kAllCorn);
    fjPut(z, 0, 0, fjPlain("Walker", fjBlue, 2, 9));
    ScriptAccess d(z);
    d.moveCreature(0, 0, 1);
    z.endTurn();
    z.endTurn();
    z.mutablePlayerForTests(0).hand = {scripted(fjids::WoadBlood, "Woad Blood", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(z.playCard(0, 0).ok && z.effectiveAttack(0, 1) == 2);

    // it lasts for the turn it is played in: Creatures that change Lanes AFTER the Spell get the bonus too, once however often they move
    Game y = fjGame(kAllBlue, kAllCorn);
    fjPut(y, 0, 0, fjPlain("Walker", fjBlue, 2, 9));
    fjPut(y, 0, 1, fjPlain("Stayer", fjBlue, 2, 9));
    fjPut(y, 1, 0, fjPlain("FoeWalker", fjCorn, 3, 9));
    y.mutablePlayerForTests(0).hand = {scripted(fjids::WoadBlood, "Woad Blood", CardType::Spell, LandscapeType::Rainbow, 0),
                                       scripted(fjids::WoadBlood, "Woad Blood", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(y.playCard(0, 0).ok && y.effectiveAttack(0, 0) == 2);      // nobody has moved yet
    ScriptAccess e(y);
    e.moveCreature(0, 0, 3);
    CHECK(y.effectiveAttack(0, 3) == 4);
    e.moveCreature(0, 3, 2);                                          // moving again does not add it again
    CHECK(y.effectiveAttack(0, 2) == 4);
    e.moveCreature(1, 0, 1);
    CHECK(y.effectiveAttack(1, 1) == 5 && y.effectiveAttack(0, 1) == 2);
    e.swapCreatures(0, 1, 3);                                         // the Stayer moves by a swap: it gets it too
    CHECK(y.effectiveAttack(0, 3) == 4);
    CHECK(y.playCard(0, 0).ok);                                       // a second Woad Blood adds its own +2
    CHECK(y.effectiveAttack(0, 2) == 6 && y.effectiveAttack(1, 1) == 7 && y.effectiveAttack(0, 3) == 6);
    y.endTurn();
    while (y.activePlayer() != 0) y.endTurn();                        // "this turn" is over
    ScriptAccess f(y);
    f.moveCreature(0, 2, 0);
    CHECK(y.effectiveAttack(0, 0) == 2 && y.effectiveAttack(0, 3) == 2);
}

void testThePig() {
    // FLOOP >>> Flip target Cornfield Landscape in this Lane face down.
    Game g = fjGame({fjCorn, fjCorn, fjBlue, fjBlue}, {fjCorn, fjBlue, fjCorn, fjBlue});
    fjPut(g, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    CHECK(g.activateWithTargets(0, false, {}).ok && fjPickPending(g, 2));      // my Cornfield and the opposing one in this Lane
    CHECK(fjPick(g, 1));
    CHECK(g.player(1).lanes[0].faceDown && !g.player(0).lanes[0].faceDown && !g.player(0).lanes[1].faceDown && !g.player(1).lanes[2].faceDown);
    CHECK(g.player(0).lanes[0].exhausted);
    // only the Landscape of its own Lane: the Cornfield next door is not a choice
    Game h = fjGame({fjBlue, fjCorn, fjBlue, fjBlue}, {fjBlue, fjCorn, fjBlue, fjBlue});
    fjPut(h, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    CHECK(!h.canActivate(0, false).ok);                                         // no Cornfield Landscape in this Lane
    // one Cornfield in this Lane: no question (it may be my own)
    Game o = fjGame({fjCorn, fjBlue, fjBlue, fjBlue}, kAllBlue);
    fjPut(o, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    CHECK(o.activateWithTargets(0, false, {}).ok && !o.pendingChoice() && o.player(0).lanes[0].faceDown);
    // a Landscape that is already facedown is not a Cornfield Landscape
    Game f = fjGame({fjCorn, fjBlue, fjBlue, fjBlue}, {fjCorn, fjBlue, fjBlue, fjBlue});
    f.mutablePlayerForTests(0).lanes[0].faceDown = true;
    fjPut(f, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    CHECK(f.activateWithTargets(0, false, {}).ok && !f.pendingChoice() && f.player(1).lanes[0].faceDown);
    // the effect on the cards that count Cornfields: a Corn Dog on the flipped Landscape loses a point of DEF
    Game d = fjGame(kAllCorn, kAllBlue);
    fjPut(d, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    fjPut(d, 0, 1, fjCreature(fjids::CornDog, "Corn Dog", fjCorn, 1, 0, 12));
    CHECK(d.effectiveDefense(0, 1) == 16 && d.activateWithTargets(0, false, {}).ok && d.effectiveDefense(0, 1) == 15);
    // the bot flips the opposing Cornfield only
    Game b = fjGame({fjCorn, fjBlue, fjBlue, fjBlue}, {fjCorn, fjBlue, fjBlue, fjBlue});
    fjPut(b, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0) && b.player(1).lanes[0].faceDown && !b.player(0).lanes[0].faceDown);
    Game own = fjGame({fjCorn, fjBlue, fjBlue, fjBlue}, kAllBlue);
    fjPut(own, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    CHECK(!botTryPlay(own, 0) && !own.player(0).lanes[0].faceDown);              // it would only flip its own Landscape
}

void testUniKnight() {
    // Pay 1 action >>> Target Creature in this Lane has -10 ATK this turn.
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjCreature(fjids::UniKnight, "Uni-Knight", fjBlue, 1, 3, 4));
    fjPut(g, 1, 0, fjPlain("Foe", fjCorn, 7, 9));
    CHECK(g.canActivate(0, false).ok);
    const int actions = g.actionsLeft();
    CHECK(g.activateWithTargets(0, false, {}).ok && fjPickPending(g, 2));
    CHECK(g.actionsLeft() == actions - 1);                                      // paid with an Action, not a Floop
    CHECK(fjPick(g, 1));
    CHECK(g.effectiveAttack(1, 0) == 0 && g.player(1).lanes[0].tempAtk == -10 && g.effectiveAttack(0, 0) == 3);
    CHECK(!g.player(0).lanes[0].exhausted);                                     // it can still fight
    // it may be used again (each time costs an Action) and it can hit its own Uni-Knight too
    CHECK(g.activateWithTargets(0, false, {}).ok && fjPick(g, 0));
    CHECK(g.effectiveAttack(0, 0) == 0 && g.actionsLeft() == 0);
    CHECK(!g.canActivate(0, false).ok);                                         // no Actions left
    // "this turn": it wears off
    g.endTurn();
    CHECK(g.player(1).lanes[0].tempAtk == 0 && g.player(0).lanes[0].tempAtk == 0);
    // alone in the Lane the only target is itself: no question
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPut(h, 0, 0, fjCreature(fjids::UniKnight, "Uni-Knight", fjBlue, 1, 3, 4));
    CHECK(h.activateWithTargets(0, false, {}).ok && !h.pendingChoice() && h.effectiveAttack(0, 0) == 0);
    // Creatures in other Lanes are not "in this Lane"; a hidden Creature is not targetable
    Game o = fjGame(kAllBlue, kAllCorn);
    fjPut(o, 0, 0, fjCreature(fjids::UniKnight, "Uni-Knight", fjBlue, 1, 3, 4));
    fjPut(o, 1, 1, fjPlain("Other", fjCorn, 7, 9));
    fjPut(o, 1, 0, fjPlain("Hidden", fjCorn, 7, 9));
    o.mutablePlayerForTests(1).lanes[0].shielded = true;
    CHECK(o.activateWithTargets(0, false, {}).ok && !o.pendingChoice() && o.effectiveAttack(1, 1) == 7 && o.effectiveAttack(1, 0) == 7);
    // it is not a Floop: it works in the opening turn too
    Game p = mixedGame(kAllBlue, kAllCorn);
    fjPut(p, 0, 0, fjCreature(fjids::UniKnight, "Uni-Knight", fjBlue, 1, 3, 4));
    fjPut(p, 1, 0, fjPlain("Foe", fjCorn, 7, 9));
    CHECK(p.activateWithTargets(0, false, {}).ok && fjPick(p, 1) && p.effectiveAttack(1, 0) == 0);
    // the bot weakens a strong Creature when it has an Action to spare
    Game b = fjGame(kAllBlue, kAllCorn);
    fjPut(b, 0, 0, fjCreature(fjids::UniKnight, "Uni-Knight", fjBlue, 1, 3, 4));
    fjPut(b, 1, 0, fjPlain("Foe", fjCorn, 7, 9));
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0) && b.effectiveAttack(1, 0) == 0 && b.effectiveAttack(0, 0) == 3);
}

void testWoadicMarauder() {
    // When Woadic Marauder changes Lanes during a turn, draw a card.
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjCreature(fjids::WoadicMarauder, "Woadic Marauder", fjBlue, 2, 3, 9));
    fjPut(g, 0, 1, fjPlain("Other", fjBlue, 2, 6));
    ScriptAccess a(g);
    a.moveCreature(0, 1, 2);                                         // another Creature moves: nothing
    CHECK(g.player(0).hand.empty());
    a.moveCreature(0, 0, 3);
    CHECK(g.player(0).hand.size() == 1);
    a.swapCreatures(0, 3, 2);                                        // swapped with another: it changes Lanes too (and so does the other one)
    CHECK(g.player(0).hand.size() == 2);
    a.swapCreatures(0, 2, 1);                                        // the swap with an empty Lane moves it
    CHECK(g.player(0).hand.size() == 3);
    a.swapCreatures(0, 2, 3);                                        // nothing of it moves
    CHECK(g.player(0).hand.size() == 3);
    // the Dragon Claw / Teleport way
    Game t = fjGame(kAllBlue, kAllCorn);
    fjPut(t, 0, 0, fjCreature(fjids::WoadicMarauder, "Woadic Marauder", fjBlue, 2, 3, 9));
    t.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(t.playCard(0, 0, std::nullopt).ok == false);               // needs its two targets
    CHECK(t.playCardWithTargets(0, 0, {fjT(0, 0), fjLand(0, 2)}).ok);
    CHECK(t.player(0).hand.size() == 1 && t.player(0).hand[0].type == CardType::Creature);   // the drawn card (a filler)
    // it also draws during the opponent's turn: a creature of player A moved by player B's effect
    Game o = fjGame(kAllBlue, kAllCorn, 3);
    fjPut(o, 0, 0, fjCreature(fjids::WoadicMarauder, "Woadic Marauder", fjBlue, 2, 3, 9));
    ScriptAccess b(o);
    b.moveCreature(0, 0, 1);
    CHECK(o.player(0).hand.size() == 1 && o.player(1).hand.empty());
    // control changing sides is a change of Lane as well: the new controller draws
    Game s = fjGame(kAllBlue, kAllCorn);
    fjPut(s, 0, 0, fjCreature(fjids::WoadicMarauder, "Woadic Marauder", fjBlue, 2, 3, 9));
    ScriptAccess c(s);
    c.moveCreatureTo(0, 0, 1, 2);
    CHECK(s.player(1).hand.size() == 1 && s.player(0).hand.empty());
}

// ---------------------------------------------------------------- Spells

void testCrossPollination() {
    // Each of your Cornfield Creatures has +1 ATK this turn for each different Landscape type you control.
    Game g = fjGame(fjMixedLands, kAllCorn);                           // Cornfield, Blue, Cornfield, Sandy: 3 types
    fjPut(g, 0, 0, fjCreature(fjids::CornRonin, "Corn Ronin", fjCorn, 1, 1, 6));
    fjPut(g, 0, 1, fjPlain("Blue", fjBlue, 2, 6));
    fjPut(g, 0, 2, fjPlain("Corn", fjCorn, 2, 6));
    fjPut(g, 0, 3, creature(1, "Rainbow", LandscapeType::Rainbow, 0, 2, 6));
    fjPut(g, 1, 0, fjPlain("FoeCorn", fjCorn, 2, 6));
    g.mutablePlayerForTests(0).hand = {scripted(fjids::CrossPollination, "Cross Pollination", CardType::Spell, LandscapeType::Rainbow, 2)};
    const int ronin = g.effectiveAttack(0, 0);
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveAttack(0, 0) == ronin + 3 && g.effectiveAttack(0, 2) == 2 + 3);
    CHECK(g.effectiveAttack(0, 1) == 2 && g.effectiveAttack(0, 3) == 2 && g.effectiveAttack(1, 0) == 2);   // only your Cornfield Creatures
    g.endTurn();
    CHECK(g.player(0).lanes[2].tempAtk == 0);                          // "this turn"
    // a facedown Landscape has no type, so it is not a different type
    Game h = fjGame(fjMixedLands, kAllCorn);
    h.mutablePlayerForTests(0).lanes[3].faceDown = true;
    fjPut(h, 0, 2, fjPlain("Corn", fjCorn, 2, 6));
    h.mutablePlayerForTests(0).hand = {scripted(fjids::CrossPollination, "Cross Pollination", CardType::Spell, LandscapeType::Rainbow, 2)};
    CHECK(h.playCard(0, 0).ok && h.effectiveAttack(0, 2) == 2 + 2);
    // all the same type: +1
    Game s = fjGame(kAllCorn, kAllCorn);
    fjPut(s, 0, 2, fjPlain("Corn", fjCorn, 2, 6));
    s.mutablePlayerForTests(0).hand = {scripted(fjids::CrossPollination, "Cross Pollination", CardType::Spell, LandscapeType::Rainbow, 2)};
    CHECK(s.playCard(0, 0).ok && s.effectiveAttack(0, 2) == 3);
    // no Cornfield Creature: nothing, and it is still a legal play
    Game n = fjGame(fjMixedLands, kAllCorn);
    n.mutablePlayerForTests(0).hand = {scripted(fjids::CrossPollination, "Cross Pollination", CardType::Spell, LandscapeType::Rainbow, 2)};
    CHECK(n.playCard(0, 0).ok && fjCountId(n.player(0).discard, fjids::CrossPollination) == 1);
    // the bot casts it with two or more ready Cornfield Creatures
    Game b = fjGame(fjMixedLands, kAllCorn);
    fjPut(b, 0, 0, fjPlain("Corn", fjCorn, 2, 6));
    fjPut(b, 0, 2, fjPlain("Corn", fjCorn, 2, 6));
    b.mutablePlayerForTests(0).hand = {scripted(fjids::CrossPollination, "Cross Pollination", CardType::Spell, LandscapeType::Rainbow, 2)};
    CHECK(botTryPlay(b, 0) && b.effectiveAttack(0, 0) == 5);
}

void testReclaimLandscape() {
    // You may flip one of your Landscapes face up, and you may move one of your Buildings to any of your Lanes without one.
    auto setup = [] {
        Game g = fjGame(kAllCorn, kAllBlue);
        g.mutablePlayerForTests(0).lanes[1].faceDown = true;
        g.mutablePlayerForTests(0).lanes[3].faceDown = true;
        fjPutBuilding(g, 0, 0, building(9150, "Hut A", fjCorn, 1));
        fjPutBuilding(g, 0, 1, building(9151, "Hut B", fjCorn, 1));
        g.mutablePlayerForTests(0).lanes[0].buildingFlooped = true;
        g.mutablePlayerForTests(0).hand = {scripted(fjids::ReclaimLandscape, "Reclaim Landscape", CardType::Spell, LandscapeType::Rainbow, 0)};
        return g;
    };
    Game g = setup();
    CHECK(g.playCard(0, 0).ok && fjPickPending(g, 2) && g.pendingChoice()->optional);   // which facedown Landscape
    CHECK(fjPick(g, 1));
    CHECK(g.player(0).lanes[1].faceDown && !g.player(0).lanes[3].faceDown);
    CHECK(fjPickPending(g, 4) && g.pendingChoice()->optional);                           // 2 Buildings x 2 Lanes without one
    int toThird = -1;
    for (int i = 0; i < 4; ++i) {
        const std::string& label = g.pendingChoice()->options[static_cast<std::size_t>(i)].label;
        if (label.find("Hut A") != std::string::npos && label.find("para a faixa 3") != std::string::npos) toThird = i;
    }
    CHECK(toThird >= 0 && fjPick(g, toThird));
    CHECK(!g.player(0).lanes[0].building && g.player(0).lanes[2].building && g.player(0).lanes[2].building->name == "Hut A" && g.player(0).lanes[1].building);
    CHECK(g.player(0).lanes[2].buildingFlooped && !g.player(0).lanes[0].buildingFlooped);   // the Floop state goes with it
    CHECK(fjCountId(g.player(0).discard, fjids::ReclaimLandscape) == 1 && !g.pendingChoice());
    // both are "may": declining the first does not skip the second, declining the second changes nothing
    Game h = setup();
    CHECK(h.playCard(0, 0).ok && applyCommand(h, Command::decline()).ok);
    CHECK(h.player(0).lanes[1].faceDown && h.player(0).lanes[3].faceDown && fjPickPending(h, 4));
    CHECK(applyCommand(h, Command::decline()).ok && h.player(0).lanes[0].building && !h.player(0).lanes[2].building && !h.pendingChoice());
    // flip only: no Building to move
    // (the single facedown Landscape is still a "may": a Pick with one option)
    Game f2 = fjGame(kAllCorn, kAllBlue);
    f2.mutablePlayerForTests(0).lanes[2].faceDown = true;
    f2.mutablePlayerForTests(0).hand = {scripted(fjids::ReclaimLandscape, "Reclaim Landscape", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(f2.playCard(0, 0).ok && fjPickPending(f2, 1) && fjPick(f2, 0) && !f2.player(0).lanes[2].faceDown && !f2.pendingChoice());
    // move only: no facedown Landscape
    Game m = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(m, 0, 0, building(9150, "Hut A", fjCorn, 1));
    m.mutablePlayerForTests(0).hand = {scripted(fjids::ReclaimLandscape, "Reclaim Landscape", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(m.playCard(0, 0).ok && fjPickPending(m, 3) && fjPick(m, 2) && m.player(0).lanes[3].building && !m.player(0).lanes[0].building);
    // every Lane has a Building: no Lane without one, nothing to ask
    Game full = fjGame(kAllCorn, kAllBlue);
    for (int i = 0; i < 4; ++i) fjPutBuilding(full, 0, i, building(9160 + i, "Hut", fjCorn, 1));
    full.mutablePlayerForTests(0).hand = {scripted(fjids::ReclaimLandscape, "Reclaim Landscape", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(full.playCard(0, 0).ok && !full.pendingChoice());
    // the opponent's Landscapes and Buildings are never touched
    Game o = setup();
    o.mutablePlayerForTests(1).lanes[0].faceDown = true;
    fjPutBuilding(o, 1, 0, building(9170, "Foe Hut", fjBlue, 1));
    CHECK(o.playCard(0, 0).ok && fjPickPending(o, 2) && fjPick(o, 0) && fjPickPending(o, 4) && fjPick(o, 0));
    CHECK(o.player(1).lanes[0].faceDown && o.player(1).lanes[0].building);
}

void testTeleport() {
    // Move one of your Creatures to one of your empty Landscapes.
    Game g = fjGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(!g.canPlay(0, 0).ok);                                       // no Creature to move
    fjPut(g, 0, 0, fjPlain("Mover", fjBlue, 2, 6));
    fjPut(g, 1, 3, fjPlain("Foe", fjCorn, 2, 6));
    const auto specs = g.targetSpecs(0);
    CHECK(specs.size() == 2 && specs[0].kind == TargetKind::FriendlyCreature && specs[1].kind == TargetKind::EmptyFriendlyLane);
    const auto before = stateHash(g);
    CHECK(!g.playCardWithTargets(0, 0, {fjT(0, 0), fjLand(0, 0)}).ok && stateHash(g) == before);   // the Landscape must be empty
    CHECK(!g.playCardWithTargets(0, 0, {fjT(1, 3), fjLand(0, 2)}).ok && stateHash(g) == before);   // the Creature must be yours
    CHECK(!g.playCardWithTargets(0, 0, {fjT(0, 0), fjLand(1, 2)}).ok && stateHash(g) == before);   // the Landscape must be yours
    const int actions = g.actionsLeft();
    CHECK(g.playCardWithTargets(0, 0, {fjT(0, 0), fjLand(0, 3)}).ok);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->name == "Mover");
    CHECK(g.actionsLeft() == actions && fjCountId(g.player(0).discard, fjids::Teleport) == 1);       // it costs nothing
    // no empty Landscape: it cannot be played
    Game f = fjGame(kAllBlue, kAllCorn);
    for (int i = 0; i < 4; ++i) fjPut(f, 0, i, fjPlain("Full", fjBlue, 2, 6));
    f.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(!f.canPlay(0, 0).ok);
    // damage, tokens and tired state go with the Creature
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPut(h, 0, 1, fjPlain("Hurt", fjBlue, 2, 6));
    h.mutablePlayerForTests(0).lanes[1].damage = 2;
    h.mutablePlayerForTests(0).lanes[1].attackTokens = 1;
    h.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(h.playCardWithTargets(0, 0, {fjT(0, 1), fjLand(0, 0)}).ok && h.player(0).lanes[0].damage == 2 && h.player(0).lanes[0].attackTokens == 1);
    // it works in the opening turn, and on a frozen Landscape (it is not "playing" a Creature)
    Game o = mixedGame(kAllBlue, kAllCorn);
    fjPut(o, 0, 0, fjPlain("Mover", fjBlue, 2, 6));
    o.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(o.playCardWithTargets(0, 0, {fjT(0, 0), fjLand(0, 1)}).ok);
    // the bot moves a blocked Creature in front of an empty Lane
    Game b = fjGame(kAllBlue, kAllCorn);
    fjPut(b, 0, 0, fjPlain("Blocked", fjBlue, 3, 6));
    fjPut(b, 1, 0, fjPlain("Wall", fjCorn, 1, 9));
    b.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(botTryPlay(b, 0) && !b.player(0).lanes[0].creature && b.player(0).lanes[1].creature);
}

// ---------------------------------------------------------------- Buildings

void testSiloOfTruth() {
    // Pay 2 actions >>> Steal a random card from your opponent's hand and play it at no cost.
    auto silo = [] { return scripted(fjids::SiloOfTruth, "Silo of Truth", CardType::Building, fjCorn, 1); };
    auto stolenCreature = [](int id) {
        Card c = fjPlain("Stolen" + std::to_string(id), fjBlue, 3, 9);
        c.id = id;
        c.cost = 3;                                                  // it needs 3 BluePlains the thief does not have: "no cost"
        c.owner = 1;
        return c;
    };
    Game g = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(g, 0, 0, silo());
    g.mutablePlayerForTests(1).hand = {stolenCreature(9301)};
    CHECK(g.canActivate(0, true).ok);
    CHECK(g.activateWithTargets(0, true, {}).ok && g.actionsLeft() == 0);
    CHECK(g.player(1).hand.empty() && fjPickPending(g, 4));          // the thief chooses the Lane
    CHECK(fjPick(g, 2));
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 9301 && g.player(0).lanes[2].creature->owner == 1);
    ScriptAccess a(g);
    a.destroyCreature(0, 2);
    CHECK(fjCountId(g.player(1).discard, 9301) == 1 && fjCountId(g.player(0).discard, 9301) == 0);   // it goes home when it dies
    // random: with two cards one is taken, one stays
    Game h = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(h, 0, 0, silo());
    h.mutablePlayerForTests(1).hand = {stolenCreature(9301), stolenCreature(9302)};
    CHECK(h.activateWithTargets(0, true, {}).ok && fjPick(h, 1));
    CHECK(h.player(1).hand.size() == 1);
    bool saw1 = false, saw2 = false;
    for (int burn = 0; burn < 24; ++burn) {
        Game t = fjGame(kAllCorn, kAllBlue);
        fjPutBuilding(t, 0, 0, silo());
        t.mutablePlayerForTests(1).hand = {stolenCreature(9301), stolenCreature(9302)};
        ScriptAccess r(t);
        for (int i = 0; i < burn; ++i) r.rng()();
        CHECK(t.activateWithTargets(0, true, {}).ok && fjPick(t, 0));
        saw1 = saw1 || t.player(0).lanes[0].creature->id == 9301;
        saw2 = saw2 || t.player(0).lanes[0].creature->id == 9302;
    }
    CHECK(saw1 && saw2);
    // the Actions are the cost: not with 1, and the opponent's empty hand wastes them
    Game low = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(low, 0, 0, silo());
    low.mutablePlayerForTests(1).hand = {stolenCreature(9301)};
    low.mutablePlayerForTests(0).hand = {creature(9303, "Cheap", fjCorn, 1, 1, 1)};
    CHECK(low.playCard(0, 1).ok && !low.canActivate(0, true).ok);    // 1 Action left
    Game empty = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(empty, 0, 0, silo());
    CHECK(empty.activateWithTargets(0, true, {}).ok && empty.actionsLeft() == 0 && !empty.pendingChoice());
    // it is not a Floop: usable any number of times per turn, also in the opening turn
    Game o = mixedGame(kAllCorn, kAllBlue);
    fjPutBuilding(o, 0, 0, silo());
    o.mutablePlayerForTests(1).hand = {stolenCreature(9301)};
    CHECK(o.activateWithTargets(0, true, {}).ok && fjPick(o, 0) && o.player(0).lanes[0].creature);
    // a card that cannot be played stays with the thief: every Lane is frozen
    Game z = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(z, 0, 0, silo());
    for (int i = 0; i < 4; ++i) z.mutablePlayerForTests(0).lanes[static_cast<std::size_t>(i)].frozen = true;
    z.mutablePlayerForTests(1).hand = {stolenCreature(9301)};
    CHECK(z.activateWithTargets(0, true, {}).ok && !z.pendingChoice() && z.player(1).hand.empty() && fjCountId(z.player(0).hand, 9301) == 1);
    // a stolen Spell is cast by the thief, with the thief's targets, and goes to its owner's discard pile
    Game s = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(s, 0, 0, silo());
    fjPut(s, 0, 1, fjPlain("Mover", fjCorn, 2, 6));
    Card teleport = scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0);
    teleport.owner = 1;
    s.mutablePlayerForTests(1).hand = {teleport};
    CHECK(s.activateWithTargets(0, true, {}).ok);
    CHECK(fjPickPending(s, 1) == false);                             // the only Creature is chosen without asking
    CHECK(fjPickPending(s, 3) && fjPick(s, 2));                      // empty Landscapes: lanes 0, 2, 3
    CHECK(!s.player(0).lanes[1].creature && s.player(0).lanes[3].creature && fjCountId(s.player(1).discard, fjids::Teleport) == 1);
    // a Spell that needs a target nobody can give stays in the thief's hand
    CardScript pinger;
    pinger.specs = [](const Game&, const Card&) -> std::vector<TargetSpec> { return {TargetSpec{TargetKind::OpposingCreature, std::nullopt, "alvo"}}; };
    pinger.spell = [](ScriptAccess& x, const Card&, int, const std::vector<Target>& t) { if (!t.empty()) x.damageCreature(t[0].side, t[0].lane, 2); };
    CardScripts::addForTests(8804, pinger);
    Game p = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(p, 0, 0, silo());
    Card bolt = scripted(8804, "Pinger", CardType::Spell, LandscapeType::Rainbow, 0);
    bolt.owner = 1;
    p.mutablePlayerForTests(1).hand = {bolt};
    CHECK(p.activateWithTargets(0, true, {}).ok && fjCountId(p.player(0).hand, 8804) == 1);          // no opposing Creature to target
    Game q = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(q, 0, 0, silo());
    fjPut(q, 1, 2, fjPlain("Victim", fjBlue, 1, 9));
    q.mutablePlayerForTests(1).hand = {bolt};
    CHECK(q.activateWithTargets(0, true, {}).ok && !q.pendingChoice() && q.player(1).lanes[2].damage == 2);   // one target: chosen without asking
    // the bot uses it when its Actions have no other use
    Game b = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(b, 0, 0, silo());
    b.mutablePlayerForTests(1).hand = {stolenCreature(9301)};
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0) && b.player(0).lanes[0].creature && b.player(0).lanes[0].creature->id == 9301);
}

void testWoadMobileHome() {
    // FLOOP >>> Move a Creature in an adjacent Lane to this Lane (if empty).
    auto home = [] { return scripted(fjids::WoadMobileHome, "Woad Mobile Home", CardType::Building, fjBlue, 1); };
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(g, 0, 1, home());
    CHECK(!g.canActivate(1, true).ok);                                // no Creature next door
    fjPut(g, 0, 3, fjPlain("Far", fjBlue, 2, 6));
    CHECK(!g.canActivate(1, true).ok);                                // Lane 3 is not adjacent to Lane 1
    fjPut(g, 0, 0, fjPlain("Left", fjBlue, 2, 6));
    fjPut(g, 0, 2, fjPlain("Right", fjBlue, 2, 6));
    CHECK(g.activateWithTargets(1, true, {}).ok && fjPickPending(g, 2));
    CHECK(fjPick(g, 1));
    CHECK(g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->name == "Right" && !g.player(0).lanes[2].creature && g.player(0).lanes[0].creature);
    CHECK(g.player(0).lanes[1].buildingFlooped && !g.canActivate(1, true).ok);   // it is a Floop of the Building
    // "if empty": a Creature of mine in this Lane blocks mine, but not the foe's Creatures that have an empty slot here
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(h, 0, 1, home());
    fjPut(h, 0, 1, fjPlain("Home", fjBlue, 2, 6));
    fjPut(h, 0, 0, fjPlain("Left", fjBlue, 2, 6));
    CHECK(!h.canActivate(1, true).ok);
    fjPut(h, 1, 2, fjPlain("FoeNext", fjCorn, 2, 6));
    CHECK(h.activateWithTargets(1, true, {}).ok && !h.pendingChoice());          // the only candidate: it moves along ITS player's row
    CHECK(h.player(1).lanes[1].creature && h.player(1).lanes[1].creature->name == "FoeNext" && !h.player(1).lanes[2].creature && h.player(0).lanes[0].creature);
    // a single candidate needs no question
    Game s = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(s, 0, 1, home());
    fjPut(s, 0, 0, fjPlain("Left", fjBlue, 2, 6));
    CHECK(s.activateWithTargets(1, true, {}).ok && !s.pendingChoice() && s.player(0).lanes[1].creature && !s.player(0).lanes[0].creature);
    // not in the opening turn
    Game o = mixedGame(kAllBlue, kAllCorn);
    fjPutBuilding(o, 0, 1, home());
    fjPut(o, 0, 0, fjPlain("Left", fjBlue, 2, 6));
    CHECK(!o.canActivate(1, true).ok);
    // the bot brings a ready Creature in front of an empty Lane
    Game b = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(b, 0, 1, home());
    fjPut(b, 0, 0, fjPlain("Left", fjBlue, 2, 6));
    fjPut(b, 1, 0, fjPlain("Wall", fjCorn, 1, 9));
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0) && b.player(0).lanes[1].creature);
}


void testSchoolhouse() {
    // FLOOP >>> Your Creature in this Lane loses all abilities and gains the Floop ability of a random Creature (with a Floop ability) in your discard pile
    // until end of turn.
    auto school = [] { return scripted(fjids::Schoolhouse, "Schoolhouse", CardType::Building, fjBlue, 1); };
    auto claw = [] {
        Card c = fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8);
        c.owner = 0;
        return c;
    };
    // the borrowed ability: a plain Creature gets Dragon Claw's "move one of your Creatures to an empty Lane"
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(g, 0, 0, school());
    fjPut(g, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    fjPut(g, 0, 1, fjPlain("Other", fjBlue, 2, 6));
    g.mutablePlayerForTests(0).discard = {claw(), fjPlain("Dud", fjBlue, 1, 1)};
    CHECK(!g.canActivate(0, false).ok);                                            // no ability of its own
    CHECK(g.canActivate(0, true).ok && g.activateWithTargets(0, true, {}).ok);
    CHECK(g.player(0).lanes[0].buildingFlooped && !g.player(0).lanes[0].exhausted);   // the Building paid, the Creature is ready
    CHECK(fjCountId(g.player(0).discard, fjids::DragonClaw) == 1);                  // the donor stays in the discard pile
    CHECK(g.canActivate(0, false).ok);
    const auto specs = g.activateSpecs(0, false);
    CHECK(specs.size() == 2 && specs[0].kind == TargetKind::FriendlyCreature && specs[1].kind == TargetKind::EmptyFriendlyLane);
    CHECK(g.activateWithTargets(0, false, {fjT(0, 1), fjLand(0, 3)}).ok);
    CHECK(g.player(0).lanes[3].creature && g.player(0).lanes[3].creature->name == "Other" && g.player(0).lanes[0].exhausted && g.player(0).lanes[0].flooped);
    CHECK(!g.canActivate(0, true).ok && !g.canActivate(0, false).ok);                // both are Floops: once each
    // "until end of turn": on the next turn the Creature is itself again
    g.endTurn();
    while (g.activePlayer() != 0) g.endTurn();
    CHECK(!g.canActivate(0, false).ok && g.canActivate(0, true).ok);

    // it loses ITS OWN abilities: Ancient Scholar borrows Dragon Claw's and no longer returns Rainbow cards
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(h, 0, 0, school());
    fjPut(h, 0, 0, fjCreature(fjids::AncientScholar, "Ancient Scholar", fjBlue, 1, 1, 7));
    fjPut(h, 0, 1, fjPlain("Other", fjBlue, 2, 6));
    h.mutablePlayerForTests(0).discard = {claw(), creature(9101, "RainbowA", LandscapeType::Rainbow, 1, 1, 1)};
    CHECK(h.canActivate(0, false).ok);                                             // before: its own Floop
    CHECK(h.activateWithTargets(0, true, {}).ok);
    CHECK(h.activateSpecs(0, false).size() == 2);                                  // now: Dragon Claw's
    CHECK(h.activateWithTargets(0, false, {fjT(0, 1), fjLand(0, 2)}).ok);
    CHECK(h.player(0).hand.empty() && fjCountId(h.player(0).discard, 9101) == 1);  // no Rainbow card came back
    CHECK(h.player(0).lanes[2].creature && h.player(0).lanes[2].creature->name == "Other");

    // static abilities are lost too: Corn Dog, Punk Cat (an aura for others), Cool Dog (protection)
    Game s = fjGame(kAllCorn, kAllCorn);
    fjPutBuilding(s, 0, 0, school());
    fjPut(s, 0, 0, fjCreature(fjids::CornDog, "Corn Dog", fjCorn, 1, 0, 12));
    fjPut(s, 0, 1, fjCreature(fjids::PunkCat, "Punk Cat", fjBlue, 1, 2, 6));
    fjPut(s, 0, 2, fjPlain("Walker", fjBlue, 2, 9));
    ScriptAccess a(s);
    a.moveCreature(0, 2, 3);
    CHECK(s.effectiveDefense(0, 0) == 16 && s.effectiveAttack(0, 3) == 4);
    s.mutablePlayerForTests(0).discard = {claw()};
    CHECK(s.activateWithTargets(0, true, {}).ok);
    CHECK(s.effectiveDefense(0, 0) == 12 && s.effectiveAttack(0, 0) == 0);        // Corn Dog without its bonus (not even the +1 ATK)
    Game p = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(p, 0, 1, school());
    fjPut(p, 0, 1, fjCreature(fjids::PunkCat, "Punk Cat", fjBlue, 1, 2, 6));
    fjPut(p, 0, 2, fjPlain("Walker", fjBlue, 2, 9));
    ScriptAccess b(p);
    b.moveCreature(0, 2, 3);
    CHECK(p.effectiveAttack(0, 3) == 4);
    CHECK(p.activateWithTargets(1, true, {}).ok);                                  // no donor: the Creature still loses its abilities
    CHECK(p.effectiveAttack(0, 3) == 2 && p.effectiveAttack(0, 1) == 2);

    // reactions and leaving play effects are lost as well: Woadic Marauder does not draw, Travelin' Farmer does not hurt
    Game w = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(w, 0, 0, school());
    fjPut(w, 0, 0, fjCreature(fjids::WoadicMarauder, "Woadic Marauder", fjBlue, 2, 3, 9));
    w.mutablePlayerForTests(0).discard = {claw()};
    CHECK(w.activateWithTargets(0, true, {}).ok);
    ScriptAccess c(w);
    c.moveCreature(0, 0, 2);
    CHECK(w.player(0).hand.empty());                                               // it changed Lanes without drawing
    Game f = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(f, 0, 0, school());
    fjPut(f, 0, 0, fjCreature(fjids::TravelinFarmer, "Travelin' Farmer", fjCorn, 2, 2, 12));
    f.mutablePlayerForTests(1).hand = {creature(1, "Card", fjBlue, 1, 1, 1), creature(1, "Card", fjBlue, 1, 1, 1)};
    CHECK(f.activateWithTargets(0, true, {}).ok);
    ScriptAccess e(f);
    e.destroyCreature(0, 0);
    CHECK(f.player(1).hp == 25);                                                   // no leaving play effect this turn
    Game f2 = fjGame(kAllCorn, kAllBlue);
    fjPut(f2, 0, 0, fjCreature(fjids::TravelinFarmer, "Travelin' Farmer", fjCorn, 2, 2, 12));
    f2.mutablePlayerForTests(1).hand = {creature(1, "Card", fjBlue, 1, 1, 1), creature(1, "Card", fjBlue, 1, 1, 1)};
    ScriptAccess e2(f2);
    e2.destroyCreature(0, 0);
    CHECK(f2.player(1).hp == 23);                                                  // (control: without Schoolhouse it hurts)

    // compiled abilities are lost: "+3 ATK while your opponent does not control a Creature in this Lane"
    Game m = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(m, 0, 0, school());
    fjPut(m, 0, 0, creatureText(9140, "Baby", 0, 1, 2, "+3 ATK while your opponent does not control a Creature in this Lane.", LandscapeType::Rainbow));
    m.mutablePlayerForTests(0).discard = {claw()};
    CHECK(m.effectiveAttack(0, 0) == 4);
    CHECK(m.activateWithTargets(0, true, {}).ok && m.effectiveAttack(0, 0) == 1);

    // a compiled donor: Embarrassing Bard's "Draw a card for each of your Flooped Creatures (including this one)"
    Game q = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(q, 0, 0, school());
    fjPut(q, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    Card bard = creatureText(9141, "Embarrassing Bard", 2, 1, 5, "FLOOP >>> Draw a card for each of your Flooped Creatures (including this one).");
    bard.owner = 0;
    q.mutablePlayerForTests(0).discard = {bard};
    CHECK(q.activateWithTargets(0, true, {}).ok && q.canActivate(0, false).ok);
    CHECK(q.activateWithTargets(0, false, {}).ok && q.player(0).hand.size() == 1);   // the Student itself is the one Flooped Creature
    CHECK(q.player(0).lanes[0].exhausted && q.player(0).lanes[0].flooped);

    // no Creature with a Floop ability in the discard pile: it loses its abilities and gains none
    Game n = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(n, 0, 0, school());
    fjPut(n, 0, 0, fjCreature(fjids::AncientScholar, "Ancient Scholar", fjBlue, 1, 1, 7));
    n.mutablePlayerForTests(0).discard = {fjPlain("Dud", fjBlue, 1, 1), spell(9142, "Spell", fjBlue, 1), fjCreature(fjids::CornDog, "Corn Dog", fjCorn, 1, 0, 12)};
    CHECK(n.activateWithTargets(0, true, {}).ok && !n.canActivate(0, false).ok && n.player(0).lanes[0].buildingFlooped);
    // a Creature with a Floop ability of the other player in the OTHER discard pile is not a donor
    Game o = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(o, 0, 0, school());
    fjPut(o, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    Card foeClaw = fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8);
    foeClaw.owner = 1;
    o.mutablePlayerForTests(1).discard = {foeClaw};
    CHECK(o.activateWithTargets(0, true, {}).ok && !o.canActivate(0, false).ok);

    // random: with two donors both come up
    bool sawClaw = false, sawGazer = false;
    for (int burn = 0; burn < 24; ++burn) {
        Game t = fjGame(kAllBlue, kAllCorn);
        fjPutBuilding(t, 0, 0, school());
        fjPut(t, 0, 0, fjPlain("Student", fjBlue, 2, 6));
        Card gazer = fjCreature(fjids::HeavenlyGazer, "Heavenly Gazer", fjBlue, 1, 2, 5);
        gazer.owner = 0;
        t.mutablePlayerForTests(0).discard = {claw(), gazer};
        ScriptAccess r(t);
        for (int i = 0; i < burn; ++i) r.rng()();
        CHECK(t.activateWithTargets(0, true, {}).ok);
        sawClaw = sawClaw || t.activateSpecs(0, false).size() == 2;
        sawGazer = sawGazer || t.activateSpecs(0, false).empty();
    }
    CHECK(sawClaw && sawGazer);

    // the hand-written cards of the older sets lose their abilities as well: Oasis Guardian ("when you play a card that is not SandyLands,
    // 1 damage to each opposing Creature")
    Game lg = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(lg, 0, 0, school());
    fjPut(lg, 0, 0, scripted(cp8::OasisGuardian, "Oasis Guardian", CardType::Creature, LandscapeType::SandyLands, 2, 2, 8));
    fjPut(lg, 1, 0, fjPlain("Foe", fjCorn, 1, 9));
    lg.mutablePlayerForTests(0).hand = {creature(9150, "Played", fjBlue, 0, 1, 1), creature(9151, "Played2", fjBlue, 0, 1, 1)};
    CHECK(lg.playCard(0, 1).ok && lg.player(1).lanes[0].damage == 1);        // control: it works
    CHECK(lg.activateWithTargets(0, true, {}).ok);
    CHECK(lg.playCard(0, 2).ok && lg.player(1).lanes[0].damage == 1);        // no abilities: no new damage

    // no Creature of mine in this Lane: the Building cannot be used; other Lanes are untouched
    Game z = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(z, 0, 0, school());
    fjPut(z, 0, 1, fjCreature(fjids::AncientScholar, "Ancient Scholar", fjBlue, 1, 1, 7));
    fjPut(z, 1, 0, fjPlain("Foe", fjCorn, 2, 6));
    z.mutablePlayerForTests(0).discard = {claw()};
    CHECK(!z.canActivate(0, true).ok);
    fjPut(z, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    CHECK(z.activateWithTargets(0, true, {}).ok && z.canActivate(1, false).ok && z.activateSpecs(1, false).empty());   // the neighbour keeps its own ability
    // not in the opening turn
    Game opening = mixedGame(kAllBlue, kAllCorn);
    fjPutBuilding(opening, 0, 0, school());
    fjPut(opening, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    CHECK(!opening.canActivate(0, true).ok);
    // Finn's ability is one of the abilities that are lost
    Game x = fjGame(kAllBlue, kAllCorn, 2, hero(fjids::Finn, "Finn"));
    fjPutBuilding(x, 0, 0, school());
    fjPut(x, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    fjPut(x, 1, 0, fjPlain("Foe", fjCorn, 2, 6));
    x.mutablePlayerForTests(0).discard = {claw()};
    CHECK(x.canUseHero().ok && x.activateWithTargets(0, true, {}).ok && !x.canUseHero().ok);
    // the bot never plans it
    Game bot = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(bot, 0, 0, school());
    fjPut(bot, 0, 0, fjPlain("Student", fjBlue, 2, 6));
    bot.mutablePlayerForTests(0).discard = {claw()};
    CHECK(!botTryPlay(bot, 0) && !bot.player(0).lanes[0].buildingFlooped);
}


// ---------------------------------------------------------------- rules other cards add

void testFinnJakeWithOtherRules() {
    // "counts as an additional Cornfield Landscape you control" (a Building of another deck): every "Cornfield Landscape you control" count sees it
    CardScript farm;
    farm.extraLandscapes = [](const Game&, const ScriptSource& src) {
        return src.where == ScriptSource::Where::Building ? std::vector<LandscapeType>{LandscapeType::Cornfield} : std::vector<LandscapeType>{};
    };
    CardScripts::addForTests(8802, farm);
    auto farmhouse = [] { return scripted(8802, "Farmhouse", CardType::Building, fjBlue, 1); };
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjCreature(fjids::CornDog, "Corn Dog", fjCorn, 1, 0, 12));
    CHECK(g.effectiveDefense(0, 0) == 12);
    fjPutBuilding(g, 0, 3, farmhouse());
    CHECK(g.effectiveDefense(0, 0) == 13 && g.effectiveAttack(0, 0) == 1);       // 1 Cornfield: +1 DEF, +1 ATK
    Game h = fjGame(kAllBlue, kAllBlue);
    fjPutBuilding(h, 0, 3, farmhouse());
    ScriptAccess a(h);
    a.putIntoPlay(0, fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10), 0, {}, false);
    CHECK(h.player(1).hp == 24);                                                 // Cornataur counts the extra Landscape
    Game p = fjGame(kAllBlue, kAllBlue);
    fjPutBuilding(p, 0, 3, farmhouse());
    fjPut(p, 0, 0, fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5));
    fjPut(p, 1, 0, fjPlain("Foe", fjBlue, 1, 9));
    CHECK(p.activateWithTargets(0, false, {}).ok && fjPickPending(p, 2) && fjPick(p, 0) && !p.pendingChoice());   // one point: the extra Cornfield
    // Cross Pollination counts the types the same way
    Game c = fjGame(kAllBlue, kAllBlue);
    fjPutBuilding(c, 0, 3, farmhouse());
    fjPut(c, 0, 0, fjPlain("Corn", fjCorn, 2, 6));
    c.mutablePlayerForTests(0).hand = {scripted(fjids::CrossPollination, "Cross Pollination", CardType::Spell, LandscapeType::Rainbow, 2)};
    CHECK(c.playCard(0, 0).ok && c.effectiveAttack(0, 0) == 2 + 2);              // Blue Plains and (extra) Cornfield: 2 types

    // "cannot be targeted by your opponent's Spells or Creature abilities": the abilities that choose a Creature on their own leave it out
    CardScript hidden;
    hidden.cannotBeTargeted = [](const Game&, const ScriptSource&, int actor, const Target& t, Game::TargetOrigin origin) {
        return actor == 0 && t.side == 1 && t.lane == 0 && !t.isPlayer && !t.isLandscape && origin == Game::TargetOrigin::Creature;
    };
    CardScripts::addForTests(8803, hidden);
    auto setup = [] {
        Game g = fjGame(kAllCorn, kAllBlue);
        fjPut(g, 1, 3, fjCreature(8803, "Warden", fjBlue, 1, 1, 9));
        fjPut(g, 1, 0, fjPlain("Protected", fjBlue, 7, 9));
        return g;
    };
    Game u = setup();
    fjPut(u, 0, 0, fjCreature(fjids::UniKnight, "Uni-Knight", fjBlue, 1, 3, 4));
    CHECK(u.activateWithTargets(0, false, {}).ok && !u.pendingChoice() && u.effectiveAttack(1, 0) == 7 && u.effectiveAttack(0, 0) == 0);   // only itself was a target
    Game l = setup();
    l.mutablePlayerForTests(0).hand = {fjCreature(fjids::LegionOfEarlings, "Legion of Earlings", fjCorn, 2, 2, 8)};
    CHECK(l.playCard(0, 0).ok && fjPickPending(l, 1) && !fjHasLabel(l, "Protected"));
    Game t = setup();
    fjPut(t, 0, 0, fjCreature(fjids::Patchy, "Patchy", fjCorn, 1, 0, 5));
    CHECK(t.activateWithTargets(0, false, {}).ok && !fjHasLabel(t, "Protected"));
    Game r = setup();
    r.mutablePlayerForTests(0).hand = {fjCreature(fjids::FieldReaper, "Field Reaper", fjCorn, 2, 1, 4), creature(9120, "Fodder", fjBlue, 1, 1, 1)};
    CHECK(r.playCard(0, 0).ok && applyCommand(r, Command::discard(0)).ok && !fjHasLabel(r, "Protected"));
    CHECK(!r.pendingChoice() && r.player(0).lanes[1].creature && r.player(0).lanes[1].creature->name == "Field Reaper" && r.player(1).lanes[0].creature);   // only the Reaper could move
}


// ---------------------------------------------------------------- frozen Landscapes, empty decks, the opponent's turn

void testFinnJakeEdges() {
    // moving a Creature is not playing one: a frozen Landscape is a legal destination
    Game g = fjGame(kAllBlue, kAllCorn);
    fjPut(g, 0, 0, fjPlain("Mover", fjBlue, 2, 6));
    g.mutablePlayerForTests(0).lanes[2].frozen = true;
    g.mutablePlayerForTests(0).hand = {scripted(fjids::Teleport, "Teleport", CardType::Spell, LandscapeType::Rainbow, 0)};
    CHECK(g.playCardWithTargets(0, 0, {fjT(0, 0), fjLand(0, 2)}).ok && g.player(0).lanes[2].creature && g.player(0).lanes[2].frozen);
    Game h = fjGame(kAllBlue, kAllCorn);
    fjPut(h, 0, 0, fjCreature(fjids::DragonClaw, "Dragon Claw", fjBlue, 1, 1, 8));
    h.mutablePlayerForTests(0).lanes[1].frozen = true;
    CHECK(h.activateWithTargets(0, false, {fjT(0, 0), fjLand(0, 1)}).ok && h.player(0).lanes[1].creature);
    // a frozen Landscape of the opponent is still a Cornfield Landscape The Pig can flip (frozen is not facedown)
    Game p = fjGame(kAllBlue, kAllCorn);
    fjPut(p, 0, 0, fjCreature(fjids::ThePig, "The Pig", LandscapeType::Rainbow, 1, 1, 4));
    p.mutablePlayerForTests(1).lanes[0].frozen = true;
    CHECK(p.activateWithTargets(0, false, {}).ok && p.player(1).lanes[0].faceDown && p.player(1).lanes[0].frozen);
    // Heavenly Gazer with an empty deck: the Spell becomes the whole deck
    Game e = fjGame(kAllBlue, kAllCorn);
    fjPut(e, 0, 0, fjCreature(fjids::HeavenlyGazer, "Heavenly Gazer", fjBlue, 1, 2, 5));
    e.mutablePlayerForTests(0).deck.clear();
    e.mutablePlayerForTests(0).discard = {spell(9131, "SpellA", fjBlue, 1)};
    CHECK(e.activateWithTargets(0, false, {}).ok && e.player(0).deck.size() == 1 && e.player(0).deck[0].id == 9131);
    // Ancient Scholar with an empty discard pile and no Building: the Floop is spent and nothing else happens
    Game s = fjGame(kAllBlue, kAllCorn);
    fjPut(s, 0, 0, fjCreature(fjids::AncientScholar, "Ancient Scholar", fjBlue, 1, 1, 7));
    const int actions = s.actionsLeft();
    CHECK(s.activateWithTargets(0, false, {}).ok && s.player(0).hand.empty() && s.actionsLeft() == actions && s.player(0).lanes[0].exhausted);
    // abilities are used on their owner's turn only: during the opponent's turn nothing can be activated
    Game o = fjGame(kAllBlue, kAllCorn, 3);                          // player B's turn
    fjPut(o, 0, 0, fjCreature(fjids::HeavenlyGazer, "Heavenly Gazer", fjBlue, 1, 2, 5));
    o.mutablePlayerForTests(0).discard = {spell(9131, "SpellA", fjBlue, 1)};
    CHECK(!o.activateWithTargets(0, false, {}).ok);
    // Woad Mobile Home does not move a Creature into a Lane that is not empty
    Game w = fjGame(kAllBlue, kAllCorn);
    fjPutBuilding(w, 0, 1, scripted(fjids::WoadMobileHome, "Woad Mobile Home", CardType::Building, fjBlue, 1));
    fjPut(w, 0, 0, fjPlain("Left", fjBlue, 2, 6));
    fjPut(w, 0, 1, fjPlain("Home", fjBlue, 2, 6));
    fjPut(w, 0, 2, fjPlain("Right", fjBlue, 2, 6));
    CHECK(!w.canActivate(1, true).ok);
    // Cornataur / Travelin' Farmer damage can win the game
    Game k = fjGame(kAllCorn, kAllBlue);
    k.mutablePlayerForTests(1).hp = 3;
    k.mutablePlayerForTests(0).hand = {fjCreature(fjids::Cornataur, "Cornataur", fjCorn, 2, 2, 10)};
    CHECK(k.playCard(0, 0).ok && k.winner() && *k.winner() == 0);
    // the stolen card of the Silo may be a Building: it takes a Lane without replacing anything that is not asked
    Game b = fjGame(kAllCorn, kAllBlue);
    fjPutBuilding(b, 0, 0, scripted(fjids::SiloOfTruth, "Silo of Truth", CardType::Building, fjCorn, 1));
    Card hut = building(9330, "Foe Hut", fjBlue, 1);
    hut.owner = 1;
    b.mutablePlayerForTests(1).hand = {hut};
    CHECK(b.activateWithTargets(0, true, {}).ok && fjPickPending(b, 4) && fjPick(b, 2));
    CHECK(b.player(0).lanes[2].building && b.player(0).lanes[2].building->id == 9330 && b.player(0).lanes[0].building && b.player(1).hand.empty());
}

// ---------------------------------------------------------------- registry of the tests

void testScriptsFinnJake() {
    testFinnHero();
    testFinnHeroRestrictions();
    testFinnHeroBot();
    testJakeHero();
    testCornDogAndCornRonin();
    testCornataur();
    testHuskerWorm();
    testTravelinFarmer();
    testAncientScholar();
    testArcherDan();
    testBigFoot();
    testCoolDog();
    testDragonClaw();
    testFieldReaper();
    testHeavenlyGazer();
    testLegionOfEarlings();
    testPatchyThePumpkin();
    testPsionicArchitect();
    testPunkCatAndWoadBlood();
    testThePig();
    testUniKnight();
    testWoadicMarauder();
    testCrossPollination();
    testReclaimLandscape();
    testTeleport();
    testSiloOfTruth();
    testWoadMobileHome();
    testSchoolhouse();
    testFinnJakeWithOtherRules();
    testFinnJakeEdges();
}
