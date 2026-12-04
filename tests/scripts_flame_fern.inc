// Tests of the card scripts of the group FlameFern. Included by tests.cpp (shares its helpers: creature(), spell(), scripted(), mixedGame()...).
// Every helper here starts with "ff" so that it cannot collide with the helpers of the other groups.

constexpr std::array<LandscapeType, 4> kFfLava{LandscapeType::LavaFlats, LandscapeType::LavaFlats, LandscapeType::LavaFlats, LandscapeType::LavaFlats};
constexpr std::array<LandscapeType, 4> kFfNice{LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands, LandscapeType::NiceLands};

// A real card (its id selects the script), with the cost / ATK / DEF the test wants and optionally the printed text ("Gobble. ...", "Whump. ...").
Card ffCard(int id, const std::string& name, CardType type, LandscapeType ls, int cost, int atk = 0, int def = 0, const std::string& text = "") {
    Card c = scripted(id, name, type, ls, cost, atk, def);
    c.ability = text;
    return c;
}

Card ffCreature(int id, const std::string& name, LandscapeType ls, int cost, int atk, int def, const std::string& text = "") {
    return ffCard(id, name, CardType::Creature, ls, cost, atk, def, text);
}

void ffPut(Game& g, int side, int lane, Card c) {   // straight onto a Lane, ready, no cost
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].creature = c;
}

void ffBuild(Game& g, int side, int lane, Card c) {
    c.owner = side;
    g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].building = c;
}

int ffBurn(const Game& g, int side, int lane) {
    const auto& tags = g.player(side).lanes[static_cast<std::size_t>(lane)].tags;
    const auto it = tags.find("burn");
    return it == tags.end() ? 0 : it->second;
}

void ffSetBurn(Game& g, int side, int lane, int n) { g.mutablePlayerForTests(side).lanes[static_cast<std::size_t>(lane)].tags["burn"] = n; }

int ffPlayerBurn(const Game& g, int side) {
    const auto it = g.player(side).tags.find("burn");
    return it == g.player(side).tags.end() ? 0 : it->second;
}

// Passes turns (no Creature fights: call it before the board is staged) until it is `side`'s turn.
void ffToTurnOf(Game& g, int side) {
    for (int guard = 0; g.activePlayer() != side && guard < 8; ++guard) CHECK(g.endTurn().ok);
}

// Player A (side 0) at turn 3, where Creatures can fight and Floop works; hands emptied.
Game ffGameAtTurnThree(std::array<LandscapeType, 4> mine = kFfLava, std::array<LandscapeType, 4> theirs = kAllCorn, std::optional<Card> hero0 = std::nullopt,
                       std::optional<Card> hero1 = std::nullopt) {
    Game g = mixedGame(mine, theirs, hero0, hero1);
    ffToTurnOf(g, 1);
    ffToTurnOf(g, 0);
    g.mutablePlayerForTests(0).hand.clear();
    g.mutablePlayerForTests(1).hand.clear();
    return g;
}

// A ready Creature of A in Lane 3 that is never used: the turn does not end by itself when the Creatures under test have fought.
void ffKeepTurnOpen(Game& g) { ffPut(g, 0, 3, ffCreature(8190, "Reserva", LandscapeType::LavaFlats, 0, 0, 50)); }

Target ffAt(int side, int lane) {
    Target t;
    t.side = side;
    t.lane = lane;
    return t;
}

Target ffPlayerTarget(int side) {
    Target t;
    t.side = side;
    t.isPlayer = true;
    return t;
}

// ------------------------------------------------------------------ burn spells

void testFfBurnSpells() {
    // 621 Hot Shot: burn target Creature and then deal 1 additional damage to it
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        g.mutablePlayerForTests(0).hand = {ffCard(621, "Hot Shot", CardType::Spell, LandscapeType::LavaFlats, 0)};
        CHECK(!g.canPlay(0, 0).ok);   // no Creature in play: no target
        ffPut(g, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 2, 9));
        CHECK(g.targetSpecs(0).size() == 1 && g.canPlay(0, 0, ffAt(1, 0)).ok);
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok);
        CHECK(ffBurn(g, 1, 0) == 1 && g.player(1).lanes[0].damage == 2);   // 1 damage at once from the burn token (rulebook) + 1 additional
        CHECK(g.endTurn().ok);   // B's turn starts: the burn token hurts the burning Creature (1 damage per token)
        CHECK(g.player(1).lanes[0].damage == 3);
    }
    // 783 Molten Potion: burn target Creature, then 2 damage to each opposing burning Creature (the target included, when it is opposing)
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 1, 1, ffCreature(8102, "Y", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 0, 0, ffCreature(8103, "Meu", LandscapeType::LavaFlats, 1, 1, 20));
        ffSetBurn(g, 1, 0, 2);
        ffSetBurn(g, 0, 0, 1);
        g.mutablePlayerForTests(0).hand = {ffCard(783, "Molten Potion", CardType::Spell, LandscapeType::LavaFlats, 1)};
        CHECK(g.playCard(0, 0, ffAt(1, 1)).ok);
        CHECK(ffBurn(g, 1, 1) == 1 && g.player(1).lanes[1].damage == 3);       // the target burns (1 at once) and takes the 2 damage
        CHECK(g.player(1).lanes[0].damage == 2 && ffBurn(g, 1, 0) == 2);       // already burning: 2 damage, no new token
        CHECK(g.player(0).lanes[0].damage == 0 && ffBurn(g, 0, 0) == 1);       // my burning Creature is not opposing
        CHECK(g.actionsLeft() == 1);
    }
    // 783 on a friendly Creature: it burns, but only OPPOSING burning Creatures take the damage
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8103, "Meu", LandscapeType::LavaFlats, 1, 1, 20));
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 20));
        g.mutablePlayerForTests(0).hand = {ffCard(783, "Molten Potion", CardType::Spell, LandscapeType::LavaFlats, 1)};
        CHECK(g.playCard(0, 0, ffAt(0, 0)).ok);
        CHECK(ffBurn(g, 0, 0) == 1 && g.player(0).lanes[0].damage == 1 && g.player(1).lanes[0].damage == 0);   // the burned one takes 1 at once, no more
    }
    // 785 Volcanic Vitality: each opposing Creature burns once for each burn token it has (the new tokens do not count)
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 1, 1, ffCreature(8102, "Y", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 1, 2, ffCreature(8104, "Z", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 0, 0, ffCreature(8103, "Meu", LandscapeType::LavaFlats, 1, 1, 20));
        ffSetBurn(g, 1, 0, 2);
        ffSetBurn(g, 1, 2, 1);
        ffSetBurn(g, 0, 0, 3);
        g.mutablePlayerForTests(0).hand = {ffCard(785, "Volcanic Vitality", CardType::Spell, LandscapeType::LavaFlats, 2)};
        CHECK(g.targetSpecs(0).empty() && g.playCard(0, 0).ok);
        CHECK(ffBurn(g, 1, 0) == 4 && ffBurn(g, 1, 1) == 0 && ffBurn(g, 1, 2) == 2 && ffBurn(g, 0, 0) == 3);
    }
    // 592 Broils Coils: 3 damage; if a Creature is destroyed this way, gain 1 action
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Fraco", LandscapeType::Cornfield, 1, 1, 3));
        ffPut(g, 1, 1, ffCreature(8102, "Forte", LandscapeType::Cornfield, 1, 1, 9));
        g.mutablePlayerForTests(0).hand = {ffCard(592, "Broils Coils", CardType::Spell, LandscapeType::LavaFlats, 1), ffCard(592, "Broils Coils", CardType::Spell, LandscapeType::LavaFlats, 1)};
        CHECK(g.playCard(0, 0, ffAt(1, 1)).ok);
        CHECK(g.player(1).lanes[1].damage == 3 && g.actionsLeft() == 1);      // survived: no action
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok);
        CHECK(!g.player(1).lanes[0].creature && g.actionsLeft() == 1);        // paid 1, destroyed: gained 1
    }
    // 674 Titanbane Amulet: destroy target Creature and lose HP equal to its ATK
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Forte", LandscapeType::Cornfield, 1, 3, 9));
        ffPut(g, 1, 1, ffCreature(8102, "Manso", LandscapeType::Cornfield, 1, 0, 9));
        g.mutablePlayerForTests(1).lanes[0].attackTokens = 1;                 // its ATK now: 4
        g.mutablePlayerForTests(0).hand = {ffCard(674, "Titanbane Amulet", CardType::Spell, LandscapeType::Rainbow, 2), ffCard(674, "Titanbane Amulet", CardType::Spell, LandscapeType::Rainbow, 0)};
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok);
        CHECK(!g.player(1).lanes[0].creature && g.player(0).hp == 21 && g.player(1).hp == 25);
        CHECK(g.playCard(0, 0, ffAt(1, 1)).ok);
        CHECK(!g.player(1).lanes[1].creature && g.player(0).hp == 21);        // 0 ATK: lose nothing
    }
    // 797 Champion's Emblem: heal 3; if it still has damage on it, gain 1 action
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Ferido", LandscapeType::NiceLands, 1, 1, 12));
        ffPut(g, 0, 1, ffCreature(8102, "Leve", LandscapeType::NiceLands, 1, 1, 12));
        g.mutablePlayerForTests(0).lanes[0].damage = 5;
        g.mutablePlayerForTests(0).lanes[1].damage = 2;
        g.mutablePlayerForTests(0).hand = {ffCard(797, "Champion's Emblem", CardType::Spell, LandscapeType::NiceLands, 1),
                                           ffCard(797, "Champion's Emblem", CardType::Spell, LandscapeType::NiceLands, 1)};
        CHECK(g.playCard(0, 0, ffAt(0, 0)).ok);
        CHECK(g.player(0).lanes[0].damage == 2 && g.actionsLeft() == 2);      // still damaged: paid 1, gained 1
        CHECK(g.playCard(0, 0, ffAt(0, 1)).ok);
        CHECK(g.player(0).lanes[1].damage == 0 && g.actionsLeft() == 1);      // fully healed: no action
    }
    // 800 Sacred Scythe: destroy target Creature, its owner heals 5 HP
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 0, 0, ffCreature(8102, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        g.mutablePlayerForTests(1).hp = 10;
        g.mutablePlayerForTests(0).hp = 10;
        g.mutablePlayerForTests(0).hand = {ffCard(800, "Sacred Scythe", CardType::Spell, LandscapeType::Rainbow, 0), ffCard(800, "Sacred Scythe", CardType::Spell, LandscapeType::Rainbow, 0)};
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok);
        CHECK(!g.player(1).lanes[0].creature && g.player(1).hp == 15 && g.player(0).hp == 10);
        CHECK(g.playCard(0, 0, ffAt(0, 0)).ok);                               // on my own Creature: I heal
        CHECK(!g.player(0).lanes[0].creature && g.player(0).hp == 15);
    }
    // 799 Kernel Renewal: damage equal to the damage on one of YOUR Creatures (you choose which when you have several)
    {
        Game g = mixedGame(kAllCorn, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 0, 0, ffCreature(8102, "Ferido", LandscapeType::Cornfield, 1, 1, 20));
        g.mutablePlayerForTests(0).lanes[0].damage = 4;
        g.mutablePlayerForTests(0).hand = {ffCard(799, "Kernel Renewal", CardType::Spell, LandscapeType::Cornfield, 1), ffCard(799, "Kernel Renewal", CardType::Spell, LandscapeType::Cornfield, 1)};
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok && !g.pendingChoice());          // a single Creature of mine: no choice
        CHECK(g.player(1).lanes[0].damage == 4);
        ffPut(g, 0, 1, ffCreature(8103, "Mais ferido", LandscapeType::Cornfield, 1, 1, 20));
        g.mutablePlayerForTests(0).lanes[1].damage = 7;
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok && g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->options.size() == 2);
        CHECK(g.player(1).lanes[0].damage == 4);                               // nothing happens before the choice
        CHECK(g.pick(1).ok && g.player(1).lanes[0].damage == 11);
        // no Creature of mine: nothing happens
        Game h = mixedGame(kAllCorn, kAllCorn);
        ffPut(h, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 1, 20));
        h.mutablePlayerForTests(0).hand = {ffCard(799, "Kernel Renewal", CardType::Spell, LandscapeType::Cornfield, 1)};
        CHECK(h.playCard(0, 0, ffAt(1, 0)).ok && h.player(1).lanes[0].damage == 0 && !h.pendingChoice());
    }
}

