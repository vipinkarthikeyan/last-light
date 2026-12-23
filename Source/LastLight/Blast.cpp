// Explosions: fuel drums the player can shoot, the blast that throws the infected, and the fire
// left burning in the wreck. Visuals are AFireFX (Fire.cpp); bodies and debris are Chaos physics.
#include "CampusGame.h"
#include "Fire.h"
#include "HeroScene.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

void ACampusZombie::Blast(const FVector& Fling)
{
    if (!IsAlive())
    {
        if (GetMesh()->IsSimulatingPhysics()) GetMesh()->SetAllPhysicsLinearVelocity(Fling * .6f, true);
        return;
    }
    Health = 0;
    // Scorched by the fireball.
    Blood = FMath::Min(1.f, Blood + .3f);
    if (Skin)
    {
        Skin->SetScalarParameterValue(TEXT("Blood"), Blood);
        Skin->SetScalarParameterValue(TEXT("Grime"), 1.f);
        Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.45f, .42f, .4f));
    }
    for (auto* D : HostLooks)
    {
        D->SetScalarParameterValue(TEXT("Blood"), Blood);
        D->SetScalarParameterValue(TEXT("Grime"), 1.f);
        D->SetScalarParameterValue(TEXT("Char"), .3f);
    }
    Die(Fling, false);
}

AActor* ACampusGameMode::SpawnFuelDrum(const FVector& At, float Yaw)
{
    UStaticMesh* Drum = Hero::Mega(TEXT("rusty_metal_barrel_ui1maewga"));
    if (!Drum) return nullptr;
    UBoxComponent* Box = Hero::SpawnProp(GetWorld(), Drum, FTransform(FRotator(0, Yaw, 0), At), false);
    if (!Box) return nullptr;
    // Marked by a hazard placard so players learn which drums are full.
    Box->ComponentTags.Add(TEXT("Explosive"));
    AActor* DrumActor = Box->GetOwner();
    FuelDrums.Add(DrumActor);
    return DrumActor;
}

void ACampusGameMode::DetonateDrum(UPrimitiveComponent* Drum)
{
    if (!Drum || !IsValid(Drum->GetOwner())) return;
    const FVector At = Drum->Bounds.Origin;
    AActor* DrumActor = Drum->GetOwner();
    FuelDrums.Remove(DrumActor);
    DrumActor->Destroy();
    Explode(At - FVector(0, 0, 20), 720.f, 1.f);
}

void ACampusGameMode::Explode(const FVector& At, float Radius, float Scale)
{
    UWorld* W = GetWorld();
    if (auto* FX = W->SpawnActor<AFireFX>(At, FRotator::ZeroRotator)) FX->InitBlast(Scale);
    // What's left keeps burning for a while.
    FHitResult Floor;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BlastFloor), false);
    const FVector Base = W->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 60), At - FVector(0, 0, 400), ECC_Visibility, Q)
        ? Floor.ImpactPoint : At;
    if (auto* Fire = W->SpawnActor<AFireFX>(Base, FRotator::ZeroRotator)) Fire->InitFire(.85f * Scale, true, 45.f);
    Sound(TEXT("Explosion"), At, Scale, 1.f);

    for (ACampusZombie* Z : Zombies)
    {
        if (!IsValid(Z)) continue;
        const FVector D = Z->GetActorLocation() - At;
        const float Dist = D.Size();
        if (Dist > Radius) continue;
        const float F = 1 - Dist / Radius;
        Z->Blast(D.GetSafeNormal2D() * (650.f + 1500.f * F) + FVector(0, 0, 420.f + 950.f * F));
    }
    // Loose physics bodies (luggage, debris) are thrown as well.
    TArray<FOverlapResult> Hits;
    FCollisionObjectQueryParams Objects(ECC_PhysicsBody);
    W->OverlapMultiByObjectType(Hits, At, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Radius));
    for (const FOverlapResult& H : Hits)
        if (UPrimitiveComponent* C = H.GetComponent(); C && C->IsSimulatingPhysics())
            C->AddRadialImpulse(At, Radius, 1800.f * Scale, RIF_Linear, true);
    // A drum caught in the fireball goes up as well, a beat later.
    for (int32 I = FuelDrums.Num() - 1; I >= 0; --I)
        if (IsValid(FuelDrums[I]) && FVector::Dist(FuelDrums[I]->GetActorLocation(), At) < Radius * .8f)
        {
            TWeakObjectPtr<AActor> Next = FuelDrums[I];
            FTimerHandle Handle;
            W->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Next]()
            {
                if (Next.IsValid())
                    if (auto* Box = Next->FindComponentByClass<UBoxComponent>()) DetonateDrum(Box);
            }), .35f, false);
        }
    if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0); P && FVector::Dist(P->GetActorLocation(), At) < Radius * 2.5f)
        HitStop(.06f);
}

void ACampusGameMode::PlaceFuelDrums()
{
    // Fuel the checkpoint crews stockpiled for the generators, left where the line broke.
    const FVector Spots[] = {{-3650, 760, -10}, {-3560, 690, -10}, {-5200, -820, -10}, {420, -1640, -10}, {-7900, 900, -10}};
    for (const FVector& P : Spots) SpawnFuelDrum(P, FMath::FRandRange(0.f, 360.f));
}

void ACampusGameMode::PlaceFlares()
{
    // Road flares marking the checkpoint lane in front of the Dome, still burning.
    for (const FVector& P : {FVector(1990, -120, -8), FVector(2060, 160, -8)})
        if (auto* F = GetWorld()->SpawnActor<AFireFX>(P, FRotator(0, P.Y < 0 ? 25.f : 160.f, 0))) F->InitFlare();
}
