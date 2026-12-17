# Writes embrin.cfg into its place in QSPI flash, over the older of the two copies, so that one
# good copy always remains. It takes effect when EmbrinOS next starts. This resets the board.
# It only writes a block that is blank or already holds a copy.
param([string]$File = (Join-Path $PSScriptRoot 'embrin.cfg'))

$ErrorActionPreference = 'Stop'
$bin = Get-ChildItem "$env:LOCALAPPDATA\stm32cube\bundles\programmer\*\bin\STM32_Programmer_CLI.exe" -ErrorAction SilentlyContinue |
    Sort-Object { [version]($_.Directory.Parent.Name -replace '\+.*') } | Select-Object -Last 1
if (-not $bin) { throw 'STM32CubeProgrammer not found' }
$cli = $bin.FullName
$loader = Join-Path $bin.DirectoryName 'ExternalLoader\MT25TL01G_STM32H747I-DISCO.stldr'
$connect = @('-c', 'port=SWD', 'mode=UR', 'reset=HWrst', '-el', $loader)
$addresses = @(0x97F80000L, 0x97FA0000L)  # blocks 124 and 125 of the Pod area
$temp = Join-Path $env:TEMP 'embrin-config.bin'

$sequence = @(0, 0)
for ($i = 0; $i -lt 2; $i++) {
    & $cli @connect -u ('0x{0:X8}' -f $addresses[$i]) 0x20000 $temp | Select-String '^Error'
    if ($LASTEXITCODE -ne 0) { throw 'Could not read the flash' }
    $data = [IO.File]::ReadAllBytes($temp)
    if ([BitConverter]::ToUInt32($data, 0) -eq 0x47464345L) {
        $sequence[$i] = [BitConverter]::ToUInt32($data, 4)
    } elseif ($data | Where-Object { $_ -ne 0xFF } | Select-Object -First 1) {
        throw ('The block at 0x{0:X8} holds other data. Not overwriting it.' -f $addresses[$i])
    }
}
$target = if ($sequence[0] -le $sequence[1]) { 0 } else { 1 }
$next = [Math]::Max($sequence[0], $sequence[1]) + 1
python (Join-Path $PSScriptRoot '..\..\tools\make-config.py') $File $temp $next
if ($LASTEXITCODE -ne 0) { throw 'Could not make the record' }
& $cli @connect -w $temp ('0x{0:X8}' -f $addresses[$target]) -v | Select-String '^Error|verified'
if ($LASTEXITCODE -ne 0) { throw 'Write failed' }
& $cli -c port=SWD mode=UR reset=HWrst -hardRst | Select-String '^Error'
Write-Host "embrin.cfg written (copy $($target + 1), version $next)"
