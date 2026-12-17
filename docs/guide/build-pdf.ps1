# Prints guide.html to docs\EmbrinOS_Guide.pdf with Microsoft Edge.
$ErrorActionPreference = 'Stop'
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
$pdf = Join-Path (Split-Path $PSScriptRoot) 'EmbrinOS_Guide.pdf'
$html = ([Uri](Join-Path $PSScriptRoot 'guide.html')).AbsoluteUri
$profile_dir = Join-Path $env:TEMP 'embrin-pdf'
Start-Process $edge -Wait -ArgumentList @('--headless', '--disable-gpu', '--no-pdf-header-footer',
    "--user-data-dir=`"$profile_dir`"", "--print-to-pdf=`"$pdf`"", "`"$html`"")
if (-not (Test-Path $pdf)) { throw 'No PDF was written' }
Get-Item $pdf | Select-Object FullName, Length
