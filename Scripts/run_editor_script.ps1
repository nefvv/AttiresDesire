# Runs an Unreal Python editor script headless (-run=pythonscript) and prints its log lines and errors.
# Usage: ./Scripts/run_editor_script.ps1 Scripts/Editor/<script>.py
# Exits non-zero if the script raised or the commandlet failed. The editor must be closed (asset files are written).
param(
    [Parameter(Mandatory = $true)][string]$Script
)
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$editorCmd = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$scriptPath = (Resolve-Path $Script).Path
$name = [System.IO.Path]::GetFileNameWithoutExtension($scriptPath)
$logDir = Join-Path $RepoRoot 'Saved\Logs'
New-Item -ItemType Directory -Force $logDir | Out-Null
$logFile = Join-Path $logDir "$name.log"

Write-Host "== $name (headless)"
$unrealArgs = @(
    "`"$UProject`"", '-run=pythonscript', "-script=`"$scriptPath`"",
    "-abslog=`"$logFile`"", '-unattended', '-nosplash', '-nopause', '-nosound', '-NoLogTimes'
)
$proc = Start-Process -FilePath $editorCmd -ArgumentList $unrealArgs -NoNewWindow -Wait -PassThru `
    -RedirectStandardOutput (Join-Path $logDir "$name.stdout.txt")

$log = if (Test-Path $logFile) { Get-Content $logFile } else { @() }
$log | Where-Object { $_ -match "\[$name\]|LogPython: Error|LogMutable: (Error|Warning)|LogADEditor|Error: " } |
    Select-Object -Unique | ForEach-Object { Write-Host "   $_" }

$failed = ($proc.ExitCode -ne 0) -or ($log | Where-Object { $_ -match 'LogPython: Error|Python script executed with errors' })
if ($failed) { Write-Host "$name FAILED (exit $($proc.ExitCode)). Log: $logFile" -ForegroundColor Red; exit 1 }
Write-Host "$name done." -ForegroundColor Green
exit 0
