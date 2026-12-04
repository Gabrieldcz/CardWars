# Adventure Time: Card Wars - rules of the new mechanics (research, 2026-11-19)

Research only. No C++ or build data touched. Companion files: `deck_inventory.md`, `unsupported_cards.md` (section 6 lists the cards that use these mechanics), `verification_evidence.md`.

## 0. How to read this file

Evidence labels used on every claim:

* **[RULEBOOK]** a definition printed in a publisher (Cryptozoic) PDF. Document, PDF page and section heading are given so it can be read at the source.
* **[KS-PAGE]** publisher text on a Kickstarter campaign page (the campaign text is set inside images; I read the images in a real browser session).
* **[KS-UPDATE]** designer text in a public Kickstarter update post (post id, date).
* **[PRESS]** Cryptozoic press release.
* **[CARD]** only the printed card text exists (database text from `build/data/cards_cache.json`, identical to the live Card Dweeb API fetched today: 1003 cards, no id/name/ability change versus the cache).
* **[INFERENCE]** my reading; not stated by the publisher. Treat as an open question for the engine.

Quoting note: because of a restriction on reproducing source text, the definitions below are paraphrases that stay close to the publisher's meaning, each with an exact locator. Card names, counts, numbers and keyword names are given exactly. Where wording matters, open the PDF at the page given. There is exactly one short verbatim quote in this file (Burn, section 2.1). All page numbers below are PDF page numbers (the rulebooks are laid out as spreads, so the printed folio numbers differ, e.g. the Burn section is on PDF page 5 but printed page 7).

## 1. Sources (all fetched 2026-11-19)

| Id | Document | URL | Notes |
|---|---|---|---|
| S1 | Collector's Pack 7 rulebook "Flame Princess / Fern" (7 PDF pages) | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-RULEBOOK-CP7-FLAMEPvFERN-compressed.pdf | Linked from the 2026 Kickstarter page, section "How to Play: Classic Gameplay". PDF metadata ModDate 2026-10-21, so the web copy may be a later revision than the April 2026 retail printing. Defines Burn, Attack tokens, Frozen, Gobble, Whump, Free, Facedown, Friendly, Own vs Control. Prints the FP and Fern deck breakdown on its last page. Pages: tokens p.5, glossary p.6, breakdown p.7. |
| S2 | Ultimate Collection rulebook (7 PDF pages, (s24)) | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW.ULT.COLL.RULEBK.pdf | Linked from the 2025 Kickstarter page. Base rules, Frozen tokens (p.5), glossary with Free and Facedown (p.6). No Burn/Whump/Gobble. |
| S3 | Doubles Tournament Deluxe rulebook (12 PDF pages, (s25)) | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW.DOUBLES.TRNMNT.RULEBK-2025-Compressed.pdf | Teamwork cards (p.7), glossary incl. Friend (p.9-10), clarifications (p.11), four deck lists (p.12). |
| S4 | "Deck Breakdown & Card Clarification Booklet" REV2 (12 PDF pages, (s24)) | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown-3.5x7inch-REV2.pdf?v=1739481817 | THE official card clarification booklet. Linked from https://cryptozoic.com/pages/adventure-time-card-wars (live page, and Wayback captures of 2025-03-19 and 2025-07-14 link the same file). Deck lists p.2-8, 53 Ultimate Collection clarifications p.9-12 and 8 Doubles clarifications p.12. Covers only the 16 older decks. |
| S5 | DarkLands rulebook (7 PDF pages) | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW.RULEBOOK.DARKLANDS.2025.pdf | Only a DarkLands-specific note on Burn timing (p.6). |
| S6 | Kickstarter "Adventure Time Card Wars 2025" campaign page | https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2025 | Section "New Gameplay" (image): Whump, Gobble, Burn, Attack, Mega HP, cost-0 faction cards. |
| S7 | Kickstarter "Adventure Time Card Wars 2026" campaign page | https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026 | Section "New Gameplay" (image): time-out zone, Voting, Slippery, extra names, coins. Section "Enchiridion Battle Box". Still live (ends 2026-11-25). |
| S8 | Kickstarter updates | 2025 project `.../adventure-time-card-wars-2025/posts/<id>`, 2026 project `.../adventure-time-card-wars-2026/posts/<id>` | Ids and dates cited inline. 34 updates in the 2026 project; 10 are "followers only" (login required, not read). |
| S9 | Press releases | https://cryptozoic.com/blogs/articles/adventuretime-cardwars-2025-kickstarter (2025-01-28), https://cryptozoic.com/blogs/articles/adventure-time-card-wars-2026-press-release (2026-10-27) | |
| S10 | 2014 Finn vs Jake rulebook | scan: https://archive.org/details/adventure-time-card-wars-ruleset ; text mirror (third party, RulesPal): https://rulespal.com/adventure-time-card-wars-finn-vs-jake/rulebook | Original rules incl. its glossary and "Specific Card Clarifications". |

