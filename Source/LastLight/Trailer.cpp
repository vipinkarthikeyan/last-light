// -Trailer: renders the game footage for the 30-40 s trailer as a numbered PNG sequence.
//
// Run with a fixed step so every frame is deterministic:
//   UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode
//     -game -Trailer -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -benchmark -fps=30 -unattended -nosound
// Frames go to Saved/Trailer/Frames (or Saved/<-TrailerOut=dir>); Saved/Trailer/shots.txt lists the first frame and length of each
// shot. Tools/make_trailer.py adds letterbox, grade, titles and the music, and encodes the MP4.
//
// Each shot stages real gameplay (infected AI, ragdolls, gore, the dogs' own behaviour) with a lead-in
// that is simulated but not recorded, so emergence and run-ups are already under way when it starts.

#include "CampusGame.h"
#include "CharlesWeather.h"
#include "FieldDog.h"
#include "HeroScene.h"
#include "Fire.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/DecalActor.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include <initializer_list>
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/HUD.h"
#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/SpotLight.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "ContentStreaming.h"

namespace
{
    constexpr float Fps = 30.f;

    struct FTrailerShot
    {
        const TCHAR* Name;
        float Length;                         // recorded seconds
        float Pre;                            // simulated before recording
        TFunction<void()> Setup;
        TFunction<void(float T, float A)> Tick;   // T: seconds since recording began (negative in the lead-in), A: 0..1
    };

    // The Great Dome's floodlights (created once), with each lamp's full intensity, so the film can
    // bring them up one by one.
    TArray<TWeakObjectPtr<USpotLightComponent>> DomeFloods;
    TArray<float> DomeFloodPower;
    // Lights the film switched off for a shot (restored when the next shot starts).
    TArray<TWeakObjectPtr<ULightComponent>> FilmDarkened;
    float FilmSkyBoost = -1.f;     // the weather's own skylight boost, restored after each film shot
    // Leaves (gust shot) and the failing lamp.
    FVector FilmLeafCentre = FVector::ZeroVector;
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> FilmLeafMeshes;
    TArray<FTransform> FilmLeafBase;
    TArray<FVector4f> FilmLeafParams;
    FVector FilmLampBase = FVector::ZeroVector;
    TWeakObjectPtr<UPointLightComponent> FilmLampLight;
}

