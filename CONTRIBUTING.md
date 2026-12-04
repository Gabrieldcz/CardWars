# Contribuindo com o Card Wars

Obrigado por querer melhorar o projeto! Qualquer pessoa pode fazer um fork, criar uma branch e enviar melhorias via Pull Request.

## Como criar sua branch e enviar mudanças

1. Faça um **Fork** deste repositório no GitHub.
2. Clone o seu fork localmente:
   ```bash
   git clone https://github.com/SEU_USUARIO/CardWars.git
   cd CardWars
   ```
3. Crie uma branch para a sua alteração:
   ```bash
   git checkout -b feat/minha-melhoria
   ```
4. Faça suas alterações e rode os testes antes de abrir o Pull Request.
5. Envie a branch e abra um Pull Request para `main`:
   ```bash
   git push -u origin feat/minha-melhoria
   ```

## Como compilar e rodar os testes

### Windows (MinGW g++ + raylib 5.5)
```bat
build.bat
```
Compila e executa toda a suíte em `build\cw_tests.exe` e gera `build\CardWars.exe`.

### CMake (Windows / Linux — núcleo e testes)
```bash
cmake -B build-cmake
cmake --build build-cmake -j
ctest --test-dir build-cmake --output-on-failure
```
Para compilar também o cliente gráfico via CMake, passe `-DRAYLIB_DIR=/caminho/para/raylib`.

### Linux (`x86_64`)
```bash
./build_linux.sh
```
Veja instruções completas de dependências em [`LEIA-ME-LINUX.txt`](LEIA-ME-LINUX.txt).

### Android (`arm64-v8a` / `armeabi-v7a`)
```bash
python android/build_android.py
```

## Onde mexer no código

- **Regras do jogo e engine**: `src/Game.cpp`, `src/Game.hpp`, `src/Command.*`
- **Efeitos de cartas individuais**: `src/scripts/` (veja [`src/scripts/README.md`](src/scripts/README.md))
- **Interface, layout e temas**: `src/gui_main.cpp`, `src/Layout.hpp`, `src/ui/`
- **Multiplayer e protocolo**: `src/Net.*`, `src/Online.*` (mantenha compatibilidade entre Windows, Linux e Android)
- **Testes automatizados**: `tests/tests.cpp` e `tests/*.inc`

## Regras importantes para PRs

- Mantenha `cw_tests` passando 100% sem regressões.
- Não inclua artes protegidas por direitos autorais nem binários compilados (`build/`, `.exe`, `.apk`, `.pak`) nos commits.
- Se alterar mecânicas ou cartas, adicione ou atualize testes em `tests/`.
