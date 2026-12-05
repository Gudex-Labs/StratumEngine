# Stratum Engine: incremental build, automated QA, then launch.
# Place this file in the project root. Compatible with Windows PowerShell 5.1 and PowerShell 7.
[CmdletBinding()]
param(
    [string]$ProjectRoot = '',
    [string]$ExpectedVersion = '',
    [switch]$DebugBuild,
    [switch]$Headless,
    [switch]$Benchmark,
    [switch]$NoLaunch,
    [switch]$RefreshCameraPatch,
    [switch]$VulkanPreview,
    [switch]$VulkanEditor,
    [switch]$OpenGLEditor,
    [switch]$FinalQA,
    [switch]$UiOnly
)
if ($VulkanEditor -and $OpenGLEditor) { throw 'Choose only one launch API override.' }
if ($UiOnly -and -not $FinalQA) { throw '-UiOnly requires -FinalQA and previously completed native QA.' }
if ($UiOnly -and ($RefreshCameraPatch -or $DebugBuild -or $Headless -or $Benchmark)) { throw '-UiOnly cannot be combined with native build or benchmark options.' }
if ($VulkanEditor -or $FinalQA) { $VulkanPreview = $true }
if ($FinalQA -and -not $UiOnly) { $DebugBuild = $true; $Headless = $true }
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
# Resolve the script location in the script body, not in the param block.
# An explicit -ProjectRoot always takes precedence.
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) {
        $ProjectRoot = $PSScriptRoot
    } elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $ProjectRoot = [System.IO.Path]::GetDirectoryName($MyInvocation.MyCommand.Path)
    } else {
        $ProjectRoot = (Get-Location).Path
    }
}
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    throw 'Cannot determine project root. Pass -ProjectRoot with the full StratumEngine directory path.'
}
if (-not (Test-Path -LiteralPath $ProjectRoot -PathType Container)) {
    throw "Project directory does not exist: $ProjectRoot"
}
$root = (Resolve-Path -LiteralPath $ProjectRoot).ProviderPath
if (-not (Test-Path -LiteralPath (Join-Path $root 'CMakePresets.json') -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $root 'UI\Electron\package.json') -PathType Leaf)) {
    throw "Not a Stratum project root: $root. Pass -ProjectRoot with the full project directory path."
}
$ui = Join-Path $root 'UI\Electron'
$bin = Join-Path $root 'out\windows-msvc\bin\Release'
$bridge = Join-Path $bin 'StratumEditorBridge.exe'
$gpu = Join-Path $bin 'StratumEditorGpuTest.exe'
$source = Join-Path $ui 'native\main.cpp'
$electron = Join-Path $ui 'node_modules\electron\dist\electron.exe'
$stamp = (Get-Date).ToString('yyyyMMdd-HHmmss-fff')
$runName = if ($FinalQA) { "final-$stamp" } else { $stamp }
$logDir = Join-Path $root "out\qa\$runName"
$results = New-Object 'System.Collections.Generic.List[string]'
$oldHwndLog = [Environment]::GetEnvironmentVariable('STRATUM_HWND_TEST_LOG', 'Process')
$success = $false
# Final QA owns only process-local environment variables. Restore all of them
# even on failure. Ordinary Build-And-Run behavior is unchanged.
$qaKeys = @('STRATUM_QA_PROJECT','STRATUM_QA_PROFILE','STRATUM_QA_RESULT','STRATUM_GRAPHICS_API','STRATUM_VULKAN_VALIDATION','STRATUM_EDITOR_DEV','STRATUM_FINAL_HWND_DIR','STRATUM_HWND_BENCH_FILE','STRATUM_NATIVE_CONFIG','STRATUM_HWND_DIAGNOSTICS_FILE')
$qaPrevious = @{}

