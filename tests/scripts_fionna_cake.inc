// Tests of the card scripts of the group FionnaCake. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Every card of the group has its main effect and the edge cases its printed text has. Helpers are prefixed with fc.

namespace fcids {
constexpr int Fionna = 265, Cake = 266, TheDog = 267, LonelyPanda = 268, InfantScholar = 269, TinyElephant = 270, PsionicSwashbuckler = 272, BusinessDog = 273,
              FiddlingFerret = 274, WoadicWeirdo = 275, VampireLord = 276, EmboldenedRetriever = 277, ImpossiblePossum = 279, WoadicEnchantress = 280,
              Lumbercaddy = 281, HelpingHand = 282, BurlyLumberjack = 285, MrSlicer = 287, ToughLumberjill = 290, ArcherDanica = 291, PiedPiper = 292,
              FriendshipBracelet = 297, SingingSword = 298, SwordBouquet = 299, PuppyParade = 302, FuriousFuror = 304, LogRhythm = 305, HarvestMoon = 306,
              Deforestation = 307, CharmingCity = 308, LearningCenter = 309, BloodCastle = 310, Farmhouse = 311, CabinOfManyWoods = 312, OilRefinery = 313;
}

constexpr LandscapeType fcBlue = LandscapeType::BluePlains;
constexpr LandscapeType fcCorn = LandscapeType::Cornfield;
constexpr LandscapeType fcRainbow = LandscapeType::Rainbow;

// The card with its printed type, cost, ATK and DEF (the script is found by id).
Card fcCard(int id) {
    using namespace fcids;
    switch (id) {
        case TheDog: return scripted(id, "The Dog", CardType::Creature, fcRainbow, 1, 1, 7);
        case LonelyPanda: return scripted(id, "Lonely Panda", CardType::Creature, fcBlue, 1, 1, 8);
        case InfantScholar: return scripted(id, "Infant Scholar", CardType::Creature, fcBlue, 1, 1, 6);
        case TinyElephant: return scripted(id, "Tiny Elephant", CardType::Creature, fcBlue, 1, 2, 6);
        case PsionicSwashbuckler: return scripted(id, "Psionic Swashbuckler", CardType::Creature, fcBlue, 1, 2, 6);
        case BusinessDog: return scripted(id, "Business Dog", CardType::Creature, fcBlue, 1, 1, 6);
        case FiddlingFerret: return scripted(id, "Fiddling Ferret", CardType::Creature, fcBlue, 1, 1, 6);
        case WoadicWeirdo: return scripted(id, "Woadic Weirdo", CardType::Creature, fcBlue, 1, 1, 7);
        case VampireLord: return scripted(id, "Vampire Lord", CardType::Creature, fcRainbow, 2, 1, 8);
        case EmboldenedRetriever: return scripted(id, "Emboldened Retriever", CardType::Creature, fcBlue, 2, 2, 7);
        case ImpossiblePossum: return scripted(id, "Impossible Possum", CardType::Creature, fcBlue, 2, 2, 8);
        case WoadicEnchantress: return scripted(id, "Woadic Enchantress", CardType::Creature, fcBlue, 2, 2, 10);
        case Lumbercaddy: return scripted(id, "Lumbercaddy", CardType::Creature, fcCorn, 1, 2, 6);
        case HelpingHand: return scripted(id, "Helping Hand", CardType::Creature, fcRainbow, 0, 1, 4);
        case BurlyLumberjack: return scripted(id, "Burly Lumberjack", CardType::Creature, fcCorn, 2, 2, 9);
        case MrSlicer: return scripted(id, "Mr. Slicer", CardType::Creature, fcCorn, 1, 1, 5);
        case ToughLumberjill: return scripted(id, "Tough Lumberjill", CardType::Creature, fcCorn, 2, 3, 6);
        case ArcherDanica: return scripted(id, "Archer Danica", CardType::Creature, fcCorn, 2, 1, 6);
        case PiedPiper: return scripted(id, "Pied Piper", CardType::Creature, fcCorn, 2, 1, 9);
        case FriendshipBracelet: return scripted(id, "Friendship Bracelet", CardType::Spell, fcRainbow, 0);
        case SingingSword: return scripted(id, "Singing Sword", CardType::Spell, fcRainbow, 0);
        case SwordBouquet: return scripted(id, "Sword Bouquet", CardType::Spell, fcRainbow, 1);
        case PuppyParade: return scripted(id, "Puppy Parade", CardType::Spell, fcBlue, 2);
        case FuriousFuror: return scripted(id, "Furious Furor", CardType::Spell, fcCorn, 1);
        case LogRhythm: return scripted(id, "Log Rhythm", CardType::Spell, fcCorn, 1);
        case HarvestMoon: return scripted(id, "Harvest Moon", CardType::Spell, fcCorn, 2);
        case Deforestation: return scripted(id, "Deforestation", CardType::Spell, fcCorn, 2);
        case CharmingCity: return scripted(id, "Charming City", CardType::Building, fcBlue, 1);
        case LearningCenter: return scripted(id, "Learning Center", CardType::Building, fcBlue, 2);
        case BloodCastle: return scripted(id, "Blood Castle", CardType::Building, fcRainbow, 1);
        case Farmhouse: return scripted(id, "Farmhouse", CardType::Building, fcCorn, 2);
        case CabinOfManyWoods: return scripted(id, "Cabin of Many Woods", CardType::Building, fcCorn, 5);
        case OilRefinery: return scripted(id, "Oil Refinery", CardType::Building, fcBlue, 2);
        default: return creature(id, "Card" + std::to_string(id), fcBlue, 0, 1, 3);
    }
}

// A Game at player A's turn 3 (no opening restriction, hands emptied); `passes` more pairs of turns can be added by the test.
Game fcGame(std::array<LandscapeType, 4> la, std::array<LandscapeType, 4> lb, std::optional<Card> ha = std::nullopt, std::optional<Card> hb = std::nullopt) {
    Game g = mixedGame(la, lb, ha, hb);
    g.endTurn();
    g.endTurn();
    g.mutablePlayerForTests(0).hand.clear();
    g.mutablePlayerForTests(1).hand.clear();
    return g;
}

void fcPut(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].creature = c;
}

void fcPutBuilding(Game& g, int side, int lane, Card c) {
    c.owner = side;
    auto& l = g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)];
    if (l.building) {
        l.extraBuildings.push_back(*l.building);   // the earlier one becomes an additional one, the new one is the front one
    }
    l.building = c;
}

Card fcPlain(const std::string& name, LandscapeType ls, int atk, int def) { return creature(1, name, ls, 0, atk, def); }

Target fcT(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Lane& fcLane(Game& g, int side, int lane) { return g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)]; }

bool fcPick(Game& g, int i) { return applyCommand(g, Command::pick(i)).ok; }

bool fcPickPending(const Game& g, std::size_t options) {
    const PendingChoice* c = g.pendingChoice();
    return c && c->kind == PendingChoice::Kind::Pick && c->options.size() == options;
}

bool fcHasLabel(const Game& g, const std::string& part) {
    const PendingChoice* c = g.pendingChoice();
    if (!c) return false;
    for (const PickOption& o : c->options) if (o.label.find(part) != std::string::npos) return true;
    return false;
}

int fcCountId(const std::vector<Card>& pile, int id) {
    int n = 0;
    for (const Card& c : pile) n += c.id == id;
    return n;
}

bool fcLogHas(Game& g, const std::string& part) {
    for (const std::string& line : g.takeLog()) if (line.find(part) != std::string::npos) return true;
    return false;
}

// A compiled card (the generic text compiler) used as scenery next to the scripted ones.
Card fcCompiledCreature(const std::string& name, LandscapeType ls, int cost, int atk, int def, const std::string& text) { return creatureText(1, name, cost, atk, def, text, ls); }

Card fcCompiledBuilding(int id, const std::string& name, LandscapeType ls, int cost, const std::string& text) {
    Card c = building(id, name, ls, cost);
    return withText(c, text);
}

constexpr std::array<LandscapeType, 4> fcCornBlue{fcCorn, fcBlue, fcBlue, fcBlue};
constexpr std::array<LandscapeType, 4> fcAllCorn = kAllCorn;

// ---------------------------------------------------------------- Heroes

void testFcFionna() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn, hero(Fionna, "Fionna"));
    fcPut(g, 0, 0, creature(1, "Rainbow", fcRainbow, 0, 2, 5));
    fcPut(g, 0, 1, creature(2, "Blue", fcBlue, 0, 2, 5));
    fcPut(g, 1, 0, creature(3, "Foe rainbow", fcRainbow, 0, 2, 5));
    CHECK(g.effectiveAttack(0, 0) == 3);                    // one Landscape type: Rainbow Creatures have +1 ATK
    CHECK(g.effectiveAttack(0, 1) == 2);                    // only Rainbow Creatures
    CHECK(g.effectiveAttack(1, 0) == 2);                    // only her player's Creatures
    CHECK(!g.canUseHero().ok);                              // passive: there is nothing to use

    g.mutablePlayerForTests(0).landscapes[1] = fcCorn;      // a second Landscape type: the bonus is gone
    CHECK(g.effectiveAttack(0, 0) == 2);
    fcLane(g, 0, 1).faceDown = true;                        // a face-down Landscape has no type
    CHECK(g.effectiveAttack(0, 0) == 3);
    fcLane(g, 0, 1).faceDown = false;
    g.mutablePlayerForTests(0).landscapes[1] = fcBlue;
    CHECK(g.effectiveAttack(0, 0) == 3);

    fcPutBuilding(g, 0, 3, fcCard(Farmhouse));              // Farmhouse is an additional Cornfield Landscape: two types now
    CHECK(g.effectiveAttack(0, 0) == 2);

    Game h = fcGame(kAllBlue, kAllCorn, hero(Fionna, "Fionna"));
    fcPut(h, 0, 0, fcCard(TinyElephant));                   // Tiny Elephant is a Rainbow Creature
    CHECK(h.effectiveAttack(0, 0) == 3);
    fcPut(h, 0, 1, creature(2, "Blue", fcBlue, 0, 2, 5));
    fcPutBuilding(h, 0, 1, fcCard(CharmingCity));           // Charming City turns the Creature of its Lane into a Rainbow Creature
    CHECK(h.effectiveAttack(0, 1) == 3);
    CHECK(h.effectiveAttack(0, 2) == 0);                    // an empty Lane
}

void testFcCake() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn, hero(Cake, "Cake"));
    for (int i = 0; i < 3; ++i) {
        fcPut(g, 0, i, creature(1, "C" + std::to_string(i), fcBlue, 0, 1, 8));
        fcLane(g, 0, i).damage = 3;
    }
    fcPutBuilding(g, 0, 0, building(900, "Hall", fcBlue, 0));
    g.mutablePlayerForTests(0).hand = {building(901, "Hut", fcBlue, 0), spell(9100, "Nothing", fcRainbow, 0), building(902, "Shed", fcBlue, 0)};
    CHECK(g.playCard(0, 2).ok);                              // playing a Building into Lane 3 heals the Creatures in Lanes with a Building
    CHECK(fcLane(g, 0, 0).damage == 1 && fcLane(g, 0, 2).damage == 1);
    CHECK(fcLane(g, 0, 1).damage == 3);                      // Lane 2 has no Building
    CHECK(g.playCard(0, 0).ok);                              // a Spell is not a Building
    CHECK(fcLane(g, 0, 0).damage == 1 && fcLane(g, 0, 1).damage == 3);
    CHECK(g.playCard(0, 1).ok);                              // Lane 2 gets its Building: its Creature heals now too (the new Building counts)
    CHECK(fcLane(g, 0, 1).damage == 1 && fcLane(g, 0, 0).damage == 0 && fcLane(g, 0, 2).damage == 0);   // and the others heal again, to 0

    // The opponent playing a Building does not trigger Cake.
    Game h = fcGame(kAllBlue, kAllCorn, hero(Cake, "Cake"));
    fcPut(h, 0, 0, creature(1, "C", fcBlue, 0, 1, 8));
    fcLane(h, 0, 0).damage = 3;
    fcLane(h, 0, 0).exhausted = true;
    fcPutBuilding(h, 0, 0, building(900, "Hall", fcBlue, 0));
    CHECK(h.endTurn().ok && h.activePlayer() == 1);
    h.mutablePlayerForTests(1).hand = {building(903, "Their hut", fcCorn, 0)};
    CHECK(h.playCard(0, 0).ok);
    CHECK(fcLane(h, 0, 0).damage == 3);
}

// ---------------------------------------------------------------- Fionna: Creatures

