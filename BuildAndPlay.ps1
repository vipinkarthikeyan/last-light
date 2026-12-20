param(
    [string]$EngineRoot = 'D:\UE_5.9',
    [switch]$Editor,
    [switch]$BuildOnly
)
$ErrorActionPreference = 'Stop'
$projectFile = Join-Path $PSScriptRoot 'LastLight.uproject'
$buildTool = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$editorExe = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
if (!(Test-Path -LiteralPath $buildTool) -or !(Test-Path -LiteralPath $editorExe)) {
    throw 'Unreal Editor and build tools are not available at this path. Wait for UE 5.9 installation to finish, or supply its actual folder using -EngineRoot.'
}
& $buildTool LastLightEditor Win64 Development "-Project=$projectFile" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Unreal build failed (exit $LASTEXITCODE). See compiler output above." }
if ($BuildOnly) { return }
# Invoke directly so Windows paths with spaces remain single arguments.
$launchArgs = @($projectFile, '/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode')
if (!$Editor) { $launchArgs += @('-game', '-windowed', '-ResX=1600', '-ResY=900') }
& $editorExe @launchArgs
