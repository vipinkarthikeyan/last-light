// Story and wave cinematics share the same skippable camera player.
// Shots are camera moves (eased dolly, crane or orbit) with tracked
// focus, letterboxing, title cards, handheld drift and optional slow motion. Some shots stage the wave's
// first infected so the player sees what is coming; staged infected count toward the wave.
#include "CampusGame.h"
#include "FieldDog.h"
#include "CharlesWeather.h"
#include "HeroScene.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "UnrealClient.h"

namespace
{
    enum : uint8 { EvNone, EvDrifter, EvCrawler, EvRunners, EvScreamer, EvStorm, EvBrute, EvHorde, EvClearSky, EvFaithful };

    const FVector DomeTop(6500, 0, 3900);
    const FVector Portico(2400, 0, 700);

    float Ease(float T)
    {
        T = FMath::Clamp(T, 0.f, 1.f);
        return T * T * (3.f - 2.f * T);
    }

    FString Clock(float Seconds)
    {
        const int32 S = FMath::Max(0, FMath::RoundToInt(Seconds));
        return FString::Printf(TEXT("%d:%02d"), S / 60, S % 60);
    }
}

// ------------------------------------------------------------------ sequences
void ACampusGameMode::BuildStoryShots(ECine Type)
{
    auto Dolly = [this](FVector Start, FVector Finish, FVector Subject, float Fov, float Seconds, float Stop) -> FCineShot&
    {
        auto& S = CineShots.AddDefaulted_GetRef();
        S.From=Start; S.To=Finish;
        S.LookFrom=S.LookTo=Subject;
        S.FovFrom=S.FovTo=Fov;
        S.Duration=Seconds; S.FStop=Stop; S.Shake=.09f;
        return S;
    };
    switch (Type)
    {
    case ECine::Prologue:
    {
        // Look across the masts into the sun, then pick up the sign behind the life ring.
        auto& Dawn = Dolly({-21120,23560,188},{-21230,24400,288},{-57700,58000,1770},59,4.4f,8);
        Dawn.Arc={65,0,42};
        Dawn.Title=TEXT("L A S T   L I G H T");
        Dawn.Subtitle=TEXT("DAY 44     /     THREE NIGHTS BEHIND HIM");
        auto& Sign = Dolly({-20061,25822,90},{-20150,25835,160},{-20525,26226,262},56,3.1f,2);
        Sign.NearFocus={-20121,25812,47};
        Sign.bPullFocus=true;
        Sign.LookFrom={-20400,26226,90};
        Sign.Fill=260;
        auto& Kit = Dolly({-21301,25860,-43},{-21357,25877,-67},{-21365,26003,-129},39,2.8f,4);
        Kit.Arc={4,0,-8};
        if (Dogs.Num()==2)
        {
            auto* Player=UGameplayStatics::GetPlayerPawn(this,0);
            const FVector F=Player->GetActorForwardVector(), Side=Player->GetActorRightVector();
            const FVector Base=Player->GetActorLocation()-FVector(0,0,100);
            auto& Pair=Dolly(Base-F*133-Side*57+FVector(0,0,14),Base+F*12+FVector(0,0,49),
                Base+F*174+FVector(0,0,54),63,4.6f,3.5f);
            Pair.bDogs=true;
            Pair.Arc=Side*27+FVector(0,0,-9);
            Pair.LookTo.Z+=12;
            Pair.FovTo=48;
        }
        break;
    }
    case ECine::Power:
    {
        auto& Bridge = Dolly({-21310,-17860,566},{-22530,-18110,704},{-42000,-18200,895},53,3.4f,5.6f);
        Bridge.Arc={0,-48,32};
        auto& Station = Dolly({-20040,25830,150},{-20190,25825,210},{-20540,26226,262},62,2.5f,3.5f);
        Station.Title=TEXT("MEMORIAL DRIVE");
        Station.Subtitle=TEXT("POWER RESTORED");
        break;
    }
    case ECine::Inbound:
    {
        auto& Flight = Dolly({-34600,-17060,2780},{-34300,-16200,3150},{},52,3.6f,5.6f);
        Flight.Track=Aircraft;
        Flight.TrackOffset={-80,0,0};
        Flight.Arc={-140,0,60};
        break;
    }
    case ECine::Light:
    {
        auto& Rise = Dolly({-7200,60,150},{-5600,0,1250},{6500,0,1500},40,6.f,8);
        Rise.LookTo={6500,0,3300};
        Rise.Event=EvFaithful;
        // The dead stand on the lawn with their faces turned up to it.
        auto& Crowd = Dolly({-2900,-260,96},{-2500,-60,112},{6500,0,1250},58,5.4f,8);
        Crowd.LookTo={6500,0,2350};
        auto& City = Dolly({-2600,-6800,6800},{-700,-5100,5700},{6500,0,3450},44,7.6f,8);
        City.Title=TEXT("T H E   D O M E   I S   L I T");
        City.Subtitle=bSaved ? TEXT("DAY 44     /     SOMEBODY ANSWERED") : TEXT("DAY 44     /     ONE OF YOU WALKED AWAY");
        break;
    }
    case ECine::Departure:
    {
        auto& Lift = Dolly({-13075,-14670,533},{-13500,-15480,955},{},66,3.6f,4);
        Lift.Track=Aircraft;
        Lift.TrackOffset={-100,-145,60};
        Lift.Arc={120,-92,0};
        auto& Away = Dolly({-12600,-17000,2100},{-13800,-17600,2800},{},52,5.4f,8);
        Away.Track=Aircraft;
        Away.TrackOffset={0,0,270};
        Away.Arc={0,260,250};
        Away.Title=bSaved ? TEXT("CONVOY SAVED") : TEXT("CONVOY LOST");
        Away.Subtitle=TEXT("DAY 44     /     EVACUATION");
        break;
    }
    default: break;
    }
}

