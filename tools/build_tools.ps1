# Builds the development tools (arena, gendata, trainpolicy, bench...) fast: the engine objects are compiled once, in parallel, into build\obj and only
# the ones whose source or headers changed are compiled again.
#   powershell -ExecutionPolicy Bypass -File tools\build_tools.ps1 [arena,gendata,trainpolicy,...]
param([string]$Tools = 'arena,gendata,trainpolicy')   # comma separated, e.g. -Tools arena,gendata,bench
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$obj = Join-Path $root 'build\obj'
New-Item -ItemType Directory -Force $obj | Out-Null
$flags = @('-std=c++20', '-O2', '-Isrc', '-Ithird_party', '-pthread')
$core = @('src\Ability.cpp', 'src\CardCatalog.cpp', 'src\DeckBuilder.cpp', 'src\DeckLibrary.cpp', 'src\Game.cpp', 'src\GameScripts.cpp', 'src\Bot.cpp', 'src\Decisions.cpp',
          'src\LearnedPolicy.cpp', 'src\StrongBot.cpp', 'src\BotLevels.cpp', 'src\ValueNet.cpp', 'src\Priority.cpp', 'src\Command.cpp', 'src\Settings.cpp', 'src\CardScripts.cpp') + (Get-ChildItem src\scripts\*.cpp | ForEach-Object { "src\scripts\$($_.Name)" })
$newestHeader = (Get-ChildItem src -Recurse -Include *.hpp, *.inc | Measure-Object LastWriteTime -Maximum).Maximum
$jobs = @()
foreach ($c in $core) {
    $o = Join-Path $obj (($c -replace '[\\/]', '_') -replace '\.cpp$', '.o')
    $stale = -not (Test-Path $o) -or (Get-Item $o).LastWriteTime -lt (Get-Item $c).LastWriteTime -or (Get-Item $o).LastWriteTime -lt $newestHeader
    if ($stale) {
        while (@($jobs | Where-Object { -not $_.HasExited }).Count -ge 14) { Start-Sleep -Milliseconds 200 }
        $jobs += Start-Process -FilePath g++ -ArgumentList (@($flags) + @('-c', $c, '-o', $o)) -PassThru -WindowStyle Hidden
    }
}
foreach ($j in $jobs) { $j.WaitForExit() }
$failed = @($jobs | Where-Object { $_.ExitCode -ne 0 }).Count
if ($failed) { Write-Output "compile FAILED in $failed file(s) - rerun this script on one file to see the error"; exit 1 }
$objects = Get-ChildItem $obj -Filter *.o | ForEach-Object { $_.FullName }
foreach ($t in ($Tools -split ',')) {
    $out = "build\$t.exe"
    Remove-Item $out -ErrorAction SilentlyContinue   # an old copy that is still running cannot be replaced: then the tool is reported as FAILED
    & g++ @flags -o $out "tools\$t.cpp" @objects 2>&1 | Where-Object { $_ -match 'error|undefined' } | Select-Object -First 8
    Write-Output ("{0}: {1}" -f $t, $(if (Test-Path $out) { 'ok' } else { 'FAILED' }))
}