void testFcTheDog() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(TheDog));
    fcPut(g, 1, 0, creature(1, "Foe", fcCorn, 0, 1, 5));
    fcPutBuilding(g, 1, 0, fcCard(OilRefinery));
    fcPut(g, 1, 1, creature(2, "Foe2", fcCorn, 0, 1, 5));
    fcPutBuilding(g, 1, 1, fcCard(OilRefinery));
    fcPutBuilding(g, 0, 0, fcCard(OilRefinery));            // its own Building in the same Lane is not opposing
    fcPut(g, 0, 1, creature(3, "Friend", fcBlue, 0, 1, 5));
    CHECK(g.effectiveDefense(1, 0) == 5 + 4 && g.effectiveDefense(1, 1) == 5 + 4);   // two Oil Refineries: +2 DEF each, for each of them
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.activate(0, false).ok);                         // FLOOP: the opposing Building of this Lane loses all abilities
    CHECK(g.effectiveDefense(1, 0) == 5);                   // that Oil Refinery gives nothing now
    CHECK(g.effectiveDefense(1, 1) == 5 + 4);               // the one of Lane 2 still counts both Oil Refineries by name
    CHECK(g.effectiveDefense(0, 0) == 7 + 2);               // its own Building in the same Lane is not an opposing one
    CHECK(g.effectiveDefense(0, 1) == 5);

    // The Building stays without abilities during the opponent's turn: The Dog is Flooped until its owner's next turn.
    CHECK(g.endTurn().ok && g.activePlayer() == 1);
    CHECK(g.effectiveDefense(1, 0) == 5);
    g.mutablePlayerForTests(1).hand.clear();
    CHECK(g.endTurn().ok && g.activePlayer() == 0);         // The Dog is ready again: the Building works again
    CHECK(g.effectiveDefense(1, 0) == 5 + 4);

    // A Building with a printed Floop ability cannot be used, and a Building that enters play does not trigger its enter effect.
    Game h = fcGame(kAllBlue, kAllCorn);
    fcPut(h, 0, 0, fcCard(TheDog));
    fcPut(h, 1, 0, fcPlain("Foe", fcCorn, 1, 9));
    const Card drawBuilding = fcCompiledBuilding(950, "Draw Hall", fcCorn, 0, "FLOOP >>> Draw a card.");
    CHECK(drawBuilding.abilityStatus == AbilityStatus::Supported);
    fcPutBuilding(h, 1, 0, drawBuilding);
    fcLane(h, 0, 0).exhausted = false;
    CHECK(h.activate(0, false).ok);
    CHECK(h.endTurn().ok && h.activePlayer() == 1);
    CHECK(!h.canActivate(0, true).ok);                      // "lost all abilities"
    const Card healHall = fcCompiledBuilding(951, "Heal Hall", fcCorn, 0, "When Heal Hall enters play, you heal 3 hit points.");
    CHECK(healHall.abilityStatus == AbilityStatus::Supported);
    h.mutablePlayerForTests(1).hp = 10;
    h.mutablePlayerForTests(1).hand = {healHall, healHall};
    CHECK(h.playCard(0, 0).ok);                             // Lane 1: across from the Flooped The Dog
    CHECK(h.player(1).hp == 10);
    CHECK(h.playCard(0, 1).ok);                             // Lane 2: no Dog across
    CHECK(h.player(1).hp == 13);

    // Not Flooped: no effect. Another Lane: no effect.
    Game k = fcGame(kAllBlue, kAllCorn);
    fcPut(k, 0, 0, fcCard(TheDog));
    fcPut(k, 1, 1, fcPlain("Foe", fcCorn, 1, 5));
    fcPutBuilding(k, 1, 1, fcCard(OilRefinery));
    CHECK(k.effectiveDefense(1, 1) == 5 + 2);
    CHECK(k.activate(0, false).ok);
    CHECK(k.effectiveDefense(1, 1) == 5 + 2);               // the Building is in Lane 2, The Dog in Lane 1
}

void testFcLonelyPanda() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hand = {fcCard(LonelyPanda)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.player(0).hand.size() == 1);                     // alone: draws a card
    Game h = fcGame(kAllBlue, kAllCorn);
    fcPut(h, 0, 1, fcPlain("Other", fcBlue, 1, 3));
    h.mutablePlayerForTests(0).hand = {fcCard(LonelyPanda)};
    CHECK(h.playCard(0, 0).ok);
    CHECK(h.player(0).hand.empty());                         // another Creature: nothing
    Game k = fcGame(kAllBlue, kAllCorn);
    fcPut(k, 0, 0, fcPlain("Replaced", fcBlue, 1, 3));
    fcPut(k, 1, 0, fcPlain("Foe", fcCorn, 1, 3));            // the opponent's Creatures are not "other Creatures you control"
    k.mutablePlayerForTests(0).hand = {fcCard(LonelyPanda)};
    CHECK(k.playCard(0, 0).ok);                              // it replaces the only other Creature: nothing else is in play
    CHECK(k.player(0).hand.size() == 1);
}

void testFcInfantScholar() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(InfantScholar));
    CHECK(g.effectiveAttack(0, 0) == 1);
    g.mutablePlayerForTests(0).hand = {creature(2, "Blue card", fcBlue, 0, 1, 3), spell(9100, "Rainbow spell", fcRainbow, 0)};
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.effectiveAttack(0, 0) == 1);                     // a Blue Plains card does not count
    CHECK(g.playCard(0, 0).ok);                              // a Rainbow Spell
    CHECK(g.effectiveAttack(0, 0) == 4);                     // +3 ATK
    CHECK(g.endTurn().ok);
    CHECK(g.endTurn().ok);                                   // next turn of A: nothing played yet
    CHECK(g.effectiveAttack(0, 0) == 1);
    // the opponent's Rainbow cards do not count
    Game h = fcGame(kAllBlue, kAllCorn);
    fcPut(h, 0, 0, fcCard(InfantScholar));
    fcLane(h, 0, 0).exhausted = true;
    CHECK(h.endTurn().ok);
    h.mutablePlayerForTests(1).hand = {spell(9100, "Rainbow spell", fcRainbow, 0)};
    CHECK(h.playCard(0, 0).ok);
    CHECK(h.effectiveAttack(0, 0) == 1);
}

void testFcTinyElephant() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(TinyElephant));
    fcPut(g, 0, 1, fcPlain("Plain blue", fcBlue, 1, 3));
    CHECK(g.creatureHasType(0, 0, fcRainbow) && g.creatureHasType(0, 0, fcBlue) && !g.creatureHasType(0, 0, fcCorn));
    CHECK(g.creatureTypes(0, 0).size() == 2);
    CHECK(!g.creatureHasType(0, 1, fcRainbow));
    // the Landscape type of a Creature is read by auras, counts and targets
    fcPut(g, 0, 2, fcCompiledCreature("Cat Lady", fcBlue, 2, 1, 10, "Rainbow Creatures you control have +1 ATK."));
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveAttack(0, 1) == 1 && g.effectiveAttack(0, 2) == 1);
    const Card rainbowBuff = withText(spell(9101, "Rainbow Buff", fcRainbow, 0), "Target Rainbow Creature you control has +3 ATK this turn.");
    CHECK(rainbowBuff.abilityStatus == AbilityStatus::Supported);
    g.mutablePlayerForTests(0).hand = {rainbowBuff};
    CHECK(g.legalTargets(0).size() == 1 && g.legalTargets(0)[0].lane == 0);
    const Card blueBuff = withText(spell(9102, "Blue Buff", fcRainbow, 0), "Target Blue Plains Creature you control has +3 ATK this turn.");
    g.mutablePlayerForTests(0).hand = {blueBuff};
    CHECK(g.legalTargets(0).size() == 3);                    // it is also a Blue Plains Creature
    // an opposing Tiny Elephant counts for its own player only
    fcPut(g, 1, 0, fcCard(TinyElephant));
    CHECK(g.effectiveAttack(1, 0) == 2);
}

void testFcPsionicSwashbuckler() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 1, 0, fcPlain("Flooped foe", fcCorn, 1, 8));
    fcLane(g, 1, 0).flooped = fcLane(g, 1, 0).exhausted = true;
    fcPut(g, 1, 1, fcPlain("Ready foe", fcCorn, 1, 8));
    fcPut(g, 0, 2, fcPlain("Flooped friend", fcBlue, 1, 8));
    fcLane(g, 0, 2).flooped = fcLane(g, 0, 2).exhausted = true;
    g.mutablePlayerForTests(0).hand = {fcCard(PsionicSwashbuckler), fcCard(PsionicSwashbuckler)};
    CHECK(g.playCard(0, 3).ok);
    CHECK(fcPickPending(g, 2));                              // the two Flooped Creatures (friend first, then foe) can be chosen
    Game copy = g;                                           // the UI previews on a copy
    CHECK(fcPick(copy, 1) && fcLane(copy, 1, 0).damage == 3 && fcLane(copy, 0, 2).damage == 0);
    CHECK(fcLane(g, 1, 0).damage == 0 && g.pendingChoice() != nullptr);
    Game bot = g;
    CHECK(botResolveChoice(bot, 0) && fcLane(bot, 1, 0).damage == 3 && fcLane(bot, 0, 2).damage == 0);   // the bot hits the opponent's Creature
    CHECK(applyCommand(g, Command::decline()).ok);           // "you may": declined, no damage
    CHECK(fcLane(g, 1, 0).damage == 0 && fcLane(g, 0, 2).damage == 0 && !g.pendingChoice());
    // it can kill, and it can hit its own Creature if the player insists
    fcLane(g, 1, 0).damage = 6;
    CHECK(g.playCard(0, 0).ok && fcPick(g, 0));              // the player may even pick his own Creature
    CHECK(fcLane(g, 0, 2).damage == 3 && fcLane(g, 1, 0).damage == 6);
    ScriptAccess(g).actionsLeft() += 1;
    g.mutablePlayerForTests(0).hand = {fcCard(PsionicSwashbuckler)};
    CHECK(g.playCard(0, 1).ok && fcPick(g, 1));
    CHECK(!g.player(1).lanes[0].creature);

    Game h = fcGame(kAllBlue, kAllCorn);                     // no Flooped Creature: nothing to choose
    fcPut(h, 1, 0, fcPlain("Ready foe", fcCorn, 1, 8));
    h.mutablePlayerForTests(0).hand = {fcCard(PsionicSwashbuckler)};
    CHECK(h.playCard(0, 0).ok && !h.pendingChoice());
    Game k = fcGame(kAllBlue, kAllCorn);                     // a protected Creature (Cave of Solitude) cannot be targeted
    fcPut(k, 1, 0, fcPlain("Shielded foe", fcCorn, 1, 8));
    fcLane(k, 1, 0).flooped = fcLane(k, 1, 0).exhausted = fcLane(k, 1, 0).shielded = true;
    k.mutablePlayerForTests(0).hand = {fcCard(PsionicSwashbuckler)};
    CHECK(k.playCard(0, 0).ok && !k.pendingChoice());
}

void testFcBusinessDog() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).hand = {fcCard(BusinessDog), spell(9100, "Puppy Love", fcRainbow, 0), creature(5, "Dogboy", fcBlue, 0, 1, 3), creature(6, "Cat", fcBlue, 0, 1, 3)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveAttack(0, 0) == 1 + 2);                 // itself: "Dog" is in its title
    CHECK(g.playCard(0, 0).ok);                              // "Puppy"
    CHECK(g.effectiveAttack(0, 0) == 1 + 4);
    CHECK(g.playCard(0, 1).ok);                              // "Dogboy"
    CHECK(g.effectiveAttack(0, 0) == 1 + 6);
    CHECK(g.playCard(0, 2).ok);                              // "Cat": nothing
    CHECK(g.effectiveAttack(0, 0) == 1 + 6);
    CHECK(g.endTurn().ok);
    CHECK(g.endTurn().ok);
    CHECK(g.effectiveAttack(0, 0) == 1);                     // a new turn: nothing played yet
    // already in play: cards played earlier in the turn count, the opponent's do not
    Game h = fcGame(kAllBlue, kAllCorn);
    fcPut(h, 0, 0, fcCard(BusinessDog));
    h.mutablePlayerForTests(0).hand = {creature(5, "Hot Dog Stand", fcBlue, 0, 1, 3)};
    CHECK(h.playCard(0, 1).ok);
    CHECK(h.effectiveAttack(0, 0) == 3);
}

