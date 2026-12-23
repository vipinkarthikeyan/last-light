// Day One and "It starts" (Docs/Story.md, 1 and 2). The same court on the last good day: a walk to work, three friends under a
// tree, a needle prick nobody took seriously, and the run back. Then forty-one days in four cards, and the night's world loads.
#include "CampusGame.h"
#include "CharlesWeather.h"
#include "FieldAudio.h"
#include "FieldDog.h"
#include "HeroScene.h"
#include "People.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

namespace
{
    enum : uint8 { DvNone = 100, DvFold, DvGather, DvWarn, DvBite, DvStill, DvPanic, DvBus, DvLift, DvLit, DvDark, DvAsk, DvWorry, DvSwitch, DvMorning };
    static_assert(DvBus == ACampusGameMode::DayBusEvent);
    const FVector TreeSpot(-4610, 1060, 0), Arrive(-11250, 1680, 100);
    const FVector B2(-14200, -5400, -460), NinaAt = B2 + FVector(172, -640, 0), KeeperAt = B2 + FVector(-24, -285, 0), Pricked = B2 + FVector(262, -652, 109.2);
    const TCHAR* const Fleeing[] = {TEXT("Celeste"), TEXT("Mateo"), TEXT("Zuri"), TEXT("Orlando"), TEXT("Walter"), TEXT("Grace"), TEXT("Bruce"), TEXT("Sook-ja"), TEXT("Tuya")};

    // What is overheard on the way. Each group speaks once, when somebody is near enough to hear it.
    struct FChat { const TCHAR* Near; float Radius; struct { const TCHAR* Who; const TCHAR* Clip; } Lines[3]; };
    const FChat Chats[] = {
        {TEXT("Celeste"), 760, {{TEXT("Celeste"), TEXT("s01")}, {TEXT("Mateo"), TEXT("s02")}, {TEXT("Celeste"), TEXT("s01b")}}},
        {TEXT("Tuya"), 620, {{TEXT("Tuya"), TEXT("s04")}, {}, {}}},
        {TEXT("Mikel"), 800, {{TEXT("Mikel"), TEXT("s03")}, {}, {}}},
    };
    // Who comes after you, when, and from where. Everybody else is running too.
    struct FHunt { float At; const TCHAR* Who; FVector From; EZombieKind Kind; };
    const FHunt Hunts[] = {
        {0, TEXT("Aera"), {-4450, 1010, 0}, EZombieKind::Runner},
        {1.5f, TEXT("Kelvin"), {-4520, 900, 0}, EZombieKind::Walker},
        {2.5f, TEXT("Mikel"), {-3300, 1300, 0}, EZombieKind::Runner},
        {2.2f, TEXT("Vivian"), {-8500, 820, 0}, EZombieKind::Runner},
        {7, TEXT("Sunita"), {-10900, 700, 0}, EZombieKind::Walker},
    };
    USoundBase* Clip(FName Name)
    {
        const FString N = Name.ToString();
        return LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/Audio/Story/%s.%s"), *N, *N), nullptr, LOAD_Quiet | LOAD_NoWarn);
    }
}

AActor* ACampusGameMode::Somebody(FName Name) const
{
    const auto* A = DayPeople.Find(Name);
    return A ? A->Get() : nullptr;
}

void ACampusGameMode::Travel(bool bDay, ERun Next)
{
    if (bTravelling) return;
    bTravelling = true;
    Black = 1;
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1);
    UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"), true, FString::Printf(TEXT("game=/Script/LastLight.CampusGameMode?%s?Run=%d"), bDay ? TEXT("DayOne") : TEXT("Night"), int32(Next)));
}

// Everybody back where they were at ten past twelve.
void ACampusGameMode::PlaceDayPeople()
{
    for (const FPersonSpec& Who : Hero::DayCast())
    {
        AActor* A = Somebody(Who.Name);
        if (!A) continue;
        A->SetActorTransform(DayHomes.FindRef(Who.Name));
        A->SetActorHiddenInGame(false);
        if (auto* Stroll = A->FindComponentByClass<UStroll>()) { Stroll->Corners = Who.Way; Stroll->Next = 0; Stroll->bOnce = false; Stroll->Wait = 0; }
        if (auto* Body = Hero::BodyOf(A))
        {
            Body->Take(Who.Pose, 0, 135);
            Body->Motion.Look = Who.Look;
            Body->Motion.Reach = 0;
            Body->Motion.Phone = FCString::Strcmp(Who.Name, TEXT("Mikel")) == 0 ? 1.f : 0.f;
        }
        if (auto* Face = Hero::FaceOf(A)) { Face->Motion.Speech = FVector3f::ZeroVector; Face->Motion.Weight = Who.Smile; Face->Motion.Gaze = Who.Gaze; }
    }
}

void ACampusGameMode::BeginDay(AStudentCharacter* Player)
{
    Day = EDay::Waiting;         // on black until the crowd has been set down, a few frames in
    DayAge = 0;
    DayMask = 0;
    Black = 1;
    if (Weather) { Weather->DayNow = Weather->DayTarget = 1; Weather->Storm = Weather->StormTarget = 0; }
    TrailerWindowScale = 1;
    if (!Office) BuildOffice();
    if (!Floods.Num()) BuildFloods();
    if (Player) Player->Flashlight->SetVisibility(false);
}

