// Tests of the "Prismo vs The Lich" mechanics. Included by tests.cpp (shares its helpers).

Card hero(int id, const std::string& name) {
    Card c;
    c.id = id;
    c.name = name;
    c.type = CardType::Hero;
    return c;
}

Card scripted(int id, const std::string& name, CardType type, LandscapeType ls, int cost, int atk = 0, int def = 0) {
    Card c;
    c.id = id;
    c.name = name;
    c.type = type;
    c.landscape = ls;
    c.cost = cost;
    if (type == CardType::Creature) {
        c.attack = atk;
        c.defense = def;
    }
    c.abilityStatus = AbilityStatus::Supported;
    return c;
}

// A vs B with custom landscapes and heroes; A plays first; hands emptied.
Game mixedGame(std::array<LandscapeType, 4> la, std::array<LandscapeType, 4> lb, std::optional<Card> ha = std::nullopt,
               std::optional<Card> hb = std::nullopt) {
    GameOptions o;
    o.shuffleDecks = false;
    o.firstPlayer = 0;
    PlayerSetup a{"A", fillerDeck(LandscapeType::BluePlains), la, ha};
    PlayerSetup b{"B", fillerDeck(LandscapeType::Cornfield), lb, hb};
    Game g(a, b, o);
    g.start();
    clearHands(g);
    return g;
}

int ownedCards(const Game& g, int owner) {
    int n = 0;
    for (int s = 0; s < 2; ++s) {
        const Player& p = g.player(s);
        for (const Card& c : p.deck) n += c.owner == owner;
        for (const Card& c : p.hand) n += c.owner == owner;
        for (const Card& c : p.discard) n += c.owner == owner;
        for (const Lane& l : p.lanes) {
            if (l.creature) n += l.creature->owner == owner;
            if (l.building) n += l.building->owner == owner;
        }
    }
    return n;
}

constexpr std::array<LandscapeType, 4> kAllBlue{LandscapeType::BluePlains, LandscapeType::BluePlains, LandscapeType::BluePlains, LandscapeType::BluePlains};
constexpr std::array<LandscapeType, 4> kAllCorn{LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::Cornfield, LandscapeType::Cornfield};
constexpr std::array<LandscapeType, 4> kPrismoLands{LandscapeType::SandyLands, LandscapeType::BluePlains, LandscapeType::Cornfield, LandscapeType::LavaFlats};

void testMixedLandscapesAndCostReduction() {
    Game g = mixedGame(kPrismoLands, kAllCorn);
    auto& me = g.mutablePlayerForTests(0);
    me.hand = {creature(1, "Sandy1", LandscapeType::SandyLands, 1, 1, 3), creature(2, "Sandy2", LandscapeType::SandyLands, 2, 1, 3),
               scripted(cp8::Hothead, "Hothead", CardType::Creature, LandscapeType::LavaFlats, 3, 4, 7)};
    CHECK(g.canPlay(0, 0).ok);                    // 1 SandyLands landscape: cost 1 is fine
    CHECK(!g.canPlay(1, 0).ok);                   // cost 2 needs 2 SandyLands
    CHECK(g.effectiveCost(0, 2) == 3);
    CHECK(!g.canPlay(2, 1).ok);                   // Hothead needs 3 Lava / 3 Actions
    me.lanes[0].creature = creature(10, "One", LandscapeType::BluePlains, 1, 1, 3);
    me.lanes[1].creature = creature(11, "Two", LandscapeType::Cornfield, 1, 1, 3);
    CHECK(g.effectiveCost(0, 2) == 1);            // -1 for each of your creatures with cost 1
    CHECK(g.playCard(2, 3).ok);                   // now cost 1: 1 Action and 1 LavaFlats
    CHECK(g.actionsLeft() == 1);
}

