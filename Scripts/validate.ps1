# Runs Unreal data validation over the project's assets (spec §10.4, §11.3): asset validators
# such as UAssetLicenseValidator (FR-133) plus the engine's own checks. Exits non-zero on failure.
# This script does not compile: run build.ps1 first.
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$editorCmd = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$logDir = Join-Path $RepoRoot 'Saved\Logs'
New-Item -ItemType Directory -Force $logDir | Out-Null
$logFile = Join-Path $logDir 'validate.log'

Write-Host "== Data validation (-run=DataValidation)"
$unrealArgs = @(
    "`"$UProject`"", '-run=DataValidation',
    "-abslog=`"$logFile`"",
    '-unattended', '-nosplash', '-nopause', '-nullrhi', '-nosound', '-NoLogTimes'
)
$stdout = Join-Path $logDir 'validate.stdout.txt'
$proc = Start-Process -FilePath $editorCmd -ArgumentList $unrealArgs -NoNewWindow -Wait -PassThru -RedirectStandardOutput $stdout

$log = if (Test-Path $logFile) { Get-Content $logFile } else { @() }
# Validation failures and their messages (asset paths + validator text).
$problems = $log | Where-Object { $_ -match 'LogContentValidation: (Error|Warning)|AssetCheck: (Error|Warning)|License record' }
$summary = $log | Where-Object { $_ -match 'LogContentValidation: Display: (Starting to validate|Validation)|Success - |error\(s\)' }
$summary | ForEach-Object { Write-Host "   $_" }
$problems | Select-Object -First 50 | ForEach-Object { Write-Host "   $_" -ForegroundColor Red }

$failed = ($proc.ExitCode -ne 0) -or ($log | Where-Object { $_ -match 'LogContentValidation: Error' })
if ($failed) {
    Write-Host "Validation FAILED (exit $($proc.ExitCode)). Log: $logFile" -ForegroundColor Red
    exit 1
}
Write-Host 'Validation passed.' -ForegroundColor Green
exit 0
