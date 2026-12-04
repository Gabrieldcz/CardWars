// Table geometry and deck/reveal presentation regressions. Included from tests.cpp (same namespace, same CHECK).

layout::Point projectedCenter(const layout::TableArea& tile) {
    return tile.point(tile.world.x + tile.world.w / 2, tile.world.y + tile.world.h / 2);
}

float lowestEdge(const layout::TableArea& tile) {
    float y = -1e9f;
    for (const auto p : tile.corners()) y = std::max(y, p.y);
    return y;
}

float highestEdge(const layout::TableArea& tile) {
    float y = 1e9f;
    for (const auto p : tile.corners()) y = std::min(y, p.y);
    return y;
}

void testDuelFourColumns() {
    for (const bool aFirst : {true, false}) {
        Game game = newGame(aFirst);
        game.start();
        for (int viewer = 0; viewer < 2; ++viewer) {
            float previousX = -1e9f;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const auto mine = layout::matchLane(game, viewer, viewer, lane);
                const auto foe = layout::matchLane(game, viewer, 1 - viewer, lane);
                CHECK(game.opposingLane(viewer, lane) == (LanePosition{1 - viewer, lane}));
                const auto a = projectedCenter(mine), b = projectedCenter(foe);
                // One column: both tiles share the same world X column, one directly above the other, meeting flush along the seam.
                CHECK(std::fabs(mine.world.x - foe.world.x) < 0.01f);
                CHECK(b.y < a.y);
                CHECK(std::fabs(a.x - b.x) < 6.0f);
                CHECK(a.x > previousX + layout::kDuelTileW * 0.9f);
                previousX = a.x;
                // The leading edges face the seam and touch closely without overlapping.
                CHECK(mine.frontAtTop && !foe.frontAtTop);
                const float seam = highestEdge(mine) - lowestEdge(foe);
                CHECK(seam >= 1.0f && seam <= 4.0f);
                // Hit regions come from the same geometry: each center belongs to its own tile only.
                CHECK(mine.contains(a.x, a.y) && !foe.contains(a.x, a.y));
                CHECK(foe.contains(b.x, b.y) && !mine.contains(b.x, b.y));
                // The leading edges meet along the same perspective line across the seam.
                CHECK(std::fabs(mine.front().x - foe.front().x) < 0.5f);
                // Neighbours sit side by side closely without overlapping.
                if (lane > 0) {
                    const auto left = layout::matchLane(game, viewer, viewer, lane - 1).corners();
                    const auto self = mine.corners();
                    const float sideGap = self[0].x - left[3].x;
                    CHECK(sideGap >= 1.0f && sideGap <= 4.0f);
                }
            }
        }
    }
    // Both ends keep room for a deck and a discard pile inside the felt (the last lane ends with its Building card).
    const auto first = layout::duelLane(true, 0).midline();
    const auto last = layout::duelBuilding(true, config::kLaneCount - 1).midline();
    const auto mat = layout::tableMat(false);
    CHECK(first.x - mat.x >= 100.0f);
    CHECK(mat.x + mat.w - (last.x + last.w) >= 100.0f);
}

bool rectsOverlap(const layout::Rect& a, const layout::Rect& b, float gap = 0.0f) {
    return a.x < b.x + b.w + gap && b.x < a.x + a.w + gap && a.y < b.y + b.h + gap && b.y < a.y + a.h + gap;
}

// 1x1: every lane has a Building CARD beside its tile. It is card-shaped, stays on the felt, never covers a tile, a creature, another lane's
// Building or a pile, and sits against the owner's edge of the tile (the same side as the player's own bar).
void testDuelBuildingCards() {
    Game game = newGame();
    game.start();
    const auto mat = layout::tableMat(false);
    for (int viewer = 0; viewer < 2; ++viewer) {
        std::vector<layout::Rect> others;   // everything a Building card must not touch
        for (int side = 0; side < 2; ++side) {
            const auto piles = layout::pilesFor(game, viewer, side);
            others.push_back(piles.deck);
            others.push_back(piles.discard);
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const auto tile = layout::matchLane(game, viewer, side, lane);
                others.push_back(tile.midline());
                others.push_back(tile.sub(layout::tableCreatureSlot(tile.world, false, true)).midline());
            }
        }
        for (int side = 0; side < 2; ++side) {
            std::vector<layout::Rect> buildings;
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const auto slot = layout::matchBuilding(game, viewer, side, lane);
                const auto box = slot.midline();
                const auto tile = layout::matchLane(game, viewer, side, lane).midline();
                CHECK(box.h > box.w && box.h / box.w < 1.7f && box.w >= 55.0f);                       // card-shaped and big enough to recognise
                CHECK(box.x >= mat.x && box.x + box.w <= mat.x + mat.w && box.y >= mat.y && box.y + box.h <= mat.y + mat.h);
                const auto ownTileArea = layout::matchLane(game, viewer, side, lane);
                for (const auto corner : slot.corners()) CHECK(!ownTileArea.contains(corner.x, corner.y));   // no corner of the card is on its tile ...
                for (const auto corner : ownTileArea.corners()) CHECK(!slot.contains(corner.x, corner.y));   // ... and no corner of the tile is on the card
                CHECK(std::fabs((slot.world.x + slot.world.w * 0.5f) - (ownTileArea.world.x + ownTileArea.world.w * 0.5f)) < 0.01f);
                if (slot.frontAtTop) CHECK(projectedCenter(slot).y > projectedCenter(ownTileArea).y);   // behind the owner's near row
                else CHECK(projectedCenter(slot).y < projectedCenter(ownTileArea).y);                   // behind the owner's far row
                CHECK(slot.frontAtTop == layout::matchLane(game, viewer, side, lane).frontAtTop);     // faces the same way as the tile
                for (const auto& other : others) {
                    const bool ownTile = std::fabs(other.x - tile.x) < 0.01f && std::fabs(other.y - tile.y) < 0.01f;
                    if (!ownTile) CHECK(!rectsOverlap(box, other, 1.0f));
                }
                for (const auto& earlier : buildings) CHECK(!rectsOverlap(box, earlier, 1.0f));
                buildings.push_back(box);
                // directly behind the owner's edge: below a bottom tile, above a top tile
                if (slot.frontAtTop) CHECK(std::fabs(box.y - (tile.y + tile.h + layout::kDuelBuildingGap)) < 1.5f);
                else CHECK(std::fabs((box.y + box.h + layout::kDuelBuildingGap) - tile.y) < 1.5f);
                // a point on the card belongs to the card's area and not to the tile's
                const auto mid = projectedCenter(slot);
                CHECK(slot.contains(mid.x, mid.y) && !layout::matchLane(game, viewer, side, lane).contains(mid.x, mid.y));
            }
        }
    }
    // Crowded tables keep the strip on the tile: it lies inside the tile.
    for (auto format : {MatchFormat::ThreeWay, MatchFormat::FourWay, MatchFormat::Doubles}) {
        std::vector<PlayerSetup> seats(seatsFor(format), setup("Mesa", LandscapeType::BluePlains));
        GameOptions options;
        options.format = format;
        Game crowded(std::move(seats), options);
        crowded.start();
        for (int side = 0; side < crowded.playerCount(); ++side) {
            for (int lane = 0; lane < config::kLaneCount; ++lane) {
                const auto tile = layout::matchLane(crowded, 0, side, lane).midline();
                const auto strip = layout::matchBuilding(crowded, 0, side, lane).midline();
                CHECK(strip.x >= tile.x - 1.0f && strip.x + strip.w <= tile.x + tile.w + 1.0f && strip.y >= tile.y - 1.0f && strip.y + strip.h <= tile.y + tile.h + 1.0f);
            }
        }
    }
}

