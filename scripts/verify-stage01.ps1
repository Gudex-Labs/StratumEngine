$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'bootstrap.ps1')
foreach ($configuration in @('Debug', 'Release')) {
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration $configuration
    & (Join-Path $PSScriptRoot 'test.ps1') -Configuration $configuration
}
Write-Host 'Automated Stage 01 checks passed. GUI observations are recorded separately.'
