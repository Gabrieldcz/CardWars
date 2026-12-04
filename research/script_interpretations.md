# Leituras e limites das cartas programadas à mão (2026-11-19)

Cada baralho jogável tem todas as cartas executadas por `src/scripts/<Grupo>.cpp` (uma `CardScript` por id do catálogo) ou pelo compilador genérico
(`src/Ability.cpp`) ou pelas cartas antigas programadas à mão (`src/GameScripts.cpp`). Aqui estão **as leituras que cada autor teve de fazer onde o texto impresso
ou as regras são ambíguos**, os limites conhecidos e as regras de motor que foram acrescentadas. Os comentários no topo de cada script repetem a leitura
da carta correspondente. Nada aqui foi decidido por um jogador: são decisões de implementação, revisáveis.

Fontes das regras: manual da editora do CP7 (Flame Princess vs. Fern, `ATCW-RULEBOOK-CP7-FLAMEPvFERN-compressed.pdf`), manual do Doubles Deluxe 2025,
livreto Deck Breakdown & Card Clarification REV2 (fev/2025). Definições e fontes de cada palavra-chave: `research/keywords.md`.

## 0. Regras comuns a todos os grupos

- "Seu/sua" = quem joga a carta; "amigo" (friendly) inclui o parceiro no 2x2. "Alvo X" é um alvo escolhido antes de a carta resolver (Caverna da Solidão protege);
  "um X" sem "alvo" é uma escolha na resolução (`a.pick`; a Caverna não protege).
- "Nesta faixa" = as duas metades da faixa (a sua e a do adversário em frente), a mesma leitura do compilador genérico para auras de faixa.
- "Jogar de graça" ignora o custo em Ações mas **ainda exige os terrenos do custo impresso** (manual do Doubles p.9); onde o texto dá a quem joga a escolha
  de faixa e alvos, a escolha é do jogador (do bot, por `botScore`).
- "Terreno vazio" = sem criatura; uma construção não o preenche.
- **Queimar (Burn)** segue o manual da editora (CP7 p.8): ao colocar o marcador, o alvo (criatura ou jogador) sofre **1 de dano na hora**; no início do turno do
  controlador, 1 de dano por marcador (antes da compra); os marcadores somem quando a criatura sai de jogo. O dano do marcador não vem de criatura nem de magia.
  *Defeito achado na integração:* a primeira versão só contava o dano do início do turno; corrigido em `ScriptAccess::burn/burnPlayer` e nos testes.
- O jogo escolhe por você apenas quando o texto não dá escolha (ex.: "o oponente" no 2x2 com dois adversários que dividem os PV).

## 1. Finn vs. Jake (`FinnJake.cpp`, 28 cartas)

- **Finn (22)** — "Criaturas sem dano têm FLOOP >>> 1 de dano em alvo": o motor tem uma habilidade ativada por criatura, então a habilidade concedida é usada pelo botão do Herói
  (escolhe o alvo, depois qual criatura pronta e sem dano usa o Floop; a criatura fica esgotada). Sem limite por turno; indisponível no turno de abertura. Clicar na criatura não oferece o ataque.
- **Jake (23)** — passivo (aura do Herói).
- **Archer Dan 25, The Pig 48, Uni-Knight 50, Legion of Earlings 41** — "nesta faixa" = os dois lados; o alvo é escolhido na resolução. Legião e Uni-Knight podem escolher a si mesmos.
- **Field Reaper 36** — alvo: ele mesmo ou a criatura em frente; destino: faixa vazia adjacente do controlador de Field Reaper (uma criatura do adversário muda de lado). O descarte é custo.
- **Woad Mobile Home 68** — criatura de qualquer jogador numa faixa adjacente, se aquele jogador não tiver criatura nesta faixa.
- **Silo of Truth 67** — a carta roubada espera na mão de quem a rouba enquanto escolhe faixa e alvos (mantém a invariante de 40 cartas); fica na mão se não houver faixa ou alvo; mantém o dono original.
- **Woad Blood 62** — +2 ATQ neste turno para cada criatura que mudou de faixa neste turno (antes ou depois da magia), uma vez por Woad Blood jogada.
- **Schoolhouse 66** — a criatura perde todas as habilidades neste turno e ganha o Floop de uma criatura aleatória do seu descarte que tenha Floop (sem doadora, só perde). Não testado com doadoras das cartas antigas cp3/cp8.
- **Reclaim Landscape 60** — as duas decisões "você pode" (virar, mover) são perguntadas em ordem e independentes.
- **Patchy the Pumpkin 43** — um Pick por golpe, o número é o de terrenos Cornfield na resolução; nunca repete criatura já atingida.
- **Cool Dog 27** — "não pode ser atacado" tem o efeito da Caverna da Solidão: a luta do atacante é gasta e não há dano.
- **Woadic Marauder 53, Punk Cat 46** — uma troca de faixas conta como mudar de faixa para as duas criaturas.
- Outros: "carta Arco-Íris" do Ancient Scholar = terreno Arco-Íris; "Flooped" do Psionic Architect = a marca de Floop; Teleport e Dragon Claw podem mover para terreno congelado (mover não é jogar).
- Nuance: o alvo do dano do Finn vem do motor de alvos, que não aplica "não pode ser alvo de habilidades de criatura" a alvos de Heróis.