// Opposing tiles of the multiplayer formats share island origin and world column; perspective alone leans them (measured max 14.75 px).
void testMultiplayerPairing() {
    for (auto format : {MatchFormat::ThreeWay, MatchFormat::FourWay, MatchFormat::Doubles}) {
        std::vector<PlayerSetup> seats(seatsFor(format), setup("Mesa", LandscapeType::BluePlains));
        GameOptions options;
        options.format = format;
        Game game(std::move(seats), options);
        game.start();
        for (int viewer = 0; viewer < game.playerCount(); ++viewer) {
            for (int side = 0; side < game.playerCount(); ++side) {
                for (int lane = 0; lane < config::kLaneCount; ++lane) {
                    const auto foe = game.opposingLane(side, lane);
                    CHECK(game.validSide(foe.side) && foe.side != side);
                    CHECK(game.opposingLane(foe.side, foe.lane) == (LanePosition{side, lane}));
                    const auto tile = layout::matchLane(game, viewer, side, lane);
                    const auto other = layout::matchLane(game, viewer, foe.side, foe.lane);
                    CHECK(tile.origin.x == other.origin.x && tile.origin.y == other.origin.y);
                    CHECK(tile.world.x == other.world.x && tile.frontAtTop != other.frontAtTop);
                    CHECK(std::fabs(projectedCenter(tile).x - projectedCenter(other).x) < 16.0f);
                }
            }
        }
    }
}

// ---------------------------------------------------------------- reveal effects (Dune Bug Buggie, Grim Exchange)

std::vector<GameEvent> eventsOfType(Game& g, GameEvent::Type type) {
    std::vector<GameEvent> out;
    for (auto& e : g.takeEvents()) if (e.type == type) out.push_back(std::move(e));
    return out;
}

Card duneBug() { return scripted(cp8::DuneBugBuggie, "Dune Bug Buggie", CardType::Creature, LandscapeType::SandyLands, 0, 2, 3); }

Card topCard(int id, CardType type, LandscapeType ls, int owner) {
    Card c = type == CardType::Creature ? creature(id, "Topo" + std::to_string(id), ls, 0, 1, 3)
             : type == CardType::Building ? building(id, "Topo" + std::to_string(id), ls, 0)
                                          : spell(id, "Topo" + std::to_string(id), ls, 0);
    c.owner = owner;
    return c;
}

// A (side 0) acts first; both hands empty; `top` is the known top card of side `deckSide`.
Game revealGame(int deckSide, const Card& top) {
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(deckSide).deck.push_back(top);
    g.mutablePlayerForTests(0).hand = {duneBug()};
    g.takeEvents();
    g.takeLog();
    return g;
}

