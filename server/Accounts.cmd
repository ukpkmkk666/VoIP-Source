@echo off
wsl.exe -d VoIP-Lab -u root -- cat /var/lib/voip-lab/accounts
pause