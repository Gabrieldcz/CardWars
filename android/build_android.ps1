param(
    [string]$AndroidSdk = $env:ANDROID_SDK_ROOT,
    [string]$OutApk = (Join-Path (Split-Path -Parent $PSScriptRoot) 'build\CardWars-Android.apk')
)
$ErrorActionPreference = 'Stop'
if (-not $AndroidSdk) {
    $AndroidSdk = 'C:\Users\avkj1\.gemini\antigravity\brain\68f771a2-d89b-4124-80d2-847a5dc88463\scratch\android_sdk'
}
python (Join-Path $PSScriptRoot 'build_android.py') $AndroidSdk $OutApk
exit $LASTEXITCODE
