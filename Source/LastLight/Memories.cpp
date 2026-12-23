// The last of the story (Docs/Story.md, 10, 12 and 13): Walter's last night, the bus that was never coming, first light, and
// the four ways it can end. The two memories are played as Walter: nothing to fight with, and nothing that can be won.
#include "CampusGame.h"
#include "CharlesWeather.h"
#include "FieldAudio.h"
#include "FieldDog.h"
#include "HeroScene.h"
#include "People.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWave.h"

namespace
{
    enum : uint8 { MvNone = 100, MvLamp = 140, MvLights, MvFail, MvKnock, MvStatic, MvHush, MvLift };
    const FVector Generator(300, -190, 90), Landing(-2600, 0, 190), DomeFace(6500, 0, 1500), CoatSpot(-4390, 900, 0);
    const FName Click(TEXT("Key"));

    USoundWave* Clip(FName Name)
    {
        const FString N = Name.ToString();
        return LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/Audio/Story/%s.%s"), *N, *N), nullptr, LOAD_Quiet | LOAD_NoWarn);
    }
    float Length(FName Name) { const auto* W = Clip(Name); return W ? W->GetDuration() : 2.f; }
}

// What the next world needs to know about this one.
void ACampusGameMode::TravelOn(const TCHAR* Where)
{
    if (bTravelling) return;
    bTravelling = true;
    Black = 1;
    const auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1);
    UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true, FString::Printf(TEXT("game=/Script/LastLight.CampusGameMode?%s?Run=0?Helped=%d?Kills=%d"), Where, int32(bSaved), Player ? Player->Kills : 0));
}

void ACampusGameMode::TakeCarried(AStudentCharacter* Player)
{
    bSaved = FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString, TEXT("Helped"))) != 0;
    if (Player) Player->Kills = FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString, TEXT("Kills")));
}

const TCHAR* ACampusGameMode::DayName() const
{
    return Mem == EMem::LastNight ? TEXT("DAY 41") : Mem == EMem::Bus ? TEXT("DAY 3") : Mem == EMem::First ? TEXT("DAY 45") : Day != EDay::Off ? TEXT("DAY ONE") : TEXT("DAY 44");
}

// The infected in front of a steady light: faces up, backs to you.
void ACampusGameMode::GatherFaithful(int32 Count, float FromX, float ToX)
{
    for (auto* Z : Zombies) if (IsValid(Z)) Z->Destroy();
    Zombies.Empty();
    Watcher.Reset();
    FRandomStream R(41);
    TArray<FVector2D> Taken;
    for (int32 Try = 0; Try < 900 && Taken.Num() < Count; ++Try)
    {
        const FVector2D G(R.FRandRange(FromX, ToX), R.FRandRange(-980.f, 980.f));
        if (FMath::Abs(G.Y) < 175 || FVector2D::Distance(G, FVector2D(300, 0)) < 470) continue;          // a way through, and room at the generator
        if (Mem == EMem::First && (FVector2D::Distance(G, FVector2D(Landing)) < 1150 || FVector2D::Distance(G, FVector2D(CoatSpot)) < 420)) continue;
        bool bClose = false;
        for (const FVector2D& T : Taken) bClose |= FVector2D::Distance(G, T) < 190;
        FHitResult Floor;
        const FVector At(G.X, G.Y, 0);
        if (bClose || !GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 230), At - FVector(0, 0, 160), ECC_Pawn) || Floor.ImpactPoint.Z > 25 || Floor.ImpactNormal.Z < .9
            || GetWorld()->OverlapBlockingTestByChannel(Floor.ImpactPoint + FVector(0, 0, 106), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40, 94))) continue;
        Taken.Add(G);
        Vigil(Floor.ImpactPoint, R.FRandRange(-10.f, 10.f), NAME_None);
    }
}

ACampusZombie* ACampusGameMode::Vigil(const FVector& Ground, float Askew, FName Likeness)
{
    const int32 Before = Zombies.Num();
    SpawnZombie(Ground + FVector(0, 0, 100), EZombieKind::Walker, EStrain::Drifter);
    if (Zombies.Num() == Before || !IsValid(Zombies.Last())) return nullptr;
    auto* Z = Zombies.Last();
    if (!Likeness.IsNone())
    {
        Z->Likeness = Likeness;
        for (const FPersonSpec& Who : Hero::DayCast())
            if (Likeness == Who.Name) { Z->OwnTop = Who.Wear.Top; Z->OwnLegs = Who.Wear.Legs; Z->OwnShoes = Who.Wear.Shoes; Z->OwnPattern = Who.Wear.Pattern; Z->OwnPrint = Who.Wear.Print; }
    }
    Z->MakeLurker();
    Z->bFaithful = true;
    Z->SetActorRotation(FRotator(0, (DomeFace - Z->GetActorLocation()).Rotation().Yaw + Askew, 0));
    return Z;
}