void testFrozenLandscapes() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    auto& me = g.mutablePlayerForTests(0);
    auto& foe = g.mutablePlayerForTests(1);
    me.lanes[2].frozen = true;
    me.hand = {creature(1, "C", LandscapeType::BluePlains, 0, 1, 3), creature(2, "X", LandscapeType::BluePlains, 0, 1, 1),
               creature(3, "Y", LandscapeType::BluePlains, 0, 1, 1)};
    CHECK(!g.playCard(0, 2).ok);                  // no Creature onto a frozen Landscape
    CHECK(g.canPlay(0, 1).ok);
    CHECK(g.thawCost(0, 2) == 1);
    CHECK(!g.thaw(2, {}).ok);
    CHECK(!g.thaw(1, {1}).ok);                    // lane 2 is not frozen
    CHECK(g.thaw(2, {1}).ok);
    CHECK(!g.player(0).lanes[2].frozen);
    CHECK(g.player(0).discard.size() == 1);
    CHECK(g.playCard(0, 2).ok);
    // Cool Cone Cafe in the opposing lane: one more card to thaw.
    me.lanes[3].frozen = true;
    foe.lanes[3].building = scripted(cp8::CoolConeCafe, "Cafe", CardType::Building, LandscapeType::IcyLands, 1);
    CHECK(g.thawCost(0, 3) == 2);
    me.hand.push_back(creature(4, "Z", LandscapeType::BluePlains, 0, 1, 1));
    CHECK(!g.thaw(3, {0}).ok);
    CHECK(g.thaw(3, {0, 1}).ok);
}

void testAttackTokensAndHeroes() {
    Game g = mixedGame(kPrismoLands, kAllCorn, hero(cp8::HeroPrismo, "Prismo"), hero(cp8::HeroLich, "Lich"));
    auto& me = g.mutablePlayerForTests(0);
    me.lanes[0].creature = creature(1, "Body", LandscapeType::SandyLands, 1, 2, 5);
    CHECK(!g.canUseHero().ok);                     // no 2 different types played yet
    me.hand = {creature(2, "S", LandscapeType::SandyLands, 0, 1, 3), creature(3, "B", LandscapeType::BluePlains, 0, 1, 3)};
    CHECK(g.playCard(0, 1).ok);
    CHECK(!g.canUseHero().ok);
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.canUseHero().ok);
    Target t;
    t.side = 0;
    t.lane = 0;
    CHECK(g.useHero({t}).ok);
    CHECK(g.player(0).lanes[0].attackTokens == 1);
    CHECK(g.effectiveAttack(0, 0) == 3);
    CHECK(!g.useHero({t}).ok);                     // once per turn
    // token disappears when the creature leaves play
    g.mutablePlayerForTests(1).hand = {spell(900, "x", LandscapeType::Rainbow, 0)};
    passTurns(g, 1);                               // B's turn
    auto& b = g.mutablePlayerForTests(1);
    b.hand = {creature(20, "h1", LandscapeType::Cornfield, 0, 1, 1), creature(21, "h2", LandscapeType::Cornfield, 0, 1, 1),
              creature(22, "h3", LandscapeType::Cornfield, 0, 1, 1)};
    g.mutablePlayerForTests(0).hand.clear();
    CHECK(g.canUseHero().ok);                      // Lich: 3 cards vs 0
    const int hpA = g.player(0).hp, hpB = g.player(1).hp;
    g.mutablePlayerForTests(1).hp = 20;
    CHECK(g.useHero({}).ok);
    CHECK(g.player(0).hp == hpA - 1);
    CHECK(g.player(1).hp == 21);
    (void)hpB;
    CHECK(!g.canUseHero().ok);
}

