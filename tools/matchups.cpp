// Round-robin of the playable 1x1 decks played by the bot, to see which deck wins most (and which matchups are lopsided).
//   matchups <data dir> [games per pair, default 30] [id1,id2,...  only these decks, prints the full matrix]
// Every deck meets every other deck; each pair is played from both seats (so the first-turn advantage cancels out). A draw or a game that hits the
// turn cap counts as half a win. Doubles decks are left out: they are built for 2x2 and their Teamwork cards need a partner.
// This measures how the deck does in the hands of the project's bot, not how it does in the hands of a person: a deck whose cards need clever
// choices is under-rated, one that just attacks is over-rated.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"

using namespace cw;

namespace {

// 1 = seat 0 won, 0 = seat 1 won, 0.5 = draw / turn cap
double playOne(const BuiltDeck& a, const BuiltDeck& b, std::uint32_t seed) {
    PlayerSetup sa{"A", a.cards, a.landscapes, a.hero};
    PlayerSetup sb{"B", b.cards, b.landscapes, b.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(sa), std::move(sb), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();
    int steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 300 && steps++ < 30000) {
        const int self = g.activePlayer();
        if (const PendingChoice* c = g.pendingChoice()) {
            if (!botResolveChoice(g, c->player)) break;
        } else if (!botTryPlay(g, self)) {
            if (g.phase() == Phase::Main) g.startFight();
            else if (g.phase() == Phase::Fight) {
                bool fought = false;
                for (int l = 0; l < config::kLaneCount && !fought; ++l) {
                    const Lane& lane = g.player(self).lanes[static_cast<std::size_t>(l)];
                    if (lane.creature && !lane.exhausted && g.previewFight(l).valid) { g.fightWith(l); fought = true; }
                }
                if (!fought) g.endTurn();
            }
        }
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) return *g.winner() == 0 ? 1.0 : 0.0;
    return 0.5;
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) { std::cerr << "usage: matchups <data dir> [games per ordered pair]\n"; return 2; }
    const int perPair = argc > 2 ? std::max(2, std::atoi(argv[2])) : 30;
    auto read = [&](const char* name) {
        std::ifstream in(fs::path(argv[1]) / name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    auto cards = parseCardArray(nlohmann::json::parse(read("cards_cache.json"))).cards;
    attachAbilities(cards);
    applyTranslations(cards, nlohmann::json::parse(read("pt_br.json")));
    std::vector<std::string> errors;
    const auto defs = parseDeckDefs(read("decks.json"), errors);

    struct Entry { std::string id, name, evidence; BuiltDeck deck; };
    std::vector<Entry> decks;
    for (const auto& d : defs) {
        if (d.format == "doubles") continue;
        BuiltDeck built = buildDeck(d, cards);
        const auto state = deckState(d, built);
        if (state != DeckState::Verified && state != DeckState::Playable) continue;
        if (argc > 3 && (std::string(",") + argv[3] + ",").find("," + d.id + ",") == std::string::npos) continue;
        decks.push_back({d.id, d.name, d.evidence, std::move(built)});
    }
    const std::size_t n = decks.size();
    std::vector<std::vector<double>> score(n, std::vector<double>(n, 0.0));   // score[i][j]: wins of deck i against deck j (half for draws)
    std::vector<std::vector<int>> games(n, std::vector<int>(n, 0));
    std::uint32_t seed = 1000;
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            for (int k = 0; k < perPair; ++k) {
                const bool swap = k % 2 == 1;   // half of the games with deck j in seat 0
                const double r = swap ? 1.0 - playOne(decks[j].deck, decks[i].deck, ++seed) : playOne(decks[i].deck, decks[j].deck, ++seed);
                score[i][j] += r;
                score[j][i] += 1.0 - r;
                ++games[i][j];
                ++games[j][i];
            }
        }
    }

    struct Row { std::size_t idx; double rate; };
    std::vector<Row> rows;
    for (std::size_t i = 0; i < n; ++i) {
        double w = 0;
        int g = 0;
        for (std::size_t j = 0; j < n; ++j) { w += score[i][j]; g += games[i][j]; }
        rows.push_back({i, g ? w / g : 0.0});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.rate > b.rate; });
    std::cout << "Round-robin com o bot, " << n << " baralhos 1x1, " << perPair << " partidas por par (metade em cada assento)\n\n";
    std::cout << std::left << std::setw(4) << "#" << std::setw(24) << "baralho" << std::setw(14) << "vitorias" << std::setw(36) << "melhor confronto" << "pior confronto\n";
    int rank = 0;
    for (const Row& r : rows) {
        std::size_t best = r.idx == 0 ? 1 : 0, worst = best;
        for (std::size_t j = 0; j < n; ++j) {
            if (j == r.idx) continue;
            const double rate = score[r.idx][j] / games[r.idx][j];
            if (rate > score[r.idx][best] / games[r.idx][best] || best == r.idx) best = j;
            if (rate < score[r.idx][worst] / games[r.idx][worst] || worst == r.idx) worst = j;
        }
        std::ostringstream pct, b, w;
        pct << std::fixed << std::setprecision(1) << r.rate * 100 << "%";
        b << decks[best].name << " " << std::fixed << std::setprecision(0) << score[r.idx][best] / games[r.idx][best] * 100 << "%";
        w << decks[worst].name << " " << std::fixed << std::setprecision(0) << score[r.idx][worst] / games[r.idx][worst] * 100 << "%";
        std::cout << std::left << std::setw(4) << ++rank << std::setw(24) << decks[r.idx].name << std::setw(14) << pct.str() << std::setw(36) << b.str() << w.str() << "\n";
    }
    if (argc > 3) {   // matrix: row deck's win rate against the column deck
        std::cout << '\n' << "Matriz (linha contra coluna)" << '\n' << std::setw(20) << "";
        for (std::size_t j = 0; j < n; ++j) std::cout << std::setw(20) << decks[j].name;
        std::cout << '\n';
        for (std::size_t i = 0; i < n; ++i) {
            std::cout << std::left << std::setw(20) << decks[i].name;
            for (std::size_t j = 0; j < n; ++j) {
                std::ostringstream c;
                if (i == j) c << "-"; else c << std::fixed << std::setprecision(0) << score[i][j] / games[i][j] * 100 << "%";
                std::cout << std::setw(20) << c.str();
            }
            std::cout << '\n';
        }
    }
    return 0;
}