## 2. The mechanics

### 2.1 Burn (burn tokens, "burning")

* Source: [RULEBOOK] S1 p.5, section "BURN TOKENS"; [KS-UPDATE] 2025 post 4306954 (2025-02-04, "Heating Up with Flame Princess!"); [KS-PAGE] S6 "New Tokens"; [KS-UPDATE] 2026 post 4855461 (2026-11-10, GOLB designer diary); [RULEBOOK] S5 p.6.
* When a card burns a target, you put a burn token on it, and per S1 it is then considered "burning." (the single verbatim quote of this file).
* A burned target takes 1 damage immediately when the token is placed. [RULEBOOK S1, KS-PAGE S6, KS-UPDATE 4306954: "Burn a Creature" = place a token and deal 1 damage now.] The worked example in S1 p.5 confirms it: the 0-cost spell Hot Shot puts a burn token and the Creature ends with 2 damage (1 from the token, 1 from the spell's own "additional damage").
* Recurring damage: at the start of the turn of the burned Creature's controller, each burning Creature takes 1 additional damage per burn token currently on it. [RULEBOOK S1 p.5.] Timing inside the turn: S1 p.2 step 1 says that after readying, you perform all "start of turn" effects from your cards or tokens in any order you choose; the worked example on S1 p.5 has the burn damage happen before the controller draws. [RULEBOOK.]
* Burned players: a player can also be burned. A burned player takes 1 damage at the start of their own turn for each burn token on them. [RULEBOOK S1 p.5, KS-UPDATE 4306954.]
* Stacking: there is no limit to burn tokens on one target; a "3" side exists to stand for three tokens. [RULEBOOK S1 p.5.] The designer example in 4306954: a Creature burned twice in one turn gets 2 immediate damage and takes 2 more at the start of its controller's next turn.
* Removal: tokens leave when the Creature leaves play (all returned to the supply). Otherwise only a card effect removes them (cards such as Flameingo Burnwarden, Pyrovent Fortress say "remove a burn token"). [RULEBOOK S1 p.5; KS-UPDATE 4306954.] No rule says how burn tokens on a player are removed other than card effects. [INFERENCE: only card effects.]
* "Burning" means "has at least 1 burn token on it". [KS-UPDATE 2026 post 4855461.] Burning does not change the Landscape type: a burning NiceLands Creature is still a NiceLands Creature. [RULEBOOK S1 p.5.]
* Modifiers by card text: GOLB hero (id 916) stops the start-of-turn damage on your own Creatures but not the immediate 1 damage when burned [CARD + KS-UPDATE 4855461]. Flame King (922) lets its controller replace an opposing Creature's start-of-turn burn damage by the same number of cards from the bottom of that Creature's owner's deck going to time-out [CARD]. Hot Huts (787) and Hot Shot (621) add extra damage when burning [CARD].
* DarkLands note: burn damage to DarkLands Creatures and the Overlord is dealt at the start of the Invasion Phase, and to player-controlled Creatures and players at the start of the Planning Phase. [RULEBOOK S5 p.6.] Not relevant to the 1v1 engine.
* Open points [INFERENCE]: whether burn token damage counts as "damage dealt by a Creature/ability" for triggers is not stated; treat it as plain damage with no source. Two simultaneous start-of-turn effects are ordered by the active player (S1 p.2).
* Components: 18 burn tokens in the Flame Princess/Fern and Peppermint Butler/Magic Man packs, none in Prismo/Lich (5 frozen tokens instead); 9 in DarkLands. [Cryptozoic product pages and S5.]

### 2.2 [ATTACK] tokens ("Attack tokens", "non-damage tokens")

* Source: [RULEBOOK] S1 p.5 "ATTACK TOKENS"; [KS-PAGE] S6 "New Tokens".
* Each attack token on a Creature gives +1 ATK, and it counts at all times, not only while attacking. A "3" side stands for three tokens. When a Creature with attack tokens leaves play, they return to the supply. [RULEBOOK.]
* Stacking is unlimited in practice (cards put 2, 3 or X tokens). Heroes can carry them by card text: Adult Finn (914) puts an [ATTACK] on himself each turn and later removes all of them to deal that much damage to any target. [CARD] The tokens-on-Hero case is not covered by any rules paragraph. [INFERENCE: same +1 ATK-per-token logic; Hero has no ATK so only the card text uses them.]
* "Non-damage token" is not defined anywhere I found. From the Adult Finn designer text (post 4850310, 2026-11-04) it covers attack, burn and frozen tokens. [KS-UPDATE] Cards such as Cherished Cobnoblin (579) and Stripped of Benefits (991) use the term. Frozen tokens are on Landscapes, so "on Creatures" effects reach attack and burn tokens. [INFERENCE]
* Gobble transfers attack tokens (and burn and damage tokens) to the replacing Creature (see 2.5).
* Components: 15 attack tokens in each 2025 pack (12 in DarkLands). [Product pages, S5.]

### 2.3 Slippery

* Source: [KS-PAGE] S7 "New Gameplay"; [KS-UPDATE] 2026 post 4844073 (2026-10-29, "Halloween Challenge & a Closer Look at Prince Gumball"); [PRESS] 2026-10-27.
* A card with Slippery can be played straight from time-out as if it were in your hand. The designers added it to SandyLands (the Eel and "flying reptile" factions). [KS-PAGE, KS-UPDATE 4844073, PRESS.]
* Mission Control (899) gives a card you own in time-out Slippery until the end of your turn; its parenthesis says the card can then be played from time-out as if in hand. [CARD]
* No rulebook paragraph exists yet (no 2026 rulebook; delivery is estimated Sep 2027). Open points [INFERENCE]: the normal cost and Landscape requirements apply when playing from time-out; a Slippery card is still playable from the hand; cards with "enters play from anywhere other than your hand" (1-Dimensional Eel 873) key on the zone it came from.
* Engine note: the compiler only strips the word "Slippery." (see `unsupported_cards.md` section 6) and there is no time-out zone to play from.

### 2.4 Whump

* Source: [RULEBOOK] S1 p.6 glossary "Whump"; [KS-UPDATE] 2025 post 4303137 (2025-01-30); [KS-PAGE] S6 "New Abilities".
* When you play a Creature with Whump by replacing a Creature, its action cost is reduced for this play by the cost of the Creature it replaces. If you cannot pay the adjusted cost you cannot play it. Afterwards its cost returns to the printed value. [RULEBOOK.] The reduction applies only when it is played, which is why chains of Whump Creatures get cheaper in later turns. [KS-PAGE]
* Designer example (post 4303137): replacing Eloquent Armourdillo (cost 1) with Gallant Armourdillo (cost 2) costs 1 action; replacing Gallant later with Polished Armourdillo (cost 4) costs 2 actions. Check against the database: Polished (802) has Whump so the second step matches; Gallant (790) has no Whump text, so the first step of the post's example does not match the database wording. The arithmetic (printed cost minus replaced Creature's cost) is what the post demonstrates. [CARD check]
* Unstated [INFERENCE]: if a Creature is played onto an empty Landscape nothing is reduced (no Creature replaced). Whether a reduced cost also lowers the number of Landscapes of that type you must control is not stated; S1 p.3 says the printed cost sets the Landscape count requirement, and for "free" cards S1 p.6 says you still need at least 1 matching Landscape. Polished Armourdillo (802) gives other Whump Creatures an extra 1 less.
* Cards with Whump (8, all in `unsupported_cards.md` section 6): 596 Courageous, 645 Persuasive, 714 Valiant, 792 Gracious, 793 Genteel, 802 Polished, 825 Courtly, 910 Rabble-Rouser (all Armourdillos).

