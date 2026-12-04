// Hand-written rules of the "Prismo Vs The Lich" (cp8) cards and heroes. Each case follows the printed text
// (quoted in Scripted.hpp ids' comments in the card data). Where a printed "you may"/"a friendly Creature" choice
// is made automatically by the engine, the rule used is written next to it; everything else is exact.
#include <algorithm>
#include <set>

#include "CardScripts.hpp"
#include "Game.hpp"
#include "Scripted.hpp"

namespace cw {

namespace {

std::size_t us(int i) { return static_cast<std::size_t>(i); }
bool validLane(int l) { return l >= 0 && l < config::kLaneCount; }
int printedCost(const Card& c) { return c.cost.value_or(0); }

} // namespace

// ---------------------------------------------------------------- counters

int Game::playedNonType(int side, LandscapeType t) const {
    const auto& v = players_[us(side)].playedThisTurn;
    return static_cast<int>(std::count_if(v.begin(), v.end(), [t](LandscapeType x) { return x != t; }));
}

int Game::distinctPlayedTypes(int side) const {
    const auto& v = players_[us(side)].playedThisTurn;
    return static_cast<int>(std::set<LandscapeType>(v.begin(), v.end()).size());
}

// ---------------------------------------------------------------- targets

std::vector<TargetSpec> Game::scriptSpecs(const Card& card) const {
    using namespace cp8;
    if (CardScripts::instance().has(card.id)) return ScriptAccess::specs(*this, card);
    switch (card.id) {
        case GaleBladeTornado:
            return {TargetSpec{TargetKind::TeamCreature, std::nullopt, "Tornado Lâmina de Vento: escolha a criatura aliada que volta para a mão"},
                    TargetSpec{TargetKind::OpposingCreature, std::nullopt, "Agora escolha a criatura adversária que volta para a mão"}};
        case GrimExchange: {
            std::vector<TargetSpec> specs{TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Troca Sinistra: escolha uma criatura sua para destruir"}};
            if (playerCount() > 2) specs.push_back({TargetKind::OtherPlayer, std::nullopt, "Agora escolha de quem é o baralho que será revelado"});
            return specs;
        }
        case GossamerBeam:
            if (playerCount() > 2) return {{TargetKind::OpposingPlayer, std::nullopt, "Raio Diáfano: escolha quem vai descartar uma carta"}};
            return {};
        case MireMadness: {
            std::vector<TargetSpec> specs{
                {TargetKind::OpposingCreatureOrPlayer, std::nullopt, "Loucura do Lamaçal: escolha quem recebe 4 de dano"},
                {TargetKind::FriendlyCreatureOrPlayer, std::nullopt, "Agora escolha a criatura ou o jogador aliado que será curado"},
            };
            if (playerCount() > 2) specs.push_back({TargetKind::OpposingPlayer, std::nullopt, "Agora escolha o oponente que deve descartar uma carta"});
            return specs;
        }
        case GlacialDrift:
            return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Deriva Glacial: escolha a sua criatura que vai mudar de faixa"},
                    TargetSpec{TargetKind::EmptyFriendlyLane, std::nullopt, "Agora escolha uma faixa sua vazia de destino"}};
        case Coldclaw:
            return {TargetSpec{TargetKind::OpposingLandscape, std::nullopt, "Garra Gélida: escolha o terreno do oponente que será congelado"}};
        case cp3::GreenCandy:
            return {TargetSpec{TargetKind::AnyCreature, std::nullopt, "Escolha uma criatura (a sua ferida é curada em 1; as outras recebem 1 de dano)"}};
        case cp3::PantsOfAwesome:
            return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Escolha a sua criatura que vai mudar de faixa"},
                    TargetSpec{TargetKind::EmptyFriendlyLane, LandscapeType::BluePlains, "Agora escolha uma faixa sua vazia de Planícies Azuis"}};
        case cp3::SubliminalStrength:
            return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Escolha uma criatura sua (+2 ATQ por magia jogada neste turno)"}};
        case cp3::RingOfFluffy:
            return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Escolha uma criatura sua (+ATQ igual ao dano nela)"}};
        case cp3::ToiletOfDoom:
            return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Escolha uma criatura sua (+1 ATQ a cada 5 cartas no seu descarte)"}};
        case cp3::Volcano:
            return {TargetSpec{TargetKind::AnyBuilding, std::nullopt, "Escolha a construção que será destruída"}};
        default:
            return {};
    }
}

std::vector<TargetSpec> Game::scriptActivatedSpecs(const Card& card) const {
    if (CardScripts::instance().has(card.id)) return ScriptAccess::activatedSpecs(*this, card);
    if (card.id == cp8::Winterhide) {
        return {TargetSpec{TargetKind::OpposingLandscape, std::nullopt, "Pele de Inverno: escolha o terreno do oponente que será congelado"}};
    }
    if (card.id == cp3::TravelinSkeleton) {
        return {TargetSpec{TargetKind::FriendlyCreature, std::nullopt, "Escolha outra criatura sua para trocar de faixa com ela"}};
    }
    return {};
}

bool Game::scriptHasActivated(const Card& card) const { return scriptedHasFloop(card.id); }

// ---------------------------------------------------------------- spells

