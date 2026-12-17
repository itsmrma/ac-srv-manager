<#
.SYNOPSIS
    Extracts the portable ZIP to a scratch directory and smoke-launches the app from there.
    Uses a scratch LOCALAPPDATA so the user's presets are untouched. Exits non-zero on failure.
#>
param([Parameter(Mandatory)] [string] $Zip, [int] $SecondsAlive = 8)
$ErrorActionPreference = 'Stop'
$scratch = Join-Path ([IO.Path]::GetTempPath()) ("acsrv-smoke-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $scratch | Out-Null
Expand-Archive -LiteralPath $Zip -DestinationPath (Join-Path $scratch 'x')
$exe = Get-ChildItem (Join-Path $scratch 'x') -Recurse -Filter ac-srv-manager.exe | Select-Object -First 1
if (-not $exe) { throw 'ac-srv-manager.exe missing from ZIP' }
$localAppData = Join-Path $scratch 'lad'; New-Item -ItemType Directory $localAppData | Out-Null
$psi = New-Object Diagnostics.ProcessStartInfo $exe.FullName
$psi.WorkingDirectory = $exe.DirectoryName
$psi.UseShellExecute = $false
$psi.EnvironmentVariables['LOCALAPPDATA'] = $localAppData
$p = [Diagnostics.Process]::Start($psi)
try {
    Start-Sleep -Seconds $SecondsAlive
    if ($p.HasExited) { throw "App exited early with code $($p.ExitCode)" }
    $p.Refresh()
    if ($p.MainWindowHandle -eq 0) { Write-Warning 'Process alive but no main window handle (headless runner?).' }
    Write-Host "OK: $($exe.FullName) alive after $SecondsAlive s (window title: '$($p.MainWindowTitle)')"
} finally {
    if (-not $p.HasExited) { $p.Kill() }
    Start-Sleep 1
    Remove-Item $scratch -Recurse -Force -ErrorAction SilentlyContinue
}