// ------------------------------------------------------------------ Creatures that react to attacks and damage

void testFfCombatBurners() {
    // 612 Flameingo Captain: when SELF damages an opponent, burn them (1 damage for each token at the start of their turn)
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(612, "Captain", LandscapeType::LavaFlats, 2, 3, 11));
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(ffPlayerBurn(g, 1) == 1);
        CHECK(g.player(1).hp == 25 - 3 - 1 - 1 && g.activePlayer() == 1);   // 3 damage, 1 at once from the burn token, 1 more at the start of B's turn
        Game h = ffGameAtTurnThree();                                    // hitting a Creature is not damaging an opponent
        ffPut(h, 0, 0, ffCreature(612, "Captain", LandscapeType::LavaFlats, 2, 3, 11));
        ffPut(h, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 1, 20));
        CHECK(h.startFight().ok && h.fightWith(0).ok);
        CHECK(ffPlayerBurn(h, 1) == 0 && h.player(1).hp == 25);
    }
    // 613 Flameingo Fireplume Chief: costs 1 less for each burn token on Creatures; burns a Creature it damages (attacking or defending)
    {
        Game g = ffGameAtTurnThree();
        g.mutablePlayerForTests(0).hand = {ffCreature(613, "Chief", LandscapeType::LavaFlats, 4, 4, 10)};
        CHECK(g.effectiveCost(0, 0) == 4);
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 0, 1, ffCreature(8102, "Y", LandscapeType::LavaFlats, 1, 1, 20));
        ffSetBurn(g, 1, 0, 2);
        ffSetBurn(g, 0, 1, 1);
        CHECK(g.effectiveCost(0, 0) == 1);                               // 3 tokens on Creatures, mine and theirs
        ffSetBurn(g, 1, 0, 9);
        CHECK(g.effectiveCost(0, 0) == 0);                               // never below 0
        ffSetBurn(g, 1, 0, 0);
        ffSetBurn(g, 0, 1, 0);
        ffPut(g, 0, 0, ffCreature(613, "Chief", LandscapeType::LavaFlats, 4, 4, 10));
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(g.player(1).lanes[0].damage == 4 + 1 && ffBurn(g, 1, 0) == 1);   // it damaged X: burn it (1 damage at once)
        Game h = ffGameAtTurnThree();
        ffToTurnOf(h, 1);
        ffPut(h, 0, 0, ffCreature(613, "Chief", LandscapeType::LavaFlats, 4, 4, 10));
        ffPut(h, 1, 0, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 1, 20));
        CHECK(h.startFight().ok && h.fightWith(0).ok);
        CHECK(ffBurn(h, 1, 0) == 1);                                      // the Chief damaged it as the defender
    }
    // 778 Flameingo Blazeling: when SELF damages a Creature, burn that Creature if it wasn't burning
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(778, "Blazeling", LandscapeType::LavaFlats, 0, 1, 6));
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 2, 20));
        ffPut(g, 0, 1, ffCreature(778, "Blazeling", LandscapeType::LavaFlats, 0, 1, 6));
        ffPut(g, 1, 1, ffCreature(8102, "Y", LandscapeType::Cornfield, 1, 2, 20));
        ffSetBurn(g, 1, 1, 1);
        ffKeepTurnOpen(g);
        CHECK(g.startFight().ok && g.fightWith(0).ok && g.fightWith(1).ok);
        CHECK(ffBurn(g, 1, 0) == 1);                                      // not burning before: burns
        CHECK(ffBurn(g, 1, 1) == 1 && g.player(1).lanes[1].damage == 1);  // already burning: no new token
        Game h = ffGameAtTurnThree();
        ffToTurnOf(h, 1);
        ffPut(h, 0, 0, ffCreature(778, "Blazeling", LandscapeType::LavaFlats, 0, 1, 6));
        ffPut(h, 1, 0, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 2, 20));
        CHECK(h.startFight().ok && h.fightWith(0).ok);
        CHECK(ffBurn(h, 1, 0) == 1);                                      // damaged as the defender
        Game k = ffGameAtTurnThree();                                      // a lethal hit leaves nothing to burn
        ffPut(k, 0, 0, ffCreature(778, "Blazeling", LandscapeType::LavaFlats, 0, 5, 6));
        ffPut(k, 1, 0, ffCreature(8101, "Fraco", LandscapeType::Cornfield, 1, 1, 3));
        CHECK(k.startFight().ok && k.fightWith(0).ok);
        CHECK(!k.player(1).lanes[0].creature);
    }
    // 615 Flameingo Heat Eater: the first time you burn a Creature each turn, draw a card
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 3, ffCreature(615, "Heat Eater", LandscapeType::LavaFlats, 2, 1, 9));
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 0, 40));
        g.mutablePlayerForTests(0).hand = {ffCard(621, "Hot Shot", CardType::Spell, LandscapeType::LavaFlats, 0), ffCard(621, "Hot Shot", CardType::Spell, LandscapeType::LavaFlats, 0),
                                           ffCard(621, "Hot Shot", CardType::Spell, LandscapeType::LavaFlats, 0)};
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok);
        CHECK(g.player(0).hand.size() == 3);                              // 2 left + the card drawn
        CHECK(g.playCard(0, 0, ffAt(1, 0)).ok);
        CHECK(g.player(0).hand.size() == 2);                              // second burn of the turn: no card
        ScriptAccess access(g);
        access.burn(0, 3, 1, 1);                                          // burned by the opponent: not "you burn"
        CHECK(g.player(0).hand.size() == 2);
        Game h = ffGameAtTurnThree();                                     // the next turn counts again
        ffPut(h, 0, 3, ffCreature(615, "Heat Eater", LandscapeType::LavaFlats, 2, 1, 9));
        ffPut(h, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 0, 40));
        ScriptAccess ha(h);
        const std::size_t before = h.player(0).hand.size();
        ha.burn(1, 0, 3, 0);                                              // three tokens in one go: one card
        CHECK(h.player(0).hand.size() == before + 1);
        CHECK(h.endTurn().ok);
        ffToTurnOf(h, 0);
        h.mutablePlayerForTests(0).hand.clear();
        ScriptAccess hb(h);
        hb.burn(1, 0, 1, 0);
        CHECK(h.player(0).hand.size() == 1);
    }
    // 779 Heat Leapers: when you burn a Creature, put an [ATTACK] on SELF
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 3, ffCreature(779, "Leapers", LandscapeType::LavaFlats, 2, 2, 10));
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 0, 40));
        ffPut(g, 0, 0, ffCreature(8102, "Meu", LandscapeType::LavaFlats, 1, 0, 40));
        ScriptAccess access(g);
        access.burn(1, 0, 1, 0);
        access.burn(0, 0, 1, 0);                                          // my own Creature counts too
        CHECK(g.player(0).lanes[3].attackTokens == 2 && g.effectiveAttack(0, 3) == 4);
        access.burn(1, 0, 1, 1);                                          // the opponent burned it: no token
        CHECK(g.player(0).lanes[3].attackTokens == 2);
    }
    // 787 Hot Huts: when you burn an opposing Creature, deal 1 additional damage to it
    {
        Game g = ffGameAtTurnThree();
        ffBuild(g, 0, 0, ffCard(787, "Hot Huts", CardType::Building, LandscapeType::LavaFlats, 1));
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 0, 40));
        ffPut(g, 0, 1, ffCreature(8102, "Meu", LandscapeType::LavaFlats, 1, 0, 40));
        ScriptAccess access(g);
        access.burn(1, 0, 2, 0);
        CHECK(g.player(1).lanes[0].damage == 4 && ffBurn(g, 1, 0) == 2);  // per burn: 1 at once from the token + 1 extra from the Building
        access.burn(0, 1, 1, 0);
        CHECK(g.player(0).lanes[1].damage == 1);                          // not an opposing Creature: only the 1 damage of the token
        access.burn(1, 0, 1, 1);
        CHECK(g.player(1).lanes[0].damage == 5);                          // "when YOU burn": the opponent's own burn does not count (only the 1 of the token)
    }
    // 781 Furious Phoenix: +1 ATK for each burn token on Creatures
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(781, "Phoenix", LandscapeType::LavaFlats, 1, 1, 8));
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 8));
        CHECK(g.effectiveAttack(0, 0) == 1);
        ffSetBurn(g, 1, 0, 2);
        ffSetBurn(g, 0, 0, 3);
        CHECK(g.effectiveAttack(0, 0) == 6 && g.effectiveAttack(1, 0) == 1);
    }
}

