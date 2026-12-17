<#
.SYNOPSIS
    Packages the Release|x64 build as a portable ZIP and (optionally) an Inno Setup installer.

.DESCRIPTION
    Expects build\bin\x64\Release\ac_srv_app to exist (run scripts\build.ps1 first, or pass -Build).
    Outputs to dist\:
      ac-srv-manager-<version>-win-x64-portable.zip   (Unpackaged Self-Contained, extract and run)
      ac-srv-manager-<version>-win-x64-setup.exe      (Inno Setup installer; needs ISCC.exe)

.EXAMPLE
    .\scripts\package.ps1 -Version 1.0.0 -Build
    .\scripts\package.ps1 -Version v1.0.0 -SkipInstaller
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Version,
    [switch] $Build,
    [switch] $SkipInstaller,
    # Path to ISCC.exe. Empty = search PATH, INNO_SETUP_DIR and the default install locations.
    [string] $Iscc = $env:ISCC_PATH
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'package-helpers.ps1')

$repoRoot = Split-Path -Parent $PSScriptRoot
$Version = ConvertTo-ReleaseVersion $Version
$appDir = Join-Path $repoRoot 'build\bin\x64\Release\ac_srv_app'
$dist = Join-Path $repoRoot 'dist'

if ($Build) { & (Join-Path $PSScriptRoot 'build.ps1') -Configuration Release; if ($LASTEXITCODE) { throw 'build failed' } }
if (-not (Test-Path (Join-Path $appDir 'ac-srv-manager.exe'))) {
    throw "Release build not found at $appDir. Run scripts\build.ps1 (or pass -Build)."
}

# Stage only shippable files so the ZIP and the installer carry the same payload.
$stage = Join-Path $repoRoot "build\stage\ac-srv-manager-$Version-win-x64"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Path $stage | Out-Null
$root = (Resolve-Path $appDir).Path
Get-ChildItem $root -Recurse -File | Where-Object { Test-ShippableFile $_.Name } | ForEach-Object {
    $rel = $_.FullName.Substring($root.Length).TrimStart('\')
    $target = Join-Path $stage $rel
    New-Item -ItemType Directory -Path (Split-Path $target) -Force | Out-Null
    Copy-Item $_.FullName $target
}
Copy-Item (Join-Path $repoRoot 'LICENSE') $stage
Copy-Item (Join-Path $repoRoot 'README.md') $stage

New-Item -ItemType Directory -Path $dist -Force | Out-Null
$zip = Join-Path $dist "ac-srv-manager-$Version-win-x64-portable.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
Write-Host "Portable ZIP: $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB)"

if ($SkipInstaller) { return }

function Find-Iscc {
    if ($Iscc -and (Test-Path $Iscc)) { return $Iscc }
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $candidates = @($env:INNO_SETUP_DIR, "${env:ProgramFiles(x86)}\Inno Setup 6", "$env:ProgramFiles\Inno Setup 6",
                    "$env:LOCALAPPDATA\Programs\Inno Setup 6") | Where-Object { $_ }
    foreach ($c in $candidates) { $p = Join-Path $c 'ISCC.exe'; if (Test-Path $p) { return $p } }
    return $null
}
$iscc = Find-Iscc
if (-not $iscc) { throw 'ISCC.exe (Inno Setup 6) not found. Install it (winget install JRSoftware.InnoSetup) or pass -SkipInstaller.' }

& $iscc "/DAppVersion=$Version" "/DAppNumericVersion=$(Get-NumericVersion $Version)" `
    "/DSourceDir=$stage" "/DOutputDir=$dist" (Join-Path $repoRoot 'installer\ac-srv-manager.iss')
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE." }
Write-Host "Installer: $(Join-Path $dist "ac-srv-manager-$Version-win-x64-setup.exe")"
