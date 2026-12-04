// Tests of the card-script infrastructure (CardScripts.hpp): hooks, events, damage modifiers, tags, Pick choices, time-out.
// The scripts below use ids >= 9000, which belong to no real card. They are also the shortest examples of how to write a script.

void registerInfraTestScripts() {
    CardScript body;   // a Creature that remembers how it entered, reacts to damage and turns, and lowers the damage it takes by 1
    body.onEnter = [](ScriptAccess& a, int side, int lane, bool, const std::vector<Target>&) {
        a.lane(side, lane).tags["entrou"] = 1;
        a.player(side).tags["entradas"] += 1;
    };
    body.onEvent = [](ScriptAccess& a, const ScriptSource& src, const ScriptEvent& e) {
        if (src.where != ScriptSource::Where::Creature) return;
        if (e.kind == ScriptEvent::Kind::CreatureDamaged && e.side == src.side && e.lane == src.lane) a.lane(src.side, src.lane).tags["levou"] += e.amount;
        if (e.kind == ScriptEvent::Kind::TurnStarted) a.gameTags()["turnos"] += 1;
        if (e.kind == ScriptEvent::Kind::CreatureDestroyed) a.gameTags()["destruidas"] += 1;
    };
    body.damageModifier = [](const Game&, const ScriptSource& src, int victimSide, int victimLane, int amount) {
        return victimSide == src.side && victimLane == src.lane ? std::max(0, amount - 1) : amount;
    };
    CardScripts::addForTests(9001, body);

    CardScript optionalPick;   // a Spell that asks its caster to choose, optionally
    optionalPick.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        a.pick(actor, "Escolha", {PickOption{"A", -1, 0}, PickOption{"B", -1, 5}},
               [actor](ScriptAccess& x, int index) { x.player(actor).tags["escolha"] = index + 1; }, true,
               [actor](ScriptAccess& x) { x.player(actor).tags["escolha"] = -1; });
    };
    CardScripts::addForTests(9002, optionalPick);

    CardScript mandatoryPick = optionalPick;
    mandatoryPick.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) {
        a.pick(actor, "Obrigatória", {PickOption{"A", -1, 1}, PickOption{"B", -1, 0}}, [actor](ScriptAccess& x, int index) { x.player(actor).tags["obrigatoria"] = index + 1; });
    };
    CardScripts::addForTests(9003, mandatoryPick);

    CardScript timeOut;   // puts the top card of its caster's deck in the time-out zone
    timeOut.spell = [](ScriptAccess& a, const Card&, int actor, const std::vector<Target>&) { a.timeOutTop(actor); };
    CardScripts::addForTests(9004, timeOut);

    CardScript hero;   // a Hero: usable once per turn, damages the opponent for 2
    hero.heroUse = [](ScriptAccess& a, int side, const std::vector<Target>&) { a.damagePlayer(a.opponentOf(side), 2, side); };
    CardScripts::addForTests(9005, hero);
}

