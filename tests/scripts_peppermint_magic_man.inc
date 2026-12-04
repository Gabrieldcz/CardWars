// Tests of the card scripts of the group PeppermintMagicMan. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Every card has at least one test of its main effect plus the edge cases its text has. Test cards use the Rainbow Landscape so that any Lane can pay for them.

namespace pmm {

constexpr int kBulkunai = 576, kBladespire = 587, kBottlebeard = 589, kBoxingDay = 590, kBrightheart = 591, kBullSigil = 593, kChalice = 594, kCheatSheet = 595;
constexpr int kErlenmeyer = 611, kInfernalSpade = 631, kMagicManHero = 634, kRitualist = 635, kMuckatana = 637, kMushkaginawa = 639, kMathPotion = 640;
constexpr int kPeppermintHero = 644, kQuaffius = 652, kYolked = 658, kSearing = 663, kSludge = 667, kSwordHorn = 668, kTimematron = 672, kTyrant = 673;
constexpr int kTrial = 676, kMarshuko = 711, kVial = 715, kAshKeeper = 722, kFlare = 723, kLamprey = 726, kLamplighter = 727, kWizard = 728, kNecromagus = 729;
constexpr int kShearer = 730, kDuskama = 731, kFenunchaku = 732, kIncinerate = 734, kTripleThreat = 735, kTemple = 737, kPhialis = 739, kCanopic = 740;
constexpr int kEyeViner = 742, kHeartPotion = 743, kCrystalBall = 744, kTalisman = 745, kSpellstorm = 746, kConduit = 747, kSpillith = 861;

Card cr(int id, const std::string& name, int cost, int atk, int def) { return scripted(id, name, CardType::Creature, LandscapeType::Rainbow, cost, atk, def); }
Card sp(int id, const std::string& name, int cost) { return scripted(id, name, CardType::Spell, LandscapeType::Rainbow, cost); }
Card bld(int id, const std::string& name, int cost) { return scripted(id, name, CardType::Building, LandscapeType::Rainbow, cost); }
Card plain(int n, int atk = 1, int def = 6) { return creature(9600 + n, "Plain" + std::to_string(n), LandscapeType::Rainbow, 0, atk, def); }   // no script
Card plainSpell(int n, int cost = 0) { return spell(9650 + n, "PlainSpell" + std::to_string(n), LandscapeType::Rainbow, cost); }
Card potion(int n, int cost = 1) { return spell(9670 + n, "Test Potion " + std::to_string(n), LandscapeType::Rainbow, cost); }

void put(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].creature = c;
}
void putBuilding(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].building = c;
}
Lane& lane(Game& g, int side, int l) { return g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(l)]; }
Player& pl(Game& g, int side) { return g.mutablePlayerForTests(side); }
Target at(int side, int l) {
    Target t;
    t.side = side;
    t.lane = l;
    return t;
}
Target playerTarget(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}
int burn(Game& g, int side, int l) { return lane(g, side, l).tags["burn"]; }

// A vs B, A to play, hands emptied. With `floopReady` it is A's third turn (Floop abilities cannot be used in the first turn of the match).
Game game(bool floopReady = false, std::optional<Card> ha = std::nullopt, std::optional<Card> hb = std::nullopt) {
    Game g = mixedGame(kAllBlue, kAllCorn, ha, hb);
    if (floopReady) {
        g.endTurn();
        g.endTurn();
        clearHands(g);
    }
    return g;
}

// The index of the option of the pending Pick whose label contains `needle` (-1: none).
int option(const Game& g, const std::string& needle) {
    const PendingChoice* c = g.pendingChoice();
    if (!c || c->kind != PendingChoice::Kind::Pick) return -1;
    for (int i = 0; i < static_cast<int>(c->options.size()); ++i) {
        if (c->options[static_cast<std::size_t>(i)].label.find(needle) != std::string::npos) return i;
    }
    return -1;
}
bool isPick(const Game& g, int player) { return g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Pick && g.pendingChoice()->player == player; }
bool pickOptional(const Game& g) { return g.pendingChoice() && g.pendingChoice()->optional; }
std::size_t options(const Game& g) { return g.pendingChoice() ? g.pendingChoice()->options.size() : 0; }
bool pickLabel(Game& g, const std::string& needle) {
    const int i = option(g, needle);
    return i >= 0 && g.pick(i).ok;
}

int spellsInPile(const std::vector<Card>& pile) { return static_cast<int>(std::count_if(pile.begin(), pile.end(), [](const Card& c) { return c.type == CardType::Spell; })); }

void heroes() {
    // Magic Man KS2: "Discard a Spell >>> Draw a card. (Limit: Once per turn.)"
    Game g = game(false, hero(kMagicManHero, "Magic Man KS2"));
    CHECK(!g.canUseHero().ok);                                          // no card in hand
    pl(g, 0).hand = {plain(1)};
    CHECK(!g.canUseHero().ok);                                          // a Creature is not a Spell
    pl(g, 0).hand = {plain(1), plainSpell(1), plainSpell(2)};
    CHECK(g.canUseHero().ok);
    const std::size_t deck = pl(g, 0).deck.size();
    CHECK(g.useHero({}).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Discard && g.pendingChoice()->onlyType == CardType::Spell);
    CHECK(!g.chooseDiscard(0).ok);                                      // the Creature cannot pay the cost
    CHECK(pl(g, 0).hand.size() == 3 && pl(g, 0).deck.size() == deck);   // nothing was drawn before the cost was paid
    CHECK(g.chooseDiscard(1).ok);
    CHECK(pl(g, 0).discard.size() == 1 && pl(g, 0).discard[0].type == CardType::Spell);
    CHECK(pl(g, 0).hand.size() == 3 && pl(g, 0).deck.size() == deck - 1);   // 3 - 1 discarded + 1 drawn
    CHECK(!g.canUseHero().ok && !g.useHero({}).ok);                     // once per turn

    // Peppermint Butler KS2: "Once per turn, if you have 1 or fewer cards in hand, you may deal 2 damage to a Creature."
    Game h = game(false, hero(kPeppermintHero, "Peppermint Butler KS2"));
    CHECK(!h.canUseHero().ok);                                          // no Creature in play
    put(h, 1, 0, plain(1, 1, 9));
    put(h, 0, 1, plain(2, 1, 9));
    pl(h, 0).hand = {plainSpell(1), plainSpell(2)};
    CHECK(!h.canUseHero().ok);                                          // 2 cards in hand
    pl(h, 0).hand = {plainSpell(1)};
    CHECK(h.canUseHero().ok);
    CHECK(h.heroSpecs().size() == 1 && h.heroSpecs()[0].kind == TargetKind::AnyCreature);
    CHECK(!h.useHero({}).ok);                                           // it needs its Creature
    CHECK(h.useHero({at(1, 0)}).ok);
    CHECK(h.player(1).lanes[0].damage == 2);
    CHECK(!h.canUseHero().ok);                                          // once per turn
    Game own = game(false, hero(kPeppermintHero, "Peppermint Butler KS2"));   // "a Creature": it may be one of the hero's own
    put(own, 0, 2, plain(3, 1, 9));
    CHECK(own.canUseHero().ok && own.useHero({at(0, 2)}).ok && own.player(0).lanes[2].damage == 2);
    Game bot = game(false, hero(kPeppermintHero, "Peppermint Butler KS2"));   // the bot aims at an opposing Creature
    put(bot, 0, 0, plain(1, 1, 9));
    put(bot, 1, 0, plain(2, 3, 9));
    CHECK(botTryPlay(bot, 0) && bot.player(1).lanes[0].damage == 2 && bot.player(0).lanes[0].damage == 0);
}

void staticCreatures() {
    // Muckatana, the Exploiter: +2 ATK for each player with 1 or fewer cards in hand
    Game g = game();
    put(g, 0, 0, cr(kMuckatana, "Muckatana, the Exploiter", 2, 2, 11));
    CHECK(g.effectiveAttack(0, 0) == 6);                                // both hands are empty
    pl(g, 0).hand = {plain(1), plain(2), plain(3)};
    CHECK(g.effectiveAttack(0, 0) == 4);
    pl(g, 1).hand = {plain(4), plain(5)};
    CHECK(g.effectiveAttack(0, 0) == 2);
    pl(g, 1).hand = {plain(4)};                                         // exactly 1 card counts
    CHECK(g.effectiveAttack(0, 0) == 4);

    // Tinder Tyrant: if you have 1 or fewer cards in hand, double its ATK
    Game t = game();
    put(t, 0, 0, cr(kTyrant, "Tinder Tyrant", 1, 2, 6));
    CHECK(t.effectiveAttack(0, 0) == 4);
    pl(t, 0).hand = {plain(1)};
    CHECK(t.effectiveAttack(0, 0) == 4);
    pl(t, 0).hand = {plain(1), plain(2)};
    CHECK(t.effectiveAttack(0, 0) == 2);
    pl(t, 1).hand.clear();
    put(t, 1, 0, cr(kTyrant, "Tinder Tyrant", 1, 2, 6));               // the opponent's own hand counts for the opponent's Tyrant only
    CHECK(t.effectiveAttack(1, 0) == 4 && t.effectiveAttack(0, 0) == 2);

    // Mushkaginawa, the Free: costs 2 less to play if you have no other cards in hand
    Game m = game();
    pl(m, 0).hand = {cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5)};
    CHECK(m.effectiveCost(0, 0) == 0);
    pl(m, 0).hand = {cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5), plain(1)};
    CHECK(m.effectiveCost(0, 0) == 2);
    pl(m, 0).hand = {plain(1), cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5)};
    CHECK(m.effectiveCost(0, 1) == 2);
    pl(m, 0).hand = {cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5), cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5)};
    CHECK(m.effectiveCost(0, 0) == 2);                                  // the other copy is another card
    pl(m, 0).hand = {cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5)};
    CHECK(m.playCard(0, 1).ok && m.actionsLeft() == 2);                 // played for free
    pl(m, 0).hand = {cr(kMushkaginawa, "Mushkaginawa, the Free", 2, 4, 5), plain(1)};
    CHECK(m.playCard(0, 2).ok && m.actionsLeft() == 0);                 // full price with another card in hand

    // Erlenmeyer, the Calm: the second Spell you play each turn costs 1 less
    Game e = game();
    put(e, 0, 0, cr(kErlenmeyer, "Erlenmeyer, the Calm", 1, 2, 5));
    pl(e, 0).hand = {plainSpell(1, 1), plainSpell(2, 1), plain(5), plainSpell(3, 1)};
    CHECK(e.effectiveCost(0, 0) == 1 && e.effectiveCost(0, 1) == 1);
    CHECK(e.playCard(0, 0).ok && e.actionsLeft() == 1);
    CHECK(e.effectiveCost(0, 0) == 0);                                  // the second Spell
    CHECK(e.effectiveCost(0, 1) == 0);                                  // a Creature with printed cost 0 stays free; it is not reduced below zero
    pl(e, 0).hand = {plain(6), plainSpell(2, 1)};
    CHECK(e.effectiveCost(0, 0) == 0 && e.effectiveCost(0, 1) == 0);
    pl(e, 0).hand = {cr(9690, "Costly", 1, 1, 3), plainSpell(2, 1)};
    CHECK(e.effectiveCost(0, 0) == 1);                                  // only Spells are cheaper
    CHECK(e.playCard(1, 0).ok && e.actionsLeft() == 1);                 // the second Spell cost 0
    pl(e, 0).hand = {plainSpell(4, 1)};
    CHECK(e.effectiveCost(0, 0) == 1);                                  // the third Spell is full price
    Game f = game();                                                    // the opponent's Erlenmeyer does not help me
    put(f, 1, 0, cr(kErlenmeyer, "Erlenmeyer, the Calm", 1, 2, 5));
    pl(f, 0).hand = {plainSpell(1, 1), plainSpell(2, 1)};
    CHECK(f.playCard(0, 0).ok && f.effectiveCost(0, 0) == 1);
}