void testFcFiddlingFerret() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(FiddlingFerret));
    g.mutablePlayerForTests(0).hand = {creature(2, "Blue card", fcBlue, 0, 1, 3), spell(9100, "Rainbow spell", fcRainbow, 0)};
    const int deckBefore = static_cast<int>(g.player(0).deck.size());
    CHECK(g.activate(0, false).ok);
    CHECK(static_cast<int>(g.player(0).deck.size()) == deckBefore - 1 && g.player(0).hand.size() == 3);   // draws a card...
    CHECK(fcPickPending(g, 3) && g.pendingChoice()->player == 0);                                          // ...then discards one
    CHECK(!g.drawWithActions(1).ok);
    const int actions = g.actionsLeft();
    Game blue = g;
    CHECK(fcPick(blue, 0));                                  // a non-Rainbow card: no action
    CHECK(blue.actionsLeft() == actions && blue.player(0).hand.size() == 2 && blue.player(0).discard.size() == 1);
    CHECK(fcPick(g, 1));                                     // the Rainbow Spell: +1 action
    CHECK(g.actionsLeft() == actions + 1 && g.player(0).hand.size() == 2);
    CHECK(!g.canActivate(0, false).ok);                      // Floop: once, it is exhausted now
    // the bot gives away the Rainbow card (it pays an action back)
    Game bot = fcGame(kAllBlue, kAllCorn);
    fcPut(bot, 0, 0, fcCard(FiddlingFerret));
    bot.mutablePlayerForTests(0).hand = {creature(2, "Blue card", fcBlue, 1, 1, 3), spell(9100, "Rainbow spell", fcRainbow, 0)};
    CHECK(bot.activate(0, false).ok && botResolveChoice(bot, 0));
    CHECK(bot.actionsLeft() == config::kActionsPerTurn + 1);
    // empty deck and empty hand: nothing to draw, nothing to discard
    Game e = fcGame(kAllBlue, kAllCorn);
    fcPut(e, 0, 0, fcCard(FiddlingFerret));
    e.mutablePlayerForTests(0).deck.clear();
    CHECK(e.activate(0, false).ok && !e.pendingChoice());
    // empty deck but a card in hand: it must still be discarded
    Game f = fcGame(kAllBlue, kAllCorn);
    fcPut(f, 0, 0, fcCard(FiddlingFerret));
    f.mutablePlayerForTests(0).deck.clear();
    f.mutablePlayerForTests(0).hand = {spell(9100, "Rainbow spell", fcRainbow, 0)};
    CHECK(f.activate(0, false).ok && fcPickPending(f, 1) && fcPick(f, 0));
    CHECK(f.actionsLeft() == config::kActionsPerTurn + 1);
}

void testFcWoadicWeirdo() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(WoadicWeirdo));
    fcPut(g, 0, 1, fcCard(InfantScholar));
    const Card cornCard = creature(7, "Corn card", fcCorn, 2, 1, 3);
    g.mutablePlayerForTests(0).hand = {cornCard, creature(8, "Blue card", fcBlue, 1, 1, 3)};
    CHECK(!g.canPlay(0, 2).ok);                              // two Cornfield Landscapes are needed: there are none
    CHECK(g.activate(0, false).ok && fcPickPending(g, 2));
    CHECK(fcPick(g, 0));                                     // reveal the Cornfield card
    CHECK(g.player(0).hand[0].landscape == fcRainbow);       // it has no Landscape type: any two Landscapes pay for it
    CHECK(g.player(0).hand[1].landscape == fcBlue);
    CHECK(g.canPlay(0, 2).ok);
    CHECK(g.playCard(0, 2).ok);
    CHECK(g.effectiveAttack(0, 1) == 1 + 3);                 // it was a Rainbow card played this turn (Infant Scholar)
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->landscape == fcRainbow);
    CHECK(g.endTurn().ok);                                   // until the end of the turn: every card goes back to its printed type
    CHECK(g.player(0).lanes[2].creature->landscape == fcCorn && !g.player(0).lanes[2].creature->printedLandscape);

    Game h = fcGame(kAllBlue, kAllCorn);                     // a card that stays in hand is restored too
    fcPut(h, 0, 0, fcCard(WoadicWeirdo));
    h.mutablePlayerForTests(0).hand = {creature(7, "Corn card", fcCorn, 2, 1, 3)};
    CHECK(h.activate(0, false).ok && fcPick(h, 0));
    CHECK(h.player(0).hand[0].landscape == fcRainbow);
    CHECK(h.endTurn().ok);
    CHECK(h.player(0).hand[0].landscape == fcCorn && !h.player(0).hand[0].printedLandscape);
    CHECK(h.player(1).hand.empty() || h.player(1).hand[0].landscape != fcRainbow);

    Game e = fcGame(kAllBlue, kAllCorn);                     // an empty hand: nothing to reveal
    fcPut(e, 0, 0, fcCard(WoadicWeirdo));
    CHECK(!e.canActivate(0, false).ok);

    Game r = fcGame(kAllBlue, kAllCorn);                     // a card that is already Rainbow is just revealed
    fcPut(r, 0, 0, fcCard(WoadicWeirdo));
    r.mutablePlayerForTests(0).hand = {spell(9100, "Rainbow spell", fcRainbow, 0)};
    CHECK(r.activate(0, false).ok && fcPick(r, 0) && !r.player(0).hand[0].printedLandscape);

    // with Fiddling Ferret: discarding the card made Rainbow gains an action
    Game f = fcGame(kAllBlue, kAllCorn);
    fcPut(f, 0, 0, fcCard(WoadicWeirdo));
    fcPut(f, 0, 1, fcCard(FiddlingFerret));
    f.mutablePlayerForTests(0).hand = {creature(7, "Corn card", fcCorn, 2, 1, 3)};
    CHECK(f.activate(0, false).ok && fcPick(f, 0));
    CHECK(f.activate(1, false).ok && fcPickPending(f, 2));
    CHECK(fcPick(f, 0));
    CHECK(f.actionsLeft() == config::kActionsPerTurn + 1);
}

void testFcVampireLord() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(VampireLord));
    fcPut(g, 1, 0, creature(1, "Foe", fcCorn, 0, 3, 20));
    CHECK(g.endTurn().ok);                                   // it attacks: deals 1, takes 3 and heals 1 (the damage it dealt)
    CHECK(fcLane(g, 1, 0).damage == 1 && fcLane(g, 0, 0).damage == 3 - 1);

    Game d = fcGame(kAllBlue, kAllCorn);                     // defending counts too
    fcPut(d, 0, 0, fcCard(VampireLord));
    fcLane(d, 0, 0).exhausted = true;
    fcPut(d, 1, 0, creature(1, "Foe", fcCorn, 0, 3, 20));
    CHECK(d.endTurn().ok && d.activePlayer() == 1);
    CHECK(d.endTurn().ok);
    CHECK(fcLane(d, 1, 0).damage == 1 && fcLane(d, 0, 0).damage == 3 - 1);

    Game h = fcGame(kAllBlue, kAllCorn);                     // damage to the opponent heals too
    fcPut(h, 0, 0, fcCard(VampireLord));
    fcLane(h, 0, 0).damage = 3;
    CHECK(h.endTurn().ok);
    CHECK(h.player(1).hp == config::kStartingHp - 1 && fcLane(h, 0, 0).damage == 2);

    Game z = fcGame(kAllBlue, kAllCorn);                     // a Creature that deals no damage heals nothing
    fcPut(z, 0, 0, creature(fcids::VampireLord, "Vampire Lord", fcRainbow, 2, 0, 8));
    z.mutablePlayerForTests(0).lanes[0].creature->abilityStatus = AbilityStatus::Supported;
    fcLane(z, 0, 0).damage = 3;
    CHECK(z.endTurn().ok);
    CHECK(fcLane(z, 0, 0).damage == 3);

    Game o = fcGame(kAllBlue, kAllCorn);                     // only Vampire Lord heals: another Creature's damage does not
    fcPut(o, 0, 0, fcCard(VampireLord));
    fcPut(o, 0, 1, fcPlain("Mate", fcBlue, 2, 9));
    fcLane(o, 0, 0).exhausted = true;
    fcLane(o, 0, 0).damage = 3;
    CHECK(o.endTurn().ok);
    CHECK(fcLane(o, 0, 0).damage == 3);
}

void testFcEmboldenedRetriever() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(EmboldenedRetriever));
    const std::size_t hand = g.player(0).hand.size();
    CHECK(g.endTurn().ok);                                   // it attacks: "you may draw a card", asked before any damage
    CHECK(fcPickPending(g, 1) && g.pendingChoice()->player == 0 && g.pendingChoice()->optional);
    CHECK(g.player(1).hp == config::kStartingHp);            // the attack waits for the decision
    Game declined = g;
    CHECK(applyCommand(declined, Command::decline()).ok);
    CHECK(declined.player(0).hand.size() == hand && declined.player(1).hp == config::kStartingHp - 2);
    CHECK(fcPick(g, 0));
    CHECK(g.player(0).hand.size() == hand + 1 && g.player(1).hp == config::kStartingHp - 2);
    CHECK(g.activePlayer() == 1);

    Game b = fcGame(kAllBlue, kAllCorn);                     // the bot draws
    fcPut(b, 0, 0, fcCard(EmboldenedRetriever));
    CHECK(b.endTurn().ok && botResolveChoice(b, 0));
    CHECK(b.player(0).hand.size() == 1);

    Game e = fcGame(kAllBlue, kAllCorn);                     // nothing to draw: nothing is asked
    fcPut(e, 0, 0, fcCard(EmboldenedRetriever));
    e.mutablePlayerForTests(0).deck.clear();
    CHECK(e.endTurn().ok && !e.pendingChoice() && e.player(1).hp == config::kStartingHp - 2);
}

void testFcImpossiblePossum() {
    using namespace fcids;
    const Card smite = withText(spell(9101, "Smite", fcRainbow, 0), "Destroy target creature.");
    const Card bounce = withText(spell(9102, "Bounce", fcRainbow, 0), "Return target creature to its owner's hand.");
    // destroyed in play: the Possum went into the discard pile, discarding a card brings it back
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(ImpossiblePossum));
    g.mutablePlayerForTests(0).hand = {smite, creature(2, "Spare", fcBlue, 0, 1, 3)};
    CHECK(g.playCardWithTargets(0, 0, {fcT(0, 0)}).ok);
    CHECK(fcPickPending(g, 1) && g.pendingChoice()->optional && g.pendingChoice()->player == 0);   // exactly one question
    Game declined = g;
    CHECK(applyCommand(declined, Command::decline()).ok && fcCountId(declined.player(0).discard, ImpossiblePossum) == 1 && declined.player(0).hand.size() == 1);
    CHECK(fcPick(g, 0));
    CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].id == ImpossiblePossum);
    CHECK(fcCountId(g.player(0).discard, ImpossiblePossum) == 0 && fcCountId(g.player(0).discard, 2) == 1 && !g.pendingChoice());

    Game e = fcGame(kAllBlue, kAllCorn);                     // nothing to discard: it stays in the discard pile
    fcPut(e, 0, 0, fcCard(ImpossiblePossum));
    e.mutablePlayerForTests(0).hand = {smite};
    CHECK(e.playCardWithTargets(0, 0, {fcT(0, 0)}).ok && !e.pendingChoice() && fcCountId(e.player(0).discard, ImpossiblePossum) == 1);

    Game r = fcGame(kAllBlue, kAllCorn);                     // returned to its owner's hand: it never goes into the discard pile
    fcPut(r, 0, 0, fcCard(ImpossiblePossum));
    r.mutablePlayerForTests(0).hand = {bounce, creature(2, "Spare", fcBlue, 0, 1, 3)};
    CHECK(r.playCardWithTargets(0, 0, {fcT(0, 0)}).ok && !r.pendingChoice());

    Game p = fcGame(kAllBlue, kAllCorn);                     // replaced by another Creature: it goes into the discard pile
    fcPut(p, 0, 0, fcCard(ImpossiblePossum));
    p.mutablePlayerForTests(0).hand = {creature(3, "Newcomer", fcBlue, 0, 1, 3), creature(2, "Spare", fcBlue, 0, 1, 3)};
    CHECK(p.playCard(0, 0).ok && fcPickPending(p, 1));
    CHECK(fcPick(p, 0));
    CHECK(fcCountId(p.player(0).hand, ImpossiblePossum) == 1 && p.player(0).lanes[0].creature->id == 3);

    Game h = fcGame(kAllBlue, kAllCorn);                     // discarded from the hand
    h.mutablePlayerForTests(0).hand = {fcCard(ImpossiblePossum), creature(2, "Spare", fcBlue, 0, 1, 3)};
    ScriptAccess(h).discardFromHand(0, 0);
    CHECK(fcPickPending(h, 1));                              // the Possum itself is no longer in the hand: only the other card can pay
    CHECK(fcPick(h, 0));
    CHECK(fcCountId(h.player(0).hand, ImpossiblePossum) == 1 && h.player(0).hand.size() == 1);

    Game o = fcGame(kAllBlue, kAllCorn);                     // the owner decides, even when the opponent destroys it
    fcPut(o, 1, 0, fcCard(ImpossiblePossum));
    o.mutablePlayerForTests(1).hand = {creature(2, "Spare", fcBlue, 0, 1, 3)};
    o.mutablePlayerForTests(0).hand = {smite};
    CHECK(o.playCardWithTargets(0, 0, {fcT(1, 0)}).ok);
    CHECK(fcPickPending(o, 1) && o.pendingChoice()->player == 1);
    CHECK(fcPick(o, 0) && fcCountId(o.player(1).hand, ImpossiblePossum) == 1);

    Game c = fcGame(kAllBlue, kAllCorn);                     // discarding a second Possum as the cost asks again (finite)
    fcPut(c, 0, 0, fcCard(ImpossiblePossum));
    c.mutablePlayerForTests(0).hand = {smite, fcCard(ImpossiblePossum)};
    CHECK(c.playCardWithTargets(0, 0, {fcT(0, 0)}).ok && fcPickPending(c, 1));
    CHECK(fcPick(c, 0));
    CHECK(fcCountId(c.player(0).hand, ImpossiblePossum) == 1 && fcCountId(c.player(0).discard, ImpossiblePossum) == 1);
    CHECK(c.pendingChoice() == nullptr || c.pendingChoice()->options.empty() == false);
}

