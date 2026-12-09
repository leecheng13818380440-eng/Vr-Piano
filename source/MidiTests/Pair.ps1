param([Parameter(Mandatory)][string]$BuildDir)
$ErrorActionPreference = "Stop"
$pair = Join-Path $BuildDir 'pair.bin'
if (!(Test-Path $pair)) {
  $bytes = New-Object byte[] 16
  [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
  [IO.File]::WriteAllBytes($pair,$bytes)
}
$id=[IO.File]::ReadAllBytes($pair)
if ($id.Length -ne 16) { throw "Expected a 16-byte pairing ID" }
$a=[BitConverter]::ToInt64($id,0)
$b=[BitConverter]::ToInt64($id,8)
"package com.oculus; final class PairId { static final long A=${a}L, B=${b}L; }" | Set-Content "$BuildDir/PairId.java" -Encoding ASCII
"class PairId { public static readonly byte[] Id=System.Convert.FromBase64String(`"$([Convert]::ToBase64String($id))`"); }" | Set-Content "$BuildDir/PairId.cs" -Encoding ASCII
