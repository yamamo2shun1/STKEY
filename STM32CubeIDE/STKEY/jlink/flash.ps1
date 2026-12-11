# Program the firmware over SWD with J-Link, then reset and run.
#   .\jlink\flash.ps1            # build/Debug/STKEY.hex
#   .\jlink\flash.ps1 Release
# The UF2 bootloader (STKEY_Boot) must already be programmed: the firmware
# starts at 0x08008000. The boot metadata page is erased so that the
# bootloader starts the firmware without a CRC check. Settings
# (0x0807B000 - 0x0807EFFF) are left as they are.
param([string]$Config = 'Debug')

. (Join-Path $PSScriptRoot 'common.ps1')

$hex = Join-Path $ProjectRoot "build\$Config\STKEY.hex"
if (-not (Test-Path $hex)) { throw "$hex not found. Build first: cmake --build --preset $Config" }

Invoke-JLinkScript @(
    'r',
    'h',
    'erase 0x0807F000 0x08080000',   # boot metadata (STKEY_Boot/Core/Inc/boot_config.h)
    "loadfile `"$hex`"",             # J-Link verifies the programmed flash
    'r',
    'g'
)
