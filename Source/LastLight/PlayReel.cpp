// -FightReel: a scripted player fights the first waves through the real input paths while the screen is saved
// twice a second to Saved/Reel. -WaveReel fights all six waves and seals the Dome (-ReelDoor skips to the sealing). -StoryReel walks the whole campaign on foot along the objective markers instead,
// and logs where it got stuck, went down, or waited (add -StoryStage=<chapter> to start later, -ReelDie to die in each). It exists to look at what a player sees: weapons, wounds, HUD, pack, death, restart.
#include "CampusGame.h"
#include "FieldDog.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// The campaign, played the way a hurried person would: run at the marker, shoot what is close, patch up, hold E.
void AStudentCharacter::WalkStory(ACampusGameMode* GM, APlayerController* PC, float Dt)
{
    static float Clock = 0, Shot = 0, Sample = 0, Dodge = 0, Won = 0, StageAt = 0;
    static int32 Frame = 0, Stuck = 0, Downs = 0, Stage = -1;
    static float Side = 1;
    static FVector Last = FVector::ZeroVector;
    Clock += Dt;
    if ((Shot += Dt) >= 1.f && Frame < 950)
    {
        Shot = 0;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Reel/f_%04d.png"), Frame++), true, false);
        UE_LOG(LogTemp, Display, TEXT("Walk %d t=%.0f ch=%d at %s health=%.0f inf=%.0f ammo=%d kits=%d near=%d kills=%d %s%s"), Frame - 1, Clock, GM->Run == ERun::Waves ? GM->Wave : GM->Stage,
            *GetActorLocation().ToCompactString(), Health, Infection, Clip + Ammo, Kits, GM->Zombies.Num(), Kills,
            GM->InCinematic() ? TEXT("CINE ") : TEXT(""), *GM->VoiceNow.ToString());
    }
    if (GM->bWon && !GM->InCinematic() && (Won += Dt) > 16)
    {
        UE_LOG(LogTemp, Display, TEXT("Walk finished: %.0f s, stuck %d, down %d"), Clock, Stuck, Downs);
        PC->ConsoleCommand(TEXT("quit"));
        return;
    }
    if (Clock > 950) { UE_LOG(LogTemp, Warning, TEXT("Walk gave up in chapter %d"), GM->Stage); PC->ConsoleCommand(TEXT("quit")); return; }
    if (GM->bWon || GM->InCinematic()) { TriggerOff(); return; }
    const bool bWaves = GM->Run == ERun::Waves;
    if ((bWaves ? GM->Wave : GM->Stage) != Stage)
    {
        UE_LOG(LogTemp, Display, TEXT("Walk chapter %d begins at %.0f s, the last took %.0f"), bWaves ? GM->Wave : GM->Stage, Clock, Clock - StageAt);
        Stage = bWaves ? GM->Wave : GM->Stage;
        StageAt = Clock;
        InteractOff();
    }
    // -ReelDie: killed once in every chapter past the first, and once at the generator, to prove the checkpoints.
    static const bool bDie = FParse::Param(FCommandLine::Get(), TEXT("ReelDie"));
    static uint32 Died = 0;
    const int32 Act = GM->Spool > 0 ? ChCount : GM->Stage;      // the last stand counts as one more
    if (bDie && Act && !(Died & (1u << Act)) && Health > 0 && (Act == ChCount ? GM->Spool < 50 : Clock - StageAt > 5)) { Died |= 1u << Act; Hurt(1000); }
    static float Dead = 0;
    if (Health <= 0)
    {
        if (Dead == 0) UE_LOG(LogTemp, Warning, TEXT("Walk DOWN %d in chapter %d at %s"), ++Downs, Stage, *GetActorLocation().ToCompactString());
        if ((Dead += Dt) > 6) { Dead = 0; Restart(); UE_LOG(LogTemp, Display, TEXT("Walk resumed in chapter %d, ammo %d kits %d"), GM->Stage, Ammo, Kits); }
        return;
    }
    if (GM->Mem != ACampusGameMode::EMem::Off)      // two memories and a morning: walk, and do what is asked
    {
        const FVector Here = GetActorLocation();
        SprintOff();
        TriggerOff();
        static bool bFirstDied = false;
        if (bDie && !bFirstDied && GM->Mem == ACampusGameMode::EMem::First && GM->MemAge > 6) { bFirstDied = true; Hurt(1000); return; }
        if (GM->AtTask(Here)) { if (!bInteracting) InteractOn(); return; }
        InteractOff();
        const FVector Goal = GM->Guide(Here), To = (Goal - Here).GetSafeNormal2D();
        PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), To.Rotation(), Dt, 3.f));
        if (GM->MemStill() || FVector::Dist2D(Here, Goal) < 90) { Sample = 0; Last = Here; return; }
        AddMovementInput((Dodge -= Dt) > 0 ? FVector::CrossProduct(FVector::UpVector, To) * Side + To * .3f : To, .6f);
        if ((Sample += Dt) > 1.5f)
        {
            if (FVector::Dist2D(Here, Last) < 60) { UE_LOG(LogTemp, Warning, TEXT("Walk STUCK %d in memory %d at %s going to %s"), ++Stuck, int32(GM->Mem), *Here.ToCompactString(), *Goal.ToCompactString()); Side = -Side; Dodge = .8f; }
            Sample = 0;
            Last = Here;
        }
        return;
    }
    if (GM->Day != ACampusGameMode::EDay::Off)      // the first day: stroll, listen, then run for the door
    {
        const bool bRun = GM->Day == ACampusGameMode::EDay::Run;
        static bool bFell = false;
        if (bDie && bRun && !bFell && GM->DayAge > 4) { bFell = true; Hurt(1000); return; }
        if (bRun) SprintOn(); else SprintOff();
        const FVector Here = GetActorLocation(), To = (GM->Guide(Here) - Here).GetSafeNormal2D();
        PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), To.Rotation(), Dt, 3.f));
        AddMovementInput((Dodge -= Dt) > 0 ? FVector::CrossProduct(FVector::UpVector, To) * Side + To * .3f : To, bRun ? 1.f : .45f);
        if ((Sample += Dt) > 1.5f)
        {
            if (FVector::Dist2D(Here, Last) < 60) { UE_LOG(LogTemp, Warning, TEXT("Walk STUCK %d on day one at %s"), ++Stuck, *Here.ToCompactString()); Side = -Side; Dodge = .8f; }
            Sample = 0;
            Last = Here;
        }
        return;
    }
    if (!WeaponSpec(Current).bRanged && Ammo > 0)
        for (EWeapon W : {EWeapon::Rifle, EWeapon::Pistol}) if (Owned[int32(W)]) { Equip(W); break; }
    if (Kits <= 0 && Scrap >= 2) Craft();
    if ((Health < 45 || Infection > 60) && Kits > 0) Treat();

    const FVector P = GetActorLocation(), Eye = P + FVector(0, 0, 64);
    ACampusZombie* Target = nullptr;
    float Best = bWaves || GM->Stage == ChPad || GM->Spool > 0 ? 2200 : 950;
    for (auto* Z : GM->Zombies)
        if (IsValid(Z) && Z->IsAlive() && !Z->bWatcher)
            if (const float D = FVector::Dist(Z->GetActorLocation(), P); D < Best)
            {
                FCollisionQueryParams Q;
                Q.AddIgnoredActor(this);
                Q.AddIgnoredActor(Z);
                if (GetWorld()->LineTraceTestByChannel(Eye, Z->HeadLocation(), ECC_Visibility, Q)) continue;
                Best = D;
                Target = Z;
            }
    const bool bDoor = bWaves && GM->Phase == ACampusGameMode::EPhase::Barricade;
    const bool bTask = bWaves ? bDoor && FVector::Dist2D(P, GM->Entrance) < 200 : (GM->AtTask(P) && GM->Rescue <= 0 && GM->Spool <= 0) || (GM->Stall >= 0 && FVector::Dist2D(P, FVector(300, 0, 0)) < 330);
    FVector Goal = bWaves ? GM->Entrance : GM->Guide(P);
    if (bWaves && !bDoor)       // between shots: guns and rounds off the ground, then whoever is left
    {
        double Near = 1e18;
        for (auto* K : GM->Pickups)
            if (IsValid(K) && K->Hidden <= 0 && (K->Kind != EPickup::Health || Health < 80) && (K->Kind != EPickup::Weapon || !Owned[int32(K->WeaponKind)]))
                if (const double D = FVector::DistSquared2D(K->GetActorLocation(), P); D < Near) { Near = D; Goal = K->GetActorLocation(); }
        if (GM->Phase == ACampusGameMode::EPhase::Fighting && Clip + Ammo > 20)
            for (auto* Z : GM->Zombies)
                if (IsValid(Z) && Z->IsAlive()) { Goal = Z->GetActorLocation(); break; }
    }
    const FVector Way = (Goal - P).GetSafeNormal2D();
    FVector Gaze = Goal - P;
    Gaze.Z *= .4f;
    if (Target) Gaze = Target->HeadLocation() - FVector(0, 0, 12) - Eye;
    PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), Gaze.Rotation(), Dt, Target ? 8.f : 3.5f));

    if (Target)
    {
        SprintOff();
        if (WeaponSpec(Current).bRanged)
        {
            if (Clip <= 0 && Ammo <= 0) { TriggerOff(); Equip(EWeapon(0)); }
            else if (Clip <= 0) { TriggerOff(); StartReload(); }
            else if (Reloading <= 0 && AttackCooldown <= 0) Attack();
            if (GM->Spool > 0 && GM->Stall < 0)      // circle the generator while shooting; once it stalls, go to it
            {
                const FVector Out = (P - FVector(300, 0, 0)).GetSafeNormal2D();
                AddMovementInput(FVector(-Out.Y, Out.X, 0) + Out * FMath::Clamp((560 - FVector::Dist2D(P, FVector(300, 0, 0))) / 200, -1., 1.), 1);
            }
            else if (Best < 380) AddMovementInput(-Gaze.GetSafeNormal2D(), 1);
        }
        else
        {
            if (Best > 170) AddMovementInput(Gaze.GetSafeNormal2D(), 1);
            if (Best < 230 && AttackCooldown <= 0) Attack();
        }
        if (Best < 170 && !WeaponSpec(Current).bRanged) Shove();
        if (Best < 500) { Sample = 0; Last = P; if (!bTask && GM->Stall < 0) return; }
    }
    else TriggerOff();
    if (bTask) { SprintOff(); if (!bInteracting) InteractOn(); return; }
    InteractOff();
    const bool bHolding = (GM->Spool > 0 && GM->Stall < 0) || (!bWaves && GM->Stage == ChPad && GM->AtTask(P));
    if (bHolding) { Sample = 0; Last = P; return; }
    if (!Target) SprintOn();
    if ((Dodge -= Dt) > 0) AddMovementInput(FVector::CrossProduct(FVector::UpVector, Way) * Side + Way * .3f, 1);
    else AddMovementInput(Way, 1);
    if ((Sample += Dt) > 1.5f)
    {
        if (FVector::Dist2D(P, Last) < 120 && FVector::Dist2D(P, Goal) > 150)
        {
            FHitResult Block;
            FCollisionQueryParams Own(SCENE_QUERY_STAT(ReelBlock), false, this);
            GetWorld()->SweepSingleByChannel(Block, P, P + Way * 80, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34, 80), Own);
            UE_LOG(LogTemp, Warning, TEXT("Walk STUCK %d in chapter %d at %s going to %s, behind %s %s"), ++Stuck, Stage,
                *P.ToCompactString(), *Goal.ToCompactString(), *GetNameSafe(Block.GetActor()), *GetNameSafe(Block.GetComponent()));
            Side = -Side;
            Dodge = .6f + .3f * (Stuck % 4);
            JumpOn();
        }
        Sample = 0;
        Last = P;
    }
}

