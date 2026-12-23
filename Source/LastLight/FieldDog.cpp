#include "FieldDog.h"
#include "UnrealClient.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CampusGame.h"
#include "CharlesWaves.h"
#include "CharlesWeather.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

void AStudentCharacter::CallDogs()
{
    if (HandsFree()) return;
    if (!CanAct()) return;
    auto* Rules=GetWorld()->GetAuthGameMode<ACampusGameMode>();
    if (!Rules || Rules->Dogs.IsEmpty()) return;
    for (auto* Dog : Rules->Dogs) if (IsValid(Dog)) Dog->CancelFetch();
    Rules->bHeel=!Rules->bHeel;
    Rules->Notify(Rules->bHeel ? TEXT("Heel. Both dogs will stay close.") : TEXT("Assist. Shepherd intercepting, Husky guarding."));
}

void AStudentCharacter::FetchKit() { Fetch(EPickup::Health); }
void AStudentCharacter::FetchAmmo() { Fetch(EPickup::Ammo); }
void AStudentCharacter::Fetch(EPickup Kind)
{
    if (HandsFree()) return;
    if (!CanAct()) return;
    auto* Rules=GetWorld()->GetAuthGameMode<ACampusGameMode>();
    if (!Rules || Rules->Dogs.IsEmpty()) return;
    if (bSwimming) { Rules->Notify(TEXT("Return to shore to send the dogs.")); return; }
    bool Idle=false;
    for (int I=0; I<Rules->Dogs.Num(); ++I)
    {
        auto* Dog=Rules->Dogs[Kind==EPickup::Health ? Rules->Dogs.Num()-1-I : I];
        if (!IsValid(Dog) || Dog->Fetching()) continue;
        Idle=true;
        if (Dog->Fetch(Rules,Kind))
        {
            Rules->Notify(FString::Printf(TEXT("%s fetching %s"),Dog->IsHusky() ? TEXT("Husky") : TEXT("Shepherd"),
                Kind==EPickup::Health ? TEXT("a field kit") : TEXT("ammo")));
            return;
        }
    }
    Rules->Notify(!Idle ? TEXT("Both dogs are fetching supplies.") :
        Kind==EPickup::Health ? TEXT("No reachable kit within 30 m.") : TEXT("No reachable ammo within 30 m."));
}

bool AFieldDog::Fetch(ACampusGameMode* Rules, EPickup Kind)
{
    if (Fetching() || bPaddling || Kind==EPickup::Weapon) return false;
    double Best=3000;
    for (auto* Item : Rules->Pickups)
    {
        if (!IsValid(Item) || Item->bReserved || Item->IsHidden() || Item->Kind!=Kind || !Item->Mesh->GetStaticMesh()) continue;
        const FVector At=Item->GetActorLocation()+FVector(0,0,40);
        const double Range=FVector::Dist(GetOwner()->GetActorLocation(),At);
        if (Range>Best || !Clear(GetActorLocation(),At,Item)) continue;
        Supply=Item;
        Best=Range;
    }
    if (!Supply.IsValid()) return false;
    Supply->bReserved=true;
    FetchTime=9;
    return true;
}

FString AFieldDog::Duty() const
{
    if (!Fetching()) return {};
    const TCHAR* Item=Supply->Kind==EPickup::Health ? TEXT("kit") : TEXT("ammo");
    return FString::Printf(TEXT("%s %s"),bReturning ? TEXT("Returning") : TEXT("Fetching"),Item);
}

void AFieldDog::CancelFetch()
{
    if (Supply.IsValid())
    {
        Supply->bReserved=false;
        Supply->SetActorHiddenInGame(false);
    }
    Supply.Reset();
    bReturning=false;
    Cargo->SetStaticMesh(nullptr);
}

