// -FightReel: a scripted player fights the first waves through the real input paths while the screen is saved
// twice a second to Saved/Reel. It exists to look at what a player sees: weapons, wounds, HUD, pack, death, restart.
#include "CampusGame.h"
#include "FieldDog.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AStudentCharacter::TickReel(float Dt)
{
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