// ------------------------------------------------------------------ 10. the last night
void ACampusGameMode::BeginLastNight(AStudentCharacter* Player)
{
    bRemembered = true;
    Mem = EMem::LastNight;
    MemStep = 0;
    MemAge = 0;
    CutVoice();
    RecapTime = 0;
    TorchFail = 0;
    Player->TorchPower = 1;
    MemBack = FTransform(Player->GetControlRotation(), Player->GetActorLocation());
    MemHealth = Player->Health;
    MemSick = Player->Infection;
    GatherFaithful(24, -3500, 900);
    // The man at the generator is still on his feet tonight.
    for (auto* A : StorySet) if (auto* Man = Cast<ACampusZombie>(A)) Man->SetActorHiddenInGame(true);
    Player->Health = 100;
    Player->Infection = Player->Held = 0;
    Player->Flashlight->SetVisibility(false);
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->SetActorLocationAndRotation({-4700, 0, 100}, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    if (Player->GetController()) Player->GetController()->SetControlRotation(FRotator(4, 0, 0));
    PowerDome(1);
    if (EngineLoop) EngineLoop->Stop();
    if (auto* W = Clip(TEXT("Generator"))) EngineLoop = UGameplayStatics::SpawnSoundAtLocation(this, W, {300, 0, 80}, FRotator::ZeroRotator, .6f, .8f, 0, Falloff);
    PlayCinematic(ECine::MemOpen);
}

void ACampusGameMode::WakeFaithful(ACampusZombie* Z, bool bShriek)
{
    if (!IsValid(Z) || !Z->IsAlive() || !Z->bFaithful) return;
    Z->bFaithful = Z->bWatcher = false;
    Z->Alert(bShriek);
}

ACampusZombie* ACampusGameMode::NearestFaithful(const FVector& P, float Within) const
{
    ACampusZombie* Best = nullptr;
    for (auto* Z : Zombies)
        if (IsValid(Z) && Z->IsAlive() && Z->bFaithful)
            if (const float D = FVector::Dist2D(Z->GetActorLocation(), P); D < Within) { Within = D; Best = Z; }
    return Best;
}

// ------------------------------------------------------------------ 12. the bus
void ACampusGameMode::OpenBus()
{
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    TakeCarried(Player);
    DayEvent(DayBusEvent);
    Day = EDay::Shut;
    Mem = EMem::Bus;
    MemStep = 0;
    MemAge = 0;
    AActor* Me = Somebody(TEXT("Walter"));
    BusStop = Me ? Me->GetActorLocation() : FVector(-15060, 522, 0);
    if (Me) Me->SetActorHiddenInGame(true);
    if (Player)
    {
        Player->SetActorLocationAndRotation(BusStop + FVector(0, 0, 96), FRotator(0, 90, 0), false, nullptr, ETeleportType::TeleportPhysics);
        if (Player->GetController()) Player->GetController()->SetControlRotation(FRotator(-2, 84, 0));
    }
    PlayCinematic(ECine::MemOpen);
}

// ------------------------------------------------------------------ 13. first light
void ACampusGameMode::BeginFirst(AStudentCharacter* Player)
{
    TakeCarried(Player);
    Mem = EMem::First;
    MemStep = 0;
    MemAge = 0;
    MemAir = MemFlight = 0;
    WakeTimer = 0;
    bWarned = false;
    if (EngineLoop) { EngineLoop->Stop(); EngineLoop = nullptr; }
    if (Aircraft) { Aircraft->Destroy(); Aircraft = nullptr; }
    if (Blades) { Blades->Destroy(); Blades = nullptr; }
    for (auto* A : Crossing) if (IsValid(A)) A->Destroy();
    Crossing.Reset();
    CutVoice();
    Stage = ChDome;
    bRemembered = true;
    SwitchGrid(true);
    if (Weather)
    {
        Weather->DayNow = .015f;
        Weather->DayTarget = .3f;
        Weather->Storm = Weather->StormTarget = .06f;
    }
    TrailerWindowScale = .05f;
    PowerDome(1);
    if (!Desk) BuildDesk();
    GatherFaithful(23, -7600, 900);
    FHitResult Floor;
    if (GetWorld()->LineTraceSingleByObjectType(Floor, CoatSpot + FVector(0, 0, 150), CoatSpot - FVector(0, 0, 150), FCollisionObjectQueryParams(ECC_WorldStatic)))
        Vigil(Floor.ImpactPoint, 0, TEXT("Aera"));
    if (auto* W = Clip(TEXT("Generator"))) EngineLoop = UGameplayStatics::SpawnSoundAtLocation(this, W, {300, 0, 80}, FRotator::ZeroRotator, .6f, .82f, 0, Falloff);
    if (Player)
    {
        for (EWeapon W : {EWeapon::Pistol, EWeapon::Rifle}) Player->Give(W);
        Player->Ammo = 60;
        Player->Health = 100;
        Player->Infection = Player->Held = 0;
        Player->Energy = 100;
        Player->GetCharacterMovement()->StopMovementImmediately();
        Player->Flashlight->SetVisibility(false);
        Player->SetActorLocationAndRotation({-9300, 760, 100}, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
        if (Player->GetController()) Player->GetController()->SetControlRotation(FRotator(3, -5, 0));
    }
    BannerTime = ToastTime = 0;
    PlayCinematic(ECine::MemOpen);
}

// Where he sat: a table under the portico, a microphone, and forty-one strokes in chalk.
void ACampusGameMode::BuildDesk()
{
    UWorld* W = GetWorld();
    FHitResult Hit;
    DeskAt = {2570, 360, 0};      // behind the columns, looking out between two of them
    if (W->LineTraceSingleByObjectType(Hit, DeskAt + FVector(0, 0, 260), DeskAt - FVector(0, 0, 200), FCollisionObjectQueryParams(ECC_WorldStatic))) DeskAt.Z = Hit.ImpactPoint.Z;
    Desk = Hero::NewActor(W, DeskAt);
    StorySet.Add(Desk);
    Hero::FMeshData Top, Leg, Steel, Black_, Slate, Frame, Chalk, Page, Seat, Lamp;
    Top.Box({0, 0, 74}, {38, 78, 2});
    for (int X : {-1, 1}) for (int Y : {-1, 1}) Leg.Box({X * 33., Y * 72., 36}, {2.4, 2.4, 36});
    Leg.Box({0, 0, 66}, {33, 72, 5});
    // The microphone: a weighted foot, a bent stem, a round basket with a band about it.
    const FVector2D Foot[] = {{0, 0}, {8.5, 0}, {9, 1}, {8, 2.6}, {2, 3.4}, {0, 3.4}};
    Black_.Lathe({6, 0, 76}, Foot, 40);
    FVector Bend(6, 0, 79);
    for (int K = 1; K <= 10; ++K)
    {
        const double T = K / 10.;
        const FVector To(6 + 15 * T * T, 0, 79 + 25 * T);
        Black_.Tube(Bend, To, .85f, .85f, 14, false);
        Bend = To;
    }
    const FVector2D Head[] = {{0, 0}, {2.4, .4}, {3.6, 2}, {4.2, 5}, {4.2, 8}, {3.6, 11}, {2.2, 12.6}, {0, 13}};
    Steel.Lathe({22, 0, 102}, Head, 36);
    const FVector2D Band[] = {{4.4, 0}, {4.6, .3}, {4.6, 1.5}, {4.4, 1.8}};
    Black_.Lathe({22, 0, 107}, Band, 36);
    // The set it runs into, with its dial still lit, and a horn's worth of cable.
    Steel.Box({-4, 46, 88}, {16, 22, 12});
    for (int K = 0; K < 3; ++K) Black_.Tube({12, 34. + K * 12, 86}, {15.5, 34. + K * 12, 86}, 3.2f, 2.9f, 24, true);
    Lamp.Box({12.2, 46, 95}, {.3, 13, 2.2});
    FVector Cord(-20, 46, 78);
    for (int K = 1; K <= 14; ++K)
    {
        const double T = K / 14.;
        const FVector To(-20 - 46 * T, 46 + 130 * T + 14 * FMath::Sin(T * 9), FMath::Max(1., 78 - 170 * T));
        Black_.Tube(Cord, To, .9f, .9f, 8, false);
        Cord = To;
    }
    // One page, read every ten minutes until there was nobody left to read it to.
    Page.Box({14, -34, 76.3}, {14, 10, .15});
    // His chair, pushed back.
    Seat.Box({78, 6, 46}, {21, 21, 2.2});
    Seat.Box({98, 6, 74}, {1.8, 20, 13});
    for (int X : {-1, 1}) for (int Y : {-1, 1}) Leg.Tube({78 + X * 18., 6 + Y * 18., 0}, {78 + X * 18., 6 + Y * 18., X > 0 ? 88. : 44.}, 1.4f, 1.4f, 12, true);
    // The count, on a board out of a classroom.
    Frame.Box({8, 176, 104}, {3, 72, 62});
    Slate.Box({4.6, 176, 104}, {1, 67, 57});
    FRandomStream R(41);
    for (int K = 0; K < 41; ++K)
    {
        const int Set = K / 5, In = K % 5;
        const double Y = 176 + 48 - (Set % 3) * 44, Z = 142 - (Set / 3) * 36;
        const auto Jog = [&] { return double(R.FRandRange(-1.2f, 1.2f)); };
        if (In < 4) Chalk.Tube({3.4, Y - In * 6. + Jog(), Z + 11 + Jog()}, {3.4, Y - In * 6. + Jog(), Z - 11 + Jog()}, .62f, .5f, 6, true);
        else Chalk.Tube({3.2, Y + 5, Z - 8 + Jog()}, {3.2, Y - 24, Z + 8 + Jog()}, .62f, .5f, 6, true);
    }
    Hero::Emit(Desk, Top, Hero::Paint(Desk, {.13f, .07f, .035f}, 0, .5f), true);
    Hero::Emit(Desk, Leg, Hero::Paint(Desk, {.06f, .065f, .07f}, .7f, .45f), false);
    Hero::Emit(Desk, Steel, Hero::Paint(Desk, {.36f, .37f, .36f}, .9f, .34f), false);
    Hero::Emit(Desk, Black_, Hero::Paint(Desk, {.018f, .018f, .02f}, .3f, .42f), false);
    Hero::Emit(Desk, Frame, Hero::Paint(Desk, {.2f, .12f, .06f}, 0, .6f), true);
    Hero::Emit(Desk, Slate, Hero::Paint(Desk, {.012f, .02f, .017f}, 0, .85f), false);
    Hero::Emit(Desk, Chalk, Hero::Paint(Desk, {.68f, .67f, .62f}, 0, .95f), false);
    Hero::Emit(Desk, Page, Hero::Paint(Desk, {.6f, .57f, .48f}, 0, .9f), false);
    Hero::Emit(Desk, Seat, Hero::Paint(Desk, {.1f, .03f, .02f}, 0, .6f), false);
    auto* Dial = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), Desk);
    Dial->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, .55f, .2f));
    Dial->SetScalarParameterValue(TEXT("Intensity"), 7);
    Hero::Emit(Desk, Lamp, Dial, false);
    Hero::Sign(Desk, {13, -34, 76.6}, 0, TEXT(" "), 1);
    auto* Glow = NewObject<UPointLightComponent>(Desk);
    Glow->SetupAttachment(Desk->GetRootComponent());
    Glow->SetRelativeLocation({34, 40, 122});
    Glow->SetIntensityUnits(ELightUnits::Candelas);
    Glow->SetIntensity(5);
    Glow->SetAttenuationRadius(430);
    Glow->SetLightColor({1, .62f, .3f});
    Glow->SetCastShadows(false);
    Glow->RegisterComponent();
    MicAt = DeskAt + FVector(62, 0, 96);
}