void ACampusGameMode::BuildWaveStart(TArray<FCineShot>& Shots, const FVector& P)
{
    const FVector Eye = P + FVector(0, 0, 64);
    auto Move = [&Shots](FVector From, FVector To, FVector LookFrom, FVector LookTo, float FovA, float FovB, float Seconds) -> FCineShot&
    {
        FCineShot& S = Shots.AddDefaulted_GetRef();
        S.From = From; S.To = To; S.LookFrom = LookFrom; S.LookTo = LookTo;
        S.FovFrom = FovA; S.FovTo = FovB; S.Duration = Seconds;
        return S;
    };
    switch (Wave)
    {
    case 1:   // First light: the river, the lawn, then the first shape between the trees.
    {
        FCineShot& A = Move({-24000, -2600, 3800}, {-18500, -1200, 2600}, DomeTop, DomeTop, 55, 50, 4.2f);
        A.Title = TEXT("DAY 44"); A.Subtitle = TEXT("KILLIAN COURT   /   CAMBRIDGE"); A.FStop = 8; A.Shake = .12f;
        FCineShot& B = Move({-10500, 900, 55}, {-8200, 500, 75}, Portico, Portico, 62, 58, 3.6f);
        B.FStop = 2.8f;
        FCineShot& C = Move(Eye + FVector(-150, 120, 0), Eye + FVector(-60, 60, 6), {}, {}, 24, 19, 3.8f);
        C.Event = EvDrifter; C.TrackCast = 0; C.FStop = 2.f;
        C.Title = TEXT("WAVE 1"); C.Subtitle = TEXT("They are waking up");
        break;
    }
    case 2:   // The crawl: ground level in the leaf litter.
    {
        FCineShot& A = Move({-3300, 330, 22}, {-3150, 360, 28}, {}, {}, 46, 42, 4.f);
        A.Event = EvCrawler; A.TrackCast = 0; A.TrackOffset = {0, 0, -20}; A.FStop = 1.8f; A.Shake = .5f;
        A.Title = TEXT("WAVE 2"); A.Subtitle = TEXT("They crawl out of the leaves");
        FCineShot& B = Move({-3150, 360, 30}, {-3400, 250, 430}, {-1500, 0, 100}, {-1500, 0, 100}, 60, 72, 3.2f);
        B.FStop = 5.6f;
        break;
    }
    case 3:   // Runners: low in their path as they come, then tracking one at full sprint.
    {
        FCineShot& A = Move({-7350, -330, 58}, {-7250, -260, 74}, {}, {}, 40, 34, 3.6f);
        A.Event = EvRunners; A.TrackCast = 0; A.FStop = 2.8f; A.Shake = .5f;
        A.Title = TEXT("WAVE 3"); A.Subtitle = TEXT("Runners");
        FCineShot& B = Move({-6200, 1350, 140}, {-5300, 1250, 150}, {}, {}, 48, 38, 3.f);
        B.TrackCast = 1; B.FStop = 2.4f; B.Shake = .7f;
        break;
    }
    case 4:   // The call: a screamer on the portico steps; the whole court turns.
    {
        FCineShot& A = Move({1650, -420, 35}, {1700, -340, 45}, {}, {}, 38, 34, 4.f);
        A.Event = EvScreamer; A.TrackCast = 0; A.TrackOffset = {0, 0, 10}; A.FStop = 2.2f;
        A.Title = TEXT("WAVE 4"); A.Subtitle = TEXT("Something is calling them");
        FCineShot& B = Move({-2750, -760, 74}, {-2620, -560, 88}, Portico, Portico, 44, 40, 3.4f);
        B.FStop = 5.6f;
        break;
    }
    case 5:   // Stormfront: the sky closes over the Dome; a brute walks out of the rain.
    {
        FCineShot& A = Move({-7000, -1300, 180}, {-6400, -1200, 240}, DomeTop, DomeTop + FVector(0, 0, 400), 50, 46, 3.8f);
        A.Event = EvStorm; A.FStop = 8.f;
        A.Title = TEXT("WAVE 5"); A.Subtitle = TEXT("Stormfront");
        FCineShot& B = Move({-2350, 470, 52}, {-2230, 420, 60}, {}, {}, 34, 27, 3.6f);
        B.Event = EvBrute; B.TrackCast = 0; B.FStop = 2.8f;     // cut out against the fires, coming on
        break;
    }
    default:  // Last light: everything left in Cambridge comes for the Dome.
    {
        FCineShot& A = Move({-2900, 180, 60}, {-2700, 260, 84}, Portico, Portico, 50, 44, 4.2f);     // all of them, against the fires
        A.Event = EvHorde; A.FStop = 5.6f;
        A.Title = TEXT("FINAL WAVE"); A.Subtitle = TEXT("Last light");
        FCineShot& B = Move(Eye + FVector(-250, 0, 0), Eye + FVector(-480, 0, 620), P + FVector(3000, 0, 0), P + FVector(3000, 0, 0), 70, 66, 3.6f);
        B.FStop = 5.6f;
        break;
    }
    }
}