## 2. BMO vs. Lady Rainicorn (`BmoLady.cpp`, 36 cartas)

- **Lady Rainicorn 70** — cura 2 PV uma vez por turno quando a 2ª criatura volta para a sua mão; só conta criaturas que vão para a sua mão e só no seu turno; devoluções do descarte contam só para cartas deste grupo.
- **Beach Mummy 71, ZaZo's Magic Seeds 109** — "faixa adjacente" cobre criaturas dos dois jogadores nas duas colunas vizinhas; Beach Mummy escolhe na resolução.
- **Dr. Death 75** — a criatura destruída como custo é escolhida entre as suas (ele incluído); o alvo é a criatura em frente (precisa poder ser alvo).
- **Mace Stump 85** — destruí-lo é o custo; já está no descarte quando "a cada 5 cartas" é contado.
- **Ms. Mummy 87** — o alvo SandyLands é escolhido depois de ela voltar à mão; sem alvo, ela volta mesmo assim.
- **Red Eyeling 89** — a carta de custo 0 é escolha sua (o texto não diz aleatória). **Sandhorn Devil 93** — "toda criatura em jogo" inclui ele mesmo.
- **78, 89, 99, 98, 111** — habilidades sem "alvo" podem ser usadas sem nada para devolver/ferir (gasta a Ação ou o Floop; o bot não faz); as com "alvo" exigem alvo legal.
- **Teeth Leaf 97, Lost Golem 84** — a redução também reduz o requisito de terrenos, como as demais cartas "custa N a menos".
- **Unempty Coffin 108** — desconta a próxima criatura jogada depois de lançada; várias cópias somam.
- **Palace of Bone 110** — lido ao pé da letra: criaturas adversárias nessa faixa não executam efeitos de entrar/sair e nenhum evento de entrar/sair/destruída é disparado.
- **Spirit Tower 112** — o alvo só pode ser a criatura em frente; se você controla criatura nessa faixa o custo é pago e nada acontece; no fim do turno a criatura volta à faixa de origem, senão a outra livre, senão à mão do dono.
- Regra de motor: `+DEF` por marcador (`Lane::tags["+DEF"]`), multiplicador de ATQ (carta 83: o ATQ é triplicado), fila de fim de turno.

## 3. Ice King vs. Marceline (`IceKingMarceline.cpp`, 40 cartas)

- **Ice King 162** — "ataca o oponente" = ataque direto (faixa em frente vazia); o primeiro por turno ganha +1 ATQ.
- **Ban-She 165/166** — "marcador" = marcador de congelamento; adjacente = faixa ±1 da fileira do dono. **Boarder Collie 167** — pode mover para terreno congelado.
- **Bog Ban-She Angel 168** — os marcadores de dano são movidos (não curados e reaplicados); o alvo pode ser ele mesmo.
- **Dr. Stuffenstein 173** — a criatura adjacente é escolhida na resolução. **Frozen Fish 177** — só conta dano de combate recebido por criatura.
- **176, 208, 177** — "um terreno nesta faixa" = um dos dois terrenos da faixa.
- **Slay Rider 186, Pentaid 201** — o alvo é escolhido entre as criaturas qualificadas (Pentaid exige 5+ de dano e não pode ser jogada sem uma).
- **Black Hole Pendant 193** — "seu oponente" = o único oponente do motor (o próximo no multijogador); terreno virado não tem tipo.
- **Blood Transfusion 195** — a carta é escolhida entre todos os descartes na resolução; as removidas vão para a nova zona `removedFromGame`, não para o time-out.
- **Ice-olation Cell 207** — "nesta faixa" cobre as duas posições; criatura está "em" o terreno da sua posição. Nova regra de motor: `actionBlocked`.
- **Big Hen House 209** — o dono escolhe 1 ou 2 de dano; sem criatura na faixa o dano é pulado, a cura de 1 PV acontece; "máx. 25" é um teto literal. **Snow Way 202** — exige dois terrenos diferentes. **Fly Swatter 175** — "custo O" = custo impresso 0.
- Limite de interface: a criatura bloqueada pela Ice-olation Cell continua destacada como pronta; clicar mostra o motivo.

