# Adventure Time: Card Wars - published player-deck inventory

**Cut-off date: 2026-11-19.** Research only (no C++ or build data touched). Everything below was fetched on that date. Machine-readable companion: `research/decks_candidate.json`; engine impact: `research/unsupported_cards.md`.

## 0. Bottom line

* **22 complete 40-card lists exist** with exact copy counts (sum checked = 40 for every one): the 12 original Collector's Pack decks, the 4 Doubles Tournament decks, and the 6 decks of the 2025 line (Flame Princess, Fern, Peppermint Butler, Magic Man, Prismo, The Lich).
* **Evidence tiers**: tier A = a list printed by the publisher (Cryptozoic) that I read myself; tier B = the Card Dweeb "Official Deck Lists" account (third party, self-labelled official). 16 decks are tier A (14 identical to the database card by card; Marceline and Cake differ in ONE slot each, see section 8). The 6 decks of the 2025 line are tier B only.
* **Not published at the cut-off**: all 6 decks of the three 2026 Collector's Packs (campaign still running, pre-release), the 2 decks of the Enchiridion Battle Box (announced only), and an edition-specific list of the original 2016 Doubles Tournament.
* **The 4 existing entries of `build/data/decks.json` are wrong** (6 to 11 copy-count/card differences each, same hero ids; `verified:false` was right). The real lists are in the JSON file (ids `prismo`, `the_lich`, `princess_bubblegum`, `lumpy_space_princess`).
* **Engine**: only 4 of the 22 lists are fully executable today (cp3 PB/LSP and cp8 Prismo/Lich); the 4 Doubles decks cannot be loaded at all (Teamwork cards) and Jake (duel) contains Husker Knight, which the catalog loader drops. See `unsupported_cards.md`.

## 1. Definitions

* `status`: `full-list` (all 40 cards with copies, arithmetic shown) / `partial` (something certain, no complete list) / `announced-only` / `reconstruction` (none used: no list in this file is a reconstruction) / `no-deck-in-product`.
* `verified:true` (JSON) = full list whose arithmetic I checked AND no unresolved conflict. It does not mean "matched to a physical insert"; use `evidence_tier` / `publisher_confirmed` for that.
* Copy counts are never inferred. Where a count is unknown the record says so and `cards` is empty.

## 2. Master table: product -> edition -> deck -> status

Tier A* = publisher PDF with one conflicting slot. "Shared entry" = the same JSON entry serves every printing because no source distinguishes them (identity across printings is proven only where noted).

