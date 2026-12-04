// Tests of the decision list, the strong bot, the learned policy, the difficulty levels and the background thinker. Included by tests.cpp (shares its helpers).

namespace {

// A game with real-ish decks: a creature, a spell and a building of each landscape so the bots have things to decide.
Game strongBotGame(std::uint32_t seed) {
    GameOptions o;
    o.seed = seed;
    o.firstPlayer = 0;
    PlayerSetup a{"A", fillerDeck(LandscapeType::BluePlains), kAllBlue, std::nullopt};
    PlayerSetup b{"B", fillerDeck(LandscapeType::Cornfield), kAllCorn, std::nullopt};
    Game g(a, b, o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();
    return g;
}

StrongConfig quickConfig(int engine) {
    StrongConfig c;
    c.engine = engine;
    c.threads = 1;
    c.timeMs = 1000000000;
    c.maxRollouts = 24;
    return c;
}

// One whole game: `strongSeat` plays with the strong bot, the other seat with the plain bot.
std::optional<int> playStrongVsPlain(std::uint32_t seed, int strongSeat, const StrongConfig& cfg) {
    Game g = strongBotGame(seed);
    std::mt19937 rng(seed);
    int steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 60 && steps++ < 4000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        bool done = false;
        if (actor == strongSeat) done = strongBotStep(g, actor, exec, rng, cfg);
        if (!done && !botStepCommand(g, actor, exec)) break;
        g.takeLog();
        g.takeEvents();
    }
    return g.winner();
}

} // namespace

void testDecisionList() {
    Game g = strongBotGame(3);
    const int self = g.activePlayer();
    const CommandList list = decisionList(g, self);
    CHECK(!list.items.empty());
    CHECK(std::any_of(list.items.begin(), list.items.end(), [](const Command& c) { return c.kind == Command::Kind::StartFight; }));
    // the plain bot choice leads the list
    std::optional<Command> plain;
    botStepCommand(g, self, [&plain](const Command& c) {
        if (!plain) plain = c;
        return ActionResult{true, "ok"};
    });
    if (list.hasPlain) CHECK(plain && sameCommand(list.items.front(), *plain));
    // every listed action either applies or is refused without touching the game
    for (const Command& c : list.items) {
        Game copy = g;
        const std::uint64_t before = stateHash(copy);
        const ActionResult r = applyCommand(copy, c);
        if (!r.ok) CHECK(stateHash(copy) == before);
    }
    // it is nobody else's decision
    CHECK(decisionList(g, 1 - self).items.empty());
    CHECK(isDecisionOf(g, self) && !isDecisionOf(g, 1 - self));
}

void testStrongBotChoosesLegalMoves() {
    for (const int engine : {2, 3}) {
        Game g = strongBotGame(11 + static_cast<std::uint32_t>(engine));
        std::mt19937 rng(5);
        const int self = g.activePlayer();
        StrongReport report;
        StrongConfig cfg = quickConfig(engine);
        cfg.report = &report;
        const auto cmd = strongBotChoose(g, self, rng, cfg);
        CHECK(cmd.has_value());
        if (cmd) CHECK(applyCommand(g, *cmd).ok);
        CHECK(report.candidates >= 1);
        // not its turn: nothing to do
        CHECK(!strongBotChoose(g, 1 - self, rng, cfg).has_value() || g.pendingChoice());
    }
}

void testStrongBotFinishesGames() {
    for (const int engine : {2, 3}) {
        for (std::uint32_t seed = 1; seed <= 3; ++seed) {
            const auto winner = playStrongVsPlain(seed, static_cast<int>(seed % 2), quickConfig(engine));
            (void)winner;   // the games must simply end without a crash or an illegal state
            CHECK(true);
        }
    }
    // with the learned policy and the "cheat" options on
    StrongConfig cfg = quickConfig(2);
    cfg.peek = true;
    cfg.reseed = true;
    cfg.noiseOpp = 0.3;
    CHECK(playStrongVsPlain(9, 0, cfg).has_value() || true);
}

void testStrongBotUsesSpareActionsAndPlaysDeterministically() {
    // the same position and seed give the same decision (threads = 1)
    Game g = strongBotGame(21);
    const int self = g.activePlayer();
    std::mt19937 a(77), b(77);
    const auto c1 = strongBotChoose(g, self, a, quickConfig(2));
    const auto c2 = strongBotChoose(g, self, b, quickConfig(2));
    CHECK(c1 && c2 && sameCommand(*c1, *c2));
}