void activatedCreatures() {
    // Bulkunai, the Leech: "Discard a card >>> Heal 3 damage from Bulkunai. (Limit: Once per turn.)"
    Game g = game();
    put(g, 0, 0, cr(kBulkunai, "Bulkunai, the Leech", 2, 4, 9));
    lane(g, 0, 0).damage = 5;
    CHECK(!g.canActivate(0, false).ok);                                 // no card to discard
    pl(g, 0).hand = {plain(1), plain(2)};
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.activate(0, false).ok);
    CHECK(g.player(0).lanes[0].damage == 2);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Discard);
    CHECK(g.chooseDiscard(0).ok && g.player(0).discard.size() == 1 && g.player(0).hand.size() == 1);
    CHECK(!g.canActivate(0, false).ok && !g.activate(0, false).ok);     // once per turn
    CHECK(!g.player(0).lanes[0].exhausted);                             // it is not a Floop ability

    // Molten Ritualist: "FLOOP >>> Each player with 1 or fewer cards in hand draws a card."
    Game r = game();
    put(r, 0, 0, cr(kRitualist, "Molten Ritualist", 1, 2, 4));
    CHECK(!r.canActivate(0, false).ok);                                 // Floop is not available in the first turn
    Game f = game(true);
    put(f, 0, 0, cr(kRitualist, "Molten Ritualist", 1, 2, 4));
    pl(f, 0).hand = {plain(1)};
    pl(f, 1).hand = {plain(2), plain(3)};
    CHECK(f.canActivate(0, false).ok && f.activate(0, false).ok);
    CHECK(f.player(0).hand.size() == 2 && f.player(1).hand.size() == 2);   // only the player with 1 or fewer cards drew
    CHECK(f.player(0).lanes[0].exhausted && !f.canActivate(0, false).ok);
    Game both = game(true);
    put(both, 0, 0, cr(kRitualist, "Molten Ritualist", 1, 2, 4));
    CHECK(both.activate(0, false).ok && both.player(0).hand.size() == 1 && both.player(1).hand.size() == 1);   // both hands were empty

    // Lava Lamprey Eels: "Discard a card >>> Burn target Creature."
    Game l = game();
    put(l, 0, 0, cr(kLamprey, "Lava Lamprey Eels", 1, 1, 7));
    put(l, 1, 1, plain(1));
    CHECK(!l.canActivate(0, false).ok);                                 // empty hand
    pl(l, 0).hand = {plain(2), plain(3), plain(4)};
    CHECK(l.activateSpecs(0, false).size() == 1 && l.activateSpecs(0, false)[0].kind == TargetKind::AnyCreature);
    CHECK(!l.activate(0, false).ok);                                    // it needs a target
    CHECK(l.activate(0, false, at(1, 1)).ok);
    CHECK(burn(l, 1, 1) == 1);
    CHECK(l.pendingChoice() && l.pendingChoice()->kind == PendingChoice::Kind::Discard && l.chooseDiscard(0).ok);
    CHECK(l.canActivate(0, false).ok && l.activate(0, false, at(1, 1)).ok && l.chooseDiscard(0).ok);   // no limit, no Floop
    CHECK(burn(l, 1, 1) == 2 && l.player(0).discard.size() == 2 && l.player(0).hand.size() == 1);
    Game ownBurn = game();                                              // "target Creature": one of mine can be burned too
    put(ownBurn, 0, 0, cr(kLamprey, "Lava Lamprey Eels", 1, 1, 7));
    pl(ownBurn, 0).hand = {plain(2)};
    CHECK(ownBurn.activate(0, false, at(0, 0)).ok && burn(ownBurn, 0, 0) == 1);
    // the burn damages at the start of its owner's turn (shared engine rule)
    Game turn = game();
    put(turn, 1, 0, plain(1, 1, 9));
    ScriptAccess(turn).burn(1, 0, 2, 0);
    CHECK(turn.endTurn().ok);
    CHECK(turn.player(1).lanes[0].damage == 2 + 2);   // 1 at once per token (rulebook) + 1 per token at the start of its owner's turn

    // Surprised Shearer: "FLOOP >>> Deal 2 damage to another Creature. The controller of that Creature draws a card."
    Game s = game(true);
    put(s, 0, 0, cr(kShearer, "Surprised Shearer", 1, 1, 5));
    CHECK(!s.canActivate(0, false).ok);                                 // there is no other Creature
    put(s, 1, 1, plain(1, 1, 6));
    const std::size_t deckB = pl(s, 1).deck.size();
    CHECK(s.activate(0, false).ok);                                     // a single candidate is taken for the player
    CHECK(s.player(1).lanes[1].damage == 2 && s.player(1).hand.size() == 1 && pl(s, 1).deck.size() == deckB - 1);
    CHECK(s.player(0).lanes[0].damage == 0 && s.player(0).lanes[0].exhausted);
    Game two = game(true);
    put(two, 0, 0, cr(kShearer, "Surprised Shearer", 1, 1, 5));
    put(two, 0, 1, plain(2, 1, 6));
    put(two, 1, 2, plain(3, 1, 6));
    CHECK(two.activate(0, false).ok && isPick(two, 0) && options(two) == 2);   // its own card is not among the options
    CHECK(option(two, "Shearer") < 0);
    CHECK(pickLabel(two, "Plain2"));                                    // its own Creature: damaged, and its controller draws
    CHECK(two.player(0).lanes[1].damage == 2 && two.player(0).hand.size() == 1 && two.player(1).hand.empty());
    Game kill = game(true);                                             // the controller draws even when the Creature dies
    put(kill, 0, 0, cr(kShearer, "Surprised Shearer", 1, 1, 5));
    put(kill, 1, 1, plain(1, 1, 2));
    CHECK(kill.activate(0, false).ok && !kill.player(1).lanes[1].creature && kill.player(1).hand.size() == 1);
    Game botShear = game(true);                                         // the bot only uses it when it kills
    put(botShear, 0, 0, cr(kShearer, "Surprised Shearer", 1, 1, 5));
    put(botShear, 1, 1, plain(1, 1, 9));
    CHECK(!botTryPlay(botShear, 0) || botShear.player(1).lanes[1].damage == 0);

    // Temple of the Torch: "FLOOP >>> Burn a Creature in this Lane. Burn it again if you have 1 or fewer cards in hand."
    Game t = game(true);
    putBuilding(t, 0, 0, bld(kTemple, "Temple of the Torch", 1));
    CHECK(!t.canActivate(0, true).ok);                                  // no Creature in the Lane
    put(t, 1, 0, plain(1, 1, 9));
    pl(t, 0).hand = {plain(2)};
    CHECK(t.canActivate(0, true).ok && t.activate(0, true).ok);
    CHECK(burn(t, 1, 0) == 2);                                          // 1 card in hand: burned twice
    CHECK(!t.canActivate(0, true).ok);                                  // Floop: once
    Game u = game(true);
    putBuilding(u, 0, 0, bld(kTemple, "Temple of the Torch", 1));
    put(u, 1, 0, plain(1, 1, 9));
    pl(u, 0).hand = {plain(2), plain(3)};
    CHECK(u.activate(0, true).ok && burn(u, 1, 0) == 1);                // 2 cards: once
    Game v = game(true);                                                // both Creatures of the Lane can be chosen
    putBuilding(v, 0, 1, bld(kTemple, "Temple of the Torch", 1));
    put(v, 0, 1, plain(1, 1, 9));
    put(v, 1, 1, plain(2, 1, 9));
    put(v, 1, 0, plain(3, 1, 9));                                       // another Lane: not a candidate
    CHECK(v.activate(1, true).ok && isPick(v, 0) && options(v) == 2);
    CHECK(pickLabel(v, "Plain2"));
    CHECK(burn(v, 1, 1) == 2 && burn(v, 0, 1) == 0 && burn(v, 1, 0) == 0);   // empty hand: twice
    Game w = game(true);                                                // only my own Creature in the Lane: it is burned (mandatory)
    putBuilding(w, 0, 0, bld(kTemple, "Temple of the Torch", 1));
    put(w, 0, 0, plain(1, 1, 9));
    pl(w, 0).hand = {plain(2), plain(3)};
    CHECK(w.activate(0, true).ok && burn(w, 0, 0) == 1);
}