AFieldDog::AFieldDog()
{
    PrimaryActorTick.bCanEverTick=true;
    auto* Capsule=GetCapsuleComponent();
    Capsule->InitCapsuleSize(23,42);
    Capsule->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
    Capsule->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
    Capsule->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    Capsule->SetGenerateOverlapEvents(false);
    bUseControllerRotationYaw=false;
    AutoPossessAI=EAutoPossessAI::Disabled;
    auto* Move=GetCharacterMovement();
    Move->bRunPhysicsWithNoController=true;
    Move->MaxStepHeight=34;
    Move->MaxAcceleration=3600;
    Move->BrakingDecelerationWalking=3400;
    Move->bEnablePhysicsInteraction=false;
    Move->bCanWalkOffLedges=false;
}

void AFieldDog::Join(AStudentCharacter* Player, bool IsHusky)
{
    bHusky=IsHusky;
    SetOwner(Player);
    BuildModel();
    Cargo=NewObject<UStaticMeshComponent>(this);
    Cargo->SetupAttachment(MouthAnchor);
    Cargo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cargo->RegisterComponent();
    Regroup(Player);
    Animate(0,Player->GetActorLocation());
}

bool AFieldDog::Clear(const FVector& From, const FVector& To, const AActor* Ignore) const
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(DogSight),false,this);
    Q.AddIgnoredActor(GetOwner());
    if (Ignore) Q.AddIgnoredActor(Ignore);
    return !GetWorld()->LineTraceTestByChannel(From,To,ECC_Visibility,Q);
}

void AFieldDog::Regroup(AStudentCharacter* Player)
{
    // Find a reachable piece of floor, including ramps and the underground lab.
    const FVector P=Player->GetActorLocation(), F=Player->GetActorForwardVector();
    const FVector Side=Player->GetActorRightVector()*(bHusky ? 1 : -1);
    FVector Spot=P;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(DogRegroup),false,this);
    Q.AddIgnoredActor(Player);
    for (const FVector& Offset : {F*195+Side*90,Side*110-F*65,Side*55-F*105,Side*39})
    {
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit,P+Offset+FVector(0,0,44),P+Offset-FVector(0,0,168),ECC_Pawn,Q)
            || Hit.ImpactNormal.Z<.68 || Hit.GetActor()->IsA<ACharacter>()) continue;
        const FVector At=Hit.ImpactPoint+FVector(0,0,45);
        if (!Clear(P,At,nullptr) || GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeCapsule(23,41),Q)) continue;
        Spot=At;
        break;
    }
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    SetActorLocationAndRotation(Spot,FRotator(0,(P-Spot).Rotation().Yaw+(bHusky ? -20 : 20),0),false,nullptr,ETeleportType::TeleportPhysics);
    Blocked=0;
    bPaddling=false;
}

ACampusZombie* AFieldDog::ChooseTarget(ACampusGameMode* Rules, AStudentCharacter* Player) const
{
    if (Rules->bHeel || Recovery>0 || bPaddling || Player->bSwimming || Rules->Run==ERun::Explore) return nullptr;
    ACampusZombie* Best=nullptr;
    double Score=1e6;
    for (auto* Z : Rules->Zombies)
    {
        if (!IsValid(Z) || !Z->IsAlive() || !Z->bAware || Z->bFeeder) continue;
        const FVector Delta=Z->GetActorLocation()-Player->GetActorLocation();
        const double Range=Delta.Size2D();
        if (Range>850 || FMath::Abs(Delta.Z)>150) continue;
        const bool Behind=FVector::DotProduct(Delta.GetSafeNormal2D(),Player->GetActorForwardVector())<.15;
        if (bHusky && Range>(Behind ? 510 : 245) && Player->Held<=0) continue;
        // Don't chase an infected away from a burning lure.
        if (Rules->bLanded && Rules->FlareTime>0 && Range>245 && FVector::Dist2D(Z->GetActorLocation(),Rules->FlareAt)<2500) continue;
        const double Weight=Range+(Behind==bHusky ? 0 : 120);
        if (Weight>=Score || !Clear(GetActorLocation(),Z->GetActorLocation(),Z)) continue;
        Score=Weight;
        Best=Z;
    }
    return Best;
}

