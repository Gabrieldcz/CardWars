#!/usr/bin/env python3
"""Writes build/qa/entrega-20261119/relatorio.md from the real data (decks.json + the deckstate audit) and the measured results.
Run after build.bat, deckstate, simulate, nettest and tools/smoke_gui.ps1 (the numbers quoted below come from those runs)."""
import json
import pathlib
import re
import subprocess

root = pathlib.Path(__file__).resolve().parent.parent
decks = json.loads((root / "build/data/decks.json").read_text(encoding="utf-8"))["decks"]
audit = subprocess.run([str(root / "build/deckstate.exe"), str(root / "build/data")], capture_output=True).stdout.decode("utf-8", "replace").splitlines()
info = {}
for line in audit:
    m = re.match(r"^(\S+)\s+(.+?)\s+total (\d+) unsupported (\d+) evidence (\S+)(?: \| (.*))?$", line)
    if m:
        info[m.group(1)] = {"state": m.group(2).strip(), "total": int(m.group(3)), "unsup": int(m.group(4)), "err": m.group(6) or ""}

coll = {"cp-original": "Collector's Packs originais / Ultimate Collection", "line-2025": "Linha 2025", "doubles": "Doubles Tournament (Deluxe)",
        "campaign-2026": "Campanha 2026", "other": "Outros anúncios"}
ev = {"publisher": "editora", "third-party": "só Card Dweeb", "conflict": "editora discorda em 1 carta", "none": "—"}

rows = []
for d in decks:
    i = info[d["id"]]
    src = next((s["url"] for s in d.get("sources", []) if s.get("url")), "")
    unsup = f"{i['unsup']}/{i['total']}" if d["status"] == "full-list" else "—"
    rows.append((coll[d["collection"]], d["name"], d["product"].replace("Collector's Pack: ", "CP: "), ev[d["evidence"]], i["state"], unsup, src))
n_full = sum(1 for d in decks if d["status"] == "full-list")
n_pub = sum(1 for d in decks if d["evidence"] == "publisher")
states = {}
for d in decks:
    s = info[d["id"]]["state"]
    states[s] = states.get(s, 0) + 1

L = []
a = L.append
a("# Relatório de entrega — Card Wars (2026-11-19)\n")
a("Tudo abaixo foi medido nesta sessão por testes automatizados e por cenas roteirizadas do próprio jogo; **nenhuma partida foi jogada por uma pessoa** "
  "e nenhum clique real foi dado. O que ficou de fora está listado em *Pendências*.\n")
