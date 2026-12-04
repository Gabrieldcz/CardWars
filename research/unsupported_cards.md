# Engine support check for the cards used by the published deck lists

> **Estado em 2026-11-19 (fim da fase 2):** este arquivo é o levantamento do início da fase 2 (cartas sem regra antes de existir `src/scripts/`). As 389 cartas dos 9 grupos listados em `research/script_assignments.tsv` já têm script; sobram sem regra só 6 Heróis da campanha 2026 (`build\deckstate`/`tools/unsupported.cpp`). As leituras feitas em cada carta estão em `research/script_interpretations.md` e as definições das palavras-chave em `research/keywords.md`. A definição de Burn que vale é a do manual do CP7 (p.8): 1 de dano na hora ao colocar o marcador, mais 1 por marcador no início do turno do dono (`research/keywords.md` seção 2.1).

Cut-off 2026-11-19. Research only: nothing in `src/` or `build/` was changed. Engine behaviour was measured by compiling a throwaway program (kept in the scratchpad, outside the project) that links the project's own `src/Ability.cpp` and `src/CardCatalog.cpp` unmodified and runs `parseCardArray` + `compileAbility` + `isScriptedCard` over `build/data/cards_cache.json` (1003 cards, identical id-for-id and text-for-text to the live `/api/cards` pages fetched today). Source snapshot: project files as of ~13:15 local on 2026-11-19 (line numbers below may drift if the project is edited).

## 1. How the engine marks a card unsupported

| Where | What |
|---|---|
| `src/Card.hpp:36-37` | `enum class AbilityStatus { None, Supported, Unsupported }`. Comment: Unsupported = the text exists but at least one sentence is not implemented, so the card plays as its bare stats. |
| `src/Ability.cpp:456-547` (`compileAbility`) | Starts with `result.status = AbilityStatus::Unsupported;` (line 461) when the card has any text, and only flips to `Supported` after EVERY sentence matched one of the regex rule tables (spell: `parseOpsText`; creature/building: mod, aura, trigger, `FLOOP >>>`, `Pay N actions >>>`). Any unmatched sentence = `fail(sentence)` = whole card Unsupported (`CompileResult.reason` = first unparsed sentence, `Ability.hpp:129`). Types other than Creature/Spell/Building with text (Hero, Teamwork...) also fall into `fail(text)`. Only two keyword headings are stripped: `Whump.` and `Slippery.` (lines 468-469). |
| `src/Ability.cpp:549-570` (`attachAbilities`) | For each card: if `isScriptedCard(id)` -> `Supported` with `program=nullptr` (rules hand-written in `GameScripts.cpp`); otherwise `compileAbility`. Called once from `src/CatalogLoader.cpp:98`. |
| `src/Scripted.hpp` | `isScriptedCard`: 49 ids of set cp8 (Prismo vs The Lich, incl. heroes 647 and 670) + 32 ids of set cp3 (PB vs LSP, incl. heroes 113 and 114). These are the only hand-scripted cards (81 ids). cp8 also has 3 cards that compile generically (650, 748, 768). |
| `src/Card.hpp:132` `isPlayableType` | Only Creature, Spell, Building are playable. Hero/Teamwork/Overlord/Curse/Barrier are "UNKNOWN rules" and excluded. `Game::validateDeck` (`src/Game.cpp:47-60`) rejects any deck containing a non-playable type ("o tipo ... não é suportado por esta engine"), a card without cost, a creature without ATK/DEF, more than `kMaxCopiesPerCard`=3 copies (`Config.hpp:50`) or fewer than `kMinDeckSize`=40 cards. |
| `src/CardCatalog.cpp:62-67` (`parseCard`) | A catalog record is DROPPED (never reaches `attachAbilities`) when a playable card has no/negative cost, a creature has no/negative ATK or no/zero-or-negative DEF. 6 of the 1003 cards fail this today (see section 3). They simply do not exist for the engine. |
| UI/bot uses | `DeckBuilder.cpp:41` (starter deck puts Unsupported cards last), `Bot.cpp:29` (-8 score), `Game.cpp:637` (spell message), `gui_main.cpp:691,3618,4090`, `ui/CardRenderer.cpp:240` (warning text "Texto ainda não executado pelo jogo"). |
| Heroes | `AbilityStatus` for heroes is only meaningful for the 4 scripted ones. `Game.cpp:1019-1090` (`canUseHero`/`useHero`) special-cases ONLY ids 647 (Prismo), 670 (Lich), 114 (PB), 113 (LSP). Every other hero is `Unsupported` by the compiler and has no effect in play. |

Whole catalog as the engine sees it: 997 parsed cards: None 40, Unsupported 761, Supported 185, NON_PLAYABLE_TYPE 11; scripted among the Supported: 81; 6 records rejected by `parseCard`.

## 2. Per-deck summary (22 full-list decks)

Counts are COPIES (40 per deck). "Not loadable" = `validateDeck` would reject the deck as stored.

| Deck | Supported | None (no text) | Unsupported | Not in engine catalog | Non-playable type | Hero in engine | Loadable as-is? |
|---|---:|---:|---:|---:|---:|---|---|
| finn (cp1) | 18 | 0 | 22 | 0 | 0 | Unsupported | yes |
| jake_duel (cp1) | 12 | 3 | 23 | 2 | 0 | Unsupported | NO: 2 copies of cards the engine drops (Husker Knight) |
| bmo (cp2) | 6 | 1 | 33 | 0 | 0 | Unsupported | yes |
| lady_rainicorn (cp2) | 10 | 2 | 28 | 0 | 0 | Unsupported | yes |
| princess_bubblegum (cp3) | 38 | 2 | 0 | 0 | 0 | Supported(scripted) | yes |
| lumpy_space_princess (cp3) | 40 | 0 | 0 | 0 | 0 | Supported(scripted) | yes |
| ice_king (cp4) | 9 | 2 | 29 | 0 | 0 | Unsupported | yes |
| marceline (cp4) | 8 | 0 | 32 | 0 | 0 | Unsupported | yes |
| lemongrab (cp5) | 11 | 0 | 29 | 0 | 0 | Unsupported | yes |
| gunter (cp5) | 3 | 0 | 37 | 0 | 0 | Unsupported | yes |
| fionna (cp6) | 6 | 2 | 32 | 0 | 0 | Unsupported | yes |
| cake (cp6) | 16 | 2 | 22 | 0 | 0 | Unsupported | yes |
| jake_doubles (2v2) | 2 | 1 | 34 | 0 | 3 | Unsupported | NO: 3 Teamwork copies (type not playable) |
| charlie (2v2) | 0 | 0 | 37 | 0 | 3 | Unsupported | NO: 3 Teamwork copies (type not playable) |
| grand_prix (2v2) | 1 | 0 | 36 | 0 | 3 | Unsupported | NO: 3 Teamwork copies (type not playable) |
| moniker (2v2) | 1 | 0 | 36 | 0 | 3 | Unsupported | NO: 3 Teamwork copies (type not playable) |
| flame_princess (cp7) | 0 | 2 | 38 | 0 | 0 | Unsupported | yes |
| fern (cp7) | 2 | 0 | 38 | 0 | 0 | Unsupported | yes |
| peppermint_butler (cp9) | 1 | 0 | 39 | 0 | 0 | Unsupported | yes |
| magic_man (cp9) | 3 | 0 | 37 | 0 | 0 | Unsupported | yes |
| prismo (cp8) | 40 | 0 | 0 | 0 | 0 | Supported(scripted) | yes |
| the_lich (cp8) | 40 | 0 | 0 | 0 | 0 | Supported(scripted) | yes |

Reading: only the cp3 decks (PB, LSP) and cp8 decks (Prismo, The Lich) are fully executable (the engine was built around those two packs). Every other full list is mostly bare stats. The 4 Doubles decks each contain 3 Teamwork cards and cannot be loaded at all (type rejected) and Jake (duel) contains Husker Knight x2, which the catalog loader drops.

## 3. Existence of each card id in the local catalog

Distinct ids referenced by full and partial lists: 646. Present in `build/data/cards_cache.json`: 646. Missing from the JSON: 0. (All ids come from Card Dweeb, the same source as the cache; no id was invented.)

Present in the JSON but rejected by the engine's `parseCard` (so absent from the engine catalog):

| id | name | set | reason | used by |
|---|---|---|---|---|
| 39 | Husker Knight | cp1 | creature without valid defense (data: cost=2 atk=0 def=0; text: +1 ATK and +2 DEF for each Cornfield Landscape you control.) | jake_duel x2 |
| 864 | Sweet Delicious Meats | promo | playable card without a valid cost (data: cost=None atk=None def=None; text: Target player heals 1 HP for each card that is removed from the game.) | - (not in any listed deck) |
| 983 | Baby King (Right Leg) | ks3 | creature without valid defense (data: cost=1 atk=2 def=None; text: You may only have one copy of this card in your deck.) | - (not in any listed deck) |
| 984 | Baby King (Right Arm) | ks3 | creature without valid defense (data: cost=1 atk=2 def=None; text: You may only have one copy of this card in your deck.) | - (not in any listed deck) |
| 985 | Baby King (Head) | ks3 | creature without valid attack (data: cost=2 atk=None def=None; text: ) | - (not in any listed deck) |
| 986 | Baby King (Left Arm) | ks3 | creature without valid attack (data: cost=1 atk=None def=5; text: You may only have one copy of this card in your deck.) | - (not in any listed deck) |

Husker Knight (id 39, 0/0 base, "+1 ATK and +2 DEF for each Cornfield Landscape you control") is the one that matters: it is in the official-label Jake (duel) list x2 and `parseCard` refuses DEF 0. Same for the Baby King pieces (ks3, ids 983-986, not in any listed deck).

## 4. Unsupported cards used by full-list decks (rules text)

Status as flagged by the engine (`Unsupported`, or `NON_PLAYABLE_TYPE` for Teamwork). `reason` = first sentence `compileAbility` could not parse (omitted when it is the whole text). Heroes of the 22 decks are listed too.