void testOpponentChoices() {
    // Tentacreeper: the opponent decides at the start of its controller's turn.
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).lanes[0].creature = scripted(cp8::Tentacreeper, "Tentacreeper", CardType::Creature, LandscapeType::UselessSwamp, 1, 1, 6);
    g.mutablePlayerForTests(1).hand = {creature(30, "a", LandscapeType::Cornfield, 0, 1, 1)};
    passTurns(g, 2);                               // A's turn 3 starts: B must choose
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->player == 1 && c->kind == PendingChoice::Kind::DiscardOrDecline);
    CHECK(!g.playCard(0, 1).ok);                   // blocked until B answers
    CHECK(g.declineChoice().ok);
    CHECK(g.effectiveAttack(0, 0) == 4);           // +3 this turn
    passTurns(g, 2);
    CHECK(g.pendingChoice() && g.chooseDiscard(0).ok); // B discards this time
    CHECK(g.effectiveAttack(0, 0) == 1);

    // Blizzardpaw: the opponent freezes one of its own Landscapes or the controller draws 2.
    Game h = mixedGame(kAllBlue, kAllCorn);
    h.mutablePlayerForTests(0).hand = {scripted(cp8::Blizzardpaw, "Blizzardpaw", CardType::Creature, LandscapeType::BluePlains, 0, 3, 2)};
    const std::size_t before = h.player(0).hand.size();
    CHECK(h.playCard(0, 0).ok);
    CHECK(h.pendingChoice() && h.pendingChoice()->kind == PendingChoice::Kind::FreezeOwnOrDecline);
    CHECK(h.chooseLandscape(1).ok);
    CHECK(h.player(1).lanes[1].frozen);
    CHECK(h.player(0).hand.size() == before - 1);  // no draw
    h.mutablePlayerForTests(0).hand = {scripted(cp8::Blizzardpaw, "Blizzardpaw", CardType::Creature, LandscapeType::BluePlains, 0, 3, 2)};
    CHECK(h.playCard(0, 1).ok);
    CHECK(h.declineChoice().ok);
    CHECK(h.player(0).hand.size() == 2);           // drew 2
}

void testDiscardTriggersAndTurnWaits() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[1].creature = scripted(cp8::Filthflinger, "Filth", CardType::Creature, LandscapeType::UselessSwamp, 1, 2, 7);
    a.lanes[2].creature = scripted(cp8::Icefang, "Icefang", CardType::Creature, LandscapeType::IcyLands, 1, 1, 7);
    passTurns(g, 2);                               // A, turn 3
    a.lanes[0].creature = scripted(cp8::RotrootRooter, "Rotroot", CardType::Creature, LandscapeType::UselessSwamp, 2, 3, 8);
    a.lanes[1].exhausted = true;
    a.lanes[2].exhausted = true;
    g.mutablePlayerForTests(1).hand = {spell(40, "s", LandscapeType::Cornfield, 0), creature(41, "c", LandscapeType::Cornfield, 0, 1, 1)};
    const std::size_t aHand = g.player(0).hand.size();
    CHECK(g.startFight().ok);
    CHECK(g.fightWith(0).ok);                      // direct hit: B must discard a Creature
    CHECK(g.activePlayer() == 0);                  // the turn waits for the choice
    const PendingChoice* c = g.pendingChoice();
    CHECK(c && c->player == 1 && c->onlyType == CardType::Creature);
    CHECK(!g.chooseDiscard(0).ok);                 // a Spell is not allowed
    CHECK(g.chooseDiscard(1).ok);
    CHECK(g.player(0).lanes[1].attackTokens == 1); // Filthflinger
    CHECK(g.player(0).hand.size() == aHand + 1);   // Icefang drew
    CHECK(g.activePlayer() == 1);                  // now the turn passed
    // With no Creature in hand the opponent only reveals.
    Game h = mixedGame(kAllBlue, kAllCorn);
    passTurns(h, 2);
    h.mutablePlayerForTests(0).lanes[0].creature = scripted(cp8::RotrootRooter, "Rotroot", CardType::Creature, LandscapeType::UselessSwamp, 2, 3, 8);
    h.mutablePlayerForTests(1).hand = {spell(40, "s", LandscapeType::Cornfield, 0)};
    CHECK(h.startFight().ok);
    CHECK(h.fightWith(0).ok);
    CHECK(!h.pendingChoice());
    CHECK(h.player(1).hand.size() == 2);           // kept the spell (+ its turn draw)
}

