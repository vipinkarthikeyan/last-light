#include "Fire.h"
#include "FieldAudio.h"
#include "Components/AudioComponent.h"
#include "HeroScene.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    UStaticMesh* Basic(const TCHAR* Name)
    {
        return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
    }
    float EaseOut(float X) { X = FMath::Clamp(X, 0.f, 1.f); return 1 - FMath::Pow(1 - X, 3.f); }
}

AFireFX::AFireFX()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    R.Initialize(int32(GetUniqueID()));
}

AFireFX::FCard& AFireFX::AddCard(ECard Kind, UMaterialInterface* Material, const FVector& Offset, FVector2D Size)
{
    FCard& C = Cards.AddDefaulted_GetRef();
    C.Kind = Kind;
    C.Offset = Offset;
    C.Size0 = C.Size1 = Size;
    C.Mesh = NewObject<UStaticMeshComponent>(this);
    C.Mesh->SetupAttachment(RootComponent);
    C.Mesh->SetStaticMesh(Basic(TEXT("Plane")));
    C.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C.Mesh->SetCastShadow(false);
    C.Mesh->SetReceivesDecals(false);
    // Additive flame draws over the smoke it sits in.
    C.Mesh->SetTranslucentSortPriority(Kind == ECard::Flame || Kind == ECard::Ball ? 2 : 0);
    if (Material)
    {
        C.Mat = UMaterialInstanceDynamic::Create(Material, this);
        C.Mat->SetScalarParameterValue(TEXT("Seed"), R.FRandRange(0.f, 50.f));
        C.Mesh->SetMaterial(0, C.Mat);
    }
    C.Mesh->RegisterComponent();
    C.Mesh->SetVisibility(false);
    CardMeshes.Add(C.Mesh);
    return C;
}

void AFireFX::SpawnEmbers(int32 Count, float Speed, float Spread, float LifeTime)
{
    if (!Embers)
    {
        Embers = NewObject<UInstancedStaticMeshComponent>(this);
        Embers->SetupAttachment(RootComponent);
        Embers->SetStaticMesh(Basic(TEXT("Sphere")));
        Embers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Embers->SetCastShadow(false);
        if (auto* Glow = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), this))
        {
            Glow->SetVectorParameterValue(TEXT("Color"), bFlare ? FLinearColor(1.f, .35f, .25f) : FLinearColor(1.f, .42f, .08f));
            Glow->SetScalarParameterValue(TEXT("Intensity"), bBlast ? 90.f : 45.f);
            Embers->SetMaterial(0, Glow);
        }
        Embers->SetUsingAbsoluteLocation(true);
        Embers->SetUsingAbsoluteRotation(true);
        Embers->SetUsingAbsoluteScale(true);
        Embers->SetWorldTransform(FTransform::Identity);
        Embers->RegisterComponent();
    }
    const FVector Base = GetActorLocation();
    for (int32 I = 0; I < Count; ++I)
    {
        FVector Dir = R.VRand();
        Dir.Z = FMath::Abs(Dir.Z) * (bBlast ? 1.f : 3.f) + (bBlast ? .15f : 1.f);
        Dir.Normalize();
        EmberPos.Add(Base + FVector(R.FRandRange(-Spread, Spread), R.FRandRange(-Spread, Spread), bBlast ? 60.f * Scale : 40.f * Scale));
        EmberVel.Add(Dir * Speed * R.FRandRange(.45f, 1.f));
        EmberAge.Add(0.f);
        EmberLife.Add(LifeTime * R.FRandRange(.5f, 1.f));
        Embers->AddInstance(FTransform(FRotator::ZeroRotator, EmberPos.Last(), FVector::ZeroVector), true);     // sized in Tick
    }
}

