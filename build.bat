@echo off
rem Builds CardWars.exe (graphical) and cw_tests.exe with MinGW g++ (WinLibs) and raylib 5.5.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set RAY=third_party\raylib_dl\raylib-5.5_win64_mingw-w64
set CORE=src\Ability.cpp src\CardCatalog.cpp src\CardPtLayout.cpp src\DeckBuilder.cpp src\DeckLibrary.cpp src\Game.cpp src\GameScripts.cpp src\Bot.cpp src\Decisions.cpp src\NeuralPolicy.cpp src\LearnedPolicy.cpp src\StrongBot.cpp src\BotLevels.cpp src\ValueNet.cpp src\Priority.cpp src\Command.cpp src\Settings.cpp src\PlayerStats.cpp src\CardScripts.cpp src\scripts\Groups.cpp src\scripts\FinnJake.cpp src\scripts\BmoLady.cpp src\scripts\IceKingMarceline.cpp src\scripts\LemongrabGunter.cpp src\scripts\FionnaCake.cpp src\scripts\FlameFern.cpp src\scripts\PeppermintMagicMan.cpp src\scripts\Doubles.cpp src\scripts\DoublesB.cpp
set NET=src\Net.cpp src\Online.cpp src\HttpClient.cpp src\CatalogLoader.cpp src\ImageCache.cpp src\PtCardPatcher.cpp src\PakVfs.cpp
set UI=src\ui\Theme.cpp src\ui\CardRenderer.cpp src\ui\CardBack.cpp src\ui\Hud.cpp src\ui\RoundedCards.cpp src\ui\TableArt.cpp src\ui\Audio.cpp src\ui\WinWindow.cpp
set FLAGS=-std=c++20 -O2 -Wall -Wextra -Isrc -Ithird_party -I%RAY%\include

g++ %FLAGS% %CORE% tests\tests.cpp -o build\cw_tests.exe || exit /b 1
build\cw_tests.exe || exit /b 1
windres assets\app_icon.rc -O coff -o build\app_icon.res || exit /b 1
g++ %FLAGS% %CORE% %NET% %UI% src\gui_main.cpp build\app_icon.res -L%RAY%\lib -lraylib -lopengl32 -lgdi32 -lwinmm -lwinhttp -lws2_32 -liphlpapi -static -pthread -mwindows -s -o build\CardWars.exe || exit /b 1
g++ -std=c++20 -O3 -Wall -Wextra -Isrc -Ithird_party -I%RAY%\include -DCW_AUTOPILOT %CORE% %NET% %UI% src\PilotTrainer.cpp src\gui_main.cpp build\app_icon.res -L%RAY%\lib -lraylib -lopengl32 -lgdi32 -lwinmm -lwinhttp -lws2_32 -liphlpapi -static -pthread -mwindows -s -o build\CardWarsAuto.exe || exit /b 1
g++ -std=c++20 -O2 -Wall -Wextra -Isrc src\PakVfs.cpp tools\cw_pack.cpp -o build\cw_pack.exe || exit /b 1
echo Built build\CardWars.exe, build\CardWarsAuto.exe and build\cw_pack.exe
