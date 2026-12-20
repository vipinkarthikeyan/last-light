// Physics-driven hit reactions for the infected.
//
// Living infected carry the 13-body ragdoll from Ragdoll.cpp as kinematic bodies. A hit hands the
// chest, head and arms to the physics solver for half a second: the impulse lands on the body
// nearest the impact point, and the physical-animation motors pull the limbs back toward the
// animated pose while the blend fades out. The legs stay animated so the infected keeps its
// footing (a second leg hit drops it instead: see GoDown).

#include "CampusGame.h"
#include "InfectedAnim.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Animation/AnimSequence.h"

namespace
{
    const FName Chest(TEXT("Spine1"));

    FPhysicalAnimationData Motors(float Scale)
    {
        FPhysicalAnimationData D;
        D.bIsLocalSimulation = true;          // track the animated pose relative to the kinematic hips
        D.OrientationStrength = 165.f * Scale;   // tuned with -VerifyRagdoll: ~24 cm head snap on a heavy blow
        D.AngularVelocityStrength = 14.f * Scale;
        D.PositionStrength = 0.f;
        D.VelocityStrength = 0.f;
        return D;
    }
}

void ACampusZombie::UseRagdollBodies()
{
    auto* GM = Cast<ACampusGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr);
    UPhysicsAsset* Body = GM ? GM->RagdollFor(GetMesh()) : nullptr;
    if (!Body || FParse::Param(FCommandLine::Get(), TEXT("NoLiveBodies"))) return;
    if (GetMesh()->GetPhysicsAsset() != Body) GetMesh()->SetPhysicsAsset(Body, true);
    // Bodies must take part in physics to be simulated on a hit, but never push the player,
    // their own capsule or the camera.
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    GetMesh()->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
    if (Physical) Physical->SetSkeletalMeshComponent(GetMesh());
}

void ACampusZombie::PhysicalHit(const FVector& Point, const FVector& Dir, float Kick, float Length)
{
    if (!Physical || !IsAlive() || bCorpse || GetMesh()->GetBodyInstance(Chest) == nullptr) return;
    // The body nearest the blow takes the impulse; the chest takes a share so the torso reacts too.
    static const FName Candidates[] = { TEXT("Head"), TEXT("Spine1"), TEXT("LeftArm"), TEXT("RightArm"),
                                        TEXT("LeftForeArm"), TEXT("RightForeArm") };
    FName Struck = Chest;
    float Best = TNumericLimits<float>::Max();
    for (const FName& Bone : Candidates)
    {
        const float D = FVector::DistSquared(GetMesh()->GetBoneLocation(Bone), Point);
        if (D < Best) { Best = D; Struck = Bone; }
    }
    float MotorScale = 1.f, KickScale = 1.f;
    FParse::Value(FCommandLine::Get(), TEXT("ReactMotor="), MotorScale);
    FParse::Value(FCommandLine::Get(), TEXT("ReactKick="), KickScale);
    Kick *= KickScale;
    if (React <= 0.f)
    {
        Physical->ApplyPhysicalAnimationSettingsBelow(Chest, Motors(MotorScale), true);
        GetMesh()->SetAllBodiesBelowSimulatePhysics(Chest, true, true);
    }
    ReactLength = Length;
    React = Length;
    GetMesh()->SetAllBodiesBelowPhysicsBlendWeight(Chest, 1.f, false, true);
    const FVector Push = (Dir.GetSafeNormal2D() + FVector(0, 0, .12f)).GetSafeNormal();
    GetMesh()->AddImpulse(Push * Kick, Struck, true);
    if (Struck != Chest) GetMesh()->AddImpulse(Push * Kick * .45f, Chest, true);
}

void ACampusZombie::TickReact(float Dt)
{
    if (React <= 0.f) return;
    React = FMath::Max(0.f, React - Dt);
    // Hold full physics for the first third, then ease back into the animation.
    const float A = React / FMath::Max(.01f, ReactLength);
    const float Weight = FMath::SmoothStep(0.f, .66f, A);
    if (React <= 0.f)
    {
        GetMesh()->SetAllBodiesBelowSimulatePhysics(Chest, false, true);
        GetMesh()->SetAllBodiesBelowPhysicsBlendWeight(Chest, 0.f, false, true);
        return;
    }
    GetMesh()->SetAllBodiesBelowPhysicsBlendWeight(Chest, Weight, false, true);
}

void ACampusZombie::GoDown(const FVector& Dir)
{
    if (bDowned || Kind == EZombieKind::Crawler || !IsAlive()) return;
    bDowned = true;
    Kind = EZombieKind::Crawler;
    // The capsule shrinks to crawler height without moving the body in the world.
    GetCapsuleComponent()->SetCapsuleHalfHeight(38);
    AddActorWorldOffset(FVector(0, 0, -50));
    GetMesh()->AddLocalOffset(FVector(0, 0, 50));
    Moving = Crawl ? Crawl : Moving;
    MoveRate = 1.f;
    Speed = 85.f;
    Bite *= .7f;
    bLimp = false;
    GetCharacterMovement()->MaxWalkSpeed = Speed;
    Lunge = AlertDelay = 0;
    LungeCooldown = 1.6f;
    if (State == EState::Attacking || State == EState::Emerging) State = EState::Chasing;
    StartChasing();
    // A slower blend than a gait change reads as the collapse.
    if (auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance())) Node->Motion.BlendSeconds = .55f;
    PhysicalHit(GetMesh()->GetBoneLocation(Chest), Dir + FVector(0, 0, -.6f), 800.f, .9f);
    if (auto* GM = Cast<ACampusGameMode>(GetWorld()->GetAuthGameMode()))
        GM->Sound(TEXT("Impact"), GetActorLocation(), .6f, .62f);
}