| id | name | type / landscape | used by (copies) | rules text | reason |
|---|---|---|---|---|---|
| 22 | Finn | Hero / - | finn xhero | Creatures you control with no damage on them have "FLOOP >>> Deal 1 damage to target Creature." | (whole text) |
| 23 | Jake | Hero / - | jake_duel xhero | Creatures on facedown Landscapes you control have +2 ATK. | (whole text) |
| 24 | Ancient Scholar | Creature / BluePlains | finn x2 | FLOOP >>> Return a random Rainbow card from your discard pile to your hand. If you control a Building in this Lane, gain 1 action. | FLOOP >>> Return a random Rainbow card from your discard pile to your hand |
| 25 | Archer Dan | Creature / Cornfield | jake_duel x1 | FLOOP >>> Destroy target Building in Archer Dan's Lane. | FLOOP >>> Destroy target Building in SELF's Lane |
| 26 | Big Foot | Creature / Rainbow | jake_duel x2 | FLOOP >>> Flip target facedown Landscape you control face up. | FLOOP >>> Flip target facedown Landscape you control face up |
| 27 | Cool Dog | Creature / BluePlains | finn x2 | Your Creatures on adjacent Lanes may not be attacked. | Your Creatures on adjacent Lanes may not be attacked |
| 28 | Corn Dog | Creature / Cornfield | jake_duel x1 | Corn Dog has +1 DEF for each Cornfield Landscape you control. If you control 3 or fewer Cornfield Landscapes, Corn Dog has +1 ATK. | If you control 3 or fewer Cornfield Landscapes, SELF has +1 ATK |
| 30 | Corn Ronin | Creature / Cornfield | jake_duel x2 | +1 ATK for each adjacent Cornfield Landscape. | +1 ATK for each adjacent Cornfield Landscape |
| 31 | Cornataur | Creature / Cornfield | jake_duel x2 | When Cornataur enters play, deal 1 damage to your opponent for each Cornfield Landscape you control. | When SELF enters play, deal 1 damage to your opponent for each Cornfield Landscape you control |
| 32 | Dragon Claw | Creature / BluePlains | finn x2 | FLOOP >>> Move one of your Creatures to an empty Lane. | FLOOP >>> Move one of your Creatures to an empty Lane |
| 36 | Field Reaper | Creature / Cornfield | jake_duel x1 | To play this card, you must discard a card. When Field Reaper enters play, move target Creature in this Lane to an adjacent empty Lane you control. | To play this card, you must discard a card |
| 38 | Heavenly Gazer | Creature / BluePlains | finn x1 | FLOOP >>> Put a Spell from your discard pile on top of your deck. | FLOOP >>> Put a Spell from your discard pile on top of your deck |
| 40 | Husker Worm | Creature / Cornfield | jake_duel x2 | When Husker Worm enters play, flip one of your Cornfield Landscapes face down. | When SELF enters play, flip one of your Cornfield Landscapes face down |
| 41 | Legion of Earlings | Creature / Cornfield | jake_duel x2 | When Legion of Earlings enters play, you may return target Creature in this Lane to its owner's hand. | When SELF enters play, you may return target Creature in this Lane to its owner's hand |
| 43 | Patchy the Pumpkin | Creature / Cornfield | jake_duel x2 | FLOOP >>> Deal 1 damage to target Creature. Do this once for each Cornfield Landscape you control. (May only target each Creature once.) | Do this once for each Cornfield Landscape you control |
| 45 | Psionic Architect | Creature / BluePlains | finn x2 | When Psionic Architect enters play, you may ready one of your Flooped Creatures. | When SELF enters play, you may ready one of your Flooped Creatures |
| 46 | Punk Cat | Creature / BluePlains | finn x2 | Each Creature that changed Lanes this turn has +2 ATK. | Each Creature that changed Lanes this turn has +2 ATK |
| 48 | The Pig | Creature / Rainbow | finn x2 | FLOOP >>> Flip target Cornfield Landscape in this Lane face down. | FLOOP >>> Flip target Cornfield Landscape in this Lane face down |
| 49 | Travelin' Farmer | Creature / Cornfield | jake_duel x2 | When Travelin' Farmer leaves play, deal 1 damage to your opponent for each card in their hand. | When SELF leaves play, deal 1 damage to your opponent for each card in their hand |
| 50 | Uni-Knight | Creature / BluePlains | finn x1 | Pay 1 action >>> Target Creature in this Lane has -10 ATK this turn. | Pay 1 action >>> Target Creature in this Lane has -10 ATK this turn |
| 53 | Woadic Marauder | Creature / BluePlains | finn x2 | When Woadic Marauder changes Lanes during a turn, draw a card. | When SELF changes Lanes during a turn, draw a card |
| 57 | Cross Pollination | Spell / Rainbow | jake_duel x1 | Each of your Cornfield Creatures has +1 ATK this turn for each different Landscape type you control. | (whole text) |
| 60 | Reclaim Landscape | Spell / Rainbow | jake_duel x2 | You may flip one of your Landscapes face up, and you may move one of your Buildings to any of your Lanes without one. | (whole text) |
| 61 | Teleport | Spell / Rainbow | finn x2, jake_duel x2, lady_rainicorn x2 | Move one of your Creatures to one of your empty Landscapes. | (whole text) |
| 62 | Woad Blood | Spell / Rainbow | finn x1 | Each Creature that changed Lanes this turn has +2 ATK. | (whole text) |
| 66 | Schoolhouse | Building / BluePlains | finn x1 | FLOOP >>> Your Creature in this Lane loses all abilities and gains the Floop ability of a random Creature (with a Floop ability) in your discard pile until end of turn. | FLOOP >>> Your Creature in this Lane loses all abilities and gains the Floop ability of a random Creature (with a Floop ability) in your discard pile until end of turn |
| 67 | Silo of Truth | Building / Cornfield | jake_duel x1 | Pay 2 actions >>> Steal a random card from your opponent's hand and play it at no cost. | Pay 2 actions >>> Steal a random card from your opponent's hand and play it at no cost |
| 68 | Woad Mobile Home | Building / BluePlains | finn x2 | FLOOP >>> Move a Creature in an adjacent Lane to this Lane (if empty). | FLOOP >>> Move a Creature in an adjacent Lane to this Lane (if empty) |
| 69 | BMO | Hero / - | bmo xhero | Discard a card from your hand >>> Deal 1 damage to target Creature. | (whole text) |
| 70 | Lady Rainicorn | Hero / - | lady_rainicorn xhero | If you return 2 or more Creatures to your hand from play or your discard pile during your turn, heal 2 HP. | (whole text) |
| 71 | Beach Mummy | Creature / SandyLands | lady_rainicorn x2 | FLOOP >>> Return a Creature in an adjacent Lane to its owner's hand. | FLOOP >>> Return a Creature in an adjacent Lane to its owner's hand |
| 73 | Chest Burster | Creature / UselessSwamp | bmo x2 | At the start of your turn, deal 3 damage to each opponent who has no cards in hand. | At the start of your turn, deal 3 damage to each opponent who has no cards in hand |
| 75 | Dr. Death | Creature / UselessSwamp | bmo x1 | FLOOP and destroy a Creature you control >>> Destroy target opposing Creature in this Lane. | FLOOP and destroy a Creature you control >>> Destroy target opposing Creature in this Lane |
| 76 | Extraordinary Spider | Creature / UselessSwamp | bmo x2 | At the start of your turn, deal 1 damage to target opponent for every 5 cards in your discard pile. | At the start of your turn, deal 1 damage to target opponent for every 5 cards in your discard pile |
| 78 | Gray Eyebat | Creature / UselessSwamp | bmo x2 | Pay 1 action >>> Return a random Useless Swamp Creature from your discard pile to your hand. | Pay 1 action >>> Return a random Useless Swamp Creature from your discard pile to your hand |
| 80 | Green Mermaid | Creature / UselessSwamp | bmo x2 | Destroy Green Mermaid >>> Deal 1 damage to each opposing Creature. | Destroy SELF >>> Deal 1 damage to each opposing Creature |
| 81 | Green Merman | Creature / UselessSwamp | bmo x1 | FLOOP >>> Put the top card of your deck into your discard pile. Deal damage to each opposing Creature equal to the discarded card's action cost. | FLOOP >>> Put the top card of your deck into your discard pile |
| 82 | Hot Eyebat | Creature / UselessSwamp | bmo x2 | Play Hot Eyebat only if you have 10 or more cards in your discard pile. | Play SELF only if you have 10 or more cards in your discard pile |
| 83 | Immortal Maize Walker | Creature / UselessSwamp | bmo x2 | While Immortal Maize Walker is on a Cornfield Landscape, its ATK value is tripled. | While SELF is on a Cornfield Landscape, its ATK value is tripled |
| 84 | Lost Golem | Creature / SandyLands | lady_rainicorn x1 | Lost Golem costs 1 less to play for each other Creature you have played this turn. | SELF costs 1 less to play for each other Creature you have played this turn |
| 85 | Mace Stump | Creature / UselessSwamp | bmo x2 | Destroy Mace Stump >>> Target opponent discards a card for every 5 cards in your discard pile. | Destroy SELF >>> Target opponent discards a card for every 5 cards in your discard pile |
| 87 | Ms. Mummy | Creature / Rainbow | lady_rainicorn x1 | At the start of your turn, you may return Ms. Mummy to its owner's hand. If you do, target SandyLands Creature you control gains 1 DEF. | At the start of your turn, you may return SELF to its owner's hand |
| 88 | Peach Djinni | Creature / Rainbow | lady_rainicorn x2 | When a SandyLands Creature enters play under your control, Peach Djinni has +1 ATK this turn. | When a SandyLands Creature enters play under your control, SELF has +1 ATK this turn |
| 89 | Red Eyeling | Creature / UselessSwamp | bmo x2 | FLOOP >>> Return a card with cost 0 from your discard pile to your hand. | FLOOP >>> Return a card with cost 0 from your discard pile to your hand |
| 91 | Sand Eyebat | Creature / SandyLands | lady_rainicorn x2 | When another Creature enters play under your control, Sand Eyebat gains 1 DEF. | When another Creature enters play under your control, SELF gains 1 DEF |
| 93 | Sandhorn Devil | Creature / SandyLands | lady_rainicorn x2 | When Sandhorn Devil enters play, deal 1 damage to every Creature in play (including your own). | When SELF enters play, deal 1 damage to every Creature in play (including your own) |
| 94 | Sandsnake | Creature / SandyLands | lady_rainicorn x2 | When Sandsnake enters play, deal 4 damage to target opposing Creature in this Lane. | When SELF enters play, deal 4 damage to target opposing Creature in this Lane |
| 95 | SandWitch | Creature / SandyLands | lady_rainicorn x2 | When SandWitch or another Creature enters play under your control, deal 1 damage to your opponent. | When SELF or another Creature enters play under your control, deal 1 damage to your opponent |
| 96 | Shark | Creature / SandyLands | lady_rainicorn x2 | When a SandyLands Creature enters play during your turn (including Shark), it has +1 ATK this turn. | When a SandyLands Creature enters play during your turn (including SELF), it has +1 ATK this turn |
| 97 | Teeth Leaf | Creature / UselessSwamp | bmo x1 | If you have 10 or more cards in your discard pile, pay 2 fewer Actions to play Teeth Leaf. | If you have 10 or more cards in your discard pile, pay 2 fewer Actions to play SELF |
| 98 | The Mariachi | Creature / SandyLands | lady_rainicorn x2 | FLOOP >>> Deal 1 damage to target Creature for each Creature that entered play this turn. | FLOOP >>> Deal 1 damage to target Creature for each Creature that entered play this turn |
| 99 | Tree of Undeath | Creature / UselessSwamp | bmo x1 | FLOOP >>> Return a random Creature from your discard pile to your hand. | FLOOP >>> Return a random Creature from your discard pile to your hand |
| 100 | Wall of Sand | Creature / SandyLands | lady_rainicorn x2 | If one or more other SandyLands Creatures enter play during your turn, Wall of Sand has +2 ATK this turn. | If one or more other SandyLands Creatures enter play during your turn, SELF has +2 ATK this turn |
| 101 | Wandering Bald Man | Creature / Rainbow | bmo x2 | At the start of your turn, put the top card of your deck into your discard pile. | At the start of your turn, put the top card of your deck into your discard pile |
| 102 | Abraca Amadeus | Spell / UselessSwamp | bmo x1 | Target opponent discards a card from their hand for every 5 cards in your discard pile. | (whole text) |
| 103 | Bone Wand | Spell / Rainbow | bmo x2 | Play only if you control a Useless Swamp Creature. Target opponent discards a card from their hand. | (whole text) |
| 104 | Magic Ring Ding | Spell / UselessSwamp | bmo x2 | Each of your Creatures has +1 ATK this turn for every 5 cards in your discard pile. | (whole text) |
| 105 | Ogre Gas | Spell / Rainbow | bmo x2 | Reveal the top 3 cards of your deck. Put one of them on the bottom of your deck and discard the rest. | (whole text) |
| 106 | Snake Eye Ring | Spell / Rainbow | bmo x2 | Return a random Useless Swamp Creature from your discard pile to your hand. | (whole text) |
| 108 | Unempty Coffin | Spell / Rainbow | lady_rainicorn x2 | Reduce the cost of the next Creature you play this turn by 2 actions. | (whole text) |
| 109 | ZaZo's Magic Seeds | Spell / Rainbow | lady_rainicorn x2 | Target SandyLands Creature has +2 ATK for each Creature that entered play into an adjacent Lane this turn. | (whole text) |
| 110 | Palace of Bone | Building / UselessSwamp | bmo x1 | Opposing Creatures in this Lane do not trigger entering or leaving play effects. | Opposing Creatures in this Lane do not trigger entering or leaving play effects |
| 111 | Sand Sphinx | Building / SandyLands | lady_rainicorn x2 | FLOOP >>> Return a Creature you control in this Lane to its owner's hand. | FLOOP >>> Return a Creature you control in this Lane to its owner's hand |
| 112 | Spirit Tower | Building / UselessSwamp | bmo x1 | FLOOP and pay 1 action >>> If you control no Creatures in this Lane, move target Creature in this Lane to your side and ready it. At end of turn, return it to its owner's side. | FLOOP and pay 1 action >>> If you control no Creatures in this Lane, move target Creature in this Lane to your side and ready it |
| 162 | Ice King | Hero / - | ice_king xhero | The first time one of your Creatures attacks your opponent during your turn, it has +1 ATK. | (whole text) |
| 163 | Marceline | Hero / - | marceline xhero | Your Creatures with 5 or more damage on them have +1 ATK. | (whole text) |
| 165 | Ban-She Princess | Creature / UselessSwamp | marceline x2 | When Ban-She Princess enters play, you may remove a token from an adjacent Landscape. | When SELF enters play, you may remove a token from an adjacent Landscape |
| 166 | Ban-She Queen | Creature / UselessSwamp | marceline x1 | When Ban-She Queen enters play, you may remove a token from an adjacent Landscape. | When SELF enters play, you may remove a token from an adjacent Landscape |
| 167 | Boarder Collie | Creature / IcyLands | ice_king x1 | FLOOP >>> Move Boarder Collie to any of your empty Landscapes. If either Landscape in that Lane is frozen, gain 1 action. | FLOOP >>> Move SELF to any of your empty Landscapes |
| 168 | Bog Ban-She Angel | Creature / UselessSwamp | marceline x1 | Pay 1 action >>> Move all damage on this Creature to target Creature. | Pay 1 action >>> Move all damage on this Creature to target Creature |
| 169 | Bog Bum | Creature / UselessSwamp | marceline x2 | If Bog Bum leaves play while ready, each opponent discards a random card. | If SELF leaves play while ready, each opponent discards a random card |
| 170 | Bog Frog Bomb | Creature / UselessSwamp | marceline x1 | If Bog Frog Bomb leaves play while ready, deal 2 damage to each opposing Creature. | If SELF leaves play while ready, deal 2 damage to each opposing Creature |
| 172 | Cottonpult | Creature / NiceLands | marceline x2 | FLOOP >>> Deal 1 damage to target Creature. If Cottonpult has 5 or more damage on it, ready it and heal 1 damage. | If SELF has 5 or more damage on it, ready it and heal 1 damage |
| 173 | Dr. Stuffenstein | Creature / NiceLands | marceline x2 | FLOOP >>> Heal 2 damage from a Creature on an adjacent Landscape. If Dr. Stuffenstein has 5 or more damage on it, heal 2 damage from each of your Creatures instead. | FLOOP >>> Heal 2 damage from a Creature on an adjacent Landscape |
| 174 | Emperor Penguin | Creature / IcyLands | ice_king x2 | Creatures on frozen Landscapes have -1 ATK. | Creatures on frozen Landscapes have -1 ATK |
| 175 | Fly Swatter | Creature / UselessSwamp | marceline x2 | FLOOP >>> Each opponent discards a card with cost O or reveals a hand with none. | FLOOP >>> Each opponent discards a card with cost O or reveals a hand with none |
| 176 | Frost Dragon | Creature / IcyLands | ice_king x2 | Pay 1 action >>> Freeze a Landscape in this Lane. | Pay 1 action >>> Freeze a Landscape in this Lane |
| 177 | Frozen Fish | Creature / IcyLands | ice_king x2 | When Frozen Fish deals damage to a Creature, you may freeze a Landscape in this Lane. | When SELF deals damage to a Creature, you may freeze a Landscape in this Lane |
| 181 | Icemeister | Creature / IcyLands | ice_king x2 | At the start of your turn, deal 1 damage to each Creature on a frozen Landscape. | At the start of your turn, deal 1 damage to each Creature on a frozen Landscape |
| 182 | Man-Witch | Creature / UselessSwamp | marceline x2 | When an opponent discards a card, deal 1 damage to them. | When an opponent discards a card, deal 1 damage to them |
| 183 | Music Mallard | Creature / NiceLands | marceline x2 | FLOOP >>> Draw a card. If Music Mallard has 5 or more damage on it, draw an additional card. | If SELF has 5 or more damage on it, draw an additional card |
| 185 | Reign Deer | Creature / IcyLands | ice_king x2 | FLOOP >>> Draw a card for each frozen Landscape. | FLOOP >>> Draw a card for each frozen Landscape |
| 186 | Slay Rider | Creature / IcyLands | ice_king x2 | FLOOP >>> Deal 3 damage to target Creature on a frozen Landscape. | FLOOP >>> Deal 3 damage to target Creature on a frozen Landscape |
| 187 | Snow Angel | Creature / IcyLands | ice_king x1 | FLOOP >>> Heal 1 damage from each of your Creatures for each frozen Landscape. | FLOOP >>> Heal 1 damage from each of your Creatures for each frozen Landscape |
| 188 | Snow Bunny | Creature / IcyLands | ice_king x2 | Destroy Snow Bunny >>> Freeze target Landscape. | Destroy SELF >>> Freeze target Landscape |
| 191 | Sprucy Lucy | Creature / IcyLands | ice_king x1 | +1 ATK for each frozen Landscape. | +1 ATK for each frozen Landscape |
| 192 | Unicyclops | Creature / UselessSwamp | marceline x2 | At the start of your turn, each player draws a card and then discards a card. | At the start of your turn, each player draws a card and then discards a card |
| 193 | Black Hole Pendant | Spell / Rainbow | marceline x2 | Target Creature has +X ATK this turn, where X is the number of different Landscape types your opponent controls. | (whole text) |
| 194 | Blood Bath | Spell / UselessSwamp | marceline x2 | Target opponent may discard a card with cost 2 or greater. If they do not, deal 5 damage to them. | (whole text) |
| 195 | Blood Transfusion | Spell / Rainbow | marceline x1 | Remove a card in any player's discard pile from the game. Heal target Creature X damage, where X is the cost of the removed card. | (whole text) |
| 196 | Bums Away! | Spell / UselessSwamp | marceline x2 | Target opponent may discard a card. If they do not, deal 2 damage to each of their Creatures. | (whole text) |
| 197 | Freeze Ray | Spell / IcyLands | ice_king x2 | Freeze target Landscape, then draw a card. | (whole text) |
| 198 | Freezing Point | Spell / IcyLands | ice_king x2 | Freeze each of your opponent's Landscapes. | (whole text) |
| 199 | Frosty Frolic | Spell / IcyLands | ice_king x2 | Target player discards 1 card from their hand for each frozen Landscape they control. | (whole text) |
| 200 | Frozen Heart | Spell / Rainbow | ice_king x2 | Deal 1 damage to target Creature. If that Creature is on a frozen Landscape, deal 3 damage instead. | (whole text) |
| 201 | Pentaid | Spell / NiceLands | marceline x2 | Heal exactly 5 damage from target Creature you control (no more and no less). | (whole text) |
| 202 | Snow Way | Spell / IcyLands | ice_king x1 | Freeze 2 target Landscapes. | (whole text) |
| 203 | Auto-Plucker | Building / NiceLands | marceline x1 | FLOOP >>> Heal or deal 1 damage to your Creature in this Lane. | FLOOP >>> Heal or deal 1 damage to your Creature in this Lane |
| 204 | Cardboard Mansion | Building / UselessSwamp | marceline x1 | Cardboard Mansion costs 1 less to play for every 5 cards in your discard pile. FLOOP >>> Gain 1 action. | SELF costs 1 less to play for every 5 cards in your discard pile |
| 205 | Crystal Palace | Building / IcyLands | ice_king x1 | When a Landscape in this Lane becomes frozen, deal 2 damage to target Creature. | When a Landscape in this Lane becomes frozen, deal 2 damage to target Creature |
| 206 | Funeral Home | Building / UselessSwamp | marceline x1 | When an opponent discards a card, your Creature in this Lane has +1 ATK until end of turn. | When an opponent discards a card, your Creature in this Lane has +1 ATK until end of turn |
| 207 | Ice-olation Cell | Building / IcyLands | ice_king x1 | Creatures on frozen Landscapes in this Lane cannot attack or use abilities. | Creatures on frozen Landscapes in this Lane cannot attack or use abilities |
| 208 | Snow Business | Building / IcyLands | ice_king x1 | Pay 1 action >>> Freeze target Landscape in this Lane. | Pay 1 action >>> Freeze target Landscape in this Lane |
| 209 | The Big Hen House | Building / NiceLands | marceline x1 | At the start of your turn, deal 1 or 2 damage to your Creature in this Lane, then you heal 1 HP (Max 25). | At the start of your turn, deal 1 or 2 damage to your Creature in this Lane, then you heal 1 HP (Max 25) |
| 210 | Lemongrab | Hero / - | lemongrab xhero | At the start of your Fight Phase, gain 1 HP if you have 1 or more empty Landscapes. (Can't go over 25.) | At the start of your Fight Phase, gain 1 HP if you have 1 or more empty Landscapes. |
| 211 | Gunter | Hero / - | gunter xhero | Creatures you control on Landscapes with frozen tokens have +1 ATK. | (whole text) |
| 216 | Mantle Masher | Creature / Cornfield | lemongrab x2 | When Mantle Masher enters play, flip a Landscape in this Lane face down. When Mantle Masher leaves play. flip it face up. | When SELF enters play, flip a Landscape in this Lane face down |
| 217 | Rock 'n Roller | Creature / Cornfield | lemongrab x2 | When Rock 'n Roller enters play, flip a Landscape in this Lane face down. When Rock 'n Roller leaves play, flip it face up. | When SELF enters play, flip a Landscape in this Lane face down |
| 218 | Quake Maker | Creature / Cornfield | lemongrab x2 | +2 ATK for each facedown Landscape in play. | +2 ATK for each facedown Landscape in play |
| 219 | Earth Mover | Creature / Cornfield | lemongrab x1 | +2 ATK for each facedown Landscape in play. | +2 ATK for each facedown Landscape in play |
| 220 | Carmel Camel | Creature / SandyLands | lemongrab x1 | When a Creature you own leaves play, you may put it underneath this card instead. +1 ATK and +1 DEF for each card under this. When this card leaves play, discard all cards under it. | When a Creature you own leaves play, you may put it underneath this card instead |
| 221 | Ska-pion | Creature / SandyLands | lemongrab x2 | Ska-pion costs 1 less to play while an opponent controls a Creature you own. | SELF costs 1 less to play while an opponent controls a Creature you own |
| 222 | Sandmagus | Creature / SandyLands | lemongrab x1 | At the start of your turn, you may return Sandmagus to its owner's hand. If you do, each other Creature you control has +1 ATK this turn. | At the start of your turn, you may return SELF to its owner's hand |
| 223 | Grand Mummy | Creature / SandyLands | lemongrab x1 | At the start of your turn, you may return Grand Mummy to its owner's hand. If you do, draw 2 cards. | At the start of your turn, you may return SELF to its owner's hand |
| 224 | Static Parrotrooper | Creature / Rainbow | lemongrab x2 | When Static Parrotrooper enters play, move it to any empty Landscape. It cannot be replaced. At the start of your turn, lose 1 hit point. | When SELF enters play, move it to any empty Landscape |
| 225 | Jinxed Parrotrooper | Creature / Rainbow | lemongrab x2 | When Jinxed Parrotrooper enters play, move it to any empty Landscape. It cannot be replaced. At the start of your turn, discard a card. | When SELF enters play, move it to any empty Landscape |
| 227 | Snow Baller | Creature / IcyLands | gunter x2 | Remove a frozen token from Snow Baller's Landscape >>> Deal 3 damage to target Creature. | Remove a frozen token from SELF's Landscape >>> Deal 3 damage to target Creature |
| 228 | Frosted Snowwoman | Creature / IcyLands | gunter x1 | When Frosted Snowwoman enters play, freeze both Landscapes in its Lane. | When SELF enters play, freeze both Landscapes in its Lane |
| 229 | The Cooler | Creature / IcyLands | gunter x1 | When The Cooler leaves play. freeze its Landscape. | When SELF leaves play |
| 230 | Glacier Racer | Creature / IcyLands | gunter x1 | +4 ATK if both Landscapes in this Lane are frozen. | +4 ATK if both Landscapes in this Lane are frozen |
| 231 | Frosted Deanimator | Creature / IcyLands | gunter x2 | Frosted Deanimator may be played onto a frozen Landscape. | SELF may be played onto a frozen Landscape |
| 232 | Icy Infiltrator | Creature / Rainbow | gunter x2, grand_prix x1, moniker x1 | When Icy Infiltrator enters play, freeze its Landscape. | When SELF enters play, freeze its Landscape |
| 233 | Icy Commando | Creature / IcyLands | gunter x2 | +1 ATK for each frozen Landscape. | +1 ATK for each frozen Landscape |
| 234 | Icy Intruder | Creature / IcyLands | gunter x2 | FLOOP and pay 1 action >>> Freeze target Landscape. | FLOOP and pay 1 action >>> Freeze target Landscape |
| 235 | Industrial Assassin | Creature / BluePlains | gunter x2 | FLOOP and destroy one of your Creatures >>> Draw a card. | FLOOP and destroy one of your Creatures >>> Draw a card |
| 236 | Tired Wombat | Creature / BluePlains | gunter x2 | At the start of your turn, move Tired Wombat to an empty Landscape you control. If you cannot, move it to an opponent's empty Landscape. | At the start of your turn, move SELF to an empty Landscape you control |
| 237 | Fatigued Librarian | Creature / BluePlains | gunter x2 | Fatigued Librarian enters play exhausted and does not ready at the start of your turn. Whenever Fatigued Librarian changes Lanes, ready it. | SELF enters play exhausted and does not ready at the start of your turn |
| 238 | Woadic Ring Leader | Creature / BluePlains | gunter x2 | At the start of your turn, move Woadic Ring Leader to an empty Landscape you control. If you cannot, destroy it. | At the start of your turn, move SELF to an empty Landscape you control |
| 239 | Weakened Warrior | Creature / BluePlains | gunter x2 | Weakened Warrior enters play exhausted and does not ready at the start of your turn. Whenever Weakened Warrior changes Lanes, ready it. | SELF enters play exhausted and does not ready at the start of your turn |
| 240 | Drained Cleric | Creature / BluePlains | gunter x2 | At the start of your turn, move Drained Cleric to an empty Landscape you control. If you cannot, discard a card. | At the start of your turn, move SELF to an empty Landscape you control |
| 241 | Dragoon Parrotrooper | Creature / Rainbow | lemongrab x1 | When Dragoon Parrotrooper enters play, move it to an empty Landscape. It cannot be replaced. Ajacent Creatures have -1 ATK. | When SELF enters play, move it to an empty Landscape |
| 242 | Husky Parrotrooper | Creature / Rainbow | lemongrab x1 | When Husky Parrotrooper enters play, move it to any empty Landscape, then flip that Landscape face down. When Husky Parrotrooper leaves play, flip it face up. | When SELF enters play, move it to any empty Landscape, then flip that Landscape face down |
| 243 | TNTimmy | Creature / Rainbow | lemongrab x2 | When TNTimmy leaves play, deal 1 damage to each opposing Creature. | When SELF leaves play, deal 1 damage to each opposing Creature |
| 244 | Rock Out! | Spell / Rainbow | lemongrab x2 | Flip target Landscape face down until the start of your next turn. | (whole text) |
| 245 | Amaizing Avalanche | Spell / Cornfield | lemongrab x1 | Each of your Creatures has +1 ATK this turn for each facedown Landscape in play. | (whole text) |
| 248 | Quick Pick Me Up | Spell / SandyLands | lemongrab x1 | Return target Creature you control to its owner's hand. Gain actions equal to its cost. | (whole text) |
| 249 | Snowblower | Spell / IcyLands | gunter x2 | Choose a Lane and freeze both of its Landscapes. | (whole text) |
| 250 | Snowvalanche | Spell / Rainbow | gunter x2 | Deal 2 damage to each opposing Creature on a frozen Landscape. | (whole text) |
| 253 | Tapped Out | Spell / BluePlains | gunter x2 | This turn, target Creature you control has +2 ATK for each of your exhausted Creatures (at the time you play this). | (whole text) |
| 254 | Magenapping | Spell / BluePlains | gunter x1 | Move target Creature to target empty Landscape you control. You cannot play this if you control more than 1 Creature or have more than 15 hit points. | (whole text) |
| 255 | Free Fall | Spell / SandyLands | lemongrab x2 | Each of your Creatures has +1 ATK for each Creature that entered play this turn. | (whole text) |
| 256 | Cute Overload | Spell / Rainbow | gunter x1 | Destroy any number of your Creatures. Draw a card for each Creature destroyed this way. | (whole text) |
| 257 | Sinkhole | Building / Cornfield | lemongrab x1 | FLOOP and discard a card >>> Flip target Landscape in this Lane face down until the start of your next turn. | FLOOP and discard a card >>> Flip target Landscape in this Lane face down until the start of your next turn |
| 258 | Silo of Freedom | Building / Cornfield | lemongrab x1 | Discard a card >>> Your Landscape in this Lane loses its type and becomes the type of your choice (except face down) until the start of your next turn. | Discard a card >>> Your Landscape in this Lane loses its type and becomes the type of your choice (except face down) until the start of your next turn |
| 260 | Floating Ice Palace | Building / IcyLands | gunter x1 | Your Creature in this Lane has +1 ATK during your turn for each frozen Landscape. | Your Creature in this Lane has +1 ATK during your turn for each frozen Landscape |
| 261 | Snow Training Camp | Building / Rainbow | gunter x1 | FLOOP >>> Freeze both Landscapes in this Lane. May only be used if no frozen tokens are in play. | FLOOP >>> Freeze both Landscapes in this Lane |
| 262 | Fancy Spa | Building / BluePlains | gunter x1 | At the start of your Fight Phase, if you control an exhausted Creature in this Lane, draw a card. | At the start of your Fight Phase, if you control an exhausted Creature in this Lane, draw a card |
| 263 | Weary Trading Post | Building / Rainbow | gunter x1 | FLOOP >>> Move an exhausted Creature you control to the Landscape in this Lane (if empty). | FLOOP >>> Move an exhausted Creature you control to the Landscape in this Lane (if empty) |
| 264 | Lunchpad | Building / SandyLands | lemongrab x1 | FLOOP >>> Draw a card for each Creature that entered play onto your Landscape in this Lane this turn. | FLOOP >>> Draw a card for each Creature that entered play onto your Landscape in this Lane this turn |
| 265 | Fionna | Hero / - | fionna xhero | While you control only one Landscape type, your Rainbow Creatures have +1 ATK. | (whole text) |
| 266 | Cake | Hero / - | cake xhero | Each time you play a Building, heal 2 damage from each of your Creatures in a Lane with a Building you control. | (whole text) |
| 267 | The Dog | Creature / Rainbow | fionna x2 | FLOOP >>> Opposing Buildings in this Lane lose all abilities while The Dog is Flooped. | FLOOP >>> Opposing Buildings in this Lane lose all abilities while SELF is Flooped |
| 268 | Lonely Panda | Creature / BluePlains | fionna x2 | If you do not control any other Creatures when Lonely Panda enters play, draw a card. | If you do not control any other Creatures when SELF enters play, draw a card |
| 269 | Infant Scholar | Creature / BluePlains | fionna x2 | +3 ATK if you played one or more Rainbow cards this turn. | +3 ATK if you played one or more Rainbow cards this turn |
| 270 | Tiny Elephant | Creature / BluePlains | fionna x2 | While in play, Tiny Elephant is both a Blue Plains and a Rainbow Creature. | While in play, SELF is both a Blue Plains and a Rainbow Creature |
| 272 | Psionic Swashbuckler | Creature / BluePlains | fionna x2 | When Psionic Swashbuckler enters play, you may deal 3 damage to target Flooped Creature. | When SELF enters play, you may deal 3 damage to target Flooped Creature |
| 273 | Business Dog | Creature / BluePlains | fionna x1 | +2 ATK for each card you have played with "Dog" or "Puppy" in its title this turn. | +2 ATK for each card you have played with "Dog" or "Puppy" in its title this turn |
| 274 | Fiddling Ferret | Creature / BluePlains | fionna x1 | FLOOP >>> Draw a card, then discard a card. If you discard a Rainbow card this way, gain 1 action. | If you discard a Rainbow card this way, gain 1 action |
| 275 | Woadic Weirdo | Creature / BluePlains | fionna x2 | FLOOP >>> Reveal a card from your hand. That card becomes a Rainbow card until the end of your turn. (It has no Landscape type.) | FLOOP >>> Reveal a card from your hand |
| 276 | Vampire Lord | Creature / Rainbow | fionna x1 | When Vampire Lord deals damage, it heals an equal amount of damage. | When SELF deals damage, it heals an equal amount of damage |
| 277 | Emboldened Retriever | Creature / BluePlains | fionna x2 | Each time Emboldened Retriever attacks, you may draw a card. | Each time SELF attacks, you may draw a card |
| 279 | Impossible Possum | Creature / BluePlains | fionna x2 | When this goes into your discard pile, you may discard a card to return Impossible Possum to your hand. | When this goes into your discard pile, you may discard a card to return SELF to your hand |
| 280 | Woadic Enchantress | Creature / BluePlains | fionna x2 | Creatures in this Land cannot use Floop abilities. | Creatures in this Land cannot use Floop abilities |
| 281 | Lumbercaddy | Creature / Cornfield | cake x2 | FLOOP >>> Move target Building you control to any Lane without one. | FLOOP >>> Move target Building you control to any Lane without one |
| 282 | Helping Hand | Creature / Rainbow | cake x2 | FLOOP >>> Return a Building from your discard pile to your hand. | FLOOP >>> Return a Building from your discard pile to your hand |
| 285 | Burly Lumberjack | Creature / Cornfield | cake x2 | You may play additional Buildings in this Lane. | You may play additional Buildings in this Lane |
| 287 | Mr. Slicer | Creature / Cornfield | cake x1 | FLOOP >>> Deal 2 damage to target opposing Creature in this Lane. | FLOOP >>> Deal 2 damage to target opposing Creature in this Lane |
| 290 | Tough Lumberjill | Creature / Cornfield | cake x2 | When Tough Lumberjill enters play. deal 1 damage to your opponent for each Building you control. | When SELF enters play |
| 291 | Archer Danica | Creature / Cornfield | cake x1 | FLOOP and destroy a Building you control >>> Deal 3 damage to each opposing Creature. | FLOOP and destroy a Building you control >>> Deal 3 damage to each opposing Creature |
| 292 | Pied Piper | Creature / Cornfield | cake x2 | When Pied Piper attacks an opposing Creature, you may have a Flooped Creature you control attack it instead. | When SELF attacks an opposing Creature, you may have a Flooped Creature you control attack it instead |
| 297 | Friendship Bracelet | Spell / Rainbow | fionna x2 | Swap any amount of damage between two of your Creatures. | (whole text) |
| 298 | Singing Sword | Spell / Rainbow | fionna x2 | Target Creature has +1 ATK for every 2 cards you have drawn this turn. | (whole text) |
| 299 | Sword Bouquet | Spell / Rainbow | fionna x2 | Deal 1 damage to target Creature for every card you have drawn this turn. | (whole text) |
| 302 | Puppy Parade | Spell / BluePlains | fionna x1 | Heal 2 damage from each of your Creatures. Your Creatures lose their Landscape type and become Rainbow Creatures this turn. | (whole text) |
| 304 | Furious Furor | Spell / Cornfield | cake x2 | Target Creature has +2 ATK this turn for each Flooped Creature you control. | (whole text) |
| 305 | Log Rhythm | Spell / Cornfield | cake x2 | Each of your Creatures in a Lane with a Building you control has +2 ATK this turn. | (whole text) |
| 306 | Harvest Moon | Spell / Cornfield | cake x1 | Put a Building from your discard pile into play. | (whole text) |
| 307 | Deforestation | Spell / Cornfield | cake x1 | To play this card, you must exhaust one of your Creatures. Search your deck for a Building and put it into play. Then shuffle your deck. | (whole text) |
| 308 | Charming City | Building / BluePlains | fionna x1 | All Creatures in this Lane lose their Landscape type and become Rainbow Creatures. | All Creatures in this Lane lose their Landscape type and become Rainbow Creatures |
| 309 | Learning Center | Building / BluePlains | fionna x1 | Learning Center gains the game text of Buildings you control in adjacent Lanes (but not their names). | SELF gains the game text of Buildings you control in adjacent Lanes (but not their names) |
| 310 | Blood Castle | Building / Rainbow | cake x2 | Each time an opposing Creature in this Lane takes damage, increase the amount by 1. | Each time an opposing Creature in this Lane takes damage, increase the amount by 1 |
| 311 | Farmhouse | Building / Cornfield | cake x1 | Farmhouse counts as an additional Cornfield Landscape you control. | SELF counts as an additional Cornfield Landscape you control |
| 312 | Cabin of Many Woods | Building / Cornfield | cake x1 | Cabin of Many Woods costs 1 less to play for each Flooped Creature you control. Your Creature in this Lane has +5 DEF. | SELF costs 1 less to play for each Flooped Creature you control |
| 313 | Oil Refinery | Building / BluePlains | fionna x2 | Your Creature in this Lane has +2 DEF for each Oil Refinery you control. | Your Creature in this Lane has +2 DEF for each SELF you control |
| 315 | Doubles Jake | Hero / - | jake_doubles xhero | Once during your turn, when a Creature you control damages an opponent, you may deal 1 damage to target Creature in one of your Lanes. | (whole text) |
| 316 | Charlie | Hero / - | charlie xhero | Once during your turn, you may move a Creature you control to an adjacent empty Landscape. | (whole text) |
| 317 | Grand Prix | Hero / - | grand_prix xhero | Once during your turn, you may put a Creature you played this turn back into your hand, then play it for free and put 3 damage on it. | (whole text) |
| 318 | Moniker | Hero / - | moniker xhero | Once during your turn, you may ready a Flooped Creature. | (whole text) |
| 319 | FumiGator | Creature / UselessSwamp | moniker x2 | FLOOP and pay 1 action >>> Deal 1 damage to each opposing Creature. | FLOOP and pay 1 action >>> Deal 1 damage to each opposing Creature |
| 320 | InvestiGator | Creature / UselessSwamp | moniker x1 | FLOOP >>> Reveal the top 3 cards of your deck. Play a revealed teamwork card for free, then discard the other cards. | FLOOP >>> Reveal the top 3 cards of your deck |
| 321 | SubjuGator | Creature / UselessSwamp | moniker x1 | The opposing Creature in this Lane has -1 DEF for every 5 cards in your discard pile. | The opposing Creature in this Lane has -1 DEF for every 5 cards in your discard pile |
| 322 | Granary Weevil | Creature / UselessSwamp | moniker x1 | Destroy Granary Weevil >>> Destroy target opposing Creature in this Lane and any Creature with the same name in play. | Destroy SELF >>> Destroy target opposing Creature in this Lane and any Creature with the same name in play |
| 323 | TailGator | Creature / UselessSwamp | moniker x2 | When TailGator enters play, draw a card for each Creature placed into your discard pile this turn. | When SELF enters play, draw a card for each Creature placed into your discard pile this turn |
| 324 | IrriGator | Creature / UselessSwamp | moniker x2 | While IrriGator is on an Icylands Landscape, it has +2 ATK. | While SELF is on an Icylands Landscape, it has +2 ATK |
| 325 | NaviGator | Creature / UselessSwamp | moniker x2 | Discard a card >>> This turn, NaviGator gets +ATK equal to the cost of the discarded card. (Limit: Once per turn.) | Discard a card >>> This turn, SELF gets +ATK equal to the cost of the discarded card |
| 326 | InstiGator | Creature / UselessSwamp | moniker x1 | When InstiGator enters play, move target opposing Creature into InstiGator's Lane (if empty). | When SELF enters play, move target opposing Creature into SELF's Lane (if empty) |
| 327 | Sailing Sand Crab | Creature / SandyLands | grand_prix x2 | When Sailing Sand Crab enters play, you may play a Creature with cost 1 for free. | When SELF enters play, you may play a Creature with cost 1 for free |
| 328 | Lifeguard Lobster | Creature / SandyLands | grand_prix x2 | Whenever another Creature enters play during your turn, you must heal 1 damage from another Creature. | Whenever another Creature enters play during your turn, you must heal 1 damage from another Creature |
| 329 | Shifty Sand Crab | Creature / SandyLands | grand_prix x2 | Whenever a Creature enters play during your turn, you may swap positions with it and Shifty Sand Crab. | Whenever a Creature enters play during your turn, you may swap positions with it and SELF |
| 330 | Slashy Sand Crab | Creature / SandyLands | grand_prix x1 | Whenever you play a Creature on an adjacent Landscape, Slashy Sand Crab deals 2 damage to the Creature in its Lane. | Whenever you play a Creature on an adjacent Landscape, SELF deals 2 damage to the Creature in its Lane |
| 332 | Repelling Rock Crab | Creature / SandyLands | grand_prix x2 | Whenever Repelling Rock Crab takes damage from a Creature, it deals that much damage to that Creature. | Whenever SELF takes damage from a Creature, it deals that much damage to that Creature |
| 333 | The Cooper | Creature / SandyLands | grand_prix x1 | FLOOP >>> Target Creature gets +ATK this turn equal to the total cost of teamwork cards your team controls. | FLOOP >>> Target Creature gets +ATK this turn equal to the total cost of teamwork cards your team controls |
| 334 | Routing Rock Crab | Creature / SandyLands | grand_prix x1 | Whenever Routing Rock Crab takes damage from a Creature, you may move that Creature to an adjacent empty Landscape. | Whenever SELF takes damage from a Creature, you may move that Creature to an adjacent empty Landscape |
| 336 | The Barrel | Creature / Rainbow | charlie x1 | The Barrel has +1 ATK and +1 DEF for each other The Barrel in play. | SELF has +1 ATK and +1 DEF for each other SELF in play |
| 337 | Aeromancer | Creature / BluePlains | charlie x1 | When Aeromancer enters play, you may swap the positions of 2 Creatures target player controls. | When SELF enters play, you may swap the positions of 2 Creatures target player controls |
| 338 | Biomancer | Creature / BluePlains | charlie x2 | Whenever one of your Creatures changes Lanes, heal 2 damage from Biomancer. | Whenever one of your Creatures changes Lanes, heal 2 damage from SELF |
| 339 | Chronomancer | Creature / BluePlains | charlie x1 | Each time Chronomancer changes Lanes, gain 1 action. | Each time SELF changes Lanes, gain 1 action |
| 340 | Geomancer | Creature / BluePlains | charlie x2 | At the start of your turn, you may move Geomancer to an empty Landscape you control. | At the start of your turn, you may move SELF to an empty Landscape you control |
| 341 | Hydromancer | Creature / BluePlains | charlie x1 | When Hydromancer enters play, you may reveal cards from the top of your deck until you reveal a teamwork card, then play it for free. Shuffle the other revealed cards into your deck. | When SELF enters play, you may reveal cards from the top of your deck until you reveal a teamwork card, then play it for free |
| 342 | Necromancer | Creature / BluePlains | charlie x2 | Whenever one of your Creatures leaves play, you may move Necromancer to that Creature's empty Landscape. | Whenever one of your Creatures leaves play, you may move SELF to that Creature's empty Landscape |
| 343 | Pyromancer | Creature / BluePlains | charlie x2 | Whenever Pyromancer is placed onto an empty Landscape, you may deal 2 damage to target Creature in that Lane. Pay 1 action >>> Move Pyromancer to an empty Landscape you control. | Whenever SELF is placed onto an empty Landscape, you may deal 2 damage to target Creature in that Lane |
| 344 | Robomancer | Creature / BluePlains | charlie x2 | +1 ATK for each Creature that changed Lanes during your turn. | +1 ATK for each Creature that changed Lanes during your turn |
| 345 | Feedman | Creature / Cornfield | jake_doubles x2 | When Feedman enters play the next Creature you play this turn costs 1 less to play. | When SELF enters play the next Creature you play this turn costs 1 less to play |
| 346 | Green ZebraCorn | Creature / Cornfield | jake_doubles x2 | When Green ZebraCorn attacks, immediately deal 1 damage to target opponent. | When SELF attacks, immediately deal 1 damage to target opponent |
| 347 | Grizzled ZebraCorn | Creature / Cornfield | jake_doubles x1 | When Grizzled ZebraCorn attacks, immediately deal 2 damage to target opponent. | When SELF attacks, immediately deal 2 damage to target opponent |
| 348 | King Baby | Creature / Cornfield | jake_doubles x1 | FLOOP and pay 1 action >>> Deal 1 damage to target Creature for each Cornfield Landscape you control. | FLOOP and pay 1 action >>> Deal 1 damage to target Creature for each Cornfield Landscape you control |
| 349 | Shielded ZebraCorn | Creature / Cornfield | jake_doubles x2 | When Shielded ZebraCorn attacks, you may immediately heal 1 damage from an adjacent Creature. | When SELF attacks, you may immediately heal 1 damage from an adjacent Creature |
| 350 | Spiked ZebraCorn | Creature / Cornfield | jake_doubles x1 | When Spiked ZebraCorn attacks, immediately deal 1 damage to each opposing Creature in adjacent Lanes. | When SELF attacks, immediately deal 1 damage to each opposing Creature in adjacent Lanes |
| 351 | Trained ZebraCorn Husker | Creature / Cornfield | jake_doubles x1 | +1 ATK for each Teamwork card your team controls. If Trained ZebraCorn Husker leaves play during your Fight Phase, you may put it into your hand. | +1 ATK for each Teamwork card your team controls |
| 352 | Young ZebraCorn Husker | Creature / Cornfield | jake_doubles x2 | If Young ZebraCorn Husker leaves play during your Fight Phase, you may put it on top of your deck. | If SELF leaves play during your Fight Phase, you may put it on top of your deck |
| 353 | Brigadier Banana Split | Creature / IcyLands | moniker x1 | When Brigadier Banana Split attacks, deal 2 damage to target opposing Creature on a frozen Landscape. | When SELF attacks, deal 2 damage to target opposing Creature on a frozen Landscape |
| 354 | Chocolate TaCody | Creature / IcyLands | grand_prix x1, moniker x1 | At the start of your Fight Phase, if any Landscape in this Lane is frozen, deal 1 damage to each Creature target player controls. | At the start of your Fight Phase, if any Landscape in this Lane is frozen, deal 1 damage to each Creature target player controls |
| 355 | Four Star Fudge | Creature / IcyLands | moniker x1 | Each time a Landscape becomes frozen, draw a card. | Each time a Landscape becomes frozen, draw a card |
| 356 | Frozen BanaNancy | Creature / IcyLands | grand_prix x1 | At the start of your Fight Phase, if there are 1 or more frozen tokens in this Lane, deal 2 damage to target opponent. | At the start of your Fight Phase, if there are 1 or more frozen tokens in this Lane, deal 2 damage to target opponent |
| 357 | Ice Cream Captain | Creature / IcyLands | moniker x1 | Ice Cream Captain costs 1 less to play for each player that controls a frozen Landscape. | SELF costs 1 less to play for each player that controls a frozen Landscape |
| 358 | Ice Cream Sammy | Creature / IcyLands | grand_prix x1, moniker x2 | FLOOP and pay 1 action >>> Choose a Lane. Freeze both Landscapes in that Lane. | FLOOP and pay 1 action >>> Choose a Lane |
| 359 | Mint Chocouflage | Creature / IcyLands | grand_prix x2 | While there is no opposing Creature in this Lane, Mint Chocouflage can't be damaged by your opponent's Spells or Creature abilities. | While there is no opposing Creature in this Lane, SELF can't be damaged by your opponent's Spells or Creature abilities |
| 360 | Mocha Launcher | Creature / IcyLands | grand_prix x1, moniker x1 | FLOOP and pay 1 action >>> Deal 2 damage to target Creature. If that Creature is destroyed this way, freeze the Landscape it is on. | FLOOP and pay 1 action >>> Deal 2 damage to target Creature |
| 361 | Patriot Popsicle | Creature / IcyLands | grand_prix x2, moniker x2 | When Patriot Popsicle enters play, you may freeze a Landscape in this Lane. | When SELF enters play, you may freeze a Landscape in this Lane |
| 362 | Smooth Eli | Creature / IcyLands | grand_prix x2, moniker x1 | FLOOP >>> Move target frozen token to a new Landscape. | FLOOP >>> Move target frozen token to a new Landscape |
| 363 | Softie Recruit | Creature / IcyLands | grand_prix x1, moniker x2 | When Softie Recruit enters play, if your opponent does not control a Creature in this Lane, gain 1 action. | When SELF enters play, if your opponent does not control a Creature in this Lane, gain 1 action |
| 364 | Ultra Dog | Creature / IcyLands | grand_prix x1 | FLOOP >>> Freeze target Landscape with a Creature on it. | FLOOP >>> Freeze target Landscape with a Creature on it |
| 365 | Adorabunny | Creature / NiceLands | jake_doubles x1, charlie x2 | At the start of your turn, if Adorabunny has 4 or more damage on it, deal 3 damage to target opponent. | At the start of your turn, if SELF has 4 or more damage on it, deal 3 damage to target opponent |
| 367 | Endearing Elephant | Creature / NiceLands | jake_doubles x1, charlie x1 | Whenever Endearing Elephant is targeted by an opponent's Spell, deal 2 damage to target opponent. | Whenever SELF is targeted by an opponent's Spell, deal 2 damage to target opponent |
| 368 | Fluffy Fox | Creature / NiceLands | charlie x2 | While Fluffy Fox has 4 or more damage on it, it ignores the first 2 damage dealt to it by opposing Creatures. | While SELF has 4 or more damage on it, it ignores the first 2 damage dealt to it by opposing Creatures |
| 369 | Giddy Giraffe | Creature / NiceLands | jake_doubles x2, charlie x2 | While Giddy Giraffe has 4 or more damage on it, it targets your opponent instead of the opposing Creature. | While SELF has 4 or more damage on it, it targets your opponent instead of the opposing Creature |
| 370 | Huggable Hedgehog | Creature / NiceLands | jake_doubles x2 | While Huggable Hedgehog has 4 or more damage on it, it targets your opponent instead of the opposing Creature. | While SELF has 4 or more damage on it, it targets your opponent instead of the opposing Creature |
| 371 | Knit Kitty | Creature / NiceLands | charlie x1 | Knit Kitty is affected by Buildings on adjacent Landscapes. | SELF is affected by Buildings on adjacent Landscapes |
| 372 | Loveable Lamb | Creature / NiceLands | jake_doubles x2, charlie x1 | At the start of your turn, if Loveable Lamb has 4 or more damage on it, deal 2 damage to the opposing Creature in this Lane. | At the start of your turn, if SELF has 4 or more damage on it, deal 2 damage to the opposing Creature in this Lane |
| 373 | Overstuffed Orangutan | Creature / NiceLands | charlie x1 | While Overstuffed Orangutan has 4 or more damage on it, its ATK value is doubled. | While SELF has 4 or more damage on it, its ATK value is doubled |
| 374 | Patched Puppy | Creature / NiceLands | jake_doubles x1 | Deal 3 damage to Patched Puppy >>> Patched Puppy has +2 ATK this turn. | Deal 3 damage to SELF >>> SELF has +2 ATK this turn |
| 375 | Sewn Sloth | Creature / NiceLands | charlie x2 | Each adjacent Creature has +1 ATK. If Sewn Sloth has 4 or more damage on it, each adjacent Creature has +2 ATK instead. | If SELF has 4 or more damage on it, each adjacent Creature has +2 ATK instead |
| 376 | Stitched Squirrel | Creature / NiceLands | jake_doubles x1 | At the start of your turn, if Stitched Squirrel has 4 or more damage on it, destroy the opposing Building in this Lane. | At the start of your turn, if SELF has 4 or more damage on it, destroy the opposing Building in this Lane |
| 377 | Staff of Frailty | Spell / UselessSwamp | moniker x1 | Add damage to target Creature until it has 1 DEF remaining. | (whole text) |
| 379 | Bail Out | Spell / SandyLands | grand_prix x1 | Put target Creature you own into your hand, then play it for free. | (whole text) |
| 380 | Scorching Serve | Spell / SandyLands | grand_prix x1 | Destroy target opposing Creature. Each opponent draws cards equal to that Creature's cost. | (whole text) |
| 381 | Clone | Spell / Rainbow | jake_doubles x1, moniker x1 | Play your next Creature or Building for free if a Creature or Building with that name is in play. | (whole text) |
| 382 | Extreme High Five | Spell / Rainbow | jake_doubles x1, grand_prix x1 | Heal or deal 1 damage to target Creature. After playing this, you may put it into your teammate's hand. | (whole text) |
| 383 | Royal Revelry | Spell / Rainbow | jake_doubles x1 | If target Creature you control deals 1 or more damage to an opponent this turn, deal 2 damage to that opponent. After playing this, you may put it into your teammate's hand. | (whole text) |
| 384 | Family Gathering | Spell / Rainbow | jake_doubles x1 | Choose another player and a Landscape you control. Draw a card for each of their Creatures that match that Landscape type. | (whole text) |
| 385 | Enchanted Celebration | Spell / Rainbow | charlie x1 | Move target Creature to an adjacent empty Landscape its owner controls. After playing this, you may put it into your teammate's hand. | (whole text) |
| 386 | Tandem Bike | Spell / Rainbow | charlie x1 | Choose a Creature you control and put it into its owner's hand. Then choose another player. That player chooses a Creature they control and puts it into its owner's hand. | (whole text) |
| 387 | Firm Handshake | Spell / Rainbow | charlie x1, moniker x1 | Deal 5 damage to yourself and target opponent. | (whole text) |
| 388 | Beach Blast | Spell / Rainbow | grand_prix x1 | Reveal the top 3 cards of your deck. Draw 1 card and discard the rest. After playing this, you may put it into your teammate's hand. | (whole text) |
| 389 | Duet | Spell / Rainbow | grand_prix x1 | Heal 1 damage from a Creature you control and 1 damage from a Creature you do not control. | (whole text) |
| 390 | Twinsies | Spell / Rainbow | grand_prix x1 | Draw a card and reveal it. Another target player then reveals the top card of their deck. If their costs match, the targeted player draws it. | (whole text) |
| 391 | Matchy Matchy | Spell / Rainbow | moniker x1 | Discard the top 2 cards of your deck. If they have the same cost, deal damage equal to their combined cost to target opponent. After playing this, you may put it into your teammate's hand. | (whole text) |
| 392 | Jinx | Spell / Rainbow | moniker x1 | Choose two players. Each reveals a random card from their hand. If their costs do not match, they discard those cards. | (whole text) |
| 393 | Convey Wisdom | Spell / BluePlains | charlie x1 | Look at the top 4 cards of target player's deck and put them back in any order. Then draw a card. | (whole text) |
| 394 | Redirect Danger | Spell / BluePlains | charlie x1 | Move up to 3 damage on one of your Creatures to the opposing Creature in its Lane. | (whole text) |
| 395 | Bale Out | Spell / Cornfield | jake_doubles x1 | When target Creature attacks this turn, if it would leave play during the Fight Phase, remove all damage from it instead. | (whole text) |
| 396 | Infinite Haymaker | Spell / Cornfield | jake_doubles x1 | Deal damage to yourself equal to target Creature's remaining DEF, then destroy it. | (whole text) |
| 397 | Bomb Pop | Spell / IcyLands | moniker x1 | Destroy target Creature on a frozen Landscape. | (whole text) |
| 398 | Frozen Lemon Aid | Spell / IcyLands | grand_prix x1 | Count the number of frozen Landscapes, then heal 1 damage from that many friendly Creatures. | (whole text) |
| 399 | Ice Sing | Spell / IcyLands | grand_prix x1 | Freeze 1 Landscape controlled by each player, then draw a card. | (whole text) |
| 400 | Slushie Salvo | Spell / IcyLands | moniker x1 | Freeze target Landscape. You may move any number of frozen tokens to new Landscapes (1 token per Landscape). | (whole text) |
| 401 | Cuddle Puddle | Spell / NiceLands | jake_doubles x1 | All Creatures deal damage equal to their ATK to the opposing Creature in their Lane. Friendly Creatures have +1 ATK. | (whole text) |
| 402 | Hug It Out | Spell / NiceLands | charlie x1 | Destroy target Creature you control, then destroy the opposing Creature in its Lane. | (whole text) |
| 403 | Patchwork | Spell / NiceLands | jake_doubles x1 | Redistribute the damage on Creatures you control (no Creature can have more damage than DEF). | (whole text) |
| 404 | Stuffed | Spell / NiceLands | charlie x1 | Choose a Creature you control and deal damage to it equal to its ATK. Then, its ATK valve is doubled this turn. | (whole text) |
| 405 | Camaraderie | Teamwork / IcyLands | grand_prix x1 | Each time an opposing Creature deals damage to your team, deal 1 damage to the opposing team. | (whole text) |
| 406 | Coordination | Teamwork / IcyLands | moniker x1 | While you or your teammate controls a Creature on a frozen Landscape, your team may play Creatures onto frozen Landscapes. | (whole text) |
| 407 | Assistance | Teamwork / SandyLands | grand_prix x1 | At the start of your or your teammate's Fight Phase, if you or your teammate played a Creature with cost 2 or greater this turn, the other teammate may draw a card. | (whole text) |
| 408 | Fellowship | Teamwork / NiceLands | charlie x1 | During your and your teammate's Fight Phase, the first time damage is dealt to an opponent, the other teammate may deal 1 damage to target Creature in one of their Lanes. | (whole text) |
| 409 | Solidarity | Teamwork / NiceLands | jake_doubles x1 | The first Creature that attacks another Creature during your team's turns has +1 ATK that turn. | (whole text) |
| 410 | Synchronization | Teamwork / UselessSwamp | moniker x1 | At the start of your team's Fight Phases, if you played no Spells during your turn, your teammate may play a Spell out of turn with cost 1 or less for free. | (whole text) |
| 411 | Cooperation | Teamwork / Cornfield | jake_doubles x1 | At the start of your team's Fight Phases, if you played no Creatures during your turn, your teammate may play a Creature out of turn with cost 1 or less for free. | (whole text) |
| 412 | Contribution | Teamwork / BluePlains | charlie x1 | At the start of your or your teammate's Fight Phase, if you or your teammate drew 3 or more cards this turn, the other teammate may draw a card. | (whole text) |
| 413 | Collaboration | Teamwork / Rainbow | jake_doubles x1, grand_prix x1 | The first time you or your teammate play a Rainbow Spell during their turn, the other teammate may play a Rainbow Spell with the same cost for free. | (whole text) |
| 414 | Communication | Teamwork / Rainbow | charlie x1, moniker x1 | The first time you or your teammate plays a Rainbow Spell with cost 0 during their turn, the other teammate may copy it and may choose new targets. | (whole text) |
| 415 | Bayou Fountain | Building / UselessSwamp | moniker x2 | Discard a card >>> Your Creature in this Lane has +1 ATK this turn. | Discard a card >>> Your Creature in this Lane has +1 ATK this turn |
| 416 | Bog Palace | Building / UselessSwamp | moniker x1 | Your Creature in this Lane has +3 ATK. At the start of each of your turns, discard a card. | At the start of each of your turns, discard a card |
| 417 | Sand Castle | Building / SandyLands | grand_prix x2 | Destroy Sand Castle >>> Put your Creature in this Lane into your hand and then play it for free. | Destroy SELF >>> Put your Creature in this Lane into your hand and then play it for free |
| 418 | Crab Skull Island | Building / SandyLands | grand_prix x1 | FLOOP and pay 1 action >>> If you do not control a Creature in this Lane, reveal cards from the top of your deck until you reveal a Creature, then play it in this Lane for free. Shuffle the other revealed cards into your deck. | FLOOP and pay 1 action >>> If you do not control a Creature in this Lane, reveal cards from the top of your deck until you reveal a Creature, then play it in this Lane for free |
| 419 | Cloud Tower | Building / BluePlains | charlie x1 | Your Creature in this Lane cannot be targeted by your opponent's Spells or Creature abilities. FLOOP >>> Move a Creature you control to your Landscape in this Lane. | Your Creature in this Lane cannot be targeted by your opponent's Spells or Creature abilities |
| 420 | Domed Stronghold | Building / BluePlains | charlie x2 | Your Creature in this Lane has +2 DEF and cannot be damaged by your opponent's Spells. | Your Creature in this Lane has +2 DEF and cannot be damaged by your opponent's Spells |
| 421 | Haybarn | Building / Cornfield | jake_doubles x2 | FLOOP and pay 1 action >>> If your Landscape in this Lane is empty, play a Feedman from your discard pile onto it for free. If Haybarn leaves play, destroy the Feedman in this Lane. | FLOOP and pay 1 action >>> If your Landscape in this Lane is empty, play a Feedman from your discard pile onto it for free |
| 422 | Husker Garrison | Building / Cornfield | jake_doubles x1 | Your Creature in this Lane has +1 ATK and +1 DEF for each Cornfield Creature you control. | Your Creature in this Lane has +1 ATK and +1 DEF for each Cornfield Creature you control |
| 423 | Ice Base | Building / IcyLands | moniker x1 | When Ice Base enters play, freeze both Landscapes in this Lane. You may play Creatures in this Lane, even while a Landscape is frozen. | When SELF enters play, freeze both Landscapes in this Lane |
| 424 | Snow Bank | Building / IcyLands | grand_prix x1 | FLOOP and remove a frozen token in this Lane >>> Deal 3 damage to target opponent. | FLOOP and remove a frozen token in this Lane >>> Deal 3 damage to target opponent |
| 425 | Bean Ball Bomba | Building / NiceLands | charlie x1 | FLOOP >>> Heal or deal damage to your Creature in this Lane until it has 4 damage on it. | FLOOP >>> Heal or deal damage to your Creature in this Lane until it has 4 damage on it |
| 426 | Pillow Fortress | Building / NiceLands | jake_doubles x1 | FLOOP and pay 1 action >> Heal or deal 2 damage to a Creature you control in this Lane. Then do the same to a friendly Creature. | FLOOP and pay 1 action >> Heal or deal 2 damage to a Creature you control in this Lane |
| 576 | Bulkunai, the Leech | Creature / UselessSwamp | peppermint_butler x2 | Discard a card >>> Heal 3 damage from Bulkunai. (Limit: Once per turn.) | Discard a card >>> Heal 3 damage from SELF |
| 579 | Cherished Cobnoblin | Creature / Cornfield | fern x2 | Gobble. FLOOP >>> Remove 1 or 2 non-damage tokens from target Creature. Then, place that many [ATTACK] on target friendly Creature. | Gobble |
| 580 | Chivalrous Armourdillo | Creature / NiceLands | fern x2 | When Chivalrous Armourdillo enters play, you may heal 3 damage from another Creature. If that Creature still has damage on it, draw a card. | When SELF enters play, you may heal 3 damage from another Creature |
| 582 | Cozy Kiln | Building / Rainbow | flame_princess x1 | When an opposing burning Creature in this Lane leaves play, burn that Creature's owner. (At the start of their turn, they take 1 damage for each burn token.) | When an opposing burning Creature in this Lane leaves play, burn that Creature's owner |
| 587 | Bladespire Maelstrom | Spell / Rainbow | magic_man x1 | Remove all non-damage tokens from Creatures, Landscapes, and players. Then deal 2 damage to target Creature for each token removed. | (whole text) |
| 589 | Bottlebeard, the Cool | Creature / SandyLands | magic_man x2 | When Bottlebeard enters play, you may put up to 2 cards with "Potion" in their name into your hand from your discard pile. | When SELF enters play, you may put up to 2 cards with "Potion" in their name into your hand from your discard pile |
| 590 | Boxing Day | Spell / Rainbow | peppermint_butler x1 | Put an [ATTACK] on each friendly Creature. | (whole text) |
| 591 | Brightheart Nexus | Building / NiceLands | magic_man x1 | When you play a Spell, heal 1 damage from friendly Creatures in this Lane. If you have no Creatures in this Lane, target player gains 1 HP instead. | When you play a Spell, heal 1 damage from friendly Creatures in this Lane |
| 592 | Broils Coils | Spell / LavaFlats | flame_princess x2 | Deal 3 damage to target Creature. If a Creature is destroyed this way, gain 1 action. | (whole text) |
| 593 | Bull Sigil | Spell / Rainbow | magic_man x2 | Put an [ATTACK] on target Creature. If the Creature has 2 or more [ATTACK] on it, you may draw a card. | (whole text) |
| 594 | Chalice, the Cruel | Creature / SandyLands | magic_man x2 | After you play a Spell, deal 2 damage to an opposing Creature. | After you play a Spell, deal 2 damage to an opposing Creature |
| 595 | Cheat Sheet | Spell / Rainbow | magic_man x1 | Draw a card. The next 2 cards you play with "Potion" in their name cost 1 less this turn. | (whole text) |
| 605 | Fern | Hero / - | fern xhero | Once per turn, when you replace a Creature, the next Creature with cost 1 you play this turn is free. | (whole text) |
| 606 | Flame Princess | Hero / - | flame_princess xhero | Burn all opposing Creatures. (Limit: Once per game.) | (whole text) |
| 607 | Flameingo Burnwarden | Creature / LavaFlats | flame_princess x2 | Remove a burn token from an opposing Creature >>> Deal 1 damage to target opponent. | Remove a burn token from an opposing Creature >>> Deal 1 damage to target opponent |
| 608 | Flameingo Flameweaver | Creature / LavaFlats | flame_princess x2 | FLOOP >>> Burn each Creature in target Lane. | FLOOP >>> Burn each Creature in target Lane |
| 609 | Flameingo Hotshot | Creature / LavaFlats | flame_princess x2 | When Flameingo Hotshot attacks a burning Creature, you may deal 2 damage to another Creature. If that other Creature is not burning, burn it. | When SELF attacks a burning Creature, you may deal 2 damage to another Creature |
| 611 | Erlenmeyer, the Calm | Creature / SandyLands | magic_man x2 | The second Spell you play each turn costs 1 less. | The second Spell you play each turn costs 1 less |
| 612 | Flameingo Captain | Creature / LavaFlats | flame_princess x1 | When Flameingo Captain damages an opponent, burn them. (At the start of their turn, they take 1 damage for each Burn token.) | When SELF damages an opponent, burn them |
| 613 | Flameingo Fireplume Chief | Creature / LavaFlats | flame_princess x1 | Flameingo Fireplume Chief costs 1 less for each Burn token on Creatures. When Fireplume Chief damages a Creature, burn it. | SELF costs 1 less for each Burn token on Creatures |
| 615 | Flameingo Heat Eater | Creature / LavaFlats | flame_princess x2 | The first time you burn a Creature each turn, draw a card. | The first time you burn a Creature each turn, draw a card |
| 619 | Herbal Hurlers | Spell / NiceLands | fern x2 | When friendly Creatures deal damage this turn, heal that much damage from them. | (whole text) |
| 621 | Hot Shot | Spell / LavaFlats | flame_princess x2 | Burn target Creature and then deal 1 additional damage to it. | (whole text) |
| 623 | Kangaroo Bat | Creature / Rainbow | fern x1 | When Kangaroo Bat damages an opponent, put an [ATTACK] on Kangaroo Bat. | When SELF damages an opponent, put an [ATTACK] on SELF |
| 631 | Infernal Spade | Spell / SandyLands | magic_man x2 | Deal 1 damage to target Creature for each Spell in your discard pile. | (whole text) |
| 632 | Kangaroo Cat | Creature / Rainbow | flame_princess x1 | The first time Kangaroo Cat damages an opponent, put an [ATTACK] on Kangaroo Cat. | The first time SELF damages an opponent, put an [ATTACK] on SELF |
| 633 | Lifeward Tower | Building / NiceLands | fern x2 | At the start of your turn, heal 1 damage from friendly Creatures in this Lane. | At the start of your turn, heal 1 damage from friendly Creatures in this Lane |
| 634 | Magic Man KS2 | Hero / - | magic_man xhero | Discard a Spell >>> Draw a card. (Limit: Once per turn.) | (whole text) |
| 635 | Molten Ritualist | Creature / LavaFlats | peppermint_butler x2 | FLOOP >>> Each player with 1 or fewer cards in hand draws a card. | FLOOP >>> Each player with 1 or fewer cards in hand draws a card |
| 637 | Muckatana, the Exploiter | Creature / UselessSwamp | peppermint_butler x2 | Muckatana has +2 ATK for each player with 1 or fewer cards in hand. | SELF has +2 ATK for each player with 1 or fewer cards in hand |
| 639 | Mushkaginawa, the Free | Creature / UselessSwamp | peppermint_butler x2 | Mushkaginawa costs 2 less to play if you have no other cards in hand. | SELF costs 2 less to play if you have no other cards in hand |
| 640 | Math Potion | Spell / Rainbow | magic_man x2 | Draw 3 cards, then put 1 card from your hand on top of your deck. | (whole text) |
| 644 | Peppermint Butler KS2 | Hero / - | peppermint_butler xhero | Once per turn, if you have 1 or fewer cards in hand, you may deal 2 damage to a Creature. | (whole text) |
| 652 | Quaffius, the Chemist | Creature / SandyLands | magic_man x1 | When you play your first Spell each turn, you may resolve its effects a second time. (You may choose different targets.) | When you play your first Spell each turn, you may resolve its effects a second time |
| 658 | Yolked Potion | Spell / NiceLands | magic_man x2 | Heal 2 damage from target Creature and put 2 [ATTACK] on it. Then, if that Creature has at least 5 ATK, draw a card. | (whole text) |
| 660 | Refined Armourdillo | Creature / NiceLands | fern x2 | If you played a Creature with cost 2 or greater this turn, you may play Refined Armourdillo for free. | If you played a Creature with cost 2 or greater this turn, you may play SELF for free |
| 661 | Resonant Spellhold | Building / Rainbow | fern x1 | When you play a Creature in this Lane, you may return a Spell of lesser cost in your discard pile to your hand. | When you play a Creature in this Lane, you may return a Spell of lesser cost in your discard pile to your hand |
| 663 | Searing Insight | Spell / LavaFlats | peppermint_butler x2 | Burn target Creature. If you have 1 or fewer cards in hand, draw 3 cards. | (whole text) |
| 667 | Summon Sludge | Spell / UselessSwamp | peppermint_butler x2 | Deal 2 damage to each opposing Creature. When you discard Summon Sludge, you may play it for free. | Deal 2 damage to each opposing Creature. When you discard SELF, you may play it for free. |
| 668 | Sword Horn | Spell / Rainbow | magic_man x1 | Put an [ATTACK] on target Creature. Do this again for every 2 Spells in your discard pile. | (whole text) |
| 672 | Timematron | Creature / Rainbow | peppermint_butler x2 | When Timematron enters play, discard 2 cards. When Timematron leaves play, draw 2 cards. | When SELF enters play, discard 2 cards |
| 673 | Tinder Tyrant | Creature / LavaFlats | peppermint_butler x2 | If you have 1 or fewer cards in hand, double Tinder Tyrant's ATK. | If you have 1 or fewer cards in hand, double SELF's ATK |
| 674 | Titanbane Amulet | Spell / Rainbow | flame_princess x2 | Destroy target Creature and lose HP equal to its ATK. | (whole text) |
| 675 | Treasured Cobnoblin | Creature / Cornfield | fern x2 | Gobble. FLOOP >>> Draw a card. | Gobble |
| 676 | Trial by Fire | Spell / LavaFlats | peppermint_butler x1 | Reveal the top 2 cards of your deck. Discard 1 and play the other for free. If you have 1 or fewer cards in hand, you may put the discarded card into your hand instead. | (whole text) |
| 703 | Ascension Silo | Building / Cornfield | fern x1 | Once per turn, when your Creature in this Lane leaves play, draw 1 card. | Once per turn, when your Creature in this Lane leaves play, draw 1 card |
| 711 | Marshuko, the Stalker | Creature / UselessSwamp | peppermint_butler x2 | When you discard Marshuko, you may play it for free. | When you discard SELF, you may play it for free |
| 714 | Valiant Armourdillo | Creature / NiceLands | fern x1 | Whump. When Valiant Armourdillo is played from your hand, destroy an opposing Creature in its Lane. | When SELF is played from your hand, destroy an opposing Creature in its Lane |
| 715 | Vial of Vengeance | Spell / SandyLands | magic_man x2 | Move all damage from one of your Creatures onto target opposing Creature. Then return your Creature to your hand. | (whole text) |
| 717 | Scorchcrawler | Creature / LavaFlats | flame_princess x2 | When an opposing burning Creature leaves play, you may burn target Creature once for each burn token on the Creature that left play. | When an opposing burning Creature leaves play, you may burn target Creature once for each burn token on the Creature that left play |
| 718 | Adored Cobnoblin | Creature / Cornfield | fern x2 | Gobble. FLOOP >>> Reduce the cost of the next Creature you play by 1. | Gobble |
| 722 | Flameingo Ash Keeper | Creature / LavaFlats | peppermint_butler x1 | When Flameingo Ash Keeper enters play, you may discard a card to burn an opposing Creature. | When SELF enters play, you may discard a card to burn an opposing Creature |
| 723 | Brilliant Flare | Spell / LavaFlats | peppermint_butler x1 | Draw 5 cards. At end of turn, discard all but 1 card. | (whole text) |
| 726 | Lava Lamprey Eels | Creature / LavaFlats | peppermint_butler x2 | Discard a card >>> Burn target Creature. | Discard a card >>> Burn target Creature |
| 727 | Firefly Lamplighter | Creature / LavaFlats | peppermint_butler x1 | While you have 1 or fewer cards in hand, reveal the top card of your deck. You may play cards revealed in this way. These cards cost 1 additional action for each card that has been played in this way this turn. | While you have 1 or fewer cards in hand, reveal the top card of your deck |
| 728 | Wasteland Wizard | Creature / UselessSwamp | peppermint_butler x2 | When Wasteland Wizard enters play, discard a card. | When SELF enters play, discard a card |
| 729 | Necromagus | Creature / UselessSwamp | peppermint_butler x2 | When Necromagus enters play, each player puts a Creature from their discard pile into their hand. | When SELF enters play, each player puts a Creature from their discard pile into their hand |
| 730 | Surprised Shearer | Creature / Rainbow | peppermint_butler x1 | FLOOP >>> Deal 2 damage to another Creature. The controller of that Creature draws a card. | FLOOP >>> Deal 2 damage to another Creature |
| 731 | Duskama, the Betrayer | Creature / UselessSwamp | peppermint_butler x1 | When Duskama enters play, each player may discard 1 card to put an [ATTACK] on one of their Creatures. | When SELF enters play, each player may discard 1 card to put an [ATTACK] on one of their Creatures |
| 732 | Fenunchaku, the Renegade | Creature / UselessSwamp | peppermint_butler x2 | When Fenunchaku enters play, discard your hand. | When SELF enters play, discard your hand |
| 734 | Incinerate | Spell / LavaFlats | peppermint_butler x2 | Deal 2 damage to target Creature. If you have 1 or fewer cards in hand, deal 5 damage instead. | (whole text) |
| 735 | Triple Threat | Spell / UselessSwamp | peppermint_butler x2 | Put 3 [ATTACK] on target Creature. Discard a card. | (whole text) |
| 737 | Temple of the Torch | Building / LavaFlats | peppermint_butler x2 | FLOOP >>> Burn a Creature in this Lane. Burn it again if you have 1 or fewer cards in hand. | FLOOP >>> Burn a Creature in this Lane |
| 739 | Phialis, the Caretaker | Creature / NiceLands | magic_man x2 | When Phialis enters play, you may reveal any Spells from your hand. Target player heals 2 HP for each Spell revealed in this way. | When SELF enters play, you may reveal any Spells from your hand |
| 740 | Canopic, the Ceremonial | Creature / NiceLands | magic_man x2 | When Canopic enters play, put a Spell from your discard pile on top of your deck. | When SELF enters play, put a Spell from your discard pile on top of your deck |
| 742 | Eye Viner | Creature / NiceLands | magic_man x2 | When Eye Viner enters play, if you have 3 or more Spells in your discard pile, put 3 [ATTACK] on Eye Viner. | When SELF enters play, if you have 3 or more Spells in your discard pile, put 3 [ATTACK] on SELF |
| 743 | Heart Potion | Spell / NiceLands | magic_man x2 | Heal 5 damage from target Creature or have target player heal 5 HP. Then, if that Creature has no damage or that player is at max HP, draw a card. | (whole text) |
| 744 | Crystal Ball | Spell / Rainbow | magic_man x2 | Name a card and reveal the top card of your deck. If it is the named card, play it for free. | (whole text) |
| 745 | Phoenix Talisman | Spell / NiceLands | magic_man x1 | When a friendly Creature is destroyed this turn, return it to its owner's hand. | (whole text) |
| 746 | Spellstorm | Spell / SandyLands | magic_man x2 | Deal 2 damage to each opposing Creature. Discard the top 3 cards of your deck and gain 1 action for each Spell discarded. | (whole text) |
| 747 | Spellfire Conduit | Building / SandyLands | magic_man x1 | When you play a Spell, deal 1 damage to each opposing Creature in this Lane. If there are no opposing Creatures in this Lane, deal 1 damage to target player instead. | When you play a Spell, deal 1 damage to each opposing Creature in this Lane |
| 777 | Flameingo Ignisbeak | Creature / LavaFlats | flame_princess x2 | When Flameingo Ignisbeak attacks, if an opposing Creature in this Lane is burning, Flameingo Ignisbeak targets your opponent instead of the opposing Creature. | When SELF attacks, if an opposing Creature in this Lane is burning, SELF targets your opponent instead of the opposing Creature |
| 778 | Flameingo Blazeling | Creature / LavaFlats | flame_princess x2 | When Flameingo Blazeling damages a Creature, burn that Creature if it wasn't burning. | When SELF damages a Creature, burn that Creature if it wasn't burning |
| 779 | Heat Leapers | Creature / LavaFlats | flame_princess x1 | When you burn a Creature, put an [ATTACK] on Heat Leapers. | When you burn a Creature, put an [ATTACK] on SELF |
| 780 | Hot Wheel | Creature / LavaFlats | flame_princess x1 | Pay 1 action >>> Draw 1 card and reveal it. Then, burn a Creature in Hot Wheel's Lane as many times as the cost of the revealed card. | Pay 1 action >>> Draw 1 card and reveal it |
| 781 | Furious Phoenix | Creature / LavaFlats | flame_princess x2 | Furious Phoenis has +1 ATK for each burn token on Creatures. | Furious Phoenis has +1 ATK for each burn token on Creatures |
| 782 | Fire Dog | Creature / LavaFlats | flame_princess x2 | When Fire Dog enters play, you may deal damage to target Creature equal to the number of burn tokens on all Creatures. | When SELF enters play, you may deal damage to target Creature equal to the number of burn tokens on all Creatures |
| 783 | Molten Potion | Spell / LavaFlats | flame_princess x2 | Burn target Creature. Deal 2 damage to each opposing burning Creature. | (whole text) |
| 784 | Hampire, Pig of the Night | Creature / Rainbow | flame_princess x1 | When Hampire attacks, you heal HP equal to its ATK. | When SELF attacks, you heal HP equal to its ATK |
| 785 | Volcanic Vitality | Spell / LavaFlats | flame_princess x1 | Burn each opposing Creature once for each burn token they have on them. | (whole text) |
| 786 | Scorchstone Gateway | Building / LavaFlats | flame_princess x2 | FLOOP and pay 1 action >>> Burn target Creature in this Lane. | FLOOP and pay 1 action >>> Burn target Creature in this Lane |
| 787 | Hot Huts | Building / LavaFlats | flame_princess x1 | When you burn an opposing Creature, deal 1 additional damage to it. | When you burn an opposing Creature, deal 1 additional damage to it |
| 788 | Pyrovent Fortress | Building / LavaFlats | flame_princess x1 | FLOOP and remove a burn token from a Creature >>> Deal 3 damage to that Creature. | FLOOP and remove a burn token from a Creature >>> Deal 3 damage to that Creature |
| 789 | Eloquent Armourdillo | Creature / NiceLands | fern x2 | When Eloquent Armourdillo replaces a Creature, put an [ATTACK] on it. | When SELF replaces a Creature, put an [ATTACK] on it |
| 790 | Gallant Armourdillo | Creature / NiceLands | fern x2 | When Gallant Armourdillo replaces a Creature, play the top card of your deck for free. | When SELF replaces a Creature, play the top card of your deck for free |
| 791 | Rhinoceros | Creature / Rainbow | fern x1 | If Rhinoceros is the first card you played this turn, put an [ATTACK] on it. | If SELF is the first card you played this turn, put an [ATTACK] on it |
| 792 | Gracious Armourdillo | Creature / NiceLands | fern x1 | Whump. When an opposing Creature attacks, you may choose to have it attack Gracious Armourdillo instead. | When an opposing Creature attacks, you may choose to have it attack SELF instead |
| 793 | Genteel Armourdillo | Creature / NiceLands | fern x1 | Whump. When an opposing Creature attacks, you may choose to have it attack Genteel Armourdillo instead. | When an opposing Creature attacks, you may choose to have it attack SELF instead |
| 794 | Darling Cobnoblin | Creature / Cornfield | fern x2 | Gobble. FLOOP >>> Place an [ATTACK] on target friendly Creature. | Gobble |
| 795 | Precious Cobnoblin | Creature / Cornfield | fern x2 | Gobble. FLOOP >>> Either heal 2 damage or remove 1 non-damage token from target friendly Creature. | Gobble |
| 797 | Champion's Emblem | Spell / NiceLands | fern x2 | Heal 3 damage from target Creature. If that Creature still has damage on it, gain 1 action. | (whole text) |
| 798 | Ragepop Totem | Spell / Cornfield | fern x1 | Target friendly Creature has +2 ATK this turn. If that Creature defeats another Creature this turn, draw a card. | (whole text) |
| 799 | Kernel Renewal | Spell / Cornfield | fern x1 | Deal damage to target Creature equal to the damage on one of your Creatures. | (whole text) |
| 800 | Sacred Scythe | Spell / Rainbow | fern x2 | Destroy target Creature. Its owner heals 5 HP. | (whole text) |
| 801 | Mossglen Retreat | Building / NiceLands | fern x1 | At the start of your turn, you may remove 1 non-damage token from a friendly Creature or a Landscape you control. | At the start of your turn, you may remove 1 non-damage token from a friendly Creature or a Landscape you control |
| 802 | Polished Armourdillo | Creature / NiceLands | fern x2 | Whump. Your other Creatures with Whump cost 1 less to play. | Your other Creatures with Whump cost 1 less to play |
| 861 | Spillith, the Crippler | Creature / SandyLands | magic_man x2 | When Spillith enters play, discard the top 3 cards of your deck. For each discarded Spell, deal 2 damage to target Creature. | When SELF enters play, discard the top 3 cards of your deck |

389 distinct cards (including heroes and Teamwork) used by the 22 full lists are unsupported or non-playable.

## 5. 2026 packs and Doubles Trouble: previewed cards (partial lists)

Membership only (database `cardSets`), not per deck, no copy counts. Status is the engine's flag on today's cache.

### Adult Finn vs. Hunson Abadeer (cp10): 32 cards, Unsupported 32

| id | name | type / landscape | engine | rules text |
|---|---|---|---|---|
| 904 | Woadic Spear Master | Creature / BluePlains | Unsupported | FLOOP >>> Vote to decide who adds an [ATTACK] to a Creature. If you win, add 2 [ATTACK] to a Creature instead. |
| 906 | Cockroach | Creature / Rainbow | Unsupported | When Cockroach would be dealt damage, flip a coin. If heads, prevent that damage and add an [ATTACK] to Cockroach. If tails, heal HP equal to Cockroach's ATK. |
| 909 | Wee Shanks | Creature / NiceLands | Unsupported | FLOOP and put the bottom card of your deck in time-out >>> Deal damage to any target equal to that card's cost +1. |
| 911 | Coolest Dog | Creature / BluePlains | Unsupported | Your Creatures may not be attacked. At the start of the Fight Phase on an opponent's turn, that opponent may ignore this if they allow you to draw a card for each ready Creature they control. |
| 913 | Auditor Chillmers | Creature / IcyLands | Unsupported | FLOOP >>> Freeze a Landscape. Reveal a random card from your opponent's hand for each frozen token in play. They lose 2 HP for each different Landscape type on the revealed cards. |
| 914 | Adult Finn | Hero / - | Unsupported | At the start of your turn, put an [ATTACK] on Adult Finn. Once per turn: Remove all [ATTACK] from Adult Finn and deal that much damage to any target. |
| 915 | Hunson Abadeer | Hero / - | Unsupported | Once per turn, the first time your HP total changes, you may freeze 1 unfrozen Landscape. |
| 959 | Magma Mike | Creature / LavaFlats | Unsupported | When a Creature deals damage to Magma Mike during the Fight Phase, burn that Creature that many times. |
| 961 | Woadic Battle Sage | Creature / BluePlains | Unsupported | The first time you play a Spell each turn, put an [ATTACK] on each friendly Creature. |
| 962 | Mercury Raptors | Creature / LavaFlats | Unsupported | FLOOP >>> Move up to 2 non-damage tokens from target Creature to target player. |
| 963 | Heated Rivalry | Spell / LavaFlats | Unsupported | Choose a Lane with 2 Creatures in it. Put an [ATTACK] on one and burn the other. |
| 964 | Pie Eating Contest | Spell / Cornfield | Unsupported | Put an [ATTACK] on a Creature, then deal damage to it equal to the number of non-damage tokens on it. |
| 965 | Final Push | Spell / BluePlains | Unsupported | Put up to 3 [ATTACK] Creature cards from your hand in time-out. Put that many on up to that many Creatures you control. |
| 966 | Silo of Plenty | Building / Cornfield | Unsupported | The first time each turn that a Creature you control with [ATTACK] on it leaves play, you may move those tokens to Silo of Plenty. At the end of your turn, you may destroy Silo of Plenty to move all [ATTACK] on it to target friendly Creature or player. |
| 967 | Enlightened Scholar | Creature / Rainbow | Unsupported | Remove a non-damage token from any friendly target >>> Draw a card. (Limit: Once per turn.) |
| 968 | Woadic Stonesmith | Creature / BluePlains | Unsupported | FLOOP >>> Put an [ATTACK] on any target. |
| 969 | Mortal Maize Walker | Creature / Cornfield | Unsupported | If Mortal Maize Walker is on a non-Cornfield Landscape, put an [ATTACK] on it for each damage it receives. |
| 970 | Prize Pig | Creature / Rainbow | Unsupported | FLOOP >>> Flip target Landscape in this Lane face down until the start of your next turn. If there was a Creature on it, add [ATTACK] to Prize Pig. |
| 973 | Husker Squire | Creature / Cornfield | Unsupported | When Husker Squire enters play, put an [ATTACK] on a Creature. If that Creature was another Cornfield Creature, put an additional [ATTACK] on it. |
| 974 | Bonnie Thaddeus | Creature / NiceLands | Unsupported | When Bonnie Thaddeus deals damage, heal that much HP. The first time you heal HP on your turn, put an equal amount of [ATTACK] on Bonnie Thaddeus. |
| 975 | Tray, Chiller Cola CEO | Creature / IcyLands | Unsupported | Instead of discarding a card to remove a frozen token, opponents must now put a card from their hand in time-out, then lose HP equal to its cost. |
| 976 | Eat the Frog | Spell / Rainbow | Unsupported | This Spell costs 1 less to play if it is the first card you play this turn. Destroy target Creature and lose HP equal to its DEF. |
| 977 | Icebreaker Pirat | Creature / Rainbow | Unsupported | Lose 3 HP >>> Deal 1 damage to each opposing Creature. If the opposing Creature is on a frozen Landscape, deal 3 damage to it instead. |
| 978 | Icy Assistant | Creature / IcyLands | Unsupported | FLOOP >>> Freeze a Landscape. Target player loses 1 HP for each frozen Landscape they control and you heal that much HP. |
| 979 | Chuck | Creature / NiceLands | Unsupported | Lose any amount of HP and put that many cards from your hand in time-out >>> Deal that much damage to any target. |
| 980 | Sir Loin | Creature / NiceLands | Unsupported | Each time you heal HP on your turn, deal 1 damage to any target. Each time you lose HP on your turn, you may move 1 non-damage token from any target onto Sir Loin. |
| 987 | Village Well | Building / NiceLands | Unsupported | The first time you use an action to draw 1 card on your turn, you may also heal 2 HP. |
| 988 | Marbled Immortality | Spell / NiceLands | Unsupported | Put Marbled Immortality under a Creature. If that Creature is destroyed, heal HP equal to its DEF. When that Creature leaves play, put Marbled Immortality in its owner's discard pile. |
| 989 | Tom, a Hawk | Creature / NiceLands | Unsupported | FLOOP >>> Return a card you own from time-out to the bottom of your deck and heal HP equal to its cost. |
| 990 | Corporate Ladder | Building / IcyLands | Unsupported | Lose 5 HP >>> Gain an action. (Limit: Once per turn.) |
| 991 | Stripped of Benefits | Spell / IcyLands | Unsupported | Vote to see who chooses a player to remove all non-damage tokens from Creatures they control. If you win, you may put any of those tokens onto any Creatures in play. |
| 992 | Cold Caller | Creature / IcyLands | Unsupported | At the start of your turn, you may look at the top card of your deck. You may draw it and lose 2 HP. If you do not, put it in time-out. |

### GOLB vs. Banana Guard (cp11): 22 cards, Unsupported 22

| id | name | type / landscape | engine | rules text |
|---|---|---|---|---|
| 902 | Alumi-Mum | Creature / LavaFlats | Unsupported | FLOOP and flip a coin >>> If heads, put an [ATTACK] on friendly burning Creatures for each burn token on them. If tails, burn Alumi-Mum and ready it. |
| 903 | Used Car Salesman | Creature / NiceLands | Unsupported | FLOOP >>> Choose a Creature name. The next Creature you play this turn costs 1 less to play for each Creature in play with the chosen name. |
| 905 | Gnarly-Whal Anchor Grinder | Creature / IcyLands | Unsupported | When this Creature attacks, immediately flip a coin. If heads, draw 2 cards and lose 2 HP. If tails, target player discards cards from the top of their deck equal to the number of frozen Landscapes in play. |
| 907 | Archeologist Archaeopteryx | Creature / SandyLands | Unsupported | Slippery. When this Creature enters play, you may put a Creature you own with cost 1 or less from time-out into play on an empty Landscape you control. When this Creature is defeated, you may put it in time-out instead of your discard pile. |
| 908 | Funerary Masquerade | Spell / UselessSwamp | Unsupported | Until the end of your turn, all Creatures in play gain the name of a Creature in your discard pile. |
| 910 | Rabble-Rouser Armourdillo | Creature / NiceLands | Unsupported | Whump. At the start of the Fight Phase on each of your turns, put an [ATTACK] on each friendly Creature that shares a name with another Creature in play. |
| 912 | Dawn Coyote | Creature / LavaFlats | Unsupported | When Dawn Coyote enters play, destroy all opposing Buildings. Burning Creatures you control with 3 or more burn tokens on them target your opponent target your opponent instead of opposing Creatures in their Lane. |
| 916 | GOLB | Hero / - | Unsupported | Burn tokens do not damage your Creatures at the start of the turn. Once per turn, the first time you flip a coin, you may burn one of your Creatures or freeze one of your Landscapes. |
| 917 | Banana Guard | Hero / - | Unsupported | Each Creature you control has +2 ATK if there is another Creature in play with the same name. |
| 1000 | I, Ron | Creature / LavaFlats | Unsupported | Burning Creatures you control have +1 ATK for each other burning Creature you control. |
| 1001 | Skate Park | Building / IcyLands | Unsupported | The first time time you flip a coin on your turn, heal 2 damage from target Creature. |
| 1002 | Clamera Man | Creature / IcyLands | Unsupported | Friendly players may play Creatures on frozen Landscapes. Each turn, the first time you flip a coin and the result is tails, freeze all Landscapes in target Lane. |
| 1003 | Janitor King | Creature / Rainbow | Unsupported | When Janitor King enters play, vote to see who heals all damage from their Creatures. If you win, also double the damage on all opposing Creatures. |
| 1004 | Drop In | Spell / IcyLands | Unsupported | The next time you would flip a coin this turn, you may lose 2 HP to choose to flip it again. You may take the second result instead. If it is the same result, freeze a Landscape. Each flip and result count for card effects.) |
| 1005 | Ba-Donk! | Spell / LavaFlats | Unsupported | Remove all burn tokens in play and flip an equal number of coins. For each heads, deal 1 damage to all opposing Creatures and players. For each tails, burn target Creature you control. |
| 1006 | The Road Less Traveled | Building / Rainbow | Unsupported | The first time you flip a coin on your turn, you may guess the result of the toss before you flip. If correct, draw a card. If incorrect, look at the bottom card of your deck. You may put that card on the top of your deck or into your discard pile. |
| 1014 | Potion Explosion | Spell / NiceLands | Unsupported | Put each Spell in your discard pile in time-out. Deal damage to all opposing Creatures equal to the number of Spells put in time-out this way. |
| 1015 | Color Pie | Spell / NiceLands | Unsupported | Put an [ATTACK] on target Creature for each different Landscape type that friendly Creatures have. |
| 1016 | Copy Cat | Creature / Rainbow | Unsupported | FLOOP >>> Copy Cat gains all names of target Creature until the start of your next turn. |
| 1017 | Fledgling Forgotten | Creature / UselessSwamp | Unsupported | Fledgling Forgotten has the names of all Creatures in all discard piles. FLOOP >>> Target player discards a Creature from their hand or reveals a hand without one. |
| 1018 | Discovery of a Lifetime | Spell / SandyLands | Unsupported | Guess the cost of the top card of your deck and then reveal it. If correct, put it into your hand and repeat this process without guessing the same value as your previous guess. If incorrect, put it into your hand, then shuffle this card back into your deck. |
| 1019 | Powder Keg Factory | Building / NiceLands | Unsupported | After the Fight Phase on your turn, you may put Powder Keg Factory and 5 cards from your hand in time-out to ready all exhausted Creatures you control. Then, there is a second Fight Phase this turn. |