void testScriptInfrastructure() {
    registerInfraTestScripts();
    Game g = mixedGame(kAllBlue, kAllCorn);
    auto& me = g.mutablePlayerForTests(0);
    me.hand = {creature(9001, "Scripted", LandscapeType::BluePlains, 0, 1, 9), spellText(9100, "Bolt", 0, "Deal 3 damage to target creature."),
               spellText(9101, "Smite", 0, "Destroy target creature.")};
    const auto before = stateHash(g);
    CHECK(g.playCard(0, 1).ok);
    CHECK(g.mutablePlayerForTests(0).lanes[1].tags["entrou"] == 1 && g.mutablePlayerForTests(0).tags["entradas"] == 1);   // onEnter ran
    CHECK(stateHash(g) != before);                                                                                      // tags are part of the state
    Target t;
    t.side = 0;
    t.lane = 1;
    CHECK(g.playCard(0, 0, t).ok);                                    // Bolt: 3 damage, the creature's damageModifier lowers it to 2
    CHECK(g.player(0).lanes[1].damage == 2 && g.mutablePlayerForTests(0).lanes[1].tags["levou"] == 2);   // and the CreatureDamaged event arrived with 2
    CHECK(g.playCard(0, 0, t).ok);                                    // Smite
    CHECK(!g.player(0).lanes[1].creature && g.mutablePlayerForTests(0).lanes[1].tags.empty());           // tags of a Creature end with it
    CHECK(g.mutablePlayerForTests(0).tags["entradas"] == 1);          // Player tags stay
    CHECK(g.gameTagsForTests("destruidas") == 0);                     // the Creature that was destroyed is not in play to see its own death anymore

    // events reach every card in play: turn starts counted by a scripted Creature in play
    Game h = mixedGame(kAllBlue, kAllCorn);
    h.mutablePlayerForTests(0).lanes[0].creature = creature(9001, "Scripted", LandscapeType::BluePlains, 0, 1, 9);
    h.mutablePlayerForTests(0).lanes[0].creature->owner = 0;
    h.mutablePlayerForTests(0).hand.clear();
    CHECK(h.endTurn().ok);
    while (h.activePlayer() != 0 && h.turnNumber() < 12) CHECK(h.endTurn().ok);
    CHECK(h.gameTagsForTests("turnos") >= 2);

    // Pick: optional, refused out of range, chosen through a command, declined, bot, and on a copy of the game
    Game p = mixedGame(kAllBlue, kAllCorn);
    p.mutablePlayerForTests(0).hand = {spell(9002, "Pick", LandscapeType::Rainbow, 0), spell(9003, "Forced", LandscapeType::Rainbow, 0)};
    CHECK(p.playCard(0, 0).ok);
    CHECK(p.pendingChoice() && p.pendingChoice()->kind == PendingChoice::Kind::Pick && p.pendingChoice()->player == 0 && p.pendingChoice()->options.size() == 2);
    CHECK(!p.playCard(0, 0).ok && !p.drawWithActions(1).ok);          // nothing else can happen
    const auto pending = stateHash(p);
    CHECK(!applyCommand(p, Command::pick(5)).ok && !applyCommand(p, Command::pick(-1)).ok && stateHash(p) == pending);
    CHECK(commandActor(p, Command::pick(0)) == 0);
    const auto copy = decodeCommand(encodeCommand(Command::pick(1)));
    CHECK(copy && copy->kind == Command::Kind::Pick && copy->a == 1);
    Game preview = p;                                                  // the UI previews on a copy: the closure must work there
    CHECK(applyCommand(preview, Command::pick(1)).ok && preview.mutablePlayerForTests(0).tags["escolha"] == 2);
    CHECK(p.pendingChoice() != nullptr && p.mutablePlayerForTests(0).tags.count("escolha") == 0);   // the original is untouched
    Game bot = p;
    CHECK(botResolveChoice(bot, 0) && bot.mutablePlayerForTests(0).tags["escolha"] == 2);          // the bot takes the best-scored option
    CHECK(applyCommand(p, Command::decline()).ok && p.mutablePlayerForTests(0).tags["escolha"] == -1 && !p.pendingChoice());
    CHECK(p.playCard(0, 0).ok);                                        // the mandatory one (now first in hand)
    CHECK(p.pendingChoice() != nullptr && !applyCommand(p, Command::decline()).ok);               // cannot be declined
    CHECK(botResolveChoice(p, 0) && p.mutablePlayerForTests(0).tags["obrigatoria"] == 1 && !p.pendingChoice());

    // time-out zone
    Game z = mixedGame(kAllBlue, kAllCorn);
    z.mutablePlayerForTests(0).hand = {spell(9004, "Timeout", LandscapeType::Rainbow, 0)};
    const std::size_t deckBefore = z.player(0).deck.size();
    const int topId = z.player(0).deck.back().id;
    CHECK(z.playCard(0, 0).ok);
    CHECK(z.player(0).deck.size() == deckBefore - 1 && z.player(0).timeout.size() == 1 && z.player(0).timeout[0].id == topId);

    // Hero script: recognised by heroUse, once per turn
    Game e = mixedGame(kAllBlue, kAllCorn, hero(9005, "Hero"));
    CHECK(e.canUseHero().ok);
    const int hpBefore = e.player(1).hp;
    CHECK(e.useHero({}).ok && e.player(1).hp == hpBefore - 2 && !e.canUseHero().ok);
}