// ------------------------------------------------------------------ what there is to do
FVector ACampusGameMode::MemGuide(const FVector& P) const
{
    if (Mem == EMem::LastNight)
    {
        if (MemStep == 2 && bDogsSent)
            for (auto* D : Dogs) if (IsValid(D) && D->IsHusky()) return D->GetActorLocation() + FVector(0, 0, 60);        // turn round and see them off
        return Generator;
    }
    if (Mem == EMem::Bus) return MemStep < 2 ? BusStop + FVector(0, 0, 90) : P.Y < 1450 ? FVector(-14350, 1650, 90) : FVector(-10800, 1680, 90);
    static const bool bGo = [] { FString E; FParse::Value(FCommandLine::Get(), TEXT("Ending="), E); return E == TEXT("go"); }();
    if (bGo && MemStep >= 2) return Landing + FVector(0, 260, -100);
    // Past the tree, as on the first day, and up the steps between them.
    if (P.X < -4900) return {-4650, 560, 90};
    if (P.X < -3700) return {-3500, -330, 90};
    if (P.X < -250) return {60, -250, 90};
    if (P.X < 1500) return {1900, -60, 110};
    if (P.X < 2520 && P.Y < 200) return {2650, 130, 110};
    return MicAt;
}

bool ACampusGameMode::AtMemory(const FVector& P) const
{
    if (InCinematic()) return false;
    if (Mem == EMem::LastNight) return MemStep < 2 && FVector::Dist2D(P, Generator) < 300;
    if (Mem == EMem::Bus) return MemStep == 1;
    return Mem == EMem::First && (AtMicrophone(P) || (MemStep >= 3 && FVector::Dist2D(P, Landing) < 420));
}
bool ACampusGameMode::AtMicrophone(const FVector& P) const { return MemStep >= 3 && FVector::Dist2D(P, MicAt) < 170 && FMath::Abs(P.Z - MicAt.Z) < 130; }

