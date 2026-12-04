@echo off
setlocal
set "EDITOR_EXE=I:\TOOL\UE5\UE_5.9\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
set "PROJECT_FILE=%~dp0BraveContinent.uproject"
if not exist "%PROJECT_FILE%" goto :missing
if not exist "%EDITOR_EXE%" goto :missing

for %%I in ("%EDITOR_EXE%") do set "UE_BIN=%%~dpI"
set "FAB_DIR=%UE_BIN%..\..\Plugins\Fab"
set "DISABLED_PLUGINS="
if exist "%FAB_DIR%\Fab.uplugin" (
    "%ProgramFiles%\PowerShell\7\pwsh.exe" -NoProfile -Command "try { $engine = Get-Content -Raw -LiteralPath (Join-Path $env:UE_BIN 'UnrealEditor.modules') -ErrorAction Stop | ConvertFrom-Json; $fab = Get-Content -Raw -LiteralPath (Join-Path $env:FAB_DIR 'Binaries/Win64/UnrealEditor.modules') -ErrorAction Stop | ConvertFrom-Json; if ($engine.BuildId -and $engine.BuildId -eq $fab.BuildId) { exit 0 } } catch { }; exit 1"
    if errorlevel 1 set "DISABLED_PLUGINS=Fab"
)
if exist "%~dp0Plugins\NiagaraChinese\NiagaraChinese.uplugin" if not exist "%~dp0Plugins\NiagaraChinese\Binaries\Win64\UnrealEditor.modules" (
    if defined DISABLED_PLUGINS (set "DISABLED_PLUGINS=%DISABLED_PLUGINS%,NiagaraChinese") else set "DISABLED_PLUGINS=NiagaraChinese"
)
set "PLUGIN_OPTION="
if defined DISABLED_PLUGINS set "PLUGIN_OPTION=-DisablePlugins=%DISABLED_PLUGINS%"
start "" "%EDITOR_EXE%" "%PROJECT_FILE%" -NoGlobalShaderDDC %PLUGIN_OPTION%
exit /b %errorlevel%

:missing
echo Could not find the editor or project. Expected paths:
echo "%EDITOR_EXE%"
echo "%PROJECT_FILE%"
pause
exit /b 1
