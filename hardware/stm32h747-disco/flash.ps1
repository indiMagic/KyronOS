# Writes EmbrinOS into internal flash so it starts at power-up, or undoes that with -Undo.
# Uses only the last 256 KB of bank 2 (0x081C0000), which must be blank or hold EmbrinOS,
# points the Cortex-M7 boot address there and stops the Cortex-M4 starting at power-up, so only
# EmbrinOS runs. Other flash is not written.
# -Undo restores both boot settings; the firmware that was there was never changed.
param([ValidateSet('debug', 'release')][string]$Preset = 'debug', [switch]$Undo)

$ErrorActionPreference = 'Stop'
$address = '0x081C0000'
$cli = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1 -ExpandProperty FullName
if (-not $cli) { $cli = (Get-Command STM32_Programmer_CLI).Source }
$connect = @('-c', 'port=SWD', 'mode=UR', 'reset=HWrst')

# BOOT_CM7_ADD0 holds the top 16 bits of the address.
function Set-BootAddress($value, $shown) {
    & $cli @connect -ob "BOOT_CM7_ADD0=$value" | Select-String '^Error'
    $now = & $cli @connect -ob displ | Select-String 'BOOT_CM7_ADD0'
    if ("$now" -notmatch [regex]::Escape("($shown)")) { throw "Boot address is not $shown : $now" }
    Write-Host "Cortex-M7 now boots from $shown"
}

# BCM4 = 0 leaves the Cortex-M4 halted until software releases it.
function Set-Cm4Boot($value) {
    & $cli @connect -ob "BCM4=$value" | Select-String '^Error'
    $now = & $cli @connect -ob displ | Select-String 'BCM4'
    if ("$now" -notmatch "0x$value") { throw "BCM4 is not $value : $now" }
    Write-Host "Cortex-M4 start at power-up: $(if ($value) { 'on' } else { 'off' })"
}

if ($Undo) {
    Set-Cm4Boot 1
    Set-BootAddress '0x0800' '0x8000000'
    return
}

$build = Join-Path $PSScriptRoot "build\$Preset"
if (-not (Test-Path "$build\embrinos.elf")) { throw "Not built: $build\embrinos.elf" }
& arm-none-eabi-objcopy -O binary "$build\embrinos.elf" "$build\embrinos.bin"
if ($LASTEXITCODE -ne 0) { throw 'objcopy failed' }
& arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -nostdlib "-Wa,-I$build" `
    "-T$PSScriptRoot\linker\stm32h747_flash_boot.ld" "$PSScriptRoot\boot\flash_boot.s" -o "$build\embrinos-flash.elf"
if ($LASTEXITCODE -ne 0) { throw 'Could not build the flash image' }
& arm-none-eabi-objcopy -O binary "$build\embrinos-flash.elf" "$build\embrinos-flash.bin"

$old = "$build\flash-area.bin"
& $cli @connect -u $address 0x40000 $old | Select-String '^Error'
if ($LASTEXITCODE -ne 0) { throw 'Could not read the flash' }
$data = [IO.File]::ReadAllBytes($old)
# KYRONBOOT is the marker written before the system was renamed.
$ours = [Text.Encoding]::ASCII.GetString($data, 8, 10) -cmatch '^(EMBRINBOOT|KYRONBOOT)'
if (-not $ours -and ($data | Where-Object { $_ -ne 0xFF } | Select-Object -First 1) -ne $null) {
    throw "The area at $address holds other data. Not overwriting it."
}

& $cli @connect -w "$build\embrinos-flash.bin" $address -v | Select-String '^Error|verified'
if ($LASTEXITCODE -ne 0) { throw 'Write failed' }
Set-BootAddress '0x081C' '0x81C0000'
Set-Cm4Boot 0
& $cli -c port=SWD mode=UR reset=HWrst -hardRst | Select-String '^Error'
