// Tests of the card scripts of the group IceKingMarceline. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Everything below is prefixed "ikm" so it cannot collide with the helpers of the other groups (same translation unit).
// Real catalogue ids (162..209) with their printed Landscape/cost/ATK/DEF; filler cards use ids 9300+.

constexpr std::array<LandscapeType, 4> kIkmIcy{LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands, LandscapeType::IcyLands};
constexpr std::array<LandscapeType, 4> kIkmSwamp{LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp, LandscapeType::UselessSwamp};
constexpr std::array<LandscapeType, 4> kIkmNice{LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands};
constexpr LandscapeType kIkmBlue = LandscapeType::BluePlains;
constexpr LandscapeType kIkmCorn = LandscapeType::Cornfield;

Card ikmCreature(int id, const char* name, LandscapeType ls, int cost, int atk, int def) { return scripted(id, name, CardType::Creature, ls, cost, atk, def); }
Card ikmSpell(int id, const char* name, LandscapeType ls, int cost) { return scripted(id, name, CardType::Spell, ls, cost); }
Card ikmBuilding(int id, const char* name, LandscapeType ls, int cost) { return scripted(id, name, CardType::Building, ls, cost); }

void ikmPut(Game& g, int side, int lane, Card c) {
    auto& l = g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)];
    l.creature = std::move(c);
    l.creature->owner = side;
}

void ikmBuild(Game& g, int side, int lane, Card c) {
    auto& l = g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)];
    l.building = std::move(c);
    l.building->owner = side;
}

Lane& ikmLane(Game& g, int side, int lane) { return g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)]; }

Target ikmCr(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target ikmLand(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    t.isLandscape = true;
    return t;
}

Target ikmPlayer(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}

// A vs B on the Floop-capable turn 3 of A (the two opening turns are played), hands emptied.
Game ikmTurn3(std::array<LandscapeType, 4> la, std::array<LandscapeType, 4> lb, std::optional<Card> ha = std::nullopt, std::optional<Card> hb = std::nullopt) {
    Game g = mixedGame(la, lb, ha, hb);
    CHECK(g.endTurn().ok);
    CHECK(g.endTurn().ok);
    CHECK(g.activePlayer() == 0 && g.turnNumber() == 3);
    clearHands(g);
    return g;
}

bool ikmLogHas(Game& g, const std::string& part) {
    for (const std::string& line : g.takeLog()) {
        if (line.find(part) != std::string::npos) return true;
    }
    return false;
}

std::vector<Card> ikmFiller(int n, int firstId = 9400, int cost = 1) {
    std::vector<Card> v;
    for (int i = 0; i < n; ++i) v.push_back(creature(firstId + i, "Filler" + std::to_string(firstId + i), kIkmCorn, cost, 1, 1));
    return v;
}

int ikmPending(const Game& g) { return g.pendingChoice() ? static_cast<int>(g.pendingChoice()->options.size()) : -1; }

// ---------------------------------------------------------------- Heroes

void testIkmHeroes() {
    // 162 Ice King: the first time one of your Creatures attacks your opponent during your turn, it has +1 ATK.
    Game g = ikmTurn3(kAllBlue, kAllCorn, hero(162, "Ice King"));
    for (int i = 0; i < 3; ++i) ikmPut(g, 0, i, creature(9301 + i, "Fighter", kIkmBlue, 0, 2, 9));
    ikmPut(g, 1, 2, creature(9304, "Wall", kIkmCorn, 0, 0, 20));
    CHECK(!g.canUseHero().ok && g.canUseHero().message.find("passiva") != std::string::npos);   // passive: not a button
    CHECK(g.startFight().ok);
    CHECK(g.fightWith(2).ok);                               // attacks a Creature: the bonus is not used up
    CHECK(g.player(1).lanes[2].damage == 2 && g.player(1).hp == 25);
    CHECK(g.fightWith(0).ok);                               // first attack on the opponent: +1 ATK
    CHECK(g.player(1).hp == 22 && g.player(0).lanes[0].tempAtk == 1);
    CHECK(g.fightWith(1).ok);                               // second one: no bonus
    CHECK(g.player(1).hp == 20);
    CHECK(g.activePlayer() == 1);
    CHECK(g.endTurn().ok);                                  // B's turn: its Wall attacks A's Creature; nothing for B
    CHECK(g.activePlayer() == 0 && g.turnNumber() == 5);
    CHECK(g.startFight().ok);
    CHECK(g.fightWith(0).ok && g.player(1).hp == 17);       // a new turn: the bonus is available again
    // the bonus belongs to the Hero's owner: Ice King on B does not help A, and helps B during its own turn
    Game h = ikmTurn3(kAllBlue, kAllCorn, std::nullopt, hero(162, "Ice King"));
    ikmPut(h, 0, 0, creature(9301, "Fighter", kIkmBlue, 0, 2, 9));
    ikmPut(h, 1, 1, creature(9302, "Fighter", kIkmCorn, 0, 2, 9));
    CHECK(h.startFight().ok && h.fightWith(0).ok);
    CHECK(h.player(1).hp == 23);                            // A: exactly 2
    CHECK(h.activePlayer() == 1 && h.startFight().ok && h.fightWith(1).ok);
    CHECK(h.player(0).hp == 22);                            // B: 2 + 1

    // 163 Marceline: your Creatures with 5 or more damage on them have +1 ATK.
    Game m = ikmTurn3(kAllBlue, kAllCorn, hero(163, "Marceline"));
    ikmPut(m, 0, 0, creature(9301, "Mine", kIkmBlue, 0, 2, 20));
    ikmPut(m, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 2, 20));
    ikmLane(m, 0, 0).damage = 4;
    ikmLane(m, 1, 0).damage = 9;
    CHECK(m.effectiveAttack(0, 0) == 2);
    ikmLane(m, 0, 0).damage = 5;
    CHECK(m.effectiveAttack(0, 0) == 3);
    ikmLane(m, 0, 0).damage = 12;
    CHECK(m.effectiveAttack(0, 0) == 3);                    // +1, not +1 per damage
    CHECK(m.effectiveAttack(1, 0) == 2);                    // the opponent's Creatures do not get it
    CHECK(!m.canUseHero().ok);
    Game both = ikmTurn3(kAllBlue, kAllCorn, hero(163, "Marceline"), hero(163, "Marceline"));
    ikmPut(both, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 2, 20));
    ikmLane(both, 1, 0).damage = 6;
    CHECK(both.effectiveAttack(1, 0) == 3);                 // each player gets it from their own Marceline
}

// ---------------------------------------------------------------- Creatures

void testIkmBanShe() {
    for (const int id : {165, 166}) {
        const bool queen = id == 166;
        Game g = ikmTurn3(kIkmSwamp, kAllCorn);
        auto& me = g.mutablePlayerForTests(0);
        for (const int i : {0, 2, 3}) me.lanes[static_cast<std::size_t>(i)].frozen = true;
        me.hand = {ikmCreature(id, queen ? "Ban-She Queen" : "Ban-She Princess", LandscapeType::UselessSwamp, queen ? 2 : 1, queen ? 3 : 2, queen ? 9 : 7)};
        CHECK(g.playCard(0, 1).ok);
        const PendingChoice* c = g.pendingChoice();
        CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && c->optional && c->options.size() == 2);   // lanes 0 and 2; lane 3 is not adjacent
        CHECK(g.pick(1).ok);                                                                                           // lane 2
        CHECK(g.player(0).lanes[0].frozen && !g.player(0).lanes[2].frozen && g.player(0).lanes[3].frozen);
        CHECK(!g.pendingChoice());

        Game d = ikmTurn3(kIkmSwamp, kAllCorn);                      // "you may": declined
        ikmLane(d, 0, 0).frozen = true;
        d.mutablePlayerForTests(0).hand = {ikmCreature(id, "Ban-She", LandscapeType::UselessSwamp, queen ? 2 : 1, 2, 7)};
        CHECK(d.playCard(0, 1).ok && d.pendingChoice() && ikmPending(d) == 1);
        CHECK(d.declineChoice().ok && d.player(0).lanes[0].frozen);

        Game n = ikmTurn3(kIkmSwamp, kAllCorn);                      // no frozen adjacent Landscape: nothing to ask; an opposing frozen one is not adjacent
        ikmLane(n, 0, 3).frozen = true;
        ikmLane(n, 1, 0).frozen = true;
        n.mutablePlayerForTests(0).hand = {ikmCreature(id, "Ban-She", LandscapeType::UselessSwamp, queen ? 2 : 1, 2, 7)};
        CHECK(n.playCard(0, 1).ok && !n.pendingChoice());
        CHECK(n.player(0).lanes[3].frozen && n.player(1).lanes[0].frozen);

        Game b = ikmTurn3(kIkmSwamp, kAllCorn);                      // the bot takes the token away
        ikmLane(b, 0, 1).frozen = true;
        b.mutablePlayerForTests(0).hand = {ikmCreature(id, "Ban-She", LandscapeType::UselessSwamp, queen ? 2 : 1, 2, 7)};
        CHECK(b.playCard(0, 0).ok && botResolveChoice(b, 0) && !b.player(0).lanes[1].frozen);
    }
}

void testIkmBoarderCollie() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(167, "Boarder Collie", LandscapeType::IcyLands, 1, 1, 7));
    ikmLane(g, 0, 1).frozen = true;
    CHECK(g.canActivate(0, false).ok);
    const auto specs = g.activateSpecs(0, false);
    CHECK(specs.size() == 1 && specs[0].kind == TargetKind::EmptyFriendlyLane);
    ikmPut(g, 0, 2, creature(9301, "Blocker", kIkmBlue, 0, 1, 5));
    CHECK(!g.activate(0, false, ikmLand(0, 2)).ok);          // only EMPTY Landscapes
    CHECK(!g.activate(0, false, ikmLand(1, 3)).ok);          // only YOUR Landscapes
    CHECK(g.actionsLeft() == 2);
    CHECK(g.activate(0, false, ikmLand(0, 1)).ok);           // a frozen Landscape in that Lane: gain 1 action
    CHECK(!g.player(0).lanes[0].creature && g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->id == 167);
    CHECK(g.actionsLeft() == 3);
    CHECK(g.player(0).lanes[1].flooped && g.player(0).lanes[1].exhausted);   // the Floop state moved with it
    CHECK(!g.canActivate(1, false).ok);                      // already floop-ed

    Game o = ikmTurn3(kIkmIcy, kAllCorn);                    // either Landscape: the opposing one frozen counts too
    ikmPut(o, 0, 0, ikmCreature(167, "Boarder Collie", LandscapeType::IcyLands, 1, 1, 7));
    ikmLane(o, 1, 3).frozen = true;
    CHECK(o.activate(0, false, ikmLand(0, 3)).ok && o.actionsLeft() == 3);

    Game p = ikmTurn3(kIkmIcy, kAllCorn);                    // nothing frozen in that Lane: no action
    ikmPut(p, 0, 0, ikmCreature(167, "Boarder Collie", LandscapeType::IcyLands, 1, 1, 7));
    ikmLane(p, 0, 1).frozen = true;                          // frozen, but in another Lane
    CHECK(p.activate(0, false, ikmLand(0, 2)).ok && p.actionsLeft() == 2);

    Game full = ikmTurn3(kIkmIcy, kAllCorn);                 // no empty Landscape: cannot be used
    ikmPut(full, 0, 0, ikmCreature(167, "Boarder Collie", LandscapeType::IcyLands, 1, 1, 7));
    for (int i = 1; i < 4; ++i) ikmPut(full, 0, i, creature(9301 + i, "Blocker", kIkmBlue, 0, 1, 5));
    CHECK(!full.canActivate(0, false).ok);

    Game first = mixedGame(kIkmIcy, kAllCorn);               // Floop: not on the opening turn
    ikmPut(first, 0, 0, ikmCreature(167, "Boarder Collie", LandscapeType::IcyLands, 1, 1, 7));
    CHECK(!first.canActivate(0, false).ok);
}

