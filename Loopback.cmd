@echo off
setlocal
set "app=%~dp0VoIP.exe"
if not exist "%app%" set "app=%~dp0Windows-x64\VoIP.exe"
if not exist "%app%" set "app=%~dp0dist\VoIP.exe"
if not exist "%app%" (
    echo VoIP.exe missing. Extract the complete VoIP-Windows-x64.zip first.
    pause
    exit /b 1
)
start "" "%app%" --test --fixture
start "" "%app%" --test --fixture --zjy