## 4. Lemongrab vs. Gunter (`LemongrabGunter.cpp`, 45 cartas)

- "Terreno vazio" = sem criatura (a construção não preenche); "mova para qualquer terreno vazio" (224, 225, 242, 241) inclui terrenos do adversário e o controle segue o terreno; Parrotroopers movidos ao adversário o fazem perder PV/descartar no início do turno **dele**.
- **242** — sem terreno vazio, não move e nenhum terreno é virado. **216, 217** — o jogador escolhe qual terreno da faixa vira; "virar para cima" vira exatamente o que ela virou.
- **244, 257, 234, 216, 217** — "terreno alvo/da faixa" é um Pick na resolução (não existe alvo de terreno nessas cartas); candidatos só os legais. 244 e 257: "até o início do seu próximo turno" é tratado em `beginTurn`.
- **255 Free Fall** — sem duração impressa, +1 ATQ neste turno; conta criaturas dos dois lados que entraram neste turno. **248** — "ganha ações iguais ao custo" usa o custo impresso, só no seu turno.
- **258 Silo of Freedom** — os 7 tipos de terreno (não Arco-Íris, não virado); em terreno virado só o tipo de baixo muda; segundo uso no mesmo turno mantém o tipo original a restaurar.
- **257/234/263/264** — recusados quando não fariam nada (guarda de interface). **261** — "sem marcador de congelamento em jogo" conta os terrenos de todos. **235** — pode destruir a si mesma.
- **220** — a criatura que sai já está no descarte/mão: o "em vez disso" puxa de lá depois do Pick opcional; vale para criaturas suas em qualquer lado.
- **210 (Lemongrab)** — sem gatilho no turno sem fase de luta (turno 1 do primeiro jogador). **254** — o alvo pode ser do adversário e passa para o seu lado com dano, marcadores e tags; o dono não muda.
- Heróis 210 e 211 são passivos. Regras de motor: `Lane::under` (cartas embaixo de uma criatura), `moveCreatureTo`, ganchos `selfCostReduction`, `canPlayOnFrozen`, `cannotBeReplaced`, `doesNotReady`.

## 5. Fionna vs. Cake (`FionnaCake.cpp`, 35 cartas)

- **Fionna 265** — um tipo de terreno é controlado se há terreno virado para cima ou terreno extra (Farmhouse) daquele tipo; criatura é Arco-Íris se o impresso for ou se uma carta a tornar.
- **Cake 266** — "colocar em jogo" não é "jogar": Harvest Moon e Deforestation não ativam Cake nem contam como cartas jogadas (Infant Scholar, Business Dog).
- **The Dog 267** — desliga as habilidades da construção em frente (estáticas, reações, ativadas, ao entrar, de início de turno) enquanto está Flooped.
- "Flooped" = `Lane::flooped` (usou habilidade com Floop); "esgotada" = `Lane::exhausted` (Deforestation exige uma criatura que ainda não esteja esgotada).
- **273 Business Dog** — conta a si mesma e qualquer título com "Dog" ou "Puppy" (maiúsculas do inglês).
- **279 Impossible Possum** — dispara ao ser destruída ou substituída, ou descartada da mão ou do baralho; voltar à mão não dispara.
- **280 Woadic Enchantress** — bloqueia Floop de criaturas nas duas metades da faixa (também criatura sem habilidade impressa: bloqueia o Floop concedido do Finn).
- **281 Lumbercaddy** — "qualquer faixa" = qualquer faixa sua. **290 Tough Lumberjill** — conta todas as construções suas, inclusive adicionais.
- **297 Friendship Bracelet** — divisão livre do dano combinado; criatura levada ao DEF é destruída; a mesma criatura duas vezes não faz nada e a carta é gasta.
- **298 Singing Sword** — bônus contado na resolução, até o fim do turno. **302 Puppy Parade** — afeta as criaturas suas na resolução. **292 Pied Piper** — a substituta ataca o mesmo alvo e dispara seus próprios "ao atacar".
- **309 Learning Center (limite)** — copia estáticas, reações, início de turno, custo e terreno das construções vizinhas, **mas não suas habilidades de Floop** (uma faixa tem uma construção da frente). Não importa nos baralhos oficiais (vizinhas: Oil Refinery e Charming City).
- **285 Burly Lumberjack (limite)** — com ele na faixa, uma construção jogada ali é adicionada (a mais nova fica na frente), sem a escolha de substituir; as adicionais têm todos os efeitos exceto o próprio Floop e **a interface só desenha a construção da frente**.
- Regras de motor: `Lane::extraBuildings`, `Card::printedLandscape`, o ataque espera as escolhas dos gatilhos "ao atacar" (`Game::resolveAttack`), `substituteAttacker`.

