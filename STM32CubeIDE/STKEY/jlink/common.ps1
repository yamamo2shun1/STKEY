# Shared settings for the J-Link helper scripts.
$ErrorActionPreference = 'Stop'

$ProjectRoot = Split-Path -Parent $PSScriptRoot
# U6 is STM32G474CET6 (f63b8a5), DEV_ID 0x469
$JLinkDevice = 'STM32G474CE'
$JLinkSpeed  = 4000

function Find-JLinkExe {
    $candidates = @(
        (Join-Path $env:ProgramFiles 'SEGGER\JLink\JLink.exe'),
        (Join-Path ${env:ProgramFiles(x86)} 'SEGGER\JLink\JLink.exe')
    )
    foreach ($path in $candidates) {
        if ($path -and (Test-Path $path)) { return $path }
    }
    $cmd = Get-Command JLink.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw 'JLink.exe not found. Install the SEGGER J-Link Software and Documentation Pack.'
}

function Find-ArmTool([string]$Name) {
    $dirs = Get-ChildItem -Directory 'C:\ST\STM32CubeIDE_*\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.*.win32_*' -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending
    foreach ($dir in $dirs) {
        $path = Join-Path $dir.FullName "tools\bin\$Name.exe"
        if (Test-Path $path) { return $path }
    }
    $cmd = Get-Command "$Name.exe" -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "$Name.exe not found (GNU Tools for STM32 / STM32CubeIDE)."
}

function Invoke-JLinkScript([string[]]$Commands) {
    $jlink  = Find-JLinkExe
    $script = New-TemporaryFile
    try {
        Set-Content -Path $script -Value ($Commands + 'q') -Encoding ascii
        & $jlink -NoGui 1 -ExitOnError 1 -Device $JLinkDevice -If SWD -Speed $JLinkSpeed -AutoConnect 1 -CommandFile $script
        if ($LASTEXITCODE -ne 0) { throw "JLink.exe failed (exit code $LASTEXITCODE)." }
    }
    finally {
        Remove-Item $script -ErrorAction SilentlyContinue
    }
}
