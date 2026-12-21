# Runtime files are local build dependencies. No Python install is required.
param([string]$OutDir = 'D:\piARnoBuild')
$ErrorActionPreference = 'Stop'
$dir = Join-Path $OutDir 'DeskHands'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
function Get-DeskDependency([string]$Uri,[string]$File,[string]$Digest) {
    if ((Test-Path -LiteralPath $File) -and (Get-FileHash -LiteralPath $File).Hash -eq $Digest) {return}
    $temp = "$File.download"
    Invoke-WebRequest -UseBasicParsing -Uri $Uri -OutFile $temp
    if ((Get-FileHash -LiteralPath $temp).Hash -ne $Digest) {throw "Unexpected digest for $File"}
    Move-Item -LiteralPath $temp -Destination $File -Force
}
$archive = Join-Path $dir 'runtime.zip'
Get-DeskDependency 'https://files.pythonhosted.org/packages/fe/63/c9172142521fc334fa891be9ef6259a3790502041b395127d63755cb3f0b/mediapipe-0.10.32-py3-none-win_amd64.whl' $archive '438d98977a4e1b0f88070ad16537a328912f847ce9debf236da047b0b483cbfd'
Get-DeskDependency 'https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task' (Join-Path $dir 'hand_landmarker.task') 'fbc2a30080c3c557093b5ddfc334698132eb341044ccee322ccf8bcf3607cde1'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead($archive)
try {
    $files = @{
        'mediapipe/tasks/c/libmediapipe.dll' = 'libmediapipe.dll'
        'mediapipe-0.10.32.dist-info/licenses/LICENSE' = 'MediaPipe-LICENSE.txt'
    }
    foreach ($item in $files.GetEnumerator()) {
        $path = Join-Path $dir $item.Value
        [IO.Compression.ZipFileExtensions]::ExtractToFile($zip.GetEntry($item.Key),$path,$true)
    }
} finally { $zip.Dispose() }
Write-Output "Desk camera dependencies ready in $dir"