## 6. Flame Princess vs. Fern (`FlameFern.cpp`, 50 cartas)

- **Eloquent Armourdillo 789** — o marcador [ATAQUE] vai nele mesmo (a substituída já saiu). **Flameingo Hotshot 609** — "outra criatura" = qualquer outra além da que ele ataca (pode ser ele); os 2 de dano e a queimadura vêm antes do dano da luta.
- **Herbal Hurlers 619** — "causa dano" = dano de combate de criatura amiga. **Ragepop Totem 798** — "derrota outra criatura" = o dano de combate deixa a atingida com dano ≥ DEF; compra uma vez.
- **Mossglen Retreat 801** — o dano de queimadura do início do turno vem antes da escolha; "marcadores que não são de dano" = [ATAQUE], queimadura e o marcador de congelamento do terreno.
- **Cobnoblins 579/795** — marcadores não-dano numa criatura = [ATAQUE] e queimadura. **Adored Cobnoblin 718** — sem "neste turno" impresso, o desconto vale até a próxima criatura daquele jogador, mesmo em outro turno; duas ativações somam.
- **780, 786, 788** — a criatura é escolhida na resolução (a Ação/Floop não se perde numa escolha ilegal). **Flame Princess 606** — não pode ser usada sem criatura adversária em jogo (evita gastar o poder de uma vez por jogo). **Fern 605** — passivo; "custo 1" = custo impresso.
- **Refined Armourdillo 660** — "custo 2 ou mais" = custo impresso. **Gallant Armourdillo 790** — "jogar o topo de graça" não pode ser recusado; só é pulado se não houver faixa/alvo legal.
- **Whump** é só um traço (só a 802 Polished Armourdillo o usa). **Gobble** — o substituído vai por baixo do substituto, que ganha ATQ/DEF impressos, marcadores e dano do antigo; o antigo dispara "saiu de jogo" mas só vai ao descarte quando o substituto sai.
- **Hot Wheel 780** — a "revelação" aparece só como linha de log (sem animação).
- Regras de motor: queimadura em jogadores, `PlayerBurned`, `ScriptEvent::nth/burnTokens/attackTokens`, `PendingChoice::mandatory`, ataque que espera escolhas e pode ser redirecionado.

## 7. Peppermint Butler vs. Magic Man (`PeppermintMagicMan.cpp`, 47 cartas)