### Prince Gumball vs. Marshall Lee (cp12): 33 cards, Unsupported 33

| id | name | type / landscape | engine | rules text |
|---|---|---|---|---|
| 869 | Spineless Fixer | Creature / BluePlains | Unsupported | Add +1 to your votes when voting. |
| 870 | Election Season | Spell / BluePlains | Unsupported | For each time you had a vote this turn, deal 1 damage to target Creature. For each Creature destroyed by this effect, draw a card. |
| 871 | Landslide Victory | Spell / BluePlains | Unsupported | You may resolve the result of a vote ability on a card you control as if you had won without voting. (This counts as performing and winning a vote for card effects as if you had voted 1 and each opponent had voted 0.) |
| 872 | City Hall | Building / BluePlains | Unsupported | Add +1 to your votes when voting. Each time you win a vote, deal damage to target Creature equal to the difference between your votes and its owner's votes. |
| 873 | 1-Dimensional Eel | Creature / SandyLands | Unsupported | Slippery. When 1-Dimension Eel enters play from anywhere other than your hand, draw a card. |
| 874 | 2-Dimensional Eel | Creature / SandyLands | Unsupported | Slippery. When 2-Dimension Eel enters play, deal 2 damage to any target. |
| 875 | 4-Dimensional Eel | Creature / SandyLands | Unsupported | Slippery. When 4-Dimension Eel enters play, target opponent loses HP equal to the difference in your hand sizes. |
| 876 | Risky Maneauver | Spell / SandyLands | Unsupported | Flip a coin. If heads, draw a card and you may ready a Creature you control. If tails, put up to 2 Creatures from your discard pile in time-out and put Risky Maneauver on top of your deck. |
| 877 | Social Anxiety | Spell / Rainbow | Unsupported | If an opponent controls more Creatures than you, draw 2 cards and ready a Creature. Put this card in time-out. |
| 878 | Quokka | Creature / Rainbow | Unsupported | At the end of your turn, you may return a card you own from time-out to the bottom of your deck. |
| 879 | Judge Fudge | Creature / BluePlains | Unsupported | FLOOP >>> Vote to decide who deals 3 damage to target Creature. If you win, deal 5 damage instead. |
| 880 | Prince Gumball | Hero / - | Unsupported | Once per turn, the first time you put a card in time-out, draw a card. |
| 881 | Open Mic Night | Building / Rainbow | Unsupported | The first time you play a card from anywhere other than your hand each turn, you may heal 2 damage from target Creature. |
| 882 | Criminal Underworld | Spell / UselessSwamp | Unsupported | You may play a card from an opponent's discard pile this turn as a Rainbow card. |
| 883 | Marshall Lee | Hero / - | Unsupported | Each time a Creature you control is destroyed on your turn, you may deal 1 damage to any target. |
| 884 | Seedy Tavern | Building / UselessSwamp | Unsupported | At the start of your turn, choose an exhausted opposing Creature in this Lane and move it to an empty Landscape you control, then gain control of it. (Do not ready it.) At the end of your turn, if you still control it, return it to an opponent's empty Landscape if they have one. |
| 885 | The Under-Taker | Creature / UselessSwamp | Unsupported | Once per turn, you may put the bottom card from an opponent's deck in time-out. You may play it now for free as a Rainbow card. |
| 886 | Cat Burglar | Creature / UselessSwamp | Unsupported | FLOOP >>> Reveal the top card of target opponent's deck. You may play it now as a Rainbow card. If you choose not to, put it in time-out, then they lose HP equal to its cost. |
| 887 | The Sound of Silence | Spell / Rainbow | Unsupported | You must control at least 2 Creatures to play this Spell. Destroy all Creatures that you own and all opposing Creatures in any order. |
| 888 | Edgy Bracelet | Spell / Rainbow | Unsupported | Put an [ATTACK] on target Creature. Then, put an additional [ATTACK] on it for each card that you control but do not own. |
| 889 | Herald of Skyklor | Creature / Rainbow | Unsupported | Destroy a Creature you control >>> Your opponent must discard exactly 2 cards. If they cannot, they must destroy a Creature they control. (Limit: Once per turn.) |
| 890 | Bad Luck Birdies | Creature / Cornfield | Unsupported | FLOOP and destroy a Creature you control >>> Deal damage to Bad Luck Birdies equal to the damage on the destroyed Creature. Then deal damage to target opposing Creature equal to the damage on Bad Luck Birdies. |
| 891 | Stalk Exchanger | Creature / Cornfield | Unsupported | FLOOP and destroy a Creature you control >>> Add [ATTACK] equal to the damage on the destroyed Creature to another Creature you control and exhaust it. |
| 892 | Outstanding in Your Field | Spell / Cornfield | Unsupported | Put a number of [ATTACK] on a friendly Creature equal to the damage on it. |
| 893 | Lord of the Harvest | Creature / Cornfield | Unsupported | When an opposing Creature attacks, you may choose to have it attack Lord of the Harvest instead. The first Creature that attacks Lord of the Harvest each turn is destroyed at the end of the turn. |
| 895 | Hay Girl | Creature / Cornfield | Unsupported | Destroy Hay Girl >>> Move an opposing Creature from Hay Girl's Lane to your Landscape in that lane and gain control of it. (Do not ready it.) |
| 896 | Research Center | Building / SandyLands | Unsupported | FLOOP >>> Return a card in time-out to the bottom of its owner's deck and draw a card. |
| 897 | Mayor Manatee | Creature / BluePlains | Unsupported | Each time you win a vote, put an [ATTACK] on each Creature you control. Each time you lose a vote, draw a card. |
| 898 | Street Urchins | Creature / UselessSwamp | Unsupported | When Street Urchins damages an opponent, you may put a 0-cost card from their discard pile in your time-out. You may play it as a Rainbow card. |
| 899 | Mission Control | Building / SandyLands | Unsupported | FLOOP >>> Target card you own in time-out gains Slippery until the end of your turn. (It can be played while in time-out as if it were in your hand.) |
| 900 | Best Kept Secrets | Spell / Cornfield | Unsupported | Put a Creature from your hand face down next to your Hero card. When a Creature you control is defeated, you may put that Creature on its Landscape exhausted. |
| 921 | Larson, E. | Creature / UselessSwamp | Unsupported | The first time you play a card on your turn that you do not own, draw a card. |
| 944 | Maize's End | Building / Cornfield | Unsupported | At the start of your turn, if you control at least 4 Creatures of Landscape types you do not control, you win the game. |

