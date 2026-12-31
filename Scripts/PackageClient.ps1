<#
.SYNOPSIS
    Creates a versioned Win64 playtest archive on the local development PC.
.EXAMPLE
    powershell -NoProfile -File Scripts/PackageClient.ps1 -EngineRoot E:\UE_5.9 -DryRun
.EXAMPLE
    powershell -NoProfile -File Scripts/PackageClient.ps1 -EngineRoot E:\UE_5.9
.NOTES
    Run from a saved, clean checkout with Unreal Editor closed. A packaged result
    is NOT a smoke-tested or approved release. Copy the complete archive to the
    target PC privately only after checking the manifest and performing a smoke
    launch. On SteamOS the Win64 executable is a Proton compatibility candidate,
    not a verified native Linux build; add it as a non-Steam game and enable a
    compatibility tool, then verify controls, DX12 translation and performance.
    Verify actual Steam lobby/integration separately. Keep the previous good archive.
    No deployment, network transfer or release publication is performed.
#>
[CmdletBinding()]
param(
    [string]$EngineRoot = 'E:\UE_5.9',
    [ValidateSet('Development', 'Shipping')][string]$Configuration = 'Development',
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$projectFile = Join-Path $projectRoot 'NEXTGENONE.uproject'
if (!(Test-Path -LiteralPath $projectFile -PathType Leaf)) {
    throw "Project not found: $projectFile"
}
if ($projectRoot -notmatch '^[A-Za-z]:\\' -or
    $projectRoot -eq [IO.Path]::GetPathRoot($projectRoot) -or
    ([IO.DriveInfo]::new([IO.Path]::GetPathRoot($projectRoot))).DriveType -ne [IO.DriveType]::Fixed) {
    throw 'Packaging requires a local project directory, not a drive root or UNC path.'
}

$root = [IO.Path]::GetFullPath($EngineRoot)
$uat = Join-Path $root 'Engine/Build/BatchFiles/RunUAT.bat'
$versionFile = Join-Path $root 'Engine/Build/Build.version'
if (!(Test-Path -LiteralPath $uat -PathType Leaf) -or
    !(Test-Path -LiteralPath $versionFile -PathType Leaf)) {
    throw "Invalid engine root: $root"
}
$engineVersion = Get-Content -LiteralPath $versionFile -Raw | ConvertFrom-Json
if ($engineVersion.MajorVersion -ne 5 -or $engineVersion.MinorVersion -ne 9) {
    throw "Expected UE 5.9, got $($engineVersion.MajorVersion).$($engineVersion.MinorVersion)"
}

function Get-GitText([string[]]$GitArgs) {
    $result = & git -C $projectRoot @GitArgs
    if ($LASTEXITCODE -ne 0) { throw "Git command failed: $($GitArgs -join ' ')" }
    return $result
}

$commit = [string](Get-GitText @('rev-parse', 'HEAD'))
if ($commit -notmatch '^[0-9a-f]{40,64}$') { throw 'Invalid Git commit.' }
$branch = [string](Get-GitText @('rev-parse', '--abbrev-ref', 'HEAD'))
$dirty = @(Get-GitText @('status', '--porcelain', '--untracked-files=normal'))
if ($dirty.Count -gt 0) {
    throw 'Working tree is dirty. Package a saved, clean checkout; do not reset user changes.'
}

$maps = @('/Game/Maps/Gameplay', '/Game/Space/L_SolarSystemPrototype')
foreach ($map in $maps) {
    $mapFile = Join-Path $projectRoot ('Content/' + $map.Substring(6) + '.umap')
    if (!(Test-Path -LiteralPath $mapFile -PathType Leaf)) { throw "Map missing: $map" }
    $stream = [IO.File]::OpenRead($mapFile)
    try {
        $prefix = New-Object byte[] 64
        $count = $stream.Read($prefix, 0, $prefix.Length)
        if ([Text.Encoding]::ASCII.GetString($prefix, 0, $count).StartsWith('version https://git-lfs.github.com/spec/v1')) {
            throw "Map is a Git LFS pointer: $map. Materialize LFS before packaging."
        }
    } finally { $stream.Dispose() }
}

# The output root is deliberately not configurable to avoid writing to a share
# or an existing build. Reject reparse points before creating any directories.
$savedRoot = Join-Path $projectRoot 'Saved'
$buildRoot = Join-Path $savedRoot 'PlaytestBuilds'
foreach ($directory in @($projectRoot, $savedRoot, $buildRoot)) {
    if (Test-Path -LiteralPath $directory) {
        $item = Get-Item -LiteralPath $directory -Force
        if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Unsafe package directory: $directory"
        }
    }
}
$stamp = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ')
$buildName = "$stamp-$($commit.Substring(0,12))-$Configuration-$([Guid]::NewGuid().ToString('N').Substring(0,8))"
$buildDir = Join-Path $buildRoot $buildName
$archiveDir = Join-Path $buildDir 'Archive'
$manifestFile = Join-Path $buildDir 'manifest.json'
$logFile = Join-Path $buildDir 'uat.log'
$uatArgs = @(
    'BuildCookRun', "-project=$projectFile", '-noP4',
    '-platform=Win64', "-clientconfig=$Configuration", '-build', '-cook', '-stage',
    '-pak', '-package', '-archive', "-map=$($maps -join '+')",
    "-archivedirectory=$archiveDir", '-unattended', '-utf8output'
)
if ($DryRun) {
    [PSCustomObject]@{
        status = 'DRY_RUN'; commit = $commit; branch = $branch
        dirty = $false; engine = "$($engineVersion.MajorVersion).$($engineVersion.MinorVersion).$($engineVersion.PatchVersion)"
        uat = $uat; arguments = $uatArgs; buildDirectory = $buildDir
    } | ConvertTo-Json -Depth 4
    return
}