void testDuneBugAcceptAndPlay() {
    const Card top = topCard(901, CardType::Creature, LandscapeType::Cornfield, 0);
    Game g = revealGame(0, top);
    const std::size_t before = g.player(0).deck.size();
    CHECK(g.playCard(0, 0).ok);
    // "You may reveal": nothing is revealed until the player says yes.
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::RevealTop && g.pendingChoice()->player == 0);
    CHECK(eventsOfType(g, GameEvent::Type::Reveal).empty());
    CHECK(!g.playCard(0, 1).ok && !g.drawWithActions(1).ok);  // the choice blocks everything else
    CHECK(g.player(0).deck.size() == before);

    CHECK(g.acceptReveal().ok);
    auto events = g.takeEvents();
    const auto reveal = std::find_if(events.begin(), events.end(), [](const GameEvent& e) { return e.type == GameEvent::Type::Reveal; });
    CHECK(reveal != events.end());
    if (reveal != events.end()) {
        CHECK(reveal->card && reveal->card->id == 901 && reveal->cardId == 901);
        CHECK(reveal->deckOwner == 0 && reveal->actor == 0 && reveal->side == 0);
        CHECK(reveal->deckCount == static_cast<int>(before));
        CHECK(reveal->revealKind == RevealKind::Public && reveal->visibleTo(0) && reveal->visibleTo(1) && !reveal->visibleTo(2));
        CHECK(!reveal->becomesRainbow);
    }
    // Now the second "you may": play it for free; the card still waits on top of the deck.
    CHECK(g.pendingChoice() && g.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed);
    CHECK(g.pendingRevealedCard() && g.pendingRevealedCard()->id == 901 && g.player(0).deck.size() == before);
    CHECK(g.revealedNeedsLane() && !g.revealedPlayLanes().empty());
    CHECK(!g.playRevealed(5, {}).ok && !g.playRevealed(-1, {}).ok);
    CHECK(g.player(0).deck.size() == before);

    CHECK(g.playRevealed(2, {}).ok);
    CHECK(g.player(0).lanes[2].creature && g.player(0).lanes[2].creature->id == 901 && g.player(0).lanes[2].creature->owner == 0);
    CHECK(g.player(0).deck.size() == before - 1 && !g.pendingChoice());
    const auto resolved = eventsOfType(g, GameEvent::Type::RevealResolved);
    CHECK(resolved.size() == 1 && resolved[0].fate == RevealFate::PlayedFree && resolved[0].lane == 2 && resolved[0].card && resolved[0].card->id == 901);
}

void testDuneBugDeclines() {
    const Card top = topCard(902, CardType::Creature, LandscapeType::Cornfield, 0);
    // declining the reveal: no event at all, the deck is untouched
    Game g = revealGame(0, top);
    const std::size_t before = g.player(0).deck.size();
    CHECK(g.playCard(0, 0).ok);
    CHECK(g.declineChoice().ok && !g.pendingChoice());
    CHECK(eventsOfType(g, GameEvent::Type::Reveal).empty());
    CHECK(g.player(0).deck.size() == before && g.player(0).deck.back().id == 902);

    // revealing, then declining to play: the card stays on top and the event says so
    Game h = revealGame(0, top);
    CHECK(h.playCard(0, 0).ok && h.acceptReveal().ok);
    CHECK(h.declineChoice().ok && !h.pendingChoice());
    auto events = h.takeEvents();
    int reveals = 0, resolutions = 0;
    for (const auto& e : events) {
        reveals += e.type == GameEvent::Type::Reveal;
        if (e.type == GameEvent::Type::RevealResolved) { ++resolutions; CHECK(e.fate == RevealFate::Declined && e.card && e.card->id == 902); }
    }
    CHECK(reveals == 1 && resolutions == 1);
    CHECK(h.player(0).deck.size() == before && h.player(0).deck.back().id == 902);

    // empty deck: no question, no event, the effect simply ends
    Game e = revealGame(0, top);
    e.mutablePlayerForTests(0).deck.clear();
    CHECK(e.playCard(0, 0).ok && !e.pendingChoice());
    CHECK(eventsOfType(e, GameEvent::Type::Reveal).empty());
}

void testDuneBugSandyLandsStays() {
    const Card top = topCard(903, CardType::Creature, LandscapeType::SandyLands, 0);
    Game g = revealGame(0, top);
    const std::size_t before = g.player(0).deck.size();
    CHECK(g.playCard(0, 0).ok && g.acceptReveal().ok);
    CHECK(!g.pendingChoice());  // a SandyLands card cannot be played: nothing more to decide
    auto events = g.takeEvents();
    bool sawReveal = false, sawFate = false;
    for (const auto& e : events) {
        if (e.type == GameEvent::Type::Reveal) sawReveal = e.card && e.card->id == 903;
        if (e.type == GameEvent::Type::RevealResolved) sawFate = e.fate == RevealFate::ExcludedType;
    }
    CHECK(sawReveal && sawFate);
    CHECK(g.player(0).deck.size() == before && g.player(0).deck.back().id == 903);
}

void testRevealFollowedByDraw() {
    // The revealed card stays on top; the next draw takes exactly that card, and the first record stays correct.
    const Card top = topCard(904, CardType::Creature, LandscapeType::Cornfield, 0);
    Game g = revealGame(0, top);
    CHECK(g.playCard(0, 0).ok && g.acceptReveal().ok && g.declineChoice().ok);
    const auto resolved = eventsOfType(g, GameEvent::Type::RevealResolved);
    CHECK(resolved.size() == 1 && resolved[0].card && resolved[0].card->id == 904);
    CHECK(g.drawWithActions(1).ok);
    CHECK(g.player(0).hand.back().id == 904);
    const auto draws = eventsOfType(g, GameEvent::Type::Draw);
    CHECK(draws.size() == 1 && draws[0].side == 0);
    // Drawing never reveals anything to the other seat.
    CHECK(g.pendingChoice() == nullptr);
}

