// Tests of the card scripts of the group Doubles: the Teamwork mechanic, the ten Teamwork cards, the two Heroes and the ordinary cards of the Jake and Charlie
// decks. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), hero()...). Games here are 2x2: seats 0+2 against 1+3, seat 0 first.

constexpr std::array<LandscapeType, 4> kDblCorn{LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::Cornfield};
constexpr std::array<LandscapeType, 4> kDblNice{LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands};

Card dCard(int id, const std::string& name, CardType type, LandscapeType ls, int cost, int atk = 0, int def = 0) { return scripted(id, name, type, ls, cost, atk, def); }
Card dTeam(int id, const std::string& name, LandscapeType ls, int cost) { return scripted(id, name, CardType::Teamwork, ls, cost); }

// A 2x2 match with empty hands; `lands` are the Landscapes of every player.
Game dGame(std::array<LandscapeType, 4> lands = kDblCorn) {
    GameOptions o;
    o.shuffleDecks = false;
    o.firstPlayer = 0;
    o.format = MatchFormat::Doubles;
    std::vector<PlayerSetup> setups;
    for (int i = 0; i < 4; ++i) {
        PlayerSetup s{"P" + std::to_string(i), fillerDeck(LandscapeType::BluePlains), lands, std::nullopt};
        setups.push_back(s);
    }
    Game g(setups, o);
    g.start();
    for (int i = 0; i < 4; ++i) g.mutablePlayerForTests(i).hand.clear();
    return g;
}

Lane& dLane(Game& g, int side, int lane) { return g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)]; }
void dPut(Game& g, int side, int lane, Card c) {
    c.owner = side;
    dLane(g, side, lane).creature = c;
}
void dPutBuilding(Game& g, int side, int lane, Card c) {
    c.owner = side;
    dLane(g, side, lane).building = c;
}
void dTeamOf(Game& g, int side, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).teamwork = c;
}
void dHand(Game& g, int side, std::vector<Card> cards) {
    for (Card& c : cards) c.owner = side;
    g.mutablePlayerForTests(side).hand = std::move(cards);
}
bool dPick(Game& g, int i) { return applyCommand(g, Command::pick(i)).ok; }
bool dDecline(Game& g) { return applyCommand(g, Command::decline()).ok; }
bool dPending(const Game& g, int player, std::size_t options = 0) {
    const PendingChoice* c = g.pendingChoice();
    return c && c->kind == PendingChoice::Kind::Pick && c->player == player && (options == 0 || c->options.size() == options);
}
// Ends turns until `seat` is the active player in a turn where Fighting is allowed (the first three turns of the match cannot Fight).
void dAdvance(Game& g, int seat) {
    int guard = 0;
    while ((g.activePlayer() != seat || g.turnNumber() < 4) && guard++ < 40) {
        if (!g.endTurn().ok) break;
        while (g.pendingChoice() && guard++ < 80) {
            if (g.pendingChoice()->optional) dDecline(g); else dPick(g, 0);
        }
    }
    for (int i = 0; i < 4; ++i) g.mutablePlayerForTests(i).hand.clear();
}
Target dTarget(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}
Target dLandscape(int side, int lane) {
    Target t = dTarget(side, lane);
    t.isLandscape = true;
    return t;
}
Target dPlayer(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}

void testDoublesTeamworkRules() {
    // playing a Teamwork card: from the hand, paying its cost, needing its Landscapes, no Lane (rulebook p.6)
    Game g = dGame(kDblNice);
    dHand(g, 0, {dTeam(409, "Solidarity", LandscapeType::NiceLands, 2), dTeam(411, "Cooperation", LandscapeType::Cornfield, 1)});
    CHECK(g.canPlay(0, 0).ok && !g.canPlay(1, 0).ok);                    // NiceLands decks cannot pay for a Cornfield card
    CHECK(g.teammates(0, 2) && g.teammates(1, 3) && g.opponents(0, 1));
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).teamwork && g.player(0).teamwork->id == 409 && g.actionsLeft() == 0 && g.player(0).hand.size() == 1);
    CHECK(!g.player(2).teamwork);                                         // each player has their own zone
    for (const Lane& l : g.player(0).lanes) CHECK(!l.creature && !l.building);   // it occupies no Lane
    // another one replaces it, and the old one goes to its owner's discard pile
    Game h = dGame(kDblNice);
    dHand(h, 0, {dTeam(409, "Solidarity", LandscapeType::NiceLands, 1), dTeam(412, "Contribution", LandscapeType::NiceLands, 1)});
    CHECK(h.playCard(0, 0).ok && h.playCard(0, 0).ok);
    CHECK(h.player(0).teamwork && h.player(0).teamwork->id == 412 && h.player(0).discard.size() == 1 && h.player(0).discard.back().id == 409);
    CHECK(!h.playCard(0, 0).ok);                                          // nothing left in hand
    // only during your own turn, and the state hash sees the card
    Game w = dGame(kDblNice);
    dHand(w, 1, {dTeam(409, "Solidarity", LandscapeType::NiceLands, 1)});
    CHECK(!w.canPlay(0, 0).ok);                                           // seat 1's hand while seat 0 is active: not playable by anyone
    const auto before = stateHash(g);
    g.mutablePlayerForTests(0).teamwork.reset();
    CHECK(stateHash(g) != before);
    // shared HP in 2x2: 40 per team, damage to either teammate counts for both (rulebook p.1)
    Game s = dGame();
    CHECK(s.player(0).hp == 40 && s.player(2).hp == 40 && s.maxHp() == 40);
    ScriptAccess acc(s);
    acc.damagePlayer(2, 7, 1);
    CHECK(s.player(0).hp == 33 && s.player(2).hp == 33 && s.player(1).hp == 40);
    // a deck with Teamwork cards is legal (3 of them in each Doubles deck)
    CHECK(!Game::validateDeck(fillerDeck(LandscapeType::BluePlains)));
    std::vector<Card> deck = fillerDeck(LandscapeType::BluePlains);
    deck[0] = dTeam(409, "Solidarity", LandscapeType::NiceLands, 2);
    CHECK(!Game::validateDeck(deck));
}