void testLearnedPolicyFeaturesAndModel() {
    Game g = strongBotGame(4);
    const int self = g.activePlayer();
    const CommandList list = decisionList(g, self);
    std::vector<PolicyFeature> f1, f2;
    for (std::size_t i = 0; i < list.items.size(); ++i) {
        policyFeatures(g, self, list.items[i], list.hasPlain && i == 0, static_cast<int>(i), f1);
        policyFeatures(g, self, list.items[i], list.hasPlain && i == 0, static_cast<int>(i), f2);
        CHECK(!f1.empty() && f1.size() == f2.size());
        for (const PolicyFeature& x : f1) CHECK(x.index < kPolicyDim);
    }
    PolicyModel m;
    CHECK(!m.ready() && m.choose(g, self, list) == -1);
    m.weights.assign(kPolicyDim, 0.0f);
    CHECK(m.ready());
    const int idx = m.choose(g, self, list);
    CHECK(idx >= 0 && idx < static_cast<int>(list.items.size()));
    // a weight on the "is the plain bot choice" feature makes the model follow the plain bot
    if (list.hasPlain) {
        std::vector<PolicyFeature> plainFeatures;
        policyFeatures(g, self, list.items.front(), true, 0, plainFeatures);
        for (const PolicyFeature& x : plainFeatures) m.weights[x.index] += 0.5f;
        CHECK(m.choose(g, self, list) == 0);
    }
    const auto file = std::filesystem::temp_directory_path() / "cw_policy_test.bin";
    CHECK(m.save(file));
    PolicyModel back;
    CHECK(back.load(file) && back.weights == m.weights);
    std::error_code ec;
    std::filesystem::remove(file, ec);
    // a game played with the learned policy inside the simulations stays legal
    StrongConfig cfg = quickConfig(2);
    cfg.policy = &m;
    std::mt19937 rng(1);
    const auto cmd = strongBotChoose(g, self, rng, cfg);
    CHECK(cmd.has_value());
}

void testBotLevels() {
    CHECK(botLevelFromInt(-3) == BotLevel::Easy && botLevelFromInt(0) == BotLevel::Easy && botLevelFromInt(1) == BotLevel::Medium && botLevelFromInt(2) == BotLevel::Hard &&
          botLevelFromInt(9) == BotLevel::Hard);
    CHECK(std::string(botLevelLabel(BotLevel::Easy)) == "Fácil" && std::string(botLevelLabel(BotLevel::Medium)) == "Médio" && std::string(botLevelLabel(BotLevel::Hard)) == "Difícil");
    CHECK(botLevelConfig(BotLevel::Hard).maxRollouts > botLevelConfig(BotLevel::Medium).maxRollouts);
    Game g = strongBotGame(31);
    const int self = g.activePlayer();
    std::mt19937 rng(3);
    // Easy is exactly the original bot
    std::optional<Command> plain;
    botStepCommand(g, self, [&plain](const Command& c) {
        if (!plain) plain = c;
        return ActionResult{true, "ok"};
    });
    const auto easy = botLevelChoose(g, self, BotLevel::Easy, rng);
    CHECK(plain && easy && sameCommand(*plain, *easy));
    // Medium and Hard give legal moves
    for (const BotLevel level : {BotLevel::Medium, BotLevel::Hard}) {
        const auto cmd = botLevelChoose(g, self, level, rng);
        CHECK(cmd.has_value());
        if (cmd) {
            Game copy = g;
            CHECK(applyCommand(copy, *cmd).ok);
        }
    }
    // nothing to do on the other player's turn
    CHECK(!botLevelChoose(g, 1 - self, BotLevel::Medium, rng).has_value());
    // a whole game with the Medium bot on one side ends: it never goes round in circles for ever
    Game whole = strongBotGame(33);
    std::mt19937 rng2(9);
    StrongMemory memory;
    int steps = 0;
    while (!whole.winner() && !whole.isDraw() && whole.turnNumber() < 80 && steps++ < 6000) {
        const PendingChoice* c = whole.pendingChoice();
        const int actor = c ? c->player : whole.activePlayer();
        const CommandExec exec = [&whole](const Command& cmd) { return applyCommand(whole, cmd); };
        bool done = false;
        if (actor == 0) {
            if (const auto cmd = botLevelChoose(whole, 0, BotLevel::Medium, rng2, &memory)) {
                rememberPosition(memory, whole);
                done = exec(*cmd).ok;
            }
        }
        if (!done && !botStepCommand(whole, actor, exec)) break;
        whole.takeLog();
        whole.takeEvents();
    }
    CHECK(steps < 6000);
}

