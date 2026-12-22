// The Charles as a physical body of water: the player swims and climbs out, bodies float and drift,
// and everything rides the same Gerstner waves the water material draws (CharlesWaves.h).

#include "CampusGame.h"
#include "CharlesWaves.h"
#include "CharlesWeather.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"

namespace
{
    ACampusGameMode* Rules(UWorld* W) { return W ? Cast<ACampusGameMode>(W->GetAuthGameMode()) : nullptr; }
    float StormOf(ACampusGameMode* GM) { return GM && GM->Weather ? GM->Weather->Storm : 0.f; }
}

void AStudentCharacter::TickWater(float Dt)
{
    ACampusGameMode* GM = Rules(GetWorld());
    UCharacterMovementComponent* Move = GetCharacterMovement();
    const float Now = GetWorld()->GetTimeSeconds();
    const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector L = GetActorLocation();

    // Hauling out onto a ledge: a short eased climb, then back on foot.
    if (Climb > 0)
    {
        Climb = FMath::Max(0.f, Climb - Dt);
        const float A = 1.f - Climb / .6f;
        const float Up = FMath::SmoothStep(0.f, .55f, A), Over = FMath::SmoothStep(.35f, 1.f, A);
        SetActorLocation(FVector(FMath::Lerp(ClimbFrom.X, ClimbTo.X, Over), FMath::Lerp(ClimbFrom.Y, ClimbTo.Y, Over),
                                 FMath::Lerp(ClimbFrom.Z, ClimbTo.Z, Up)), false, nullptr, ETeleportType::TeleportPhysics);
        if (Climb <= 0)
        {
            Move->SetMovementMode(MOVE_Walking);
            Move->Velocity = FVector::ZeroVector;
            if (GM) GM->Sound(TEXT("Step"), GetActorLocation(), .5f, .8f);
        }
        return;
    }

    const bool bOver = Charles::InBasin(L.X);
    const float Surface = bOver ? float(Charles::Height(L.X, L.Y, Now, StormOf(GM))) : -1e9f;
    const float Feet = float(L.Z) - Half;

    if (!bSwimming)
    {
        if (!bOver || Feet > Surface - 45) return;
        // In: the water takes most of the momentum and throws up a splash sized to the fall.
        bSwimming = true;
        bSprint = bAiming = false;
        StopJumping();
        const float Fall = FMath::Max(0.f, float(-Move->Velocity.Z));
        if (GM) GM->Splash(FVector(L.X, L.Y, Surface), FMath::Clamp(Fall / 520.f, .35f, 2.f));
        Move->SetMovementMode(MOVE_Flying);
        Move->MaxFlySpeed = 170.f;
        Move->BrakingDecelerationFlying = 0.f;   // water drag is applied below instead
        Move->Velocity = FVector(Move->Velocity.X * .3f, Move->Velocity.Y * .3f, FMath::Max(Move->Velocity.Z * .25f, -260.f));
        StrokeTimer = .4f;
        return;
    }

    if (!bOver) { bSwimming = false; Move->SetMovementMode(MOVE_Falling); return; }

    // Standing depth reached (a shelving bank or a ramp): walk out.
    FHitResult Floor;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(SwimFloor), false, this);
    if (GetWorld()->LineTraceSingleByChannel(Floor, L, L - FVector(0, 0, Half + 25), ECC_Visibility, Q)
        && Floor.ImpactNormal.Z > .7f && Floor.ImpactPoint.Z > Surface - 55)
    {
        bSwimming = false;
        Move->SetMovementMode(MOVE_Walking);
        return;
    }

    // Buoyancy: eyes ride just above the surface, heaving with each wave; water drag damps it.
    const float EyeAbove = Camera ? float(Camera->GetComponentLocation().Z - L.Z) : 64.f;
    const float Target = Surface + 13.f - EyeAbove;
    FVector V = Move->Velocity;
    V.Z += ((Target - float(L.Z)) * 11.f - V.Z * 3.4f) * Dt;
    // Water drag: you glide a little after a stroke, then stop.
    const float Drag = FMath::Exp(-(Move->GetCurrentAcceleration().IsNearlyZero() ? 2.2f : .6f) * Dt);
    V.X *= Drag;
    V.Y *= Drag;
    Move->Velocity = V;

    // Cold, heavy clothes: swimming costs stamina, and an exhausted swimmer slows to a crawl.
    Energy = FMath::Max(0.f, Energy - Dt * 3.f);
    Move->MaxFlySpeed = Energy > 10 ? 170.f : 95.f;

    const float Speed2D = V.Size2D();
    StrokeTimer -= Dt * (Speed2D > 50 ? 1.f : .25f);
    if (StrokeTimer <= 0 && GM)
    {
        StrokeTimer = FMath::FRandRange(.85f, 1.05f);
        const FVector At(L.X, L.Y, Surface);
        GM->Sound(TEXT("Stroke"), At, Speed2D > 50 ? .5f : .2f, FMath::FRandRange(.9f, 1.1f));
        if (GM->Weather) GM->Weather->Ripple(At + GetActorForwardVector() * 30, Speed2D > 50 ? .45f : .16f);
        if (Speed2D > 50)
            GM->Spray(At + GetActorForwardVector() * 45, FVector(0, 0, 1) + GetActorForwardVector() * .4f, 7, 230.f, true);
    }
    // Swimming into a reachable ledge hauls you out without needing jump.
    if (Speed2D > 60) TryClimbOut(false);
}