void enterAndLeaveEffects() {
    // Timematron: "When Timematron enters play, discard 2 cards. When Timematron leaves play, draw 2 cards."
    Game g = game();
    pl(g, 0).hand = {cr(kTimematron, "Timematron", 1, 2, 4), plain(1), plain(2), plain(3)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::Discard && g.pendingChoice()->count == 2);
    CHECK(g.chooseDiscard(0).ok && g.chooseDiscard(0).ok);
    CHECK(g.player(0).hand.size() == 1 && g.player(0).discard.size() == 2 && !g.pendingChoice());
    const std::size_t deck = pl(g, 0).deck.size();
    ScriptAccess(g).destroyCreature(0, 0);                              // destroyed: draws 2
    CHECK(g.player(0).hand.size() == 3 && pl(g, 0).deck.size() == deck - 2);
    Game rep = game();                                                  // replaced: it leaves play too
    put(rep, 0, 0, cr(kTimematron, "Timematron", 1, 2, 4));
    pl(rep, 0).hand = {plain(7)};
    CHECK(rep.playCard(0, 0).ok && rep.player(0).hand.size() == 2);
    Game back = game();                                                 // returned to hand: leaves play
    put(back, 0, 0, cr(kTimematron, "Timematron", 1, 2, 4));
    ScriptAccess(back).returnToHand(0, 0);
    CHECK(back.player(0).hand.size() == 3);                             // itself + 2 drawn
    Game few = game();                                                  // fewer than 2 cards to discard
    pl(few, 0).hand = {cr(kTimematron, "Timematron", 1, 2, 4), plain(1)};
    CHECK(few.playCard(0, 0).ok && few.pendingChoice() && few.pendingChoice()->count == 1);

    // Wasteland Wizard: "When Wasteland Wizard enters play, discard a card."
    Game w = game();
    pl(w, 0).hand = {cr(kWizard, "Wasteland Wizard", 0, 2, 5), plain(1), plain(2)};
    CHECK(w.playCard(0, 0).ok && w.pendingChoice() && w.pendingChoice()->kind == PendingChoice::Kind::Discard);
    CHECK(w.chooseDiscard(1).ok && w.player(0).discard.size() == 1 && w.player(0).discard[0].id == plain(2).id && w.player(0).hand.size() == 1);
    Game w0 = game();
    pl(w0, 0).hand = {cr(kWizard, "Wasteland Wizard", 0, 2, 5)};
    CHECK(w0.playCard(0, 0).ok && !w0.pendingChoice());                 // nothing to discard

    // Fenunchaku, the Renegade: "When Fenunchaku enters play, discard your hand."
    Game f = game();
    pl(f, 0).hand = {cr(kFenunchaku, "Fenunchaku, the Renegade", 2, 4, 10), plain(1), plain(2), plainSpell(3)};
    CHECK(f.playCard(0, 0).ok);
    CHECK(f.player(0).hand.empty() && f.player(0).discard.size() == 3 && f.player(0).lanes[0].creature);
    pl(f, 1).hand = {plain(5)};                                         // only the controller's hand
    CHECK(f.player(1).hand.size() == 1);

    // Eye Viner: "... if you have 3 or more Spells in your discard pile, put 3 [ATTACK] on Eye Viner."
    Game v = game();
    pl(v, 0).discard = {plainSpell(1), plainSpell(2), plain(3), plainSpell(4)};
    pl(v, 0).hand = {cr(kEyeViner, "Eye Viner", 1, 1, 6)};
    CHECK(v.playCard(0, 0).ok && v.player(0).lanes[0].attackTokens == 3 && v.effectiveAttack(0, 0) == 4);
    Game v2 = game();
    pl(v2, 0).discard = {plainSpell(1), plainSpell(2), plain(3), plain(4)};
    pl(v2, 0).hand = {cr(kEyeViner, "Eye Viner", 1, 1, 6)};
    CHECK(v2.playCard(0, 0).ok && v2.player(0).lanes[0].attackTokens == 0);   // only 2 Spells

    // Canopic, the Ceremonial: "When Canopic enters play, put a Spell from your discard pile on top of your deck."
    Game c = game();
    pl(c, 0).discard = {plainSpell(1), plain(2), plainSpell(3)};
    pl(c, 0).hand = {cr(kCanopic, "Canopic, the Ceremonial", 1, 3, 4)};
    const std::size_t cdeck = pl(c, 0).deck.size();
    CHECK(c.playCard(0, 0).ok && isPick(c, 0) && options(c) == 2);      // the two Spells, not the Creature
    CHECK(pickLabel(c, "PlainSpell3"));
    CHECK(pl(c, 0).deck.size() == cdeck + 1 && pl(c, 0).deck.back().id == plainSpell(3).id && pl(c, 0).discard.size() == 2);
    Game c1 = game();                                                   // a single Spell is taken for the player
    pl(c1, 0).discard = {plain(2), plainSpell(3)};
    pl(c1, 0).hand = {cr(kCanopic, "Canopic, the Ceremonial", 1, 3, 4)};
    CHECK(c1.playCard(0, 0).ok && !c1.pendingChoice() && pl(c1, 0).deck.back().id == plainSpell(3).id);
    Game c0 = game();
    pl(c0, 0).discard = {plain(2)};
    pl(c0, 0).hand = {cr(kCanopic, "Canopic, the Ceremonial", 1, 3, 4)};
    CHECK(c0.playCard(0, 0).ok && !c0.pendingChoice());

    // Necromagus: "When Necromagus enters play, each player puts a Creature from their discard pile into their hand."
    Game n = game();
    pl(n, 0).discard = {plain(1), plainSpell(2)};
    pl(n, 1).discard = {plain(3), plain(4), plainSpell(5)};
    pl(n, 0).hand = {cr(kNecromagus, "Necromagus", 1, 1, 7)};
    CHECK(n.playCard(0, 0).ok);
    CHECK(n.player(0).hand.size() == 1 && n.player(0).hand[0].id == plain(1).id);   // the only Creature was taken
    CHECK(isPick(n, 1) && options(n) == 2);                             // the opponent chooses between two Creatures
    CHECK(pickLabel(n, "Plain4"));
    CHECK(n.player(1).hand.size() == 1 && n.player(1).hand[0].id == plain(4).id && n.player(1).discard.size() == 2 && !n.pendingChoice());
    Game n0 = game();
    pl(n0, 0).discard = {plainSpell(2)};
    pl(n0, 0).hand = {cr(kNecromagus, "Necromagus", 1, 1, 7)};
    CHECK(n0.playCard(0, 0).ok && n0.player(0).hand.empty() && !n0.pendingChoice());

    // Bottlebeard, the Cool: "... you may put up to 2 cards with "Potion" in their name into your hand from your discard pile."
    Game b = game();
    pl(b, 0).discard = {potion(1), plainSpell(9), potion(2), potion(3)};
    pl(b, 0).hand = {cr(kBottlebeard, "Bottlebeard, the Cool", 2, 3, 7)};
    CHECK(b.playCard(0, 0).ok && isPick(b, 0) && options(b) == 3 && pickOptional(b));
    CHECK(pickLabel(b, "Test Potion 2"));
    CHECK(isPick(b, 0) && options(b) == 2);                             // a second one
    CHECK(pickLabel(b, "Test Potion 3"));
    CHECK(!b.pendingChoice() && b.player(0).hand.size() == 2 && b.player(0).discard.size() == 2);   // "up to 2": no third
    Game b1 = game();
    pl(b1, 0).discard = {potion(1), potion(2)};
    pl(b1, 0).hand = {cr(kBottlebeard, "Bottlebeard, the Cool", 2, 3, 7)};
    CHECK(b1.playCard(0, 0).ok && pickLabel(b1, "Test Potion 1") && isPick(b1, 0));
    CHECK(applyCommand(b1, Command::decline()).ok && b1.player(0).hand.size() == 1 && !b1.pendingChoice());   // "up to": it may stop after one
    Game b0 = game();
    pl(b0, 0).discard = {plainSpell(9), plain(8)};
    pl(b0, 0).hand = {cr(kBottlebeard, "Bottlebeard, the Cool", 2, 3, 7)};
    CHECK(b0.playCard(0, 0).ok && !b0.pendingChoice() && b0.player(0).hand.empty());   // no Potion in the discard pile
    Game bn = game();
    pl(bn, 0).discard = {potion(1)};
    pl(bn, 0).hand = {cr(kBottlebeard, "Bottlebeard, the Cool", 2, 3, 7)};
    CHECK(bn.playCard(0, 0).ok && isPick(bn, 0) && applyCommand(bn, Command::decline()).ok);   // "you may"
    CHECK(bn.player(0).hand.empty() && bn.player(0).discard.size() == 1);

    // Phialis, the Caretaker: "... you may reveal any Spells from your hand. Target player heals 2 HP for each Spell revealed in this way."
    Game p = game();
    pl(p, 0).hp = 10;
    pl(p, 1).hp = 10;
    pl(p, 0).hand = {cr(kPhialis, "Phialis, the Caretaker", 1, 2, 7), plainSpell(1), plain(2), plainSpell(3)};
    CHECK(p.playCard(0, 0).ok && isPick(p, 0) && options(p) == 2);      // Spells only
    CHECK(pickLabel(p, "PlainSpell1"));
    CHECK(isPick(p, 0) && options(p) == 1);                             // "any": one more
    CHECK(pickLabel(p, "PlainSpell3"));
    CHECK(isPick(p, 0) && options(p) == 2 && option(p, "PV 10") >= 0);  // the target player
    CHECK(p.pick(1).ok);                                                // the opponent heals 4
    CHECK(p.player(1).hp == 14 && p.player(0).hp == 10 && !p.pendingChoice());
    Game p1 = game();
    pl(p1, 0).hp = 10;
    pl(p1, 0).hand = {cr(kPhialis, "Phialis, the Caretaker", 1, 2, 7), plainSpell(1), plainSpell(3)};
    CHECK(p1.playCard(0, 0).ok && pickLabel(p1, "PlainSpell1") && applyCommand(p1, Command::decline()).ok);   // reveals just one
    CHECK(isPick(p1, 0) && p1.pick(0).ok && p1.player(0).hp == 12);
    Game p2 = game();
    pl(p2, 0).hp = 10;
    pl(p2, 0).hand = {cr(kPhialis, "Phialis, the Caretaker", 1, 2, 7), plainSpell(1)};
    CHECK(p2.playCard(0, 0).ok && isPick(p2, 0) && applyCommand(p2, Command::decline()).ok);   // "you may": reveals nothing
    CHECK(!p2.pendingChoice() && p2.player(0).hp == 10);
    Game p3 = game();
    pl(p3, 0).hand = {cr(kPhialis, "Phialis, the Caretaker", 1, 2, 7), plain(2)};
    CHECK(p3.playCard(0, 0).ok && !p3.pendingChoice());                 // no Spell in the hand

    // Spillith, the Crippler: "... discard the top 3 cards of your deck. For each discarded Spell, deal 2 damage to target Creature."
    Game s = game();
    put(s, 1, 0, plain(1, 1, 9));
    put(s, 1, 1, plain(2, 1, 9));
    pl(s, 0).deck = {plain(10), plainSpell(1), plain(11), plainSpell(2)};   // top first: Spell, Creature, Spell
    pl(s, 0).hand = {cr(kSpillith, "Spillith, the Crippler", 1, 3, 5)};
    CHECK(s.playCard(0, 0).ok);
    CHECK(s.player(0).discard.size() == 3 && pl(s, 0).deck.size() == 1);
    CHECK(isPick(s, 0) && options(s) == 3);                             // Spillith itself and the two opposing Creatures
    CHECK(pickLabel(s, "Plain1"));
    CHECK(isPick(s, 0) && pickLabel(s, "Plain2"));                      // a second Spell: a second target
    CHECK(s.player(1).lanes[0].damage == 2 && s.player(1).lanes[1].damage == 2 && !s.pendingChoice());
    Game s2 = game();
    put(s2, 1, 0, plain(1, 1, 9));
    pl(s2, 0).deck = {plain(10), plainSpell(1), plain(11), plain(12)};
    pl(s2, 0).hand = {cr(kSpillith, "Spillith, the Crippler", 1, 3, 5)};
    CHECK(s2.playCard(0, 0).ok && isPick(s2, 0) && pickLabel(s2, "Plain1") && s2.player(1).lanes[0].damage == 2);   // one Spell: one hit
    Game s3 = game();
    put(s3, 1, 0, plain(1, 1, 9));
    pl(s3, 0).deck = {plain(10), plain(11), plain(12)};
    pl(s3, 0).hand = {cr(kSpillith, "Spillith, the Crippler", 1, 3, 5)};
    CHECK(s3.playCard(0, 0).ok && !s3.pendingChoice() && s3.player(1).lanes[0].damage == 0 && s3.player(0).discard.size() == 3);   // no Spell, no damage
    Game s4 = game();
    pl(s4, 0).deck = {plainSpell(1)};                                   // fewer than 3 cards in the deck; the only Creature in play is Spillith itself
    pl(s4, 0).hand = {cr(kSpillith, "Spillith, the Crippler", 1, 3, 5)};
    CHECK(s4.playCard(0, 0).ok && s4.player(0).discard.size() == 1 && s4.player(0).lanes[0].damage == 2);   // the only target left is itself
}

void discardPlays() {
    // Marshuko, the Stalker: "When you discard Marshuko, you may play it for free."
    Game g = game();
    pl(g, 0).hand = {cr(kMarshuko, "Marshuko, the Stalker", 1, 3, 2), plain(1)};
    ScriptAccess(g).discardFromHand(0, 0);
    CHECK(isPick(g, 0) && options(g) == 4 && pickOptional(g));       // a Lane to put it in, or no
    CHECK(g.player(0).discard.size() == 1);
    CHECK(g.pick(2).ok);
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == kMarshuko && g.player(0).discard.empty() && g.actionsLeft() == 2);   // free
    Game d = game();                                                    // declined: it stays discarded
    pl(d, 0).hand = {cr(kMarshuko, "Marshuko, the Stalker", 1, 3, 2)};
    ScriptAccess(d).discardFromHand(0, 0);
    CHECK(applyCommand(d, Command::decline()).ok && d.player(0).discard.size() == 1 && !d.player(0).lanes[0].creature && !d.pendingChoice());
    Game replace = game();                                              // it may replace a ready Creature
    put(replace, 0, 0, plain(1));
    put(replace, 0, 1, plain(2));
    put(replace, 0, 2, plain(3));
    put(replace, 0, 3, plain(4));
    lane(replace, 0, 1).exhausted = true;                               // a tired Creature cannot be replaced
    pl(replace, 0).hand = {cr(kMarshuko, "Marshuko, the Stalker", 1, 3, 2)};
    ScriptAccess(replace).discardFromHand(0, 0);
    CHECK(isPick(replace, 0) && options(replace) == 3 && option(replace, "substitui Plain2") < 0);
    Game frozen = game();                                               // no Lane where it can be played: nothing is offered
    for (int i = 0; i < 4; ++i) lane(frozen, 0, i).frozen = true;
    pl(frozen, 0).hand = {cr(kMarshuko, "Marshuko, the Stalker", 1, 3, 2)};
    ScriptAccess(frozen).discardFromHand(0, 0);
    CHECK(!frozen.pendingChoice() && frozen.player(0).discard.size() == 1);
    Game deckDiscard = game();                                          // also when it is discarded from the top of the deck
    pl(deckDiscard, 0).deck.push_back(cr(kMarshuko, "Marshuko, the Stalker", 1, 3, 2));
    CHECK(ScriptAccess(deckDiscard).discardTop(0) && isPick(deckDiscard, 0) && deckDiscard.pick(0).ok);
    CHECK(deckDiscard.player(0).lanes[0].creature && deckDiscard.player(0).lanes[0].creature->id == kMarshuko && deckDiscard.player(0).discard.empty());
    Game cost = game();                                                 // discarded as the cost of an ability
    put(cost, 0, 0, cr(kBulkunai, "Bulkunai, the Leech", 2, 4, 9));
    pl(cost, 0).hand = {cr(kMarshuko, "Marshuko, the Stalker", 1, 3, 2)};
    CHECK(cost.activate(0, false).ok && cost.chooseDiscard(0).ok && isPick(cost, 0) && cost.pick(1).ok && cost.player(0).lanes[1].creature);

    // Summon Sludge: "Deal 2 damage to each opposing Creature. When you discard Summon Sludge, you may play it for free."
    Game s = game();
    put(s, 0, 0, plain(1, 1, 9));
    put(s, 1, 0, plain(2, 1, 9));
    put(s, 1, 3, plain(3, 1, 9));
    pl(s, 0).hand = {sp(kSludge, "Summon Sludge", 2)};
    CHECK(s.playCard(0, 0).ok && s.actionsLeft() == 0);
    CHECK(s.player(1).lanes[0].damage == 2 && s.player(1).lanes[3].damage == 2 && s.player(0).lanes[0].damage == 0);   // opposing Creatures only
    CHECK(s.player(0).discard.size() == 1);
    Game e = game();                                                    // discarded: may be played for free
    put(e, 1, 0, plain(2, 1, 9));
    pl(e, 0).hand = {sp(kSludge, "Summon Sludge", 2), plain(5)};
    ScriptAccess(e).discardFromHand(0, 0);
    CHECK(isPick(e, 0) && options(e) == 2 && e.pick(0).ok);             // "Sim"
    CHECK(e.player(1).lanes[0].damage == 2 && e.actionsLeft() == 2 && e.player(0).discard.size() == 1);   // free; back in the discard pile afterwards
    Game n = game();                                                    // "Não"
    put(n, 1, 0, plain(2, 1, 9));
    pl(n, 0).hand = {sp(kSludge, "Summon Sludge", 2)};
    ScriptAccess(n).discardFromHand(0, 0);
    CHECK(isPick(n, 0) && n.pick(1).ok && n.player(1).lanes[0].damage == 0 && n.player(0).discard.size() == 1);
    Game w = game();                                                    // an opponent made me discard it: I play it, my opponent's Creatures are hit
    put(w, 0, 0, plain(1, 1, 9));
    put(w, 1, 0, plain(2, 1, 9));
    w.endTurn();                                                        // B's turn
    pl(w, 1).hand.clear();
    pl(w, 0).hand = {sp(kSludge, "Summon Sludge", 2)};
    ScriptAccess(w).discardFromHand(0, 0);
    CHECK(isPick(w, 0) && w.pick(0).ok && w.player(1).lanes[0].damage == 2 && w.player(0).lanes[0].damage == 0);
}