void testFfAttackEffects() {
    // 623 Kangaroo Bat: every time SELF damages an opponent; 632 Kangaroo Cat: only the first time
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(623, "Bat", LandscapeType::Rainbow, 0, 2, 9));
        ffPut(g, 0, 1, ffCreature(632, "Cat", LandscapeType::Rainbow, 0, 2, 9));
        ffPut(g, 0, 2, ffCreature(623, "Bat2", LandscapeType::Rainbow, 0, 2, 9));
        ffPut(g, 1, 2, ffCreature(8101, "Bloqueio", LandscapeType::Cornfield, 1, 0, 40));
        CHECK(g.startFight().ok && g.fightWith(0).ok && g.fightWith(1).ok && g.fightWith(2).ok);
        CHECK(g.player(0).lanes[0].attackTokens == 1 && g.player(0).lanes[1].attackTokens == 1);
        CHECK(g.player(0).lanes[2].attackTokens == 0);                    // it hit a Creature, not an opponent
        CHECK(g.player(1).hp == 25 - 4);
        ffToTurnOf(g, 0);                                                 // B's turn passes
        CHECK(g.startFight().ok && g.fightWith(0).ok && g.fightWith(1).ok);
        CHECK(g.player(0).lanes[0].attackTokens == 2 && g.player(0).lanes[1].attackTokens == 1);   // Bat again, Cat never again
        CHECK(g.player(1).hp == 25 - 4 - 3 - 3);
    }
    // 784 Hampire: when SELF attacks, you heal HP equal to its ATK
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(784, "Hampire", LandscapeType::Rainbow, 1, 3, 1));
        g.mutablePlayerForTests(0).hp = 10;
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(g.player(0).hp == 13);
        Game h = ffGameAtTurnThree();                                      // healing is capped at the starting HP, and it also happens against a Creature
        ffPut(h, 0, 0, ffCreature(784, "Hampire", LandscapeType::Rainbow, 1, 3, 9));
        ffPut(h, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 0, 20));
        h.mutablePlayerForTests(0).hp = 24;
        CHECK(h.startFight().ok && h.fightWith(0).ok);
        CHECK(h.player(0).hp == 25);
    }
    // 777 Flameingo Ignisbeak: if an opposing Creature in this Lane is burning, SELF targets your opponent instead
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(777, "Ignisbeak", LandscapeType::LavaFlats, 2, 3, 10));
        ffPut(g, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 5, 10));
        ffSetBurn(g, 1, 0, 1);
        ffPut(g, 0, 1, ffCreature(777, "Ignisbeak", LandscapeType::LavaFlats, 2, 3, 10));
        ffPut(g, 1, 1, ffCreature(8102, "Normal", LandscapeType::Cornfield, 1, 5, 10));
        CHECK(g.startFight().ok);
        const FightPreview aimed = g.previewFight(0), normal = g.previewFight(1);   // the preview knows where the attack will go
        CHECK(aimed.valid && aimed.direct && aimed.damageDealt == 3 && aimed.damageTaken == 0);
        CHECK(normal.valid && !normal.direct && normal.damageTaken == 5);
        CHECK(g.fightWith(0).ok);
        CHECK(g.player(1).hp == 22 && g.player(1).lanes[0].damage == 0 && g.player(0).lanes[0].damage == 0);   // it hit the player: no counter-attack
        CHECK(g.fightWith(1).ok);
        CHECK(g.player(1).hp == 22 && g.player(1).lanes[1].damage == 3 && g.player(0).lanes[1].damage == 5);  // not burning: a normal fight
    }
    // 609 Flameingo Hotshot: when SELF attacks a burning Creature, you may deal 2 damage to another Creature; burn it if it is not burning
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(609, "Hotshot", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(g, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 1, 1, ffCreature(8102, "Outro", LandscapeType::Cornfield, 1, 1, 20));
        ffSetBurn(g, 1, 0, 1);
        ffKeepTurnOpen(g);
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->optional && g.pendingChoice()->options.size() == 3);
        CHECK(g.player(1).lanes[0].damage == 0);                          // the damage of the attack waits for the decision
        CHECK(!g.endTurn().ok);
        Game bot = g;                                                      // the bot hits the opposing Creature (not its own Hotshot)
        CHECK(botResolveChoice(bot, 0));
        CHECK(bot.player(1).lanes[1].damage == 3 && ffBurn(bot, 1, 1) == 1 && bot.player(1).lanes[0].damage == 2 && bot.player(0).lanes[0].damage == 1);
        CHECK(g.pick(2).ok);
        CHECK(g.player(1).lanes[1].damage == 3 && ffBurn(g, 1, 1) == 1);  // 2 damage and burned (1 more at once)
        CHECK(g.player(1).lanes[0].damage == 2 && g.player(0).lanes[0].damage == 1);   // then the attack was resolved
        // declined: only the attack happens
        Game h = ffGameAtTurnThree();
        ffPut(h, 0, 0, ffCreature(609, "Hotshot", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(h, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(h, 1, 1, ffCreature(8102, "Outro", LandscapeType::Cornfield, 1, 1, 20));
        ffSetBurn(h, 1, 0, 1);
        ffKeepTurnOpen(h);
        CHECK(h.startFight().ok && h.fightWith(0).ok && h.declineChoice().ok);
        CHECK(h.player(1).lanes[1].damage == 0 && ffBurn(h, 1, 1) == 0 && h.player(1).lanes[0].damage == 2);
        // the other Creature already burning: no new token; a defender that is not burning: no choice at all
        Game k = ffGameAtTurnThree();
        ffPut(k, 0, 0, ffCreature(609, "Hotshot", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(k, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(k, 1, 1, ffCreature(8102, "Outro", LandscapeType::Cornfield, 1, 1, 20));
        ffSetBurn(k, 1, 0, 1);
        ffSetBurn(k, 1, 1, 2);
        ffKeepTurnOpen(k);
        CHECK(k.startFight().ok && k.fightWith(0).ok && k.pick(2).ok);
        CHECK(ffBurn(k, 1, 1) == 2 && k.player(1).lanes[1].damage == 2);
        Game m = ffGameAtTurnThree();
        ffPut(m, 0, 0, ffCreature(609, "Hotshot", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(m, 1, 0, ffCreature(8101, "Normal", LandscapeType::Cornfield, 1, 1, 20));
        CHECK(m.startFight().ok && m.fightWith(0).ok && !m.pendingChoice());
        // a lethal 2 damage destroys it and burns nothing
        Game n = ffGameAtTurnThree();
        ffPut(n, 0, 0, ffCreature(609, "Hotshot", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(n, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(n, 1, 1, ffCreature(8102, "Fraco", LandscapeType::Cornfield, 1, 1, 2));
        ffSetBurn(n, 1, 0, 1);
        ffKeepTurnOpen(n);
        CHECK(n.startFight().ok && n.fightWith(0).ok && n.pick(2).ok && !n.player(1).lanes[1].creature);
    }
    // 619 Herbal Hurlers: this turn, damage dealt by friendly Creatures is healed from them
    {
        Game g = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Atacante", LandscapeType::NiceLands, 1, 3, 12));
        ffPut(g, 0, 1, ffCreature(8102, "Direto", LandscapeType::NiceLands, 1, 3, 12));
        ffPut(g, 1, 0, ffCreature(8103, "Alvo", LandscapeType::Cornfield, 1, 2, 20));
        g.mutablePlayerForTests(0).lanes[1].damage = 2;
        g.mutablePlayerForTests(0).hand = {ffCard(619, "Herbal Hurlers", CardType::Spell, LandscapeType::NiceLands, 1)};
        CHECK(g.playCard(0, 0).ok);
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(g.player(1).lanes[0].damage == 3 && g.player(0).lanes[0].damage == 0);   // it dealt 3 and took 2: healed 3
        CHECK(g.fightWith(1).ok);
        CHECK(g.player(1).hp == 22 && g.player(0).lanes[1].damage == 0);               // damage to a player is healed too
        // the opposing Creatures are not helped, and next turn the effect is gone
        Game h = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffPut(h, 0, 0, ffCreature(8101, "Atacante", LandscapeType::NiceLands, 1, 3, 12));
        h.mutablePlayerForTests(0).hand = {ffCard(619, "Herbal Hurlers", CardType::Spell, LandscapeType::NiceLands, 1)};
        CHECK(h.playCard(0, 0).ok);
        CHECK(h.endTurn().ok && h.activePlayer() == 1);
        ffPut(h, 1, 3, ffCreature(8104, "Inimigo", LandscapeType::Cornfield, 1, 3, 12));
        ffPut(h, 0, 3, ffCreature(8105, "Alvo", LandscapeType::NiceLands, 1, 0, 12));
        CHECK(h.startFight().ok && h.fightWith(3).ok);
        CHECK(h.player(0).lanes[3].damage == 3 && h.player(1).lanes[3].damage == 0);   // B's Creature is not helped
        ffToTurnOf(h, 0);
        CHECK(h.startFight().ok && h.fightWith(0).ok && h.player(1).hp == 19);          // 22 after the attack of turn 3, 3 more now
        CHECK(h.player(0).lanes[3].damage == 3);                                        // turn 5: no healing any more (the Hurlers lasted one turn)
    }
    // 798 Ragepop Totem: +2 ATK this turn; if that Creature defeats another Creature this turn, draw a card
    {
        Game g = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Meu", LandscapeType::Cornfield, 1, 3, 12));
        ffPut(g, 1, 0, ffCreature(8102, "Alvo", LandscapeType::Cornfield, 1, 1, 5));
        ffPut(g, 0, 1, ffCreature(8103, "Meu2", LandscapeType::Cornfield, 1, 3, 12));
        ffPut(g, 1, 1, ffCreature(8104, "Duro", LandscapeType::Cornfield, 1, 1, 9));
        g.mutablePlayerForTests(0).hand = {ffCard(798, "Ragepop Totem", CardType::Spell, LandscapeType::Cornfield, 0), ffCard(798, "Ragepop Totem", CardType::Spell, LandscapeType::Cornfield, 0)};
        CHECK(g.targetSpecs(0).size() == 1 && g.playCard(0, 0, ffAt(0, 0)).ok && g.playCard(0, 0, ffAt(0, 1)).ok);
        CHECK(g.effectiveAttack(0, 0) == 5 && g.effectiveAttack(0, 1) == 5);
        CHECK(g.player(0).hand.empty());
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(!g.player(1).lanes[0].creature && g.player(0).hand.size() == 1);   // defeated: draw
        CHECK(g.fightWith(1).ok);
        CHECK(g.player(1).lanes[1].creature && g.player(0).hand.size() == 1);    // 5 damage on a DEF 9 Creature: not defeated, no card
        Game h = ffGameAtTurnThree(kAllCorn, kAllCorn);                          // it must be a friendly Creature
        ffPut(h, 1, 0, ffCreature(8102, "Alvo", LandscapeType::Cornfield, 1, 1, 5));
        h.mutablePlayerForTests(0).hand = {ffCard(798, "Ragepop Totem", CardType::Spell, LandscapeType::Cornfield, 0)};
        CHECK(!h.canPlay(0, 0).ok);
    }
}

// ------------------------------------------------------------------ Armourdillos, Rhinoceros, Gobble, Cobnoblins

void testFfArmourdillos() {
    // 789 Eloquent Armourdillo: when SELF replaces a Creature, put an [ATTACK] on it (on SELF, see the comment in the script)
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Velho", LandscapeType::NiceLands, 1, 1, 5));
        g.mutablePlayerForTests(0).hand = {ffCreature(789, "Eloquent", LandscapeType::NiceLands, 1, 2, 8), ffCreature(789, "Eloquent", LandscapeType::NiceLands, 1, 2, 8)};
        CHECK(g.playCard(0, 1).ok && g.player(0).lanes[1].attackTokens == 0);   // an empty Lane: nothing is replaced
        CHECK(g.playCard(0, 0).ok);
        CHECK(g.player(0).lanes[0].attackTokens == 1 && g.effectiveAttack(0, 0) == 3);
    }
    // 790 Gallant Armourdillo: when SELF replaces a Creature, play the top card of your deck for free (it cannot be declined)
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Velho", LandscapeType::NiceLands, 1, 1, 5));
        g.mutablePlayerForTests(0).hand = {ffCreature(790, "Gallant", LandscapeType::NiceLands, 2, 3, 9)};
        g.mutablePlayerForTests(0).deck.push_back(ffCreature(8102, "Topo", LandscapeType::NiceLands, 1, 2, 4));
        const std::size_t deck = g.player(0).deck.size();
        CHECK(g.playCard(0, 0).ok);
        CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed && g.pendingChoice()->mandatory);
        CHECK(!g.declineChoice().ok && g.pendingChoice());                      // not a "you may"
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && !bot.pendingChoice() && bot.player(0).deck.size() == deck - 1);
        CHECK(g.playRevealed(1, {}).ok && !g.pendingChoice());
        CHECK(g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->id == 8102 && g.player(0).deck.size() == deck - 1);
        CHECK(g.actionsLeft() == 0);                                            // free: only Gallant's 2 Actions were paid
        // no replacement: nothing is played
        Game h = mixedGame(kFfNice, kAllCorn);
        h.mutablePlayerForTests(0).hand = {ffCreature(790, "Gallant", LandscapeType::NiceLands, 2, 3, 9)};
        h.mutablePlayerForTests(0).deck.push_back(ffCreature(8102, "Topo", LandscapeType::NiceLands, 1, 2, 4));
        CHECK(h.playCard(0, 0).ok && !h.pendingChoice());
    }
    // 791 Rhinoceros: if SELF is the first card you played this turn, put an [ATTACK] on it
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        g.mutablePlayerForTests(0).hand = {ffCreature(791, "Rhino", LandscapeType::Rainbow, 1, 3, 3), ffCreature(791, "Rhino", LandscapeType::Rainbow, 1, 3, 3)};
        CHECK(g.playCard(0, 0).ok && g.player(0).lanes[0].attackTokens == 1);
        CHECK(g.playCard(0, 1).ok && g.player(0).lanes[1].attackTokens == 0);   // the second card of the turn
        Game h = mixedGame(kFfLava, kAllCorn);                                    // any card counts, a Spell too
        ffPut(h, 1, 0, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 1, 9));
        h.mutablePlayerForTests(0).hand = {ffCard(621, "Hot Shot", CardType::Spell, LandscapeType::LavaFlats, 0), ffCreature(791, "Rhino", LandscapeType::Rainbow, 1, 3, 3)};
        CHECK(h.playCard(0, 0, ffAt(1, 0)).ok && h.playCard(0, 1).ok && h.player(0).lanes[1].attackTokens == 0);
    }
    // 580 Chivalrous Armourdillo: you may heal 3 damage from another Creature; if it still has damage, draw a card
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Ferido", LandscapeType::NiceLands, 1, 1, 12));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 12));
        g.mutablePlayerForTests(0).lanes[0].damage = 5;
        g.mutablePlayerForTests(1).lanes[0].damage = 4;
        g.mutablePlayerForTests(0).hand = {ffCreature(580, "Chivalrous", LandscapeType::NiceLands, 1, 1, 6)};
        CHECK(g.playCard(0, 1).ok);
        CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->optional && g.pendingChoice()->options.size() == 2);   // not itself
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && bot.player(0).lanes[0].damage == 2 && bot.player(0).hand.size() == 1);   // the bot heals its own Creature
        CHECK(g.pick(0).ok);
        CHECK(g.player(0).lanes[0].damage == 2 && g.player(0).hand.size() == 1);   // still damaged: draw
        Game h = mixedGame(kFfNice, kAllCorn);
        ffPut(h, 0, 0, ffCreature(8101, "Ferido", LandscapeType::NiceLands, 1, 1, 12));
        h.mutablePlayerForTests(0).lanes[0].damage = 3;
        h.mutablePlayerForTests(0).hand = {ffCreature(580, "Chivalrous", LandscapeType::NiceLands, 1, 1, 6)};
        CHECK(h.playCard(0, 1).ok && h.pick(0).ok);
        CHECK(h.player(0).lanes[0].damage == 0 && h.player(0).hand.empty());      // fully healed: no card
        Game k = mixedGame(kFfNice, kAllCorn);                                      // "you may": it can be declined
        ffPut(k, 0, 0, ffCreature(8101, "Ferido", LandscapeType::NiceLands, 1, 1, 12));
        k.mutablePlayerForTests(0).lanes[0].damage = 3;
        k.mutablePlayerForTests(0).hand = {ffCreature(580, "Chivalrous", LandscapeType::NiceLands, 1, 1, 6)};
        CHECK(k.playCard(0, 1).ok && k.declineChoice().ok && k.player(0).lanes[0].damage == 3);
        Game m = mixedGame(kFfNice, kAllCorn);                                      // no other Creature: no choice
        m.mutablePlayerForTests(0).hand = {ffCreature(580, "Chivalrous", LandscapeType::NiceLands, 1, 1, 6)};
        CHECK(m.playCard(0, 1).ok && !m.pendingChoice());
    }
    // 660 Refined Armourdillo: if you played a Creature with cost 2 or greater this turn, you may play SELF for free
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        g.mutablePlayerForTests(0).hand = {ffCreature(8102, "Dois", LandscapeType::NiceLands, 2, 1, 3), ffCreature(660, "Refined", LandscapeType::NiceLands, 1, 3, 6)};
        CHECK(g.effectiveCost(0, 1) == 1);
        CHECK(g.playCard(0, 0).ok);                                               // the cost 2 Creature: both Actions
        CHECK(g.effectiveCost(0, 0) == 0);
        CHECK(g.actionsLeft() == 0 && g.canPlay(0, 1).ok);                        // free, with no Actions left
        CHECK(g.playCard(0, 1).ok && g.actionsLeft() == 0 && g.player(0).lanes[1].creature && g.player(0).lanes[1].creature->id == 660);
        Game one = mixedGame(kFfNice, kAllCorn);                                   // a cost 1 Creature is not enough
        one.mutablePlayerForTests(0).hand = {ffCreature(8101, "Um", LandscapeType::NiceLands, 1, 1, 3), ffCreature(660, "Refined", LandscapeType::NiceLands, 1, 3, 6)};
        CHECK(one.playCard(0, 0).ok && one.effectiveCost(0, 0) == 1);
        Game h = mixedGame(kFfNice, kAllCorn);                                    // the next turn it costs 1 again
        h.mutablePlayerForTests(0).hand = {ffCreature(8102, "Dois", LandscapeType::NiceLands, 2, 1, 3)};
        CHECK(h.playCard(0, 0).ok);
        CHECK(h.endTurn().ok);
        ffToTurnOf(h, 0);
        h.mutablePlayerForTests(0).hand = {ffCreature(660, "Refined", LandscapeType::NiceLands, 1, 3, 6)};
        CHECK(h.effectiveCost(0, 0) == 1);
    }
    // 802 Polished Armourdillo: your other Creatures with Whump cost 1 less to play
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 0, 3, ffCreature(802, "Polished", LandscapeType::NiceLands, 4, 4, 13, "Whump. Your other Creatures with Whump cost 1 less to play."));
        g.mutablePlayerForTests(0).hand = {ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ..."),            // Whump
                                           ffCreature(789, "Eloquent", LandscapeType::NiceLands, 1, 2, 8),                              // no Whump
                                           ffCreature(8150, "Armadilho X", LandscapeType::NiceLands, 2, 1, 1, "Whump. Algo."),           // Whump by its text
                                           ffCreature(802, "Polished", LandscapeType::NiceLands, 4, 4, 13, "Whump. ..."),              // another Polished
                                           ffCard(8151, "Magia", CardType::Spell, LandscapeType::NiceLands, 2, 0, 0, "Whump. Magia.")};  // not a Creature
        CHECK(g.effectiveCost(0, 0) == 3 && g.effectiveCost(0, 1) == 1 && g.effectiveCost(0, 2) == 1 && g.effectiveCost(0, 3) == 3 && g.effectiveCost(0, 4) == 2);
        Game h = mixedGame(kFfNice, kAllCorn);                                    // the opponent's Polished does not help me
        ffPut(h, 1, 3, ffCreature(802, "Polished", LandscapeType::Cornfield, 4, 4, 13, "Whump. ..."));
        h.mutablePlayerForTests(0).hand = {ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ...")};
        CHECK(h.effectiveCost(0, 0) == 4);
    }
    // 714 Valiant Armourdillo: when SELF is played from your hand, destroy an opposing Creature in its Lane
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 1, 1, ffCreature(8101, "Alvo", LandscapeType::Cornfield, 1, 1, 30));
        ffPut(g, 1, 2, ffCreature(8102, "Outro", LandscapeType::Cornfield, 1, 1, 30));
        g.mutablePlayerForTests(0).hand = {ffCreature(714, "Valiant", LandscapeType::NiceLands, 0, 6, 14), ffCreature(714, "Valiant", LandscapeType::NiceLands, 0, 6, 14)};
        CHECK(g.playCard(0, 0).ok && g.player(1).lanes[1].creature && g.player(1).lanes[2].creature);   // empty opposing Lane: nothing
        CHECK(g.playCard(0, 1).ok && !g.player(1).lanes[1].creature && g.player(1).lanes[2].creature);  // it destroys the Creature in front
        // not played from the hand (put into play by an effect): nothing happens
        ScriptAccess access(g);
        access.putIntoPlay(0, ffCreature(714, "Valiant", LandscapeType::NiceLands, 0, 6, 14), 2, {}, false);
        CHECK(g.player(1).lanes[2].creature && g.player(0).lanes[2].creature);
        access.putIntoPlay(0, ffCreature(714, "Valiant", LandscapeType::NiceLands, 0, 6, 14), 2, {}, true);   // from hand, replacing one of my own
        CHECK(!g.player(1).lanes[2].creature);
    }
    // 792 Gracious / 793 Genteel Armourdillo: when an opposing Creature attacks, you may have it attack SELF instead
    {
        Game g = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffToTurnOf(g, 1);
        ffPut(g, 0, 1, ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ..."));
        ffPut(g, 1, 0, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 3, 9));
        CHECK(g.startFight().ok && g.fightWith(0).ok);                                // B attacks the empty Lane 0 of A
        CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->optional && g.player(0).hp == 25);   // nothing happened yet
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && bot.player(0).hp == 25 && bot.player(0).lanes[1].damage == 3 && bot.player(1).lanes[0].damage == 4);
        Game dec = g;
        CHECK(dec.declineChoice().ok && dec.player(0).hp == 22 && dec.player(0).lanes[1].damage == 0);
        CHECK(g.pick(0).ok);
        CHECK(g.player(0).hp == 25 && g.player(0).lanes[1].damage == 3 && g.player(1).lanes[0].damage == 4);   // the Creature hit Gracious, and took its counter-attack
        // an attack that already goes to the Armourdillo's Lane is not offered; neither are attacks of my own Creatures
        Game h = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffToTurnOf(h, 1);
        ffPut(h, 0, 1, ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ..."));
        ffPut(h, 1, 1, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 3, 9));
        CHECK(h.startFight().ok && h.fightWith(1).ok && !h.pendingChoice());
        Game k = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffPut(k, 0, 1, ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ..."));
        ffPut(k, 0, 0, ffCreature(8102, "Meu", LandscapeType::NiceLands, 1, 3, 9));
        CHECK(k.startFight().ok && k.fightWith(0).ok && !k.pendingChoice());
        // a weak Creature of mine is the target: the bot saves it by choosing the Armourdillo
        Game m = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffToTurnOf(m, 1);
        ffPut(m, 0, 1, ffCreature(793, "Genteel", LandscapeType::NiceLands, 3, 3, 14, "Whump. ..."));
        ffPut(m, 0, 0, ffCreature(8103, "Fraco", LandscapeType::NiceLands, 1, 1, 3));
        ffPut(m, 1, 0, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 3, 9));
        CHECK(m.startFight().ok && m.fightWith(0).ok && m.pendingChoice());
        CHECK(botResolveChoice(m, 0) && m.player(0).lanes[0].creature && m.player(0).lanes[0].damage == 0 && m.player(0).lanes[1].damage == 3);
        // two Armourdillos: each one asks; the last "yes" decides, declining the second keeps the first
        Game t = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffToTurnOf(t, 1);
        ffPut(t, 0, 1, ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ..."));
        ffPut(t, 0, 2, ffCreature(793, "Genteel", LandscapeType::NiceLands, 3, 3, 14, "Whump. ..."));
        ffPut(t, 1, 0, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 3, 9));
        CHECK(t.startFight().ok && t.fightWith(0).ok && t.pendingChoice());
        CHECK(t.pick(0).ok && t.pendingChoice() && t.player(0).hp == 25);           // the second one still asks
        CHECK(t.declineChoice().ok && t.player(0).hp == 25 && t.player(0).lanes[1].damage == 3 && t.player(0).lanes[2].damage == 0);
    }
}

