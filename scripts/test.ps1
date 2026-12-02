param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug'
)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & ctest --preset ("windows-" + $Configuration.ToLowerInvariant()) --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "$Configuration tests failed (exit $LASTEXITCODE)" }
} finally {
    Pop-Location
}
