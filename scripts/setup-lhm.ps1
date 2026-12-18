# Configura LibreHardwareMonitor para el mod (se ejecuta como administrador):
# - copia la configuracion (solo CPU, escondido, sin servidor web)
# - crea la tarea "PC Monitor - LibreHardwareMonitor" que lo abre al iniciar sesion
# - lo arranca ahora
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$log = Join-Path $root 'logs\setup-lhm.log'
New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
Start-Transcript -Path $log -Force | Out-Null
try {
    $exe = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter LibreHardwareMonitor.exe |
        Select-Object -First 1
    if (-not $exe) { throw 'No se encuentra LibreHardwareMonitor.exe' }
    Write-Host "Programa: $($exe.FullName)"

    Get-Process LibreHardwareMonitor -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Seconds 1
    Copy-Item (Join-Path $root 'config\LibreHardwareMonitor.config') (Join-Path $exe.DirectoryName 'LibreHardwareMonitor.config') -Force

    # Cortafuegos: nadie de fuera de este PC puede conectarse al puerto 8085.
    Get-NetFirewallRule -DisplayName 'PC Monitor - bloquear 8085 desde fuera' -ErrorAction SilentlyContinue | Remove-NetFirewallRule
    New-NetFirewallRule -DisplayName 'PC Monitor - bloquear 8085 desde fuera' -Direction Inbound -Protocol TCP `
        -LocalPort 8085 -Action Block -Profile Any | Out-Null
    Write-Host 'Cortafuegos: bloqueado el puerto 8085 desde otros equipos'

    $user = "$env:USERDOMAIN\$env:USERNAME"
    $action = New-ScheduledTaskAction -Execute $exe.FullName -WorkingDirectory $exe.DirectoryName
    $trigger = New-ScheduledTaskTrigger -AtLogOn -User $user
    $principal = New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Highest
    $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero)
    Register-ScheduledTask -TaskName 'PC Monitor - LibreHardwareMonitor' -Action $action -Trigger $trigger -Principal $principal -Settings $settings -Force | Out-Null
    Start-ScheduledTask -TaskName 'PC Monitor - LibreHardwareMonitor'
    Start-Sleep -Seconds 8

    Get-NetTCPConnection -LocalPort 8085 -State Listen -ErrorAction SilentlyContinue |
        ForEach-Object { Write-Host "Escuchando en $($_.LocalAddress):8085" }
    try {
        $r = Invoke-WebRequest -UseBasicParsing -Uri 'http://127.0.0.1:8085/data.json' -TimeoutSec 5
        Set-Content -Path (Join-Path $root 'logs\data.json') -Value $r.Content -Encoding UTF8
        Write-Host "data.json: $($r.Content.Length) caracteres"
    } catch { Write-Host "AVISO: no responde data.json: $_" }
    Write-Host 'OK'
} catch {
    Write-Host "ERROR: $_"
} finally {
    Stop-Transcript | Out-Null
}
