# Builds Pods and writes them where they are linked in external QSPI flash, where their code runs.
# A Pod takes as many 128 KB blocks as it needs. (The Menu can also move a Pod to free space.)
# This stops whatever runs on the board; start EmbrinOS again with run-ram.ps1.
# Internal flash and option bytes are not touched.
param([string[]]$Pods = @('calculator', 'bricks', 'trail', 'paint', 'stopwatch', 'tictac', 'memory', 'stars', 'sound', 'chip', 'controls', 'photos'))

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$store = 0x97000000L
$block = 0x20000L
$blocks = 124  # 15.5 MB; after it come the two copies of embrin.cfg

$bin = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1
if (-not $bin) { throw 'STM32CubeProgrammer not found' }
$cli = $bin.FullName
$loader = Join-Path $bin.DirectoryName 'ExternalLoader\MT25TL01G_STM32H747I-DISCO.stldr'
$connect = @('-c', 'port=SWD', 'mode=UR', 'reset=HWrst', '-el', $loader)

foreach ($pod in $Pods) {
    Push-Location (Join-Path $root "user\pods\$pod")
    try {
        & cmake --preset release | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Configure failed: $pod" }
        & cmake --build --preset release
        if ($LASTEXITCODE -ne 0) { throw "Build failed: $pod" }
    } finally { Pop-Location }

    $kpod = Join-Path $root "user\pods\$pod\build\$pod.kpod"
    $file = [IO.File]::ReadAllBytes($kpod)
    $address = [long][BitConverter]::ToUInt32($file, 12)
    $size = [long][BitConverter]::ToUInt32($file, 16)  # the image; a relocation table may follow it
    $first = [long](($address - $store) / $block)
    $region = $block
    while ($region -lt $size) { $region *= 2 }
    $step = [long][Math]::Max($block, $region / 8)
    $span = [long][Math]::Ceiling($size / $step) * $step / $block
    $offset = $address - $store
    if ($offset -lt 0 -or $offset % ($step) -or $offset % $region + $span * $block -gt $region -or $first + $span -gt $blocks) {
        throw ('{0} is linked for 0x{1:X8}, which does not suit its size' -f $pod, $address)
    }

    # Read the Pod area up to the end of the new Pod and see what is there.
    $old = Join-Path $env:TEMP 'embrin-store.bin'
    & $cli @connect -u ('0x{0:X8}' -f $store) (($first + $span) * $block) $old | Select-String '^Error'
    if ($LASTEXITCODE -ne 0) { throw 'Could not read the flash' }
    $data = [IO.File]::ReadAllBytes($old)
    $ownBlocks = 0
    for ($i = 0; $i -lt $first + $span; ) {
        $taken = 0
        if ([BitConverter]::ToUInt32($data, $i * $block) -eq 0x444F504BL) {
            $length = [long][BitConverter]::ToUInt32($data, $i * $block + 16)
            $taken = [long][Math]::Max(1, [Math]::Ceiling($length / $block))
        }
        if ($i -eq $first) { $ownBlocks = $taken }
        elseif ($taken -and $i + $taken -gt $first -and $i -lt $first + $span) {
            throw ('Another Pod is in the way of {0}. Remove it in the Menu first.' -f $pod)
        }
        $i += [Math]::Max(1, $taken)
    }

    # Only write blocks that are blank or hold the Pod being replaced.
    for ($i = $first + $ownBlocks; $i -lt $first + $span; $i++) {
        for ($at = $i * $block; $at -lt ($i + 1) * $block; $at += 4) {
            if ([BitConverter]::ToUInt32($data, $at) -ne 0xFFFFFFFFL) {
                throw ('The block at 0x{0:X8} holds other data. Not overwriting it.' -f ($store + $i * $block))
            }
        }
    }

    # Pad with blanks to the end of a longer old Pod, so that none of it is left behind.
    $count = [long][Math]::Max([Math]::Ceiling($size / $block), $ownBlocks)
    $length = if ($ownBlocks -gt [Math]::Ceiling($size / $block)) { $count * $block } else { $size }
    $out = New-Object byte[] $length
    for ($i = $size; $i -lt $length; $i++) { $out[$i] = 0xFF }
    [Array]::Copy($file, $out, $size)
    $image = Join-Path (Split-Path $kpod) "$pod.install.bin"
    [IO.File]::WriteAllBytes($image, $out)
    & $cli @connect -w $image ('0x{0:X8}' -f $address) -v | Select-String '^Error|verified'
    if ($LASTEXITCODE -ne 0) { throw "Writing $pod failed" }
    Write-Host ('Installed {0} at 0x{1:X8}' -f $pod, $address)
}
