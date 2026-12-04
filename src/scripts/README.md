# Card scripts

Every card the generic text compiler (`Ability.cpp`) cannot read is written by hand here, one `CardScript` per catalogue id. Read
`src/CardScripts.hpp` first (it is the whole API), then `tests/script_infra_tests.inc` (the shortest working examples of every hook).

## Where things are

| What | Where |
|---|---|
| Your cards (id, name, type, exact English text, decks that use them) | `research/script_assignments.tsv`, rows whose `group` column is yours |
| Printed text, cost, ATK/DEF, landscape of any card | `build/data/cards_cache.json` (fields `name`, `ability`, `typeId`, `landscapeId`, `cost`, `attack`, `defense`) |
| Portuguese names and texts (for messages) | `build/data/pt_br.json` (`{"<id>": {"n": name, "a": text}}`) |
| New mechanics (Burn, Teamwork, coin, vote, time-out, Slippery, Whump...) | `research/unsupported_cards.md` section 6, and `research/keywords.md` if it exists |
| Your code | `src/scripts/<Group>.cpp` (`register<Group>`), tests in `tests/scripts_<group>.inc` |
| Existing hand-written cards (style reference, old switch-based hooks) | `src/GameScripts.cpp`, ids in `src/Scripted.hpp` |

## Writing a script

```cpp
void registerFinnJake(CardScripts& scripts) {
    CardScript s;
    s.onEnter = [](ScriptAccess& a, int side, int lane, bool building, const std::vector<Target>& targets) { ... };
    scripts.add(/*card id*/ 39, std::move(s));
}
```

* A card with a script counts as fully executed. **Implement the printed text exactly**; when a sentence says "you may", the human must decide
  (a `TargetSpec` the player picks, or `a.pick(...)` with an optional choice); "Pay N action >>>", "FLOOP >>>" and discard costs go in
  `CardScript::activation` (`ScriptActivation{floop, discardCost, limit, actionCost}`), any other cost condition in `activationCheck` and the
  `activate` hook. Static bonuses use `statSelf` / `aura` / `doublesAttack` / `preventsCombatDamage` / `damageModifier` / `costReduction`
  (all `const`, evaluated every time). "When X happens" and "At the start of ..." use `onEvent` (see `ScriptEvent::Kind`): it is called for every event,
  for every card in play (Creature, Building, Hero) that has the hook; check `src.where`, `src.side`, `src.lane` and `e.kind` yourself.
  A Hero card uses `heroCanUse` / `heroSpecs` / `heroUse` for its once-per-turn ability, or `onEvent` for a passive one.
* **Closures capture VALUES only** (ids, numbers, strings): the Game is copied (the UI previews on a copy) and every online client replays the same
  commands, so a pointer to a Game or a Card in a closure breaks both. Never use wall-clock time or `std::random_device`: randomness is
  `a.rng()` / `a.coinFlip()` / `a.flipCoin(side)` / `a.shuffleDeck(side)` only.
* Memory of a card: `a.lane(side, lane).tags["name"]` (belongs to the Creature in that Lane, cleared when it leaves, moved with it),
  `Lane::landscapeTags`, `a.player(side).tags`, `a.gameTags()`. They are part of the state hash. A tag whose name starts with `_` is hidden in the UI;
  any other non-zero tag is shown on the Creature (use short Portuguese names such as `"queimadura"`; **Burn uses the key `"burn"`**, shown as is).
* Decisions: `a.pick(chooser, prompt, options, onPick, optional, onDecline)`. Options are `PickOption{label, cardId, botScore}`; the bot takes the highest
  `botScore` (decline an optional pick with all-negative scores). Use it for "name a card", "choose a letter", "guess", votes (one pick per voter),
  "choose one of the revealed cards", yes/no. Targets ("target Creature") are `TargetSpec`s in `specs`/`activatedSpecs`, chosen by the UI before the card resolves.