bool AStudentCharacter::TryClimbOut(bool bForce)
{
    if (!bSwimming || Climb > 0) return false;
    const FVector L = GetActorLocation();
    const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FVector Dir = GetCharacterMovement()->Velocity.GetSafeNormal2D();
    if (bForce || Dir.IsNearlyZero()) Dir = GetActorForwardVector().GetSafeNormal2D();
    const float Surface = float(Charles::Height(L.X, L.Y, GetWorld()->GetTimeSeconds(), StormOf(Rules(GetWorld()))));
    FCollisionQueryParams Q(SCENE_QUERY_STAT(SwimLedge), false, this);
    // The longer reaches go over the railing that stands just behind the coping.
    for (float Reach : {70.f, 110.f, 150.f, 190.f, 230.f})
    {
        const FVector Probe = L + Dir * Reach;
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Probe + FVector(0, 0, 260), Probe - FVector(0, 0, 120), ECC_Visibility, Q))
            continue;
        const float Rise = float(Hit.ImpactPoint.Z) - Surface;
        if (Hit.ImpactNormal.Z < .75f || Rise < 8.f || Rise > 235.f) continue;
        const FVector To = Hit.ImpactPoint + FVector(0, 0, Half + 3);
        if (GetWorld()->OverlapBlockingTestByChannel(To, FQuat::Identity, ECC_Pawn,
                FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius(), Half - 2), Q))
            continue;
        ClimbFrom = L;
        ClimbTo = To;
        Climb = .6f;
        bSwimming = false;
        GetCharacterMovement()->StopMovementImmediately();
        if (auto* GM = Rules(GetWorld())) GM->Spray(FVector(L.X, L.Y, Surface), FVector::UpVector, 18, 200.f, true);
        return true;
    }
    return false;
}

void ACampusZombie::TickFloat(float Dt)
{
    USkeletalMeshComponent* M = GetMesh();
    if (!M->IsSimulatingPhysics()) return;
    const FVector Hips = M->GetBoneLocation(TEXT("Hips"));
    if (!Charles::InBasin(Hips.X)) { bInWater = false; return; }
    ACampusGameMode* GM = Rules(GetWorld());
    const float Now = GetWorld()->GetTimeSeconds(), Storm = StormOf(GM);
    const float Surface = float(Charles::Height(Hips.X, Hips.Y, Now, Storm));
    if (!bInWater)
    {
        if (Hips.Z > Surface + 10) return;
        bInWater = true;
        const float Fall = FMath::Max(0.f, float(-M->GetPhysicsLinearVelocity(TEXT("Hips")).Z));
        if (GM) GM->Splash(FVector(Hips.X, Hips.Y, Surface), FMath::Clamp(Fall / 500.f, .4f, 1.6f));
        M->WakeAllRigidBodies();
        // Hitting the water takes most of the plunge out of the fall.
        M->SetAllPhysicsLinearVelocity(M->GetPhysicsLinearVelocity(TEXT("Hips")) * .3f);
    }
    // Bobbing bodies send out slow rings.
    if (GM && GM->Weather && FMath::Fmod(DeadTime, 2.3f) < Dt) GM->Weather->Ripple(Hips, .2f);
    // A drowned body floats face-down just awash: lungs and clothes hold the torso up, limbs hang.
    // Lift per body as a multiple of gravity when fully under; the chest's air keeps the back awash.
    static const TPair<const TCHAR*, float> Floats[] = {
        {TEXT("Spine1"), 2.4f}, {TEXT("Hips"), 1.9f}, {TEXT("Head"), 1.4f},
        {TEXT("LeftArm"), 1.35f}, {TEXT("RightArm"), 1.35f}, {TEXT("LeftUpLeg"), 1.4f}, {TEXT("RightUpLeg"), 1.4f},
        {TEXT("LeftForeArm"), 1.2f}, {TEXT("RightForeArm"), 1.2f}, {TEXT("LeftLeg"), 1.2f}, {TEXT("RightLeg"), 1.2f},
        {TEXT("LeftFoot"), 1.1f}, {TEXT("RightFoot"), 1.1f} };
    // The basin drifts slowly seaward and the wind pushes floating things downwind.
    const FVector Drift(4.f, 9.f + 14.f * Storm, 0.f);
    for (const auto& F : Floats)
    {
        const FName Bone(F.Key);
        if (!M->GetBodyInstance(Bone)) continue;
        const FVector P = M->GetBoneLocation(Bone);
        const float S = float(Charles::Height(P.X, P.Y, Now, Storm));
        const float Submerged = FMath::Clamp((S - float(P.Z) + 12.f) / 30.f, 0.f, 1.f);
        if (Submerged <= 0) continue;
        const FVector Vel = M->GetPhysicsLinearVelocity(Bone);
        FVector Accel(0, 0, 981.f * F.Value * Submerged);
        Accel += (Drift - Vel) * FVector(1.1f, 1.1f, 2.4f) * Submerged;   // drag toward the moving water
        // Integrated straight into each body's velocity (one step of buoyancy and drag).
        M->SetPhysicsLinearVelocity(Vel + Accel * Dt, false, Bone);
    }
}

