#!/usr/bin/env bash
# Builds the standard CardWars graphical client (no autopilot), cw_tests and cw_pack on Linux x86_64.
# Requires: g++ or clang++ (C++20) and raylib 5.5 (pass RAYLIB_DIR=/path/to/raylib or install via pkg-config/system).
set -euo pipefail

cd "$(dirname "$0")"
mkdir -p build/linux

CXX="${CXX:-g++}"
RAY_CFLAGS=""
RAY_LDFLAGS=""

if [[ -n "${RAYLIB_DIR:-}" ]]; then
    RAY_CFLAGS="-I${RAYLIB_DIR}/include"
    if [[ -f "${RAYLIB_DIR}/lib/libraylib.a" ]]; then
        RAY_LDFLAGS="${RAYLIB_DIR}/lib/libraylib.a"
    else
        RAY_LDFLAGS="-L${RAYLIB_DIR}/lib -lraylib"
    fi
elif command -v pkg-config >/dev/null 2>&1 && pkg-config --exists raylib; then
    RAY_CFLAGS="$(pkg-config --cflags raylib)"
    RAY_LDFLAGS="$(pkg-config --libs raylib)"
else
    RAY_LDFLAGS="-lraylib"
fi

CORE=(
    src/Ability.cpp src/CardCatalog.cpp src/CardPtLayout.cpp src/DeckBuilder.cpp src/DeckLibrary.cpp
    src/Game.cpp src/GameScripts.cpp src/Bot.cpp src/Decisions.cpp src/NeuralPolicy.cpp
    src/LearnedPolicy.cpp src/StrongBot.cpp src/BotLevels.cpp src/ValueNet.cpp src/Priority.cpp
    src/Command.cpp src/Settings.cpp src/PlayerStats.cpp src/CardScripts.cpp
    src/scripts/Groups.cpp src/scripts/FinnJake.cpp src/scripts/BmoLady.cpp
    src/scripts/IceKingMarceline.cpp src/scripts/LemongrabGunter.cpp src/scripts/FionnaCake.cpp
    src/scripts/FlameFern.cpp src/scripts/PeppermintMagicMan.cpp
    src/scripts/Doubles.cpp src/scripts/DoublesB.cpp
)
NET=(
    src/Net.cpp src/Online.cpp src/HttpClient.cpp src/CatalogLoader.cpp
    src/ImageCache.cpp src/PtCardPatcher.cpp src/PakVfs.cpp
)
UI=(
    src/ui/Theme.cpp src/ui/CardRenderer.cpp src/ui/CardBack.cpp src/ui/Hud.cpp
    src/ui/RoundedCards.cpp src/ui/TableArt.cpp src/ui/Audio.cpp src/ui/WinWindow.cpp
)

FLAGS=(-std=c++20 -O2 -Wall -Wextra -Isrc -Ithird_party)

echo "[1/3] Building build/linux/cw_tests..."
"$CXX" "${FLAGS[@]}" "${CORE[@]}" tests/tests.cpp -pthread -o build/linux/cw_tests
./build/linux/cw_tests

echo "[2/3] Building build/linux/CardWars..."
# shellcheck disable=SC2086
"$CXX" "${FLAGS[@]}" $RAY_CFLAGS "${CORE[@]}" "${NET[@]}" "${UI[@]}" src/gui_main.cpp \
    $RAY_LDFLAGS -lm -lpthread -ldl -lrt -s -o build/linux/CardWars

echo "[3/3] Building build/linux/cw_pack..."
"$CXX" -std=c++20 -O2 -Wall -Wextra -Isrc src/PakVfs.cpp tools/cw_pack.cpp -pthread -o build/linux/cw_pack

chmod +x build/linux/CardWars build/linux/cw_tests build/linux/cw_pack
echo "Built build/linux/CardWars, build/linux/cw_tests and build/linux/cw_pack"
