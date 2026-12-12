# Performance run on L_PerfTest (spec §7.6): starts the game (uncooked, -game) at 1920x1080 with
# -perftest; APerfTestDirector loads the character, records with the CSV profiler, runs the item swaps
# and slider sweeps, checks the spec §7 budgets and exits 0 (pass) / 1 (budget exceeded).
#   -LookBench   also cycle the toon look variants (ad.Look.Bench, spec §6.1) and save screenshots
#   -Forward     run with forward shading (needed for MSAA; first start compiles shaders for a while)
#   -Backend LeaderPose   run the item swaps with the fallback backend instead of Mutable (D18 comparisons)
#   -ExtraArgs   additional command line arguments for the game (experiments: -ansimalloc, -ExecCmds="mutable.EnableCaches 0", ...)
#   -EditorAllocator   keep the editor binary's default allocator (mimalloc) instead of the shipped game's Binned3; the memory check then
#                fails by design (mimalloc keeps ~40 MB per Mutable update, D18/NFR-006)
#   -Llm         record Low Level Memory Tracker tags into the CSV (memory investigations, NFR-006)
# Results: Saved/Perf/perf_result.md + .json, CSV in Saved/Profiling/CSV/, look sheets in Saved/Look/.
# This script does not compile: run build.ps1 first. Close the editor: both would fight over the DDC.
param(
    [switch]$LookBench,
    [switch]$Forward,
    [switch]$EditorAllocator,
    [switch]$Llm,
    [ValidateSet('Mutable', 'LeaderPose')][string]$Backend = 'Mutable',
    [int]$ResX = 1920,
    [int]$ResY = 1080,
    [int]$TimeoutMinutes = 30,
    [string[]]$ExtraArgs = @()
)
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$editor = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor.exe'
$perfDir = Join-Path $RepoRoot 'Saved\Perf'
$logDir = Join-Path $RepoRoot 'Saved\Logs'
New-Item -ItemType Directory -Force $perfDir, $logDir | Out-Null
Remove-Item (Join-Path $perfDir 'perf_result.*') -ErrorAction SilentlyContinue
$logFile = Join-Path $logDir 'perf.log'

$gameArgs = @(
    "`"$UProject`"", '/Game/AttiresDesire/Maps/L_PerfTest', '-game', '-windowed', "-ResX=$ResX", "-ResY=$ResY",
    '-perftest', '-unattended', '-nosound', '-nosplash', "-abslog=`"$logFile`""
)
if ($LookBench) { $gameArgs += '-lookbench' }
if ($Forward) { $gameArgs += '-ini:Engine:[/Script/Engine.RendererSettings]:r.ForwardShading=True' }
if ($Llm) { $gameArgs += @('-llm', '-llmcsv') }
if (-not $EditorAllocator) { $gameArgs += '-binnedmalloc3' } # the cooked game's allocator (Win64 default); mimalloc (editor default) hoards memory
if ($ExtraArgs) { $gameArgs += $ExtraArgs }
if ($Backend -ne 'Mutable') { $gameArgs += "-perfbackend=$Backend" }

Write-Host "== Perf run (L_PerfTest, ${ResX}x${ResY}$(if ($Forward) { ', forward shading' })$(if ($LookBench) { ', look bench' }))"
$proc = Start-Process -FilePath $editor -ArgumentList $gameArgs -PassThru
if (-not $proc.WaitForExit($TimeoutMinutes * 60 * 1000)) {
    Stop-Process -Id $proc.Id -Force
    Write-Host "Perf run timed out after $TimeoutMinutes min. Log: $logFile" -ForegroundColor Red
    exit 2
}

$result = Join-Path $perfDir 'perf_result.md'
if (-not (Test-Path $result)) {
    Write-Host "No result written (exit $($proc.ExitCode)). Log: $logFile" -ForegroundColor Red
    exit 2
}
Get-Content $result | ForEach-Object { Write-Host "   $_" }
$csv = Get-ChildItem (Join-Path $RepoRoot 'Saved\Profiling\CSV') -Filter *.csv -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
if ($csv) { Write-Host "   CSV profile: $($csv.FullName)" }
$json = Get-Content (Join-Path $perfDir 'perf_result.json') -Raw | ConvertFrom-Json
if ($json.pass) { Write-Host 'Perf run passed.' -ForegroundColor Green; exit 0 }
Write-Host "Perf run FAILED ($($json.failures) budget(s) exceeded)." -ForegroundColor Red
exit 1