void testDoublesFiveTeamworkCards() {
    // 405 Camaraderie: "Each time an opposing Creature deals damage to your team, deal 1 damage to the opposing team."
    Game g = dGame();
    dAdvance(g, 1);
    dTeamOf(g, 0, dTeam(405, "Camaraderie", LandscapeType::IcyLands, 2));
    dPut(g, 1, 0, dCard(1, "Hitter", CardType::Creature, LandscapeType::Cornfield, 1, 3, 9));   // seat 1 lane 0 faces seat 0 lane 3
    CHECK(g.endTurn().ok);
    CHECK(g.player(0).hp == 37 && g.player(2).hp == 37);                  // 3 damage to the team
    CHECK(g.player(1).hp == 39 && g.player(3).hp == 39);                  // 1 back to the opposing team
    Game spellDamage = dGame();
    dTeamOf(spellDamage, 0, dTeam(405, "Camaraderie", LandscapeType::IcyLands, 2));
    ScriptAccess a(spellDamage);
    a.damagePlayer(0, 2, 1);                                              // damage that is not a Creature's: no reply
    CHECK(spellDamage.player(0).hp == 38 && spellDamage.player(1).hp == 40);
    // the teammate's Camaraderie works for the whole team too
    Game t = dGame();
    dAdvance(t, 1);
    dTeamOf(t, 2, dTeam(405, "Camaraderie", LandscapeType::IcyLands, 2));
    dPut(t, 1, 0, dCard(1, "Hitter", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    CHECK(t.endTurn().ok && t.player(0).hp == 38 && t.player(1).hp == 39);

    // 406 Coordination: the team may play Creatures onto EMPTY frozen Landscapes while a teammate's Creature stands on a frozen one (rulebook p.8 otherwise)
    Game c = dGame();
    dTeamOf(c, 0, dTeam(406, "Coordination", LandscapeType::IcyLands, 1));
    dHand(c, 0, {dCard(2, "Newcomer", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    dLane(c, 0, 1).frozen = true;
    CHECK(!c.canPlay(0, 1).ok);                                           // nobody on the team has a Creature on a frozen Landscape
    dPut(c, 2, 0, dCard(3, "Chilly", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    dLane(c, 2, 0).frozen = true;                                         // the teammate has one
    CHECK(c.canPlay(0, 1).ok);
    dPut(c, 0, 1, dCard(4, "Stuck", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    CHECK(!c.canPlay(0, 1).ok);                                           // a Creature on a frozen Landscape still cannot be replaced
    dLane(c, 0, 1).creature.reset();
    dLane(c, 2, 0).creature.reset();
    CHECK(!c.canPlay(0, 1).ok);
    Game d = dGame();                                                     // an opposing Creature on a frozen Landscape does not count
    dTeamOf(d, 0, dTeam(406, "Coordination", LandscapeType::IcyLands, 1));
    dHand(d, 0, {dCard(2, "Newcomer", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    dLane(d, 0, 1).frozen = true;
    dPut(d, 1, 0, dCard(3, "Chilly", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    dLane(d, 1, 0).frozen = true;
    CHECK(!d.canPlay(0, 1).ok);

    // 407 Assistance: at the start of your or your teammate's Fight Phase, if a Creature with cost 2 or more was played, the other teammate may draw
    Game as = dGame();
    dAdvance(as, 0);
    dTeamOf(as, 2, dTeam(407, "Assistance", LandscapeType::SandyLands, 1));      // the TEAMMATE controls it, the active player uses it
    dHand(as, 0, {dCard(5, "Big", CardType::Creature, LandscapeType::Cornfield, 2, 1, 3)});
    CHECK(as.playCard(0, 0).ok);
    const std::size_t handBefore = as.player(2).hand.size();
    CHECK(as.startFight().ok && dPending(as, 2, 1));                      // seat 2, the other teammate, is asked
    CHECK(dPick(as, 0) && as.player(2).hand.size() == handBefore + 1);
    Game small = dGame();
    dAdvance(small, 0);
    dTeamOf(small, 0, dTeam(407, "Assistance", LandscapeType::SandyLands, 1));
    dHand(small, 0, {dCard(5, "Small", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    CHECK(small.playCard(0, 0).ok && small.startFight().ok && !small.pendingChoice());   // cost 1: nothing
    Game reverse = dGame();                                               // the teammate's Fight Phase: seat 0 is the one asked
    dAdvance(reverse, 2);
    dTeamOf(reverse, 0, dTeam(407, "Assistance", LandscapeType::SandyLands, 1));
    dHand(reverse, 2, {dCard(5, "Big", CardType::Creature, LandscapeType::Cornfield, 2, 1, 3)});
    CHECK(reverse.playCard(0, 0).ok && reverse.startFight().ok && dPending(reverse, 0, 1));
    CHECK(dDecline(reverse) && !reverse.pendingChoice());                 // "may"

    // 408 Fellowship: during the Fight Phase, the first time damage is dealt to an opponent, the other teammate may deal 1 damage to a Creature of theirs
    Game f = dGame();
    dAdvance(f, 0);
    dTeamOf(f, 0, dTeam(408, "Fellowship", LandscapeType::NiceLands, 1));
    dPut(f, 2, 0, dCard(6, "Plush", CardType::Creature, LandscapeType::NiceLands, 1, 1, 9));
    dPut(f, 0, 3, dCard(1, "Hitter", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(f, 0, 2, dCard(1, "Hitter2", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(f.startFight().ok && !f.pendingChoice());
    CHECK(f.fightWith(3).ok && dPending(f, 2, 1));                        // lane 3 of seat 0 faces seat 3: empty, so the opponent takes 2
    CHECK(dPick(f, 0) && f.player(2).lanes[0].damage == 1);
    CHECK(f.fightWith(2).ok && !f.pendingChoice());                       // only the FIRST time
    Game noMate = dGame();                                                // nothing happens in the opening turns' replacement: no damage to an opponent, no trigger
    dAdvance(noMate, 0);
    dTeamOf(noMate, 0, dTeam(408, "Fellowship", LandscapeType::NiceLands, 1));
    CHECK(noMate.startFight().ok && !noMate.pendingChoice());

    // 409 Solidarity: the first Creature that attacks another Creature during your team's turns has +1 ATK that turn
    Game so = dGame();
    dAdvance(so, 0);
    dTeamOf(so, 2, dTeam(409, "Solidarity", LandscapeType::NiceLands, 2));
    dPut(so, 0, 0, dCard(1, "First", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(so, 0, 1, dCard(1, "Second", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(so, 3, 3, dCard(2, "Wall A", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));   // seat 0 lane 0 faces seat 3 lane 3
    dPut(so, 3, 2, dCard(2, "Wall B", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));
    CHECK(so.startFight().ok && so.fightWith(0).ok && dLane(so, 3, 3).damage == 3);   // 2 + 1
    CHECK(so.fightWith(1).ok && dLane(so, 3, 2).damage == 2);                          // the second one: no bonus
    Game empty = dGame();                                                 // attacking an empty Lane is not attacking a Creature: the bonus stays for later
    dAdvance(empty, 0);
    dTeamOf(empty, 0, dTeam(409, "Solidarity", LandscapeType::NiceLands, 2));
    dPut(empty, 0, 0, dCard(1, "First", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(empty, 0, 1, dCard(1, "Second", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(empty, 3, 2, dCard(2, "Wall", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));
    CHECK(empty.startFight().ok && empty.fightWith(0).ok && empty.player(3).hp == 38 && empty.fightWith(1).ok && dLane(empty, 3, 2).damage == 3);
}

void testDoublesOutOfTurnTeamwork() {
    // 410 Synchronization: if you played no Spells, your teammate may play a Spell with cost 1 or less out of turn, for free
    Game g = dGame(kDblNice);
    dAdvance(g, 0);
    dTeamOf(g, 0, dTeam(410, "Synchronization", LandscapeType::UselessSwamp, 1));
    dHand(g, 2, {spellText(2001, "Bolt", 1, "Deal 2 damage to target Creature."), spellText(2002, "Pricey", 2, "Draw 3 cards."), spellText(2003, "Zero", 0, "Draw 1 card.")});
    for (Card& c : g.mutablePlayerForTests(2).hand) c.landscape = LandscapeType::NiceLands;
    dPut(g, 1, 0, dCard(3, "Target", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(g.startFight().ok && dPending(g, 2, 2));                        // Bolt and Zero only: cost 2 is too high
    CHECK(dPick(g, 0));                                                   // its only legal target is chosen for the player
    CHECK(!g.pendingChoice() && dLane(g, 1, 0).damage == 2 && g.player(2).hand.size() == 2 && g.actionsLeft() == 2);
    Game spellPlayed = dGame(kDblNice);
    dAdvance(spellPlayed, 0);
    dTeamOf(spellPlayed, 0, dTeam(410, "Synchronization", LandscapeType::UselessSwamp, 1));
    dHand(spellPlayed, 0, {spellText(2004, "Mine", 0, "Draw 1 card.")});
    dHand(spellPlayed, 2, {spellText(2001, "Bolt", 1, "Deal 2 damage to target Creature.")});
    spellPlayed.mutablePlayerForTests(2).hand[0].landscape = LandscapeType::NiceLands;
    CHECK(spellPlayed.playCard(0, 0).ok && spellPlayed.startFight().ok && !spellPlayed.pendingChoice());   // you played a Spell: no trigger

    // 411 Cooperation: if you played no Creatures, your teammate may play a Creature with cost 1 or less out of turn, for free
    Game c = dGame();
    dAdvance(c, 0);
    dTeamOf(c, 0, dTeam(411, "Cooperation", LandscapeType::Cornfield, 1));
    dHand(c, 2, {dCard(10, "Cheap", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3), dCard(11, "Dear", CardType::Creature, LandscapeType::Cornfield, 2, 1, 3)});
    CHECK(c.startFight().ok && dPending(c, 2, 1));                        // only the cost-1 Creature
    CHECK(dPick(c, 0) && dPending(c, 2));                                 // which of the 4 Lanes
    CHECK(dPick(c, 1));
    CHECK(c.player(2).lanes[1].creature && c.player(2).lanes[1].creature->id == 10 && c.player(2).hand.size() == 1);
    CHECK(c.actionsLeft() == 2);                                          // free: nobody paid actions
    Game played = dGame();
    dAdvance(played, 0);
    dTeamOf(played, 0, dTeam(411, "Cooperation", LandscapeType::Cornfield, 1));
    dHand(played, 0, {dCard(12, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    dHand(played, 2, {dCard(10, "Cheap", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    CHECK(played.playCard(0, 0).ok && played.startFight().ok && !played.pendingChoice());
    Game lands = dGame(kDblNice);                                         // "Free" still needs the Landscapes (rulebook p.9)
    dAdvance(lands, 0);
    dTeamOf(lands, 0, dTeam(411, "Cooperation", LandscapeType::Cornfield, 1));
    dHand(lands, 2, {dCard(10, "Cheap", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    CHECK(lands.startFight().ok && !lands.pendingChoice());

    // 412 Contribution: if you or your teammate drew 3 or more cards this turn, the other teammate may draw a card
    Game d = dGame();
    dAdvance(d, 0);
    dTeamOf(d, 2, dTeam(412, "Contribution", LandscapeType::BluePlains, 1));
    CHECK(d.player(0).drawnThisTurn == 1 && d.drawWithActions(2).ok && d.player(0).drawnThisTurn == 3);   // the turn's draw + 2
    const std::size_t before = d.player(2).hand.size();
    CHECK(d.startFight().ok && dPending(d, 2, 1) && dPick(d, 0) && d.player(2).hand.size() == before + 1);
    Game few = dGame();
    dAdvance(few, 0);
    dTeamOf(few, 2, dTeam(412, "Contribution", LandscapeType::BluePlains, 1));
    CHECK(few.startFight().ok && !few.pendingChoice());                   // only 1 card drawn

    // 413 Collaboration: the first time you or your teammate play a Rainbow Spell during their turn, the other may play a Rainbow Spell with the same cost for free
    Game co = dGame();
    dAdvance(co, 0);
    dTeamOf(co, 0, dTeam(413, "Collaboration", LandscapeType::Rainbow, 1));
    dHand(co, 0, {spellText(2010, "Rainbow One", 1, "Draw 1 card.")});
    dHand(co, 2, {spellText(2011, "Rainbow One B", 1, "Draw 1 card."), spellText(2012, "Rainbow Two", 2, "Draw 1 card."), spellText(2013, "Blue One", 1, "Draw 1 card.")});
    for (Card& c2 : co.mutablePlayerForTests(0).hand) c2.landscape = LandscapeType::Rainbow;
    co.mutablePlayerForTests(2).hand[0].landscape = LandscapeType::Rainbow;
    co.mutablePlayerForTests(2).hand[1].landscape = LandscapeType::Rainbow;
    co.mutablePlayerForTests(2).hand[2].landscape = LandscapeType::BluePlains;
    CHECK(co.playCard(0, 0).ok && dPending(co, 2, 1));                    // only the Rainbow Spell with cost 1
    CHECK(dPick(co, 0) && !co.pendingChoice() && co.player(2).hand.size() == 3 && co.actionsLeft() == 1);   // played Rainbow One B (-1), its own draw (+1)
    Game none = dGame();                                                  // not a Rainbow Spell: nothing
    dAdvance(none, 0);
    dTeamOf(none, 0, dTeam(413, "Collaboration", LandscapeType::Rainbow, 1));
    dHand(none, 0, {spellText(2010, "Blue Spell", 1, "Draw 1 card.")});
    none.mutablePlayerForTests(0).hand[0].landscape = LandscapeType::Cornfield;
    dHand(none, 2, {spellText(2011, "Rainbow One B", 1, "Draw 1 card.")});
    none.mutablePlayerForTests(2).hand[0].landscape = LandscapeType::Rainbow;
    CHECK(none.playCard(0, 0).ok && !none.pendingChoice());

    // 414 Communication: the first time a Rainbow Spell with cost 0 is played during their turn, the other teammate may copy it and choose new targets
    Game cm = dGame();
    dAdvance(cm, 0);
    dTeamOf(cm, 2, dTeam(414, "Communication", LandscapeType::Rainbow, 1));
    dHand(cm, 0, {spellText(2020, "Zap", 0, "Deal 1 damage to target Creature.")});
    cm.mutablePlayerForTests(0).hand[0].landscape = LandscapeType::Rainbow;
    dPut(cm, 1, 0, dCard(20, "Foe A", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(cm, 3, 0, dCard(21, "Foe B", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(cm.playCard(0, 0, dTarget(1, 0)).ok);
    CHECK(dLane(cm, 1, 0).damage == 1 && dPending(cm, 2, 1));
    CHECK(dPick(cm, 0) && dPending(cm, 2));                               // target choice for the copy: the original target and the others
    CHECK(dPick(cm, 1 + 0));
    CHECK(dLane(cm, 1, 0).damage + dLane(cm, 3, 0).damage + dLane(cm, 0, 0).damage + dLane(cm, 2, 0).damage >= 2);   // the copy resolved on some Creature
    CHECK(cm.player(0).discard.size() == 1 && cm.player(2).discard.empty());                                          // only one card exists: the copy is not a card
    Game cost1 = dGame();
    dAdvance(cost1, 0);
    dTeamOf(cost1, 2, dTeam(414, "Communication", LandscapeType::Rainbow, 1));
    dHand(cost1, 0, {spellText(2021, "Zap1", 1, "Deal 1 damage to target Creature.")});
    cost1.mutablePlayerForTests(0).hand[0].landscape = LandscapeType::Rainbow;
    dPut(cost1, 1, 0, dCard(20, "Foe A", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(cost1.playCard(0, 0, dTarget(1, 0)).ok && !cost1.pendingChoice());   // cost 1: no copy
}

constexpr std::array<LandscapeType, 4> kDblBlue{LandscapeType::BluePlains, LandscapeType::BluePlains, LandscapeType::BluePlains, LandscapeType::BluePlains};

void testDoublesHeroes() {
    // 315 Doubles Jake: "Once during your turn, when a Creature you control damages an opponent, you may deal 1 damage to target Creature in one of your Lanes."
    Game g = dGame();
    dAdvance(g, 0);
    Card jake = hero(315, "Doubles Jake");
    jake.owner = 0;
    g.mutablePlayerForTests(0).hero = jake;
    dPut(g, 0, 3, dCard(1, "Hitter", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));   // lane 3 faces seat 1 lane 0 (empty)
    dPut(g, 0, 2, dCard(1, "Hitter2", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(!g.canUseHero().ok && !g.canUseHero().message.empty());         // a passive Hero: the bar explains it
    CHECK(g.startFight().ok && !g.pendingChoice());
    CHECK(g.fightWith(3).ok && dPending(g, 0, 2));                        // one of the two Creatures of seat 0
    CHECK(dPick(g, 1) && dLane(g, 0, 3).damage + dLane(g, 0, 2).damage == 1 && g.player(0).heroUsedThisTurn);
    CHECK(g.fightWith(2).ok && !g.pendingChoice());                       // once during your turn
    Game declined = dGame();
    dAdvance(declined, 0);
    declined.mutablePlayerForTests(0).hero = jake;
    dPut(declined, 0, 3, dCard(1, "Hitter", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    CHECK(declined.startFight().ok && declined.fightWith(3).ok && dPending(declined, 0) && dDecline(declined) && !declined.player(0).heroUsedThisTurn);
    Game teammate = dGame();                                              // a teammate's Creature does not count: "a Creature you control"
    dAdvance(teammate, 2);
    teammate.mutablePlayerForTests(0).hero = jake;
    dPut(teammate, 2, 3, dCard(1, "Hitter", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    CHECK(teammate.startFight().ok && teammate.fightWith(3).ok && !teammate.pendingChoice());

    // 316 Charlie: "Once during your turn, you may move a Creature you control to an adjacent empty Landscape."
    Game c = dGame();
    Card charlie = hero(316, "Charlie");
    charlie.owner = 0;
    c.mutablePlayerForTests(0).hero = charlie;
    CHECK(!c.canUseHero().ok);                                            // no Creature
    dPut(c, 0, 1, dCard(1, "Mover", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(c.canUseHero().ok && c.useHero({}).ok && dPending(c, 0, 2));    // lanes 0 and 2
    CHECK(dPick(c, 1) && !c.player(0).lanes[1].creature && c.player(0).lanes[2].creature && c.player(0).heroUsedThisTurn && !c.canUseHero().ok);
    Game full = dGame();
    full.mutablePlayerForTests(0).hero = charlie;
    for (int l = 0; l < 4; ++l) dPut(full, 0, l, dCard(1, "Full", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(!full.canUseHero().ok);                                         // nothing adjacent is empty
    Game no = dGame();                                                    // declining does not use the Hero (a few times per turn)
    no.mutablePlayerForTests(0).hero = charlie;
    dPut(no, 0, 1, dCard(1, "Mover", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(no.useHero({}).ok && dDecline(no) && !no.player(0).heroUsedThisTurn && no.canUseHero().ok);
    CHECK(no.useHero({}).ok && dDecline(no) && no.useHero({}).ok && dDecline(no) && !no.canUseHero().ok);
}

void testDoublesMancers() {
    Game g = dGame(kDblBlue);
    // 336 The Barrel: +1 ATK and +1 DEF for each other The Barrel in play (anyone's)
    dPut(g, 0, 0, dCard(336, "The Barrel", CardType::Creature, LandscapeType::Rainbow, 0, 1, 5));
    CHECK(g.effectiveAttack(0, 0) == 1 && g.effectiveDefense(0, 0) == 5);
    dPut(g, 1, 0, dCard(336, "The Barrel", CardType::Creature, LandscapeType::Rainbow, 0, 1, 5));
    dPut(g, 2, 0, dCard(336, "The Barrel", CardType::Creature, LandscapeType::Rainbow, 0, 1, 5));
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveDefense(1, 0) == 7);
    // 337 Aeromancer: swap 2 Creatures of target player
    Game a = dGame(kDblBlue);
    dPut(a, 1, 0, dCard(1, "One", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(a, 1, 2, dCard(2, "Two", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(a, 0, {dCard(337, "Aeromancer", CardType::Creature, LandscapeType::BluePlains, 2, 3, 5)});
    CHECK(a.playCard(0, 0, dPlayer(1)).ok && dPending(a, 0, 1));
    CHECK(dPick(a, 0) && a.player(1).lanes[0].creature->id == 2 && a.player(1).lanes[2].creature->id == 1);   // positions swapped, control stays
    Game a2 = dGame(kDblBlue);
    dPut(a2, 1, 0, dCard(1, "One", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(a2, 0, {dCard(337, "Aeromancer", CardType::Creature, LandscapeType::BluePlains, 2, 3, 5)});
    CHECK(a2.playCard(0, 0, dPlayer(1)).ok && !a2.pendingChoice());      // fewer than 2 Creatures: nothing to swap
    // 338 Biomancer: heal 2 whenever one of your Creatures changes Lanes; 339 Chronomancer: gain 1 action when it changes Lanes
    Game b = dGame(kDblBlue);
    dPut(b, 0, 0, dCard(338, "Biomancer", CardType::Creature, LandscapeType::BluePlains, 1, 1, 8));
    dLane(b, 0, 0).damage = 3;
    dPut(b, 0, 1, dCard(1, "Walker", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(b, 1, 0, dCard(1, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    ScriptAccess ab(b);
    ab.moveCreature(0, 1, 2);
    CHECK(dLane(b, 0, 0).damage == 1);
    ab.moveCreature(1, 0, 1);                                             // an opponent's move does not heal it
    CHECK(dLane(b, 0, 0).damage == 1);
    Game ch = dGame(kDblBlue);
    dPut(ch, 0, 1, dCard(339, "Chronomancer", CardType::Creature, LandscapeType::BluePlains, 2, 3, 6));
    ScriptAccess ac(ch);
    ac.moveCreature(0, 1, 2);
    CHECK(ch.actionsLeft() == 3);
    dAdvance(ch, 1);
    dPut(ch, 0, 2, dCard(339, "Chronomancer", CardType::Creature, LandscapeType::BluePlains, 2, 3, 6));
    ScriptAccess ac2(ch);
    const int actions = ch.actionsLeft();
    ac2.moveCreature(0, 2, 3);                                            // not its controller's turn: no action to gain
    CHECK(ch.actionsLeft() == actions);
    // 340 Geomancer: at the start of your turn, you may move it to an empty Landscape you control
    Game ge = dGame(kDblBlue);
    dPut(ge, 0, 0, dCard(340, "Geomancer", CardType::Creature, LandscapeType::BluePlains, 1, 2, 6));
    for (int i = 0; i < 4; ++i) CHECK(ge.endTurn().ok);
    CHECK(ge.activePlayer() == 0 && dPending(ge, 0, 3));                  // the 3 empty Landscapes
    CHECK(dPick(ge, 1) && !ge.player(0).lanes[0].creature && ge.player(0).lanes[2].creature && ge.player(0).lanes[2].creature->id == 340);
    // 341 Hydromancer: reveal until a Teamwork card, play it for free, shuffle the others into the deck
    Game h = dGame(kDblBlue);
    auto& deck = h.mutablePlayerForTests(0).deck;
    const std::size_t deckSize = deck.size();
    Card tw = dTeam(405, "Camaraderie", LandscapeType::BluePlains, 2);
    tw.owner = 0;
    deck.insert(deck.end() - 2, tw);                                      // the 3rd card from the top
    dHand(h, 0, {dCard(341, "Hydromancer", CardType::Creature, LandscapeType::BluePlains, 2, 3, 6)});
    CHECK(h.playCard(0, 1).ok && dPending(h, 0, 1) && dPick(h, 0));
    CHECK(h.player(0).teamwork && h.player(0).teamwork->id == 405 && h.player(0).deck.size() == deckSize && h.actionsLeft() == 0);   // +1 (the card put in) -1 (played)
    Game h2 = dGame(kDblBlue);                                            // Landscapes are still required: it goes back into the deck
    h2.mutablePlayerForTests(0).deck.insert(h2.mutablePlayerForTests(0).deck.end() - 1, dTeam(405, "Camaraderie", LandscapeType::IcyLands, 2));
    dHand(h2, 0, {dCard(341, "Hydromancer", CardType::Creature, LandscapeType::BluePlains, 2, 3, 6)});
    const std::size_t deck2 = h2.player(0).deck.size();
    CHECK(h2.playCard(0, 1).ok && dPick(h2, 0) && !h2.player(0).teamwork && h2.player(0).deck.size() == deck2);
    // 342 Necromancer: whenever one of your Creatures leaves play, you may move it to that Creature's empty Landscape
    Game n = dGame(kDblBlue);
    dPut(n, 0, 0, dCard(342, "Necromancer", CardType::Creature, LandscapeType::BluePlains, 1, 1, 8));
    dPut(n, 0, 1, dCard(1, "Victim", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    ScriptAccess an(n);
    an.destroyCreature(0, 1);
    CHECK(dPending(n, 0, 1) && dPick(n, 0) && !n.player(0).lanes[0].creature && n.player(0).lanes[1].creature->id == 342);
    Game n2 = dGame(kDblBlue);                                            // replaced: the Landscape is not empty, no offer
    dPut(n2, 0, 0, dCard(342, "Necromancer", CardType::Creature, LandscapeType::BluePlains, 1, 1, 8));
    dPut(n2, 0, 1, dCard(1, "Victim", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(n2, 0, {dCard(2, "Newcomer", CardType::Creature, LandscapeType::BluePlains, 1, 1, 3)});
    CHECK(n2.playCard(0, 1).ok && !n2.pendingChoice());
    // 343 Pyromancer: placed onto an empty Landscape: 2 damage to a Creature in that Lane; Pay 1 action >>> move to an empty Landscape you control
    Game p = dGame(kDblBlue);
    dPut(p, 1, 0, dCard(1, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));   // faces seat 0 lane 3
    dHand(p, 0, {dCard(343, "Pyromancer", CardType::Creature, LandscapeType::BluePlains, 1, 0, 8)});
    CHECK(p.playCard(0, 3).ok && dPending(p, 0, 2) && dPick(p, 0) && dLane(p, 1, 0).damage == 2);
    dAdvance(p, 0);
    CHECK(p.canActivate(3, false).ok && p.activate(3, false, dLandscape(0, 0)).ok && p.player(0).lanes[0].creature && !p.player(0).lanes[3].creature);
    CHECK(p.actionsLeft() == 1);                                          // paid 1 action
    Game p2 = dGame(kDblBlue);                                            // replacing a Creature: not an empty Landscape
    dPut(p2, 0, 3, dCard(1, "Old", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(p2, 1, 0, dCard(1, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(p2, 0, {dCard(343, "Pyromancer", CardType::Creature, LandscapeType::BluePlains, 1, 0, 8)});
    CHECK(p2.playCard(0, 3).ok && !p2.pendingChoice());
    // 344 Robomancer: +1 ATK for each Creature that changed Lanes during your turn
    Game r = dGame(kDblBlue);
    dPut(r, 0, 0, dCard(344, "Robomancer", CardType::Creature, LandscapeType::BluePlains, 2, 2, 7));
    dPut(r, 0, 1, dCard(1, "Walker", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(r.effectiveAttack(0, 0) == 2);
    ScriptAccess ar(r);
    ar.moveCreature(0, 1, 2);
    CHECK(r.effectiveAttack(0, 0) == 3);
    ar.swapCreatures(0, 0, 3);                                            // the Robomancer moved too: two Creatures changed Lanes
    CHECK(r.effectiveAttack(0, 3) == 4);
    dAdvance(r, 1);
    CHECK(r.effectiveAttack(0, 3) == 2);                                  // not its controller's turn: no turn of its own in progress
}

void testDoublesZebraCorns() {
    // 345 Feedman: "When Feedman enters play the next Creature you play this turn costs 1 less to play."
    Game f = dGame();
    dHand(f, 0, {dCard(345, "Feedman", CardType::Creature, LandscapeType::Cornfield, 1, 1, 8), dCard(2, "Next", CardType::Creature, LandscapeType::Cornfield, 2, 1, 3),
                 dCard(3, "After", CardType::Creature, LandscapeType::Cornfield, 2, 1, 3)});
    CHECK(f.playCard(0, 0).ok);
    CHECK(f.effectiveCost(0, 0) == 1 && f.effectiveCost(0, 1) == 1);     // the Feedman itself did not use its own discount
    CHECK(f.playCard(0, 0).ok && f.actionsLeft() == 0 && f.effectiveCost(0, 0) == 2);   // used up
    Game f2 = dGame();                                                    // it does not last past the turn
    dHand(f2, 0, {dCard(345, "Feedman", CardType::Creature, LandscapeType::Cornfield, 1, 1, 8)});
    CHECK(f2.playCard(0, 0).ok);
    for (int i = 0; i < 4; ++i) f2.endTurn();
    dHand(f2, 0, {dCard(2, "Next", CardType::Creature, LandscapeType::Cornfield, 2, 1, 3)});
    CHECK(f2.activePlayer() == 0 && f2.effectiveCost(0, 0) == 2);
    // 346 / 347 Green and Grizzled ZebraCorn: "When X attacks, immediately deal 1 / 2 damage to target opponent." (before Fight damage)
    for (const auto& [id, amount] : {std::pair<int, int>{346, 1}, std::pair<int, int>{347, 2}}) {
        Game z = dGame();
        dAdvance(z, 0);
        dPut(z, 0, 0, dCard(id, "ZebraCorn", CardType::Creature, LandscapeType::Cornfield, 1, 1, 6));
        dPut(z, 3, 3, dCard(2, "Wall", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));
        CHECK(z.startFight().ok && z.fightWith(0).ok && z.player(1).hp == 40 - amount && z.player(3).hp == 40 - amount);
    }
    // 348 King Baby: "FLOOP and pay 1 action >>> Deal 1 damage to target Creature for each Cornfield Landscape you control."
    Game k = dGame();
    dAdvance(k, 0);
    dPut(k, 0, 0, dCard(348, "King Baby", CardType::Creature, LandscapeType::Cornfield, 2, 2, 7));
    dPut(k, 1, 0, dCard(2, "Target", CardType::Creature, LandscapeType::Cornfield, 1, 1, 20));
    CHECK(k.canActivate(0, false).ok && k.activate(0, false, dTarget(1, 0)).ok && dLane(k, 1, 0).damage == 4 && dLane(k, 0, 0).flooped && k.actionsLeft() == 1);
    k.mutablePlayerForTests(0).landscapes = {LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::BluePlains, LandscapeType::BluePlains};
    CHECK(!k.canActivate(0, false).ok);                                   // already Flooped
    // 349 Shielded ZebraCorn: "When Shielded ZebraCorn attacks, you may immediately heal 1 damage from an adjacent Creature."
    Game sh = dGame();
    dAdvance(sh, 0);
    dPut(sh, 0, 1, dCard(349, "Shielded", CardType::Creature, LandscapeType::Cornfield, 1, 2, 6));
    dPut(sh, 0, 0, dCard(2, "Hurt", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(sh, 0, 3, dCard(2, "Far", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dLane(sh, 0, 0).damage = 3;
    dLane(sh, 0, 3).damage = 3;
    CHECK(sh.startFight().ok && sh.fightWith(1).ok && dPending(sh, 0, 1) && dPick(sh, 0) && dLane(sh, 0, 0).damage == 2 && dLane(sh, 0, 3).damage == 3);
    // 350 Spiked ZebraCorn: "When Spiked ZebraCorn attacks, immediately deal 1 damage to each opposing Creature in adjacent Lanes."
    Game sp = dGame();
    dAdvance(sp, 0);
    dPut(sp, 0, 1, dCard(350, "Spiked", CardType::Creature, LandscapeType::Cornfield, 2, 2, 7));
    dPut(sp, 3, 3, dCard(2, "Left foe", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));    // opposite of seat 0 lane 0
    dPut(sp, 1, 1, dCard(3, "Right foe", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));   // opposite of seat 0 lane 2
    dPut(sp, 3, 2, dCard(4, "Front foe", CardType::Creature, LandscapeType::Cornfield, 1, 0, 20));   // opposite of seat 0 lane 1 (the attacked one)
    CHECK(sp.startFight().ok && sp.fightWith(1).ok && dLane(sp, 3, 3).damage == 1 && dLane(sp, 1, 1).damage == 1 && dLane(sp, 3, 2).damage == 2);
    // 351 Trained ZebraCorn Husker: "+1 ATK for each Teamwork card your team controls. If it leaves play during your Fight Phase, you may put it into your hand."
    Game t = dGame();
    dPut(t, 0, 0, dCard(351, "Trained", CardType::Creature, LandscapeType::Cornfield, 2, 3, 7));
    CHECK(t.effectiveAttack(0, 0) == 3);
    dTeamOf(t, 0, dTeam(409, "Solidarity", LandscapeType::NiceLands, 2));
    dTeamOf(t, 2, dTeam(411, "Cooperation", LandscapeType::Cornfield, 1));
    dTeamOf(t, 1, dTeam(405, "Camaraderie", LandscapeType::IcyLands, 2));           // an opposing Teamwork card does not count
    CHECK(t.effectiveAttack(0, 0) == 5);
    Game th = dGame();
    dAdvance(th, 0);
    dPut(th, 0, 0, dCard(351, "Trained", CardType::Creature, LandscapeType::Cornfield, 2, 0, 3));
    dPut(th, 3, 3, dCard(2, "Killer", CardType::Creature, LandscapeType::Cornfield, 1, 5, 20));
    CHECK(th.startFight().ok && th.fightWith(0).ok && !th.player(0).lanes[0].creature && dPending(th, 0, 1));
    CHECK(dPick(th, 0) && th.player(0).hand.size() == 1 && th.player(0).hand[0].id == 351 && th.player(0).discard.empty());
    Game other = dGame();                                                 // dying in the opponent's Fight Phase: no offer
    dPut(other, 0, 0, dCard(351, "Trained", CardType::Creature, LandscapeType::Cornfield, 2, 0, 3));
    ScriptAccess ao(other);
    ao.destroyCreature(0, 0);
    CHECK(!other.pendingChoice() && other.player(0).discard.size() == 1);
    // 352 Young ZebraCorn Husker: "If Young ZebraCorn Husker leaves play during your Fight Phase, you may put it on top of your deck."
    Game y = dGame();
    dAdvance(y, 0);
    dPut(y, 0, 0, dCard(352, "Young", CardType::Creature, LandscapeType::Cornfield, 1, 0, 3));
    dPut(y, 3, 3, dCard(2, "Killer", CardType::Creature, LandscapeType::Cornfield, 1, 5, 20));
    const std::size_t deckBefore = y.player(0).deck.size();
    CHECK(y.startFight().ok && y.fightWith(0).ok && dPending(y, 0, 1) && dPick(y, 0));
    CHECK(y.player(0).deck.size() == deckBefore + 1 && y.player(0).deck.back().id == 352 && y.player(0).discard.empty());
}

void testDoublesPlush() {
    // 365 Adorabunny: "At the start of your turn, if Adorabunny has 4 or more damage on it, deal 3 damage to target opponent."
    Game a = dGame();
    dPut(a, 0, 0, dCard(365, "Adorabunny", CardType::Creature, LandscapeType::NiceLands, 1, 0, 8));
    dLane(a, 0, 0).damage = 4;
    dPut(a, 2, 0, dCard(365, "Adorabunny", CardType::Creature, LandscapeType::NiceLands, 1, 0, 8));
    dLane(a, 2, 0).damage = 3;
    for (int i = 0; i < 4; ++i) a.endTurn();
    CHECK(a.activePlayer() == 0 && a.player(1).hp == 37);                // seat 0's rabbit; seat 2's has only 3 damage
    // 367 Endearing Elephant: "Whenever Endearing Elephant is targeted by an opponent's Spell, deal 2 damage to target opponent."
    Game e = dGame();
    dPut(e, 1, 0, dCard(367, "Elephant", CardType::Creature, LandscapeType::NiceLands, 2, 4, 4));
    dHand(e, 0, {spellText(2001, "Bolt", 0, "Deal 1 damage to target Creature."), spellText(2002, "Bolt2", 0, "Deal 1 damage to target Creature.")});
    dPut(e, 0, 0, dCard(1, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(e.playCard(0, 0, dTarget(1, 0)).ok && e.player(0).hp == 38);   // the caster's team takes 2
    CHECK(e.playCard(0, 0, dTarget(0, 0)).ok && e.player(0).hp == 38);   // another target: nothing
    // 368 Fluffy Fox: while it has 4 or more damage it ignores the first 2 damage dealt to it by opposing Creatures
    Game f = dGame();
    dAdvance(f, 1);
    dPut(f, 0, 3, dCard(368, "Fox", CardType::Creature, LandscapeType::NiceLands, 1, 2, 20));
    dPut(f, 1, 0, dCard(1, "Attacker", CardType::Creature, LandscapeType::Cornfield, 1, 5, 20));   // seat 1 lane 0 faces seat 0 lane 3
    dLane(f, 0, 3).damage = 4;
    CHECK(f.startFight().ok && f.fightWith(0).ok && dLane(f, 0, 3).damage == 7);                    // 5 - 2 = 3 taken
    Game f2 = dGame();                                                    // below 4 damage: no protection; and a Spell's damage is not a Creature's
    dAdvance(f2, 1);
    dPut(f2, 0, 3, dCard(368, "Fox", CardType::Creature, LandscapeType::NiceLands, 1, 2, 20));
    dPut(f2, 1, 0, dCard(1, "Attacker", CardType::Creature, LandscapeType::Cornfield, 1, 5, 20));
    CHECK(f2.startFight().ok && f2.fightWith(0).ok && dLane(f2, 0, 3).damage == 5);
    Game f3 = dGame();
    dPut(f3, 0, 0, dCard(368, "Fox", CardType::Creature, LandscapeType::NiceLands, 1, 2, 20));
    dLane(f3, 0, 0).damage = 4;
    dHand(f3, 1, {});
    dHand(f3, 0, {spellText(2001, "Bolt", 0, "Deal 3 damage to target Creature.")});
    CHECK(f3.playCard(0, 0, dTarget(0, 0)).ok && dLane(f3, 0, 0).damage == 7);
    // 369 Giddy Giraffe / 370 Huggable Hedgehog: with 4 or more damage they target your opponent instead of the opposing Creature, attacking or defending
    for (const int id : {369, 370}) {
        Game x = dGame();
        dAdvance(x, 0);
        dPut(x, 0, 3, dCard(id, "Giraffe", CardType::Creature, LandscapeType::NiceLands, 1, 3, 20));
        dPut(x, 1, 0, dCard(2, "Blocker", CardType::Creature, LandscapeType::Cornfield, 1, 1, 20));   // in front of lane 3
        dLane(x, 0, 3).damage = 4;
        CHECK(x.startFight().ok && x.fightWith(3).ok && x.player(1).hp == 37 && dLane(x, 1, 0).damage == 0 && dLane(x, 0, 3).damage == 4);   // hit the controller, no counter-damage
        Game y = dGame();
        dAdvance(y, 1);
        dPut(y, 0, 3, dCard(id, "Giraffe", CardType::Creature, LandscapeType::NiceLands, 1, 3, 20));
        dPut(y, 1, 0, dCard(2, "Attacker", CardType::Creature, LandscapeType::Cornfield, 1, 2, 20));
        dLane(y, 0, 3).damage = 4;
        CHECK(y.startFight().ok && y.fightWith(0).ok && dLane(y, 0, 3).damage == 6 && dLane(y, 1, 0).damage == 0 && y.player(1).hp == 37);   // defending: its damage goes to the attacker's controller
        Game z = dGame();                                                 // under 4 damage: a normal fight
        dAdvance(z, 0);
        dPut(z, 0, 3, dCard(id, "Giraffe", CardType::Creature, LandscapeType::NiceLands, 1, 3, 20));
        dPut(z, 1, 0, dCard(2, "Blocker", CardType::Creature, LandscapeType::Cornfield, 1, 1, 20));
        CHECK(z.startFight().ok && z.fightWith(3).ok && dLane(z, 1, 0).damage == 3 && z.player(1).hp == 40);
    }
    // 371 Knit Kitty + 420 Domed Stronghold: "is affected by Buildings on adjacent Landscapes"
    Game k = dGame();
    dPut(k, 0, 1, dCard(371, "Knit Kitty", CardType::Creature, LandscapeType::NiceLands, 2, 3, 7));
    dPutBuilding(k, 0, 0, dCard(420, "Domed Stronghold", CardType::Building, LandscapeType::BluePlains, 1));
    CHECK(k.effectiveDefense(0, 1) == 9);
    dPut(k, 0, 2, dCard(1, "Plain", CardType::Creature, LandscapeType::Cornfield, 1, 1, 7));
    CHECK(k.effectiveDefense(0, 2) == 7);
    // 372 Loveable Lamb: "At the start of your turn, if it has 4 or more damage on it, deal 2 damage to the opposing Creature in this Lane."
    Game l = dGame();
    dPut(l, 0, 3, dCard(372, "Lamb", CardType::Creature, LandscapeType::NiceLands, 1, 2, 7));
    dPut(l, 1, 0, dCard(1, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 0, 9));
    dLane(l, 0, 3).damage = 4;
    for (int i = 0; i < 4; ++i) l.endTurn();
    CHECK(l.activePlayer() == 0 && dLane(l, 1, 0).damage == 2);
    // 373 Overstuffed Orangutan: "While it has 4 or more damage on it, its ATK value is doubled."
    Game o = dGame();
    dPut(o, 0, 0, dCard(373, "Orangutan", CardType::Creature, LandscapeType::NiceLands, 2, 2, 8));
    CHECK(o.effectiveAttack(0, 0) == 2);
    dLane(o, 0, 0).damage = 4;
    CHECK(o.effectiveAttack(0, 0) == 4);
    // 374 Patched Puppy: "Deal 3 damage to Patched Puppy >>> Patched Puppy has +2 ATK this turn."
    Game p = dGame();
    dPut(p, 0, 0, dCard(374, "Puppy", CardType::Creature, LandscapeType::NiceLands, 2, 3, 8));
    CHECK(p.canActivate(0, false).ok && p.activate(0, false).ok && dLane(p, 0, 0).damage == 3 && p.effectiveAttack(0, 0) == 5 && p.actionsLeft() == 2);
    CHECK(p.activate(0, false).ok && dLane(p, 0, 0).damage == 6 && p.effectiveAttack(0, 0) == 7);   // no limit
    // 375 Sewn Sloth: "Each adjacent Creature has +1 ATK. If it has 4 or more damage on it, each adjacent Creature has +2 ATK instead."
    Game s = dGame();
    dPut(s, 0, 1, dCard(375, "Sloth", CardType::Creature, LandscapeType::NiceLands, 2, 0, 8));
    dPut(s, 0, 0, dCard(1, "Left", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(s, 0, 2, dCard(1, "Right", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(s, 0, 3, dCard(1, "Far", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(s, 2, 0, dCard(1, "Teammate", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(s.effectiveAttack(0, 0) == 2 && s.effectiveAttack(0, 2) == 2 && s.effectiveAttack(0, 3) == 1 && s.effectiveAttack(2, 0) == 1);
    dLane(s, 0, 1).damage = 4;
    CHECK(s.effectiveAttack(0, 0) == 3 && s.effectiveAttack(0, 2) == 3);
    // 376 Stitched Squirrel: "At the start of your turn, if it has 4 or more damage on it, destroy the opposing Building in this Lane."
    Game q = dGame();
    dPut(q, 0, 3, dCard(376, "Squirrel", CardType::Creature, LandscapeType::NiceLands, 1, 2, 8));
    dLane(q, 0, 3).damage = 4;
    dPutBuilding(q, 1, 0, dCard(9, "Hut", CardType::Building, LandscapeType::Cornfield, 1));
    dPutBuilding(q, 1, 1, dCard(9, "Hut", CardType::Building, LandscapeType::Cornfield, 1));
    for (int i = 0; i < 4; ++i) q.endTurn();
    CHECK(q.activePlayer() == 0 && !q.player(1).lanes[0].building && q.player(1).lanes[1].building);
}

bool dHandHas(const Game& g, int side, int id) {
    for (const Card& c : g.player(side).hand) if (c.id == id) return true;
    return false;
}

void testDoublesSpells() {
    // 381 Clone: "Play your next Creature or Building for free if a Creature or Building with that name is in play."
    Game c = dGame();
    dPut(c, 1, 0, dCard(30, "Twin", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    dHand(c, 0, {dCard(381, "Clone", CardType::Spell, LandscapeType::Rainbow, 0), dCard(30, "Twin", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3),
                 dCard(31, "Other", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    CHECK(c.playCard(0, 0).ok && c.effectiveCost(0, 0) == 0 && c.effectiveCost(0, 1) == 1);   // only the card with a copy in play is free
    CHECK(c.playCard(0, 0).ok && c.actionsLeft() == 2 && c.effectiveCost(0, 0) == 1);          // free, and the effect is spent
    Game c2 = dGame();
    dHand(c2, 0, {dCard(381, "Clone", CardType::Spell, LandscapeType::Rainbow, 0), dCard(31, "Other", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3),
                  dCard(30, "Twin", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3)});
    dPut(c2, 1, 0, dCard(30, "Twin", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    CHECK(c2.playCard(0, 0).ok && c2.playCard(0, 0).ok && c2.actionsLeft() == 1 && c2.effectiveCost(0, 0) == 1);   // the NEXT one was "Other": the effect is used up

    // 382 Extreme High Five / 383 Royal Revelry: "... After playing this, you may put it into your teammate's hand."
    Game h = dGame();
    dPut(h, 0, 0, dCard(1, "Hurt", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dLane(h, 0, 0).damage = 3;
    dHand(h, 0, {dCard(382, "Extreme High Five", CardType::Spell, LandscapeType::Rainbow, 1)});
    CHECK(h.playCard(0, 0, dTarget(0, 0)).ok && dPending(h, 0, 2) && dPick(h, 0) && dLane(h, 0, 0).damage == 2);   // heal 1
    CHECK(dPending(h, 0, 1) && dPick(h, 0) && dHandHas(h, 2, 382) && h.player(0).discard.empty());
    Game h2 = dGame();
    dPut(h2, 1, 0, dCard(1, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(h2, 0, {dCard(382, "Extreme High Five", CardType::Spell, LandscapeType::Rainbow, 1)});
    CHECK(h2.playCard(0, 0, dTarget(1, 0)).ok && dPick(h2, 1) && dLane(h2, 1, 0).damage == 1 && dPending(h2, 0, 1) && dDecline(h2) && h2.player(0).discard.size() == 1);
    Game rr = dGame();
    dAdvance(rr, 0);
    dPut(rr, 0, 3, dCard(1, "Runner", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));   // faces seat 1 lane 0 (empty)
    dHand(rr, 0, {dCard(383, "Royal Revelry", CardType::Spell, LandscapeType::Rainbow, 1)});
    CHECK(rr.playCard(0, 0, dTarget(0, 3)).ok && dPending(rr, 0, 1) && dDecline(rr));
    CHECK(rr.startFight().ok && rr.fightWith(3).ok && rr.player(1).hp == 36);                      // 2 from the attack, 2 from Royal Revelry
    Game rr2 = dGame();                                                   // a Creature it did not target changes nothing
    dAdvance(rr2, 0);
    dPut(rr2, 0, 3, dCard(1, "Runner", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(rr2, 0, 2, dCard(1, "Other", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(rr2, 0, {dCard(383, "Royal Revelry", CardType::Spell, LandscapeType::Rainbow, 1)});
    CHECK(rr2.playCard(0, 0, dTarget(0, 3)).ok && dDecline(rr2) && rr2.startFight().ok && rr2.fightWith(2).ok && rr2.player(1).hp == 39);

    // 384 Family Gathering: "Choose another player and a Landscape you control. Draw a card for each of their Creatures that match that Landscape type."
    Game f = dGame();
    dPut(f, 1, 0, dCard(1, "Corn A", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(f, 1, 1, dCard(1, "Corn B", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(f, 1, 2, dCard(2, "Blue", CardType::Creature, LandscapeType::BluePlains, 1, 1, 9));
    dHand(f, 0, {dCard(384, "Family Gathering", CardType::Spell, LandscapeType::Rainbow, 0)});
    CHECK(f.playCard(0, 0, dPlayer(1)).ok && dPending(f, 0, 1) && dPick(f, 0) && f.player(0).hand.size() == 2);   // 2 Cornfield Creatures

    // 385 Enchanted Celebration: "Move target Creature to an adjacent empty Landscape its owner controls. After playing this, you may put it into your teammate's hand."
    Game e = dGame();
    dPut(e, 1, 1, dCard(1, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(e, 0, {dCard(385, "Enchanted Celebration", CardType::Spell, LandscapeType::Rainbow, 1)});
    CHECK(e.playCard(0, 0, dTarget(1, 1)).ok && dPending(e, 0, 2) && dPick(e, 1));
    CHECK(!e.player(1).lanes[1].creature && e.player(1).lanes[2].creature && dPending(e, 0, 1) && dPick(e, 0) && dHandHas(e, 2, 385));

    // 386 Tandem Bike: "Choose a Creature you control and put it into its owner's hand. Then choose another player. That player chooses a Creature they control and puts it into its owner's hand."
    Game t = dGame();
    dPut(t, 0, 0, dCard(1, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(t, 1, 0, dCard(2, "Theirs", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(t, 0, {dCard(386, "Tandem Bike", CardType::Spell, LandscapeType::Rainbow, 0)});
    CHECK(t.playCard(0, 0).ok && dPending(t, 0, 1) && dPick(t, 0) && dHandHas(t, 0, 1));
    CHECK(dPending(t, 0, 3) && dPick(t, 0));                              // seats 1, 2, 3: take the first
    CHECK(dPending(t, 1, 1) && dPick(t, 0) && dHandHas(t, 1, 2) && !t.player(1).lanes[0].creature);

    // 387 Firm Handshake: "Deal 5 damage to yourself and target opponent."
    Game s = dGame();
    dHand(s, 0, {dCard(387, "Firm Handshake", CardType::Spell, LandscapeType::Rainbow, 2)});
    CHECK(s.playCard(0, 0, dPlayer(1)).ok && s.player(0).hp == 35 && s.player(2).hp == 35 && s.player(1).hp == 35 && s.player(3).hp == 35);
    CHECK(!s.canPlay(0, 0, dPlayer(2)).ok);                               // not a teammate

    // 393 Convey Wisdom: "Look at the top 4 cards of target player's deck and put them back in any order. Then draw a card."
    Game w = dGame(kDblBlue);
    auto& deck = w.mutablePlayerForTests(0).deck;
    for (int k = 0; k < 4; ++k) deck[deck.size() - 1 - static_cast<std::size_t>(k)] = dCard(500 + k, "Top" + std::to_string(k), CardType::Creature, LandscapeType::BluePlains, 1, 1, 3);   // k = 0 is the top
    for (Card& d : deck) d.owner = 0;
    dHand(w, 0, {dCard(393, "Convey Wisdom", CardType::Spell, LandscapeType::BluePlains, 1)});
    CHECK(w.playCard(0, 0, dPlayer(0)).ok && dPending(w, 0, 4) && dPick(w, 2) && dPending(w, 0, 3) && dPick(w, 2));   // Top2 first, then Top3
    CHECK(dPending(w, 0, 2) && dPick(w, 0));                              // Top0 third; Top1 is placed last
    CHECK(!w.pendingChoice() && dHandHas(w, 0, 502) && w.player(0).deck.back().id == 503 && w.player(0).deck[w.player(0).deck.size() - 2].id == 500);

    // 394 Redirect Danger: "Move up to 3 damage on one of your Creatures to the opposing Creature in its Lane."
    Game r = dGame(kDblBlue);
    dPut(r, 0, 3, dCard(1, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(r, 1, 0, dCard(2, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dLane(r, 0, 3).damage = 5;
    dHand(r, 0, {dCard(394, "Redirect Danger", CardType::Spell, LandscapeType::BluePlains, 1)});
    CHECK(r.playCard(0, 0, dTarget(0, 3)).ok && dPending(r, 0, 3) && dPick(r, 0) && dLane(r, 0, 3).damage == 2 && dLane(r, 1, 0).damage == 3);

    // 395 Bale Out: "When target Creature attacks this turn, if it would leave play during the Fight Phase, remove all damage from it instead."
    Game b = dGame();
    dAdvance(b, 0);
    dPut(b, 0, 3, dCard(1, "Brave", CardType::Creature, LandscapeType::Cornfield, 1, 1, 5));
    dPut(b, 1, 0, dCard(2, "Brute", CardType::Creature, LandscapeType::Cornfield, 1, 9, 20));
    dHand(b, 0, {dCard(395, "Bale Out", CardType::Spell, LandscapeType::Cornfield, 1)});
    CHECK(b.playCard(0, 0, dTarget(0, 3)).ok && b.startFight().ok && b.fightWith(3).ok);
    CHECK(b.player(0).lanes[3].creature && dLane(b, 0, 3).damage == 0 && dLane(b, 1, 0).damage == 1);   // it survives with no damage
    Game b2 = dGame();                                                    // without the Spell it dies
    dAdvance(b2, 0);
    dPut(b2, 0, 3, dCard(1, "Brave", CardType::Creature, LandscapeType::Cornfield, 1, 1, 5));
    dPut(b2, 1, 0, dCard(2, "Brute", CardType::Creature, LandscapeType::Cornfield, 1, 9, 20));
    CHECK(b2.startFight().ok && b2.fightWith(3).ok && !b2.player(0).lanes[3].creature);

    // 396 Infinite Haymaker: "Deal damage to yourself equal to target Creature's remaining DEF, then destroy it."
    Game m = dGame();
    dPut(m, 1, 0, dCard(2, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 7));
    dLane(m, 1, 0).damage = 2;
    dHand(m, 0, {dCard(396, "Infinite Haymaker", CardType::Spell, LandscapeType::Cornfield, 1)});
    CHECK(m.playCard(0, 0, dTarget(1, 0)).ok && m.player(0).hp == 35 && m.player(2).hp == 35 && !m.player(1).lanes[0].creature);

    // 401 Cuddle Puddle: "All Creatures deal damage equal to their ATK to the opposing Creature in their Lane. Friendly Creatures have +1 ATK."
    Game p = dGame(kDblNice);
    dPut(p, 0, 3, dCard(1, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(p, 1, 0, dCard(2, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 3, 9));
    dPut(p, 2, 0, dCard(3, "Mate", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dHand(p, 0, {dCard(401, "Cuddle Puddle", CardType::Spell, LandscapeType::NiceLands, 1)});
    CHECK(p.playCard(0, 0).ok && dLane(p, 0, 3).damage == 3 && dLane(p, 1, 0).damage == 2);
    CHECK(p.effectiveAttack(0, 3) == 3 && p.effectiveAttack(2, 0) == 2 && p.effectiveAttack(1, 0) == 3);

    // 402 Hug It Out: "Destroy target Creature you control, then destroy the opposing Creature in its Lane."
    Game u = dGame(kDblNice);
    dPut(u, 0, 3, dCard(1, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 2, 9));
    dPut(u, 1, 0, dCard(2, "Foe", CardType::Creature, LandscapeType::Cornfield, 1, 3, 9));
    dHand(u, 0, {dCard(402, "Hug It Out", CardType::Spell, LandscapeType::NiceLands, 1)});
    CHECK(u.playCard(0, 0, dTarget(0, 3)).ok && !u.player(0).lanes[3].creature && !u.player(1).lanes[0].creature);

    // 403 Patchwork: "Redistribute the damage on Creatures you control (no Creature can have more damage than DEF)."
    Game pw = dGame(kDblNice);
    dPut(pw, 0, 0, dCard(1, "A", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(pw, 0, 1, dCard(2, "B", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    dLane(pw, 0, 0).damage = 3;
    dLane(pw, 0, 1).damage = 1;
    dHand(pw, 0, {dCard(403, "Patchwork", CardType::Spell, LandscapeType::NiceLands, 1)});
    CHECK(pw.playCard(0, 0).ok && dPending(pw, 0, 3));                    // finish, A -> B, B -> A
    CHECK(dPick(pw, 1) && dLane(pw, 0, 0).damage == 2 && dLane(pw, 0, 1).damage == 2 && dPending(pw, 0, 3));
    CHECK(dPick(pw, 0) && !pw.pendingChoice() && dLane(pw, 0, 0).damage + dLane(pw, 0, 1).damage == 4);   // the total never changes
    Game pw2 = dGame(kDblNice);                                           // a Creature at its DEF limit receives nothing more
    dPut(pw2, 0, 0, dCard(1, "A", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    dPut(pw2, 0, 1, dCard(2, "B", CardType::Creature, LandscapeType::Cornfield, 1, 1, 3));
    dLane(pw2, 0, 0).damage = 3;
    dLane(pw2, 0, 1).damage = 2;
    dHand(pw2, 0, {dCard(403, "Patchwork", CardType::Spell, LandscapeType::NiceLands, 1)});
    CHECK(pw2.playCard(0, 0).ok && dPending(pw2, 0, 3) && dPick(pw2, 1) && dPick(pw2, 0) && dLane(pw2, 0, 1).damage <= 3);

    // 404 Stuffed: "Choose a Creature you control and deal damage to it equal to its ATK. Then, its ATK value is doubled this turn."
    Game st = dGame(kDblNice);
    dPut(st, 0, 0, dCard(1, "Mine", CardType::Creature, LandscapeType::Cornfield, 1, 3, 9));
    dHand(st, 0, {dCard(404, "Stuffed", CardType::Spell, LandscapeType::NiceLands, 1)});
    CHECK(st.playCard(0, 0, dTarget(0, 0)).ok && dLane(st, 0, 0).damage == 3 && st.effectiveAttack(0, 0) == 6);
}

void testDoublesBuildings() {
    // 419 Cloud Tower: "Your Creature in this Lane cannot be targeted by your opponent's Spells or Creature abilities. FLOOP >>> Move a Creature you control to your Landscape in this Lane."
    Game c = dGame(kDblBlue);
    dAdvance(c, 0);
    dPutBuilding(c, 0, 2, dCard(419, "Cloud Tower", CardType::Building, LandscapeType::BluePlains, 2));
    dPut(c, 0, 0, dCard(1, "Mover", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    CHECK(c.canActivate(2, true).ok && c.activate(2, true, dTarget(0, 0)).ok && !c.player(0).lanes[0].creature && c.player(0).lanes[2].creature);
    CHECK(!c.canActivate(2, true).ok);                                    // Flooped, and the Lane is occupied
    dAdvance(c, 1);
    dHand(c, 1, {spellText(2001, "Bolt", 0, "Deal 1 damage to target Creature.")});
    dPut(c, 0, 0, dCard(2, "Exposed", CardType::Creature, LandscapeType::Cornfield, 1, 1, 9));
    const auto targets = c.legalTargets(0);
    CHECK(std::find(targets.begin(), targets.end(), dTarget(0, 2)) == targets.end() && std::find(targets.begin(), targets.end(), dTarget(0, 0)) != targets.end());
    // 420 Domed Stronghold: "Your Creature in this Lane has +2 DEF and cannot be damaged by your opponent's Spells."
    Game d = dGame(kDblBlue);
    dPutBuilding(d, 0, 2, dCard(420, "Domed Stronghold", CardType::Building, LandscapeType::BluePlains, 1));
    dPut(d, 0, 2, dCard(1, "Safe", CardType::Creature, LandscapeType::Cornfield, 1, 1, 5));
    CHECK(d.effectiveDefense(0, 2) == 7);
    dHand(d, 0, {spellText(2001, "Bolt", 0, "Deal 3 damage to target Creature.")});
    CHECK(d.playCard(0, 0, dTarget(0, 2)).ok && dLane(d, 0, 2).damage == 3);          // its own Spells damage it
    dAdvance(d, 1);
    dHand(d, 1, {spellText(2002, "Bolt", 0, "Deal 3 damage to target Creature.")});
    CHECK(d.playCard(0, 0, dTarget(0, 2)).ok && dLane(d, 0, 2).damage == 3);          // an opponent's Spell does nothing
    // 421 Haybarn: "FLOOP and pay 1 action >>> If your Landscape in this Lane is empty, play a Feedman from your discard pile onto it for free. If Haybarn leaves play, destroy the Feedman in this Lane."
    Game h = dGame();
    dAdvance(h, 0);
    dPutBuilding(h, 0, 1, dCard(421, "Haybarn", CardType::Building, LandscapeType::Cornfield, 1));
    CHECK(!h.canActivate(1, true).ok);                                    // no Feedman in the discard pile
    Card feedman = dCard(345, "Feedman", CardType::Creature, LandscapeType::Cornfield, 1, 1, 8);
    feedman.owner = 0;
    h.mutablePlayerForTests(0).discard = {feedman};
    CHECK(h.canActivate(1, true).ok && h.activate(1, true).ok && h.player(0).lanes[1].creature && h.player(0).lanes[1].creature->id == 345 && h.player(0).discard.empty());
    CHECK(h.actionsLeft() == 1);
    ScriptAccess ah(h);
    ah.destroyBuilding(0, 1);
    CHECK(!h.player(0).lanes[1].creature && h.player(0).discard.size() == 2);        // the Feedman goes with it
    // 422 Husker Garrison: "Your Creature in this Lane has +1 ATK and +1 DEF for each Cornfield Creature you control."
    Game g = dGame();
    dPutBuilding(g, 0, 0, dCard(422, "Husker Garrison", CardType::Building, LandscapeType::Cornfield, 2));
    dPut(g, 0, 0, dCard(1, "Corn", CardType::Creature, LandscapeType::Cornfield, 1, 1, 5));
    dPut(g, 0, 1, dCard(2, "Corn2", CardType::Creature, LandscapeType::Cornfield, 1, 1, 5));
    dPut(g, 2, 0, dCard(3, "Mate Corn", CardType::Creature, LandscapeType::Cornfield, 1, 1, 5));   // not yours
    dPut(g, 0, 2, dCard(4, "Blue", CardType::Creature, LandscapeType::BluePlains, 1, 1, 5));
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveDefense(0, 0) == 7 && g.effectiveAttack(0, 1) == 1);
    // 425 Bean Ball Bomba: "FLOOP >>> Heal or deal damage to your Creature in this Lane until it has 4 damage on it."
    Game b = dGame(kDblNice);
    dAdvance(b, 0);
    dPutBuilding(b, 0, 0, dCard(425, "Bean Ball Bomba", CardType::Building, LandscapeType::NiceLands, 2));
    dPut(b, 0, 0, dCard(1, "Plush", CardType::Creature, LandscapeType::NiceLands, 1, 1, 9));
    dLane(b, 0, 0).damage = 1;
    CHECK(b.activate(0, true).ok && dLane(b, 0, 0).damage == 4);
    for (int i = 0; i < 4; ++i) b.endTurn();                              // one more round: the Building is ready again
    dLane(b, 0, 0).damage = 6;
    CHECK(b.activate(0, true).ok && dLane(b, 0, 0).damage == 4);
    // 426 Pillow Fortress: "FLOOP and pay 1 action >> Heal or deal 2 damage to a Creature you control in this Lane. Then do the same to a friendly Creature."
    Game f = dGame(kDblNice);
    dAdvance(f, 0);
    dPutBuilding(f, 0, 0, dCard(426, "Pillow Fortress", CardType::Building, LandscapeType::NiceLands, 1));
    dPut(f, 0, 0, dCard(1, "Plush", CardType::Creature, LandscapeType::NiceLands, 1, 1, 9));
    dPut(f, 2, 0, dCard(2, "Mate", CardType::Creature, LandscapeType::NiceLands, 1, 1, 9));
    dLane(f, 0, 0).damage = 3;
    dLane(f, 2, 0).damage = 4;
    CHECK(f.activate(0, true).ok && dPending(f, 0, 2) && dPick(f, 0) && dLane(f, 0, 0).damage == 1);   // heal 2 on the Creature in this Lane
    CHECK(dPending(f, 0, 2) && dPick(f, 1) && dLane(f, 2, 0).damage == 2 && f.actionsLeft() == 1);      // the same on a friendly one (the teammate's)
}

std::string dReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int dOwned(const Game& g, int owner) {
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

// The four official Doubles decks (build/data): load, have every card executed, and play full 2x2 bot matches checking the engine invariants.
void testDoublesDecksAndMatches() {
    const std::string cardsText = dReadFile("build/data/cards_cache.json"), decksText = dReadFile("build/data/decks.json"), ptText = dReadFile("build/data/pt_br.json");
    if (cardsText.empty() || decksText.empty()) return;
    auto cards = parseCardArray(nlohmann::json::parse(cardsText)).cards;
    attachAbilities(cards);
    if (!ptText.empty()) applyTranslations(cards, nlohmann::json::parse(ptText));
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(decksText, errors);
    auto find = [&](const std::string& id) -> const DeckDef* {
        for (const DeckDef& d : defs) if (d.id == id) return &d;
        return nullptr;
    };
    const char* ids[4] = {"jake_doubles", "grand_prix", "charlie", "moniker"};   // seats 0+2 are Team Dignified, seats 1+3 the After School Program
    std::vector<BuiltDeck> decks;
    for (const char* id : ids) {
        const DeckDef* def = find(id);
        CHECK(def != nullptr);
        if (!def) return;
        BuiltDeck built = buildDeck(*def, cards);
        CHECK(built.error.empty() && built.cards.size() == 40 && !Game::validateDeck(built.cards));   // Teamwork cards load
        CHECK(built.hero && built.hero->type == CardType::Hero && deckState(*def, built) != DeckState::Blocked);
        int teamwork = 0;
        for (const Card& c : built.cards) teamwork += c.type == CardType::Teamwork;
        CHECK(teamwork == 3);
        if (std::string(id) == "jake_doubles" || std::string(id) == "charlie") CHECK(built.unsupportedCopies == 0);   // every card of these two decks is executed
        decks.push_back(std::move(built));
    }
    if (decks.size() != 4) return;
    int finished = 0;
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        std::vector<PlayerSetup> setups;
        for (int i = 0; i < 4; ++i) setups.push_back(PlayerSetup{"Jogador " + std::to_string(i), decks[static_cast<std::size_t>(i)].cards, decks[static_cast<std::size_t>(i)].landscapes, decks[static_cast<std::size_t>(i)].hero});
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
            for (int s = 0; s < 4; ++s) {
                const Player& p = g.player(s);
                if (dOwned(g, s) != 40) { CHECK(dOwned(g, s) == 40); bad = true; }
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
    CHECK(finished >= 1);   // at least some of the matches reach a result inside the turn cap
}

void testScriptsDoubles() {
    testDoublesTeamworkRules();
    testDoublesFiveTeamworkCards();
    testDoublesOutOfTurnTeamwork();
    testDoublesHeroes();
    testDoublesMancers();
    testDoublesZebraCorns();
    testDoublesPlush();
    testDoublesSpells();
    testDoublesBuildings();
    testDoublesDecksAndMatches();
}
