# Shared helpers for the Scripts/*.ps1 wrappers. Dot-source this file.
$ErrorActionPreference = 'Stop'

$script:RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$script:UProject = Join-Path $script:RepoRoot 'AttiresDesire.uproject'

function Test-EngineDir([string]$Dir) {
    return ($Dir -and (Test-Path (Join-Path $Dir 'Engine\Build\Build.version')))
}

# Finds the UE 5.8 install: UE_ROOT, then launcher registry/manifest, then default path (spec §11.3).
function Get-EngineRoot {
    if ($env:UE_ROOT) {
        if (Test-EngineDir $env:UE_ROOT) { return (Resolve-Path $env:UE_ROOT).Path }
        throw "UE_ROOT is set to '$env:UE_ROOT' but no engine was found there."
    }

    $reg = Get-ItemProperty -Path 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8' -Name InstalledDirectory -ErrorAction SilentlyContinue
    if ($reg -and (Test-EngineDir $reg.InstalledDirectory)) { return $reg.InstalledDirectory }

    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        $entry = (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -eq 'UE_5.8' } | Select-Object -First 1
        if ($entry -and (Test-EngineDir $entry.InstallLocation)) { return $entry.InstallLocation }
    }

    $default = Join-Path $env:ProgramFiles 'Epic Games\UE_5.8'
    if (Test-EngineDir $default) { return $default }

    throw 'Unreal Engine 5.8 not found. Set UE_ROOT to the engine install folder (the one that contains Engine\).'
}