void spellsPeppermint() {
    // Boxing Day: "Put an [ATTACK] on each friendly Creature."
    Game g = game();
    put(g, 0, 0, plain(1));
    put(g, 0, 2, plain(2));
    put(g, 1, 0, plain(3));
    pl(g, 0).hand = {sp(kBoxingDay, "Boxing Day", 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).lanes[0].attackTokens == 1 && g.player(0).lanes[2].attackTokens == 1 && g.player(1).lanes[0].attackTokens == 0);
    Game g0 = game();                                                   // no Creature: it can still be played
    pl(g0, 0).hand = {sp(kBoxingDay, "Boxing Day", 1)};
    CHECK(g0.playCard(0, 0).ok && g0.player(0).discard.size() == 1);

    // Searing Insight: "Burn target Creature. If you have 1 or fewer cards in hand, draw 3 cards."
    Game s = game();
    put(s, 1, 1, plain(1, 1, 9));
    pl(s, 0).hand = {sp(kSearing, "Searing Insight", 1)};
    CHECK(s.targetSpecs(0).size() == 1 && s.targetSpecs(0)[0].kind == TargetKind::AnyCreature);
    CHECK(!s.playCard(0, 0).ok);                                        // a target is required
    CHECK(s.playCard(0, 0, at(1, 1)).ok);
    CHECK(burn(s, 1, 1) == 1 && s.player(0).hand.size() == 3);          // 0 cards left: draws 3
    Game s2 = game();
    put(s2, 1, 1, plain(1, 1, 9));
    pl(s2, 0).hand = {sp(kSearing, "Searing Insight", 1), plain(2), plain(3)};
    CHECK(s2.playCard(0, 0, at(1, 1)).ok && burn(s2, 1, 1) == 1 && s2.player(0).hand.size() == 2);   // 2 cards left: no draw
    Game s3 = game();
    put(s3, 1, 1, plain(1, 1, 9));
    pl(s3, 0).hand = {sp(kSearing, "Searing Insight", 1), plain(2)};
    CHECK(s3.playCard(0, 0, at(1, 1)).ok && s3.player(0).hand.size() == 4);   // 1 card left counts

    // Incinerate: "Deal 2 damage to target Creature. If you have 1 or fewer cards in hand, deal 5 damage instead."
    Game i = game();
    put(i, 1, 0, plain(1, 1, 9));
    pl(i, 0).hand = {sp(kIncinerate, "Incinerate", 1)};
    CHECK(i.playCard(0, 0, at(1, 0)).ok && i.player(1).lanes[0].damage == 5);
    Game i2 = game();
    put(i2, 1, 0, plain(1, 1, 9));
    pl(i2, 0).hand = {sp(kIncinerate, "Incinerate", 1), plain(2), plain(3)};
    CHECK(i2.playCard(0, 0, at(1, 0)).ok && i2.player(1).lanes[0].damage == 2);
    Game i3 = game();
    put(i3, 1, 0, plain(1, 1, 9));
    pl(i3, 0).hand = {sp(kIncinerate, "Incinerate", 1), plain(2)};
    CHECK(i3.playCard(0, 0, at(1, 0)).ok && i3.player(1).lanes[0].damage == 5);   // 1 card left
    Game i4 = game();
    put(i4, 1, 0, plain(1, 1, 4));
    pl(i4, 0).hand = {sp(kIncinerate, "Incinerate", 1)};
    CHECK(i4.playCard(0, 0, at(1, 0)).ok && !i4.player(1).lanes[0].creature);   // 5 damage destroys it

    // Triple Threat: "Put 3 [ATTACK] on target Creature. Discard a card."
    Game t = game();
    put(t, 0, 0, plain(1, 1, 6));
    pl(t, 0).hand = {sp(kTripleThreat, "Triple Threat", 1), plain(2), plain(3)};
    CHECK(t.playCard(0, 0, at(0, 0)).ok);
    CHECK(t.player(0).lanes[0].attackTokens == 3 && t.effectiveAttack(0, 0) == 4);
    CHECK(t.pendingChoice() && t.pendingChoice()->kind == PendingChoice::Kind::Discard && t.chooseDiscard(1).ok);
    CHECK(t.player(0).hand.size() == 1 && t.player(0).discard.size() == 2);
    Game t0 = game();                                                   // empty hand: nothing to discard, the tokens still land
    put(t0, 1, 0, plain(1, 1, 6));
    pl(t0, 0).hand = {sp(kTripleThreat, "Triple Threat", 1)};
    CHECK(t0.playCard(0, 0, at(1, 0)).ok && t0.player(1).lanes[0].attackTokens == 3 && !t0.pendingChoice());

    // Brilliant Flare: "Draw 5 cards. At end of turn, discard all but 1 card."
    Game f = game();
    pl(f, 0).hand = {sp(kFlare, "Brilliant Flare", 1)};
    CHECK(f.playCard(0, 0).ok && f.player(0).hand.size() == 5);
    CHECK(f.endTurn().ok);
    CHECK(isPick(f, 0) && options(f) == 5 && f.activePlayer() == 0);   // the turn waits for the choice
    CHECK(f.pick(2).ok);
    CHECK(f.player(0).hand.size() == 1 && f.player(0).discard.size() == 5 && f.activePlayer() == 1);   // the Spell and 4 cards
    Game f2 = game();                                                   // 1 card in hand at the end of turn: nothing to discard
    pl(f2, 0).hand = {sp(kFlare, "Brilliant Flare", 1)};
    CHECK(f2.playCard(0, 0).ok);
    pl(f2, 0).hand = {plain(1)};
    CHECK(f2.endTurn().ok && !f2.pendingChoice() && f2.activePlayer() == 1);
    Game f3 = game();                                                   // two Flares: one decision
    pl(f3, 0).hand = {sp(kFlare, "Brilliant Flare", 0), sp(kFlare, "Brilliant Flare", 0)};
    CHECK(f3.playCard(0, 0).ok && f3.playCard(0, 0).ok && f3.endTurn().ok);
    CHECK(isPick(f3, 0) && f3.pick(0).ok && !f3.pendingChoice() && f3.player(0).hand.size() == 1);
    Game f4 = game();                                                   // the effect is only for that turn's end
    pl(f4, 0).hand = {sp(kFlare, "Brilliant Flare", 1)};
    CHECK(f4.playCard(0, 0).ok && f4.endTurn().ok && f4.pick(0).ok && f4.activePlayer() == 1);
    pl(f4, 1).hand = {plain(1), plain(2), plain(3)};
    CHECK(f4.endTurn().ok && f4.activePlayer() == 0 && f4.player(1).hand.size() == 3 && !f4.pendingChoice());   // B keeps every card: the Flare was only for A's turn

    // Trial by Fire: "Reveal the top 2 cards of your deck. Discard 1 and play the other for free. If you have 1 or fewer cards in hand, you may put the discarded card into your hand instead."
    Game r = game();
    pl(r, 0).deck = {plain(20), plain(21), plain(22)};                  // top: Plain22, then Plain21
    pl(r, 0).hand = {sp(kTrial, "Trial by Fire", 1), plain(1), plain(2)};
    CHECK(r.playCard(0, 0).ok && isPick(r, 0) && options(r) == 2);
    CHECK(pickLabel(r, "Plain21"));                                     // discard the second card; the top one is played
    CHECK(r.pendingChoice() && r.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && r.pendingChoice()->mandatory);
    CHECK(r.pendingChoice()->revealed && r.pendingChoice()->revealed->id == plain(22).id);
    CHECK(r.playRevealed(1, {}).ok);
    CHECK(r.player(0).lanes[1].creature && r.player(0).lanes[1].creature->id == plain(22).id && r.player(0).deck.size() == 1 && r.player(0).hand.size() == 2);
    CHECK(r.player(0).discard.size() == 2 && r.player(0).discard.back().id == plain(21).id);   // the Spell and the discarded card
    Game r2 = game();                                                   // 1 or fewer cards in hand: the discarded one may go to the hand instead
    pl(r2, 0).deck = {plain(20), plain(21), plain(22)};
    pl(r2, 0).hand = {sp(kTrial, "Trial by Fire", 1)};
    CHECK(r2.playCard(0, 0).ok && pickLabel(r2, "Plain22"));            // discard the top card
    CHECK(isPick(r2, 0) && option(r2, "Colocar na mão") == 0 && option(r2, "Descartar") == 1);
    CHECK(r2.pick(0).ok);
    CHECK(r2.player(0).hand.size() == 1 && r2.player(0).hand[0].id == plain(22).id && r2.player(0).discard.size() == 1);
    CHECK(r2.pendingChoice() && r2.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && r2.pendingChoice()->revealed->id == plain(21).id);   // the other one is played
    CHECK(r2.playRevealed(0, {}).ok && r2.player(0).lanes[0].creature->id == plain(21).id);
    Game r3 = game();                                                   // ... or it is discarded as usual
    pl(r3, 0).deck = {plain(20), plain(21)};
    pl(r3, 0).hand = {sp(kTrial, "Trial by Fire", 1), plain(1)};
    CHECK(r3.playCard(0, 0).ok && pickLabel(r3, "Plain20") && isPick(r3, 0) && r3.pick(1).ok);
    CHECK(r3.player(0).discard.size() == 2 && r3.player(0).hand.size() == 1 && r3.pendingChoice() && r3.playRevealed(2, {}).ok);
    Game r4 = game();                                                   // a Spell revealed and played for free; targets asked
    put(r4, 1, 0, plain(1, 1, 9));
    pl(r4, 0).deck = {plain(20), sp(kIncinerate, "Incinerate", 1)};
    pl(r4, 0).hand = {sp(kTrial, "Trial by Fire", 1), plain(2), plain(3)};
    CHECK(r4.playCard(0, 0).ok && pickLabel(r4, "Plain20"));
    CHECK(r4.pendingChoice() && r4.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && r4.playRevealed(-1, {at(1, 0)}).ok);
    CHECK(r4.player(1).lanes[0].damage == 2 && r4.actionsLeft() == 1);  // Incinerate was free (2 cards left in hand: 2 damage)
    Game r5 = game();                                                   // a single card in the deck is the one discarded
    pl(r5, 0).deck = {plain(20)};
    pl(r5, 0).hand = {sp(kTrial, "Trial by Fire", 1), plain(2), plain(3)};
    CHECK(r5.playCard(0, 0).ok && r5.player(0).deck.empty() && r5.player(0).discard.size() == 2 && !r5.pendingChoice());
    Game r6 = game();
    pl(r6, 0).deck.clear();
    pl(r6, 0).hand = {sp(kTrial, "Trial by Fire", 1)};
    CHECK(r6.playCard(0, 0).ok && !r6.pendingChoice());
}

