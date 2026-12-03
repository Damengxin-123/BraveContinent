@echo off
setlocal
chcp 65001 >nul
set "SERVER=%~dp0LoginServer\build\Release\BraveContinentLogin.exe"
set "SAVED=%~dp0Project\Saved\LoginServer"
set "DATABASE=%SAVED%\accounts.db"

if not exist "%SERVER%" (
    echo 找不到账号服务程序。请先构建 LoginServer。
    exit /b 1
)
if not exist "%SAVED%" mkdir "%SAVED%"
"%SERVER%" serve "%DATABASE%" 17880
exit /b %errorlevel%
