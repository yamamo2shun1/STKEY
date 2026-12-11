# Program the UF2 bootloader over SWD with J-Link, then reset and run.
# Only the bootloader region (0x08000000 - 0x08007FFF) is written; the
# application, settings and metadata are left as they are.
#   .\jlink\flash.ps1            # build/Release/STKEY_Boot.hex
#   .\jlink\flash.ps1 Debug
param([string]$Config = 'Release')

. (Join-Path $PSScriptRoot 'common.ps1')

$hex = Join-Path $ProjectRoot "build\$Config\STKEY_Boot.hex"
if (-not (Test-Path $hex)) { throw "$hex not found. Build first: cmake --build --preset $Config" }

Invoke-JLinkScript @(
    'r',
    'h',
    "loadfile `"$hex`"",   # J-Link verifies the programmed flash
    'r',
    'g'
)
