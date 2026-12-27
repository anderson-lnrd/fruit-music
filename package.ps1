[CmdletBinding()]
param(
    [string]$OutputDirectory = "$PSScriptRoot\dist",
    [string]$PhoneKitZip = "$PSScriptRoot\phone-kit-0.3.0.zip"
)

$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot 'build'
$stage = Join-Path $build ('package-' + [guid]::NewGuid().ToString('N'))
$project = Get-Content (Join-Path $PSScriptRoot 'CMakeLists.txt') -Raw
if ($project -notmatch 'project\(FruitMusic VERSION ([0-9.]+) ') { throw 'Missing Fruit Music version.' }
$version = $Matches[1]
$cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (!$cmake) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
$exe = $cmake
$ctest = Join-Path (Split-Path $exe) 'ctest.exe'
function Import-PhoneKit([string]$archive, [string]$destination) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $manifest = Get-Content (Join-Path $PSScriptRoot 'phone-kit-0.3.0.json') -Raw | ConvertFrom-Json
    $zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $archive).Path)
    try {
        # Only the original plugin, WebView host and SDK belong in this package.
        # The adapted runtime is already in runtime/scripts.
        foreach ($file in $manifest.PSObject.Properties) {
            $entry = $zip.GetEntry("dazacode.phone-kit/$($file.Name)")
            if (!$entry) { throw "Missing Phone Kit file: $($file.Name)" }
            $target = Join-Path $destination $file.Name
            New-Item -ItemType Directory -Force -Path (Split-Path $target) | Out-Null
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $target)
            if ((Get-FileHash -LiteralPath $target).Hash -ne $file.Value) {
                throw "Phone Kit 0.3.0 checksum mismatch: $($file.Name)"
            }
        }
    } finally {
        $zip.Dispose()
    }
}

function Invoke-Tool($tool, [string[]]$arguments) {
    & $tool @arguments
    if ($LASTEXITCODE -ne 0) { throw "Failed ($LASTEXITCODE) $tool $arguments" }
}
if (!(Test-Path -LiteralPath $PhoneKitZip -PathType Leaf)) {
    throw 'Download Phone Kit 0.3.0 and pass its ZIP with -PhoneKitZip. See README.md.'
}
$payload = Join-Path $stage 'bin'
Import-PhoneKit $PhoneKitZip $payload
Invoke-Tool $exe @('-S', $PSScriptRoot, '-B', $build, '-G', 'Visual Studio 17 2022', '-A', 'x64', '-DBUILD_TESTING=ON')
Invoke-Tool $exe @('--build', $build, '--config', 'Release', '--parallel', '1')
Invoke-Tool $ctest @('--test-dir', $build, '-C', 'Release', '--output-on-failure')
Invoke-Tool $exe @('--install', $build, '--config', 'Release', '--prefix', $payload)
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$zip = Join-Path (Resolve-Path $OutputDirectory) "Fruit-Music-$version.zip"
Push-Location $stage
try {
    Invoke-Tool $exe @('-E', 'tar', 'cf', $zip, '--format=zip', 'bin')
} finally {
    Pop-Location
}
Get-FileHash -Algorithm SHA256 -LiteralPath $zip