const TCHAR* ACampusGameMode::MemOrder() const
{
    if (Mem == EMem::LastNight) return MemStep < 2 ? TEXT("Go to the generator") : MemStep == 2 ? TEXT("Watch them go") : TEXT("Stay with the light");
    if (Mem == EMem::Bus) return MemStep < 1 ? TEXT("Wait for the bus") : TEXT("Follow the dogs");
    return MemStep < 3 ? TEXT("Walk to the microphone. Do not run.") : TEXT("The microphone, or the helicopter");
}

const TCHAR* ACampusGameMode::MemPrompt() const
{
    if (Mem == EMem::LastNight) return MemStep ? TEXT("HOLD E    TELL THEM AGAIN") : TEXT("HOLD E    LET THE DOGS GO");
    if (Mem == EMem::Bus) return TEXT("HOLD E    LET THE DOGS LEAD");
    const auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    return Player && AtMicrophone(Player->GetActorLocation()) ? TEXT("HOLD E    SIT DOWN, AND STAY") : TEXT("HOLD E    CLIMB IN, AND LEAVE");
}

void ACampusGameMode::TickMemory(float Dt, AStudentCharacter* Player)
{
    if (!Player) return;
    if (InCinematic())
    {
        const float U = CineShots.IsValidIndex(CineShot) ? CineTime / CineShots[CineShot].Duration : 0;
        if (Mem == EMem::LastNight && Cine == ECine::MemClose && CineShot == 0) PowerDome(U < .45f ? (FMath::PerlinNoise1D(Elapsed * 9) > -.1f ? .07f : .02f) : 0.f);
        if (Cine == ECine::EndStay || Cine == ECine::EndGo) TickEnding(Dt, U);
        return;
    }
    if (bWon) return;
    MemAge += Dt;
    StageAge += Dt;
    RecapTime -= Dt;
    const FVector P = Player->GetActorLocation();
    if (Mem == EMem::First && Player->Health <= 0) return;
    Hold = AtMemory(P) && Player->bInteracting ? Hold + Dt : 0;
    const bool bDone = Hold >= 1.35f;
    if (bDone)
    {
        Hold = 0; Player->bInteracting = false;
    }
    auto Go = [&](int32 Step) { MemStep = Step; MemAge = StageAge = 0; };

    if (Mem == EMem::LastNight)
    {
        if (bDone && MemStep == 0)
        {
            Sound(TEXT("Supply"), P, .6f, 1.35f);
            Go(1);
            Notify(TEXT("They will not leave you."));
            for (auto* D : Dogs) if (IsValid(D)) Sound(TEXT("DogPant"), D->GetActorLocation(), .5f, D->IsHusky() ? 1.1f : .95f);
        }
        else if (bDone && MemStep == 1) { Go(2); Say(TEXT("w06"), .25f); }
        if (MemStep == 2)
        {
            // "Go on. Find somebody." They look at him, and then they go.
            if (MemAge > 2.6f && !bDogsSent)
            {
                bDogsSent = true;
                for (auto* D : Dogs)
                    if (IsValid(D))
                    {
                        const float Lane = D->IsHusky() ? 70 : -70;
                        D->SendTo({{-1200, Lane, 0}, {-5200, Lane, 0}, {-10500, Lane, 0}}, D->IsHusky() ? 560 : 610, false);
                    }
            }
            if (MemAge > 7.5f) { Go(3); bOneTurned = false; }
        }
        if (MemStep == 3)
        {
            // The can is empty. The lamps go one at a time, and there is nothing to be done about any of it.
            const float Left = FMath::Clamp(1 - MemAge / 13.f, .07f, 1.f);
            PowerDome(Left);
            if (EngineLoop) { EngineLoop->SetPitchMultiplier(.45f + .4f * Left + .1f * FMath::PerlinNoise1D(Elapsed * 7)); EngineLoop->SetVolumeMultiplier(.2f + .8f * Left); }
            if (!bOneTurned && MemAge > 4.2f)
            {
                bOneTurned = true;
                if (auto* Z = NearestFaithful(P, 5000)) { Z->bFaithful = false; Z->bWatcher = true; Sound(TEXT("Rasp"), Z->HeadLocation(), 1, .7f); }
                Score(TEXT("CueLoss"), .8f);
            }
            if (MemAge > 9.5f && MemAge - Dt <= 9.5f)
            {
                Score(TEXT("CueScare"), .9f);
                int32 K = 0;
                for (auto* Z : Zombies) if (IsValid(Z)) { Z->bFaithful = true; WakeFaithful(Z, K++ % 5 == 0); }
            }
            if (MemAge > 18 || (MemAge > 9.5f && Player->Health < 35)) PlayCinematic(ECine::MemClose);
        }
        return;
    }

    if (Mem == EMem::Bus)
    {
        auto At = [&](float T) { return MemAge > T && MemAge - Dt <= T; };
        if (MemStep == 0)
        {
            const float Heard = 1.2f + Length(TEXT("a01"));
            if (At(.4f)) Announce(TEXT("6:04 A.M."), 4);
            if (At(.8f)) Say(TEXT("a01"), .2f);
            for (int K = 0; K < 3; ++K)
                if (At(Heard * .55f + K * 3.1f))
                    for (auto* D : Dogs) if (IsValid(D) && D->IsHusky() == bool(K % 2)) Sound(TEXT("DogGrowl"), D->GetActorLocation(), .55f + .1f * K, D->IsHusky() ? 1.1f : .92f);
            if (At(Heard + 1.2f)) { Say(TEXT("c01")); Say(TEXT("c02"), .5f); }
            if (At(Heard + 6.8f)) Announce(TEXT("6:10 A.M."), 4);
            if (At(Heard + 9.2f)) { Say(TEXT("a04")); Say(TEXT("a05"), .3f); }
            if (MemAge > Heard + 11 && VoiceNow.IsNone() && !Voices.Num())
            {
                Go(1);
                for (auto* D : Dogs) if (IsValid(D)) Sound(TEXT("DogBark"), D->GetActorLocation(), .8f, D->IsHusky() ? 1.08f : .94f);
            }
        }
        else if (MemStep == 1 && bDone)
        {
            Go(2);
            for (auto* D : Dogs)
                if (IsValid(D))
                {
                    const float Lane = D->IsHusky() ? 90 : -90;
                    D->Recall(nullptr);
                    D->SendTo({{-14600, 1100 + Lane, 0}, {-13900, 1680 + Lane, 0}, {-10800, 1680 + Lane, 0}, {-5000, 1680 + Lane, 0}}, 420, true);
                }
        }
        else if (MemStep == 2)
        {
            // He does not look back. The sound tells us what comes down the drive.
            if (FVector::Dist2D(P, BusStop) > 1250)
            {
                Sound(TEXT("Cry"), BusStop + FVector(-900, 500, 80), 1, .6f);
                if (USoundBase* S = FieldAudio::Load(TEXT("Panic"))) { PanicBed = UGameplayStatics::SpawnSound2D(this, S, .75f); if (PanicBed) PanicBed->FadeIn(1.4f); }
                Go(3);
            }
        }
        else if (MemStep == 3 && MemAge > 4.6f) PlayCinematic(ECine::MemClose);
        return;
    }

    // First light. As the sky pales the lamps mean less to them, and anything quicker than a walk is worth turning round for.
    WakeTimer -= Dt;
    const bool bLoud = (Player->bTrigger && WeaponSpec(Player->Current).bRanged) || Player->GetVelocity().Size2D() > 520;
    if (bLoud && WakeTimer <= 0)
        if (auto* Z = NearestFaithful(P, Player->bTrigger ? 1500 : 850))
        {
            WakeTimer = 1.3f;
            WakeFaithful(Z, false);
            if (!bWarned) { bWarned = true; Notify(TEXT("They hear you run.")); }
        }
    if (MemStep == 0)
    {
        if (FMath::Fmod(MemAge, 7.f) < Dt) if (auto* Z = NearestFaithful(P, 1400)) Sound(TEXT("Rasp"), Z->HeadLocation(), .45f, .62f);
        if (P.X > -1500)
        {
            Go(1);
            SpawnHelicopter();
        }
    }
    if (MemStep >= 1)
    {
        // Two six, in over the river, and down on the lawn behind you.
        MemFlight += Dt;
        const float T = FMath::SmoothStep(0.f, 13.f, MemFlight);
        const FVector Air = FMath::Lerp(FMath::Lerp(FVector(-24000, -7000, 3600), FVector(-6500, -900, 1500), T), Landing, T * T) + FVector(0, 0, 5 * FMath::Sin(Elapsed * 2.6f) * (1 - T));
        FlyHelicopter(Air, FRotator(-9 * FMath::Sin(PI * T), 12, 5 * FMath::Sin(PI * T)));
        MemAir = FMath::Clamp(MemFlight / 9.f, 0.f, 1.f) * .75f;
    }
    if (MemStep == 1 && MemAge > 14)
    {
        Go(2);
        Say(TEXT("pi06"), .4f);
        Say(TEXT("x01"), 1.8f);
        Say(TEXT("x02"), .7f);
        if (bSaved) CrossLight();
    }
    // Nobody chooses before they have heard who is out there.
    if (MemStep == 2 && VoiceNow.IsNone() && !Voices.Num()) Go(3);
    if (MemStep == 3 && bDone) PlayCinematic(AtMicrophone(P) ? ECine::EndStay : ECine::EndGo);
}

