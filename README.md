# Card Wars — jogo de cartas em português

Versão para PC e celular do jogo de cartas **Card Wars** (de Hora de Aventura), com regras completas, bot com três dificuldades, partida local para dois jogadores e multiplayer online em 1x1, 1x1x1, 1x1x1x1 e 2x2 (Duplas).

> Projeto de fã, sem fins lucrativos e sem ligação com a Cartoon Network ou com a editora do jogo de cartas. Os nomes e as artes das cartas pertencem aos seus donos. Este repositório traz só o código; as artes não fazem parte dele.

## Plataformas

| Plataforma | Como gerar |
|---|---|
| Windows | `build.bat` (MinGW g++ + raylib 5.5) |
| Linux | `build_linux.sh` (veja `LEIA-ME-LINUX.txt`) |
| Android | `android/build_android.py` |

## O que tem

- 22 baralhos oficiais jogáveis, cada um com seu Herói e seus 4 terrenos (originais, linha 2025 e Torneio em Duplas).
- Mais de 380 cartas com a regra programada (`src/scripts/`), além de ATQ/DEF.
- Bot em três dificuldades, treinado com simulação (`tools/`).
- Dois jogadores no mesmo computador, com tela de privacidade.
- Online por rede local, Radmin VPN ou ZeroTier (porta TCP 47777).
- Cartas em português ou em inglês, arrastar e soltar, prévia de luta, menu de pausa e configurações salvas.

Os controles e o passo a passo para jogar online estão em [`LEIA-ME.txt`](LEIA-ME.txt).

## Estrutura

- `src/` — motor do jogo, interface (raylib) e cartas programadas
- `tests/` — testes das regras e das cartas
- `tools/` — simulador, treino do bot e ferramentas de dados
- `research/` — levantamento dos baralhos, palavras-chave e interpretações das cartas
- `android/` — empacotamento para Android
- `third_party/` — nlohmann/json e raylib

## Compilar no Windows

```
build.bat
```

Compila, roda os testes (`cw_tests.exe`) e gera `build\CardWars.exe`.

Opções do executável: `--seed N`, `--res LxA`, `--offline`, `--precache`.