### Doubles Trouble (booster, previews) (dbt): 5 cards, Unsupported 4, NON_PLAYABLE_TYPE 1

| id | name | type / landscape | engine | rules text |
|---|---|---|---|---|
| 947 | Perceived Potion | Spell / Rainbow | Unsupported | Perceived Potion enters play as a copy of target Creature or Building in play. Put it in your discard pile when the target leaves play. |
| 948 | Flexibility | Teamwork / SandyLands | NON_PLAYABLE_TYPE | On your team's turns, you may move a Creature you control to an empty adjacent Landscape. (Limit: Once per turn.) |
| 1010 | Wicker Man | Creature / Cornfield | Unsupported | Each time a Creature is destroyed, burn Wicker Man and an opposing Creature. |
| 1011 | Hiring Freeze | Spell / IcyLands | Unsupported | Remove any number of frozen tokens from target player's Landscapes and gain an action for each removed token. You may only spend these actions to play Creatures from your hand. |
| 1012 | Dark Bidding | Spell / UselessSwamp | Unsupported | Starting with you, each player in turn order bids an amount of HP to lose. This conthues until no one wishes to raise the amount. The player who bids the most HP loses that amount, then they destroy all Creatures target player controls. |

## 6. New mechanics named in the newer product texts (exact cards)