if (Get-Process -Name 'UnrealEditor', 'UnrealEditor-Cmd', 'UnrealBuildTool', 'AutomationTool' -ErrorAction SilentlyContinue) {
    throw 'An Unreal editor or build process is running. Do not stop it from this script.'
}
if (Test-Path -LiteralPath $buildDir) { throw "Build directory already exists: $buildDir" }
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
New-Item -ItemType Directory -Path $buildDir -ErrorAction Stop | Out-Null

$started = [DateTime]::UtcNow
$timer = [Diagnostics.Stopwatch]::StartNew()
$manifest = [ordered]@{
    status = 'PACKAGING'
    commit = $commit
    branch = $branch
    dirty = $false
    dirtyEntries = @()
    configuration = $Configuration
    platform = 'Win64'
    engineVersion = "$($engineVersion.MajorVersion).$($engineVersion.MinorVersion).$($engineVersion.PatchVersion)"
    maps = $maps
    startUtc = $started.ToString('o')
    completedUtc = $null
    durationSeconds = $null
    uatExitCode = $null
    archiveDirectory = $archiveDir
    executable = $null
    executableSha256 = $null
    smokeTest = 'NOT_RUN'
    ownerPlaytest = 'NOT_RUN'
    error = $null
}
function Write-Manifest {
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestFile -Encoding UTF8
}
Write-Manifest
try {
    & $uat @uatArgs 2>&1 | Tee-Object -FilePath $logFile
    $manifest.uatExitCode = $LASTEXITCODE
    if ($manifest.uatExitCode -ne 0) {
        throw "UAT exited with code $($manifest.uatExitCode). See $logFile."
    }
    $endCommit = [string](Get-GitText @('rev-parse', 'HEAD'))
    $endDirty = @(Get-GitText @('status', '--porcelain', '--untracked-files=normal'))
    if ($endCommit -ne $commit -or $endDirty.Count -gt 0) {
        throw 'Checkout changed during packaging; do not use this archive.'
    }
    $exe = Join-Path $archiveDir 'Windows/NEXTGENONE.exe'
    if (!(Test-Path -LiteralPath $exe -PathType Leaf) -or (Get-Item -LiteralPath $exe).Length -le 0) {
        throw "Expected packaged launcher not found: $exe"
    }
    $manifest.executable = $exe
    $manifest.executableSha256 = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    $manifest.status = 'PACKAGED_NOT_SMOKE_TESTED'
} catch {
    $manifest.status = 'FAILED'
    $manifest.error = $_.Exception.Message
    throw
} finally {
    $timer.Stop()
    $manifest.completedUtc = [DateTime]::UtcNow.ToString('o')
    $manifest.durationSeconds = [Math]::Round($timer.Elapsed.TotalSeconds, 2)
    Write-Manifest
}
Write-Output "PACKAGED_NOT_SMOKE_TESTED: $manifestFile"