void testIkmBogBanSheAngel() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(168, "Bog Ban-She Angel", LandscapeType::UselessSwamp, 2, 2, 7));
    ikmPut(g, 1, 0, creature(9301, "Target", kIkmCorn, 0, 1, 9));
    ikmPut(g, 0, 1, creature(9302, "Friend", kIkmBlue, 0, 1, 9));
    ikmLane(g, 0, 0).damage = 4;
    const auto specs = g.activateSpecs(0, false);
    CHECK(specs.size() == 1 && specs[0].kind == TargetKind::AnyCreature);
    CHECK(g.activate(0, false, ikmCr(1, 0)).ok);
    CHECK(g.player(0).lanes[0].damage == 0 && g.player(1).lanes[0].damage == 4);   // ALL the damage moved
    CHECK(g.actionsLeft() == 1 && !g.player(0).lanes[0].exhausted);                 // Pay 1 action, no Floop
    CHECK(g.activate(0, false, ikmCr(1, 0)).ok && g.player(1).lanes[0].damage == 4 && g.actionsLeft() == 0);   // no damage left: the action is paid, nothing moves
    CHECK(!g.canActivate(0, false).ok);                       // no action left
    // onto your own Creature
    Game o = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(o, 0, 0, ikmCreature(168, "Bog Ban-She Angel", LandscapeType::UselessSwamp, 2, 2, 7));
    ikmPut(o, 0, 1, creature(9302, "Tank", kIkmBlue, 0, 1, 30));
    ikmLane(o, 0, 0).damage = 6;
    CHECK(o.activate(0, false, ikmCr(0, 1)).ok && o.player(0).lanes[0].damage == 0 && o.player(0).lanes[1].damage == 6);
    // lethal damage on the target
    Game k = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(k, 0, 0, ikmCreature(168, "Bog Ban-She Angel", LandscapeType::UselessSwamp, 2, 2, 7));
    ikmPut(k, 1, 0, creature(9301, "Fragile", kIkmCorn, 0, 1, 3));
    ikmLane(k, 0, 0).damage = 5;
    CHECK(k.activate(0, false, ikmCr(1, 0)).ok && !k.player(1).lanes[0].creature && k.player(1).discard.size() == 1);
    // the target must be a Creature
    CHECK(!k.activate(0, false, ikmLand(1, 1)).ok);
}

void testIkmBogBumAndBomb() {
    // 169 Bog Bum: if it leaves play while ready, each opponent discards a random card.
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(169, "Bog Bum", LandscapeType::UselessSwamp, 1, 2, 6));
    g.mutablePlayerForTests(1).hand = ikmFiller(3);
    g.mutablePlayerForTests(0).hand = ikmFiller(2, 9420);
    ScriptAccess a(g);
    a.destroyCreature(0, 0);
    CHECK(g.player(1).hand.size() == 2 && g.player(1).discard.size() == 1 && g.player(0).hand.size() == 2);   // only the opponent discards
    // while exhausted: nothing
    ikmPut(g, 0, 1, ikmCreature(169, "Bog Bum", LandscapeType::UselessSwamp, 1, 2, 6));
    ikmLane(g, 0, 1).exhausted = true;
    a.destroyCreature(0, 1);
    CHECK(g.player(1).hand.size() == 2);
    // replaced (only a ready Creature can be replaced): it leaves play while ready
    ikmPut(g, 0, 2, ikmCreature(169, "Bog Bum", LandscapeType::UselessSwamp, 1, 2, 6));
    g.mutablePlayerForTests(0).hand = {creature(9440, "New", kIkmBlue, 0, 1, 1)};
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.player(1).hand.size() == 1);
    // an empty hand is no problem; destroyed by damage while ready too
    g.mutablePlayerForTests(1).hand.clear();
    ikmPut(g, 0, 3, ikmCreature(169, "Bog Bum", LandscapeType::UselessSwamp, 1, 2, 6));
    ikmLane(g, 0, 3).damage = 6;
    a.settle();
    CHECK(!g.player(0).lanes[3].creature && g.player(1).hand.empty());

    // 170 Bog Frog Bomb: if it leaves play while ready, deal 2 damage to each opposing Creature.
    Game h = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(170, "Bog Frog Bomb", LandscapeType::UselessSwamp, 2, 3, 8));
    ikmPut(h, 0, 1, creature(9301, "Mine", kIkmBlue, 0, 1, 5));
    ikmPut(h, 1, 0, creature(9302, "Big", kIkmCorn, 0, 1, 5));
    ikmPut(h, 1, 1, creature(9303, "Small", kIkmCorn, 0, 1, 2));
    ikmPut(h, 1, 3, creature(9304, "Other", kIkmCorn, 0, 1, 5));
    ScriptAccess b(h);
    b.destroyCreature(0, 0);
    b.settle();
    CHECK(h.player(1).lanes[0].damage == 2 && !h.player(1).lanes[1].creature && h.player(1).lanes[3].damage == 2);
    CHECK(h.player(0).lanes[1].damage == 0);                  // not on its own side
    Game k = ikmTurn3(kIkmSwamp, kAllCorn);                   // exhausted: no explosion
    ikmPut(k, 0, 0, ikmCreature(170, "Bog Frog Bomb", LandscapeType::UselessSwamp, 2, 3, 8));
    ikmLane(k, 0, 0).exhausted = true;
    ikmPut(k, 1, 0, creature(9302, "Big", kIkmCorn, 0, 1, 5));
    ScriptAccess c(k);
    c.destroyCreature(0, 0);
    CHECK(k.player(1).lanes[0].damage == 0);
    Game d = ikmTurn3(kIkmSwamp, kAllCorn);                   // killed in combat as a defender: it is ready, so it explodes on the Creatures opposing it
    ikmPut(d, 1, 0, ikmCreature(170, "Bog Frog Bomb", LandscapeType::UselessSwamp, 2, 3, 8));
    ikmPut(d, 1, 1, creature(9302, "Other", kIkmCorn, 0, 1, 5));
    ikmPut(d, 0, 0, creature(9303, "Hammer", kIkmBlue, 0, 9, 20));
    ikmPut(d, 0, 1, creature(9304, "Bystander", kIkmBlue, 0, 1, 20));
    CHECK(d.startFight().ok && d.fightWith(0).ok);
    CHECK(!d.player(1).lanes[0].creature);
    CHECK(d.player(0).lanes[0].damage == 3 + 2 && d.player(0).lanes[1].damage == 2);   // the Bomb's counter-attack (3) + the explosion (2); the explosion hits A's whole side
    CHECK(d.player(1).lanes[1].damage == 0);                                           // not the Bomb's own side
}

void testIkmCottonpult() {
    Game g = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(172, "Cottonpult", LandscapeType::NiceLands, 1, 1, 8));
    ikmPut(g, 1, 0, creature(9301, "Target", kIkmCorn, 0, 1, 30));
    CHECK(g.activate(0, false, ikmCr(1, 0)).ok);
    CHECK(g.player(1).lanes[0].damage == 1 && g.player(0).lanes[0].exhausted && g.player(0).lanes[0].flooped);   // under 5 damage: stays floop-ed
    // 5 or more damage: ready it and heal 1
    Game h = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(172, "Cottonpult", LandscapeType::NiceLands, 1, 1, 8));
    ikmPut(h, 1, 0, creature(9301, "Target", kIkmCorn, 0, 1, 30));
    ikmLane(h, 0, 0).damage = 5;
    CHECK(h.activate(0, false, ikmCr(1, 0)).ok);
    CHECK(h.player(1).lanes[0].damage == 1 && h.player(0).lanes[0].damage == 4 && !h.player(0).lanes[0].exhausted && !h.player(0).lanes[0].flooped);
    CHECK(h.activate(0, false, ikmCr(1, 0)).ok);               // ready again: it can be used again (now with 4 damage: stays floop-ed)
    CHECK(h.player(1).lanes[0].damage == 2 && h.player(0).lanes[0].exhausted && h.player(0).lanes[0].damage == 4);
    // its own damage counts after the damage of the ability: 4 -> 5 when it targets itself
    Game s = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(s, 0, 0, ikmCreature(172, "Cottonpult", LandscapeType::NiceLands, 1, 1, 8));
    ikmLane(s, 0, 0).damage = 4;
    CHECK(s.activate(0, false, ikmCr(0, 0)).ok);
    CHECK(s.player(0).lanes[0].damage == 4 && !s.player(0).lanes[0].exhausted);   // 4 + 1 = 5: ready and heal 1
    // the whole ability resolves before anything is destroyed: 7 + 1 = 8 (its DEF) is healed back to 7
    Game l = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(l, 0, 0, ikmCreature(172, "Cottonpult", LandscapeType::NiceLands, 1, 1, 8));
    ikmLane(l, 0, 0).damage = 7;
    CHECK(l.activate(0, false, ikmCr(0, 0)).ok && l.player(0).lanes[0].creature && l.player(0).lanes[0].damage == 7);
    Game t = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(t, 0, 0, ikmCreature(172, "Cottonpult", LandscapeType::NiceLands, 1, 1, 8));
    ikmPut(t, 1, 0, creature(9301, "Target", kIkmCorn, 0, 1, 30));
    CHECK(!t.activate(0, false, ikmLand(1, 0)).ok && !t.activate(0, false).ok);   // the target is a Creature, and one is needed
}

