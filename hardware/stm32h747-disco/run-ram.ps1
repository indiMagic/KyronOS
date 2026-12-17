# Loads the firmware into RAM over ST-LINK and starts it. Flash and option bytes are not touched.
param([ValidateSet('debug', 'release')][string]$Preset = 'debug')

$ErrorActionPreference = 'Stop'
$elf = Join-Path $PSScriptRoot "build\$Preset\embrinos.elf"
if (-not (Test-Path $elf)) { throw "Not built: $elf" }

# Refuse to load anything that has a section in flash.
$headers = & arm-none-eabi-objdump -h $elf
if ($LASTEXITCODE -ne 0) { throw 'arm-none-eabi-objdump failed' }
if ($headers -match '^\s*\d+\s+\S+\s+[0-9a-f]{8}\s+([0-9a-f]{8}\s+)?08[01][0-9a-f]{5}\s') {
    throw 'This ELF places data in flash. Not loading.'
}

$cli = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1 -ExpandProperty FullName
if (-not $cli) { $cli = (Get-Command STM32_Programmer_CLI).Source }

# Reset and halt the Cortex-M7, load into RAM, start from the RAM vector table.
& $cli -c port=SWD mode=UR reset=HWrst -w $elf -s 0x24000000
if ($LASTEXITCODE -ne 0) { throw 'Load failed' }

# The Cortex-M4 is not touched: it starts its own firmware from flash bank 2 after the reset.
