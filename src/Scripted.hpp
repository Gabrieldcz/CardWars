#pragma once
// Cards whose rules are written by hand in GameScripts.cpp (exact text, card by card), instead of being compiled
// from the English text by Ability.cpp. IDs are CarddWeb card ids (SOURCE A), set "Prismo Vs The Lich" (code cp8).
#include <algorithm>
#include <array>
#include <optional>

namespace cw::cp8 {

// Prismo's landscapes (Blue Plains, Cornfield, SandyLands, LavaFlats)
inline constexpr int DualcastAdept = 585, DuplicastSorcerer = 600, SpellboundMystic = 750;
inline constexpr int ZebracornSeigeShucker = 681, BroogRider = 751;
inline constexpr int DuneBugBuggie = 599, OasisGuardian = 643, PrismaticWarBeetle = 749;
inline constexpr int Hothead = 627, LavaAnts = 752, TectonicTardigrade = 753;
inline constexpr int GaleBladeTornado = 720, KillerStilts = 709, SandSynergy = 757, Cyclone = 758;
inline constexpr int CampKernel = 760, WellspringApartments = 679, PepperPalace = 761;
// The Lich's landscapes (Useless Swamp, IcyLands)
inline constexpr int Robomination = 653, Tentacreeper = 655, MudpieZombies = 762, NightOwl = 763, PitPython = 764;
inline constexpr int RotrootRooter = 765, Filthflinger = 766, BarrowBaron = 860;
inline constexpr int Blizzardpaw = 573, Bitterchill = 586, Frostcrown = 610, Icefang = 628, Winterhide = 657, Coldclaw = 767;
inline constexpr int GossamerBeam = 616, MireMadness = 770, Whiteout = 771, GlacialDrift = 772;
inline constexpr int WraithwoodLodge = 773, ScrappysSalvageBog = 774, CoolConeCafe = 775;
// Rainbow cards of the set
inline constexpr int Prismatarchia = 725, Clampire = 754, CarrierCrab = 755, Chameleon = 756, KangarooPat = 769;
inline constexpr int WaterfallOfSwords = 716, GrimExchange = 759, PhoenixPyre = 776;
// Heroes
inline constexpr int HeroPrismo = 647, HeroLich = 670;
// Also in the set but executed by the generic compiler (their text is in its subset): President Sweetcorn (650),
// Support Saguaro (748), Lambpire (768).

inline constexpr std::array<int, 49> kScripted = {
    DualcastAdept, DuplicastSorcerer, SpellboundMystic, ZebracornSeigeShucker, BroogRider, DuneBugBuggie, OasisGuardian,
    PrismaticWarBeetle, Hothead, LavaAnts, TectonicTardigrade, GaleBladeTornado, KillerStilts, SandSynergy, Cyclone,
    CampKernel, WellspringApartments, PepperPalace, Robomination, Tentacreeper, MudpieZombies, NightOwl, PitPython,
    RotrootRooter, Filthflinger, BarrowBaron, Blizzardpaw, Bitterchill, Frostcrown, Icefang, Winterhide, Coldclaw,
    GossamerBeam, MireMadness, Whiteout, GlacialDrift, WraithwoodLodge, ScrappysSalvageBog, CoolConeCafe, Prismatarchia,
    Clampire, CarrierCrab, Chameleon, KangarooPat, WaterfallOfSwords, GrimExchange, PhoenixPyre, HeroPrismo, HeroLich,
};

} // namespace cw::cp8

// "Princess Bubblegum vs Lumpy Space Princess" (cp3), SOURCE A. Cards not listed here are compiled from their text.
namespace cw::cp3 {
// Princess Bubblegum (NiceLands)
inline constexpr int ApplePieclops = 119, NiceasaurusRex = 136, Pieclops = 137, RainbowEyebat = 139, Snakemint = 141;
inline constexpr int FallingStar = 148, Piestorm = 151, RingOfFluffy = 152, CaveOfSolitude = 157, WindmillOfHealth = 161;
inline constexpr int GreenCandy = 149;
// Lumpy Space Princess (Blue Plains + Useless Swamp)
inline constexpr int BrainGooey = 121, GrapeDjinni = 131, HeadphoneJerk = 132, TravelinSkeleton = 144;
inline constexpr int PantsOfAwesome = 150, SubliminalStrength = 154, Pyramidia = 160;
inline constexpr int DragonFoot = 126, Herculeye = 133, InfiniteFigure = 134, PinkMerwitch = 138, SkeletalHand = 140;
inline constexpr int SquattingBaldMan = 142, Steakchop = 143, ToiletOfDoom = 155, Mausoleum = 158, NightTower = 159;
inline constexpr int Dogboy = 125, Volcano = 156;
// Heroes
inline constexpr int HeroLumpySpacePrincess = 113, HeroPrincessBubblegum = 114;
inline constexpr std::array<int, 32> kScripted = {
    ApplePieclops, NiceasaurusRex, Pieclops, RainbowEyebat, Snakemint, FallingStar, Piestorm, RingOfFluffy, CaveOfSolitude,
    WindmillOfHealth, GreenCandy, BrainGooey, GrapeDjinni, HeadphoneJerk, TravelinSkeleton, PantsOfAwesome, SubliminalStrength,
    Pyramidia, DragonFoot, Herculeye, InfiniteFigure, PinkMerwitch, SkeletalHand, SquattingBaldMan, Steakchop, ToiletOfDoom,
    Mausoleum, NightTower, Dogboy, Volcano, HeroLumpySpacePrincess, HeroPrincessBubblegum,
};
} // namespace cw::cp3

namespace cw {

// Cards with a script in the registry (CardScripts.hpp, src/scripts/*.cpp) count as scripted too.
bool registryHasScript(int cardId);

inline bool isScriptedCard(int id) {
    return std::find(cp8::kScripted.begin(), cp8::kScripted.end(), id) != cp8::kScripted.end() ||
           std::find(cp3::kScripted.begin(), cp3::kScripted.end(), id) != cp3::kScripted.end() || registryHasScript(id);
}

// How a scripted activated ability is paid. Floop = the card becomes exhausted (not on the first turn);
// discardCost = cards discarded from hand (chosen by the player right after); limit = uses per turn (0 = no limit).
struct ScriptActivation {
    bool floop = false;
    int discardCost = 0;
    int limit = 0;
    int actionCost = 0;   // "Pay N action >>>": Actions spent when the ability is used
};

std::optional<ScriptActivation> registryActivation(int cardId);

inline std::optional<ScriptActivation> scriptedActivation(int id) {
    switch (id) {
        case cp8::DuplicastSorcerer: case cp8::Winterhide:
        case cp3::TravelinSkeleton: case cp3::SkeletalHand: case cp3::Pyramidia: case cp3::NightTower:
            return ScriptActivation{true, 0, 0};
        case cp3::DragonFoot: return ScriptActivation{false, 1, 5};
        case cp3::Herculeye: case cp3::PinkMerwitch: case cp3::Dogboy: return ScriptActivation{false, 1, 1};
        case cp3::InfiniteFigure: case cp3::SquattingBaldMan: case cp3::CaveOfSolitude: return ScriptActivation{false, 1, 0};
        default: return registryActivation(id);
    }
}

// Scripted cards with an activated ability (for the UI tag).
inline bool scriptedHasFloop(int id) { return scriptedActivation(id).has_value(); }

} // namespace cw
