<#
.SYNOPSIS
    Builds ac-srv-manager and runs the headless core unit tests.

.DESCRIPTION
    Locates MSBuild through vswhere (Visual Studio 2022 or 2026, any edition, including
    Build Tools), restores NuGet packages, builds the solution for x64 and runs the
    Catch2 core test suite. No global vcpkg or package manager is required.

    The platform toolset is detected from the Visual Studio version (v143 for VS 2022,
    v145 for VS 2026). Pass -PlatformToolset to override it.

.EXAMPLE
    .\scripts\build.ps1                              # Release build + tests
    .\scripts\build.ps1 -Configuration Debug -CoreOnly
    .\scripts\build.ps1 -PlatformToolset v145
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release',

    # Override the MSBuild PlatformToolset (e.g. v143, v145). Empty = auto-detect.
    [string] $PlatformToolset = $env:AC_SRV_PLATFORM_TOOLSET,

    # Build and test only ac_srv_core and its tests (skip the WinUI app).
    [switch] $CoreOnly,

    # Build only; do not run the tests.
    [switch] $SkipTests,

    # Extra arguments passed to the test executable (e.g. a Catch2 reporter).
    [string[]] $TestArguments = @()
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) {
        throw "vswhere.exe not found. Install Visual Studio 2022/2026 or Build Tools with the C++ desktop workload."
    }
    $msbuild = & $vswhere -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' | Select-Object -First 1
    if (-not $msbuild) {
        $msbuild = & $vswhere -latest -prerelease -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    }
    if (-not $msbuild) { throw 'MSBuild.exe not found through vswhere.' }
    return $msbuild
}

function Invoke-Checked([string] $exe, [string[]] $arguments) {
    Write-Host "> $exe $($arguments -join ' ')"
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "'$exe' failed with exit code $LASTEXITCODE." }
}

$msbuild = Find-MSBuild
Write-Host "Using MSBuild: $msbuild"

$msbuildArgs = @(
    (Join-Path $repoRoot 'ac-srv-manager.sln'),
    '-restore',
    '-m',
    '-nologo',
    '-v:minimal',
    "-p:Configuration=$Configuration",
    '-p:Platform=x64'
)
if ($PlatformToolset) { $msbuildArgs += "-p:PlatformToolset=$PlatformToolset" }
if ($CoreOnly) { $msbuildArgs += '-t:ac_srv_core_tests' }

Invoke-Checked $msbuild $msbuildArgs

if (-not $SkipTests) {
    $tests = Join-Path $repoRoot "build\bin\x64\$Configuration\ac_srv_core_tests\ac_srv_core_tests.exe"
    Invoke-Checked $tests $TestArguments
}

if (-not $CoreOnly) {
    Write-Host "App: $(Join-Path $repoRoot "build\bin\x64\$Configuration\ac_srv_app\ac-srv-manager.exe")"
}