void testGrimExchangeReveal() {
    const Card top = topCard(905, CardType::Creature, LandscapeType::Cornfield, 1);
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(1).deck.push_back(top);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[0].creature = creature(62, "sacrifice", LandscapeType::BluePlains, 1, 1, 3);
    a.lanes[0].creature->owner = 0;
    a.hand = {scripted(cp8::GrimExchange, "Grim", CardType::Spell, LandscapeType::Rainbow, 0)};
    g.takeEvents();
    Target s;
    s.side = 0; s.lane = 0;
    const std::size_t rivalDeck = g.player(1).deck.size();
    CHECK(g.targetSpecs(0).size() == 1);  // the duel has a single other player: no extra question
    CHECK(g.playCardWithTargets(0, 0, {s}).ok);
    auto events = g.takeEvents();
    const auto reveal = std::find_if(events.begin(), events.end(), [](const GameEvent& e) { return e.type == GameEvent::Type::Reveal; });
    CHECK(reveal != events.end());
    if (reveal != events.end()) {
        CHECK(reveal->deckOwner == 1 && reveal->actor == 0 && reveal->card && reveal->card->id == 905);
        CHECK(reveal->card->landscape == LandscapeType::Cornfield);  // recorded before it turns Rainbow
        CHECK(reveal->becomesRainbow && reveal->visibleTo(0) && reveal->visibleTo(1));
        CHECK(reveal->deckCount == static_cast<int>(rivalDeck));
    }
    CHECK(g.player(1).deck.size() == rivalDeck);  // still on the rival's pile until A decides
    CHECK(g.pendingChoice() && g.pendingChoice()->player == 0 && g.pendingChoice()->deckOwner == 1);
    CHECK(g.playRevealed(0, {}).ok);
    CHECK(g.player(0).lanes[0].creature && g.player(0).lanes[0].creature->id == 905 &&
          g.player(0).lanes[0].creature->landscape == LandscapeType::Rainbow && g.player(0).lanes[0].creature->owner == 1);
    CHECK(g.player(1).deck.size() == rivalDeck - 1);
    const auto resolved = eventsOfType(g, GameEvent::Type::RevealResolved);
    CHECK(resolved.size() == 1 && resolved[0].deckOwner == 1 && resolved[0].fate == RevealFate::PlayedFree && resolved[0].lane == 0);
}

void testRevealOrderAndSnapshots() {
    // Own reveal (declined), then a rival reveal: ordered ids and the first card stays correct although the second resolves.
    const Card mine = topCard(906, CardType::Creature, LandscapeType::Cornfield, 0);
    const Card theirs = topCard(907, CardType::Creature, LandscapeType::Cornfield, 1);
    Game g = mixedGame(kAllBlue, kAllCorn);
    g.mutablePlayerForTests(0).deck.push_back(mine);
    g.mutablePlayerForTests(1).deck.push_back(theirs);
    auto& a = g.mutablePlayerForTests(0);
    a.lanes[3].creature = creature(62, "sacrifice", LandscapeType::BluePlains, 1, 1, 3);
    a.lanes[3].creature->owner = 0;
    a.hand = {duneBug(), scripted(cp8::GrimExchange, "Grim", CardType::Spell, LandscapeType::Rainbow, 0)};
    g.takeEvents();
    CHECK(g.playCard(0, 0).ok && g.acceptReveal().ok && g.declineChoice().ok);
    Target s;
    s.side = 0; s.lane = 3;
    CHECK(g.playCardWithTargets(0, 0, {s}).ok && g.playRevealed(3, {}).ok);
    std::vector<GameEvent> reveals;
    for (auto& e : g.takeEvents()) if (e.type == GameEvent::Type::Reveal) reveals.push_back(e);
    CHECK(reveals.size() == 2);
    if (reveals.size() == 2) {
        CHECK(reveals[0].revealId < reveals[1].revealId);
        CHECK(reveals[0].card->id == 906 && reveals[0].deckOwner == 0);
        CHECK(reveals[1].card->id == 907 && reveals[1].deckOwner == 1);
    }
}

void testRevealWithoutPlacement() {
    // Creature on top, but every Lane is frozen: it cannot be played, so it stays on top and the player is not asked.
    const Card creatureTop = topCard(908, CardType::Creature, LandscapeType::Cornfield, 0);
    // The Dune Bug itself needs an unfrozen Lane, so the Lanes freeze only after it entered play.
    Game h = revealGame(0, creatureTop);
    CHECK(h.playCard(0, 0).ok);
    for (auto& lane : h.mutablePlayerForTests(0).lanes) lane.frozen = true;
    CHECK(h.acceptReveal().ok);
    CHECK(!h.pendingChoice());
    const auto resolved = eventsOfType(h, GameEvent::Type::RevealResolved);
    CHECK(resolved.size() == 1 && resolved[0].fate == RevealFate::NoPlacement && resolved[0].card->id == 908);
    CHECK(h.player(0).deck.back().id == 908);

    // A Spell with a target: no legal target -> NoPlacement; with a target -> the player picks it.
    Card bolt = spellText(909, "Bolt", 0, "Deal 1 damage to target Creature.");
    bolt.owner = 0;
    Game s = revealGame(0, bolt);
    CHECK(s.playCard(0, 0).ok);
    // the Dune Bug is itself a creature, so a target exists: the spell can be played
    CHECK(s.acceptReveal().ok);
    CHECK(s.pendingChoice() && s.pendingChoice()->kind == PendingChoice::Kind::PlayRevealed);
    CHECK(!s.revealedNeedsLane() && s.revealedPlaySpecs().size() == 1 && !s.revealedPlayTargets(0).empty());
    Target wrong;
    wrong.side = 1; wrong.lane = 2;   // an empty lane of the rival: not a creature
    CHECK(!s.playRevealed(-1, {wrong}).ok && !s.playRevealed(-1, {}).ok);
    Target mine;
    mine.side = 0; mine.lane = 0;
    const std::size_t discardBefore = s.player(0).discard.size();
    CHECK(s.playRevealed(-1, {mine}).ok);
    CHECK(s.player(0).lanes[0].damage == 1);
    CHECK(s.player(0).discard.size() == discardBefore + 1 && s.player(0).discard.back().id == 909);

    // No creature anywhere -> a targeted spell has nobody to hit.
    Game n = revealGame(1, bolt);
    n.mutablePlayerForTests(1).deck.back().owner = 1;
    n.mutablePlayerForTests(0).hand = {scripted(cp8::GrimExchange, "Grim", CardType::Spell, LandscapeType::Rainbow, 0)};
    n.mutablePlayerForTests(0).lanes[1].creature = creature(62, "sacrifice", LandscapeType::BluePlains, 1, 1, 3);
    n.mutablePlayerForTests(0).lanes[1].creature->owner = 0;
    Target sac;
    sac.side = 0; sac.lane = 1;
    CHECK(n.playCardWithTargets(0, 0, {sac}).ok);
    CHECK(!n.pendingChoice());
    const auto fate = eventsOfType(n, GameEvent::Type::RevealResolved);
    CHECK(fate.size() == 1 && fate[0].fate == RevealFate::NoPlacement);
    CHECK(n.player(1).deck.back().id == 909);
}