// Two shapes against the landing light, one holding the other up.
void ACampusGameMode::CrossLight()
{
    int32 K = 0;
    for (const FPersonSpec& Known : Hero::DayCast())
    {
        const bool bJo = FCString::Strcmp(Known.Name, TEXT("Zuri")) == 0;
        if (!bJo && FCString::Strcmp(Known.Name, TEXT("Orlando")) != 0) continue;
        FPersonSpec Who = Known;
        Who.Ground = {-3900, bJo ? -1010. : -1075., 0};
        Who.Pose = EPose::Walk;
        Who.Look = FRotator(-8, bJo ? 20 : -14, 0);
        Who.Smile = 0;
        Who.Way.Reset();
        AActor* A = Hero::Person(GetWorld(), Who);
        if (!A) continue;
        Crossing.Add(A);
        auto* Steps = A->FindComponentByClass<UStroll>();
        if (!Steps) { Steps = NewObject<UStroll>(A); Steps->RegisterComponent(); }
        const double Side = bJo ? 34 : -34;
        Steps->Corners = {{-3350, -620 + Side, 0}, {-2640, -170 + Side, 0}};
        Steps->Next = 0;
        Steps->bOnce = true;
        Steps->Speed = 96;
        if (auto* Body = Hero::BodyOf(A)) Body->Take(EPose::Walk, 0, 96);
        ++K;
    }
    UE_LOG(LogTemp, Display, TEXT("First light: %d of 2 come out to the helicopter"), K);
}

