#include "Ability.hpp"
#include "Scripted.hpp"

#include <algorithm>
#include <cctype>
#include <functional>
#include <regex>
#include <sstream>

namespace cw {

namespace {

using Ops = std::vector<Op>;

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

int amountOf(const std::string& raw) {
    const std::string s = lower(raw);
    if (s == "a" || s == "an" || s == "one") return 1;
    return std::stoi(s);
}

std::optional<LandscapeType> typeOf(const std::string& raw) {
    std::string s;
    for (const char c : lower(raw)) if (c != ' ') s.push_back(c);
    if (s == "blueplains") return LandscapeType::BluePlains;
    if (s == "cornfield") return LandscapeType::Cornfield;
    if (s == "uselessswamp") return LandscapeType::UselessSwamp;
    if (s == "sandylands") return LandscapeType::SandyLands;
    if (s == "nicelands") return LandscapeType::NiceLands;
    if (s == "icylands") return LandscapeType::IcyLands;
    if (s == "lavaflats") return LandscapeType::LavaFlats;
    if (s == "rainbow") return LandscapeType::Rainbow;
    return std::nullopt;
}

const std::string kTypeRx = "(blue ?plains|cornfield|useless ?swamp|sandy ?lands|nice ?lands|icy ?lands|lava ?flats|rainbow)";

constexpr auto kIcase = std::regex_constants::ECMAScript | std::regex_constants::icase;

std::regex rx(const std::string& pattern) { return std::regex("^" + pattern + "$", kIcase); }

TargetKind targetFromQualifier(const std::string& q) {
    const std::string s = lower(q);
    if (s.find("opposing") != std::string::npos) return TargetKind::OpposingCreature;
    if (s.find("friendly") != std::string::npos) return TargetKind::TeamCreature;
    return TargetKind::AnyCreature;
}

Op makeOp(OpKind k, int n = 0, TargetKind t = TargetKind::None, int m = 0) {
    Op o;
    o.kind = k;
    o.n = n;
    o.m = m;
    o.target = t;
    return o;
}

Op withType(Op o, const std::string& typeText) {
    if (!typeText.empty()) o.filterType = typeOf(typeText);
    return o;
}

Op withCountLandscape(Op o, const std::string& typeText) {
    if (!typeText.empty()) o.countLandscape = typeOf(typeText);
    return o;
}

struct AtomicRule {
    std::regex re;
    std::function<Op(const std::smatch&)> build;
};

const std::vector<AtomicRule>& atomicRules() {
    static const std::vector<AtomicRule> rules = [] {
        std::vector<AtomicRule> r;
        auto add = [&r](const std::string& p, std::function<Op(const std::smatch&)> f) { r.push_back({rx(p), std::move(f)}); };

        add(R"(draw (a|an|\d+) cards?, then discard (?:any )?(a|an|\d+) cards?)",
            [](const std::smatch& m) { return makeOp(OpKind::DrawThenDiscard, amountOf(m[1]), TargetKind::None, amountOf(m[2])); });
        add(R"(draw (a|an|\d+) cards?)", [](const std::smatch& m) { return makeOp(OpKind::Draw, amountOf(m[1])); });
        add(R"(draw a card for each of your empty lanes)", [](const std::smatch&) { return makeOp(OpKind::DrawPerEmptyLane); });
        add(R"(draw a card for each building you control)", [](const std::smatch&) { return makeOp(OpKind::DrawPerBuilding); });
        add(R"(draw a card for each of your flooped creatures.*)",
            [](const std::smatch&) { return makeOp(OpKind::DrawPerFloopedCreature); });
        add(R"(each player draws (a|an|\d+) cards?)", [](const std::smatch& m) { return makeOp(OpKind::EachPlayerDraws, amountOf(m[1])); });
        add(R"(target player draws (a|an|\d+) cards?)",
            [](const std::smatch& m) { return makeOp(OpKind::TargetPlayerDraws, amountOf(m[1]), TargetKind::Player); });

        add(R"(deal (\d+) damage to target creature or player)",
            [](const std::smatch& m) { return makeOp(OpKind::DamageCreatureOrPlayer, amountOf(m[1]), TargetKind::CreatureOrPlayer); });
        add(R"(deal (\d+) damage to target (opposing |friendly )?creature( you control)?)", [](const std::smatch& m) {
            const auto target = m[3].matched ? TargetKind::FriendlyCreature : targetFromQualifier(m[2].str());
            return makeOp(OpKind::DamageCreature, amountOf(m[1]), target);
        });
        add(R"(deal (\d+) damage to each opposing creature)", [](const std::smatch& m) { return makeOp(OpKind::DamageEachOpposing, amountOf(m[1])); });
        add(R"(deal (\d+) damage to target opponent)", [](const std::smatch& m) {
            return makeOp(OpKind::DamageOpponent, amountOf(m[1]), TargetKind::OpposingPlayer);
        });
        add(R"(deal (\d+) damage to (?:your )?opponent)", [](const std::smatch& m) { return makeOp(OpKind::DamageOpponent, amountOf(m[1])); });

        add(R"(heal (?:up to )?(\d+) damage from target creature you control)",
            [](const std::smatch& m) { return makeOp(OpKind::HealTargetCreature, amountOf(m[1]), TargetKind::FriendlyCreature); });
        add(R"(heal (\d+) damage from each of your creatures)", [](const std::smatch& m) { return makeOp(OpKind::HealEachOwnCreature, amountOf(m[1])); });
        add(R"(heal (\d+) damage from SELF)", [](const std::smatch& m) { return makeOp(OpKind::HealSelfCreature, amountOf(m[1])); });
        add(R"(you heal (\d+) (?:hit points?|hp))", [](const std::smatch& m) { return makeOp(OpKind::HealSelfPlayer, amountOf(m[1])); });
        add(R"(each player heals (\d+) (?:hit points?|hp))", [](const std::smatch& m) { return makeOp(OpKind::HealEachPlayer, amountOf(m[1])); });
        add(R"(target player heals (\d+) (?:hit points?|hp))",
            [](const std::smatch& m) { return makeOp(OpKind::HealTargetPlayer, amountOf(m[1]), TargetKind::Player); });

        add(R"(destroy target (opposing |friendly )?creature)",
            [](const std::smatch& m) { return makeOp(OpKind::DestroyCreature, 0, targetFromQualifier(m[1].str())); });
        add(R"(destroy all creatures with (\d+) or more atk)", [](const std::smatch& m) { return makeOp(OpKind::DestroyAllAtkAtLeast, amountOf(m[1])); });
        add(R"(ready all of your creatures)", [](const std::smatch&) { return makeOp(OpKind::ReadyAllOwn); });

        add(R"(each of your creatures has \+(\d+) atk this turn)", [](const std::smatch& m) { return makeOp(OpKind::BuffAllOwnAtk, amountOf(m[1])); });
        add(R"(each adjacent creature has \+(\d+) atk this turn)", [](const std::smatch& m) { return makeOp(OpKind::BuffAdjacentAtk, amountOf(m[1])); });
        add(R"(opposing creatures have -(\d+) atk this turn(?: \(min 0\))?)", [](const std::smatch& m) { return makeOp(OpKind::DebuffOpposingAtk, amountOf(m[1])); });
        add(R"(each of your opponent's creatures has -(\d+) atk this turn)", [](const std::smatch& m) { return makeOp(OpKind::DebuffOpposingAtk, amountOf(m[1])); });
        add(R"(all creatures have \+(\d+) atk this turn(?: \(including your opponent's creatures\))?)",
            [](const std::smatch& m) { return makeOp(OpKind::BuffAllAtk, amountOf(m[1])); });

        add(R"(heal all damage from SELF)", [](const std::smatch&) { return makeOp(OpKind::HealSelfCreature, 999); });
        add(R"(you heal (\d+) (?:hit points?|hp) for (?:every|each) (\d+) cards? in your discard pile)",
            [](const std::smatch& m) { return makeOp(OpKind::HealSelfPlayerPerDiscardGroup, amountOf(m[1]), TargetKind::None, amountOf(m[2])); });
        add(R"(deal (\d+) damage to target creature for each )" + kTypeRx + R"( landscape you control)", [](const std::smatch& m) {
            return withCountLandscape(makeOp(OpKind::DamageCreaturePerOwnLandscape, amountOf(m[1]), TargetKind::AnyCreature), m[2]);
        });
        add(R"(deal (\d+) damage to target creature for every (\d+) cards in your discard pile)", [](const std::smatch& m) {
            return makeOp(OpKind::DamageCreaturePerDiscardGroup, amountOf(m[1]), TargetKind::AnyCreature, amountOf(m[2]));
        });
        add(R"(deal (\d+) damage to your opponent for each card in their hand)",
            [](const std::smatch& m) { return makeOp(OpKind::DamageOpponentPerHandCard, amountOf(m[1])); });
        add(R"(target (?:)" + kTypeRx + R"( )?creature you control has ([+-]\d+) atk this turn)", [](const std::smatch& m) {
            return withType(makeOp(OpKind::BuffTargetAtk, std::stoi(m[2]), TargetKind::FriendlyCreature), m[1].matched ? m[1].str() : "");
        });
        add(R"(target creature has ([+-]\d+) atk this turn)",
            [](const std::smatch& m) { return makeOp(OpKind::BuffTargetAtk, std::stoi(m[1]), TargetKind::AnyCreature); });
        add(R"(return target creature to its owner's hand)",
            [](const std::smatch&) { return makeOp(OpKind::ReturnOwnToHand, 0, TargetKind::AnyCreature); });

        add(R"(gain (a|an|\d+) actions?(?: this turn)?)", [](const std::smatch& m) { return makeOp(OpKind::GainActions, amountOf(m[1])); });
        add(R"(lose (\d+) hit points?)", [](const std::smatch& m) { return makeOp(OpKind::LoseHp, amountOf(m[1])); });
        add(R"(return target creature you own to (?:your|its owner's) hand)",
            [](const std::smatch&) { return makeOp(OpKind::ReturnOwnToHand, 0, TargetKind::OwnedCreature); });
        add(R"(return target creature you control to (?:your|its owner's) hand)",
            [](const std::smatch&) { return makeOp(OpKind::ReturnOwnToHand, 0, TargetKind::FriendlyCreature); });
        return r;
    }();
    return rules;
}

std::optional<Ops> parseClause(const std::string& raw, int depth) {
    std::string s = trim(raw);
    while (!s.empty() && s.back() == '.') s.pop_back();
    s = trim(s);
    if (s.empty()) return std::nullopt;

    for (const auto& rule : atomicRules()) {
        std::smatch m;
        if (std::regex_match(s, m, rule.re)) return Ops{rule.build(m)};
    }
    if (depth >= 3) return std::nullopt;

    static const char* separators[] = {", then ", " and then ", ", and ", " and ", ", "};
    for (const char* sep : separators) {
        const std::string sp = sep;
        std::size_t pos = s.find(sp);
        while (pos != std::string::npos) {
            const auto left = parseClause(s.substr(0, pos), depth + 1);
            const auto right = left ? parseClause(s.substr(pos + sp.size()), depth + 1) : std::nullopt;
            if (left && right) {
                Ops all = *left;
                all.insert(all.end(), right->begin(), right->end());
                return all;
            }
            pos = s.find(sp, pos + 1);
        }
    }
    return std::nullopt;
}

std::vector<std::string> splitSentences(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (std::size_t i = 0; i < text.size(); ++i) {
        cur.push_back(text[i]);
        if (text[i] == '.' && (i + 1 == text.size() || std::isspace(static_cast<unsigned char>(text[i + 1])))) {
            out.push_back(trim(cur));
            cur.clear();
        }
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

std::optional<Ops> parseOpsText(const std::string& text) {
    Ops all;
    for (const auto& sentence : splitSentences(text)) {
        const auto ops = parseClause(sentence, 0);
        if (!ops) return std::nullopt;
        all.insert(all.end(), ops->begin(), ops->end());
    }
    return all.empty() ? std::nullopt : std::optional<Ops>(all);
}

// ----- static modifiers and auras -----

struct ModRule {
    std::regex re;
    std::function<Mod(const std::smatch&)> build;
};

Mod statMod(Mod::Count count, Mod::Cond cond, int amount, const std::string& stat) {
    Mod m;
    m.count = count;
    m.cond = cond;
    if (lower(stat) == "atk") m.atk = amount;
    else m.def = amount;
    return m;
}

const std::vector<ModRule>& modRules() {
    static const std::vector<ModRule> rules = [] {
        std::vector<ModRule> r;
        auto add = [&r](const std::string& p, std::function<Mod(const std::smatch&)> f) { r.push_back({rx(p), std::move(f)}); };
        using C = Mod::Count;
        using K = Mod::Cond;

        add(R"(\+(\d+) (atk|def) for each damage on it)", [](const std::smatch& m) { return statMod(C::PerDamage, K::None, amountOf(m[1]), m[2]); });
        add(R"(\+(\d+) (atk|def) while your opponent does not control a creature in this lane)",
            [](const std::smatch& m) { return statMod(C::Fixed, K::NoOpposingInLane, amountOf(m[1]), m[2]); });
        add(R"(\+(\d+) (atk|def) for each different landscape type you control)",
            [](const std::smatch& m) { return statMod(C::PerDifferentLandscape, K::None, amountOf(m[1]), m[2]); });
        add(R"((?:SELF has )?\+(\d+) (atk|def)(?: and \+(\d+) (atk|def))? for each )" + kTypeRx + R"( landscape you control)",
            [](const std::smatch& m) {
                Mod mod = statMod(C::PerLandscapeOfType, K::None, amountOf(m[1]), m[2]);
                if (m[3].matched) {
                    if (lower(m[4]) == "atk") mod.atk = amountOf(m[3]);
                    else mod.def = amountOf(m[3]);
                }
                mod.type = *typeOf(m[5]);
                return mod;
            });
        add(R"(\+(\d+) (atk|def) for every (\d+) cards in your discard pile)", [](const std::smatch& m) {
            Mod mod = statMod(C::PerDiscardGroup, K::None, amountOf(m[1]), m[2]);
            mod.divisor = std::max(1, amountOf(m[3]));
            return mod;
        });
        add(R"(\+(\d+) (atk|def) for each of your other )" + kTypeRx + R"( creatures)", [](const std::smatch& m) {
            Mod mod = statMod(C::PerOtherOwnCreatureOfType, K::None, amountOf(m[1]), m[2]);
            mod.type = *typeOf(m[3]);
            return mod;
        });
        add(R"(\+(\d+) (atk|def) for each (?:of your )?flooped creatures?(?: you control)?)",
            [](const std::smatch& m) { return statMod(C::PerFloopedOwnCreature, K::None, amountOf(m[1]), m[2]); });
        add(R"(\+(\d+) (atk|def) for each spell you have played this turn)",
            [](const std::smatch& m) { return statMod(C::PerSpellPlayedThisTurn, K::None, amountOf(m[1]), m[2]); });
        add(R"(\+(\d+) atk and \+(\d+) def if you control a building in this lane)", [](const std::smatch& m) {
            Mod mod;
            mod.cond = K::BuildingInLane;
            mod.atk = amountOf(m[1]);
            mod.def = amountOf(m[2]);
            return mod;
        });
        add(R"(while SELF has exactly (\d+) damage on it, it has \+(\d+) (atk|def))", [](const std::smatch& m) {
            Mod mod = statMod(C::Fixed, K::ExactDamage, amountOf(m[2]), m[3]);
            mod.threshold = amountOf(m[1]);
            return mod;
        });
        add(R"(while SELF has no damage on it, it has \+(\d+) (atk|def))",
            [](const std::smatch& m) { return statMod(C::Fixed, K::NoDamage, amountOf(m[1]), m[2]); });
        add(R"(when SELF has (\d+) or more damage on it, it has \+(\d+) (atk|def))", [](const std::smatch& m) {
            Mod mod = statMod(C::Fixed, K::DamageAtLeast, amountOf(m[2]), m[3]);
            mod.threshold = amountOf(m[1]);
            return mod;
        });
        add(R"(\+(\d+) (atk|def) for each of your empty landscapes)",
            [](const std::smatch& m) { return statMod(C::PerEmptyOwnLane, K::None, amountOf(m[1]), m[2]); });
        add(R"(\+(\d+) atk if you control an? )" + kTypeRx + R"( landscape)", [](const std::smatch& m) {
            Mod mod = statMod(C::Fixed, K::ControlLandscapeOfType, amountOf(m[1]), "atk");
            mod.type = *typeOf(m[2]);
            return mod;
        });
        add(R"(\+(\d+) (atk|def) for each )" + kTypeRx + R"( landscape in play(?: \(counting all players\))?)", [](const std::smatch& m) {
            Mod mod = statMod(C::PerLandscapeInPlay, K::None, amountOf(m[1]), m[2]);
            mod.type = *typeOf(m[3]);
            return mod;
        });
        add(R"(\+(\d+) (atk|def) for each of your )" + kTypeRx + R"( creatures)", [](const std::smatch& m) {
            Mod mod = statMod(C::PerOwnCreatureOfType, K::None, amountOf(m[1]), m[2]);
            mod.type = *typeOf(m[3]);
            return mod;
        });
        add(R"(\+(\d+) (atk|def) for each SELF you control)",
            [](const std::smatch& m) { return statMod(C::PerOwnCreatureWithSameName, K::None, amountOf(m[1]), m[2]); });
        add(R"(\+(\d+) (atk|def) while attacking a creature that is on an? )" + kTypeRx + R"( landscape)", [](const std::smatch& m) {
            Mod mod = statMod(C::Fixed, K::AttackingCreatureOnType, amountOf(m[1]), m[2]);
            mod.type = *typeOf(m[3]);
            return mod;
        });
        add(R"(\+(\d+) (atk|def) while defending against a creature that is on an? )" + kTypeRx + R"( landscape)", [](const std::smatch& m) {
            Mod mod = statMod(C::Fixed, K::DefendingAgainstCreatureOnType, amountOf(m[1]), m[2]);
            mod.type = *typeOf(m[3]);
            return mod;
        });
        add(R"(floop >>> \+(\d+) atk while flooped)", [](const std::smatch& m) { return statMod(C::Fixed, K::SelfFlooped, amountOf(m[1]), "atk"); });
        return r;
    }();
    return rules;
}

struct AuraRule {
    std::regex re;
    std::function<Aura(const std::smatch&)> build;
};

Aura statAura(Aura::Scope scope, int amount, const std::string& stat) {
    Aura a;
    a.scope = scope;
    if (lower(stat) == "atk") a.atk = amount;
    else a.def = amount;
    return a;
}

const std::vector<AuraRule>& auraRules() {
    static const std::vector<AuraRule> rules = [] {
        std::vector<AuraRule> r;
        auto add = [&r](const std::string& p, std::function<Aura(const std::smatch&)> f) { r.push_back({rx(p), std::move(f)}); };
        using S = Aura::Scope;
        const std::string signedN = R"(([+-]\d+) (atk|def))";

        add(R"((?:each )?adjacent (?:)" + kTypeRx + R"( )?creatures? (?:has|have) )" + signedN, [](const std::smatch& m) {
            Aura a = statAura(S::Adjacent, std::stoi(m[2]), m[3]);
            if (m[1].matched) a.onlyType = typeOf(m[1]);
            return a;
        });
        add(R"(each of your creatures has \+(\d+) atk this turn while attacking a creature that is on an? )" + kTypeRx + R"( landscape)",
            [](const std::smatch& m) {
                Aura a = statAura(S::AllFriendly, std::stoi(m[1]), "atk");
                a.whileAttackingCreatureOnType = typeOf(m[2]);
                return a;
            });
        add(R"(your creature in this lane has )" + signedN, [](const std::smatch& m) { return statAura(S::LaneFriendly, std::stoi(m[1]), m[2]); });
        add(R"((?:all|each) creatures? in this lane (?:has|have) )" + signedN, [](const std::smatch& m) { return statAura(S::LaneAll, std::stoi(m[1]), m[2]); });
        add(R"((?:opposing creatures|the opposing creature) in this lane (?:has|have) )" + signedN,
            [](const std::smatch& m) { return statAura(S::LaneOpposing, std::stoi(m[1]), m[2]); });
        add(R"(your other )" + kTypeRx + R"( creatures have )" + signedN, [](const std::smatch& m) {
            Aura a = statAura(S::AllFriendly, std::stoi(m[2]), m[3]);
            a.onlyType = typeOf(m[1]);
            a.excludeSelf = true;
            return a;
        });
        add(kTypeRx + R"( creatures you control have )" + signedN, [](const std::smatch& m) {
            Aura a = statAura(S::AllFriendly, std::stoi(m[2]), m[3]);
            a.onlyType = typeOf(m[1]);
            return a;
        });
        add(R"(non-)" + kTypeRx + R"( creatures you control have )" + signedN, [](const std::smatch& m) {
            Aura a = statAura(S::AllFriendly, std::stoi(m[2]), m[3]);
            a.exceptType = typeOf(m[1]);
            return a;
        });
        add(R"(flooped creatures you control have )" + signedN, [](const std::smatch& m) {
            Aura a = statAura(S::AllFriendly, std::stoi(m[1]), m[2]);
            a.onlyFlooped = true;
            return a;
        });
        return r;
    }();
    return rules;
}

struct TriggerRule {
    std::regex re;
    TriggerKind kind;
    int opsGroup;
};

const std::vector<TriggerRule>& triggerRules() {
    static const std::vector<TriggerRule> rules = {
        {rx(R"(when SELF enters play from anywhere other than your hand, (.+))"), TriggerKind::EntersPlayNotFromHand, 1},
        {rx(R"(when SELF enters play, (.+))"), TriggerKind::EntersPlay, 1},
        {rx(R"(if SELF replaces a creature, (.+))"), TriggerKind::ReplacesCreature, 1},
        {rx(R"(at the start of your turn, (.+))"), TriggerKind::StartOfYourTurn, 1},
        {rx(R"(after combat, (.+))"), TriggerKind::AfterCombat, 1},
        {rx(R"(when SELF (?:defeats|destroys) an opposing creature, (.+))"), TriggerKind::DefeatsOpposing, 1},
    };
    return rules;
}

std::string normalize(const Card& card) {
    std::string t = card.ability;
    t = replaceAll(t, "\xE2\x80\x99", "'"); // typographic apostrophe
    t = replaceAll(t, "\xC2\xA0", " ");
    t = replaceAll(t, "(Can't go over 25.)", "");
    t = replaceAll(t, "(Can\xE2\x80\x99t go over 25.)", "");
    t = replaceAll(t, card.name, "SELF");
    {
        const std::size_t cut = card.name.find_first_of(",(");
        if (cut != std::string::npos) {
            const std::string shortName = trim(card.name.substr(0, cut));
            if (shortName.size() >= 4) t = replaceAll(t, shortName, "SELF");
        }
    }
    // Collapse whitespace.
    std::string out;
    bool space = false;
    for (const char c : t) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            space = true;
        } else {
            if (space && !out.empty()) out.push_back(' ');
            space = false;
            out.push_back(c);
        }
    }
    return trim(out);
}

bool startsWithNoCase(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && lower(s.substr(0, prefix.size())) == lower(prefix);
}

} // namespace

TargetKind Ability::targetFor(const std::vector<Op>& ops) {
    for (const Op& op : ops) {
        if (op.target != TargetKind::None) return op.target;
    }
    return TargetKind::None;
}

namespace {

int targetedCount(const Ops& ops) {
    return static_cast<int>(std::count_if(ops.begin(), ops.end(), [](const Op& o) { return o.target != TargetKind::None; }));
}

} // namespace

CompileResult compileAbility(const Card& card) {
    CompileResult result;
    std::string text = normalize(card);
    if (text.empty()) return result; // None

    result.status = AbilityStatus::Unsupported;
    auto fail = [&](const std::string& reason) {
        result.reason = reason;
        return result;
    };

    // Keyword headings whose definition follows in the same text.
    if (startsWithNoCase(text, "Whump. ")) text = trim(text.substr(7));
    else if (startsWithNoCase(text, "Slippery. ")) text = trim(text.substr(10));

    auto ability = std::make_shared<Ability>();

    if (card.type == CardType::Spell) {
        const auto ops = parseOpsText(text);
        if (!ops) return fail(text);
        if (targetedCount(*ops) > 1) return fail("more than one target: " + text);
        ability->spell = *ops;
        result.status = AbilityStatus::Supported;
        result.program = ability;
        return result;
    }

    if (card.type != CardType::Creature && card.type != CardType::Building) return fail(text);

    for (const std::string& sentence : splitSentences(text)) {
        std::string s = sentence;
        while (!s.empty() && s.back() == '.') s.pop_back();
        s = trim(s);
        std::smatch m;
        bool handled = false;

        // FLOOP >>> mod ("+3 ATK while Flooped") must be tried before the generic FLOOP activation.
        for (const auto& rule : modRules()) {
            if (std::regex_match(s, m, rule.re)) {
                ability->mods.push_back(rule.build(m));
                handled = true;
                break;
            }
        }
        if (handled) continue;

        for (const auto& rule : auraRules()) {
            if (std::regex_match(s, m, rule.re)) {
                ability->auras.push_back(rule.build(m));
                handled = true;
                break;
            }
        }
        if (handled) continue;

        for (const auto& rule : triggerRules()) {
            if (std::regex_match(s, m, rule.re)) {
                auto ops = parseClause(m[static_cast<std::size_t>(rule.opsGroup)].str(), 0);
                if (!ops) return fail(s);
                if (rule.kind != TriggerKind::EntersPlay) {
                    for (Op& op : *ops) if (op.target == TargetKind::OpposingPlayer) op.target = TargetKind::None;
                }
                if (targetedCount(*ops) > 0 && rule.kind != TriggerKind::EntersPlay) return fail("targeted trigger: " + s);
                if (targetedCount(*ops) > 1) return fail("more than one target: " + s);
                ability->triggers.push_back({rule.kind, *ops});
                handled = true;
                break;
            }
        }
        if (handled) continue;

        static const std::regex floopRx("^floop >>> (.+)$", kIcase);
        static const std::regex payRx("^pay (\\d+) actions? >>> (.+)$", kIcase);
        if (std::regex_match(s, m, floopRx) || std::regex_match(s, m, payRx)) {
            const bool isFloop = startsWithNoCase(s, "floop");
            const auto ops = parseClause(m[isFloop ? 1 : 2].str(), 0);
            if (!ops || ability->activated) return fail(s);
            if (targetedCount(*ops) > 1) return fail("more than one target: " + s);
            Activated act;
            act.floop = isFloop;
            act.actionCost = isFloop ? 0 : amountOf(m[1]);
            act.ops = *ops;
            ability->activated = act;
            continue;
        }
        return fail(s);
    }

    result.status = AbilityStatus::Supported;
    result.program = ability;
    return result;
}

bool isWhumpCard(const Card& card) {
    static constexpr int kWhumpIds[] = {596, 645, 714, 792, 793, 802, 825, 910};
    for (const int id : kWhumpIds) {
        if (card.id == id) return true;
    }
    return startsWithNoCase(card.ability, "Whump.") || startsWithNoCase(card.ability, "Whump ");
}

CompileStats attachAbilities(std::vector<Card>& cards) {
    CompileStats stats;
    for (Card& c : cards) {
        if (isScriptedCard(c.id)) { // rules written by hand in GameScripts.cpp
            c.abilityStatus = AbilityStatus::Supported;
            c.program = nullptr;
            ++stats.supported;
            continue;
        }
        const CompileResult r = compileAbility(c);
        c.abilityStatus = r.status;
        c.program = r.program;
        switch (r.status) {
            case AbilityStatus::None: ++stats.none; break;
            case AbilityStatus::Supported: ++stats.supported; break;
            case AbilityStatus::Unsupported: ++stats.unsupported; break;
        }
    }
    return stats;
}

} // namespace cw