void testFcWoadicEnchantress() {
    using namespace fcids;
    const Card floopDraw = fcCompiledCreature("Floop Draw", fcCorn, 0, 1, 5, "FLOOP >>> Draw a card.");
    const Card payDraw = fcCompiledCreature("Pay Draw", fcCorn, 0, 1, 5, "Pay 1 action >>> Draw a card.");
    CHECK(floopDraw.abilityStatus == AbilityStatus::Supported && payDraw.abilityStatus == AbilityStatus::Supported);
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcCard(WoadicEnchantress));
    fcPut(g, 1, 0, floopDraw);
    fcPut(g, 1, 1, floopDraw);
    fcPut(g, 1, 2, payDraw);
    fcPut(g, 0, 2, payDraw);
    fcPut(g, 0, 1, floopDraw);
    fcPut(g, 0, 3, fcPlain("Other", fcBlue, 1, 3));
    fcLane(g, 0, 0).exhausted = true;
    CHECK(g.canActivate(1, false).ok);                       // Lane 2 is not her Lane
    CHECK(g.endTurn().ok && g.activePlayer() == 1);
    CHECK(!g.canActivate(0, false).ok);                      // the Creature across her cannot use its Floop ability
    CHECK(g.canActivate(1, false).ok);                       // another Lane can
    CHECK(g.canActivate(2, false).ok);                       // and a non-Floop ability is not affected
    // her own Lane: she has no ability, but a Floop Creature standing in a Lane she protects across from her is blocked on the other side as well
    Game h = fcGame(kAllBlue, kAllCorn);
    fcPut(h, 1, 1, fcCard(WoadicEnchantress));
    fcPut(h, 0, 1, floopDraw);
    fcPut(h, 0, 0, floopDraw);
    CHECK(!h.canActivate(1, false).ok && h.canActivate(0, false).ok);
    CHECK(h.canActivate(0, false).ok && h.activate(0, false).ok);
    // when she leaves play, the ability can be used again
    h.mutablePlayerForTests(1).lanes[1].creature.reset();
    CHECK(h.canActivate(1, false).ok);
    CHECK(h.activateWithTargets(1, false, {}).ok);
}

// ---------------------------------------------------------------- Cake: Creatures

void testFcLumbercaddy() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcCard(Lumbercaddy));
    fcPutBuilding(g, 0, 1, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(g, 1, 2, building(901, "Their hall", fcBlue, 0));
    fcLane(g, 0, 1).buildingFlooped = true;
    CHECK(g.canActivate(0, false).ok);
    CHECK(g.activate(0, false).ok);
    CHECK(fcPickPending(g, 3));                              // Lanes 1, 3 and 4 have no Building (the opponent's are not Lanes of yours)
    Game copy = g;
    CHECK(fcPick(g, 1));                                     // Lane 3
    CHECK(!g.player(0).lanes[1].building && g.player(0).lanes[2].building && g.player(0).lanes[2].building->id == 900);
    CHECK(g.player(0).lanes[2].buildingFlooped && !g.player(0).lanes[1].buildingFlooped);   // what was done to the Building goes with it
    CHECK(g.player(1).lanes[2].building && g.player(0).lanes[0].exhausted);
    CHECK(!g.canActivate(0, false).ok);
    CHECK(fcPick(copy, 0) && copy.player(0).lanes[0].building && copy.player(0).lanes[0].building->id == 900);   // any Lane without one, its own too

    Game two = fcGame(fcAllCorn, kAllBlue);                  // two Buildings: the player chooses which one moves
    fcPut(two, 0, 0, fcCard(Lumbercaddy));
    fcPutBuilding(two, 0, 1, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(two, 0, 2, building(901, "Hut", fcCorn, 0));
    CHECK(two.activate(0, false).ok && fcPickPending(two, 2) && fcPick(two, 1));
    CHECK(fcPickPending(two, 2) && fcPick(two, 0));          // Lanes 1 and 4 are left
    CHECK(two.player(0).lanes[0].building && two.player(0).lanes[0].building->id == 901 && two.player(0).lanes[1].building->id == 900);

    Game full = fcGame(fcAllCorn, kAllBlue);                 // every Lane already has a Building
    fcPut(full, 0, 0, fcCard(Lumbercaddy));
    for (int i = 0; i < 4; ++i) fcPutBuilding(full, 0, i, building(900 + i, "Hall", fcCorn, 0));
    CHECK(!full.canActivate(0, false).ok);
    Game none = fcGame(fcAllCorn, kAllBlue);                 // no Building of its own
    fcPut(none, 0, 0, fcCard(Lumbercaddy));
    fcPutBuilding(none, 1, 0, building(900, "Their hall", fcBlue, 0));
    CHECK(!none.canActivate(0, false).ok);

    Game ex = fcGame(fcAllCorn, kAllBlue);                   // an additional Building of a Lane can be the one that moves
    fcPut(ex, 0, 0, fcCard(Lumbercaddy));
    fcPutBuilding(ex, 0, 1, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(ex, 0, 1, building(901, "Hut", fcCorn, 0));   // front: Hut, additional: Hall
    CHECK(ex.activate(0, false).ok && fcPickPending(ex, 2));
    CHECK(fcPick(ex, 1));                                    // the additional one (Hall)
    CHECK(fcPickPending(ex, 3) && fcPick(ex, 0));
    CHECK(ex.player(0).lanes[1].building->id == 901 && ex.player(0).lanes[1].extraBuildings.empty() && ex.player(0).lanes[0].building->id == 900);
}

void testFcHelpingHand() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcCard(HelpingHand));
    CHECK(!g.canActivate(0, false).ok);                      // no Building in the discard pile
    g.mutablePlayerForTests(0).discard = {fcCard(BloodCastle), fcCard(Farmhouse), creature(5, "Creature", fcCorn, 0, 1, 3), fcCard(Farmhouse)};
    g.mutablePlayerForTests(1).discard = {fcCard(CabinOfManyWoods)};
    CHECK(g.canActivate(0, false).ok && g.activate(0, false).ok);
    CHECK(fcPickPending(g, 2));                              // Blood Castle and Farmhouse (once each); the opponent's pile is not yours
    CHECK(fcHasLabel(g, "Blood Castle") && fcHasLabel(g, "Farmhouse") && !fcHasLabel(g, "Cabin"));
    Game copy = g;
    CHECK(fcPick(g, 1));
    CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].id == Farmhouse && fcCountId(g.player(0).discard, Farmhouse) == 1);
    CHECK(fcPick(copy, 0) && copy.player(0).hand[0].id == BloodCastle);
    Game one = fcGame(fcAllCorn, kAllBlue);                  // a single Building: nothing to choose
    fcPut(one, 0, 0, fcCard(HelpingHand));
    one.mutablePlayerForTests(0).discard = {fcCard(BloodCastle)};
    CHECK(one.activate(0, false).ok && !one.pendingChoice() && one.player(0).hand.size() == 1 && one.player(0).discard.empty());
}

void testFcBurlyLumberjack() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcCard(BurlyLumberjack));
    g.mutablePlayerForTests(0).hand = {building(900, "Hall", fcCorn, 0), building(901, "Hut", fcCorn, 0), building(902, "Shed", fcCorn, 0)};
    CHECK(g.playCard(0, 0).ok && g.playCard(0, 0).ok);       // two Buildings in the Lane of Burly Lumberjack
    CHECK(g.player(0).lanes[0].building->id == 901 && g.player(0).lanes[0].extraBuildings.size() == 1 && g.player(0).lanes[0].extraBuildings[0].id == 900);
    CHECK(g.player(0).discard.empty() && g.buildingCount(0) == 2);
    CHECK(g.playCard(0, 1).ok);                              // another Lane: a Building there is replaced as usual
    CHECK(g.player(0).lanes[1].extraBuildings.empty() && g.buildingCount(0) == 3);
    // without Burly Lumberjack the new Building replaces the old one (and the old one goes to the discard pile)
    Game h = fcGame(fcAllCorn, kAllBlue);
    h.mutablePlayerForTests(0).hand = {building(900, "Hall", fcCorn, 0), building(901, "Hut", fcCorn, 0)};
    CHECK(h.playCard(0, 0).ok && h.playCard(0, 0).ok);
    CHECK(h.player(0).lanes[0].extraBuildings.empty() && h.player(0).discard.size() == 1);
    // the additional Buildings have every effect a Building has: two Oil Refineries in the same Lane
    Game o = fcGame(kAllBlue, kAllCorn);
    fcPut(o, 0, 0, creature(fcids::BurlyLumberjack, "Burly Lumberjack", fcBlue, 2, 2, 9));
    o.mutablePlayerForTests(0).lanes[0].creature->abilityStatus = AbilityStatus::Supported;
    Card freeOil = fcCard(OilRefinery);
    freeOil.cost = 0;
    o.mutablePlayerForTests(0).hand = {freeOil, freeOil};
    CHECK(o.playCard(0, 0).ok);
    CHECK(o.effectiveDefense(0, 0) == 9 + 2);
    CHECK(o.playCard(0, 0).ok);
    CHECK(o.effectiveDefense(0, 0) == 9 + 8);                // each of the two gives +2 for each of the two
    // destroying the front Building promotes the additional one
    ScriptAccess(o).destroyBuilding(0, 0);
    CHECK(o.player(0).lanes[0].building && o.player(0).lanes[0].extraBuildings.empty() && o.effectiveDefense(0, 0) == 9 + 2 && o.player(0).discard.size() == 1);
    ScriptAccess(o).destroyBuilding(0, 0);
    CHECK(!o.player(0).lanes[0].building && o.player(0).discard.size() == 2);
    // Burly Lumberjack of the opponent does not help
    Game f = fcGame(fcAllCorn, kAllBlue);
    fcPut(f, 1, 0, fcCard(BurlyLumberjack));
    f.mutablePlayerForTests(0).hand = {building(900, "Hall", fcCorn, 0), building(901, "Hut", fcCorn, 0)};
    CHECK(f.playCard(0, 0).ok && f.playCard(0, 0).ok && f.player(0).lanes[0].extraBuildings.empty());
}

void testFcMrSlicer() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcCard(MrSlicer));
    CHECK(!g.canActivate(0, false).ok);                      // nobody across
    fcPut(g, 1, 1, fcPlain("Elsewhere", fcBlue, 1, 9));
    CHECK(!g.canActivate(0, false).ok);                      // only the Creature in this Lane can be hit
    fcPut(g, 1, 0, fcPlain("Across", fcBlue, 1, 9));
    CHECK(g.canActivate(0, false).ok && g.activate(0, false).ok);
    CHECK(fcLane(g, 1, 0).damage == 2 && fcLane(g, 1, 1).damage == 0 && fcLane(g, 0, 0).exhausted);
    CHECK(!g.canActivate(0, false).ok);
    Game s = fcGame(fcAllCorn, kAllBlue);                    // a protected Creature cannot be a target
    fcPut(s, 0, 0, fcCard(MrSlicer));
    fcPut(s, 1, 0, fcPlain("Shielded", fcBlue, 1, 9));
    fcLane(s, 1, 0).shielded = true;
    CHECK(!s.canActivate(0, false).ok);
    Game k = fcGame(fcAllCorn, kAllBlue);                    // 2 damage can kill
    fcPut(k, 0, 0, fcCard(MrSlicer));
    fcPut(k, 1, 0, fcPlain("Weak", fcBlue, 1, 2));
    CHECK(k.activate(0, false).ok && !k.player(1).lanes[0].creature);
}

