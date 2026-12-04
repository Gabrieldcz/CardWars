// Prints, for each landscape type, how many cards of the starter deck have a fully executed text. Usage: deckstat <data dir>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include "Ability.hpp"
#include "CardCatalog.hpp"
#include "DeckBuilder.hpp"
int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    std::ifstream in(fs::path(argv[1]) / "cards_cache.json", std::ios::binary); std::stringstream ss; ss << in.rdbuf();
    auto cards = cw::parseCardArray(nlohmann::json::parse(ss.str())).cards;
    cw::attachAbilities(cards);
    std::ifstream tr(fs::path(argv[1]) / "pt_br.json", std::ios::binary); std::stringstream ts; ts << tr.rdbuf();
    const auto st = cw::applyTranslations(cards, nlohmann::json::parse(ts.str()));
    std::cout << "translations applied " << st.applied << " missing " << st.missing << "\n";
    for (auto t : {cw::LandscapeType::BluePlains, cw::LandscapeType::Cornfield, cw::LandscapeType::UselessSwamp, cw::LandscapeType::SandyLands,
                   cw::LandscapeType::NiceLands, cw::LandscapeType::IcyLands, cw::LandscapeType::LavaFlats}) {
        const auto r = cw::buildStarterDeck(cards, t);
        std::cout << cw::ptName(t) << ": " << (r.error.empty() ? "ok" : r.error) << " full " << r.fullEffectCards << " partial " << r.partialEffectCards << "\n";
    }
}
