# Real GUI processes that play an online match over 127.0.0.1 (host + guests, offline art, fixed seed) and compare what each one ends with.
#   powershell -File tools\online_gui.ps1 [-Exe build\CardWars.exe] [-Out build\qa\entrega-20261119]
# 1x1: Flame Princess (host) vs Fern. 2x2: the four Doubles decks, one per seat. Every process writes selftest_result.txt (turn, winner, state hash).
param([string]$Exe = "build\CardWars.exe", [string]$Out = "build\qa\entrega-20261119")
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$decks = (Get-Content build\data\decks.json -Raw -Encoding UTF8 | ConvertFrom-Json).decks
function Deck-Index([string]$id) { for ($i = 0; $i -lt $decks.Count; $i++) { if ($decks[$i].id -eq $id) { return $i } } throw "deck $id not found" }

function Run-Online([string]$Tag, [string]$Format, [string[]]$DeckIds) {
    $base = Join-Path $Out $Tag
    if (Test-Path $base) { Remove-Item -Recurse -Force $base }
    $procs = @()
    $names = @('host', 'g1', 'g2', 'g3')
    for ($k = 0; $k -lt $DeckIds.Count; $k++) {
        $dir = Join-Path $base $names[$k]
        New-Item -ItemType Directory -Force $dir | Out-Null
        $idx = Deck-Index $DeckIds[$k]
        if ($k -eq 0) { $a = @('--selftest', $dir, '--online', 'host', '--format', $Format, '--offline', '--res', '960x540', '--decks', "$idx,$idx", '--seed', '5') }
        else { $a = @('--selftest', $dir, '--online', 'join', '127.0.0.1', '--name', ("Amigo" + $k), '--offline', '--res', '960x540', '--decks', "$idx,$idx", '--seed', '5') }
        $procs += Start-Process -FilePath $Exe -ArgumentList $a -PassThru
        if ($k -eq 0) { Start-Sleep -Seconds 12 }   # the host opens its room first
    }
    $ok = $true
    foreach ($p in $procs) { if (-not $p.WaitForExit(420000)) { $p.Kill(); $ok = $false } }
    $results = @()
    foreach ($n in $names[0..($DeckIds.Count - 1)]) {
        $f = Join-Path (Join-Path $base $n) 'selftest_result.txt'
        $results += (Get-Content $f -ErrorAction SilentlyContinue | Select-Object -First 1)
    }
    $results | ForEach-Object { Write-Output "$Tag : $_" }
    $keys = @($results | ForEach-Object { if ($_ -match 'finished turn (\d+) winner (\d+) hash (\d+)') { "$($Matches[1])/$($Matches[2])/$($Matches[3])" } else { 'none' } } | Sort-Object -Unique)
    if ($ok -and $keys.Count -eq 1 -and $keys[0] -ne 'none') { Write-Output "$Tag : SAME turn/winner/hash on every process: $($keys[0])" } else { Write-Output "$Tag : MISMATCH or failure ($($keys -join ' | '))" }
}

Run-Online 'online-1x1' '1x1' @('flame_princess', 'fern')
Run-Online 'online-2x2' '2x2' @('jake_doubles', 'grand_prix', 'charlie', 'moniker')
