# Prints the log from the ST-LINK virtual COM port. Stop with Ctrl+C.
param([string]$Port)

$ErrorActionPreference = 'Stop'
if (-not $Port) {
    $dev = Get-PnpDevice -PresentOnly -Class Ports | Where-Object FriendlyName -match 'STLink Virtual COM' |
        Select-Object -First 1
    if (-not $dev -or $dev.FriendlyName -notmatch '\((COM\d+)\)') { throw 'No ST-LINK virtual COM port found' }
    $Port = $Matches[1]
}

$serial = New-Object System.IO.Ports.SerialPort $Port, 115200
$serial.Open()
Write-Host "Listening on $Port at 115200"
try {
    while ($true) {
        Write-Host -NoNewline $serial.ReadExisting()
        Start-Sleep -Milliseconds 50
    }
} finally {
    $serial.Close()
}
