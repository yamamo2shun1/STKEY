# Read g_boot, the boot metadata and FLASH_OPTR from the running target
# over SWD (the core is not halted). g_boot is only filled in UF2 mode.
#   .\jlink\status.ps1 [Release|Debug]
param([string]$Config = 'Release')

. (Join-Path $PSScriptRoot 'common.ps1')

$elf = Join-Path $ProjectRoot "build\$Config\STKEY_Boot.elf"
if (-not (Test-Path $elf)) { throw "$elf not found. Build first: cmake --build --preset $Config" }

$nm   = Find-ArmTool 'arm-none-eabi-nm'
$line = & $nm $elf | Where-Object { $_ -match ' g_boot$' }
if (-not $line) { throw 'Symbol g_boot not found in ELF.' }
$boot = ($line -split ' ')[0]

Write-Host "g_boot @ 0x$boot :"
Write-Host '  +00 magic, entry_reason (1 = SW42, 2 = no valid app, 3 = app request), app_check, page_size'
Write-Host '  +10 usb_init_ok, usb_mounted, blocks_written, blocks_expected'
Write-Host '  +20 blocks_duplicate, blocks_rejected, flash_errors, image_size'
Write-Host '  +30 image_crc, complete (1 = done, 2 = metadata write failed)'
Write-Host '  app_check: 0 OK, 1 OK (no metadata), 2 no vector table, 3 metadata invalid, 4 update unfinished, 5 CRC mismatch'
Write-Host 'Metadata @ 0x0807F000 : magic, version, state, app_base, image_size, image_crc'
Write-Host 'Application vector table @ 0x08008000 : SP, Reset_Handler'
Write-Host 'FLASH_OPTR @ 0x40022020 (DBANK = bit22)'
# J-Link Commander takes the item count in hex.
Invoke-JLinkScript @(
    "mem32 0x$boot 0xE",
    'mem32 0x0807F000 6',
    'mem32 0x08008000 2',
    'mem32 0x40022020 1'
)
