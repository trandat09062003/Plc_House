@echo off
setlocal
cd /d "%~dp0"
echo ==========================================================
echo   DOI IP PLC S7-1200 TU DONG THEO MANG NHA KHACH (1 CLICK)
echo ==========================================================
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ips = Get-NetIPAddress -AddressFamily IPv4 | Where-Object { $_.InterfaceAlias -notlike '*Loopback*' -and $_.InterfaceAlias -notlike '*WSL*' -and $_.IPAddress -notlike '169.254.*' };" ^
  "$cand = ($ips | Where-Object { $_.InterfaceAlias -like 'Ethernet*' } | Select-Object -First 1);" ^
  "if (-not $cand) { $cand = ($ips | Select-Object -First 1) };" ^
  "$defIp = if ($cand) { ($cand.IPAddress -split '\.')[0..2] -join '.' | ForEach-Object { $_ + '.200' } } else { '192.168.1.200' };" ^
  "Write-Host ('Mang phat hien tren may tinh: ' + ($cand.IPAddress) + ' (' + ($cand.InterfaceAlias) + ')') -ForegroundColor Cyan;" ^
  "$in = Read-Host ('Nhap IP moi cho PLC [Enter = ' + $defIp + ']');" ^
  "$newIp = if ([string]::IsNullOrWhiteSpace($in)) { $defIp } else { $in.Trim() };" ^
  "Write-Host ('Dang nap IP ' + $newIp + ' xuong PLC (neu TIA Portal mo hay bam Yes to all)...') -ForegroundColor Yellow;" ^
  "& '.\TiaDeploy.exe' AUTO $newIp;" ^
  "if ($LASTEXITCODE -eq 0) { Write-Host ('[OK] PLC da doi sang IP ' + $newIp + '! Nho doi IP PLC trong HMI thanh ' + $newIp + ' neu khac .1.200') -ForegroundColor Green } else { Write-Host '[LOI] Kiem tra day LAN cam tu Laptop vao Switch/PLC!' -ForegroundColor Red }"
pause