FString AFieldDog::Report(ACampusGameMode* Rules, AStudentCharacter* Player) const
{
    auto* T=ChooseTarget(Rules,Player);
    float Near=1e9f;
    int32 Hunting=0;
    for (auto* Z : Rules->Zombies) if (IsValid(Z) && Z->IsAlive() && Z->bAware) { ++Hunting; Near=FMath::Min(Near,float(FVector::Dist2D(Z->GetActorLocation(),Player->GetActorLocation()))); }
    return FString::Printf(TEXT("%s target=%d recovery=%.1f sit=%.1f heel=%d fetch=%d hunting=%d nearest=%.0f range=%.0f"),bHusky?TEXT("husky"):TEXT("shepherd"),
        T!=nullptr,Recovery,Sit,Rules->bHeel,Fetching(),Hunting,Near,FVector::Dist2D(GetActorLocation(),Player->GetActorLocation()));
}

void AFieldDog::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* Player=Cast<AStudentCharacter>(GetOwner());
    auto* Rules=GetWorld()->GetAuthGameMode<ACampusGameMode>();
    if (!Player || !Rules || !Body) return;
    if (StageSpeed>=0)
    {
        Animate(Dt,GetActorLocation()+GetActorForwardVector()*500,StageSpeed);
        // -DogStrip: every second frame of the stage, to judge the motion rather than a pose.
        static const bool bStrip=FParse::Param(FCommandLine::Get(),TEXT("DogStrip"));
        static uint64 Shot=0;
        if (bStrip && GetWorld()->GetTimeSeconds()>2 && GFrameCounter>=Shot+2)
        {
            Shot=GFrameCounter;
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("DogStrip/%u_%06llu.png"),
                FPlatformProcess::GetCurrentProcessId(),GFrameCounter),false,false);
        }
        return;
    }
    auto* Move=GetCharacterMovement();
    const bool Hide=bGone || (Rules->InCinematic() && !Rules->ShowingDogs());
    if (IsHidden()!=Hide) SetActorHiddenInGame(Hide);
    if (!Player->CanAct() || Rules->Frozen())
    {
        // The handler is down with an eye at dog height: nobody wants to watch from inside a coat.
        if (Player->Health<=0) SetActorHiddenInGame(FVector::Dist(Player->Camera->GetComponentLocation(),GetActorLocation())<105);
        Move->StopMovementImmediately();
        return;
    }
    if (bGone) { Move->StopMovementImmediately(); return; }
    if (Errand.Num()) { RunErrand(Dt,Player); return; }
    Recovery=FMath::Max(0.f,Recovery-Dt);
    Lunge=FMath::Max(0.f,Lunge-Dt);
    const FVector P=Player->GetActorLocation();
    if ((Fetching() && ((FetchTime-=Dt)<=0 || Blocked>2.4f || Player->bSwimming || FVector::Dist(P,GetActorLocation())>3600))
        || (bReturning && !Fetching()))
    {
        CancelFetch();
        Rules->Notify(TEXT("Fetch interrupted. Supply left at its original location."));
    }
    if (!Fetching() && (FVector::DistSquared(P,GetActorLocation())>FMath::Square(1650.) || Blocked>2.4f)) Regroup(Player);
    const FVector Here=GetActorLocation();
    if (Charles::InBasin(Here.X) && (Player->bSwimming || bPaddling))
    {
        const float Water=Charles::Height(Here.X,Here.Y,GetWorld()->GetTimeSeconds(),Rules->Weather ? Rules->Weather->Storm : 0);
        if (!Player->bSwimming && bPaddling) { Regroup(Player); return; }
        if (Here.Z<Water+65 || bPaddling)
        {
            bPaddling=true;
            Move->SetMovementMode(MOVE_Flying);
            Move->MaxFlySpeed=310;
            Move->Velocity.Z=FMath::Clamp((Water-6-Here.Z)*6.,-150.,150.);
            if (Rules->Weather && FMath::Fmod(Rules->Elapsed+(bHusky ? .25f : 0.f),.6f)<Dt)
                Rules->Weather->Ripple(Here,.28f);
        }
    }
    else if (bPaddling) { bPaddling=false; Move->SetMovementMode(MOVE_Walking); }

    if (Fetching())
    {
        const FVector Box=Supply->GetActorLocation()+FVector(0,0,36);
        if (!bReturning && FVector::Dist(Here,Box)<85 && Clear(Here,Box,Supply.Get()))
        {
            // Keep the source reserved until delivery. Failed trips never consume a pickup.
            bReturning=true;
            FetchTime=10;
            Supply->SetActorHiddenInGame(true);
            UStaticMesh* ItemMesh=Supply->Mesh->GetStaticMesh();
            Cargo->SetStaticMesh(ItemMesh);
            const float Size=13.f/FMath::Max(1.,ItemMesh->GetBounds().BoxExtent.GetMax());
            // Held crosswise between the jaws, the way a dog carries a bag by its middle.
            const FQuat Across=FRotator(0,90,0).Quaternion();
            Cargo->SetRelativeTransform(FTransform(Across,FVector(-3,0,-1)-Across.RotateVector(ItemMesh->GetBounds().Origin*Size),FVector(Size)));
        }
        if (bReturning && FVector::Dist(Here,P)<165 && Clear(Here,P,nullptr))
        {
            const bool Kit=Supply->Kind==EPickup::Health;
            if (Kit) ++Player->Kits; else Player->Ammo+=12;
            Rules->Sound(TEXT("Supply"),Here,.5f);
            Rules->Notify(Kit ? TEXT("Delivered   +1 field kit    /    H to use") : TEXT("Delivered   +12 rounds"));
            Supply->Consume();
            Supply.Reset();
            bReturning=false;
            Cargo->SetStaticMesh(nullptr);
        }
    }
    auto* Target=Fetching() ? nullptr : ChooseTarget(Rules,Player);
    const FVector Forward=Player->GetActorForwardVector(), Side=Player->GetActorRightVector()*(bHusky ? 1 : -1);
    const bool AtHeel=Rules->bHeel || Player->bSwimming;
    FVector Goal=P+Side*(AtHeel ? 77 : 98)+Forward*(AtHeel ? -55 : bHusky ? 100 : 160);
    if (!Target && !Clear(Here,Goal-FVector(0,0,38),nullptr)) Goal=P-Forward*85+Side*35;
    if (Target) Goal=Target->GetActorLocation();
    if (Fetching()) Goal=bReturning ? P : Supply->GetActorLocation();
    const FVector Delta=Goal-Here;
    const float Dist=Delta.Size2D();
    // Rest only once in place beside the handler, never piled up where they arrived.
    const bool Resting=!Fetching() && !Target && !AtHeel && Player->GetVelocity().Size2D()<20 && Dist<110;
    Mood(Dt,Rules,Player,Target,Resting);
    if (bConfront)
    {
        // Stand ground square to the threat: weight forward, head low, ears up, growling.
        const float FaceYaw=(ConfrontAt-Here).Rotation().Yaw;
        SetActorRotation(FMath::RInterpTo(GetActorRotation(),FRotator(0,FaceYaw,0),Dt,7.f));
        Move->StopMovementImmediately();
        Alert=1.f;
        Growl=1.f;
        Sit=FMath::FInterpTo(Sit,0.f,Dt,10.f);
        Lie=FMath::FInterpTo(Lie,0.f,Dt,10.f);
        Crouch=FMath::FInterpTo(Crouch,1.f,Dt,5.f);
        if (GrowlCooldown<=0)
        {
            Rules->Sound(TEXT("DogGrowl"),Here+FVector(0,0,40),.6f,bHusky ? 1.1f : .95f);
            GrowlCooldown=2.2f;
        }
        Animate(Dt,ConfrontAt);
        return;
    }
    Crouch=FMath::FInterpTo(Crouch,0.f,Dt,5.f);
    const bool Travel=!Resting && Shake<=0 && Dist>(Target ? 79 : 44);
    // Between bites the dog keeps its eyes on whatever is coming, not on its handler.
    FVector Danger=P;
    float Closest=900;
    if (!Target && !Fetching() && !AtHeel)
        for (auto* Z : Rules->Zombies)
            if (IsValid(Z) && Z->IsAlive() && Z->bAware)
                if (const float D=FVector::Dist2D(Z->GetActorLocation(),Here); D<Closest) { Closest=D; Danger=Z->GetActorLocation(); }
    const bool Guarding=Closest<900 && !Travel;
    const FVector Look=Travel || Target ? Goal : Danger;
    const float Yaw=(Look-Here).Rotation().Yaw;
    const float Turn=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,double(Yaw));
    if (Travel || Target || Guarding)
        SetActorRotation(FRotator(0,GetActorRotation().Yaw+FMath::Clamp(Turn,-480*Dt,480*Dt),0));
    if (Travel)
    {
        Move->MaxWalkSpeed=FMath::Clamp(Dist*3.4f,150.f,Fetching() ? 635.f : Target ? 790.f : 1100.f);
        FVector Course=Delta.GetSafeNormal2D();
        // Test shoulder clearance ahead, then steer around posts, door jambs and cover.
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DogSteering),false,this);
        Query.AddIgnoredActor(Player);
        if (Target) Query.AddIgnoredActor(Target);
        auto Open=[&](FVector Direction)
        {
            const FVector Chest=Here+FVector(0,0,15);
            return !GetWorld()->SweepTestByChannel(Chest,Chest+Direction*FMath::Min(105.f,Dist),
                FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(20),Query);
        };
        if (!bPaddling && !Open(Course))
            for (float Angle : {42.f,-42.f,78.f,-78.f,104.f,-104.f})
            {
                const FVector Turned=Course.RotateAngleAxis(bHusky ? Angle : -Angle,FVector::UpVector);
                if (Open(Turned)) { Course=Turned; break; }
            }
        AddMovementInput(Course,1,true);
    }
    Blocked=Travel && !Target && GetVelocity().Size2D()<24 && FVector::Dist2D(P,Here)>300 ? Blocked+Dt : 0;
    if (Target && Dist<=104 && FMath::Abs(Delta.Z)<100 && FMath::Abs(Turn)<42)
    {
        Lunge=.38f;
        Recovery=(bHusky ? 3.8f : 3.1f)*(Player->Health<45 ? .6f : 1.f);     // they fight harder when you are failing
        if (bHusky)
        {
            if (Player->Held>0 && FVector::Dist2D(P,Goal)<200) Player->Held=0;
            Target->RecoilFrom((Goal-P).GetSafeNormal2D(),1.1f,520);
            Rules->Sound(TEXT("Impact"),Goal,.56f,.85f);
        }
        else
        {
            const FVector Shin=Goal-FVector(0,0,Target->Kind==EZombieKind::Crawler ? 0 : 46);
            Target->TakeHit(1.8f,Here,Shin,false,false,false);
            if (Target->IsAlive() && Target->Strain!=EStrain::Brute && !Target->bDowned && Target->Kind!=EZombieKind::Crawler)
                Target->GoDown((Goal-Here).GetSafeNormal2D());
        }
    }
    Animate(Dt,Look);
}