void ACampusGameMode::TickTrailer(float RealDt)
{
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
    if (!Player || !PC) return;
    PhaseTimer = 1e6f;          // no waves, no wave cinematics
    Player->bGodMode = true;
    Player->Ammo = 999;
    if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
    // Let shaders and textures settle before the first frame.
    if (Elapsed < 6.f) { IStreamingManager::Get().StreamAllResources(4.f); return; }

    if (!TrailerCamera)
    {
        bLowGore = true;
        // Render at cinematic quality: every scalability group at 4, 1.5x supersampling, full motion blur.
        for (const TCHAR* Cmd : {TEXT("sg.ViewDistanceQuality 4"), TEXT("sg.AntiAliasingQuality 4"), TEXT("sg.ShadowQuality 4"),
                                 TEXT("sg.GlobalIlluminationQuality 4"), TEXT("sg.ReflectionQuality 4"), TEXT("sg.PostProcessQuality 4"),
                                 TEXT("sg.TextureQuality 4"), TEXT("sg.EffectsQuality 4"), TEXT("sg.FoliageQuality 4"), TEXT("sg.ShadingQuality 4"),
                                 TEXT("r.ScreenPercentage 125"), TEXT("r.Streaming.PoolSize 12000"), TEXT("r.Streaming.FullyLoadUsedTextures 1"), TEXT("r.Streaming.MipBias 0"), TEXT("r.MaxAnisotropy 16"), TEXT("r.MotionBlurQuality 4"), TEXT("r.MotionBlur.Max 3"),
                                 TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional -1.5"), TEXT("r.Lumen.Reflections.ScreenTraces 1")})
            PC->ConsoleCommand(Cmd);
        TrailerCamera = GetWorld()->SpawnActor<ACameraActor>();
        TrailerCamera->GetCameraComponent()->bConstrainAspectRatio = false;
        // A soft key from beside the lens that only lights characters (channel 1), as a DP would
        // bounce light into faces; the world's lighting is untouched.
        for (const FVector& Off : {FVector(-150, -260, 120), FVector(-400, 380, 300)})
        {
            auto* Key = NewObject<UPointLightComponent>(TrailerCamera);
            Key->SetupAttachment(TrailerCamera->GetRootComponent());
            Key->SetRelativeLocation(Off);
            Key->SetIntensityUnits(ELightUnits::Candelas);
            Key->SetIntensity(Off.X > -200 ? 1100.f : 700.f);
            Key->SetAttenuationRadius(5000.f);
            Key->SetSourceRadius(60.f);
            Key->SetLightColor(Off.X > -200 ? FLinearColor(1.f, .9f, .8f) : FLinearColor(.75f, .84f, 1.f));
            Key->SetCastShadows(false);
            Key->SetLightingChannels(false, true, false);
            Key->ComponentTags.Add(TEXT("Key"));
            if (Off.X <= -200) Key->ComponentTags.Add(TEXT("Fill"));
            Key->RegisterComponent();
        }
        FString Dir = TEXT("Trailer/Frames");
        FParse::Value(FCommandLine::Get(), TEXT("TrailerOut="), Dir);
        IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / Dir), true);
    }
    UCameraComponent* Lens = TrailerCamera->GetCameraComponent();
    // -TrailerOut=Trailer/Film keeps a cut's frames and cue files in their own folder.
    FString OutDir = TEXT("Trailer/Frames");
    const bool bOwnDir = FParse::Value(FCommandLine::Get(), TEXT("TrailerOut="), OutDir);
    const FString CueDir = bOwnDir ? OutDir : FString(TEXT("Trailer"));
    float TrailerNightEV = 3.f;
    FParse::Value(FCommandLine::Get(), TEXT("NightEV="), TrailerNightEV);

    // ---------------------------------------------------------------- helpers
    auto Cam = [&](const FVector& From, const FVector& To, const FVector& LookFrom, const FVector& LookTo, float A, float Fov, float FStop, float Focus = 0.f)
    {
        const float E = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f);
        const FVector P = FMath::Lerp(From, To, E), L = FMath::Lerp(LookFrom, LookTo, E);
        TrailerCamera->SetActorLocationAndRotation(P, (L - P).Rotation());
        Lens->SetFieldOfView(Fov);
        FPostProcessSettings& PP = Lens->PostProcessSettings;
        PP.bOverride_DepthOfFieldFocalDistance = PP.bOverride_DepthOfFieldFstop = true;
        PP.DepthOfFieldFocalDistance = Focus > 0.f ? Focus : float(FVector::Dist(P, L));
        PP.DepthOfFieldFstop = FStop;
        if (PC->GetViewTarget() != TrailerCamera)
        {
            PC->SetViewTarget(TrailerCamera);
            if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        }
        Player->bCleanView = true;    // no floating first-person arms in third-person shots
    };
    auto Pov = [&]()
    {
        if (PC->GetViewTarget() != Player)
        {
            PC->SetViewTarget(Player);
            if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        }
        Player->bCleanView = false;
        Player->ArmsNudge = FVector(4, -5, 11);   // the weapon sits a little higher in frame than in play
        if (TrailerFrame % 15 == 0)
            UE_LOG(LogTemp, Display, TEXT("Trailer POV: arms hidden=%d visible=%d rel=%s gun hidden=%d visible=%d weapon=%d view=%s"),
                Player->Arms->bHiddenInGame ? 1 : 0, Player->Arms->IsVisible() ? 1 : 0, *Player->Arms->GetRelativeLocation().ToString(),
                Player->Gun->bHiddenInGame ? 1 : 0, Player->Gun->IsVisible() ? 1 : 0, int32(Player->Current),
                *GetNameSafe(PC->GetViewTarget()));
    };
    auto Place = [&](const FVector& At, float Yaw, float Pitch = 0.f)
    {
        Player->SetActorLocationAndRotation(At, FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->GetCharacterMovement()->StopMovementImmediately();
        PC->SetControlRotation(FRotator(Pitch, Yaw, 0));
    };
    auto SetSky = [&](int32 Preset, float Storm, float Clock)
    {
        if (!Weather) return;
        Weather->Preset = Preset;
        Weather->Storm = Storm;
        Weather->Clock = Clock;
    };
    auto Spawn = [&](const FVector& At, EZombieKind Kind, EStrain Strain = EStrain::Drifter) -> ACampusZombie*
    {
        SpawnZombie(At, Kind, Strain);
        ACampusZombie* Z = Zombies.Num() ? Zombies.Last() : nullptr;
        if (Z) TrailerCast.Add(Z);
        return Z;
    };
    auto Nearest = [&](float Range) -> ACampusZombie*
    {
        ACampusZombie* Best = nullptr;
        float D = Range;
        for (auto& W : TrailerCast)
            if (W.IsValid() && W->IsAlive())
            {
                const float Dist = float(FVector::Dist(W->GetActorLocation(), Player->GetActorLocation()));
                if (Dist < D) { D = Dist; Best = W.Get(); }
            }
        return Best;
    };
    auto AimAt = [&](ACampusZombie* Z, float Height)
    {
        if (!Z) return;
        const FVector Target = Height < 0 ? Z->HeadLocation() : Z->GetActorLocation() + FVector(0, 0, Height);
        PC->SetControlRotation((Target - Player->Camera->GetComponentLocation()).Rotation());
    };
    auto DogMid = [&]()
    {
        FVector M = FVector::ZeroVector; int32 N = 0;
        for (auto* D : Dogs) if (IsValid(D)) { M += D->GetActorLocation(); ++N; }
        return N ? M / N : Player->GetActorLocation();
    };
    auto PlaceDog = [&](AFieldDog* D, FVector At, float Yaw)
    {
        At.Z += 300.f;
        FHitResult Floor;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(TrailerDogPlace), false, D);
        if (GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0, 0, 900), ECC_Visibility, Q))
            At.Z = Floor.ImpactPoint.Z + D->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1.f;
        D->SetActorLocationAndRotation(At, FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
        D->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    };
    auto Shepherd = [&]() -> AFieldDog* { for (auto* D : Dogs) if (IsValid(D) && !D->IsHusky()) return D; return nullptr; };
    auto Gun = [&](EWeapon W)
    {
        Player->Give(W);
        Player->Equip(W);
        Player->Clips[int32(W)] = W == EWeapon::Rifle ? 30 : 12;
        Player->bAiming = W == EWeapon::Pistol || W == EWeapon::Rifle;
    };

    // The Dome floods: eight ringing the roof wash the drum; four more reach the rings and saucer.
    // The film lights the whole drum evenly (wider beams); the original cut keeps its narrow pools.
    const bool FilmCone = FParse::Param(FCommandLine::Get(), TEXT("Film"));
    auto LightDome = [&]()
    {
        if (bTrailerDomeLit) return;
        bTrailerDomeLit = true;
        DomeFloods.Reset();
        DomeFloodPower.Reset();
        auto Flood = [&](const FVector& From, const FVector& Target, float Intensity, float Radius, float Cone)
        {
            auto* Spot = GetWorld()->SpawnActor<ASpotLight>(From, (Target - From).Rotation());
            auto* L = CastChecked<USpotLightComponent>(Spot->GetLightComponent());
            L->SetMobility(EComponentMobility::Movable);
            L->SetLightColor(FLinearColor(1.f, .78f, .52f));
            L->SetIntensityUnits(ELightUnits::Candelas);
            L->SetIntensity(Intensity);
            L->SetAttenuationRadius(Radius);
            L->SetOuterConeAngle(Cone);
            L->SetInnerConeAngle(Cone * .55f);
            L->SetCastShadows(false);
            L->SetVolumetricScatteringIntensity(Radius < 4000.f ? 0.f : .4f);
            L->SetSpecularScale(0.f);
            L->SetSourceRadius(0.f);
            DomeFloods.Add(L);
            DomeFloodPower.Add(Intensity);
        };
        for (int32 K = 0; K < 8; ++K)
        {
            const double Ang = PI / 8 + K * PI / 4;
            const FVector Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0);
            Flood(FVector(6500, 0, 2750) + Dir * 5200, FVector(6500, 0, FilmCone ? 3800 : 3300) + Dir * 1500, 900000.f, 9000.f, 11.f);
        }
        // The film adds a soft ring of uplights round the drum to fill between the floods' pools.
        if (FilmCone && FParse::Param(FCommandLine::Get(), TEXT("DomeFill")))
            for (int32 K = 0; K < 16; ++K)
            {
                const double Ang = K * PI / 8;
                const FVector Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0);
                Flood(FVector(6500, 0, 3300) + Dir * 3000, FVector(6500, 0, 4800) + Dir * 1450, 9000.f, 3800.f, 22.f);
            }
        for (int32 K = 0; K < 4; ++K)
        {
            const double Ang = K * PI / 2;
            const FVector Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0);
            Flood(FVector(6500, 0, 3050) + Dir * 5600, FVector(6500, 0, 4150) + Dir * 600, 700000.f, 10000.f, 10.f);
        }
        Flood(FVector(1200, 0, 60), FVector(6500, 0, 4200), 250000.f, 14000.f, 10.f);
    };
    // Power to the floods: P 0..1 brings them up in sequence, each one catching with a generator stutter.
    auto DomePower = [&](float P, float Gain = 1.f)
    {
        for (int32 I = 0; I < DomeFloods.Num(); ++I)
            if (USpotLightComponent* L = DomeFloods[I].Get())
            {
                const float On = FMath::Clamp((P * 1.35f - I * .028f) * 5.f, 0.f, 1.f);
                const float Stutter = On > 0 && On < 1 && FMath::PerlinNoise1D(P * 60.f + I * 3.1f) > .1f ? .15f : 1.f;
                L->SetIntensity(DomeFloodPower[I] * On * Stutter * Gain);
            }
    };
    // A camera operator's hands: slow drift and a little breath, never a mechanical wobble.
    auto Hand = [&](float T, float Amp)
    {
        const float S = T + 7.3f * TrailerShot;
        TrailerCamera->AddActorLocalRotation(FRotator(
            Amp * (.7f * FMath::PerlinNoise1D(S * .83f) + .3f * FMath::PerlinNoise1D(S * 2.9f + 4.f)),
            Amp * (.8f * FMath::PerlinNoise1D(S * .61f + 9.f) + .2f * FMath::PerlinNoise1D(S * 2.3f + 2.f)),
            Amp * .45f * FMath::PerlinNoise1D(S * .47f + 17.f)));
    };
    // A torch held just off the lens, its beam carried by the fog.
    auto Torch = [&](float Intensity, const FVector& Offset, float Cone)
    {
        USpotLightComponent* L = nullptr;
        for (UActorComponent* C : TrailerCamera->GetComponentsByTag(USpotLightComponent::StaticClass(), TEXT("FilmTorch")))
            L = Cast<USpotLightComponent>(C);
        if (!L)
        {
            L = NewObject<USpotLightComponent>(TrailerCamera);
            L->SetupAttachment(TrailerCamera->GetRootComponent());
            L->SetIntensityUnits(ELightUnits::Candelas);
            L->SetLightColor(FLinearColor(1.f, .91f, .8f));
            L->SetSourceRadius(1.5f);
            L->SetCastShadows(true);
            L->SetVolumetricScatteringIntensity(3.f);
            L->ComponentTags.Add(TEXT("FilmTorch"));
            L->RegisterComponent();
        }
        L->SetRelativeLocationAndRotation(Offset, FRotator(0, -Offset.Y * .02f, 0));
        L->SetIntensity(Intensity);
        L->SetAttenuationRadius(4000.f);
        L->SetInnerConeAngle(Cone * .4f);
        L->SetOuterConeAngle(Cone);
    };
    // The camera's character key and fill: down for silhouettes, off when a practical carries the shot.
    auto Keys = [&](float Scale)
    {
        for (UActorComponent* C : TrailerCamera->GetComponentsByTag(UPointLightComponent::StaticClass(), TEXT("Key")))
            if (auto* L = Cast<UPointLightComponent>(C)) L->SetIntensity((C->ComponentTags.Contains(TEXT("Fill")) ? 700.f : 1100.f) * Scale);
    };
    // Fixed exposure for the night and practical-lit shots (auto exposure would lift the dark to grey).
    auto Expose = [&](float Bias)
    {
        for (FPostProcessSettings* PP : {&Lens->PostProcessSettings, &Player->Camera->PostProcessSettings})
        {
            PP->bOverride_AutoExposureMethod = PP->bOverride_AutoExposureBias = PP->bOverride_AutoExposureApplyPhysicalCameraExposure = true;
            PP->AutoExposureMethod = AEM_Manual;
            PP->AutoExposureApplyPhysicalCameraExposure = false;
            PP->AutoExposureBias = Bias;
        }
    };
    auto Keep = [&](AActor* A) { if (A) TrailerProps.Add(A); return A; };
    auto PlantFlare = [&](const FVector& At) { if (auto* F = GetWorld()->SpawnActor<AFireFX>(At, FRotator(0, 35, 0))) { F->InitFlare(); Keep(F); } };
    auto Blaze = [&](const FVector& At, float Scale) { if (auto* F = GetWorld()->SpawnActor<AFireFX>(At, FRotator::ZeroRotator)) { F->InitFire(Scale, true); Keep(F); } };
    // Time dilation along (time, rate) keys: slow-motion and fast-motion ramps, eased between keys.
    auto Ramp = [&](float T, std::initializer_list<FVector2D> Keys) -> float
    {
        const FVector2D* Prev = nullptr;
        for (const FVector2D& K : Keys)
        {
            if (T <= K.X) return Prev ? float(FMath::Lerp(Prev->Y, K.Y, FMath::SmoothStep(Prev->X, K.X, double(T)))) : float(K.Y);
            Prev = &K;
        }
        return Prev ? float(Prev->Y) : 1.f;
    };
    // The surface under a point (terrain, path, road or deck).
    auto Ground = [&](const FVector& P) -> FVector
    {
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(FilmGround), false);
        Q.AddIgnoredActor(Player);
        for (auto* D : Dogs) if (IsValid(D)) Q.AddIgnoredActor(D);
        if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, 2500), FVector(P.X, P.Y, -2500), ECC_Visibility, Q))
            return Hit.ImpactPoint;
        return FVector(P.X, P.Y, 0);
    };
    // A dried pool of blood under dead leaves; the gust (FilmLeafTick) lifts them away from upwind first.
    auto FilmLeafSetup = [&](const FVector& At)
    {
        const FVector G = Ground(At);
        FilmLeafCentre = G;
        // Blood as geometry (decals do not draw on the road): the scanned stain on two flat planes, a pool and a smear.
        if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
            for (int32 K = 0; K < 2; ++K)
            {
                AActor* B = Keep(Hero::NewActor(GetWorld(), G));
                auto* M = NewObject<UStaticMeshComponent>(B);
                M->SetupAttachment(B->GetRootComponent());
                M->SetStaticMesh(Plane);
                M->SetMaterial(0, Hero::Mat(TEXT("M_BloodPool")));
                M->SetRelativeLocationAndRotation(FVector(K * 70.f, K * -35.f, .4f + K * .15f), FRotator(0, 30.f + K * 70.f, 0));
                M->SetRelativeScale3D(FVector(K ? .9f : 1.7f, K ? .7f : 1.4f, 1.f));
                M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                M->SetCastShadow(false);
                M->RegisterComponent();
            }
        AActor* Holder = Keep(Hero::NewActor(GetWorld(), G));
        FilmLeafBase.Reset();
        FilmLeafParams.Reset();
        FilmLeafMeshes.Reset();
        FRandomStream R(41);
        for (const TCHAR* Var : {TEXT("VarA"), TEXT("VarB"), TEXT("VarC")})
        {
            auto* I = NewObject<UInstancedStaticMeshComponent>(Holder);
            I->SetupAttachment(Holder->GetRootComponent());
            I->SetStaticMesh(Hero::Mega(TEXT("dead_leaves_rbtpo"), Var));
            I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            I->SetMobility(EComponentMobility::Movable);
            I->RegisterComponent();
            FilmLeafMeshes.Add(I);
        }
        for (int32 K = 0; K < 90; ++K)
        {
            const FVector Off(R.FRandRange(-100.f, 100.f), R.FRandRange(-100.f, 100.f), 0);
            const FTransform X(FRotator(0, R.FRandRange(0.f, 360.f), 0), G + Off + FVector(0, 0, .4f), FVector(R.FRandRange(.3f, .5f)));
            FilmLeafBase.Add(X);
            // The gust comes from -X: the upwind leaves go first.
            FilmLeafParams.Add(FVector4f(.5f + (Off.X + 100.f) / 200.f * 1.1f + R.FRandRange(0.f, .35f), R.FRandRange(170.f, 360.f),
                                         R.FRandRange(-260.f, 260.f), R.FRandRange(2.f, 9.f)));
            if (auto* I = FilmLeafMeshes[K % FilmLeafMeshes.Num()].Get()) I->AddInstance(X, true);
        }
    };
    auto FilmLeafTick = [&](float T)
    {
        const FVector Wind = FVector(1, .25f, 0).GetSafeNormal();
        TArray<int32> Next;
        Next.Init(0, FilmLeafMeshes.Num());
        for (int32 K = 0; K < FilmLeafBase.Num(); ++K)
        {
            const int32 M = K % FilmLeafMeshes.Num();
            UInstancedStaticMeshComponent* I = FilmLeafMeshes[M].Get();
            if (!I) continue;
            const FVector4f& P = FilmLeafParams[K];
            const float U = FMath::Max(0.f, T - P.X);
            FTransform X = FilmLeafBase[K];
            if (U > 0)
            {
                const float Dist = P.Y * U * FMath::Min(1.f, U * 2.5f);
                X.SetLocation(X.GetLocation() + Wind * Dist + FVector(0, 0, P.W * FMath::Abs(FMath::Sin(U * 5.f + K)) * FMath::Min(1.f, U * 3.f)));
                X.SetRotation(FRotator(12.f * FMath::Sin(U * 7.f + K), X.Rotator().Yaw + P.Z * U, 14.f * FMath::Sin(U * 5.f + K * 2)).Quaternion());
            }
            I->UpdateInstanceTransform(Next[M]++, X, true, false, true);
        }
        for (auto& I : FilmLeafMeshes) if (I.IsValid()) I->MarkRenderStateDirty();
    };
    // A failing street lamp (Poly Haven) with its own light.
    auto FilmLamp = [&](const FVector& Base)
    {
        FilmLampBase = Base;
        float Top = 380.f;
        if (UStaticMesh* Mesh = Hero::Prop(TEXT("street_lamp_01")))
        {
            Keep(Hero::Place(GetWorld(), Mesh, Base, FRotator(0, 70, 0), true));
            Top = float(Mesh->GetBoundingBox().GetSize().Z) * .95f;
        }
        AActor* Holder = Keep(Hero::NewActor(GetWorld(), Base));
        auto* L = NewObject<UPointLightComponent>(Holder);
        L->SetupAttachment(Holder->GetRootComponent());
        L->SetRelativeLocation(FVector(0, 0, Top - 20));
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(1500.f);
        L->SetAttenuationRadius(1500.f);
        L->SetLightColor(FLinearColor(1.f, .8f, .55f));
        L->SetSourceRadius(8.f);
        L->SetCastShadows(true);
        L->SetVolumetricScatteringIntensity(2.f);
        L->RegisterComponent();
        FilmLampLight = L;
    };
    auto FilmLampTick = [&](float T)
    {
        if (UPointLightComponent* L = FilmLampLight.Get())
        {
            const float N = FMath::PerlinNoise1D(T * 9.f) + .4f * FMath::PerlinNoise1D(T * 37.f);
            const bool bDead = FMath::Fmod(T + .3f, 1.7f) > 1.42f;      // a long drop-out every so often
            L->SetIntensity(bDead ? 0.f : (N > .05f ? 1500.f : 40.f));
        }
    };

    // Field School's room lights (lamps and the ceiling panels) for the dark-room shots.
    // Every light inside Box off for this shot (fires and flares excepted).
    auto LightsOff = [&](const FBox& Box)
    {
        for (TObjectIterator<UPointLightComponent> It; It; ++It)
            if (It->GetWorld() == GetWorld() && Box.IsInside(It->GetComponentLocation()) && It->IsVisible()
                && !(It->GetOwner() && It->GetOwner()->IsA<AFireFX>()))
            {
                It->SetVisibility(false);
                FilmDarkened.Add(*It);
            }
    };
    // The grid is down: every window in the campus and the city dark.
    auto Blackout = [&]()
    {
        bTrailerBlackout = true;
        if (WindowGlow) WindowGlow->SetScalarParameterValue(TEXT("Interior"), 0.f);
    };
    // The dogs only appear in their own shots; elsewhere they are hidden and held still.
    auto ShowDogs = [&](bool bShow)
    {
        for (auto* D : Dogs) if (IsValid(D))
        {
            D->SetActorHiddenInGame(!bShow);
            D->SetActorEnableCollision(bShow);
            D->SetActorTickEnabled(bShow);
            D->GetCharacterMovement()->SetComponentTickEnabled(bShow);
        }
    };
    // A car fire: several small flames spread over an engine bay or a seat, not one tall column.
    auto BlazeCluster = [&](const FVector& At, int32 Count)
    {
        FRandomStream R(int32(At.X * 7 + At.Y));
        for (int32 I = 0; I < Count; ++I)
            if (auto* F = GetWorld()->SpawnActor<AFireFX>(At + FVector(R.FRandRange(-55.f, 55.f), R.FRandRange(-45.f, 45.f), R.FRandRange(-8.f, 12.f)), FRotator::ZeroRotator))
            {
                F->InitFire(R.FRandRange(.36f, .52f), I == 0);
                Keep(F);
            }
    };
    auto RoomLights = [&](bool bOn)
    {
        bTrailerRoomDark = !bOn;
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
            if (FVector::Dist2D(It->GetActorLocation(), FVector(-14200, 12000, 0)) < 30.f)
            {
                TInlineComponentArray<UPointLightComponent*> Lamps(*It);
                for (auto* L : Lamps) L->SetVisibility(bOn);
                TInlineComponentArray<UProceduralMeshComponent*> Meshes(*It);
                for (auto* M : Meshes)
                    for (int32 I = 0; I < M->GetNumMaterials(); ++I)
                        if (auto* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(I)))
                            if (D->Parent && D->Parent->GetName() == TEXT("M_Light"))
                                D->SetScalarParameterValue(TEXT("Intensity"), bOn ? 8.f : 0.f);
            }
    };

    // ---------------------------------------------------------------- the cut (trailer seconds 0-30.4)
    // Rebuilt every tick: the shots capture this tick's helpers.
    TArray<FTrailerShot> Shots;
    {
        // 0.0  Dawn: high over Cambridge, drifting in on Killian Court and the Great Dome.
        Shots.Add({TEXT("AerialMIT"), 5.f, 1.5f,
            [&]{ SetSky(1, 0.f, 0.f); Place({-19000, -11000, 120}, 90); bHeel = true; },
            [&](float T, float A){ Cam({-17500, -12500, 7800}, {-11500, -7200, 6100}, {2500, 0, 900}, {4800, 0, 1700}, A, 48, 11); }});
        // 4.0  Over the Charles toward the Harvard Bridge, Back Bay dark beyond it.
        Shots.Add({TEXT("Charles"), 3.f, 1.5f,
            [&]{ SetSky(1, 0.f, 25.f); },
            [&](float T, float A){ Cam({-21200, -2500, 3600}, {-26200, -7600, 2900}, {-47000, -18200, 150}, {-47000, -18200, 350}, A, 52, 11); }});
        // The Great Dome over the dropped belongings of the evacuation queue.
        Shots.Add({TEXT("Dome"), 3.f, .6f,
            [&]{ Place({-7600, 0, 120}, 0); },
            [&](float T, float A){ Cam({-9200, -700, 260}, {-8200, -330, 420}, {4200, 0, 2350}, {4200, 0, 2650}, A, 30, 6); }});
        // 5.5  Infected shamble through the court toward the camera.
        Shots.Add({TEXT("Shamblers"), 1.5f, 2.6f,
            [&]{ Place({-7200, 0, 120}, 0);
                 for (int32 I = 0; I < 4; ++I) Spawn({-2300.f + I * 170.f, -420.f + I * 260.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A){ Cam({-3650, 720, 45}, {-3650, 380, 55}, {-2400, 120, 115}, {-2600, 0, 120}, A, 36, 2.8f); }});
        // 8.0  Runners break out of the checkpoint and charge.
        Shots.Add({TEXT("Runners"), 2.f, 2.4f,
            [&]{ Place({-7200, 0, 120}, 0);
                 for (int32 I = 0; I < 5; ++I) Spawn({-300.f + 140.f * (I % 2), -560.f + I * 280.f, 100.f}, EZombieKind::Runner, EStrain::Hunter); },
            [&](float T, float A){ UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .7f && T < 1.6f ? .3f : 1.f);
                                   Cam({-3100, -260, 34}, {-3050, -140, 48}, {-1300, 0, 110}, {-1900, 0, 120}, A, 32, 2.4f); }});
        // 10.5 First person: the service pistol, headshots across the court.
        Shots.Add({TEXT("Pistol"), 1.5f, 2.2f,
            [&]{ Place({-5200, 0, 120}, 0); Gun(EWeapon::Pistol);
                 for (int32 I = 0; I < 4; ++I) Spawn({-4250.f + 160.f * I, -330.f + I * 210.f, 100.f}, I % 2 ? EZombieKind::Runner : EZombieKind::Walker); },
            [&](float T, float A){ Pov(); UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .5f && T < 1.1f ? .28f : 1.f);
                                   if (T >= .25f) { AimAt(Nearest(2500), -1); if (FMath::Fmod(T, .4f) < 1.f / Fps) Player->Attack(); } }});
        // 12.5 The fire axe: a slow-motion decapitation.
        Shots.Add({TEXT("Axe"), 1.6f, .9f,
            [&]{ Place({-5200, 700, 120}, 0); Gun(EWeapon::Axe);
                 if (ACampusZombie* Z = Spawn({-4930, 700, 100}, EZombieKind::Walker)) { Z->Health = 100; Z->SetActorRotation(FRotator(0, 180, 0)); } },
            [&](float T, float A)
            {
                Pov();
                ACampusZombie* Z = TrailerCast.Num() && TrailerCast[0].IsValid() ? TrailerCast[0].Get() : nullptr;
                if (Z && Z->IsAlive()) AimAt(Z, 40);
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .3f && T < 1.55f ? .3f : 1.f);
                if (T >= .35f && !bTrailerStruck) { bTrailerStruck = true; Player->Attack(); }
                if (T >= .55f && Z && Z->IsAlive())
                    Z->TakeHit(500, Player->GetActorLocation(), Z->GetActorLocation() + FVector(0, 0, 40), true, false, false);
            }});
        // 14.5 Harvard Bridge in a storm: the carbine against a crowd on the deck.
        Shots.Add({TEXT("Bridge"), 2.4f, 3.f,
            [&]{ SetSky(2, 1.f, 120.f); Place({-36000, -18200, 900}, 180); Gun(EWeapon::Rifle);
                 for (int32 I = 0; I < 7; ++I) Spawn({-36950.f - 120.f * I, -18200.f + (I % 3 - 1) * 330.f, 900.f}, I % 3 ? EZombieKind::Walker : EZombieKind::Runner); },
            [&](float T, float A)
            {
                Pov();
                if (T < 0) return;
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > 1.1f && T < 1.8f ? .35f : 1.f);
                AimAt(Nearest(4000), 50);
                Player->bTrigger = true;
                if (Player->Clips[int32(EWeapon::Rifle)] < 3) Player->Clips[int32(EWeapon::Rifle)] = 30;
            }});
        // 17.5 A screamer, face to face.
        Shots.Add({TEXT("Scream"), .7f, .5f,
            [&]{ Player->bTrigger = false; SetSky(1, 0.f, 60.f); Place({-5600, 0, 120}, 0);
                 if (ACampusZombie* Z = Spawn({-4700, 0, 100}, EZombieKind::Walker, EStrain::Screamer))
                 { Z->SetActorRotation(FRotator(0, 180, 0)); Z->MakeLurker(); } },
            [&](float T, float A)
            {
                ACampusZombie* Z = TrailerCast.Num() && TrailerCast[0].IsValid() ? TrailerCast[0].Get() : nullptr;
                if (Z && T > -.45f && !bTrailerStruck) { bTrailerStruck = true; Z->Alert(true); }
                const FVector H = Z ? Z->HeadLocation() : FVector(-4700, 0, 160);
                Cam(H + FVector(-115, -45, -12), H + FVector(-95, -35, -8), H, H, A, 30, 2.f);
            }});
        // 20.5 The dogs, flat out across the court.
        Shots.Add({TEXT("DogsRun"), 2.5f, 1.5f,
            [&]{ Place({-6200, 950, 120}, 0); bHeel = false; Player->bSprint = true; },
            [&](float T, float A)
            {
                // The handler sprints up the court; both dogs gallop alongside, tracked low from the side.
                Player->bSprint = true;
                Player->AddMovementInput(FVector(1, 0, 0), 1.f, true);
                const FVector M = DogMid();
                Cam(M + FVector(160, -430, 40), M + FVector(160, -430, 40), M + FVector(30, 0, 30), M + FVector(30, 0, 30), A, 40, 2.8f);
            }});
        // 23.5 They go for the infected: the Shepherd takes the legs, the Husky knocks one back.
        Shots.Add({TEXT("DogsFight"), 2.f, 2.f,
            [&]{ Place({-1450, 930, 120}, 180); bHeel = true;
                 int32 K = 0;
                 for (auto* D : Dogs) if (IsValid(D)) { PlaceDog(D, K ? FVector(-2175, 1000, 0) : FVector(-2150, 860, 0), 180.f); ++K; }
                 Spawn({-3300, 800, 100}, EZombieKind::Walker); Spawn({-3150, 1150, 100}, EZombieKind::Walker);
                 Spawn({-3550, 960, 100}, EZombieKind::Walker); },
            [&](float T, float A)
            {
                ACampusZombie* Z = Nearest(6000);
                for (auto* D : Dogs) if (IsValid(D) && Z) D->Confront(Z->GetActorLocation());
                const FVector From(-1650, 805, 62), To(-1840, 850, 50);
                const float E = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f);
                const float Focus = float(FVector::Dist(FMath::Lerp(From, To, E), DogMid() + FVector(0, 0, 45)));
                Cam(From, To, {-3250, 1000, 108}, {-3150, 1000, 96}, A, 44, 2.8f, Focus);
            }});
        // 25.5 And bring back what you need: the Shepherd returns with a field kit.
        Shots.Add({TEXT("Fetch"), 1.7f, 1.7f,
            [&]{ Place({-2000, 0, 120}, 180); bHeel = true;
                 if (auto* Kit = GetWorld()->SpawnActor<ACampusPickup>(FVector(-3250, 380, 40), FRotator::ZeroRotator))
                 { Kit->Setup(EPickup::Health, EWeapon::Crowbar, 0); Pickups.Add(Kit); }
                 if (auto* D = Shepherd()) { D->Recovery = 0; D->Fetch(this, EPickup::Health); } },
            [&](float T, float A)
            {
                const FVector S = Shepherd() ? Shepherd()->GetActorLocation() : DogMid();
                Cam(S + FVector(60, 250, 30), S + FVector(60, 250, 30), S + FVector(20, 0, 20), S + FVector(20, 0, 20), A, 42, 2.4f);
            }});
        // The rescue helicopter low over the Charles at golden hour, tracked from alongside.
        Shots.Add({TEXT("Helicopter"), 2.7f, 1.5f,
            [&]{ SetSky(1, 0.f, 380.f); bHeel = true; SpawnHelicopter(); },
            [&](float T, float A)
            {
                const float U = (T + 1.5f) / (2.7f + 1.5f);
                const FVector From(-29500, -5500, 2300), To(-37500, -13200, 1750);
                const FVector P = FMath::Lerp(From, To, U);
                const FVector Fwd = (To - From).GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0);
                FlyHelicopter(P, FRotator(-9, Fwd.Rotation().Yaw, 7 + 2 * FMath::Sin(T * 1.7f)));
                Cam(P - Fwd * 2300 + Right * 1900 + FVector(0, 0, 450), P - Fwd * 2150 + Right * 1750 + FVector(0, 0, 420),
                    P, P, A, 38, 8.f);
            }});
        // Dusk at the checkpoint: the infected come on past a burning barrel.
        Shots.Add({TEXT("FireHorde"), 1.4f, 2.4f,
            [&]{ SetSky(1, 0.f, 395.f); Place({2750, 0, 150}, 180); bHeel = true;
                 for (int32 I = 0; I < 8; ++I) Spawn({-900.f + 170.f * (I % 3), -900.f + I * 240.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A){ Cam({1560, -2000, 150}, {1530, -1975, 152}, {-90, -50, 120}, {-200, -20, 125}, A, 40, 4.f); }});
        Shots.Add({TEXT("Flare"), .7f, .55f,
            [&]{ SetSky(1, 0.f, 395.f); Place({-6000, 0, 120}, 0, -2); Gun(EWeapon::Pistol); Player->Flares = 3; Player->ThrowFlare();
                 for (int32 I = 0; I < 5; ++I) Spawn({-3300.f + 150.f * I, -500.f + 250.f * I, 100.f}, EZombieKind::Walker); },
            [&](float T, float A){ Pov(); }});
        // 29.5 Last stand at night: the carbine into the dark, cut on the sting.
        Shots.Add({TEXT("LastStand"), .9f, 2.f,
            [&]{ SetSky(1, 0.f, 395.f); Place({-3000, 0, 120}, 0); Gun(EWeapon::Rifle);
                 for (int32 I = 0; I < 6; ++I) Spawn({-1900.f + 120.f * (I % 2), -500.f + I * 200.f, 100.f}, EZombieKind::Runner); },
            [&](float T, float A)
            {
                Pov();
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .35f && T < .8f ? .3f : 1.f);
                if (T < -.3f) return;
                AimAt(Nearest(3000), 50);
                Player->bTrigger = true;
                if (Player->Clips[int32(EWeapon::Rifle)] < 3) Player->Clips[int32(EWeapon::Rifle)] = 30;
            }});
        // The MIT sailing pavilion at dawn: skimming the water outboard of the moored dinghies,
        // looking upriver into a low sun along the float toward the boathouse.
        Shots.Add({TEXT("Pavilion"), 3.f, 1.5f,
            [&]{ SetSky(1, 0.f, -45.f); Place({-19700, 24200, 120}, 90); bHeel = true; },
            [&](float T, float A){ Cam({-22300, 23650, -70}, {-22090, 24450, 15}, {-21600, 27300, 40}, {-21420, 27600, 110}, A, 40, 5.6f); }});
        // Infected shambling down the float toward the camera, backlit.
        Shots.Add({TEXT("DockInfected"), 1.6f, 2.5f,
            [&]{ SetSky(1, 0.f, -40.f); Place({-21280, 24000, 60}, 90); bHeel = true;
                 FHitResult Deck;
                 FCollisionQueryParams Q(SCENE_QUERY_STAT(TrailerDock), false);
                 TrailerDockZ = GetWorld()->LineTraceSingleByChannel(Deck, {-21370, 26400, 400}, {-21370, 26400, -600}, ECC_Visibility, Q)
                     ? float(Deck.ImpactPoint.Z) : -136.f;
                 // The dock pickups have no collision; keep them out of the infected's path in the trailer.
                 for (auto* S : DockSupplies) if (IsValid(S)) S->SetActorHiddenInGame(true);
                 // A mixed pack: a crawler dragging itself in front, a brute, a walker, and a runner coming
                 // up fast from the far end of the float.
                 const float D = TrailerDockZ + 100.f;
                 // All in the lane clear of the suitcase left at (-21460, 26085).
                 Spawn({-21280, 26300, D}, EZombieKind::Crawler);
                 Spawn({-21330, 26700, D}, EZombieKind::Walker, EStrain::Brute);
                 Spawn({-21230, 27100, D}, EZombieKind::Walker);
                 Spawn({-21300, 28250, D}, EZombieKind::Runner); },
            [&](float T, float A)
            {
                const float Z = TrailerDockZ;
                Cam({-21300, 24950, Z + 40}, {-21310, 25150, Z + 48}, {-21380, 26600, Z + 120}, {-21380, 26450, Z + 115}, A, 34, 3.2f);
            }});
        // The dogs come flat out down the float, low sun behind them. They are held on their marks
        // through the run-up (inside the leash range, so they never regroup) and released on the first frame.
        Shots.Add({TEXT("DockDogs"), 1.4f, 1.5f,
            [&]{ SetSky(1, 0.f, -40.f); Place({-21320, 24450, 60}, 90); bHeel = false;
                 for (auto* S : DockSupplies) if (IsValid(S)) S->SetActorHiddenInGame(true); },
            [&](float T, float A)
            {
                if (T < 0.f)
                {
                    int32 K = 0;
                    // Side by side and inside the 1650 leash from the handler, or the far dog regroups to him.
                    for (auto* D : Dogs) if (IsValid(D)) { PlaceDog(D, {K ? -21250.f : -21380.f, 25880.f + 50.f * K, 0.f}, -90.f); ++K; }
                }
                // Locked down the float; the dogs charge the lens and break past on the left.
                const float Z = TrailerDockZ;
                const float Focus = FMath::Max(150.f, float(FVector::Dist2D(DogMid(), FVector(-21205, 24700, 0))));
                Cam({-21205, 24760, Z + 26}, {-21205, 24700, Z + 28}, {-21330, 26300, Z + 60}, {-21330, 26300, Z + 55}, A, 40, 2.8f, Focus);
            }});
        // The pavilion itself: craning up off the water beside the gangway to the boathouse and its sign,
        // lit by the low evening sun.
        Shots.Add({TEXT("Boathouse"), 2.6f, 1.5f,
            [&]{ SetSky(1, 0.f, 395.f); Place({-19700, 24200, 120}, 90); bHeel = true;
                 for (auto* S : DockSupplies) if (IsValid(S)) S->SetActorHiddenInGame(true); },
            [&](float T, float A){ Cam({-21330, 25080, -40}, {-21180, 25260, 120}, {-20600, 26470, 60}, {-20540, 26470, 105}, A, 52, 8.f); }});
        // ---- Shots added for the extended cut ----
        // The crowd: a slow track across faces, every one of them somebody.
        Shots.Add({TEXT("Crowd"), 3.5f, 2.f,
            [&]{ SetSky(1, 0.f, 60.f); Place({-5400, 950, 120}, 0); bHeel = true;
                 const FVector Spots[] = {{-3050, 640, 100}, {-2840, 820, 100}, {-3120, 1000, 100}, {-2720, 1120, 100}, {-2960, 1290, 100},
                                          {-2580, 700, 100}, {-2500, 1000, 100}, {-2400, 1380, 100}};
                 int32 K = 0;
                 for (const FVector& P : Spots) Spawn(P, K++ == 3 ? EZombieKind::Crawler : EZombieKind::Walker); },
            [&](float T, float A){ Cam({-3900, 700, 125}, {-3880, 1250, 135}, {-3000, 800, 140}, {-2950, 1150, 140}, A, 30, 2.4f); }});
        // A burn barrel at dusk, close: flames, embers, smoke.
        Shots.Add({TEXT("FireClose"), 2.f, 2.f,
            [&]{ SetSky(1, 0.f, 395.f); Place({1300, -560, 120}, 0); bHeel = true; },
            [&](float T, float A){ Cam({1330, -760, 110}, {1400, -720, 118}, {1700, -560, 120}, {1700, -560, 125}, A, 38, 2.8f); }});
        // Memorial Drive: the evacuation jam toward the bridge, infected moving between the cars.
        Shots.Add({TEXT("Jam"), 4.f, 1.5f,
            [&]{ SetSky(1, 0.f, 395.f); Place({-16300, -7000, 120}, -90); bHeel = true;
                 for (int32 I = 0; I < 6; ++I) Spawn({-16300.f + (I % 3 - 1) * 480.f, -11200.f - I * 420.f, 100.f}, I == 4 ? EZombieKind::Runner : EZombieKind::Walker); },
            [&](float T, float A){ Cam({-16330, -8200, 150}, {-16320, -8700, 230}, {-16300, -12500, 120}, {-16300, -13200, 110}, A, 38, 5.6f); }});
        // First person: a round into the fuel drums among the infected.
        Shots.Add({TEXT("BlastPOV"), 1.7f, 2.f,
            [&]{ SetSky(1, 0.f, 380.f); Place({-2350, 720, 120}, 180); Gun(EWeapon::Pistol); bHeel = true;
                 for (auto* D : FuelDrums) if (IsValid(D)) D->Destroy();
                 FuelDrums.Reset();
                 TrailerBlastDrum = SpawnFuelDrum({-3650, 760, -10}, 20.f);
                 SpawnFuelDrum({-3580, 690, -10}, 80.f);
                 for (int32 I = 0; I < 5; ++I) Spawn({-3900.f + (I % 3) * 120.f, 560.f + I * 85.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A)
            {
                Pov();
                if (IsValid(TrailerBlastDrum))
                    PC->SetControlRotation((TrailerBlastDrum->GetActorLocation() + FVector(0, 0, 45) - Player->Camera->GetComponentLocation()).Rotation());
                if (T >= .45f && !bTrailerStruck)
                {
                    bTrailerStruck = true;
                    Player->Attack();
                    // A round that grazes the rim still lights the fuel.
                    if (IsValid(TrailerBlastDrum))
                        if (auto* Box = TrailerBlastDrum->FindComponentByClass<UBoxComponent>()) DetonateDrum(Box);
                }
            }});
        // Wide, in slow motion: the jam goes up and throws the infected between the cars.
        Shots.Add({TEXT("BlastWide"), 2.6f, 2.f,
            [&]{ SetSky(1, 0.f, 395.f); Place({-16300, -6500, 120}, -90); bHeel = true;
                 TrailerBlastDrum = SpawnFuelDrum({-16420, -10350, -12}, 0.f);
                 for (int32 I = 0; I < 7; ++I) Spawn({-16650.f + (I % 4) * 230.f, -10900.f + (I / 4) * 260.f + I * 40.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A)
            {
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .3f ? .32f : 1.f);
                if (T >= .25f && !bTrailerStruck && IsValid(TrailerBlastDrum))
                {
                    bTrailerStruck = true;
                    if (auto* Box = TrailerBlastDrum->FindComponentByClass<UBoxComponent>()) DetonateDrum(Box);
                }
                Cam({-15680, -9050, 70}, {-15700, -9200, 82}, {-16420, -10400, 170}, {-16420, -10400, 230}, A, 44, 5.6f);
            }});
        // The shepherd goes in: a low side angle, slowed as it hits.
        Shots.Add({TEXT("DogsAttack"), 2.4f, 1.6f,
            [&]{ SetSky(1, 0.f, 60.f); Place({-1500, -950, 120}, 180); bHeel = false;
                 int32 K = 0;
                 for (auto* D : Dogs) if (IsValid(D)) PlaceDog(D, {-1650.f, K++ ? -820.f : -1080.f, 0.f}, 180.f);
                 for (int32 I = 0; I < 2; ++I)
                     if (ACampusZombie* Z = Spawn({-2550.f - I * 260.f, -1000.f + I * 180.f, 100.f}, EZombieKind::Walker)) Z->Alert(false); },
            [&](float T, float A)
            {
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .6f ? .45f : 1.f);
                Cam({-1950, -1620, 80}, {-2300, -1600, 85}, {-1900, -950, 60}, {-2500, -950, 75}, A, 42, 4.f);
            }});
        // The last light: night over a dead city, and the Great Dome still floodlit (survivors run the
        // floods off a generator as a beacon). The title comes up over this shot.
        Shots.Add({TEXT("DomeNight"), 4.5f, 2.f,
            [&]{ SetSky(1, 0.f, 610.f); Place({-7600, 0, 120}, 0); bHeel = true;
                 LightDome(); },
            [&](float T, float A)
            {
                Cam({-2600, -6800, 6800}, {-900, -5300, 5800}, {6500, 0, 3500}, {6500, 0, 3400}, A, 44, 8.f);
                // Night: expose for the floodlit stone, let the dead city fall away to black.
                FPostProcessSettings& PP = Lens->PostProcessSettings;
                PP.bOverride_AutoExposureMethod = PP.bOverride_AutoExposureBias = PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
                PP.AutoExposureMethod = AEM_Manual;
                PP.AutoExposureApplyPhysicalCameraExposure = false;
                PP.AutoExposureBias = TrailerNightEV;
                // Every window dark but the Dome: the campus grid is down.
                if (WindowGlow) WindowGlow->SetScalarParameterValue(TEXT("Interior"), 0.f);
            }});
    }

    // Separate unit for the Room Four cut. Append only on request to preserve the original shot list.
    if (FParse::Param(FCommandLine::Get(),TEXT("RoomFour")))
    {
        Shots.Add({TEXT("Receiver"),3.5f,2.f,
            [&]{ SetSky(2,1,80); Place({-14200,13500,110},-90); bHeel=true; },
            [&](float T,float A)
            {
                const FVector Dial(-13955,11488,81);
                Cam(Dial+FVector(-43,83,22),Dial+FVector(-15,66,10),Dial+FVector(6,0,3),Dial,A,40,4.0f);
            }});
        Shots.Add({TEXT("RoomFour"),3.8f,1.6f,
            [&]{ SetSky(2,1,80); Place({-14200,13500,110},-90); },
            [&](float T,float A)
            {
                Cam({-14440,12767,119},{-14180,12530,145},{-14035,11000,158},{-14220,11000,150},A,63,4);
            }});
        Shots.Add({TEXT("Trail"),2.4f,1.6f,
            [&]{ SetSky(2,1,80); Place({-14200,13500,110},-90); },
            [&](float T,float A)
            {
                Cam({-14252,11960,42},{-14154,11830,23},{-14084,11787,-4},{-14033,11650,-4},A,37,2.2f);
            }});
        Shots.Add({TEXT("Listen"),2.8f,1.6f,
            [&]{
                SetSky(1,0,380); Place({-1800,740,120},0); bHeel=true;
                auto* Bounce=NewObject<UPointLightComponent>(TrailerCamera);
                Bounce->SetupAttachment(TrailerCamera->GetRootComponent());
                Bounce->SetRelativeLocation({-20,105,75});
                Bounce->SetIntensityUnits(ELightUnits::Candelas);
                Bounce->SetIntensity(48);
                Bounce->SetAttenuationRadius(430);
                Bounce->SetLightColor({1.f,.68f,.41f});
                Bounce->SetSourceRadius(49.f);
                Bounce->SetCastShadows(false);
                Bounce->RegisterComponent();
                Bounce->ComponentTags.Add("DogBounce");
                for(auto* D:Dogs) if(IsValid(D))
                {
                    PlaceDog(D,D->IsHusky()?FVector(-1610,880,0):FVector(-1550,700,0),0);
                    D->Confront({-850,900,100});
                }
            },
            [&](float T,float A)
            {
                for(auto* D:Dogs) if(IsValid(D)) D->Confront({-850,900.-680*FMath::SmoothStep(.65f,1.35f,T),115});
                FVector H(-1493,700,56);
                if (auto* Dog=Shepherd())
                    if(auto* Body=Dog->FindComponentByClass<UPoseableMeshComponent>())
                        H=Body->GetBoneLocation(TEXT("Skull"));
                Cam(H+FVector(95,-132,5),H+FVector(88,-85,-3),H+FVector(7,0,2),H+FVector(5,-4,1),A,33,3.2f);
            }});
        Shots.Add({TEXT("Below"),2.9f,1.6f,
            [&]{
                SetSky(2,1,80); Place({-14200,-6650,-360},90); bHeel=true;
                for(int K=0;K<3;++K) Spawn({-14270.+85*K,-4650.+K*140,-360},EZombieKind::Walker);
            },
            [&](float T,float A)
            {
                Cam({-14385,-6070,-355},{-14310,-5950,-340},{-14200,-4750,-339},{-14200,-4980,-319},A,37,3.2f);
            }});
        Shots.Add({TEXT("Knock"),3.5f,1.8f,
            [&]{
                SetSky(2,1,80); Place({-14200,12450,100},-90); bHeel=true;
                if(auto* Z=Spawn({-14200,10550,100},EZombieKind::Walker,EStrain::Brute)) Z->Alert(false);
            },
            [&](float T,float A)
            {
                Cam({-14155,12110,86},{-14200,11885,101},{-14200,10970,119},{-14200,10970,135},A,27,2.8f);
            }});
        Shots.Add({TEXT("Rush"),2.2f,1.5f,
            [&]{
                SetSky(2,1,80); Place({-14200,12350,110},-90);
                if(auto* Z=Spawn({-14200,10820,100},EZombieKind::Runner,EStrain::Hunter)) Z->Alert(false);
            },
            [&](float T,float A)
            {
                Cam({-14232,11880,79},{-14260,11975,99},{-14200,11350,127},{-14200,11810,131},A,46,4);
            }});
    }

    // ---------------------------------------------------------------- the film (-Film)
    // The narrated cut: night and practical light (torch, flares, burning wrecks, the Dome's floods),
    // handheld long lenses, fog to carry the beams. Replaces the shot list above; Tools/film.py cuts
    // these takes to the narration. -FilmEV=x shifts every fixed exposure.
    if (FParse::Param(FCommandLine::Get(), TEXT("Film")))
    {
        Shots.Reset();
        static float FilmEV = 0.f;
        FParse::Value(FCommandLine::Get(), TEXT("FilmEV="), FilmEV);
        const float Night = 610.f, Blue = 418.f, Dawn = -45.f;
        auto Fog = [&](float Extra) { if (Weather) Weather->FogExtra = Extra; };
        auto Fixed = [&](float Bias) { Expose(Bias + FilmEV); };
        auto Deck = [&]()
        {
            FHitResult Hit;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(TrailerDock), false);
            TrailerDockZ = GetWorld()->LineTraceSingleByChannel(Hit, {-21370, 26400, 400}, {-21370, 26400, -600}, ECC_Visibility, Q)
                ? float(Hit.ImpactPoint.Z) : -136.f;
            for (auto* S : DockSupplies) if (IsValid(S)) S->SetActorHiddenInGame(true);
        };
        auto FocusOn = [&](AActor* Who, float Fallback)
        {
            return Who ? float(FVector::Dist(TrailerCamera->GetActorLocation(), Who->GetActorLocation() + FVector(0, 0, 40))) : Fallback;
        };
        auto Cast0 = [&]() -> ACampusZombie* { return TrailerCast.Num() && TrailerCast[0].IsValid() ? TrailerCast[0].Get() : nullptr; };

        // B2, by torchlight: three of them standing in the dark at the end of the beam.
        Shots.Add({TEXT("Basement"), 4.6f, 1.6f,
            [&]{ SetSky(1, 0, Night); Place({-14200, -6650, -360}, 90); bHeel = true; Keys(0); Fixed(0.f); Fog(.04f);
                 LightsOff(FBox(FVector(-14700, -7000, -500), FVector(-13700, -3800, 0)));
                 Torch(2600.f, {-15, 24, -20}, 19.f);
                 for (int32 K = 0; K < 3; ++K)
                     if (ACampusZombie* Z = Spawn({-14290.f + 95.f * K, -4500.f + K * 160.f, -360.f}, EZombieKind::Walker))
                     { Z->SetActorRotation(FRotator(0, -90, 0)); Z->MakeLurker(); Z->GetCharacterMovement()->DisableMovement(); } },
            [&](float T, float A)
            {
                Cam({-14330, -6150, -350}, {-14300, -5930, -345}, {-14480, -4900, -350}, {-14220, -4800, -342}, A, 38, 2.2f);
                Hand(T, .55f);
            }});
        // Dawn mist over Killian Court: the Great Dome through the bare trees.
        Shots.Add({TEXT("DawnDome"), 5.6f, 1.5f,
            [&]{ SetSky(1, 0, Dawn); Place({-7600, 0, 120}, 0); bHeel = true; Keys(.6f); Fog(.022f); },
            [&](float T, float A){ Cam({-9300, -760, 240}, {-8350, -380, 380}, {4200, 0, 2300}, {4200, 0, 2600}, A, 30, 5.6f); Hand(T, .16f); }});
        // What's left of it: high over the campus in the mist.
        Shots.Add({TEXT("Aerial"), 4.2f, 1.5f,
            [&]{ SetSky(1, 0, Dawn + 5.f); Place({-19000, -11000, 120}, 90); bHeel = true; Fog(.012f); },
            [&](float T, float A){ Cam({-17500, -12500, 7800}, {-12800, -8200, 6500}, {2500, 0, 900}, {4800, 0, 1700}, A, 46, 11); Hand(T, .07f); }});
        // Memorial Drive at last light: low down the empty lane through the jam, wrecks burning, the
        // infected coming on between the cars.
        Shots.Add({TEXT("Jam"), 5.2f, 2.f,
            [&]{ SetSky(1, 0, Blue); Place({-16560, -7200, 120}, -90); bHeel = true; Keys(.15f); Expose(-.7f + FilmEV); Fog(.02f);
                 Keep(SpawnWreck({-16760, -11650, -12}, -78, 2, .3f));
                 BlazeCluster({-16730, -11520, 30}, 4);
                 Keep(SpawnWreck({-16380, -12650, -12}, -118, 3));
                 for (int32 I = 0; I < 5; ++I) Spawn({-16560.f + (I % 3 - 1) * 260.f, -13400.f - I * 380.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A){ Cam({-16600, -9150, 48}, {-16590, -9750, 58}, {-16520, -14000, 70}, {-16540, -14000, 80}, A, 32, 2.8f); Hand(T, .3f); Blackout(); }});
        // A car left with its doors open, sliding past at walking pace.
        Shots.Add({TEXT("Doors"), 4.2f, 1.5f,
            [&]{ SetSky(1, 0, Blue); Place({-16560, -6500, 120}, -90); bHeel = true; Keys(.1f); Expose(-1.1f + FilmEV); Fog(.022f);
                 Keep(SpawnWreck({-16620, -10600, -12}, -92, 3));
                 Keep(SpawnWreck({-17700, -11300, -12}, -60, 2, .6f));
                 // The shell has no floor pan: burn on charred wood lying on the road inside it.
                 for (int32 K = 0; K < 3; ++K)
                     Keep(Hero::Place(GetWorld(), Hero::Mega(TEXT("burnt_firewood_ti2laacqx"), nullptr),
                                      {-17735.f + 35.f * K, -11320.f + 20.f * K, -12.f}, FRotator(0, 40.f + 67.f * K, 0), false));
                 BlazeCluster({-17690, -11295, -2}, 6);
                 for (int32 I = 0; I < 3; ++I) Spawn({-17520.f - I * 160.f, -11700.f - I * 420.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A)
            {
                // Rack from the wreck to the walkers crossing beyond it.
                const float Focus = FMath::Lerp(390.f, 1150.f, FMath::SmoothStep(.35f, .75f, A));
                Cam({-16230, -10380, 118}, {-16230, -10760, 122}, {-16900, -10560, 105}, {-16900, -10900, 108}, A, 34, 2.f, Focus);
                Hand(T, .25f);
                Blackout();
            }});
        // Night: a burnt-out car still burning, the infected moving behind it.
        Shots.Add({TEXT("Burning"), 3.2f, 2.f,
            [&]{ SetSky(1, 0, Night); Place({-16560, -6000, 120}, -90); bHeel = true; Keys(0); Fixed(-.2f); Fog(.025f);
                 Keep(SpawnWreck({-16560, -9800, -12}, -70, 0, .75f));
                 BlazeCluster({-16515, -9925, 55}, 4);
                 BlazeCluster({-16590, -9730, 45}, 2);
                 Spawn({-16900, -11800, 100}, EZombieKind::Walker); Spawn({-16300, -12300, 100}, EZombieKind::Walker); },
            [&](float T, float A){ Cam({-16300, -8950, 70}, {-16340, -9150, 75}, {-16540, -9900, 90}, {-16540, -9900, 95}, A, 34, 2.4f); Hand(T, .3f); Blackout(); }});
        // Room Four in the dark: the torch finds a brute in the doorway.
        Shots.Add({TEXT("Doorway"), 4.6f, 1.8f,
            [&]{ SetSky(1, 0, Night); RoomLights(false); Place({-14200, 12450, 100}, -90); bHeel = true; Keys(0); Fixed(.3f); Fog(.03f);
                 Torch(650.f, {-10, 20, -22}, 15.f);
                 if (ACampusZombie* Z = Spawn({-14200, 10550, 100}, EZombieKind::Walker, EStrain::Brute)) Z->Alert(false); },
            [&](float T, float A){ Cam({-14155, 12110, 86}, {-14195, 11900, 100}, {-14240, 10970, 125}, {-14200, 10970, 135}, A, 27, 2.8f); Hand(T, .45f); Blackout(); }});
        // The dogs hear them first: the Shepherd by firelight, ears up, turning to the dark.
        Shots.Add({TEXT("Listen"), 3.6f, 1.6f,
            [&]{ SetSky(1, 0, Night); Place({-1800, 740, 120}, 0); bHeel = true; Keys(.05f); Fixed(-1.1f); Fog(.02f);
                 Blaze({-1180, 430, 0}, .55f);
                 for (auto* D : Dogs) if (IsValid(D))
                 {
                     PlaceDog(D, D->IsHusky() ? FVector(-1610, 880, 0) : FVector(-1550, 700, 0), 0);
                     D->Confront({-850, 900, 100});
                 } },
            [&](float T, float A)
            {
                for (auto* D : Dogs) if (IsValid(D)) D->Confront({-850, 900. - 680 * FMath::SmoothStep(.65f, 1.35f, T), 115});
                FVector H(-1493, 700, 56);
                if (auto* Dog = Shepherd())
                    if (auto* Body = Dog->FindComponentByClass<UPoseableMeshComponent>()) H = Body->GetBoneLocation(TEXT("Skull"));
                Cam(H + FVector(95, -132, 5), H + FVector(88, -85, -3), H + FVector(7, 0, 2), H + FVector(5, -4, 1), A, 33, 2.4f);
                Hand(T, .2f);
                Blackout();
            }});
        // The Husky, low, growling into the dark.
        Shots.Add({TEXT("Husky"), 2.2f, 1.6f,
            [&]{ SetSky(1, 0, Night); Place({-1800, 740, 120}, 0); bHeel = true; Keys(.05f); Fixed(-1.1f); Fog(.02f);
                 Blaze({-1180, 1180, 0}, .55f);
                 for (auto* D : Dogs) if (IsValid(D))
                 {
                     PlaceDog(D, D->IsHusky() ? FVector(-1550, 880, 0) : FVector(-1640, 640, 0), 0);
                     D->Confront({-700, 1000, 100});
                 } },
            [&](float T, float A)
            {
                for (auto* D : Dogs) if (IsValid(D)) D->Confront({-700, 1000, 100});
                FVector H(-1493, 880, 56);
                for (auto* D : Dogs)
                    if (IsValid(D) && D->IsHusky())
                        if (auto* Body = D->FindComponentByClass<UPoseableMeshComponent>()) H = Body->GetBoneLocation(TEXT("Skull"));
                Cam(H + FVector(70, 115, 0), H + FVector(62, 92, -4), H + FVector(6, 0, 0), H + FVector(6, 0, 0), A, 30, 2.f);
                Hand(T, .25f);
                Blackout();
            }});
        // The river at night: they come up the float out of the dark, backlit by a flare.
        Shots.Add({TEXT("Dock"), 5.f, 2.5f,
            [&]{ SetSky(1, 0, Night); Place({-21280, 24000, 60}, 90); bHeel = true; Keys(0); Fixed(.5f); Fog(.03f); Deck();
                 const float D = TrailerDockZ + 100.f;
                 PlantFlare({-21420, 27700, TrailerDockZ + 3.f});
                 Spawn({-21280, 26300, D}, EZombieKind::Crawler);
                 Spawn({-21330, 26700, D}, EZombieKind::Walker, EStrain::Brute);
                 Spawn({-21230, 27100, D}, EZombieKind::Walker);
                 Spawn({-21300, 28250, D}, EZombieKind::Runner); },
            [&](float T, float A)
            {
                const float Z = TrailerDockZ;
                Cam({-21300, 24950, Z + 40}, {-21310, 25150, Z + 48}, {-21380, 26600, Z + 120}, {-21380, 26450, Z + 115}, A, 34, 2.4f);
                Hand(T, .3f);
            }});
        // A crawler dragging itself along the planks toward the lens.
        Shots.Add({TEXT("Crawler"), 2.6f, 2.f,
            [&]{ SetSky(1, 0, Night); Place({-21300, 24500, 60}, 90); bHeel = true; Keys(.05f); Fixed(.5f); Fog(.03f); Deck();
                 PlantFlare({-21180, 26900, TrailerDockZ + 3.f});
                 Spawn({-21300, 26050, TrailerDockZ + 100.f}, EZombieKind::Crawler); },
            [&](float T, float A)
            {
                const float Z = TrailerDockZ;
                Cam({-21330, 25150, Z + 20}, {-21330, 25230, Z + 22}, {-21300, 26000, Z + 30}, {-21300, 25700, Z + 26}, A, 30, 2.f,
                    FocusOn(Cast0(), 700.f));
                Hand(T, .35f);
            }});
        // Runners out of the dark across the court, a flare burning between them, slowed.
        Shots.Add({TEXT("Runners"), 2.2f, 2.4f,
            [&]{ SetSky(1, 0, Night); Place({-7200, 0, 120}, 0); bHeel = true; Keys(.06f); Fixed(-.2f); Fog(.024f);
                 for (int32 I = 0; I < 5; ++I) Spawn({-300.f + 140.f * (I % 2), -560.f + I * 280.f, 100.f}, EZombieKind::Runner, EStrain::Hunter); },
            [&](float T, float A)
            {
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .6f && T < 1.7f ? .3f : 1.f);
                Cam({-3100, -260, 34}, {-3050, -140, 48}, {-1300, 0, 110}, {-1900, 0, 120}, A, 32, 2.4f);
                Hand(T, .4f);
                Blackout();
            }});
        // First person: the pistol and the flashlight, rounds into the dark.
        Shots.Add({TEXT("Pistol"), 1.8f, 2.2f,
            [&]{ SetSky(1, 0, Night); Place({-5200, 0, 120}, 0); Gun(EWeapon::Pistol); Keys(0); Fixed(-.5f); Fog(.022f);
                 if (Player->Flashlight) Player->Flashlight->SetVisibility(true);
                 PlantFlare({-3700, 380, 5});
                 for (int32 I = 0; I < 4; ++I) Spawn({-4250.f + 160.f * I, -330.f + I * 210.f, 100.f}, I % 2 ? EZombieKind::Runner : EZombieKind::Walker); },
            [&](float T, float A)
            {
                Pov();
                Blackout();
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .5f && T < 1.1f ? .28f : 1.f);
                if (T >= .25f) { AimAt(Nearest(2500), -1); if (FMath::Fmod(T, .4f) < 1.f / Fps) Player->Attack(); }
            }});
        // The stand-off: low behind the dogs, the infected coming on backlit by a burning wreck.
        Shots.Add({TEXT("DogsAttack"), 2.2f, 2.f,
            [&]{ SetSky(1, 0, Blue); Place({-1450, 930, 120}, 180); bHeel = true; Keys(.35f); Expose(.5f + FilmEV); Fog(.024f);
                 Keep(SpawnWreck({-4300, 1150, -6}, 25, 2, .5f));
                 BlazeCluster({-4300, 1150, 40}, 5);
                 int32 K = 0;
                 for (auto* D : Dogs) if (IsValid(D)) { PlaceDog(D, K ? FVector(-2175, 1000, 0) : FVector(-2150, 860, 0), 180.f); ++K; }
                 Spawn({-3100, 800, 100}, EZombieKind::Walker); Spawn({-2950, 1150, 100}, EZombieKind::Walker);
                 Spawn({-3400, 960, 100}, EZombieKind::Walker, EStrain::Brute); },
            [&](float T, float A)
            {
                if (ACampusZombie* Z = Nearest(6000)) for (auto* D : Dogs) if (IsValid(D)) D->Confront(Z->GetActorLocation());
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > 1.1f ? .4f : 1.f);
                const FVector From(-1650, 805, 62), To(-1840, 850, 50);
                const float E = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f);
                const float Focus = float(FVector::Dist(FMath::Lerp(From, To, E), DogMid() + FVector(0, 0, 45)));
                Cam(From, To, {-3250, 1000, 108}, {-3150, 1000, 96}, A, 44, 2.8f, Focus);
                Hand(T, .3f);
                Blackout();
            }});
        // The jam goes up in slow motion and throws them between the scanned wrecks.
        Shots.Add({TEXT("Blast"), 2.8f, 2.f,
            [&]{ SetSky(1, 0, Blue); Place({-16300, -6500, 120}, -90); bHeel = true; Keys(.2f); Expose(-1.f + FilmEV); Fog(.02f);
                 TrailerBlastDrum = SpawnFuelDrum({-16420, -10350, -12}, 0.f);
                 for (int32 I = 0; I < 7; ++I) Spawn({-16650.f + (I % 4) * 230.f, -10900.f + (I / 4) * 260.f + I * 40.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A)
            {
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > .3f ? .32f : 1.f);
                if (T >= .25f && !bTrailerStruck && IsValid(TrailerBlastDrum))
                {
                    bTrailerStruck = true;
                    if (auto* Box = TrailerBlastDrum->FindComponentByClass<UBoxComponent>()) DetonateDrum(Box);
                }
                Cam({-15680, -9050, 70}, {-15700, -9200, 82}, {-16420, -10400, 170}, {-16420, -10400, 230}, A, 44, 4.f);
                Hand(T, .3f);
            }});
        // Harvard Bridge in the storm: the carbine against the crowd between the wrecks.
        Shots.Add({TEXT("Bridge"), 2.3f, 3.f,
            [&]{ SetSky(2, 1.f, 120.f); Place({-36000, -18200, 900}, 180); Gun(EWeapon::Rifle); Keys(.5f); Fog(.01f);
                 for (int32 I = 0; I < 7; ++I) Spawn({-36950.f - 120.f * I, -18200.f + (I % 3 - 1) * 330.f, 900.f}, I % 3 ? EZombieKind::Walker : EZombieKind::Runner); },
            [&](float T, float A)
            {
                Pov();
                if (T < 0) return;
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), T > 1.1f && T < 1.8f ? .35f : 1.f);
                AimAt(Nearest(4000), 50);
                Player->bTrigger = true;
                if (Player->Clips[int32(EWeapon::Rifle)] < 3) Player->Clips[int32(EWeapon::Rifle)] = 30;
            }});
        // A screamer, face to face in the torch beam.
        Shots.Add({TEXT("Scream"), .9f, .5f,
            [&]{ Player->bTrigger = false; SetSky(1, 0, Night); Place({-5600, 0, 120}, 0); Keys(.05f); Fixed(-.4f); Fog(.02f);
                 Torch(170.f, {-30, 30, -25}, 26.f);
                 if (ACampusZombie* Z = Spawn({-4700, 0, 100}, EZombieKind::Walker, EStrain::Screamer))
                 { Z->SetActorRotation(FRotator(0, 180, 0)); Z->MakeLurker(); } },
            [&](float T, float A)
            {
                ACampusZombie* Z = Cast0();
                if (Z && T > -.45f && !bTrailerStruck) { bTrailerStruck = true; Z->Alert(true); }
                const FVector H = Z ? Z->HeadLocation() : FVector(-4700, 0, 160);
                Cam(H + FVector(-115, -45, -12), H + FVector(-95, -35, -8), H, H, A, 30, 2.f);
                Hand(T, .5f);
                Blackout();
            }});
        // So I'm leaving the light on: from the dark court, the Dome's floods come up one by one.
        Shots.Add({TEXT("LightsOn"), 5.6f, 1.6f,
            [&]{ SetSky(1, 0, Night); Place({-7600, 0, 120}, 0); bHeel = true; Keys(0); Fixed(TrailerNightEV - .8f); Fog(.012f);
                 if (Weather) { Weather->SkyBoost = .3f; Weather->MoonScale = .3f; }
                 LightDome(); DomePower(0.f); },
            [&](float T, float A)
            {
                DomePower(FMath::Clamp((T - .7f) / 2.8f, 0.f, 1.f), 3.f);
                Cam({-9300, -760, 240}, {-9000, -620, 1900}, {4200, 0, 2350}, {5800, 0, 3450}, A, 30, 5.6f);
                Hand(T, .16f);
                Blackout();
            }});
        // The last light: the floodlit Dome in a dead city. The title comes up over it.
        Shots.Add({TEXT("DomeNight"), 5.6f, 2.f,
            [&]{ SetSky(1, 0, Night); Place({-7600, 0, 120}, 0); bHeel = true; Keys(0); Fixed(TrailerNightEV - .9f); Fog(0.f);
                 if (Weather) { Weather->SkyBoost = .3f; Weather->MoonScale = .2f; }
                 LightDome(); DomePower(1.f); },
            [&](float T, float A)
            {
                DomePower(1.f, 3.f);
                Cam({-2600, -6800, 6800}, {-700, -5100, 5700}, {6500, 0, 3500}, {6500, 0, 3400}, A, 44, 8.f);
                Hand(T, .06f);
                Blackout();
            }});
        // After the title: the torch swings round onto a face right beside the lens.
        Shots.Add({TEXT("Sting"), 1.6f, .6f,
            [&]{ SetSky(1, 0, Night); Place({-5600, 0, 120}, 0); Keys(0); Fixed(-.4f); Fog(.025f);
                 Torch(210.f, {-30, 26, -25}, 22.f);
                 if (ACampusZombie* Z = Spawn({-4750, 0, 100}, EZombieKind::Walker, EStrain::Screamer))
                 { Z->SetActorRotation(FRotator(0, 180, 0)); Z->MakeLurker(); } },
            [&](float T, float A)
            {
                ACampusZombie* Z = Cast0();
                if (Z && T > .45f && !bTrailerStruck) { bTrailerStruck = true; Z->Alert(true); }
                const FVector H = Z ? Z->HeadLocation() : FVector(-4750, 0, 160);
                const float Swing = FMath::SmoothStep(.3f, .62f, T);
                Cam(H + FVector(-125, -50, -12), H + FVector(-108, -42, -9), H + FVector(40, -330, -40), H, Swing, 30, 2.f);
                Hand(T, .7f);
                Blackout();
            }});
        // ================= second wave: the day before, the outbreak, the dogs, bullet time =================
        // A sunny path in Killian Court: a gust lifts the dead leaves off a dried pool of blood.
        Shots.Add({TEXT("Leaves"), 3.6f, 1.5f,
            [&]{ SetSky(1, 0, 150.f); Place({-16560, -5200, 120}, -90); bHeel = true; Keys(.3f); Fog(0.f);
                 FilmLeafSetup({-16560, -8200, 0}); },
            [&](float T, float A)
            {
                FilmLeafTick(T);
                const FVector L = FilmLeafCentre;
                Cam(L + FVector(-230, 150, 95), L + FVector(-185, 120, 80), L + FVector(20, -10, 0), L + FVector(0, 0, 0), A, 32, 2.8f);
                Hand(T, .12f);
            }});
        // Far across the lawn, something drags itself out of the long grass toward us. Long lens, rack focus.
        Shots.Add({TEXT("FarCrawler"), 3.6f, 1.6f,
            [&]{ SetSky(1, 0, 165.f); Place({-8200, 1700, 120}, 0); bHeel = true; Keys(.4f); Fog(.006f);
                 Spawn({-2900, 420, 100}, EZombieKind::Crawler); },
            [&](float T, float A)
            {
                const float Focus = FMath::Lerp(380.f, FocusOn(Cast0(), 4600.f), FMath::SmoothStep(.4f, 1.6f, T));
                Cam({-7400, 1600, 42}, {-7330, 1580, 44}, {-3000, 380, 45}, {-3000, 380, 45}, A, 12, 2.8f, Focus);
                Hand(T, .1f);
            }});
        // Late afternoon: one of them steps out from behind a tree.
        Shots.Add({TEXT("TreePeek"), 3.8f, 1.5f,
            [&]{ SetSky(1, 0, 335.f); Place({-5050, -3150, 120}, 20); bHeel = true; Keys(.4f); Fog(.008f);
                 Keep(Hero::Place(GetWorld(), Hero::Mega(TEXT("dead_tree_qletl")), Ground({-4200, -2200, 0}), FRotator(0, 40, 0), true, 1.7f));
                 if (ACampusZombie* Z = Spawn({-3700, -2130, 100}, EZombieKind::Walker)) { Z->SetActorRotation(FRotator(0, -160, 0)); Z->MakeLurker(); } },
            [&](float T, float A)
            {
                ACampusZombie* Z = Cast0();
                if (Z && T > .2f && !bTrailerStruck) { bTrailerStruck = true; Z->Alert(false); }
                Cam({-4950, -2400, 150}, {-4900, -2385, 152}, {-4200, -2200, 140}, {-4200, -2210, 145}, A, 30, 2.8f);
                Hand(T, .25f);
            }});
        // Dusk: a long lens zooms in and pans across the campus as the windows and the lamps die.
        Shots.Add({TEXT("LightsOut"), 4.6f, 2.f,
            [&]{ SetSky(1, 0, 404.f); Place({-7600, -2600, 120}, 0); bHeel = true; Keys(.1f); Expose(-.8f + FilmEV); Fog(.012f);
                 TrailerLampScale.Init(1.f, FlickerLights.Num()); TrailerWindowScale = 1.f; },
            [&](float T, float A)
            {
                // The windows stutter and go; then the lamps, one by one from the far end toward us.
                const float Out = FMath::Clamp((T - 1.5f) / .7f, 0.f, 1.f);
                TrailerWindowScale = Out <= 0 ? 1.f : Out >= 1 ? 0.f : (FMath::PerlinNoise1D(T * 31.f) > .0f ? .9f : .08f);
                const FVector Eye(-6800, -2600, 170);
                for (int32 I = 0; I < FlickerLights.Num(); ++I)
                    if (UPointLightComponent* L = FlickerLights[I])
                    {
                        const float At = 2.0f + .9f * (1.f - FMath::Clamp(float(FVector::Dist2D(L->GetComponentLocation(), Eye)) / 9000.f, 0.f, 1.f));
                        TrailerLampScale[I] = T < At ? 1.f : T < At + .25f ? (FMath::PerlinNoise1D(T * 40.f + I) > 0 ? .8f : .05f) : 0.f;
                    }
                if (T > 2.9f && !bTrailerStruck) { bTrailerStruck = true; LightsOff(FBox(FVector(1500, -3500, -200), FVector(5200, 3500, 2500))); }
                const float Z = FMath::InterpEaseInOut(0.f, 1.f, A, 2.f);
                Cam({-6800, -2600, 170}, {-6800, -2600, 170}, {1500, -3400, 700}, {1500, 900, 800}, A, FMath::Lerp(34.f, 17.f, Z), 8.f);
                Hand(T, .12f);
            }});
        // The breakout: they pour out of Lobby 10 and down the steps, slowed, then too fast.
        Shots.Add({TEXT("Breakout"), 3.2f, 1.5f,
            [&]{ SetSky(1, 0, 418.f); Place({-2600, 0, 120}, 0); bHeel = true; Keys(.3f); Expose(-.4f + FilmEV); Fog(.015f);
                 TrailerWindowScale = 0.f;
                 for (int32 I = 0; I < 14; ++I)
                     Spawn({2500.f + 140.f * (I % 3), -650.f + I * 100.f, 200.f}, I % 4 ? EZombieKind::Runner : EZombieKind::Walker, EStrain::Hunter); },
            [&](float T, float A)
            {
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), Ramp(T, {{0.f, 1.f}, {.8f, 1.f}, {1.0f, .25f}, {2.1f, .25f}, {2.3f, 1.6f}}));
                Cam({900, -420, 60}, {760, -380, 66}, {3000, 0, 230}, {2400, 0, 180}, A, 30, 2.8f, FocusOn(Nearest(6000), 1800.f));
                Hand(T, .35f);
                if (LobbyGlow) LobbyGlow->SetScalarParameterValue(TEXT("Interior"), 0.f);
            }});
        // The dogs: a low dolly alongside them at golden hour.
        Shots.Add({TEXT("DogsDolly"), 4.f, 2.f,
            [&]{ SetSky(1, 0, 362.f); Place({-6900, 950, 120}, 0); bHeel = true; Keys(.5f); Fog(.008f); Player->bSprint = false; },
            [&](float T, float A)
            {
                Player->bSprint = false;
                Player->AddMovementInput(FVector(1, 0, 0), .55f, true);
                const FVector M = DogMid();
                Cam(M + FVector(-120, -560, 38), M + FVector(-60, -540, 42), M + FVector(80, 0, 35), M + FVector(80, 0, 35), A, 26, 2.4f);
                Hand(T, .12f);
            }});
        // Golden hour, close: a slow push in on the Shepherd as it turns to something we can't see.
        Shots.Add({TEXT("DogFace"), 3.2f, 1.6f,
            [&]{ SetSky(1, 0, 365.f); Place({-1800, 740, 120}, 0); bHeel = true; Keys(.35f); Fog(.006f);
                 for (auto* D : Dogs) if (IsValid(D))
                 {
                     PlaceDog(D, D->IsHusky() ? FVector(-1610, 880, 0) : FVector(-1550, 700, 0), 0);
                     D->Confront({-850, 900, 100});
                 } },
            [&](float T, float A)
            {
                for (auto* D : Dogs) if (IsValid(D)) D->Confront({-850, 900. - 680 * FMath::SmoothStep(.4f, 1.4f, T), 115});
                FVector H(-1493, 700, 56);
                if (auto* Dog = Shepherd())
                    if (auto* Body = Dog->FindComponentByClass<UPoseableMeshComponent>()) H = Body->GetBoneLocation(TEXT("Skull"));
                Cam(H + FVector(120, -150, 4), H + FVector(80, -95, 0), H + FVector(8, 0, 2), H + FVector(5, -4, 1), A, 30, 2.f);
                Hand(T, .12f);
            }});
        // Night: a lamp failing over three of them, waiting under it.
        Shots.Add({TEXT("Flicker"), 3.8f, 1.6f,
            [&]{ SetSky(1, 0, Night); Place({-5200, -2300, 120}, 90); bHeel = true; Keys(0); Fixed(-.6f); Fog(.014f);
                 FilmLamp(Ground({-4600, 1200, 0}));
                 const FVector P = FilmLampBase;
                 // Out of sight and earshot (the player stood in view before, so all three fired the same
                 // alert clip on the same frame). Lurkers keep their own idle phase and rate.
                 for (int32 K = 0; K < 3; ++K)
                 {
                     TrailerBody = K - 1;
                     if (ACampusZombie* Z = Spawn(P + FVector(-150.f + 70.f * K, -60.f + 70.f * K, 100.f), EZombieKind::Walker))
                     { Z->SetActorRotation(FRotator(0, 200.f - 15.f * K, 0)); Z->MakeLurker(); Z->GetCharacterMovement()->DisableMovement(); }
                 }
                 TrailerBody = -2; },
            [&](float T, float A)
            {
                FilmLampTick(T);
                const FVector P = FilmLampBase;
                Cam(P + FVector(-900, -330, 55), P + FVector(-700, -250, 70), P + FVector(0, 0, 150), P + FVector(0, 0, 135), A, 30, 2.8f);
                Hand(T, .3f);
                Blackout();
            }});
        // Bullet time: the jam goes up and the world stops; the camera keeps moving round it.
        Shots.Add({TEXT("BlastOrbit"), 3.8f, 2.f,
            [&]{ SetSky(1, 0, Blue); Place({-16300, -6500, 120}, -90); bHeel = true; Keys(.2f); Expose(-2.6f + FilmEV); Fog(.02f);
                 TrailerBlastDrum = SpawnFuelDrum({-16420, -10350, -12}, 0.f);
                 for (int32 I = 0; I < 6; ++I) Spawn({-16700.f + (I % 3) * 260.f, -10650.f + (I / 3) * 520.f, 100.f}, EZombieKind::Walker); },
            [&](float T, float A)
            {
                if (T >= .1f && !bTrailerStruck && IsValid(TrailerBlastDrum))
                {
                    bTrailerStruck = true;
                    if (auto* Box = TrailerBlastDrum->FindComponentByClass<UBoxComponent>()) DetonateDrum(Box);
                }
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), Ramp(T, {{0.f, 1.f}, {.22f, 1.f}, {.34f, .03f}, {3.2f, .03f}, {3.35f, 1.4f}}));
                const float Ang = FMath::DegreesToRadians(FMath::Lerp(-120.f, -20.f, FMath::InterpEaseInOut(0.f, 1.f, A, 1.6f)));
                const FVector C(-16420, -10350, 140);
                const FVector P = C + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * 980.f + FVector(0, 0, 40 + 90 * A);
                TrailerCamera->SetActorLocationAndRotation(P, (C + FVector(0, 0, 60) - P).Rotation());
                Lens->SetFieldOfView(40);
                Lens->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = Lens->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
                Lens->PostProcessSettings.DepthOfFieldFocalDistance = 980;
                Lens->PostProcessSettings.DepthOfFieldFstop = 4.f;
                if (PC->GetViewTarget() != TrailerCamera) { PC->SetViewTarget(TrailerCamera); if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame(); }
                Player->bCleanView = true;
            }});
        // Close: a runner straight at the lens, fast, then slowed to a crawl a step away.
        Shots.Add({TEXT("Lunge"), 2.4f, 1.6f,
            [&]{ SetSky(1, 0, Night); Place({-4200, -2300, 120}, 90); Keys(.15f); Fixed(.1f); Fog(.02f);
                 PlantFlare({-4050, 250, 5});
                 if (ACampusZombie* Z = Spawn({-4200, 100, 100}, EZombieKind::Runner, EStrain::Hunter)) Z->Alert(false); },
            [&](float T, float A)
            {
                ACampusZombie* Z = Cast0();
                const float D = Z ? float(FVector::Dist2D(Z->GetActorLocation(), FVector(-4200, -1500, 0))) : 9999.f;
                UGameplayStatics::SetGlobalTimeDilation(GetWorld(), D < 280.f ? .18f : 1.2f);
                Cam({-4200, -1500, 70}, {-4200, -1500, 72}, {-4200, 600, 110}, {-4200, 600, 120}, A, 26, 2.f, FocusOn(Z, 900.f));
                Hand(T, .4f);
                Blackout();
            }});
        // "At night... they come up out of the river." A column of them crossing MIT Sailing down the float,
        // more climbing out at the far end, seen high from the water with the boathouse behind.
        Shots.Add({TEXT("DockHorde"), 4.6f, 1.5f,
            [&]{ SetSky(1, 0, Night); Place({-21280, 24000, 60}, 90); bHeel = true; Keys(.05f); Fixed(-.3f); Fog(.025f); Deck();
                 TrailerBeat = 0;
                 const float Z = TrailerDockZ;
                 PlantFlare({-21420, 27700, Z + 3.f});
                 PlantFlare({-21330, 28550, Z + 3.f});
                 FRandomStream R(3100);
                 for (int32 I = 0; I < 18; ++I)
                 {
                     const FVector At(-21300.f + R.FRandRange(-105.f, 105.f), 25900.f + I * 145.f + R.FRandRange(-35.f, 35.f), Z + 100.f);
                     Spawn(At, I == 3 ? EZombieKind::Crawler : I > 14 ? EZombieKind::Runner : EZombieKind::Walker,
                           I == 7 ? EStrain::Brute : EStrain::Drifter);
                 } },
            [&](float T, float A)
            {
                const float Z = TrailerDockZ;
                // Water breaking at the end of the float, off either edge, as more of them haul out.
                static const float Beats[] = {-.9f, .15f, .7f, 1.35f, 2.1f, 2.8f, 3.5f, 4.2f};
                while (TrailerBeat < int32(UE_ARRAY_COUNT(Beats)) && T >= Beats[TrailerBeat])
                {
                    const int32 K = TrailerBeat++;
                    Splash({K % 2 ? -21560.f : -21050.f, 27900.f + 130.f * (K % 4), 0.f}, .7f + .15f * (K % 3));
                }
                Cam({-22050, 25250, Z + 260}, {-21960, 25480, Z + 205}, {-21080, 27000, Z + 85}, {-21070, 27250, Z + 75}, A, 44, 4.f);
                Hand(T, .2f);
                Blackout();
            }});
    }

    // ---------------------------------------------------------------- sequencer
    // -TrailerFrom=N -TrailerCount=K render only shots N..N+K-1 (for checking a few shots quickly).
    int32 From = 0, Count = Shots.Num();
    FParse::Value(FCommandLine::Get(), TEXT("TrailerFrom="), From);
    FParse::Value(FCommandLine::Get(), TEXT("TrailerCount="), Count);
    if (TrailerShot < From && TrailerFrame == 0 && TrailerClock == 0.f)
    {
        TrailerShot = From;
        FParse::Value(FCommandLine::Get(), TEXT("TrailerFrameBase="), TrailerFrame);
    }
    const bool bPartial = From > 0 || Count < Shots.Num();
    if (TrailerShot >= FMath::Min(Shots.Num(), From + Count) && TrailerShot < Shots.Num()) TrailerShot = Shots.Num();
    if (TrailerShot >= Shots.Num())
    {
        if (TrailerShot == Shots.Num())
        {
            ++TrailerShot;
            FFileHelper::SaveStringToFile(TrailerCue, *(FPaths::ProjectSavedDir() / CueDir / (bPartial ? FString::Printf(TEXT("shots_partial_%d.txt"), From) : FString(TEXT("shots.txt")))));
            FFileHelper::SaveStringToFile(TrailerEvents, *(FPaths::ProjectSavedDir() / CueDir / (bPartial ? FString::Printf(TEXT("events_partial_%d.txt"), From) : FString(TEXT("events.txt")))));
            UE_LOG(LogTemp, Display, TEXT("Trailer frames complete: %d"), TrailerFrame);
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    FTrailerShot& S = Shots[TrailerShot];
    if (TrailerClock == 0.f)
    {
        // New shot: clear the previous cast, stage this one.
        for(auto* L:TrailerCamera->GetComponentsByTag(UPointLightComponent::StaticClass(),TEXT("DogBounce")))
            L->DestroyComponent();
        for (auto& W : TrailerCast) if (W.IsValid()) W->Destroy();
        TrailerCast.Reset();
        for (auto* Z : Zombies) if (IsValid(Z) && !Z->bCorpse) Z->Destroy();
        Zombies.RemoveAll([](const ACampusZombie* Z) { return !IsValid(Z); });
        Droplets.Empty();
        Player->bTrigger = false;
        bTrailerStruck = false;
        Lens->PostProcessSettings.bOverride_AutoExposureMethod = Lens->PostProcessSettings.bOverride_AutoExposureBias = Lens->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = false;
        for (FPostProcessSettings* PP : {&Lens->PostProcessSettings, &Player->Camera->PostProcessSettings})
            PP->bOverride_AutoExposureMethod = PP->bOverride_AutoExposureBias = PP->bOverride_AutoExposureApplyPhysicalCameraExposure = false;
        // Film staging: props, the torch, fog, keys and the dark room go back to normal.
        for (auto& P : TrailerProps) if (P.IsValid()) P->Destroy();
        TrailerProps.Reset();
        for (UActorComponent* C : TrailerCamera->GetComponentsByTag(USpotLightComponent::StaticClass(), TEXT("FilmTorch"))) C->DestroyComponent();
        Keys(1.f);
        if (Weather) Weather->FogExtra = 0.f;
        if (bTrailerRoomDark) RoomLights(true);
        bTrailerBlackout = false;
        TrailerWindowScale = 1.f;
        TrailerLampScale.Reset();
        if (Weather)
        {
            if (FilmSkyBoost < 0) FilmSkyBoost = Weather->SkyBoost;
            Weather->SkyBoost = FilmSkyBoost;
            Weather->MoonScale = 1.f;
        }
        for (auto& L : FilmDarkened) if (L.IsValid()) L->SetVisibility(true);
        FilmDarkened.Reset();
        if (FParse::Param(FCommandLine::Get(), TEXT("Film")) && Player->Flashlight) Player->Flashlight->SetVisibility(false);
        for (auto* D : Dogs) if (IsValid(D)) D->StandDown();
        UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
        S.Setup();
        // The film shows the dogs only in their own shots.
        if (FParse::Param(FCommandLine::Get(), TEXT("Film")))
            for (FPostProcessSettings* PP : {&Lens->PostProcessSettings, &Player->Camera->PostProcessSettings})
            {
                // Full contrast for the film: no local-exposure compression of the night and the practicals.
                PP->bOverride_LocalExposureShadowContrastScale = PP->bOverride_LocalExposureHighlightContrastScale = true;
                PP->LocalExposureShadowContrastScale = PP->LocalExposureHighlightContrastScale = 1.f;
            }
        if (FParse::Param(FCommandLine::Get(), TEXT("Film")))
        {
            static const TCHAR* const DogShots[] = {TEXT("Listen"), TEXT("Husky"), TEXT("DogsAttack"), TEXT("DogsDolly"), TEXT("DogFace"), TEXT("DogBite")};
            bool bDogs = false;
            for (const TCHAR* D : DogShots) bDogs |= FCString::Strcmp(S.Name, D) == 0;
            ShowDogs(bDogs);
        }
        TrailerShotFirst = TrailerFrame;
        UE_LOG(LogTemp, Display, TEXT("Trailer shot %s from frame %d"), S.Name, TrailerFrame);
    }
    TrailerClock += RealDt;
    // At least 1.5 s of run-up: exposure, Lumen and the temporal upscaler settle before the first frame.
    const float Pre = FMath::Max(S.Pre, 1.5f);
    const float T = TrailerClock - Pre;
    S.Tick(T, FMath::Clamp(T / S.Length, 0.f, 1.f));
    if (T >= 0)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / OutDir / FString::Printf(TEXT("f_%05d.png"), TrailerFrame), false, false);
        TrailerEvents += FString::Printf(TEXT("%llu @frame %d\n"), (unsigned long long)GFrameCounter, TrailerFrame);
        ++TrailerFrame;
        if (TrailerFrame - TrailerShotFirst >= FMath::RoundToInt(S.Length * Fps))
        {
            TrailerCue += FString::Printf(TEXT("%s %d %d\n"), S.Name, TrailerShotFirst, TrailerFrame - TrailerShotFirst);
            ++TrailerShot;
            TrailerClock = 0.f;
        }
    }
}
