// How strong is the strong bot (src/StrongBot.cpp)? Plays it against the plain bot, or against its first version, over many deck pairs and from both seats.
//   strongtest <data dir> [games per deck pair, default 4] [thinking ms per decision, default 600] [opponent: plain|legacy] [subject: new|legacy] [threads]
// Prints the subject win rate (a draw counts as half). 50% would mean no gain over the opponent.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "Ability.hpp"
#include "Bot.hpp"
#include "CardCatalog.hpp"
#include "DeckLibrary.hpp"
#include "Game.hpp"
#include "StrongBot.hpp"

using namespace cw;

namespace {

struct Contender {
    bool strong = false;
    StrongConfig cfg;
};

// 1 = seat `subjectSeat` wins
double play(const BuiltDeck& subjectDeck, const BuiltDeck& oppDeck, bool subjectFirst, std::uint32_t seed, const Contender& subject, const Contender& opp, std::mt19937& rng) {
    const BuiltDeck& d0 = subjectFirst ? subjectDeck : oppDeck;
    const BuiltDeck& d1 = subjectFirst ? oppDeck : subjectDeck;
    const int subjectSeat = subjectFirst ? 0 : 1;
    PlayerSetup a{"A", d0.cards, d0.landscapes, d0.hero};
    PlayerSetup b{"B", d1.cards, d1.landscapes, d1.hero};
    GameOptions o;
    o.seed = seed;
    Game g(std::move(a), std::move(b), o);
    g.mulligan(0);
    g.mulligan(1);
    g.start();
    int steps = 0;
    while (!g.winner() && !g.isDraw() && g.turnNumber() < 200 && steps++ < 20000) {
        const PendingChoice* c = g.pendingChoice();
        const int actor = c ? c->player : g.activePlayer();
        const Contender& who = actor == subjectSeat ? subject : opp;
        const CommandExec exec = [&g](const Command& cmd) { return applyCommand(g, cmd); };
        if (who.strong) {
            if (!strongBotStep(g, actor, exec, rng, who.cfg) && !botStepCommand(g, actor, exec)) break;
        } else if (!botStepCommand(g, actor, exec)) {
            break;
        }
        g.takeLog();
        g.takeEvents();
    }
    if (g.winner()) return *g.winner() == subjectSeat ? 1.0 : 0.0;
    return 0.5;
}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc < 2) return 2;
    const int perPair = argc > 2 ? std::max(2, std::atoi(argv[2])) : 4;
    const int timeMs = argc > 3 ? std::max(10, std::atoi(argv[3])) : 600;
    const std::string opponent = argc > 4 ? argv[4] : "plain";
    const std::string subjectMode = argc > 5 ? argv[5] : "new";
    const int threads = argc > 6 ? std::atoi(argv[6]) : 0;
    const double shaping = argc > 7 ? std::atof(argv[7]) : 0.0;
    const bool mirror = argc > 8 && std::string(argv[8]) == "mirror";   // the opponent plays the same deck as the subject
    const std::size_t maxDecks = argc > 9 ? static_cast<std::size_t>(std::atoi(argv[9])) : 1000;
    Contender subject, opp;
    subject.strong = true;
    subject.cfg.timeMs = timeMs;
    subject.cfg.threads = threads;
    subject.cfg.shaping = shaping;
    subject.cfg.legacy = subjectMode == "legacy";
    opp.strong = opponent != "plain";
    opp.cfg.legacy = true;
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
    struct Entry { std::string id, name; BuiltDeck deck; };
    std::vector<Entry> decks;
    for (const auto& d : defs) {
        if (d.format == "doubles") continue;
        BuiltDeck built = buildDeck(d, cards);
        const auto state = deckState(d, built);
        if (state == DeckState::Verified || state == DeckState::Playable) decks.push_back({d.id, d.name, std::move(built)});
    }
    std::mt19937 rng(777);
    std::uint32_t seed = 5000;
    double total = 0;
    int games = 0;
    const auto start = std::chrono::steady_clock::now();
    // every deck as the subject against three other decks of the list
    for (std::size_t i = 0; i < decks.size() && i < maxDecks; ++i) {
        double sum = 0;
        int n = 0;
        for (std::size_t k = 1; k <= (mirror ? 1u : 3u); ++k) {
            const Entry& other = mirror ? decks[i] : decks[(i + k * 5) % decks.size()];
            for (int g = 0; g < perPair; ++g) {
                sum += play(decks[i].deck, other.deck, g % 2 == 0, ++seed, subject, opp, rng);
                ++n;
            }
        }
        total += sum;
        games += n;
        std::cout << decks[i].name << ": subject wins " << (sum / n * 100) << "% (" << n << " games)\n" << std::flush;
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "\nTOTAL: " << subjectMode << " strong bot (" << timeMs << " ms/decision) wins " << (total / games * 100) << "% of " << games << " games against the " << opponent
              << " bot (" << secs << " s)\n";
    return 0;
}