void spellsMagicMan() {
    // Bladespire Maelstrom: "Remove all non-damage tokens from Creatures, Landscapes, and players. Then deal 2 damage to target Creature for each token removed."
    Game g = game();
    put(g, 0, 0, plain(1, 1, 30));
    put(g, 1, 0, plain(2, 1, 30));
    lane(g, 0, 0).attackTokens = 2;
    lane(g, 0, 0).damage = 2;
    lane(g, 0, 0).tags["burn"] = 1;
    lane(g, 1, 0).attackTokens = 1;
    lane(g, 1, 0).tags["burn"] = 2;
    lane(g, 1, 0).tags["_oculto"] = 7;                                  // hidden tags are not tokens
    lane(g, 0, 1).frozen = true;
    lane(g, 1, 2).frozen = true;
    lane(g, 0, 3).landscapeTags["marcador"] = 2;
    pl(g, 0).tags["ficha"] = 1;
    pl(g, 1).tags["_oculto"] = 4;
    pl(g, 0).hand = {sp(kBladespire, "Bladespire Maelstrom", 1)};
    CHECK(!g.playCard(0, 0).ok);                                        // it needs a target
    CHECK(g.playCard(0, 0, at(1, 0)).ok);
    // tokens: 2 attack + 1 burn + 1 attack + 2 burn + 2 frozen + 2 landscape + 1 player = 11 -> 22 damage
    CHECK(g.player(1).lanes[0].damage == 22);
    CHECK(g.player(0).lanes[0].attackTokens == 0 && g.player(1).lanes[0].attackTokens == 0 && burn(g, 0, 0) == 0 && burn(g, 1, 0) == 0);
    CHECK(!g.player(0).lanes[1].frozen && !g.player(1).lanes[2].frozen && g.player(0).lanes[3].landscapeTags.empty() && g.player(0).tags.count("ficha") == 0);
    CHECK(g.player(0).lanes[0].damage == 2);                            // damage tokens stay
    CHECK(lane(g, 1, 0).tags["_oculto"] == 7 && pl(g, 1).tags["_oculto"] == 4);
    Game g2 = game();                                                   // no token: no damage
    put(g2, 1, 0, plain(2, 1, 30));
    pl(g2, 0).hand = {sp(kBladespire, "Bladespire Maelstrom", 1)};
    CHECK(g2.playCard(0, 0, at(1, 0)).ok && g2.player(1).lanes[0].damage == 0);
    Game g3 = game();                                                   // the target's own tokens are removed first, and count
    put(g3, 1, 0, plain(2, 1, 30));
    lane(g3, 1, 0).attackTokens = 3;
    pl(g3, 0).hand = {sp(kBladespire, "Bladespire Maelstrom", 1)};
    CHECK(g3.playCard(0, 0, at(1, 0)).ok && g3.player(1).lanes[0].damage == 6 && g3.player(1).lanes[0].attackTokens == 0);

    // Bull Sigil: "Put an [ATTACK] on target Creature. If the Creature has 2 or more [ATTACK] on it, you may draw a card."
    Game b = game();
    put(b, 0, 0, plain(1));
    pl(b, 0).hand = {sp(kBullSigil, "Bull Sigil", 0), sp(kBullSigil, "Bull Sigil", 0), sp(kBullSigil, "Bull Sigil", 0)};
    CHECK(b.playCard(0, 0, at(0, 0)).ok && b.player(0).lanes[0].attackTokens == 1 && !b.pendingChoice());   // 1 token: no draw
    CHECK(b.playCard(0, 0, at(0, 0)).ok && b.player(0).lanes[0].attackTokens == 2);
    CHECK(isPick(b, 0) && option(b, "Sim") == 0);
    CHECK(b.pick(0).ok && b.player(0).hand.size() == 2);                // drew a card (1 Sigil left + the new card)
    CHECK(b.playCard(0, 0, at(0, 0)).ok && isPick(b, 0) && b.pick(1).ok && b.player(0).hand.size() == 1);   // "you may": declined
    Game b2 = game();                                                   // the opposing Creature can be the target
    put(b2, 1, 0, plain(1));
    lane(b2, 1, 0).attackTokens = 1;
    pl(b2, 0).hand = {sp(kBullSigil, "Bull Sigil", 0)};
    CHECK(b2.playCard(0, 0, at(1, 0)).ok && b2.player(1).lanes[0].attackTokens == 2 && isPick(b2, 0));

    // Infernal Spade: "Deal 1 damage to target Creature for each Spell in your discard pile."
    Game s = game();
    put(s, 1, 0, plain(1, 1, 20));
    pl(s, 0).discard = {plainSpell(1), plain(2), plainSpell(3), plainSpell(4)};
    pl(s, 0).hand = {sp(kInfernalSpade, "Infernal Spade", 1)};
    CHECK(s.playCard(0, 0, at(1, 0)).ok && s.player(1).lanes[0].damage == 3);   // the Spade itself is not in the pile yet
    CHECK(spellsInPile(s.player(0).discard) == 4);
    Game s0 = game();
    put(s0, 1, 0, plain(1, 1, 20));
    pl(s0, 0).hand = {sp(kInfernalSpade, "Infernal Spade", 1)};
    CHECK(s0.playCard(0, 0, at(1, 0)).ok && s0.player(1).lanes[0].damage == 0);

    // Math Potion: "Draw 3 cards, then put 1 card from your hand on top of your deck."
    Game m = game();
    pl(m, 0).deck = {plain(30), plain(31), plain(32), plain(33)};      // top: Plain33
    pl(m, 0).hand = {sp(kMathPotion, "Math Potion", 1)};
    CHECK(m.playCard(0, 0).ok && isPick(m, 0) && options(m) == 3);
    CHECK(pl(m, 0).deck.size() == 1 && m.player(0).hand.size() == 3);
    CHECK(pickLabel(m, "Plain32"));
    CHECK(m.player(0).hand.size() == 2 && pl(m, 0).deck.size() == 2 && pl(m, 0).deck.back().id == plain(32).id);   // it is the next card
    Game m0 = game();                                                   // not enough cards: draws what it can
    pl(m0, 0).deck = {plain(30)};
    pl(m0, 0).hand = {sp(kMathPotion, "Math Potion", 1)};
    CHECK(m0.playCard(0, 0).ok && !m0.pendingChoice() && m0.player(0).hand.empty() && pl(m0, 0).deck.size() == 1);   // the single card goes back: 1 option, taken for the player
    Game m1 = game();
    pl(m1, 0).deck.clear();
    pl(m1, 0).hand = {sp(kMathPotion, "Math Potion", 1)};
    CHECK(m1.playCard(0, 0).ok && !m1.pendingChoice());

    // Yolked Potion: "Heal 2 damage from target Creature and put 2 [ATTACK] on it. Then, if that Creature has at least 5 ATK, draw a card."
    Game y = game();
    put(y, 0, 0, plain(1, 3, 9));
    lane(y, 0, 0).damage = 4;
    pl(y, 0).hand = {sp(kYolked, "Yolked Potion", 1)};
    CHECK(y.playCard(0, 0, at(0, 0)).ok);
    CHECK(y.player(0).lanes[0].damage == 2 && y.player(0).lanes[0].attackTokens == 2 && y.effectiveAttack(0, 0) == 5);
    CHECK(y.player(0).hand.size() == 1);                                // ATK 5: draws
    Game y2 = game();
    put(y2, 0, 0, plain(1, 2, 9));
    pl(y2, 0).hand = {sp(kYolked, "Yolked Potion", 1)};
    CHECK(y2.playCard(0, 0, at(0, 0)).ok && y2.effectiveAttack(0, 0) == 4 && y2.player(0).hand.empty());   // ATK 4: no card
    Game y3 = game();                                                   // the opposing Creature may be the target
    put(y3, 1, 0, plain(1, 4, 9));
    lane(y3, 1, 0).damage = 1;
    pl(y3, 0).hand = {sp(kYolked, "Yolked Potion", 1)};
    CHECK(y3.playCard(0, 0, at(1, 0)).ok && y3.player(1).lanes[0].damage == 0 && y3.player(1).lanes[0].attackTokens == 2 && y3.player(0).hand.size() == 1);

    // Sword Horn: "Put an [ATTACK] on target Creature. Do this again for every 2 Spells in your discard pile."
    Game h = game();
    put(h, 0, 0, plain(1));
    pl(h, 0).discard = {plainSpell(1), plainSpell(2), plainSpell(3), plainSpell(4), plainSpell(5), plain(6)};
    pl(h, 0).hand = {sp(kSwordHorn, "Sword Horn", 1)};
    CHECK(h.playCard(0, 0, at(0, 0)).ok && h.player(0).lanes[0].attackTokens == 3);   // 1 + 5/2
    Game h1 = game();
    put(h1, 0, 0, plain(1));
    pl(h1, 0).discard = {plainSpell(1), plain(6)};
    pl(h1, 0).hand = {sp(kSwordHorn, "Sword Horn", 1)};
    CHECK(h1.playCard(0, 0, at(0, 0)).ok && h1.player(0).lanes[0].attackTokens == 1);

    // Vial of Vengeance: "Move all damage from one of your Creatures onto target opposing Creature. Then return your Creature to your hand."
    Game v = game();
    put(v, 0, 1, plain(1, 1, 9));
    put(v, 1, 1, plain(2, 1, 6));
    lane(v, 0, 1).damage = 4;
    lane(v, 1, 1).damage = 1;
    pl(v, 0).hand = {sp(kVial, "Vial of Vengeance", 1)};
    CHECK(v.targetSpecs(0).size() == 2 && v.targetSpecs(0)[0].kind == TargetKind::FriendlyCreature && v.targetSpecs(0)[1].kind == TargetKind::OpposingCreature);
    CHECK(!v.playCardWithTargets(0, 0, {at(1, 1), at(1, 1)}).ok);       // the first must be mine
    CHECK(v.playCardWithTargets(0, 0, {at(0, 1), at(1, 1)}).ok);
    CHECK(v.player(1).lanes[1].creature && v.player(1).lanes[1].damage == 5);   // 1 + 4: not enough to destroy DEF 6
    Game v2 = game();
    put(v2, 0, 1, plain(1, 1, 9));
    put(v2, 1, 1, plain(2, 1, 9));
    lane(v2, 0, 1).damage = 4;
    lane(v2, 1, 1).damage = 1;
    pl(v2, 0).hand = {sp(kVial, "Vial of Vengeance", 1)};
    CHECK(v2.playCardWithTargets(0, 0, {at(0, 1), at(1, 1)}).ok);
    CHECK(v2.player(1).lanes[1].damage == 5 && !v2.player(0).lanes[1].creature);
    CHECK(v2.player(0).hand.size() == 1 && v2.player(0).hand[0].id == plain(1).id);   // back in the hand with no damage
    Game v3 = game();                                                   // 5 damage on a DEF 3 Creature destroys it
    put(v3, 0, 1, plain(1, 1, 9));
    put(v3, 1, 1, plain(2, 1, 3));
    lane(v3, 0, 1).damage = 5;
    pl(v3, 0).hand = {sp(kVial, "Vial of Vengeance", 1)};
    CHECK(v3.playCardWithTargets(0, 0, {at(0, 1), at(1, 1)}).ok && !v3.player(1).lanes[1].creature && v3.player(1).discard.size() == 1);
    Game v4 = game();                                                   // no damage to move: the Creature still returns
    put(v4, 0, 1, plain(1, 1, 9));
    put(v4, 1, 1, plain(2, 1, 9));
    pl(v4, 0).hand = {sp(kVial, "Vial of Vengeance", 1)};
    CHECK(v4.playCardWithTargets(0, 0, {at(0, 1), at(1, 1)}).ok && v4.player(1).lanes[1].damage == 0 && !v4.player(0).lanes[1].creature && v4.player(0).hand.size() == 1);
    Game v5 = game();                                                   // without a Creature of mine, or without an opposing one, it cannot be played
    put(v5, 1, 1, plain(2, 1, 9));
    pl(v5, 0).hand = {sp(kVial, "Vial of Vengeance", 1)};
    CHECK(!v5.canPlay(0, 0).ok);

    // Heart Potion: "Heal 5 damage from target Creature or have target player heal 5 HP. Then, if that Creature has no damage or that player is at max HP, draw a card."
    Game hp = game();
    put(hp, 0, 0, plain(1, 1, 12));
    lane(hp, 0, 0).damage = 7;
    pl(hp, 0).hand = {sp(kHeartPotion, "Heart Potion", 1)};
    CHECK(hp.targetSpecs(0).size() == 1 && hp.targetSpecs(0)[0].kind == TargetKind::CreatureOrPlayer);
    CHECK(hp.playCard(0, 0, at(0, 0)).ok && hp.player(0).lanes[0].damage == 2 && hp.player(0).hand.empty());   // still damaged: no card
    Game hp2 = game();
    put(hp2, 0, 0, plain(1, 1, 12));
    lane(hp2, 0, 0).damage = 3;
    pl(hp2, 0).hand = {sp(kHeartPotion, "Heart Potion", 1)};
    CHECK(hp2.playCard(0, 0, at(0, 0)).ok && hp2.player(0).lanes[0].damage == 0 && hp2.player(0).hand.size() == 1);   // no damage left: draws
    Game hp3 = game();
    pl(hp3, 0).hp = 20;
    pl(hp3, 0).hand = {sp(kHeartPotion, "Heart Potion", 1)};
    CHECK(hp3.playCard(0, 0, playerTarget(0)).ok && hp3.player(0).hp == 25 && hp3.player(0).hand.size() == 1);   // reaches max HP: draws
    Game hp4 = game();
    pl(hp4, 0).hp = 10;
    pl(hp4, 0).hand = {sp(kHeartPotion, "Heart Potion", 1)};
    CHECK(hp4.playCard(0, 0, playerTarget(0)).ok && hp4.player(0).hp == 15 && hp4.player(0).hand.empty());
    Game hp5 = game();                                                  // any player: the opponent at max HP still makes me draw
    pl(hp5, 0).hand = {sp(kHeartPotion, "Heart Potion", 1)};
    CHECK(hp5.playCard(0, 0, playerTarget(1)).ok && hp5.player(1).hp == 25 && hp5.player(0).hand.size() == 1);

    // Crystal Ball: "Name a card and reveal the top card of your deck. If it is the named card, play it for free."
    Game c = game();
    pl(c, 0).deck = {plain(40), plain(41)};                             // top: Plain41
    pl(c, 0).hand = {sp(kCrystalBall, "Crystal Ball", 0)};
    CHECK(c.playCard(0, 0).ok && isPick(c, 0) && options(c) == 2 && option(c, "Plain40") >= 0);
    CHECK(pickLabel(c, "Plain41"));
    CHECK(c.pendingChoice() && c.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && c.pendingChoice()->mandatory);
    CHECK(c.playRevealed(2, {}).ok && c.player(0).lanes[2].creature && c.player(0).lanes[2].creature->id == plain(41).id && c.actionsLeft() == 2);
    Game c2 = game();                                                   // a wrong name: the card stays on top
    pl(c2, 0).deck = {plain(40), plain(41)};
    pl(c2, 0).hand = {sp(kCrystalBall, "Crystal Ball", 0)};
    CHECK(c2.playCard(0, 0).ok && pickLabel(c2, "Plain40") && !c2.pendingChoice() && c2.player(0).deck.size() == 2 && c2.player(0).deck.back().id == plain(41).id);
    Game c3 = game();
    pl(c3, 0).deck.clear();
    pl(c3, 0).hand = {sp(kCrystalBall, "Crystal Ball", 0)};
    CHECK(c3.playCard(0, 0).ok && !c3.pendingChoice());
    Game c4 = game();                                                   // the named card is a Spell: it is cast for free with its targets
    put(c4, 1, 0, plain(1, 1, 9));
    pl(c4, 0).deck = {sp(kIncinerate, "Incinerate", 1)};
    pl(c4, 0).hand = {sp(kCrystalBall, "Crystal Ball", 0), plain(2), plain(3)};
    CHECK(c4.playCard(0, 0).ok && pickLabel(c4, "Incinerate") && c4.playRevealed(-1, {at(1, 0)}).ok && c4.player(1).lanes[0].damage == 2);

    // Spellstorm: "Deal 2 damage to each opposing Creature. Discard the top 3 cards of your deck and gain 1 action for each Spell discarded."
    Game w = game();
    put(w, 0, 0, plain(1, 1, 9));
    put(w, 1, 0, plain(2, 1, 9));
    put(w, 1, 2, plain(3, 1, 9));
    pl(w, 0).deck = {plain(10), plainSpell(1), plain(11), plainSpell(2)};   // top first: Spell, Creature, Spell
    pl(w, 0).hand = {sp(kSpellstorm, "Spellstorm", 2)};
    CHECK(w.playCard(0, 0).ok);
    CHECK(w.player(1).lanes[0].damage == 2 && w.player(1).lanes[2].damage == 2 && w.player(0).lanes[0].damage == 0);
    CHECK(w.player(0).discard.size() == 4 && pl(w, 0).deck.size() == 1);   // the Spell itself and 3 cards
    CHECK(w.actionsLeft() == 2);                                        // 2 - 2 (cost) + 2 Spells
    Game w2 = game();
    pl(w2, 0).deck = {plain(10), plain(11)};                            // fewer than 3 cards, no Spell
    pl(w2, 0).hand = {sp(kSpellstorm, "Spellstorm", 2)};
    CHECK(w2.playCard(0, 0).ok && w2.player(0).discard.size() == 3 && w2.actionsLeft() == 0);
}

