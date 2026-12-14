# Exports ItemCatalog.json and Credits.json (spec §5.4, FR-134, FR-135) via the ItemCatalogExport commandlet.
# Usage: ./Scripts/export_catalog.ps1 [-Out <dir>]    (default: Build/Catalog). The editor must be closed. Run build.ps1 first.
param([string]$Out = '')
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$editorCmd = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$logDir = Join-Path $RepoRoot 'Saved\Logs'
New-Item -ItemType Directory -Force $logDir | Out-Null
$logFile = Join-Path $logDir 'export_catalog.log'

$unrealArgs = @("`"$UProject`"", '-run=ItemCatalogExport', "-abslog=`"$logFile`"", '-unattended', '-nosplash', '-nopause', '-nullrhi', '-nosound', '-NoLogTimes')
if ($Out) { $unrealArgs += "-Out=`"$((Resolve-Path -LiteralPath (New-Item -ItemType Directory -Force $Out)).Path)`"" }
$proc = Start-Process -FilePath $editorCmd -ArgumentList $unrealArgs -NoNewWindow -Wait -PassThru -RedirectStandardOutput (Join-Path $logDir 'export_catalog.stdout.txt')
$log = if (Test-Path $logFile) { Get-Content $logFile } else { @() }
$log | Where-Object { $_ -match 'ItemCatalogExport' } | ForEach-Object { Write-Host "   $_" }
if ($proc.ExitCode -ne 0) { Write-Host "Catalog export FAILED (exit $($proc.ExitCode)). Log: $logFile" -ForegroundColor Red; exit 1 }
Write-Host 'Catalog export done.' -ForegroundColor Green
exit 0