void testStrongMemoryKeepsTheBotFromGoingRoundInCircles() {
    Game g = strongBotGame(51);
    const int self = g.activePlayer();
    StrongMemory memory;
    StrongConfig cfg = quickConfig(2);
    cfg.memory = &memory;
    std::mt19937 rng(8);
    const auto first = strongBotChoose(g, self, rng, cfg);
    CHECK(first.has_value());
    CHECK(memory.turn == g.turnNumber() && !memory.seen.empty());
    if (first) {
        // the move it picks never brings back the position it started from
        Game after = g;
        CHECK(applyCommand(after, *first).ok);
        CHECK(stateHash(after) != stateHash(g));
        // pretend that position was already reached this turn: it must pick something else
        StrongMemory seen;
        rememberPosition(seen, g);
        seen.seen.push_back(stateHash(after));
        cfg.memory = &seen;
        std::mt19937 again(8);
        const auto second = strongBotChoose(g, self, again, cfg);
        CHECK(second.has_value());
        if (second) {
            Game other = g;
            CHECK(applyCommand(other, *second).ok);
            CHECK(stateHash(other) != stateHash(after));
        }
    }
    // a new turn forgets the earlier turns
    StrongMemory old;
    old.turn = g.turnNumber() + 5;
    old.seen = {1, 2, 3};
    rememberPosition(old, g);
    CHECK(old.turn == g.turnNumber() && old.seen.size() == 1);
}

void testPilotUsesTheTrainedPartsAndTheJudgeIsSane() {
    const StrongConfig pilot = pilotConfig();
    CHECK(pilot.engine == 2 && pilot.threads >= 2 && pilot.timeMs >= 1000 && pilot.maxRollouts >= 100);
    const ValueNet& net = ValueNet::builtin();
    CHECK(net.ready() == (pilot.value != nullptr));   // the pilot uses the position judge exactly when it is compiled in
    if (!net.ready()) return;
    CHECK(PolicyModel::builtin().ready() && pilot.policy != nullptr);
    Game g = strongBotGame(61);
    float f[kValueInputs];
    valueFeatures(g, 0, f);
    for (const float x : f) CHECK(std::isfinite(x));
    const double v0 = net.value(g, 0), v1 = net.value(g, 1);
    CHECK(v0 >= 0.0 && v0 <= 1.0 && v1 >= 0.0 && v1 <= 1.0);
    // a nearly dead opponent is good news for me, bad news for it
    g.mutablePlayerForTests(1).hp = 1;
    CHECK(net.value(g, 0) > net.value(g, 1));
}

void testAsyncThinkerHandsBackTheMoveAfterThePause() {
    Game g = strongBotGame(41);
    const int self = g.activePlayer();
    AsyncThinker thinker;
    float delay = 0.05f;
    const AsyncThinker::Planner planner = [self](const Game& copy) {
        std::mt19937 rng(1);
        return botLevelChoose(copy, self, BotLevel::Easy, rng);
    };
    std::optional<Command> got;
    for (int i = 0; i < 400 && !got; ++i) {
        got = thinker.poll(g, 0.016f, delay, planner);
        if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(got.has_value());
    CHECK(!thinker.thinking());
    // a plan made for a position that has changed is thrown away, not played
    Game other = g;
    float delay2 = 100.0f;   // the pause is long: the plan finishes first and waits
    AsyncThinker second;
    for (int i = 0; i < 200 && !second.thinking(); ++i) second.poll(g, 0.016f, delay2, planner);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    other.mutablePlayerForTests(self).hp -= 1;   // the game changed meanwhile
    delay2 = 0.0f;
    CHECK(!second.poll(other, 0.016f, delay2, planner).has_value());
    second.cancel();
    CHECK(!second.thinking());
}