// ------------------------------------------------------------------ shots
void ACampusGameMode::BuildMemShots(ECine Type)
{
    auto Shot = [this](FVector From, FVector To, FVector Look, float Fov, float Seconds, float Stop) -> FCineShot&
    {
        auto& S = CineShots.AddDefaulted_GetRef();
        S.From = From; S.To = To; S.LookFrom = S.LookTo = Look; S.FovFrom = S.FovTo = Fov; S.Duration = Seconds; S.FStop = Stop; S.Shake = .1f;
        return S;
    };
    auto Card = [&](const TCHAR* Title, const TCHAR* Sub, float Seconds) -> FCineShot&
    {
        auto& S = Shot({0, 0, 900}, {1, 0, 900}, {100, 0, 900}, 50, Seconds, 8);
        S.bBlack = true;
        S.Title = Title;
        S.Subtitle = Sub;
        return S;
    };
    const FVector Mic = DeskAt + FVector(22, 0, 108);
    switch (Type)
    {
    case ECine::MemOpen:
        if (Mem == EMem::LastNight)
        {
            Card(TEXT("T H E   L A S T   N I G H T"), TEXT("WALTER'S MEMORY     /     DAY 41"), 4.2f);
            auto& Backs = Shot({-3900, -60, 84}, {-3560, 0, 96}, DomeFace, 50, 6.2f, 5.6f);
            Backs.LookTo = {6500, 0, 1750};
            Backs.FadeIn = 1.4f;
        }
        else if (Mem == EMem::Bus)
        {
            Card(TEXT("T H E   B U S   S T O P"), TEXT("WALTER'S MEMORY     /     DAY 3"), 4.2f);
            auto& Line = Shot({-15420, 980, 150}, {-15400, 760, 146}, {-15060, 60, 122}, 40, 5.2f, 4);
            Line.FadeIn = 1.2f;
        }
        else
        {
            auto& Sky = Shot({-9400, -1500, 340}, {-8300, -1200, 520}, {6500, 0, 1700}, 42, 7.5f, 8);
            Sky.LookTo = {6500, 0, 2100};
            Sky.FadeIn = 2.2f;
            Sky.Title = TEXT("F I R S T   L I G H T");
            Sky.Subtitle = TEXT("DAY 45     /     KILLIAN COURT");
            auto& Faces = Shot({900, -1150, 128}, {760, -960, 122}, {-1500, 250, 118}, 40, 5.f, 3.2f);     // looking back at what looks at it
            Faces.FadeIn = 0;
            auto& Coat = Shot(CoatSpot + FVector(250, -240, 122), CoatSpot + FVector(215, -190, 126), CoatSpot + FVector(0, 0, 128), 30, 4.2f, 2.2f);
            Coat.FadeOut = .5f;
            Coat.Stops = .9f;
        }
        break;
    case ECine::MemClose:
        if (Mem == EMem::LastNight)
        {
            auto& Up = Shot({-150, -330, 58}, {-190, -340, 40}, {6500, 0, 2600}, 58, 4.6f, 8);
            Up.LookTo = {6500, 0, 3500};
            Up.FadeOut = 1.6f;
            Card(TEXT("D A Y   4 4"), TEXT("THREE NIGHTS LATER"), 3.6f);
        }
        else Card(TEXT(""), TEXT(""), 3.2f).Event = MvHush;
        break;
    case ECine::EndStay:
    {
        auto& Lift = Shot({1300, -760, 190}, {1000, -640, 240}, {}, 58, 6.4f, 5.6f);
        Lift.Track = Aircraft;
        Lift.TrackOffset = {0, 0, 60};
        Lift.Event = MvLift;
        if (bSaved)
        {
            // Long silences, on purpose: her question, his answer that nobody hears but her.
            auto& Ask = Shot(Mic + FVector(128, -92, 24), Mic + FVector(104, -74, 19), Mic, 32, Length(TEXT("jo16")) + 3.4f, 1.8f);
            Ask.Clip = TEXT("jo16");
            auto& Fine = Shot(DeskAt + FVector(-112, 322, 140), DeskAt + FVector(-100, 296, 136), DeskAt + FVector(5, 176, 106), 40, Length(TEXT("jo17")) + 2.6f, 2.8f);     // the count
            Fine.Clip = TEXT("jo17");
            Fine.Event = MvHush;
            auto& Listen = Shot(Mic + FVector(-86, 96, 8), Mic + FVector(-74, 80, 6), Mic, 30, Length(TEXT("jo18")) + 1.8f, 1.8f);
            Listen.Clip = TEXT("jo18");
            Listen.Event = MvHush;
        }
        auto& You = Shot(DeskAt + FVector(210, -70, 168), DeskAt + FVector(150, -50, 150), DeskAt + FVector(-900, -120, 90), 46, Length(TEXT("y01")) * .55f + .4f, 4);
        You.Clip = TEXT("y01");
        auto& Out = Shot({-6200, -2500, 1500}, {-6900, -2900, 1900}, {6500, 0, 2300}, 46, Length(TEXT("y01")) * .45f + 3.2f, 11);
        Out.Event = MvStatic;
        // Cut to black in the middle of a breath.
        if (!bSaved) Card(TEXT(""), TEXT(""), 5.6f).Event = MvKnock;
        else Card(TEXT(""), TEXT(""), 1.8f);
        Card(TEXT("L A S T   L I G H T"), bSaved ? TEXT("DAY 45     /     SOMEBODY IS LISTENING") : TEXT("DAY 45     /     TWO KNOCKS"), 6.2f);
        break;
    }
    case ECine::EndGo:
    {
        auto& Lift = Shot({-3600, -1500, 150}, {-3900, -1650, 260}, {}, 58, 6.4f, 5.6f);
        Lift.Track = Aircraft;
        Lift.TrackOffset = {0, 0, 60};
        Lift.Event = MvLift;
        const FVector High(-13500, -6400, 5400);
        auto& Lights = Shot(High, High + FVector(-900, -300, 500), {2500, 0, 1250}, 54, 9.5f, 11);
        Lights.Event = MvLights;
        Lights.FadeIn = .4f;
        if (!bSaved) { Lights.Clip = TEXT("pi07"); }
        auto& Fail = Shot(High + FVector(-900, -300, 500), High + FVector(-1900, -650, 1100), {2500, 0, 1250}, 54, Length(TEXT("a03")) + 7.5f, 11);
        Fail.Event = MvFail;
        Card(TEXT(""), TEXT(""), 1.8f).Event = MvHush;
        Card(TEXT("L A S T   L I G H T"), bSaved ? TEXT("DAY 45     /     THE LIGHT WENT OUT") : TEXT("DAY 45     /     TWO EMPTY SEATS"), 6.2f);
        break;
    }
    default: break;
    }
}

