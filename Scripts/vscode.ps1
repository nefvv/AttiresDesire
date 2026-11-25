# Regenerates the VS Code workspace (AttiresDesire.code-workspace + .vscode/) via UnrealBuildTool.
# Both outputs are gitignored; run this after adding/removing source files or modules.
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$ubt = Join-Path $engine 'Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe'
Write-Host "Engine: $engine"

& $ubt -projectfiles "-project=$UProject" -game -VSCode -progress
$code = $LASTEXITCODE
if ($code -ne 0) { Write-Host "Project file generation FAILED (exit $code)." -ForegroundColor Red; exit $code }

# UBT also writes a ripgrep .ignore that hides Docs/ and Scripts/ from VS Code search (and agent greps).
# Replace it with one that only hides build output and binary content.
$ignore = @('/.git', '/.vscode', '/Binaries', '/Content', '/DerivedDataCache', '/Intermediate', '/Saved', '/Build')
Set-Content -Path (Join-Path $RepoRoot '.ignore') -Value $ignore -Encoding ascii
Write-Host "VS Code workspace: $(Join-Path $RepoRoot 'AttiresDesire.code-workspace')" -ForegroundColor Green
exit 0
