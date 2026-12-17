# Builds Pods and writes them into their places in external QSPI flash, where their code runs.
# This stops whatever runs on the board; start KyronOS again with run-ram.ps1.
# Internal flash and option bytes are not touched.
param([string[]]$Pods = @('calculator', 'bricks', 'trail', 'paint', 'stopwatch', 'tictac', 'memory', 'stars', 'sound', 'chip', 'controls', 'photos'))

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$store = 0x97000000L
$placeSize = 0x20000L
$places = 16

$bin = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1
if (-not $bin) { throw 'STM32CubeProgrammer not found' }
$cli = $bin.FullName
$loader = Join-Path $bin.DirectoryName 'ExternalLoader\MT25TL01G_STM32H747I-DISCO.stldr'
$connect = @('-c', 'port=SWD', 'mode=UR', 'reset=HWrst', '-el', $loader)

foreach ($pod in $Pods) {
    Push-Location (Join-Path $root "pods\$pod")
    try {
        & cmake --preset release | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Configure failed: $pod" }
        & cmake --build --preset release
        if ($LASTEXITCODE -ne 0) { throw "Build failed: $pod" }
    } finally { Pop-Location }

    $kpod = Join-Path $root "pods\$pod\build\$pod.kpod"
    $address = [long][BitConverter]::ToUInt32([IO.File]::ReadAllBytes($kpod), 12)
    if ($address -lt $store -or $address -ge $store + $places * $placeSize -or ($address - $store) % $placeSize) {
        throw ('{0} is linked for 0x{1:X8}, which is not a Pod place' -f $pod, $address)
    }

    # Only write a place that is empty or already holds a Pod.
    $old = Join-Path $env:TEMP 'kyron-place.bin'
    & $cli @connect -u ('0x{0:X8}' -f $address) $placeSize $old | Select-String '^Error'
    if ($LASTEXITCODE -ne 0) { throw 'Could not read the flash' }
    $data = [IO.File]::ReadAllBytes($old)
    $isPod = [BitConverter]::ToUInt32($data, 0) -eq 0x444F504BL
    if (-not $isPod -and ($data | Where-Object { $_ -ne 0xFF } | Select-Object -First 1) -ne $null) {
        throw ('The place at 0x{0:X8} holds other data. Not overwriting it.' -f $address)
    }

    $image = Join-Path (Split-Path $kpod) "$pod.install.bin"
    Copy-Item $kpod $image -Force
    & $cli @connect -w $image ('0x{0:X8}' -f $address) -v | Select-String '^Error|verified'
    if ($LASTEXITCODE -ne 0) { throw "Writing $pod failed" }
    Write-Host ('Installed {0} at 0x{1:X8}' -f $pod, $address)
}
