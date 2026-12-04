# Portable encrypted ZIP: the executable, the readme and data.pak (all cards, decks, translations and images encrypted).
# No loose JSONs or images are exposed.
param([string]$Out = (Join-Path ([Environment]::GetFolderPath('Desktop')) 'Card Wars.zip'))
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# Ensure data.pak is packed from current build\data
& ".\build\cw_pack.exe" "build\data" "build\data.pak"
if ($LASTEXITCODE -ne 0) { throw "Falha ao empacotar data.pak" }

$stage = Join-Path $env:TEMP ("cw-zip-" + [guid]::NewGuid().ToString("N"))
$folder = Join-Path $stage "Card Wars"
New-Item -ItemType Directory -Force $folder | Out-Null
Copy-Item build\CardWars.exe, build\data.pak, LEIA-ME.txt $folder
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
if (Test-Path $Out) { Remove-Item $Out -Force }
tar.exe -a -c -f $Out -C $stage "Card Wars"
$size = [math]::Round((Get-Item $Out).Length / 1MB)
Remove-Item -Recurse -Force $stage
Write-Output "wrote $Out ($size MB)"
