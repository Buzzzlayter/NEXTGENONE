[CmdletBinding()]
param(
    [ValidatePattern('^(?:StartsWith:)?[A-Za-z0-9_.]+(?:\+(?:StartsWith:)?[A-Za-z0-9_.]+)*$')]
    [string]$Filter = 'StartsWith:GCFSM+StartsWith:UIModule.HFSM',
    [ValidateRange(1, 3600)]
    [int]$TimeoutSeconds = 300,
    [string]$EngineRoot
)

$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$projectFile = Join-Path $projectRoot 'NEXTGENONE.uproject'
if (!$EngineRoot) {
    $association = (Get-Content -LiteralPath $projectFile -Raw | ConvertFrom-Json).EngineAssociation
    $EngineRoot = (Get-ItemProperty "HKLM:\SOFTWARE\Epic Games\Unreal Engine\$association" -ErrorAction SilentlyContinue).InstalledDirectory
    if (!$EngineRoot) { $EngineRoot = "E:/UE_$association" }
}
$editor = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $editor -PathType Leaf)) { throw "UnrealEditor-Cmd.exe not found at $editor. Set -EngineRoot." }

$runId = [guid]::NewGuid().ToString('N')
$reportDirectory = Join-Path $projectRoot "Saved/Automation/NEXTGENONE/$runId"
$null = New-Item -ItemType Directory -Path $reportDirectory -Force
$logFile = Join-Path $reportDirectory 'Editor.log'
$reportFile = Join-Path $reportDirectory 'index.json'
$editorArgs = @(
    ('"{0}"' -f $projectFile)
    '-unattended', '-nullrhi', '-nosound', '-NoLiveCoding', '-NoSplash', '-NoLoadingScreen'
    '"-DDC=(ProjectPak,InstalledProjectPak,EnginePak=InstalledEnginePak,Local=InstalledLocal)"'
    ('-ExecCmds="Automation RunTests {0}"' -f $Filter)
    '-TestExit="Automation Test Queue Empty"'
    ('-ReportExportPath="{0}"' -f $reportDirectory)
    ('-abslog="{0}"' -f $logFile)
)

Write-Output "Running $Filter. Log: $logFile"
$editorProcess = Start-Process -FilePath $editor -WorkingDirectory $projectRoot -ArgumentList $editorArgs -WindowStyle Hidden -PassThru
try {
    if (!$editorProcess.WaitForExit($TimeoutSeconds * 1000)) {
        throw "Automation timed out after $TimeoutSeconds seconds. See $logFile"
    }
    if (!(Test-Path -LiteralPath $reportFile -PathType Leaf)) {
        throw "Automation produced no report (exit $($editorProcess.ExitCode)). See $logFile"
    }

    $report = Get-Content -LiteralPath $reportFile -Raw | ConvertFrom-Json
    $passed = $report.succeeded + $report.succeededWithWarnings
    Write-Output "Passed: $passed. Failed: $($report.failed). Not run: $($report.notRun). Report: $reportFile"
    if ($editorProcess.ExitCode -ne 0 -or !$passed -or $report.failed -or $report.notRun -or $report.inProcess) {
        throw "Automation did not complete successfully. See $reportFile and $logFile"
    }
}
finally {
    if (!$editorProcess.HasExited) { Stop-Process -InputObject $editorProcess -ErrorAction SilentlyContinue }
    $editorProcess.Dispose()
}