| Product | Edition | Deck (hero id; Landscapes) | Status | Tier | JSON id | Notes |
|---|---|---|---|---|---|---|
| Collector's Pack: Finn vs. Jake | all printings, one shared entry | Finn (hero 22; BluePlains) | full-list | A publisher list = B database | `finn` | Original 2014 print: list printed in the 2014 rulebook ("OFFICIAL DECK LIST"); 2025 relaunch print (Cryptozoic store, Aug 2025): no separate list; FAQ says reprints are the same as the 10th Anniversary printing; Ultimate Collection (2025): covered by the 2023 Deck Breakdown PDF |
| Collector's Pack: Finn vs. Jake | all printings, one shared entry | Jake (hero 23; Cornfield) | full-list | A publisher list = B database | `jake_duel` | Original 2014 print: list printed in the 2014 rulebook ("OFFICIAL DECK LIST"); 2025 relaunch print (Cryptozoic store, Aug 2025): no separate list; FAQ says reprints are the same as the 10th Anniversary printing; Ultimate Collection (2025): covered by the 2023 Deck Breakdown PDF |
| Collector's Pack: BMO vs. Lady Rainicorn | all printings, one shared entry | BMO (hero 69; UselessSwamp) | full-list | A publisher list = B database | `bmo` | Original print; Ultimate Collection: no standalone store page at cut-off; list from the 2023 Deck Breakdown PDF |
| Collector's Pack: BMO vs. Lady Rainicorn | all printings, one shared entry | Lady Rainicorn (hero 70; SandyLands) | full-list | A publisher list = B database | `lady_rainicorn` | Original print; Ultimate Collection: no standalone store page at cut-off; list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Princess Bubblegum vs. Lumpy Space Princess | all printings, one shared entry | Princess Bubblegum (hero 114; NiceLands) | full-list | A publisher list = B database | `princess_bubblegum` | Original print; Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Princess Bubblegum vs. Lumpy Space Princess | all printings, one shared entry | Lumpy Space Princess (hero 113; BluePlains/UselessSwamp) | full-list | A publisher list = B database | `lumpy_space_princess` | Original print; Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Ice King vs. Marceline | all printings, one shared entry | Ice King (hero 162; IcyLands) | full-list | A publisher list = B database | `ice_king` | Original print; Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Ice King vs. Marceline | all printings, one shared entry | Marceline (hero 163; UselessSwamp/NiceLands) | full-list | A* publisher PDF, 1 slot conflicts | `marceline` | Original print; Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Lemongrab vs. Gunter | all printings, one shared entry | Lemongrab (hero 210; Cornfield/SandyLands) | full-list | A publisher list = B database | `lemongrab` | Original print; Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Lemongrab vs. Gunter | all printings, one shared entry | Gunter (hero 211; BluePlains/IcyLands) | full-list | A publisher list = B database | `gunter` | Original print; Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Fionna vs. Cake | all printings, one shared entry | Fionna (hero 265; BluePlains) | full-list | A publisher list = B database | `fionna` | Original 2016-03-30 print: no separate list; 2025 relaunch print (Aug 2025); Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Collector's Pack: Fionna vs. Cake | all printings, one shared entry | Cake (hero 266; Cornfield) | full-list | A* publisher PDF, 1 slot conflicts | `cake` | Original 2016-03-30 print: no separate list; 2025 relaunch print (Aug 2025); Ultimate Collection: list from the 2023 Deck Breakdown PDF |
| Ultimate Collection | 2025 (Kickstarter 10th Anniversary content) | the 12 decks above | full-list (shared) | A / A* | the 12 ids above | Product page: 12 Hero cards, 480 standard cards (= 12 x 40), 48 Landscape tiles (= 12 x 4). Counts are consistent; no per-deck list is printed on the product page. |
| Doubles Tournament | Deluxe Edition (2025) | Jake (Doubles) (hero 315; Cornfield/NiceLands) | full-list | A publisher list = B database | `jake_doubles` | Teamwork cards: Solidarity, Cooperation, Collaboration |
| Doubles Tournament | Deluxe Edition (2025) | Charlie (hero 316; BluePlains/NiceLands) | full-list | A publisher list = B database | `charlie` | Teamwork cards: Fellowship, Contribution, Communication |
| Doubles Tournament | Deluxe Edition (2025) | Grand Prix (hero 317; SandyLands/IcyLands) | full-list | A publisher list = B database | `grand_prix` | Teamwork cards: Camaraderie, Assistance, Collaboration |
| Doubles Tournament | Deluxe Edition (2025) | Moniker (hero 318; UselessSwamp/IcyLands) | full-list | A publisher list = B database | `moniker` | Teamwork cards: Coordination, Synchronization, Communication |
| Doubles Tournament | Original (Q3 2016) | Jake (Doubles) (hero n/a; Cornfield/NiceLands) | partial | - | `jake_doubles_original_2016` | No edition-specific list found; likely identical to Deluxe, not proven |
| Doubles Tournament | Original (Q3 2016) | Charlie (hero n/a; BluePlains/NiceLands) | partial | - | `charlie_original_2016` | No edition-specific list found; likely identical to Deluxe, not proven |
| Doubles Tournament | Original (Q3 2016) | Grand Prix (hero n/a; SandyLands/IcyLands) | partial | - | `grand_prix_original_2016` | No edition-specific list found; likely identical to Deluxe, not proven |
| Doubles Tournament | Original (Q3 2016) | Moniker (hero n/a; UselessSwamp/IcyLands) | partial | - | `moniker_original_2016` | No edition-specific list found; likely identical to Deluxe, not proven |
| Collector's Pack: Flame Princess vs. Fern (cp7) | 2025 Kickstarter line, retail release 2026-04-07 | Flame Princess (hero 606; LavaFlats) | full-list | B database only | `flame_princess` | Landscape types match the Cryptozoic product-page tile counts |
| Collector's Pack: Flame Princess vs. Fern (cp7) | 2025 Kickstarter line, retail release 2026-04-07 | Fern (hero 605; Cornfield/NiceLands) | full-list | B database only | `fern` | Landscape types match the Cryptozoic product-page tile counts |
| Collector's Pack: Prismo vs. The Lich (cp8) | 2025 Kickstarter line, retail release 2026-04-07 | Prismo (hero 647; BluePlains/Cornfield/SandyLands/LavaFlats) | full-list | B database only | `prismo` | Landscape types match the Cryptozoic product-page tile counts |
| Collector's Pack: Prismo vs. The Lich (cp8) | 2025 Kickstarter line, retail release 2026-04-07 | The Lich (hero 670; UselessSwamp/IcyLands) | full-list | B database only | `the_lich` | Landscape types match the Cryptozoic product-page tile counts |
| Collector's Pack: Peppermint Butler vs. Magic Man (cp9) | 2025 Kickstarter line, retail release 2026-04-07 | Peppermint Butler (hero 644; UselessSwamp/LavaFlats) | full-list | B database only | `peppermint_butler` | Landscape types match the Cryptozoic product-page tile counts |
| Collector's Pack: Peppermint Butler vs. Magic Man (cp9) | 2025 Kickstarter line, retail release 2026-04-07 | Magic Man (hero 634; SandyLands/NiceLands) | full-list | B database only | `magic_man` | Landscape types match the Cryptozoic product-page tile counts |
| Collector's Pack: Adult Finn vs. Hunson Abadeer | 2026 Kickstarter, PRE-RELEASE | Adult Finn (hero 914; BluePlains/Cornfield/LavaFlats) | partial | - | `adult_finn` | hero known, Landscape types known; no list |
| Collector's Pack: Adult Finn vs. Hunson Abadeer | 2026 Kickstarter, PRE-RELEASE | Hunson Abadeer (hero 915; ?) | partial | - | `hunson_abadeer` | hero known, Landscape types NOT found; no list |
| Collector's Pack: GOLB vs. Banana Guard | 2026 Kickstarter, PRE-RELEASE | GOLB (hero 916; LavaFlats/IcyLands) | partial | - | `golb` | hero known, Landscape types known; no list |
| Collector's Pack: GOLB vs. Banana Guard | 2026 Kickstarter, PRE-RELEASE | Banana Guard (hero 917; NiceLands/UselessSwamp/SandyLands) | partial | - | `banana_guard` | hero known, Landscape types known; no list |
| Collector's Pack: Prince Gumball vs. Marshall Lee | 2026 Kickstarter, PRE-RELEASE | Prince Gumball (hero 880; BluePlains/SandyLands) | partial | - | `prince_gumball` | hero known, Landscape types known; no list |
| Collector's Pack: Prince Gumball vs. Marshall Lee | 2026 Kickstarter, PRE-RELEASE | Marshall Lee (hero 883; UselessSwamp/Cornfield) | partial | - | `marshall_lee` | hero known, Landscape types known; no list |
| Enchiridion Battle Box (2026 add-on) | PRE-RELEASE | deck 1 of "two decks" (unnamed) | announced-only | - | `enchiridion_battle_box_deck_1` | identity of the decks not stated |
| Enchiridion Battle Box (2026 add-on) | PRE-RELEASE | deck 2 of "two decks" (unnamed) | announced-only | - | `enchiridion_battle_box_deck_2` | identity of the decks not stated |