### 2.5 Gobble

* Source: [RULEBOOK] S1 p.6 glossary "Gobble"; [KS-UPDATE] 2025 post 4303137; [KS-PAGE] S6 "New Abilities"; [CARD] Cobnoblify (708) parenthesis.
* When a Creature with Gobble is replaced, it is not discarded. It is put underneath the replacing Creature. The new Creature adds the ATK and DEF of the Gobble Creature to its own and also takes all tokens the Gobble Creature held (damage, attack, burn, and Mega HP tokens). The Gobble Creature's text is not transferred; the replacing Creature does not gain Gobble. The cards in the stack are temporarily treated as one card for effects. A Gobble Creature can itself be replaced by another Gobble Creature, building stacks of 3 or more. When the top Creature leaves play, the cards underneath leave with it unless a card says otherwise, and afterwards they are separate cards again. [RULEBOOK S1 p.6; KS-PAGE; KS-UPDATE 4303137.]
* Designer example: Cherished Cobnoblin (ATK 3, DEF 4) replaced by Chivalrous Armourdillo (ATK 1, DEF 6) gives a Creature with ATK 4, DEF 10 (checked against the database values). [KS-UPDATE 4303137 + CARD]
* Unstated [INFERENCE]: when the stack leaves play, each card most likely goes to its owner's discard pile; the replacing Creature's cost/Landscape do not change. Fern's hero ability triggers on any replacement, so replacing a Gobble Creature also triggers it. [KS-UPDATE 4303137 says so explicitly.]
* Cards with Gobble (8): 579 Cherished, 675 Treasured, 718 Adored, 794 Darling, 795 Precious, 804 Gentle, 806 Hostile Cobnoblin, and the spell 708 Cobnoblify (gives Gobble for this turn). [CARD]

### 2.6 The time-out zone

