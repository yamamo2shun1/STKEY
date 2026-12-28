# Read the status structures from the running target over SWD (the core is
# not halted).
#   .\jlink\status.ps1 [Debug|Release]   # the build that is on the target
param([string]$Config = 'Debug')

. (Join-Path $PSScriptRoot 'common.ps1')

$elf = Join-Path $ProjectRoot "build\$Config\STKEY.elf"
if (-not (Test-Path $elf)) { throw "$elf not found. Build first: cmake --build --preset $Config" }

$nm      = Find-ArmTool 'arm-none-eabi-nm'
$symbols = & $nm $elf

function Get-SymbolAddress([string]$Name) {
    $line = $symbols | Where-Object { $_ -match " $Name$" }
    if (-not $line) { throw "Symbol $Name not found in ELF." }
    return ($line -split ' ')[0]
}

$stkey  = Get-SymbolAddress 'g_stkey'
$keys   = Get-SymbolAddress 'g_keyscan'
$sticks = Get-SymbolAddress 'g_sticks'
$enc    = Get-SymbolAddress 'g_enc'
$leds   = Get-SymbolAddress 'g_leds'

Write-Host "g_stkey @ 0x$stkey :"
Write-Host '  +00 magic (STKM), fw_version, error (0 = OK), hse_ready'
Write-Host '  +10 hse_measured_hz, sysclk_source (3 = PLL), sysclk_hz, css_detected'
Write-Host '  +20 init_ok (bit0 USB, bit1 sticks, bit2 LEDs, bit3 encoders), usb_mounted, usb_suspended, usb_mount_count'
Write-Host '  +30 host_leds, keys_sent, config_reports, config_last_cmd'
Write-Host '  +40 keymap_layout (0 = layout 1), upper_holders, stick_dir[2] (0 UL 1 U 2 UR / 3 L 4 none 5 R / 6 DL 7 D 8 DR)'
Write-Host '  +50 settings_source (1 = from Flash, 2 / 3 = from an older record), settings_seq, settings_saves, settings_errors'
Write-Host '  +60 enc_side (bit n = ENC n+1 right), cc_value left (byte n = ENC n+1), cc_value right, midi_sent'
Write-Host '  +70 reset_flags (RCC_CSR >> 24: bit2 PIN, bit3 BOR, bit4 software, bit5 IWDG), boot_count (1 = first start since power-on)'
Write-Host "g_keyscan @ 0x$keys : magic, scan_count, raw[4], keys[4], enc_sw, unexpected"
Write-Host "g_sticks @ 0x$sticks : magic, init_ok, dma_cycles, adc_errors, raw[4], center[4], center_ok (J1 X, J1 Y, J2 X, J2 Y)"
Write-Host "g_enc @ 0x$enc : magic, init_ok, sample_count, states, position[4], invalid[4]"
Write-Host "g_leds @ 0x$leds : magic, init_ok, frames_sent, dma_errors, busy_skips"
Write-Host 'SCB VTOR @ 0xE000ED08 (0x08008000 = started by the bootloader)'
# J-Link Commander takes the item count in hex.
Invoke-JLinkScript @(
    "mem32 0x$stkey 0x1E",
    "mem32 0x$keys 0xC",
    "mem32 0x$sticks 0xD",
    "mem32 0x$enc 0xC",
    "mem32 0x$leds 5",
    'mem32 0xE000ED08 1'
)
