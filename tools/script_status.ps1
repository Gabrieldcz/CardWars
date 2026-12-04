# What is still not executed for one group of decks: the cards of research\script_assignments.tsv that the engine still lists as unsupported,
# and the state of the decks of the group.
#   powershell -File tools\script_status.ps1 -Group FinnJake [-Tag FinnJake]
param([Parameter(Mandatory = $true)][string]$Group, [string]$Tag = "")
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
if ($Tag -eq "") { $Tag = $Group }
$dir = Join-Path $env:TEMP "cw-$Tag"
New-Item -ItemType Directory -Force $dir | Out-Null
$core = @('src\Ability.cpp', 'src\CardCatalog.cpp', 'src\DeckBuilder.cpp', 'src\DeckLibrary.cpp', 'src\Game.cpp', 'src\GameScripts.cpp', 'src\Bot.cpp', 'src\Decisions.cpp', 'src\LearnedPolicy.cpp', 'src\StrongBot.cpp', 'src\BotLevels.cpp', 'src\ValueNet.cpp', 'src\Priority.cpp',
          'src\Command.cpp', 'src\Settings.cpp', 'src\CardScripts.cpp') + (Get-ChildItem src\scripts\*.cpp | ForEach-Object { "src\scripts\$($_.Name)" })
$flags = @('-std=c++20', '-O1', '-Isrc', '-Ithird_party')
$log = & g++ @flags @core tools\unsupported.cpp -o "$dir\unsupported.exe" 2>&1
if ($LASTEXITCODE -ne 0) { $log | Where-Object { $_ -match 'error' } | Select-Object -First 15; Write-Output "COMPILE FAILED (maybe another group is mid-edit: retry in a minute)"; exit 1 }
$still = (& "$dir\unsupported.exe" build\data 2>$null) | ForEach-Object { ($_ -split "`t")[0] }
$rows = Get-Content research\script_assignments.tsv -Encoding UTF8 | Select-Object -Skip 1 | ForEach-Object { $f = $_ -split "`t"; [pscustomobject]@{ id = $f[0]; name = $f[1]; type = $f[2]; group = $f[3]; decks = $f[4]; text = $f[6] } }
$mine = $rows | Where-Object { $_.group -eq $Group }
$left = $mine | Where-Object { $still -contains $_.id }
Write-Output ("{0}: {1} cards assigned, {2} still not executed" -f $Group, @($mine).Count, @($left).Count)
$left | ForEach-Object { "  {0,5} {1,-9} {2}" -f $_.id, $_.type, $_.name }
$decks = ($mine | ForEach-Object { $_.decks -split ',' } | Sort-Object -Unique)
$core2 = $core + 'tools\deckstate.cpp'
$log = & g++ @flags @($core) tools\deckstate.cpp -o "$dir\deckstate.exe" 2>&1
if ($LASTEXITCODE -eq 0) { & "$dir\deckstate.exe" build\data | Where-Object { $line = $_; ($decks | Where-Object { $line -like "$_ *" }) } }
