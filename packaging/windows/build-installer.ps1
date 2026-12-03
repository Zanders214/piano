<#
    Builds the Windows installer, ZandersPiano-Windows-x64-Setup.exe, from a
    Release build with Inno Setup (ZandersPiano.iss). The Build workflow builds
    and tests it on Windows; the release workflow publishes it.

    Run from anywhere after `cmake --build build --config Release`:

        ./packaging/windows/build-installer.ps1 [-BuildDir build] [-OutputDir dist] [-BuildNumber 2]

    The installer's version is the one in CMakeLists.txt, with the release's
    build number after it when one is given (0.1.0.2), as the macOS one has.
    Inno Setup 6.3 or later must be installed; on a CI runner without it, it
    is installed with Chocolatey.
#>
param (
    [string] $BuildDir = 'build',
    [string] $OutputDir = 'dist',
    [int] $BuildNumber = 0
)

$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..\..')

$cmake = Get-Content (Join-Path $root 'CMakeLists.txt') -Raw
if ($cmake -notmatch 'project\(ZandersPiano VERSION ([0-9.]+)') { throw 'No version in CMakeLists.txt' }
$Version = $Matches[1]
if ($BuildNumber -gt 0) { $Version = "$Version.$BuildNumber" }
$OutputName = 'ZandersPiano-Windows-x64-Setup'

# What the Release build made. Only its folder is looked in: the Visual
# Studio generator gives every configuration (Debug first) an AAX bundle
# holding only its desktop.ini. Each bundle holds a file of its own name, so
# only folders are looked for, and each must have that file.
$artefacts = Join-Path (Resolve-Path $BuildDir) 'ZandersPiano_artefacts\Release'
$vst3 = Get-ChildItem $artefacts -Recurse -Directory -Filter 'Zanders Piano.vst3' | Select-Object -First 1
$aax  = Get-ChildItem $artefacts -Recurse -Directory -Filter 'Zanders Piano.aaxplugin' | Select-Object -First 1
$exe  = Get-ChildItem $artefacts -Recurse -File -Filter 'Zanders Piano.exe' |
    Where-Object { $_.FullName -match '[\\/]Standalone[\\/]' } | Select-Object -First 1
if (-not $vst3) { throw "No Zanders Piano.vst3 under $artefacts" }
if (-not $aax)  { throw "No Zanders Piano.aaxplugin under $artefacts" }
if (-not $exe)  { throw "No standalone Zanders Piano.exe under $artefacts" }
foreach ($binary in @(
        (Join-Path $vst3.FullName 'Contents\x86_64-win\Zanders Piano.vst3'),
        (Join-Path $aax.FullName 'Contents\x64\Zanders Piano.aaxplugin'))) {
    if (-not (Test-Path $binary -PathType Leaf)) { throw "The bundle has no binary: $binary" }
}

function Find-Iscc {
    $onPath = Get-Command 'iscc.exe' -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    foreach ($folder in @(${env:ProgramFiles(x86)}, $env:ProgramFiles)) {
        if ($folder) {
            $candidate = Join-Path $folder 'Inno Setup 6\ISCC.exe'
            if (Test-Path $candidate) { return $candidate }
        }
    }
    return $null
}

$iscc = Find-Iscc
if (-not $iscc -and $env:CI) {
    choco install innosetup --no-progress -y
    if ($LASTEXITCODE -ne 0) { throw "Installing Inno Setup failed ($LASTEXITCODE)" }
    $iscc = Find-Iscc
}
if (-not $iscc) { throw 'Inno Setup 6 (ISCC.exe) was not found. Install it from https://jrsoftware.org/isinfo.php' }

New-Item -ItemType Directory -Force $OutputDir | Out-Null
$output = Resolve-Path $OutputDir

Write-Host "Building the installer for $Version with $iscc"
& $iscc /Q `
    "/DAppVersion=$Version" `
    "/DVst3Dir=$($vst3.FullName)" `
    "/DAaxDir=$($aax.FullName)" `
    "/DStandaloneExe=$($exe.FullName)" `
    "/DOutputDir=$output" `
    "/DOutputName=$OutputName" `
    (Join-Path $PSScriptRoot 'ZandersPiano.iss')
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed ($LASTEXITCODE)" }

$installer = Join-Path $output "$OutputName.exe"
if (-not (Test-Path $installer)) { throw "Inno Setup made no $installer" }
Write-Host "Built $installer"