void ACampusGameMode::OpenDay()
{
    Day = EDay::Walk;
    Black = 0;
    if (!DayPeople.Num())
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
            for (const FPersonSpec& Who : Hero::DayCast())
                if (It->ActorHasTag(Who.Name)) { DayPeople.Add(Who.Name, *It); DayHomes.Add(Who.Name, It->GetActorTransform()); }
    PlaceDayPeople();
    if (UGameplayStatics::HasOption(OptionsString, TEXT("Bus"))) { OpenBus(); return; }
    DayMorning();
    auto Bed = [&](UAudioComponent*& Out, const TCHAR* Name, float Gain, bool bField)
    {
        if (Out) Out->Stop();
        Out = nullptr;
        if (USoundBase* W = bField ? FieldAudio::Load(Name) : Clip(Name)) Out = UGameplayStatics::SpawnSound2D(this, W, Gain);
    };
    Bed(ParkBed, TEXT("Park"), .5f, true);
    Bed(ChatterBed, TEXT("Chatter"), .22f, false);
    Bed(PanicBed, TEXT(""), 0, false);
    if (!bCapture)
    {
        PlayCinematic(ECine::DayOpen);
        if (!bLab) Score(TEXT("CueDay"), .6f);
    }
}

// Nobody in it means any harm. One lamp, one needle, and the only other person awake.
void ACampusGameMode::OpenLab()
{
    if (bLab) return;
    bLab = true;
    UWorld* W = GetWorld();
    auto Stand = [&](const TCHAR* Who, const FVector& P, float Facing, FRotator Look) 
    {
        AActor* A = Somebody(Who);
        if (!A) return;
        A->SetActorLocationAndRotation(P, FRotator(0, Facing - 90, 0));
        if (auto* Body = Hero::BodyOf(A)) { Body->Take(EPose::Stand, 0); Body->Motion.Look = Look; Body->Motion.Phone = Body->Motion.Reach = 0; }
        if (auto* Face = Hero::FaceOf(A)) { Face->Motion.Weight = 0; Face->Motion.Gaze = FVector2f::ZeroVector; }
    };
    Stand(TEXT("Aera"), NinaAt, 138, FRotator(4, -14, 0));
    Stand(TEXT("Walter"), KeeperAt, -64, FRotator(-5, 6, 0));
    if (auto* Face = Hero::FaceOf(Somebody(TEXT("Aera")))) if (Fear) { Face->Mood = Fear; Face->Motion.Weight = .4f; }
    for (int32 I = 0; I < Dogs.Num(); ++I) if (IsValid(Dogs[I])) Dogs[I]->Settle(KeeperAt + FVector(I ? 74 : -78, I ? 26 : 40, 0), I ? -84.f : -58.f, 0);
    AActor* A = Hero::NewActor(W, Pricked);
    DayProps.Add(A);
    // What happened, still lying where it was dropped.
    Hero::FMeshData Glass, Steel, Black_, Blood, Page;
    Page.Box({1, 3, .05}, {15, 10.6, .05});
    const FVector Dir = FRotator(0, 58, 0).Vector();
    auto Rod = [&](Hero::FMeshData& To, double A0, double A1, float R0, float R1, int Sides) { To.Tube(Dir * A0 + FVector(0, 0, .95), Dir * A1 + FVector(0, 0, .95), R0, R1, Sides, true); };
    Rod(Glass, -4.2, 3.4, .8f, .8f, 28);
    Rod(Black_, -4.6, -4.2, 1.5f, 1.5f, 28);
    Rod(Black_, -8.2, -4.4, .5f, .5f, 16);
    Rod(Black_, -8.6, -8.2, 1.15f, 1.15f, 24);
    Rod(Steel, 3.4, 4.3, .5f, .28f, 18);
    Rod(Steel, 4.3, 8.6, .07f, .05f, 10);
    const FVector2D Bead[] = {{.62, 0}, {.6, .12}, {.44, .3}, {.2, .4}, {0, .42}};
    for (const FVector& D : {FVector(9.6, 4.2, .1)}) Blood.Lathe(D, Bead, 26);
    const FVector2D Flat[] = {{1.5, 0}, {1.35, .08}, {.8, .13}, {0, .14}};
    Blood.Lathe({8.6, 8.4, .1}, Flat, 30);
    const FVector2D Small[] = {{.26, 0}, {.22, .08}, {.1, .13}, {0, .14}};
    Blood.Lathe({11.9, 1.6, .1}, Small, 20);
    Hero::Emit(A, Page, Hero::Paint(A, {.62f, .6f, .55f}, 0, .85f), false);
    Hero::Emit(A, Glass, Hero::Paint(A, {.5f, .55f, .56f}, 0, .12f), false);
    Hero::Emit(A, Steel, Hero::Paint(A, {.6f, .6f, .6f}, 1, .22f), false);
    Hero::Emit(A, Black_, Hero::Paint(A, {.05f, .2f, .32f}, 0, .35f), false);
    Hero::Emit(A, Blood, Hero::Paint(A, {.23f, .004f, .003f}, 0, .08f), false);
    auto Lamp = [&](const FVector& At, const FVector& Look, float Power, float Cone, FLinearColor Tint)
    {
        auto* L = NewObject<USpotLightComponent>(A);
        L->SetupAttachment(A->GetRootComponent());
        L->SetWorldLocationAndRotation(At, (Look - At).Rotation());
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Power);
        L->SetOuterConeAngle(Cone);
        L->SetInnerConeAngle(Cone * .4f);
        L->SetAttenuationRadius(1100);
        L->SetSourceRadius(9);
        L->SetLightColor(Tint);
        L->SetCastShadows(true);
        L->RegisterComponent();
    };
    Lamp(B2 + FVector(196, -540, 262), NinaAt + FVector(20, 0, 128), 2.6f, 48, {.86f, .94f, 1});        // the bench lamp, on her and on what she did
    Lamp(B2 + FVector(-120, -480, 285), KeeperAt + FVector(0, 0, 120), 17, 44, {1, .86f, .66f});        // the light from the corridor
    Lamp(B2 + FVector(70, -60, 300), KeeperAt + FVector(0, 0, 130), 26, 30, {1, .7f, .42f});
    if (Weather) Weather->DayNow = Weather->DayTarget = 0;
    if (ParkBed) ParkBed->SetVolumeMultiplier(.001f);
    if (ChatterBed) ChatterBed->SetVolumeMultiplier(.001f);
    if (EngineLoop) EngineLoop->Stop();
    if (USoundBase* Hum = Clip(TEXT("Generator"))) EngineLoop = UGameplayStatics::SpawnSound2D(this, Hum, .16f, .55f);
}

