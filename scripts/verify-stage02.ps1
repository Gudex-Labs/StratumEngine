param([switch]$Benchmark)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$qa = Join-Path $root 'out/stage02-qa'
[IO.Directory]::CreateDirectory($qa) | Out-Null

function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}

Push-Location $root
try {
    & (Join-Path $PSScriptRoot 'bootstrap.ps1')
    Invoke-Checked cmake @('--preset','windows-msvc')
    Invoke-Checked cmake @('--preset','windows-headless')
    foreach ($configuration in @('Debug','Release')) {
        $preset = 'windows-' + $configuration.ToLowerInvariant()
        Invoke-Checked cmake @('--build','--preset',$preset)
        Invoke-Checked ctest @('--preset',$preset,'--output-on-failure','--output-junit',
            (Join-Path $qa "verify-main-$configuration.xml"))
        Invoke-Checked cmake @('--build','out/windows-headless','--config',$configuration,'--parallel','4')
        Invoke-Checked ctest @('--test-dir','out/windows-headless','-C',$configuration,'--output-on-failure',
            '--output-junit',(Join-Path $qa "verify-headless-$configuration.xml"))
    }
    $bench = Join-Path $root 'out/windows-msvc/bin/Release/StratumMathBench.exe'
    Invoke-Checked $bench @('--verify','--seed','42')
    if ($Benchmark) {
        Invoke-Checked $bench @('--seed','42','--json') |
            Set-Content -Encoding utf8 (Join-Path $qa 'verify-bench-release.json')
    }
} finally {
    Pop-Location
}