None of these has a rule in `Ability.cpp` (`grep -i "burn|coin|vote|time-out|teamwork|\[attack\]"` finds nothing except the engine's own Frozen-landscape state and the stripped `Whump.`/`Slippery.` headings). So every card below is Unsupported (or not playable) in the engine.

### Teamwork (card type 5)

Source: Doubles Tournament rulebook/solicitation (publisher) and the Doubles Trouble press text (30 new Teamwork cards giving every Landscape type a Teamwork option). Each player may control one Teamwork card; it does not occupy a Lane; it benefits you and your partner every turn (solicitation p.2). Engine: type id 5 exists in `Card.hpp` but `isPlayableType` is false, so any deck containing one fails `validateDeck`; `MatchFormat::Doubles` exists in `Game.hpp` but without Teamwork rules.

| id | name | set | landscape | text |
|---|---|---|---|---|
| 405 | Camaraderie | 2v2 | IcyLands | Each time an opposing Creature deals damage to your team, deal 1 damage to the opposing team. |
| 406 | Coordination | 2v2 | IcyLands | While you or your teammate controls a Creature on a frozen Landscape, your team may play Creatures onto frozen Landscapes. |
| 407 | Assistance | 2v2 | SandyLands | At the start of your or your teammate's Fight Phase, if you or your teammate played a Creature with cost 2 or greater this turn, the other teammate may draw a card. |
| 408 | Fellowship | 2v2 | NiceLands | During your and your teammate's Fight Phase, the first time damage is dealt to an opponent, the other teammate may deal 1 damage to target Creature in one of their Lanes. |
| 409 | Solidarity | 2v2 | NiceLands | The first Creature that attacks another Creature during your team's turns has +1 ATK that turn. |
| 410 | Synchronization | 2v2 | UselessSwamp | At the start of your team's Fight Phases, if you played no Spells during your turn, your teammate may play a Spell out of turn with cost 1 or less for free. |
| 411 | Cooperation | 2v2 | Cornfield | At the start of your team's Fight Phases, if you played no Creatures during your turn, your teammate may play a Creature out of turn with cost 1 or less for free. |
| 412 | Contribution | 2v2 | BluePlains | At the start of your or your teammate's Fight Phase, if you or your teammate drew 3 or more cards this turn, the other teammate may draw a card. |
| 413 | Collaboration | 2v2 | Rainbow | The first time you or your teammate play a Rainbow Spell during their turn, the other teammate may play a Rainbow Spell with the same cost for free. |
| 414 | Communication | 2v2 | Rainbow | The first time you or your teammate plays a Rainbow Spell with cost 0 during their turn, the other teammate may copy it and may choose new targets. |
| 948 | Flexibility | dbt | SandyLands | On your team's turns, you may move a Creature you control to an empty adjacent Landscape. (Limit: Once per turn.) |

### Burn (burn tokens: 18 in the 2025 FP/Fern and PB/Magic Man boxes, 9 in DarkLands)

Source: Cryptozoic product contents; Kickstarter 2026 GOLB/Adult Finn updates. Cards in the catalog whose text matches: 52; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (51).

Burn tokens damage the burning Creature at the start of its owner's turn (see GOLB hero text: burn tokens do not damage your own Creatures at the start of the turn).

| id | name | set | engine | text |
|---|---|---|---|---|
| 582 | Cozy Kiln | cp7 | Unsupported | When an opposing burning Creature in this Lane leaves play, burn that Creature's owner. (At the start of their turn, they take 1 damage for each burn token.) |
| 606 | Flame Princess | cp7 | Unsupported | Burn all opposing Creatures. (Limit: Once per game.) |
| 607 | Flameingo Burnwarden | cp7 | Unsupported | Remove a burn token from an opposing Creature >>> Deal 1 damage to target opponent. |
| 608 | Flameingo Flameweaver | cp7 | Unsupported | FLOOP >>> Burn each Creature in target Lane. |
| 609 | Flameingo Hotshot | cp7 | Unsupported | When Flameingo Hotshot attacks a burning Creature, you may deal 2 damage to another Creature. If that other Creature is not burning, burn it. |
| 612 | Flameingo Captain | cp7 | Unsupported | When Flameingo Captain damages an opponent, burn them. (At the start of their turn, they take 1 damage for each Burn token.) |
| 613 | Flameingo Fireplume Chief | cp7 | Unsupported | Flameingo Fireplume Chief costs 1 less for each Burn token on Creatures. When Fireplume Chief damages a Creature, burn it. |
| 614 | Flameingo Flame Tamer | lol | Unsupported | Prevent the first 2 damage dealt to Flameingo Flame Tamer from burning Creatures each turn. |
| 615 | Flameingo Heat Eater | cp7 | Unsupported | The first time you burn a Creature each turn, draw a card. |
| 621 | Hot Shot | cp7 | Unsupported | Burn target Creature and then deal 1 additional damage to it. |
| 630 | Icy Hot | lol | Unsupported | Burn each Creature on a frozen Landscape, then freeze each Landscape with a burning Creature. |
| 649 | Pyroheart Plate | lol | Unsupported | Burn target friendly Creature and heal all damage from it. Draw a card. |
| 663 | Searing Insight | cp9 | Unsupported | Burn target Creature. If you have 1 or fewer cards in hand, draw 3 cards. |
| 717 | Scorchcrawler | cp7 | Unsupported | When an opposing burning Creature leaves play, you may burn target Creature once for each burn token on the Creature that left play. |
| 722 | Flameingo Ash Keeper | cp9 | Unsupported | When Flameingo Ash Keeper enters play, you may discard a card to burn an opposing Creature. |
| 726 | Lava Lamprey Eels | cp9 | Unsupported | Discard a card >>> Burn target Creature. |
| 737 | Temple of the Torch | cp9 | Unsupported | FLOOP >>> Burn a Creature in this Lane. Burn it again if you have 1 or fewer cards in hand. |
| 777 | Flameingo Ignisbeak | cp7 | Unsupported | When Flameingo Ignisbeak attacks, if an opposing Creature in this Lane is burning, Flameingo Ignisbeak targets your opponent instead of the opposing Creature. |
| 778 | Flameingo Blazeling | cp7 | Unsupported | When Flameingo Blazeling damages a Creature, burn that Creature if it wasn't burning. |
| 779 | Heat Leapers | cp7 | Unsupported | When you burn a Creature, put an [ATTACK] on Heat Leapers. |
| 780 | Hot Wheel | cp7 | Unsupported | Pay 1 action >>> Draw 1 card and reveal it. Then, burn a Creature in Hot Wheel's Lane as many times as the cost of the revealed card. |
| 781 | Furious Phoenix | cp7 | Unsupported | Furious Phoenis has +1 ATK for each burn token on Creatures. |
| 782 | Fire Dog | cp7 | Unsupported | When Fire Dog enters play, you may deal damage to target Creature equal to the number of burn tokens on all Creatures. |
| 783 | Molten Potion | cp7 | Unsupported | Burn target Creature. Deal 2 damage to each opposing burning Creature. |
| 785 | Volcanic Vitality | cp7 | Unsupported | Burn each opposing Creature once for each burn token they have on them. |
| 786 | Scorchstone Gateway | cp7 | Unsupported | FLOOP and pay 1 action >>> Burn target Creature in this Lane. |
| 787 | Hot Huts | cp7 | Unsupported | When you burn an opposing Creature, deal 1 additional damage to it. |
| 788 | Pyrovent Fortress | cp7 | Unsupported | FLOOP and remove a burn token from a Creature >>> Deal 3 damage to that Creature. |
| 830 | Frostfire Potion | lol | Unsupported | Burn target Creature. Put an [ATTACK] on another Creature. Freeze a Landscape. |
| 841 | Scorchpion | lol | Unsupported | FLOOP >>> Burn Scorchpion. You may play a Spell with cost 1 from your hand for free. |
| 842 | Conflagration | lol | Unsupported | Deal 1 damage to each opposing Creature for each burn token on that Creature. Draw a card. |
| 843 | Basalt Behemoth | lol | Unsupported | FLOOP >>> Burn an opposing Creature, then deal 1 damage to that Creature for each burn token on Creatures in play. |
| 845 | Firestorm of Phoenixes | lol | Unsupported | When Firestorm of Phoenixes enters play, if you have 1 or fewer cards in your hand, burn each opposing Creature. |
| 848 | Magma Canals | lol | Unsupported | FLOOP >>> Deal 1 damage to opposing Creatures in this Lane for each burn token on Creatures in other Lanes. |
| 851 | Lavafall Retreat | lol | Unsupported | When Lavafall Retreat enters play, burn a Creature in this Lane. Burn any Creature that enters this Lane. |
| 902 | Alumi-Mum | cp11 | Unsupported | FLOOP and flip a coin >>> If heads, put an [ATTACK] on friendly burning Creatures for each burn token on them. If tails, burn Alumi-Mum and ready it. |
| 912 | Dawn Coyote | cp11 | Unsupported | When Dawn Coyote enters play, destroy all opposing Buildings. Burning Creatures you control with 3 or more burn tokens on them target your opponent target your opponent instead of opposing Creatures in their Lane. |
| 916 | GOLB | cp11 | Unsupported | Burn tokens do not damage your Creatures at the start of the turn. Once per turn, the first time you flip a coin, you may burn one of your Creatures or freeze one of your Landscapes. |
| 922 | Flame King | ks3 | Unsupported | When an opposing Creature would take damage from any number of burn tokens at the start of a turn, you may choose to prevent that damage and have their owner put that many cards from the bottom of their deck in time-out instead. |
| 923 | Spitfire Dilo | ks3 | Unsupported | FLOOP and discard a card >>> Burn target Creature a number of times equal to Spitfire Dilo's ATK. Then put an [ATTACK] on Spitfire Dilo. |
| 924 | Catching Feelings | ks3 | Unsupported | Burn target Creature and place this card under it. At the start of your turn, you may place this card underneath an adjacent Creature and burn it. If the Creature above this card would leave play, discard this card. |
| 925 | Trash Fire | ks3 | Unsupported | Discard a card >>> Burn target Creature once for every 5 cards in target discard pile. (Limit: Once per turn.) |
| 937 | Don John | ks3 | Unsupported | Each Creature you control gains "FLOOP & remove an [ATTACK] from this Creature >>> Burn an opposing Creature in this Lane." |
| 939 | Feed the Flames | ks3 | Unsupported | If an opponent controls 2 burning Creatures, put 3 [ATTACK] on target friendly Creature. |
| 940 | Giant's Crucible | ks3 | Unsupported | FLOOP >>> Burn target Creature you control and put an [ATTACK] on it. |
| 959 | Magma Mike | cp10 | Unsupported | When a Creature deals damage to Magma Mike during the Fight Phase, burn that Creature that many times. |
| 963 | Heated Rivalry | cp10 | Unsupported | Choose a Lane with 2 Creatures in it. Put an [ATTACK] on one and burn the other. |
| 1000 | I, Ron | cp11 | Unsupported | Burning Creatures you control have +1 ATK for each other burning Creature you control. |
| 1005 | Ba-Donk! | cp11 | Unsupported | Remove all burn tokens in play and flip an equal number of coins. For each heads, deal 1 damage to all opposing Creatures and players. For each tails, burn target Creature you control. |
| 1010 | Wicker Man | dbt | Unsupported | Each time a Creature is destroyed, burn Wicker Man and an opposing Creature. |
| 1020 | Freezer Burn | ks3 | Unsupported | Deal 2 damage to each Creature with a non-damage token on it. If a Creature was destroyed this way, shuffle Freezer Burn into your deck instead of putting it into your discard pile. |

### [ATTACK] tokens (non-damage tokens; 15 Attack tokens in every 2025 box)

Source: Cryptozoic product contents; Kickstarter update #18 (Adult Finn: "non-damage token manipulation, mainly attack tokens"). Cards in the catalog whose text matches: 63; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (58).

Only cards from the newer sets are listed.

| id | name | set | engine | text |
|---|---|---|---|---|
| 579 | Cherished Cobnoblin | cp7 | Unsupported | Gobble. FLOOP >>> Remove 1 or 2 non-damage tokens from target Creature. Then, place that many [ATTACK] on target friendly Creature. |
| 590 | Boxing Day | cp9 | Unsupported | Put an [ATTACK] on each friendly Creature. |
| 593 | Bull Sigil | cp9 | Unsupported | Put an [ATTACK] on target Creature. If the Creature has 2 or more [ATTACK] on it, you may draw a card. |
| 622 | Juiced Lightning | lol | Unsupported | Heal 2 damage from each of your Creatures. If you have 3 or more Spells in your discard pile, put an [ATTACK] on each of your Creatures. |
| 623 | Kangaroo Bat | cp7 | Unsupported | When Kangaroo Bat damages an opponent, put an [ATTACK] on Kangaroo Bat. |
| 632 | Kangaroo Cat | cp7 | Unsupported | The first time Kangaroo Cat damages an opponent, put an [ATTACK] on Kangaroo Cat. |
| 647 | Prismo KS2 | cp8 | Supported(scripted) | Once per turn, if you have played 2 cards with different Landscape types, you may put an [ATTACK] token on a Creature you control. |
| 658 | Yolked Potion | cp9 | Unsupported | Heal 2 damage from target Creature and put 2 [ATTACK] on it. Then, if that Creature has at least 5 ATK, draw a card. |
| 668 | Sword Horn | cp9 | Unsupported | Put an [ATTACK] on target Creature. Do this again for every 2 Spells in your discard pile. |
| 705 | Brainblades | lol | Unsupported | Put an [ATTACK] on target Creature. Give it an additional [ATTACK] for each other card in your hand. |
| 712 | Puffy Penguin | lol | Unsupported | When you heal damage from Puffy Penguin, put an [ATTACK] on each of your Creatures. |
| 719 | Wandering Workshop | lol | Unsupported | Floop >>> Put an [ATTACK] on a Creature in this Lane. Then move Wandering Workshop below an adjacent Landscape if there is no Building there. |
| 731 | Duskama, the Betrayer | cp9 | Unsupported | When Duskama enters play, each player may discard 1 card to put an [ATTACK] on one of their Creatures. |
| 735 | Triple Threat | cp9 | Unsupported | Put 3 [ATTACK] on target Creature. Discard a card. |
| 742 | Eye Viner | cp9 | Unsupported | When Eye Viner enters play, if you have 3 or more Spells in your discard pile, put 3 [ATTACK] on Eye Viner. |
| 751 | Broog Rider | cp8 | Supported(scripted) | When Broog Rider leaves play, put an [ATTACK] on your Creatures with cost 1. |
| 752 | Lava Ants | cp8 | Supported(scripted) | If you played 2 or more non-LavaFlats cards this turn, put an [ATTACK] on Lava Ants. |
| 766 | Filthflinger | cp8 | Supported(scripted) | When another player discards a card from their hand, put an [ATTACK] on Filthflinger |
| 769 | Kangaroo Pat | cp8 | Supported(scripted) | When Kangaroo Pat damages an opponent, put an [ATTACK] on a friendly Creature. |
| 774 | Scrappy's Salvage Bog | cp8 | Supported(scripted) | The first time another player discards a card from their hand each turn, put an [ATTACK] on a friendly Creature in this Lane. |
| 779 | Heat Leapers | cp7 | Unsupported | When you burn a Creature, put an [ATTACK] on Heat Leapers. |
| 789 | Eloquent Armourdillo | cp7 | Unsupported | When Eloquent Armourdillo replaces a Creature, put an [ATTACK] on it. |
| 791 | Rhinoceros | cp7 | Unsupported | If Rhinoceros is the first card you played this turn, put an [ATTACK] on it. |
| 794 | Darling Cobnoblin | cp7 | Unsupported | Gobble. FLOOP >>> Place an [ATTACK] on target friendly Creature. |
| 811 | Woadic Blazetrail Sprinter | lol | Unsupported | Play Woadic Blazetrail Sprinter only in your rightmost Lane. FLOOP >>> Move this Creature 1 Lane to the left if it is empty. If you do, put an [ATTACK] on it. |
| 830 | Frostfire Potion | lol | Unsupported | Burn target Creature. Put an [ATTACK] on another Creature. Freeze a Landscape. |
| 832 | Bayou Boa | lol | Unsupported | Destroy a Creature you control >>> Put 2 [ATTACK] on Bayou Boa and heal 2 damage from it. |
| 839 | Molten Eyesnek | lol | Unsupported | When Molten Eyesnek enters play, put an [ATTACK] on each Creature with "Eyesnek" in its name. |
| 853 | Motley Otters | lol | Unsupported | When Motley Otters enters play, put an [ATTACK] on it for each different Landscape type among Creatures you control. |
| 855 | Honey Badger | lol | Unsupported | When Honey Badger enters play, if you control 3 other Rainbow Creatures,  put 4 [ATTACK] on Honey Badger.  +1 DEF for each [ATTACK] on Honey Badger. |
| 888 | Edgy Bracelet | cp12 | Unsupported | Put an [ATTACK] on target Creature. Then, put an additional [ATTACK] on it for each card that you control but do not own. |
| 891 | Stalk Exchanger | cp12 | Unsupported | FLOOP and destroy a Creature you control >>> Add [ATTACK] equal to the damage on the destroyed Creature to another Creature you control and exhaust it. |
| 892 | Outstanding in Your Field | cp12 | Unsupported | Put a number of [ATTACK] on a friendly Creature equal to the damage on it. |
| 897 | Mayor Manatee | cp12 | Unsupported | Each time you win a vote, put an [ATTACK] on each Creature you control. Each time you lose a vote, draw a card. |
| 901 | Hallow Knight | ks3 | Unsupported | If the current month has 31 days, put an [ATTACK] on Hallow Knight each time a Creature is destroyed. |
| 902 | Alumi-Mum | cp11 | Unsupported | FLOOP and flip a coin >>> If heads, put an [ATTACK] on friendly burning Creatures for each burn token on them. If tails, burn Alumi-Mum and ready it. |
| 904 | Woadic Spear Master | cp10 | Unsupported | FLOOP >>> Vote to decide who adds an [ATTACK] to a Creature. If you win, add 2 [ATTACK] to a Creature instead. |
| 906 | Cockroach | cp10 | Unsupported | When Cockroach would be dealt damage, flip a coin. If heads, prevent that damage and add an [ATTACK] to Cockroach. If tails, heal HP equal to Cockroach's ATK. |
| 910 | Rabble-Rouser Armourdillo | cp11 | Unsupported | Whump. At the start of the Fight Phase on each of your turns, put an [ATTACK] on each friendly Creature that shares a name with another Creature in play. |
| 914 | Adult Finn | cp10 | Unsupported | At the start of your turn, put an [ATTACK] on Adult Finn. Once per turn: Remove all [ATTACK] from Adult Finn and deal that much damage to any target. |
| 923 | Spitfire Dilo | ks3 | Unsupported | FLOOP and discard a card >>> Burn target Creature a number of times equal to Spitfire Dilo's ATK. Then put an [ATTACK] on Spitfire Dilo. |
| 937 | Don John | ks3 | Unsupported | Each Creature you control gains "FLOOP & remove an [ATTACK] from this Creature >>> Burn an opposing Creature in this Lane." |
| 938 | Forgemaster | ks3 | Unsupported | Discard a card >>> Put a number of [ATTACK] on target friendly Creature equal to the discarded card's cost. (Limit: Once per turn.) |
| 939 | Feed the Flames | ks3 | Unsupported | If an opponent controls 2 burning Creatures, put 3 [ATTACK] on target friendly Creature. |
| 940 | Giant's Crucible | ks3 | Unsupported | FLOOP >>> Burn target Creature you control and put an [ATTACK] on it. |
| 960 | War Pig | ks3 | Unsupported | When War Pig attacks, immediately add an [ATTACK] to it for each Creature you control with "Pig" in its name (including this one). |
| 961 | Woadic Battle Sage | cp10 | Unsupported | The first time you play a Spell each turn, put an [ATTACK] on each friendly Creature. |
| 963 | Heated Rivalry | cp10 | Unsupported | Choose a Lane with 2 Creatures in it. Put an [ATTACK] on one and burn the other. |
| 964 | Pie Eating Contest | cp10 | Unsupported | Put an [ATTACK] on a Creature, then deal damage to it equal to the number of non-damage tokens on it. |
| 965 | Final Push | cp10 | Unsupported | Put up to 3 [ATTACK] Creature cards from your hand in time-out. Put that many on up to that many Creatures you control. |
| 966 | Silo of Plenty | cp10 | Unsupported | The first time each turn that a Creature you control with [ATTACK] on it leaves play, you may move those tokens to Silo of Plenty. At the end of your turn, you may destroy Silo of Plenty to move all [ATTACK] on it to target friend |
| 968 | Woadic Stonesmith | cp10 | Unsupported | FLOOP >>> Put an [ATTACK] on any target. |
| 969 | Mortal Maize Walker | cp10 | Unsupported | If Mortal Maize Walker is on a non-Cornfield Landscape, put an [ATTACK] on it for each damage it receives. |
| 970 | Prize Pig | cp10 | Unsupported | FLOOP >>> Flip target Landscape in this Lane face down until the start of your next turn. If there was a Creature on it, add [ATTACK] to Prize Pig. |
| 973 | Husker Squire | cp10 | Unsupported | When Husker Squire enters play, put an [ATTACK] on a Creature. If that Creature was another Cornfield Creature, put an additional [ATTACK] on it. |
| 974 | Bonnie Thaddeus | cp10 | Unsupported | When Bonnie Thaddeus deals damage, heal that much HP. The first time you heal HP on your turn, put an equal amount of [ATTACK] on Bonnie Thaddeus. |
| 995 | Orderly Hopkins | ks3 | Unsupported | When an opponent casts their first Spell each turn, put an [ATTACK] on Orderly Hopkins. |
| 1015 | Color Pie | cp11 | Unsupported | Put an [ATTACK] on target Creature for each different Landscape type that friendly Creatures have. |

### Voting (2026)

Source: press release 2026-10-27 (voting = committing cards face down); Kickstarter Prince Gumball update. Cards in the catalog whose text matches: 12; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (12).

Vote: each player commits cards face down, the cost on committed cards = votes, most votes wins the effect and puts committed cards in time-out; ties: nobody wins and cards return to hands (Gumball designer diary).

| id | name | set | engine | text |
|---|---|---|---|---|
| 869 | Spineless Fixer | cp12 | Unsupported | Add +1 to your votes when voting. |
| 870 | Election Season | cp12 | Unsupported | For each time you had a vote this turn, deal 1 damage to target Creature. For each Creature destroyed by this effect, draw a card. |
| 871 | Landslide Victory | cp12 | Unsupported | You may resolve the result of a vote ability on a card you control as if you had won without voting. (This counts as performing and winning a vote for card effects as if you had voted 1 and each opponent had voted 0.) |
| 872 | City Hall | cp12 | Unsupported | Add +1 to your votes when voting. Each time you win a vote, deal damage to target Creature equal to the difference between your votes and its owner's votes. |
| 879 | Judge Fudge | cp12 | Unsupported | FLOOP >>> Vote to decide who deals 3 damage to target Creature. If you win, deal 5 damage instead. |
| 897 | Mayor Manatee | cp12 | Unsupported | Each time you win a vote, put an [ATTACK] on each Creature you control. Each time you lose a vote, draw a card. |
| 904 | Woadic Spear Master | cp10 | Unsupported | FLOOP >>> Vote to decide who adds an [ATTACK] to a Creature. If you win, add 2 [ATTACK] to a Creature instead. |
| 934 | Lobbyist | ks3 | Unsupported | Slippery. Whenever you would vote, you may lose 2 HP to add +1 to your votes. (Limit: Once per vote. Must declare when committing cards.) |
| 935 | Joint Decision | ks3 | Unsupported | Slippery. Put Joint Decision beneath target Creature. You win tied votes while Joint Decision is in play. When that Creature leaves play, put Joint Decision in your discard pile. |
| 936 | Sand Bar | ks3 | Unsupported | Slippery. Each time you win a vote, each player draws a card. |
| 991 | Stripped of Benefits | cp10 | Unsupported | Vote to see who chooses a player to remove all non-damage tokens from Creatures they control. If you win, you may put any of those tokens onto any Creatures in play. |
| 1003 | Janitor King | cp11 | Unsupported | When Janitor King enters play, vote to see who heals all damage from their Creatures. If you win, also double the damage on all opposing Creatures. |

### Coin flip (2026)

Source: press release (new coin-flip effects); Kickstarter GOLB update. Cards in the catalog whose text matches: 16; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (14).

Metal coin accessory exists for the flip effects.

| id | name | set | engine | text |
|---|---|---|---|---|
| 876 | Risky Maneauver | cp12 | Unsupported | Flip a coin. If heads, draw a card and you may ready a Creature you control. If tails, put up to 2 Creatures from your discard pile in time-out and put Risky Maneauver on top of your deck. |
| 902 | Alumi-Mum | cp11 | Unsupported | FLOOP and flip a coin >>> If heads, put an [ATTACK] on friendly burning Creatures for each burn token on them. If tails, burn Alumi-Mum and ready it. |
| 905 | Gnarly-Whal Anchor Grinder | cp11 | Unsupported | When this Creature attacks, immediately flip a coin. If heads, draw 2 cards and lose 2 HP. If tails, target player discards cards from the top of their deck equal to the number of frozen Landscapes in play. |
| 906 | Cockroach | cp10 | Unsupported | When Cockroach would be dealt damage, flip a coin. If heads, prevent that damage and add an [ATTACK] to Cockroach. If tails, heal HP equal to Cockroach's ATK. |
| 916 | GOLB | cp11 | Unsupported | Burn tokens do not damage your Creatures at the start of the turn. Once per turn, the first time you flip a coin, you may burn one of your Creatures or freeze one of your Landscapes. |
| 931 | King of Mars | ks3 | Unsupported | When your HP would reach 0, flip a coin. If heads, remove all non-damage tokens from play and set your HP to 1. If tails, set your HP to 7. (Limit: Once per game.) |
| 942 | Fowl Play | ks3 | Unsupported | Flip a coin. If heads, target opponent has 1 less action next turn. If tails, gain an action. Remove this card from the game. |
| 943 | Home Turf | ks3 | Unsupported | If you have 10 HP or less, you may choose to flip coins a second time. You may take the second result instead. If it is the same result, heal 1 HP. (Each flip and result count for card effects.) |
| 981 | Riverboat Casino | ks3 | Unsupported | FLOOP and flip a coin >>> If heads, you may heal an amount of damage from target friendly Creature equal to the total cost of all opposing Creatures. If tails, you may do the same, but equal to the total cost of all friendly Creat |
| 1001 | Skate Park | cp11 | Unsupported | The first time time you flip a coin on your turn, heal 2 damage from target Creature. |
| 1002 | Clamera Man | cp11 | Unsupported | Friendly players may play Creatures on frozen Landscapes. Each turn, the first time you flip a coin and the result is tails, freeze all Landscapes in target Lane. |
| 1004 | Drop In | cp11 | Unsupported | The next time you would flip a coin this turn, you may lose 2 HP to choose to flip it again. You may take the second result instead. If it is the same result, freeze a Landscape. Each flip and result count for card effects.) |
| 1005 | Ba-Donk! | cp11 | Unsupported | Remove all burn tokens in play and flip an equal number of coins. For each heads, deal 1 damage to all opposing Creatures and players. For each tails, burn target Creature you control. |
| 1006 | The Road Less Traveled | cp11 | Unsupported | The first time you flip a coin on your turn, you may guess the result of the toss before you flip. If correct, draw a card. If incorrect, look at the bottom card of your deck. You may put that card on the top of your deck or into  |