Non-deck products (hero-only, booster, promo, expansion) are in section 7.

## 3. Edition comparison

* **Finn vs. Jake**: the original 2014 rulebook's printed "Official Deck List" (read from the scan, Internet Archive item `adventure-time-card-wars-ruleset`, PDF page 7) and the 2023 Deck Breakdown PDF give the SAME 40 cards for Finn and the SAME 40 for Jake as the database (4 Landscapes each). So for these two decks there is evidence of an unchanged list between the 2014 print and the Ultimate Collection era. The 2014 rulebook prints "Wood Blood / Wood Talisman / Wood Mobile Home / Struzann Jinn"; the database spells them "Woad ..." / "Struzann Djinn".
* **Other 10 original decks**: only the 2023 Deck Breakdown PDF exists (Ultimate Collection era). Original (2014-2016) prints of BMO/Lady, PB/LSP, Ice King/Marceline, Lemongrab/Gunter and Fionna/Cake: no per-print list found. Spelling variants in the PDF that are not real differences: Struzann Jinn/Djinn, Blond/Blonde MerWitch, Fairy Shepard/Shepherd, Grape Djini/Djinni, Blueberry Djini/Djinni (the PDF keeps the old printed spelling).
* **Kickstarter FAQ (2026 campaign, last updated 2026-10-22)**, paraphrased: previously released products are meant to be essentially as in the 10th Anniversary campaign (wording on many cards was updated there, gameplay kept), except that all foil cards were dropped (card bending) and printing corrections such as the Doubles Twinsies card were applied; the publisher is considering rewording a handful of existing cards. So composition is stated unchanged, wording is not.
* **Ultimate Collection first printing** also shipped 112 non-foil replacement cards (107 booster cards + 2 Pig + 3 Cyclops per the replacement product page); Doubles Deluxe first printing shipped a replacement "Twinsies" card (wrong art). Neither changes a deck list.
* **Doubles Tournament**: original (Q3 2016 solicitation) = 160 game cards, 16 Landscapes, 4 Heroes. Deluxe product page = 164 standard game cards + replacement Twinsies, 16 Landscapes, 4 Heroes + 9 bonus heroes. The Deluxe RULEBOOK says the box holds 4 decks of 40 cards and prints four 40-card lists (160). The 4-card gap between the product page (164) and the rulebook (160) is unexplained. The Deluxe rulebook and the 2023 PDF give identical lists.

## 4. Doubles Tournament detail (publisher rulebook, page 12; identical to the 2023 PDF)

Teams (rulebook p.3): Jake + Charlie are Team Dignified; Grand Prix + Moniker are the After School Program. Each team has 40 HP. Each player owns one 40-card deck of which 3 cards are Teamwork cards; a player may control one Teamwork card at a time and it does not occupy a Lane (solicitation p.2).

