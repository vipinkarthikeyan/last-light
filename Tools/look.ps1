# Player-view captures for review: Tools/look.ps1 -Out Saved/Look -Shots name[,name] [-Extra '-GameEV=1']
param([string]$Out='Saved/Look',[string]$Shots='',[string[]]$Extra=@(),[string]$EngineRoot=$(if($env:UE_ROOT){$env:UE_ROOT}else{'D:\UE_5.9'}))
$root=Split-Path $PSScriptRoot; $dir=Join-Path $root $Out; New-Item -ItemType Directory -Force $dir | Out-Null
$all=[ordered]@{
 dock  =@('-StoryStage=0','-ShotX=-19650','-ShotY=25100','-ShotZ=100','-ShotYaw=130','-ShotPitch=-2')
 drive =@('-StoryStage=1','-ShotX=-16560','-ShotY=-7000','-ShotZ=80','-ShotYaw=-90')
 room  =@('-StoryStage=2','-ShotX=-14330','-ShotY=12330','-ShotZ=80','-ShotYaw=118','-ShotPitch=-2')
 lab   =@('-StoryStage=3','-ShotX=-14200','-ShotY=-3900','-ShotZ=-372','-ShotYaw=-90')
 bridge=@('-StoryStage=4','-ShotX=-21000','-ShotY=-18200','-ShotZ=530','-ShotYaw=180')
 court =@('-StoryStage=6','-ShotX=-1500','-ShotY=-300','-ShotZ=85','-ShotYaw=5','-ShotPitch=4')
 domelit=@('-StoryStage=6','-DomeLit=1','-ShotX=-5200','-ShotY=-300','-ShotZ=85','-ShotYaw=2','-ShotPitch=9')
 domeair=@('-StoryStage=6','-DomeLit=1','-ShotX=-2600','-ShotY=-6800','-ShotZ=6800','-ShotYaw=37','-ShotPitch=-17')
 waves =@('-Waves','-ShotCombat','-ShotX=-4300','-ShotY=0')
}
# Two at a time: a pair fits the GPU.
$jobs=@()
foreach($k in $all.Keys){ if($Shots -and ($Shots -split ',') -notcontains $k){continue}
 $a=@("$root\LastLight.uproject",'/Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode','-game','-unattended','-nosound','-nosplash','-benchmark','-fps=30','-RenderOffscreen','-windowed','-ResX=1600','-ResY=900',"-HeroShot=$dir/$k.png",'-ShotTime=1.5',"-abslog=$root/Saved/Logs/Look_$k.log","-ModelContextProtocolPort=$(8053+$jobs.Count)")
 if($k -ne 'waves'){$a+='-StoryHUD'}
 $a+=$all[$k]; if($Extra){$a+=$Extra}
 while(@($jobs | Where-Object {-not $_.HasExited}).Count -ge 2){Start-Sleep -Milliseconds 400}
 $jobs+=Start-Process "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -ArgumentList $a -PassThru -WindowStyle Hidden }
$jobs | Wait-Process