void AFieldDog::SendTo(const TArray<FVector>& Corners, float Speed, bool bWait)
{
    if (Fetching()) CancelFetch();
    Errand=Corners;
    ErrandSpeed=Speed;
    bErrandWait=bWait;
    bGone=bConfront=false;
    Sit=Lie=RestTime=0;
}

void AFieldDog::Recall(AStudentCharacter* Player)
{
    Errand.Reset();
    bGone=false;
    StageSpeed=-1;
    Sit=Lie=RestTime=0;
    SetActorEnableCollision(true);
    SetActorHiddenInGame(false);
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    if (Player) Regroup(Player);
}

void AFieldDog::RunErrand(float Dt, AStudentCharacter* Player)
{
    auto* Move=GetCharacterMovement();
    const FVector Here=GetActorLocation(), P=Player->GetActorLocation();
    if (FVector::Dist2D(Here,Errand[0])<90) Errand.RemoveAt(0);
    if (!Errand.Num()) { bGone=true; Move->StopMovementImmediately(); SetActorHiddenInGame(true); return; }
    // Far enough ahead, a dog that is leading stops and looks back.
    const bool Hold=bErrandWait && FVector::Dist2D(Here,P)>520 && FVector::DotProduct(P-Here,Errand[0]-Here)<0;
    const FVector Look=Hold ? P : Errand[0];
    const float Turn=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,(Look-Here).Rotation().Yaw);
    SetActorRotation(FRotator(0,GetActorRotation().Yaw+FMath::Clamp(Turn,-300*Dt,300*Dt),0));
    Move->MaxWalkSpeed=ErrandSpeed;
    if (!Hold)
    {
        // Round whatever is in the way, or past it: nobody follows a dog that is stuck behind a bench.
        FVector Course=(Errand[0]-Here).GetSafeNormal2D();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DogErrand),false,this);
        Query.AddIgnoredActor(Player);
        auto Open=[&](const FVector& Way)
        {
            const FVector Chest=Here+FVector(0,0,15);
            return !GetWorld()->SweepTestByChannel(Chest,Chest+Way*105,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(20),Query);
        };
        if (!Open(Course))
            for (float Angle : {42.f,-42.f,78.f,-78.f,104.f,-104.f})
                if (const FVector Turned=Course.RotateAngleAxis(bHusky ? Angle : -Angle,FVector::UpVector); Open(Turned)) { Course=Turned; break; }
        AddMovementInput(Course,1,true);
        Blocked=GetVelocity().Size2D()<24 ? Blocked+Dt : 0;
        if (Blocked>2) { Errand.RemoveAt(0); Blocked=0; if (!Errand.Num()) Errand.Add(Here); }
    }
    Animate(Dt,Look);
}