- **644 Peppermint Butler** — "uma criatura" = alvo livre (pode ser a do próprio Herói; a Caverna protege); o bot evita acertar a si (`botHero`).
- **587 Bladespire Maelstrom** — fichas = [ATAQUE], congelamento e toda tag visível (queimadura etc.) em criaturas, terrenos e jogadores; o dano é uma instância 2×N no alvo.
- **861 Spillith** — cada magia descartada tem seu "criatura alvo". **676 Trial by Fire** — o jogador escolhe qual revelada descartar e a outra é jogada de graça (obrigatório); a escolha "pôr na mão" (mão ≤ 1) vem depois de a magia sair da mão; com 1 carta no baralho ela é a descartada e nada é jogado.
- **744 Crystal Ball** — "nomear uma carta" oferece só cartas ainda no baralho; acerto passa por `playTopOfDeckForFree` (obrigatório).
- **727 Firefly Lamplighter** — "Jogar cartas reveladas" é a habilidade ativada, sem custo próprio (mão ≤ 1, baralho, faixa/alvos legais, Ações); o custo da carta (com reduções) mais 1 por carta já jogada assim neste turno é pago ao entrar em jogo; a "revelação" é uma linha de log.
- **652 Quaffius** — a segunda resolução acontece depois da primeira; a magia sai do descarte durante ela (Infernal Spade não se conta).
- **595 Cheat Sheet** — cada uso é um efeito próprio (2 jogadas); "Potion" = nome em inglês. **745 Phoenix Talisman** — a carta destruída volta do descarte do dono para a mão; "amiga" inclui o parceiro. **739 Phialis** — as magias são reveladas uma a uma; o jogador alvo é escolhido depois.
- **589 Bottlebeard** — até duas poções, um Pick opcional de cada vez. **722 Flameingo Ash Keeper** — a criatura adversária é escolhida após o descarte. **723 Brilliant Flare** — "manter 1" no fim do turno, uma vez por turno.
- **667 Summon Sludge, 711 Marshuko** — o gatilho de descarte dispara em descarte da mão ou `discardTop`; jogar do descarte não conta como novo descarte. **639 Mushkaginawa** — "nenhuma outra carta na mão" = mão ≤ 1 contando ela.
- Regras de motor: `onDiscarded`, `lingering` (magia cujo efeito continua), `discardTop`, `resolveSpell`, `botHero`.

## 8. Doubles: Teamwork e baralhos de Jake e Charlie (`Doubles.cpp`, 61 cartas) e Grand Prix e Moniker (`DoublesB.cpp`, 47 cartas)

Regras de Teamwork (manual do Doubles Deluxe 2025; páginas impressas, PDF = impressa + 1), todas citadas no topo de `Doubles.cpp`:
- p.6: a carta Teamwork é jogada da mão, só no seu turno, pagando o custo em Ações; fica na frente do jogador (`Player::teamwork`), fora das faixas; no máximo uma por jogador (a nova substitui e a antiga vai ao descarte do dono); vale para a dupla ("você" é quem da dupla está usando; "seu parceiro" é o outro). Nada diz que possa ser destruída.
- Requisito de terreno: aplica-se como a qualquer carta (cada símbolo de terreno; manual não diz para Teamwork — leitura minha, pelo símbolo da carta e por "Jogando cartas" p.5).
- p.4/p.5: os três primeiros jogadores não lutam nem usam Floop na abertura (`skipFight_`): sem gatilhos de "início da fase de luta" nesses turnos.
- p.8: não se joga criatura em terreno congelado e criatura em terreno congelado não é substituída (Coordination levanta só a primeira). p.9: "Free" ainda exige os terrenos; "Friend" e "Opponent" definem as consultas de dupla. p.10: esclarecimentos de Aeromancer, Family Gathering, Giraffe/Hedgehog e ZebraCorn seguidos.
- Interface mínima: um chip "Equipe: <nome>" ao lado da barra de cada jogador (dica e prévia ao passar o mouse); o bot joga uma carta Teamwork por vez e nunca substitui a sua.

