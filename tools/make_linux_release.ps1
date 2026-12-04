# Portable Linux x86_64 archive (standard CardWars only — NO CardWarsAuto):
# Card Wars/CardWars (0755), Card Wars/data.pak (0644), Card Wars/LEIA-ME.txt (0644).
param([string]$Out = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\Card Wars Linux.tar.gz'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$bin = Join-Path $root 'build\linux\CardWars'
$pak = Join-Path $root 'build\data.pak'
$readme = Join-Path $root 'LEIA-ME-LINUX.txt'

if (-not (Test-Path $bin)) { throw "Binario Linux nao encontrado em $bin" }
if (-not (Test-Path $pak)) {
    & ".\build\cw_pack.exe" "build\data" "build\data.pak"
    if ($LASTEXITCODE -ne 0) { throw "Falha ao empacotar data.pak" }
}
if (-not (Test-Path $readme)) { throw "LEIA-ME-LINUX.txt nao encontrado em $readme" }

New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null

$pyScript = @'
import os, sys, tarfile, time

out_path, bin_path, pak_path, readme_path = sys.argv[1:5]
now = int(time.time())

def add_dir(tf, arcname, mode=0o755):
    ti = tarfile.TarInfo(name=arcname)
    ti.type = tarfile.DIRTYPE
    ti.mode = mode
    ti.mtime = now
    ti.uid = 0
    ti.gid = 0
    ti.uname = ""
    ti.gname = ""
    tf.addfile(ti)

def add_file(tf, src, arcname, mode):
    st = os.stat(src)
    ti = tarfile.TarInfo(name=arcname)
    ti.type = tarfile.REGTYPE
    ti.size = st.st_size
    ti.mode = mode
    ti.mtime = int(st.st_mtime)
    ti.uid = 0
    ti.gid = 0
    ti.uname = ""
    ti.gname = ""
    with open(src, "rb") as f:
        tf.addfile(ti, f)

tmp_path = out_path + ".tmp"
with tarfile.open(tmp_path, "w:gz", compresslevel=1) as tf:
    add_dir(tf, "Card Wars", 0o755)
    add_file(tf, bin_path, "Card Wars/CardWars", 0o755)
    add_file(tf, pak_path, "Card Wars/data.pak", 0o644)
    add_file(tf, readme_path, "Card Wars/LEIA-ME.txt", 0o644)

if os.path.exists(out_path):
    os.remove(out_path)
os.replace(tmp_path, out_path)
size_mb = os.path.getsize(out_path) / (1024 * 1024)
print(f"wrote {out_path} ({size_mb:.1f} MB)")
'@

$pyScript | python - $Out $bin $pak $readme
if ($LASTEXITCODE -ne 0) { throw "Falha ao criar arquivo tar.gz Linux" }
