param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug'
)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & cmake --preset windows-msvc
    if ($LASTEXITCODE -ne 0) { throw "Configure failed (exit $LASTEXITCODE)" }
    & cmake --build --preset ("windows-" + $Configuration.ToLowerInvariant())
    if ($LASTEXITCODE -ne 0) { throw "$Configuration build failed (exit $LASTEXITCODE)" }
} finally {
    Pop-Location
}
