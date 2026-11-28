# GameHub - faz o OpenRGB abrir como administrador ao entrar no Windows
# (sem administrador ele não enxerga as memórias RAM) e já reabre agora.
# Rodar com: botão direito > "Executar com o PowerShell" (pede permissão de administrador).

$exe = "C:\Program Files\OpenRGB\OpenRGB.exe"
$user = "$env:USERDOMAIN\$env:USERNAME"
$action = New-ScheduledTaskAction -Execute $exe -Argument "--gui --startminimized --server" -WorkingDirectory (Split-Path $exe)
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $user
$principal = New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Highest
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Seconds 0)
Register-ScheduledTask -TaskName "OpenRGB (GameHub)" -Action $action -Trigger $trigger -Principal $principal -Settings $settings `
  -Description "Abre o OpenRGB como administrador, minimizado e com o SDK Server, para o GameHub controlar os LEDs do PC." -Force | Out-Null

# Reabre agora já como administrador
Get-Process -Name OpenRGB -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 2
Start-ScheduledTask -TaskName "OpenRGB (GameHub)"
"ok" | Out-File "$env:TEMP\openrgb_admin_ok.txt" -Encoding utf8
