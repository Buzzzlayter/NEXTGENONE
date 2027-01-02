[CmdletBinding()]
param(
    [ValidateSet('All', 'Runtime', 'GAS', 'Inventory', 'Combat', 'Network', 'GCFSM', 'HFSM')]
    [string]$Suite = 'All',
    [ValidatePattern('^(?:StartsWith:)?[A-Za-z0-9_.]+(?:\+(?:StartsWith:)?[A-Za-z0-9_.]+)*$')]
    [string]$Filter,
    [ValidateSet('Editor', 'Game', 'Server')]
    [string]$Mode = 'Editor',
    [switch]$FailOnWarnings,
    [ValidateRange(1, 3600)]
    [int]$TimeoutSeconds = 300,
    [string]$EngineRoot
)

$ErrorActionPreference = 'Stop'

$suiteFilters = @{
    All       = 'StartsWith:NextGenOne+StartsWith:GCFSM+StartsWith:UIModule.HFSM'
    Runtime   = 'StartsWith:NextGenOne.GAS+StartsWith:NextGenOne.Inventory+StartsWith:NextGenOne.Combat+StartsWith:NextGenOne.Building+StartsWith:NextGenOne.Map.Zoom+StartsWith:GCFSM+StartsWith:UIModule.HFSM'
    GAS       = 'StartsWith:NextGenOne.GAS+StartsWith:NextGenOne.Network.GAS'
    Inventory = 'StartsWith:NextGenOne.Inventory'
    Combat    = 'StartsWith:NextGenOne.Combat'
    Network   = 'StartsWith:NextGenOne.Network'
    GCFSM     = 'StartsWith:GCFSM'
    HFSM      = 'StartsWith:UIModule.HFSM'
}
if (!$Filter) {
    $Filter = $suiteFilters[$Suite]
}

$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$projectFile = Join-Path $projectRoot 'NEXTGENONE.uproject'

if ($Mode -eq 'Editor') {
    if (!$EngineRoot) {
        $association = (Get-Content -LiteralPath $projectFile -Raw | ConvertFrom-Json).EngineAssociation
        if ($association -match '^\{.*\}$') {
            $EngineRoot = (Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$association
            if (!$EngineRoot) { $EngineRoot = (Get-ItemProperty 'HKLM:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$association }
        } else {
            $EngineRoot = (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$association" -ErrorAction SilentlyContinue).InstalledDirectory
            if (!$EngineRoot) { $EngineRoot = (Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\$association" -ErrorAction SilentlyContinue).InstalledDirectory }
        }
        if (!$EngineRoot) { $EngineRoot = "E:/UE_$association" }
    }
    $executable = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
    if (!(Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "UnrealEditor-Cmd.exe not found at $executable. Set -EngineRoot."
    }
} elseif ($Mode -eq 'Game') {
    $executable = Join-Path $projectRoot 'Binaries/Win64/NEXTGENONE.exe'
    if (!(Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "Standalone Game binary not found at $executable. Build NEXTGENONE Win64 Development first."
    }
} else {
    $executable = Join-Path $projectRoot 'Binaries/Win64/NEXTGENONEServer.exe'
    if (!(Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "Dedicated Server binary not found at $executable. Build NEXTGENONEServer Win64 Development first."
    }
}

$runId = [guid]::NewGuid().ToString('N')
$reportDirectory = Join-Path $projectRoot "Saved/Automation/NEXTGENONE/$runId"
$null = New-Item -ItemType Directory -Path $reportDirectory -Force
$logFile = Join-Path $reportDirectory 'Run.log'
$reportFile = Join-Path $reportDirectory 'index.json'
$summaryFile = Join-Path $reportDirectory 'summary.json'

$execArgs = @()
if ($Mode -eq 'Editor') {
    $execArgs += ('"{0}"' -f $projectFile)
    $execArgs += '"-DDC=(ProjectPak,InstalledProjectPak,EnginePak=InstalledEnginePak,Local=InstalledLocal)"'
    $execArgs += '-NoLiveCoding'
}
$execArgs += @(
    '-unattended', '-nullrhi', '-nosound', '-NoSplash', '-NoLoadingScreen'
    ('-ExecCmds="Automation RunTests {0}"' -f $Filter)
    '-TestExit="Automation Test Queue Empty"'
    ('-ReportExportPath="{0}"' -f $reportDirectory)
    ('-abslog="{0}"' -f $logFile)
)

Write-Output "Running [$Mode/$Suite] $Filter. Log: $logFile"
$proc = Start-Process -FilePath $executable -WorkingDirectory $projectRoot -ArgumentList $execArgs -WindowStyle Hidden -PassThru
try {
    if (!$proc.WaitForExit($TimeoutSeconds * 1000)) {
        throw "Automation timed out after $TimeoutSeconds seconds. See $logFile"
    }
    if (!(Test-Path -LiteralPath $reportFile -PathType Leaf)) {
        throw "Automation produced no report (exit $($proc.ExitCode)). See $logFile"
    }

    $report = Get-Content -LiteralPath $reportFile -Raw | ConvertFrom-Json
    $passed = [int]$report.succeeded + [int]$report.succeededWithWarnings
    $failed = [int]$report.failed
    $notRun = [int]$report.notRun
    $inProcess = [int]$report.inProcess
    $warningsCount = [int]$report.succeededWithWarnings

    $testSummaries = @()
    foreach ($t in @($report.tests)) {
        $errors = @($t.entries | Where-Object { $_.event.type -eq 'Error' } | ForEach-Object { $_.event.message })
        $warns = @($t.entries | Where-Object { $_.event.type -eq 'Warning' } | ForEach-Object { $_.event.message })
        $testSummaries += [PSCustomObject]@{
            name     = $t.testDisplayName
            path     = $t.fullTestPath
            state    = $t.state
            duration = [math]::Round([double]$t.duration, 4)
            errors   = $errors
            warnings = $warns
        }
    }

    $summary = [PSCustomObject]@{
        mode            = $Mode
        suite           = $Suite
        filter          = $Filter
        passed          = $passed
        failed          = $failed
        notRun          = $notRun
        inProcess       = $inProcess
        withWarnings    = $warningsCount
        durationSeconds = [math]::Round([double]$report.totalDuration, 3)
        reportPath      = $reportFile
        logPath         = $logFile
        tests           = $testSummaries
    }
    $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $summaryFile -Encoding UTF8

    Write-Output "Passed: $passed. Failed: $failed. Not run: $notRun. Duration: $($summary.durationSeconds)s. Summary: $summaryFile"
    foreach ($ts in ($testSummaries | Where-Object { $_.state -ne 'Success' })) {
        $firstErr = if ($ts.errors.Count -gt 0) { $ts.errors[0] } else { 'No error entry recorded' }
        Write-Output "  [FAIL] $($ts.path): $firstErr"
    }

    $hasWarningFailure = $FailOnWarnings -and ($warningsCount -gt 0)
    if ($proc.ExitCode -ne 0 -or !$passed -or $failed -or $notRun -or $inProcess -or $hasWarningFailure) {
        throw "Automation did not complete successfully. See $summaryFile and $logFile"
    }
}
finally {
    if (!$proc.HasExited) { Stop-Process -InputObject $proc -ErrorAction SilentlyContinue }
    $proc.Dispose()
}