void testFcToughLumberjill() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPutBuilding(g, 0, 0, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(g, 0, 2, building(901, "Hut", fcCorn, 0));
    fcPutBuilding(g, 1, 1, building(902, "Their hall", fcBlue, 0));    // not yours
    g.mutablePlayerForTests(0).hand = {fcCard(ToughLumberjill)};
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.player(1).hp == config::kStartingHp - 2 && g.player(0).hp == config::kStartingHp);
    Game n = fcGame(fcAllCorn, kAllBlue);                    // no Building: no damage
    n.mutablePlayerForTests(0).hand = {fcCard(ToughLumberjill)};
    CHECK(n.playCard(0, 1).ok && n.player(1).hp == config::kStartingHp);
    Game b = fcGame(fcAllCorn, kAllBlue);                    // the additional Buildings of a Lane count
    fcPut(b, 0, 0, fcCard(BurlyLumberjack));
    fcPutBuilding(b, 0, 0, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(b, 0, 0, building(901, "Hut", fcCorn, 0));
    fcPutBuilding(b, 0, 3, building(902, "Shed", fcCorn, 0));
    b.mutablePlayerForTests(0).hand = {fcCard(ToughLumberjill)};
    CHECK(b.playCard(0, 1).ok && b.player(1).hp == config::kStartingHp - 3);
}

void testFcArcherDanica() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcCard(ArcherDanica));
    fcPut(g, 0, 3, fcPlain("Mine", fcCorn, 1, 4));
    fcPut(g, 1, 0, fcPlain("Foe A", fcBlue, 1, 5));
    fcPut(g, 1, 1, fcPlain("Foe B", fcBlue, 1, 3));
    fcPut(g, 1, 2, fcPlain("Foe C", fcBlue, 1, 10));
    CHECK(!g.canActivate(0, false).ok);                      // no Building to destroy
    fcPutBuilding(g, 0, 1, building(900, "Hall", fcCorn, 1));
    fcPutBuilding(g, 0, 2, building(901, "Hut", fcCorn, 0));
    fcPutBuilding(g, 1, 3, building(902, "Their hut", fcBlue, 0));
    CHECK(g.canActivate(0, false).ok && g.activate(0, false).ok);
    CHECK(fcPickPending(g, 2));                              // which of your own Buildings (not the opponent's)
    CHECK(fcPick(g, 1));
    CHECK(!g.player(0).lanes[2].building && g.player(0).lanes[1].building && fcCountId(g.player(0).discard, 901) == 1);
    CHECK(fcLane(g, 1, 0).damage == 3 && !g.player(1).lanes[1].creature && fcLane(g, 1, 2).damage == 3);   // 3 damage to each opposing Creature
    CHECK(fcLane(g, 0, 3).damage == 0 && g.player(1).lanes[3].building);                                  // not to its own, not to the opposing Building
    CHECK(fcLane(g, 0, 0).exhausted);                        // FLOOP
    Game one = fcGame(fcAllCorn, kAllBlue);                  // a single Building: it is the one destroyed, nothing to choose
    fcPut(one, 0, 0, fcCard(ArcherDanica));
    fcPut(one, 1, 0, fcPlain("Foe", fcBlue, 1, 9));
    fcPutBuilding(one, 0, 1, building(900, "Hall", fcCorn, 0));
    CHECK(one.activate(0, false).ok && !one.pendingChoice() && !one.player(0).lanes[1].building && fcLane(one, 1, 0).damage == 3);
    Game ex = fcGame(fcAllCorn, kAllBlue);                   // an additional Building can be the one that is destroyed
    fcPut(ex, 0, 0, fcCard(ArcherDanica));
    fcPut(ex, 1, 0, fcPlain("Foe", fcBlue, 1, 9));
    fcPutBuilding(ex, 0, 1, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(ex, 0, 1, building(901, "Hut", fcCorn, 0));
    CHECK(ex.activate(0, false).ok && fcPickPending(ex, 2) && fcPick(ex, 1));
    CHECK(ex.player(0).lanes[1].building->id == 901 && ex.player(0).lanes[1].extraBuildings.empty() && fcCountId(ex.player(0).discard, 900) == 1);
}

void testFcPiedPiper() {
    using namespace fcids;
    auto board = [](bool withFlooped) {
        Game g = fcGame(fcAllCorn, kAllBlue);
        fcPut(g, 0, 0, fcCard(PiedPiper));
        fcPut(g, 1, 0, creature(1, "Defender", fcBlue, 0, 2, 6));
        if (withFlooped) {
            fcPut(g, 0, 1, creature(2, "Brute", fcCorn, 0, 5, 5));
            fcLane(g, 0, 1).flooped = fcLane(g, 0, 1).exhausted = true;
        }
        return g;
    };
    Game g = board(true);
    CHECK(g.endTurn().ok);                                   // Pied Piper attacks an opposing Creature
    CHECK(fcPickPending(g, 1) && g.pendingChoice()->optional && g.pendingChoice()->player == 0);
    CHECK(fcLane(g, 1, 0).damage == 0);                      // nothing happens before the decision
    Game declined = g;
    CHECK(applyCommand(declined, Command::decline()).ok);    // Pied Piper itself fights
    CHECK(fcLane(declined, 1, 0).damage == 1 && fcLane(declined, 0, 0).damage == 2 && fcLane(declined, 0, 1).damage == 0);
    Game bot = g;
    CHECK(botResolveChoice(bot, 0));                         // the Brute is worth more than Pied Piper
    CHECK(fcLane(bot, 1, 0).damage == 5);
    CHECK(fcPick(g, 0));                                     // the Flooped Brute attacks instead
    CHECK(fcLane(g, 1, 0).damage == 5 && fcLane(g, 0, 1).damage == 2 && fcLane(g, 0, 0).damage == 0);
    CHECK(g.activePlayer() == 1 && !g.pendingChoice());

    Game n = board(false);                                   // no Flooped Creature: nothing to choose
    CHECK(n.endTurn().ok && !n.pendingChoice() && fcLane(n, 1, 0).damage == 1);
    Game e = board(true);                                    // attacking an empty Lane (the opponent): no question
    e.mutablePlayerForTests(1).lanes[0].creature.reset();
    CHECK(e.endTurn().ok && !e.pendingChoice() && e.player(1).hp == config::kStartingHp - 1);
    Game s = board(true);                                    // a protected Creature cannot be attacked: nothing to take over
    fcLane(s, 1, 0).shielded = true;
    CHECK(s.endTurn().ok && !s.pendingChoice());

    Game r = board(true);                                    // the Creature that attacks instead has its own "when attacks" effects
    fcPut(r, 0, 1, creature(fcids::EmboldenedRetriever, "Emboldened Retriever", fcBlue, 2, 2, 7));
    r.mutablePlayerForTests(0).lanes[1].creature->abilityStatus = AbilityStatus::Supported;
    fcLane(r, 0, 1).flooped = fcLane(r, 0, 1).exhausted = true;
    const std::size_t hand = r.player(0).hand.size();
    CHECK(r.endTurn().ok && fcPickPending(r, 1) && fcPick(r, 0));
    CHECK(fcPickPending(r, 1));                              // Emboldened Retriever: "you may draw a card"
    CHECK(fcLane(r, 1, 0).damage == 0);                      // the attack still waits
    CHECK(fcPick(r, 0) && r.player(0).hand.size() == hand + 1);
    CHECK(fcLane(r, 1, 0).damage == 2 && fcLane(r, 0, 1).damage == 2);
}

// ---------------------------------------------------------------- Spells

void testFcFriendshipBracelet() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcPlain("Hurt", fcCorn, 1, 8));
    fcPut(g, 0, 1, fcPlain("Fresh", fcCorn, 1, 8));
    fcPut(g, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    fcLane(g, 0, 0).damage = 5;
    g.mutablePlayerForTests(0).hand = {fcCard(FriendshipBracelet)};
    CHECK(g.targetSpecs(0).size() == 2);
    CHECK(!g.playCardWithTargets(0, 0, {fcT(0, 0), fcT(1, 0)}).ok);   // both Creatures must be yours
    CHECK(g.playCardWithTargets(0, 0, {fcT(0, 0), fcT(0, 1)}).ok);
    CHECK(fcPickPending(g, 6) && g.pendingChoice()->player == 0);      // every way to share the 5 damage between them (0..5)
    Game copy = g;
    CHECK(fcPick(g, 2));                                     // 2 stay on the first Creature, 3 go to the second
    CHECK(fcLane(g, 0, 0).damage == 2 && fcLane(g, 0, 1).damage == 3);
    CHECK(fcPick(copy, 5));                                  // all of it can move too (and the other way round)
    CHECK(fcLane(copy, 0, 0).damage == 5 && fcLane(copy, 0, 1).damage == 0);
    Game bot = fcGame(fcAllCorn, kAllBlue);
    fcPut(bot, 0, 0, fcPlain("Hurt", fcCorn, 1, 8));
    fcPut(bot, 0, 1, fcPlain("Fresh", fcCorn, 1, 8));
    fcLane(bot, 0, 0).damage = 6;
    bot.mutablePlayerForTests(0).hand = {fcCard(FriendshipBracelet)};
    CHECK(bot.playCardWithTargets(0, 0, {fcT(0, 0), fcT(0, 1)}).ok && botResolveChoice(bot, 0));
    CHECK(fcLane(bot, 0, 0).damage == 3 && fcLane(bot, 0, 1).damage == 3);   // the bot shares it evenly

    Game k = fcGame(fcAllCorn, kAllBlue);                    // damage can be moved onto a Creature until it is destroyed
    fcPut(k, 0, 0, fcPlain("A", fcCorn, 1, 8));
    fcPut(k, 0, 1, fcPlain("B", fcCorn, 1, 8));
    fcLane(k, 0, 0).damage = fcLane(k, 0, 1).damage = 7;
    k.mutablePlayerForTests(0).hand = {fcCard(FriendshipBracelet)};
    CHECK(k.playCardWithTargets(0, 0, {fcT(0, 0), fcT(0, 1)}).ok && fcPickPending(k, 15) && fcPick(k, 0));
    CHECK(!k.player(0).lanes[1].creature && fcLane(k, 0, 0).damage == 0);

    Game same = fcGame(fcAllCorn, kAllBlue);                 // the same Creature twice: two different ones are needed
    fcPut(same, 0, 0, fcPlain("A", fcCorn, 1, 8));
    fcLane(same, 0, 0).damage = 3;
    same.mutablePlayerForTests(0).hand = {fcCard(FriendshipBracelet)};
    CHECK(same.playCardWithTargets(0, 0, {fcT(0, 0), fcT(0, 0)}).ok && !same.pendingChoice() && fcLane(same, 0, 0).damage == 3);
    Game zero = fcGame(fcAllCorn, kAllBlue);                 // no damage at all: nothing to swap
    fcPut(zero, 0, 0, fcPlain("A", fcCorn, 1, 8));
    fcPut(zero, 0, 1, fcPlain("B", fcCorn, 1, 8));
    zero.mutablePlayerForTests(0).hand = {fcCard(FriendshipBracelet)};
    CHECK(zero.playCardWithTargets(0, 0, {fcT(0, 0), fcT(0, 1)}).ok && !zero.pendingChoice());
    Game lonely = fcGame(fcAllCorn, kAllBlue);               // fewer than two Creatures of yours: it cannot be played
    fcPut(lonely, 0, 0, fcPlain("A", fcCorn, 1, 8));
    lonely.mutablePlayerForTests(0).hand = {fcCard(FriendshipBracelet)};
    CHECK(!lonely.playCardWithTargets(0, 0, {fcT(0, 0), fcT(0, 0)}).ok || !lonely.pendingChoice());
}