void Game::scriptSpell(const Card& card, int actor, const std::vector<Target>& targets) {
    using namespace cp8;
    if (ScriptAccess::spell(*this, card, actor, targets)) return;
    Player& me = players_[us(actor)];
    const int other = opponentOf(actor);
    auto t = [&](std::size_t i) { return targets.at(i); };

    switch (card.id) {
        case GaleBladeTornado:
            returnToHand(t(0).side, t(0).lane);
            returnToHand(t(1).side, t(1).lane);
            break;
        case KillerStilts: {
            int n = 0;
            for (int i = 0; i < config::kLaneCount; ++i) {
                Lane& l = me.lanes[us(i)];
                if (l.creature && printedCost(*l.creature) == 1) {
                    l.tempAtk += 1;
                    emit(GameEvent::Type::Buff, actor, i, 1);
                    ++n;
                }
            }
            say("Suas criaturas de custo 1 ganham +1 ATQ neste turno.");
            if (n >= 3 && actor == active_) {
                actionsLeft_ += 1;
                say(me.name + " controla 3 ou mais criaturas de custo 1 e ganha 1 Ação.");
            }
            break;
        }
        case SandSynergy: {
            std::set<LandscapeType> kinds;
            for (int seat = 0; seat < playerCount(); ++seat)
                for (int i = 0; i < config::kLaneCount; ++i)
                    if (!players_[us(seat)].eliminated) for (const LandscapeType t : creatureTypes(seat, i)) kinds.insert(t);   // a Creature may have several types
            drawCards(actor, static_cast<int>(kinds.size()));
            break;
        }
        case Cyclone: {
            std::vector<std::pair<int, int>> hit;
            for (int s = 0; s < playerCount(); ++s)
                for (int i = 0; i < config::kLaneCount; ++i) {
                    const Lane& l = players_[us(s)].lanes[us(i)];
                    if (alive(s) && l.creature && printedCost(*l.creature) != 1) hit.push_back({s, i});
                }
            for (const auto& h : hit) damageCreature(h.first, h.second, 4);
            break;
        }
        case WaterfallOfSwords: {
            std::vector<std::pair<LanePosition, int>> hits;
            for (int seat = 0; seat < playerCount(); ++seat) {
                if (!alive(seat) || !opponents(actor, seat)) continue;
                for (int i = 0; i < config::kLaneCount; ++i)
                    if (player(seat).lanes[us(i)].creature) hits.push_back({{seat, i}, effectiveAttack(seat, i)});
            }
            for (const auto& [pos, damage] : hits) damageCreature(pos.side, pos.lane, damage);
            break;
        }
        case GrimExchange:
            destroyCreature(t(0).side, t(0).lane);
            // "another player's deck": the duel has only one; with more seats the caster picked the player as the second target.
            revealTopAndOffer(actor, targets.size() > 1 && targets[1].isPlayer ? targets[1].side : other, std::nullopt, true, false);
            break;
        case GossamerBeam: {
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = targets.empty() ? other : t(0).side;
            c.prompt = "Raio Diáfano: descarte uma carta";
            pushChoice(c);
            // "You may return a Creature": the engine returns the one with the highest cost, if there is any.
            int best = -1;
            for (int i = 0; i < static_cast<int>(me.discard.size()); ++i) {
                const Card& k = me.discard[us(i)];
                if (k.type == CardType::Creature && (best < 0 || printedCost(k) > printedCost(me.discard[us(best)]))) best = i;
            }
            if (best >= 0) {
                say(me.name + " devolve " + me.discard[us(best)].displayName() + " da pilha de descarte para a mão.");
                me.hand.push_back(me.discard[us(best)]);
                me.discard.erase(me.discard.begin() + best);
            }
            break;
        }
        case MireMadness: {
            if (t(0).isPlayer) damagePlayer(t(0).side, 4);
            else damageCreature(t(0).side, t(0).lane, 4);
            if (t(1).isPlayer) healPlayer(t(1).side, 4);
            else healCreature(t(1).side, t(1).lane, 4);
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = targets.size() > 2 ? t(2).side : t(0).side;
            c.prompt = "Loucura do Lamaçal: descarte uma carta";
            pushChoice(c);
            drawCards(actor, 1);
            break;
        }
        case Whiteout:
            for (int step = 0; step < playerCount(); ++step) {
                const int who = (actor + step) % playerCount();
                if (!alive(who)) continue;
                Player& p = players_[us(who)];
                std::string names;
                for (const Card& k : p.hand) names += (names.empty() ? "" : ", ") + k.displayName();
                say(p.name + " revela a mão: " + (names.empty() ? "(vazia)" : names) + ".");
                for (int i = static_cast<int>(p.hand.size()) - 1; i >= 0; --i) {
                    if (printedCost(p.hand[us(i)]) == 1) discardFromHand(who, i);
                }
            }
            for (int step = 0; step < playerCount(); ++step) {
                const int who = (actor + step) % playerCount();
                if (alive(who)) drawCards(who, 2);
            }
            break;
        case GlacialDrift: {
            moveCreature(actor, t(0).lane, t(1).lane);
            const LanePosition opposite = opposingLane(actor, t(1).lane);
            freezeLandscape(opposite.side, opposite.lane);
            break;
        }
        // ----- cp3
        case cp3::GreenCandy: {
            // "Heal or deal 1 damage": a damaged creature of yours is healed, any other creature is damaged.
            const Lane& l = players_[us(t(0).side)].lanes[us(t(0).lane)];
            if (!opponents(actor, t(0).side) && l.damage > 0) healCreature(t(0).side, t(0).lane, 1);
            else damageCreature(t(0).side, t(0).lane, 1);
            break;
        }
        case cp3::PantsOfAwesome:
            moveCreature(actor, t(0).lane, t(1).lane);
            drawCards(actor, 1);
            break;
        case cp3::SubliminalStrength: buffThisTurn(t(0).side, t(0).lane, 2 * me.spellsPlayedThisTurn); break;
        case cp3::RingOfFluffy: buffThisTurn(t(0).side, t(0).lane, players_[us(t(0).side)].lanes[us(t(0).lane)].damage); break;
        case cp3::ToiletOfDoom: buffThisTurn(t(0).side, t(0).lane, static_cast<int>(me.discard.size()) / 5); break;
        case cp3::Piestorm:
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = me.lanes[us(i)];
                if (l.creature && l.damage == 0) buffThisTurn(actor, i, 2);
            }
            break;
        case cp3::FallingStar:
            me.noCombatDamageThisTurn = true;
            say("Neste turno as criaturas de " + me.name + " não recebem dano de criaturas do oponente.");
            break;
        case cp3::Volcano: {
            const LanePosition target{t(0).side, t(0).lane};
            const LanePosition own = target.side == actor ? target : opposingLane(target.side, target.lane);
            const LanePosition enemy = opponents(actor, target.side) ? target : opposingLane(target.side, target.lane);
            destroyBuilding(target.side, target.lane);
            // "You may deal 3 damage to a Creature in that Lane": the engine hits the opponent's creature there, if any.
            if (opponents(actor, enemy.side)) damageCreature(enemy.side, enemy.lane, 3);
            if (own.side == actor && !me.lanes[us(own.lane)].faceDown) {
                me.lanes[us(own.lane)].faceDown = true;
                say("O terreno da faixa " + std::to_string(own.lane + 1) + " de " + me.name + " foi virado para baixo (não conta mais como nenhum tipo).");
            }
            break;
        }
        default:
            break;
    }
}

