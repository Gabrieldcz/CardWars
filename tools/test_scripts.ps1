# Builds the rules core + the whole test suite into a private folder and runs it (does not touch build\ or the GUI).
#   powershell -File tools\test_scripts.ps1 -Tag FinnJake [-Simulate 60]
# -Tag     a name for your private build (the exe goes to %TEMP%\cw-<Tag>\); use your group name so parallel builds do not collide.
# -Simulate N  also builds tools\simulate.cpp and plays N fuzz games (bot vs bot, official decks); needs the decks of your group to be playable.
param([string]$Tag = "default", [int]$Simulate = 0)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$dir = Join-Path $env:TEMP "cw-$Tag"
New-Item -ItemType Directory -Force $dir | Out-Null
$core = @('src\Ability.cpp', 'src\CardCatalog.cpp', 'src\DeckBuilder.cpp', 'src\DeckLibrary.cpp', 'src\Game.cpp', 'src\GameScripts.cpp', 'src\Bot.cpp', 'src\Decisions.cpp', 'src\LearnedPolicy.cpp', 'src\StrongBot.cpp', 'src\BotLevels.cpp', 'src\ValueNet.cpp', 'src\Priority.cpp',
          'src\Command.cpp', 'src\Settings.cpp', 'src\CardScripts.cpp') + (Get-ChildItem src\scripts\*.cpp | ForEach-Object { "src\scripts\$($_.Name)" })
$flags = @('-std=c++20', '-O1', '-Wall', '-Wextra', '-Isrc', '-Ithird_party')
$sw = [Diagnostics.Stopwatch]::StartNew()
$log = & g++ @flags @core tests\tests.cpp -o "$dir\tests.exe" 2>&1
$compileExit = $LASTEXITCODE
$errors = $log | Where-Object { $_ -match 'error' }
if ($errors) { $errors | Select-Object -First 25 }
if ($compileExit -ne 0) { Write-Output "COMPILE FAILED (exit $compileExit). If the errors are in a file you did not touch, another group may be mid-edit: wait a minute and retry."; exit 1 }
Write-Output ("compiled in {0} s" -f [int]$sw.Elapsed.TotalSeconds)
$res = & "$dir\tests.exe" 2>&1
$res | Where-Object { $_ -match 'FAIL|EXCEPTION|checks' } | Select-Object -First 40
$testExit = $LASTEXITCODE
Write-Output "tests exit: $testExit"
if ($Simulate -gt 0 -and $testExit -eq 0) {
    $out = & g++ @flags -O2 @core tools\simulate.cpp -o "$dir\simulate.exe" 2>&1
    if ($LASTEXITCODE -ne 0) { $out | Select-Object -First 10; exit 1 }
    & "$dir\simulate.exe" "$root\build\data" $Simulate fuzz 2>&1 | Select-Object -Last 4
}
exit $testExit