* Source: [KS-PAGE] S7 "New Gameplay / New Zone"; [KS-UPDATE] 2026 post 4844073 (2026-10-29); [PRESS] 2026-10-27; card texts.
* A new zone, "not quite as permanent" as removing cards from the game. Cards are put there as a cost for abilities, as removal (for example the top/bottom card of a deck, or a card from a discard pile), and by voting. The designer notes that it replaced an earlier plan that sent cards to the remove-from-game zone and played them from there. [KS-PAGE, KS-UPDATE.]
* How cards return: only by card effects or by being played with Slippery. Card texts show: return a card you own from time-out to the bottom of your deck (Quokka 878 at end of turn, Research Center 896, Tom, a Hawk 989 with HP gain), play it as a Rainbow card right away (The Under-Taker 885, Cat Burglar 886, Street Urchins 898), put a Creature from time-out into play (Archeologist Archaeopteryx 907). [CARD]
* Ownership [INFERENCE from card text]: each player has their own time-out zone ("your time-out", "a card you own in time-out"); cards in it remember their owner (return "to the bottom of its owner's deck"). Cards a player puts in time-out from an opponent's deck or discard pile go into the acting player's zone. Visibility (face up or down) is not stated.
* Difference from remove-from-game: the booklet S4 p.9 (Blood Transfusion) says a removed-from-game card is put in the box and is back in its deck only after the game; time-out cards stay in the game. [RULEBOOK S4]
* Archeologist Archaeopteryx can send itself to time-out instead of the discard pile when defeated. [CARD] This is a replacement of the normal "destroyed -> owner's discard pile" rule.
* Prince Gumball (880) draws a card the first time each turn you put a card in time-out, so "put in time-out" is a game event other cards trigger on. [CARD]

### 2.7 Voting

* Source: [KS-PAGE] S7 "New Abilities"; [KS-UPDATE] 2026 post 4844073 (2026-10-29); [KS-UPDATE] post 4855024 (2026-11-09, "voting is a new mechanic").
* Procedure: the player who starts a vote (usually by Flooping a card that says "Vote to ...") and then each other player in turn order (the next player to their left) chooses any number of cards from their hand and puts them face down as their commitment. When all have committed, the cards are revealed. The printed cost of each committed card is the number of votes, so a 2-cost and three 1-cost cards make 5 votes. [KS-UPDATE 4844073; KS-PAGE.]
* Result: the player with most votes wins and gets the card's victory effect; that player's committed cards go to time-out. Every other player takes their committed cards back into hand. A tie: nobody gets the effect and everybody takes cards back. The initiator usually gets a bonus if they win (Judge Fudge 879: 3 damage if someone wins, 5 if you win). [KS-UPDATE, KS-PAGE, CARD]
* Cost/bluff notes: committing 0-cost cards adds no votes (designer remark about bluffing with three 0-cost cards). [KS-UPDATE 4844073]
* Modifiers by card text [CARD]: Spineless Fixer 869 and City Hall 872 add +1 to your votes; Lobbyist 934 (lose 2 HP for +1 vote, declared when committing, once per vote); Joint Decision 935 wins ties for you; Landslide Victory 871 lets you resolve a vote ability as if you had voted 1 and each opponent 0 (counts as performing and winning a vote); Mayor Manatee 897 and Sand Bar 936 trigger on winning/losing; Election Season 870 counts votes held this turn.
* Unstated [INFERENCE]: committed cards that come back to hand are neither played nor discarded (nothing in the text suggests a trigger); with more than two players (Doubles) the order is left to right from the initiator; a vote started by a FLOOP ability is a normal Floop, so the card cannot start a second vote the same turn.

### 2.8 Coin flips

* Source: [KS-PAGE] S7 "New Coins & Flip Effects"; [KS-UPDATE] 2026 post 4855461 (GOLB diary); [PRESS]; card texts.
* New cards that decide between two outcomes by tossing a coin. The campaign says the game includes a Coin Token, and the Metal Coin Set (large 2-inch coins, four designs: GOLB, The Pig, Finn and Jake, plus a fourth; a fifth coin of The Lich was added at the $1M goal, post 4851886/4852676) is an optional accessory. [KS-PAGE, PRESS, KS-UPDATE]
* Rules text is on the cards. Repeated flips: Home Turf (943) and Drop In (1004) let you flip again and take the second result, and say each flip and result counts for card effects. GOLB (916) triggers on the first coin flip each turn; Skate Park (1001) and Clamera Man (1002) look at the first flip on your turn; The Road Less Traveled (1006) lets you guess before the first flip. [CARD]
* No heads/tails default is stated (the cards always name both outcomes). [INFERENCE] a flip is fair (50/50) and costs nothing by itself.

### 2.9 Teamwork cards (Doubles)