void ACampusGameMode::BuildWaveClear(TArray<FCineShot>& Shots, const FVector& P, int32 Kills, float Seconds)
{
    // Every clear opens on the last kill in slow motion, orbiting the body as it falls.
    if (IsValid(LastKilled))
    {
        FCineShot& K = Shots.AddDefaulted_GetRef();
        K.Track = LastKilled;
        K.bOrbit = true;
        K.Radius = 400; K.Height = 150;          // high enough to see the whole body land, not be inside it
        K.TrackOffset = {0, 0, 0};
        const float Toward = (P - LastKilled->GetActorLocation()).Rotation().Yaw;
        K.AngleFrom = Toward + 25; K.AngleTo = Toward + 120;
        K.FovFrom = 44; K.FovTo = 36; K.Duration = 2.4f; K.Dilation = .2f; K.FStop = 2.8f; K.Shake = .2f;
    }
    auto Move = [&Shots](FVector From, FVector To, FVector LookFrom, FVector LookTo, float FovA, float FovB, float Dur) -> FCineShot&
    {
        FCineShot& S = Shots.AddDefaulted_GetRef();
        S.From = From; S.To = To; S.LookFrom = LookFrom; S.LookTo = LookTo;
        S.FovFrom = FovA; S.FovTo = FovB; S.Duration = Dur;
        return S;
    };
    const FString Stats = FString::Printf(TEXT("%d infected down     /     %s"), Kills, *Clock(Seconds));
    const FString Title = FString::Printf(TEXT("WAVE %d SURVIVED"), Wave);
    FCineShot* Card = nullptr;
    switch (Wave)
    {
    case 1:   // The portico still burning, over ground that has gone quiet.
        Card = &Move({-1500, -1150, 46}, {-1050, -980, 78}, {1900, -150, 330}, {1900, -100, 360}, 46, 42, 3.8f);
        Card->FStop = 4.f;
        break;
    case 2:   // The two who stayed.
        Card = &Move({-2500, -1200, 40}, {-1500, -1000, 52}, {-500, 0, 60}, {-300, 100, 90}, 55, 50, 3.6f);
        Card->FStop = 2.8f;
        if (const auto* Pawn = UGameplayStatics::GetPlayerPawn(this, 0); Pawn && Dogs.Num() == 2)
        {
            const FVector F = Pawn->GetActorForwardVector(), Side = Pawn->GetActorRightVector(), Base = Pawn->GetActorLocation() - FVector(0, 0, 100);
            Card->From = Base - F * 133 - Side * 57 + FVector(0, 0, 14);
            Card->To = Base + F * 12 + FVector(0, 0, 49);
            Card->LookFrom = Card->LookTo = Base + F * 174 + FVector(0, 0, 54);
            Card->FovFrom = 63; Card->FovTo = 50;
            Card->bDogs = true;
        }
        break;
    case 3:   // The checkpoint after the rush.
        Card = &Move({250, -760, 150}, {60, -420, 235}, {1750, -250, 100}, {1750, 0, 130}, 52, 48, 4.f);
        Card->FStop = 4.f;
        break;
    case 4:   // High over the court as the light breaks through.
        Card = &Move({-9000, -2600, 2200}, {-6000, -2200, 2600}, {2000, 0, 600}, {2000, 0, 800}, 55, 52, 4.f);
        Card->FStop = 8.f; Card->Shake = .12f;
        break;
    case 5:   // The storm passes; rain on the wet ground.
        Card = &Move({-4200, -200, 105}, {-4000, -150, 120}, {-1500, 0, 60}, {-1500, 0, 90}, 40, 38, 3.6f);
        Card->Event = EvClearSky; Card->FStop = 2.4f;
        break;
    default:  // The last wave falls: the way into the Dome is open.
    {
        Card = &Move({-1500, 0, 170}, {1300, 0, 300}, Entrance + FVector(0, 0, 200), Entrance + FVector(0, 0, 250), 55, 50, 4.2f);
        Card->FStop = 4.f;
        Card->Title = TEXT("SEAL THE DOME");
        Card->Subtitle = TEXT("Reach the entrance beneath the Dome and hold E");
        // Precede it with the quiet beat on the lawn and the stats.
        FCineShot Quiet;
        Quiet.From = {-7600, 1700, 160}; Quiet.To = {-7000, 1600, 170};
        Quiet.LookFrom = Quiet.LookTo = Portico;
        Quiet.FovFrom = 50; Quiet.FovTo = 48; Quiet.Duration = 3.2f; Quiet.FStop = 5.6f;
        Quiet.Title = TEXT("THE COURT IS QUIET"); Quiet.Subtitle = Stats;
        Shots.Insert(Quiet, Shots.Num() - 1);
        return;
    }
    }
    Card->Title = Title;
    Card->Subtitle = Stats;
}