void ACampusGameMode::DayMorning()
{
    // Tesla and Boston, off duty.
    const FVector Bench = DayHomes.Contains(TEXT("Walter")) ? DayHomes.FindRef(TEXT("Walter")).GetLocation() : FVector(-3400, 1890, 0);
    for (int32 I = 0; I < Dogs.Num(); ++I)
        if (IsValid(Dogs[I])) Dogs[I]->Settle(Bench + FVector(I ? 60 : -50, I ? -150 : -120, 0), I ? 215.f : 160.f, I ? 0.f : 1.f);
    if (!bLab) return;
    bLab = false;
    for (auto* A : DayProps) if (IsValid(A)) A->Destroy();
    DayProps.Reset();
    PlaceDayPeople();
    if (Weather) Weather->DayNow = Weather->DayTarget = 1;
    if (ParkBed) ParkBed->SetVolumeMultiplier(.5f);
    if (ChatterBed) ChatterBed->SetVolumeMultiplier(.22f);
    if (EngineLoop) { EngineLoop->Stop(); EngineLoop = nullptr; }
    Score(TEXT("CueDay"), .6f);
}

// A door in the end of the wing nearest the river, with the name of the place you work over it.
void ACampusGameMode::BuildOffice()
{
    FHitResult Hit;
    UWorld* W = GetWorld();
    // Under the middle bay; the trace is on the pier beside it, because the windows are set back.
    const FVector From(-12190, 3600, 260);
    FVector At(-12300, 4830, 0);
    if (W->LineTraceSingleByObjectType(Hit, From, From + FVector(0, 5200, 0), FCollisionObjectQueryParams(ECC_WorldStatic))) At.Y = Hit.ImpactPoint.Y;
    FHitResult Floor;
    At.Z = W->LineTraceSingleByObjectType(Floor, At + FVector(0, -120, 40), At + FVector(0, -120, -300), FCollisionObjectQueryParams(ECC_WorldStatic)) ? Floor.ImpactPoint.Z : 0;
    OfficeDoor = At + FVector(0, -110, 90);
    Office = Hero::NewActor(W, At);
    Hero::FMeshData Stone, Leaf, Brass, Glass;
    // Jambs, a lintel with a cornice, two steps.
    for (int S : {-1, 1}) Stone.Box({S * 88., -20, 150}, {22, 34, 150});
    Stone.Box({0, -20, 322}, {110, 34, 24});
    Stone.Box({0, -26, 354}, {124, 46, 8});
    Stone.Box({0, -60, 4}, {130, 62, 6});
    for (int S : {-1, 1})
    {
        Leaf.Box({S * 33., 2, 133}, {32, 3, 122});
        Leaf.Box({S * 33., -2, 60}, {23, 2, 36});
        Glass.Box({S * 33., -2, 176}, {22, 1.4, 58});
        Brass.Tube({S * 8., -12, 96}, {S * 8., -12, 140}, 1.6f, 1.6f, 14, true);
        for (double Z : {99., 137.}) Brass.Tube({S * 8., 0, Z}, {S * 8., -12, Z}, 1.2f, 1.2f, 10, false);
    }
    Glass.Box({0, 0, 276}, {64, 1.4, 20});
    Leaf.Box({0, 6, 155}, {68, 3, 150});
    Hero::Emit(Office, Stone, Hero::Paint(Office, {.5f, .47f, .39f}, 0, .82f), true);
    Hero::Emit(Office, Leaf, Hero::Paint(Office, {.05f, .024f, .012f}, 0, .42f), true);
    Hero::Emit(Office, Brass, Hero::Paint(Office, {.55f, .38f, .14f}, 1, .3f), false);
    Hero::Emit(Office, Glass, Hero::Paint(Office, {.03f, .04f, .045f}, .4f, .08f), false);
    Hero::Sign(Office, {0, -55, 320}, -90, TEXT("COMMUNICATIONS"), 21, FColor(12, 10, 8));
    UE_LOG(LogTemp, Display, TEXT("Day One: the office door is at %s"), *OfficeDoor.ToCompactString());
}

FVector ACampusGameMode::DayGuide(const FVector& P) const
{
    if (Day != EDay::Run) return P.X < -5400 ? FVector(-5100, 1600, 90) : TreeSpot + FVector(0, 0, 90);
    // Along the walk, clear of the benches and the trees, then across to the door.
    if (P.X > -11400 && P.Y < 2400) return {FMath::Max(-11800., P.X - 1500), 1680, 90};
    return OfficeDoor;
}

const TCHAR* ACampusGameMode::DayTask() const { return Day == EDay::Run ? TEXT("RUN") : TEXT("Walk to work"); }

