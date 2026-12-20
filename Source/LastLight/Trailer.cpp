// -Trailer: renders the game footage for the 30-40 s trailer as a numbered PNG sequence.
//
// Run with a fixed step so every frame is deterministic:
//   UnrealEditor-Cmd LastLight.uproject /Engine/Maps/Entry?game=/Script/LastLight.CampusGameMode
//     -game -Trailer -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -benchmark -fps=30 -unattended -nosound
// Frames go to Saved/Trailer/Frames; Saved/Trailer/shots.txt lists the first frame and length of each
// shot. Tools/make_trailer.py adds letterbox, grade, titles and the music, and encodes the MP4.
//
// Each shot stages real gameplay (infected AI, ragdolls, gore, the dogs' own behaviour) with a lead-in
// that is simulated but not recorded, so emergence and run-ups are already under way when it starts.

#include "CampusGame.h"
#include "CharlesWeather.h"
#include "FieldDog.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/HUD.h"
#include "Components/BoxComponent.h"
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
            Key->RegisterComponent();
        }
        IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("Trailer/Frames")), true);
    }
    UCameraComponent* Lens = TrailerCamera->GetCameraComponent();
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
                 if (!bTrailerDomeLit)
                 {
                     bTrailerDomeLit = true;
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
                         L->SetVolumetricScatteringIntensity(.4f);
                         L->SetSpecularScale(0.f);
                         L->SetSourceRadius(0.f);
                     };
                     // Eight floods ringing the roof wash the drum; four more reach the rings and saucer.
                     for (int32 K = 0; K < 8; ++K)
                     {
                         const double Ang = PI / 8 + K * PI / 4;
                         const FVector Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0);
                         Flood(FVector(6500, 0, 2750) + Dir * 5200, FVector(6500, 0, 3300) + Dir * 1500, 900000.f, 9000.f, 11.f);
                     }
                     for (int32 K = 0; K < 4; ++K)
                     {
                         const double Ang = K * PI / 2;
                         const FVector Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0);
                         Flood(FVector(6500, 0, 3050) + Dir * 5600, FVector(6500, 0, 4150) + Dir * 600, 700000.f, 10000.f, 10.f);
                     }
                     Flood(FVector(1200, 0, 60), FVector(6500, 0, 4200), 250000.f, 14000.f, 10.f);
                 } },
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
            FFileHelper::SaveStringToFile(TrailerCue, *(FPaths::ProjectSavedDir() / (bPartial ? FString::Printf(TEXT("Trailer/shots_partial_%d.txt"), From) : FString(TEXT("Trailer/shots.txt")))));
            FFileHelper::SaveStringToFile(TrailerEvents, *(FPaths::ProjectSavedDir() / (bPartial ? FString::Printf(TEXT("Trailer/events_partial_%d.txt"), From) : FString(TEXT("Trailer/events.txt")))));
            UE_LOG(LogTemp, Display, TEXT("Trailer frames complete: %d"), TrailerFrame);
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    FTrailerShot& S = Shots[TrailerShot];
    if (TrailerClock == 0.f)
    {
        // New shot: clear the previous cast, stage this one.
        for (auto& W : TrailerCast) if (W.IsValid()) W->Destroy();
        TrailerCast.Reset();
        for (auto* Z : Zombies) if (IsValid(Z) && !Z->bCorpse) Z->Destroy();
        Zombies.RemoveAll([](const ACampusZombie* Z) { return !IsValid(Z); });
        Droplets.Empty();
        Player->bTrigger = false;
        bTrailerStruck = false;
        Lens->PostProcessSettings.bOverride_AutoExposureMethod = Lens->PostProcessSettings.bOverride_AutoExposureBias = Lens->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = false;
        for (auto* D : Dogs) if (IsValid(D)) D->StandDown();
        UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
        S.Setup();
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
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Trailer/Frames/f_%05d.png"), TrailerFrame), false, false);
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