void AFireFX::SpawnDebris(int32 Count, float Speed)
{
    UStaticMesh* Cube = Basic(TEXT("Cube"));
    UMaterialInterface* Char = Hero::Paint(this, FLinearColor(.035f, .03f, .027f), .6f, .7f);
    UMaterialInterface* Paint = Hero::Paint(this, FLinearColor(.32f, .035f, .02f), .3f, .55f);
    for (int32 I = 0; I < Count; ++I)
    {
        // Torn sheet metal and lumps of the drum, simulated by Chaos and thrown by the blast.
        auto* Piece = NewObject<UStaticMeshComponent>(this);
        Piece->SetupAttachment(RootComponent);
        Piece->SetStaticMesh(Cube);
        Piece->SetMaterial(0, I % 3 ? Char : Paint);
        const bool bSheet = I % 4 != 0;
        Piece->SetRelativeLocation(R.VRand() * 25.f * Scale + FVector(0, 0, 40 * Scale));
        Piece->SetRelativeRotation(FRotator(R.FRandRange(0.f, 360.f), R.FRandRange(0.f, 360.f), R.FRandRange(0.f, 360.f)));
        Piece->SetRelativeScale3D(bSheet ? FVector(R.FRandRange(.08f, .26f), R.FRandRange(.06f, .2f), .012f) * Scale
                                         : FVector(R.FRandRange(.05f, .12f)) * Scale);
        Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
        Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Piece->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
        Piece->SetCastShadow(true);
        Piece->RegisterComponent();
        Piece->SetSimulatePhysics(true);
        Piece->SetMassOverrideInKg(NAME_None, bSheet ? 1.2f : 3.f);
        FVector Dir = R.VRand();
        Dir.Z = FMath::Abs(Dir.Z) + .35f;
        Piece->SetPhysicsLinearVelocity(Dir.GetSafeNormal() * Speed * R.FRandRange(.4f, 1.f));
        Piece->SetPhysicsAngularVelocityInDegrees(R.VRand() * R.FRandRange(400.f, 1400.f));
    }
}

void AFireFX::InitFire(float InScale, bool bLight, float LifeSeconds)
{
    Scale = InScale;
    Life = LifeSeconds;
    if (auto* Crackle = FieldAudio::Load(TEXT("Fire")))
    {
        auto* Audio = NewObject<UAudioComponent>(this);
        Audio->SetupAttachment(RootComponent);
        Audio->bAutoActivate = false;
        Audio->bStopWhenOwnerDestroyed = true;
        Audio->bOverrideAttenuation = true;
        Audio->AttenuationOverrides.bSpatialize = true;
        Audio->AttenuationOverrides.AttenuationShapeExtents = FVector(90);
        Audio->AttenuationOverrides.FalloffDistance = 1350;
        Audio->SetSound(Crackle);
        Audio->SetVolumeMultiplier(.38f * Scale);
        Audio->RegisterComponent();
        Audio->Play(FMath::Fmod(GetUniqueID() * .371f, 9.f));
    }
    UMaterialInterface* Flame = Hero::Mat(TEXT("M_Fire"));
    UMaterialInterface* Smoke = Hero::Mat(TEXT("M_Smoke"));
    const float S = Scale;
    for (int32 I = 0; I < 4; ++I)
    {
        FCard& C = AddCard(ECard::Flame, Flame, FVector(R.FRandRange(-12.f, 12.f) * S, R.FRandRange(-12.f, 12.f) * S, R.FRandRange(50.f, 66.f) * S),
                           FVector2D(R.FRandRange(.95f, 1.3f), R.FRandRange(.95f, 1.35f)) * S);
        C.Mat->SetScalarParameterValue(TEXT("Brightness"), R.FRandRange(2.f, 2.8f));
    }
    FCard& Core = AddCard(ECard::Flame, Flame, FVector(0, 0, 66 * S), FVector2D(.95f, 1.45f) * S);
    Core.Mat->SetScalarParameterValue(TEXT("Brightness"), 2.3f);
    for (int32 I = 0; I < 2; ++I)
    {
        FCard& C = AddCard(ECard::Smoke, Smoke, FVector(R.FRandRange(-10.f, 10.f), R.FRandRange(-10.f, 10.f), 260.f) * S,
                           FVector2D(R.FRandRange(1.5f, 1.8f), R.FRandRange(3.8f, 4.4f)) * S);
        C.Mat->SetScalarParameterValue(TEXT("Density"), .5f);
        C.Mat->SetScalarParameterValue(TEXT("Glow"), .35f);
        C.Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(.05f, .046f, .042f));
    }
    EmberRate = 12.f * S;
    SpawnEmbers(0, 0, 0, 0);
    if (bLight)
    {
        Light = NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(RootComponent);
        Light->SetRelativeLocation(FVector(0, 0, 70 * S));
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetLightColor(FLinearColor(1.f, .6f, .3f));
        Light->SetAttenuationRadius(1700.f * S);
        Light->SetSourceRadius(25.f * S);
        Light->SetCastShadows(true);
        Light->RegisterComponent();
        LightBase = 700.f * S * S;
    }
}

