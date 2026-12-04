// Prints how many cards the ability engine understands. Usage: coverage <cards_cache.json> [--list]
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "Ability.hpp"
#include "CardCatalog.hpp"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const auto parsed = cw::parseCardArray(nlohmann::json::parse(ss.str()));
    auto cards = parsed.cards;
    cw::attachAbilities(cards);
    std::map<std::string, std::array<int, 3>> byGroup;
    std::map<std::string, int> reasons;
    int total = 0;
    for (const auto& c : cards) {
        if (!cw::isPlayableType(c.type)) continue;
        ++total;
        const std::string key = std::string(cw::ptName(c.type)) + " / " + cw::toString(c.landscape);
        byGroup[key][static_cast<int>(c.abilityStatus)]++;
        if (c.abilityStatus == cw::AbilityStatus::Unsupported) {
            const auto r = cw::compileAbility(c);
            reasons[r.reason.substr(0, 90)]++;
        }
    }
    int s = 0, u = 0, n = 0;
    for (const auto& [k, v] : byGroup) { n += v[0]; s += v[1]; u += v[2]; }
    std::cout << "playable " << total << " | no text " << n << " | supported " << s << " | unsupported " << u << "\n";
    for (const auto& [k, v] : byGroup) std::cout << "  " << k << ": none " << v[0] << " ok " << v[1] << " unsupported " << v[2] << "\n";
    if (argc > 2) {
        std::multimap<int, std::string, std::greater<>> sorted;
        for (const auto& [r, c] : reasons) sorted.insert({c, r});
        int shown = 0;
        for (const auto& [c, r] : sorted) { std::cout << c << "  " << r << "\n"; if (++shown >= 70) break; }
    }
}
