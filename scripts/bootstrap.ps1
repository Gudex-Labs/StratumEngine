param([switch]$Headless)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$lock = Get-Content -Raw -LiteralPath (Join-Path $root 'cmake/dependencies.lock.json') | ConvertFrom-Json
$cache = Join-Path $root '.deps/cache'
[IO.Directory]::CreateDirectory($cache) | Out-Null
$packages = @($lock.json, $lock.materialx)
if (-not $Headless) { $packages += @($lock.sdl, $lock.directxtex) }

foreach ($package in $packages) {
    $destination = Join-Path $cache $package.filename
    if (Test-Path -LiteralPath $destination -PathType Leaf) {
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $destination).Hash
        if ($actual -ne $package.sha256) { throw "SHA-256 mismatch for $destination" }
        Write-Host "Verified $($package.filename)"
        continue
    }
    $temporary = $destination + '.' + [Guid]::NewGuid().ToString('N') + '.pending'
    try {
        $timeout = if ($package -eq $lock.materialx) { '1800' } else { '180' }
        $download = @('--fail', '--location', '--show-error', '--silent', '--connect-timeout', '15',
            '--max-time', $timeout, '--proto', '=https', '--proto-redir', '=https', '--output',
            $temporary, $package.url)
        & curl.exe @download
        if ($LASTEXITCODE -ne 0) { throw "Download failed for $($package.filename), exit $LASTEXITCODE" }
        $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $temporary).Hash
        if ($actual -ne $package.sha256) { throw "SHA-256 mismatch for $($package.filename)" }
        [IO.File]::Move($temporary, $destination)
        Write-Host "Downloaded and verified $($package.filename)"
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary }
    }
}

if (-not $Headless) { & (Join-Path $PSScriptRoot 'bootstrap-editor-ui.ps1') }
