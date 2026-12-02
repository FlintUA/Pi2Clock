# Build the G2 firmware (firmware/pico2w_g2). This script never flashes a board.
# Output: <BuildDirectory>\pi2clock_g2.uf2, copied to the G2 prototype Pico with BOOTSEL.
param([string]$BuildDirectory = 'C:\pico_clock_compile\g2-firmware')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$homeSdk = Join-Path $env:USERPROFILE '.pico-sdk'
$sdk = Join-Path $homeSdk 'sdk\2.3.1'
$cmake = Join-Path $homeSdk 'cmake\v4.3.4\bin\cmake.exe'
$examples = Join-Path $homeSdk 'pico-examples'   # Bluetooth configuration (0.9.0), as build-clock-bt.ps1
$source = Join-Path $root 'firmware\pico2w_g2'
$build = [IO.Path]::GetFullPath($BuildDirectory)
function Find-PicoTool([string]$relativeRoot, [string]$fileName) {
    $directory = Join-Path $homeSdk $relativeRoot
    if (-not (Test-Path $directory)) { throw "Pico SDK tool directory missing: $directory" }
    $tool = Get-ChildItem -Path $directory -Filter $fileName -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($null -eq $tool) { throw "Cannot find $fileName in $directory" }
    return $tool.FullName
}
if (-not (Test-Path $cmake)) { throw "CMake missing: $cmake" }
if (-not (Test-Path $sdk)) { throw "Pico SDK missing: $sdk" }
if (-not (Test-Path (Join-Path $examples 'bluetooth\config\btstack_config_common.h'))) { throw "pico-examples missing from $examples" }
$gcc = Find-PicoTool 'toolchain' 'arm-none-eabi-gcc.exe'
$gxx = Join-Path (Split-Path $gcc -Parent) 'arm-none-eabi-g++.exe'
$ninja = Find-PicoTool 'ninja' 'ninja.exe'
$pioasm = Find-PicoTool 'tools' 'pioasm.exe'
$picotool = Find-PicoTool 'picotool' 'picotool.exe'
$env:PATH = "$(Split-Path $gcc -Parent);$(Split-Path $ninja -Parent);$env:PATH"
$options = @(
    '-S',$source,'-B',$build,'-G','Ninja',
    '-DPICO_BOARD=pico2_w','-DPICO_PLATFORM=rp2350-arm-s',"-DPICO_SDK_PATH=$sdk","-DPICO_EXAMPLES_PATH=$examples",
    "-DCMAKE_MAKE_PROGRAM=$ninja","-DCMAKE_C_COMPILER=$gcc","-DCMAKE_CXX_COMPILER=$gxx","-DCMAKE_ASM_COMPILER=$gcc",
    "-Dpioasm_DIR=$(Split-Path $pioasm -Parent)","-Dpicotool_DIR=$(Split-Path $picotool -Parent)"
)
& $cmake @options
if ($LASTEXITCODE -ne 0) { throw "G2 configure failed: $LASTEXITCODE" }
& $cmake --build $build --target pi2clock_g2
if ($LASTEXITCODE -ne 0) { throw "G2 build failed: $LASTEXITCODE" }
$uf2 = Join-Path $build 'pi2clock_g2.uf2'
if (-not (Test-Path $uf2)) { throw "UF2 missing: $uf2" }
Write-Host "[G2-BUILD] Firmware: $uf2" -ForegroundColor Green
