param(
    [string]$KeilPath = (Join-Path $env:LOCALAPPDATA 'Keil_v5\UV4\UV4.exe')
)

$ErrorActionPreference = 'Stop'
$scopeRoot = $PSScriptRoot
$scopeProject = Join-Path $scopeRoot 'MiniScope.uvprojx'
$scopeObjects = Join-Path $scopeRoot 'Objects'
$scopeLog = Join-Path $scopeObjects 'build.log'

if (!(Test-Path -LiteralPath $KeilPath -PathType Leaf)) {
    throw 'Keil UV4.exe not found. Use .\build.ps1 -KeilPath "C:\path\to\UV4.exe".'
}
New-Item -ItemType Directory -Path $scopeObjects -Force | Out-Null
$scopeArgs = '-r "' + $scopeProject + '" -t "MiniScope" -o "' + $scopeLog + '"'
$scopeBuild = Start-Process -FilePath $KeilPath -ArgumentList $scopeArgs `
    -WorkingDirectory $scopeRoot -WindowStyle Hidden -Wait -PassThru

if (Test-Path -LiteralPath $scopeLog) {
    Get-Content -LiteralPath $scopeLog
} else {
    throw ('Keil did not produce the expected log: ' + $scopeLog)
}
if ($scopeBuild.ExitCode -ne 0) {
    throw ('Keil build failed or reported warnings. Exit code: ' + $scopeBuild.ExitCode)
}
foreach ($scopeArtifact in @('MiniScope.axf', 'MiniScope.hex')) {
    $scopeArtifactPath = Join-Path $scopeObjects $scopeArtifact
    if (!(Test-Path -LiteralPath $scopeArtifactPath -PathType Leaf)) {
        throw ('Build output missing: ' + $scopeArtifactPath)
    }
}
Write-Output 'Build succeeded. Firmware: Objects\MiniScope.axf and Objects\MiniScope.hex.'