void testIkmDrStuffenstein() {
    Game g = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(g, 0, 1, ikmCreature(173, "Dr. Stuffenstein", LandscapeType::NiceLands, 2, 1, 9));
    for (const int i : {0, 2, 3}) {
        ikmPut(g, 0, i, creature(9301 + i, "Friend", kIkmBlue, 0, 1, 20));
        ikmLane(g, 0, i).damage = 3;
    }
    ikmPut(g, 1, 1, creature(9310, "Foe", kIkmCorn, 0, 1, 20));
    ikmLane(g, 1, 1).damage = 3;
    CHECK(g.activate(1, false).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && ikmPending(g) == 2 && !g.pendingChoice()->optional);   // lanes 0 and 2 only
    CHECK(g.pick(0).ok);
    CHECK(ikmLane(g, 0, 0).damage == 1 && ikmLane(g, 0, 2).damage == 3 && ikmLane(g, 0, 3).damage == 3 && ikmLane(g, 1, 1).damage == 3);
    CHECK(ikmLane(g, 0, 1).exhausted && !g.canActivate(1, false).ok);

    Game h = ikmTurn3(kIkmNice, kAllCorn);                     // 5 or more damage: heal 2 from each of your Creatures instead (itself included)
    ikmPut(h, 0, 1, ikmCreature(173, "Dr. Stuffenstein", LandscapeType::NiceLands, 2, 1, 9));
    ikmLane(h, 0, 1).damage = 5;
    for (const int i : {0, 3}) {
        ikmPut(h, 0, i, creature(9301 + i, "Friend", kIkmBlue, 0, 1, 20));
        ikmLane(h, 0, i).damage = 3;
    }
    ikmPut(h, 1, 1, creature(9310, "Foe", kIkmCorn, 0, 1, 20));
    ikmLane(h, 1, 1).damage = 3;
    CHECK(h.activate(1, false).ok && !h.pendingChoice());
    CHECK(ikmLane(h, 0, 1).damage == 3 && ikmLane(h, 0, 0).damage == 1 && ikmLane(h, 0, 3).damage == 1 && ikmLane(h, 1, 1).damage == 3);

    Game one = ikmTurn3(kIkmNice, kAllCorn);                   // a single adjacent Creature: no question to ask
    ikmPut(one, 0, 0, ikmCreature(173, "Dr. Stuffenstein", LandscapeType::NiceLands, 2, 1, 9));
    ikmPut(one, 0, 1, creature(9301, "Friend", kIkmBlue, 0, 1, 20));
    ikmLane(one, 0, 1).damage = 1;
    CHECK(one.activate(0, false).ok && !one.pendingChoice() && ikmLane(one, 0, 1).damage == 0);

    Game none = ikmTurn3(kIkmNice, kAllCorn);                  // nobody on an adjacent Landscape (a Creature two Lanes away does not count)
    ikmPut(none, 0, 0, ikmCreature(173, "Dr. Stuffenstein", LandscapeType::NiceLands, 2, 1, 9));
    ikmPut(none, 0, 2, creature(9301, "Far", kIkmBlue, 0, 1, 20));
    CHECK(!none.canActivate(0, false).ok);
}

void testIkmEmperorPenguin() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(174, "Emperor Penguin", LandscapeType::IcyLands, 1, 1, 8));
    ikmPut(g, 0, 1, creature(9301, "Mine", kIkmBlue, 0, 3, 9));
    ikmPut(g, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 3, 9));
    ikmPut(g, 1, 1, creature(9303, "Theirs2", kIkmCorn, 0, 3, 9));
    CHECK(g.effectiveAttack(0, 1) == 3 && g.effectiveAttack(1, 0) == 3);
    ikmLane(g, 0, 1).frozen = true;
    ikmLane(g, 1, 0).frozen = true;
    CHECK(g.effectiveAttack(0, 1) == 2 && g.effectiveAttack(1, 0) == 2 && g.effectiveAttack(1, 1) == 3);   // every Creature on a frozen Landscape, of any player
    CHECK(g.effectiveAttack(0, 0) == 1);                       // the Penguin's own Landscape is not frozen
    ikmLane(g, 0, 0).frozen = true;
    CHECK(g.effectiveAttack(0, 0) == 0);                       // itself too
    ikmPut(g, 1, 3, ikmCreature(174, "Emperor Penguin", LandscapeType::IcyLands, 1, 1, 8));   // two Penguins: -2, never below 0
    CHECK(g.effectiveAttack(0, 1) == 1 && g.effectiveAttack(1, 0) == 1 && g.effectiveAttack(0, 0) == 0);
    ikmLane(g, 0, 1).frozen = false;
    CHECK(g.effectiveAttack(0, 1) == 3);                       // thawed: back to normal
    CHECK(g.effectiveDefense(1, 0) == 9);                      // only ATK
}

void testIkmFlySwatter() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(175, "Fly Swatter", LandscapeType::UselessSwamp, 1, 1, 6));
    g.mutablePlayerForTests(1).hand = {creature(9301, "One", kIkmCorn, 1, 1, 1), creature(9302, "Zero", kIkmCorn, 0, 1, 1), creature(9303, "Two", kIkmCorn, 2, 1, 1)};
    g.mutablePlayerForTests(0).hand = {creature(9304, "Mine0", kIkmBlue, 0, 1, 1)};
    CHECK(g.activate(0, false).ok);
    CHECK(!g.pendingChoice() && g.player(1).hand.size() == 2 && g.player(1).discard.size() == 1 && g.player(1).discard[0].id == 9302);   // the only cost-0 card goes
    CHECK(g.player(0).hand.size() == 1);

    Game h = ikmTurn3(kIkmSwamp, kAllCorn);                    // two cost-0 cards: the opponent chooses
    ikmPut(h, 0, 0, ikmCreature(175, "Fly Swatter", LandscapeType::UselessSwamp, 1, 1, 6));
    h.mutablePlayerForTests(1).hand = {creature(9301, "ZeroA", kIkmCorn, 0, 1, 1), creature(9302, "ZeroB", kIkmCorn, 0, 2, 2), creature(9303, "Two", kIkmCorn, 2, 1, 1)};
    CHECK(h.activate(0, false).ok);
    const PendingChoice* c = h.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 1 && !c->optional && c->options.size() == 2);
    CHECK(!h.declineChoice().ok);                              // mandatory
    CHECK(h.pick(1).ok && h.player(1).discard.size() == 1 && h.player(1).discard[0].id == 9302 && h.player(1).hand.size() == 2);

    Game n = ikmTurn3(kIkmSwamp, kAllCorn);                    // none: reveals the hand
    ikmPut(n, 0, 0, ikmCreature(175, "Fly Swatter", LandscapeType::UselessSwamp, 1, 1, 6));
    n.mutablePlayerForTests(1).hand = {creature(9301, "One", kIkmCorn, 1, 1, 1), creature(9303, "Two", kIkmCorn, 2, 1, 1)};
    n.takeLog();
    CHECK(n.activate(0, false).ok && !n.pendingChoice() && n.player(1).hand.size() == 2 && n.player(1).discard.empty());
    CHECK(ikmLogHas(n, "revela a mão"));
    Game e = ikmTurn3(kIkmSwamp, kAllCorn);                    // an empty hand: nothing to discard or reveal, no problem
    ikmPut(e, 0, 0, ikmCreature(175, "Fly Swatter", LandscapeType::UselessSwamp, 1, 1, 6));
    CHECK(e.activate(0, false).ok && !e.pendingChoice());
    CHECK(!e.canActivate(0, false).ok);                        // Floop: once
}

void testIkmFrostDragon() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(176, "Frost Dragon", LandscapeType::IcyLands, 2, 2, 10));
    CHECK(g.activate(0, false).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 2);   // your Landscape or the opposing one, in this Lane
    CHECK(!g.declineChoice().ok);
    CHECK(g.actionsLeft() == 1 && !g.player(0).lanes[0].exhausted);   // Pay 1 action (no Floop)
    CHECK(g.pick(1).ok && g.player(1).lanes[0].frozen && !g.player(0).lanes[0].frozen);
    CHECK(g.player(1).lanes[1].frozen == false);                      // only that Lane
    CHECK(g.activate(0, false).ok && !g.pendingChoice() && g.player(0).lanes[0].frozen);   // only your own Landscape is left: it must be that one
    CHECK(g.actionsLeft() == 0);
    ikmLane(g, 0, 0).frozen = true;
    CHECK(!g.canActivate(0, false).ok);                               // no action
    Game h = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(176, "Frost Dragon", LandscapeType::IcyLands, 2, 2, 10));
    ikmLane(h, 0, 0).frozen = true;
    ikmLane(h, 1, 0).frozen = true;
    CHECK(!h.canActivate(0, false).ok);                               // both Landscapes of the Lane are frozen already
    ikmLane(h, 1, 0).frozen = false;
    ikmLane(h, 0, 0).exhausted = true;                                // an ability that is not a Floop works while exhausted
    CHECK(h.canActivate(0, false).ok && h.activate(0, false).ok && h.player(1).lanes[0].frozen);   // the opposing one is the only choice: no question
    Game k = mixedGame(kIkmIcy, kAllCorn);                            // usable on the opening turn
    ikmPut(k, 0, 0, ikmCreature(176, "Frost Dragon", LandscapeType::IcyLands, 2, 2, 10));
    CHECK(k.activate(0, false).ok && ikmPending(k) == 2);
}

void testIkmFrozenFish() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(177, "Frozen Fish", LandscapeType::IcyLands, 1, 1, 8));
    ikmPut(g, 1, 0, creature(9301, "Wall", kIkmCorn, 0, 0, 20));
    CHECK(g.startFight().ok && g.fightWith(0).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && c->optional && c->options.size() == 2);   // "you may": a Landscape in this Lane
    CHECK(g.activePlayer() == 0);                                                                                    // the turn waits for the choice
    CHECK(g.pick(1).ok && g.player(1).lanes[0].frozen && !g.player(0).lanes[0].frozen && g.activePlayer() == 1);

    Game d = ikmTurn3(kIkmIcy, kAllCorn);                    // declined
    ikmPut(d, 0, 0, ikmCreature(177, "Frozen Fish", LandscapeType::IcyLands, 1, 1, 8));
    ikmPut(d, 1, 0, creature(9301, "Wall", kIkmCorn, 0, 0, 20));
    CHECK(d.startFight().ok && d.fightWith(0).ok && d.declineChoice().ok);
    CHECK(!d.player(1).lanes[0].frozen && !d.player(0).lanes[0].frozen);

    Game direct = ikmTurn3(kIkmIcy, kAllCorn);               // an attack on the opponent deals no damage "to a Creature"
    ikmPut(direct, 0, 0, ikmCreature(177, "Frozen Fish", LandscapeType::IcyLands, 1, 1, 8));
    CHECK(direct.startFight().ok && direct.fightWith(0).ok && !direct.pendingChoice());

    Game zero = ikmTurn3(kIkmIcy, kAllCorn);                 // no damage dealt (0 ATK): nothing happens
    ikmPut(zero, 0, 0, ikmCreature(177, "Frozen Fish", LandscapeType::IcyLands, 1, 0, 8));
    ikmPut(zero, 1, 0, creature(9301, "Wall", kIkmCorn, 0, 0, 20));
    CHECK(zero.startFight().ok && zero.fightWith(0).ok && !zero.pendingChoice());

    Game def = ikmTurn3(kIkmIcy, kAllCorn);                  // as a defender: it deals its damage back, its owner decides
    ikmPut(def, 0, 0, creature(9302, "Attacker", kIkmBlue, 0, 2, 9));
    ikmPut(def, 1, 0, ikmCreature(177, "Frozen Fish", LandscapeType::IcyLands, 1, 1, 8));
    CHECK(def.startFight().ok && def.fightWith(0).ok);
    CHECK(def.pendingChoice() && def.pendingChoice()->player == 1 && def.pendingChoice()->optional && ikmPending(def) == 2);
    CHECK(def.pick(1).ok && def.player(0).lanes[0].frozen && !def.player(1).lanes[0].frozen);   // option 1: the opposing Landscape of that Lane (option 0 is B's own)
}

