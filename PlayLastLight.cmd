@echo off
setlocal
rem Finds Unreal Engine 5.9 (UE_ROOT, or the registered engine), builds the game module if needed, plays.
set "ROOT=%UE_ROOT%"
if not defined ROOT for /f "tokens=2,*" %%A in ('reg query "HKCU\SOFTWARE\Epic Games\Unreal Engine\Builds" /v 5.9 2^>nul ^| find "5.9"') do set "ROOT=%%B"
if not defined ROOT for /f "tokens=2,*" %%A in ('reg query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.9" /v InstalledDirectory 2^>nul ^| find "InstalledDirectory"') do set "ROOT=%%B"
if not defined ROOT set "ROOT=%ProgramFiles%\Epic Games\UE_5.9"
set "ENGINE=%ROOT%\Engine"
if not exist "%ENGINE%\Binaries\Win64\UnrealEditor.exe" (
    echo Unreal Engine 5.9 could not be found at "%ROOT%".
    echo Install it from the Epic Games Launcher, or set UE_ROOT to the folder that contains Engine\.
    pause
    exit /b 1
)
if not exist "%~dp0Binaries\Win64\UnrealEditor-LastLight.dll" (
    call "%ENGINE%\Build\BatchFiles\Build.bat" LastLightEditor Win64 Development "-Project=%~dp0LastLight.uproject" -WaitMutex
    if errorlevel 1 (
        pause
        exit /b 1
    )
)
start "Last Light" "%ENGINE%\Binaries\Win64\UnrealEditor.exe" "%~dp0LastLight.uproject" "/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode" -game -windowed -ResX=1600 -ResY=900
