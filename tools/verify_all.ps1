# Final verification log: rebuilds the audit/simulation/network tools from the CURRENT sources and runs them, then appends the logs of the GUI runs
# (smoke_gui.ps1, online_gui.ps1) that the caller saved. Writes build\qa\<Out>\verificacao.txt.
#   powershell -File tools\verify_all.ps1 [-Out build\qa\entrega-20261119] [-Games 600] [-SmokeLog <file>] [-OnlineLog <file>]
param([string]$Out = "build\qa\entrega-20261119", [int]$Games = 600, [string]$SmokeLog = "", [string]$OnlineLog = "")
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ray = "third_party\raylib_dl\raylib-5.5_win64_mingw-w64"
$core = @('src\Ability.cpp', 'src\CardCatalog.cpp', 'src\DeckBuilder.cpp', 'src\DeckLibrary.cpp', 'src\Game.cpp', 'src\GameScripts.cpp', 'src\Bot.cpp', 'src\Decisions.cpp', 'src\LearnedPolicy.cpp', 'src\StrongBot.cpp', 'src\BotLevels.cpp', 'src\ValueNet.cpp', 'src\Priority.cpp',
          'src\Command.cpp', 'src\Settings.cpp', 'src\CardScripts.cpp') + (Get-ChildItem src\scripts\*.cpp | ForEach-Object { "src\scripts\$($_.Name)" })
$net = @('src\Net.cpp', 'src\Online.cpp', 'src\HttpClient.cpp', 'src\CatalogLoader.cpp', 'src\ImageCache.cpp')
$flags = @('-std=c++20', '-O2', '-Isrc', '-Ithird_party', "-I$ray\include")
$libs = @("-L$ray\lib", '-lraylib', '-lopengl32', '-lgdi32', '-lwinmm', '-lwinhttp', '-lws2_32', '-liphlpapi', '-static', '-pthread')
$log = Join-Path $Out "verificacao.txt"
New-Item -ItemType Directory -Force $Out | Out-Null
function Build([string]$tool, [string[]]$extra, [string[]]$more = @()) { & g++ @flags @core @extra "tools\$tool.cpp" -o "build\$tool.exe" @more 2>&1 | Where-Object { $_ -match 'error' } | Select-Object -First 5; if ($LASTEXITCODE -ne 0) { throw "build $tool failed" } }
Build 'deckstate' @()
Build 'simulate' @()
Build 'unsupported' @()
Build 'nettest' $net $libs
Build 'cachecheck' $net $libs
"Verificação final, $(Get-Date -Format s)`n" | Set-Content $log -Encoding UTF8
function Section([string]$title, [scriptblock]$body) { "== $title" | Add-Content $log -Encoding UTF8; & $body 2>&1 | ForEach-Object { "$_" } | Add-Content $log -Encoding UTF8; "" | Add-Content $log -Encoding UTF8 }
Section 'cw_tests (build.bat)' { & build\cw_tests.exe | Select-Object -Last 3 }
Section 'deckstate' { & build\deckstate.exe build\data }
Section 'unsupported (cartas sem regra no catalogo inteiro)' { & build\unsupported.exe build\data 2>$null | ForEach-Object { ($_ -split "`t")[0..3] -join ' ' } }
Section "simulate build\data $Games fuzz" { & build\simulate.exe build\data $Games fuzz; "exit $LASTEXITCODE" }
Section 'nettest build\data 2' { & build\nettest.exe build\data 2 }
Section 'cachecheck (artes offline dos baralhos jogaveis)' { & build\cachecheck.exe build\data }
if ($SmokeLog -ne "" -and (Test-Path $SmokeLog)) { Section 'smoke_gui.ps1 (uma partida completa pela interface por baralho)' { Get-Content $SmokeLog } }
if ($OnlineLog -ne "" -and (Test-Path $OnlineLog)) { Section 'online_gui.ps1 (processos reais da interface por 127.0.0.1)' { Get-Content $OnlineLog } }
Write-Output "wrote $log"