a("## 1. O que está pronto\n")
a("- **Pilhas na mesa**: um baralho (verso fechado) e um descarte (carta de cima à mostra) por jogador, nos formatos 1x1, 1x1x1, 1x1x1x1 e 2x2. Altura ligada ao motor (`player.deck`), contagem e dono em texto, clique no próprio baralho = botão *Comprar 1*.")
a("- **Revelações**: o motor emite `Reveal` e `RevealResolved` (carta registrada antes de mover, dono do baralho, quem causou, quem pode ver, destino). Besouro das Dunas Buggie e Troca Sinistra seguem o texto: quem joga decide revelar e jogar de graça, com recusa; faixa e alvo legais; o bot usa o mesmo fluxo. A carta sobe da pilha certa, vira, vai ao painel de leitura com a legenda *Topo do baralho de …*, resolve para a faixa ou volta coberta. Fila em ordem, tempo mínimo de leitura, botão *Rever*; com animações desligadas o mesmo conteúdo aparece na hora.")
a("- **Duelo 1x1 em quatro colunas**: os centros projetados das duas fileiras têm o mesmo X (delta medido 0,0000 px nas quatro colunas). Teste numérico em `tests/table_tests.inc`.")
a("- **Cantos e mesa**: a imagem da carta e dos Landscapes é recortada por shader (raio = 5,5% do lado curto), com moldura, sombra, brilho e sobreposições no mesmo raio. Mesa de madeira com espessura, pés, juntas e encaixe raso com musgo verde-sálvia iluminado pela janela. `--table legacy` mostra a mesa anterior para comparar.")
a("- **Todas as cartas dos baralhos jogáveis executam o texto impresso (fase 2)**: 389 cartas programadas por id em `src/scripts/` (9 grupos) sobre um registro de cartas (`src/CardScripts.*`) com ganchos de regra, barramento de eventos e escolhas do jogador (`Pick`). Mecânicas novas: queimar (1 de dano na hora e 1 por marcador no início do turno, também em jogadores), Teamwork (zona própria, chip na interface, bot), cartas embaixo de criaturas (Gobble), marcadores/tags com chips, escolhas de \"você pode\" para quem joga. Restam sem regra só 6 Heróis da campanha 2026 (sem lista publicada).")
a("- **Qualidade de imagem e cartas limpas (fase 3)**: o quadro é desenhado no dobro do tamanho da janela e reduzido (SSAA 2x; as bordas da mesa tinham degraus em 2560x1440 mesmo com o MSAA 4x pedido ao driver, que não as suavizava), o atlas das cartas da mesa acompanha a resolução da janela (antes era fixo em 128x180 e borrava), o musgo e o fundo têm mais detalhe. Na mesa as cartas aparecem sem nome traduzido nem caixa de status por cima: só a carta original com os números de agora, marca Zz/F, marcadores em bolinhas; mesas de 3+ jogadores mostram só a ilustração; carta ainda sem imagem é um cartão neutro, nunca a moldura com texto. Medido em 2560x1440 numa cena 2x2 cheia, sem limite de FPS: 6,5 ms por quadro com a qualidade alta, 5,5 ms no padrão. Antes/depois lado a lado: `build/qa/qualidade/`.")
a(f"- **Baralhos**: {len(decks)} entradas no catálogo, {n_full} com lista completa de 40 cartas (soma exata, ids no catálogo, no máximo 2 cópias por carta) e {len(decks) - n_full} anúncios ou fichas parciais sem cartas inventadas. Seletor com abas por coleção, 6 baralhos por página, selos de estado, detalhes e tela *Ver lista* com as cópias exatas, terrenos, Herói, fontes e conflitos.\n")
a("## 2. Cobertura dos baralhos por edição (corte 19/11/2026)\n")
a("Estado: **Jogável e verificado** = lista confirmada pela editora e todas as cartas com texto executado. **Jogável, com ressalvas** = jogável e com todas as cartas executadas, mas a lista vem só de terceiros (Card Dweeb), ou há conflito, ou restam cartas sem texto executado. **Ainda não jogável** = o motor não carrega a lista. **Lista não publicada** = anúncio ou pré-lançamento.\n")
a("Resumo por estado: " + "; ".join(f"{k}: {v}" for k, v in sorted(states.items())) + f". Confirmados pela editora: {n_pub} de {n_full} listas completas.\n")
a("| Coleção | Baralho | Produto | Evidência da lista | Estado | Cartas sem texto executado | Fonte principal |")
a("|---|---|---|---|---|---|---|")
for r in rows:
    a("| " + " | ".join(x.replace("|", "/") for x in r) + " |")
