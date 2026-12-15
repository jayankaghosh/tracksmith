# Fetches what karaoke mode needs on Windows into third_party\ (kept out of git):
#   - ONNX Runtime 1.31.1 for x64 Windows (Microsoft, MIT licence), from the official NuGet package,
#     into third_party\onnxruntime\win-x64 (headers, onnxruntime.dll and its import library)
#   - HT-Demucs fine-tuned vocals model, half-precision weights (MIT licence, export of
#     facebookresearch/demucs), from huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx
#   - YuNet face detector for Video's face follow (MIT licence), from github.com/opencv/opencv_zoo
# Each download is checked against its SHA-256 before use. Works in Windows PowerShell 5.1 and pwsh.
# Usage: powershell -ExecutionPolicy Bypass -File tools\fetch-karaoke.ps1
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest is many times slower with the progress bar
Add-Type -AssemblyName System.IO.Compression.FileSystem
Set-Location (Join-Path $PSScriptRoot '..')

$RuntimeUrl = 'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.31.1/microsoft.ml.onnxruntime.1.31.1.nupkg'
$RuntimeSha = '6871ccbc97f3d5bdb4095a1dcec33aa78d56f6ed8de5980ef5fa1d9f2e7c679a'
$ModelUrl   = 'https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx'
$ModelSha   = '0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce'
$FacesUrl   = 'https://github.com/opencv/opencv_zoo/raw/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/face_detection_yunet_2023mar.onnx'
$FacesSha   = '8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4'

function Get-Checked([string] $url, [string] $sha, [string] $path) {
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $path
    if ((Get-FileHash -Algorithm SHA256 $path).Hash.ToLower() -ne $sha) {
        Remove-Item $path
        throw "checksum mismatch: $url"
    }
}

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ('tracksmith-' + [guid]::NewGuid())
New-Item -ItemType Directory $tmp | Out-Null

try {
    $dest = 'third_party\onnxruntime\win-x64'

    if (-not (Test-Path "$dest\lib\onnxruntime.dll")) {
        New-Item -ItemType Directory -Force "$dest\include", "$dest\lib" | Out-Null
        $pkg = Join-Path $tmp 'ort.nupkg'
        Get-Checked $RuntimeUrl $RuntimeSha $pkg

        $zip = [System.IO.Compression.ZipFile]::OpenRead($pkg)
        try {
            foreach ($entry in $zip.Entries) {
                $target = $null
                if ($entry.FullName -like 'build/native/include/*' -and $entry.Name) { $target = "$dest\include\$($entry.Name)" }
                elseif ($entry.FullName -in 'runtimes/win-x64/native/onnxruntime.dll', 'runtimes/win-x64/native/onnxruntime.lib') { $target = "$dest\lib\$($entry.Name)" }
                elseif ($entry.FullName -in 'LICENSE', 'ThirdPartyNotices.txt') { $target = "$dest\$($entry.Name)" }

                if ($target) {
                    [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, (Join-Path (Get-Location) $target), $true)
                }
            }
        } finally { $zip.Dispose() }
    }

    $model = 'third_party\models\htdemucs_ft_vocals_fp16weights.onnx'

    if (-not (Test-Path $model)) {
        New-Item -ItemType Directory -Force 'third_party\models' | Out-Null
        $download = Join-Path $tmp 'model.onnx'
        Get-Checked $ModelUrl $ModelSha $download
        Move-Item $download $model
    }

    $faces = 'third_party\models\face_detection_yunet_2023mar.onnx'

    if (-not (Test-Path $faces)) {
        New-Item -ItemType Directory -Force 'third_party\models' | Out-Null
        $download = Join-Path $tmp 'faces.onnx'
        Get-Checked $FacesUrl $FacesSha $download
        Move-Item $download $faces
    }
} finally {
    Remove-Item -Recurse -Force $tmp
}

Write-Host 'karaoke files ready'
