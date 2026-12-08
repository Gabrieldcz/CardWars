cmake_minimum_required(VERSION 3.24)
project(CardWarsProto LANGUAGES CXX)

# The playable game is built with build.bat (Windows) or build_linux.sh (Linux) using raylib 5.5.
# This file builds the portable rules core and its tests, and the standard CardWars GUI when -DRAYLIB_DIR=<raylib dir> is given.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# nlohmann/json 3.11.3 already ships in third_party/, so the build works offline.
# The download is only a fallback for a checkout without that folder.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlohmann/json.hpp)
  add_library(nlohmann_json INTERFACE)
  target_include_directories(nlohmann_json INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
  add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
else()
  include(FetchContent)
  FetchContent_Declare(
    json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  )
  FetchContent_MakeAvailable(json)
endif()

add_library(cw_core STATIC
  src/Ability.cpp
  src/Bot.cpp
  src/BotLevels.cpp
  src/Command.cpp
  src/CardCatalog.cpp
  src/CardPtLayout.cpp
  src/DeckBuilder.cpp
  src/DeckLibrary.cpp
  src/Game.cpp
  src/GameScripts.cpp
  src/CardScripts.cpp
  src/Decisions.cpp
  src/NeuralPolicy.cpp
  src/LearnedPolicy.cpp
  src/Settings.cpp
  src/PlayerStats.cpp
  src/Priority.cpp
  src/StrongBot.cpp
  src/ValueNet.cpp
  src/scripts/Groups.cpp
  src/scripts/FinnJake.cpp
  src/scripts/BmoLady.cpp
  src/scripts/IceKingMarceline.cpp
  src/scripts/LemongrabGunter.cpp
  src/scripts/FionnaCake.cpp
  src/scripts/FlameFern.cpp
  src/scripts/PeppermintMagicMan.cpp
  src/scripts/Doubles.cpp
  src/scripts/DoublesB.cpp
)
target_include_directories(cw_core PUBLIC src)
target_link_libraries(cw_core PUBLIC nlohmann_json::nlohmann_json)

add_executable(cw_tests tests/tests.cpp)
target_link_libraries(cw_tests PRIVATE cw_core)

add_executable(cw_simulate tools/simulate.cpp)
target_link_libraries(cw_simulate PRIVATE cw_core)

add_executable(cw_deckstate tools/deckstate.cpp)
target_link_libraries(cw_deckstate PRIVATE cw_core)

if(MSVC)
  foreach(t cw_core cw_tests cw_simulate cw_deckstate)
    target_compile_options(${t} PRIVATE /W4 /permissive- /utf-8)
  endforeach()
endif()

if(DEFINED RAYLIB_DIR)
  set(CW_GUI_SOURCES
    src/gui_main.cpp src/Net.cpp src/Online.cpp src/HttpClient.cpp src/CatalogLoader.cpp src/ImageCache.cpp
    src/PtCardPatcher.cpp src/PakVfs.cpp
    src/ui/Theme.cpp src/ui/CardRenderer.cpp src/ui/CardBack.cpp src/ui/Hud.cpp
    src/ui/RoundedCards.cpp src/ui/TableArt.cpp src/ui/Audio.cpp src/ui/WinWindow.cpp)
  if(WIN32)
    add_executable(CardWars WIN32 ${CW_GUI_SOURCES})
    target_link_libraries(CardWars PRIVATE cw_core raylib opengl32 gdi32 winmm winhttp ws2_32 iphlpapi)
  else()
    add_executable(CardWars ${CW_GUI_SOURCES})
    target_link_libraries(CardWars PRIVATE cw_core raylib m pthread dl rt)
  endif()
  target_include_directories(CardWars PRIVATE ${RAYLIB_DIR}/include)
  target_link_directories(CardWars PRIVATE ${RAYLIB_DIR}/lib)
endif()

enable_testing()
add_test(NAME cw_tests COMMAND cw_tests)
