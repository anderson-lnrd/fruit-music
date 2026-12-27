[CmdletBinding()]
param([string]$OutputDirectory = "$PSScriptRoot\dist")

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
function Invoke-Tool($tool, [string[]]$arguments) {
    & $tool @arguments
    if ($LASTEXITCODE -ne 0) { throw "Failed ($LASTEXITCODE) $tool $arguments" }
}
Invoke-Tool $exe @('-S', $PSScriptRoot, '-B', $build, '-G', 'Visual Studio 17 2022', '-A', 'x64', '-DBUILD_TESTING=ON')
Invoke-Tool $exe @('--build', $build, '--config', 'Release', '--parallel', '1')
Invoke-Tool $ctest @('--test-dir', $build, '-C', 'Release', '--output-on-failure')
Invoke-Tool $exe @('--install', $build, '--config', 'Release', '--prefix', $stage)
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$zip = Join-Path (Resolve-Path $OutputDirectory) "Fruit-Music-$version.zip"
Push-Location $stage
try {
    Invoke-Tool $exe @('-E', 'tar', 'cf', $zip, '--format=zip', 'plugins', 'scripts', 'mods', 'docs', 'INSTALL.md')
} finally {
    Pop-Location
}
Get-FileHash -Algorithm SHA256 -LiteralPath $zip