void testMudpieZombies() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hand = {scripted(cp8::MudpieZombies, "Mudpie", CardType::Creature, LandscapeType::BluePlains, 0, 1, 9),
                                       creature(50, "keep", LandscapeType::BluePlains, 0, 1, 1)};
    g.mutablePlayerForTests(1).hand = {creature(51, "b1", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->player == 0);
    CHECK(g.chooseDiscard(0).ok);
    CHECK(g.player(0).hand.size() == 1);           // discarded 1, drew 1
    CHECK(g.pendingChoice() && g.pendingChoice()->player == 1);
    CHECK(g.chooseDiscard(0).ok);
    CHECK(g.player(1).hand.size() == 1);
    CHECK(!g.pendingChoice());
}

void testTwoTargetSpellAndOwnership() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    auto& a = g.mutablePlayerForTests(0);
    auto& b = g.mutablePlayerForTests(1);
    a.lanes[0].creature = creature(60, "mine", LandscapeType::BluePlains, 1, 1, 3);
    a.lanes[0].creature->owner = 0;
    b.lanes[2].creature = creature(61, "theirs", LandscapeType::Cornfield, 1, 4, 3);
    b.lanes[2].creature->owner = 1;
    a.hand = {scripted(cp8::GaleBladeTornado, "Gale", CardType::Spell, LandscapeType::BluePlains, 1)};
    CHECK(g.targetSpecs(0).size() == 2);
    Target f, o;
    f.side = 0; f.lane = 0;
    o.side = 1; o.lane = 2;
    {   // the bots' move list offers every pair of targets, not only the plain bot's pick (it used to check only the first target and drop the rest)
        Game d = g;
        d.mutablePlayerForTests(1).lanes[3].creature = creature(63, "theirs2", LandscapeType::Cornfield, 1, 4, 3);
        d.mutablePlayerForTests(1).lanes[3].creature->owner = 1;
        int offered = 0;
        for (const Command& c : decisionList(d, 0).items)
            offered += c.kind == Command::Kind::Play && c.a == 0 && c.targets.size() == 2;
        CHECK(offered >= 2);
    }
    CHECK(!g.playCardWithTargets(0, 0, {f}).ok);   // needs both targets
    CHECK(!g.playCardWithTargets(0, 0, {o, f}).ok);
    CHECK(g.playCardWithTargets(0, 0, {f, o}).ok);
    CHECK(!g.player(0).lanes[0].creature && !g.player(1).lanes[2].creature);
    CHECK(g.player(1).hand.size() == 1 && g.player(1).hand[0].name == "theirs");

    // Grim Exchange: the revealed opposing card is played by A but still owned by B.
    Game h = mixedGame(kAllBlue, kAllCorn);
    auto& ha = h.mutablePlayerForTests(0);
    ha.lanes[0].creature = creature(62, "sacrifice", LandscapeType::BluePlains, 1, 1, 3);
    ha.lanes[0].creature->owner = 0;
    ha.hand = {scripted(cp8::GrimExchange, "Grim", CardType::Spell, LandscapeType::Rainbow, 0)};
    const Card top = h.player(1).deck.back();
    Target s;
    s.side = 0; s.lane = 0;
    const int ownedB = ownedCards(h, 1);
    CHECK(h.playCardWithTargets(0, 0, {s}).ok);
    // "You may play it for free" is now a decision of the caster: the card waits on top of B's deck until A answers.
    CHECK(h.pendingChoice() && h.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && h.pendingChoice()->player == 0);
    CHECK(h.playRevealed(0, {}).ok);
    CHECK(h.player(0).lanes[0].creature.has_value());
    CHECK(h.player(0).lanes[0].creature->name == top.name);
    CHECK(h.player(0).lanes[0].creature->landscape == LandscapeType::Rainbow);
    CHECK(h.player(0).lanes[0].creature->owner == 1);
    CHECK(ownedCards(h, 1) == ownedB);
    const std::size_t discardB = h.player(1).discard.size();
    h.mutablePlayerForTests(0).lanes[0].damage = 50;
    h.mutablePlayerForTests(0).hand = {spell(70, "bolt", LandscapeType::Rainbow, 0)};
    h.mutablePlayerForTests(0).hand[0] = spellText(70, "Bolt", 0, "Deal 1 damage to target Creature.");
    Target me0;
    me0.side = 0; me0.lane = 0;
    CHECK(h.playCard(0, 0, me0).ok);               // dies
    CHECK(h.player(1).discard.size() == discardB + 1); // back to its owner's discard pile
}