function Run-Step {
    param([string]$Name, [string]$Program, [string[]]$Arguments = @())
    $log = Join-Path $logDir ($Name + '.log')
    Write-Host "`n=== $Name ===" -ForegroundColor Cyan
    $watch = [Diagnostics.Stopwatch]::StartNew()
    # Native programs often write progress/warnings to stderr. Exit code is authoritative.
    $ErrorActionPreference = 'Continue'
    $PSNativeCommandUseErrorActionPreference = $false
    $null = Get-Command -Name $Program -ErrorAction Stop
    & $Program @Arguments 2>&1 | Tee-Object -FilePath $log | Out-Host
    $code = $LASTEXITCODE
    $watch.Stop()
    if ($code -ne 0) {
        $results.Add("FAIL $Name (exit $code)")
        throw "$Name failed (exit $code). Log: $log"
    }
    if ($Name -like '04-production-ui-*') {
        if (Select-String -LiteralPath $log -Pattern 'Untrusted IPC sender|Graphics API restart in progress|Native bridge offline; use Reconnect|QA graphics switch:' -Quiet) {
            $results.Add("FAIL $Name IPC lifecycle diagnostics")
            throw "Unexpected IPC lifecycle error in $log"
        }
        if (-not (Test-Path -LiteralPath $env:STRATUM_QA_RESULT -PathType Leaf)) { throw "Missing production UI report: $Name" }
        $report = Get-Content -LiteralPath $env:STRATUM_QA_RESULT -Raw | ConvertFrom-Json
        if ($report.result -ne 'PASS') { $results.Add("FAIL $Name report"); throw "Production UI report did not PASS: $Name" }
    }
    $results.Add(('PASS {0} ({1:N1}s)' -f $Name, $watch.Elapsed.TotalSeconds))
    Write-Host "PASS $Name" -ForegroundColor Green
}

# The final QA uses disposable copies, never the active user project/profile.
function New-QACopy([string]$Label) {
    $dir = Join-Path $logDir $Label
    New-Item -ItemType Directory -Path $dir | Out-Null
    $projectDir = Join-Path $dir 'ViewportValidation'
    Copy-Item -LiteralPath (Join-Path $root 'examples\ViewportValidation') -Destination $projectDir -Recurse
    $profile = Join-Path $dir 'profile'
    New-Item -ItemType Directory -Path $profile | Out-Null
    $manifest = Join-Path $projectDir 'ViewportValidation.stratum'
    $m = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    $m.id = [guid]::NewGuid().ToString()
    [IO.File]::WriteAllText($manifest, ($m | ConvertTo-Json -Depth 8), (New-Object System.Text.UTF8Encoding($false)))
    $env:STRATUM_QA_PROJECT = $manifest
    $env:STRATUM_QA_PROFILE = $profile
    return $dir
}
function Set-QAGraphics([string]$Api) {
    $env:STRATUM_GRAPHICS_API = $Api
    if ($Api -eq 'Vulkan') { $env:STRATUM_VULKAN_VALIDATION = '1' }
    else { [Environment]::SetEnvironmentVariable('STRATUM_VULKAN_VALIDATION',$null,'Process') }
}

function Read-Version([string]$Exe) {
    if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { return '' }
    $v = @(& $Exe --version)
    if ($LASTEXITCODE -ne 0) { throw "Cannot read version: $Exe" }
    return (($v -join "`n").Trim())
}

function Refresh-CameraSources {
    # Native inputs in Stage 10.1.05–06. No changes to file contents.
    $files = @(
        'UI\Electron\native\editor_camera.hpp',
        'UI\Electron\native\main.cpp',
        'UI\Electron\native\presentation.hpp',
        'UI\Electron\native\native_swapchain.hpp',
        'UI\Electron\native\gl_swapchain.hpp',
        'UI\Electron\native\editor_overlay.hpp',
        'UI\Electron\native\overlay_batch.hpp',
        'UI\Electron\native\native_viewport.hpp',
        'UI\Electron\native\smoke.cmake',
        'UI\Electron\native\viewport_input.hpp',
        'UI\Electron\native\viewport_policy_tests.cpp',
        'modules\Assets\src\assets.cpp',
        'modules\RenderDemo\src\demo.cpp',
        'modules\RenderDemo\src\preview_materials.hpp',
        'modules\World\include\stratum\world.h',
        'modules\World\src\world.hpp',
        'modules\World\src\module.cpp',
        'modules\World\manifest.json',
        'modules\Renderer\include\stratum\editor_grid.h',
        'modules\Renderer\manifest.json',
        'modules\Renderer\shaders\grid.frag',
        'modules\Renderer\shaders\grid.vert',
        'modules\Renderer\src\device.cpp',
        'modules\Renderer\src\device.hpp',
        'modules\Renderer\src\graphics_backend.hpp',
        'modules\Renderer\include\stratum\graphics.h',
        'modules\Renderer\src\dispatch.hpp',
        'modules\Renderer\src\frame.cpp',
        'modules\Renderer\src\module.cpp',
        'modules\Renderer\src\resources.cpp',
        'modules\Renderer\include\stratum\render_pipeline.h',
        'modules\Renderer\shaders\resolve.frag',
        'modules\Renderer\include\stratum\editor_lighting.h',
        'modules\Renderer\shaders\scene.frag',
        'modules\Renderer\shaders\shadow.vert',
        'modules\Renderer\shaders\shadow.frag',
        'modules\Renderer\shaders\sky.frag',
        'tools\RenderLab\gpu_checks.cpp',
        'tests\render\render_tests.cpp',
        'modules\World\src\world.cpp',
        'tests\render\profile.cmake',
        'tests\world\world_tests.cpp',
        'tests\world\CMakeLists.txt'
    )
    foreach ($rel in $files) {
        if (-not (Test-Path -LiteralPath (Join-Path $root $rel) -PathType Leaf)) {
            throw "Missing Stage 10.1 camera patch file: $rel. Extract the complete patch to the project root."
        }
    }
    foreach ($rel in $files) { (Get-Item -LiteralPath (Join-Path $root $rel)).LastWriteTime = Get-Date }
    Write-Host 'Refreshed timestamps of Stage 10.1 camera native inputs only.' -ForegroundColor Yellow
}

