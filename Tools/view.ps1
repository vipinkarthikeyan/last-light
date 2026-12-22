# Free camera stills: Tools/view.ps1 "name:x:y:z:yaw:pitch;..." [-Extra "-Weather=1"]   -> Saved/Look/name.png
param([string]$Views,[string]$Extra="-Weather=1",[string]$EngineRoot=$(if($env:UE_ROOT){$env:UE_ROOT}else{"D:\UE_5.9"}))
$root=Split-Path $PSScriptRoot; $jobs=@()
foreach($v in $Views -split ";"){ $s=$v -split ':'
 while(@($jobs|Where-Object{-not $_.HasExited}).Count -ge 2){Start-Sleep -Milliseconds 300}
 $jobs+=Start-Process "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -WindowStyle Hidden -ArgumentList (@("$root\LastLight.uproject",'/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode','-game','-unattended','-nosound','-benchmark','-fps=30','-RenderOffscreen','-windowed','-ResX=1280','-ResY=720','-Scenic','-ShotTime=1',"-HeroShot=$root/Saved/Look/$($s[0]).png","-ShotX=$($s[1])","-ShotY=$($s[2])","-ShotZ=$($s[3])","-ShotYaw=$($s[4])","-ShotPitch=$($s[5])","-ModelContextProtocolPort=$(8060+$jobs.Count)","-abslog=$root/Saved/Logs/View_$($s[0]).log")+($Extra -split " ")) }
$jobs|Wait-Process