void testRevealCommandsAndHash() {
    const Card top = topCard(910, CardType::Creature, LandscapeType::Cornfield, 0);
    Game g = revealGame(0, top);
    CHECK(g.playCard(0, 0).ok);
    const auto reveal = Command::reveal();
    CHECK(commandActor(g, reveal) == 0 && commandActor(g, Command::playRevealed(1)) == 0);
    for (const Command& c : {Command::reveal(), Command::playRevealed(2, {Target{1, 3, false, false, false}})}) {
        const auto back = decodeCommand(encodeCommand(c));
        CHECK(back && back->kind == c.kind && back->a == c.a && back->targets.size() == c.targets.size());
    }
    const auto pendingHash = stateHash(g);
    CHECK(!applyCommand(g, Command::playRevealed(0)).ok);   // wrong moment: RevealTop is pending
    CHECK(stateHash(g) == pendingHash);                      // a refused command changes nothing
    CHECK(applyCommand(g, reveal).ok);
    CHECK(stateHash(g) != pendingHash);
    // two clients applying the same commands end in the same state
    Game other = revealGame(0, top);
    CHECK(applyCommand(other, Command::play(0, 0)).ok && applyCommand(other, reveal).ok);
    CHECK(stateHash(other) == stateHash(g));
    CHECK(applyCommand(g, Command::playRevealed(1)).ok && applyCommand(other, Command::playRevealed(1)).ok);
    CHECK(stateHash(other) == stateHash(g));
}

void testBotAnswersRevealChoices() {
    const Card top = topCard(911, CardType::Creature, LandscapeType::Cornfield, 1);
    GameOptions options;
    options.shuffleDecks = false;
    options.firstPlayer = 1;
    Game g(PlayerSetup{"A", fillerDeck(LandscapeType::BluePlains), kAllBlue, std::nullopt},
           PlayerSetup{"B", fillerDeck(LandscapeType::Cornfield), kAllCorn, std::nullopt}, options);
    g.start();
    clearHands(g);
    g.mutablePlayerForTests(1).deck.push_back(top);
    g.mutablePlayerForTests(1).hand = {duneBug()};
    g.takeEvents();
    CHECK(g.activePlayer() == 1 && g.playCard(0, 0).ok);
    CHECK(g.pendingChoice() && g.pendingChoice()->player == 1);
    int guard = 0;
    while (g.pendingChoice() && guard++ < 5) CHECK(botResolveChoice(g, 1));
    CHECK(!g.pendingChoice());
    int onBoard = 0;
    for (const Lane& l : g.player(1).lanes) onBoard += l.creature.has_value();
    CHECK(onBoard == 2);  // Dune Bug plus the free creature from the top of the bot's deck
}

void testGrimExchangeAsksWhichPlayerInMultiplayer() {
    for (auto format : {MatchFormat::ThreeWay, MatchFormat::Doubles}) {
        std::vector<PlayerSetup> seats(seatsFor(format), setup("Mesa", LandscapeType::BluePlains));
        GameOptions options;
        options.format = format;
        options.shuffleDecks = false;
        options.firstPlayer = 0;
        Game g(std::move(seats), options);
        g.start();
        auto& a = g.mutablePlayerForTests(0);
        a.hand = {scripted(cp8::GrimExchange, "Grim", CardType::Spell, LandscapeType::Rainbow, 0)};
        a.lanes[0].creature = creature(62, "sacrifice", LandscapeType::BluePlains, 1, 1, 3);
        a.lanes[0].creature->owner = 0;
        const auto specs = g.targetSpecs(0);
        CHECK(specs.size() == 2 && specs[1].kind == TargetKind::OtherPlayer);
        const int chosen = format == MatchFormat::Doubles ? 2 : 1;   // in 2x2 seat 2 is the partner: "another player" includes allies
        g.mutablePlayerForTests(chosen).deck.push_back(topCard(920, CardType::Creature, LandscapeType::Cornfield, chosen));
        Target sac, who;
        sac.side = 0; sac.lane = 0;
        who.side = chosen; who.isPlayer = true;
        Target self;
        self.side = 0; self.isPlayer = true;
        CHECK(!g.playCardWithTargets(0, 0, {sac}).ok);          // the second target is required
        CHECK(!g.playCardWithTargets(0, 0, {sac, self}).ok);    // "another" player: not yourself
        g.takeEvents();
        CHECK(g.playCardWithTargets(0, 0, {sac, who}).ok);
        const auto events = g.takeEvents();
        const auto reveal = std::find_if(events.begin(), events.end(), [](const GameEvent& e) { return e.type == GameEvent::Type::Reveal; });
        CHECK(reveal != events.end() && reveal->deckOwner == chosen && reveal->card->id == 920);
        if (reveal != events.end()) for (int seat = 0; seat < g.playerCount(); ++seat) CHECK(reveal->visibleTo(seat));
    }
}
// ---------------------------------------------------------------- piles on the table

