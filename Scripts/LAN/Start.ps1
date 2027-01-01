[CmdletBinding()]
param(
    [switch]$Join,
    [switch]$Headless,
    [string]$ServerAddress,
    [ValidateRange(1,65535)][int]$Port,
    [ValidateRange(0,16)][int]$Clients = 0,
    [switch]$Smoke,
    [ValidateRange(5,600)][int]$TimeoutSeconds = 120,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
if ($Join -and ($Headless -or $Smoke)) { throw 'Use -Headless and -Smoke only on the host.' }
if ($Smoke) {
    $Headless = $true
    if (!$Clients) { $Clients = 2 }
}
if ($Join -and !$Clients) { $Clients = 1 }
$serverPath = $clientPath = $PSScriptRoot
if (!(Test-Path -LiteralPath (Join-Path $PSScriptRoot 'LAN.json'))) {
    $latest = Join-Path $PSScriptRoot '..\..\Saved\LAN\latest.json'
    if (!(Test-Path -LiteralPath $latest)) { throw 'Run BuildLAN.bat first.' }
    $release = Get-Content -Raw -LiteralPath $latest | ConvertFrom-Json
    $serverPath = $release.Server
    $clientPath = $release.Client
} elseif (!$Join -and $Clients -and (Split-Path $PSScriptRoot -Leaf) -eq 'WindowsServer') {
    $clientPath = Join-Path (Split-Path $PSScriptRoot -Parent) 'WindowsClient'
}
$base = if ($Join) { $clientPath } else { $serverPath }
$settings = Get-Content -Raw -LiteralPath (Join-Path $base 'LAN.json') | ConvertFrom-Json
if (!$Port) { $Port = $settings.Port }
if (!$ServerAddress) { $ServerAddress = $settings.ServerAddress }
if ([Uri]::CheckHostName($ServerAddress) -ne 'IPv4' -or $ServerAddress -notmatch '^([0-9]{1,3}\.){3}[0-9]{1,3}$') {
    throw 'Set -ServerAddress to the host IPv4 address.'
}
$logs = Join-Path $env:LOCALAPPDATA ("NEXTGENONE\LAN\" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$processes = [Collections.Generic.List[Diagnostics.Process]]::new()
function Start-GameProcess([string]$Directory, [string]$Role, [string[]]$Options, [bool]$Hidden) {
    $manifest = Get-Content -Raw -LiteralPath (Join-Path $Directory 'LAN.json') | ConvertFrom-Json
    if ($manifest.Version -ne $settings.Version) { throw 'Host and client packages differ.' }
    if ($manifest.Target -notin 'NEXTGENONE','NEXTGENONEServer','NEXTGENONEClient') { throw 'Unknown target.' }
    if ($Role -eq 'Host' -and $manifest.Target -eq 'NEXTGENONEClient') { throw 'Client target cannot host.' }
    if ($Role -ne 'Host' -and $manifest.Target -eq 'NEXTGENONEServer') { throw 'Server target cannot join.' }
    $exe = Join-Path $Directory "NEXTGENONE\Binaries\Win64\$($manifest.Target).exe"
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Missing $exe" }
    $bootstrap = Join-Path $Directory "$($manifest.Target).exe"
    if (!$Hidden -and $Role -ne 'Host' -and (Test-Path -LiteralPath $bootstrap -PathType Leaf)) { $exe = $bootstrap }
    $Options += @('-NoSteam', '-NoSplash', ('-abslog="' + (Join-Path $logs "$Role.log") + '"'))
    $style = 'Normal'
    if ($Hidden) {
        $style = 'Hidden'
        $Options += @('-nullrhi','-NoSound','-unattended','-NoCrashDialog')
    }
    if ($Hidden) { $Options += @('-NoSaveConfig','-ExecCmds="t.MaxFPS 30"') }
    if ($DryRun) { Write-Output "$exe $($Options -join ' ')"; return }
    $game = Start-Process -FilePath $exe -WorkingDirectory $Directory -ArgumentList $Options -WindowStyle $style -PassThru
    $processes.Add($game)
    Write-Output "$Role PID $($game.Id), logs $logs\$Role.log"
}

function Wait-LANCondition([string]$ConditionName, [scriptblock]$Ready) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($true) {
        foreach ($game in $processes) {
            if ($game.HasExited) { throw "PID $($game.Id) exited ($($game.ExitCode)). See $logs." }
        }
        if (& $Ready) { return }
        if ($timer.Elapsed.TotalSeconds -ge $TimeoutSeconds) { throw "Timeout waiting for $ConditionName. See $logs." }
        Start-Sleep -Milliseconds 500
    }
}

if (!$DryRun) { New-Item -ItemType Directory -Force -Path $logs | Out-Null }
try {
    if (!$Join) {
        if (!$DryRun -and (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue)) {
            throw "UDP $Port in use. Choose another -Port."
        }
        $map = '/Game/Maps/Gameplay'
        $options = @("-port=$Port")
        if ($settings.Target -eq 'NEXTGENONE') {
            $map += '?listen'
            if ($Headless) { $options += '-NGHeadlessHost' }
        } else {
            $Headless = $true
        }
        Start-GameProcess $serverPath 'Host' (@($map) + $options) $Headless
        if (!$DryRun) {
            Wait-LANCondition "UDP $Port" {
                Get-NetUDPEndpoint -LocalPort $Port -OwningProcess $processes[0].Id -ErrorAction SilentlyContinue
            }
        }
        Write-Output "Connect to ${ServerAddress}:$Port"
        $ServerAddress = '127.0.0.1'
    }
    for ($i = 1; $i -le $Clients; $i++) {
        $options = @("${ServerAddress}:$Port")
        if ($Clients -gt 1) { $options += @('-windowed','-ResX=960','-ResY=540',"-WinX=$((($i-1)%2)*960)","-WinY=$([Math]::Floor(($i-1)/2)*540)") }
        Start-GameProcess $clientPath "Client$i" $options $Smoke
    }
    if ($Smoke -and !$DryRun) {
        $hostLog = Join-Path $logs 'Host.log'
        Wait-LANCondition "$Clients joins" {
            (Test-Path -LiteralPath $hostLog) -and @(Select-String -LiteralPath $hostLog -SimpleMatch 'Join succeeded:').Count -ge $Clients
        }
        Write-Output "PASS $Clients LAN joins on UDP $Port"
    }
} finally {
    if ($Smoke) {
        foreach ($game in $processes) {
            if (!$game.HasExited) { $game.Kill(); $game.WaitForExit(10000) | Out-Null }
        }
    }
}