// ------------------------------------------------------------------ playback
void ACampusGameMode::PlayCinematic(ECine Type)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("NoCinematics"))) { if (Type==ECine::Light || Type>=ECine::MemOpen) MemCineOver(Type); return; }
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
    if (!Player || !PC) return;
    if (InCinematic()) EndCinematic(false);
    Player->Held = 0;   // a grab never carries into a cinematic
    CineShots.Reset();
    CineCast.Reset();
    const FVector P = Player->GetActorLocation();
    switch (Type)
    {
    case ECine::Prologue:
    case ECine::Power:
    case ECine::Inbound:
    case ECine::Light:
    case ECine::Departure: BuildStoryShots(Type); break;
    case ECine::DayOpen:
    case ECine::DayTalk:
    case ECine::DayCards: BuildDayShots(Type); break;
    case ECine::MemOpen:
    case ECine::MemClose:
    case ECine::EndStay:
    case ECine::EndGo: BuildMemShots(Type); break;
    case ECine::WaveStart: BuildWaveStart(CineShots, P); break;
    case ECine::WaveClear: BuildWaveClear(CineShots, P, Player->Kills - WaveKillBase, WaveClock); break;
    case ECine::Victory:
    {
        FCineShot& A = CineShots.AddDefaulted_GetRef();
        A.From = {1500, 0, 150}; A.To = {900, 0, 330};
        A.LookFrom = A.LookTo = Entrance + FVector(0, 0, 250);
        A.FovFrom = 50; A.FovTo = 46; A.Duration = 3.4f; A.FStop = 4.f;
        A.Title = TEXT("KILLIAN COURT SECURED");
        A.Subtitle = FString::Printf(TEXT("%d infected down"), Player->Kills);
        FCineShot& B = CineShots.AddDefaulted_GetRef();
        B.From = {-3000, 0, 1500}; B.To = {-22000, -4000, 4500};
        B.LookFrom = B.LookTo = DomeTop;
        B.FovFrom = 55; B.FovTo = 50; B.Duration = 6.f; B.FStop = 11.f; B.Shake = .1f;
        B.Title = TEXT("YOU SURVIVED DAY 44"); B.Subtitle = TEXT("The Dome is sealed");
        break;
    }
    default:
        return;
    }
    if (!CineShots.Num()) return;
    if (!IsValid(CineCamera))
    {
        CineCamera = GetWorld()->SpawnActor<ACameraActor>();
        if (!CineCamera) return;
        CineCamera->GetCameraComponent()->bConstrainAspectRatio = false;
    }
    Cine = Type;
    bGridPending = Type == ECine::Power;
    bCineFrozen = false;
    BannerTime = 0;
    Player->bTrigger = Player->bAiming = Player->bInteracting = false;
    // Nothing of the player's hangs in the shot: no frozen muzzle flash, no beam from behind the lens.
    Player->Flash->SetVisibility(false);
    Player->Tracer->SetVisibility(false);
    Player->Muzzle->SetIntensity(0);
    Player->Flashlight->SetHiddenInGame(true);
    PC->SetIgnoreMoveInput(true);
    PC->SetIgnoreLookInput(true);
    BeginShot(0);
    TickCinematic(0.f);
    PC->SetViewTarget(CineCamera);
    UE_LOG(LogTemp, Display, TEXT("Cinematic %d for wave %d: %d shots"), int32(Type), Wave, CineShots.Num());
}

void ACampusGameMode::BeginShot(int32 Index)
{
    CineShot = Index;
    CineTime = 0;
    // A real cut discards the previous frame's temporal history and motion vectors.
    if (auto* Manager = UGameplayStatics::GetPlayerCameraManager(this,0)) Manager->SetGameCameraCutThisFrame();
    FCineShot& S = CineShots[Index];
    if ((S.bDogs || S.Fill>0) && !DogFill)
    {
        DogFill=NewObject<UPointLightComponent>(CineCamera);
        DogFill->SetupAttachment(CineCamera->GetRootComponent());
        DogFill->SetRelativeLocation({25,-76,112});
        DogFill->SetIntensityUnits(ELightUnits::Candelas);
        DogFill->SetIntensity(37);
        DogFill->SetAttenuationRadius(475);
        DogFill->SetSourceRadius(45);
        DogFill->SetLightColor({1,.87f,.71f});
        DogFill->SetCastShadows(false);
        DogFill->RegisterComponent();
    }
    if (DogFill)
    {
        DogFill->SetVisibility(S.bDogs || S.Fill>0);
        DogFill->SetIntensity(S.bDogs ? 37 : S.Fill);
        DogFill->SetAttenuationRadius(S.bDogs ? 475 : 2200);
    }
    auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (S.Event >= 140) MemEvent(S.Event);
    else if (S.Event > 100) DayEvent(S.Event);
    else StageEvent(S.Event, Player ? Player->GetActorLocation() : FVector::ZeroVector);
    if (S.TrackCast >= 0 && CineCast.IsValidIndex(S.TrackCast)) S.Track = CineCast[S.TrackCast];
    if (!S.Clip.IsNone())
    {
        // This line belongs to this picture; anything the event queued follows it.
        Voices.Insert({S.Clip, 0.f, S.Speaker}, 0);
    }
    CineTitle = S.Title;
    CineSubtitle = S.Subtitle;
    // Sound: a low hit under every title card; slow-motion shots drag all audio down with time.
    if (!S.Title.IsEmpty() && Run==ERun::Waves)
        if (USoundWave** Hit = Effects.Find(TEXT("Impact")); Hit && *Hit)
            UGameplayStatics::PlaySound2D(this, *Hit, .95f, .42f);
    UGameplayStatics::SetGlobalPitchModulation(GetWorld(), S.Dilation < 1.f ? .55f : 1.f, .15f);
}