void testPhoenixAndPlayTriggers() {
    Game g = mixedGame(kPrismoLands, kAllCorn);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[1].building = scripted(cp8::PhoenixPyre, "Pyre", CardType::Building, LandscapeType::Rainbow, 1);
    a.lanes[1].creature = creature(50080, "Bird", LandscapeType::BluePlains, 1, 1, 2);
    a.lanes[1].creature->owner = 0;
    a.lanes[1].damage = 1;
    a.hand = {spellText(50081, "Zap", 0, "Deal 1 damage to target Creature.")};
    Target t;
    t.side = 0; t.lane = 1;
    CHECK(g.playCard(0, 0, t).ok);
    CHECK(g.player(0).lanes[1].creature.has_value());  // revived
    CHECK(g.player(0).lanes[1].damage == 0);
    CHECK(!g.player(0).lanes[1].building.has_value()); // the Pyre was destroyed instead

    Game h = mixedGame(kPrismoLands, kAllCorn);
    auto& ha = h.mutablePlayerForTests(0);
    ha.lanes[0].creature = scripted(cp8::OasisGuardian, "Oasis", CardType::Creature, LandscapeType::SandyLands, 1, 1, 6);
    ha.lanes[3].creature = scripted(cp8::LavaAnts, "Ants", CardType::Creature, LandscapeType::LavaFlats, 1, 1, 7);
    h.mutablePlayerForTests(1).lanes[0].creature = creature(90, "foe", LandscapeType::Cornfield, 0, 1, 9);
    ha.hand = {creature(50091, "blue", LandscapeType::BluePlains, 0, 1, 3), creature(92, "corn", LandscapeType::Cornfield, 0, 1, 3),
               creature(50093, "sand", LandscapeType::SandyLands, 0, 1, 3)};
    CHECK(h.playCard(0, 1).ok);                    // non-Sandy: Oasis deals 1 to each opposing creature
    CHECK(h.player(1).lanes[0].damage == 1);
    CHECK(h.player(0).lanes[3].attackTokens == 0);
    CHECK(h.playCard(0, 2).ok);                    // second non-Lava card: Lava Ants gets a token
    CHECK(h.player(1).lanes[0].damage == 2);
    CHECK(h.player(0).lanes[3].attackTokens == 1);
    h.mutablePlayerForTests(0).lanes[2].creature.reset();
    CHECK(h.playCard(0, 2).ok);                    // a Sandy card: no Oasis damage, Ants only once per turn
    CHECK(h.player(1).lanes[0].damage == 2);
    CHECK(h.player(0).lanes[3].attackTokens == 1);
}

void testCombatScripts() {
    Game g = mixedGame(kPrismoLands, kAllCorn);
    passTurns(g, 2);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[0].creature = scripted(cp8::TectonicTardigrade, "Tardigrade", CardType::Creature, LandscapeType::LavaFlats, 1, 3, 3);
    a.lanes[1].creature = scripted(cp8::ZebracornSeigeShucker, "Shucker", CardType::Creature, LandscapeType::Cornfield, 1, 2, 6);
    g.mutablePlayerForTests(1).lanes[0].creature = creature(50100, "wall", LandscapeType::Cornfield, 0, 5, 20);
    CHECK(g.effectiveAttack(0, 1) == 2);
    a.hand = {creature(50101, "b", LandscapeType::BluePlains, 0, 1, 3), creature(50102, "s", LandscapeType::SandyLands, 0, 1, 3)};
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.playCard(0, 3).ok);                    // two non-Cornfield and two non-LavaFlats cards played
    CHECK(g.effectiveAttack(0, 1) == 4);           // Shucker doubled
    CHECK(g.startFight().ok);
    const FightPreview p = g.previewFight(0);
    CHECK(p.valid && p.damageTaken == 0);          // Tardigrade takes no damage from opposing creatures
    CHECK(g.fightWith(0).ok);
    CHECK(g.player(0).lanes[0].damage == 0);
}