void testIkmIcemeister() {
    Game g = mixedGame(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(181, "Icemeister", LandscapeType::IcyLands, 2, 1, 10));
    ikmPut(g, 0, 1, creature(9301, "Mine on ice", kIkmBlue, 0, 1, 9));
    ikmPut(g, 0, 2, creature(9302, "Mine dry", kIkmBlue, 0, 1, 9));
    ikmPut(g, 1, 0, creature(9303, "Theirs on ice", kIkmCorn, 0, 1, 9));
    ikmPut(g, 1, 3, creature(9304, "Theirs dry", kIkmCorn, 0, 1, 9));
    ikmLane(g, 0, 1).frozen = true;
    ikmLane(g, 1, 0).frozen = true;
    ikmLane(g, 1, 2).frozen = true;                          // a frozen Landscape with no Creature: nothing happens
    CHECK(g.endTurn().ok);                                   // A's turn 1 is over: B's turn 2 starts (not the start of A's turn)
    CHECK(g.turnNumber() == 2 && ikmLane(g, 0, 1).damage == 0 && ikmLane(g, 1, 0).damage == 0);
    for (const int i : {0, 3}) ikmLane(g, 1, i).exhausted = true;      // B does not fight in turn 2
    CHECK(g.endTurn().ok);                                   // A's turn 3 starts: 1 damage to each Creature on a frozen Landscape, anyone's
    CHECK(g.turnNumber() == 3 && ikmLane(g, 0, 1).damage == 1 && ikmLane(g, 1, 0).damage == 1);
    CHECK(ikmLane(g, 0, 0).damage == 0 && ikmLane(g, 0, 2).damage == 0 && ikmLane(g, 1, 3).damage == 0);
    for (const int i : {0, 1, 2}) ikmLane(g, 0, i).exhausted = true;   // A does not fight in turn 3
    CHECK(g.endTurn().ok);                                   // B's turn 4 starts: not the start of A's turn
    CHECK(g.turnNumber() == 4 && ikmLane(g, 0, 1).damage == 1 && ikmLane(g, 1, 0).damage == 1);
    // it can kill: a Creature with 1 life left on a frozen Landscape
    Game k = mixedGame(kIkmIcy, kAllCorn);
    ikmPut(k, 0, 0, ikmCreature(181, "Icemeister", LandscapeType::IcyLands, 2, 1, 10));
    ikmPut(k, 1, 1, creature(9301, "Weak", kIkmCorn, 0, 1, 1));
    ikmLane(k, 1, 1).frozen = true;
    CHECK(k.endTurn().ok && k.endTurn().ok);
    CHECK(!k.player(1).lanes[1].creature);
}

void testIkmManWitch() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(182, "Man-Witch", LandscapeType::UselessSwamp, 2, 1, 11));
    g.mutablePlayerForTests(0).hand = ikmFiller(2);
    g.mutablePlayerForTests(1).hand = ikmFiller(2, 9420);
    ScriptAccess a(g);
    a.discardFromHand(1, 0);
    CHECK(g.player(1).hp == 24);                             // an opponent discards: 1 damage to them
    a.discardFromHand(0, 0);
    CHECK(g.player(0).hp == 25);                             // you discard: nothing
    ikmPut(g, 0, 1, ikmCreature(182, "Man-Witch", LandscapeType::UselessSwamp, 2, 1, 11));
    a.discardFromHand(1, 0);
    CHECK(g.player(1).hp == 22);                             // two of them: 1 damage each
    // the opponent's Man-Witch punishes you, also when the discard is the cost of thawing a Landscape
    Game h = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmPut(h, 1, 0, ikmCreature(182, "Man-Witch", LandscapeType::UselessSwamp, 2, 1, 11));
    ikmLane(h, 0, 2).frozen = true;
    h.mutablePlayerForTests(0).hand = ikmFiller(1);
    CHECK(h.thaw(2, {0}).ok);
    CHECK(h.player(0).hp == 24 && h.player(1).hp == 25);
}

void testIkmMusicMallard() {
    Game g = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(183, "Music Mallard", LandscapeType::NiceLands, 1, 0, 9));
    const std::size_t deck = g.player(0).deck.size();
    CHECK(g.activate(0, false).ok);
    CHECK(g.player(0).hand.size() == 1 && g.player(0).deck.size() == deck - 1);   // 1 card
    Game h = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(183, "Music Mallard", LandscapeType::NiceLands, 1, 0, 9));
    ikmLane(h, 0, 0).damage = 4;
    CHECK(h.activate(0, false).ok && h.player(0).hand.size() == 1);               // 4 damage: still 1
    Game k = ikmTurn3(kIkmNice, kAllCorn);
    ikmPut(k, 0, 0, ikmCreature(183, "Music Mallard", LandscapeType::NiceLands, 1, 0, 9));
    ikmLane(k, 0, 0).damage = 5;
    CHECK(k.activate(0, false).ok && k.player(0).hand.size() == 2);               // 5 or more: one more
    Game e = ikmTurn3(kIkmNice, kAllCorn);                                          // empty deck: no card, no problem
    ikmPut(e, 0, 0, ikmCreature(183, "Music Mallard", LandscapeType::NiceLands, 1, 0, 9));
    e.mutablePlayerForTests(0).deck.clear();
    CHECK(e.activate(0, false).ok && e.player(0).hand.empty());
}

void testIkmReignDeer() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(185, "Reign Deer", LandscapeType::IcyLands, 2, 4, 4));
    ikmLane(g, 0, 1).frozen = true;
    ikmLane(g, 0, 3).frozen = true;
    ikmLane(g, 1, 2).frozen = true;                          // every frozen Landscape, the opponent's included
    CHECK(g.activate(0, false).ok && g.player(0).hand.size() == 3);
    Game h = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(185, "Reign Deer", LandscapeType::IcyLands, 2, 4, 4));
    CHECK(h.activate(0, false).ok && h.player(0).hand.empty());   // none frozen: no card
}

void testIkmSlayRider() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(186, "Slay Rider", LandscapeType::IcyLands, 1, 0, 5));
    ikmPut(g, 0, 1, creature(9301, "Mine on ice", kIkmBlue, 0, 1, 9));
    ikmPut(g, 1, 0, creature(9302, "Theirs on ice", kIkmCorn, 0, 1, 9));
    ikmPut(g, 1, 1, creature(9303, "Theirs dry", kIkmCorn, 0, 1, 9));
    ikmLane(g, 0, 1).frozen = true;
    ikmLane(g, 1, 0).frozen = true;
    CHECK(g.activate(0, false).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 2);   // only Creatures on frozen Landscapes (any player)
    CHECK(botResolveChoice(g, 0));                           // the bot picks the opposing Creature
    CHECK(ikmLane(g, 1, 0).damage == 3 && ikmLane(g, 0, 1).damage == 0 && ikmLane(g, 1, 1).damage == 0);
    Game one = ikmTurn3(kIkmIcy, kAllCorn);                  // a single target: no question; it can kill
    ikmPut(one, 0, 0, ikmCreature(186, "Slay Rider", LandscapeType::IcyLands, 1, 0, 5));
    ikmPut(one, 1, 2, creature(9302, "Theirs", kIkmCorn, 0, 1, 3));
    ikmLane(one, 1, 2).frozen = true;
    CHECK(one.activate(0, false).ok && !one.pendingChoice() && !one.player(1).lanes[2].creature);
    Game none = ikmTurn3(kIkmIcy, kAllCorn);                 // no Creature on a frozen Landscape: cannot be used
    ikmPut(none, 0, 0, ikmCreature(186, "Slay Rider", LandscapeType::IcyLands, 1, 0, 5));
    ikmPut(none, 1, 2, creature(9302, "Theirs", kIkmCorn, 0, 1, 3));
    ikmLane(none, 1, 3).frozen = true;                       // frozen but empty
    CHECK(!none.canActivate(0, false).ok);
    ikmLane(none, 1, 2).frozen = true;
    ikmLane(none, 1, 2).shielded = true;                     // Cave of Solitude: the opponent cannot target it
    CHECK(!none.canActivate(0, false).ok);
}

void testIkmSnowAngel() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(187, "Snow Angel", LandscapeType::IcyLands, 1, 2, 7));
    ikmPut(g, 0, 1, creature(9301, "Mine", kIkmBlue, 0, 1, 20));
    ikmPut(g, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 1, 20));
    ikmLane(g, 0, 0).damage = 1;
    ikmLane(g, 0, 1).damage = 5;
    ikmLane(g, 1, 0).damage = 5;
    ikmLane(g, 0, 2).frozen = true;
    ikmLane(g, 1, 3).frozen = true;
    CHECK(g.activate(0, false).ok);
    CHECK(ikmLane(g, 0, 0).damage == 0 && ikmLane(g, 0, 1).damage == 3 && ikmLane(g, 1, 0).damage == 5);   // 1 damage per frozen Landscape (2), only your Creatures
    Game h = ikmTurn3(kIkmIcy, kAllCorn);                    // none frozen: nothing
    ikmPut(h, 0, 0, ikmCreature(187, "Snow Angel", LandscapeType::IcyLands, 1, 2, 7));
    ikmLane(h, 0, 0).damage = 3;
    CHECK(h.activate(0, false).ok && ikmLane(h, 0, 0).damage == 3);
}

void testIkmSnowBunny() {
    Game g = mixedGame(kIkmIcy, kAllCorn);                   // no Floop: usable on the opening turn
    ikmPut(g, 0, 0, ikmCreature(188, "Snow Bunny", LandscapeType::IcyLands, 1, 3, 3));
    const auto specs = g.activateSpecs(0, false);
    CHECK(specs.size() == 1 && specs[0].kind == TargetKind::AnyLandscape);
    CHECK(!g.activate(0, false, ikmCr(1, 1)).ok);            // a Landscape, not a Creature
    CHECK(g.activate(0, false, ikmLand(1, 2)).ok);
    CHECK(g.player(1).lanes[2].frozen && !g.player(0).lanes[0].creature && g.player(0).discard.size() == 1 && g.player(0).discard[0].id == 188);
    // any Landscape, also your own; an already frozen one is a legal target; an exhausted Bunny can still be destroyed (not a Floop)
    Game h = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(188, "Snow Bunny", LandscapeType::IcyLands, 1, 3, 3));
    ikmLane(h, 0, 0).exhausted = true;
    CHECK(h.activate(0, false, ikmLand(0, 3)).ok && h.player(0).lanes[3].frozen && !h.player(0).lanes[0].creature);
    Game k = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(k, 0, 0, ikmCreature(188, "Snow Bunny", LandscapeType::IcyLands, 1, 3, 3));
    ikmLane(k, 1, 1).frozen = true;
    CHECK(k.activate(0, false, ikmLand(1, 1)).ok && k.player(1).lanes[1].frozen && !k.player(0).lanes[0].creature);
    Game bot = ikmTurn3(kIkmIcy, kAllCorn);                  // the bot keeps a healthy Bunny
    ikmPut(bot, 0, 0, ikmCreature(188, "Snow Bunny", LandscapeType::IcyLands, 1, 3, 3));
    botTryPlay(bot, 0);
    CHECK(bot.player(0).lanes[0].creature.has_value() && !bot.player(1).lanes[0].frozen);
}