bool overlaps(const layout::Rect& a, const layout::Rect& b, float pad = 0.0f) {
    return a.x < b.x + b.w + pad && b.x < a.x + a.w + pad && a.y < b.y + b.h + pad && b.y < a.y + a.h + pad;
}

void checkPileReservations(const Game& game) {
    const bool multi = game.playerCount() > 2;
    const auto mat = layout::tableMat(multi);
    for (int viewer = 0; viewer < game.playerCount(); ++viewer) {
        std::vector<layout::Rect> tiles;
        for (int side = 0; side < game.playerCount(); ++side)
            if (game.alive(side)) for (int lane = 0; lane < 4; ++lane) {
                tiles.push_back(layout::matchLane(game, viewer, side, lane).midline());
                tiles.push_back(layout::matchBuilding(game, viewer, side, lane).midline());   // the Building card beside the tile (1x1) or the strip on it
            }
        std::vector<layout::Rect> piles;
        for (int side = 0; side < game.playerCount(); ++side) {
            const auto slots = layout::pilesFor(game, viewer, side);
            for (const auto& pile : {slots.deck, slots.discard}) {
                CHECK(pile.w > 0 && pile.h > 0 && pile.h > pile.w);   // card-shaped, one pile per slot
                if (slots.onFelt) {
                    CHECK(pile.x >= mat.x && pile.x + pile.w <= mat.x + mat.w && pile.y >= mat.y && pile.y + pile.h <= mat.y + mat.h);
                    for (const auto& tile : tiles) CHECK(!overlaps(pile, tile, 2.0f));
                } else {
                    // standing on the owner's bar, above the felt: never over a Lane, the hand or the side panel
                    CHECK(pile.y >= 0 && pile.y + pile.h <= mat.y + 2 && pile.x >= 0 && pile.x + pile.w <= layout::kBoardX + layout::kBoardW + 20);
                }
                CHECK(!overlaps(pile, layout::kLocalPlayerBar) && pile.y + pile.h <= layout::kHandY);
                CHECK(!overlaps(pile, layout::Rect{layout::kPrimaryButton.x, layout::kPrimaryButton.y, layout::kPrimaryButton.w, layout::kPrimaryButton.h}));
                for (const auto& other : piles) CHECK(!overlaps(pile, other));
                piles.push_back(pile);
            }
            CHECK(slots.deckArea.world.w == slots.discardArea.world.w && slots.deckArea.world.h == slots.discardArea.world.h);
            CHECK(std::fabs(slots.deck.w - slots.discard.w) < 1.0f && std::fabs(slots.deck.h - slots.discard.h) < 1.0f);
        }
        CHECK(piles.size() == static_cast<std::size_t>(2 * game.playerCount()));  // two piles per seat: 2, 3 or 4 owners
    }
}

void testPilesReservedForEveryFormat() {
    for (auto format : {MatchFormat::Duel, MatchFormat::ThreeWay, MatchFormat::FourWay, MatchFormat::Doubles}) {
        std::vector<PlayerSetup> seats(seatsFor(format), setup("Mesa", LandscapeType::BluePlains));
        GameOptions options;
        options.format = format;
        Game game(std::move(seats), options);
        game.start();
        checkPileReservations(game);
        if (format == MatchFormat::FourWay) {
            for (int i = 0; i < 4; ++i) CHECK(game.endTurn().ok);
            checkPileReservations(game);   // the seating rotates between rounds
        }
    }
    // The duel owns one pile on each side of its row, deck on the right, discard on the left, for both seats.
    Game duel = newGame();
    duel.start();
    for (int side = 0; side < 2; ++side) {
        const auto slots = layout::pilesFor(duel, 0, side);
        CHECK(slots.deck.x > slots.discard.x && slots.style == layout::PileStyle::DuelPlate);
    }
    CHECK(layout::pilesFor(duel, 0, 0).deckArea.world.x == layout::pilesFor(duel, 0, 1).deckArea.world.x);   // same world column on the table
}

// ---------------------------------------------------------------- reveal presentation queue

GameEvent revealEvent(int id, int actor, int owner, int cardId, int count, std::uint32_t audience = 0b11) {
    GameEvent e;
    e.type = GameEvent::Type::Reveal;
    e.revealId = id; e.actor = actor; e.deckOwner = owner; e.side = owner; e.deckCount = count; e.audience = audience;
    e.card = topCard(cardId, CardType::Creature, LandscapeType::Cornfield, owner);
    return e;
}

GameEvent resolvedEvent(int id, RevealFate fate, int lane = -1) {
    GameEvent e;
    e.type = GameEvent::Type::RevealResolved;
    e.revealId = id; e.fate = fate; e.lane = lane;
    return e;
}

void runQueue(RevealQueue& q, float seconds) {
    for (float t = 0; t < seconds; t += 1.0f / 60.0f) q.update(1.0f / 60.0f);
}

