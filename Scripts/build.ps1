# Builds the editor target (Development, Win64). Exits non-zero on failure.
param(
    [string]$Target = 'AttiresDesireEditor',
    [string]$Configuration = 'Development'
)
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$buildBat = Join-Path $engine 'Engine\Build\BatchFiles\Build.bat'
Write-Host "Engine: $engine"
Write-Host "Building $Target $Configuration Win64..."

& $buildBat $Target Win64 $Configuration "-Project=$UProject" -WaitMutex -NoHotReloadFromIDE
$code = $LASTEXITCODE
if ($code -ne 0) { Write-Host "Build FAILED (exit $code)." -ForegroundColor Red; exit $code }
Write-Host 'Build succeeded.' -ForegroundColor Green
exit 0
