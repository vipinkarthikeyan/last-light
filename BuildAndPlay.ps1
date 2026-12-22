param(
    # Folder that contains Engine\ (e.g. 'C:\Program Files\Epic Games\UE_5.9'). Optional: see Find-Engine.
    [string]$EngineRoot = '',
    [switch]$Editor,
    [switch]$BuildOnly
)
$ErrorActionPreference = 'Stop'
$projectFile = Join-Path $PSScriptRoot 'LastLight.uproject'

# The engine: -EngineRoot, else $env:UE_ROOT, else the version the .uproject names, looked up the way
# the Epic launcher and UnrealVersionSelector register engines (source builds, then launcher installs).
function Find-Engine {
    if ($EngineRoot) { return $EngineRoot }
    if ($env:UE_ROOT) { return $env:UE_ROOT }
    $version = (Get-Content -Raw -LiteralPath $projectFile | ConvertFrom-Json).EngineAssociation
    $builds = Get-ItemProperty -Path 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($builds -and $builds.$version) { return $builds.$version }
    $installed = Get-ItemProperty -Path "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$version" -ErrorAction SilentlyContinue
    if ($installed -and $installed.InstalledDirectory) { return $installed.InstalledDirectory }
    return "$env:ProgramFiles\Epic Games\UE_$version"
}
$EngineRoot = Find-Engine
$buildTool = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$editorExe = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
if (!(Test-Path -LiteralPath $buildTool) -or !(Test-Path -LiteralPath $editorExe)) {
    throw "Unreal Engine 5.9 was not found at '$EngineRoot'. Install it from the Epic Games Launcher, or pass -EngineRoot <folder> (or set UE_ROOT)."
}
& $buildTool LastLightEditor Win64 Development "-Project=$projectFile" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Unreal build failed (exit $LASTEXITCODE). See compiler output above." }
if ($BuildOnly) { return }
# First run, or the world code changed: bake the generated scenery to Nanite.
$baked = Join-Path $PSScriptRoot 'Content\Baked'
$stamp = Join-Path $PSScriptRoot 'Saved\Bake\used.txt'
$module = Join-Path $PSScriptRoot 'Binaries\Win64\UnrealEditor-LastLight.dll'
if (!(Test-Path $baked) -or !(Test-Path $stamp) -or (Get-Item $module).LastWriteTime -gt (Get-Item $stamp).LastWriteTime) {
    Write-Host 'Baking the world (a few minutes the first time, seconds after that)...'
    & (Join-Path $PSScriptRoot 'Tools\bake.ps1') -EngineRoot $EngineRoot
}
# Invoke directly so Windows paths with spaces remain single arguments.
$launchArgs = @($projectFile, '/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode')
if (!$Editor) { $launchArgs += @('-game', '-windowed', '-ResX=1600', '-ResY=900') }
& $editorExe @launchArgs