### Time-out zone (2026)

Source: press release (a new time-out zone used as a cost, for removal and for recursion). Cards in the catalog whose text matches: 19; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (19).

New zone; cards put there as a cost, returned by other effects. Engine has no such zone.

| id | name | set | engine | text |
|---|---|---|---|---|
| 876 | Risky Maneauver | cp12 | Unsupported | Flip a coin. If heads, draw a card and you may ready a Creature you control. If tails, put up to 2 Creatures from your discard pile in time-out and put Risky Maneauver on top of your deck. |
| 877 | Social Anxiety | cp12 | Unsupported | If an opponent controls more Creatures than you, draw 2 cards and ready a Creature. Put this card in time-out. |
| 878 | Quokka | cp12 | Unsupported | At the end of your turn, you may return a card you own from time-out to the bottom of your deck. |
| 880 | Prince Gumball | cp12 | Unsupported | Once per turn, the first time you put a card in time-out, draw a card. |
| 885 | The Under-Taker | cp12 | Unsupported | Once per turn, you may put the bottom card from an opponent's deck in time-out. You may play it now for free as a Rainbow card. |
| 886 | Cat Burglar | cp12 | Unsupported | FLOOP >>> Reveal the top card of target opponent's deck. You may play it now as a Rainbow card. If you choose not to, put it in time-out, then they lose HP equal to its cost. |
| 896 | Research Center | cp12 | Unsupported | FLOOP >>> Return a card in time-out to the bottom of its owner's deck and draw a card. |
| 898 | Street Urchins | cp12 | Unsupported | When Street Urchins damages an opponent, you may put a 0-cost card from their discard pile in your time-out. You may play it as a Rainbow card. |
| 899 | Mission Control | cp12 | Unsupported | FLOOP >>> Target card you own in time-out gains Slippery until the end of your turn. (It can be played while in time-out as if it were in your hand.) |
| 907 | Archeologist Archaeopteryx | cp11 | Unsupported | Slippery. When this Creature enters play, you may put a Creature you own with cost 1 or less from time-out into play on an empty Landscape you control. When this Creature is defeated, you may put it in time-out instead of your dis |
| 909 | Wee Shanks | cp10 | Unsupported | FLOOP and put the bottom card of your deck in time-out >>> Deal damage to any target equal to that card's cost +1. |
| 922 | Flame King | ks3 | Unsupported | When an opposing Creature would take damage from any number of burn tokens at the start of a turn, you may choose to prevent that damage and have their owner put that many cards from the bottom of their deck in time-out instead. |
| 965 | Final Push | cp10 | Unsupported | Put up to 3 [ATTACK] Creature cards from your hand in time-out. Put that many on up to that many Creatures you control. |
| 975 | Tray, Chiller Cola CEO | cp10 | Unsupported | Instead of discarding a card to remove a frozen token, opponents must now put a card from their hand in time-out, then lose HP equal to its cost. |
| 979 | Chuck | cp10 | Unsupported | Lose any amount of HP and put that many cards from your hand in time-out >>> Deal that much damage to any target. |
| 989 | Tom, a Hawk | cp10 | Unsupported | FLOOP >>> Return a card you own from time-out to the bottom of your deck and heal HP equal to its cost. |
| 992 | Cold Caller | cp10 | Unsupported | At the start of your turn, you may look at the top card of your deck. You may draw it and lose 2 HP. If you do not, put it in time-out. |
| 1014 | Potion Explosion | cp11 | Unsupported | Put each Spell in your discard pile in time-out. Deal damage to all opposing Creatures equal to the number of Spells put in time-out this way. |
| 1019 | Powder Keg Factory | cp11 | Unsupported | After the Fight Phase on your turn, you may put Powder Keg Factory and 5 cards from your hand in time-out to ready all exhausted Creatures you control. Then, there is a second Fight Phase this turn. |

