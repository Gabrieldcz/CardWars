#pragma once
// One register function per group of decks; each lives in its own file so that the groups can be written independently.
// A card id may be registered by exactly one group (CardScripts::add throws on a duplicate).
namespace cw {

class CardScripts;

void registerFinnJake(CardScripts& scripts);           // Collector's Pack Finn vs. Jake (cp1)
void registerBmoLady(CardScripts& scripts);            // BMO vs. Lady Rainicorn (cp2)
void registerIceKingMarceline(CardScripts& scripts);   // Ice King vs. Marceline (cp4)
void registerLemongrabGunter(CardScripts& scripts);    // Lemongrab vs. Gunter (cp5)
void registerFionnaCake(CardScripts& scripts);         // Fionna vs. Cake (cp6)
void registerFlameFern(CardScripts& scripts);          // Flame Princess vs. Fern (cp7)
void registerPeppermintMagicMan(CardScripts& scripts); // Peppermint Butler vs. Magic Man (cp9)
void registerDoubles(CardScripts& scripts);            // Doubles Tournament: Jake and Charlie decks, and the Teamwork cards
void registerDoublesB(CardScripts& scripts);           // Doubles Tournament: Grand Prix and Moniker decks

void registerAllScriptGroups(CardScripts& scripts);

} // namespace cw
