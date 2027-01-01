[CmdletBinding()]
param(
    [string]$EngineRoot = 'E:\UE_5.9',
    [string]$UseArchive,
    [switch]$Dedicated,
    [string]$ServerAddress,
    [ValidateRange(1,65535)][int]$Port = 7777,
    [string]$Destination,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$output = Join-Path $root 'Saved\LAN'
$version = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
if (!$ServerAddress) {
    $ips = @(foreach ($adapter in [Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces()) {
        if ($adapter.OperationalStatus -ne 'Up') { continue }
        $info = $adapter.GetIPProperties()
        if (!($info.GatewayAddresses | Where-Object { $_.Address.AddressFamily -eq 'InterNetwork' })) { continue }
        foreach ($ip in $info.UnicastAddresses) {
            if ($ip.Address.AddressFamily -eq 'InterNetwork' -and $ip.Address.ToString() -match '^(10\.|192\.168\.|172\.(1[6-9]|2[0-9]|3[01])\.)') {
                $ip.Address.ToString()
            }
        }
    })
    if ($ips.Count -ne 1) { throw "Specify -ServerAddress IPv4. LAN candidates: $($ips -join ', ')" }
    $ServerAddress = $ips[0]
}
if ([Uri]::CheckHostName($ServerAddress) -ne 'IPv4' -or $ServerAddress -notmatch '^([0-9]{1,3}\.){3}[0-9]{1,3}$') {
    throw 'Specify an IPv4 address with -ServerAddress'
}
if ($UseArchive) {
    $archive = (Get-Item -LiteralPath $UseArchive).FullName
} else {
    $archive = Join-Path $output $version
    $uat = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
    if (!(Test-Path -LiteralPath $uat -PathType Leaf)) { throw "Missing $uat. Specify -EngineRoot." }
    $engine = Get-Content -Raw -LiteralPath (Join-Path $EngineRoot 'Engine\Build\Build.version') | ConvertFrom-Json
    if ($engine.MajorVersion -ne 5 -or $engine.MinorVersion -ne 9) { throw 'UE 5.9 required.' }
    if ($Dedicated -and (Test-Path -LiteralPath (Join-Path $EngineRoot 'Engine\Build\InstalledBuild.txt'))) {
        foreach ($target in 'Client','Server') {
            if (!(Test-Path -LiteralPath (Join-Path $EngineRoot "Engine\Binaries\Win64\Unreal$target.target"))) {
                throw "No Win64 $target support. Specify -EngineRoot for UE 5.9 with Client and Server targets, or omit -Dedicated for Game."
            }
        }
    }
    $params = @('BuildCookRun', "-project=$root\NEXTGENONE.uproject", '-noP4','-unattended','-build','-cook',
        '-stage','-pak','-archive','-prereqs','-platform=Win64','-clientconfig=Development',
        '-map=/Game/Maps/Gameplay',"-archivedirectory=$archive",'-utf8output','-NoDebugInfo',
        '-AdditionalCookerOptions=-SkipZenStore -DDC=(ProjectPak,InstalledProjectPak,EnginePak=InstalledEnginePak,Local=InstalledLocal)')
    if ($Dedicated) {
        $params += @('-server','-client','-serverplatform=Win64','-serverconfig=Development')
    } else {
        $params += '-target=NEXTGENONE'
    }
    Write-Output "$uat $($params -join ' ')"
    if ($DryRun) { return }
    & $uat @params
    if ($LASTEXITCODE -ne 0) { throw "BuildCookRun failed ($LASTEXITCODE)" }
}
$client = Join-Path $archive 'Windows'
$packages = @{'Windows' = 'NEXTGENONE'}
if ($Dedicated) {
    $client = Join-Path $archive 'WindowsClient'
    $packages = @{'WindowsClient' = 'NEXTGENONEClient'; 'WindowsServer' = 'NEXTGENONEServer'}
}
foreach ($platform in $packages.Keys) {
    $folder = Join-Path $archive $platform
    $binary = Join-Path $folder "NEXTGENONE\Binaries\Win64\$($packages[$platform]).exe"
    $paks = Join-Path $folder 'NEXTGENONE\Content\Paks'
    if (!(Test-Path -LiteralPath $binary -PathType Leaf)) { throw "Missing $binary" }
    if (!(Get-ChildItem -LiteralPath $paks -Filter '*.pak' -File | Where-Object Length -gt 0)) { throw "No game pak in $paks" }
}
if ($DryRun) { Write-Output "Validated $archive"; return }
foreach ($platform in $packages.Keys) {
    $folder = Join-Path $archive $platform
    $manifest = [ordered]@{Version=$version; Target=$packages[$platform]; ServerAddress=$ServerAddress; Port=$Port}
    $manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $folder 'LAN.json') -Encoding UTF8
    $launchers = @('Start.ps1')
    if ($platform -ne 'WindowsServer') { $launchers += 'Play.bat' }
    if ($platform -ne 'WindowsClient') { $launchers += 'Host.bat' }
    foreach ($launcher in $launchers) {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $launcher) -Destination $folder -Force
    }
}
New-Item -ItemType Directory -Force -Path $output | Out-Null
$hostFolder = $client
if ($Dedicated) { $hostFolder = Join-Path $archive 'WindowsServer' }
@{Client=$client; Server=$hostFolder} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'latest.json') -Encoding UTF8
Write-Output "Host: $hostFolder\Host.bat  UDP ${ServerAddress}:$Port"
Write-Output "Client: $client\Play.bat"
$failed = @()
foreach ($path in ($Destination -split ';')) {
    if (!$path.Trim()) { continue }
    try {
        $drop = Join-Path (Get-Item -LiteralPath $path.Trim()).FullName 'NEXTGENONE-LAN'
        if ($drop.StartsWith("$client\", [StringComparison]::OrdinalIgnoreCase)) { throw 'Destination is inside the package.' }
        $release = Join-Path $drop $version
        & robocopy.exe $client $release /E /Z /R:2 /W:2 /XJ /NP /NFL /NDL /XD Saved
        if ($LASTEXITCODE -ge 8) { throw "robocopy exit code $LASTEXITCODE" }
        @('@echo off', ('call "%~dp0' + $version + '\Play.bat" %*'), 'exit /b %errorlevel%') |
            Set-Content -LiteralPath (Join-Path $drop 'PlayLatest.bat') -Encoding ASCII
        Write-Output "Ready: $drop\PlayLatest.bat"
    } catch {
        Write-Warning "$path - $_"
        $failed += $path
    }
}
if ($failed.Count) { throw "Delivery failed: $($failed -join ', ')" }