void testIkmSprucyLucy() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(191, "Sprucy Lucy", LandscapeType::IcyLands, 2, 2, 9));
    CHECK(g.effectiveAttack(0, 0) == 2);
    ikmLane(g, 0, 1).frozen = true;
    CHECK(g.effectiveAttack(0, 0) == 3);
    ikmLane(g, 1, 0).frozen = true;
    ikmLane(g, 1, 2).frozen = true;                          // frozen Landscapes of both players count
    CHECK(g.effectiveAttack(0, 0) == 5 && g.effectiveDefense(0, 0) == 9);
    ikmLane(g, 1, 2).frozen = false;
    CHECK(g.effectiveAttack(0, 0) == 4);
    ikmPut(g, 1, 3, ikmCreature(191, "Sprucy Lucy", LandscapeType::IcyLands, 2, 2, 9));   // each Lucy counts them for itself
    CHECK(g.effectiveAttack(1, 3) == 4);
}

void testIkmUnicyclops() {
    Game g = mixedGame(kIkmSwamp, kAllCorn);
    ikmPut(g, 0, 0, ikmCreature(192, "Unicyclops", LandscapeType::UselessSwamp, 2, 1, 10));
    g.mutablePlayerForTests(0).hand = ikmFiller(1);
    g.mutablePlayerForTests(1).hand = ikmFiller(1, 9420);
    CHECK(g.endTurn().ok);                                   // B's turn 2: Unicyclops does not act on B's turn
    CHECK(!g.pendingChoice() && g.player(0).hand.size() == 1);
    CHECK(g.endTurn().ok);                                   // A's turn 3: A draws (turn) +1, Unicyclops: both draw 1
    CHECK(g.turnNumber() == 3 && g.player(0).hand.size() == 3 && g.player(1).hand.size() == 3);   // B: 1 + its turn-2 draw + 1
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Discard && c->player == 0 && c->count == 1);       // the owner first
    CHECK(g.chooseDiscard(0).ok);
    c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Discard && c->player == 1 && c->count == 1);
    CHECK(g.chooseDiscard(0).ok);
    CHECK(!g.pendingChoice() && g.player(0).hand.size() == 2 && g.player(1).hand.size() == 2);
    // an empty deck: the player still discards what they have
    Game h = mixedGame(kIkmSwamp, kAllCorn);
    ikmPut(h, 0, 0, ikmCreature(192, "Unicyclops", LandscapeType::UselessSwamp, 2, 1, 10));
    h.mutablePlayerForTests(0).hand = ikmFiller(1);
    h.mutablePlayerForTests(1).hand = ikmFiller(1, 9420);
    h.mutablePlayerForTests(1).deck.clear();
    CHECK(h.endTurn().ok && h.endTurn().ok);
    CHECK(h.player(1).hand.size() == 1 && h.pendingChoice() && h.pendingChoice()->player == 0);
    CHECK(h.chooseDiscard(0).ok && h.pendingChoice() && h.pendingChoice()->player == 1);           // B has no deck but still holds its 1 card
    CHECK(h.chooseDiscard(0).ok && h.player(1).hand.empty() && !h.pendingChoice());
    // with Man-Witch: the opponent's discard from Unicyclops hurts them, yours does not
    Game w = mixedGame(kIkmSwamp, kAllCorn);
    ikmPut(w, 0, 0, ikmCreature(192, "Unicyclops", LandscapeType::UselessSwamp, 2, 1, 10));
    ikmPut(w, 0, 1, ikmCreature(182, "Man-Witch", LandscapeType::UselessSwamp, 2, 1, 11));
    CHECK(w.endTurn().ok && w.endTurn().ok);
    CHECK(w.pendingChoice() && w.pendingChoice()->player == 0 && w.chooseDiscard(0).ok && w.player(0).hp == 25);
    CHECK(w.pendingChoice() && w.pendingChoice()->player == 1 && w.chooseDiscard(0).ok && w.player(1).hp == 24);
}

// ---------------------------------------------------------------- Spells

void testIkmBlackHolePendant() {
    const std::array<LandscapeType, 4> mixed{LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::BluePlains, LandscapeType::IcyLands};
    Game g = ikmTurn3(kAllBlue, mixed);
    ikmPut(g, 0, 0, creature(9301, "Mine", kIkmBlue, 0, 2, 9));
    ikmPut(g, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 2, 9));
    g.mutablePlayerForTests(0).hand = {ikmSpell(193, "Black Hole Pendant", LandscapeType::Rainbow, 0), ikmSpell(193, "Black Hole Pendant", LandscapeType::Rainbow, 0)};
    CHECK(g.targetSpecs(0).size() == 1 && g.targetSpecs(0)[0].kind == TargetKind::AnyCreature);
    CHECK(g.playCard(0, 0, ikmCr(0, 0)).ok);
    CHECK(g.effectiveAttack(0, 0) == 5);                     // 3 different types (Cornfield, BluePlains, IcyLands)
    ikmLane(g, 1, 3).faceDown = true;                        // a face-down Landscape has no type
    CHECK(g.playCard(0, 0, ikmCr(1, 0)).ok);                 // any Creature, also the opponent's
    CHECK(g.effectiveAttack(1, 0) == 4);
    CHECK(g.endTurn().ok);                                   // "this turn"
    CHECK(g.effectiveAttack(0, 0) == 2);
    Game h = ikmTurn3(kAllBlue, kAllCorn);                   // one type: +1
    ikmPut(h, 0, 0, creature(9301, "Mine", kIkmBlue, 0, 2, 9));
    h.mutablePlayerForTests(0).hand = {ikmSpell(193, "Black Hole Pendant", LandscapeType::Rainbow, 0)};
    CHECK(h.playCard(0, 0, ikmCr(0, 0)).ok && h.effectiveAttack(0, 0) == 3);
}

void testIkmBloodBath() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    g.mutablePlayerForTests(0).hand = {ikmSpell(194, "Blood Bath", LandscapeType::UselessSwamp, 2)};
    g.mutablePlayerForTests(1).hand = {creature(9301, "Cheap", kIkmCorn, 1, 1, 1), creature(9302, "Two", kIkmCorn, 2, 1, 1), creature(9303, "Three", kIkmCorn, 3, 1, 1)};
    CHECK(g.targetSpecs(0).size() == 1 && g.targetSpecs(0)[0].kind == TargetKind::OpposingPlayer);
    CHECK(!g.playCard(0, 0, ikmPlayer(0)).ok);               // an opponent, not yourself
    CHECK(g.playCard(0, 0, ikmPlayer(1)).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 1 && c->optional && c->options.size() == 2);   // only cost 2 or greater
    CHECK(g.player(1).hp == 25);
    CHECK(g.declineChoice().ok && g.player(1).hp == 20 && g.player(1).hand.size() == 3);   // they do not: 5 damage
    Game h = ikmTurn3(kIkmSwamp, kAllCorn);                  // they do: no damage
    h.mutablePlayerForTests(0).hand = {ikmSpell(194, "Blood Bath", LandscapeType::UselessSwamp, 2)};
    h.mutablePlayerForTests(1).hand = {creature(9301, "Cheap", kIkmCorn, 1, 1, 1), creature(9302, "Two", kIkmCorn, 2, 1, 1)};
    CHECK(h.playCard(0, 0, ikmPlayer(1)).ok && ikmPending(h) == 1);
    CHECK(h.pick(0).ok && h.player(1).hp == 25 && h.player(1).hand.size() == 1 && h.player(1).hand[0].id == 9301 && h.player(1).discard.size() == 1);
    Game k = ikmTurn3(kIkmSwamp, kAllCorn);                  // no card with cost 2 or greater: they cannot discard
    k.mutablePlayerForTests(0).hand = {ikmSpell(194, "Blood Bath", LandscapeType::UselessSwamp, 2)};
    k.mutablePlayerForTests(1).hand = {creature(9301, "Cheap", kIkmCorn, 1, 1, 1)};
    CHECK(k.playCard(0, 0, ikmPlayer(1)).ok && !k.pendingChoice() && k.player(1).hp == 20 && k.player(1).hand.size() == 1);
    Game e = ikmTurn3(kIkmSwamp, kAllCorn);                  // empty hand
    e.mutablePlayerForTests(0).hand = {ikmSpell(194, "Blood Bath", LandscapeType::UselessSwamp, 2)};
    CHECK(e.playCard(0, 0, ikmPlayer(1)).ok && e.player(1).hp == 20);
    // the bot: takes the damage while healthy, pays the card when 5 damage would hurt
    Game b = ikmTurn3(kIkmSwamp, kAllCorn);
    b.mutablePlayerForTests(0).hand = {ikmSpell(194, "Blood Bath", LandscapeType::UselessSwamp, 2)};
    b.mutablePlayerForTests(1).hand = {creature(9302, "Two", kIkmCorn, 2, 1, 1)};
    CHECK(b.playCard(0, 0, ikmPlayer(1)).ok && botResolveChoice(b, 1) && b.player(1).hp == 20);
    Game w = ikmTurn3(kIkmSwamp, kAllCorn);
    w.mutablePlayerForTests(0).hand = {ikmSpell(194, "Blood Bath", LandscapeType::UselessSwamp, 2)};
    w.mutablePlayerForTests(1).hand = {creature(9302, "Two", kIkmCorn, 2, 1, 1)};
    w.mutablePlayerForTests(1).hp = 8;
    CHECK(w.playCard(0, 0, ikmPlayer(1)).ok && botResolveChoice(w, 1) && w.player(1).hp == 8 && w.player(1).hand.empty());
}

