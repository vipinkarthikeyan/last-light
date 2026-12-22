# Cooks and stages a Win64 build into Saved/Packaged (git-ignored). Run Tools/bake.ps1 first.
param([string]$EngineRoot = $env:UE_ROOT, [string]$Config = 'Development')
$Root = Split-Path $PSScriptRoot
if (-not $EngineRoot) { $EngineRoot = (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9' -ErrorAction SilentlyContinue).InstalledDirectory }
if (-not $EngineRoot) { throw 'Unreal Engine 5.9 not found: pass -EngineRoot.' }
& "$EngineRoot\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Root\LastLight.uproject" -platform=Win64 "-clientconfig=$Config" -build -cook -stage -pak -iostore -unattended -utf8output -nop4 "-stagingdirectory=$Root\Saved\Packaged" "-map=/Engine/Maps/Entry"
exit $LASTEXITCODE
