# Copies a built Pod into a place (0-7) of the SDRAM Pod store over ST-LINK while KyronOS
# is running. Home shows it as an icon.
param([string]$Pod = 'hello', [ValidateRange(0, 7)][int]$Place = 0)

$ErrorActionPreference = 'Stop'
$root = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$kpod = Join-Path $root "pods\$Pod\build\$Pod.kpod"
if (-not (Test-Path $kpod)) { throw "Not built: $kpod" }

$cli = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1 -ExpandProperty FullName
if (-not $cli) { $cli = (Get-Command STM32_Programmer_CLI).Source }

# The programmer picks the file type from the extension.
$bin = Join-Path (Split-Path $kpod) "$Pod.push.bin"
Copy-Item $kpod $bin -Force
& $cli -c port=SWD mode=HOTPLUG -w $bin ('0x{0:X8}' -f (0xD0800000L + $Place * 0x10000L))
if ($LASTEXITCODE -ne 0) { throw 'Push failed' }