| Player | Hero (id) and text | Landscapes (2 tiles each) | Teamwork cards in the 40 (id) | Distinct cards / copies |
|---|---|---|---|---|
| Jake (Doubles) | Doubles Jake (315): Once during your turn, when a Creature you control damages an opponent, you may deal 1 damage to target Creature in one of your Lanes. | Cornfield x2, NiceLands x2 | Solidarity (409), Cooperation (411), Collaboration (413) | 31 / 40 |
| Charlie | Charlie (316): Once during your turn, you may move a Creature you control to an adjacent empty Landscape. | BluePlains x2, NiceLands x2 | Fellowship (408), Contribution (412), Communication (414) | 30 / 40 |
| Grand Prix | Grand Prix (317): Once during your turn, you may put a Creature you played this turn back into your hand, then play it for free and put 3 damage on it. | SandyLands x2, IcyLands x2 | Camaraderie (405), Assistance (407), Collaboration (413) | 32 / 40 |
| Moniker | Moniker (318): Once during your turn, you may ready a Flooped Creature. | UselessSwamp x2, IcyLands x2 | Coordination (406), Synchronization (410), Communication (414) | 32 / 40 |

Teamwork cards shared by two decks (same card id in both): Collaboration (413) in Jake and Grand Prix; Communication (414) in Charlie and Moniker. Doubles Jake (hero id 315) is a different card from duel Jake (hero id 23) and the two decks share no card id.

## 5. 2025 line (retail release 2026-04-07)

Cryptozoic product pages (fetched through the Shopify `products.json` feed; the HTML pages return HTTP 429 to scripts): each pack = 2x 40-card decks (80 cards), 8 Landscape tiles, 2 oversized Hero cards, generic HP tracker, 3 Hero tokens, 15 Attack tokens, Burn tokens (18 in FP/Fern and PB/MM; none listed for Prismo/Lich: 5 Frozen tokens instead), HP tokens, rulebook. WonderCon 2026 (Mar 27-29) listed all three as new releases. Stock at the cut-off: FP/Fern and PB/MM available, Prismo/Lich sold out.

| Pack | Tiles on the product page | Deck | Landscapes in the list | Match |
|---|---|---|---|---|
| Flame Princess vs. Fern | 4 LavaFlats, 2 NiceLands, 2 Cornfield | Flame Princess | 4 LavaFlats | yes |
| | | Fern | 2 Cornfield + 2 NiceLands | yes |
| Peppermint Butler vs. Magic Man | 2 LavaFlats, 2 Useless Swamp, 2 SandyLands, 2 NiceLands | Peppermint Butler | 2 Useless Swamp + 2 LavaFlats | yes |
| | | Magic Man | 2 SandyLands + 2 NiceLands | yes |
| Prismo vs. The Lich | 1 Cornfield, 1 LavaFlats, 1 Blue Plains, 1 SandyLands, 2 Useless Swamp, 2 IcyLands | Prismo | Blue Plains, Cornfield, SandyLands, LavaFlats (1 each) | yes |
| | | The Lich | 2 Useless Swamp + 2 IcyLands | yes |

No publisher list exists for these six at the cut-off (tier B only). Hero card ids in the database carry a "KS2" suffix for Peppermint Butler, Magic Man, Prismo and The Lich (e.g. Prismo 647) and are different cards from the Hero Pack versions (Prismo 562, Magic Man 561).

## 6. 2026 campaign: Adventure Time Card Wars 2026 (Kickstarter)

Status on 2026-11-19 (Kickstarter page read in a real browser; scripts get HTTP 403): live, **6 days to go** (ends Wed 2026-11-25), US$1,124,038 from 3,589 backers, 53 stretch goals unlocked (update of Nov 17). Announced by ICv2 on 2026-09-30; press release 2026-10-27. **Nothing has shipped: every row below is PRE-RELEASE.** Per the press release each pack has 2 oversized Heroes, 80 game cards, 8 Landscape tiles, tokens and an HP tracker. The pre-launch update "First Collector's Pack Heroes Reveal!" (post 4827097, date not read) says the Gumball/Marshall Lee pack is the 12th Collector's Pack and that packs 10 and 11 debut in the same campaign (matches database codes cp10/cp11/cp12).

