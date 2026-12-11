# Program the bring-up firmware over SWD with J-Link, then reset and run.
#   .\jlink\flash.ps1            # build/Debug/STKEY_Bringup.hex
#   .\jlink\flash.ps1 Release
param([string]$Config = 'Debug')

. (Join-Path $PSScriptRoot 'common.ps1')

$hex = Join-Path $ProjectRoot "build\$Config\STKEY_Bringup.hex"
if (-not (Test-Path $hex)) { throw "$hex not found. Build first: cmake --build --preset $Config" }

Invoke-JLinkScript @(
    'r',
    'h',
    "loadfile `"$hex`"",   # J-Link verifies the programmed flash
    'r',
    'g'
)