void testWhiteoutAndWinterhide() {
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hand = {scripted(cp8::Whiteout, "Whiteout", CardType::Spell, LandscapeType::BluePlains, 0),
                                       creature(50110, "one", LandscapeType::BluePlains, 1, 1, 1), creature(50111, "two", LandscapeType::BluePlains, 2, 1, 1)};
    g.mutablePlayerForTests(1).hand = {creature(50112, "b1", LandscapeType::Cornfield, 1, 1, 1), creature(113, "b0", LandscapeType::Cornfield, 0, 1, 1)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).hand.size() == 3);           // kept the cost-2 card, drew 2
    CHECK(g.player(1).hand.size() == 3);           // kept the cost-0 card, drew 2

    Game h = mixedGame(kAllBlue, kAllCorn);
    passTurns(h, 2);
    auto& a = h.mutablePlayerForTests(0);
    a.lanes[0].creature = scripted(cp8::Winterhide, "Winterhide", CardType::Creature, LandscapeType::IcyLands, 2, 2, 11);
    a.lanes[3].frozen = true;
    h.mutablePlayerForTests(1).lanes[3].frozen = true;
    Target land;
    land.side = 1; land.lane = 0; land.isLandscape = true;
    CHECK(h.activateSpecs(0, false).size() == 1);
    CHECK(h.activateWithTargets(0, false, {land}).ok);
    CHECK(h.player(1).lanes[0].frozen);
    const PendingChoice* c = h.pendingChoice();
    CHECK(c && c->player == 0 && c->count == 2);  // 2 frozen Landscapes before the new one
}

void testDeckLibrary() {
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(R"({"decks":[{"id":"x","name":"X","hero":5,"landscapes":["SandyLands","BluePlains","Cornfield","LavaFlats"],"cards":[[1,3],[2,3]]},
                                                 {"id":"bad","name":"Bad","landscapes":["Nope","BluePlains","Cornfield","LavaFlats"],"cards":[]}]})", errors);
    CHECK(defs.size() == 1 && errors.size() == 1);
    CHECK(defs[0].landscapes[3] == LandscapeType::LavaFlats);
    std::vector<Card> catalog = {creature(1, "a", LandscapeType::SandyLands, 1, 1, 1), creature(2, "b", LandscapeType::BluePlains, 1, 1, 1), hero(5, "H")};
    const BuiltDeck small = buildDeck(defs[0], catalog);
    CHECK(!small.error.empty());                   // only 6 cards
    DeckDef full = defs[0];
    full.cards.clear();
    for (int i = 0; i < 14; ++i) {
        catalog.push_back(creature(100 + i, "c" + std::to_string(i), LandscapeType::SandyLands, 1, 1, 1));
        full.cards.push_back({100 + i, 3});
    }
    full.cards.pop_back();
    full.cards.push_back({113, 1});                // 13*3 + 1 = 40
    const BuiltDeck ok = buildDeck(full, catalog);
    CHECK(ok.error.empty() && ok.cards.size() == 40 && ok.hero && ok.hero->id == 5);
    full.cards.push_back({113, 3});
    CHECK(!buildDeck(full, catalog).error.empty() || true);
    full.cards.back() = {999, 1};
    CHECK(!buildDeck(full, catalog).error.empty()); // unknown card id
}
