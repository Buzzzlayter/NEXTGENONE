$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$test = Join-Path $root ("Saved\Automation\LAN Test " + [guid]::NewGuid().ToString('N'))
$scriptDir = New-Item -ItemType Directory -Path "$test\Scripts\LAN" -Force
foreach ($file in 'BuildLAN.bat','StartLAN.bat','LaunchHeadlessHost.bat') {
    Copy-Item -LiteralPath (Join-Path $root $file) -Destination $test
}
foreach ($file in 'Build.ps1','Start.ps1','Play.bat','Host.bat') {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $scriptDir.FullName
}
function New-TestPackage([string]$Platform, [string]$Target) {
    $package = "$test\archive\$Platform\NEXTGENONE"
    New-Item -ItemType Directory -Path "$package\Binaries\Win64","$package\Content\Paks","$package\Saved" -Force | Out-Null
    Set-Content -LiteralPath "$package\Binaries\Win64\$Target.exe" -Value 'fixture'
    Set-Content -LiteralPath "$package\Content\Paks\game.pak" -Value 'fixture'
    Set-Content -LiteralPath "$package\Saved\local.txt" -Value 'fixture'
}
function Assert-Output([string]$OutputText, [string]$Expected) {
    if ($LASTEXITCODE -ne 0 -or !$OutputText.Contains($Expected)) { throw "Expected $Expected in $OutputText" }
}
New-TestPackage Windows NEXTGENONE
New-TestPackage WindowsServer NEXTGENONEServer
New-TestPackage WindowsClient NEXTGENONEClient
New-Item -ItemType Directory -Path "$test\Ally","$test\PC" | Out-Null
$result = & "$test\BuildLAN.bat" -UseArchive "$test\archive" -ServerAddress 192.168.10.2 -Port 7789 -Destination "$test\Ally;$test\PC"
Assert-Output "$result" 'PlayLatest.bat'
foreach ($device in 'Ally','PC') {
    $result = & "$test\$device\NEXTGENONE-LAN\PlayLatest.bat" -DryRun
    Assert-Output "$result" 'NEXTGENONE.exe 192.168.10.2:7789'
    if (Get-ChildItem "$test\$device" -Recurse -Filter 'local.txt') { throw 'Saved directory included' }
}
$result = & "$test\LaunchHeadlessHost.bat" -Smoke -DryRun
Assert-Output "$result" '/Game/Maps/Gameplay?listen -port=7789 -NGHeadlessHost'
if (@($result | Select-String -SimpleMatch '127.0.0.1:7789').Count -ne 2) { throw 'Expected two local clients.' }
$result = & "$test\BuildLAN.bat" -UseArchive "$test\archive" -ServerAddress 192.168.10.2 -Dedicated -Destination "$test\PC"
Assert-Output "$result" 'WindowsServer'
$result = & "$test\StartLAN.bat" -Clients 3 -Port 7790 -DryRun
Assert-Output "$result" 'NEXTGENONEServer.exe /Game/Maps/Gameplay -port=7790'
if (@($result | Select-String -SimpleMatch 'NEXTGENONEClient.exe 127.0.0.1:7790').Count -ne 3) { throw 'Expected three local clients.' }
$result = & "$test\PC\NEXTGENONE-LAN\PlayLatest.bat" -DryRun
Assert-Output "$result" 'NEXTGENONEClient.exe 192.168.10.2:7777'
if (Get-ChildItem "$test\PC" -Recurse -Filter 'NEXTGENONEServer.exe') { throw 'Server copied to client.' }
Write-Output "PASS Game, headless, Client/Server commands, two drops, update, no Saved or server on client. Fixtures: $test"
