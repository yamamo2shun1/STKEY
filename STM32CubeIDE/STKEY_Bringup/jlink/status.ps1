# Read g_bringup, g_keyscan, g_sticks, g_leds, g_enc and the RCC registers from the running target
# over SWD (the core is not halted).
#   .\jlink\status.ps1 [Debug|Release]
param([string]$Config = 'Debug')

. (Join-Path $PSScriptRoot 'common.ps1')

$elf = Join-Path $ProjectRoot "build\$Config\STKEY_Bringup.elf"
if (-not (Test-Path $elf)) { throw "$elf not found. Build first: cmake --build --preset $Config" }

$nm      = Find-ArmTool 'arm-none-eabi-nm'
$symbols = & $nm $elf

function Get-SymbolAddress([string]$Name) {
    $line = $symbols | Where-Object { $_ -match " $Name$" }
    if (-not $line) { throw "Symbol $Name not found in ELF." }
    return ($line -split ' ')[0]
}

$bringup = Get-SymbolAddress 'g_bringup'
$keyscan = Get-SymbolAddress 'g_keyscan'
$sticks  = Get-SymbolAddress 'g_sticks'
$leds    = Get-SymbolAddress 'g_leds'
$enc     = Get-SymbolAddress 'g_enc'

Write-Host "g_bringup @ 0x$bringup :"
Write-Host '  +00 magic, error, hse_ready, hse_measured_hz'
Write-Host '  +10 sysclk_source, sysclk_hz, css_detected, blink_count'
Write-Host '  +20 usb_init_ok, usb_mounted, usb_suspended, usb_mount_count'
Write-Host '  +30 host_leds, user_sw_presses, keys_sent'
Write-Host "g_keyscan @ 0x$keyscan :"
Write-Host '  +00 magic, scan_count, raw[0], raw[1]'
Write-Host '  +10 raw[2], raw[3], keys[0], keys[1]'
Write-Host '  +20 keys[2], keys[3], seen[0], seen[1]'
Write-Host '  +30 seen[2], seen[3], enc_sw, enc_sw_seen'
Write-Host '  +40 seen_count, unexpected'
Write-Host "g_sticks @ 0x$sticks (order J1 X, J1 Y, J2 X, J2 Y) :"
Write-Host '  +00 magic, init_ok, dma_cycles, adc_errors'
Write-Host '  +10 raw[4]'
Write-Host '  +20 center[4]'
Write-Host '  +30 min[4]'
Write-Host '  +40 max[4]'
Write-Host "g_leds @ 0x$leds :"
Write-Host '  +00 magic, init_ok, frames_sent, dma_errors'
Write-Host '  +10 busy_skips, phase'
Write-Host "g_enc @ 0x$enc (arrays ENC1..ENC4) :"
Write-Host '  +00 magic, init_ok, sample_count, states (2 bits each, A=bit1 B=bit0)'
Write-Host '  +10 position[4] (signed)'
Write-Host '  +20 cw[4]'
Write-Host '  +30 ccw[4]'
Write-Host '  +40 invalid[4]'
Write-Host '  +50 rest_seen[4] (bit n = state n held 100ms)'
Write-Host '  +60 midi_sent, midi_dropped'
Write-Host 'RCC_CR @ 0x40021000 (HSEON=bit16, HSERDY=bit17, HSEBYP=bit18, CSSON=bit19, PLLRDY=bit25)'
Write-Host 'RCC_CFGR @ 0x40021008 (SWS = bits[3:2], 3 = PLL)'
Write-Host 'RCC_PLLCFGR @ 0x4002100C'
# J-Link Commander takes the item count in hex.
Invoke-JLinkScript @(
    "mem32 0x$bringup 0xF",
    "mem32 0x$keyscan 0x12",
    "mem32 0x$sticks 0x14",
    "mem32 0x$leds 6",
    "mem32 0x$enc 0x1A",
    'mem32 0x40021000 1',
    'mem32 0x40021008 1',
    'mem32 0x4002100C 1'
)