void ACampusGameMode::StageEvent(uint8 Event, const FVector& P)
{
    auto Enlist = [&](const FVector& At, EZombieKind Kind, EStrain Strain) -> ACampusZombie*
    {
        const int32 Before = Zombies.Num();
        SpawnZombie(At, Kind, Strain);
        if (Zombies.Num() == Before || !IsValid(Zombies.Last())) return nullptr;
        ACampusZombie* Z = Zombies.Last();
        Z->SetActorRotation(FRotator(0, (P - At).Rotation().Yaw, 0));
        CineCast.Add(Z);
        if (ToSpawn > 0) --ToSpawn;   // staged infected are part of this wave
        return Z;
    };
    switch (Event)
    {
    case EvDrifter: Enlist({-600, -1400, 100}, EZombieKind::Walker, EStrain::Drifter); break;
    case EvCrawler: Enlist({-2300, 450, 100}, EZombieKind::Crawler, EStrain::Drifter); break;
    case EvRunners:
        for (int32 I = 0; I < 2; ++I)
            Enlist({-9500.f + I * 260.f, -500.f + I * 500.f, 100.f}, EZombieKind::Runner, I % 2 ? EStrain::Hunter : EStrain::Stalker);
        break;
    case EvScreamer:
        if (ACampusZombie* Z = Enlist({2060, 120, 100}, EZombieKind::Walker, EStrain::Screamer))
        {
            Z->SetActorRotation(FRotator(0, 180, 0));
            Z->Alert(true);
        }
        // Black shapes on the lawn between the lens and the fires: the ones who heard it.
        for (const FVector& At : {FVector(-1750, -640, 100), FVector(-1400, 160, 100), FVector(-1050, -1050, 100)})
            if (ToSpawn > 0) Enlist(At, EZombieKind::Walker, EStrain::Drifter);
        break;
    case EvBrute: Enlist({-1200, 250, 100}, EZombieKind::Walker, EStrain::Brute); break;
    case EvHorde:
    {
        Enlist({-1200, 900, 100}, EZombieKind::Runner, EStrain::Hunter);
        Enlist({-400, -300, 100}, EZombieKind::Crawler, EStrain::Drifter);
        Enlist({800, -1100, 100}, EZombieKind::Walker, EStrain::Brute);
        for (const FVector& At : {FVector(-900, 420, 100), FVector(-1500, -260, 100), FVector(-300, 1250, 100), FVector(100, -640, 100)})
            Enlist(At, EZombieKind::Walker, EStrain::Drifter);
        break;
    }
    case EvFaithful:
    {
        // The dead on the lawn, all turned to it. The nearest stand either side of the lens.
        const FVector2D At[] = {{-2250,-330},{-2120,210},{-1700,-90},{-1480,430},{-1390,-560},{-960,130},{-820,-300},{-640,690},
            {-520,-820},{-90,330},{60,-420},{420,560},{560,-90},{900,-620},{1010,240},{1240,-250}};
        for (const FVector2D& G : At)
            if (ACampusZombie* Z = Enlist({G.X, G.Y, 110}, EZombieKind::Walker, EStrain::Drifter))
            {
                Z->SetActorRotation(FRotator(0, (FVector(6500,0,0)-Z->GetActorLocation()).Rotation().Yaw + Rand.FRandRange(-9.f,9.f), 0));
                Z->MakeLurker();
            }
        break;
    }
    case EvStorm: if (Weather) Weather->Storm = .95f; break;
    case EvClearSky: if (Weather) Weather->Storm = .22f; break;
    default: break;
    }
}

