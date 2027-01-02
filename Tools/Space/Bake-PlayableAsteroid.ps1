[CmdletBinding()]
param(
    [string]$Map = "/Game/Space/L_SolarSystemPrototype",
    [string]$ActorFilter = "",
    [switch]$NoSave,
    [string]$EngineRoot = "E:\UE_5.9\Engine"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$projectPath = Join-Path $repoRoot "NEXTGENONE.uproject"
$scriptPath = Join-Path $PSScriptRoot "Bake-PlayableAsteroid.py"
$editorCmd = Join-Path $EngineRoot "Binaries\Win64\UnrealEditor-Cmd.exe"
$logPath = Join-Path $repoRoot "Saved\Logs\BakePlayableAsteroid.log"

if (-not (Test-Path -LiteralPath $editorCmd -PathType Leaf)) {
    throw "UnrealEditor-Cmd.exe not found at $editorCmd"
}

if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
    Write-Warning "UnrealEditor is currently running. Close the editor before running offline bake so level/asset saves do not conflict."
}

$env:NG_ASTEROID_MAP = $Map
$env:NG_ASTEROID_ACTOR = $ActorFilter
$env:NG_ASTEROID_NO_SAVE = if ($NoSave) { "1" } else { "0" }

$args = @(
    $projectPath,
    "-run=pythonscript",
    "-script=$scriptPath",
    "-DDC=(ProjectPak,InstalledProjectPak,EnginePak=InstalledEnginePak,Local=InstalledLocal)",
    "-unattended",
    "-nop4",
    "-nosplash",
    "-stdout",
    "-FullStdOutLogOutput",
    "-abslog=$logPath"
)

Write-Host "[Bake-PlayableAsteroid] Running bake for $Map ..."
& $editorCmd @args
$exitCode = $LASTEXITCODE

if ($exitCode -ne 0) {
    throw "Asteroid bake failed with exit code $exitCode. See log: $logPath"
}

Write-Host "[Bake-PlayableAsteroid] Completed successfully. Log: $logPath"
