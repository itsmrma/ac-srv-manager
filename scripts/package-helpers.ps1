# Helper functions for scripts/package.ps1 (dot-sourced; unit-tested by scripts/tests).

function ConvertTo-ReleaseVersion([string] $Tag) {
    # Accepts 'v1.2.3', 'refs/tags/v1.2.3' or '1.2.3' (optionally with a -suffix).
    $v = $Tag -replace '^refs/tags/', '' -replace '^v', ''
    if ($v -notmatch '^\d+\.\d+\.\d+(-[0-9A-Za-z.\-]+)?$') {
        throw "'$Tag' is not a valid release version (expected vMAJOR.MINOR.PATCH[-suffix])."
    }
    return $v
}

function Get-NumericVersion([string] $Version) {
    # Windows version resources need four numeric fields.
    $core = ($Version -split '-')[0]
    return "$core.0"
}

function Test-ShippableFile([string] $Name) {
    # Debug symbols and linker by-products stay out of release archives.
    return $Name -notmatch '\.(pdb|lib|exp|ilk|iobj|ipdb|obj|idb|log|tlog)$'
}