// Gobble (the five Cobnoblins): a replaced Gobble Creature goes under its replacement, which gains its ATK, DEF and tokens, damage included.
void testFfGobbleRule() {
    Game g = mixedGame(kAllCorn, kAllCorn);
    ffPut(g, 0, 0, ffCreature(675, "Treasured", LandscapeType::Cornfield, 1, 1, 4, "Gobble. FLOOP >>> Draw a card."));
    g.mutablePlayerForTests(0).lanes[0].damage = 2;
    g.mutablePlayerForTests(0).lanes[0].attackTokens = 1;
    g.mutablePlayerForTests(0).lanes[0].tags["burn"] = 1;
    ffPut(g, 0, 1, ffCreature(8101, "Normal", LandscapeType::Cornfield, 1, 1, 4));
    g.mutablePlayerForTests(0).hand = {ffCreature(8102, "Novo", LandscapeType::Cornfield, 1, 2, 5, "Gobble. Algo."), ffCreature(8103, "Outro", LandscapeType::Cornfield, 1, 3, 6),
                                       ffCreature(8104, "Sem Gobble", LandscapeType::Cornfield, 0, 5, 5)};
    CHECK(g.playCard(0, 0).ok);
    const Lane& l = g.player(0).lanes[0];
    CHECK(l.creature && l.creature->id == 8102 && l.under.size() == 1 && l.under[0].id == 675);
    CHECK(l.damage == 2 && l.attackTokens == 1 && ffBurn(g, 0, 0) == 1);        // damage and tokens come along
    CHECK(g.effectiveAttack(0, 0) == 2 + 1 + 1 && g.effectiveDefense(0, 0) == 5 + 4);   // its own + the Cobnoblin's ATK/DEF (+ the [ATTACK] token)
    bool inDiscard = false;
    for (const Card& c : g.player(0).discard) inDiscard = inDiscard || c.id == 675;
    CHECK(!inDiscard);                                                            // it is under the new Creature, not discarded
    // a Creature without Gobble is replaced normally
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.player(0).lanes[1].under.empty() && g.player(0).lanes[1].damage == 0 && g.effectiveAttack(0, 1) == 3 && g.player(0).discard.size() == 1 && g.player(0).discard[0].id == 8101);
    // Gobble stacks: the next replacement (the Creature above has Gobble too) takes everything, the first Cobnoblin included
    g.mutablePlayerForTests(0).hand = {ffCreature(8103, "Outro", LandscapeType::Cornfield, 0, 3, 6)};
    CHECK(g.playCard(0, 0).ok);
    const Lane& m = g.player(0).lanes[0];
    CHECK(m.under.size() == 2 && m.damage == 2 && m.attackTokens == 1);
    CHECK(g.effectiveAttack(0, 0) == 3 + (2 + 1) + 1 && g.effectiveDefense(0, 0) == 6 + (5 + 4));
    // when it leaves play everything under it goes to the discard pile
    ScriptAccess access(g);
    access.destroyCreature(0, 0);
    int found = 0;
    for (const Card& c : g.player(0).discard) found += c.id == 675 || c.id == 8102 || c.id == 8103;
    CHECK(found == 3 && g.player(0).lanes[0].under.empty());
}