void ACampusGameMode::BuildDayShots(ECine Type)
{
    auto Shot = [this](FVector From, FVector To, FVector Look, float Fov, float Seconds, float Stop) -> FCineShot&
    {
        auto& S = CineShots.AddDefaulted_GetRef();
        S.From = From; S.To = To; S.LookFrom = S.LookTo = Look; S.FovFrom = S.FovTo = Fov; S.Duration = Seconds; S.FStop = Stop; S.Shake = .16f;
        return S;
    };
    auto Length = [](FName Line) { const auto* W = Clip(Line); return W ? W->GetDuration() : 3.f; };
    // Close on somebody's face while they say something. Side is degrees round from straight in front of them.
    auto Face = [&](FName Who, const TCHAR* Line, float Dist, float Side, float Fov, float Rest = .55f) -> FCineShot&
    {
        AActor* A = Somebody(Who);
        const FVector Head = Hero::HeadOf(A);
        auto* Body = Hero::BodyOf(A);
        const float Yaw = (A ? A->GetActorRotation().Yaw : 0) + 90 + (Body ? Body->Motion.Look.Yaw * .7f : 0) + Side;
        const FVector From = Head + FRotator(0, Yaw, 0).Vector() * Dist + FVector(0, 0, 3), Drift = FRotator(0, Yaw + 90, 0).Vector() * 5;
        auto& S = Shot(From - Drift, From + Drift - FRotator(0, Yaw, 0).Vector() * 7, Head - FVector(0, 0, 3), Fov, (Line ? Length(Line) : 2.f) + Rest, 2.2f);
        S.Clip = Line ? FName(Line) : NAME_None;
        S.Speaker = Who;
        return S;
    };
    const FVector Friends(-4600, 1050, 55);
    switch (Type)
    {
    case ECine::DayOpen:
    {
        const FVector Reading = (Hero::HeadOf(Somebody(TEXT("Celeste"))) + Hero::HeadOf(Somebody(TEXT("Mateo")))) * .5;
        {
            OpenLab();
            auto& Clock = Shot({}, {1, 0, 0}, {100, 0, 0}, 50, 3.6f, 8);
            Clock.bBlack = true;
            Clock.Title = TEXT("2 : 0 7   A . M .");
            Clock.Subtitle = TEXT("BASEMENT TWO     /     THE NIGHT BEFORE");
            auto& Needle = Shot(Pricked + FVector(-36, -30, 30), Pricked + FVector(-29, -21, 24), Pricked + FVector(4, 5, 0), 30, 3.6f, 2.2f);
            Needle.FadeIn = 1.1f;
            const FVector She = NinaAt + FVector(0, 0, 167), He = KeeperAt + FVector(0, 0, 170);
            auto& Beg = Shot(She + FVector(-96, 62, 0), She + FVector(-88, 58, 1), She - FVector(0, 0, 4), 30, Length(TEXT("n01")) + .7f, 2.2f);
            Beg.Stops = -1.3f;
            Beg.Clip = TEXT("n01"); Beg.Speaker = TEXT("Aera");
            auto& Kind = Shot(He + FVector(-120, -335, -72), He + FVector(-112, -314, -68), He - FVector(0, 0, 47), 47, Length(TEXT("w01")) + 1.1f, 2.8f);
            Kind.Clip = TEXT("w01"); Kind.Speaker = TEXT("Walter");
            Shot(She + FVector(-84, 62, 0), She + FVector(-79, 59, 0), She - FVector(0, 0, 3), 28, 2.4f, 5.6f).Stops = -1.3f;
            auto& Off = Shot({}, {1, 0, 0}, {100, 0, 0}, 50, 1.5f, 8);
            Off.bBlack = true;
            Off.Event = DvSwitch;
        }
        auto& Court = Shot({-9900, -260, 210}, {-9200, -160, 330}, {6500, 0, 1500}, 44, 6.6f, 8);
        Court.Title = TEXT("D A Y   O N E");
        Court.Subtitle = TEXT("KILLIAN COURT     /     TEN PAST TWELVE");
        Court.FadeIn = 1.6f;
        Court.Event = DvMorning;
        const AActor* Book = Somebody(TEXT("Mateo"));
        const FVector Page = (Book ? DayHomes.FindRef(TEXT("Mateo")).GetLocation() : FVector(-8860, 1208, 0)) + FVector(-90, -86, 0);
        Shot(Page + FVector(-60, -95, 78), Page + FVector(-46, -84, 64), Page + FVector(4, 26, 4), 34, 3.6f, 2);
        auto& Pair = Shot({-9100, 880, 60}, {-8990, 860, 72}, {}, 32, 4.2f, 2.8f);
        Pair.LookFrom = Pair.LookTo = Reading;
        auto& High = Shot({-13200, -2100, 2500}, {-12500, -1400, 2150}, {-1500, 100, 1300}, 52, 5.2f, 11);
        High.LookTo = {0, 100, 1750};
        break;
    }
    case ECine::DayTalk:
    {
        auto& Wide = Shot({-5290, 1430, 128}, {-5200, 1400, 118}, Friends, 38, Length(TEXT("eli10")) + .5f, 3.5f);
        Wide.Clip = TEXT("eli10"); Wide.Speaker = TEXT("Orlando");
        Face(TEXT("Zuri"), TEXT("jo20"), 150, 22, 30, .3f);
        Face(TEXT("Orlando"), TEXT("eli11"), 150, -24, 30, .4f);
        Face(TEXT("Aera"), TEXT("n02"), 165, 20, 32);
        Face(TEXT("Zuri"), TEXT("jo21"), 130, 18, 28, .35f).Event = DvAsk;
        Face(TEXT("Aera"), TEXT("n03"), 105, 26, 28, .7f);
        Face(TEXT("Zuri"), TEXT("jo22"), 120, 12, 28, .8f).Event = DvWorry;
        // Off shift, on a bench: the only person here who knows.
        Face(TEXT("Walter"), nullptr, 230, 30, 30, .6f);
        const float Said = Length(TEXT("n04"));
        Face(TEXT("Aera"), TEXT("n04"), 125, -18, 30, 0).Duration = Said * .62f;
        auto& Fold = Shot({-4710, 480, 92}, {-4690, 520, 80}, {-4545, 1040, 40}, 46, Said * .38f + 1.9f, 3.5f);
        Fold.Event = DvFold;
        auto& Crowd = Shot({-5120, 700, 150}, {-4990, 720, 135}, {-4500, 1000, 60}, 46, Length(TEXT("g01")) + Length(TEXT("g02")) + .5f, 4);
        Crowd.Event = DvGather;
        Crowd.Clip = TEXT("g01"); Crowd.Speaker = TEXT("Bruce");
        auto& Warn = Face(TEXT("Walter"), TEXT("w02"), 190, 8, 30, .15f);
        Warn.Event = DvWarn;
        Warn.From = {-4190, 1412, 140}; Warn.To = {-4175, 1397, 140}; Warn.LookFrom = Warn.LookTo = {-3950, 1580, 128};
        auto& Bite = Shot({-4600, 790, 104}, {-4588, 822, 98}, {-4482, 1052, 72}, 42, 1.5f, 2.8f);
        Bite.Event = DvBite;
        Bite.Shake = .9f;
        auto& Still = Shot({-5450, 640, 190}, {-5450, 640, 190}, {-4400, 1080, 70}, 48, 2.4f, 5.6f);
        Still.Event = DvStill;
        Still.Shake = .03f;
        auto& Scream = Shot({-5450, 640, 190}, {-5480, 620, 194}, {-4400, 1080, 90}, 48, 1.7f, 5.6f);
        Scream.Event = DvPanic;
        Scream.Shake = 1.1f;
        break;
    }
    case ECine::DayCards:
    {
        auto& Door = Shot({}, {1, 0, 0}, {100, 0, 0}, 50, 2.6f, 8);
        Door.bBlack = true;
        auto Card = [&](FCineShot& S, const TCHAR* Title, const TCHAR* Sub, uint8 Event) { S.Title = Title; S.Subtitle = Sub; S.Event = Event; S.FadeIn = S.FadeOut = .7f; S.Shake = .05f; };
        auto& Bus = Shot({-15390, 1130, 158}, {-15350, 760, 150}, {-15060, -100, 118}, 42, Length(TEXT("a01")) + .8f, 5.6f);
        Card(Bus, TEXT("DAY THREE"), TEXT("THE BUS STOP"), DvBus);
        Bus.Clip = TEXT("a01");
        auto& Lift = Shot({-7500, -330, 70}, {-7440, -300, 84}, {-5900, 60, 900}, 58, 7.2f, 8);
        Lift.LookTo = {-5700, 100, 1900};
        Card(Lift, TEXT("DAY NINE"), TEXT("THE LAST HELICOPTER"), DvLift);
        auto& Lit = Shot({-3300, -7000, 6400}, {-2700, -6500, 6000}, {6500, 0, 3300}, 42, 6.6f, 11);
        Card(Lit, TEXT("DAY TWENTY"), TEXT("SOMEBODY KEEPS ONE LIGHT ON"), DvLit);
        auto& Dark = Shot({-2700, -6500, 6000}, {-2300, -6200, 5800}, {6500, 0, 3300}, 42, 5.6f, 11);
        Card(Dark, TEXT("DAY FORTY-ONE"), TEXT("UNTIL TONIGHT"), DvDark);
        auto& End = Shot({}, {1, 0, 0}, {100, 0, 0}, 50, 4.2f, 8);
        End.bBlack = true;
        End.Title = TEXT("L A S T   L I G H T");
        End.Subtitle = TEXT("THREE NIGHTS LATER");
        break;
    }
    default: break;
    }
}

