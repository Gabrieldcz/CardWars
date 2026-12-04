# Staged matches for screenshots, played by the real build\CardWars.exe (offline, fixed seed, no match records are written).
#   powershell -File tools\run_scenes.ps1 [-Out build\qa\entrega] [-Exe build\CardWars.exe]
# Every shot is a real frame of the game window, not a mock-up. Scenes live in src\gui_main.cpp (startScene / sceneUpdate).
param(
    [string]$Out = "build\qa\entrega-20261119",
    [string]$Exe = "build\CardWars.exe"
)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
New-Item -ItemType Directory -Force $Out | Out-Null

function Run-Scene([string]$Scene, [string]$Format, [string]$Res, [string]$Tag, [string]$Table = 'cabana', [string[]]$Extra = @()) {
    $dir = Join-Path $Out $Tag
    New-Item -ItemType Directory -Force $dir | Out-Null
    $p = Start-Process -FilePath $Exe -ArgumentList (@('--selftest', $dir, '--scene', $Scene, '--format', $Format, '--offline', '--res', $Res, '--table', $Table) + $Extra) -PassThru
    if (-not $p.WaitForExit(180000)) { $p.Kill(); Write-Output "$Tag TIMEOUT"; return }
    Write-Output ("{0,-28} exit {1}  {2} file(s)" -f $Tag, $p.ExitCode, (Get-ChildItem $dir -Filter *.png).Count)
}

Run-Scene duel 1x1 960x540 duel-960x540
Run-Scene duel 1x1 1280x720 duel-1280x720
Run-Scene reveal 1x1 960x540 reveal-960x540
Run-Scene reveal 1x1 1280x720 reveal-1280x720
Run-Scene reveal 1x1 960x540 reveal-noanim-960x540 cabana @('--noanim')
Run-Scene doubles 2x2 960x540 doubles-teamwork-960x540
Run-Scene doubles 2x2 1280x720 doubles-teamwork-1280x720
Run-Scene full 2x2 960x540 full2x2-960x540
Run-Scene full 2x2 1280x720 full2x2-1280x720
Run-Scene duel 1x1x1 960x540 piles-1x1x1-960x540
Run-Scene duel 1x1x1x1 960x540 piles-1x1x1x1-960x540
Run-Scene empty 1x1 960x540 table-empty-new-960x540
Run-Scene empty 1x1 960x540 table-empty-legacy-960x540 legacy
Run-Scene empty 2x2 960x540 table-empty2x2-new-960x540
Run-Scene empty 2x2 960x540 table-empty2x2-legacy-960x540 legacy
Run-Scene duel 1x1 960x540 table-duel-legacy-960x540 legacy
Run-Scene full 2x2 960x540 table-full2x2-legacy-960x540 legacy
Run-Scene selector 1x1 960x540 selector-960x540
Run-Scene selector 1x1 1280x720 selector-1280x720