void AFireFX::InitFlare()
{
    bFlare = true;
    Scale = .3f;
    auto* Stick = NewObject<UStaticMeshComponent>(this);
    Stick->SetupAttachment(RootComponent);
    Stick->SetStaticMesh(Basic(TEXT("Cylinder")));
    Stick->SetMaterial(0, Hero::Paint(this, FLinearColor(.5f, .03f, .02f), 0.f, .6f));
    Stick->SetRelativeLocationAndRotation(FVector(0, 0, 2.5f), FRotator(90, 0, 0));
    Stick->SetRelativeScale3D(FVector(.035f, .035f, .24f));
    Stick->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Stick->RegisterComponent();
    // The burning head: a small, very hot magnesium-red flame at the end of the stick.
    UMaterialInterface* Flame = Hero::Mat(TEXT("M_Fire"));
    for (int32 I = 0; I < 3; ++I)
    {
        FCard& C = AddCard(ECard::Flame, Flame, FVector(12.f, R.FRandRange(-2.f, 2.f), 12.f), FVector2D(R.FRandRange(.16f, .22f), R.FRandRange(.3f, .42f)));
        C.Mat->SetScalarParameterValue(TEXT("Brightness"), 6.f);
        C.Mat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .16f, .17f));
    }
    FCard& Smoke = AddCard(ECard::Smoke, Hero::Mat(TEXT("M_Smoke")), FVector(16.f, 0.f, 150.f), FVector2D(1.1f, 3.f));
    Smoke.Mat->SetScalarParameterValue(TEXT("Density"), .32f);
    Smoke.Mat->SetScalarParameterValue(TEXT("Glow"), 0.f);
    Smoke.Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(.55f, .1f, .1f));
    EmberRate = 30.f;
    SpawnEmbers(0, 0, 0, 0);
    Light = NewObject<UPointLightComponent>(this);
    Light->SetupAttachment(RootComponent);
    Light->SetRelativeLocation(FVector(14, 0, 22));
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetLightColor(FLinearColor(1.f, .1f, .06f));
    Light->SetAttenuationRadius(1400.f);
    Light->SetSourceRadius(4.f);
    Light->SetCastShadows(true);
    Light->RegisterComponent();
    LightBase = 420.f;
}