void reactions() {
    // Phoenix Talisman: "When a friendly Creature is destroyed this turn, return it to its owner's hand."
    Game g = game();
    put(g, 0, 0, plain(1));
    put(g, 0, 1, plain(2));
    put(g, 1, 0, plain(3));
    pl(g, 0).hand = {sp(kTalisman, "Phoenix Talisman", 0)};
    CHECK(g.playCard(0, 0).ok);
    ScriptAccess(g).destroyCreature(0, 0);
    CHECK(!g.player(0).lanes[0].creature && g.player(0).hand.size() == 1 && g.player(0).hand[0].id == plain(1).id && g.player(0).discard.size() == 1);   // the Talisman only
    ScriptAccess(g).destroyCreature(0, 1);                              // every friendly Creature this turn
    CHECK(g.player(0).hand.size() == 2 && g.player(0).discard.size() == 1);
    ScriptAccess(g).destroyCreature(1, 0);                              // an opposing Creature goes to its owner's discard pile as usual
    CHECK(g.player(1).hand.empty() && g.player(1).discard.size() == 1);
    Game r = game();                                                    // not destroyed: replaced or returned stay what they are
    put(r, 0, 0, plain(1));
    pl(r, 0).hand = {sp(kTalisman, "Phoenix Talisman", 0), plain(4)};
    CHECK(r.playCard(0, 0).ok && r.playCard(0, 0).ok);                  // Plain4 replaces Plain1: not a destruction
    CHECK(r.player(0).discard.size() == 2 && r.player(0).hand.empty());   // the Talisman and the replaced Creature
    Game n = game();                                                    // only this turn
    put(n, 0, 0, plain(1));
    pl(n, 0).hand = {sp(kTalisman, "Phoenix Talisman", 0)};
    CHECK(n.playCard(0, 0).ok && n.endTurn().ok && n.activePlayer() == 1);
    CHECK(n.endTurn().ok && n.activePlayer() == 0);
    pl(n, 0).hand.clear();
    ScriptAccess(n).destroyCreature(0, 0);
    CHECK(n.player(0).hand.empty() && n.player(0).discard.size() == 2);   // the Talisman and the Creature: it did not return
    Game d = game();                                                    // destroyed by damage (state-based) while the Talisman is active
    put(d, 0, 0, plain(1, 1, 2));
    pl(d, 0).hand = {sp(kTalisman, "Phoenix Talisman", 0), sp(kIncinerate, "Incinerate", 1)};
    CHECK(d.playCard(0, 0).ok && d.playCard(0, 0, at(0, 0)).ok && !d.player(0).lanes[0].creature && d.player(0).hand.size() == 1);
    CHECK(d.player(0).hand[0].id == plain(1).id);

    // Cheat Sheet: "Draw a card. The next 2 cards you play with "Potion" in their name cost 1 less this turn."
    Game c = game();
    pl(c, 0).hand = {sp(kCheatSheet, "Cheat Sheet", 1), potion(1), potion(2), potion(3), plainSpell(4, 1)};
    CHECK(c.effectiveCost(0, 1) == 1);
    CHECK(c.playCard(0, 0).ok && c.actionsLeft() == 1 && c.player(0).hand.size() == 5);   // drew a card
    CHECK(c.effectiveCost(0, 0) == 0 && c.effectiveCost(0, 1) == 0 && c.effectiveCost(0, 2) == 0);   // all three Potions, for now
    CHECK(c.effectiveCost(0, 3) == 1);                                  // a card without "Potion" in the name
    CHECK(c.playCard(0, 0).ok && c.actionsLeft() == 1);                 // first Potion: free
    CHECK(c.effectiveCost(0, 0) == 0 && c.effectiveCost(0, 2) == 1);
    CHECK(c.playCard(0, 0).ok && c.actionsLeft() == 1);                 // second Potion: free
    CHECK(c.effectiveCost(0, 0) == 1);                                  // the third one is full price
    Game c2 = game();                                                   // not carried to the next turn
    pl(c2, 0).hand = {sp(kCheatSheet, "Cheat Sheet", 1)};
    CHECK(c2.playCard(0, 0).ok && c2.endTurn().ok && c2.endTurn().ok && c2.activePlayer() == 0);
    pl(c2, 0).hand = {potion(1)};
    CHECK(c2.effectiveCost(0, 0) == 1);
    Game c3 = game();                                                   // a cheaper Potion uses up one of the two as well
    pl(c3, 0).hand = {sp(kCheatSheet, "Cheat Sheet", 1), potion(1, 0), potion(2), potion(3)};
    CHECK(c3.playCard(0, 0).ok && c3.playCard(0, 0).ok && c3.effectiveCost(0, 0) == 0 && c3.effectiveCost(0, 1) == 0);   // one discount left for either Potion
    CHECK(c3.playCard(0, 0).ok && c3.effectiveCost(0, 0) == 1);         // the free Potion counted as one of the 2
    Game c4 = game();                                                   // the opponent's Potions are not cheaper
    pl(c4, 0).hand = {sp(kCheatSheet, "Cheat Sheet", 1)};
    CHECK(c4.playCard(0, 0).ok);
    pl(c4, 1).hand = {potion(1)};
    CHECK(c4.effectiveCost(1, 0) == 1);
    Game c5 = game();                                                   // two Sheets: both discounts add up on the next Potion
    pl(c5, 0).hand = {sp(kCheatSheet, "Cheat Sheet", 0), sp(kCheatSheet, "Cheat Sheet", 0), potion(1, 2), potion(2, 2)};
    CHECK(c5.playCard(0, 0).ok && c5.playCard(0, 0).ok && c5.effectiveCost(0, 0) == 0 && c5.effectiveCost(0, 1) == 0);   // 2 - 1 - 1
    CHECK(c5.playCard(0, 0).ok && c5.effectiveCost(0, 0) == 0);         // each Sheet still has one Potion left
    CHECK(c5.playCard(0, 0).ok && c5.player(0).hand.size() == 2);
    pl(c5, 0).hand = {potion(3, 2)};
    CHECK(c5.effectiveCost(0, 0) == 2);                                 // both discounts are used up

    // Chalice, the Cruel: "After you play a Spell, deal 2 damage to an opposing Creature."
    Game h = game();
    put(h, 0, 0, cr(kChalice, "Chalice, the Cruel", 2, 3, 11));
    put(h, 1, 1, plain(1, 1, 9));
    pl(h, 0).hand = {plainSpell(1), plainSpell(2)};
    CHECK(h.playCard(0, 0).ok && h.player(1).lanes[1].damage == 2 && !h.pendingChoice());   // a single opposing Creature is chosen for the player
    put(h, 1, 3, plain(2, 1, 9));
    CHECK(h.playCard(0, 0).ok && isPick(h, 0) && options(h) == 2);      // every Spell asks again; only opposing Creatures
    CHECK(pickLabel(h, "Plain2"));
    CHECK(h.player(1).lanes[3].damage == 2 && h.player(1).lanes[1].damage == 2 && h.player(0).lanes[0].damage == 0);
    Game h0 = game();                                                   // no opposing Creature: nothing happens
    put(h0, 0, 0, cr(kChalice, "Chalice, the Cruel", 2, 3, 11));
    pl(h0, 0).hand = {plainSpell(1)};
    CHECK(h0.playCard(0, 0).ok && !h0.pendingChoice());
    Game h1 = game();                                                   // Creatures and Buildings are not Spells
    put(h1, 0, 0, cr(kChalice, "Chalice, the Cruel", 2, 3, 11));
    put(h1, 1, 1, plain(1, 1, 9));
    pl(h1, 0).hand = {plain(5)};
    CHECK(h1.playCard(0, 1).ok && h1.player(1).lanes[1].damage == 0);

    // Quaffius, the Chemist: "When you play your first Spell each turn, you may resolve its effects a second time."
    Game q = game();
    put(q, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    put(q, 1, 0, plain(1, 1, 20));
    put(q, 1, 1, plain(2, 1, 20));
    pl(q, 0).hand = {spellText(9660, "Bolt", 0, "Deal 3 damage to target Creature."), spellText(9661, "Bolt", 0, "Deal 3 damage to target Creature.")};
    CHECK(q.playCard(0, 0, at(1, 0)).ok && q.player(1).lanes[0].damage == 3);
    CHECK(isPick(q, 0) && option(q, "Sim") == 0);
    CHECK(q.pick(0).ok);
    CHECK(isPick(q, 0) && option(q, "Plain2") >= 0);                    // "you may choose different targets"
    CHECK(pickLabel(q, "Plain2"));
    CHECK(q.player(1).lanes[1].damage == 3 && q.player(1).lanes[0].damage == 3 && !q.pendingChoice());
    CHECK(q.playCard(0, 0, at(1, 0)).ok && !q.pendingChoice() && q.player(1).lanes[0].damage == 6);   // only the first Spell of the turn
    Game q2 = game();                                                   // "you may": declined
    put(q2, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    put(q2, 1, 0, plain(1, 1, 20));
    pl(q2, 0).hand = {spellText(9660, "Bolt", 0, "Deal 3 damage to target Creature.")};
    CHECK(q2.playCard(0, 0, at(1, 0)).ok && isPick(q2, 0) && q2.pick(1).ok && q2.player(1).lanes[0].damage == 3 && !q2.pendingChoice());
    Game q3 = game();                                                   // a scripted Spell with no target is resolved again as is
    put(q3, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    put(q3, 0, 1, plain(1));
    pl(q3, 0).hand = {sp(kBoxingDay, "Boxing Day", 1)};
    CHECK(q3.playCard(0, 0).ok && q3.player(0).lanes[1].attackTokens == 1 && isPick(q3, 0) && q3.pick(0).ok);
    CHECK(q3.player(0).lanes[1].attackTokens == 2 && q3.player(0).lanes[0].attackTokens == 2 && q3.player(0).discard.size() == 1);
    Game q4 = game();                                                   // the Spell is not in the discard pile while it resolves again (Infernal Spade)
    put(q4, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    put(q4, 1, 0, plain(1, 1, 30));
    pl(q4, 0).discard = {plainSpell(1), plainSpell(2)};
    pl(q4, 0).hand = {sp(kInfernalSpade, "Infernal Spade", 1)};
    CHECK(q4.playCard(0, 0, at(1, 0)).ok && q4.player(1).lanes[0].damage == 2 && isPick(q4, 0) && q4.pick(0).ok);
    CHECK(isPick(q4, 0) && pickLabel(q4, "Plain1"));
    CHECK(q4.player(1).lanes[0].damage == 4 && spellsInPile(q4.player(0).discard) == 3);   // 2 + 2, and the Spade is back in the pile
    Game q5 = game();                                                   // it is not the first Spell: nothing asked
    put(q5, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    pl(q5, 0).hand = {plainSpell(1), plainSpell(2)};
    CHECK(q5.playCard(0, 0).ok && isPick(q5, 0));                       // the first Spell asks (a Spell with no target: just yes or no)...
    CHECK(q5.pick(1).ok && q5.playCard(0, 0).ok && !q5.pendingChoice());   // ... the second does not
    Game q6 = game();                                                   // a new turn: the first Spell of that turn asks again
    put(q6, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    pl(q6, 0).hand = {plainSpell(1)};
    CHECK(q6.playCard(0, 0).ok && q6.pick(1).ok && q6.endTurn().ok && q6.endTurn().ok);
    pl(q6, 0).hand = {plainSpell(2)};
    CHECK(q6.playCard(0, 0).ok && isPick(q6, 0));
    Game q7 = game();                                                   // the Spell needs a target that no longer exists: not offered
    put(q7, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    put(q7, 1, 0, plain(1, 1, 1));
    pl(q7, 0).hand = {spellText(9660, "Bolt", 0, "Deal 3 damage to target opposing Creature.")};
    CHECK(q7.playCard(0, 0, at(1, 0)).ok && !q7.player(1).lanes[0].creature && !q7.pendingChoice());
}

void buildings() {
    // Brightheart Nexus: "When you play a Spell, heal 1 damage from friendly Creatures in this Lane. If you have no Creatures in this Lane, target player gains 1 HP instead."
    Game g = game();
    putBuilding(g, 0, 0, bld(kBrightheart, "Brightheart Nexus", 1));
    put(g, 0, 0, plain(1, 1, 9));
    lane(g, 0, 0).damage = 3;
    pl(g, 0).hand = {plainSpell(1), plainSpell(2)};
    CHECK(g.playCard(0, 0).ok && g.player(0).lanes[0].damage == 2 && !g.pendingChoice());
    ScriptAccess(g).destroyCreature(0, 0);                              // no Creature in the Lane: a player gains 1 HP
    pl(g, 0).hp = 10;
    pl(g, 1).hp = 10;
    CHECK(g.playCard(0, 0).ok && isPick(g, 0) && options(g) == 2);
    CHECK(g.pick(1).ok && g.player(1).hp == 11 && g.player(0).hp == 10);   // "target player": any player
    Game g1 = game();                                                   // a Creature in another Lane does not count
    putBuilding(g1, 0, 0, bld(kBrightheart, "Brightheart Nexus", 1));
    put(g1, 0, 1, plain(1, 1, 9));
    lane(g1, 0, 1).damage = 3;
    pl(g1, 0).hp = 10;
    pl(g1, 0).hand = {plainSpell(1)};
    CHECK(g1.playCard(0, 0).ok && g1.player(0).lanes[1].damage == 3 && isPick(g1, 0) && g1.pick(0).ok && g1.player(0).hp == 11);
    Game g2 = game();                                                   // Creatures are not Spells
    putBuilding(g2, 0, 0, bld(kBrightheart, "Brightheart Nexus", 1));
    put(g2, 0, 0, plain(1, 1, 9));
    lane(g2, 0, 0).damage = 3;
    pl(g2, 0).hand = {plain(5)};
    CHECK(g2.playCard(0, 1).ok && g2.player(0).lanes[0].damage == 3);
    Game g3 = game();                                                   // the opponent's Nexus does not react to my Spells
    putBuilding(g3, 1, 0, bld(kBrightheart, "Brightheart Nexus", 1));
    put(g3, 1, 0, plain(1, 1, 9));
    lane(g3, 1, 0).damage = 3;
    pl(g3, 0).hand = {plainSpell(1)};
    CHECK(g3.playCard(0, 0).ok && g3.player(1).lanes[0].damage == 3 && !g3.pendingChoice());
    Game g4 = game();                                                   // the bot picks itself
    putBuilding(g4, 0, 0, bld(kBrightheart, "Brightheart Nexus", 1));
    pl(g4, 0).hp = 10;
    pl(g4, 0).hand = {plainSpell(1)};
    CHECK(g4.playCard(0, 0).ok && botResolveChoice(g4, 0) && g4.player(0).hp == 11);

    // Spellfire Conduit: "When you play a Spell, deal 1 damage to each opposing Creature in this Lane. If there are no opposing Creatures in this Lane, deal 1 damage to target player instead."
    Game c = game();
    putBuilding(c, 0, 1, bld(kConduit, "Spellfire Conduit", 1));
    put(c, 1, 1, plain(1, 1, 9));
    put(c, 1, 2, plain(2, 1, 9));
    pl(c, 0).hand = {plainSpell(1), plainSpell(2)};
    CHECK(c.playCard(0, 0).ok && c.player(1).lanes[1].damage == 1 && c.player(1).lanes[2].damage == 0 && !c.pendingChoice() && c.player(1).hp == 25);
    ScriptAccess(c).destroyCreature(1, 1);
    CHECK(c.playCard(0, 0).ok && isPick(c, 0) && options(c) == 2 && c.pick(1).ok && c.player(1).hp == 24);
    Game c1 = game();                                                   // the bot hits the opponent
    putBuilding(c1, 0, 1, bld(kConduit, "Spellfire Conduit", 1));
    pl(c1, 0).hand = {plainSpell(1)};
    CHECK(c1.playCard(0, 0).ok && botResolveChoice(c1, 0) && c1.player(1).hp == 24 && c1.player(0).hp == 25);
    Game c2 = game();                                                   // my own Creature in the Lane is not an opposing Creature
    putBuilding(c2, 0, 1, bld(kConduit, "Spellfire Conduit", 1));
    put(c2, 0, 1, plain(1, 1, 9));
    pl(c2, 0).hand = {plainSpell(1)};
    CHECK(c2.playCard(0, 0).ok && c2.player(0).lanes[1].damage == 0 && isPick(c2, 0));
    Game c3 = game();                                                   // each Spell triggers it
    putBuilding(c3, 0, 1, bld(kConduit, "Spellfire Conduit", 1));
    put(c3, 1, 1, plain(1, 1, 9));
    pl(c3, 0).hand = {plainSpell(1), plainSpell(2)};
    CHECK(c3.playCard(0, 0).ok && c3.playCard(0, 0).ok && c3.player(1).lanes[1].damage == 2);
}

void lamplighter() {
    // Firefly Lamplighter: "While you have 1 or fewer cards in hand, reveal the top card of your deck. You may play cards revealed in this way.
    // These cards cost 1 additional action for each card that has been played in this way this turn."
    Game g = game();
    put(g, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    pl(g, 0).deck = {plain(51), plain(52), cr(9690, "Costly", 1, 2, 4)};   // top: Costly (cost 1)
    pl(g, 0).hand = {plain(1), plain(2)};
    CHECK(!g.canActivate(0, false).ok);                                 // 2 cards in hand
    pl(g, 0).hand = {plain(1)};
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.activate(0, false).ok);
    CHECK(isPick(g, 0) && options(g) == 4 && pickOptional(g));        // the Lane for the revealed Creature, or no
    CHECK(g.actionsLeft() == 2);                                        // nothing is paid before the card enters play
    CHECK(g.pick(1).ok);
    CHECK(g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->id == 9690 && g.actionsLeft() == 1 && pl(g, 0).deck.size() == 2);   // cost 1, nothing extra yet
    CHECK(g.canActivate(0, false).ok);                                  // Plain52 (cost 0) costs 0 + 1 additional action
    CHECK(g.activate(0, false).ok && g.pick(2).ok);
    CHECK(g.player(0).lanes[2].creature && g.actionsLeft() == 0);
    CHECK(!g.canActivate(0, false).ok);                                 // the next one would cost 2
    Game r = game();                                                    // revealed Spell with a target
    put(r, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    put(r, 1, 0, plain(1, 1, 9));
    pl(r, 0).deck = {sp(kIncinerate, "Incinerate", 1)};
    pl(r, 0).hand = {};
    CHECK(r.activate(0, false).ok && isPick(r, 0));                     // the target of the revealed Spell (a single one: still asked, it may be declined)
    CHECK(pickLabel(r, "Plain1"));
    CHECK(r.player(1).lanes[0].damage == 5 && r.actionsLeft() == 1 && pl(r, 0).deck.empty() && r.player(0).discard.size() == 1);
    Game d = game();                                                    // declined: nothing is paid and the card stays on top
    put(d, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    pl(d, 0).deck = {plain(51)};
    CHECK(d.activate(0, false).ok && applyCommand(d, Command::decline()).ok);
    CHECK(d.actionsLeft() == 2 && pl(d, 0).deck.size() == 1 && !d.player(0).lanes[1].creature);
    CHECK(d.canActivate(0, false).ok);                                  // a human may change his mind
    Game e = game();                                                    // too expensive for the actions left
    put(e, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    pl(e, 0).deck = {cr(9691, "Pricey", 2, 2, 4)};
    pl(e, 0).hand = {};
    CHECK(e.canActivate(0, false).ok);
    CHECK(e.activate(0, false).ok && e.pick(1).ok && e.actionsLeft() == 0);
    pl(e, 0).deck = {cr(9692, "Pricey", 1, 2, 4)};
    CHECK(!e.canActivate(0, false).ok);                                 // no action left
    Game t = game();                                                    // the count restarts every turn
    put(t, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    pl(t, 0).deck = {plain(51), plain(52), plain(53)};
    CHECK(t.activate(0, false).ok && t.pick(1).ok && t.canActivate(0, false).ok);   // the next one costs 0 + 1 more action
    CHECK(t.endTurn().ok && t.endTurn().ok && t.activePlayer() == 0);
    pl(t, 0).hand = {};
    pl(t, 0).deck = {plain(51), plain(52)};
    CHECK(t.canActivate(0, false).ok && t.activate(0, false).ok && t.pick(2).ok && t.actionsLeft() == 2);   // a free card again
    Game n = game();                                                    // frozen Landscapes: no Lane for a Creature
    put(n, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    lane(n, 0, 0).exhausted = true;
    for (int i = 1; i < 4; ++i) lane(n, 0, i).frozen = true;
    pl(n, 0).deck = {plain(51)};
    CHECK(!n.canActivate(0, false).ok);
    Game empty = game();                                                // nothing to reveal
    put(empty, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    pl(empty, 0).deck.clear();
    CHECK(!empty.canActivate(0, false).ok && !empty.activate(0, false).ok);
    Game ev = game();                                                   // reveal notice, and the Erlenmeyer discount applies to the revealed Spell
    put(ev, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    put(ev, 0, 1, cr(kErlenmeyer, "Erlenmeyer, the Calm", 1, 2, 5));
    pl(ev, 0).deck = {plainSpell(1, 1), plainSpell(2, 1)};
    pl(ev, 0).hand = {plainSpell(3, 1)};
    CHECK(ev.playCard(0, 0).ok && ev.actionsLeft() == 1);               // first Spell of the turn
    CHECK(ev.activate(0, false).ok && isPick(ev, 0) && ev.pick(0).ok && ev.actionsLeft() == 1 && pl(ev, 0).deck.size() == 1);   // the revealed second Spell: 1 - 1 (Erlenmeyer) + 0 extra = free
    Game bot = game();                                                  // the bot plays the revealed Creature in an empty Lane
    put(bot, 0, 0, cr(kLamplighter, "Firefly Lamplighter", 2, 3, 9));
    pl(bot, 0).deck = {plain(51), plain(52), plain(53)};
    pl(bot, 0).hand = {};
    CHECK(botTryPlay(bot, 0) && botResolveChoice(bot, 0) && bot.player(0).lanes[1].creature);
}

void botPlaysTheCards() {
    // The bot casts the Spells it understands and resolves their choices; no Pick is ever left unanswered for the bot.
    Game g = game();
    put(g, 0, 0, plain(1, 2, 9));
    put(g, 0, 1, plain(2, 2, 9));
    put(g, 1, 0, plain(3, 3, 5));
    pl(g, 0).hand = {sp(kBoxingDay, "Boxing Day", 1), sp(kSearing, "Searing Insight", 1)};
    int steps = 0;
    while (steps++ < 20 && (botTryPlay(g, 0) || g.pendingChoice())) {
        if (g.pendingChoice()) CHECK(botResolveChoice(g, 0));
    }
    CHECK(g.player(0).lanes[0].attackTokens == 1 && g.player(0).lanes[1].attackTokens == 1);
    CHECK(burn(g, 1, 0) == 1);
    for (const int id : {kBladespire, kBottlebeard, kBoxingDay, kBrightheart, kBullSigil, kChalice, kCheatSheet, kErlenmeyer, kInfernalSpade, kMagicManHero, kRitualist,
                         kMuckatana, kMushkaginawa, kMathPotion, kPeppermintHero, kQuaffius, kYolked, kSearing, kSludge, kSwordHorn, kTimematron, kTyrant, kTrial,
                         kMarshuko, kVial, kAshKeeper, kFlare, kLamprey, kLamplighter, kWizard, kNecromagus, kShearer, kDuskama, kFenunchaku, kIncinerate,
                         kTripleThreat, kTemple, kPhialis, kCanopic, kEyeViner, kHeartPotion, kCrystalBall, kTalisman, kSpellstorm, kConduit, kSpillith, kBulkunai}) {
        CHECK(CardScripts::instance().has(id));
    }
}

void duskamaAndAshKeeper() {
    // Duskama, the Betrayer: "When Duskama enters play, each player may discard 1 card to put an [ATTACK] on one of their Creatures."
    Game g = game();
    put(g, 1, 2, plain(9, 1, 9));
    pl(g, 1).hand = {plain(7)};
    pl(g, 0).hand = {cr(kDuskama, "Duskama, the Betrayer", 1, 1, 8), plain(1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(isPick(g, 0) && pickOptional(g) && options(g) == 1);        // my card to discard (or no)
    CHECK(g.pick(0).ok && g.player(0).discard.size() == 1 && g.player(0).lanes[0].attackTokens == 1);   // my only Creature got it
    CHECK(isPick(g, 1) && pickOptional(g));                           // then the opponent decides for itself
    CHECK(g.pick(0).ok && g.player(1).discard.size() == 1 && g.player(1).lanes[2].attackTokens == 1);
    Game d = game();                                                    // everybody may refuse
    put(d, 1, 2, plain(9, 1, 9));
    pl(d, 1).hand = {plain(7)};
    pl(d, 0).hand = {cr(kDuskama, "Duskama, the Betrayer", 1, 1, 8), plain(1)};
    CHECK(d.playCard(0, 0).ok && applyCommand(d, Command::decline()).ok && isPick(d, 1) && applyCommand(d, Command::decline()).ok);
    CHECK(!d.pendingChoice() && d.player(0).lanes[0].attackTokens == 0 && d.player(1).lanes[2].attackTokens == 0 && d.player(0).discard.empty());
    Game e = game();                                                    // a player with no card, or no Creature, is not asked
    pl(e, 1).hand = {plain(7)};
    pl(e, 0).hand = {cr(kDuskama, "Duskama, the Betrayer", 1, 1, 8)};
    CHECK(e.playCard(0, 0).ok && !e.pendingChoice());
    Game two = game();                                                  // with several Creatures the token goes where the player says
    put(two, 0, 3, plain(4, 1, 9));
    pl(two, 0).hand = {cr(kDuskama, "Duskama, the Betrayer", 1, 1, 8), plain(1)};
    CHECK(two.playCard(0, 0).ok && two.pick(0).ok && isPick(two, 0) && options(two) == 2 && pickLabel(two, "Plain4"));
    CHECK(two.player(0).lanes[3].attackTokens == 1 && two.player(0).lanes[0].attackTokens == 0);
    Game bot = game();                                                  // the bot with a small hand refuses
    pl(bot, 0).hand = {cr(kDuskama, "Duskama, the Betrayer", 1, 1, 8), plain(1)};
    CHECK(bot.playCard(0, 0).ok && botResolveChoice(bot, 0) && bot.player(0).discard.empty());

    // Flameingo Ash Keeper: "When Flameingo Ash Keeper enters play, you may discard a card to burn an opposing Creature."
    Game a = game();
    put(a, 1, 0, plain(1, 1, 9));
    put(a, 1, 1, plain(2, 1, 9));
    pl(a, 0).hand = {cr(kAshKeeper, "Flameingo Ash Keeper", 1, 1, 8), plain(3), plain(4)};
    CHECK(a.playCard(0, 0).ok && isPick(a, 0) && pickOptional(a) && options(a) == 2);
    CHECK(pickLabel(a, "Plain4"));
    CHECK(a.player(0).discard.size() == 1 && a.player(0).discard[0].id == plain(4).id);   // the cost is paid first
    CHECK(isPick(a, 0) && options(a) == 2 && option(a, "Ash") < 0);     // opposing Creatures only
    CHECK(pickLabel(a, "Plain2"));
    CHECK(burn(a, 1, 1) == 1 && burn(a, 1, 0) == 0);
    Game a1 = game();                                                   // declined: no discard, no burn
    put(a1, 1, 0, plain(1, 1, 9));
    pl(a1, 0).hand = {cr(kAshKeeper, "Flameingo Ash Keeper", 1, 1, 8), plain(3)};
    CHECK(a1.playCard(0, 0).ok && applyCommand(a1, Command::decline()).ok && burn(a1, 1, 0) == 0 && a1.player(0).discard.empty() && a1.player(0).hand.size() == 1);
    Game a2 = game();                                                   // one opposing Creature: no choice after the discard
    put(a2, 1, 3, plain(1, 1, 9));
    pl(a2, 0).hand = {cr(kAshKeeper, "Flameingo Ash Keeper", 1, 1, 8), plain(3)};
    CHECK(a2.playCard(0, 0).ok && a2.pick(0).ok && burn(a2, 1, 3) == 1 && !a2.pendingChoice());
    Game a3 = game();                                                   // no opposing Creature or no card: nothing is offered
    pl(a3, 0).hand = {cr(kAshKeeper, "Flameingo Ash Keeper", 1, 1, 8), plain(3)};
    CHECK(a3.playCard(0, 0).ok && !a3.pendingChoice());
    Game a4 = game();
    put(a4, 1, 3, plain(1, 1, 9));
    pl(a4, 0).hand = {cr(kAshKeeper, "Flameingo Ash Keeper", 1, 1, 8)};
    CHECK(a4.playCard(0, 0).ok && !a4.pendingChoice() && burn(a4, 1, 3) == 0);
}

void determinism() {
    // The UI previews commands on a copy of the game and every online client replays the same commands: a choice answered on a copy must give
    // exactly the state the original reaches (closures hold values only, shared randomness only).
    Game t = game();
    put(t, 1, 0, plain(1, 1, 9));
    pl(t, 0).deck = {plain(20), plain(21), plain(22)};
    pl(t, 0).hand = {sp(kTrial, "Trial by Fire", 1), sp(kCrystalBall, "Crystal Ball", 0), plain(2), plain(3)};
    CHECK(t.playCard(0, 0).ok);
    Game tc = t;
    CHECK(t.pick(1).ok && tc.pick(1).ok && stateHash(t) == stateHash(tc));
    CHECK(t.playRevealed(2, {}).ok && tc.playRevealed(2, {}).ok && stateHash(t) == stateHash(tc));
    CHECK(t.playCard(0, 0).ok && tc.playCard(0, 0).ok && stateHash(t) == stateHash(tc));   // Crystal Ball: names a card (the bot's scores use the shared rng)
    Game bt = t;
    CHECK(botResolveChoice(t, 0) && botResolveChoice(bt, 0) && stateHash(t) == stateHash(bt));

    Game f = game();
    pl(f, 0).hand = {sp(kFlare, "Brilliant Flare", 1)};
    CHECK(f.playCard(0, 0).ok);
    Game fc = f;
    CHECK(f.endTurn().ok && fc.endTurn().ok && f.pick(1).ok && fc.pick(1).ok && stateHash(f) == stateHash(fc));

    Game q = game();
    put(q, 0, 0, cr(kQuaffius, "Quaffius, the Chemist", 2, 1, 8));
    put(q, 1, 0, plain(1, 1, 20));
    put(q, 1, 1, plain(2, 1, 20));
    pl(q, 0).hand = {spellText(9660, "Bolt", 0, "Deal 3 damage to target Creature.")};
    CHECK(q.playCard(0, 0, at(1, 0)).ok);
    Game qc = q;
    CHECK(q.pick(0).ok && qc.pick(0).ok && pickLabel(q, "Plain2") && pickLabel(qc, "Plain2") && stateHash(q) == stateHash(qc));

    Game c = game();                                                    // cheat sheet / talisman state (Player tags) is part of the hash
    pl(c, 0).hand = {sp(kCheatSheet, "Cheat Sheet", 1), sp(kTalisman, "Phoenix Talisman", 0)};
    const auto before = stateHash(c);
    CHECK(c.playCard(0, 0).ok && stateHash(c) != before);
    const auto mid = stateHash(c);
    CHECK(c.playCard(0, 0).ok && stateHash(c) != mid);
}

} // namespace pmm

void testScriptsPeppermintMagicMan() {
    pmm::heroes();
    pmm::staticCreatures();
    pmm::activatedCreatures();
    pmm::enterAndLeaveEffects();
    pmm::discardPlays();
    pmm::spellsPeppermint();
    pmm::spellsMagicMan();
    pmm::reactions();
    pmm::buildings();
    pmm::lamplighter();
    pmm::duskamaAndAshKeeper();
    pmm::botPlaysTheCards();
    pmm::determinism();
}
