#include "CampusGame.h"
#include "HeroScene.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"

namespace
{
ACampusGameMode* RulesFor(AActor* A) { return A->GetWorld()->GetAuthGameMode<ACampusGameMode>(); }
const FVector Sites[]={{-21370,26000,-45},{-17990,16700,85},{-14200,12000,86},
                      {-14200,-5400,-369},{-23180,-19060,549},{-14200,-13700,546}};
struct FVisit { const TCHAR* Name; FVector Position; float Yaw; };
const FVisit Visits[]={
    {TEXT("MIT SAILING"),{-19550,25050,100},143},
    {TEXT("KILLIAN COURT"),{-4300,0,105},0},
    {TEXT("FIELD SCHOOL"),{-14200,13500,105},-90},
    {TEXT("MEMORIAL DRIVE"),{-19440,-12800,105},-149},
    {TEXT("HARVARD BRIDGE"),{-45200,-19100,566},-158},
    {TEXT("ESPLANADE"),{-74350,-20400,115},28},
    {TEXT("B2   /   RESEARCH"),{-14200,-4030,-355},-90},
    {TEXT("HELICOPTER PAD"),{-14200,-13700,565},170}
};
}

void AStudentCharacter::Campaign() { RulesFor(this)->ChangeMode(ERun::Story); }
void AStudentCharacter::Survival() { RulesFor(this)->ChangeMode(ERun::Waves); }
void AStudentCharacter::Roam() { RulesFor(this)->ChangeMode(ERun::Explore); }
void AStudentCharacter::ToggleHUD() { bCleanView=!bCleanView; }
void AStudentCharacter::Inventory() { bPack=!bPack; }
void AStudentCharacter::Travel()
{
    auto* GM=RulesFor(this);
    if (GM->Run!=ERun::Explore) { GM->Notify(TEXT("Landmark travel is available in F3 free roam.")); return; }
    GM->Stop=(GM->Stop+1)%UE_ARRAY_COUNT(Visits);
    const auto& Visit=Visits[GM->Stop];
    GetCharacterMovement()->StopMovementImmediately();
    SetActorLocationAndRotation(Visit.Position,FRotator(0,Visit.Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    GetController()->SetControlRotation(FRotator(-4,Visit.Yaw,0));
    GM->Announce(Visit.Name,2);
}
void AStudentCharacter::Treat()
{
    if (!CanAct()) return;
    if (Kits<=0) { RulesFor(this)->Notify(TEXT("Craft a field kit with C and 2 scrap.")); return; }
    if (Health>=100 && Infection<=0) return;
    --Kits;
    Health=FMath::Min(100.f,Health+52);
    Infection=FMath::Max(0.f,Infection-65);
    RulesFor(this)->Sound(TEXT("Supply"),GetActorLocation());
}
void AStudentCharacter::Craft()
{
    if (!CanAct()) return;
    if (Scrap<2) { RulesFor(this)->Notify(TEXT("Collect scrap at objectives or from every second kill.")); return; }
    Scrap-=2;
    ++Kits;
    RulesFor(this)->Notify(TEXT("Field kit ready. Press H to treat wounds and infection."));
}
void AStudentCharacter::BuildCover()
{
    if (!CanAct()) return;
    auto* GM=RulesFor(this);
    if (Scrap<3) { GM->Notify(TEXT("A barricade needs 3 scrap.")); return; }
    FHitResult Hit;
    const FVector P=GetActorLocation()+GetActorForwardVector()*176;
    FCollisionQueryParams Q;
    Q.AddIgnoredActor(this);
    if (GetWorld()->LineTraceTestByChannel(GetActorLocation(),P,ECC_Pawn,Q)
        || !GetWorld()->LineTraceSingleByChannel(Hit,P,P-FVector(0,0,145),ECC_Pawn,Q)
        || Hit.ImpactNormal.Z<.94 || GetWorld()->OverlapBlockingTestByChannel(Hit.ImpactPoint+FVector(0,0,65),
            GetActorQuat(),ECC_Pawn,FCollisionShape::MakeBox(FVector(32,149,61)),Q))
    {
        GM->Notify(TEXT("Find clear level ground in front of you.")); return;
    }
    Scrap-=3;
    auto* A=Hero::NewActor(GetWorld(),Hit.ImpactPoint);
    A->SetActorRotation(GetActorRotation());
    Hero::FMeshData Fence;
    for (int J : {-1,1})
    {
        Fence.Box({0,J*118.,62},{9,9,62});
        Fence.Box({0,J*118.,6},{31,16,6});
    }
    for (int I=0;I<4;++I) Fence.Box({-11,0,22.+29*I},{7,149,13});
    Hero::Emit(A,Fence,Hero::Mat(TEXT("MI_RustyMetal")),true);
    GM->Cover.Add(A);
    GM->Sound(TEXT("Impact"),P);
}
void AStudentCharacter::Leave()
{
    auto* GM=RulesFor(this);
    if (CanAct() && GM->Run==ERun::Story && GM->Stage==2 && GM->AtTask(GetActorLocation()))
        GM->Advance(this,true);
}
void ACampusGameMode::SwitchGrid(bool Powered)
{
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        TInlineComponentArray<UPointLightComponent*> Lights(*It);
        for (auto* L : Lights)
            if (L->ComponentHasTag("GridLight"))
            {
                L->SetLightColor(Powered ? FLinearColor(.53f,.81f,1) : FLinearColor(1,.16f,.035f));
                L->SetIntensity(Powered ? 265 : 42);
            }
        // Memorial Drive, the bridge and the sailing pavilion share one circuit: dark on Day 41 until the
        // story restarts it (waves and free roam keep the city dark).
        const bool bDrive = Powered && Run==ERun::Story;
        auto OnValue = [](const UActorComponent* C)
        {
            for (const FName& Tag : C->ComponentTags)
            {
                const FString T = Tag.ToString();
                if (T.StartsWith(TEXT("On="))) return FCString::Atof(*T.RightChop(3));
            }
            return 0.f;
        };
        for (auto* L : Lights)
            if (L->ComponentHasTag("DriveLight")) L->SetIntensity(bDrive ? OnValue(L) : 0.f);
        TInlineComponentArray<UMeshComponent*> Meshes(*It);
        for (auto* M : Meshes)
            if (M->ComponentHasTag("DriveGlow"))
                if (auto* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0)))
                    D->SetScalarParameterValue(TEXT("Intensity"), bDrive ? OnValue(M) : 0.f);
    }
}
void ACampusGameMode::ChangeMode(ERun Next)
{
    if (bCapture) return;
    Run=Next;
    ResetRound();
}
void ACampusGameMode::BeginStory(AStudentCharacter* Player)
{
    if (Run==ERun::Explore)
    {
        Announce(TEXT("CHARLES RIVER   /   FREE ROAM"));
        Notify(TEXT("M   Next landmark      F4   Hide interface and weapon      F6   Weather"));
        return;
    }
    Announce(TEXT("LAST LIGHT     /     DAY 41"),4);
    Notify(TEXT("DISPATCH    A patrol left a trauma kit and a pistol on the sailing dock."));
    Wave=1;

    for (int I=0;I<2;++I)
    {
        auto* A=Hero::NewActor(GetWorld(),{-14200.+(I?112:-112),12000.+I*207,-6});
        Crew.Add(A);
        auto* Body=NewObject<USkeletalMeshComponent>(A);
        Body->SetupAttachment(A->GetRootComponent());
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr,I
            ? TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple")
            : TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
        Body->SetRelativeRotation(FRotator(0,I?26:-32,0));
        Body->RegisterComponent();
        Body->PlayAnimation(LoadObject<UAnimSequence>(nullptr,TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle")),true);
    }
}

bool ACampusGameMode::AtTask(const FVector& P) const
{
    return FVector::Dist2D(P,Sites[Stage])<(Stage==5 ? 480 : 238) && FMath::Abs(P.Z-Sites[Stage].Z)<128;
}
const TCHAR* ACampusGameMode::Task() const
{
    const TCHAR* Orders[]={TEXT("Recover the dock supplies"),TEXT("Restart the power on Memorial Drive"),
        TEXT("Reach the students in Field School"),TEXT("Recover the B2 lab recording"),
        TEXT("Radio rescue from Harvard Bridge"),TEXT("Reach the rooftop helipad")};
    return Stage==5 && Rescue<=0 ? TEXT("Board the rescue flight") : Orders[Stage];
}
FVector ACampusGameMode::Guide(const FVector& P) const
{
    if (Stage<=1 && ((Stage==0 && P.X>-19720) || (Stage==1 && P.X<-19950))) return {-19830,26000,85};
    if (Stage==2 && P.Y>13200) return {-14200,13060,85};
    if (Stage==3 && P.Y>11050) return {-14200,10800,82};
    if (Stage==3 && P.Y>-2540) return {-14200,-2680,55};
    if (Stage==4)
    {
        if (P.Y>-8100 && P.Z<30) return {-14200,-8230,90};
        if (P.Y>-10700 && P.X>-15900) return {-16400,-11000,90};
        if (P.Y>-16300 && P.X>-19400) return {-16400,-16600,85};
        if (P.Y>-17150 && P.Z<140) return {-14650,-18100,85};
    }
    if (Stage==5)
    {
        if (P.X<-15100 && P.Z>127) return {-14800,-18200,95};
        if (P.Z<478 && P.Y<-16040) return {-14200,-15965,100};
    }
    return Sites[Stage];
}

static void RescueAircraft(UWorld* W,AActor*& Body,AActor*& Rotor)
{
    Body=Hero::NewActor(W);
    Rotor=Hero::NewActor(W);
    Hero::FMeshData Hull,Glass,Frame,Fan;
    Hull.Tube({-280,0,20},{150,0,0},81,124,18,true);
    Glass.Tube({150,0,0},{269,0,-28},123,72,18,true);
    Hull.Tube({269,0,-28},{303,0,-43},72,15,18,true);
    Hull.Tube({-268,0,32},{-813,0,96},67,18,12,true);
    Frame.Tube({-800,0,87},{-875,0,252},32,23,7,true);
    Frame.Box({-748,0,86},{38,151,7});
    Frame.Tube({0,0,90},{0,0,198},11,10,12,true);
    for (int S : {-1,1})
    {
        Frame.Tube({-222,S*94.,-148},{240,S*94.,-148},7,7,10,true);
        Frame.Tube({240,S*94.,-148},{277,S*94.,-115},7,7,10,true);
        for (int J : {-1,1}) Frame.Tube({J*117.,S*60.,-54},{J*117.,S*94.,-148},6,6,8,true);
        Hull.Tube({-234,S*52.,100},{92,S*52.,100},32,42,12,true);
        Glass.Box({69,S*111.,15},{58,7,41});
        Frame.Box({-91,S*104.,-11},{81,7,74});
        Fan.Box({S*346.,0,0},{339,14,3});
        Fan.Box({0,S*346.,0},{14,339,3});
    }
    Hero::Emit(Body,Hull,Hero::Paint(Body,{.61f,.26f,.055f},.45f,.34f),false);
    Hero::Emit(Body,Glass,Hero::Paint(Body,{.023f,.049f,.065f},.71f,.1f),false);
    auto* Steel=Hero::Paint(Body,{.033f,.039f,.045f},.57f,.32f);
    Hero::Emit(Body,Frame,Steel,false);
    Hero::Emit(Rotor,Fan,Steel,false);
}
void ACampusGameMode::Advance(AStudentCharacter* Player,bool Skip)
{
    Hold=0;
    Player->bInteracting=false;
    Sound(TEXT("Supply"),Player->GetActorLocation());
    Player->Scrap+=2;
    SpawnTimer=1;
    switch (Stage)
    {
    case 0:
        ++Player->Kits;
        Player->Give(EWeapon::Pistol);
        Notify(TEXT("PISTOL + FIELD KIT     Dispatch needs power. Return up the gangway."));
        break;
    case 1:
        SwitchGrid(true);
        Player->Ammo+=24;
        AlertNear(Sites[1],4800);
        Notify(TEXT("RADIO    This is Jo. We're trapped in classroom four. Eli is bleeding."));
        break;
    case 2:
        bSaved=!Skip;
        EscapeTime=5;
        if (bSaved)
        {
            if (Player->Kits) --Player->Kits;
            else Player->Health=FMath::Max(1.f,Player->Health-15);
            for (auto* A : Crew)
                if (auto* Body=A->FindComponentByClass<USkeletalMeshComponent>())
                {
                    Body->SetRelativeRotation(FRotator::ZeroRotator);
                    Body->PlayAnimation(LoadObject<UAnimSequence>(nullptr,TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd.MF_Unarmed_Jog_Fwd")),true);
                }
        }
        Notify(bSaved ? TEXT("JO    We're heading to the bus. Check the lab recorder under Memorial Drive.")
                      : TEXT("DISPATCH    The bus is leaving without them. Get that recording from B2."));
        break;
    case 3:
        Player->Give(EWeapon::Rifle);
        Notify(TEXT("B2 LOG    Day 1. The first cases came from the relief buses. Stop the convoy."));
        break;
    case 4:
        Rescue=38;
        Player->Ammo+=42;
        Player->Flares+=2;
        RescueAircraft(GetWorld(),Aircraft,Blades);
        Notify(bSaved ? TEXT("JO    We stopped the bus. Pilot inbound. Take the stairs up to the roof.")
                      : TEXT("PILOT    Convoy lost. Return to the roof via the stairs. Hold until I arrive."));
        break;
    default:
        bWon=true;
        BannerTime=ToastTime=0;
        Phase=EPhase::Won;
        if (auto* PC=Cast<APlayerController>(Player->GetController()))
        {
            auto* Shot=GetWorld()->SpawnActor<ACameraActor>(FVector(-14960,-14420,857),FRotator(-7,44,0));
            if (Shot)
            {
                BarricadeActors.Add(Shot);
                Shot->GetCameraComponent()->FieldOfView=67;
                PC->SetViewTargetWithBlend(Shot,1.3f);
            }
        }
        return;
    }
    ++Stage;
    Wave=Stage+1;
    ToastTime=6;
}

void ACampusGameMode::CallPack(const FVector& At)
{
    if (Alive()>14) return;
    for (int S : {-1,1})
    {
        const FVector P=At+FVector(S*240,410,0);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit,P,P-FVector(0,0,195),ECC_Pawn) && Hit.ImpactNormal.Z>.8)
            SpawnZombie(Hit.ImpactPoint+FVector(0,0,102),EZombieKind::Runner,EStrain::Hunter);
    }
}
void ACampusGameMode::StoryTick(float Dt,AStudentCharacter* Player)
{
    const FVector P=Player->GetActorLocation();
    if (bSaved && EscapeTime>0)
    {
        EscapeTime-=Dt;
        for (auto* A : Crew)
        {
            A->AddActorWorldOffset(FVector(0,320*Dt,0));
            if (EscapeTime<=0) A->SetActorHiddenInGame(true);
        }
    }
    if (Stage==5)
    {
        Rescue=FMath::Max(0.f,Rescue-Dt);
        const FVector Flight=Sites[5]+FVector(260-550*Rescue,-35*Rescue,100+85*Rescue+10*FMath::Sin(Elapsed*3));
        Aircraft->SetActorLocationAndRotation(Flight,FRotator(0,10,FMath::Min(Rescue,8.f)));
        Blades->SetActorLocationAndRotation(Flight+FVector(0,0,194),FRotator(0,Elapsed*1150,0));
    }
    const bool Ready=AtTask(P) && Player->bInteracting && Rescue<=0;
    Hold=Ready ? Hold+Dt : 0;
    if (Hold>=1.35f) { Advance(Player); return; }

    Zombies.RemoveAllSwap([P](ACampusZombie* Z)
    {
        if (!IsValid(Z)) return true;
        if (FVector::Dist2D(P,Z->GetActorLocation())<7200 && Z->GetActorLocation().Z>-650) return false;
        Z->Destroy();
        return true;
    });
    if (Stage==0 || (SpawnTimer-=Dt)>0 || Alive()>=9) return;
    SpawnTimer=Stage==5 ? 2.15f : 5.2f;
    const bool Roof=Stage==5 && P.Y>-16200 && P.Z>170;
    const bool Lab=P.Z<-80 && P.X>-15000;
    for (int I=0;I<8;++I)
    {
        FVector Origin=P+FRotator(0,Rand.FRandRange(0,360),0).Vector()*Rand.FRandRange(1180,2100);
        if (Roof) Origin=FVector(-14200+Rand.FRandRange(-145,145),-15890,245);
        if (Lab) Origin=FVector(-14200+Rand.FRandRange(-130,130),-6630,-250);
        FHitResult Ground;
        if (FVector::Dist2D(P,Origin)<740 || !GetWorld()->LineTraceSingleByChannel(Ground,Origin,Origin-FVector(0,0,320),ECC_Pawn)
            || Ground.ImpactNormal.Z<.84 || Ground.GetActor()->IsA<ACharacter>()) continue;
        FVector At=Ground.ImpactPoint+FVector(0,0,106);
        if (GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(38,94))) continue;
        const auto Archetype=Roof ? EStrain::Hunter : EStrain(Rand.RandRange(0,5));
        SpawnZombie(At,Archetype==EStrain::Hunter || Archetype==EStrain::Stalker ? EZombieKind::Runner :
            Archetype==EStrain::Drifter && Rand.FRand()<.45f ? EZombieKind::Crawler : EZombieKind::Walker,Archetype);
        break;
    }
}

void ACampusGameMode::VerifyStory(AStudentCharacter* Player)
{
    Player->bGodMode=true;
    if (CheckStep++<18) return;
    if (CheckStep==19)
    {
        FCollisionQueryParams Ignore;
        Ignore.AddIgnoredActor(Player);
        auto Path=[&](const TCHAR* Name,FVector A,FVector B)
        {
            const int Count=FMath::CeilToInt(float(FVector::Distance(A,B)/29));
            int Miss=0;
            for (int I=0;I<=Count;++I)
            {
                const FVector P=FMath::Lerp(A,B,double(I)/Count);
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,42),P-FVector(0,0,41),ECC_Pawn,Ignore)
                    || GetWorld()->OverlapBlockingTestByChannel(P+FVector(0,0,114),FQuat::Identity,ECC_Pawn,
                        FCollisionShape::MakeCapsule(36,88),Ignore))
                {
                    if (Miss++<2) UE_LOG(LogTemp,Warning,TEXT("Route %s blocked %s"),Name,*P.ToString());
                }
            }
            bCheckPassed&=Miss==0;
            UE_LOG(LogTemp,Display,TEXT("Route %s samples %d failures %d"),Name,Count+1,Miss);
        };
        Path(TEXT("Dock approach"),{-19650,26000,-4},{-20000,26000,-4});
        Path(TEXT("Gangway"),{-20000,26000,-3},{-21150,26000,-138});
        Path(TEXT("Float"),{-21150,26000,-138},{-21370,26000,-138});
        Path(TEXT("Memorial"),{-16500,24500,-12},{-16500,-17000,-12});
        Path(TEXT("West ramp"),{-14200,-8200,-6},{-14200,-6900,-460});
        Path(TEXT("Lab"),{-14200,-6900,-460},{-14200,-3900,-460});
        Path(TEXT("East ramp"),{-14200,-3900,-460},{-14200,-2600,-6});
        Path(TEXT("Classroom"),{-14200,13250,-6},{-14200,10850,-6});
        Path(TEXT("Stairs"),{-14200,-15990,-6},{-14200,-14950,454});
        Path(TEXT("Cambridge approach"),{-14900,-18200,-4},{-20000,-18200,437});
        Path(TEXT("Bridge"),{-20000,-18200,437},{-73500,-18200,437});
        Path(TEXT("Boston approach"),{-73500,-18200,437},{-76490,-18200,-4});
        for (const auto& V : Visits)
        {
            FHitResult Hit;
            const bool Floor=GetWorld()->LineTraceSingleByChannel(Hit,V.Position,V.Position-FVector(0,0,160),ECC_Pawn,Ignore);
            bCheckPassed&=Floor;
            UE_LOG(LogTemp,Display,TEXT("Visit %s floor %d Z=%.1f"),V.Name,int(Floor),Hit.ImpactPoint.Z);
        }
        for (int I=0;I<6;++I) SpawnZombie({-18500,22700.+I*290,110},EZombieKind::Walker,EStrain(I));
    }
    if (CheckStep==23)
    {
        Player->bGodMode=false;
        Player->Hurt(20);
        bCheckPassed&=Player->Health==80 && Player->Infection>0;
        Player->Craft();
        Player->Treat();
        bCheckPassed&=Player->Kits==1 && Player->Scrap==0 && Player->Health==100 && Player->Infection==0;
        Player->bGodMode=true;
        Player->Scrap=3;
        Player->SetActorLocationAndRotation({-16500,19200,85},FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        Player->BuildCover();
        bCheckPassed&=Player->Scrap==0 && Cover.Num()==1;
        UE_LOG(LogTemp,Display,TEXT("Inventory and barricade %s"),bCheckPassed ? TEXT("PASS") : TEXT("FAIL"));
    }
    if (CheckStep%14!=0) return;
    Player->SetActorLocation(Sites[Stage],false,nullptr,ETeleportType::TeleportPhysics);
    FHitResult Hit;
    FCollisionQueryParams Q;
    Q.AddIgnoredActor(Player);
    const bool Floor=GetWorld()->LineTraceSingleByChannel(Hit,Sites[Stage],Sites[Stage]-FVector(0,0,130),ECC_Pawn,Q);
    bCheckPassed&=Floor && AtTask(Player->GetActorLocation()) && Variants.Num()==3 && !Variants.Contains(nullptr);
    UE_LOG(LogTemp,Display,TEXT("Mission %d floor %d Z=%.1f"),Stage,int(Floor),Hit.ImpactPoint.Z);
    Rescue=0;
    Player->bInteracting=true;
    Hold=1.35f;
    if (Stage==5)
    {
        StoryTick(.01f,Player);
        FPlatformMisc::RequestExit(false);
        UE_LOG(LogTemp,Display,TEXT("Expedition check %s"),bCheckPassed && bWon && bSaved ? TEXT("PASS") : TEXT("FAIL"));
    }
}
