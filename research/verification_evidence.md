# Evidence that lets more decks be marked "confirmed by the publisher" (research, 2026-11-19)

Research only. No C++ or build data touched. Companion files: `deck_inventory.md` (earlier pass), `decks_candidate.json`, `keywords.md` (rules), `unsupported_cards.md`.

Conventions: "tier A" = list printed in a publisher (Cryptozoic) document that I read myself; "tier B" = only the third-party Card Dweeb "Official Deck Lists" account. Page numbers are PDF page numbers. Deck-list rows are quoted as data (card name and count); nothing was guessed. "DB" = Card Dweeb card database as cached in `build/data/cards_cache.json`; I re-fetched all 1003 cards from https://www.carddweeb.com/api/cards today and found no id, name or ability change.

## 0. Answers at a glance

| Question | Result |
|---|---|
| 1a. cp7 Flame Princess / Fern published by Cryptozoic? | CONFIRMED (tier A). The publisher's CP7 rulebook PDF prints both 40-card lists on its last page. They equal the Card Dweeb lists card by card (40 = 40, all counts identical). One spelling difference in the PDF: "Broil Coils" where the printed card says "Broils Coils" (id 592). |
| 1b. cp8 Prismo / The Lich, cp9 Peppermint Butler / Magic Man | STILL OPEN (tier B only). No publisher document with these two lists was found despite the search listed in section 1.3. The sibling rulebooks very probably carry a "Deck Breakdown" like the CP7 one, but they are not published online. |
| 2a. Marceline: "Nightmare Fuel" or "Blood Transfusion"? | Blood Transfusion (id 195) is right. CONFIRMED: the publisher's newer PDF (REV2, Feb 2025) prints Blood Transfusion; the older 2023 PDF printed "Nightmare Fuel". The printed card is "Blood Transfusion". Marceline is now tier A with zero conflicts. |
| 2b. Cake: "Sharp Guy" or "Mr. Slicer"? | Mr. Slicer (id 287) is the printed card. "Sharp Guy" is a name error that is still in both publisher PDFs, including REV2. Cake is tier A except for that one slot, where the publisher's document is wrong and the card scan and set data agree with the database. |
| 3. Doubles Deluxe: 164 vs 160 cards | OPEN. The publisher states both numbers: the box back and product page say 164 game cards, the rulebook says 4 decks of 40 and prints four lists summing to 160. I could not find what the extra 4 are (section 3). Use the four 40-card lists. |
| 4. 2026 packs (cp10, cp11, cp12) and Enchiridion Battle Box: any list since the last pass? | NO list published. NEW: the Enchiridion Battle Box turned out NOT to be a deck product (it is a book-shaped storage/travel box for two decks' worth of cards, plus an alternate-art BMO hero). |
| 5. Hunson Abadeer Landscape types | NiceLands + IcyLands (Kickstarter update 4851886, 2026-11-06). Tile split (2/2 or other) not stated. |

## 1. The 2025 line (cp7 Flame Princess/Fern, cp8 Prismo/The Lich, cp9 Peppermint Butler/Magic Man)

### 1.1 cp7: publisher document found

* Document: Collector's Pack 7 rulebook "FLAME PRINCESS / FERN RULEBOOK", 7 PDF pages. URL: https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-RULEBOOK-CP7-FLAMEPvFERN-compressed.pdf (linked from the "How to Play: Classic Gameplay" section of https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026). Copyright line (s25). PDF metadata ModDate 2026-10-21, so the web copy may be a later revision than the April 2026 retail printing; the list matches Card Dweeb anyway.
* Location: PDF page 7 (back page), headed "DECK BREAKDOWN", with the hero name and Landscapes above each list: "FLAME PRINCESS" with a LavaFlats label and "FERN" with "NiceLands/ Cornfield". The rulebook itself (p.2) says you can learn which Hero goes with which deck from the Deck Breakdown on its back.
* Comparison, done by script against `decks_candidate.json` (ids `flame_princess` and `fern`): both have 25 card lines, copies sum to 40 in the PDF and in the database, every count identical. Only difference: PDF row "2x Broil Coils" versus database name "Broils Coils" (id 592, set cp7). I checked the card scan https://www.carddweeb.com/CardImages/generated/small/Broils_Coils.png : the card prints "Broils Coils" ((s25) line), so the rulebook has the typo.
* Verdict: both cp7 decks can be marked `publisher_confirmed: true`, evidence tier A (publisher rulebook breakdown), with the note "rulebook spells Broil Coils; card is Broils Coils". Hero text on the 2025 Kickstarter page images matches the database for Flame Princess; for Fern the wording differs slightly (see `keywords.md` section 4.2).

### 1.2 Related: the Feb 2025 booklet (REV2) is a new tier-A source for the 16 older decks

* https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown-3.5x7inch-REV2.pdf?v=1739481817 ("Deck Breakdown & Card Clarification Booklet", 12 PDF pages, (s24), PDF creation date 2024-06-17). Linked from https://cryptozoic.com/pages/adventure-time-card-wars (live page; the Wayback captures of 2025-03-19 and 2025-07-14 link the same file).
* It reprints the 12 original lists (p.2-5) and the 4 Doubles lists (p.6-7) and replaces the 2023 file https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown.pdf?v=1701714942 (PDF creation date 2023-12-03). Compared by script with the database: all 16 decks sum to 40 and match the database exactly, apart from (a) spelling variants (REV2 prints "Blond MerWitch" where the card prints "Blonde MerWitch", checked on the scan https://www.carddweeb.com/CardImages/generated/small/Blonde_MerWitch.png ), and (b) the single Cake slot in 2b. Differences between REV2 and the 2023 PDF: spelling corrections (Struzann Djinn, Grape Djinni, Blueberry Djinni, Fairy Shepherd) and the Marceline slot in 2a.
* It also prints a "Kickstarter Exclusive Deck Breakdown" (p.8): six hero nuclei of 3 cards x 3 copies (a KS Peppermint Butler, The Lich, Neptr, Death, Party God, James Baxter). These are not 40-card decks and are different heroes from the cp8/cp9 ones.

### 1.3 cp8 and cp9: what I tried (all negative)

| Place | URL / method | Result |
|---|---|---|
| Cryptozoic product pages for the three packs | Shopify feed https://cryptozoic.com/products.json (3 pages, 510 products, pulled today) and the HTML page of cp8 in a real browser | No rulebook or breakdown link. Descriptions list contents only (tiles, tokens). The 6 product images per pack (1200x1200) are marketing images (heroes, box back, tokens); I viewed the cp8 hero image and the cp8 box back: no deck list. Handles: `adventure-time-card-wars-collector-s-pack-prismo-vs-the-lich`, `...-peppermint-butler-vs-magic-man`. |
| The only Card Wars page on cryptozoic.com | https://cryptozoic.com/pages/adventure-time-card-wars (sitemap https://cryptozoic.com/sitemap_pages_1.xml lists no other Card Wars page) | Contains only the image link to the REV2 booklet (1.2). Nothing for the 2025 line. |
| Shopify CDN folder | `.../0464/6961/1676/files/` : 580 guessed file names following the CP7 pattern (CP8-PRISMOv..., CP9-PEPPERMINT...v..., with .pdf / -compressed.pdf / dot, dash and underscore variants) | All HTTP 404. A Wayback CDX query on that folder (prefix `ATCW`) returns only one Card Wars PDF capture, the 2023 `ATCW-CardBreakdown.pdf`, plus product images; the CP7 rulebook, the Ultimate Collection rulebook and the REV2 booklet are not archived. The Wayback API timed out or was "temporarily offline" several times. |
| Kickstarter pages | 2025 campaign page (https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2025), 46 of its 50 updates fetched and keyword-searched (rulebook, deck list, breakdown, clarification, FAQ, errata, tokens; 4 had no resolvable link); 10th Anniversary page and its 51 updates listed (updates 39-50 there are cross-posts about the 2025/2026 campaigns); 2026 page and its 24 readable updates, keyword-searched | Links in the 2025 page story: only the Ultimate Collection rulebook (https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW.ULT.COLL.RULEBK.pdf). Links in the 2026 page story: the Doubles rulebook, the DarkLands rulebook and the CP7 rulebook only. The "3 New Collector's Packs" section of the 2025 page (image) shows hero cards and a card collage, no lists. No update mentions a deck breakdown. |
| BoardGameGeek | Pages in a real browser: Flame Princess/Fern https://boardgamegeek.com/boardgame/439372 , Prismo/Lich /439373 , Peppermint Butler/Magic Man /439374 , Ultimate Collection https://boardgamegeek.com/boardgamecompilation/410004 ; the BGG XML API returns 401 (token needed) | Files tab: "No files found" for all three packs. Ultimate Collection files: one official web link marked dead (2026-03-28). A community deck-list spreadsheet exists (https://boardgamegeek.com/filepage/268727) but predates the 2025 line. |
| archive.org | advanced search for "card wars" and for the hero names | Only phone-app builds and the 2014 Finn/Jake rulebook scan; nothing for the 2025 line. |
| Retailers / web search | five searches for rulebook, breakdown, insert | Only retailer pages. |
| Card Dweeb | https://www.carddweeb.com/Decks/User?userId=0 | Still exactly 22 official decks (ids 1000-1021); the CornDome repo (https://github.com/itderrickh/CornDome) has no seed migration after `20260924145545_SeedOfficialAccount`. cp8 and cp9 stay tier B. |

* What would settle cp8/cp9: the printed rulebooks inside the retail boxes (each should have a Deck Breakdown on the back, like the CP7 one) or a photo/scan of them; or ask Cryptozoic customer service whether CP8/CP9 rulebook PDFs exist.
* Indirect support for the Card Dweeb lists of cp8/cp9, not proof: the Cryptozoic product page tile counts match the lists' Landscapes (already recorded in `deck_inventory.md` section 5); the database set membership of cp8 (52 entries = 2 heroes + 50 cards) and cp9 (50 = 2 + 48) equals exactly the union of the two lists of each pack (checked by script; same property holds for cp7 and cp3), though that data comes from the same third party; and the cp7 comparison above shows that this account's list was exact for the one pack I can check against a publisher document.

## 2. The two open conflicts

### 2a. Marceline (Blood Transfusion, id 195)

| Evidence | URL and location | Data |
|---|---|---|
| Publisher PDF, 2023 | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown.pdf?v=1701714942 , MARCELINE block | row item: `1x Nightmare Fuel` (third item of the first row) |
| Publisher PDF, REV2 (Feb 2025) | https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW-CardBreakdown-3.5x7inch-REV2.pdf?v=1739481817 , PDF page 4, MARCELINE block | same position: `1x Blood Transfusion` |
| Publisher PDF, REV2 clarifications | same file, PDF page 9, entry "Blood Transfusion" | the booklet explains the card (a card removed from the game goes in the box and returns to its deck after the game), so the publisher uses this name for a card in the Ultimate Collection |
| Card scan, (s24) Cryptozoic copyright, Marceline hero icon | https://www.carddweeb.com/CardImages/generated/medium/Blood_Transfusion.png | printed title: Blood Transfusion, Rainbow Spell, cost 0 |
| DB | https://www.carddweeb.com/api/cards (id 195) | name Blood Transfusion, set cp4; no card named Nightmare Fuel among 1003 cards |
| Image repository file list | https://api.github.com/repos/itderrickh/CardWarsImages/git/trees/master?recursive=1 (1047 entries, repo pushed 2026-11-04, fetched today) | `Blood_Transfusion.png` present; no file whose name contains "Nightmare_Fuel" or "Fuel" ("Field_of_Nightmares.png" is a different card) |

* Verdict: Blood Transfusion is correct. The publisher fixed its own infographic between Dec 2023 and Feb 2025. "Nightmare Fuel" was either a typo or an old/working name; I found no card, listing or image with that title anywhere, so no evidence it was ever printed (I cannot exclude that a 2016 print used another title for the same slot; the printed (s24) card says Blood Transfusion). Action for the data: Marceline is fully tier A against REV2 with no conflict; `verified` can be true and the conflict note can say "resolved by REV2".

### 2b. Cake (Mr. Slicer, id 287)

| Evidence | URL and location | Data |
|---|---|---|
| Publisher PDF, 2023 | ATCW-CardBreakdown.pdf (URL above), CAKE block | `1x Sharp Guy` (first item of the second row) |
| Publisher PDF, REV2 | ATCW-CardBreakdown-3.5x7inch-REV2.pdf (URL above), PDF page 5, CAKE block | still `1x Sharp Guy` |
| Card scan, (s24) Cryptozoic copyright, Cake hero icon | https://www.carddweeb.com/CardImages/generated/medium/Mr._Slicer.png | printed title: Mr. Slicer, Cornfield Creature, cost 1, ATK 1, DEF 5, text with FLOOP dealing 2 damage to the opposing Creature in this Lane |
| DB | https://www.carddweeb.com/api/cards (id 287) | name Mr. Slicer, set cp6 only; no card named Sharp Guy among 1003 cards |
| Set arithmetic (supporting only, depends on third-party data) | DB card sets | cp6 has 50 entries = 2 heroes + 48 cards; the two lists (Fionna, Cake) contain exactly those 48 distinct cards, Mr. Slicer included, so there is no spare cp6 card that "Sharp Guy" could be. Same arithmetic holds for cp4. |
| Image repository file list | GitHub tree URL above | `Mr._Slicer.png` present; no file containing "Sharp" |
| Web search | two searches for each name | no result for a card called Sharp Guy; nothing useful for Mr. Slicer |

* Verdict: Mr. Slicer is the printed card; "Sharp Guy" is an error (or a pre-print working name) that the publisher has not corrected even in the Feb 2025 booklet. The rest of the Cake list (39 slots) is confirmed identical to the publisher's. Action for the data: Cake can be marked publisher confirmed with the note "publisher PDFs name this slot Sharp Guy; the card is Mr. Slicer", and the conflict marked resolved by card scan. If you want a stricter rule ("only mark confirmed when names match"), keep Cake at tier A* and Marceline at tier A.

## 3. Doubles Deluxe: 164 vs 160

* Box back (publisher product image, 2000x1054): https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW_DoublesTournament_ProductPg_Back.jpg?v=1745869594 (via https://cryptozoic.com/products/adventure-time-card-wars-doubles-tournament-deluxe-edition) Contents box lists, in order: 164 Game Cards; 4 Oversized Hero Cards; 9 Bonus Oversized Hero Cards; 16 Landscape Tiles; hit point and frozen tokens; 1 Rulebook. The product text says "164 Standard Game Cards (and a replacement 'Twinsies' card)".
* Rulebook (https://cdn.shopify.com/s/files/1/0464/6961/1676/files/ATCW.DOUBLES.TRNMNT.RULEBK-2025-Compressed.pdf), contents list on PDF page 1: "4 Decks of 40 Cards" (= 160), 4 oversized heroes + 9 bonus heroes; the four printed lists (PDF page 12) each sum to 40 (31, 30, 32, 32 distinct cards), 160 in total. The original Q3 2016 solicitation (https://deviramericas.com/wp-content/uploads/2016/03/Adventure-Time-Card-Wars-Doubles-Tournament-solicitation.pdf) says 160 Game Cards, 16 Landscapes, 4 Heroes.
* The Ultimate Collection uses the same style of count and it adds up to the decks only: 480 Standard Game Cards for 12 decks of 40 (12 hero cards are counted separately).
* Candidate explanations and how they fare: (1) the 4 oversized hero cards counted again as game cards: unlikely, the same box back lists them on a separate line; (2) 4 extra game cards in the Deluxe box that are not part of the four decks (spares, reference or replacement cards): fits the numbers (160 + 4), but no document names them; (3) a counting error on the box/product page (the box back and the product page share the number, so an error would have been copied): possible. The bonus heroes are 9 more oversized cards, not game cards, so they do not explain it.
* Verdict: unexplained. For the engine only the four 40-card lists matter and both the rulebook (p.12) and the REV2 booklet (p.6-7) print the same lists. To close it: count the cards of a physical Deluxe box or ask Cryptozoic.

## 4. 2026 packs and the Enchiridion Battle Box

| Item | Result | Where checked |
|---|---|---|
| Adult Finn vs. Hunson Abadeer (cp10), GOLB vs. Banana Guard (cp11), Prince Gumball vs. Marshall Lee (cp12): full lists | None published. Nothing shipped (estimated delivery Sep 2027 on the reward tiers). The campaign is live, ends 2026-11-25. | The 24 readable updates of the 2026 project (https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026/posts), all 10 followers-only updates are login-gated and unread (#8, 10, 14, 15, 19, 22, 24, 27, 30, 33); campaign page; press release https://cryptozoic.com/blogs/articles/adventure-time-card-wars-2026-press-release ; Cryptozoic feed (41 Card Wars products, none is cp10-12); Card Dweeb official account (still 22 decks) and its DB (set sizes now cp10 32, cp11 22, cp12 33 entries = previews, unchanged since the last pass); CornDome repo (no new seed). |
| Hero ids and texts in the DB | unchanged (914 Adult Finn, 915 Hunson Abadeer, 916 GOLB, 917 Banana Guard, 880 Prince Gumball, 883 Marshall Lee) | live API |
| Enchiridion Battle Box | A storage box, not decks. The campaign page section "Enchiridion Battle Box" (image text, https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026) says it makes it easy to pack 2 decks' worth of cards, Landscapes and tokens into a Book of Heroes-inspired box with a vacuum-formed tray, transparent lid and magnetic flap, and that it includes an exclusive borderless alternate-art BMO hero card chosen by fans. The press release's phrase "packs two decks, Landscapes, and tokens" refers to what the box holds. So there is no Enchiridion deck list to wait for; the two `enchiridion_battle_box_deck_*` placeholder entries in `decks_candidate.json` should be removed or re-labelled "storage box, no decks". The retailer tier text (3 Enchiridion Battle Boxes) and the Whole Schmozzle tier list the box as an item among accessories. | campaign page, 2026-11-19 |

## 5. Hunson Abadeer's Landscapes

* Kickstarter 2026 update #21, "$1 Million in Pledges! Bonus 5th Coin Added!", 2026-11-06: https://www.kickstarter.com/projects/cze/adventure-time-card-wars-2026/posts/4851886 (a copy was cross-posted in the 2025 project as post 4852676). In its "Designer Diary: Hunson Abadeer" section the deck is called "Hunson Abadeer's NiceLands/IcyLands deck", and the text contrasts "the IcyLands" (an ice cube corporation) with "the NiceLands" (a Victorian-style romance) for the two halves of the deck.
* Not stated anywhere I could read: the tile split (two of each, or 3+1). The hero text in the DB (915: first time your HP changes in your turn, freeze 1 unfrozen Landscape) is consistent with the designer description (freeze a Landscape of your choice the first time your HP changes during your turn).
* The 8 tiles of the cp10 pack therefore cover these types: Adult Finn's Blue Plains, Cornfield and LavaFlats (KS update #18, 2026-11-04, post 4850310) and Hunson's NiceLands and IcyLands. Totals per type are not published.

## 6. Other findings that affect the data

1. `decks_candidate.json` suggestions (not applied, outside `research\`): `flame_princess` and `fern` -> evidence tier A (CP7 rulebook p.7), `publisher_confirmed: true`; add a spelling note for "Broil Coils". `marceline` -> conflict resolved by REV2 and card scan. `cake` -> conflict resolved by the card scan, publisher PDFs both wrong. Replace the 16-deck source reference "2023 PDF" by "REV2 booklet (2025-02-13), superseding the 2023 PDF". `enchiridion_battle_box_deck_1/2` -> remove. Hunson Abadeer Landscapes -> NiceLands, IcyLands.
2. Rules changes found that may matter for the engine are in `keywords.md` (Burn timing, 0-cost cards now need a matching Landscape in the CP7 rulebook, Gobble/Whump, Teamwork).
3. CP7 rulebook says its card images come from all three 2025 packs and prints a breakdown only for the two decks it includes.

## 7. What I could not fetch or read

* CP8 and CP9 rulebooks (see 1.3).
* 10 followers-only 2026 Kickstarter updates; the "Ask the Game Designer" videos.
* Wayback Machine: the CDX API was unreliable (504 or "Temporarily Offline" several times), so the negative result for the CDN folder covers only the queries that did return.
* BoardGameGeek: API needs a token; I could only read the HTML pages through a real browser session.
* Cryptozoic product HTML pages return HTTP 429 to scripts; the Shopify JSON feed was used, plus one product page read in a browser.
* I closed the browser tab I used; all downloads and scratch extractions are outside the project (session scratchpad).