| Pair (database set) | Announced? | Full list published? | Released? | Landscape types published | Hero ids / texts in the database | Cards previewed (membership, both decks, no counts) |
|---|---|---|---|---|---|---|
| Adult Finn vs. Hunson Abadeer (cp10) | yes (press release 2026-10-27) | NO | NO - PRE-RELEASE | Adult Finn: Blue Plains, Cornfield, LavaFlats (KS update #18, 2026-11-04; tile split not published). Hunson: not found | 914 Adult Finn, 915 Hunson Abadeer | 30 of ~80 |
| GOLB vs. Banana Guard (cp11) | yes | NO | NO - PRE-RELEASE | GOLB: LavaFlats + IcyLands ("Oh My Glob... It's GOLB!", 2026-11-10). Banana Guard: NiceLands, Useless Swamp, SandyLands ("A Hero Who's Bananas!", 2026-11-13) | 916 GOLB, 917 Banana Guard | 20 of ~80 |
| Prince Gumball vs. Marshall Lee (cp12) | yes | NO | NO - PRE-RELEASE | Gumball: Blue Plains + SandyLands. Marshall Lee: Useless Swamp + Cornfield (Kickstarter designer-diary updates, late Oct 2026) | 880 Prince Gumball, 883 Marshall Lee | 31 of ~80 |

The backers-only updates (e.g. #30 2026-11-14, "What's in the Black Friday Hero Pack?!") could not be read. A Kickstarter backer comment guesses a 2/1/1 tile split for Adult Finn; that is a guess, not recorded. New mechanics introduced by the 2026 packs (voting, time-out zone, coin flips, Slippery, burn/attack tokens) are listed with card names in `unsupported_cards.md` section 6.

Other 2026 campaign items: **Enchiridion Battle Box** (press release: two decks, Landscapes and tokens in a book-style box, plus a fan-chosen borderless alternate-art BMO Hero): announced-only, deck identity unknown (could be re-packaged existing decks). **Doubles Trouble Booster Collection**: 80 cards (30 Teamwork + 50 team-focused), usable in standard decks, no deck. **DarkLands: Rise of the Dark Pig**: 4 new DarkLands Landscapes + Frost Barrier (announced). **2026 Black Friday Hero Pack**, Day-1 alternate-art Finn and Jake hero promos, metal coins, plush pouches, playmats, BMO holder faceplates, tuck boxes, Collector's Storage Box: Showdown Edition, "2026 Stretch Goals Box": accessories/heroes/cards, none documented as a deck.

## 7. Expansions, boosters, promos: what each contains

| Product | Fixed player deck? | Landscape piles? | What it adds |
|---|---|---|---|
| For the Glory! Booster Collection (set ftg) | no | no | cards: 107 different cards, 1 copy each, no heroes, no landscapes (set ftg in the database: 97 cards; the other 10 of the 107 are not identified by set) |
| Lands of Legend Booster Collection (set lol) | no | no | cards: 80 cards (45 common, 25 uncommon, 10 rare), 1 of every card, no heroes, no landscapes |
| Hero Pack (set hp1) | no | no | heroes: 9 oversized heroes: Abracadaniel, Billy, Cosmic Owl, Huntress Wizard, Magic Man, Prismo, Ricardio, Susan Strong, Tree Trunks (ids 557-565) |
| Doubles Tournament Deluxe Edition - 9 bonus heroes | no | no | heroes: 9 Extra Heroes (the Hero Pack heroes), not a deck |
| DarkLands Cooperative Expansion (set dl1; carddweeb has a separate /Darklands/CardDatabase) | no | 4 DarkLands tiles (The Portal, The Forest, The Road, The Moat) | player_decks: 0; landscape_piles: 4 DarkLands Landscape Tiles (The Portal, The Forest, The Road, The Moat), always in that order, placed between the two players; opponent_side: 44 DarkLands Creature cards (4 faction decks of 10 + 4 Darklings), 40 Curse cards, 5 Barrier, 2 Difficulty cards, 4 Overlord tiles (99 HP overlord), 3 Overlord tokens; players_use: their own Card Wars decks, 25 HP each, with matching Landscapes and a Hero |
| DarkLands: Rise of the Dark Pig Expansion (Kickstarter 2026) | no | 4 new DarkLands tiles + Frost Barrier (announced) | landscape_piles: 4 new DarkLands Landscapes + Frost Barrier (announced) |
| 2025 Stretch Goals Box (Kickstarter exclusive; released 2026-06-02) | no | no | heroes: 12 KS heroes + 1 promo hero + 1 blank hero; 13 hero tokens; cards: 84 KS game cards, 6 promo cards, 3 blank game cards; darklands: complete DarkLands Cooperative Expansion + 1 KS Overlord tile, 10 KS Creatures, 5 Curses, 2 Barriers |
| Gen Con 2026 Convention Hero Pack | no | no | cards: 10 cards: 1 oversized Starchy hero + 3 copies of 3 exclusive game cards (9 cards) |
| Promo cards (The Pig foil, The Pigs, The Pigsty, The Snail hero and other single promos; set promo) | no | no | cards: single promo cards / heroes |
| Doubles Trouble Booster Collection (Kickstarter 2026; set dbt) | no | no | cards: 80 all-new cards: 30 Teamwork cards (aimed at giving every Landscape type a Teamwork option, per the press release) + 50 team-focused cards; usable in standard decks |
| Ultimate Collection (Cryptozoic, 2025) | YES: 12 decks (see section 2) | see note | decks: 12 original Collector's Pack decks (480 standard game cards = 12 x 40; 12 hero cards; 48 Landscape tiles = 12 x 4); extras: 8 KS heroes, 1 promo hero, 54 new KS cards, 11 promo cards, 107 For the Glory! booster cards |

A bonus hero, a booster selection or a "start your new deck" nucleus (Gen Con 2026 Hero Pack: Starchy + 3 copies of 3 cards) is NOT a deck and none is entered as one.

## 8. Existing build/data/decks.json (4 entries) vs the published lists

All four have `verified:false` and a note saying the copy counts were reconstructed. Hero ids match the published lists; Landscape multisets match (order differs).

| Existing id | Published list | Existing 40 cards vs published: differences (existing -> published copies) |
|---|---|---|
| `prismo` | `prismo` (tier B) | 11 differences: Broog Rider 2->1; Carrier Crab 1->2; Chameleon 1->2; Clampire, Sanguine Shell 0->1; Duplicast Sorcerer 2->1; Galeblade Tornado 2->1; Grim Exchange 0->2; Kangaroo Pat 1->0; Killer Stilts 2->1; Wellspring Apartments 1->2; Zebracorn Seige Shucker 2->1 |
| `lich` | `the_lich` (tier B) | 8 differences: Clampire, Sanguine Shell 2->0; Coldclaw Avalancheetah 1->2; Frostcrown Avalancheetah 2->1; Grim Exchange 1->0; Kangaroo Pat 0->2; Lambpire, Fanged Fluff 1->2; Waterfall of Swords 1->2; Whiteout 2->1 |
| `bubblegum` | `princess_bubblegum` (tier A) | 6 differences: Apple Pieclops 1->2; Blood Fortress 0->1; Celestial Castle 2->1; Ms. Fluff 2->1; Wall of Chocolate 1->2; Windmill of Health 2->1 |
| `lsp` | `lumpy_space_princess` (tier A) | 8 differences: Blood Fortress 2->1; Fatapillar 1->2; Future Scholar 1->2; Grape Djinni 1->2; Headphone Jerk 2->1; Night Tower 2->1; Pyramidia 2->1; Steakchop 1->2 |

Recommendation (not applied; outside `research\`): replace those four entries by the `cards`/`landscapes`/`hero` of the JSON entries. Prismo/The Lich are tier B (the only source), PB/LSP are tier A. Note `src/gui_main.cpp:2461` states in Portuguese that copy counts were reconstructed; that text would then be outdated.

## 9. Conflicts and discrepancies

1. **Marceline deck**: the publisher "Deck Breakdown" PDF prints Nightmare Fuel x1 where Card Dweeb has Blood Transfusion (id 195) x1: one slot, same copy count. The publisher names (Nightmare Fuel, Sharp Guy) are neither in the 1003-card catalog nor in the image repository; the database cards exist with images. Decision: `cards` keeps the database id, `verified:false`, conflict recorded in the JSON. Not resolvable from the available sources (a rename or replacement in the 10th Anniversary printing, or a mistake in the infographic). Evidence for trusting the PDF elsewhere: it matches the database exactly on the other 39 slots of this deck and on all other decks.
2. **Cake deck**: the publisher "Deck Breakdown" PDF prints Sharp Guy x1 where Card Dweeb has Mr. Slicer (id 287) x1: one slot, same copy count. The publisher names (Nightmare Fuel, Sharp Guy) are neither in the 1003-card catalog nor in the image repository; the database cards exist with images. Decision: `cards` keeps the database id, `verified:false`, conflict recorded in the JSON. Not resolvable from the available sources (a rename or replacement in the 10th Anniversary printing, or a mistake in the infographic). Evidence for trusting the PDF elsewhere: it matches the database exactly on the other 39 slots of this deck and on all other decks.
3. Product-page contents of the Doubles Deluxe say 164 standard cards; its rulebook lists 160 (4 x 40). Unresolved.
4. Cryptozoic's Finn vs. Jake and Fionna vs. Cake pages link a "Justice League Dark" rulebook PDF as their rulebook (wrong file): unusable.
5. Card Dweeb labels these decks "(Official)" but the label is its author's; 6 of 22 were cross-checked with two publisher documents, the 2014 rulebook scan and the 2025 Doubles rulebook, with zero discrepancies; the 2023 PDF extends that to 16 decks (14 exact + the two 1-slot conflicts above).
6. Card Dweeb's user decks API (`/api/decks`) only exposes the first 100 of 149 decks (offset > 10 returns an empty page although `total` is 149); the 22 official decks (ids 1000-1021) are NOT in that window and were read from the HTML pages and from the site's source repository seed migration. Community precon copies (id 1410 "Lady Rainicorn Precon (Official)", id 1388 "Lemongrab Precon (Alt Art)") equal the official lists exactly: community deck, unverified, probably cloned.
7. Hero ids: the database has two Prismo heroes (562 Hero Pack, 647 cp8 "KS2") and two Magic Man heroes (561, 634); the pack decks use 647 and 634. Peppermint Butler 644 / The Lich 670 likewise.

## 10. Sources checked (with results, negatives included)

* `https://cryptozoic.com/collections/adventure-time-card-wars`: Read through `/collections/adventure-time-card-wars/products.json` and the whole-store `/products.json` (510 products): 36 Card Wars products; titles, dates, stock, descriptions saved. The HTML collection page returned HTTP 429 to WebFetch. The four original packs BMO/Lady, PB/LSP, Ice King/Marceline, Lemongrab/Gunter and the standard Doubles Tournament are NOT in the store; no 2026 pack is listed (campaign only).
* `https://cryptozoic.com/products/adventure-time-card-wars-ultimate-collection`: Product description only (contents counts; says it gathers the 12 original decks). No per-deck list. Product HTML pages were rate-limited (429) after the first fetch; the JSON feed was used instead.
* `https://cryptozoic.com/products/adventure-time-card-wars-doubles-tournament-deluxe-edition`: Contents + link to the publisher rulebook PDF (below).
* `https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW.DOUBLES.TRNMNT.RULEBK-2025-Compressed.pdf?v=1771872174`: FOUND: 12-page publisher rulebook; last page = the four 40-card Doubles lists (1x/2x). Read from the page image and from positioned text; every list sums to 40. TIER A.
* `https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown.pdf?v=1701714942`: FOUND (via a Wayback index hit for the Cryptozoic CDN): 3-page publisher "Deck Breakdown" infographic, 16 decks with Landscape headings: the 12 originals + the 4 Doubles decks. Text extracted, segmented per deck, each sums to exactly 40; compared with the database. TIER A. Not found for the 2025/2026 packs.
* `https://archive.org/details/adventure-time-card-wars-ruleset`: FOUND: scan (uploaded by a third party, 2021) of the printed 2014 Finn vs. Jake Collector's Pack rulebook with "OFFICIAL DECK LIST" (Finn and Jake). OCR garbled; read from the image. TIER A for the original 2014 print. Other Card Wars items on archive.org: none with deck lists.
* `https://deviramericas.com/wp-content/uploads/2016/03/Adventure-Time-Card-Wars-Doubles-Tournament-solicitation.pdf`: Fetched and text-extracted: 160 Game Cards, 16 Landscape Tiles, 4 Hero Cards, Q3 2016, the four characters with Landscape types, Teamwork debut. No deck list.
* `https://cryptozoic.com/blogs/articles/wondercon-2026`: WonderCon 2026 (Mar 27-29): lists FP/Fern, Prismo/Lich, PB/MM as new releases. No lists.
* `https://cryptozoic.com/blogs/articles/adventure-time-card-wars-2026-press-release`: Press release 2026-10-27: three packs, Doubles Trouble (80 cards, 30 Teamwork), Enchiridion Battle Box, new mechanics (voting, time-out zone, Slippery, coin flips), campaign ends 2026-11-25. No lists.
* `https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026`: Scripts get HTTP 403; read in the user's Chrome session: status line, FAQ (answer on reprints), update pages #18 (Adult Finn), GOLB, Banana Guard, Prince Gumball, Marshall Lee, first-reveal, "Funded in 16 minutes" (DarkLands). The campaign description is images only (no alt text); backers-only updates unreadable. Hunson Abadeer's Landscapes and the Enchiridion Battle Box decks were not found in the public updates read (about 12 of the 34 updates read in part).
* `https://www.kickstarter.com/projects/cze/adventure-time-card-wars-10th-anniversary`: Not read (linked from product pages). Ultimate Collection / Doubles Deluxe content taken from the Cryptozoic product pages instead.
* `https://cryptozoic.com/collections/tabletop-games/products/adventure-time-card-wars-collector-s-pack-flame-princess-vs-fern`: Same product as the JSON feed (tile counts, tokens, release 2026-04-07).
* `https://cryptozoic.com/collections/tabletop-games/products/adventure-time-card-wars-darklands-cooperative-expansion`: Contents: 91 cards (44 Creature, 40 Curse, 5 Barrier, 2 Difficulty), 4 DarkLands tiles, 4 Overlord tiles, tokens. Not standalone. Rulebook pages read as images from carddweeb.com/Darklands/Rulebook.
* `https://www.carddweeb.com/CardDatabase and /api/cards`: 1003 cards in 11 pages of 100; identical id-for-id and text-for-text to `build/data/cards_cache.json`. `cardSets` gives set membership only (23 sets incl. cp10-cp12 previews and dbt); no quantities anywhere in the card API.
* `https://www.carddweeb.com/Resources/ApiDocumentation (coordinator item 1)`: Documented endpoints: `/api/cards` (limit<=100, offset), `/api/cards/sets`, `/api/cards/landscapes`, `/api/cards/cardtypes`, `/api/decks` (limit<=100, offset). NO endpoint returns per-set quantities or per-deck lists of the precons. `/api/decks` returns user decks (first 100 of 149 reachable). The documentation page's navigation menu reveals the page "Collector Pack Decklists" = `/Decks/User?userId=0` (22 decks by the account "Official Deck Lists"), the key tier-B source; deck pages `/Deck?id=1000`..`1021` show one tile per copy.
* `https://github.com/itderrickh/CornDome (source of Card Dweeb)`: File `CornDome.Repository/Migrations/Main/20260924145545_SeedOfficialAccount.cs` (commit aaf5f7acd4, 2026-09-24) inserts the 22 official decks as deck strings `hero;4 landscape ids;card:copies,...`. The 22 live pages equal the strings. No licence file; GitHub reports no licence.
* `https://github.com/itderrickh/CardWarsImages (coordinator item 2)`: Flat folder (no sub-directories), 1047 entries: 981 png, 62 jpg, 2 webp, `.gitkeep`, `README.md` (the whole README is the single line "# CardWarsImages"), about 7.0 GB. Naming `Card_Name.png`; Landscapes `Blue_Plains1..4`, `Cornfield1..4`, ...; suffix families `_Promo`, `_Kickstarter`, `_KS1/_KS2` (heroes), `_OLD`. NO deck lists, NO quantities, NO set/deck folders. It holds images for Blood_Transfusion and Mr._Slicer but not for "Nightmare Fuel" or "Sharp Guy". No LICENSE file and GitHub reports no licence, so all rights stay with the uploader/Cryptozoic/Cartoon Network (the Card Dweeb footer says the card images are copyright Cryptozoic, Frederator and/or Cartoon Network): do NOT bundle these images in the offline ZIP without permission.
* `https://github.com/itderrickh/CardWarsData`: Linked from the Card Dweeb footer; HTTP 404 (private or removed).
* `Web searches (about 12)`: deck-list/insert/checklist/BoardGameGeek queries for the packs, Hunson Abadeer, Enchiridion Battle Box: nothing beyond retailer descriptions, ICv2 news, Scribd rulebook copies (rules only), a Spanish fan translation of the 2014 rulebook (rules only). No BoardGameGeek file found.

## 11. What I searched for the unknown quantities

* Quantities for the 6 decks of the 2025 line: Cryptozoic JSON feed and product HTML (429), carddweeb API docs and all documented endpoints, community decks (100 of 149), GitHub repos, archive.org full search, Scribd, Wayback index (went offline mid-search), several web searches for a "deck breakdown"/insert PDF. Only the Card Dweeb official-account lists exist.
* Quantities for the 2026 packs: press release, ICv2, Kickstarter public updates, kicktraq/pledgebox, carddweeb cp10-cp12 membership: no quantities exist yet.
* Quantities for the original 2016 Doubles: solicitation (no list), 2025 rulebook (list printed for Deluxe only).
* No copy count in any file was guessed or copied across editions without being marked.

## 12. Still missing, with the exact next lookup

| Gap | Next lookup that would settle it |
|---|---|
| Publisher confirmation of the 6 decks of the 2025 line | Look for the 2025 equivalent of `ATCW-CardBreakdown.pdf` on the Cryptozoic CDN (same folder `cdn.shopify.com/s/files/1/0464/6961/1676/files/`, query the Wayback index when it is back: `.../files/*` filtered by `ATCW`), or the rulebook/insert of a physical pack, or the 2025 Kickstarter page images (needs visual reading). Retry the Cryptozoic product HTML pages (were 429) for a rulebook link. |
| Marceline slot (Nightmare Fuel vs Blood Transfusion) and Cake slot (Sharp Guy vs Mr. Slicer) | The physical/Ultimate Collection cards or the Card Clarification Booklet; or ask Card Dweeb's author whether his lists predate a 10th Anniversary rename. |
| 2026 packs: full lists | The 2026 Stretch Goals Box/fulfilment (campaign ends 2026-11-25; delivery date not read); a "Deck Breakdown" update; new decks on `https://www.carddweeb.com/Decks/User?userId=0` (ids from 1022 on) and an update of the `SeedOfficialAccount` migration in `itderrickh/CornDome`. |
| Hunson Abadeer Landscapes; tile splits (Adult Finn, Banana Guard) | Kickstarter update pages not read (e.g. posts 4841496, 4842506, 4842701, 4843821, 4845236, 4845492, 4847701, 4848104, 4849383) or the backers-only ones in a logged-in session. |
| Enchiridion Battle Box decks | Kickstarter campaign page section "Enchiridion Battle Box" (image) and the BMO insert update (post 4864209, text blocked by the browser tool). |
| Original 2016 Doubles list; 164 vs 160 cards | The 2016 rulebook scan (archive.org search for "Doubles Tournament rulebook") or an unboxing of the Deluxe box. |
| Original (2014-2016) prints of the other 10 decks | Rulebook scans like `adventure-time-card-wars-ruleset` for the other packs (only Finn vs. Jake exists on archive.org). |

## 13. Provenance of the work files

Scratch data (API dumps, PDFs, downloaded pages, the throwaway ability-status dumper) is in the session scratchpad, outside the project. The dumper links the project's own `src/Ability.cpp` and `src/CardCatalog.cpp` unmodified. Only the three files below `research\` were written.