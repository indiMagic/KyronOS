# Copies a built Pod into the Pod slot in SDRAM over ST-LINK while KyronOS is running.
param([string]$Pod = 'hello')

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
& $cli -c port=SWD mode=HOTPLUG -w $bin 0xD0400000
if ($LASTEXITCODE -ne 0) { throw 'Push failed' }