void AFieldDog::Mood(float Dt, ACampusGameMode* Rules, AStudentCharacter* Player, ACampusZombie* Target, bool bResting)
{
    const FVector Here=GetActorLocation();
    const float Speed=GetVelocity().Size2D();
    const float Voice=bHusky ? 1.12f : .94f;
    BarkCooldown=FMath::Max(0.f,BarkCooldown-Dt);
    GrowlCooldown=FMath::Max(0.f,GrowlCooldown-Dt);
    PantCooldown=FMath::Max(0.f,PantCooldown-Dt);

    // The nearest infected that is up and hunting: dogs read a threat long before it reaches you.
    float Near=1e9f;
    for (auto* Z : Rules->Zombies)
        if (IsValid(Z) && Z->IsAlive() && Z->bAware && !Z->bFeeder)
            Near=FMath::Min(Near,float(FVector::Dist2D(Z->GetActorLocation(),Here)));
    const bool bThreat=Near<1600.f && !Rules->InCinematic();
    Alert=FMath::FInterpTo(Alert,bThreat ? 1.f : 0.f,Dt,bThreat ? 5.f : 1.5f);
    if (bThreat && (!bAlerted || (Near<900.f && BarkCooldown<=0)) && BarkCooldown<=0)
    {
        Rules->Sound(TEXT("DogBark"),Here+FVector(0,0,40),.75f,Voice*FMath::FRandRange(.95f,1.05f));
        BarkCooldown=FMath::FRandRange(4.5f,8.f);
    }
    bAlerted=bThreat;

    // Rest: sit after a few seconds beside a stationary handler, lie down if it goes on; a threat or
    // a move brings the dog straight back to its feet.
    RestTime=bResting && !bPaddling && !bThreat ? RestTime+Dt : 0.f;
    const bool bSit=RestTime>2.5f, bLie=RestTime>(bHusky ? 16.f : 12.f);
    Sit=FMath::FInterpTo(Sit,bSit ? 1.f : 0.f,Dt,bSit ? 2.2f : 8.f);
    Lie=FMath::FInterpTo(Lie,bLie ? 1.f : 0.f,Dt,bLie ? 1.2f : 8.f);

    Growl=FMath::FInterpTo(Growl,Target ? 1.f : 0.f,Dt,6.f);
    if (Target && GrowlCooldown<=0)
    {
        Rules->Sound(TEXT("DogGrowl"),Here+FVector(0,0,40),.6f,Voice*FMath::FRandRange(.94f,1.04f));
        GrowlCooldown=3.4f;
    }

    // Exertion builds with speed and fades at rest; a winded dog pants audibly.
    Exertion=FMath::Clamp(Exertion+(Speed/650.f-.16f)*Dt*.55f,0.f,1.f);
    if (Exertion>.35f && Speed<140 && PantCooldown<=0)
    {
        Rules->Sound(TEXT("DogPant"),Here+FVector(0,0,40),.18f+.25f*Exertion,Voice);
        PantCooldown=1.6f;
    }

    // Nose down every so often while ambling or standing.
    if (!bThreat && !Target && !Fetching() && Speed<260 && Sit<.2f && !bPaddling)
    {
        SniffTimer-=Dt;
        if (SniffTimer<=0) { SniffTime=FMath::FRandRange(1.4f,2.6f); SniffTimer=FMath::FRandRange(7.f,14.f); }
    }
    SniffTime=FMath::Max(0.f,SniffTime-Dt);
    Sniff=FMath::FInterpTo(Sniff,SniffTime>0 ? 1.f : 0.f,Dt,5.f);

    // Out of the river: stop, shake hard from head to tail, throw water, and stay darker for a while.
    if (bPaddling) Wetness=1.f;
    if (bWasPaddling && !bPaddling)
    {
        Shake=1.4f;
        Rules->Sound(TEXT("Stroke"),Here,.5f,1.35f);
    }
    bWasPaddling=bPaddling;
    if (Shake>0)
    {
        Shake=FMath::Max(0.f,Shake-Dt);
        const FVector Side=GetActorRightVector()*(FMath::RandBool() ? 1.f : -1.f);
        Rules->Spray(Here+FVector(0,0,15),Side+FVector(0,0,.35f),3,330.f,true);
    }
    Wetness=FMath::Max(0.f,Wetness-Dt/150.f);
    if (Coat) Coat->SetScalarParameterValue(TEXT("Wet"),Wetness);
    if (FurLook) FurLook->SetScalarParameterValue(TEXT("Wet"),Wetness);
}

