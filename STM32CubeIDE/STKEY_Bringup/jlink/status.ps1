# Read g_bringup and the RCC registers from the running target over SWD
# (the core is not halted).
#   .\jlink\status.ps1 [Debug|Release]
param([string]$Config = 'Debug')

. (Join-Path $PSScriptRoot 'common.ps1')

$elf = Join-Path $ProjectRoot "build\$Config\STKEY_Bringup.elf"
if (-not (Test-Path $elf)) { throw "$elf not found. Build first: cmake --build --preset $Config" }

$nm   = Find-ArmTool 'arm-none-eabi-nm'
$line = & $nm $elf | Where-Object { $_ -match ' g_bringup$' }
if (-not $line) { throw 'Symbol g_bringup not found in ELF.' }
$addr = ($line -split ' ')[0]

Write-Host "g_bringup @ 0x$addr :"
Write-Host '  +00 magic, error, hse_ready, hse_measured_hz'
Write-Host '  +10 sysclk_source, sysclk_hz, css_detected, blink_count'
Write-Host '  +20 usb_init_ok, usb_mounted, usb_suspended, usb_mount_count'
Write-Host '  +30 host_leds, user_sw_presses, keys_sent'
Write-Host 'RCC_CR @ 0x40021000 (HSEON=bit16, HSERDY=bit17, HSEBYP=bit18, CSSON=bit19, PLLRDY=bit25)'
Write-Host 'RCC_CFGR @ 0x40021008 (SWS = bits[3:2], 3 = PLL)'
Write-Host 'RCC_PLLCFGR @ 0x4002100C'
Invoke-JLinkScript @(
    "mem32 0x$addr 0xF",
    'mem32 0x40021000 1',
    'mem32 0x40021008 1',
    'mem32 0x4002100C 1'
)