void testRevealQueueTiming() {
    RevealQueue q;
    q.onEvent(revealEvent(0, 0, 1, 930, 30));
    CHECK(q.active() && q.current()->stage == RevealQueue::Stage::Lift && q.current()->card.id == 930);
    CHECK(q.shownDeckCount(1, 30) == 29 && q.shownDeckCount(0, 30) == 30);   // the lifted card is not in the pile
    runQueue(q, RevealQueue::kLift + RevealQueue::kFlip + 0.1f);
    CHECK(q.current() && q.current()->stage == RevealQueue::Stage::Read);
    runQueue(q, 10.0f);
    CHECK(q.current() && q.current()->stage == RevealQueue::Stage::Read);   // it waits as long as the decision is pending
    q.onEvent(resolvedEvent(0, RevealFate::PlayedFree, 2));
    runQueue(q, 0.1f);
    CHECK(q.current() && q.current()->stage == RevealQueue::Stage::Resolve && q.current()->lane == 2);
    runQueue(q, RevealQueue::kResolve + 0.1f);
    CHECK(!q.active() && q.history().size() == 1 && q.history()[0].fate == RevealFate::PlayedFree);
    CHECK(q.shownDeckCount(1, 29) == 29);                                    // the pile shows the engine again

    // Reading time is a minimum: an instant resolution still keeps the card on screen.
    RevealQueue fast;
    fast.onEvent(revealEvent(1, 0, 0, 931, 20));
    fast.onEvent(resolvedEvent(1, RevealFate::StaysOnTop));
    runQueue(fast, RevealQueue::kLift + RevealQueue::kFlip + 1.0f);
    CHECK(fast.active() && fast.current()->stage == RevealQueue::Stage::Read);
    runQueue(fast, RevealQueue::kMinRead + RevealQueue::kResolve + 0.3f);
    CHECK(!fast.active());
    CHECK(RevealQueue::returnsToPile(fast.history()[0]) && !RevealQueue::returnsToPile(q.history()[0]));
}

void testRevealQueueOrderAndAnimationsOff() {
    // Two reveals in a row appear in order, and the second one keeps its own card although the first resolves meanwhile.
    RevealQueue q;
    q.onEvent(revealEvent(0, 0, 0, 940, 30));
    q.onEvent(resolvedEvent(0, RevealFate::Declined));
    q.onEvent(revealEvent(1, 0, 1, 941, 28));
    q.onEvent(resolvedEvent(1, RevealFate::PlayedFree, 0));
    CHECK(q.waiting() == 2 && q.current()->card.id == 940);
    int firstSeen = -1, secondSeen = -1;
    for (int frame = 0; frame < 60 * 20 && q.active(); ++frame) {
        q.update(1.0f / 60.0f);
        if (const auto* now = q.current()) (now->card.id == 940 ? firstSeen : secondSeen) = frame;
    }
    CHECK(firstSeen >= 0 && secondSeen > firstSeen && !q.active() && q.history().size() == 2);
    CHECK(q.history()[0].card.id == 940 && q.history()[1].card.id == 941);

    // Animations off: face up (Read) at once, never a Lift or a Flip, and the same reading time.
    RevealQueue still;
    still.setAnimated(false);
    still.onEvent(revealEvent(2, 1, 0, 942, 10));
    still.onEvent(resolvedEvent(2, RevealFate::NoPlacement));
    CHECK(still.current()->stage == RevealQueue::Stage::Read);
    runQueue(still, RevealQueue::kMinRead - 0.2f);
    CHECK(still.active());
    runQueue(still, 0.5f);
    CHECK(!still.active() && still.history().size() == 1);
}

void testRevealQueueSeatsAndReplay() {
    RevealQueue q;
    const std::uint32_t onlySeat0 = 0b01;
    q.onEvent(revealEvent(0, 0, 0, 950, 12, onlySeat0));    // a private look: seat 1 may not see the face
    q.onEvent(resolvedEvent(0, RevealFate::StaysOnTop));
    CHECK(q.current()->faceVisibleTo(0) && !q.current()->faceVisibleTo(1));
    runQueue(q, 10.0f);
    CHECK(!q.active());
    CHECK(!q.replayLast(1));                                // history never hands out a hidden face
    CHECK(q.replayLast(0) && q.current()->replay && q.current()->card.id == 950);
    CHECK(q.shownDeckCount(0, 12) == 12);                   // a replay does not touch the piles
    runQueue(q, 10.0f);
    CHECK(!q.active() && q.history().size() == 1);          // a replay is not recorded twice

    RevealQueue pub;
    pub.onEvent(revealEvent(0, 0, 1, 951, 12));
    pub.onEvent(resolvedEvent(0, RevealFate::StaysOnTop));
    runQueue(pub, 10.0f);
    CHECK(pub.replayLast(1) && pub.replayLast(0) && pub.waiting() == 2);
    CHECK(RevealQueue::caption("Jake") == "Topo do baralho de Jake");
    CHECK(RevealQueue::outcome(pub.history()[0], "Jake").find("Jake") != std::string::npos);
}

void testHeroIgnoresStrayTargets() {
    // A client may send targets the Hero never asked for; the duel Lich picks nobody, so they must not index a missing seat.
    Game g = mixedGame(kAllBlue, kAllCorn, std::nullopt, hero(cp8::HeroLich, "O Lich"));
    g.endTurn();
    while (g.activePlayer() != 1) g.endTurn();
    g.mutablePlayerForTests(1).hand = {creature(1, "A", LandscapeType::Cornfield, 0, 1, 3)};
    g.mutablePlayerForTests(0).hand.clear();
    const ActionResult r = g.useHero({Target{-1, -1, false, false, false}, Target{7, 99, true, true, true}});
    CHECK(r.ok || !r.message.empty());   // either used or refused with a reason, never an exception
}

// ---------------------------------------------------------------- deck catalogue