* Source: [RULEBOOK] S3 p.7 section "Teamwork Cards" and glossary "Friend" (p.10); [RULEBOOK] S1 p.6 glossary "Friendly"; [KS-PAGE] S7 "Doubles Trouble Booster Collection" (30 Teamwork cards, one for every Landscape type, also usable in standard decks); [CARD] for costs.
* Teamwork cards can be used by both players of a team. When played, the card is placed in front of the player horizontally between the four Landscape tiles that player controls (not in a Lane). Each player can have 1 Teamwork card in play at a time; playing another replaces it and the old card goes to its owner's discard pile. A Teamwork card may only be played during your own turn by paying the action cost printed in the upper-left corner. [RULEBOOK S3 p.7.] Ask the teammate to remember that on their turn they can trigger your card too (same paragraph).
* Cost and type per the database: 0 to 2 actions (Camaraderie 405 and Solidarity 409 cost 2; Flexibility 948 costs 0; the rest 1); each has a Landscape type or Rainbow (Collaboration 413 and Communication 414 are Rainbow, two decks share each). [CARD] [INFERENCE: normal Landscape requirement for playing the card applies as for other cards.]
* "Friend": Creatures that you and your teammate control are friendly to both of you; "friendly player" means you or your teammate. [RULEBOOK S3 p.10; S1 p.6.]
* Team rules: one shared 40 HP pool per team, 8 Lanes, hero card placed between your Landscapes. [RULEBOOK S3 p.3, p.1.] Each Doubles deck contains 3 Teamwork cards (see `deck_inventory.md` section 4).
* 1v1 use: the Doubles Trouble cards are said to be usable in standard decks; whether a lone player can play/trigger a Teamwork card is not stated. [INFERENCE: the "team" is one player, so effects naming the teammate do nothing.]

### 2.10 "Floop"

* [RULEBOOK] S1 p.2-3 step 4 "Floop? (optional)" and p.4 "Other abilities"; same text in S2 (p.3-4), S3.
* A FLOOP ability exhausts the card (Creature turned sideways and placed at the bottom of its Landscape; Building stays below its tile) and then you do the effect. It stays exhausted until your next ready step. Floop can happen before, between or after spending actions, and also on the turn the card entered play. Only on your own turn. A Flooped Creature does not Fight on your turn but still defends. Never mandatory: a Creature that does not Floop must Fight. The first player cannot Floop or Fight on turn 1.
* Booklet clarifications (S4 p.10-12): a "Flooped Creature" is one in the Flooped position; a Creature that Fought is exhausted but not Flooped; Flooped Creatures stay Flooped during the opponent's turn (Struzann Djinn); Tapped Out counts every exhausted Creature (Flooped, or one that did not ready).
* Compound costs such as "FLOOP and pay 1 action >>> ...", "FLOOP and discard a card >>> ..." use the same cost rule as any ability cost (2.12). The 2026 voting and coin cards are mostly "FLOOP >>> Vote..." or "FLOOP and flip a coin >>>". [CARD]

### 2.11 "Once per turn" and "(Limit: ...)"

* [RULEBOOK] S1 p.4 "Other abilities": abilities with a cost may be used any number of times in your turn unless they specify otherwise. S1 p.5 "Hero cards": hero abilities that say "Once per turn" or "Once per game" are always performed on your turn, when you can normally act, unless the card says otherwise; most hero abilities are always on, even in the opponent's turn.
* Card text forms [CARD]: "Once per turn, ..." (heroes and some cards), "(Limit: Once per turn.)", "(Limit: Five times per turn.)" (Dragon Foot 126), "(Limit: Once per game.)" (Flame Princess 606, King of Mars 931), "(Limit: Once per vote ...)" (Lobbyist 934).
* [INFERENCE] The counter is per source card (per copy in play for creatures/buildings; per hero for heroes) and resets each turn; "once per game" never resets. The rulebook says nothing about two copies sharing a limit.

### 2.12 "Pay N action(s) >>> ..." and ">>>" in general

* [RULEBOOK] S1 p.4: everything written before " >>> " is the cost; you cannot use the ability without paying; paying is always optional. An ability's action cost needs no particular Landscape type. Each action spent on an ability cannot be spent elsewhere (only 2 actions per turn unless a card gives more). Same in S2, S3.
* 32 catalog cards use "Pay N action(s)". [CARD count]

### 2.13 "Flip a Landscape face down" and facedown Landscapes (already implemented; differences only)