void AFieldDog::TakePosition(float Seconds,float Dt)
{
    auto* Player=Cast<AStudentCharacter>(GetOwner());
    if (!Player) return;
    const FVector P=Player->GetActorLocation(), F=Player->GetActorForwardVector();
    const FVector Side=Player->GetActorRightVector()*(bHusky ? 1 : -1);
    const float T=FMath::Clamp((Seconds-(bHusky ? .22f : 0.f))/1.55f,0.f,1.f);
    const float Left=1.f-T*T*(3-2*T);
    FVector At=P+F*(213+112*Left)+Side*(53+99*Left);
    FHitResult Floor;
    if (GetWorld()->LineTraceSingleByChannel(Floor,At,At-FVector(0,0,165),ECC_Pawn,
            FCollisionQueryParams(SCENE_QUERY_STAT(DogMark),false,this)))
        At.Z=Floor.ImpactPoint.Z+44;
    const float Snap=FMath::SmoothStep(1.55f,2.08f,Seconds);
    SetActorLocationAndRotation(At,FRotator(0,(-F-Side*.78).Rotation().Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    SetActorHiddenInGame(false);
    Attention=FMath::SmoothStep(1.72f,1.97f,Seconds)*(1-FMath::SmoothStep(2.12f,2.75f,Seconds));
    Animate(Dt,P+Side*(14+(1-Snap)*506),580*T*(1-T));
}

void ACampusGameMode::VerifyDogs(AStudentCharacter* Player)
{
    if (InCinematic()) { SkipCinematic(); return; }
    auto Check=[&](bool Pass,const TCHAR* Name)
    {
        bCheckPassed &= Pass;
        UE_LOG(LogTemp,Display,TEXT("Dog check %s | %s"),Pass ? TEXT("PASS") : TEXT("FAIL"),Name);
    };
    Player->bGodMode=true;
    if (Dogs.Num()!=2) { Check(false,TEXT("pair")); FPlatformMisc::RequestExit(false); return; }
    if (!CheckStep)
    {
        Check(!Dogs[0]->IsHusky() && Dogs[1]->IsHusky(),TEXT("Shepherd and Husky"));
        Player->SetActorLocationAndRotation({-16500,20700,92},FRotator(0,90,0),false,nullptr,ETeleportType::TeleportPhysics);
        Player->GetController()->SetControlRotation(FRotator(0,90,0));
        Player->Ammo=0;
        Player->Kits=0;
        for (int S : {-1,1})
        {
            auto* Item=GetWorld()->SpawnActor<ACampusPickup>(FVector(-16500.+S*160,21500,0),FRotator::ZeroRotator);
            Item->Setup(S<0 ? EPickup::Health : EPickup::Ammo,EWeapon::Crowbar,40);
            Pickups.Add(Item);
        }
        ++CheckStep;
    }
    if (CheckStep==1 && PlayTime>.6f)
    {
        Player->FetchKit(); Player->FetchAmmo();
        Check(Dogs[0]->Fetching() && Dogs[1]->Fetching(),TEXT("two independent fetches"));
        Player->CallDogs();
        Check(!Pickups.Last()->bReserved && !Pickups.Last(1)->bReserved,TEXT("cancel releases both supplies"));
        Player->FetchKit(); Player->FetchAmmo();
        ++CheckStep;
    }
    if (CheckStep==2 && PlayTime>6)
    {
        Check(Player->Kits==1 && Player->Ammo==12 && Pickups.Last()->Hidden>0 && Pickups.Last(1)->Hidden>0,TEXT("kit and rounds delivered once"));
        ++CheckStep;
    }
    if (CheckStep==3 || CheckStep==4)
    {
        Player->bSprint=PlayTime>7;
        Player->AddMovementInput(FVector::YAxisVector,1);
        if (CheckStep==3 && PlayTime>6.95f)
        {
            Check(Dogs[0]->GetVelocity().Size2D()>200 && Dogs[1]->GetVelocity().Size2D()>200,TEXT("follow on foot"));
            ++CheckStep;
        }
        if (PlayTime>9)
        {
            Check(Player->GetActorLocation().Y>22200 && Dogs[0]->GetVelocity().Size2D()>450 && Dogs[1]->GetVelocity().Size2D()>450
                && FVector::Dist(Dogs[0]->GetActorLocation(),Player->GetActorLocation())<480
                && FVector::Dist(Dogs[1]->GetActorLocation(),Player->GetActorLocation())<480,TEXT("keep pace with sprint"));
            Player->bSprint=false;
            ++CheckStep;
        }
    }
    if (CheckStep==5 && PlayTime>10)
    {
        Player->CallDogs();
        SpawnZombie(Player->GetActorLocation()+FVector(0,190,0),EZombieKind::Walker);
        Player->Held=1.16f;
        ++CheckStep;
    }
    if (CheckStep==6 && PlayTime>11.5f)
    {
        Check(Dogs[0]->Recovery>0 && Dogs[1]->Recovery>0,TEXT("intercept and guard"));
        Player->CallDogs();
        Player->SetActorLocationAndRotation({-16500,20700,92},FRotator(0,90,0),false,nullptr,ETeleportType::TeleportPhysics);
        Player->Scrap=3;
        Player->BuildCover();
        ++CheckStep;
    }
    if (CheckStep==7 && PlayTime>13.f)
    {
        auto* Behind=GetWorld()->SpawnActor<ACampusPickup>(FVector(-16500,21180,0),FRotator::ZeroRotator);
        Behind->Setup(EPickup::Health,EWeapon::Crowbar,0);
        Pickups.Add(Behind);
        Player->FetchKit();
        Check(Cover.Num()==1 && !Behind->bReserved && !Behind->IsHidden(),TEXT("no fetch through a barricade"));
        Check(FVector::Dist(Player->GetActorLocation(),Dogs[0]->GetActorLocation())<300 &&
            FVector::Dist(Player->GetActorLocation(),Dogs[1]->GetActorLocation())<300,TEXT("regroup after travel"));
        UE_LOG(LogTemp,Display,TEXT("Dog checks %s"),bCheckPassed ? TEXT("PASSED") : TEXT("FAILED"));
        ++CheckStep;
        FPlatformMisc::RequestExit(false);
    }
}