void testDeckCatalogueFields() {
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(R"({"decks":[
      {"id":"full","name":"Full","name_en":"Full EN","character":"Full","product":"P","edition":"E","collection":"c","format":"doubles","status":"full-list",
       "evidence":"publisher","verified":true,"hero":5,"expected_total":40,"teamwork":[7,8],"landscapes":["SandyLands","BluePlains","Cornfield","LavaFlats"],
       "sources":[{"url":"u","page":"p"}],"cards":[[1,3],[2,3]]},
      {"id":"soon","name":"Soon","status":"partial","landscapes":[],"landscape_types_known":["LavaFlats","IcyLands"],"cards":[]},
      {"id":"half","name":"Half","landscapes":["SandyLands"],"cards":[[1,1]]}]})", errors);
    CHECK(defs.size() == 2 && errors.size() == 1);                       // an announced deck needs no Landscapes, a listed one needs four
    CHECK(defs[0].format == "doubles" && defs[0].expectedTotal == 40 && defs[0].teamwork.size() == 2 && defs[0].sources.size() == 1);
    CHECK(defs[0].evidence == "publisher" && defs[0].verified && defs[0].hasList());
    CHECK(!defs[1].hasList() && defs[1].knownLandscapes.size() == 2 && defs[1].heroId == -1);
    // exact published size: 39 cards is refused even though "40 or more" would have passed before
    std::vector<Card> catalog = {hero(5, "H"), creature(1, "a", LandscapeType::SandyLands, 1, 1, 1), creature(2, "b", LandscapeType::BluePlains, 1, 1, 1)};
    for (int i = 0; i < 14; ++i) catalog.push_back(creature(100 + i, "c" + std::to_string(i), LandscapeType::SandyLands, 1, 1, 1));
    DeckDef def = defs[0];
    def.expectedTotal = 40;
    def.cards.clear();
    for (int i = 0; i < 13; ++i) def.cards.push_back({100 + i, 3});
    def.cards.push_back({1, 1});
    CHECK(buildDeck(def, catalog).error.empty() && buildDeck(def, catalog).total == 40);
    def.cards.back().second = 0 + 3;
    const BuiltDeck over = buildDeck(def, catalog);
    CHECK(!over.error.empty() && over.total == 42);                      // 42 != 40
    def.cards.back().second = 1;
    def.cards.pop_back();
    CHECK(!buildDeck(def, catalog).error.empty());                       // 39 != 40
    // a card of a type the engine cannot play (here a Curse) keeps the list inspectable but blocks play (Teamwork cards are playable since the Doubles work)
    Card team = creature(300, "Cursed", LandscapeType::Rainbow, 0, 0, 0);
    team.type = CardType::Curse;
    catalog.push_back(team);
    def.cards.push_back({300, 1});
    def.cards.push_back({1, 0 + 1});
    const BuiltDeck blocked = buildDeck(def, catalog);
    CHECK(!blocked.error.empty() && !blocked.blockedReason.empty() && blocked.lines.size() == def.cards.size() && blocked.cards.empty());
    CHECK(deckState(def, blocked) == DeckState::Blocked && deckState(defs[1], buildDeck(defs[1], catalog)) == DeckState::NoList);
}

std::string readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The decks.json that ships next to the executable, against the real catalogue (skipped when the data folder is not there).
void testShippedDeckCatalogue() {
    const std::string cardsText = readTextFile("build/data/cards_cache.json"), decksText = readTextFile("build/data/decks.json");
    if (cardsText.empty() || decksText.empty()) return;
    auto cards = parseCardArray(nlohmann::json::parse(cardsText)).cards;
    attachAbilities(cards);
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(decksText, errors);
    CHECK(errors.empty() && defs.size() >= 22);
    const char* firstFour[] = {"prismo", "the_lich", "princess_bubblegum", "lumpy_space_princess"};   // indices saved by older versions
    for (std::size_t i = 0; i < 4 && i < defs.size(); ++i) CHECK(defs[i].id == firstFour[i]);
    std::set<std::string> ids;
    int lists = 0, publisher = 0, playable = 0;
    for (const DeckDef& def : defs) {
        CHECK(ids.insert(def.id).second);                                // stable identifiers are unique
        CHECK(def.verified == (def.evidence == "publisher"));
        const BuiltDeck built = buildDeck(def, cards);
        if (!def.hasList()) {
            CHECK(def.status != "full-list" && deckState(def, built) == DeckState::NoList);
            continue;
        }
        ++lists;
        publisher += def.evidence == "publisher";
        CHECK(def.landscapes.size() == 4 && def.expectedTotal == 40);
        CHECK(built.total == 40 && built.lines.size() == def.cards.size());      // exact total, every id exists in the catalogue
        for (const auto& [card, copies] : built.lines) CHECK(copies >= 1 && copies <= config::kMaxCopiesPerCard && card.id > 0);
        if (def.format == "doubles") {
            CHECK(def.teamwork.size() == 3);
            for (const int id : def.teamwork) CHECK(std::any_of(def.cards.begin(), def.cards.end(), [&](const auto& c) { return c.first == id; }));
        }
        CHECK(built.error.empty() && built.cards.size() == 40 && !Game::validateDeck(built.cards));   // Teamwork cards are playable: the Doubles decks load too
        ++playable;
        if (deckState(def, built) == DeckState::Verified) CHECK(def.evidence == "publisher" && built.unsupportedCopies == 0);
        if (def.heroId >= 0) CHECK(built.hero && built.hero->type == CardType::Hero);
    }
    CHECK(lists == 22 && publisher == 18 && playable == 22);   // 18 confirmed by a publisher document; Prismo, The Lich, Peppermint Butler, Magic Man are third-party only
}