* Shared mechanics already in the engine (do not reimplement): `a.burn(side, lane, times, actor)` / `a.removeBurn` / `burnTokens` and the burn damage at the start
  of the owner's turn (`CardScript::burnTick` to change it), `a.flipCoin`, `a.timeOutTop` and `Player::timeout`, `a.revealTopAndOffer` (reveal + "you may play it for free"),
  freeze/thaw, [ATTACK] tokens (`addAttackTokens`), temporary buffs (`buffThisTurn`), `putIntoPlay`, `drawCards`, `destroyCreature`...
  Also there: `CardScript::onDiscarded` ("When you discard SELF", from a hand or via `a.discardTop(side)`), `CardScript::lingering` (a Spell whose `onEvent` /
  `costReduction` keep running after it was cast, state in `Player::tags`: "this turn" effects), `a.resolveSpell(card, actor, targets)` (resolve a Spell's effects again),
  `a.atEndOfTurn(fn)`, `CardScript::botHero` (the bot plans a Hero's use); see `src/scripts/PeppermintMagicMan.cpp` for Pick-based "may" choices and free plays.
  Also (LemongrabGunter): `Lane::faceDown` + `Lane::landscapeTags["faceDownUntil"] = seat + 1` ("until the start of your next turn": `Game::beginTurn` flips it back up; the same
  for a temporary Landscape type with `["typeUntil"]` and `["typeOriginal"]`), `a.leavingTags()` (the tags of the Creature that is leaving play, readable in `onLeave`),
  `a.moveCreatureTo(fromSide, from, toSide, to)` (control follows the Landscape), `Lane::under` (cards underneath a Creature, discarded when it leaves), the counters of
  "Creatures that entered play this turn" (`tags_["_entrou"]` and `Lane::landscapeTags["_entrou"]`, valid when `"_entrouT"` equals the turn number; see `enteredThisTurn` in
  `LemongrabGunter.cpp`), and the hooks `CardScript::selfCostReduction`, `canPlayOnFrozen`, `cannotBeReplaced`, `doesNotReady`; a Hero's static bonus is its `aura` hook.
  Also (FlameFern): burn on PLAYERS (`a.burnPlayer(side, times, actor)`, `Player::tags["burn"]`, damage at the start of their turn, `PlayerBurned` event), `ScriptEvent::burnTokens` /
  `attackTokens` (what a Creature had when `CreatureLeft` fired) and `ScriptEvent::nth` (`CreatureBurned`: the actor's burn count this turn); an ATTACK WAITS for the choices that
  `AttackDeclared` reactions raise (the damage comes after them, `Game::resolveAttack`) and may be redirected with `a.redirectAttack(side, lane)` / `a.redirectAttackToPlayer()`
  (`CardScript::attacksPlayerInstead` keeps the fight preview right); `a.enteredFromHand()` / `a.enteredByReplacing()` inside `onEnter`; `a.playTopOfDeckForFree(actor)` (a play that
  cannot be declined: `PendingChoice::mandatory`); the Gobble keyword is an engine rule (`Game::putIntoPlay`, `LeaveReason::Gobbled`, `Lane::tags["_gobbleAtk"/"_gobbleDef"]`).
  If you need a primitive that is missing, add a one-line forwarder in `ScriptAccess` (CardScripts.hpp) — see "Shared files" below.
* Messages (`a.say(...)`) are in Portuguese, one short sentence, naming the card.
* One card = one `scripts.add` and at least one test in your `tests/scripts_<group>.inc` (main effect, plus the edge cases the text has: no target, empty deck,
  frozen Lane, once per turn...). Test the exact text, not what is convenient. Use the helpers of `tests.cpp` (`creature()`, `spell()`, `scripted()`, `mixedGame()`,
  `spellText()`, `kAllBlue`...), and `Game::mutablePlayerForTests` to stage a board.
* A card that cannot be implemented exactly (missing rules, ambiguous text): do NOT approximate silently. Implement the most literal reading, write the
  interpretation in a comment on the script, and list it in your final report.

## Build and test (private folder, in parallel with the other groups)

```
powershell -File tools\test_scripts.ps1 -Tag <Group> [-Simulate 60]     # compiles core + all tests, runs them, optional fuzz games
powershell -File tools\script_status.ps1 -Group <Group>                 # what is still not executed + state of your decks
```
Run both from the project root. Do not run `build.bat` and do not start the GUI (the lead builds the game at the end).
Other groups are being written at the same time in the same folder: a compile error in a file you did not touch can be transient, wait a minute and retry.

## Shared files (touch only when unavoidable, surgically, and report it)

Your own files are free. These are shared with everyone, so edit them only for a minimal, additive change the infrastructure really cannot do, with a
small `Edit` (never rewrite or reformat a file), after re-reading the region you edit, and verify afterwards with a grep that your edit is still there:
`src/Game.hpp`, `src/Game.cpp`, `src/GameScripts.cpp`, `src/CardScripts.hpp/.cpp`, `src/Scripted.hpp`, `src/Card.hpp`, `src/Command.*`, `src/Bot.cpp`, `src/gui_main.cpp`,
`tests/tests.cpp`, build files. Typical legitimate edits: a new `ScriptEvent::Kind` plus the one line that fires it, a forwarder in `ScriptAccess`, a rule hook
the engine lacks. Never remove or change the behaviour of existing code paths. Do not touch another group's `src/scripts/*.cpp` or `tests/scripts_*.inc`.

## Teamwork cards and 2x2 (Doubles Tournament rulebook p.6, see the header of `src/scripts/Doubles.cpp` for every rule with its page)

* A Teamwork card is played from the hand like any card (cost in Actions, its Landscape type needed like any other), sits in `Player::teamwork` (one per player,
  a new one replaces it and the old one goes to its owner's discard pile) and occupies no Lane. It is a card in play: `onEvent` / `costReduction` / `damageModifier` /
  `allowsFrozenPlay`... run for it with `ScriptSource::Where::Teamwork` (`src.side` = its controller, `src.lane` = -1). In its text "you" is whoever of the two teammates is
  using it (the player whose turn it is) and "your teammate" the other seat: use `a.teammates(a, b)` / `Game::teammates` ("your team" = you + your teammate; in 1x1 / free-for-all
  a team has one player and there is no teammate).
* Per-turn facts for conditions: `Player::drawnThisTurn`, `creaturesPlayedThisTurn`, `maxCreatureCostThisTurn`, `spellsPlayedThisTurn` (reset at the start of every turn);
  `ScriptEvent::Kind::FightStarted` is "the start of the Fight Phase" (not fired in the three opening turns, which have no Fight Phase) and `CardPlayed` carries the targets in `ScriptEvent::targets`.
* Playing a card for free out of turn: remove it from the hand yourself, then `a.putIntoPlay(side, card, lane, targets, true)`; "Free" still needs the Landscapes (rulebook p.9):
  `a.meetsRequirement(side, card, printedCost)`, `a.freePlayLanes(side, card)`, `a.freePlayHasTargets(side, card)` (see `offerFreePlay` in Doubles.cpp, choices are `a.pick`s of the player concerned).
* Hooks added for it: `CardScript::allowsFrozenPlay`, `redirectsDefense`, `cannotBeTargeted` (+ `Game::TargetOrigin`, passed to `a.enumerate` / `a.legalTarget`), `replacesLeaving`;
  `ScriptEvent::Kind::SpellCast` (before a Spell resolves), `PlayerDamaged` with `other/otherLane` = the Creature that dealt it, `Game::damageSource()` kind `Combat`.