* [RULEBOOK] S1 p.6 glossary "Facedown Landscapes"; S2 p.6; S4 p.9-12 (booklet entries), S10 (2014).
* Implemented already, per the glossary: a facedown tile stops counting toward the number of that Landscape type you control; Creatures on it stay; Creatures and Buildings can still be played onto/below it; some cards flip it back when they leave play; a facedown tile has no type and no name (Cross Pollination bonus does not count it).
* Differences to note against the engine and the 2014 text:
  1. S1 (2025) adds: some card effects may refer to Landscapes specifically "in their facedown state". Older texts do not.
  2. 0-cost cards: S1 p.4 says a non-Rainbow card with cost 0, or reduced to 0 by an effect, still needs at least 1 Landscape of its type; only Rainbow 0-cost cards can be played with all Landscapes facedown. S2 p.4, S3 p.7 and the 2014 rulebook say 0-cost cards need no Landscape type at all. This is a real rules change in the 2025 line (also stated by the 2025 Kickstarter text about cost-0 faction cards: you need at least one matching Landscape type in your deck). [RULEBOOK S1 p.4; KS-PAGE S6 "Cost-0 Faction Cards"]
  3. "Free": S1 p.6 and S2/S3 glossary say free means action cost 0; you must still meet Landscape and other requirements. S1 specifies "at least 1 Landscape of the required type", S2/S3 say "the required Landscapes".
  4. Seven Landscape symbols are listed in the facedown glossary of S1 (LavaFlats added) versus six in S2/S3.
  5. A facedown tile can still be frozen and the frozen token stays (S1, S2, S3). Frozen rules are identical in S1, S2, S3 (frozen tile cannot take new Creatures, a Creature already there cannot be replaced, one token maximum, remove by discarding one card per token on your turn). 2026 variants by card text: Tray, Chiller Cola CEO (975) swaps the discard for a card put in time-out plus HP loss; Clamera Man (1002) and the teamwork card Coordination (406) allow Creatures onto frozen tiles. [CARD]
  6. Booklet S4: "Facedown Landscapes have no type" for Bouncing/Fancy/Rebounding Zebracorn and Ol' Corn Eye; Volcano may flip your own tile so you may lose a count of a type.

### 2.14 "Play for free" / "Free"

* [RULEBOOK] S1 p.6 glossary "Free": the action cost becomes 0, nothing else is waived; you still must control at least 1 Landscape of the required type and meet any other requirement. Additional costs (not action costs) must still be paid: the Deforestation clarification (S4 p.10) says you do not pay the Building's action cost but you do pay additional costs. The Abracadaniel clarification says no cost or additional cost is paid for the Rainbow card he plays. [RULEBOOK S4]
* 31 catalog cards say "for free". [CARD count]

### 2.15 "Reveal" and "look at"

* No glossary entry in any publisher document read (S1, S2, S3, S4, S5). [RULEBOOK negative]
* Only clarifications touching them: Woadic Weirdo (S4): the revealed hand card becomes Rainbow temporarily so you ignore its Landscape requirements; Abracadaniel: cost not paid. DarkLands rulebook S5 uses "reveal" only for Curse and Barrier cards (reveal the top card, resolve it, then discard it).
* Card text usage [CARD]: 41 catalog cards use "reveal" (reveal a card from hand, reveal the top N cards of the deck, reveal as a cost, reveal a hand with none, "draw a card and reveal it"); 7 use "look at" (top 4 cards of a deck, top card, bottom card). [INFERENCE] "Reveal" shows the card to every player and the card goes where the text says afterwards; "look at" is private to the acting player and does not change the order unless the text says so.

## 3. Rule differences that matter for the engine (summary)

1. Burn: immediate 1 damage, recurring damage at the start of the controller's turn (before the free draw), unlimited stacking, also on players. New in the 2025 line.
2. 0-cost Landscape requirement changed in S1 (section 2.13 item 2).
3. Gobble/Whump are replacement-based and rely on the "replace" rule: replaced Creatures are discarded, not destroyed (S1 glossary "Replace"); a Flooped or frozen-Landscape Creature cannot be replaced.
4. Friendly/own/control glossary entries (S1 p.6) define "own" as coming from your deck and "control" as being on your side; needed for the 2026 cards that "control but do not own".
5. Time-out, voting, Slippery, coins have no rulebook text yet (2026 products ship about Sep 2027).

## 4. Official FAQ, clarification booklet and errata found

| Item | Where | Status |
|---|---|---|
| Deck Breakdown & Card Clarification Booklet REV2 (the "Card Clarification Booklet" also listed in the Ultimate Collection contents) | S4; live link on https://cryptozoic.com/pages/adventure-time-card-wars | Official, current, 61 entries (53 + 8). PDF metadata creation date 2024-06-17; the file is the "REV2" upload of 2025-02-13. Older version without clarifications: https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown.pdf?v=1701714942 (created 2023-12-03, deck lists only). |
| Specific Card Clarifications inside rulebooks | S3 p.11 (Doubles: the same 8 entries as S4) ; S10 (2014 Finn/Jake rulebook, a subset of the Ultimate Collection list) | Official |
| Kickstarter FAQ 2026 (last updated 2026-10-22) | https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026/faqs | Says reprints keep the gameplay of the 10th Anniversary printing (wording of many cards was updated there), foils dropped, "Twinsies" printing correction applied, and the publisher is looking at rewording a handful of existing cards. No rules Q&A. |
| Kickstarter 2025 updates 4320279 (2025-02-21) | https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2025/posts/4320279 | Card updates for Betty (hero) and X-Ray Specs (Mr. Fox deck); none for the 22 decks. |
| Kickstarter 2025 update 4395917 (2025-05-27) | .../posts/4395917 | The relaunch Finn/Jake and Fionna/Cake packs match the Ultimate Collection cards; their rulebooks were updated to align with the Ultimate Collection rulebook. |
| "Ask the Game Designer" videos | linked from updates 4311186 (2025), 4850310, 4851886, 4844073 (2026) | Video only, not transcribed. |
| Errata list | none found | I found no errata document anywhere (Cryptozoic site pages, sitemap, BGG files for all new packs, archive.org). |
| Hosting note | https://cryptozoic.com/sitemap_pages_1.xml (checked) | The only Card Wars page on cryptozoic.com is the one above; its only content is the link to S4. The CP7 rulebook's QR code points to it, so the "card clarifications" the rulebook mentions are S4. Nothing new for the 2025 line. |