Leituras (Doubles 405–421 etc.):
- **407/412** — "sua fase de luta ou a do parceiro" é simétrica; "o outro parceiro" é quem não qualifica; se os dois qualificam, ambos podem comprar. **408 Fellowship** — "uma de suas faixas" = faixas do outro parceiro; "a primeira vez que dano é causado a um oponente" = qualquer fonte, uma vez por fase de luta. **409 Solidarity** — uma vez por turno da dupla; o ataque deve ser a uma criatura (+1 ATQ neste turno).
- **410/411** — "não jogou magias/criaturas durante o seu turno" avaliado para o jogador ativo; custo "1 ou menos" e "o mesmo custo" usam o custo impresso; o parceiro joga da própria mão. **413/414** — "a primeira vez" = uma vez por turno por carta; a cópia resolve por `resolveSpell` como lançada pelo parceiro com o alvo original oferecido primeiro; não é carta jogada (sem CardPlayed, sem descarte).
- **315 Doubles Jake** — recusar a oferta não gasta o uso do turno. **316 Charlie** — recusar restaura o Herói; após 3 recusas no turno é recusado (evita laço do bot). **Green, Grizzled, Adorabunny, Elephant** — "oponente alvo" no 2x2 (PV compartilhados): o motor escolhe o oponente da frente ou o conjurador, sem perguntar.
- **344 Robomancer** — conta criaturas que mudaram de faixa só no turno do controlador. **345 Feedman** — desconto que sobrevive ao Feedman e soma por Feedman. **368 Fluffy Fox** — ignora os 2 primeiros de dano de cada instância vinda de criatura adversária (inclui combate). **381 Clone** — persiste até a próxima criatura/construção e é consumido com ou sem carta de mesmo nome. **394 Redirect Danger** — move marcadores de dano direto (sem modificadores). **401 Cuddle Puddle** — +1 ATQ neste turno nas criaturas em jogo na resolução; seu dano é atribuído à magia (Domed Stronghold o previne). **403 Patchwork** — 1 de dano por passo, teto = DEF. **404 Stuffed** — a duplicação é um retrato do ATQ depois do dano. **343 Pyromancer** — "colocada em terreno vazio" inclui ser movida. **421 Haybarn** — o Feedman precisa dos terrenos. **371 Knit Kitty** — só construções vizinhas deste grupo a afetam.
- **Limites:** Endearing Elephant (367) só enxerga magias com alvos escolhidos como `TargetSpec` na jogada (magias que escolhem criatura por `a.pick` não o disparam); Cloud Tower (419) cobre magias, entradas e habilidades de criatura (habilidades de construção/Herói ainda podem mirar; escolhas internas por `a.pick` não são cobertas).
- DoublesB: **317** "uma criatura que você jogou neste turno" = qualquer que entrou do seu lado neste turno; 3 de dano são marcadores diretos; recusar a primeira escolha cancela. **318** "criatura Flooped" = quem usou Floop (lutar esgota mas não é Floop); pode ser adversária. **322** só alvo legal = criatura em frente. **323** cartas de criatura adicionadas ao seu descarte desde o início do turno. **326** o movimento é obrigatório e pode vir de qualquer oponente. **327, 379, 417, 418** "de graça" ainda exige terrenos. **328** "outra criatura" = qualquer outra em jogo com dano. **329** a troca só acontece com as duas do mesmo lado. **330** "a criatura na sua faixa" = a adversária. **332, 334** dano "de criatura" = combate (atacando ou defendendo) mais dano de habilidade de criatura (334 dispara nos dois). **353** o ataque espera a escolha antes de qualquer dano. **359** magias e habilidades de criatura adversárias bloqueadas só enquanto não houver criatura adversária na faixa. **362** terreno "novo" = sem marcador de congelamento. **377** o dano passa pelas regras (prevenção vale). **392** jogador com mão vazia não revela. **400** cada marcador de congelamento é movido no máximo uma vez, para terreno sem marcador. **418** criatura revelada que não pode ser jogada fica no topo; as demais vão ao fundo e são embaralhadas depois. **423 Ice Base** — "jogar criaturas nesta faixa" também permite substituir uma criatura ali (novo gancho `allowsFrozenReplace`). **Grand Prix (Herói)** — o bot nunca o usa (põe 3 de dano na própria criatura).
- O teste de bots de DoublesB jogou 12 partidas 2x2 (Grand Prix × Moniker): 11 terminaram dentro do limite de passos do teste e as 45 cartas não-Herói do grupo foram jogadas; a partida que não terminou não violou nenhuma invariante (40 cartas por jogador, PV da dupla entre 0 e 40).

## 9. Diferenças de regra entre edições que ficaram em aberto

- **Cartas de custo 0 e terrenos.** O manual do CP7 (2025) diz que cartas de custo 0 (ou reduzidas a 0) que têm tipo de terreno ainda exigem pelo menos 1 terreno desse tipo; os manuais de 2014, da Ultimate Collection e do Doubles dizem que cartas de custo 0 não exigem terreno. O jogo segue a regra mais antiga (custo 0 = sem terreno). Mudar isso é uma linha em `Game::meetsReq`; não mudei porque os manuais de 2025 discordam entre si.
- **Herói Fern (605).** O texto do banco difere ligeiramente do que a imagem do Kickstarter mostra; usei o do banco.
- **Slippery, time-out, votos, moeda:** só existem em cartas da campanha 2026 (sem lista publicada); as regras estão no motor (moeda, time-out, voto por Pick) mas só os testes as usam; nenhum baralho jogável as usa.