Push-Location $root
try {
    if (-not (Test-Path -LiteralPath (Join-Path $root 'CMakePresets.json') -PathType Leaf)) { throw "Not a Stratum project root: $root" }
    New-Item -ItemType Directory -Path $logDir -Force | Out-Null
    if ($FinalQA) {
        foreach ($key in $qaKeys) { $qaPrevious[$key] = [Environment]::GetEnvironmentVariable($key,'Process') }
        foreach ($key in $qaKeys) { [Environment]::SetEnvironmentVariable($key,$null,'Process') }
    }
    $requiredTools = if ($UiOnly) { @('node.exe','npm.cmd') } else { @('cmake.exe','ctest.exe','node.exe','npm.cmd') }
    foreach ($tool in $requiredTools) {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "Required command not found: $tool" }
    }
    if (-not (Test-Path -LiteralPath $electron -PathType Leaf)) { throw 'Electron dependencies missing. Run npm ci (or npm install if no lockfile) in UI\Electron.' }
    $running = @(Get-Process -Name 'StratumEditorBridge','StratumEditorGpuTest','StratumEditor','StratumVulkanPreview','StratumEditorBridgeVulkan' -ErrorAction SilentlyContinue)
    if ($running.Count -gt 0) { throw 'Close Stratum Editor and any GPU test windows before building. No processes were terminated.' }
    $text = Get-Content -LiteralPath $source -Raw
    $match = [regex]::Match($text, 'constexpr\s+auto\s+version\s*=\s*"(0\.1\.0-editor\.hwnd\.\d+)"')
    if (-not $match.Success) { throw "Cannot locate native version constant in $source" }
    $sourceVersion = $match.Groups[1].Value
    if ($ExpectedVersion -and $ExpectedVersion -ne $sourceVersion) { throw "Source version is $sourceVersion; expected $ExpectedVersion. Re-extract the complete correct patch before building." }
    $ExpectedVersion = $sourceVersion
    $installed = Read-Version $bridge
    $installedGpu = Read-Version $gpu
    Write-Host "Root: $root`nSource: $ExpectedVersion`nBridge before build: $installed`nGPU test before build: $installedGpu`nLogs: $logDir"
    if ($UiOnly) {
        if ($installed -ne $ExpectedVersion -or $installedGpu -ne $ExpectedVersion -or
            (Read-Version (Join-Path $bin 'StratumEditorBridgeVulkan.exe')) -ne '0.1.0-editor.hwnd.8-vulkan.1') {
            throw 'Native build missing or stale. Run Build-And-Run.ps1 -FinalQA first.'
        }
        $results.Add('SKIP native build, CTest, baseline and soak (explicit -UiOnly; retain previous full QA)')
    } else {
    $stale = ($installed -ne $ExpectedVersion -or $installedGpu -ne $ExpectedVersion)
    if ($RefreshCameraPatch -or ($stale -and $ExpectedVersion -in @('0.1.0-editor.hwnd.3','0.1.0-editor.hwnd.4','0.1.0-editor.hwnd.5','0.1.0-editor.hwnd.6','0.1.0-editor.hwnd.7','0.1.0-editor.hwnd.8'))) { Refresh-CameraSources }
    elseif ($stale) { (Get-Item -LiteralPath $source).LastWriteTime = Get-Date }

    # Refresh only changed native grid inputs once per content revision. ZIP
    # archives can carry timestamps older than the compiled MSVC objects.
    $gridInputs = @('modules\Renderer\include\stratum\editor_grid.h','modules\Renderer\include\stratum\editor_grid_policy.hpp','modules\Renderer\src\frame.cpp','modules\Renderer\src\device.hpp','modules\RenderDemo\src\demo.cpp','modules\World\src\world.cpp','modules\World\src\world.hpp','tools\VulkanPreview\provider.hpp','tools\VulkanPreview\lighting_policy.hpp','tools\VulkanPreview\preview_device.hpp','tools\VulkanPreview\shared_world_tests.cpp','tests\world\world_tests.cpp','tests\render\grid_policy_tests.cpp','tests\render\CMakeLists.txt','tools\VulkanPreview\CMakeLists.txt')
    $gridHashes = ($gridInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $gridStamp = Join-Path $root 'out\grid09-inputs.sha256'
    if (-not (Test-Path -LiteralPath $gridStamp) -or (Get-Content -LiteralPath $gridStamp -Raw).Trim() -ne $gridHashes) {
        foreach ($relative in $gridInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Set-Content -LiteralPath $gridStamp -Value $gridHashes -Encoding ascii
        Write-Host 'Refreshed changed Stage 10.1.09 grid inputs.' -ForegroundColor Yellow
    }
    $pickInputs = @('modules\World\src\world.cpp','modules\World\src\selection_geometry.hpp','modules\World\include\stratum\world_preview_geometry.hpp','modules\RenderDemo\src\primitives.hpp','UI\Electron\native\native_viewport.hpp','UI\Electron\native\viewport_idle_tests.cpp','tests\world\world_tests.cpp','tests\world\CMakeLists.txt')
    $pickHashes = ($pickInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $pickStamp = Join-Path $root 'out\pick10-inputs.sha256'
    if (-not (Test-Path -LiteralPath $pickStamp) -or (Get-Content -LiteralPath $pickStamp -Raw).Trim() -ne $pickHashes) {
        foreach ($relative in $pickInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Set-Content -LiteralPath $pickStamp -Value $pickHashes -Encoding ascii
        Write-Host 'Refreshed changed Stage 10.1.10 selection inputs.' -ForegroundColor Yellow
    }
    $translateInputs = @('tools\VulkanPreview\editor_integration_tests.cpp','modules\World\src\world.cpp','UI\Electron\native\native_viewport.hpp','UI\Electron\native\viewport_idle_tests.cpp','tests\world\world_tests.cpp','tests\world\CMakeLists.txt')
    $translateHashes = ($translateInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $translateStamp = Join-Path $root 'out\translate11-inputs.sha256'
    if (-not (Test-Path -LiteralPath $translateStamp) -or (Get-Content -LiteralPath $translateStamp -Raw).Trim() -ne $translateHashes) {
        foreach ($relative in $translateInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Set-Content -LiteralPath $translateStamp -Value $translateHashes -Encoding ascii
        Write-Host 'Refreshed changed Stage 10.1.11 translate inputs.' -ForegroundColor Yellow
    }
    $rotationInputs = @('modules\World\src\world.hpp','modules\World\src\world.cpp','UI\Electron\native\native_viewport.hpp','UI\Electron\native\viewport_idle_tests.cpp','tests\world\world_tests.cpp','tests\world\CMakeLists.txt','tools\VulkanPreview\editor_integration_tests.cpp')
    $rotationHashes = ($rotationInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $rotationStamp = Join-Path $root 'out\rotation12-inputs.sha256'
    if (-not (Test-Path -LiteralPath $rotationStamp) -or (Get-Content -LiteralPath $rotationStamp -Raw).Trim() -ne $rotationHashes) {
        foreach ($relative in $rotationInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Set-Content -LiteralPath $rotationStamp -Value $rotationHashes -Encoding ascii
        Write-Host 'Refreshed changed Stage 10.1.12 rotation inputs.' -ForegroundColor Yellow
    }
    $scaleInputs = @('modules\World\src\world.hpp','modules\World\src\world.cpp','UI\Electron\native\native_viewport.hpp','UI\Electron\native\overlay_batch.hpp','UI\Electron\native\viewport_idle_tests.cpp','tests\world\world_tests.cpp','tests\world\CMakeLists.txt','tools\VulkanPreview\editor_session.hpp','tools\VulkanPreview\editor_integration_tests.cpp')
    $scaleHashes = ($scaleInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $scaleStamp = Join-Path $root 'out\scale13-inputs.sha256'
    if (-not (Test-Path -LiteralPath $scaleStamp) -or (Get-Content -LiteralPath $scaleStamp -Raw).Trim() -ne $scaleHashes) {
        foreach ($relative in $scaleInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Set-Content -LiteralPath $scaleStamp -Value $scaleHashes -Encoding ascii
        Write-Host 'Refreshed changed Stage 10.1.13 scale inputs.' -ForegroundColor Yellow
    }
    $toolbarInputs = @('tests\materials\CMakeLists.txt','tools\VulkanPreview\preview_device.hpp','tools\VulkanPreview\CMakeLists.txt','UI\Electron\native\CMakeLists.txt','tools\VulkanPreview\shaders\lighting.glsl','UI\Electron\native\vulkan_material_preview.hpp','modules\Renderer\include\stratum\renderer.h','modules\Renderer\src\frame.cpp','modules\Renderer\shaders\scene.frag','modules\RenderDemo\src\demo.cpp','modules\RenderDemo\src\external_texture_cache.hpp','tools\VulkanPreview\provider.hpp','tools\VulkanPreview\shaders\preview.frag','UI\Electron\native\main.cpp','UI\Electron\native\native_viewport.hpp','UI\Electron\native\vulkan_editor_surface.hpp','UI\Electron\native\viewport_idle_tests.cpp','tools\VulkanPreview\shared_world_tests.cpp')
    $toolbarHashes = ($toolbarInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $toolbarStamp = Join-Path $root 'out\toolbar14-inputs.sha256'
    if (-not (Test-Path -LiteralPath $toolbarStamp) -or (Get-Content -LiteralPath $toolbarStamp -Raw).Trim() -ne $toolbarHashes) {
        foreach ($relative in $toolbarInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Set-Content -LiteralPath $toolbarStamp -Value $toolbarHashes -Encoding ascii
    }
    # Stage 12.2: ZIP timestamps may predate MSVC outputs even when the
    # decoder bytes changed. Refresh this small native group by content.
    $textureInputs = @('modules\Materials\include\stratum\material_asset.hpp','modules\Renderer\src\device.hpp','modules\Renderer\src\device.cpp','modules\Renderer\src\resources.cpp','modules\Renderer\src\module.cpp','modules\Renderer\manifest.json','modules\Renderer\CMakeLists.txt','modules\Assets\include\stratum\material_asset_service.h','modules\Assets\src\module.cpp','modules\Assets\manifest.json','modules\World\include\stratum\world_material_link.h','modules\World\src\module.cpp','modules\World\src\world.cpp','modules\World\src\world.hpp','modules\World\src\brush_components.cpp','modules\World\manifest.json','tools\VulkanPreview\provider_tests.cpp','modules\RenderDemo\include\stratum\render_demo_preview.h','modules\RenderDemo\manifest.json','tests\materials\material_tests.cpp','modules\Assets\src\texture_import.cpp','modules\Assets\src\texture_import.hpp','modules\Assets\src\texture_pixels.hpp','modules\Assets\src\assets.cpp','modules\Assets\include\stratum\texture_asset.h','modules\Assets\CMakeLists.txt','tests\materials\texture_pixels_tests.cpp','tests\materials\CMakeLists.txt')
    $textureInputs += @('cmake\Dependencies.cmake','tests\materials\materialx_foundation_tests.cpp','modules\Materials\CMakeLists.txt','modules\Assets\src\assets.hpp','modules\Renderer\src\validation.hpp')
    $textureInputs += @('modules\Assets\include\stratum\texture_settings.hpp','modules\Assets\src\texture_container.hpp','modules\Renderer\include\stratum\renderer.h','modules\Renderer\include\stratum\texture_sampler.hpp','modules\Renderer\src\dispatch.hpp','modules\RenderDemo\src\demo.cpp','modules\RenderDemo\src\external_texture_cache.hpp','tools\VulkanPreview\provider.hpp','tools\VulkanPreview\preview_device.hpp','UI\Electron\native\main.cpp','tests\render\render_tests.cpp')
    $textureInputs += @('modules\Materials\include\stratum\materialx_asset.hpp','modules\Materials\src\materialx_asset.cpp','tests\materials\materialx_asset_tests.cpp','tests\materials\materialx_asset_sdk.cmake')
    $textureInputs += @('modules\Renderer\include\stratum\materialx_graphics.h','modules\Renderer\src\frame.cpp')
    $textureInputs += @('tools\VulkanPreview\materialx_vk_bindings.hpp','tools\VulkanPreview\materialx_vk_preview.inc','UI\Electron\native\vulkan_material_preview.hpp','UI\Electron\native\CMakeLists.txt','tools\VulkanPreview\CMakeLists.txt','tools\VulkanPreview\materialx_capture_tests.cpp')
    $textureHashes = ($textureInputs | ForEach-Object { (Get-FileHash -LiteralPath (Join-Path $root $_) -Algorithm SHA256).Hash }) -join ':'
    $textureStamp = Join-Path $root 'out\texture12-inputs.sha256'
    $textureChanged = (-not (Test-Path -LiteralPath $textureStamp) -or (Get-Content -LiteralPath $textureStamp -Raw).Trim() -ne $textureHashes)
    if ($textureChanged) {
        foreach ($relative in $textureInputs) { (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date }
        Write-Host 'Refreshed changed Stage 12.2 texture inputs.' -ForegroundColor Yellow
    }
    $vkOption = '-DSTRATUM_VULKAN_PREVIEW=OFF'
    if ($VulkanPreview) {
        $sdk = [Environment]::GetEnvironmentVariable('VULKAN_SDK', 'Process')
        if ([string]::IsNullOrWhiteSpace($sdk)) { throw 'VULKAN_SDK is not set. Install the x64 Vulkan SDK from https://vulkan.lunarg.com/sdk/home and reopen PowerShell.' }
        if (-not (Test-Path -LiteralPath (Join-Path $sdk 'Bin\glslc.exe') -PathType Leaf) -or
            -not (Test-Path -LiteralPath (Join-Path $sdk 'Include\vulkan\vulkan.h') -PathType Leaf) -or
            -not (Test-Path -LiteralPath (Join-Path $sdk 'Lib\vulkan-1.lib') -PathType Leaf)) { throw 'Vulkan SDK is incomplete: glslc, headers or vulkan-1.lib missing.' }
        $vkExpected = '0.1.0-vulkan-preview.3c2'
        $vkBridgeExpected = '0.1.0-editor.hwnd.8-vulkan.1'
        $vkBridge = Join-Path $bin 'StratumEditorBridgeVulkan.exe'
        $vkExe = Join-Path $bin 'StratumVulkanPreview.exe'
        $vkSource = Join-Path $root 'tools\VulkanPreview\main.cpp'
        if (-not (Get-Content -LiteralPath $vkSource -Raw).Contains($vkExpected)) { throw 'Vulkan lighting source missing. Extract the complete patch.' }
        if ((Read-Version $vkExe) -ne $vkExpected -or (Read-Version $vkBridge) -ne $vkBridgeExpected) {
            foreach ($relative in @('tools\VulkanPreview\main.cpp','tools\VulkanPreview\preview_device.hpp','tools\VulkanPreview\shared_world_tests.cpp','tools\VulkanPreview\provider_tests.cpp','UI\Electron\native\main.cpp','UI\Electron\native\vulkan_editor_surface.hpp','UI\Electron\native\CMakeLists.txt','tools\VulkanPreview\provider.hpp','tools\VulkanPreview\lighting_policy.hpp','tools\VulkanPreview\lighting_policy_tests.cpp','tools\VulkanPreview\editor_policy.hpp','tools\VulkanPreview\editor_policy_tests.cpp','tools\VulkanPreview\editor_integration_tests.cpp','tools\VulkanPreview\editor_session.hpp','tools\VulkanPreview\editor_window.hpp','UI\Electron\native\native_viewport.hpp','tools\VulkanPreview\CMakeLists.txt')) {
                (Get-Item -LiteralPath (Join-Path $root $relative)).LastWriteTime = Get-Date
            }
            Write-Host 'Refreshed changed Vulkan source timestamps.' -ForegroundColor Yellow
        }
        $vkOption = '-DSTRATUM_VULKAN_PREVIEW=ON' 
        Write-Host "Experimental Vulkan preview enabled: $sdk"
    } else {
        $results.Add('SKIP Vulkan HWND preview (use -VulkanPreview; OpenGL editor unchanged)')
    }
    Run-Step '01-configure' 'cmake.exe' @('--preset','windows-msvc','-DSTRATUM_RENDER_GPU_TESTS=ON','-DBUILD_TESTING=ON',$vkOption)
    Run-Step '02-release-build' 'cmake.exe' @('--build','--preset','windows-release')
    if ($textureChanged) { Set-Content -LiteralPath $textureStamp -Value $textureHashes -Encoding ascii }
    $actual = Read-Version $bridge
    $actualGpu = Read-Version $gpu
    if ($actual -ne $ExpectedVersion -or $actualGpu -ne $ExpectedVersion) {
        Write-Host 'Stale native executable after build. Retrying targeted timestamp refresh once.' -ForegroundColor Yellow
        if ($ExpectedVersion -in @('0.1.0-editor.hwnd.3','0.1.0-editor.hwnd.4','0.1.0-editor.hwnd.5','0.1.0-editor.hwnd.6','0.1.0-editor.hwnd.7','0.1.0-editor.hwnd.8')) { Refresh-CameraSources }
        else { (Get-Item -LiteralPath $source).LastWriteTime = Get-Date }
        Run-Step '02b-release-retry' 'cmake.exe' @('--build','--preset','windows-release')
        $actual = Read-Version $bridge
        $actualGpu = Read-Version $gpu
    }
    "Expected: $ExpectedVersion`nBridge: $actual`nGPU test: $actualGpu" | Set-Content -LiteralPath (Join-Path $logDir 'versions.txt') -Encoding UTF8
    if ($actual -ne $ExpectedVersion -or $actualGpu -ne $ExpectedVersion) { throw "Native version mismatch: expected $ExpectedVersion, bridge=$actual, GPU test=$actualGpu. Check extracted source and MSBuild output." }
    $results.Add("PASS native versions ($ExpectedVersion)")
    if ($VulkanPreview) {
        $vkExe = Join-Path $bin 'StratumVulkanPreview.exe'
        $vkVersion = Read-Version $vkExe
        if ($vkVersion -ne $vkExpected) { throw "Unexpected Vulkan preview version: $vkVersion" }
        if ((Read-Version $vkBridge) -ne $vkBridgeExpected) { throw "Unexpected Vulkan bridge version" }
        $results.Add("PASS Vulkan bridge version ($vkBridgeExpected)")
        Run-Step '03a-vulkan-preview' 'ctest.exe' @('--preset','windows-release','-R','^vulkan[.](preview|gallery|editor)_hwnd$','--output-on-failure','--no-tests=error','-V')
    }
    Run-Step '03-release-ctest' 'ctest.exe' @('--preset','windows-release','--output-on-failure','--no-tests=error','-E','^vulkan[.](preview|gallery|editor)_hwnd$')
    if ($DebugBuild) {
        Run-Step '04-debug-build' 'cmake.exe' @('--build','--preset','windows-debug')
        Run-Step '05-debug-ctest' 'ctest.exe' @('--preset','windows-debug','--output-on-failure','--no-tests=error')
    }
    if ($Headless) {
        Run-Step '06-headless-configure' 'cmake.exe' @('--preset','windows-headless','-DBUILD_TESTING=ON','-DSTRATUM_VULKAN_PREVIEW=OFF')
        $headlessDir = Join-Path $root 'out\windows-headless'
        Run-Step '07-headless-build' 'cmake.exe' @('--build',$headlessDir,'--config','Release','--parallel','4')
        Run-Step '08-headless-ctest' 'ctest.exe' @('--test-dir',$headlessDir,'-C','Release','--output-on-failure','--no-tests=error')
    }
    } # native compilation and CTest
    Set-Location -LiteralPath $ui
    Run-Step '10-node-tests' 'npm.cmd' @('test')
    Run-Step '11-typecheck' 'npm.cmd' @('run','typecheck')
    Run-Step '12-vite-build' 'npm.cmd' @('run','build')
    if (-not $UiOnly) {
    # All current functional native tests use the dedicated GPU diagnostic executable.
    # The production bridge is tested separately by native-hwnd.cjs.
    foreach ($test in @('native-live','native-viewport','native-grid','native-soak','native-world','native-tools','native-assets','native-levels','native-brush','native-source-gallery')) {
        $testFile = Join-Path $ui "tests\$test.cjs"
        if (-not (Test-Path -LiteralPath $testFile -PathType Leaf)) { throw "Missing test: $testFile" }
        Run-Step $test 'node.exe' @($testFile,$gpu)
    }
    if ($Benchmark) { Run-Step 'native-perf-diagnostic' 'node.exe' @((Join-Path $ui 'tests\native-perf.cjs'),$gpu,'30') }
    $hwndResult = Join-Path $logDir 'hwnd-result.json'
    $env:STRATUM_HWND_TEST_LOG = $hwndResult
    Run-Step 'native-hwnd' $electron @((Join-Path $ui 'tests\native-hwnd.cjs'))
    $hwnd = Get-Content -LiteralPath $hwndResult -Raw | ConvertFrom-Json
    if ($hwnd.result -ne 'PASS') { throw "Native HWND result is not PASS: $hwndResult" }
    $results.Add('PASS native HWND result JSON')
    Run-Step 'native-materialx-editor' $electron @((Join-Path $ui 'tests\native-mx-editor.cjs'))
    if ($VulkanPreview) {
        $vkHwndResult = Join-Path $logDir 'hwnd-vulkan-result.json'
        $env:STRATUM_HWND_TEST_LOG = $vkHwndResult
        Run-Step 'native-hwnd-vulkan' $electron @((Join-Path $ui 'tests\native-hwnd.cjs'),'--vulkan')
        $vkHwnd = Get-Content -LiteralPath $vkHwndResult -Raw | ConvertFrom-Json
        if ($vkHwnd.result -ne 'PASS') { throw "Native Vulkan HWND result is not PASS: $vkHwndResult" }
        $results.Add('PASS native Vulkan HWND result JSON')
        Run-Step 'native-materialx-editor-vulkan' $electron @((Join-Path $ui 'tests\native-mx-editor.cjs'),'--vulkan')
    }
    } # prior native functional and HWND regression
    if ($FinalQA) {
        Set-Location -LiteralPath $root
        [Environment]::SetEnvironmentVariable('STRATUM_HWND_TEST_LOG',$null,'Process')
        if (-not $UiOnly) {
            Run-Step '02-validation-and-baseline' 'node.exe' @((Join-Path $ui 'tests\native-final-viewport.cjs'),$gpu,(Join-Path $logDir 'offscreen'))
        }
        foreach ($api in @('OpenGL','Vulkan')) {
            Set-QAGraphics $api
            if (-not $UiOnly) {
                $env:STRATUM_FINAL_HWND_DIR = Join-Path $logDir "soak-$api"
                $soakArgs = @((Join-Path $ui 'tests\native-final-hwnd.cjs'))
                if ($api -eq 'Vulkan') { $soakArgs += '--vulkan' }
                Run-Step "03-soak-$api" $electron $soakArgs
                [Environment]::SetEnvironmentVariable('STRATUM_FINAL_HWND_DIR',$null,'Process')
            }
            $copy = New-QACopy "ui-$api"
            $env:STRATUM_QA_RESULT = Join-Path $copy 'result.json'
            Run-Step "04-production-ui-$api" $electron @($ui)
            foreach ($key in @('STRATUM_QA_PROJECT','STRATUM_QA_PROFILE','STRATUM_QA_RESULT')) { [Environment]::SetEnvironmentVariable($key,$null,'Process') }
        }
        if (-not $NoLaunch) {
            $copy = New-QACopy 'manual'
            $launchApi = if ($VulkanEditor) { 'Vulkan' } else { 'OpenGL' }
            Set-QAGraphics $launchApi
            Start-Process -FilePath $electron -ArgumentList '.' -WorkingDirectory $ui | Out-Null
            $results.Add("Manual editor launch requested: $launchApi; $copy")
        }
    }
    $success = $true
} catch {
    $results.Add("STOP: $($_.Exception.Message)")
    $results.Add("LOCATION: $($_.InvocationInfo.PositionMessage)")
    Write-Host "`nFAILED: $($_.Exception.Message)" -ForegroundColor Red
} finally {
    [Environment]::SetEnvironmentVariable('STRATUM_HWND_TEST_LOG', $oldHwndLog, 'Process')
    if ($FinalQA) { foreach ($key in $qaPrevious.Keys) { [Environment]::SetEnvironmentVariable($key,$qaPrevious[$key],'Process') } }
    if (Test-Path -LiteralPath $logDir -PathType Container) {
        @("Stratum QA: $stamp", "Success: $success") + @($results.ToArray()) | Set-Content -LiteralPath (Join-Path $logDir 'summary.txt') -Encoding UTF8
        Write-Host "`nSummary: $logDir\summary.txt"
        $results | ForEach-Object { Write-Host $_ }
    }
    Pop-Location
}
if (-not $success) { exit 1 }
if (-not $NoLaunch -and -not $FinalQA) {
    Write-Host "`nAll automated checks passed. Launching production Electron build for manual HWND QA." -ForegroundColor Green
    # npm start uses the just-built dist, without Vite dev server.
    # Remove inherited dev flag for the child only, then restore caller environment.
    $oldDev = [Environment]::GetEnvironmentVariable('STRATUM_EDITOR_DEV','Process')
    $oldApi = [Environment]::GetEnvironmentVariable('STRATUM_GRAPHICS_API','Process')
    $oldValidation = [Environment]::GetEnvironmentVariable('STRATUM_VULKAN_VALIDATION','Process')
    try {
        [Environment]::SetEnvironmentVariable('STRATUM_EDITOR_DEV',$null,'Process')
        if ($VulkanEditor) { $env:STRATUM_GRAPHICS_API = 'Vulkan'; $env:STRATUM_VULKAN_VALIDATION = '1' }
        elseif ($OpenGLEditor) { $env:STRATUM_GRAPHICS_API = 'OpenGL' }
        else { [Environment]::SetEnvironmentVariable('STRATUM_GRAPHICS_API',$null,'Process') }
        Start-Process -FilePath $electron -ArgumentList '.' -WorkingDirectory $ui | Out-Null
    } finally {
        [Environment]::SetEnvironmentVariable('STRATUM_EDITOR_DEV',$oldDev,'Process')
        [Environment]::SetEnvironmentVariable('STRATUM_GRAPHICS_API',$oldApi,'Process')
        [Environment]::SetEnvironmentVariable('STRATUM_VULKAN_VALIDATION',$oldValidation,'Process')
    }
}
exit 0