### Slippery (2026): can be played straight from time-out

Source: press release. Cards in the catalog whose text matches: 8; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (8).

The engine only strips the word "Slippery." from the text, it has no time-out zone to play from.

| id | name | set | engine | text |
|---|---|---|---|---|
| 873 | 1-Dimensional Eel | cp12 | Unsupported | Slippery. When 1-Dimension Eel enters play from anywhere other than your hand, draw a card. |
| 874 | 2-Dimensional Eel | cp12 | Unsupported | Slippery. When 2-Dimension Eel enters play, deal 2 damage to any target. |
| 875 | 4-Dimensional Eel | cp12 | Unsupported | Slippery. When 4-Dimension Eel enters play, target opponent loses HP equal to the difference in your hand sizes. |
| 907 | Archeologist Archaeopteryx | cp11 | Unsupported | Slippery. When this Creature enters play, you may put a Creature you own with cost 1 or less from time-out into play on an empty Landscape you control. When this Creature is defeated, you may put it in time-out instead of your dis |
| 934 | Lobbyist | ks3 | Unsupported | Slippery. Whenever you would vote, you may lose 2 HP to add +1 to your votes. (Limit: Once per vote. Must declare when committing cards.) |
| 935 | Joint Decision | ks3 | Unsupported | Slippery. Put Joint Decision beneath target Creature. You win tied votes while Joint Decision is in play. When that Creature leaves play, put Joint Decision in your discard pile. |
| 936 | Sand Bar | ks3 | Unsupported | Slippery. Each time you win a vote, each player draws a card. |
| 1025 | Dusty Navigator | ks3 | Unsupported | Slippery. FLOOP >>> You may look at the top 4 cards of your deck. Select one card, shuffle the rest into your deck, and put the selected card on top of your deck. |

