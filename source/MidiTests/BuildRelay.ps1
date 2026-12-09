param([Parameter(Mandatory)][string]$BuildDir)
$ErrorActionPreference="Stop"
& "$PSScriptRoot/Pair.ps1" -BuildDir $BuildDir
& "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe" /nologo /target:winexe /codepage:65001 /optimize+ "/out:$BuildDir\piARno-WiFi.exe" "$PSScriptRoot\Relay.cs" "$PSScriptRoot\FileShelf.cs" "$PSScriptRoot\Practice.cs" "$BuildDir\PairId.cs"
if ($LASTEXITCODE) {throw "Relay build failed"}
