# Deshace la fase 2 (se ejecuta como administrador):
# quita la tarea de inicio y la regla del cortafuegos, cierra y desinstala
# LibreHardwareMonitor y PawnIO.
$ErrorActionPreference = 'Continue'
Unregister-ScheduledTask -TaskName 'PC Monitor - LibreHardwareMonitor' -Confirm:$false -ErrorAction SilentlyContinue
Get-NetFirewallRule -DisplayName 'PC Monitor - bloquear 8085 desde fuera' -ErrorAction SilentlyContinue | Remove-NetFirewallRule
Get-Process LibreHardwareMonitor -ErrorAction SilentlyContinue | Stop-Process -Force
winget uninstall --id LibreHardwareMonitor.LibreHardwareMonitor -e --disable-interactivity
winget uninstall --id namazso.PawnIO -e --disable-interactivity
Write-Host 'Listo. Pulsa Intro para cerrar.'
Read-Host
