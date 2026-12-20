@echo off
setlocal
set "ENGINE=D:\UE_5.9\Engine"
if not exist "%ENGINE%\Binaries\Win64\UnrealEditor.exe" (
    echo Unreal Engine 5.9 could not be found at "%ENGINE%".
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
