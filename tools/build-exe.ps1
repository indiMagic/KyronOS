# Builds tools\bin\hex2kpod.exe, which runs without Python. Needs: pip install pyinstaller cryptography
# The public signing key is built in (to catch a wrong private key); the private key never is.
# Build it again if you make a new key.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$work = Join-Path $env:TEMP 'embrinos-exe'
python -m PyInstaller --onefile --console --noconfirm --clean --log-level WARN --name hex2kpod `
    --distpath "$PSScriptRoot\bin" --workpath "$work\build" --specpath $work `
    --add-data "$PSScriptRoot\kpod-pack.py;tools" `
    --add-data "$PSScriptRoot\kpod-sign.py;tools" `
    --add-data "$root\kernel\services\sign\pubkey.c;kernel/services/sign" `
    --hidden-import cryptography.hazmat.primitives.serialization `
    --hidden-import cryptography.hazmat.primitives.asymmetric.ec `
    --hidden-import cryptography.hazmat.primitives.asymmetric.utils `
    --hidden-import zlib --hidden-import struct `
    "$PSScriptRoot\hex2kpod.py"
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
Get-Item "$PSScriptRoot\bin\hex2kpod.exe" | Select-Object FullName, Length