void testFcSingingSwordAndSwordBouquet() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcPlain("Mine", fcCorn, 1, 8));
    fcPut(g, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    g.mutablePlayerForTests(0).drawnThisTurn = 5;
    g.mutablePlayerForTests(0).hand = {fcCard(SingingSword), fcCard(SingingSword)};
    CHECK(g.playCardWithTargets(0, 0, {fcT(0, 0)}).ok);
    CHECK(g.effectiveAttack(0, 0) == 1 + 2);                 // 5 cards drawn: +1 ATK for every 2
    g.mutablePlayerForTests(0).drawnThisTurn = 1;
    CHECK(g.playCardWithTargets(0, 0, {fcT(1, 0)}).ok);      // any Creature, the opponent's too: 1 card is less than 2
    CHECK(g.effectiveAttack(1, 0) == 1);
    g.mutablePlayerForTests(0).drawnThisTurn = 4;
    g.mutablePlayerForTests(0).hand = {fcCard(SingingSword)};
    CHECK(g.playCardWithTargets(0, 0, {fcT(1, 0)}).ok && g.effectiveAttack(1, 0) == 3);
    CHECK(g.endTurn().ok);                                   // this turn only
    CHECK(g.effectiveAttack(0, 0) == 1 && g.effectiveAttack(1, 0) == 1);

    // the cards drawn are really counted: the draw of the turn and every other draw
    Game d = fcGame(fcAllCorn, kAllBlue);
    CHECK(d.player(0).drawnThisTurn == 1);                   // the draw at the start of the turn
    CHECK(d.drawWithActions(1).ok && d.player(0).drawnThisTurn == 2);
    ScriptAccess(d).drawCards(0, 3);
    CHECK(d.player(0).drawnThisTurn == 5);
    d.mutablePlayerForTests(0).hand = {fcCard(SwordBouquet)};
    fcPut(d, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    CHECK(d.playCardWithTargets(0, 0, {fcT(1, 0)}).ok && fcLane(d, 1, 0).damage == 5);   // Sword Bouquet: 1 damage for every card drawn this turn

    Game z = fcGame(fcAllCorn, kAllBlue);                    // nothing drawn: no damage; a kill
    fcPut(z, 1, 0, fcPlain("Foe", fcBlue, 1, 3));
    z.mutablePlayerForTests(0).drawnThisTurn = 0;
    z.mutablePlayerForTests(0).hand = {fcCard(SwordBouquet), fcCard(SwordBouquet)};
    CHECK(z.playCardWithTargets(0, 0, {fcT(1, 0)}).ok && fcLane(z, 1, 0).damage == 0);
    z.mutablePlayerForTests(0).drawnThisTurn = 3;
    CHECK(z.playCardWithTargets(0, 0, {fcT(1, 0)}).ok && !z.player(1).lanes[0].creature);
}

void testFcPuppyParade() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn, hero(fcids::Fionna, "Fionna"));
    fcPut(g, 0, 0, creature(1, "Blue", fcBlue, 0, 2, 8));
    fcPut(g, 0, 1, creature(2, "Corn", fcCorn, 0, 2, 8));
    fcPut(g, 1, 0, creature(3, "Foe", fcCorn, 0, 2, 8));
    fcLane(g, 0, 0).damage = 3;
    fcLane(g, 0, 1).damage = 1;
    CHECK(g.effectiveAttack(0, 0) == 2);
    g.mutablePlayerForTests(0).hand = {fcCard(PuppyParade), creature(4, "Later", fcBlue, 0, 2, 8)};
    CHECK(g.playCard(0, 3).ok);
    CHECK(fcLane(g, 0, 0).damage == 1 && fcLane(g, 0, 1).damage == 0);          // heals 2 from each of your Creatures
    CHECK(g.creatureHasType(0, 0, fcRainbow) && !g.creatureHasType(0, 0, fcBlue) && g.creatureHasType(0, 1, fcRainbow));
    CHECK(!g.creatureHasType(1, 0, fcRainbow) && g.creatureHasType(1, 0, fcCorn));   // the opponent's Creatures keep their type
    CHECK(g.effectiveAttack(0, 0) == 3);                     // with Fionna: Rainbow Creatures have +1 ATK (one Landscape type)
    CHECK(g.playCard(0, 2).ok);
    CHECK(!g.creatureHasType(0, 2, fcRainbow));              // a Creature that comes later keeps its type
    CHECK(g.endTurn().ok && g.activePlayer() == 1);          // "this turn": the types are back
    CHECK(g.creatureHasType(0, 0, fcBlue) && !g.creatureHasType(0, 0, fcRainbow) && g.creatureHasType(0, 1, fcCorn));
    CHECK(!g.player(0).lanes[0].creature->printedLandscape);
}

void testFcFuriousFuror() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    for (int i = 0; i < 3; ++i) fcPut(g, 0, i, fcPlain("C" + std::to_string(i), fcCorn, 1, 8));
    fcPut(g, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    fcLane(g, 0, 0).flooped = fcLane(g, 0, 0).exhausted = true;
    fcLane(g, 0, 1).flooped = fcLane(g, 0, 1).exhausted = true;
    fcLane(g, 1, 0).flooped = true;                          // the opponent's Flooped Creature is not yours
    g.mutablePlayerForTests(0).hand = {fcCard(FuriousFuror), fcCard(FuriousFuror)};
    CHECK(g.playCardWithTargets(0, 0, {fcT(0, 2)}).ok);
    CHECK(g.effectiveAttack(0, 2) == 1 + 4);                 // 2 Flooped Creatures: +2 ATK each
    CHECK(g.playCardWithTargets(0, 0, {fcT(1, 0)}).ok);      // any Creature
    CHECK(g.effectiveAttack(1, 0) == 1 + 4);
    CHECK(g.endTurn().ok);
    CHECK(g.effectiveAttack(0, 2) == 1);
    Game z = fcGame(fcAllCorn, kAllBlue);                    // none Flooped: +0
    fcPut(z, 0, 0, fcPlain("C", fcCorn, 1, 8));
    z.mutablePlayerForTests(0).hand = {fcCard(FuriousFuror)};
    CHECK(z.playCardWithTargets(0, 0, {fcT(0, 0)}).ok && z.effectiveAttack(0, 0) == 1);
}

void testFcLogRhythm() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcPlain("With building", fcCorn, 1, 8));
    fcPutBuilding(g, 0, 0, building(900, "Hall", fcCorn, 0));
    fcPut(g, 0, 1, fcPlain("Without", fcCorn, 1, 8));
    fcPutBuilding(g, 0, 2, building(901, "Hut", fcCorn, 0));                  // a Building without a Creature
    fcPut(g, 0, 3, fcPlain("Their building only", fcCorn, 1, 8));
    fcPutBuilding(g, 1, 3, building(902, "Their hut", fcBlue, 0));            // the opponent's Building is not "a Building you control"
    fcPut(g, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    fcPutBuilding(g, 1, 0, building(903, "Their hall", fcBlue, 0));
    g.mutablePlayerForTests(0).hand = {fcCard(LogRhythm)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.effectiveAttack(0, 0) == 3 && g.effectiveAttack(0, 1) == 1 && g.effectiveAttack(0, 3) == 1 && g.effectiveAttack(1, 0) == 1);
    CHECK(g.endTurn().ok);
    CHECK(g.effectiveAttack(0, 0) == 1);
    Game none = fcGame(fcAllCorn, kAllBlue);                 // nothing to buff: still playable, nothing happens
    fcPut(none, 0, 0, fcPlain("Alone", fcCorn, 1, 8));
    none.mutablePlayerForTests(0).hand = {fcCard(LogRhythm)};
    CHECK(none.playCard(0, 0).ok && none.effectiveAttack(0, 0) == 1);
}

void testFcHarvestMoon() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue, hero(Cake, "Cake"));
    fcPut(g, 0, 0, fcPlain("Hurt", fcCorn, 1, 8));
    fcLane(g, 0, 0).damage = 4;
    g.mutablePlayerForTests(0).discard = {fcCard(BloodCastle), fcCard(Farmhouse), fcPlain("Creature", fcCorn, 1, 3)};
    g.mutablePlayerForTests(0).hand = {fcCard(HarvestMoon)};
    CHECK(g.playCard(0, 0).ok);
    CHECK(fcPickPending(g, 2));                              // which Building of the discard pile
    Game copy = g;
    CHECK(fcPick(g, 1));
    CHECK(fcPickPending(g, 4) && g.pendingChoice()->player == 0);   // in which of your Lanes
    CHECK(fcCountId(g.player(0).discard, Farmhouse) == 1);   // it stays in the discard pile until everything was chosen
    const std::size_t playedBefore = g.player(0).playedThisTurn.size();
    CHECK(fcPick(g, 0));
    CHECK(g.player(0).lanes[0].building && g.player(0).lanes[0].building->id == Farmhouse && fcCountId(g.player(0).discard, Farmhouse) == 0);
    CHECK(fcLane(g, 0, 0).damage == 4);                      // put into play is not "play": Cake does not heal
    CHECK(g.player(0).playedThisTurn.size() == playedBefore);   // and it is not a card played this turn
    CHECK(fcPick(copy, 0) && fcPick(copy, 2));
    CHECK(copy.player(0).lanes[2].building && copy.player(0).lanes[2].building->id == BloodCastle);

    Game r = fcGame(fcAllCorn, kAllBlue);                    // a Lane with a Building: it is replaced (the old one goes to the discard pile)
    fcPutBuilding(r, 0, 1, fcCard(BloodCastle));
    r.mutablePlayerForTests(0).discard = {fcCard(Farmhouse)};
    r.mutablePlayerForTests(0).hand = {fcCard(HarvestMoon)};
    CHECK(r.playCard(0, 0).ok && fcPickPending(r, 4) && fcPick(r, 1));   // one candidate: straight to the Lane
    CHECK(r.player(0).lanes[1].building->id == Farmhouse && fcCountId(r.player(0).discard, BloodCastle) == 1);

    Game e = fcGame(fcAllCorn, kAllBlue);                    // no Building in the discard pile: nothing happens
    e.mutablePlayerForTests(0).discard = {fcPlain("Creature", fcCorn, 1, 3)};
    e.mutablePlayerForTests(0).hand = {fcCard(HarvestMoon)};
    CHECK(e.playCard(0, 0).ok && !e.pendingChoice());

    Game t = fcGame(fcAllCorn, kAllBlue);                    // a Building that asks for a target when it enters play: the player chooses it
    const Card zap = fcCompiledBuilding(960, "Zap Hall", fcCorn, 1, "When Zap Hall enters play, deal 2 damage to target creature.");
    CHECK(zap.abilityStatus == AbilityStatus::Supported);
    t.mutablePlayerForTests(0).discard = {zap};
    t.mutablePlayerForTests(0).hand = {fcCard(HarvestMoon)};
    CHECK(t.playCard(0, 0).ok && !t.pendingChoice());        // no Creature in play: it cannot enter
    CHECK(fcCountId(t.player(0).discard, 960) == 1);
    Game t2 = fcGame(fcAllCorn, kAllBlue);
    fcPut(t2, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    t2.mutablePlayerForTests(0).discard = {zap};
    t2.mutablePlayerForTests(0).hand = {fcCard(HarvestMoon)};
    CHECK(t2.playCard(0, 0).ok && fcPickPending(t2, 4) && fcPick(t2, 0));
    CHECK(fcPickPending(t2, 1) && fcPick(t2, 0));
    CHECK(t2.player(0).lanes[0].building && fcLane(t2, 1, 0).damage == 2);

    Game b = fcGame(fcAllCorn, kAllBlue);                    // Burly Lumberjack: the Building is added to the one that is there
    fcPut(b, 0, 0, fcCard(BurlyLumberjack));
    fcPutBuilding(b, 0, 0, fcCard(BloodCastle));
    b.mutablePlayerForTests(0).discard = {fcCard(Farmhouse)};
    b.mutablePlayerForTests(0).hand = {fcCard(HarvestMoon)};
    CHECK(b.playCard(0, 1).ok && fcPick(b, 0));
    CHECK(b.player(0).lanes[0].extraBuildings.size() == 1 && b.buildingCount(0) == 2);
}

