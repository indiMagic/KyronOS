# Writes EmbrinOS into internal flash so that it runs in place from there, with the code at
# 0x08000000, and points the Cortex-M7 boot address there. It writes only the first 1.75 MB of
# flash (up to 0x081BFFFF), which must be blank or hold an earlier image from this script. The 256 KB
# area at 0x081C0000 (the older image of flash.ps1) is not touched and stays as a fallback: run
# flash.ps1 to boot it again. The Cortex-M4 stays halted at power-up.
param([switch]$Build)

$ErrorActionPreference = 'Stop'
$address = '0x08000000'
$limit = 0x1C0000
$cli = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1 -ExpandProperty FullName
if (-not $cli) { $cli = (Get-Command STM32_Programmer_CLI).Source }
$connect = @('-c', 'port=SWD', 'mode=UR', 'reset=HWrst')

if ($Build) {
    & cmake --preset xip | Out-Null
    & cmake --build --preset xip
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
}
$out = Join-Path $PSScriptRoot 'build\xip'
$elf = "$out\embrinos.elf"
if (-not (Test-Path $elf)) { throw "Not built: $elf (run with -Build)" }
& arm-none-eabi-objcopy -O binary $elf "$out\embrinos-xip.bin"
if ($LASTEXITCODE -ne 0) { throw 'objcopy failed' }
$image = Get-Item "$out\embrinos-xip.bin"
if ($image.Length -gt $limit) { throw "The image is $($image.Length) bytes; only $limit fit before 0x081C0000." }
if ([Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($image.FullName)) -cnotmatch 'EMBRINXIP') { throw 'Not an XIP image (no marker).' }

# The target area must be blank or hold an image of this kind.
$old = "$out\flash-area.bin"
& $cli @connect -u $address $limit $old | Select-String '^Error'
if ($LASTEXITCODE -ne 0) { throw 'Could not read the flash' }
$data = [IO.File]::ReadAllBytes($old)
$ours = [Text.Encoding]::ASCII.GetString($data) -cmatch 'EMBRINXIP'
$blank = -not ($data | Where-Object { $_ -ne 0xFF } | Select-Object -First 1)
if (-not $ours -and -not $blank) { throw "The flash from $address holds other data. Not overwriting it." }

Write-Host "Writing $($image.Length) bytes to $address ..."
& $cli @connect -w $image.FullName $address -v | Select-String '^Error|verified'
if ($LASTEXITCODE -ne 0) { throw 'Write failed' }

# BOOT_CM7_ADD0 holds the top 16 bits of the address.
& $cli @connect -ob 'BOOT_CM7_ADD0=0x0800' | Select-String '^Error'
$now = & $cli @connect -ob displ | Select-String 'BOOT_CM7_ADD0'
if ("$now" -notmatch [regex]::Escape('(0x8000000)')) { throw "Boot address is not 0x8000000 : $now" }
Write-Host 'Cortex-M7 now boots from 0x8000000 (running in place)'
& $cli -c port=SWD mode=UR reset=HWrst -hardRst | Select-String '^Error'
