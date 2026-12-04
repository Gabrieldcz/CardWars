#include <fstream>
#include <iostream>
#include <sstream>
#include "Ability.hpp"
#include "CardCatalog.hpp"
int main(int argc, char** argv) {
    std::ifstream in(argv[1], std::ios::binary); std::stringstream ss; ss << in.rdbuf();
    auto cards = cw::parseCardArray(nlohmann::json::parse(ss.str())).cards;
    const int type = std::stoi(argv[2]); const size_t maxLen = std::stoul(argv[3]);
    for (const auto& c : cards) {
        if (static_cast<int>(c.type) != type || !c.cost) continue;
        const auto r = cw::compileAbility(c);
        if (r.status == cw::AbilityStatus::Unsupported && c.ability.size() <= maxLen) std::cout << c.id << " | " << c.name << " | " << c.ability << "\n";
    }
}
