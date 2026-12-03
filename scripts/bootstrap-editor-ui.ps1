$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$lock = Get-Content -Raw -LiteralPath (Join-Path $root 'cmake/imgui.lock.json') | ConvertFrom-Json
$dir = Join-Path $root ('.deps/cache/imgui-' + $lock.commit)
$git = (Get-Command git.exe -ErrorAction Stop).Source
function Test-Blob([string]$path,[string]$expected) {
    $actual = & $git hash-object --no-filters -- $path
    if ($LASTEXITCODE -ne 0 -or $actual -ne $expected) { throw "Git blob integrity mismatch: $path" }
}
foreach ($entry in $lock.files.PSObject.Properties) {
    $name = $entry.Name
    $destination = Join-Path $dir $name
    [IO.Directory]::CreateDirectory((Split-Path -Parent $destination)) | Out-Null
    if (Test-Path -LiteralPath $destination -PathType Leaf) {
        Test-Blob $destination $entry.Value
        continue
    }
    $tmp = $destination + '.' + [Guid]::NewGuid().ToString('N') + '.pending'
    try {
        $url = 'https://raw.githubusercontent.com/ocornut/imgui/' + $lock.commit + '/' + $name
        & curl.exe --fail --location --show-error --silent --connect-timeout 15 --max-time 180 --proto '=https' --proto-redir '=https' --output $tmp $url
        if ($LASTEXITCODE -ne 0) { throw "Download failed: $name" }
        Test-Blob $tmp $entry.Value
        [IO.File]::Move($tmp,$destination)
    } finally {
        if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp }
    }
}
Write-Host "Verified Dear ImGui $($lock.version), commit $($lock.commit)"