### 4.1 What the booklet S4 says about each deck (paraphrased; S4 p.9-12, entries are in alphabetical order across the pages; the Doubles entries are on p.12)

| Deck | Clarified cards and the ruling (short) |
|---|---|
| Finn | Nice Ice Baby: the +3 ATK only when it attacks the opponent, not when fighting a Creature. Cool Dog: opposing Creatures cannot Fight your Creatures in the Lanes next to Cool Dog; Cool Dog itself can be attacked; an opposing Creature that can neither Fight nor Floop ends the turn ready. Struzann Djinn: Creatures that Flooped on your turn still count as Flooped during the opponent's turn. Woad Talisman: Rainbow Creatures are not Blue Plains Creatures (same remark for Corn Lord, Cross Pollination, Gray Eyebat, Ms. Mummy, Peach Djinni, Shark, Snake Eye Ring, Wall of Sand, Zazo's Magic Seeds, Bone Wand). |
| Jake (duel) | Cross Pollination: four Cornfield tiles are one Landscape type; art variants do not matter; facedown tiles have no name. Field Reaper: a moved opposing Creature does not ready until the start of your next turn; if both adjacent Landscapes have Creatures nothing moves; with no other Creature in the Lane the Reaper moves to an adjacent empty Lane if possible. Corn Lord: Rainbow remark. |
| BMO | Dr. Death: the cost may be paid by destroying Dr. Death or another Creature you control. Bone Wand, Gray Eyebat, Snake Eye Ring: Rainbow remark. |
| Lady Rainicorn | Ms. Mummy: when it returns to your hand, remove all its damage. Unempty Coffin: a Creature's cost cannot go below 0. Peach Djinni, Shark, Wall of Sand, Zazo's Magic Seeds: Rainbow remark. |
| Princess Bubblegum | Apple Pieclops: point to each of your Creatures once, in any order, and choose heal 1, deal 1 or nothing separately. Cave of Solitude: if you pay, the Creature is protected until your next turn from "target" effects only; it still Fights if not Flooped; you may choose again each later turn. Fairy Shepherd: +2 DEF lasts only while in play and does not heal (a damaged Creature can die when it leaves). Green Candy: may target your own or an opposing Creature. |
| Lumpy Space Princess | Brief Power: "Useless Swamp Creature" means a card with the Useless Swamp symbol, not a Creature that stands on a Useless Swamp. Subliminal Strength: counts only Spells already played this turn. Travelin' Skeleton: the two Creatures swap at the same time. Volcano: needs a Building in play; flipping your own tile reduces your count of that type. |
| Ice King | Nice Ice Baby, Abdominal Snowman, Cold Soldier: +3 ATK only against the opponent directly. Crystal Palace: the targeted Creature need not be in the Palace's Lane. Ice-olation Cell: a Creature that cannot attack stays ready; "abilities" means Floop and any "cost >>> effect" ability, plain text stays active. Snow Bunny: the target Landscape need not be in its former Lane. Snow Way: you may freeze your own Landscapes, with the same removal rules. |
| Marceline | Ban-She Princess, Ban-She Queen: they may remove frozen tokens (damage tokens are on Creatures, not Landscapes). Blood Transfusion: a card removed from the game goes in the box, is in nobody's discard pile, and returns to its deck after the game. Bog Bum, Bog Frog Bomb: the easiest way to make a Creature leave play while ready is to replace it. Pentaid: no healing unless the target has at least 5 damage. |
| Lemongrab | Bouncing, Fancy, Rebounding Zebracorn and Ol' Corn Eye: facedown Landscapes have no type. Icy Intruder (also Gunter) and Sinkhole: may target your own or an opponent's Landscape. Mantle Masher, Rock 'n Roller: may flip the opponent's or your own Landscape. Parrotmilitary Outpost: ATK reduction cannot go below 0, applies to attackers and defenders. Parrotrooper cards: entering play onto an empty tile (or by replacing), must then move to an empty tile of either side if any; whoever controls it is affected by its drawback. Sandmagus: Creatures entering after it returns to hand also get the +1 ATK this turn. Ska-pion: costs 0 if your opponent has one of your Parrotroopers. |
| Gunter | Icy Intruder: see Lemongrab. Magenapping: you steal the Creature (you control it, they own it), needs an empty Landscape. Tapped Out: counts exhausted Creatures only (Flooped ones count; so do Creatures that did not ready). Tired Wombat: with no empty Landscape it stays where it is. |
| Fionna | Business Dog: it triggers its own text. The Dog: a Building that loses abilities keeps cost, type and card type, only the text is gone. Glorious Gramophone: discard any 2 cards from your hand, not only from the 4 drawn. Impossible Possum: decide to discard the moment it enters the discard pile, wherever it came from. Learning Center: does not gain the names of copied Buildings. Vampire Lord: with 1 DEF left, if it takes 1 and deals 1 in a Fight it lives through that round. Woadic Weirdo: the revealed card is Rainbow temporarily. |
| Cake | Burly Lumberjack: extra Buildings stay if it leaves play. Celestial Fortress: the destruction of a small-DEF entering Creature is not damage and cannot be healed. Deforestation: no action cost on the Building but additional costs are paid. Tornado Wall of Fire: the +3 ATK applies attacking or defending in place of the Pied Piper. Druid of the Cob, Kernel Queen: Flooped vs exhausted definitions (see 2.10). Farmhouse: counts as a Cornfield for counting, but no Creature can be played onto it. Pied Piper: the Flooped Creature attacks as if in the Piper's Lane, deals/takes damage as such, stays in its own Lane and stays Flooped, gets Buildings only from its own tile. |
| Flame Princess, Fern, Peppermint Butler, Magic Man, Prismo, The Lich (2025 line) | No clarification entry in any official document: S4 predates the line. The only official rules text is the S1 glossary and token sections (sections 2.1, 2.2, 2.4, 2.5, 2.13) plus its worked example (S1 p.5: Hot Shot burns for 2 total; Furious Phoenix counts burn tokens on the opponent's Creature; Rhinoceros gets its attack token as the first card played; Kernel Renewal deals damage equal to the damage on a Creature). S4 does contain a "Prismo" ruling (landscape-matching example) and an Abracadaniel ruling, but those describe the Hero Pack heroes (ids 562 Prismo, Abracadaniel), whose text differs from the cp8 Prismo (647, attack-token ability). |
| Doubles decks (Jake, Charlie, Grand Prix, Moniker) | DT entries (S3 p.11 = S4 p.12): Aeromancer (Charlie): Creatures swap at the same time, you keep the opponent's control. Family Gathering (Jake): example counts Useless Swamp Landscapes you control against opposing Useless Swamp Creatures. Giddy Giraffe, Huggable Hedgehog (Jake, Charlie): their attacking or defending Fight Phase damage goes to the opposing Creature's controller instead of the Creature. Green, Grizzled, Shielded, Spiked ZebraCorn (Jake): their abilities resolve before Fight damage. InstiGator (Moniker): when it enters into an empty Lane you must move an available opposing Creature into that Lane (from any opponent). Lifeguard Lobster (Grand Prix): if your team's Creatures have no damage, you must heal damage from a Creature you do not control. Routing Rock Crab (Grand Prix): triggers in an attacking or defending Fight Phase, or when a Creature ability damages it. SubjuGator (Moniker): a low-DEF Creature can be destroyed as it enters play. |
| Other S4 entries | Abracadaniel (hero), Musical Chair, Spell Warp, Prismo (hero 562) belong to no deck of the 22. |

### 4.2 Hero text differences found while reading the 2025 Kickstarter page images (S6)

* Fern hero: the Kickstarter card image and update 4303137 describe "when you replace a Creature, you may play your next 1-cost Creature from your hand for free this turn, limit 1 per turn". The database text (id 605) says "the next Creature with cost 1 you play this turn is free". The database may be an older or a paraphrased wording; the printed card wording was not available to me. [flag for review]
* Flame Princess, Prismo, The Lich, Peppermint Butler (0-1 cards in hand), Magic Man: same meaning as the database.

## 5. Not found / not fetched

* No rulebook text for time-out, voting, Slippery, coin flips (products not shipped; no 2026 rulebook linked anywhere, only the Doubles, DarkLands and CP7 rulebooks are linked from the 2026 page).
* Rulebooks of Collector's Packs 8 (Prismo/Lich) and 9 (Peppermint Butler/Magic Man): not on the CDN under any of 580 guessed names, not linked from the Kickstarter pages, product pages or BGG.
* "Ask the Game Designer" videos (YouTube) not watched; 10 followers-only 2026 updates need a login and were not read.
* BoardGameGeek: files tab of Flame Princess/Fern (439372), Prismo/Lich (439373), Peppermint Butler/Magic Man (439374) is empty; the Ultimate Collection (410004) lists only an official link marked dead (2026-03-28).