void AFireFX::InitBlast(float InScale)
{
    bBlast = true;
    Scale = InScale;
    Life = 30.f;
    const float S = Scale;
    UMaterialInterface* Ball = Hero::Mat(TEXT("M_Blast"));
    UMaterialInterface* Puff = Hero::Mat(TEXT("M_Puff"));
    // The fireball: overlapping billows thrown up and out, then a rolling second wave above them.
    for (int32 I = 0; I < 9; ++I)
    {
        const bool bLate = I >= 6;
        FVector Dir = R.VRand();
        Dir.Z = FMath::Abs(Dir.Z);
        FCard& C = AddCard(ECard::Ball, Ball, Dir * R.FRandRange(30.f, 130.f) * S + FVector(0, 0, (bLate ? 150.f : 55.f) * S),
                           FVector2D(.6f) * S);
        const float Final = R.FRandRange(2.4f, 3.6f) * (bLate ? .8f : 1.f);
        C.Size1 = FVector2D(Final) * S;
        C.Velocity = (Dir * R.FRandRange(150.f, 420.f) + FVector(0, 0, R.FRandRange(80.f, 300.f) * (bLate ? 1.8f : 1.f))) * S;
        C.Delay = bLate ? R.FRandRange(.12f, .28f) : R.FRandRange(0.f, .06f);
        C.GrowTime = .5f;
        C.Life = R.FRandRange(2.2f, 3.2f);
        C.Mat->SetScalarParameterValue(TEXT("Brightness"), R.FRandRange(3.2f, 4.4f));
    }
    // A black column of burning fuel smoke that keeps climbing.
    for (int32 I = 0; I < 12; ++I)
    {
        FCard& C = AddCard(ECard::Puff, Puff, R.VRand() * 120.f * S + FVector(0, 0, 150.f * S), FVector2D(2.f) * S);
        C.Size1 = FVector2D(R.FRandRange(7.f, 11.f)) * S;
        C.Velocity = FVector(R.FRandRange(-90.f, 90.f), R.FRandRange(-90.f, 90.f), R.FRandRange(150.f, 320.f)) * S;
        C.Delay = R.FRandRange(.06f, .35f);
        C.GrowTime = 7.f;
        C.Life = R.FRandRange(9.f, 12.f);
        C.Density = 1.f;
        C.Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(.04f, .036f, .032f));
    }
    // The shock front kicks a ring of dust and grit out along the ground.
    for (int32 I = 0; I < 9; ++I)
    {
        const float A = (I * 40.f + R.FRandRange(-12.f, 12.f)) * PI / 180.f;
        const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0);
        FCard& C = AddCard(ECard::Dust, Puff, Dir * 60.f * S + FVector(0, 0, 45.f * S), FVector2D(1.2f) * S);
        C.Size1 = FVector2D(R.FRandRange(3.5f, 5.f)) * S;
        C.Velocity = Dir * R.FRandRange(1100.f, 1700.f) * S;
        C.GrowTime = 2.5f;
        C.Life = R.FRandRange(2.6f, 3.6f);
        C.Density = .55f;
        C.Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(.24f, .2f, .155f));
    }
    SpawnEmbers(80, 1500.f * S, 30.f * S, 2.f);
    SpawnDebris(18, 1900.f * S);
    Light = NewObject<UPointLightComponent>(this);
    Light->SetupAttachment(RootComponent);
    Light->SetRelativeLocation(FVector(0, 0, 160 * S));
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetLightColor(FLinearColor(1.f, .52f, .2f));
    Light->SetAttenuationRadius(5200.f * S);
    Light->SetSourceRadius(140.f * S);
    Light->SetCastShadows(true);
    Light->RegisterComponent();
}

