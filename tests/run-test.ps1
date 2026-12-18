# Compila y ejecuta la prueba de lecturas, y comprueba que el mod compila
# igual que lo haria Windhawk. No instala nada ni toca la barra de tareas.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$cc = 'C:\Program Files\Windhawk\Compiler\bin\clang++.exe'
$whInclude = 'C:\Program Files\Windhawk\Compiler\include'
$whLib = 'C:\Program Files\Windhawk\Engine\1.7.3\64\windhawk.lib'
$out = Join-Path $env:TEMP 'windhawk-pc-monitor-test'
New-Item -ItemType Directory -Force $out | Out-Null
$libs = '-lgdiplus','-lshell32','-lcomctl32','-luser32','-lgdi32','-ladvapi32','-lpdh','-liphlpapi','-ldxgi','-lwinhttp'
$common = '-std=c++23','-target','x86_64-w64-mingw32','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00','-DNTDDI_VERSION=0x0A000008','-D__USE_MINGW_ANSI_STDIO=0','-O2'

Write-Host '1) Compilando el mod como lo hace Windhawk (DLL)...'
& $cc @common -shared -DWH_MOD -include windhawk_api.h -I $whInclude "$root\mod\pc-monitor-taskbar.wh.cpp" $whLib @libs -o "$out\mod-test.dll"
if ($LASTEXITCODE -ne 0) { throw 'El mod no compila' }
Write-Host '   OK'

Write-Host '2) Compilando y ejecutando la prueba de lecturas...'
& $cc @common "$root\tests\metrics-test.cpp" @libs -static -o "$out\metrics-test.exe"
if ($LASTEXITCODE -ne 0) { throw 'La prueba no compila' }
& "$out\metrics-test.exe"