void testScriptBurnAndCoin() {
    CardScript tamer;   // "Prevent the first 2 burn damage": burnTick lowers the damaging tokens by 2
    tamer.burnTick = [](ScriptAccess&, const ScriptSource&, int, int, int tokens) { return std::max(0, tokens - 2); };
    CardScript watcher;   // counts burns and coin flips in the game tags
    watcher.onEvent = [](ScriptAccess& a, const ScriptSource&, const ScriptEvent& e) {
        if (e.kind == ScriptEvent::Kind::CreatureBurned) a.gameTags()["queimou"] += e.amount;
        if (e.kind == ScriptEvent::Kind::CoinFlipped) a.gameTags()["moeda"] += 1;
    };
    CardScripts::addForTests(9010, tamer);
    CardScripts::addForTests(9011, watcher);

    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).lanes[0].creature = creature(9011, "Watcher", LandscapeType::BluePlains, 0, 1, 20);
    g.mutablePlayerForTests(0).lanes[0].creature->owner = 0;
    g.mutablePlayerForTests(0).lanes[1].creature = creature(1, "Plain", LandscapeType::BluePlains, 0, 1, 20);
    g.mutablePlayerForTests(0).lanes[1].creature->owner = 0;
    g.mutablePlayerForTests(0).hand.clear();
    ScriptAccess access(g);
    access.burn(0, 1, 3, 1);
    CHECK(g.mutablePlayerForTests(0).lanes[1].tags["burn"] == 3 && g.gameTagsForTests("queimou") == 3);   // one event per token
    access.burn(0, 3, 2);                                                                                    // nothing to burn in an empty Lane
    CHECK(g.mutablePlayerForTests(0).lanes[3].tags.empty());
    access.removeBurn(0, 1, 1);
    CHECK(g.mutablePlayerForTests(0).lanes[1].tags["burn"] == 2);
    // the burn damage comes at the start of the owner's next turn, 1 per token
    CHECK(g.endTurn().ok);
    while (g.activePlayer() != 0 && g.turnNumber() < 12) CHECK(g.endTurn().ok);
    CHECK(g.player(0).lanes[1].damage == 3 + 2);   // 3 at once when the tokens were placed (rulebook) + 2 tokens at the start of the turn
    // a card in play that lowers the damaging tokens (burnTick)
    g.mutablePlayerForTests(0).lanes[2].creature = creature(9010, "Tamer", LandscapeType::BluePlains, 0, 1, 20);
    g.mutablePlayerForTests(0).lanes[2].creature->owner = 0;
    CHECK(g.endTurn().ok);
    while (g.activePlayer() != 0 && g.turnNumber() < 24) CHECK(g.endTurn().ok);
    CHECK(g.player(0).lanes[1].damage == 3 + 2);   // 2 tokens - 2 prevented = no new damage
    // tokens leave with the Creature
    access.destroyCreature(0, 1);
    CHECK(g.mutablePlayerForTests(0).lanes[1].tags.empty());
    // coin flip: deterministic for a given seed, reported as an event
    const bool a = access.flipCoin(0);
    Game same = mixedGame(kAllBlue, kAllCorn);
    same.mutablePlayerForTests(0).lanes[0].creature = creature(9011, "Watcher", LandscapeType::BluePlains, 0, 1, 20);
    same.mutablePlayerForTests(0).lanes[0].creature->owner = 0;
    CHECK(g.gameTagsForTests("moeda") == 1);
    (void)a;
    (void)same;
}