void testIkmBloodTransfusion() {
    Game g = ikmTurn3(kAllBlue, kAllCorn);
    ikmPut(g, 0, 0, creature(9301, "Hurt", kIkmBlue, 0, 1, 20));
    ikmLane(g, 0, 0).damage = 10;
    g.mutablePlayerForTests(0).discard = {creature(9310, "Cost1", kIkmBlue, 1, 1, 1), creature(9311, "Cost3", kIkmBlue, 3, 1, 1)};
    g.mutablePlayerForTests(1).discard = {creature(9312, "Cost2", kIkmCorn, 2, 1, 1)};
    g.mutablePlayerForTests(0).hand = {ikmSpell(195, "Blood Transfusion", LandscapeType::Rainbow, 0)};
    CHECK(g.targetSpecs(0).size() == 1 && g.targetSpecs(0)[0].kind == TargetKind::AnyCreature);
    CHECK(g.playCard(0, 0, ikmCr(0, 0)).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 3);   // the Spell itself is not in a pile yet
    CHECK(g.pick(1).ok);                                     // Cost3 (index 1 of A's pile)
    CHECK(ikmLane(g, 0, 0).damage == 7);                     // healed X = 3
    CHECK(g.player(0).discard.size() == 2 && g.player(0).discard[0].id == 9310 && g.player(0).discard[1].id == 195);   // gone from the pile...
    CHECK(g.player(0).removedFromGame.size() == 1 && g.player(0).removedFromGame[0].id == 9311 && g.player(0).timeout.empty());   // ...and out of the game (not in time-out)
    CHECK(g.player(1).discard.size() == 1 && g.player(1).removedFromGame.empty());
    // from the opponent's pile, healing capped by the damage on the Creature
    Game h = ikmTurn3(kAllBlue, kAllCorn);
    ikmPut(h, 0, 0, creature(9301, "Hurt", kIkmBlue, 0, 1, 20));
    ikmLane(h, 0, 0).damage = 1;
    h.mutablePlayerForTests(1).discard = {creature(9312, "Cost2", kIkmCorn, 2, 1, 1)};
    h.mutablePlayerForTests(0).hand = {ikmSpell(195, "Blood Transfusion", LandscapeType::Rainbow, 0)};
    CHECK(h.playCard(0, 0, ikmCr(0, 0)).ok && !h.pendingChoice());   // a single card: no question
    CHECK(ikmLane(h, 0, 0).damage == 0 && h.player(1).discard.empty() && h.player(1).removedFromGame.size() == 1);   // the owner's zone, not the caster's
    // no card in any pile: nothing is removed and nothing healed
    Game e = ikmTurn3(kAllBlue, kAllCorn);
    ikmPut(e, 0, 0, creature(9301, "Hurt", kIkmBlue, 0, 1, 20));
    ikmLane(e, 0, 0).damage = 4;
    e.mutablePlayerForTests(0).hand = {ikmSpell(195, "Blood Transfusion", LandscapeType::Rainbow, 0)};
    CHECK(e.playCard(0, 0, ikmCr(0, 0)).ok && !e.pendingChoice() && ikmLane(e, 0, 0).damage == 4);
    // the bot removes the most expensive card
    Game b = ikmTurn3(kAllBlue, kAllCorn);
    ikmPut(b, 0, 0, creature(9301, "Hurt", kIkmBlue, 0, 1, 20));
    ikmLane(b, 0, 0).damage = 10;
    b.mutablePlayerForTests(0).discard = {creature(9310, "Cost1", kIkmBlue, 1, 1, 1), creature(9311, "Cost3", kIkmBlue, 3, 1, 1)};
    b.mutablePlayerForTests(0).hand = {ikmSpell(195, "Blood Transfusion", LandscapeType::Rainbow, 0)};
    CHECK(b.playCard(0, 0, ikmCr(0, 0)).ok && botResolveChoice(b, 0) && ikmLane(b, 0, 0).damage == 7);
}

void testIkmBumsAway() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    g.mutablePlayerForTests(0).hand = {ikmSpell(196, "Bums Away!", LandscapeType::UselessSwamp, 1)};
    ikmPut(g, 1, 0, creature(9301, "A", kIkmCorn, 0, 1, 9));
    ikmPut(g, 1, 2, creature(9302, "B", kIkmCorn, 0, 1, 9));
    ikmPut(g, 0, 1, creature(9303, "Mine", kIkmBlue, 0, 1, 9));
    g.mutablePlayerForTests(1).hand = ikmFiller(2);
    CHECK(g.playCard(0, 0, ikmPlayer(1)).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 1 && c->optional && c->options.size() == 2);   // any card
    CHECK(g.declineChoice().ok);                             // they do not: 2 damage to each of their Creatures
    CHECK(ikmLane(g, 1, 0).damage == 2 && ikmLane(g, 1, 2).damage == 2 && ikmLane(g, 0, 1).damage == 0);
    Game h = ikmTurn3(kIkmSwamp, kAllCorn);
    h.mutablePlayerForTests(0).hand = {ikmSpell(196, "Bums Away!", LandscapeType::UselessSwamp, 1)};
    ikmPut(h, 1, 0, creature(9301, "A", kIkmCorn, 0, 1, 9));
    h.mutablePlayerForTests(1).hand = ikmFiller(2);
    CHECK(h.playCard(0, 0, ikmPlayer(1)).ok && h.pick(1).ok);   // they do: nothing else happens
    CHECK(ikmLane(h, 1, 0).damage == 0 && h.player(1).hand.size() == 1 && h.player(1).discard.size() == 1);
    Game e = ikmTurn3(kIkmSwamp, kAllCorn);                  // no card to discard: the damage happens (and kills)
    e.mutablePlayerForTests(0).hand = {ikmSpell(196, "Bums Away!", LandscapeType::UselessSwamp, 1)};
    ikmPut(e, 1, 0, creature(9301, "Weak", kIkmCorn, 0, 1, 2));
    CHECK(e.playCard(0, 0, ikmPlayer(1)).ok && !e.pendingChoice() && !e.player(1).lanes[0].creature);
    Game b = ikmTurn3(kIkmSwamp, kAllCorn);                  // the bot gives up a card to save several Creatures, not to save one
    b.mutablePlayerForTests(0).hand = {ikmSpell(196, "Bums Away!", LandscapeType::UselessSwamp, 1)};
    ikmPut(b, 1, 0, creature(9301, "A", kIkmCorn, 0, 1, 9));
    ikmPut(b, 1, 1, creature(9302, "B", kIkmCorn, 0, 1, 9));
    b.mutablePlayerForTests(1).hand = ikmFiller(2);
    CHECK(b.playCard(0, 0, ikmPlayer(1)).ok && botResolveChoice(b, 1) && b.player(1).hand.size() == 1 && ikmLane(b, 1, 0).damage == 0);
}

void testIkmFreezeSpells() {
    // 197 Freeze Ray
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    g.mutablePlayerForTests(0).hand = {ikmSpell(197, "Freeze Ray", LandscapeType::IcyLands, 1), ikmSpell(197, "Freeze Ray", LandscapeType::IcyLands, 1)};
    ikmPut(g, 1, 1, creature(9301, "Foe", kIkmCorn, 0, 1, 9));
    CHECK(g.targetSpecs(0).size() == 1 && g.targetSpecs(0)[0].kind == TargetKind::AnyLandscape);
    CHECK(!g.playCard(0, 0, ikmCr(1, 1)).ok);                // a Landscape, not its Creature
    CHECK(g.playCard(0, 0, ikmLand(1, 1)).ok);
    CHECK(g.player(1).lanes[1].frozen && g.player(0).hand.size() == 1 + 1);   // frozen, then draw a card
    CHECK(g.playCard(0, 0, ikmLand(1, 1)).ok && g.player(0).hand.size() == 2);   // already frozen: still draws (and any Landscape is a legal target)
    Game o = ikmTurn3(kIkmIcy, kAllCorn);
    o.mutablePlayerForTests(0).hand = {ikmSpell(197, "Freeze Ray", LandscapeType::IcyLands, 1)};
    CHECK(o.playCard(0, 0, ikmLand(0, 2)).ok && o.player(0).lanes[2].frozen);   // your own Landscape is allowed

    // 198 Freezing Point
    Game p = ikmTurn3(kIkmIcy, kAllCorn);
    p.mutablePlayerForTests(0).hand = {ikmSpell(198, "Freezing Point", LandscapeType::IcyLands, 2)};
    ikmLane(p, 1, 2).frozen = true;
    CHECK(p.playCard(0, 0).ok);
    for (int i = 0; i < 4; ++i) CHECK(p.player(1).lanes[static_cast<std::size_t>(i)].frozen && !p.player(0).lanes[static_cast<std::size_t>(i)].frozen);

    // 202 Snow Way
    Game w = ikmTurn3(kIkmIcy, kAllCorn);
    w.mutablePlayerForTests(0).hand = {ikmSpell(202, "Snow Way", LandscapeType::IcyLands, 1), ikmSpell(202, "Snow Way", LandscapeType::IcyLands, 1)};
    const auto specs = w.targetSpecs(0);
    CHECK(specs.size() == 2 && specs[0].kind == TargetKind::AnyLandscape && specs[1].kind == TargetKind::AnyLandscape);
    CHECK(!w.playCardWithTargets(0, 0, {ikmLand(1, 0), ikmLand(1, 0)}).ok);   // 2 target Landscapes: two different ones
    CHECK(!w.playCardWithTargets(0, 0, {ikmLand(1, 0)}).ok);
    CHECK(w.playCardWithTargets(0, 0, {ikmLand(1, 0), ikmLand(0, 3)}).ok);    // any two, yours or theirs
    CHECK(w.player(1).lanes[0].frozen && w.player(0).lanes[3].frozen && !w.player(1).lanes[3].frozen);
    CHECK(w.playCardWithTargets(0, 0, {ikmLand(1, 1), ikmLand(1, 2)}).ok && w.player(1).lanes[1].frozen && w.player(1).lanes[2].frozen);
}

void testIkmFrostySpells() {
    // 199 Frosty Frolic
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    g.mutablePlayerForTests(0).hand = {ikmSpell(199, "Frosty Frolic", LandscapeType::IcyLands, 2)};
    ikmLane(g, 1, 0).frozen = true;
    ikmLane(g, 1, 3).frozen = true;
    ikmLane(g, 0, 1).frozen = true;                          // frozen Landscapes of the target player only
    g.mutablePlayerForTests(1).hand = ikmFiller(4);
    CHECK(g.targetSpecs(0).size() == 1 && g.targetSpecs(0)[0].kind == TargetKind::Player);
    CHECK(g.playCard(0, 0, ikmPlayer(1)).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Discard && c->player == 1 && c->count == 2);       // 1 card for each frozen Landscape they control
    CHECK(g.chooseDiscard(0).ok && g.chooseDiscard(0).ok && g.player(1).hand.size() == 2 && !g.pendingChoice());
    Game h = ikmTurn3(kIkmIcy, kAllCorn);                    // yourself, with a smaller hand than frozen Landscapes
    h.mutablePlayerForTests(0).hand = {ikmSpell(199, "Frosty Frolic", LandscapeType::IcyLands, 2), creature(9301, "Only", kIkmBlue, 1, 1, 1)};
    ikmLane(h, 0, 0).frozen = true;
    ikmLane(h, 0, 1).frozen = true;
    ikmLane(h, 0, 2).frozen = true;
    CHECK(h.playCard(0, 0, ikmPlayer(0)).ok);
    CHECK(h.pendingChoice() && h.pendingChoice()->player == 0 && h.pendingChoice()->count == 1);   // only 1 card is left in the hand
    CHECK(h.chooseDiscard(0).ok && h.player(0).hand.empty());
    Game n = ikmTurn3(kIkmIcy, kAllCorn);                    // none frozen: nothing
    n.mutablePlayerForTests(0).hand = {ikmSpell(199, "Frosty Frolic", LandscapeType::IcyLands, 2)};
    n.mutablePlayerForTests(1).hand = ikmFiller(2);
    CHECK(n.playCard(0, 0, ikmPlayer(1)).ok && !n.pendingChoice() && n.player(1).hand.size() == 2);

    // 200 Frozen Heart
    Game f = ikmTurn3(kAllBlue, kAllCorn);
    ikmPut(f, 1, 0, creature(9301, "Cold", kIkmCorn, 0, 1, 20));
    ikmPut(f, 1, 1, creature(9302, "Warm", kIkmCorn, 0, 1, 20));
    ikmLane(f, 1, 0).frozen = true;
    f.mutablePlayerForTests(0).hand = {ikmSpell(200, "Frozen Heart", LandscapeType::Rainbow, 0), ikmSpell(200, "Frozen Heart", LandscapeType::Rainbow, 0)};
    CHECK(f.playCard(0, 0, ikmCr(1, 0)).ok && ikmLane(f, 1, 0).damage == 3);   // on a frozen Landscape: 3 instead
    CHECK(f.playCard(0, 0, ikmCr(1, 1)).ok && ikmLane(f, 1, 1).damage == 1);   // otherwise 1
    // the Landscape under the Creature is what counts: frozen Landscape of the other player in the same Lane does not
    Game g2 = ikmTurn3(kAllBlue, kAllCorn);
    ikmPut(g2, 1, 2, creature(9301, "Warm", kIkmCorn, 0, 1, 20));
    ikmLane(g2, 0, 2).frozen = true;
    g2.mutablePlayerForTests(0).hand = {ikmSpell(200, "Frozen Heart", LandscapeType::Rainbow, 0)};
    CHECK(g2.playCard(0, 0, ikmCr(1, 2)).ok && ikmLane(g2, 1, 2).damage == 1);
}