void ACampusGameMode::TickCinematic(float RealDt)
{
    if (!InCinematic())
    {
        CineBars = FMath::Max(0.f, CineBars - RealDt * 2.5f);
        return;
    }
    CineBars = FMath::Min(1.f, CineBars + RealDt * 2.5f);
    if (!CineShots.IsValidIndex(CineShot) || !IsValid(CineCamera))
    {
        EndCinematic(true);
        return;
    }
    if (!bCineFrozen) CineTime += RealDt;
    if (bGridPending && CineTime >= .85f)
    {
        SwitchGrid(true);
        bGridPending=false;
        if (auto* Hit=Effects.FindRef(TEXT("Impact"))) UGameplayStatics::PlaySound2D(this,Hit,.7f,.63f);
    }
    // Place the new camera on the same frame as the cut, retaining fractional frame time.
    while (CineTime >= CineShots[CineShot].Duration)
    {
        const float Extra = CineTime - CineShots[CineShot].Duration;
        if (CineShot + 1 >= CineShots.Num()) { EndCinematic(true); return; }
        BeginShot(CineShot + 1);
        CineTime = Extra;
    }
    FCineShot& S = CineShots[CineShot];
    const float U = bCineFrozen ? .5f : CineTime / S.Duration;
    if (S.bDogs)
    {
        for (auto* Dog : Dogs) if (IsValid(Dog)) Dog->TakePosition(CineTime,RealDt);
        if (CineTime>=1.85f && CineTime-RealDt<1.85f)
            if (auto* Hit=Effects.FindRef(TEXT("Impact"))) UGameplayStatics::PlaySound2D(this,Hit,1.1f,.38f);
        if (RealDt>0 && FParse::Param(FCommandLine::Get(),TEXT("DogReel")))
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("DogReel/Pair_%06d.png"),FMath::RoundToInt(CineTime*1000)),false,false);
    }
    const float E = Run==ERun::Story ? FMath::Lerp(U,Ease(U),.45f) : Ease(U);
    if (Cine==ECine::Inbound) PoseAircraft(Rescue + S.Duration - CineTime);
    if (Cine==ECine::Departure)
    {
        Flyout = CineTime + (CineShot ? CineShots[0].Duration : 0.f);
        PoseAircraft(0, Flyout);
    }
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), S.Dilation);

    FVector Aim = FMath::Lerp(S.LookFrom, S.LookTo, E);
    if (S.Track.IsValid())
    {
        const ACampusZombie* Z = Cast<ACampusZombie>(S.Track.Get());
        // A ragdoll is framed on its chest (the head may be gone); a living infected on its head.
        Aim = (Z ? (Z->IsAlive() ? Z->HeadLocation() : Z->GetMesh()->GetBoneLocation(TEXT("Spine1")))
                 : S.Track->GetActorLocation()) + S.TrackOffset;
    }
    FVector Pos;
    if (S.bOrbit)
    {
        const float A = FMath::DegreesToRadians(FMath::Lerp(S.AngleFrom, S.AngleTo, E));
        const FVector Center = S.Track.IsValid() ? Aim : S.LookFrom;
        Pos = Center + FVector(FMath::Cos(A) * S.Radius, FMath::Sin(A) * S.Radius, S.Height);
    }
    else Pos = FMath::Lerp(S.From, S.To, E) + S.Arc * (4*E*(1-E));

    // Optional square stills from the command shot, one portrait per dog.
    const bool Portrait=S.bDogs && FParse::Param(FCommandLine::Get(),TEXT("DogPortraits"));
    if (Portrait)
    {
        CineBars=0;
        const bool Husky=CineTime>=3.25f;
        const auto* Player=UGameplayStatics::GetPlayerPawn(this,0);
        const FVector Forward=Player->GetActorForwardVector();
        const FVector Side=Player->GetActorRightVector()*(Husky ? 1 : -1);
        Pos=Player->GetActorLocation()-FVector(0,0,36)-Side*10;
        Aim=Player->GetActorLocation()+Forward*175+Side*29-FVector(0,0,Husky ? 33 : 23);
        const float Capture=Husky ? 4.23f : 3.04f;
        if (CineTime>=Capture && CineTime-RealDt<Capture)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(Husky ? TEXT("Husky.png") : TEXT("Shepherd.png")),false,false);
    }

    // Operator drift: slow, low-amplitude noise so locked-off shots still breathe.
    FRotator Rot = (Aim - Pos).Rotation();
    const float T = GetWorld()->GetRealTimeSeconds();
    Rot.Pitch += FMath::PerlinNoise1D(T * .7f) * S.Shake;
    Rot.Yaw += FMath::PerlinNoise1D(T * .6f + 17.f) * S.Shake;
    Rot.Roll = FMath::PerlinNoise1D(T * .5f + 31.f) * S.Shake * .5f;
    CineCamera->SetActorLocationAndRotation(Pos, Rot);

    UCameraComponent* Cam = CineCamera->GetCameraComponent();
    Cam->SetFieldOfView(Portrait ? 43.f : FMath::Lerp(S.FovFrom, S.FovTo, E));
    FPostProcessSettings& PP = Cam->PostProcessSettings;
    float Focus = FVector::Dist(Pos, Aim);
    if (Portrait) Focus-=12.f;
    if (S.bPullFocus)
    {
        // Pull in diopters, like turning a lens barrel from the foreground mark to infinity.
        const float Near = FMath::Max(20.f, float(FVector::DotProduct(S.NearFocus-Pos,Rot.Vector())));
        Focus = 1.f/FMath::Lerp(1.f/Near,1.f/FMath::Max(20.f,Focus),FMath::SmoothStep(.14f,.57f,U));
    }
    PP.bOverride_DepthOfFieldFocalDistance = true;  PP.DepthOfFieldFocalDistance = FMath::Max(20.f, Focus);
    PP.bOverride_DepthOfFieldFstop = true;          PP.DepthOfFieldFstop = Portrait ? 8.f : S.FStop;
    PP.bOverride_DepthOfFieldSensorWidth = true;    PP.DepthOfFieldSensorWidth = 36.f;
    PP.bOverride_VignetteIntensity = true;          PP.VignetteIntensity = .38f;
    PP.bOverride_FilmGrainIntensity = true;         PP.FilmGrainIntensity = .075f;
    PP.bOverride_MotionBlurAmount = true;           PP.MotionBlurAmount = .32f;
    PP.bOverride_MotionBlurMax = true;              PP.MotionBlurMax = 3.f;
    PP.bOverride_ColorGainShadows = true;           PP.ColorGainShadows = FVector4(.94f,.99f,1.055f,1.f);
    PP.bOverride_ColorGainHighlights = true;        PP.ColorGainHighlights = FVector4(1.04f,1.f,.94f,1.f);
    PP.bOverride_AutoExposureBias = S.Stops != 0;
    if (S.Stops != 0) PP.AutoExposureBias = S.Stops + (Weather && Weather->Post ? Weather->Post->Settings.AutoExposureBias : 0.f);
    Cam->PostProcessBlendWeight = 1.f;

    Black = S.bBlack ? 1.f : FMath::Max(S.FadeIn > 0 ? 1 - CineTime / S.FadeIn : 0.f, S.FadeOut > 0 ? 1 - (S.Duration - CineTime) / S.FadeOut : 0.f);
    Black = FMath::Clamp(Black, 0.f, 1.f);
    CineTitleAlpha = S.Title.IsEmpty() ? 0.f : bCineFrozen ? 1.f
        : FMath::Clamp(FMath::Min(CineTime - .25f, S.Duration - CineTime) / .45f, 0.f, 1.f);

    if (RealDt>0 && Run==ERun::Story && FParse::Param(FCommandLine::Get(),TEXT("VerifyExpedition")))
    {
        auto* PC=GetWorld()->GetFirstPlayerController();
        if (!PC || PC->GetViewTarget()!=CineCamera || !PC->IsMoveInputIgnored() || !PC->IsLookInputIgnored()
            || Pos.ContainsNaN() || !FMath::IsFinite(Focus) || (Cine==ECine::Inbound && Rescue!=38.f))
            bCheckPassed=false;
        if (FParse::Param(FCommandLine::Get(),TEXT("SkipStoryChecks")) && CineTime>.3f) { SkipCinematic(); return; }
        if (FParse::Param(FCommandLine::Get(),TEXT("StoryReel")))
        {
            const FString File = FString::Printf(TEXT("StoryReel/Shot_%d_%d_%06d.png"),int32(Cine),CineShot,FMath::RoundToInt(CineTime*1000));
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/File,false,false);
        }
        else if (U>=.5f && CineTime-RealDt<S.Duration*.5f && FParse::Param(FCommandLine::Get(),TEXT("StoryFrames")))
        {
            FString File = FString::Printf(TEXT("Story_%d_%d.png"),int32(Cine),CineShot);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/File,false,false);
        }
    }
}