a("\nUltimate Collection: a editora a descreve como os 12 baralhos originais; a lista é compartilhada com os Collector's Packs (a fonte não distingue impressões; identidade provada só para Finn e Jake pelo manual de 2014). Detalhes, buscas e conflitos: `research/deck_inventory.md`.\n")
a("## 3. Verificações (comandos e resultados)\n")
a("| Verificação | Comando | Resultado |\n|---|---|---|")
a("| Compilação oficial e suíte | `build.bat` | exit 0; **17182 checks, 0 falhas** (inclui um teste por carta programada e partidas 2x2 de bots com os 4 Doubles) |")
a("| Auditoria do catálogo contra o catálogo real | `build\\deckstate.exe build\\data` | 32 baralhos, 0 problemas; 18 verificados, 4 com ressalvas (lista só de terceiro), 10 sem lista |")
a("| Simulação com fuzz | `simulate build\\data 600 fuzz` | 600 partidas 1x1 decididas, 0 violações (40 cartas por jogador, PV, estado intacto após ação recusada); os baralhos oficiais 1x1 jogaram. Os Doubles jogam em 4 jogadores nos testes (`tests/scripts_doubles*.inc`) |")
a("| Rede por soquetes, 4 formatos | `nettest build\\data 2` | 2 partidas por formato, estados sincronizados |")
a("| Fumaça de interface por baralho | `tools\\smoke_gui.ps1` | 22 partidas completas (uma por baralho jogável, incluindo os 4 Doubles no 1x1), todas exit 0 com vencedor (`smoke-gui.txt`) |")
a("| Online de interface 1x1 | `tools\\online_gui.ps1`: host + convidado em processos separados (Flame Princess × Fern) | mesmo turno, mesmo vencedor, mesmo hash nos dois (ver `verificacao.txt`) |")
a("| Online de interface 2x2 | `tools\\online_gui.ps1`: 4 processos com os 4 baralhos Doubles | mesmo turno, mesmo vencedor, mesmo hash nos quatro (ver `verificacao.txt`) |")
a("| Artes offline dos baralhos jogáveis | `tools\\cachecheck.cpp` | 0 imagens faltando nos 22 jogáveis (as 245 artes dos Doubles foram baixadas para o cache) |")
a("\nTestes novos: colunas do duelo (4 colunas × 2 perspectivas), pareamento 1x1x1/1x1x1x1/2x2, reserva das pilhas em todos os formatos, Besouro das Dunas (aceitar, recusar, tipo excluído, baralho vazio, compra depois da revelação), Troca Sinistra (inclusive qual jogador nos formatos com 3+ assentos), duas revelações em ordem, sem faixa, magia com alvo, comandos e hash de estado, bot, fila de apresentação (tempo, ordem, animações desligadas, assentos, replay), carregador do catálogo e auditoria do `decks.json` entregue.\n")
a("## 4. Capturas (pasta `build/qa/entrega-20261119/`)\n")
a("| Pedido | Arquivo |\n|---|---|")
a("| 1x1 com os quatro pares alinhados | `duel-1280x720/scene_duel.png`, `duel-960x540/scene_duel.png` |")
a("| Revelação com a pilha de origem identificada | `reveal-960x540/scene_reveal_rival_origin.png`, `scene_reveal_own_lift.png`, `scene_reveal_own_reading.png`, `scene_reveal_rival_reading.png`, `scene_reveal_rival_return.png`, `scene_reveal_observer.png` |")
a("| Landscape ocupado com bordas e rodapé | `duel-1280x720/scene_duel.png` |")
a("| 2x2 cheio | `full2x2-1280x720/scene_full.png`, `full2x2-960x540/scene_full.png` |")
a("| Antes/depois da qualidade de imagem (pixels nativos, 2560x1440) | `qualidade/comparacao_cartas.png`, `comparacao_fundo.png`, `comparacao_mesa.png` (esquerda = antes, direita = depois), `qualidade/antes/zoom_*.png` e `qualidade/depois/zoom_*.png` (borda ampliada 4x) |")
a("| 2x2 com os 4 baralhos Doubles e a carta Teamwork de cada jogador (chip \"Equipe: …\") | `doubles-teamwork-1280x720/scene_doubles.png`, `doubles-teamwork-960x540/scene_doubles.png` |")
a("| Seletor com a coleção ampliada | `selector-960x540/scene_selector_all.png`, `scene_selector_originals.png`, `scene_selector_doubles.png`, `scene_selector_2026.png`, `scene_decklist_marceline.png` |")
a("| 960×540 | todas as pastas `*-960x540` |")
a("| Antes/depois da mesa (mesma câmera, resolução e estado) | `antes-depois-mesa-vazia-960x540.png`, `antes-depois-mesa-vazia-2x2-960x540.png`, `antes-depois-2x2-cheio-960x540.png`, `antes-depois-duelo-960x540.png` |")
a("| Animações desligadas × ligadas | `reveal-noanim-960x540/scene_reveal_own_first_frames.png` × `reveal-960x540/scene_reveal_own_first_frames.png` |")
a("| Pilhas com 3 e 4 jogadores | `piles-1x1x1-960x540/`, `piles-1x1x1x1-960x540/` |")
a("\nO *antes* é a mesa anterior (`--table legacy`) com o mesmo layout, pilhas e cantos novos: ele compara só o modelo da mesa. Reproduzir: `powershell -File tools\\run_scenes.ps1`.\n")
a("## 5. Julgamento de arte, olhando a mesa\n")
a("- 960×540: a placa de dono e contagem do duelo usa texto de 12,5 e 14 px de canvas (≈9 e 10,5 px na janela) e é legível; as pilhas compactas dos 3+ assentos (24×29 px no 4 jogadores) são pequenas: o número ao lado é a informação principal e há dica ao passar o mouse.")
a("- A madeira original ficou pálida contra o piso amarelo-esverdeado da cabana; escureci e esquentei o tom. O musgo se lê como material do tampo mesmo com a mesa vazia (variações de tom, tufos baixos nas margens, paredes do encaixe sombreadas em cima e à esquerda). O centro sob as cartas ficou calmo.")
a("- O tampo tem espessura e pés, mas a barra do jogador local cobre a face frontal do tampo, então a espessura aparece pouco no meio; fica visível nos cantos e nos pés.")
a("- A espessura das pilhas foi limitada a 1–2,2 px por folha e no máximo 9 folhas (o fio de espessura da foto de referência), com sombra curta para a direita e para baixo.\n")
a("## 6. Pendências específicas\n")
a("1. **Listas só de terceiro**: Prismo, O Lich, Peppermint Butler e Magic Man têm todas as cartas executadas, mas a lista de 40 só existe na conta *Official Deck Lists* do Card Dweeb; busquei um documento da editora (manuais, livretos, Kickstarter, BGG, arquivo da web, 580 nomes de arquivo no CDN) e não achei. Por isso o selo é *com ressalvas*, não *verificado*. Os manuais físicos do CP8 e do CP9 provavelmente trazem a lista, mas não estão online.")
a("2. **Campanha 2026**: Adult Finn, Hunson Abadeer, GOLB, Banana Guard, Prince Gumball e Marshall Lee não têm lista publicada (pré-lançamento); os 6 Heróis ainda não têm regra. Terrenos de Hunson: NiceLands e IcyLands (Kickstarter, 2026-11-06); a divisão exata não foi publicada. Doubles de 2016: ficha parcial. Enchiridion Battle Box: removido (é uma caixa de guardar cartas, não um baralho).")
a("3. **Doubles Deluxe**: a página diz 164 cartas, o manual imprime 4 listas de 40 (160); usei as listas do manual.")
a("4. **Regra de custo 0**: o manual do CP7 (2025) exige 1 terreno do tipo para cartas de custo 0; os manuais de 2014, da Ultimate Collection e do Doubles dizem que não. O jogo segue a regra antiga (`Game::meetsReq`, uma linha para mudar).")
a("5. **Leituras minhas**: onde o texto impresso é ambíguo, cada autor de grupo escolheu a leitura mais literal e a registrou (carta, frase, decisão) em `research/script_interpretations.md`. Limites: Learning Center não copia o Floop das construções vizinhas; Burly Lumberjack só tem a construção da frente desenhada; Endearing Elephant e Cloud Tower não enxergam alvos escolhidos por `Pick` interno; a criatura travada pela Ice-olation Cell continua destacada como pronta.")
a("6. **Não verificado por uma pessoa**: tudo foi medido por testes, partidas de bot e cenas roteirizadas. Cliques reais em escolhas (Pick, Recusar, alvo de Teamwork), arrastar a carta Teamwork, Alt+Tab em tela cheia e hotseat com tela de privacidade durante uma escolha não foram feitos por alguém. Os textos de alguns Heróis (ex.: Marceline) aparecem em inglês na lista de composição (sem tradução no arquivo).")
a("7. **Revelação**: nenhuma carta executada faz olhada *privada* (o motor e a interface separam `Private`, testado na fila). No online todos os clientes recebem o estado completo, então o sigilo depende da interface de cada cliente.")
a("8. **Mesa em 3+ assentos**: as pilhas são compactas (margem do feltro, faixa inferior ou barra do adversário) porque as ilhas ocupam a mesa inteira e a face da criatura exige pelo menos 72×83 px.")
a("9. **Protocolo online 4**: a versão anterior (protocolo 3) é recusada pela nova, porque os estados deixaram de ser comparáveis. Todos os jogadores precisam da mesma pasta do jogo.\n")
a("## 7. Defeitos antigos corrigidos no caminho\n")
a("- `Game::useHero` lançava exceção com alvo inválido (o fuzz achou); agora ignora alvos que o Herói não pede.")
a("- `CardCatalog.cpp` descartava criaturas com DEF 0 impresso (Husker Knight); o Jake do duelo não carregava.")
a("- `ImageCache::encodePath` recodificava `%27`/`%21` e dava 404 em cartas com apóstrofo ou exclamação; isso também travava o pré-cache.")
a("- Fase 2, achado na integração: o motor de Burn só aplicava o dano do início do turno; o manual do CP7 (p.8, lido por mim) manda 1 de dano na hora ao colocar o marcador (em criatura ou jogador). Corrigido em `ScriptAccess::burn/burnPlayer` (o dano não vem de criatura nem de magia, para não disparar Flameingo Captain em laço) e 14 expectativas de teste ajustadas.\n")
a("## 8. Instalação e ZIP portátil\n")
a(r"- **Instalação do atalho** (`Jogar Card Wars` -> `C:\Users\avkj1\OneDrive\Desktop\Card Wars\CardWars.exe`): os backups feitos antes de cada atualização foram apagados a pedido, depois de conferir a instalação). Atualizados só `CardWars.exe`, `LEIA-ME.txt` e `data\decks.json` (hash igual ao da compilação). `config.json` (suas configurações) e as 10 partidas salvas em `data\partidas` não foram tocados. Foram copiados também os 1148 arquivos de arte que a instalação não tinha (só adicionados, nenhum sobrescrito; cerca de 500 MB, que o OneDrive vai sincronizar): antes disso, cartas dos Doubles e de vários baralhos apareciam sem imagem na primeira vez. O exe instalado foi rodado de lá, offline, em 1920x1080: cenas de duelo e de 2x2 com os Doubles, exit 0, com todas as imagens.")
a(r"- **ZIP**: `Card Wars.zip` na área de trabalho (640 MB, 1841 arquivos): exe, LEIA-ME e `data` com cartas, traduções, `decks.json`, fundos e o cache de artes (os 22 baralhos jogáveis, Landscapes e menu). Sem `config.json` e sem `partidas`. Testado depois de extrair em outra pasta: partida completa de interface offline de Jake (Doubles) × Charlie com `--seed 5` (turno 15, vencedor 1, hash `1258569893572172440`, o mesmo da partida rodada no projeto e do ZIP anterior: o desenho não muda a lógica). A execução gravou 1 registro de partida na pasta extraída (como qualquer partida).")
a("- Redistribuição: o repositório de imagens `itderrickh/CardWarsImages` não mostra licença e não foi usado. As artes do ZIP vêm do CDN do Card Dweeb (aviso de direitos: Cryptozoic, Frederator e Cartoon Network); a entrega é local, como pedido.\n")
out = root / "build/qa/entrega-20261119/relatorio.md"
out.write_text("\n".join(L), encoding="utf-8")
print("report written:", out, len(L), "blocks")