void testIkmPentaid() {
    Game g = ikmTurn3(kIkmNice, kAllCorn);
    g.mutablePlayerForTests(0).hand = {ikmSpell(201, "Pentaid", LandscapeType::NiceLands, 1)};
    ikmPut(g, 0, 0, creature(9301, "Hurt4", kIkmBlue, 0, 1, 20));
    ikmLane(g, 0, 0).damage = 4;
    CHECK(!g.canPlay(0, 0).ok);                              // exactly 5 cannot be healed from a Creature with 4 damage
    ikmPut(g, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 1, 20));
    ikmLane(g, 1, 0).damage = 9;
    CHECK(!g.canPlay(0, 0).ok);                              // "you control"
    ikmPut(g, 0, 1, creature(9303, "Hurt8", kIkmBlue, 0, 1, 20));
    ikmLane(g, 0, 1).damage = 8;
    CHECK(g.canPlay(0, 0).ok && g.playCard(0, 0).ok && !g.pendingChoice());   // the only Creature with 5 or more: no question
    CHECK(ikmLane(g, 0, 1).damage == 3 && ikmLane(g, 0, 0).damage == 4);     // exactly 5
    Game h = ikmTurn3(kIkmNice, kAllCorn);                   // two candidates: the player chooses
    h.mutablePlayerForTests(0).hand = {ikmSpell(201, "Pentaid", LandscapeType::NiceLands, 1)};
    ikmPut(h, 0, 0, creature(9301, "A", kIkmBlue, 0, 1, 20));
    ikmPut(h, 0, 2, creature(9302, "B", kIkmBlue, 0, 1, 20));
    ikmLane(h, 0, 0).damage = 5;
    ikmLane(h, 0, 2).damage = 6;
    CHECK(h.playCard(0, 0).ok && ikmPending(h) == 2 && !h.pendingChoice()->optional);
    CHECK(h.pick(1).ok && ikmLane(h, 0, 0).damage == 5 && ikmLane(h, 0, 2).damage == 1);
    Game e = ikmTurn3(kIkmNice, kAllCorn);                   // exactly 5 damage: it can be healed completely
    e.mutablePlayerForTests(0).hand = {ikmSpell(201, "Pentaid", LandscapeType::NiceLands, 1)};
    ikmPut(e, 0, 0, creature(9301, "A", kIkmBlue, 0, 1, 20));
    ikmLane(e, 0, 0).damage = 5;
    CHECK(e.playCard(0, 0).ok && ikmLane(e, 0, 0).damage == 0);
}

// ---------------------------------------------------------------- Buildings

void testIkmAutoPlucker() {
    Game g = ikmTurn3(kIkmNice, kAllCorn);
    ikmBuild(g, 0, 0, ikmBuilding(203, "Auto-Plucker", LandscapeType::NiceLands, 1));
    CHECK(!g.canActivate(0, true).ok);                       // no Creature of yours in this Lane
    ikmPut(g, 0, 1, creature(9302, "Elsewhere", kIkmBlue, 0, 1, 9));
    CHECK(!g.canActivate(0, true).ok);                       // another Lane does not count
    ikmPut(g, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 9));
    ikmLane(g, 0, 0).damage = 3;
    CHECK(g.canActivate(0, true).ok && g.activate(0, true).ok);
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 2);   // heal or deal
    CHECK(g.pick(0).ok && ikmLane(g, 0, 0).damage == 2 && ikmLane(g, 0, 1).damage == 0);
    CHECK(!g.canActivate(0, true).ok);                       // Floop: once
    Game h = ikmTurn3(kIkmNice, kAllCorn);
    ikmBuild(h, 0, 0, ikmBuilding(203, "Auto-Plucker", LandscapeType::NiceLands, 1));
    ikmPut(h, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 9));
    ikmLane(h, 0, 0).damage = 3;
    CHECK(h.activate(0, true).ok && h.pick(1).ok && ikmLane(h, 0, 0).damage == 4);   // deal 1 damage to your own Creature
    Game k = ikmTurn3(kIkmNice, kAllCorn);                   // it can kill your Creature
    ikmBuild(k, 0, 0, ikmBuilding(203, "Auto-Plucker", LandscapeType::NiceLands, 1));
    ikmPut(k, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 2));
    ikmLane(k, 0, 0).damage = 1;
    CHECK(k.activate(0, true).ok && k.pick(1).ok && !k.player(0).lanes[0].creature);
    Game b = ikmTurn3(kIkmNice, kAllCorn);                   // the bot heals a damaged Creature
    ikmBuild(b, 0, 0, ikmBuilding(203, "Auto-Plucker", LandscapeType::NiceLands, 1));
    ikmPut(b, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 9));
    ikmLane(b, 0, 0).damage = 2;
    CHECK(botTryPlay(b, 0) && b.pendingChoice() && botResolveChoice(b, 0));
    CHECK(ikmLane(b, 0, 0).damage == 1);
}

void testIkmCardboardMansion() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    g.mutablePlayerForTests(0).hand = {ikmBuilding(204, "Cardboard Mansion", LandscapeType::UselessSwamp, 5)};
    CHECK(g.effectiveCost(0, 0) == 5);
    auto& discard = g.mutablePlayerForTests(0).discard;
    for (int i = 0; i < 4; ++i) discard.push_back(creature(9500 + i, "D", kIkmBlue, 0, 1, 1));
    CHECK(g.effectiveCost(0, 0) == 5);                       // 4 cards: no reduction yet
    discard.push_back(creature(9510, "D", kIkmBlue, 0, 1, 1));
    CHECK(g.effectiveCost(0, 0) == 4);                       // 5 cards: 1 less
    for (int i = 0; i < 9; ++i) discard.push_back(creature(9520 + i, "D", kIkmBlue, 0, 1, 1));
    CHECK(g.effectiveCost(0, 0) == 3);                       // 14 cards
    discard.push_back(creature(9540, "D", kIkmBlue, 0, 1, 1));
    CHECK(g.effectiveCost(0, 0) == 2);                       // 15 cards
    CHECK(g.canPlay(0, 0).ok);                               // 2 Actions and 2 Useless Swamps are enough now
    for (int i = 0; i < 20; ++i) g.mutablePlayerForTests(1).discard.push_back(creature(9560 + i, "D", kIkmCorn, 0, 1, 1));
    CHECK(g.effectiveCost(0, 0) == 2);                       // only YOUR discard pile counts
    CHECK(g.playCard(0, 0).ok && g.actionsLeft() == 0 && g.player(0).lanes[0].building);
    Game h = ikmTurn3(kIkmSwamp, kAllCorn);                  // 25 cards: free
    h.mutablePlayerForTests(0).hand = {ikmBuilding(204, "Cardboard Mansion", LandscapeType::UselessSwamp, 5)};
    for (int i = 0; i < 25; ++i) h.mutablePlayerForTests(0).discard.push_back(creature(9500 + i, "D", kIkmBlue, 0, 1, 1));
    CHECK(h.effectiveCost(0, 0) == 0 && h.playCard(0, 1).ok && h.actionsLeft() == 2);
    // FLOOP >>> Gain 1 action
    CHECK(h.activate(1, true).ok && h.actionsLeft() == 3);
    CHECK(!h.canActivate(1, true).ok);
    Game p = ikmTurn3(kIkmSwamp, kAllCorn);                  // not enough Actions without a discard pile
    p.mutablePlayerForTests(0).hand = {ikmBuilding(204, "Cardboard Mansion", LandscapeType::UselessSwamp, 5)};
    CHECK(!p.canPlay(0, 0).ok);
}

void testIkmCrystalPalace() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(g, 0, 1, ikmBuilding(205, "Crystal Palace", LandscapeType::IcyLands, 1));
    ikmPut(g, 0, 0, creature(9301, "Mine", kIkmBlue, 0, 1, 20));
    ikmPut(g, 1, 0, creature(9302, "Theirs", kIkmCorn, 0, 1, 20));
    ScriptAccess a(g);
    a.freezeLandscape(0, 0);                                 // another Lane: nothing
    a.freezeLandscape(1, 2);
    CHECK(!g.pendingChoice() && ikmLane(g, 1, 0).damage == 0);
    a.freezeLandscape(0, 1);                                 // your Landscape of this Lane
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 2);   // target Creature: any
    CHECK(g.pick(1).ok && ikmLane(g, 1, 0).damage == 2 && ikmLane(g, 0, 0).damage == 0);
    ikmPut(g, 1, 1, creature(9303, "Theirs in lane", kIkmCorn, 0, 1, 20));
    a.freezeLandscape(1, 1);                                 // the opposing Landscape of this Lane
    CHECK(g.pendingChoice() && g.pendingChoice()->options.size() == 3);
    CHECK(botResolveChoice(g, 0));                           // the bot hits an opposing Creature
    CHECK(ikmLane(g, 0, 0).damage == 0 && ikmLane(g, 1, 0).damage + ikmLane(g, 1, 1).damage == 4);
    a.freezeLandscape(0, 1);                                 // already frozen: it does not "become" frozen again
    CHECK(!g.pendingChoice());
    Game one = ikmTurn3(kIkmIcy, kAllCorn);                  // a single Creature in play: it is the target (no question)
    ikmBuild(one, 1, 2, ikmBuilding(205, "Crystal Palace", LandscapeType::IcyLands, 1));
    ikmPut(one, 0, 0, creature(9301, "Mine", kIkmBlue, 0, 1, 20));
    ScriptAccess b(one);
    b.freezeLandscape(0, 2);                                 // the Palace of B reacts to the Landscape of A in its Lane
    CHECK(!one.pendingChoice() && ikmLane(one, 0, 0).damage == 2);
    Game none = ikmTurn3(kIkmIcy, kAllCorn);                 // no Creature at all: nothing to target
    ikmBuild(none, 0, 0, ikmBuilding(205, "Crystal Palace", LandscapeType::IcyLands, 1));
    ScriptAccess c2(none);
    c2.freezeLandscape(0, 0);
    CHECK(!none.pendingChoice());
}