void ACampusGameMode::MemEvent(uint8 Event)
{
    auto Play = [this](FName Name, float Gain, float Pitch = 1) { if (auto* W = Clip(Name)) UGameplayStatics::PlaySound2D(this, W, Gain, Pitch); };
    switch (Event)
    {
    case MvLift:
        EndClock = 0;
        Score(Cine == ECine::EndStay ? TEXT("CueLight") : TEXT("CueLoss"), .7f);
        break;
    case MvHush: Play(Click, .7f); break;
    case MvStatic: Play(TEXT("Static"), .5f); break;
    case MvKnock:
        for (float At : {1.5f, 3.f})
        {
            FTimerHandle H;
            GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this] { if (auto* W = Clip(TEXT("Knock"))) UGameplayStatics::PlaySound2D(this, W, .9f); }), At, false);
        }
        break;
    case MvLights:
    {
        // People, with whatever they have that shines, coming out to it from all over the city.
        FRandomStream R(9);
        if (Weather) { Weather->DayNow = .02f; Weather->DayTarget = .06f; }
        auto* Glow = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), this);
        Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, .74f, .42f));
        Glow->SetScalarParameterValue(TEXT("Intensity"), 60);
        for (int32 K = 0; K < 54; ++K)
        {
            const float A = R.FRandRange(0, 360), D = FMath::Lerp(4200.f, 15000.f, FMath::Sqrt(R.FRand()));
            FVector At = FVector(500, 0, 0) + FRotator(0, A, 0).Vector() * D;
            FHitResult Hit;
            At.Z = GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 9000), At - FVector(0, 0, 900), ECC_Visibility) ? Hit.ImpactPoint.Z + 120 : 120;
            if (At.Z > 700 && K % 3) { --K; if (R.FRand() < .02f) break; continue; }        // most of them are in the streets
            AActor* L = Hero::NewActor(GetWorld(), At);
            Hero::FMeshData Bulb;
            const FVector2D Ball[] = {{0, -1}, {.7, -.7}, {1, 0}, {.7, .7}, {0, 1}};
            TArray<FVector2D> Round;
            for (const FVector2D& B : Ball) Round.Add(B * 26);
            Bulb.Lathe(FVector::ZeroVector, Round, 10);
            Hero::Emit(L, Bulb, Glow, false);
            Lanterns.Add(L);
        }
        break;
    }
    case MvFail: EndClock = 0; break;
    default: break;
    }
}

