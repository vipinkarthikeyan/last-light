# Bakes the generated world into Nanite meshes (Content/Baked). Only meshes that changed are rebuilt.
param([string]$EngineRoot=$(if($env:UE_ROOT){$env:UE_ROOT}else{'D:\UE_5.9'}))
$root=Split-Path $PSScriptRoot; $e="$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
New-Item -ItemType Directory -Force "$root\Saved\Bake" | Out-Null
& $e "$root\LastLight.uproject" '/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode' -game -nullrhi -unattended -nosound -nosplash -benchmark -DumpWorld "-abslog=$root/Saved/Logs/BakeDump.log" | Out-Null
$n=(Get-ChildItem "$root\Saved\Bake\*.bin").Count
& $e "$root\LastLight.uproject" -run=BakeWorld -unattended -nullrhi "-abslog=$root/Saved/Logs/Bake.log" | Out-Null
"$n changed; " + ((Select-String -Path "$root/Saved/Logs/Bake.log" -Pattern 'Baked \d+ of.*' | Select-Object -Last 1).Matches.Value)
