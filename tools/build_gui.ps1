# Fast development build of the windowed game: engine objects (shared with tools\build_tools.ps1) and window code are compiled once, in parallel,
# into build\obj and build\obj_gui; only what changed (source or header) is compiled again. Writes build\CardWarsDev.exe (next to build\data) and,
# with -Auto, build\CardWarsAutoDev.exe. The official build (build.bat) is unchanged and remains the one that runs the whole test suite.
#   powershell -ExecutionPolicy Bypass -File tools\build_gui.ps1 [-Auto] [-Out build]
param([switch]$Auto, [string]$Out = 'build')
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ray = 'third_party\raylib_dl\raylib-5.5_win64_mingw-w64'
$objCore = Join-Path $root 'build\obj'
$objGui = Join-Path $root 'build\obj_gui'
New-Item -ItemType Directory -Force $objCore, $objGui, (Join-Path $root $Out) | Out-Null
$coreFlags = @('-std=c++20', '-O2', '-Isrc', '-Ithird_party', '-pthread')
$guiFlags = @('-std=c++20', '-O2', '-Wall', '-Wextra', '-Isrc', '-Ithird_party', "-I$ray\include", '-pthread')
$core = @('src\Ability.cpp', 'src\CardCatalog.cpp', 'src\DeckBuilder.cpp', 'src\DeckLibrary.cpp', 'src\Game.cpp', 'src\GameScripts.cpp', 'src\Bot.cpp', 'src\Decisions.cpp',
          'src\LearnedPolicy.cpp', 'src\StrongBot.cpp', 'src\BotLevels.cpp', 'src\ValueNet.cpp', 'src\Priority.cpp', 'src\Command.cpp', 'src\Settings.cpp', 'src\CardScripts.cpp') + (Get-ChildItem src\scripts\*.cpp | ForEach-Object { "src\scripts\$($_.Name)" })
$gui = @('src\Net.cpp', 'src\Online.cpp', 'src\HttpClient.cpp', 'src\CatalogLoader.cpp', 'src\ImageCache.cpp') + (Get-ChildItem src\ui\*.cpp | ForEach-Object { "src\ui\$($_.Name)" })
$newestHeader = (Get-ChildItem src -Recurse -Include *.hpp, *.inc | Measure-Object LastWriteTime -Maximum).Maximum
$jobs = @()
function Start-Compile([string]$source, [string]$object, [string[]]$flags) {
    $stale = -not (Test-Path $object) -or (Get-Item $object).LastWriteTime -lt (Get-Item $source).LastWriteTime -or (Get-Item $object).LastWriteTime -lt $newestHeader
    if (-not $stale) { return }
    while (@($script:jobs | Where-Object { -not $_.HasExited }).Count -ge 14) { Start-Sleep -Milliseconds 200 }
    $p = Start-Process -FilePath g++ -ArgumentList (@($flags) + @('-c', $source, '-o', $object)) -PassThru -WindowStyle Hidden -RedirectStandardError ($object + '.err')
    $null = $p.Handle   # keeps the process handle open so ExitCode is not lost when the process ends first
    $script:jobs += $p
}
foreach ($c in $core) { Start-Compile $c (Join-Path $objCore (($c -replace '[\\/]', '_') -replace '\.cpp$', '.o')) $coreFlags }
foreach ($c in $gui) { Start-Compile $c (Join-Path $objGui (($c -replace '[\\/]', '_') -replace '\.cpp$', '.o')) $guiFlags }
Start-Compile 'src\gui_main.cpp' (Join-Path $objGui 'gui_main.o') $guiFlags
if ($Auto) { Start-Compile 'src\gui_main.cpp' (Join-Path $objGui 'gui_main_auto.o') ($guiFlags + '-DCW_AUTOPILOT') }
foreach ($j in $jobs) { $j.WaitForExit() }
$failed = @($jobs | Where-Object { $_.ExitCode -ne 0 }).Count
if ($failed) {
    Get-ChildItem build\obj*\*.err -ErrorAction SilentlyContinue | Where-Object { $_.Length -gt 0 } | ForEach-Object { "--- $($_.Name)"; Get-Content $_.FullName -TotalCount 40 }
    Write-Output "compile FAILED in $failed file(s)"
    exit 1
}
Get-ChildItem build\obj*\*.err -ErrorAction SilentlyContinue | Where-Object { $_.Length -eq 0 } | Remove-Item -ErrorAction SilentlyContinue
$libs = @("-L$ray\lib", '-lraylib', '-lopengl32', '-lgdi32', '-lwinmm', '-lwinhttp', '-lws2_32', '-liphlpapi', '-static', '-pthread', '-mwindows')
$objects = @(Get-ChildItem $objCore -Filter *.o | ForEach-Object { $_.FullName }) + @(Get-ChildItem $objGui -Filter *.o | Where-Object { $_.Name -notin @('gui_main.o', 'gui_main_auto.o') } | ForEach-Object { $_.FullName })
function Link-Exe([string]$mainObject, [string]$exe) {
    $target = Join-Path $Out $exe
    Remove-Item $target -ErrorAction SilentlyContinue
    & g++ -o $target (Join-Path $objGui $mainObject) @objects @libs 2>&1 | Where-Object { $_ -match 'error|undefined' } | Select-Object -First 10
    Write-Output ("{0}: {1}" -f $target, $(if (Test-Path $target) { 'ok' } else { 'FAILED' }))
}
Link-Exe 'gui_main.o' 'CardWarsDev.exe'
if ($Auto) { Link-Exe 'gui_main_auto.o' 'CardWarsAutoDev.exe' }
