# Starts the creator stage as a standalone game (uncooked, -game), e.g. to compare look variants
# outside PIE. -Forward switches the renderer to forward shading, which MSAA needs and which can't be
# changed at runtime (spec §6.1): then 'ad.Look.AA msaa' works. The first forward start compiles
# shaders for a while. Close the editor first.
param(
    [switch]$Forward,
    [string]$Map = '/Game/AttiresDesire/Maps/L_CreatorStage',
    [int]$ResX = 1920,
    [int]$ResY = 1080
)
. (Join-Path $PSScriptRoot 'common.ps1')

$engine = Get-EngineRoot
$editor = Join-Path $engine 'Engine\Binaries\Win64\UnrealEditor.exe'
$gameArgs = @("`"$UProject`"", $Map, '-game', '-windowed', "-ResX=$ResX", "-ResY=$ResY", '-log')
if ($Forward) { $gameArgs += '-ini:Engine:[/Script/Engine.RendererSettings]:r.ForwardShading=True' }
Write-Host "Starting $Map$(if ($Forward) { ' with forward shading' }) (console: ~ key)..."
Start-Process -FilePath $editor -ArgumentList $gameArgs | Out-Null