void AStudentCharacter::TickReel(float Dt)
{
    static const bool bStory = FParse::Param(FCommandLine::Get(), TEXT("StoryReel"));
    static const bool bAllWaves = FParse::Param(FCommandLine::Get(), TEXT("WaveReel"));
    if (bStory || bAllWaves)
    {
        auto* Rules = GetWorld()->GetAuthGameMode<ACampusGameMode>();
        static bool bBegun = false;
        if (Rules && bAllWaves && !bBegun)
        {
            bBegun = true;
            Rules->ChangeMode(ERun::Waves);
            if (FParse::Param(FCommandLine::Get(), TEXT("ReelDoor"))) Rules->Phase = ACampusGameMode::EPhase::Barricade;     // straight to the end
            return;
        }
        if (auto* Pad = Cast<APlayerController>(GetController()); Rules && Pad) WalkStory(Rules, Pad, Dt);
        return;
    }
    static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("FightReel"));
    if (!bOn) return;
    auto* GM = GetWorld()->GetAuthGameMode<ACampusGameMode>();
    auto* PC = Cast<APlayerController>(GetController());
    if (!GM || !PC) return;
    static float Clock = 0, Shot = 0, Dead = 0;
    static int32 Frame = 0, Step = 0;
    static bool bWaves = false;
    if (!bWaves) { bWaves = true; GM->ChangeMode(ERun::Waves); return; }
    if ((Shot += Dt) >= .5f && Frame < 400)
    {
        Shot = 0;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Reel/f_%04d.png"), Frame++), false, false);
        UE_LOG(LogTemp, Display, TEXT("Reel %d t=%.1f weapon=%d clip=%d health=%.0f kills=%d wave=%d"), Frame - 1, Clock, int32(Current), Clip, Health, Kills, GM->Wave);
        for (auto* D : GM->Dogs) if (IsValid(D)) UE_LOG(LogTemp, Display, TEXT("   dog %s"), *D->Report(GM, this));
    }
    if (GM->InCinematic()) return;
    Clock += Dt;
    // Loadout changes through the fight; the last act stands still and takes it.
    struct FAct { float At; int32 Weapon; };
    static const FAct Acts[] = {{0, 0}, {14, 3}, {26, 4}, {42, 5}, {58, 2}, {70, -1}, {73, -2}};
    while (Step < UE_ARRAY_COUNT(Acts) && Clock >= Acts[Step].At)
    {
        const int32 W = Acts[Step++].Weapon;
        if (W >= 0) Give(EWeapon(W));
        else bPack = W == -1;
        TriggerOff();
        AimOff();
    }
    bGodMode = Clock < 70;
    if (Health <= 0)
    {
        if ((Dead += Dt) > 7) { Dead = -999; Restart(); Clock = 80; }
        return;
    }
    if (Clock > 84 && Dead < 0) { PC->ConsoleCommand(TEXT("quit")); return; }
    if (Clock > 70) return;
    ACampusZombie* Target = nullptr;
    float Best = 1e9f;
    for (auto* Z : GM->Zombies)
        if (IsValid(Z) && Z->IsAlive())
            if (const float D = FVector::Dist(Z->GetActorLocation(), GetActorLocation()); D < Best) { Best = D; Target = Z; }
    if (!Target) { TriggerOff(); return; }
    const FVector Aim = Target->HeadLocation() - FVector(0, 0, 12);
    PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), (Aim - Camera->GetComponentLocation()).Rotation(), Dt, 7.f));
    const FVector Ahead = GetActorForwardVector();
    if (WeaponSpec(Current).bRanged)
    {
        if (Best < 420) AddMovementInput(Ahead, -1);
        if (Clip <= 0) { TriggerOff(); StartReload(); }
        else if (Reloading <= 0)
        {
            if (FMath::Fmod(Clock, 8.f) > 3 && !bAiming) AimOn();
            if (AttackCooldown <= 0 && Best < 3000) { Attack(); }
        }
    }
    else
    {
        if (Best > 170) AddMovementInput(Ahead, 1);
        else if (Best < 110) AddMovementInput(Ahead, -1);
        if (Best < 230 && AttackCooldown <= 0) Attack();
        if (Best < 160 && FMath::Fmod(Clock, 6.f) < Dt) Shove();
    }
}