void Game::buffThisTurn(int side, int lane, int n) {
    if (n == 0 || !validLane(lane)) return;
    Lane& l = players_[us(side)].lanes[us(lane)];
    if (!l.creature) return;
    l.tempAtk += n;
    emit(GameEvent::Type::Buff, side, lane, n);
    say(l.creature->displayName() + " recebe " + (n > 0 ? "+" : "") + std::to_string(n) + " ATQ neste turno.");
}

// ---------------------------------------------------------------- entering and leaving play

void Game::scriptOnEnter(int side, int lane, bool building, const std::vector<Target>& targets) {
    using namespace cp8;
    if (ScriptAccess::enter(*this, side, lane, building, targets)) return;
    if (!validLane(lane)) return;
    Player& me = players_[us(side)];
    const LanePosition opposite = opposingLane(side, lane);
    const int other = opposite.side;
    Lane& l = me.lanes[us(lane)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return;

    switch (slot->id) {
        case Chameleon:
            // "Choose its Landscape type": the engine chooses the type of the Landscape it is played on.
            l.creature->landscape = me.landscapes[us(lane)];
            say(l.creature->displayName() + " assume o tipo " + ptName(l.creature->landscape) + ".");
            break;
        case DuneBugBuggie:
            // Both "you may" decisions are asked of the player (RevealTop, then PlayRevealed) through the choice queue.
            revealTopAndOffer(side, side, LandscapeType::SandyLands, false, true);
            break;
        case MudpieZombies:
            for (int step = 0; step < playerCount(); ++step) {
                const int who = (side + step) % playerCount();
                if (!alive(who)) continue;
                PendingChoice c;
                c.kind = PendingChoice::Kind::Discard;
                c.player = who;
                c.prompt = "Zumbis de Torta de Lama: descarte uma carta (depois você compra uma)";
                c.then = PendingChoice::Then::DrawAfter;
                c.amount = 1;
                pushChoice(c);
            }
            break;
        case CarrierCrab:
            // "You may play a card with cost 1 for free": the next card with cost 1 you play this turn costs 0.
            ++me.freeCostOneCredits;
            say("A próxima carta de custo 1 que " + me.name + " jogar neste turno sai de graça.");
            break;
        case Blizzardpaw: {
            PendingChoice c;
            c.kind = PendingChoice::Kind::FreezeOwnOrDecline;
            c.player = other;
            c.prompt = "Pata de Nevasca: congele um terreno seu, ou " + me.name + " compra 2 cartas";
            c.then = PendingChoice::Then::DrawTwoIfDeclined;
            c.srcSide = side;
            pushChoice(c);
            break;
        }
        case Frostcrown:
            freezeLandscape(side, lane);
            freezeLandscape(other, opposite.lane);
            break;
        case Coldclaw: {
            int at = -1;
            if (!targets.empty() && targets.front().isLandscape) at = targets.front().lane;
            for (int i = 0; i < config::kLaneCount && at < 0; ++i)
                if (!players_[us(other)].lanes[us(i)].frozen) at = i;
            if (at >= 0) freezeLandscape(targets.empty() ? other : targets.front().side, at);
            break;
        }
        case CoolConeCafe:
            freezeLandscape(other, opposite.lane);
            break;
        // ----- cp3 ("If X replaces a Creature" effects only happen on a replacement)
        case cp3::BrainGooey:
            if (enterReplaced_) buffThisTurn(side, lane, 2);
            break;
        case cp3::GrapeDjinni:
            if (enterReplaced_ && !me.discard.empty()) {
                // "You may put a card from your discard pile on top of your deck": the engine picks the highest-cost one.
                int best = 0;
                for (int i = 1; i < static_cast<int>(me.discard.size()); ++i)
                    if (printedCost(me.discard[us(i)]) > printedCost(me.discard[us(best)])) best = i;
                say(me.discard[us(best)].displayName() + " volta do descarte para o topo do baralho de " + me.name + ".");
                me.deck.push_back(me.discard[us(best)]);
                me.discard.erase(me.discard.begin() + best);
            }
            break;
        case cp3::HeadphoneJerk:
            if (enterReplaced_) damageCreature(other, opposite.lane, 3);
            break;
        case cp3::Pieclops:
            for (const int d : {-1, 1}) {
                if (validLane(lane + d)) healCreature(side, lane + d, 1);
            }
            break;
        default:
            break;
    }
}

void Game::scriptOnCreatureEntersLane(int side, int lane) {
    if (!validLane(lane)) return;
    for (const LanePosition pos : {LanePosition{side, lane}, opposingLane(side, lane)}) {
        if (!alive(pos.side)) continue;
        const Lane& l = players_[us(pos.side)].lanes[us(pos.lane)];
        if (l.building && l.building->id == cp8::WraithwoodLodge && !ScriptAccess::buildingSuppressed(*this, pos.side, pos.lane)) {
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = side;
            c.prompt = "Cabana Madeira-Espectro: descarte uma carta (e compre uma)";
            c.then = PendingChoice::Then::DrawIfDiscarded;
            pushChoice(c);
        }
    }
}

void Game::scriptOnLeave(int side, int lane, const Card& card) {
    if (ScriptAccess::leave(*this, side, lane, card)) return;
    if (card.type == CardType::Creature) {   // Schoolhouse: a Creature without abilities has no leaving play effect (leftTags_ holds the tags it had)
        const auto lost = leftTags_.find("_lost");
        if (lost != leftTags_.end() && lost->second == turn_) return;
    }
    using namespace cp8;
    Player& me = players_[us(side)];
    switch (card.id) {
        case BroogRider:
            for (int i = 0; i < config::kLaneCount; ++i) {
                const Lane& l = me.lanes[us(i)];
                if (l.creature && printedCost(*l.creature) == 1) addAttackTokens(side, i, 1);
            }
            break;
        case Robomination: {
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = opponentOf(side, lane);
            c.prompt = "Robominação saiu de jogo: descarte uma carta";
            pushChoice(c);
            break;
        }
        case Frostcrown:
            // "You may remove a Frozen token from one of your Landscapes": the engine removes the first one.
            for (int i = 0; i < config::kLaneCount; ++i) {
                if (me.lanes[us(i)].frozen) {
                    say(me.name + " remove o congelamento da faixa " + std::to_string(i + 1) + ".");
                    thawLandscape(side, i);
                    break;
                }
            }
            break;
        default:
            break;
    }
}

bool Game::scriptPhoenixRevive(int side, int lane, const Card& card) {
    if (ScriptAccess::revive(*this, side, lane, card)) return true;
    if (!validLane(lane) || card.type != CardType::Creature) return false;
    Player& me = players_[us(side)];
    Lane& l = me.lanes[us(lane)];
    if (!l.building || l.building->id != cp8::PhoenixPyre || l.creature || ScriptAccess::buildingSuppressed(*this, side, lane)) return false;
    // "You may destroy Phoenix Pyre to bring that Creature back": the engine always does it.
    const int owner = card.owner >= 0 ? card.owner : side;
    auto& pile = players_[us(owner)].discard;
    for (int i = static_cast<int>(pile.size()) - 1; i >= 0; --i) {
        if (pile[us(i)].id != card.id) continue;
        Card back = pile[us(i)];
        pile.erase(pile.begin() + i);
        const int pyreOwner = l.building->owner >= 0 ? l.building->owner : side;
        say("A Pira da Fênix é destruída e traz " + back.displayName() + " de volta para a faixa " + std::to_string(lane + 1) + ".");
        players_[us(pyreOwner)].discard.push_back(std::move(*l.building));
        l.building.reset();
        l.creature = back;
        l.damage = 0;
        l.exhausted = false;
        l.flooped = false;
        l.tempAtk = 0;
        l.attackTokens = 0;
        emit(GameEvent::Type::Played, side, lane, 0, back.id);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- reactions

void Game::scriptOnCardPlayed(int side, const Card& played) {
    using namespace cp8;
    Player& me = players_[us(side)];
    for (int i = 0; i < config::kLaneCount; ++i) {
        Lane& l = me.lanes[us(i)];
        if (!l.creature || ScriptAccess::abilitiesLost(*this, side, i)) continue;   // Schoolhouse: no abilities
        if (l.creature->id == OasisGuardian && played.landscape != LandscapeType::SandyLands) {
            say(l.creature->displayName() + ": 1 de dano em cada criatura do oponente.");
            for (int seat = 0; seat < playerCount(); ++seat) {
                if (!alive(seat) || !opponents(side, seat)) continue;
                for (int j = 0; j < config::kLaneCount; ++j) damageCreature(seat, j, 1);
            }
        }
        if (l.creature && l.creature->id == LavaAnts && !l.onceThisTurn && playedNonType(side, LandscapeType::LavaFlats) >= 2) {
            l.onceThisTurn = true;
            addAttackTokens(side, i, 1);
        }
    }
}

void Game::scriptStartOfTurn(int side) {
    Player& me = players_[us(side)];
    for (int i = 0; i < config::kLaneCount; ++i) {
        if (!me.lanes[us(i)].creature) continue;
        switch (me.lanes[us(i)].creature->id) {
            case cp3::ApplePieclops:
                // "You may heal or deal 1 damage to each of your Creatures": the engine deals 1 when that turns on an
                // "exactly N damage" bonus without killing the creature, and otherwise heals damaged ones.
                for (int j = 0; j < config::kLaneCount; ++j) {
                    const Lane& o = me.lanes[us(j)];
                    if (!o.creature) continue;
                    bool wantsDamage = false;
                    if (o.creature->program) {
                        for (const Mod& m : o.creature->program->mods)
                            if (m.cond == Mod::Cond::ExactDamage && m.threshold == o.damage + 1) wantsDamage = true;
                    }
                    if (wantsDamage && o.damage + 1 < effectiveDefense(side, j)) damageCreature(side, j, 1);
                    else if (o.damage > 0) healCreature(side, j, 1);
                }
                break;
            case cp3::NiceasaurusRex:
                if (me.lanes[us(i)].damage > 0) drawCards(side, 1);
                break;
            case cp3::RainbowEyebat: {
                healPlayer(side, static_cast<int>(controlledLandscapeTypes(side).size()));
                break;
            }
            case cp3::Steakchop: {
                PendingChoice c;
                c.kind = PendingChoice::Kind::DiscardOrDecline;
                c.player = side;
                c.count = 2;
                c.prompt = "Bife Agachado: descarte 2 cartas ou ele é destruído";
                c.then = PendingChoice::Then::DestroySourceIfDeclined;
                c.srcSide = side;
                c.srcLane = i;
                pushChoice(c);
                break;
            }
            default:
                break;
        }
    }
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = me.lanes[us(i)];
        if (l.creature && l.creature->id == cp8::Tentacreeper) {
            PendingChoice c;
            c.kind = PendingChoice::Kind::DiscardOrDecline;
            c.player = opponentOf(side, i);
            c.prompt = "Tentacreeper: descarte uma carta para impedir que ele ganhe +3 ATQ neste turno, ou recuse";
            c.then = PendingChoice::Then::BuffSourceIfDeclined;
            c.srcSide = side;
            c.srcLane = i;
            c.amount = 3;
            pushChoice(c);
        }
    }
}

void Game::scriptEndOfTurn(int side) {
    using namespace cp8;
    Player& me = players_[us(side)];
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = me.lanes[us(i)];
        if (!l.creature || ScriptAccess::abilitiesLost(*this, side, i)) continue;   // Schoolhouse: no abilities
        if (l.creature->id == DualcastAdept && playedNonType(side, LandscapeType::BluePlains) >= 2) {
            say(l.creature->displayName() + ": " + me.name + " jogou 2 ou mais cartas que não são das Planícies Azuis.");
            drawCards(side, 1);
        }
        if (l.creature->id == SpellboundMystic && playedNonType(side, LandscapeType::BluePlains) >= 2) {
            // "Heal 2 damage from target Creature in an adjacent Lane": the engine picks the most damaged one.
            int best = -1;
            for (const int d : {-1, 1}) {
                const int j = i + d;
                if (!validLane(j) || !me.lanes[us(j)].creature) continue;
                if (best < 0 || me.lanes[us(j)].damage > me.lanes[us(best)].damage) best = j;
            }
            if (best >= 0) healCreature(side, best, 2);
        }
    }
}

void Game::scriptOnAttack(int side, int lane) {
    Player& me = players_[us(side)];
    const Lane& l = me.lanes[us(lane)];
    if (!l.creature || l.creature->id != cp8::Clampire || ScriptAccess::abilitiesLost(*this, side, lane)) return;   // Schoolhouse: no abilities
    // "Heal 1 damage from a friendly Creature": the engine picks the most damaged one.
    LanePosition best{side, -1};
    int mostDamage = 0;
    for (int ally = 0; ally < playerCount(); ++ally) {
        if (!alive(ally) || opponents(side, ally)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& allyLane = player(ally).lanes[us(i)];
            if (allyLane.creature && allyLane.damage > mostDamage) {
                best = {ally, i};
                mostDamage = allyLane.damage;
            }
        }
    }
    if (best.lane >= 0) healCreature(best.side, best.lane, 1);
}

void Game::scriptOnDamagesOpponent(int side, int lane) {
    using namespace cp8;
    Player& me = players_[us(side)];
    const Lane& l = me.lanes[us(lane)];
    if (!l.creature || ScriptAccess::abilitiesLost(*this, side, lane)) return;   // Schoolhouse: no abilities
    switch (l.creature->id) {
        case KangarooPat: {
            // "Put an [ATTACK] on a friendly Creature": the engine picks the one with the highest ATK.
            LanePosition best{side, lane};
            for (int ally = 0; ally < playerCount(); ++ally) {
                if (!alive(ally) || opponents(side, ally)) continue;
                for (int i = 0; i < config::kLaneCount; ++i) {
                    if (player(ally).lanes[us(i)].creature && effectiveAttack(ally, i) > effectiveAttack(best.side, best.lane)) best = {ally, i};
                }
            }
            addAttackTokens(best.side, best.lane, 1);
            break;
        }
        case cp3::Snakemint:
            healPlayer(side, lastDirectDamage_);
            break;
        case RotrootRooter:
        case Bitterchill: {
            PendingChoice c;
            c.kind = PendingChoice::Kind::Discard;
            c.player = opponentOf(side, lane);
            c.onlyType = l.creature->id == RotrootRooter ? CardType::Creature : CardType::Spell;
            c.prompt = std::string(l.creature->displayName()) + ": descarte uma " + ptName(*c.onlyType);
            pushChoice(c);
            break;
        }
        default:
            break;
    }
}

void Game::scriptOnDiscardFromHand(int discarder) {
    using namespace cp8;
    for (int other = 0; other < playerCount(); ++other) {
        if (!alive(other) || other == discarder) continue;
        Player& p = players_[us(other)];
        const bool enemy = opponents(discarder, other);
        for (int i = 0; i < config::kLaneCount; ++i) {
            Lane& l = p.lanes[us(i)];
            const bool lost = ScriptAccess::abilitiesLost(*this, other, i);   // Schoolhouse: no abilities
            if (enemy && l.creature && !lost && l.creature->id == Filthflinger) addAttackTokens(other, i, 1);
            if (enemy && l.creature && !lost && l.creature->id == Icefang) {
                say(l.creature->displayName() + ": " + p.name + " compra uma carta.");
                drawCards(other, 1);
            }
            if (l.building && l.building->id == ScrappysSalvageBog && !l.buildingOnceThisTurn && !ScriptAccess::buildingSuppressed(*this, other, i)) {
                l.buildingOnceThisTurn = true;
                if (l.creature) addAttackTokens(other, i, 1);
            }
        }
    }
}

void Game::scriptOnFrozenRemoved() {
    for (int s = 0; s < playerCount(); ++s) {
        if (!alive(s)) continue;
        for (int i = 0; i < config::kLaneCount; ++i) {
            const Lane& l = players_[us(s)].lanes[us(i)];
            if (l.creature && l.creature->id == cp8::Coldclaw && l.damage > 0 && !ScriptAccess::abilitiesLost(*this, s, i)) healCreature(s, i, l.damage);
        }
    }
}

// ---------------------------------------------------------------- activated abilities

void Game::scriptActivate(int side, int lane, bool building, const std::vector<Target>& targets) {
    if (ScriptAccess::activate(*this, side, lane, building, targets)) return;
    using namespace cp8;
    const Lane& l = players_[us(side)].lanes[us(lane)];
    const std::optional<Card>& slot = building ? l.building : l.creature;
    if (!slot) return;
    const LanePosition opposite = opposingLane(side, lane);
    const int other = opposite.side;
    switch (building ? slot->id : abilityCardOf(side, lane).id) {   // Schoolhouse: a Creature may be using a Floop ability it borrowed
        case DuplicastSorcerer:
            if (playedNonType(side, LandscapeType::BluePlains) >= 2) {
                for (int seat = 0; seat < playerCount(); ++seat) {
                    if (!alive(seat) || !opponents(side, seat)) continue;
                    for (int j = 0; j < config::kLaneCount; ++j) damageCreature(seat, j, 2);
                }
            } else {
                say("Nada acontece: é preciso ter jogado 2 ou mais cartas que não são das Planícies Azuis neste turno.");
            }
            break;
        case Winterhide: {
            int n = 0;
            for (const Player& p : players_)
                for (const Lane& x : p.lanes)
                    if (!p.eliminated && x.frozen) ++n;
            if (n > 0) {
                for (int step = 0; step < playerCount(); ++step) {
                    const int who = (side + step) % playerCount();
                    if (!alive(who)) continue;
                    drawCards(who, n);
                    PendingChoice c;
                    c.kind = PendingChoice::Kind::Discard;
                    c.player = who;
                    c.count = n;
                    c.prompt = "Pele de Inverno: descarte " + std::to_string(n) + " carta(s)";
                    pushChoice(c);
                }
            }
            if (!targets.empty() && targets.front().isLandscape) freezeLandscape(targets.front().side, targets.front().lane);
            break;
        }
        // ----- cp3
        case cp3::DragonFoot: buffThisTurn(side, lane, 1); break;
        case cp3::Herculeye: buffThisTurn(side, lane, 4); break;
        case cp3::Dogboy: buffThisTurn(side, lane, 2); break;
        case cp3::InfiniteFigure:
            damageCreature(other, opposite.lane, 1);
            break;
        case cp3::PinkMerwitch:
            for (int seat = 0; seat < playerCount(); ++seat) {
                if (!alive(seat) || !opponents(side, seat)) continue;
                for (int j = 0; j < config::kLaneCount; ++j) damageCreature(seat, j, 1);
            }
            break;
        case cp3::SquattingBaldMan: healCreature(side, lane, 1); break;
        case cp3::CaveOfSolitude:
            players_[us(side)].lanes[us(lane)].shielded = true;
            say("A criatura da faixa " + std::to_string(lane + 1) + " fica protegida até o próximo turno de " + nameOf(side) + ".");
            break;
        case cp3::SkeletalHand: {
            Player& me = players_[us(side)];
            int spells = 0;
            for (int k = 0; k < 3 && !me.deck.empty(); ++k) {
                Card c = me.deck.back();
                me.deck.pop_back();
                say(me.name + " descarta " + c.displayName() + " do topo do baralho.");
                if (c.type == CardType::Spell) ++spells;
                const int owner = c.owner >= 0 ? c.owner : side;
                players_[us(owner)].discard.push_back(std::move(c));
            }
            if (spells > 0) {
                PendingChoice c;
                c.kind = PendingChoice::Kind::Discard;
                c.player = other;
                c.count = spells;
                c.prompt = "Mão Esquelética: descarte " + std::to_string(spells) + " carta(s)";
                pushChoice(c);
            }
            break;
        }
        case cp3::TravelinSkeleton:
            if (!targets.empty()) swapCreatures(side, lane, targets.front().lane);
            break;
        case cp3::NightTower:
            if (!players_[us(other)].lanes[us(opposite.lane)].creature) {
                PendingChoice c;
                c.kind = PendingChoice::Kind::Discard;
                c.player = other;
                c.prompt = "Torre Noturna: descarte uma carta";
                pushChoice(c);
            } else {
                say("Nada acontece: o oponente tem criatura nesta faixa.");
            }
            break;
        case cp3::Pyramidia:
            players_[us(side)].lanes[us(lane)].replaceDiscount = true;
            say("Neste turno, substituir a criatura da faixa " + std::to_string(lane + 1) + " custa 1 Ação a menos.");
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------- statics and costs

int Game::scriptStatSelf(int side, int lane, bool wantAtk) const {
    using namespace cp8;
    const Lane& l = players_[us(side)].lanes[us(lane)];
    if (l.creature) {
        const int scripted = ScriptAccess::statSelf(*this, side, lane, wantAtk);
        if (scripted != 0) return scripted;
    }
    if (!l.creature || !wantAtk || ScriptAccess::abilitiesLost(*this, side, lane)) return 0;   // Schoolhouse: no abilities
    const Player& foe = player(opponentOf(side, lane));
    switch (l.creature->id) {
        case PrismaticWarBeetle: return playedNonType(side, LandscapeType::SandyLands);
        case NightOwl: return -static_cast<int>(foe.hand.size());
        case PitPython: return 2 * (static_cast<int>(foe.discard.size()) / 5);
        default: return 0;
    }
}

int Game::scriptAura(int srcSide, int srcLane, bool srcBuilding, int side, int lane, bool wantAtk, int buildingSlot) const {
    using namespace cp8;
    if (const int scripted = ScriptAccess::aura(*this, srcSide, srcLane, srcBuilding, side, lane, wantAtk, buildingSlot)) return scripted;
    if (!srcBuilding || srcSide != side || srcLane != lane) return 0;
    const Lane& src = players_[us(srcSide)].lanes[us(srcLane)];
    const Lane& tl = players_[us(side)].lanes[us(lane)];
    if (!src.building || !tl.creature) return 0;
    const Card& built = buildingSlot == 0 || buildingSlot > static_cast<int>(src.extraBuildings.size()) ? *src.building : src.extraBuildings[us(buildingSlot - 1)];
    switch (built.id) {
        case CampKernel: return printedCost(*tl.creature) == 1 ? 1 : 0; // +1 ATK and +1 DEF
        case WellspringApartments: return wantAtk ? playedNonType(srcSide, LandscapeType::SandyLands) : 0;
        case PepperPalace: return (wantAtk && playedNonType(srcSide, LandscapeType::LavaFlats) >= 2) ? 2 : 0;
        case cp3::Mausoleum: return wantAtk ? 0 : static_cast<int>(players_[us(srcSide)].discard.size()) / 5;
        case cp3::WindmillOfHealth: return (wantAtk && tl.damage == 0) ? 2 : 0;
        default: return 0;
    }
}

bool Game::scriptDoublesAttack(int side, int lane) const {
    if (ScriptAccess::doublesAttack(*this, side, lane)) return true;
    const Lane& l = players_[us(side)].lanes[us(lane)];
    return l.creature && l.creature->id == cp8::ZebracornSeigeShucker && playedNonType(side, LandscapeType::Cornfield) >= 2 && !ScriptAccess::abilitiesLost(*this, side, lane);
}

bool Game::scriptPreventsCombatDamage(int side, int lane) const {
    if (side == active_ && players_[us(side)].noCombatDamageThisTurn) return true; // Falling Star
    if (ScriptAccess::preventsCombatDamage(*this, side, lane)) return true;
    const Lane& l = players_[us(side)].lanes[us(lane)];
    return l.creature && l.creature->id == cp8::TectonicTardigrade && playedNonType(side, LandscapeType::LavaFlats) >= 2 && !ScriptAccess::abilitiesLost(*this, side, lane);
}

int Game::scriptCostReduction(int playerIndex, const Card& card) const {
    using namespace cp8;
    const Player& me = players_[us(playerIndex)];
    if (const int scripted = ScriptAccess::costReduction(*this, playerIndex, card)) return scripted;
    switch (card.id) {
        case Hothead: {
            int n = 0;
            for (const Lane& l : me.lanes) if (l.creature && printedCost(*l.creature) == 1) ++n;
            return n;
        }
        case Prismatarchia: {
            std::set<LandscapeType> kinds;
            for (int i = 0; i < config::kLaneCount; ++i) for (const LandscapeType t : creatureTypes(playerIndex, i)) kinds.insert(t);
            return static_cast<int>(kinds.size());
        }
        case BarrowBaron: return static_cast<int>(player(opponentOf(playerIndex)).discard.size()) / 5;
        default: return 0;
    }
}

// ---------------------------------------------------------------- reveal and play for free
//
// Printed text: Dune Bug Buggie "you may reveal the top card of your deck. If you reveal a non-SandyLands card, you may play it
// for free." Grim Exchange "reveal the top card of another player's deck. It loses its Landscape type and becomes a Rainbow card.
// You may play it for free." Both "may" decisions belong to the player who plays the effect and go through the choice queue, so
// the bot, hot-seat and online clients all take the same path. A reveal is public: every seat may see the face.

namespace {

std::uint32_t allSeats(int players) { return players >= 32 ? ~0u : (1u << players) - 1u; }

Card playableForm(const PendingChoice& c) {
    Card card = *c.revealed;
    if (c.makeRainbow) card.landscape = LandscapeType::Rainbow;
    return card;
}

} // namespace

std::vector<int> Game::freePlayLanes(int actor, const Card& card) const {
    std::vector<int> lanes;
    if (!alive(actor)) return lanes;
    const Player& me = players_[us(actor)];
    for (int i = 0; i < config::kLaneCount; ++i) {
        const Lane& l = me.lanes[us(i)];
        if (card.type == CardType::Creature) {
            // The same rules as playing from the hand: not under a frozen Landscape, and only a ready Creature can be replaced.
            if ((!l.frozen || ScriptAccess::canPlayOnFrozen(*this, actor, card, i)) && !(l.creature && l.exhausted) &&
                !(l.creature && ScriptAccess::cannotBeReplaced(*this, actor, i)) && !ScriptAccess::playRestriction(*this, actor, card, i)) lanes.push_back(i);
        } else if (card.type == CardType::Building) {
            if (!ScriptAccess::playRestriction(*this, actor, card, i)) lanes.push_back(i);   // "Play X only if ..." still applies when it is played for free
        }
    }
    return lanes;
}

bool Game::freePlayHasTargets(int actor, const Card& card) const {
    if (card.type == CardType::Spell && ScriptAccess::playRestriction(*this, actor, card, -1)) return false;   // "Play X only if ..." still applies when it is played for free
    const OriginScope origin(*this, originOf(card.type));
    for (const TargetSpec& spec : specsForCard(card)) {
        if (enumerateTargets(spec.kind, spec.filter, actor).empty()) return false;
    }
    return true;
}

bool Game::revealStillValid(const PendingChoice& c) const {
    if (!c.revealed || !validSide(c.deckOwner) || !alive(c.player)) return false;
    const auto& deck = players_[us(c.deckOwner)].deck;
    return !deck.empty() && deck.back().id == c.revealed->id;
}

void Game::emitRevealResolved(const PendingChoice& c, RevealFate fate, int lane) {
    GameEvent e;
    e.type = GameEvent::Type::RevealResolved;
    e.side = c.deckOwner;
    e.lane = lane;
    e.revealId = c.revealId;
    e.actor = c.player;
    e.deckOwner = c.deckOwner;
    e.deckCount = validSide(c.deckOwner) ? static_cast<int>(players_[us(c.deckOwner)].deck.size()) : 0;
    e.audience = allSeats(playerCount());
    e.revealKind = RevealKind::Public;
    e.fate = fate;
    e.becomesRainbow = c.makeRainbow;
    e.card = c.revealed;
    e.cardId = c.revealed ? c.revealed->id : -1;
    events_.push_back(std::move(e));
}

void Game::revealTopAndOffer(int actor, int deckOwner, std::optional<LandscapeType> excludedType, bool makeRainbow, bool askFirst) {
    const Player& owner = players_[us(deckOwner)];
    if (owner.deck.empty()) {
        say("Não há carta para revelar: o baralho de " + owner.name + " está vazio.");
        return;
    }
    if (!askFirst) {
        revealNow(actor, deckOwner, excludedType, makeRainbow);
        return;
    }
    PendingChoice c;
    c.kind = PendingChoice::Kind::RevealTop;
    c.player = actor;
    c.deckOwner = deckOwner;
    c.excludedType = excludedType;
    c.makeRainbow = makeRainbow;
    c.prompt = "Você pode revelar a carta do topo do " + std::string(deckOwner == actor ? "seu baralho" : "baralho de " + owner.name);
    pushChoice(std::move(c));
}

void Game::revealNow(int actor, int deckOwner, std::optional<LandscapeType> excludedType, bool makeRainbow) {
    const Player& owner = players_[us(deckOwner)];
    if (owner.deck.empty()) {
        say("Não há carta para revelar: o baralho de " + owner.name + " está vazio.");
        return;
    }
    // Identity first: everything below may move or change the card, but the presentation keeps this record.
    PendingChoice c;
    c.kind = PendingChoice::Kind::PlayRevealed;
    c.player = actor;
    c.deckOwner = deckOwner;
    c.revealId = nextRevealId_++;
    c.excludedType = excludedType;
    c.makeRainbow = makeRainbow;
    c.revealed = owner.deck.back();

    GameEvent e;
    e.type = GameEvent::Type::Reveal;
    e.side = deckOwner;
    e.revealId = c.revealId;
    e.actor = actor;
    e.deckOwner = deckOwner;
    e.deckCount = static_cast<int>(owner.deck.size());
    e.audience = allSeats(playerCount());
    e.revealKind = RevealKind::Public;
    e.becomesRainbow = makeRainbow;
    e.card = c.revealed;
    e.cardId = c.revealed->id;
    events_.push_back(std::move(e));

    const Card& card = *c.revealed;
    say(nameOf(actor) + " revela " + card.displayName() + " (topo do baralho de " + owner.name + ").");

    if (excludedType && card.landscape == *excludedType) {
        say("É uma carta " + std::string(ptName(*excludedType)) + ": não pode ser jogada e fica no topo do baralho.");
        emitRevealResolved(c, RevealFate::ExcludedType, -1);
        return;
    }
    if (makeRainbow) say(card.displayName() + " perde o tipo de terreno e vira Arco-Íris.");

    const Card playable = playableForm(c);
    const bool needsLane = playable.type == CardType::Creature || playable.type == CardType::Building;
    if ((needsLane && freePlayLanes(actor, playable).empty()) || !freePlayHasTargets(actor, playable)) {
        say(needsLane && freePlayLanes(actor, playable).empty() ? "Não há faixa onde jogá-la: ela fica no topo do baralho."
                                                                 : "Não há alvo válido para jogá-la: ela fica no topo do baralho.");
        emitRevealResolved(c, RevealFate::NoPlacement, -1);
        return;
    }
    c.prompt = "Você pode jogar " + card.displayName() + " de graça";
    pushChoice(std::move(c));
}

ActionResult Game::acceptReveal() {
    if (!hasPending() || choices_.front().kind != PendingChoice::Kind::RevealTop) return {false, "não há revelação para aceitar agora"};
    const PendingChoice c = choices_.front();
    choices_.pop_front();
    audit(nameOf(c.player) + " revelou o topo do baralho de " + nameOf(c.deckOwner));
    revealNow(c.player, c.deckOwner, c.excludedType, c.makeRainbow);
    normalizeFront();
    settle();
    advanceEliminatedTurn();
    return {true, "revelou"};
}

const Card* Game::pendingRevealedCard() const {
    if (choices_.empty() || choices_.front().kind != PendingChoice::Kind::PlayRevealed || !choices_.front().revealed) return nullptr;
    return &*choices_.front().revealed;
}

bool Game::revealedNeedsLane() const {
    const Card* card = pendingRevealedCard();
    return card && (card->type == CardType::Creature || card->type == CardType::Building);
}

std::vector<int> Game::revealedPlayLanes() const {
    if (!pendingRevealedCard()) return {};
    return freePlayLanes(choices_.front().player, playableForm(choices_.front()));
}

std::vector<TargetSpec> Game::revealedPlaySpecs() const {
    if (!pendingRevealedCard()) return {};
    return specsForCard(playableForm(choices_.front()));
}

std::vector<Target> Game::revealedPlayTargets(int specIndex) const {
    const auto specs = revealedPlaySpecs();
    if (specIndex < 0 || specIndex >= static_cast<int>(specs.size())) return {};
    const OriginScope origin(*this, pendingRevealedCard() ? originOf(pendingRevealedCard()->type) : TargetOrigin::Unknown);
    return enumerateTargets(specs[us(specIndex)].kind, specs[us(specIndex)].filter, choices_.front().player);
}

ActionResult Game::playRevealed(int lane, const std::vector<Target>& targets) {
    if (!hasPending() || choices_.front().kind != PendingChoice::Kind::PlayRevealed) return {false, "não há carta revelada para jogar agora"};
    const PendingChoice& front = choices_.front();
    if (!revealStillValid(front)) return {false, "a carta revelada já não está no topo do baralho"};
    const Card card = playableForm(front);
    const bool needsLane = card.type == CardType::Creature || card.type == CardType::Building;
    if (needsLane) {
        const auto lanes = freePlayLanes(front.player, card);
        if (std::find(lanes.begin(), lanes.end(), lane) == lanes.end()) return {false, "escolha uma faixa onde esta carta pode ser jogada"};
    }
    const OriginScope origin(*this, originOf(card.type));
    const ActionResult checked = checkTargets(specsForCard(card), targets, front.player, true);
    if (!checked.ok) return checked;

    const PendingChoice done = front;
    choices_.pop_front();
    players_[us(done.deckOwner)].deck.pop_back();
    const int where = needsLane ? lane : -1;
    emitRevealResolved(done, RevealFate::PlayedFree, where);
    putIntoPlay(done.player, card, needsLane ? lane : 0, targets, false);
    audit(nameOf(done.player) + " jogou de graça " + card.name);
    normalizeFront();
    settle();
    advanceEliminatedTurn();
    return {true, "jogou " + card.displayName()};
}

} // namespace cw