void ACampusGameMode::TickEnding(float Dt, float U)
{
    EndClock += Dt;
    const bool bGo = Cine == ECine::EndGo;
    if (CineShot == 0)
    {
        const float T = CineTime;
        const float Up = FMath::SmoothStep(.4f, 6.4f, T);
        FlyHelicopter(Landing + FVector(-900 * Up * Up, -1500 * Up * Up, 1500 * Up), FRotator(-8 * Up, 12 + 170 * FMath::SmoothStep(2.f, 6.f, T), -9 * FMath::Sin(PI * Up)));
        MemAir = .75f * (1 - .3f * Up);
        return;
    }
    if (Aircraft && !Aircraft->IsHidden()) { Aircraft->SetActorHiddenInGame(true); Blades->SetActorHiddenInGame(true); }
    MemAir = bGo ? FMath::Max(0.f, .5f - .5f * FMath::Clamp(EndClock / 8.f, 0.f, 1.f) * (CineShot >= 2)) : FMath::Max(0.f, MemAir - Dt * .16f);
    if (!bGo) return;
    // They keep coming for as long as there is something to come to.
    const float Dome = CineShot == 1 ? 1.f : FMath::Clamp(1 - (EndClock - 1.f) / 2.6f, 0.f, 1.f);
    if (CineShot <= 2) PowerDome(Dome);
    for (int32 K = 0; K < Lanterns.Num(); ++K)
        if (AActor* L = Lanterns[K])
        {
            const float Left = CineShot == 1 ? 1.f : FMath::Clamp(1 - (EndClock - 2.6f - K % 9 * .22f) / .8f, 0.f, 1.f);
            const FVector P = L->GetActorLocation();
            L->SetActorLocation(P + (FVector(500, 0, P.Z) - P).GetSafeNormal2D() * (150 + 23 * (K % 7)) * Left * Dt);
            if (CineShot >= 2 && EndClock > 4.2f + (K * 37 % 54) * .055f) L->SetActorHiddenInGame(true);
        }
    if (bSaved && CineShot == 2 && EndClock > 4.6f && EndClock - Dt <= 4.6f) Say(TEXT("a03"));
}

// ------------------------------------------------------------------ and after each of them
void ACampusGameMode::MemCineOver(ECine Was)
{
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Was == ECine::Light && !bWon) { TravelOn(TEXT("DayOne?Bus")); return; }
    if (Mem == EMem::Off || !Player) return;
    if (Was == ECine::MemOpen)
    {
        StageAge = MemAge = 0;
        if (Mem == EMem::First)
        {
            Recap = TEXT("You knew there was no bus. You said there was.|They came anyway, to the only light left.");
            RecapTime = 12;
        }
        return;
    }
    if (Was == ECine::MemClose)
    {
        if (Mem == EMem::Bus) { TravelOn(TEXT("Night?First")); return; }
        // Back to the one who is standing here now, three nights later.
        for (auto* Z : Zombies) if (IsValid(Z)) Z->Destroy();
        Zombies.Empty();
        Mem = EMem::Off;
        PowerDome(0);
        if (EngineLoop) { EngineLoop->Stop(); EngineLoop = nullptr; }
        for (auto* A : StorySet) if (auto* Man = Cast<ACampusZombie>(A)) Man->SetActorHiddenInGame(false);
        Player->Health = MemHealth;
        Player->Infection = MemSick;
        Player->Held = 0;
        Player->Flashlight->SetVisibility(true);
        Player->GetCharacterMovement()->StopMovementImmediately();
        Player->SetActorLocation(MemBack.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
        if (Player->GetController()) Player->GetController()->SetControlRotation(MemBack.Rotator());
        for (auto* D : Dogs) if (IsValid(D)) D->Recall(Player);
        SetMood();
        StageAge = 0;
        SpawnTimer = 14;
        Calm = Pressure = 0;
        Recap = TEXT("Walter ran out of fuel. He sent his dogs to find someone.|They found you.");
        RecapTime = 12;
        SaveChapter(Player);
        return;
    }
    if (Was == ECine::EndStay || Was == ECine::EndGo)
    {
        const bool bStay = Was == ECine::EndStay;
        Ending = bStay ? (bSaved ? TEXT("SOMEBODY IS LISTENING") : TEXT("TWO KNOCKS")) : bSaved ? TEXT("THE LIGHT WENT OUT") : TEXT("TWO EMPTY SEATS");
        UE_LOG(LogTemp, Display, TEXT("The story ends: %s"), *Ending);
        for (AActor* L : Lanterns) if (IsValid(L)) L->Destroy();
        Lanterns.Reset();
        CutVoice();
        if (EngineLoop) { EngineLoop->Stop(); EngineLoop = nullptr; }
        bWon = true;
        Phase = EPhase::Won;
        Flyout = 15;
        MemAir = 0;
        Black = 1;
    }
}
