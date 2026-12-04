# One full bot-vs-bot match per playable deck, played by the real GUI build (offline, fixed seed), through the same selector indices
# that lobbies and saved preferences use. Writes build\qa\<Out>\smoke-gui.txt with one line per deck.
#   powershell -File tools\smoke_gui.ps1 [-Exe build\CardWars.exe] [-Out build\qa\entrega-20261119]
param([string]$Exe = "build\CardWars.exe", [string]$Out = "build\qa\entrega-20261119")
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$decks = (Get-Content build\data\decks.json -Raw -Encoding UTF8 | ConvertFrom-Json).decks
$audit = & "$root\build\deckstate.exe" "$root\build\data" 2>$null
$playable = @()
for ($i = 0; $i -lt $decks.Count; $i++) {
    $line = $audit | Where-Object { $_ -like ($decks[$i].id + ' *') } | Select-Object -First 1
    if ($line -cmatch 'Jog.vel') { $playable += $i }   # case-sensitive: "Ainda não jogável" must not count
}
New-Item -ItemType Directory -Force $Out | Out-Null
$report = Join-Path $Out "smoke-gui.txt"
"deck;index;opponent;result" | Set-Content $report -Encoding UTF8
for ($k = 0; $k -lt $playable.Count; $k++) {
    $a = $playable[$k]; $b = $playable[($k + 1) % $playable.Count]
    $dir = Join-Path $Out ("smoke\" + $decks[$a].id)
    New-Item -ItemType Directory -Force $dir | Out-Null
    $p = Start-Process -FilePath $Exe -ArgumentList @('--selftest', $dir, '--offline', '--res', '960x540', '--decks', "$a,$b", '--seed', '5') -PassThru
    if (-not $p.WaitForExit(240000)) { $p.Kill(); $res = 'TIMEOUT' } else {
        $r = Get-Content (Join-Path $dir 'selftest_result.txt') -ErrorAction SilentlyContinue | Select-Object -First 1
        $res = "exit $($p.ExitCode): $r"
    }
    "$($decks[$a].id);$a;$($decks[$b].id);$res" | Add-Content $report -Encoding UTF8
    Write-Output "$($decks[$a].id) vs $($decks[$b].id): $res"
}