void testFfCobnoblins() {
    // 675 Treasured Cobnoblin: FLOOP >>> Draw a card
    {
        Game g = mixedGame(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(675, "Treasured", LandscapeType::Cornfield, 1, 1, 4, "Gobble. FLOOP >>> Draw a card."));
        CHECK(!g.canActivate(0, false).ok);                                       // nobody floops on the opening turn
        Game h = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(h, 0, 0, ffCreature(675, "Treasured", LandscapeType::Cornfield, 1, 1, 4, "Gobble. FLOOP >>> Draw a card."));
        CHECK(h.canActivate(0, false).ok && h.activate(0, false).ok);
        CHECK(h.player(0).hand.size() == 1 && !h.activate(0, false).ok);          // once (it is exhausted now)
    }
    // 794 Darling Cobnoblin: FLOOP >>> Place an [ATTACK] on target friendly Creature
    {
        Game g = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(794, "Darling", LandscapeType::Cornfield, 1, 2, 3));
        ffPut(g, 0, 1, ffCreature(8101, "Amigo", LandscapeType::Cornfield, 1, 1, 3));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 3));
        CHECK(g.activateSpecs(0, false).size() == 1 && g.activateSpecs(0, false)[0].kind == TargetKind::TeamCreature);
        CHECK(!g.activate(0, false, ffAt(1, 0)).ok);                              // not an opposing Creature
        CHECK(g.activate(0, false, ffAt(0, 1)).ok && g.player(0).lanes[1].attackTokens == 1 && g.player(1).lanes[0].attackTokens == 0);
    }
    // 795 Precious Cobnoblin: FLOOP >>> Either heal 2 damage or remove 1 non-damage token from target friendly Creature
    {
        Game g = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(795, "Precious", LandscapeType::Cornfield, 1, 2, 3));
        ffPut(g, 0, 1, ffCreature(8101, "Ferido", LandscapeType::Cornfield, 1, 1, 9));
        g.mutablePlayerForTests(0).lanes[1].damage = 4;
        CHECK(g.activate(0, false, ffAt(0, 1)).ok && g.player(0).lanes[1].damage == 2 && !g.pendingChoice());   // only damage: heal 2
        Game h = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(h, 0, 0, ffCreature(795, "Precious", LandscapeType::Cornfield, 1, 2, 3));
        ffPut(h, 0, 1, ffCreature(8101, "Tudo", LandscapeType::Cornfield, 1, 1, 9));
        h.mutablePlayerForTests(0).lanes[1].damage = 4;
        h.mutablePlayerForTests(0).lanes[1].attackTokens = 2;
        ffSetBurn(h, 0, 1, 3);
        CHECK(h.activate(0, false, ffAt(0, 1)).ok && h.pendingChoice() && h.pendingChoice()->options.size() == 3);
        Game bot = h;
        CHECK(botResolveChoice(bot, 0) && bot.player(0).lanes[1].damage == 4 && ffBurn(bot, 0, 1) == 2 && bot.player(0).lanes[1].attackTokens == 2);   // the bot removes a burn token
        CHECK(h.pick(1).ok && h.player(0).lanes[1].attackTokens == 1 && ffBurn(h, 0, 1) == 3 && h.player(0).lanes[1].damage == 4);                 // remove an [ATTACK]
        Game k = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(k, 0, 0, ffCreature(795, "Precious", LandscapeType::Cornfield, 1, 2, 3));
        ffPut(k, 0, 1, ffCreature(8101, "Limpo", LandscapeType::Cornfield, 1, 1, 9));
        CHECK(k.activate(0, false, ffAt(0, 1)).ok && !k.pendingChoice());          // nothing to heal or remove: nothing happens
    }
    // 579 Cherished Cobnoblin: FLOOP >>> Remove 1 or 2 non-damage tokens from target Creature. Then, place that many [ATTACK] on target friendly Creature
    {
        Game g = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(579, "Cherished", LandscapeType::Cornfield, 2, 3, 4, "Gobble. ..."));
        ffPut(g, 0, 1, ffCreature(8101, "Amigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        g.mutablePlayerForTests(1).lanes[0].attackTokens = 2;
        CHECK(g.activateSpecs(0, false).size() == 2);
        CHECK(g.activateWithTargets(0, false, {ffAt(1, 0), ffAt(0, 1)}).ok);
        CHECK(g.pendingChoice() && g.pendingChoice()->options.size() == 2 && g.player(1).lanes[0].attackTokens == 2);   // 1 or 2?
        CHECK(g.pick(1).ok);
        CHECK(g.player(1).lanes[0].attackTokens == 0 && g.player(0).lanes[1].attackTokens == 2 && !g.pendingChoice());   // two removed, two placed
        // a single token: no question
        Game h = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(h, 0, 0, ffCreature(579, "Cherished", LandscapeType::Cornfield, 2, 3, 4, "Gobble. ..."));
        ffPut(h, 0, 1, ffCreature(8101, "Amigo", LandscapeType::Cornfield, 1, 1, 9));
        ffSetBurn(h, 0, 1, 1);
        CHECK(h.activateWithTargets(0, false, {ffAt(0, 1), ffAt(0, 1)}).ok && !h.pendingChoice());
        CHECK(ffBurn(h, 0, 1) == 0 && h.player(0).lanes[1].attackTokens == 1);       // a burn token became an [ATTACK] on itself
        // no tokens at all: nothing is removed, nothing is placed
        Game k = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(k, 0, 0, ffCreature(579, "Cherished", LandscapeType::Cornfield, 2, 3, 4, "Gobble. ..."));
        ffPut(k, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        k.mutablePlayerForTests(1).lanes[0].damage = 3;                              // damage is not a token
        CHECK(k.activateWithTargets(0, false, {ffAt(1, 0), ffAt(0, 0)}).ok && !k.pendingChoice() && k.player(0).lanes[0].attackTokens == 0 && k.player(1).lanes[0].damage == 3);
        // two kinds of tokens: the player chooses which ones go
        Game m = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(m, 0, 0, ffCreature(579, "Cherished", LandscapeType::Cornfield, 2, 3, 4, "Gobble. ..."));
        ffPut(m, 0, 1, ffCreature(8101, "Amigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(m, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        m.mutablePlayerForTests(1).lanes[0].attackTokens = 1;
        ffSetBurn(m, 1, 0, 1);
        CHECK(m.activateWithTargets(0, false, {ffAt(1, 0), ffAt(0, 1)}).ok && m.pendingChoice());
        CHECK(m.pick(1).ok && m.pendingChoice() && m.pendingChoice()->options.size() == 2);   // 2 tokens: which one first
        CHECK(m.pick(1).ok && !m.pendingChoice());                                          // the burn token first, the [ATTACK] is left alone for the second (auto)
        CHECK(ffBurn(m, 1, 0) == 0 && m.player(1).lanes[0].attackTokens == 0 && m.player(0).lanes[1].attackTokens == 2);
        // removing only 1 of 2 kinds
        Game n = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(n, 0, 0, ffCreature(579, "Cherished", LandscapeType::Cornfield, 2, 3, 4, "Gobble. ..."));
        ffPut(n, 0, 1, ffCreature(8101, "Amigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(n, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        n.mutablePlayerForTests(1).lanes[0].attackTokens = 1;
        ffSetBurn(n, 1, 0, 1);
        CHECK(n.activateWithTargets(0, false, {ffAt(1, 0), ffAt(0, 1)}).ok && n.pick(0).ok && n.pick(0).ok);   // remove 1, and it is the [ATTACK]
        CHECK(n.player(1).lanes[0].attackTokens == 0 && ffBurn(n, 1, 0) == 1 && n.player(0).lanes[1].attackTokens == 1);
    }
    // 718 Adored Cobnoblin: FLOOP >>> Reduce the cost of the next Creature you play by 1
    {
        Game g = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(718, "Adored", LandscapeType::Cornfield, 1, 1, 4, "Gobble. ..."));
        ffPut(g, 0, 1, ffCreature(718, "Adored", LandscapeType::Cornfield, 1, 1, 4, "Gobble. ..."));
        g.mutablePlayerForTests(0).hand = {ffCreature(8101, "Dois", LandscapeType::Cornfield, 2, 1, 3), ffCreature(8102, "Dois B", LandscapeType::Cornfield, 2, 1, 3),
                                           ffCard(8103, "Magia", CardType::Spell, LandscapeType::Cornfield, 1)};
        CHECK(g.effectiveCost(0, 0) == 2);
        CHECK(g.activate(0, false).ok);
        CHECK(g.effectiveCost(0, 0) == 1 && g.effectiveCost(0, 2) == 1);            // Creatures only: the Spell keeps its cost
        CHECK(g.activate(1, false).ok && g.effectiveCost(0, 0) == 0);                // the second one stacks
        CHECK(g.playCard(0, 3).ok && g.actionsLeft() == 2);                          // free
        CHECK(g.effectiveCost(0, 0) == 2);                                           // spent by that Creature
        // the discount survives the Cobnoblin that gave it
        Game h = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(h, 0, 0, ffCreature(718, "Adored", LandscapeType::Cornfield, 1, 1, 4, "Gobble. ..."));
        h.mutablePlayerForTests(0).hand = {ffCreature(8101, "Dois", LandscapeType::Cornfield, 2, 1, 3)};
        CHECK(h.activate(0, false).ok);
        ScriptAccess access(h);
        access.destroyCreature(0, 0);                                                // it leaves play: the discount is still there
        CHECK(h.effectiveCost(0, 0) == 1 && h.playCard(0, 0).ok && h.actionsLeft() == 1);
        // it waits for the next Creature, even on another turn
        Game k = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(k, 0, 0, ffCreature(718, "Adored", LandscapeType::Cornfield, 1, 1, 4, "Gobble. ..."));
        CHECK(k.activate(0, false).ok);
        CHECK(k.endTurn().ok);
        ffToTurnOf(k, 0);
        k.mutablePlayerForTests(0).hand = {ffCreature(8101, "Dois", LandscapeType::Cornfield, 2, 1, 3)};
        CHECK(k.effectiveCost(0, 0) == 1);
        Game m = mixedGame(kAllCorn, kAllCorn);                                       // nothing on the opening turn: it is a Floop
        ffPut(m, 0, 0, ffCreature(718, "Adored", LandscapeType::Cornfield, 1, 1, 4, "Gobble. ..."));
        CHECK(!m.canActivate(0, false).ok);
    }
}

// ------------------------------------------------------------------ Creatures leaving play, abilities, Buildings

void testFfLeavingPlay() {
    // 582 Cozy Kiln: when an opposing burning Creature in this Lane leaves play, burn that Creature's owner
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffBuild(g, 0, 0, ffCard(582, "Cozy Kiln", CardType::Building, LandscapeType::Rainbow, 1));
        ffPut(g, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 1, ffCreature(8102, "Outra faixa", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 2, ffCreature(8103, "Sem queimar", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 0, 0, ffCreature(8104, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        ffSetBurn(g, 1, 0, 2);
        ffSetBurn(g, 1, 1, 2);
        ffSetBurn(g, 0, 0, 2);
        ScriptAccess access(g);
        access.destroyCreature(1, 1);                                     // burning, but in another Lane
        access.destroyCreature(0, 0);                                     // mine
        CHECK(ffPlayerBurn(g, 1) == 0 && ffPlayerBurn(g, 0) == 0);
        ffPut(g, 0, 0, ffCreature(8104, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        access.destroyCreature(1, 2);                                     // not burning (and not in front of the Kiln)
        CHECK(ffPlayerBurn(g, 1) == 0);
        access.destroyCreature(1, 0);                                     // the opposing burning Creature in this Lane
        CHECK(ffPlayerBurn(g, 1) == 1 && ffPlayerBurn(g, 0) == 0);
        CHECK(g.endTurn().ok);                                            // at the start of B's turn the burn token hurts (1 damage per token)
        CHECK(g.player(1).hp == 23);   // 1 at once when burned + 1 at the start of B's turn
        // a Creature that is not burning leaves: nothing; one that is replaced (not destroyed) counts too
        Game h = mixedGame(kFfLava, kAllCorn);
        ffBuild(h, 0, 0, ffCard(582, "Cozy Kiln", CardType::Building, LandscapeType::Rainbow, 1));
        ffPut(h, 1, 0, ffCreature(8101, "Limpo", LandscapeType::Cornfield, 1, 1, 9));
        ScriptAccess ha(h);
        ha.destroyCreature(1, 0);
        CHECK(ffPlayerBurn(h, 1) == 0);
        Game k = ffGameAtTurnThree(kFfLava, kAllCorn);
        ffToTurnOf(k, 1);
        ffBuild(k, 0, 0, ffCard(582, "Cozy Kiln", CardType::Building, LandscapeType::Rainbow, 1));
        ffPut(k, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 9));
        ffSetBurn(k, 1, 0, 3);
        k.mutablePlayerForTests(1).hand = {ffCreature(8102, "Novo", LandscapeType::Cornfield, 0, 1, 9)};
        CHECK(k.playCard(0, 0).ok);                                       // B replaces its own burning Creature
        CHECK(ffPlayerBurn(k, 1) == 1);
    }
    // 717 Scorchcrawler: when an opposing burning Creature leaves play, you may burn target Creature once for each burn token on it
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 0, 3, ffCreature(717, "Scorchcrawler", LandscapeType::LavaFlats, 1, 1, 4));
        ffPut(g, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 1, ffCreature(8102, "Alvo", LandscapeType::Cornfield, 1, 1, 30));
        ffSetBurn(g, 1, 0, 2);
        ScriptAccess access(g);
        access.destroyCreature(1, 0);
        CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->optional);
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && ffBurn(bot, 1, 1) == 2);        // the bot burns an opposing Creature
        Game dec = g;
        CHECK(dec.declineChoice().ok && ffBurn(dec, 1, 1) == 0);          // "you may"
        // options: Scorchcrawler itself and the other opposing Creature
        CHECK(g.pendingChoice()->options.size() == 2);
        CHECK(g.pick(1).ok && ffBurn(g, 1, 1) == 2 && ffBurn(g, 0, 3) == 0);
        // not burning / mine / without tokens: nothing
        Game h = mixedGame(kFfLava, kAllCorn);
        ffPut(h, 0, 3, ffCreature(717, "Scorchcrawler", LandscapeType::LavaFlats, 1, 1, 4));
        ffPut(h, 1, 0, ffCreature(8101, "Limpo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(h, 0, 0, ffCreature(8102, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        ffSetBurn(h, 0, 0, 2);
        ScriptAccess ha(h);
        ha.destroyCreature(1, 0);
        ha.destroyCreature(0, 0);
        CHECK(!h.pendingChoice());
    }
    // 703 Ascension Silo: once per turn, when your Creature in this Lane leaves play, draw 1 card
    {
        Game g = mixedGame(kAllCorn, kAllCorn);
        ffBuild(g, 0, 0, ffCard(703, "Ascension Silo", CardType::Building, LandscapeType::Cornfield, 1));
        ffPut(g, 0, 0, ffCreature(8101, "A", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 0, 1, ffCreature(8102, "B", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 0, ffCreature(8103, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        ScriptAccess access(g);
        access.destroyCreature(0, 1);                                      // another Lane
        access.destroyCreature(1, 0);                                      // not mine
        CHECK(g.player(0).hand.empty());
        access.destroyCreature(0, 0);
        CHECK(g.player(0).hand.size() == 1);
        ffPut(g, 0, 0, ffCreature(8101, "A", LandscapeType::Cornfield, 1, 1, 9));
        access.destroyCreature(0, 0);                                      // once per turn
        CHECK(g.player(0).hand.size() == 1);
        // a replacement is a Creature leaving play too, and the next turn it works again
        Game h = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffBuild(h, 0, 0, ffCard(703, "Ascension Silo", CardType::Building, LandscapeType::Cornfield, 1));
        ffPut(h, 0, 0, ffCreature(8101, "A", LandscapeType::Cornfield, 1, 1, 9));
        h.mutablePlayerForTests(0).hand = {ffCreature(8102, "Novo", LandscapeType::Cornfield, 0, 1, 9), ffCreature(8103, "Novo2", LandscapeType::Cornfield, 0, 1, 9)};
        CHECK(h.playCard(0, 0).ok && h.player(0).hand.size() == 2);       // 1 left + the card drawn
        CHECK(h.playCard(0, 0).ok && h.player(0).hand.size() == 1);       // the second replacement of the turn: no card
    }
    // 661 Resonant Spellhold: when you play a Creature in this Lane, you may return a Spell of lesser cost from your discard pile to your hand
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffBuild(g, 0, 0, ffCard(661, "Resonant Spellhold", CardType::Building, LandscapeType::Rainbow, 1));
        g.mutablePlayerForTests(0).discard = {ffCard(8110, "S0", CardType::Spell, LandscapeType::Rainbow, 0), ffCard(8111, "S1", CardType::Spell, LandscapeType::Rainbow, 1),
                                              ffCard(8112, "S2", CardType::Spell, LandscapeType::Rainbow, 2), ffCreature(8113, "Criatura", LandscapeType::Rainbow, 0, 1, 1)};
        g.mutablePlayerForTests(0).hand = {ffCreature(8101, "Custo2", LandscapeType::LavaFlats, 2, 1, 3), ffCreature(8102, "Fora", LandscapeType::LavaFlats, 0, 1, 3)};
        CHECK(g.playCard(1, 1).ok && !g.pendingChoice());                  // another Lane: no
        CHECK(g.playCard(0, 0).ok);
        CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->optional && g.pendingChoice()->options.size() == 2);   // S0 and S1, not S2, not a Creature
        Game dec = g;
        CHECK(dec.declineChoice().ok && dec.player(0).hand.empty() && dec.player(0).discard.size() == 4);
        CHECK(g.pick(1).ok);
        CHECK(g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 8111 && g.player(0).discard.size() == 3);
        // cost 0: no Spell has a lesser cost
        Game h = mixedGame(kFfLava, kAllCorn);
        ffBuild(h, 0, 0, ffCard(661, "Resonant Spellhold", CardType::Building, LandscapeType::Rainbow, 1));
        h.mutablePlayerForTests(0).discard = {ffCard(8110, "S0", CardType::Spell, LandscapeType::Rainbow, 0)};
        h.mutablePlayerForTests(0).hand = {ffCreature(8102, "Custo0", LandscapeType::LavaFlats, 0, 1, 3)};
        CHECK(h.playCard(0, 0).ok && !h.pendingChoice());
        // the bot takes the best one
        Game b = mixedGame(kFfLava, kAllCorn);
        ffBuild(b, 0, 0, ffCard(661, "Resonant Spellhold", CardType::Building, LandscapeType::Rainbow, 1));
        b.mutablePlayerForTests(0).discard = {ffCard(8110, "S0", CardType::Spell, LandscapeType::Rainbow, 0), ffCard(8111, "S1", CardType::Spell, LandscapeType::Rainbow, 1)};
        b.mutablePlayerForTests(0).hand = {ffCreature(8101, "Custo2", LandscapeType::LavaFlats, 2, 1, 3)};
        CHECK(b.playCard(0, 0).ok && botResolveChoice(b, 0) && b.player(0).hand.size() == 1 && b.player(0).hand[0].id == 8111);
    }
    // 633 Lifeward Tower: at the start of your turn, heal 1 damage from friendly Creatures in this Lane
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffBuild(g, 0, 0, ffCard(633, "Lifeward Tower", CardType::Building, LandscapeType::NiceLands, 0));
        ffPut(g, 0, 0, ffCreature(8101, "Torre", LandscapeType::NiceLands, 1, 0, 12));
        ffPut(g, 0, 1, ffCreature(8102, "Outra", LandscapeType::NiceLands, 1, 0, 12));
        g.mutablePlayerForTests(0).lanes[0].damage = 3;
        g.mutablePlayerForTests(0).lanes[1].damage = 3;
        CHECK(g.endTurn().ok);                                             // B's turn: not mine
        CHECK(g.player(0).lanes[0].damage == 3);
        ffToTurnOf(g, 0);
        CHECK(g.player(0).lanes[0].damage == 2 && g.player(0).lanes[1].damage == 3);
    }
}

void testFfBuildingsAndAbilities() {
    // 607 Flameingo Burnwarden: remove a burn token from an opposing Creature >>> deal 1 damage to target opponent
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(607, "Burnwarden", LandscapeType::LavaFlats, 1, 2, 9));
        ffPut(g, 0, 1, ffCreature(8101, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        ffSetBurn(g, 0, 1, 3);
        CHECK(!g.canActivate(0, false).ok);                                // only an OPPOSING Creature's token pays the cost
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        CHECK(!g.canActivate(0, false).ok);                                // not burning
        ffSetBurn(g, 1, 0, 2);
        CHECK(g.activateSpecs(0, false).size() == 1 && g.activateSpecs(0, false)[0].kind == TargetKind::OpposingPlayer);
        CHECK(g.canActivate(0, false).ok && g.activate(0, false, ffPlayerTarget(1)).ok);
        CHECK(ffBurn(g, 1, 0) == 1 && g.player(1).hp == 24 && ffBurn(g, 0, 1) == 3);
        CHECK(g.activate(0, false, ffPlayerTarget(1)).ok);                  // no Floop, no limit: as long as there are tokens
        CHECK(ffBurn(g, 1, 0) == 0 && g.player(1).hp == 23 && g.actionsLeft() == 2);
        CHECK(!g.canActivate(0, false).ok);
        // several burning Creatures: the player chooses which token goes
        Game h = ffGameAtTurnThree();
        ffPut(h, 0, 0, ffCreature(607, "Burnwarden", LandscapeType::LavaFlats, 1, 2, 9));
        ffPut(h, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(h, 1, 1, ffCreature(8103, "Inimigo B", LandscapeType::Cornfield, 1, 1, 9));
        ffSetBurn(h, 1, 0, 1);
        ffSetBurn(h, 1, 1, 4);
        CHECK(h.activate(0, false, ffPlayerTarget(1)).ok && h.pendingChoice() && h.pendingChoice()->options.size() == 2 && !h.pendingChoice()->optional);
        CHECK(h.player(1).hp == 25);                                        // the cost is paid first, then the damage
        CHECK(h.pick(1).ok && ffBurn(h, 1, 1) == 3 && ffBurn(h, 1, 0) == 1 && h.player(1).hp == 24);
    }
    // 608 Flameingo Flameweaver: FLOOP >>> burn each Creature in target Lane
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(608, "Flameweaver", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(g, 0, 1, ffCreature(8101, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        ffPut(g, 1, 1, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 0, ffCreature(8103, "Outra faixa", LandscapeType::Cornfield, 1, 1, 9));
        Target lane1;
        lane1.side = 1;
        lane1.lane = 1;
        lane1.isLandscape = true;
        CHECK(g.activateSpecs(0, false).size() == 1 && g.activateSpecs(0, false)[0].kind == TargetKind::OpposingLandscape);
        CHECK(g.activate(0, false, lane1).ok);
        CHECK(ffBurn(g, 0, 1) == 1 && ffBurn(g, 1, 1) == 1 && ffBurn(g, 1, 0) == 0 && ffBurn(g, 0, 0) == 0);   // both Creatures of that Lane, only them
        CHECK(!g.activate(0, false, lane1).ok);                             // Floop: once
    }
    // 786 Scorchstone Gateway: FLOOP and pay 1 action >>> burn target Creature in this Lane
    {
        Game g = ffGameAtTurnThree();
        ffBuild(g, 0, 0, ffCard(786, "Scorchstone Gateway", CardType::Building, LandscapeType::LavaFlats, 0));
        CHECK(!g.canActivate(0, true).ok);                                  // no Creature in this Lane
        ffPut(g, 0, 0, ffCreature(8101, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(g, 1, 1, ffCreature(8103, "Outra", LandscapeType::Cornfield, 1, 1, 9));
        CHECK(g.canActivate(0, true).ok && g.activate(0, true).ok);
        CHECK(g.pendingChoice() && g.pendingChoice()->options.size() == 2 && !g.pendingChoice()->optional);   // the two Creatures of the Lane
        CHECK(g.actionsLeft() == 1 && g.player(0).lanes[0].buildingFlooped);
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && ffBurn(bot, 1, 0) == 1 && ffBurn(bot, 0, 0) == 0);   // the bot burns the opposing one
        CHECK(g.pick(1).ok && ffBurn(g, 1, 0) == 1 && ffBurn(g, 1, 1) == 0 && ffBurn(g, 0, 0) == 0);
        CHECK(!g.canActivate(0, true).ok);
        // a Creature that cannot be targeted (Cave of Solitude) is not offered; a lone Creature is burned without asking
        Game h = ffGameAtTurnThree();
        ffBuild(h, 0, 0, ffCard(786, "Scorchstone Gateway", CardType::Building, LandscapeType::LavaFlats, 0));
        ffPut(h, 1, 0, ffCreature(8102, "Protegido", LandscapeType::Cornfield, 1, 1, 9));
        h.mutablePlayerForTests(1).lanes[0].shielded = true;
        ffPut(h, 0, 0, ffCreature(8101, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        CHECK(h.activate(0, true).ok && !h.pendingChoice() && ffBurn(h, 0, 0) == 1 && ffBurn(h, 1, 0) == 0);
        // it needs the Action
        Game k = ffGameAtTurnThree();
        ffBuild(k, 0, 0, ffCard(786, "Scorchstone Gateway", CardType::Building, LandscapeType::LavaFlats, 0));
        ffPut(k, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        k.mutablePlayerForTests(0).hand = {ffCreature(8103, "Caro", LandscapeType::LavaFlats, 2, 1, 1)};
        CHECK(k.playCard(0, 1).ok && !k.canActivate(0, true).ok);
    }
    // 788 Pyrovent Fortress: FLOOP and remove a burn token from a Creature >>> deal 3 damage to that Creature
    {
        Game g = ffGameAtTurnThree();
        ffBuild(g, 0, 0, ffCard(788, "Pyrovent Fortress", CardType::Building, LandscapeType::LavaFlats, 1));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        CHECK(!g.canActivate(0, true).ok);                                  // no burn token anywhere
        ffSetBurn(g, 1, 0, 2);
        CHECK(g.canActivate(0, true).ok && g.activate(0, true).ok && !g.pendingChoice());
        CHECK(ffBurn(g, 1, 0) == 1 && g.player(1).lanes[0].damage == 3);
        CHECK(!g.activate(0, true).ok);                                     // Floop
        // any Creature with a burn token may pay it, mine included; several: the player chooses
        Game h = ffGameAtTurnThree();
        ffBuild(h, 0, 0, ffCard(788, "Pyrovent Fortress", CardType::Building, LandscapeType::LavaFlats, 1));
        ffPut(h, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        ffPut(h, 0, 1, ffCreature(8101, "Meu", LandscapeType::LavaFlats, 1, 1, 9));
        ffSetBurn(h, 1, 0, 1);
        ffSetBurn(h, 0, 1, 1);
        CHECK(h.activate(0, true).ok && h.pendingChoice() && h.pendingChoice()->options.size() == 2);
        Game bot = h;
        CHECK(botResolveChoice(bot, 0) && bot.player(1).lanes[0].damage == 3 && bot.player(0).lanes[1].damage == 0);
        CHECK(h.pick(0).ok && h.player(0).lanes[1].damage == 3 && ffBurn(h, 0, 1) == 0 && h.player(1).lanes[0].damage == 0);   // "a Creature": mine, if I want
    }
    // 780 Hot Wheel: pay 1 action >>> draw 1 card and reveal it; then burn a Creature in SELF's Lane as many times as the cost of the revealed card
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(780, "Hot Wheel", LandscapeType::LavaFlats, 2, 1, 12));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 30));
        g.mutablePlayerForTests(0).deck.push_back(ffCreature(8103, "Topo", LandscapeType::LavaFlats, 2, 1, 1));
        CHECK(g.canActivate(0, false).ok && g.activate(0, false).ok);
        CHECK(g.actionsLeft() == 1 && g.player(0).hand.size() == 1 && g.player(0).hand[0].id == 8103);
        CHECK(g.pendingChoice() && g.pendingChoice()->options.size() == 2 && !g.pendingChoice()->optional);   // Hot Wheel itself or the opposing Creature
        CHECK(g.pick(1).ok && ffBurn(g, 1, 0) == 2 && ffBurn(g, 0, 0) == 0);
        // a cost 0 card: nothing burns; alone in the Lane it burns itself, as many times as the cost
        Game h = ffGameAtTurnThree();
        ffPut(h, 0, 0, ffCreature(780, "Hot Wheel", LandscapeType::LavaFlats, 2, 1, 12));
        h.mutablePlayerForTests(0).deck.push_back(ffCreature(8103, "Gratis", LandscapeType::LavaFlats, 0, 1, 1));
        h.mutablePlayerForTests(0).deck.push_back(ffCreature(8104, "Caro", LandscapeType::LavaFlats, 3, 1, 1));
        CHECK(h.activate(0, false).ok && !h.pendingChoice() && ffBurn(h, 0, 0) == 3);
        CHECK(h.activate(0, false).ok && ffBurn(h, 0, 0) == 3 && h.actionsLeft() == 0);   // cost 0: no burn; Actions spent
        CHECK(!h.activate(0, false).ok);                                    // no Action left
        // an empty deck: the cost is paid, nothing is drawn, nothing burns
        Game k = ffGameAtTurnThree();
        ffPut(k, 0, 0, ffCreature(780, "Hot Wheel", LandscapeType::LavaFlats, 2, 1, 12));
        k.mutablePlayerForTests(0).deck.clear();
        CHECK(k.activate(0, false).ok && k.actionsLeft() == 1 && ffBurn(k, 0, 0) == 0 && k.player(0).hand.empty());
    }
    // 782 Fire Dog: when SELF enters play, you may deal damage to target Creature equal to the number of burn tokens on all Creatures
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 0, 0, ffCreature(8102, "Meu", LandscapeType::LavaFlats, 1, 1, 20));
        ffSetBurn(g, 1, 0, 2);
        ffSetBurn(g, 0, 0, 1);
        g.mutablePlayerForTests(0).hand = {ffCreature(782, "Fire Dog", LandscapeType::LavaFlats, 0, 1, 6)};
        CHECK(g.playCard(0, 3).ok && g.pendingChoice() && g.pendingChoice()->optional && g.pendingChoice()->options.size() == 3);
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && bot.player(1).lanes[0].damage == 3 && bot.player(0).lanes[0].damage == 0);
        Game dec = g;
        CHECK(dec.declineChoice().ok && dec.player(1).lanes[0].damage == 0);
        CHECK(g.pick(2).ok && g.player(1).lanes[0].damage == 3);            // 3 burn tokens in play
        // no burn tokens: no damage, no question
        Game h = mixedGame(kFfLava, kAllCorn);
        ffPut(h, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 1, 20));
        h.mutablePlayerForTests(0).hand = {ffCreature(782, "Fire Dog", LandscapeType::LavaFlats, 0, 1, 6)};
        CHECK(h.playCard(0, 3).ok && !h.pendingChoice());
    }
    // 801 Mossglen Retreat: at the start of your turn, you may remove 1 non-damage token from a friendly Creature or a Landscape you control
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffBuild(g, 0, 0, ffCard(801, "Mossglen Retreat", CardType::Building, LandscapeType::NiceLands, 1));
        ffPut(g, 0, 0, ffCreature(8101, "Meu", LandscapeType::NiceLands, 1, 0, 20));
        g.mutablePlayerForTests(0).lanes[0].attackTokens = 1;
        ffSetBurn(g, 0, 0, 3);
        g.mutablePlayerForTests(0).lanes[2].frozen = true;
        ffPut(g, 1, 1, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 0, 20));
        g.mutablePlayerForTests(1).lanes[1].attackTokens = 2;                // not a friendly Creature
        CHECK(g.endTurn().ok);
        ffToTurnOf(g, 0);
        CHECK(g.player(0).lanes[0].damage == 3);                             // the burn damage came first
        CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->optional && g.pendingChoice()->options.size() == 3);   // [ATTACK], burn, frozen
        Game bot = g;
        CHECK(botResolveChoice(bot, 0) && ffBurn(bot, 0, 0) == 2 && bot.player(0).lanes[0].attackTokens == 1 && bot.player(0).lanes[2].frozen);
        Game dec = g;
        CHECK(dec.declineChoice().ok && ffBurn(dec, 0, 0) == 3 && dec.player(0).lanes[2].frozen);
        Game ice = g;
        CHECK(ice.pick(2).ok && !ice.player(0).lanes[2].frozen && ffBurn(ice, 0, 0) == 3);
        CHECK(g.pick(0).ok && g.player(0).lanes[0].attackTokens == 0 && ffBurn(g, 0, 0) == 3 && g.player(1).lanes[1].attackTokens == 2);
        // nothing to remove: no question
        Game h = mixedGame(kFfNice, kAllCorn);
        ffBuild(h, 0, 0, ffCard(801, "Mossglen Retreat", CardType::Building, LandscapeType::NiceLands, 1));
        ffPut(h, 0, 0, ffCreature(8101, "Meu", LandscapeType::NiceLands, 1, 0, 20));
        CHECK(h.endTurn().ok);
        ffToTurnOf(h, 0);
        CHECK(!h.pendingChoice());
    }
}

// ------------------------------------------------------------------ Heroes

void testFfHeroes() {
    // 606 Flame Princess: burn all opposing Creatures (once per game)
    {
        Game g = ffGameAtTurnThree(kFfLava, kAllCorn, hero(606, "Flame Princess"));
        CHECK(!g.canUseHero().ok);                                          // nobody to burn
        ffPut(g, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 0, 40));
        ffPut(g, 1, 2, ffCreature(8102, "Y", LandscapeType::Cornfield, 1, 0, 40));
        ffPut(g, 0, 1, ffCreature(8103, "Meu", LandscapeType::LavaFlats, 1, 0, 40));
        CHECK(g.canUseHero().ok && g.heroSpecs().empty());
        CHECK(g.useHero({}).ok);
        CHECK(ffBurn(g, 1, 0) == 1 && ffBurn(g, 1, 2) == 1 && ffBurn(g, 0, 1) == 0);
        CHECK(!g.canUseHero().ok);                                          // already used (and once per turn)
        CHECK(g.endTurn().ok);
        ffToTurnOf(g, 0);
        CHECK(!g.canUseHero().ok);                                          // a new turn: still once per GAME
        // the bot keeps its once-per-game power for a crowd (2 opposing Creatures)
        Game b = ffGameAtTurnThree(kFfLava, kAllCorn, hero(606, "Flame Princess"));
        ffPut(b, 1, 0, ffCreature(8101, "X", LandscapeType::Cornfield, 1, 0, 40));
        CHECK(!botTryPlay(b, 0) && ffBurn(b, 1, 0) == 0);
        ffPut(b, 1, 1, ffCreature(8102, "Y", LandscapeType::Cornfield, 1, 0, 40));
        CHECK(botTryPlay(b, 0) && ffBurn(b, 1, 0) == 1 && ffBurn(b, 1, 1) == 1);
    }
    // 605 Fern: once per turn, when you replace a Creature, the next Creature with cost 1 you play this turn is free
    {
        Game g = mixedGame(kFfLava, kAllCorn, hero(605, "Fern"));
        ffPut(g, 0, 0, ffCreature(8101, "Velho", LandscapeType::Rainbow, 1, 1, 5));
        ffPut(g, 0, 1, ffCreature(8102, "Velho2", LandscapeType::Rainbow, 1, 1, 5));
        g.mutablePlayerForTests(0).hand = {ffCreature(8110, "Um A", LandscapeType::Rainbow, 1, 1, 3), ffCreature(8115, "Zero", LandscapeType::Rainbow, 0, 1, 3),
                                           ffCreature(8111, "Um B", LandscapeType::Rainbow, 1, 1, 3), ffCreature(8112, "Um C", LandscapeType::Rainbow, 1, 1, 3),
                                           ffCreature(8113, "Dois", LandscapeType::Rainbow, 2, 1, 3), ffCard(8114, "Magia", CardType::Spell, LandscapeType::Rainbow, 1)};
        CHECK(!g.canUseHero().ok);                                          // a passive Hero: nothing to press
        CHECK(g.effectiveCost(0, 2) == 1);
        CHECK(g.playCard(0, 0).ok && g.actionsLeft() == 1);                 // Um A replaces Velho: paid 1
        CHECK(g.effectiveCost(0, 1) == 0 && g.effectiveCost(0, 2) == 0);    // Um B and Um C are free now (the replacing Creature did not use it up)
        CHECK(g.effectiveCost(0, 3) == 2 && g.effectiveCost(0, 4) == 1);    // a cost 2 Creature and a Spell are not "a Creature with cost 1"
        CHECK(g.playCard(0, 2).ok && g.effectiveCost(0, 0) == 0);           // Zero (cost 0): it does not use the credit up either
        CHECK(g.playCard(0, 3).ok && g.actionsLeft() == 1);                 // Um B: free
        CHECK(g.effectiveCost(0, 0) == 1);                                  // the credit was used by Um B
        CHECK(g.playCard(0, 1).ok && g.actionsLeft() == 0);                 // Um C replaces Velho2: a second replacement this turn gives nothing
        CHECK(g.effectiveCost(0, 1) == 1);
        // the credit does not last longer than the turn
        Game h = mixedGame(kFfLava, kAllCorn, hero(605, "Fern"));
        ffPut(h, 0, 0, ffCreature(8101, "Velho", LandscapeType::Rainbow, 1, 1, 5));
        h.mutablePlayerForTests(0).hand = {ffCreature(8110, "Um A", LandscapeType::Rainbow, 1, 1, 3)};
        CHECK(h.playCard(0, 0).ok);
        CHECK(h.endTurn().ok);
        ffToTurnOf(h, 0);
        h.mutablePlayerForTests(0).hand = {ffCreature(8111, "Um B", LandscapeType::Rainbow, 1, 1, 3)};
        CHECK(h.effectiveCost(0, 0) == 1);
        // placing a Creature on an empty Lane is not replacing one
        Game k = mixedGame(kFfLava, kAllCorn, hero(605, "Fern"));
        k.mutablePlayerForTests(0).hand = {ffCreature(8110, "Um A", LandscapeType::Rainbow, 1, 1, 3), ffCreature(8111, "Um B", LandscapeType::Rainbow, 1, 1, 3)};
        CHECK(k.playCard(0, 0).ok && k.effectiveCost(0, 0) == 1);
        // the opponent replacing a Creature gives nothing to Fern's player
        Game m = ffGameAtTurnThree(kFfLava, kAllCorn, hero(605, "Fern"));
        ffToTurnOf(m, 1);
        ffPut(m, 1, 0, ffCreature(8102, "Velho B", LandscapeType::Cornfield, 1, 1, 5));
        m.mutablePlayerForTests(1).hand = {ffCreature(8103, "Novo B", LandscapeType::Cornfield, 1, 1, 5)};
        m.mutablePlayerForTests(0).hand = {ffCreature(8111, "Um B", LandscapeType::Rainbow, 1, 1, 3)};
        CHECK(m.playCard(0, 0).ok && m.effectiveCost(0, 0) == 1 && m.activePlayer() == 1);
        // replacing a Gobble Creature is replacing a Creature: the credit works (and the Cobnoblin goes under the new one)
        Game q = mixedGame(kFfLava, kAllCorn, hero(605, "Fern"));
        ffPut(q, 0, 0, ffCreature(675, "Treasured", LandscapeType::Cornfield, 1, 1, 4, "Gobble. FLOOP >>> Draw a card."));
        q.mutablePlayerForTests(0).hand = {ffCreature(8110, "Um A", LandscapeType::Rainbow, 1, 1, 3), ffCreature(8111, "Um B", LandscapeType::Rainbow, 1, 1, 3)};
        CHECK(q.playCard(0, 0).ok && q.player(0).lanes[0].under.size() == 1 && q.effectiveCost(0, 0) == 0);
    }
}

// ------------------------------------------------------------------ engine rules added for this box: burn on players, attacks that wait for decisions

void testFfEngineRules() {
    // a burning player takes 1 damage per token at the start of their turn, and can die of it
    {
        Game g = ffGameAtTurnThree();
        g.mutablePlayerForTests(1).tags["burn"] = 2;
        g.mutablePlayerForTests(1).hp = 2;
        CHECK(g.endTurn().ok);
        CHECK(g.player(1).hp == 0 && g.winner() && *g.winner() == 0);
        Game h = ffGameAtTurnThree();                                           // the tokens stay: the damage comes every turn of that player
        h.mutablePlayerForTests(1).tags["burn"] = 2;
        CHECK(h.endTurn().ok && h.player(1).hp == 23);
        ffToTurnOf(h, 0);
        ffToTurnOf(h, 1);
        CHECK(h.player(1).hp == 21 && h.player(0).hp == 25);
    }
    // an attack waits for the decisions of "when X attacks" effects, which the other player may have to make; the commands resume it
    {
        Game g = ffGameAtTurnThree(kFfNice, kAllCorn);
        ffToTurnOf(g, 1);
        ffPut(g, 0, 1, ffCreature(792, "Gracious", LandscapeType::NiceLands, 4, 4, 16, "Whump. ..."));
        ffPut(g, 1, 0, ffCreature(8101, "Atacante", LandscapeType::Cornfield, 1, 3, 9));
        ffPut(g, 1, 3, ffCreature(8102, "Reserva", LandscapeType::Cornfield, 1, 1, 9));
        CHECK(g.startFight().ok && g.fightWith(0).ok);
        CHECK(commandActor(g, Command::pick(0)) == 0 && g.pendingChoice() && g.pendingChoice()->player == 0);   // A decides while it is B's turn
        CHECK(!g.fightWith(3).ok && !g.endTurn().ok);                           // nothing else can happen meanwhile
        Game copy = g;                                                           // the UI previews on a copy
        CHECK(applyCommand(copy, Command::pick(0)).ok && copy.player(0).hp == 25 && copy.player(0).lanes[1].damage == 3);
        CHECK(g.pendingChoice() != nullptr && g.player(0).hp == 25 && g.player(0).lanes[1].damage == 0);        // the original is untouched
        CHECK(applyCommand(g, Command::decline()).ok && g.player(0).hp == 22);
        CHECK(g.fightWith(3).ok);                                                // and the fight goes on afterwards
    }
    // the attacker may leave play while the decision is pending: nothing is dealt
    {
        Game g = ffGameAtTurnThree();
        ffPut(g, 0, 0, ffCreature(609, "Hotshot", LandscapeType::LavaFlats, 1, 2, 8));
        ffPut(g, 1, 0, ffCreature(8101, "Queimando", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 1, 1, ffCreature(8102, "Fraco", LandscapeType::Cornfield, 1, 1, 2));
        ffSetBurn(g, 1, 0, 1);
        ffKeepTurnOpen(g);
        CHECK(g.startFight().ok && g.fightWith(0).ok && g.pendingChoice());
        ScriptAccess access(g);
        access.destroyCreature(0, 0);
        CHECK(g.pick(2).ok);                                                     // the 2 damage still goes to the other Creature
        CHECK(!g.player(1).lanes[1].creature && g.player(1).lanes[0].damage == 0);
    }
    // Gobble does not need a script on the replacing Creature, and nothing is lost when the Creature goes back to the hand
    {
        Game g = mixedGame(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(794, "Darling", LandscapeType::Cornfield, 1, 2, 3, "Gobble. FLOOP >>> Place an [ATTACK] on target friendly Creature."));
        g.mutablePlayerForTests(0).hand = {creature(8101, "Sem script", LandscapeType::Cornfield, 1, 1, 3)};
        CHECK(g.playCard(0, 0).ok);
        CHECK(g.player(0).lanes[0].under.size() == 1 && g.effectiveAttack(0, 0) == 1 + 2 && g.effectiveDefense(0, 0) == 3 + 3);
        ScriptAccess access(g);
        access.returnToHand(0, 0);                                               // returned to the hand: the Cobnoblin under it goes to the discard pile
        CHECK(g.player(0).lanes[0].under.empty() && g.player(0).hand.size() == 1);
        bool inDiscard = false;
        for (const Card& c : g.player(0).discard) inDiscard = inDiscard || c.id == 794;
        CHECK(inDiscard);
    }
}

// ------------------------------------------------------------------ the bot casts these Spells with sense

void testFfBotPlans() {
    // Hot Shot: burns the strongest opposing Creature
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Fraco", LandscapeType::Cornfield, 1, 1, 20));
        ffPut(g, 1, 1, ffCreature(8102, "Forte", LandscapeType::Cornfield, 1, 5, 20));
        g.mutablePlayerForTests(0).hand = {ffCard(621, "Hot Shot", CardType::Spell, LandscapeType::LavaFlats, 0)};
        CHECK(botTryPlay(g, 0) && ffBurn(g, 1, 1) == 1 && ffBurn(g, 1, 0) == 0 && g.player(0).hand.empty());
    }
    // Broils Coils: only when it destroys something (that pays back the Action)
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Duro", LandscapeType::Cornfield, 1, 1, 9));
        g.mutablePlayerForTests(0).hand = {ffCard(592, "Broils Coils", CardType::Spell, LandscapeType::LavaFlats, 1)};
        CHECK(!botTryPlay(g, 0) && g.player(0).hand.size() == 1);
        ffPut(g, 1, 1, ffCreature(8102, "Fragil", LandscapeType::Cornfield, 1, 1, 3));
        CHECK(botTryPlay(g, 0) && !g.player(1).lanes[1].creature && g.player(1).lanes[0].creature && g.actionsLeft() == 2);
    }
    // Titanbane Amulet: not when the HP it costs is too much
    {
        Game g = mixedGame(kFfLava, kAllCorn);
        ffPut(g, 1, 0, ffCreature(8101, "Forte", LandscapeType::Cornfield, 1, 5, 9));
        g.mutablePlayerForTests(0).hand = {ffCard(674, "Titanbane Amulet", CardType::Spell, LandscapeType::Rainbow, 2)};
        g.mutablePlayerForTests(0).hp = 11;
        CHECK(!botTryPlay(g, 0) && g.player(1).lanes[0].creature);
        g.mutablePlayerForTests(0).hp = 25;
        CHECK(botTryPlay(g, 0) && !g.player(1).lanes[0].creature && g.player(0).hp == 20);
    }
    // Champion's Emblem: a badly hurt friendly Creature
    {
        Game g = mixedGame(kFfNice, kAllCorn);
        ffPut(g, 0, 0, ffCreature(8101, "Leve", LandscapeType::NiceLands, 1, 1, 12));
        ffPut(g, 0, 1, ffCreature(8102, "Ferido", LandscapeType::NiceLands, 1, 1, 12));
        g.mutablePlayerForTests(0).lanes[0].damage = 1;
        g.mutablePlayerForTests(0).hand = {ffCard(797, "Champion's Emblem", CardType::Spell, LandscapeType::NiceLands, 1)};
        CHECK(!botTryPlay(g, 0));
        g.mutablePlayerForTests(0).lanes[1].damage = 6;
        CHECK(botTryPlay(g, 0) && g.player(0).lanes[1].damage == 3 && g.player(0).lanes[0].damage == 1);
    }
    // an ability that helps a friendly Creature is aimed at a friendly Creature (Darling Cobnoblin)
    {
        Game g = ffGameAtTurnThree(kAllCorn, kAllCorn);
        ffPut(g, 0, 0, ffCreature(794, "Darling", LandscapeType::Cornfield, 1, 2, 3));
        ffPut(g, 0, 1, ffCreature(8101, "Amigo", LandscapeType::Cornfield, 1, 4, 9));
        ffPut(g, 1, 0, ffCreature(8102, "Inimigo", LandscapeType::Cornfield, 1, 1, 9));
        CHECK(botTryPlay(g, 0) && g.player(0).lanes[0].attackTokens + g.player(0).lanes[1].attackTokens == 1 && g.player(1).lanes[0].attackTokens == 0);
    }
}

void testScriptsFlameFern() {
    testFfBurnSpells();
    testFfCombatBurners();
    testFfAttackEffects();
    testFfArmourdillos();
    testFfGobbleRule();
    testFfCobnoblins();
    testFfLeavingPlay();
    testFfBuildingsAndAbilities();
    testFfHeroes();
    testFfEngineRules();
    testFfBotPlans();
}