void ACampusGameMode::SkipCinematic()
{
    if (!InCinematic()) return;
    if (Hero::bDayOne || Cine>=ECine::MemOpen) { CutVoice(); EndCinematic(true); return; }
    if (Cine==ECine::Departure || Cine==ECine::Light)
    {
        // Leave the same river vista under the result screen even when skipped on the pad.
        BeginShot(CineShots.Num()-1);
        CineTime=CineShots.Last().Duration-.001f;
        TickCinematic(0);
    }
    // Staging that the skipped shots would have done still happens (weather, the wave's first infected).
    auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    for (int32 I = CineShot + 1; I < CineShots.Num(); ++I)
        StageEvent(CineShots[I].Event, Player ? Player->GetActorLocation() : FVector::ZeroVector);
    EndCinematic(true);
}

void ACampusGameMode::EndCinematic(bool bRestoreView)
{
    if (auto* Lead = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) Lead->Flashlight->SetHiddenInGame(false);
    if (DogFill) DogFill->SetVisibility(false);
    if (bGridPending) { SwitchGrid(true); bGridPending=false; }
    if (Cine==ECine::Inbound) PoseAircraft(Rescue);
    const bool bFinal = Cine==ECine::Departure || Cine==ECine::Light || Cine==ECine::DayCards || Cine==ECine::EndStay || Cine==ECine::EndGo;
    const ECine Was = Cine;
    Black = 0;
    Cine = ECine::None;
    CineShot = -1;
    CineTitleAlpha = 0;
    bCineFrozen = false;
    CineCast.Reset();
    CineGrace = 1.5f;   // a beat to take in the scene before anything can strike
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
    UGameplayStatics::SetGlobalPitchModulation(GetWorld(), 1.f, .3f);
    HitStopUntil = 0;
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (auto* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr)
    {
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        if (bRestoreView && !bFinal)
        {
            PC->SetViewTarget(Player);
            if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        }
    }
    if (!bRestoreView) return;
    if (Was == ECine::Light || Was >= ECine::MemOpen) MemCineOver(Was);
    else if (Hero::bDayOne && Was >= ECine::DayOpen) DayCineOver(Was);
}

