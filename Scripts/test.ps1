# Runs Unreal automation tests (AttiresDesire.*), then edge function and SQL/RLS tests.
# Default pass is headless (-nullrhi) and excludes AttiresDesire.Render.*.
# -Render additionally runs AttiresDesire.Render.* with a real RHI (needs a GPU).
# The headless pass uses the shipped game's allocator (-binnedmalloc3) so the swap-leak test (NFR-006) can assert process memory;
# the editor's default allocator (mimalloc) keeps freed Mutable memory (D18).
# -Filter runs only the given test path(s) (e.g. AttiresDesire.Core.Smoke) in the headless pass.
# This script does not compile: run build.ps1 first.
param(
    [switch]$Render,
    [string]$Filter = ''
)
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$editorCmd = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$reportRoot = Join-Path $RepoRoot 'Saved\TestReports'

# Non-render test groups (CLAUDE.md §8: test names start with AttiresDesire.<Module>.)
$headlessGroups = @('Core', 'Character', 'Backend', 'Game', 'UI', 'Editor') | ForEach-Object { "AttiresDesire.$_" }

function Invoke-UnrealTests([string]$Name, [string]$Tests, [string[]]$ExtraArgs, [bool]$AllowEmpty) {
    $reportDir = Join-Path $reportRoot $Name
    if (Test-Path $reportDir) { Remove-Item $reportDir -Recurse -Force }
    $logFile = Join-Path $reportRoot "$Name.log"
    Write-Host "== Unreal automation ($Name): $Tests"

    $unrealArgs = @(
        "`"$UProject`"",
        "-ExecCmds=`"Automation RunTests $Tests`"",
        '-TestExit="Automation Test Queue Empty"',
        "-ReportExportPath=`"$reportDir`"",
        "-abslog=`"$logFile`"",
        '-unattended', '-nosplash', '-nopause', '-nosound', '-NoLogTimes'
    ) + $ExtraArgs
    $proc = Start-Process -FilePath $editorCmd -ArgumentList $unrealArgs -NoNewWindow -Wait -PassThru

    $index = Join-Path $reportDir 'index.json'
    if (-not (Test-Path $index)) {
        if ($AllowEmpty -and $proc.ExitCode -eq 0) { Write-Host "   no tests found for $Tests, skipped."; return $true }
        Write-Host "   no test report written (editor exit $($proc.ExitCode)). Log: $logFile" -ForegroundColor Red
        return $false
    }

    $report = [System.IO.File]::ReadAllText($index) | ConvertFrom-Json
    $total = $report.succeeded + $report.succeededWithWarnings + $report.failed + $report.notRun
    Write-Host ('   succeeded {0}, with warnings {1}, failed {2}, not run {3}' -f `
        $report.succeeded, $report.succeededWithWarnings, $report.failed, $report.notRun)
    foreach ($t in $report.tests) {
        if ($t.state -ne 'Success') {
            Write-Host "   [$($t.state)] $($t.fullTestPath)" -ForegroundColor Red
            foreach ($e in $t.entries) {
                if ($e.event.type -eq 'Error') { Write-Host "      $($e.event.message)" }
            }
        }
    }
    if ($total -eq 0 -and -not $AllowEmpty) {
        Write-Host "   0 tests ran for $Tests. Log: $logFile" -ForegroundColor Red
        return $false
    }
    return ($report.failed -eq 0 -and $report.notRun -eq 0 -and $proc.ExitCode -eq 0)
}

New-Item -ItemType Directory -Force $reportRoot | Out-Null
$ok = $true

$tests = if ($Filter) { $Filter } else { $headlessGroups -join '+' }
if (-not (Invoke-UnrealTests 'Headless' $tests @('-nullrhi', '-binnedmalloc3') $false)) { $ok = $false }

if ($Render) {
    if (-not (Invoke-UnrealTests 'Render' 'AttiresDesire.Render' @() $true)) { $ok = $false }
}

# Edge function tests (Deno) and SQL/RLS tests run once the backend exists (no backend in M0/M1).
$functionsDir = Join-Path $RepoRoot 'Backend\supabase\functions'
if (Test-Path $functionsDir) {
    if (Get-Command deno -ErrorAction SilentlyContinue) {
        Write-Host '== Edge function tests (deno test)'
        Push-Location $functionsDir
        try {
            deno test --allow-read --allow-env
            if ($LASTEXITCODE -ne 0) { $ok = $false }
        } finally { Pop-Location }
    } else {
        Write-Host '== Edge function tests: FAILED, deno is not installed.' -ForegroundColor Red
        $ok = $false
    }
} else {
    Write-Host '== Edge function tests: SKIPPED (no Backend/supabase/functions yet).' -ForegroundColor Yellow
}
Write-Host '== SQL/RLS tests: SKIPPED (no local Supabase backend yet).' -ForegroundColor Yellow

if (-not $ok) { Write-Host 'Tests FAILED.' -ForegroundColor Red; exit 1 }
Write-Host 'All tests passed.' -ForegroundColor Green
exit 0