void testIkmFuneralHome() {
    Game g = ikmTurn3(kIkmSwamp, kAllCorn);
    ikmBuild(g, 0, 0, ikmBuilding(206, "Funeral Home", LandscapeType::UselessSwamp, 1));
    ikmPut(g, 0, 0, creature(9301, "Here", kIkmBlue, 0, 2, 20));
    ikmPut(g, 0, 1, creature(9302, "Elsewhere", kIkmBlue, 0, 2, 20));
    g.mutablePlayerForTests(0).hand = ikmFiller(2);
    g.mutablePlayerForTests(1).hand = ikmFiller(3, 9420);
    ScriptAccess a(g);
    a.discardFromHand(0, 0);                                 // you discard: nothing
    CHECK(g.effectiveAttack(0, 0) == 2);
    a.discardFromHand(1, 0);                                 // an opponent discards: +1 ATK for your Creature in this Lane
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveAttack(0, 1) == 2);
    a.discardFromHand(1, 0);
    CHECK(g.effectiveAttack(0, 0) == 4);                     // each discard
    CHECK(g.endTurn().ok);                                   // until end of turn
    CHECK(g.effectiveAttack(0, 0) == 2);
    Game h = ikmTurn3(kIkmSwamp, kAllCorn);                  // no Creature in the Lane: nothing, no problem
    ikmBuild(h, 0, 0, ikmBuilding(206, "Funeral Home", LandscapeType::UselessSwamp, 1));
    h.mutablePlayerForTests(1).hand = ikmFiller(1);
    ScriptAccess b(h);
    b.discardFromHand(1, 0);
    CHECK(!h.player(0).lanes[0].creature);
}

void testIkmIceolationCell() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(g, 0, 0, ikmBuilding(207, "Ice-olation Cell", LandscapeType::IcyLands, 1));
    ikmPut(g, 0, 0, ikmCreature(185, "Reign Deer", LandscapeType::IcyLands, 2, 4, 4));
    ikmPut(g, 0, 1, ikmCreature(185, "Reign Deer", LandscapeType::IcyLands, 2, 4, 4));
    ikmPut(g, 1, 0, creature(9301, "Theirs", kIkmCorn, 0, 2, 20));
    ikmLane(g, 0, 1).frozen = true;                          // frozen, but in another Lane
    CHECK(g.canActivate(0, false).ok && g.canActivate(1, false).ok && g.readyCreatureCount(0) == 2);
    ikmLane(g, 0, 0).frozen = true;                          // a frozen Landscape in the Cell's Lane
    CHECK(!g.canActivate(0, false).ok && g.canActivate(1, false).ok);                   // cannot use abilities
    CHECK(g.canActivate(0, false).message.find("Cela") != std::string::npos);
    CHECK(g.readyCreatureCount(0) == 1);                     // and is not required to attack
    CHECK(g.startFight().ok);
    CHECK(!g.fightWith(0).ok);                               // cannot attack
    CHECK(g.player(1).lanes[0].damage == 0 && !g.player(0).lanes[0].exhausted);
    CHECK(!g.previewFight(0).valid && g.previewFight(1).valid);
    CHECK(g.fightWith(1).ok);                                // the other Creature fights; then the turn ends by itself
    CHECK(g.activePlayer() == 1);
    // the opposing Creature in this Lane: the Cell affects "Creatures in this Lane", both positions
    ikmLane(g, 1, 0).frozen = true;
    CHECK(g.endTurn().ok);                                   // B: its Creature on its frozen Landscape cannot attack, the turn still ends
    CHECK(g.activePlayer() == 0 && g.player(0).lanes[0].damage == 0);
    Game h = ikmTurn3(kIkmIcy, kAllCorn);                    // not frozen under the Cell: everything works
    ikmBuild(h, 0, 0, ikmBuilding(207, "Ice-olation Cell", LandscapeType::IcyLands, 1));
    ikmPut(h, 0, 0, creature(9302, "Mine", kIkmBlue, 0, 2, 9));
    ikmPut(h, 1, 0, creature(9301, "Theirs", kIkmCorn, 0, 2, 20));
    ikmLane(h, 1, 0).frozen = true;                          // only the opposing Landscape is frozen: the opposing Creature is the blocked one
    CHECK(h.startFight().ok && h.fightWith(0).ok && h.player(1).lanes[0].damage == 2);   // mine attacks (its Landscape is not frozen)
    CHECK(h.activePlayer() == 1 && h.readyCreatureCount(1) == 0);
    // Pay-an-action abilities are blocked too
    Game k = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(k, 0, 0, ikmBuilding(207, "Ice-olation Cell", LandscapeType::IcyLands, 1));
    ikmPut(k, 0, 0, ikmCreature(176, "Frost Dragon", LandscapeType::IcyLands, 2, 2, 10));
    CHECK(k.canActivate(0, false).ok);
    ikmLane(k, 0, 0).frozen = true;
    CHECK(!k.canActivate(0, false).ok);
    // a Cell of the opponent blocks your Creature in that Lane as well
    Game o = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(o, 1, 2, ikmBuilding(207, "Ice-olation Cell", LandscapeType::IcyLands, 1));
    ikmPut(o, 0, 2, creature(9302, "Mine", kIkmBlue, 0, 2, 9));
    ikmPut(o, 0, 0, creature(9303, "Free", kIkmBlue, 0, 2, 9));
    ikmLane(o, 0, 2).frozen = true;
    CHECK(o.startFight().ok);
    const ActionResult blocked = o.fightWith(2);
    CHECK(!blocked.ok && blocked.message.find("Cela") != std::string::npos);
    CHECK(o.fightWith(0).ok && o.activePlayer() == 1);       // the other Creature fights and the turn ends
    // the bot does not get stuck
    Game b = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(b, 0, 0, ikmBuilding(207, "Ice-olation Cell", LandscapeType::IcyLands, 1));
    ikmPut(b, 0, 0, creature(9302, "Mine", kIkmBlue, 0, 2, 9));
    ikmLane(b, 0, 0).frozen = true;
    int guard = 0;
    while (b.activePlayer() == 0 && guard++ < 20) {
        if (!botTryPlay(b, 0)) {
            if (b.phase() == Phase::Main) CHECK(b.startFight().ok);
            else CHECK(b.endTurn().ok);
        }
    }
    CHECK(b.activePlayer() == 1);
}

void testIkmSnowBusiness() {
    Game g = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(g, 0, 2, ikmBuilding(208, "Snow Business", LandscapeType::IcyLands, 2));
    CHECK(g.activate(2, true).ok);                           // Pay 1 action; no Creature is needed
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 2);   // a Landscape in this Lane
    CHECK(g.actionsLeft() == 1);
    CHECK(g.pick(1).ok && g.player(1).lanes[2].frozen && !g.player(0).lanes[2].frozen && !g.player(1).lanes[1].frozen);
    CHECK(g.activate(2, true).ok && !g.pendingChoice() && g.player(0).lanes[2].frozen);   // the only one left unfrozen: your own
    CHECK(g.actionsLeft() == 0 && !g.canActivate(2, true).ok);
    Game h = ikmTurn3(kIkmIcy, kAllCorn);
    ikmBuild(h, 0, 2, ikmBuilding(208, "Snow Business", LandscapeType::IcyLands, 2));
    ikmLane(h, 0, 2).frozen = true;
    ikmLane(h, 1, 2).frozen = true;
    CHECK(!h.canActivate(2, true).ok);                       // both Landscapes of the Lane are frozen
    Game b = ikmTurn3(kIkmIcy, kAllCorn);                    // the bot freezes the opposing one
    ikmBuild(b, 0, 2, ikmBuilding(208, "Snow Business", LandscapeType::IcyLands, 2));
    CHECK(botTryPlay(b, 0) && botResolveChoice(b, 0) && b.player(1).lanes[2].frozen && !b.player(0).lanes[2].frozen);
}

void testIkmBigHenHouse() {
    Game g = mixedGame(kIkmNice, kAllCorn);
    ikmBuild(g, 0, 0, ikmBuilding(209, "The Big Hen House", LandscapeType::NiceLands, 1));
    ikmPut(g, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 9));
    ikmPut(g, 0, 1, creature(9302, "Elsewhere", kIkmBlue, 0, 1, 9));
    g.mutablePlayerForTests(0).hp = 20;
    CHECK(g.endTurn().ok);                                   // B's turn: not the start of A's turn
    CHECK(!g.pendingChoice() && ikmLane(g, 0, 0).damage == 0 && g.player(0).hp == 20);
    CHECK(g.endTurn().ok);                                   // A's turn 3 starts
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->kind == PendingChoice::Kind::Pick && c->player == 0 && !c->optional && c->options.size() == 2);   // 1 or 2 damage
    CHECK(g.pick(1).ok);
    CHECK(ikmLane(g, 0, 0).damage == 2 && ikmLane(g, 0, 1).damage == 0 && g.player(0).hp == 21);   // then you heal 1 HP
    Game h = mixedGame(kIkmNice, kAllCorn);
    ikmBuild(h, 0, 0, ikmBuilding(209, "The Big Hen House", LandscapeType::NiceLands, 1));
    ikmPut(h, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 9));
    h.mutablePlayerForTests(0).hp = 25;
    CHECK(h.endTurn().ok && h.endTurn().ok && h.pick(0).ok);
    CHECK(ikmLane(h, 0, 0).damage == 1 && h.player(0).hp == 25);      // Max 25
    Game k = mixedGame(kIkmNice, kAllCorn);                  // no Creature in the Lane: the damage does not happen, you still heal
    ikmBuild(k, 0, 0, ikmBuilding(209, "The Big Hen House", LandscapeType::NiceLands, 1));
    k.mutablePlayerForTests(0).hp = 24;
    CHECK(k.endTurn().ok && k.endTurn().ok && !k.pendingChoice() && k.player(0).hp == 25);
    Game b = mixedGame(kIkmNice, kAllCorn);                  // the bot takes the smaller damage
    ikmBuild(b, 0, 0, ikmBuilding(209, "The Big Hen House", LandscapeType::NiceLands, 1));
    ikmPut(b, 0, 0, creature(9301, "Here", kIkmBlue, 0, 1, 9));
    CHECK(b.endTurn().ok && b.endTurn().ok && botResolveChoice(b, 0) && ikmLane(b, 0, 0).damage == 1);
}

void testIkmRegistry() {
    for (const int id : {162, 163, 165, 166, 167, 168, 169, 170, 172, 173, 174, 175, 176, 177, 181, 182, 183, 185, 186, 187, 188, 191, 192, 193, 194, 195, 196,
                         197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209}) {
        CHECK(CardScripts::instance().has(id) && isScriptedCard(id));
    }
}

void testScriptsIceKingMarceline() {
    testIkmRegistry();
    testIkmHeroes();
    testIkmBanShe();
    testIkmBoarderCollie();
    testIkmBogBanSheAngel();
    testIkmBogBumAndBomb();
    testIkmCottonpult();
    testIkmDrStuffenstein();
    testIkmEmperorPenguin();
    testIkmFlySwatter();
    testIkmFrostDragon();
    testIkmFrozenFish();
    testIkmIcemeister();
    testIkmManWitch();
    testIkmMusicMallard();
    testIkmReignDeer();
    testIkmSlayRider();
    testIkmSnowAngel();
    testIkmSnowBunny();
    testIkmSprucyLucy();
    testIkmUnicyclops();
    testIkmBlackHolePendant();
    testIkmBloodBath();
    testIkmBloodTransfusion();
    testIkmBumsAway();
    testIkmFreezeSpells();
    testIkmFrostySpells();
    testIkmPentaid();
    testIkmAutoPlucker();
    testIkmCardboardMansion();
    testIkmCrystalPalace();
    testIkmFuneralHome();
    testIkmIceolationCell();
    testIkmSnowBusiness();
    testIkmBigHenHouse();
}
