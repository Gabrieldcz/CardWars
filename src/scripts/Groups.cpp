#include "scripts/Groups.hpp"

#include "CardScripts.hpp"

namespace cw {

void registerAllScriptGroups(CardScripts& scripts) {
    registerFinnJake(scripts);
    registerBmoLady(scripts);
    registerIceKingMarceline(scripts);
    registerLemongrabGunter(scripts);
    registerFionnaCake(scripts);
    registerFlameFern(scripts);
    registerPeppermintMagicMan(scripts);
    registerDoubles(scripts);
    registerDoublesB(scripts);
}

} // namespace cw