// ------------------------------------------------------------------ automated check
// -VerifyCinematics: plays all 13 sequences (start and clear for waves 1-6, then victory), checks that
// each takes the camera, locks input and protects the player, then that skipping or finishing restores
// the player view, input and normal time. Wave 1's start runs to completion unskipped.
void ACampusGameMode::VerifyCinematics(float RealDt)
{
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
    if (!Player || !PC) return;
    Player->bGodMode = true;
    auto Fail = [&](const TCHAR* Why)
    {
        UE_LOG(LogTemp, Error, TEXT("Cinematic check FAILED at step %d: %s"), CineCheck, Why);
        bCheckPassed = false;
    };
    constexpr int32 Sequences = 13;
    const int32 Index = CineCheck / 3, Step = CineCheck % 3;
    if (Index >= Sequences)
    {
        if (CineCheck == Sequences * 3)
        {
            UE_LOG(LogTemp, Display, TEXT("Cinematic checks %s"), bCheckPassed ? TEXT("PASSED") : TEXT("FAILED"));
            ++CineCheck;
            FPlatformMisc::RequestExit(false);
        }
        return;
    }
    CineCheckTime += RealDt;
    const ECine Type = Index < 6 ? ECine::WaveStart : Index < 12 ? ECine::WaveClear : ECine::Victory;
    switch (Step)
    {
    case 0:   // start the sequence
    {
        Wave = Index < 6 ? Index + 1 : Index < 12 ? Index - 5 : FinalWave;
        ToSpawn = 20;
        if (Type == ECine::WaveClear)
        {
            // A kill in front of the player for the slow-motion opener.
            SpawnZombie(Player->GetActorLocation() + Player->GetActorForwardVector() * 400 + FVector(0, 0, 40), EZombieKind::Walker);
            if (Zombies.Num() && IsValid(Zombies.Last()))
                Zombies.Last()->TakeHit(500, Player->GetActorLocation(), Zombies.Last()->HeadLocation(), true, true, false);
        }
        if (Index == 0)
        {
            // An infected right beside the player when the opener starts: it must hold still throughout.
            SpawnZombie(Player->GetActorLocation() + Player->GetActorRightVector() * 260 + FVector(0, 0, 40), EZombieKind::Runner);
            CineWatcher = Zombies.Num() ? Zombies.Last() : nullptr;
        }
        PlayCinematic(Type);
        if (CineWatcher.IsValid()) CineWatchFrom = CineWatcher->GetActorLocation();
        if (!InCinematic()) Fail(TEXT("sequence did not start"));
        CineCheckTime = 0;
        ++CineCheck;
        break;
    }
    case 1:   // mid-sequence state
        if (CineCheckTime < (Index == 0 ? 2.f : .6f)) break;
        if (!InCinematic()) Fail(TEXT("sequence ended early"));
        else
        {
            if (PC->GetViewTarget() != CineCamera) Fail(TEXT("camera not taken"));
            if (!PC->IsMoveInputIgnored() || !PC->IsLookInputIgnored()) Fail(TEXT("input not locked"));
            if (Player->CanAct()) Fail(TEXT("player can act during a cinematic"));
            if (Index == 0 && CineWatcher.IsValid())
            {
                const float Moved = float(FVector::Dist2D(CineWatchFrom, CineWatcher->GetActorLocation()));
                UE_LOG(LogTemp, Display, TEXT("Cinematic hold: off-camera infected moved %.1f cm"), Moved);
                if (Moved > 25.f) Fail(TEXT("gameplay kept running: an infected moved during the cinematic"));
                if (AttacksAllowed()) Fail(TEXT("attacks allowed during a cinematic"));
                CineWatcher->Destroy();
            }
            if (CineCamera->GetActorLocation().ContainsNaN() || CineCamera->GetActorLocation().Size() > 5e6) Fail(TEXT("camera out of the world"));
        }
        if (Index != 0) SkipCinematic();   // wave 1's opener plays to the end
        CineCheckTime = 0;
        ++CineCheck;
        break;
    default:  // restored state
        if (InCinematic() && CineCheckTime < 20.f) break;   // natural end for the unskipped run
        if (CineCheckTime < .9f) break;                     // let the view blend back
        if (InCinematic()) Fail(TEXT("sequence never ended"));
        if (PC->GetViewTarget() != Player) Fail(TEXT("view not returned to the player"));
        if (PC->IsMoveInputIgnored() || PC->IsLookInputIgnored()) Fail(TEXT("input still locked"));
        if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(GetWorld()), 1.f)) Fail(TEXT("time dilation not restored"));
        UE_LOG(LogTemp, Display, TEXT("Cinematic %d/%d ok"), Index + 1, Sequences);
        CineCheckTime = 0;
        ++CineCheck;
        break;
    }
}