void testFcDeforestation() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcPlain("Ready", fcCorn, 1, 8));
    g.mutablePlayerForTests(0).hand = {fcCard(Deforestation)};
    g.mutablePlayerForTests(0).deck.push_back(fcCard(BloodCastle));
    g.mutablePlayerForTests(0).deck.push_back(fcCard(Farmhouse));
    g.mutablePlayerForTests(0).deck.push_back(fcCard(Farmhouse));
    const std::size_t deck = g.player(0).deck.size();
    g.takeEvents();
    CHECK(g.canPlay(0, 0).ok);
    CHECK(g.playCard(0, 0).ok);
    CHECK(fcLane(g, 0, 0).exhausted && !fcLane(g, 0, 0).flooped);   // the only Creature was exhausted (not Flooped) to pay
    CHECK(fcPickPending(g, 2) && g.pendingChoice()->player == 0);   // Blood Castle or Farmhouse (distinct cards)
    CHECK(g.player(0).deck.size() == deck);                  // nothing leaves the deck before the Lane is chosen
    Game copy = g;
    CHECK(fcPick(g, 1));
    CHECK(fcPickPending(g, 4) && fcPick(g, 3));
    CHECK(g.player(0).lanes[3].building && g.player(0).lanes[3].building->id == Farmhouse && g.player(0).deck.size() == deck - 1);
    bool shuffled = false;
    for (const GameEvent& e : g.takeEvents()) shuffled = shuffled || e.type == GameEvent::Type::Shuffle;
    CHECK(shuffled);                                         // "Then shuffle your deck"
    CHECK(fcPick(copy, 0) && fcPick(copy, 0) && copy.player(0).lanes[0].building->id == BloodCastle);

    Game two = fcGame(fcAllCorn, kAllBlue);                  // two ready Creatures: the player chooses which one is exhausted
    fcPut(two, 0, 0, fcPlain("A", fcCorn, 1, 8));
    fcPut(two, 0, 1, fcPlain("B", fcCorn, 1, 8));
    fcLane(two, 0, 0).exhausted = true;
    fcPut(two, 0, 2, fcPlain("C", fcCorn, 1, 8));
    two.mutablePlayerForTests(0).hand = {fcCard(Deforestation)};
    two.mutablePlayerForTests(0).deck.push_back(fcCard(BloodCastle));
    CHECK(two.playCard(0, 0).ok && fcPickPending(two, 2));   // A is already exhausted: B or C
    CHECK(fcPick(two, 1));
    CHECK(fcLane(two, 0, 2).exhausted && !fcLane(two, 0, 1).exhausted);
    CHECK(fcPickPending(two, 4) && fcPick(two, 2));          // a single Building in the deck: only the Lane is asked

    Game tired = fcGame(fcAllCorn, kAllBlue);                // every Creature is exhausted (or there is none): it cannot be played
    fcPut(tired, 0, 0, fcPlain("A", fcCorn, 1, 8));
    fcLane(tired, 0, 0).exhausted = true;
    tired.mutablePlayerForTests(0).hand = {fcCard(Deforestation)};
    CHECK(!tired.canPlay(0, 0).ok);
    Game bare = fcGame(fcAllCorn, kAllBlue);
    bare.mutablePlayerForTests(0).hand = {fcCard(Deforestation)};
    CHECK(!bare.canPlay(0, 0).ok);

    Game none = fcGame(fcAllCorn, kAllBlue);                 // no Building in the deck: still shuffled
    fcPut(none, 0, 0, fcPlain("A", fcCorn, 1, 8));
    none.mutablePlayerForTests(0).hand = {fcCard(Deforestation)};
    none.takeEvents();
    CHECK(none.playCard(0, 0).ok && !none.pendingChoice());
    bool shuffledNone = false;
    for (const GameEvent& e : none.takeEvents()) shuffledNone = shuffledNone || e.type == GameEvent::Type::Shuffle;
    CHECK(shuffledNone);

    Game b = fcGame(fcAllCorn, kAllBlue, hero(Cake, "Cake"));   // not "played": Cake does not heal
    fcPut(b, 0, 0, fcPlain("Hurt", fcCorn, 1, 8));
    fcLane(b, 0, 0).damage = 4;
    b.mutablePlayerForTests(0).hand = {fcCard(Deforestation)};
    b.mutablePlayerForTests(0).deck.push_back(fcCard(Farmhouse));
    CHECK(b.playCard(0, 0).ok && fcPick(b, 0));
    CHECK(b.player(0).lanes[0].building && fcLane(b, 0, 0).damage == 4);
}

// ---------------------------------------------------------------- Buildings

void testFcCharmingCity() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcPlain("Mine", fcBlue, 1, 8));
    fcPut(g, 1, 0, fcPlain("Theirs", fcCorn, 1, 8));
    fcPut(g, 0, 1, fcPlain("Elsewhere", fcBlue, 1, 8));
    CHECK(g.creatureHasType(0, 0, fcBlue) && !g.creatureHasType(0, 0, fcRainbow));
    fcPutBuilding(g, 0, 0, fcCard(CharmingCity));
    CHECK(g.creatureHasType(0, 0, fcRainbow) && !g.creatureHasType(0, 0, fcBlue));     // it loses its type and becomes Rainbow
    CHECK(g.creatureHasType(1, 0, fcRainbow) && !g.creatureHasType(1, 0, fcCorn));     // "All Creatures in this Lane": the opposing one too
    CHECK(g.creatureHasType(0, 1, fcBlue) && !g.creatureHasType(0, 1, fcRainbow));     // other Lanes are untouched
    CHECK(g.creatureTypes(0, 0).size() == 1);
    // with Tiny Elephant: it loses its types as well and is simply Rainbow
    fcPut(g, 0, 0, fcCard(TinyElephant));
    CHECK(g.creatureHasType(0, 0, fcRainbow) && !g.creatureHasType(0, 0, fcBlue) && g.creatureTypes(0, 0).size() == 1);
    // targets and auras read the new type
    const Card rainbowBuff = withText(spell(9101, "Rainbow Buff", fcRainbow, 0), "Target Rainbow Creature you control has +3 ATK this turn.");
    g.mutablePlayerForTests(0).hand = {rainbowBuff};
    CHECK(g.legalTargets(0).size() == 1 && g.legalTargets(0)[0].lane == 0);
    // the Building leaves: the types are back
    ScriptAccess(g).destroyBuilding(0, 0);
    CHECK(g.creatureHasType(1, 0, fcCorn) && !g.creatureHasType(1, 0, fcRainbow));
}

void testFcLearningCenter() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcPlain("Next to it", fcBlue, 1, 3));
    fcPut(g, 0, 1, fcPlain("Center", fcBlue, 1, 3));
    fcPut(g, 0, 2, fcPlain("Other side", fcBlue, 1, 3));
    fcPut(g, 0, 3, fcPlain("Far", fcBlue, 1, 3));
    fcPutBuilding(g, 0, 1, fcCard(LearningCenter));
    CHECK(g.effectiveDefense(0, 1) == 3);                    // nothing to copy yet
    fcPutBuilding(g, 0, 0, fcCard(OilRefinery));
    CHECK(g.effectiveDefense(0, 0) == 3 + 2);                // the Oil Refinery itself
    CHECK(g.effectiveDefense(0, 1) == 3 + 2);                // Learning Center has its text: +2 DEF for each Oil Refinery you control (1)
    fcPutBuilding(g, 0, 3, fcCard(OilRefinery));
    CHECK(g.effectiveDefense(0, 1) == 3 + 4);                // two Oil Refineries now, counted by name (Learning Center is not one)
    CHECK(g.effectiveDefense(0, 2) == 3 && g.effectiveDefense(0, 0) == 3 + 4 && g.effectiveDefense(0, 3) == 3 + 4);
    fcPutBuilding(g, 0, 2, fcCard(CabinOfManyWoods));
    CHECK(g.effectiveDefense(0, 1) == 3 + 4 + 5);            // and the Cabin's +5 DEF, from the other adjacent Lane
    CHECK(g.effectiveDefense(0, 2) == 3 + 5);

    Game c = fcGame(kAllBlue, kAllCorn);                     // the text of a compiled Building is copied too
    fcPut(c, 0, 1, fcPlain("Center", fcBlue, 1, 3));
    fcPutBuilding(c, 0, 1, fcCard(LearningCenter));
    fcPutBuilding(c, 0, 0, fcCompiledBuilding(950, "Wall", fcBlue, 1, "Your Creature in this Lane has +2 DEF."));
    fcPutBuilding(c, 0, 2, fcCompiledBuilding(950, "Wall", fcBlue, 1, "Your Creature in this Lane has +2 DEF."));
    CHECK(c.effectiveDefense(0, 1) == 3 + 4);                // both neighbours
    fcPutBuilding(c, 0, 3, fcCompiledBuilding(950, "Wall", fcBlue, 1, "Your Creature in this Lane has +2 DEF."));
    CHECK(c.effectiveDefense(0, 1) == 3 + 4);                // Lane 4 is not adjacent to Lane 2

    Game t = fcGame(kAllBlue, kAllCorn);                     // reactions are copied: Blood Castle next to it
    fcPut(t, 0, 1, fcPlain("Center", fcBlue, 1, 3));
    fcPutBuilding(t, 0, 1, fcCard(LearningCenter));
    fcPutBuilding(t, 0, 0, fcCard(BloodCastle));
    fcPut(t, 1, 1, fcPlain("Across", fcCorn, 1, 20));
    fcPut(t, 1, 0, fcPlain("Across castle", fcCorn, 1, 20));
    t.mutablePlayerForTests(0).hand = {withText(spell(9103, "Zap", fcRainbow, 0), "Deal 2 damage to target creature."), withText(spell(9103, "Zap", fcRainbow, 0), "Deal 2 damage to target creature.")};
    CHECK(t.playCardWithTargets(0, 0, {fcT(1, 1)}).ok && fcLane(t, 1, 1).damage == 3);   // the Learning Center acts as a Blood Castle in its Lane
    CHECK(t.playCardWithTargets(0, 0, {fcT(1, 0)}).ok && fcLane(t, 1, 0).damage == 3);   // the Castle itself

    Game f = fcGame(kAllBlue, kAllCorn, hero(Fionna, "Fionna"));   // the text of Farmhouse: the Learning Center counts as a Cornfield too
    fcPut(f, 0, 2, creature(1, "Rainbow", fcRainbow, 0, 2, 5));
    CHECK(f.effectiveAttack(0, 2) == 3);
    fcPutBuilding(f, 0, 0, fcCard(LearningCenter));
    CHECK(f.effectiveAttack(0, 2) == 3);                     // nothing copied
    fcPutBuilding(f, 0, 1, fcCard(Farmhouse));
    CHECK(f.effectiveAttack(0, 2) == 2);                     // a second Landscape type: Cornfield

    Game two = fcGame(kAllBlue, kAllCorn);                   // two Learning Centers next to each other: no recursion
    fcPut(two, 0, 0, fcPlain("A", fcBlue, 1, 3));
    fcPut(two, 0, 1, fcPlain("B", fcBlue, 1, 3));
    fcPutBuilding(two, 0, 0, fcCard(LearningCenter));
    fcPutBuilding(two, 0, 1, fcCard(LearningCenter));
    fcPutBuilding(two, 0, 2, fcCard(OilRefinery));
    CHECK(two.effectiveDefense(0, 0) == 3 && two.effectiveDefense(0, 1) == 3 + 2);

    Game d = fcGame(kAllBlue, kAllCorn);                     // The Dog: a Learning Center that lost its abilities copies nothing, a copied Building that lost them neither
    fcPut(d, 0, 1, fcPlain("Center", fcBlue, 1, 3));
    fcPutBuilding(d, 0, 1, fcCard(LearningCenter));
    fcPutBuilding(d, 0, 0, fcCard(OilRefinery));
    fcPut(d, 1, 1, fcCard(TheDog));
    fcLane(d, 1, 1).flooped = true;
    CHECK(d.effectiveDefense(0, 1) == 3);
    fcLane(d, 1, 1).flooped = false;
    CHECK(d.effectiveDefense(0, 1) == 3 + 2);
    fcPut(d, 1, 0, fcCard(TheDog));
    fcLane(d, 1, 0).flooped = true;                          // the Oil Refinery is switched off: there is nothing to copy
    CHECK(d.effectiveDefense(0, 1) == 3);
}

void testFcBloodCastle() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPutBuilding(g, 0, 0, fcCard(BloodCastle));
    fcPut(g, 0, 0, creature(1, "Mine", fcCorn, 0, 2, 20));
    fcPut(g, 1, 0, creature(2, "Theirs", fcBlue, 0, 3, 20));
    fcPut(g, 1, 1, creature(3, "Elsewhere", fcBlue, 0, 3, 20));
    const Card zap = withText(spell(9103, "Zap", fcRainbow, 0), "Deal 2 damage to target creature.");
    g.mutablePlayerForTests(0).hand = {zap, zap, zap};
    CHECK(g.playCardWithTargets(0, 0, {fcT(1, 0)}).ok && fcLane(g, 1, 0).damage == 3);   // the opposing Creature of this Lane takes 1 more
    CHECK(g.playCardWithTargets(0, 0, {fcT(1, 1)}).ok && fcLane(g, 1, 1).damage == 2);   // another Lane: no
    CHECK(g.playCardWithTargets(0, 0, {fcT(0, 0)}).ok && fcLane(g, 0, 0).damage == 2);   // your own Creature: no
    // combat damage is damage too
    CHECK(g.endTurn().ok);
    CHECK(fcLane(g, 1, 0).damage == 3 + 2 + 1);              // it took 2 + 1 from the fight
    CHECK(fcLane(g, 0, 0).damage == 2 + 3);                  // the counter damage is the plain 3
    // the opponent's castle works against me
    Game h = fcGame(fcAllCorn, kAllBlue);
    fcPutBuilding(h, 1, 0, fcCard(BloodCastle));
    fcPut(h, 0, 0, creature(1, "Mine", fcCorn, 0, 2, 20));
    h.mutablePlayerForTests(0).hand = {zap};
    CHECK(h.playCardWithTargets(0, 0, {fcT(0, 0)}).ok && fcLane(h, 0, 0).damage == 3);
    // zero damage stays zero
    Game z = fcGame(fcAllCorn, kAllBlue);
    fcPutBuilding(z, 0, 0, fcCard(BloodCastle));
    fcPut(z, 0, 0, creature(1, "Mine", fcCorn, 0, 0, 20));
    fcPut(z, 1, 0, creature(2, "Theirs", fcBlue, 0, 0, 20));
    CHECK(z.endTurn().ok);
    CHECK(fcLane(z, 1, 0).damage == 0 && fcLane(z, 0, 0).damage == 0);
}