### Whump

Source: card text (older keyword). Cards in the catalog whose text matches: 8; listed below: those in sets cp7/cp8/cp9/cp10/cp11/cp12/dbt/2v2/ks3/lol (8).

Stripped as a heading by the compiler; the rest of the text is parsed on its own.

| id | name | set | engine | text |
|---|---|---|---|---|
| 596 | Courageous Armourdillo | cp7 | Supported | Whump. When Courageous Armourdillo defeats an opposing Creature, you heal 2 HP and deal 2 damage to target opponent. |
| 645 | Persuasive Armourdillo | lol | Unsupported | Whump. FLOOP >>> Your next Spell is free. |
| 714 | Valiant Armourdillo | cp7 | Unsupported | Whump. When Valiant Armourdillo is played from your hand, destroy an opposing Creature in its Lane. |
| 792 | Gracious Armourdillo | cp7 | Unsupported | Whump. When an opposing Creature attacks, you may choose to have it attack Gracious Armourdillo instead. |
| 793 | Genteel Armourdillo | cp7 | Unsupported | Whump. When an opposing Creature attacks, you may choose to have it attack Genteel Armourdillo instead. |
| 802 | Polished Armourdillo | cp7 | Unsupported | Whump. Your other Creatures with Whump cost 1 less to play. |
| 825 | Courtly Armourdillo | lol | Unsupported | Whump. When Courtly Armourdillo enters play from your hand, deal 8 damage to each other Creature. |
| 910 | Rabble-Rouser Armourdillo | cp11 | Unsupported | Whump. At the start of the Fight Phase on each of your turns, put an [ATTACK] on each friendly Creature that shares a name with another Creature in play. |

### Not representable at all in the engine (card types)

- Overlord / Curse / Barrier (`Card.hpp` type ids 6/7/8): DarkLands cards. The database `/api/cards` holds none (set `dl1` exists in `/api/cards/sets` with 0 cards; DarkLands cards live under `https://www.carddweeb.com/Darklands/CardDatabase`), so none of them is in `cards_cache.json`.
- Heroes: 73 of the 77 hero cards (all but ids 647, 670, 113, 114) have no effect in the engine.
- Components with no engine representation: Burn tokens, Attack tokens, Hero tokens, Overlord tiles/tokens, Difficulty cards, DarkLands Landscape row.
