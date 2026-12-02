param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [string[]]$EngineArgs = @()
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$editor = Join-Path $root "out/windows-msvc/bin/$Configuration/StratumEditor.exe"
if (-not (Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw "Editor artifact is missing. Run scripts/build.ps1 -Configuration $Configuration."
}
& $editor @EngineArgs
if ($LASTEXITCODE -ne 0) { throw "Editor exited with status $LASTEXITCODE" }
