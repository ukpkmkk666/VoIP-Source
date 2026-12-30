@echo off
cd /d "%~dp0"
wsl.exe -d VoIP-Lab -u root -- docker compose -p voip-lab down
pause