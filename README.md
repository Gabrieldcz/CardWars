# Card Wars — jogo de cartas em português

Versão open source para PC e celular do jogo de cartas **Card Wars** (de Hora de Aventura), com regras completas, bot com três dificuldades, partida local para dois jogadores, Editor de Decks, Galeria e multiplayer online multiplataforma (**Windows ↔ Linux ↔ Android**) em `1x1`, `1x1x1`, `1x1x1x1` e `2x2` (Duplas).

> Projeto de fã, sem fins lucrativos e sem ligação com a Cartoon Network ou com a editora do jogo de cartas. Os nomes e as artes das cartas pertencem aos seus respectivos donos. Este repositório traz apenas o código-fonte (sob [licença MIT](LICENSE)); as artes compiladas ficam empacotadas apenas nos releases.

## Downloads prontos (Releases)

Baixe a versão pronta para jogar na aba [**Releases**](https://github.com/Gabrieldcz/CardWars/releases/latest):

| Plataforma | Arquivo | Como usar |
|---|---|---|
| **Windows (x64)** | `CardWars-Windows.rar` | Extraia a pasta e execute `CardWars.exe` |
| **Linux (x86_64)** | `CardWars-Linux-x86_64.tar.gz` | Extraia (`tar -xzf CardWars-Linux-x86_64.tar.gz`) e execute `./CardWars` |
| **Android (7.0+)** | `CardWars-Android-v1.7.apk` | Instale o APK no aparelho (`arm64-v8a` / `armeabi-v7a`) |

## O que tem

- **22 baralhos oficiais jogáveis**, cada um com seu Herói e seus 4 terrenos (originais, linha 2025 e Torneio em Duplas), além de Editor de Decks personalizados.
- **Mais de 380 cartas com regra programada** em `src/scripts/`, além de ATQ/DEF e mecânicas completas (Floop, Queimar, Gobble, Whump, congelar terreno, Trabalho em Equipe, etc.).
- **Bot em três dificuldades**, treinado com simulação (`tools/`).
- **Dois jogadores no mesmo dispositivo**, com tela de privacidade.
- **Online multiplataforma** (Windows, Linux e Android jogam juntos na mesma sala) via rede local, Radmin VPN ou ZeroTier (porta TCP `47777`).
- **Cartas em português ou em inglês**, prévia de luta, menu de pausa e configurações salvas.

Os controles e o passo a passo para jogar online estão em [`LEIA-ME.txt`](LEIA-ME.txt).

## Estrutura do código

- `src/` — motor do jogo, interface (raylib), rede e cartas programadas
- `tests/` — suíte com mais de 18.500 verificações de regras, cartas e layout
- `tools/` — simulador, treino do bot e empacotamento (`cw_pack`)
- `research/` — levantamento dos baralhos, palavras-chave e interpretações das cartas
- `android/` — ponte JNI, manifesto, ícone e script de build para Android
- `third_party/` — `nlohmann/json` e headers/bibliotecas auxiliares

## Como compilar e contribuir

Quer criar uma branch e fazer melhorias próprias? Leia o guia [`CONTRIBUTING.md`](CONTRIBUTING.md).

### Windows (MinGW g++ + raylib 5.5)
```bat
build.bat
```
Compila, executa os testes (`build\cw_tests.exe`) e gera `build\CardWars.exe`.

### Linux (`x86_64`)
```bash
./build_linux.sh
```
Veja os detalhes de dependências em [`LEIA-ME-LINUX.txt`](LEIA-ME-LINUX.txt).

### Android
```bash
python android/build_android.py
```

### CMake (núcleo + testes)
```bash
cmake -B build-cmake
cmake --build build-cmake -j
ctest --test-dir build-cmake --output-on-failure
```

Opções do executável: `--seed N`, `--res LxA`, `--offline`, `--precache`.

## Licença

O código-fonte deste repositório está disponível sob a [Licença MIT](LICENSE).
