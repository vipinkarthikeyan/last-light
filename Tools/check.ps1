# Every automated gameplay check, headless, three at a time. Prints one line per check and any engine errors.
param([string]$EngineRoot=$(if($env:UE_ROOT){$env:UE_ROOT}else{'D:\UE_5.9'}),[string]$Only='')
$root=Split-Path $PSScriptRoot; $e="$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$checks=[ordered]@{Expedition='Expedition check';Infected='Infected checks';Ragdoll='(Ragdoll|React|Knockdown).*(PASS|FAIL)';Dogs='Dog.*(PASS|FAIL)';Water='Water.*(PASS|FAIL)';CourtPhysics='Court physics checks';Cinematics='Cinematic checks'}
$jobs=@(); $i=0
foreach($c in $checks.Keys){ if($Only -and ($Only -split ',') -notcontains $c){continue}; $i++
 while(@($jobs|Where-Object{-not $_.HasExited}).Count -ge 3){Start-Sleep -Milliseconds 300}
 $a=@("$root\LastLight.uproject",'/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode','-game','-unattended','-nosound','-nosplash','-benchmark','-fps=30','-nullrhi','-seconds=240',"-Verify$c","-ModelContextProtocolPort=$(8080+$i)","-abslog=$root/Saved/Logs/Check_$c.log"); if($c -eq 'Dogs'){$a+='-NoCinematics'}
 $jobs+=Start-Process $e -ArgumentList $a -PassThru -WindowStyle Hidden }
$jobs|Wait-Process
foreach($c in $checks.Keys){ $l="$root/Saved/Logs/Check_$c.log"; if(($Only -and ($Only -split ',') -notcontains $c) -or -not (Test-Path $l)){continue}
 $r=Select-String -Path $l -Pattern $checks[$c]|Select-Object -Last 1; "$($c): $(if($r){$r.Line -replace '^.*?LogTemp: \w+: ',''}else{'NO RESULT'})"
 Select-String -Path $l -Pattern 'Error:|Ensure condition|Accessed None|Fatal|blocked|failures [1-9]'|Select-Object -First 5|ForEach-Object{"    "+($_.Line -replace '^\[.*?\]\[.*?\]','')} }
