# Program the bring-up firmware over SWD with J-Link, then reset and run.
#   .\jlink\flash.ps1            # build/Debug/STKEY_Bringup.hex
#   .\jlink\flash.ps1 Release
#   .\jlink\flash.ps1 Release-App   # for the UF2 bootloader (0x08008000)
# Debug / Release overwrite the UF2 bootloader. For the *-App builds the
# bootloader must already be programmed; the boot metadata page is erased so
# that the bootloader starts the application without a CRC check.
param([string]$Config = 'Debug')

. (Join-Path $PSScriptRoot 'common.ps1')

$hex = Join-Path $ProjectRoot "build\$Config\STKEY_Bringup.hex"
if (-not (Test-Path $hex)) { throw "$hex not found. Build first: cmake --build --preset $Config" }

$commands = @('r', 'h')
if ($Config -like '*-App') {
    $commands += 'erase 0x0807F000 0x08080000'   # boot metadata (STKEY_Boot/Core/Inc/boot_config.h)
}
$commands += @(
    "loadfile `"$hex`"",   # J-Link verifies the programmed flash
    'r',
    'g'
)
Invoke-JLinkScript $commands
