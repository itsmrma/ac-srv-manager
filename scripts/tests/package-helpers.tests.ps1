<#
.SYNOPSIS
    Tests for scripts/package-helpers.ps1 (plain PowerShell assertions, no Pester needed).
#>
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\package-helpers.ps1')

$failures = 0
function Assert-Equal($actual, $expected, $name) {
    if ($actual -ceq $expected) { Write-Host "ok   $name" }
    else { Write-Host "FAIL $name : expected '$expected' got '$actual'"; $script:failures++ }
}
function Assert-Throws([scriptblock] $block, $name) {
    try { & $block | Out-Null; Write-Host "FAIL $name : no exception"; $script:failures++ }
    catch { Write-Host "ok   $name" }
}

# Version parsing from tags
Assert-Equal (ConvertTo-ReleaseVersion 'v1.2.3') '1.2.3' 'strips leading v'
Assert-Equal (ConvertTo-ReleaseVersion 'refs/tags/v1.0.0') '1.0.0' 'accepts full tag ref'
Assert-Equal (ConvertTo-ReleaseVersion '0.1.0') '0.1.0' 'accepts bare version'
Assert-Equal (ConvertTo-ReleaseVersion 'v1.0.0-rc.1') '1.0.0-rc.1' 'keeps pre-release suffix'
Assert-Throws { ConvertTo-ReleaseVersion 'release-1' } 'rejects non-semver'
Assert-Throws { ConvertTo-ReleaseVersion '' } 'rejects empty'

# Numeric version for installer metadata (x.y.z.0)
Assert-Equal (Get-NumericVersion '1.2.3-rc.1') '1.2.3.0' 'numeric version drops suffix'

# Shippable file filter
$names = @('ac-srv-manager.exe','Microsoft.WindowsAppRuntime.dll','ac-srv-manager.pdb','x.lib','x.exp','resources.pri','a.ilk','b.iobj')
$kept = ($names | Where-Object { Test-ShippableFile $_ }) -join ','
Assert-Equal $kept 'ac-srv-manager.exe,Microsoft.WindowsAppRuntime.dll,resources.pri' 'filters debug and link artefacts'

if ($failures) { Write-Host "$failures failure(s)"; exit 1 }
Write-Host 'All helper tests passed.'