void ACampusGameMode::DayEvent(uint8 Event)
{
    UWorld* W = GetWorld();
    auto Ground = [&](FVector P) { FHitResult H; if (W->LineTraceSingleByObjectType(H, P + FVector(0, 0, 120), P - FVector(0, 0, 200), FCollisionObjectQueryParams(ECC_WorldStatic))) P.Z = H.ImpactPoint.Z; return P; };
    // Facing is where the chest points.
    auto Put = [&](FName Who, const FVector& P, float Facing, EPose Pose, float Seconds = 0, float Smile = 0) -> UPersonAnim*
    {
        AActor* A = Somebody(Who);
        if (!A) return nullptr;
        if (auto* Stroll = A->FindComponentByClass<UStroll>()) Stroll->Corners.Reset();
        A->SetActorHiddenInGame(false);
        A->SetActorLocationAndRotation(Ground(P), FRotator(0, Facing - 90, 0));
        auto* Body = Hero::BodyOf(A);
        if (Body) { Body->Take(Pose, Seconds); Body->Motion.Look = FRotator::ZeroRotator; Body->Motion.Phone = Body->Motion.Reach = 0; }
        if (auto* Face = Hero::FaceOf(A)) { Face->Motion.Weight = Smile; Face->Motion.Gaze = FVector2f::ZeroVector; }
        return Body;
    };
    auto Toward = [](const FVector& A, const FVector& B) { return float((B - A).Rotation().Yaw); };
    AActor* Nina = Somebody(TEXT("Aera"));
    const FVector N = Nina ? Nina->GetActorLocation() : FVector(-4500, 1010, 0);
    // She lies along her own axis; her left side is where the helpers kneel.
    const FVector Fwd = Nina ? Nina->GetActorRotation().RotateVector(FVector(0, 1, 0)) : FVector::ForwardVector, Left = Nina ? Nina->GetActorRotation().RotateVector(FVector(1, 0, 0)) : FVector::RightVector;
    switch (Event)
    {
    case DvSwitch:
        if (USoundBase* S = Clip(TEXT("Key"))) UGameplayStatics::PlaySound2D(this, S, .9f, .7f);
        if (EngineLoop) EngineLoop->SetVolumeMultiplier(.05f);
        break;
    case DvMorning: DayMorning(); break;
    case DvFold:
        if (auto* Body = Hero::BodyOf(Nina)) { Body->Take(EPose::Fallen, 1.1f); Body->Motion.Look = FRotator(8, -30, 14); }
        if (auto* Face = Hero::FaceOf(Nina)) { Face->Motion.Weight = 0; Face->Motion.Gaze = {.2f, -.9f}; }
        for (const TCHAR* Who : {TEXT("Zuri"), TEXT("Orlando")}) {
            if (auto* Face = Hero::FaceOf(Somebody(Who))) Face->Motion.Weight = 0;
            if (auto* Body = Hero::BodyOf(Somebody(Who))) { Body->Motion.Look = FRotator(-14, Body->Motion.Look.Yaw * 2.2, 0); Body->Motion.Reach = .3f; }
        }
        if (ChatterBed) ChatterBed->AdjustVolume(3, .06f);
        break;
    case DvAsk:
        for (const TCHAR* Who : {TEXT("Zuri"), TEXT("Orlando"), TEXT("Aera")}) if (auto* Face = Hero::FaceOf(Somebody(Who))) Face->Motion.Weight = 0;
        break;
    case DvWorry:
        if (auto* Face = Hero::FaceOf(Somebody(TEXT("Zuri")))) if (Fear) { Face->Mood = Fear; Face->Motion.Weight = .45f; }
        break;
    case DvGather:
    {
        const FVector Chest = N - Fwd * 38;
        const FVector E = N - Fwd * 95 - Left * 45, K = Chest + Left * 74;
        Put(TEXT("Orlando"), E, Toward(E, Chest), EPose::Kneel);
        Put(TEXT("Kelvin"), K, Toward(K, Chest), EPose::Kneel);
        const FVector J(-4680, 800, 0);
        Put(TEXT("Zuri"), J, Toward(J, Chest), EPose::Stand);
        const FVector Ring[] = {{-4480, 1290, 0}, {-4190, 940, 0}, {-4330, 800, 0}, {-4150, 1090, 0}};
        const TCHAR* Watching[] = {TEXT("Bruce"), TEXT("Celeste"), TEXT("Mateo"), TEXT("Grace")};
        for (int32 I = 0; I < 4; ++I) Put(Watching[I], Ring[I], Toward(Ring[I], N), EPose::Stand);
        if (auto* Body = Hero::BodyOf(Nina)) { Body->Take(EPose::Fallen, 0); Body->Motion.Look = FRotator(8, -30, 14); }
        SayBy(TEXT("g02"), TEXT("Celeste"), .1f);
        break;
    }
    case DvWarn:
        Put(TEXT("Walter"), {-3950, 1580, 0}, 215, EPose::Run);
        for (auto* D : Dogs) if (IsValid(D)) D->Settle(FVector(-3880, D->IsHusky() ? 1480 : 1680, 0), 215, 0);
        Sound(TEXT("DogBark"), {-3880, 1580, 60}, .8f);
        break;
    case DvBite:
        if (auto* Body = Hero::BodyOf(Nina)) { Body->Take(EPose::Clutch, .28f); Body->Motion.Look = FRotator(-6, -24, 0); }
        if (auto* Face = Hero::FaceOf(Nina)) { Face->Motion.Snarl = .9f; Face->Motion.Jaw = .8f; }
        BiteAt = .34f;
        if (ParkBed) ParkBed->AdjustVolume(.4f, .02f);
        break;
    case DvStill:
        if (ChatterBed) ChatterBed->FadeOut(.05f, 0);
        CutVoice();
        for (auto& P : DayPeople) if (auto* Face = Hero::FaceOf(P.Value.Get())) Face->Motion.Weight = 0;
        break;
    case DvPanic:
        if (USoundBase* S = FieldAudio::Load(TEXT("Panic"))) PanicBed = UGameplayStatics::SpawnSound2D(this, S, .9f);
        for (const TCHAR* Who : {TEXT("Bruce"), TEXT("Celeste"), TEXT("Mateo"), TEXT("Grace"), TEXT("Zuri")}) Flee(Who, 0);
        break;
    case DvBus:
    {
        for (auto* Z : Zombies) if (IsValid(Z)) Z->Destroy();
        Zombies.Empty();
        if (ParkBed) ParkBed->FadeOut(.5f, 0);
        if (PanicBed) PanicBed->FadeOut(.5f, 0);
        if (Weather) { Weather->DayNow = Weather->DayTarget = .33f; Weather->Storm = Weather->StormTarget = .2f; }
        // Everybody with somewhere to be, in one line, with what they could carry.
        const TCHAR* Line[] = {TEXT("Grace"), TEXT("Walter"), TEXT("Tuya"), TEXT("Celeste"), TEXT("Bruce"), TEXT("Sook-ja"), TEXT("Mateo"), TEXT("Zuri"), TEXT("Orlando")};
        FRandomStream R(3);
        for (int32 I = 0; I < 9; ++I)
        {
            const FVector P(-15060 + R.FRandRange(-22.f, 22.f), 640 - I * 118 - (I > 1 ? 70 : 0), 0);
            if (auto* Body = Put(Line[I], P, 90 + R.FRandRange(-24.f, 24.f), EPose::Stand)) Body->Motion.Look = FRotator(R.FRandRange(-6.f, 5.f), R.FRandRange(-26.f, 26.f), 0);
            if (I % 3 != 1)
                if (UStaticMesh* Case = Hero::Prop(TEXT("vintage_suitcase"))) DayProps.Add(Hero::Place(W, Case, Ground(P + FVector(I % 2 ? 58 : -58, -18, 0)), FRotator(0, R.FRandRange(60.f, 120.f), 0), false));
        }
        for (auto* D : Dogs) if (IsValid(D)) D->Settle(FVector(D->IsHusky() ? -15150 : -14960, 520, 0), 90, 0);
        AActor* Pole = Hero::NewActor(W, {-15190, 860, -8});
        DayProps.Add(Pole);
        Hero::FMeshData Post, Horn;
        Post.Tube({0, 0, 0}, {0, 0, 390}, 5, 4, 20, true);
        for (int S : {-1, 1})
        {
            Horn.Tube({0, S * 6., 366}, {0, S * 24., 366}, 5, 6, 24, true);
            Horn.Tube({0, S * 24., 366}, {0, S * 62., 360}, 6, 23, 32, false);
            Horn.Tube({0, S * 62., 360}, {0, S * 24., 366}, 22.4f, 5.4f, 32, false);
        }
        Hero::Emit(Pole, Post, Hero::Paint(Pole, {.05f, .055f, .06f}, .6f, .5f), false);
        Hero::Emit(Pole, Horn, Hero::Paint(Pole, {.42f, .43f, .4f}, .1f, .5f), false);
        Hero::FMeshData Plate;
        Plate.Box({0, -5.4, 226}, {33, .8, 21});
        Hero::Emit(Pole, Plate, Hero::Paint(Pole, {.02f, .06f, .13f}, .2f, .45f), false);
        Hero::Sign(Pole, {0, -7, 226}, -90, TEXT("BUS"), 30, FColor(235, 235, 225));
        break;
    }
    case DvLift:
    {
        for (auto* A : DayProps) if (IsValid(A)) A->Destroy();
        DayProps.Reset();
        if (Weather) { Weather->DayNow = Weather->DayTarget = .2f; Weather->Storm = Weather->StormTarget = .3f; }
        SpawnHelicopter();
        const TCHAR* Below[] = {TEXT("Celeste"), TEXT("Bruce"), TEXT("Zuri"), TEXT("Tuya"), TEXT("Mateo"), TEXT("Grace"), TEXT("Orlando"), TEXT("Sook-ja")};
        FRandomStream R(9);
        for (int32 I = 0; I < 8; ++I)
        {
            const FVector P(-6700 + (I % 4) * 120 + R.FRandRange(-40.f, 40.f), -420 + I * 105, 0);
            if (auto* Body = Put(Below[I], P, Toward(P, {-5900, 60, 0}), EPose::Stand)) { Body->Motion.Reach = I % 3 == 2 ? .35f : 1.f; Body->Motion.Look = FRotator(-24, 0, 0); }
        }
        if (AActor* A = Somebody(TEXT("Walter"))) A->SetActorHiddenInGame(true);
        for (auto* D : Dogs) if (IsValid(D)) D->SetActorHiddenInGame(true);
        break;
    }
    case DvLit:
        for (auto& P : DayPeople) if (P.Value.IsValid()) P.Value->SetActorHiddenInGame(true);
        if (Aircraft) { Aircraft->SetActorHiddenInGame(true); Blades->SetActorHiddenInGame(true); }
        if (Weather) { Weather->DayNow = Weather->DayTarget = 0; Weather->Storm = Weather->StormTarget = .1f; }
        TrailerWindowScale = 0;
        SwitchGrid(false);
        FloodGain = 14;
        PowerDome(1);
        break;
    default: break;
    }
}