// -VerifyWater: falls into the basin, floats, hauls out at the Cambridge wall; a body floats; boats ride.
void ACampusGameMode::VerifyWater(AStudentCharacter* Player)
{
    auto Check = [this](bool bOK, const FString& Label)
    {
        bCheckPassed &= bOK;
        UE_LOG(LogTemp, Display, TEXT("Water check %s | %s"), bOK ? TEXT("PASS") : TEXT("FAIL"), *Label);
    };
    const float Now = GetWorld()->GetTimeSeconds(), Storm = StormOf(this);
    if (CheckStep == 0 && Elapsed > 1.f)
    {
        Player->bGodMode = true;
        Player->SetActorLocation(FVector(-24000, 24600, 300), false, nullptr, ETeleportType::TeleportPhysics);
        SpawnZombie(FVector(-24400, 24300, 140), EZombieKind::Walker);
        if (Zombies.Num()) Zombies.Last()->TakeHit(500, FVector(-24400, 24800, 140), Zombies.Last()->HeadLocation(), true, false, false);
        ++CheckStep;
    }
    else if (CheckStep == 1 && Elapsed > 6.f)
    {
        const FVector Eye = Player->Camera->GetComponentLocation();
        const float S = float(Charles::Height(Eye.X, Eye.Y, Now, Storm));
        Check(Player->bSwimming, TEXT("falling in starts swimming"));
        Check(FMath::Abs(float(Eye.Z) - S - 13.f) < 25.f, FString::Printf(TEXT("eyes ride the surface (%.1f cm above)"), float(Eye.Z) - S));
        if (Zombies.Num() && IsValid(Zombies.Last()))
        {
            const FVector Hips = Zombies.Last()->GetMesh()->GetBoneLocation(TEXT("Hips"));
            const float H = float(Charles::Height(Hips.X, Hips.Y, Now, Storm));
            Check(Zombies.Last()->bInWater && FMath::Abs(float(Hips.Z) - H) < 45.f,
                  FString::Printf(TEXT("drowned body floats (hips %.1f cm from surface)"), float(Hips.Z) - H));
        }
        int32 Boats = 0, Riding = 0;
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
            if (It->ActorHasTag(TEXT("Moored")))
            {
                ++Boats;
                const FVector B = It->GetActorLocation();
                Riding += FMath::Abs(float(B.Z - Charles::Height(B.X, B.Y, Now, Storm))) < 14.f ? 1 : 0;
            }
        Check(Boats > 0 && Riding == Boats, FString::Printf(TEXT("%d of %d boats ride the waves"), Riding, Boats));
        // Swim to the Cambridge embankment and haul out.
        const float S2 = float(Charles::Height(-20120, 22600, Now, Storm));
        Player->SetActorLocation(FVector(-20120, 22600, S2 + 13 - Player->Camera->GetRelativeLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
        Player->GetController()->SetControlRotation(FRotator(0, 0, 0));
        Player->SetActorRotation(FRotator(0, 0, 0));
        ++CheckStep;
    }
    else if (CheckStep == 2 && Elapsed > 6.5f)
    {
        Check(Player->TryClimbOut(true), TEXT("ledge found at the embankment"));
        ++CheckStep;
    }
    else if (CheckStep == 3 && Elapsed > 8.f)
    {
        Check(!Player->bSwimming && Player->GetCharacterMovement()->MovementMode == MOVE_Walking && Player->GetActorLocation().X > -20000,
              FString::Printf(TEXT("climbed out onto the bank (at %s)"), *Player->GetActorLocation().ToString()));
        UE_LOG(LogTemp, Display, TEXT("Water checks %s"), bCheckPassed ? TEXT("PASSED") : TEXT("FAILED"));
        ++CheckStep;
        FPlatformMisc::RequestExit(false);
    }
}
