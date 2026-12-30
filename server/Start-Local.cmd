@echo off
cd /d "%~dp0"
set "nodeExe=node.exe"
if exist "D:\VoIP-Lab\Tools\node-v24.12.0-win-x64\node.exe" set "nodeExe=D:\VoIP-Lab\Tools\node-v24.12.0-win-x64\node.exe"
"%nodeExe%" start.js local
pause