// Up, and away down the walk toward the river, each in their own lane.
void ACampusGameMode::Flee(FName Who, float Wait)
{
    AActor* A = Somebody(Who);
    if (!A) return;
    auto* Stroll = A->FindComponentByClass<UStroll>();
    if (!Stroll) { Stroll = NewObject<UStroll>(A); Stroll->RegisterComponent(); }
    if (Stroll->bOnce && Stroll->Corners.Num()) return;
    const int32 Lane = GetTypeHash(Who.ToString()) % 7;
    const FVector P = A->GetActorLocation();
    // Either side of the middle of the walk, which is yours.
    const float Lanes[] = {1470, 1515, 1560, 1800, 1835, 1870, 1905}, Y = Lanes[Lane];
    Stroll->Corners.Reset();
    if (FMath::Abs(P.Y - Y) > 200) Stroll->Corners.Add({P.X - 420, FMath::Lerp(P.Y, double(Y), .8), 0});
    if (P.X > -10300) Stroll->Corners.Add({-10600, Y, 0});
    Stroll->Corners.Add({-14900. - Lane * 60, Y + (Lane % 2 ? -900 : 700), 0});
    Stroll->Next = 0;
    Stroll->bOnce = true;
    Stroll->Wait = Wait;
    Stroll->Speed = 430 + Lane * 17;
    if (auto* Body = Hero::BodyOf(A)) { Body->Motion.Look = FRotator::ZeroRotator; Body->Motion.Phone = Body->Motion.Reach = 0; Body->Take(EPose::Run, .55f, Stroll->Speed); }
    if (auto* Face = Hero::FaceOf(A)) { Face->Motion.Weight = 1; if (Fear) Face->Mood = Fear; }
    // Nobody can be trapped behind the people they are running with.
    for (auto* C : TInlineComponentArray<UPrimitiveComponent*>(A)) if (C->GetCollisionEnabled() != ECollisionEnabled::NoCollision) C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

void ACampusGameMode::BeginRun(AStudentCharacter* Player, bool bAgain)
{
    CutVoice();
    Day = EDay::Run;
    DayAge = StageAge = 0;
    HuntMask = 0;
    BiteAt = 0;
    for (auto* Z : Zombies) if (IsValid(Z)) Z->Destroy();
    Zombies.Empty();
    if (bAgain)
    {
        PlaceDayPeople();
        for (auto& P : DayPeople) if (auto* S = P.Value.IsValid() ? P.Value->FindComponentByClass<UStroll>() : nullptr) S->Corners.Reset();
        if (PanicBed) PanicBed->Stop();
        PanicBed = nullptr;
    }
    if (!PanicBed) if (USoundBase* S = FieldAudio::Load(TEXT("Panic"))) PanicBed = UGameplayStatics::SpawnSound2D(this, S, .9f);
    if (ChatterBed) ChatterBed->Stop();
    int32 K = 0;
    for (const TCHAR* Who : Fleeing) Flee(Who, .12f * (K++ % 5));
    for (const FHunt& H : Hunts) if (AActor* A = Somebody(H.Who)) A->SetActorHiddenInGame(true);
    for (auto* D : Dogs) if (IsValid(D)) D->SetActorHiddenInGame(true);
    Player->Health = 100;
    Player->Infection = Player->Held = 0;
    Player->Energy = 100;
    Player->bWinded = false;
    // On the walk, already turned the right way: the first thing seen is where to go.
    Player->SetActorLocationAndRotation({-5250, 1680, 100}, FRotator(0, 180, 0), false, nullptr, ETeleportType::TeleportPhysics);
    if (Player->GetController()) Player->GetController()->SetControlRotation(FRotator(0, 180, 0));
    Player->GetCharacterMovement()->StopMovementImmediately();
}

void ACampusGameMode::DayCineOver(ECine Was)
{
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    StageAge = 0;
    if (Was == ECine::DayOpen && bLab) DayMorning();       // skipped
    if (Was == ECine::DayTalk && Player) BeginRun(Player, false);
    if (Was == ECine::DayCards) Travel(false, ERun::Story);
}

void ACampusGameMode::TickDay(float Dt, AStudentCharacter* Player)
{
    if (Day == EDay::Waiting)
    {
        if ((DayAge += Dt) > .9f && bPropsSettled) OpenDay();
        return;
    }
    // Scenes too: a mouth follows its words, a wound its bite, and an aircraft its course.
    for (auto& P : DayPeople)
        if (auto* Face = Hero::FaceOf(P.Value.Get()))
            Face->Motion.Speech = P.Key == VoiceWho && !VoiceNow.IsNone() ? Hero::MouthAt(VoiceNow, VoiceTime) : FVector3f::ZeroVector;
    if (BiteAt > 0 && (BiteAt -= Dt) <= 0)
    {
        const FVector Neck = Hero::HeadOf(Somebody(TEXT("Kelvin"))) - FVector(0, 0, 20);
        Sound(TEXT("Impact"), Neck, 1, .8f);
        Spray(Neck, FVector(-.4f, .2f, .5f), 34, 210);
        if (USoundBase* S = Clip(TEXT("CueScare"))) UGameplayStatics::PlaySound2D(this, S, .8f);
    }
    if (Cine == ECine::DayCards)
    {
        const float U = CineShots.IsValidIndex(CineShot) ? CineTime / CineShots[CineShot].Duration : 0;
        if (CineShot == 2) FlyHelicopter(FMath::Lerp(FVector(-5900, 60, 760), FVector(-5100, 240, 2700), U * U), FRotator(-9 * U, 196, -6 * U));
        if (CineShot == 4) PowerDome(FMath::Clamp(1 - (U - .34f) * 4, 0.f, 1.f));
    }
    if (InCinematic() || !Player || Player->Health <= 0 || bCapture) return;
    DayAge += Dt;
    StageAge += Dt;
    const FVector P = Player->GetActorLocation();
    if (Day == EDay::Walk)
    {
        if (FVector::Dist2D(P, TreeSpot) < 760 || P.X > -4300)
        {
            CutVoice();
            PlayCinematic(ECine::DayTalk);
            if (!InCinematic()) BeginRun(Player, false);
            return;
        }
        for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Chats)); ++I)
        {
            const FChat& C = Chats[I];
            AActor* A = Somebody(C.Near);
            if (!A || (DayMask & (1 << I)) || !VoiceNow.IsNone() || Voices.Num() || FVector::Dist2D(P, A->GetActorLocation()) > C.Radius) continue;
            DayMask |= 1 << I;
            for (const auto& L : C.Lines) if (L.Clip) SayBy(L.Clip, L.Who, .15f);
        }
        return;
    }
    if (Day != EDay::Run) return;
    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Hunts)); ++I)
    {
        const FHunt& H = Hunts[I];
        if ((HuntMask & (1 << I)) || DayAge < H.At) continue;
        HuntMask |= 1 << I;
        if (FVector::Dist2D(P, H.From) < 500) continue;        // never out of thin air beside you
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByObjectType(Floor, H.From + FVector(0, 0, 200), H.From - FVector(0, 0, 200), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
        const int32 Before = Zombies.Num();
        SpawnZombie(Floor.ImpactPoint + FVector(0, 0, 100), H.Kind, EStrain::Drifter);
        if (Zombies.Num() == Before) continue;
        ACampusZombie* Z = Zombies.Last();
        for (const FPersonSpec& Who : Hero::DayCast())
            if (FCString::Strcmp(Who.Name, H.Who) == 0) { Z->Likeness = H.Who; Z->OwnTop = Who.Wear.Top; Z->OwnLegs = Who.Wear.Legs; Z->OwnShoes = Who.Wear.Shoes; Z->OwnPattern = Who.Wear.Pattern; Z->OwnPrint = Who.Wear.Print; }
        Z->SetActorRotation(FRotator(0, (P - H.From).Rotation().Yaw, 0));
        Z->Alert(I == 0);
    }
    if (FVector::Dist2D(P, OfficeDoor) < 170)
    {
        Day = EDay::Shut;
        CutVoice();
        if (USoundBase* S = FieldAudio::Load(TEXT("DoorShut"))) UGameplayStatics::PlaySound2D(this, S);
        if (PanicBed) PanicBed->AdjustVolume(.1f, .12f);
        PlayCinematic(ECine::DayCards);
        Score(TEXT("CueCards"), .7f);
        if (!InCinematic()) Travel(false, ERun::Story);
    }
}