void AFireFX::Tick(float Dt)
{
    Super::Tick(Dt);
    Age += Dt;
    FVector Eye = GetActorLocation() + FVector(-500, 0, 0);
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
        Eye = PC->PlayerCameraManager->GetCameraLocation();
    // A steady fire with a life burns down over its last three seconds.
    const float Fade = Life > 0 && !bBlast ? FMath::Clamp((Life - Age) / 3.f, 0.f, 1.f) : 1.f;

    for (FCard& C : Cards)
    {
        const float T = Age - C.Delay;
        const bool bOn = T >= 0 && (C.Kind == ECard::Flame || C.Kind == ECard::Smoke || T < C.Life);
        C.Mesh->SetVisibility(bOn && Fade > 0);
        if (!bOn) continue;
        const float A = FMath::Clamp(T / C.Life, 0.f, 1.f);
        if (C.Kind == ECard::Ball || C.Kind == ECard::Puff || C.Kind == ECard::Dust)
        {
            // Thrown out by the blast, slowed by drag; smoke keeps rising on its own heat.
            C.Offset += C.Velocity * Dt;
            const float Drag = C.Kind == ECard::Dust ? 2.6f : C.Kind == ECard::Ball ? 2.f : .35f;
            C.Velocity *= FMath::Exp(-Drag * Dt);
            if (C.Kind == ECard::Ball) C.Velocity.Z += 120.f * Scale * Dt;
            C.Mat->SetScalarParameterValue(TEXT("Age"), A);
            if (C.Kind != ECard::Ball)
            {
                C.Mat->SetScalarParameterValue(TEXT("Density"), C.Density);
                C.Mat->SetScalarParameterValue(TEXT("Glow"), C.Kind == ECard::Puff ? 1.1f * FMath::Max(0.f, 1 - T * .9f) : 0.f);
            }
        }
        else if (Fade < 1)
            C.Mat->SetScalarParameterValue(C.Kind == ECard::Flame ? TEXT("Brightness") : TEXT("Density"),
                                           (C.Kind == ECard::Flame ? 2.4f : .5f) * Fade);
        const FVector2D Size = FMath::Lerp(C.Size0, C.Size1, EaseOut(T / C.GrowTime));
        const FVector At = GetActorLocation() + C.Offset;
        const FVector ToEye = Eye - At;
        FRotator Facing;
        if (C.Kind == ECard::Flame || C.Kind == ECard::Smoke)
            Facing = FRotator(0, ToEye.Rotation().Yaw + 90, 90);           // upright, turned to the lens
        else
            Facing = FRotationMatrix::MakeFromZX(ToEye.GetSafeNormal(), FVector::UpVector).Rotator();
        C.Mesh->SetWorldLocationAndRotation(At, Facing);
        C.Mesh->SetWorldScale3D(FVector(Size.X, Size.Y, 1));
    }

    if (Embers)
    {
        if (EmberRate > 0 && Fade > 0)
        {
            EmberSpawn += EmberRate * Dt * Fade;
            if (EmberSpawn >= 1)
            {
                const int32 N = int32(EmberSpawn);
                EmberSpawn -= N;
                SpawnEmbers(N, bFlare ? 260.f : 300.f * Scale, (bFlare ? 3.f : 22.f) * Scale, bFlare ? .7f : 2.4f);
            }
        }
        TArray<FTransform> Xf;
        Xf.SetNum(EmberPos.Num());
        const float Now = GetWorld()->GetTimeSeconds();
        for (int32 I = 0; I < EmberPos.Num(); ++I)
        {
            EmberAge[I] += Dt;
            const float A = EmberAge[I] / EmberLife[I];
            if (A < 1)
            {
                // Blast sparks fall under gravity; fire embers ride the updraft and wander.
                if (bBlast) EmberVel[I] += FVector(0, 0, -980.f) * Dt;
                else EmberVel[I] += FVector(FMath::Sin(Now * 3.1f + I) * 90.f, FMath::Cos(Now * 2.3f + I * 1.7f) * 90.f, 40.f) * Dt;
                EmberVel[I] *= FMath::Exp(-(bBlast ? .4f : 1.1f) * Dt);
                EmberPos[I] += EmberVel[I] * Dt;
            }
            const float Size = A < 1 ? (bBlast ? .03f : .011f) * (1 - A * A) * (bFlare ? .8f : 1.f) : 0.f;
            Xf[I] = FTransform(FRotator::ZeroRotator, EmberPos[I], FVector(Size));
        }
        if (Xf.Num()) Embers->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
        // Recycle dead steady-fire embers so the instance list stays small.
        if (!bBlast && EmberPos.Num() > 160)
        {
            int32 Keep = 0;
            for (int32 I = 0; I < EmberPos.Num(); ++I)
                if (EmberAge[I] < EmberLife[I])
                {
                    EmberPos[Keep] = EmberPos[I]; EmberVel[Keep] = EmberVel[I];
                    EmberAge[Keep] = EmberAge[I]; EmberLife[Keep] = EmberLife[I]; Xf[Keep] = Xf[I]; ++Keep;
                }
            EmberPos.SetNum(Keep); EmberVel.SetNum(Keep); EmberAge.SetNum(Keep); EmberLife.SetNum(Keep);
            Embers->ClearInstances();
            // At the size they already had: re-added at unit scale they were metre-wide balls of light for a frame.
            Xf.SetNum(Keep);
            if (Keep) Embers->AddInstances(Xf, false, true);
        }
    }

    if (Light)
    {
        const float Now = GetWorld()->GetTimeSeconds();
        if (bBlast)
            Light->SetIntensity(50000.f * Scale * FMath::Exp(-Age * 9.f) + 4500.f * Scale * FMath::Exp(-Age * 1.3f));
        else
        {
            const float Flicker = bFlare ? .8f + .2f * FMath::PerlinNoise1D(Now * 23.f)
                                         : .8f + .14f * FMath::PerlinNoise1D(Now * 9.f) + .06f * FMath::Sin(Now * 23.f);
            Light->SetIntensity(LightBase * Flicker * Fade);
        }
    }
    if (Life > 0 && Age > Life) Destroy();
}
