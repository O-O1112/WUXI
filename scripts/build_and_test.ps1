# One-command build & verification for WUXI v0.4.0 (Cortex-M33 + Host Tests + JS Parity)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force -Path $out | Out-Null

$clang = 'C:\Program Files\LLVM\bin\clang.exe'
$canopusInc = Join-Path (Split-Path $root -Parent) 'Canopus\sdk\c'
$inc = Join-Path $root 'include'
$sdk = Join-Path $root 'sdk'

Write-Host '[1/3] Compiling Cortex-M33 objects (-Wall -Wextra -Werror)...'
foreach ($unit in @('overdrive_dsp', 'overdrive_fx', 'wuxi_core', 'overdrive')) {
  & $clang --target=thumbv8m.main-none-eabihf -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard `
    -ffreestanding -fno-builtin -fno-stack-protector -Os -Wall -Wextra -Werror `
    -I $canopusInc -I $inc -I $sdk -c (Join-Path $root "src\$unit.c") -o (Join-Path $out "$unit.o")
  if ($LASTEXITCODE -ne 0) { throw "$unit.c compile failed" }
}

Write-Host '[2/3] Running host C unit tests (DSP + FX/3D + WUXI Core)...'
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
& 'C:\msys64\ucrt64\bin\gcc.exe' -O2 -Wall -Wextra -Werror -I $inc (Join-Path $root 'src\overdrive_dsp.c') (Join-Path $root 'tests\test_dsp.c') -o (Join-Path $out 'test_dsp.exe')
if ($LASTEXITCODE -ne 0) { throw 'test_dsp compile failed' }
& (Join-Path $out 'test_dsp.exe')
if ($LASTEXITCODE -ne 0) { throw 'test_dsp failed' }

& 'C:\msys64\ucrt64\bin\gcc.exe' -O2 -Wall -Wextra -Werror -I $inc (Join-Path $root 'src\overdrive_fx.c') (Join-Path $root 'tests\test_fx.c') -o (Join-Path $out 'test_fx.exe')
if ($LASTEXITCODE -ne 0) { throw 'test_fx compile failed' }
& (Join-Path $out 'test_fx.exe')
if ($LASTEXITCODE -ne 0) { throw 'test_fx failed' }

& 'C:\msys64\ucrt64\bin\gcc.exe' -O2 -Wall -Wextra -Werror -I $inc (Join-Path $root 'src\wuxi_core.c') (Join-Path $root 'src\overdrive_dsp.c') (Join-Path $root 'src\overdrive_fx.c') (Join-Path $root 'tests\test_wuxi.c') -o (Join-Path $out 'test_wuxi.exe')
if ($LASTEXITCODE -ne 0) { throw 'test_wuxi compile failed' }
& (Join-Path $out 'test_wuxi.exe')
if ($LASTEXITCODE -ne 0) { throw 'test_wuxi failed' }

Write-Host '[3/3] Checking JS/C haptic parity...'
$jsUrl = 'file:///' + ((Join-Path $root 'sdk\overdrive.js') -replace '\\', '/')
node --input-type=module -e "import { synthHapticPattern } from '$jsUrl'; const p = synthHapticPattern({ bpm: 120, energy: 80, swingPct: 10, beats: 4 }); const t = p.reduce((a,b)=>a+b,0); if (t !== 2000 || p[0] !== 75 || p[1] !== 475) throw new Error('Mismatch ' + p); console.log('JS/C PARITY PASSED:', JSON.stringify(p));"
if ($LASTEXITCODE -ne 0) { throw 'JS parity check failed' }

Write-Host 'ALL WUXI v0.4.0 CHECKS PASSED.'
Get-Item (Join-Path $out 'overdrive.o'), (Join-Path $out 'overdrive_dsp.o'), (Join-Path $out 'overdrive_fx.o'), (Join-Path $out 'wuxi_core.o') | Select-Object Name, Length