void testFcFarmhouse() {
    using namespace fcids;
    // "+1 ATK for each Cornfield Landscape you control" reads the extra Landscape
    Game g = fcGame(fcCornBlue, kAllBlue);
    const Card counter = fcCompiledCreature("Counter", fcBlue, 0, 1, 5, "+1 ATK for each Cornfield Landscape you control.");
    CHECK(counter.abilityStatus == AbilityStatus::Supported);
    fcPut(g, 0, 1, counter);
    CHECK(g.effectiveAttack(0, 1) == 2);                     // 1 real Cornfield
    fcPutBuilding(g, 0, 2, fcCard(Farmhouse));
    CHECK(g.effectiveAttack(0, 1) == 3);                     // + Farmhouse
    fcPutBuilding(g, 1, 0, fcCard(Farmhouse));
    CHECK(g.effectiveAttack(0, 1) == 3);                     // the opponent's Farmhouse is not yours
    CHECK(g.controlledLandscapeTypes(0).size() == 2 && g.controlledLandscapeTypes(1).size() == 2);
    // it pays for cards: a Cornfield card of cost 2 with 1 real Cornfield Landscape
    Game p = fcGame(fcCornBlue, kAllBlue);
    p.mutablePlayerForTests(0).hand = {creature(7, "Corn card", fcCorn, 2, 1, 3)};
    CHECK(!p.canPlay(0, 1).ok);
    fcPutBuilding(p, 0, 2, fcCard(Farmhouse));
    CHECK(p.canPlay(0, 1).ok && p.playCard(0, 1).ok);
    // a Rainbow card counts the extra Landscape as a Landscape too (4 Landscapes + 1 for a cost-5 card... the actions limit the cost to 2, so the check is on `meetsLandscapeRequirement` of a face-down board)
    Game f = fcGame(kAllBlue, kAllBlue);
    for (int i = 0; i < 3; ++i) fcLane(f, 0, i).faceDown = true;    // only one Landscape counts
    f.mutablePlayerForTests(0).hand = {creature(7, "Rainbow card", fcRainbow, 2, 1, 3)};
    CHECK(!f.canPlay(0, 3).ok);
    fcPutBuilding(f, 0, 0, fcCard(Farmhouse));
    CHECK(f.canPlay(0, 3).ok);
    // The Dog switches it off
    fcPut(f, 1, 0, fcCard(TheDog));
    fcLane(f, 1, 0).flooped = true;
    CHECK(!f.canPlay(0, 3).ok);
}

void testFcCabinOfManyWoods() {
    using namespace fcids;
    Game g = fcGame(fcAllCorn, kAllBlue);
    g.mutablePlayerForTests(0).hand = {fcCard(CabinOfManyWoods)};
    CHECK(g.effectiveCost(0, 0) == 5);
    for (int i = 0; i < 4; ++i) fcPut(g, 0, i, fcPlain("C" + std::to_string(i), fcCorn, 1, 8));
    fcLane(g, 0, 0).flooped = fcLane(g, 0, 0).exhausted = true;
    fcLane(g, 0, 1).flooped = fcLane(g, 0, 1).exhausted = true;
    CHECK(g.effectiveCost(0, 0) == 3);                       // 1 less for each Flooped Creature
    CHECK(!g.canPlay(0, 0).ok);                              // 3 Actions are not available
    fcLane(g, 0, 2).flooped = fcLane(g, 0, 2).exhausted = true;
    fcLane(g, 0, 3).flooped = fcLane(g, 0, 3).exhausted = true;
    CHECK(g.effectiveCost(0, 0) == 1);
    CHECK(g.canPlay(0, 0).ok && g.playCard(0, 0).ok);
    CHECK(g.actionsLeft() == config::kActionsPerTurn - 1);
    CHECK(g.effectiveDefense(0, 0) == 8 + 5 && g.effectiveDefense(0, 1) == 8);   // +5 DEF for the Creature in its Lane only
    fcPut(g, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    CHECK(g.effectiveDefense(1, 0) == 8);                    // "your Creature": not the opposing one
    Game o = fcGame(fcAllCorn, kAllBlue);                    // the opponent's Flooped Creatures do not count
    fcPut(o, 1, 0, fcPlain("Foe", fcBlue, 1, 8));
    fcLane(o, 1, 0).flooped = true;
    o.mutablePlayerForTests(0).hand = {fcCard(CabinOfManyWoods)};
    CHECK(o.effectiveCost(0, 0) == 5);
    Game z = fcGame(fcAllCorn, kAllBlue);                    // never below 0
    for (int i = 0; i < 4; ++i) { fcPut(z, 0, i, fcPlain("C", fcCorn, 1, 8)); fcLane(z, 0, i).flooped = true; }
    z.mutablePlayerForTests(0).hand = {fcCard(CabinOfManyWoods)};
    CHECK(z.effectiveCost(0, 0) == 1);
}

void testFcOilRefinery() {
    using namespace fcids;
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcPlain("A", fcBlue, 1, 5));
    fcPut(g, 0, 1, fcPlain("B", fcBlue, 1, 5));
    fcPutBuilding(g, 0, 0, fcCard(OilRefinery));
    CHECK(g.effectiveDefense(0, 0) == 5 + 2 && g.effectiveDefense(0, 1) == 5);
    fcPutBuilding(g, 0, 1, fcCard(OilRefinery));
    CHECK(g.effectiveDefense(0, 0) == 5 + 4 && g.effectiveDefense(0, 1) == 5 + 4);   // +2 DEF for each Oil Refinery you control
    fcPutBuilding(g, 1, 0, fcCard(OilRefinery));
    fcPut(g, 1, 0, fcPlain("Foe", fcCorn, 1, 5));
    CHECK(g.effectiveDefense(1, 0) == 5 + 2);                // the opponent's count is their own
    CHECK(g.effectiveDefense(0, 0) == 5 + 4);
    CHECK(g.effectiveAttack(0, 0) == 1);                     // DEF only
    fcPutBuilding(g, 0, 2, fcCard(OilRefinery));             // a Building without a Creature still counts as an Oil Refinery you control
    CHECK(g.effectiveDefense(0, 0) == 5 + 6);
}

// The rules that handle several Buildings in one Lane (Burly Lumberjack): counts, old hand-written Buildings, promotion.
void testFcAdditionalBuildingsRules() {
    using namespace fcids;
    // "Draw a card for each Building you control" counts every Building
    Game g = fcGame(fcAllCorn, kAllBlue);
    fcPut(g, 0, 0, fcCard(BurlyLumberjack));
    fcPut(g, 0, 1, fcCompiledCreature("Popcorn", fcCorn, 1, 1, 5, "FLOOP >>> Draw a card for each Building you control."));
    fcPutBuilding(g, 0, 0, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(g, 0, 0, building(901, "Hut", fcCorn, 0));
    fcPutBuilding(g, 0, 2, building(902, "Shed", fcCorn, 0));
    CHECK(g.buildingCount(0) == 3);
    CHECK(g.activate(1, false).ok && g.player(0).hand.size() == 3);

    // an additional Building keeps the static bonus an old hand-written Building (Camp Kernel: +1 ATK and +1 DEF to Creatures with cost 1) gives
    Game k = fcGame(fcAllCorn, kAllBlue);
    Card cheap = creature(fcids::BurlyLumberjack, "Burly Lumberjack", fcCorn, 1, 2, 9);   // a cost-1 Creature that lets the Lane hold more Buildings
    fcPut(k, 0, 0, cheap);
    fcPutBuilding(k, 0, 0, scripted(cp8::CampKernel, "Camp Kernel", CardType::Building, fcCorn, 1));
    fcPutBuilding(k, 0, 0, building(900, "Hall", fcCorn, 0));   // Camp Kernel is now an additional Building
    CHECK(k.player(0).lanes[0].extraBuildings.size() == 1);
    CHECK(k.effectiveAttack(0, 0) == 3 && k.effectiveDefense(0, 0) == 10);

    // the Building that leaves by another path (removed without destroyBuilding) is replaced by the last additional one when the rules settle
    Game s = fcGame(fcAllCorn, kAllBlue);
    fcPutBuilding(s, 0, 0, building(900, "Hall", fcCorn, 0));
    fcPutBuilding(s, 0, 0, building(901, "Hut", fcCorn, 0));
    s.mutablePlayerForTests(0).lanes[0].building.reset();
    ScriptAccess(s).settle();
    CHECK(s.player(0).lanes[0].building && s.player(0).lanes[0].building->id == 900 && s.player(0).lanes[0].extraBuildings.empty());

    // The Dog switches off every Building of the Lane, the additional ones too
    Game d = fcGame(fcAllCorn, kAllBlue);
    fcPut(d, 0, 0, creature(1, "Mine", fcCorn, 0, 1, 5));
    fcPutBuilding(d, 0, 0, fcCard(OilRefinery));
    fcPutBuilding(d, 0, 0, fcCard(OilRefinery));
    CHECK(d.effectiveDefense(0, 0) == 5 + 8);
    fcPut(d, 1, 0, fcCard(TheDog));
    fcLane(d, 1, 0).flooped = true;
    CHECK(d.effectiveDefense(0, 0) == 5);
}

void testFcPassiveSafety() {
    // The new rules hooks must not change anything for cards without them: a plain game with creatures and buildings plays on.
    Game g = fcGame(kAllBlue, kAllCorn);
    fcPut(g, 0, 0, fcPlain("A", fcBlue, 2, 5));
    fcPutBuilding(g, 0, 0, building(900, "Plain building", fcBlue, 0));
    fcPut(g, 1, 0, fcPlain("B", fcCorn, 1, 5));
    CHECK(g.effectiveAttack(0, 0) == 2 && g.effectiveDefense(0, 0) == 5 && g.creatureTypes(0, 0).size() == 1 && g.creatureTypes(0, 2).empty());
    CHECK(g.buildingCount(0) == 1 && g.buildingCount(1) == 0 && g.controlledLandscapeTypes(0).size() == 1);
    const auto hashBefore = stateHash(g);
    fcPutBuilding(g, 0, 1, building(901, "Another", fcBlue, 0));
    CHECK(stateHash(g) != hashBefore);
    Game h = g;                                              // the state with additional Buildings copies and hashes the same
    CHECK(stateHash(h) == stateHash(g));
    fcLane(h, 0, 1).extraBuildings.push_back(building(902, "Extra", fcBlue, 0));
    CHECK(stateHash(h) != stateHash(g));
}

void testScriptsFionnaCake() {
    testFcFionna();
    testFcCake();
    testFcTheDog();
    testFcLonelyPanda();
    testFcInfantScholar();
    testFcTinyElephant();
    testFcPsionicSwashbuckler();
    testFcBusinessDog();
    testFcFiddlingFerret();
    testFcWoadicWeirdo();
    testFcVampireLord();
    testFcEmboldenedRetriever();
    testFcImpossiblePossum();
    testFcWoadicEnchantress();
    testFcLumbercaddy();
    testFcHelpingHand();
    testFcBurlyLumberjack();
    testFcMrSlicer();
    testFcToughLumberjill();
    testFcArcherDanica();
    testFcPiedPiper();
    testFcFriendshipBracelet();
    testFcSingingSwordAndSwordBouquet();
    testFcPuppyParade();
    testFcFuriousFuror();
    testFcLogRhythm();
    testFcHarvestMoon();
    testFcDeforestation();
    testFcCharmingCity();
    testFcLearningCenter();
    testFcBloodCastle();
    testFcFarmhouse();
    testFcCabinOfManyWoods();
    testFcOilRefinery();
    testFcAdditionalBuildingsRules();
    testFcPassiveSafety();
}
