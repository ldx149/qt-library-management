[CmdletBinding()]
param(
    [string]$QtRoot = "",
    [string]$BuildDir = "",
    [string]$OutputDir = "",
    [switch]$SkipTests,
    [switch]$SkipSmokeTest,
    [switch]$NoZip
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot

function Resolve-RequiredPath {
    param([string]$Path, [string]$Label)
    if ([string]::IsNullOrWhiteSpace($Path) -or -not (Test-Path -LiteralPath $Path)) {
        throw "$Label was not found: $Path"
    }
    return (Resolve-Path -LiteralPath $Path).Path
}

function Assert-SafeChildPath {
    param([string]$Path, [string]$Root)
    $fullPath = [System.IO.Path]::GetFullPath($Path).TrimEnd("\")
    $fullRoot = [System.IO.Path]::GetFullPath($Root).TrimEnd("\")
    if ($fullPath -eq $fullRoot -or
        -not $fullPath.StartsWith($fullRoot + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to modify a path outside $fullRoot`: $fullPath"
    }
}

if ([string]::IsNullOrWhiteSpace($QtRoot)) {
    $qtCandidates = @(
        $env:QT_ROOT,
        "D:\QT\6.12.0\mingw_64",
        "C:\Qt\6.12.0\mingw_64"
    ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }
    $QtRoot = $qtCandidates | Where-Object {
        Test-Path -LiteralPath (Join-Path $_ "bin\qmake.exe")
    } | Select-Object -First 1
}
$QtRoot = Resolve-RequiredPath $QtRoot "Qt root"
$qmake = Resolve-RequiredPath (Join-Path $QtRoot "bin\qmake.exe") "qmake"
$windeployqt = Resolve-RequiredPath (Join-Path $QtRoot "bin\windeployqt.exe") "windeployqt"

$qtInstallRoot = Split-Path -Parent (Split-Path -Parent $QtRoot)
$toolCandidates = @(
    (Join-Path $qtInstallRoot "Tools"),
    "D:\QT\Tools",
    "C:\Qt\Tools"
) | Select-Object -Unique

$cmake = Get-Command cmake -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
$ninja = Get-Command ninja -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
$mingwBin = ""
foreach ($candidate in $toolCandidates) {
    if ([string]::IsNullOrWhiteSpace($cmake)) {
        $path = Join-Path $candidate "CMake_64\bin\cmake.exe"
        if (Test-Path -LiteralPath $path) { $cmake = $path }
    }
    if ([string]::IsNullOrWhiteSpace($ninja)) {
        $path = Join-Path $candidate "Ninja\ninja.exe"
        if (Test-Path -LiteralPath $path) { $ninja = $path }
    }
    if ([string]::IsNullOrWhiteSpace($mingwBin)) {
        $path = Join-Path $candidate "mingw1310_64\bin"
        if (Test-Path -LiteralPath (Join-Path $path "g++.exe")) { $mingwBin = $path }
    }
}

$cmake = Resolve-RequiredPath $cmake "CMake"
$ninja = Resolve-RequiredPath $ninja "Ninja"
$mingwBin = Resolve-RequiredPath $mingwBin "MinGW bin directory"

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path ([System.IO.Path]::GetTempPath()) "qt-library-management-build"
}
$BuildDir = [System.IO.Path]::GetFullPath($BuildDir)

$distRoot = Join-Path $repoRoot "dist"
if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $distRoot "qt-library-management"
}
$OutputDir = [System.IO.Path]::GetFullPath($OutputDir)
Assert-SafeChildPath $OutputDir $distRoot

$env:PATH = "$mingwBin;$($QtRoot)\bin;$(Split-Path -Parent $ninja);$(Split-Path -Parent $cmake);$env:PATH"

Write-Host "==> Configuring"
& $cmake -S $repoRoot -B $BuildDir -G Ninja `
    "-DCMAKE_PREFIX_PATH=$QtRoot" `
    "-DCMAKE_BUILD_TYPE=Release"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed." }

Write-Host "==> Building"
& $cmake --build $BuildDir --parallel 4
if ($LASTEXITCODE -ne 0) { throw "CMake build failed." }

if (-not $SkipTests) {
    Write-Host "==> Running CTest"
    & $cmake -E chdir $BuildDir ctest --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "CTest failed." }
}

$sourceExe = Join-Path $BuildDir "qt_library_management.exe"
if (-not (Test-Path -LiteralPath $sourceExe)) {
    throw "Built executable was not found: $sourceExe"
}

Write-Host "==> Staging package"
if (Test-Path -LiteralPath $OutputDir) {
    Remove-Item -LiteralPath $OutputDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
Copy-Item -LiteralPath $sourceExe -Destination (Join-Path $OutputDir "qt-library-management.exe")

& $windeployqt --release --compiler-runtime --no-translations `
    (Join-Path $OutputDir "qt-library-management.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed." }

$startDemo = @"
@echo off
cd /d "%~dp0"
start "" "%~dp0qt-library-management.exe" --demo %*
"@
$startNormal = @"
@echo off
cd /d "%~dp0"
start "" "%~dp0qt-library-management.exe" %*
"@
Set-Content -LiteralPath (Join-Path $OutputDir "start-demo.cmd") -Value $startDemo -Encoding ascii
Set-Content -LiteralPath (Join-Path $OutputDir "start-normal.cmd") -Value $startNormal -Encoding ascii

$qtVersion = (& $qmake -query QT_VERSION).Trim()
$gitCommit = (& git -C $repoRoot rev-parse --short HEAD).Trim()
$versionText = @"
Application: Qt Library Management
Git commit: $gitCommit
Qt version: $qtVersion
Build configuration: Release
Architecture: Windows x64
"@
Set-Content -LiteralPath (Join-Path $OutputDir "VERSION.txt") -Value $versionText -Encoding utf8

$requiredFiles = @(
    "qt-library-management.exe",
    "Qt6Core.dll",
    "Qt6Gui.dll",
    "Qt6Widgets.dll",
    "Qt6Sql.dll",
    "Qt6Network.dll",
    "platforms\qwindows.dll",
    "sqldrivers\qsqlite.dll"
)
foreach ($relativePath in $requiredFiles) {
    $requiredPath = Join-Path $OutputDir $relativePath
    if (-not (Test-Path -LiteralPath $requiredPath)) {
        throw "Required runtime file is missing: $relativePath"
    }
}

if (-not $SkipSmokeTest) {
    $smokeTest = Join-Path $PSScriptRoot "test-windows-package.ps1"
    & $smokeTest -PackageDir $OutputDir
}

$zipPath = ""
if (-not $NoZip) {
    $zipPath = Join-Path $distRoot "qt-library-management-windows.zip"
    if (Test-Path -LiteralPath $zipPath) {
        Remove-Item -LiteralPath $zipPath -Force
    }
    Compress-Archive -LiteralPath $OutputDir -DestinationPath $zipPath -CompressionLevel Optimal
}

[PSCustomObject]@{
    PackageDirectory = $OutputDir
    ZipPath = $zipPath
    Executable = Join-Path $OutputDir "qt-library-management.exe"
    QtVersion = $qtVersion
    GitCommit = $gitCommit
}
