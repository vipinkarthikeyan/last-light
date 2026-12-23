// Day 44. The film's narrator broadcast for forty-one days from the Great Dome and kept its floodlights on.
// The player and his dogs are three nights behind him. This file holds what makes the campaign a story:
// voices and subtitles, light that dies chapter by chapter, the dread between fights, and the last stand.
#include "CampusGame.h"
#include "CharlesWeather.h"
#include "FieldDog.h"
#include "HeroScene.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/SpotLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundWave.h"

namespace
{
    // '|' separates subtitle cards. Content/Data/Cards.txt says when each is spoken (Tools/story_mix.py reads this table).
    struct FLine { const TCHAR* Clip; const TCHAR* Speaker; const TCHAR* Text; };
    const FLine Script[] = {
        {TEXT("jo07"), TEXT("JO"), TEXT("You can press the button, you know.|If you can hear me.|Okay. Just come.")},
        {TEXT("jo23"), TEXT("JO, BEHIND THE DOOR"), TEXT("And if you see a girl in a yellow coat...|Don't tell me.")},
        {TEXT("w03"), TEXT("TAPE, DAY 1"), TEXT("I saw her do it. The needle.|She asked me not to write it down.|And I looked at her, and she was so tired.")},
        {TEXT("w04"), TEXT("TAPE, DAY 1"), TEXT("It was one form.|It would have taken me five minutes.")},
        {TEXT("w05"), TEXT("TAPE, DAY 20"), TEXT("They come to noise.|But a light... one light, that doesn't move... they stop.|I stood next to one for half an hour.|So I need a bigger light.")},
        {TEXT("m01"), TEXT("SAM, ON A TAPE"), TEXT("It's just a scratch.|I'm not going to scare everybody over a scratch.")},
        {TEXT("eli04"), TEXT("ELI"), TEXT("That was Sam. He was my roommate.|He could have said.")},
        {TEXT("pi04"), TEXT("GUARD TWO SIX"), TEXT("...Say again?|I know that voice. I flew you out of there.|Why would you go back?")},
        {TEXT("jo10"), TEXT("JO"), TEXT("That was you. Just now. On the radio.")},
        {TEXT("jo11"), TEXT("JO"), TEXT("I know your voice. Everybody knows your voice.|Every ten minutes, for three days.")},
        {TEXT("jo12"), TEXT("JO, AND THE LOUDSPEAKER"), TEXT("Please wait where you are.")},
        {TEXT("jo13"), TEXT("JO"), TEXT("We waited. We waited because you said.")},
        {TEXT("eli05"), TEXT("ELI, VERY QUIETLY"), TEXT("Please wait where you are...|Somebody is coming for you.")},
        {TEXT("jo14"), TEXT("JO"), TEXT("I don't know what I think about you.|He kept it lit every night. It went dark when he did.")},
        {TEXT("jo15"), TEXT("JO"), TEXT("So go and turn it back on.")},
        {TEXT("w06"), TEXT("WALTER"), TEXT("Go on. Find somebody.|Good girl.")},
        {TEXT("c01"), TEXT("CHILD"), TEXT("Is it coming?")},
        {TEXT("c02"), TEXT("MOTHER"), TEXT("They said it's coming.")},
        {TEXT("a04"), TEXT("ANNOUNCEMENT"), TEXT("Attention, please. The six...|There isn't one. Keep them calm.")},
        {TEXT("a05"), TEXT("ANNOUNCEMENT"), TEXT("The six-ten bus is on its way.|Please wait where you are.")},
        {TEXT("a03"), TEXT("ANNOUNCEMENT"), TEXT("Somebody is coming for you.")},
        {TEXT("pi06"), TEXT("GUARD TWO SIX"), TEXT("I've got room, and I've got about a minute.|That light stays on as long as somebody feeds it.")},
        {TEXT("pi07"), TEXT("GUARD TWO SIX"), TEXT("Anybody else down there?")},
        {TEXT("x01"), TEXT("A STRANGER"), TEXT("Hello?|We can see a light.")},
        {TEXT("x02"), TEXT("A CHILD"), TEXT("Mum, it's on.")},
        {TEXT("jo16"), TEXT("JO, ON THE RADIO"), TEXT("Did you see her?")},
        {TEXT("jo17"), TEXT("JO, ON THE RADIO"), TEXT("Okay.|Every night?")},
        {TEXT("jo18"), TEXT("JO, ON THE RADIO"), TEXT("Then I'll listen.")},
        {TEXT("y01"), TEXT("YOU"), TEXT("Day forty-five.|There is no bus. There is a light.|If anyone's out there... answer me.")},
        {TEXT("s01"), TEXT("STUDENT"), TEXT("I have an exam at two.|I have opened the book.")},
        {TEXT("s02"), TEXT("FRIEND"), TEXT("Which page?")},
        {TEXT("s01b"), TEXT("STUDENT"), TEXT("I said I'd opened it.")},
        {TEXT("s03"), TEXT("STUDENT ON PHONE"), TEXT("No, Mum, I'm eating.|I'm eating outside.|It's beautiful. You'd love it.")},
        {TEXT("s04"), TEXT("STUDENT"), TEXT("If I get the extension, I'll sleep.|If I don't get it, I'll also sleep.")},
        {TEXT("eli10"), TEXT("ELI"), TEXT("Two midterms and a problem set. Same day.|That's not a schedule. That's a threat.")},
        {TEXT("jo20"), TEXT("JO"), TEXT("You've had three weeks.")},
        {TEXT("eli11"), TEXT("ELI"), TEXT("I've had three weeks of other deadlines.")},
        {TEXT("n01"), TEXT("NINA"), TEXT("Please don't write it up.|They'll shut me down. I'm due at nine.")},
        {TEXT("w01"), TEXT("WALTER"), TEXT("Wash it.|Go home, Nina. Get some sleep.")},
        {TEXT("n02"), TEXT("NINA"), TEXT("I made mine. Nine o'clock.|One minute to spare.")},
        {TEXT("jo21"), TEXT("JO"), TEXT("What did you do to your hand?")},
        {TEXT("n03"), TEXT("NINA"), TEXT("Needle. It's nothing.|Is it bright? It's really bright.")},
        {TEXT("jo22"), TEXT("JO"), TEXT("Nina. You're boiling.")},
        {TEXT("n04"), TEXT("NINA"), TEXT("I just need to...|I just need to finish the...")},
        {TEXT("g01"), TEXT("BYSTANDER"), TEXT("Give her room! Give her some room!")},
        {TEXT("g02"), TEXT("STUDENT"), TEXT("Somebody call someone!")},
        {TEXT("w02"), TEXT("WALTER"), TEXT("Don't hold her! Don't!")},
        {TEXT("a01"), TEXT("ANNOUNCEMENT"), TEXT("Attention, please. The six-ten bus is on its way.|Please wait where you are.|Somebody is coming for you.")},
        {TEXT("k01"), TEXT("VOICE ON FOUR"), TEXT("Day forty-one. Same channel.|If anyone's out there... answer me.")},
        {TEXT("k03"), TEXT("VOICE ON FOUR"), TEXT("Forty-one days ago, the worst thing on this campus was a deadline.|Nobody noticed. Not at first.")},
        {TEXT("k05"), TEXT("VOICE ON FOUR"), TEXT("They told us to wait for the buses.|We waited.")},
        {TEXT("k07"), TEXT("VOICE ON FOUR"), TEXT("The last helicopter... didn't even slow down.")},
        {TEXT("k08"), TEXT("VOICE ON FOUR"), TEXT("I'm not alone.|Not completely.")},
        {TEXT("k09"), TEXT("VOICE ON FOUR"), TEXT("They hear them first. Every time.")},
        {TEXT("k10"), TEXT("HIS RECORDER"), TEXT("They don't sleep. They wait.|They're in the walls... I can hear them breathing.")},
        {TEXT("k13"), TEXT("HIS RECORDER"), TEXT("There's too many... there's too many of them!")},
        {TEXT("k14"), TEXT("HIS RECORDER"), TEXT("RUN!")},
        {TEXT("k15"), TEXT("HIS LAST TAPE"), TEXT("I've done the math... I'm not going to make it.")},
        {TEXT("k16"), TEXT("HIS LAST TAPE"), TEXT("So every night... I turn the lights on.|Not for me. For whoever comes next.")},
        {TEXT("r01"), TEXT("GUARD TWO SIX"), TEXT("We see your light. We're coming.")},
        {TEXT("jo01"), TEXT("JO"), TEXT("The lights just came on. Somebody's out there.|Please. This is Jo. Room four, Field School.|I'm with Eli. He's bleeding, and he won't stop shaking.|Hurry. And please, be quiet.")},
        {TEXT("eli01"), TEXT("ELI, BEHIND THE DOOR"), TEXT("Jo. There's something outside the door.")},
        {TEXT("jo02"), TEXT("JO, BEHIND THE DOOR"), TEXT("Don't open it all the way. Just pass the kit through.")},
        {TEXT("jo03"), TEXT("JO, BEHIND THE DOOR"), TEXT("Those dogs. Those are his dogs.|The man on channel four. He used to answer me.|Three nights ago he stopped.|Now he just says the same words. Over and over.")},
        {TEXT("jo04"), TEXT("JO"), TEXT("He worked under Memorial Drive. B two.|If he left anything behind, it's down there.")},
        {TEXT("jo_left"), TEXT("JO, BEHIND THE DOOR"), TEXT("Wait. No. No, come back.|I can hear you walking away.")},
        {TEXT("jo05"), TEXT("JO"), TEXT("Listen to me. The Dome. He kept it lit. Every single night.|That's what the helicopters were following.|It went dark when he did.|Turn it back on.")},
        {TEXT("jo06"), TEXT("JO"), TEXT("We can see it! Eli, look. Look at it!|Don't let it go out!")},
        {TEXT("pi01"), TEXT("GUARD TWO SIX"), TEXT("Station on four, this is Guard two six.|I didn't think anyone was left down there.|I've got fuel for one pass. Get up to the pad.")},
        {TEXT("pi02"), TEXT("GUARD TWO SIX"), TEXT("I can't see you. There's no light down there.|I can't put her down in the dark. I'm sorry. Breaking off.")},
        {TEXT("pi03"), TEXT("GUARD TWO SIX"), TEXT("There used to be a light on that big dome. We flew home by it.|You give me that light, and I will come back for you.")},
    };
    const FLine* Find(FName Clip)
    {
        for (const FLine& L : Script) if (Clip == L.Clip) return &L;
        return nullptr;
    }
    // Start and end of every card, in seconds, measured on the recorded words.
    const TArray<float>* Times(FName Clip)
    {
        static const TMap<FName, TArray<float>> All = []
        {
            TMap<FName, TArray<float>> Out;
            TArray<FString> Rows, Cells;
            FFileHelper::LoadFileToStringArray(Rows, *(FPaths::ProjectContentDir() / TEXT("Data/Cards.txt")));
            for (const FString& Row : Rows)
            {
                Row.ParseIntoArrayWS(Cells);
                if (Cells.Num() < 3) continue;
                auto& T = Out.Add(FName(*Cells[0]));
                for (int32 I = 1; I < Cells.Num(); ++I) T.Add(FCString::Atof(*Cells[I]));
            }
            return Out;
        }();
        return All.Find(Clip);
    }
    USoundWave* LoadClip(FName Clip)
    {
        const FString N = Clip.ToString();
        return LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/Audio/Story/%s.%s"), *N, *N), nullptr, LOAD_Quiet | LOAD_NoWarn);
    }
    // Something he says when the player first gets there.
    struct FBeat { int32 Stage; FVector At; float Radius; const TCHAR* Clip; };
    const FBeat StoryScript[] = {
        {ChDock, {-20600, 26000, 0}, 500, TEXT("k09")},
        {ChPower, {-19300, 22500, 0}, 2600, TEXT("k05")},
        {ChRoomFour, {-15700, 14500, 0}, 1100, TEXT("jo07")},
        {ChRoomFour, {-14200, 13300, 0}, 700, TEXT("eli01")},
        {ChLab, {-14200, -3300, -200}, 700, TEXT("k10")},
        {ChBridge, {-16400, -12500, 0}, 2600, TEXT("k07")},
        {ChDome, {-9500, 0, 0}, 2600, TEXT("k08")},
    };
}

// ------------------------------------------------------------------ voices
void ACampusGameMode::SayBy(FName Clip, FName Who, float Delay)
{
    Voices.Add({Clip, Delay, Who});
}

void ACampusGameMode::StopVoices()
{
    Voices.Reset();
    VoiceNow = NAME_None;
    SubSpeaker.Reset();
    SubText.Reset();
    if (VoiceOut) { VoiceOut->Stop(); VoiceOut = nullptr; }
    if (EngineLoop) { EngineLoop->Stop(); EngineLoop = nullptr; }
}

void ACampusGameMode::CutVoice()
{
    Voices.Reset();
    if (VoiceOut) { VoiceOut->FadeOut(.15f, 0); VoiceOut = nullptr; }
    VoiceNow = NAME_None;
    SubSpeaker.Reset();
    SubText.Reset();
}

void ACampusGameMode::Score(FName Clip, float Gain)
{
    if (USoundWave* W = LoadClip(Clip)) UGameplayStatics::PlaySound2D(this, W, Gain);
}

void ACampusGameMode::TickVoices(float RealDt)
{
    if (!VoiceNow.IsNone())
    {
        VoiceTime += RealDt;
        if (const FLine* L = Find(VoiceNow))
        {
            TArray<FString> Cards;
            FString(L->Text).ParseIntoArray(Cards, TEXT("|"));
            const TArray<float>* T = Times(VoiceNow);
            SubText.Reset();
            if (T && T->Num() == Cards.Num() * 2)
            {
                // With the word it begins on; gone in a long silence, but never before it could be read.
                for (int32 I = 0; I < Cards.Num(); ++I)
                    if (VoiceTime >= (*T)[I * 2]) SubText = VoiceTime < FMath::Max((*T)[I * 2 + 1] + .9f, (*T)[I * 2] + .6f + Cards[I].Len() * .05f) ? Cards[I] : FString();
            }
            else
            {
                float Total = 0, Sum = 0;
                for (const FString& C : Cards) Total += C.Len() + 6;
                for (const FString& C : Cards)
                {
                    Sum += C.Len() + 6;
                    SubText = C;
                    if (VoiceTime < VoiceLength * Sum / Total) break;
                }
            }
            if (SubText.IsEmpty()) SubSpeaker.Reset(); else SubSpeaker = L->Speaker;
        }
        if (VoiceTime < VoiceLength + .35f) return;
        VoiceNow = NAME_None;
        SubSpeaker.Reset();
        SubText.Reset();
    }
    if (!Voices.Num() || (Voices[0].Wait -= RealDt) > 0) return;
    VoiceNow = Voices[0].Clip;
    VoiceWho = Voices[0].Who;
    Voices.RemoveAt(0);
    VoiceTime = 0;
    VoiceLength = 3;
    if (USoundWave* W = LoadClip(VoiceNow))
    {
        VoiceLength = W->Duration;
        // The loudspeaker is still going, a long way off, and she says it along with it.
        if (VoiceNow == TEXT("jo12") || VoiceNow == TEXT("eli05"))
            if (USoundWave* Horn = LoadClip(TEXT("a01"))) UGameplayStatics::PlaySound2D(this, Horn, .22f, 1.f, 3.6f);
        AActor* From = Somebody(VoiceWho);
        VoiceOut = From && !InCinematic() ? UGameplayStatics::SpawnSoundAttached(W, From->GetRootComponent(), NAME_None, FVector(0, 0, 140), EAttachLocation::KeepRelativeOffset, false, 1.f, 1.f, 0.f, Falloff)
            : UGameplayStatics::SpawnSound2D(this, W, 1.f);
    }
    UE_LOG(LogTemp, Display, TEXT("Voice %s %.1fs"), *VoiceNow.ToString(), VoiceLength);
}

// ------------------------------------------------------------------ light, chapter by chapter
void ACampusGameMode::SetMood()
{
    if (!Weather) return;
    TrailerWindowScale = 1;
    if (Run == ERun::Explore) { Weather->DayTarget = Weather->StormTarget = -1; return; }
    if (Run == ERun::Waves)
    {
        const float Hours[] = {.42f, .42f, .24f, .11f, .03f, 0, 0};
        Weather->DayTarget = Hours[FMath::Clamp(Wave, 0, 6)];
        Weather->StormTarget = -1;
    }
    else
    {
        // Sundown at the dock; dark by the time the students are reached; storm on the bridge; clear for the light.
        const FChapterInfo& C = Chapter(Stage);
        Weather->DayTarget = C.Day;
        Weather->StormTarget = C.Storm;
        // The grid is down: a few windows at dusk, and by nightfall next to nothing. The Dome must be the only light.
        TrailerWindowScale = C.Windows;
    }
    FParse::Value(FCommandLine::Get(), TEXT("Day="), Weather->DayTarget);
}

// ------------------------------------------------------------------ sets
void ACampusGameMode::BuildStorySet()
{
    for (auto* A : StorySet) if (IsValid(A)) A->Destroy();
    StorySet.Reset();
    Floods.Reset();
    FloodPower.Reset();
    if (Run != ERun::Story && !(Run == ERun::Explore && FParse::Param(FCommandLine::Get(), TEXT("StorySet")))) return;     // the flag is for stills
    UWorld* W = GetWorld();
    auto Glow = [](AActor* A, const FVector& At, FLinearColor Color, float Power, float Radius)
    {
        auto* L = NewObject<UPointLightComponent>(A);
        L->SetupAttachment(A->GetRootComponent());
        L->SetRelativeLocation(At);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Power);
        L->SetLightColor(Color);
        L->SetAttenuationRadius(Radius);
        L->SetCastShadows(false);
        L->RegisterComponent();
    };
    // Room Four's supply closet, where Jo and Eli have shut themselves in. The door never opens on camera:
    // light under it, a barricade against it, and two voices.
    {
        AActor* A = Hero::NewActor(W, {-14625, 12935, -6});
        StorySet.Add(A);
        Hero::FMeshData Walls, Door, Steel, Lit;
        Walls.Box({0, 5, 122}, {104, 62, 122});
        Steel.Box({-52, -60, 108}, {5, 5, 108});
        Steel.Box({52, -60, 108}, {5, 5, 108});
        Steel.Box({0, -60, 219}, {57, 5, 5});
        Door.Box({0, -58, 111}, {47, 3, 105});
        Steel.Box({0, -62, 24}, {44, 1.2, 17});
        Steel.Tube({36, -62, 100}, {36, -72, 100}, 2, 2, 10, true);
        Steel.Tube({37, -71, 100}, {22, -71, 100}, 1.4, 1.4, 10, true);
        Lit.Box({0, -61, 3}, {46, 1, 2});
        auto* Paint = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Interior")), A);
        if (Paint)
        {
            Paint->SetVectorParameterValue(TEXT("Tint"), FLinearColor(2.5f, 2.5f, 2.3f));
            Paint->SetScalarParameterValue(TEXT("Desaturate"), 1);
            Paint->SetScalarParameterValue(TEXT("GrimeStrength"), .5f);
            Paint->SetScalarParameterValue(TEXT("FloorZ"), -6);
        }
        Hero::Emit(A, Walls, Paint, true);
        auto* Wood = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Interior")), A);
        const TCHAR* Maps[][2] = {{TEXT("BaseColorTex"), TEXT("Color")}, {TEXT("NormalTex"), TEXT("Normal")}, {TEXT("RoughnessTex"), TEXT("Rough")}};
        if (Wood)
        {
            for (auto& M : Maps)
                if (auto* T = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Derived/DoorWood/T_DoorWood_%s.T_DoorWood_%s"), M[1], M[1]), nullptr, LOAD_Quiet | LOAD_NoWarn))
                    Wood->SetTextureParameterValue(M[0], T);
            Wood->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.5f, .4f, .32f));
            Wood->SetScalarParameterValue(TEXT("TileSize"), 600);
        }
        Hero::Emit(A, Door, Wood, true);
        Hero::Emit(A, Steel, Hero::Paint(A, {.3f, .31f, .32f}, .85f, .32f), false);
        auto* Bulb = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), A);
        Bulb->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, .62f, .28f));
        Bulb->SetScalarParameterValue(TEXT("Intensity"), 9);
        Hero::Emit(A, Lit, Bulb, false);
        Glow(A, {0, -78, 6}, {1, .62f, .28f}, 9, 260);
        if (auto* Blood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Megascans/Decals/blood_stain_shdvfihc/MI_blood_stain_shdvfihc.MI_blood_stain_shdvfihc"), nullptr, LOAD_Quiet | LOAD_NoWarn))
            UGameplayStatics::SpawnDecalAtLocation(W, Blood, {12, 34, 48}, {-14612, 12873, 108}, FRotator(0, 90, 20), 0);
    }
    // The Dome's generator, on the lawn before the steps, and the man who ran it.
    {
        const FVector G(300, 0, 0);
        FHitResult Hit;
        const FVector At = W->LineTraceSingleByChannel(Hit, G + FVector(0, 0, 300), G - FVector(0, 0, 300), ECC_Visibility) ? Hit.ImpactPoint : G;
        AActor* A = Hero::NewActor(W, At);
        StorySet.Add(A);
        Hero::FMeshData Body, Frame, Dark, Cable, Lamp;
        // A towable set with its covers on: pressed side doors, louvres at both ends, tank, silencer and a
        // control panel whose gauges still have glass in them.
        Hero::FMeshData Steel, Label, Dial;
        Body.Box({0, 0, 70}, {89, 41, 34});
        Body.Box({0, 0, 106}, {93, 45, 3});                                     // rain lid, proud all round
        Steel.Box({0, 0, 33}, {98, 47, 4});                                       // skid tray
        for (int S : {-1, 1})
        {
            for (int J : {-1, 1}) if (S > 0 || J < 0) Body.Box({J * 44., S * 42.4, 70}, {40, 1.6, 29});
            for (int J : {-1, 1})
            {
                if (S < 0 && J > 0) continue;                                      // the panel side
                for (int I = 0; I < 7; ++I) Dark.Box({J * 44., S * 44.2, 58. + I * 4.6}, {27, .5, 1.3});
                for (int I = 0; I < 7; ++I) Body.Box({J * 44., S * 44.8, 60. + I * 4.6}, {28, 1.2, .7});
                for (double Z : {48., 92.}) Steel.Box({J * 82., S * 44.4, Z}, {2.4, 1.6, 4});
                Steel.Box({J * 44. - J * 36, S * 45., 70}, {1.6, 2, 5});
            }
            for (int J : {-1, 1}) for (int I = 0; I < 6; ++I)                       // rivets along the lid
                Steel.Box({J * (12. + I * 15), S * 45.4, 106}, {.8, .8, .8});
        }
        for (int E : {-1, 1})
        {
            Dark.Box({E * 89.4, 0, 70}, {.8, 32, 25});
            for (int I = 0; I < 9; ++I) Steel.Box({E * 91., 0, 47. + 5.8 * I}, {1.4, 33, 1.2});
        }
        Dark.Box({44, -42.6, 72}, {38, 1.4, 27});                                  // control panel
        for (int I = 0; I < 3; ++I)
        {
            const FVector C(22. + I * 22, -44, 86);
            Steel.Tube(C, C - FVector(0, 1.6, 0), 8.4f, 8.4f, 20, true);
            Dial.Tube(C - FVector(0, 1.2, 0), C - FVector(0, 1.9, 0), 7.1f, 7.1f, 20, true);
            Dark.Box(C + FVector(-1.6 + I, -2.1, 1.2), {.4, .2, 4.2});
        }
        for (int I = 0; I < 4; ++I)
        {
            Steel.Tube({17. + I * 10, -44, 62}, {17. + I * 10, -47, 62}, 2.f, 1.6f, 10, true);
            Label.Box({17. + I * 10, -44.2, 68}, {3.4, .3, 1.1});
        }
        for (double X : {58., 74.}) Dark.Tube({X, -43, 60}, {X, -47.5, 60}, 6, 6, 14, true);
        for (int I = 0; I < 9; ++I)                                                 // the hazard stripe along the tray
            Label.Box({-88. + I * 22, -47.3, 33}, {5.5, .5, 3.6});
        Steel.Tube({30, -14, 109}, {30, -14, 113}, 5, 5, 14, true);                 // filler cap
        Steel.Tube({30, -14, 113}, {30, -14, 115}, 6.4f, 6.4f, 14, true);
        Steel.Tube({-74, -10, 116}, {-22, -10, 116}, 9, 9, 16, true);               // silencer, under the stack
        for (int J : {-1, 1}) Steel.Box({-48. + J * 18, -10, 110}, {1.5, 7, 4});
        Dark.Box({-134, 0, 21}, {30, 3.5, 3.5});                                     // drawbar and hitch
        Steel.Box({-166, 0, 22}, {5, 5, 4});
        Hero::Emit(A, Steel, Hero::Paint(A, {.12f, .125f, .13f}, .8f, .42f), true);
        Hero::Emit(A, Label, Hero::Paint(A, {.55f, .5f, .4f}, 0, .6f), false);
        Hero::Emit(A, Dial, Hero::Paint(A, {.5f, .5f, .46f}, 0, .18f), false);
        for (int S : {-1, 1})
        {
            Frame.Tube({-104, S * 52., 20}, {104, S * 52., 20}, 4, 4, 10, true);
            Frame.Tube({-104, S * 52., 126}, {104, S * 52., 126}, 3, 3, 10, true);
            for (int J : {-1, 1})
            {
                Frame.Tube({J * 104., S * 52., 20}, {J * 104., S * 52., 126}, 3, 3, 10, true);
                Dark.Tube({J * 70., S * 60., 16}, {J * 70., S * 72., 16}, 16, 16, 18, true);
            }
        }
        Frame.Tube({-50, -10, 122}, {-50, -10, 168}, 4, 4, 12, true);
        Lamp.Tube({67, -44, 70}, {67, -47, 70}, 2.6f, 2.2f, 12, true);
        for (int I = 0; I < 12; ++I)      // the feed to the Dome, snaking up the path
            Cable.Tube({100. + I * 160, 14. * FMath::Sin(I * 1.7), 3}, {260. + I * 160, 14. * FMath::Sin((I + 1) * 1.7), 3}, 3, 3, 7, false);
        Hero::Emit(A, Body, Hero::Surfaced(A, TEXT("beige_wall_002"), {.95f, .4f, .09f}, 130, .7f), true);
        Hero::Emit(A, Frame, Hero::Mat(TEXT("MI_RustyMetal")), true);
        Hero::Emit(A, Dark, Hero::Paint(A, {.015f, .016f, .018f}, .1f, .6f), false);
        Hero::Emit(A, Cable, Hero::Paint(A, {.01f, .01f, .011f}, 0, .55f), false);
        auto* Red = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), A);
        Red->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, .05f, .01f));
        Red->SetScalarParameterValue(TEXT("Intensity"), 6);
        Hero::Emit(A, Lamp, Red, false);
        Glow(A, {67, -62, 72}, {1, .07f, .02f}, 3, 200);
        if (UStaticMesh* M = Hero::Prop(TEXT("vintage_suitcase"))) StorySet.Add(Hero::Place(W, M, At + FVector(-60, -190, 0), FRotator(0, 24, 0), false));
        FActorSpawnParameters P;
        P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if (auto* Man = W->SpawnActor<ACampusZombie>(At + FVector(40, -170, 90), FRotator(0, 70, 0), P))
        {
            Man->MakeCorpse(Rand);
            StorySet.Add(Man);
        }
    }
    // Under the bridge: nine beds along the abutment, nine cups, nine names on strips of tape. Seven are crossed out.
    {
        AActor* A = Hero::NewActor(W, {-14834, -18230, -6});
        StorySet.Add(A);
        FRandomStream R(9);
        const TCHAR* Names[] = {TEXT("SAM"), TEXT("PRIYA"), TEXT("MARCUS"), TEXT("LENA"), TEXT("JO"), TEXT("ELI"), TEXT("TOMAS"), TEXT("DEV"), TEXT("ANA")};
        Hero::FMeshData Mat, Wool[3], Cup, Strip, Ink, Gauze;
        for (int32 I = 0; I < 9; ++I)
        {
            const double Y = -50 - 108. * I, Turn = R.FRandRange(-5, 5);
            Mat.Box({-112 + Turn, Y, 3}, {96, 33, 3});
            // A blanket thrown back, in soft ridges.
            auto& B = Wool[I % 3];
            constexpr int32 Nx = 26, Ny = 14;
            const double X0 = -190 + R.FRandRange(-10, 10), Long = R.FRandRange(92, 150), Seed = R.FRandRange(0, 90);
            auto High = [&](double U, double V) { return 7.5 + 5.5 * FMath::Abs(FMath::PerlinNoise2D(FVector2D(U * 5 + Seed, V * 3))) + 7 * FMath::Exp(-FMath::Square((U - .93) / .07)) - 6 * FMath::Square(FMath::Square(2 * V - 1)); };
            const int32 Base = B.V.Num();
            for (int32 P = 0; P <= Nx; ++P)
                for (int32 Q = 0; Q <= Ny; ++Q)
                {
                    const double U = double(P) / Nx, V = double(Q) / Ny, E = .02;
                    B.Vert({X0 + U * Long, Y - 38 + V * 76, High(U, V)}, FVector(-(High(U + E, V) - High(U - E, V)) / (2 * E * Long), -(High(U, V + E) - High(U, V - E)) / (2 * E * 76), 1).GetSafeNormal());
                }
            for (int32 P = 0; P < Nx; ++P)
                for (int32 Q = 0; Q < Ny; ++Q)
                {
                    const int32 K = Base + P * (Ny + 1) + Q;
                    B.Quad(K, K + Ny + 1, K + Ny + 2, K + 1);
                    B.Quad(K + 1, K + Ny + 2, K + Ny + 1, K);
                }
            const FVector2D Mug[] = {{0, 0}, {3.9, 0}, {4.1, .5}, {4.1, 9}, {3.7, 9}, {3.5, 1}, {0, 1}};
            Cup.Lathe({-26. + R.FRandRange(-5, 5), Y + 44, 0}, Mug, 24);
            // The tape on the stone, and the name.
            Strip.Box({-10.6, Y, 96}, {.3, 27, 6});
            Hero::Sign(A, {-11.6, Y, 96}, 180, Names[I], 10, FColor(14, 14, 18));
            if (I != 4 && I != 5) Ink.Box({-11.9, Y, 96}, {.15, 22, .7});
        }
        Gauze.Box({-34, -62, 8}, {9, 5, 1.6});               // what Sam kept under the pillow
        Gauze.Tube({-46, -48, 7.5}, {-46, -40, 7.5}, 3.2f, 3.2f, 18, true);
        Hero::Emit(A, Mat, Hero::Paint(A, {.03f, .045f, .06f}, 0, .9f), false);
        const FLinearColor Dye[] = {{.075f, .07f, .06f}, {.06f, .034f, .029f}, {.035f, .05f, .045f}};
        for (int32 I = 0; I < 3; ++I) Hero::Emit(A, Wool[I], Hero::Paint(A, Dye[I], 0, .97f), false);
        Hero::Emit(A, Cup, Hero::Paint(A, {.35f, .34f, .31f}, 0, .4f), false);
        Hero::Emit(A, Strip, Hero::Paint(A, {.42f, .38f, .26f}, 0, .75f), false);
        Hero::Emit(A, Ink, Hero::Paint(A, {.2f, .01f, .008f}, 0, .7f), false);
        Hero::Emit(A, Gauze, Hero::Paint(A, {.3f, .16f, .11f}, 0, .95f), false);
        // One torch left standing on its end, nearly flat.
        Glow(A, {-150, -20, 40}, {1, .66f, .34f}, 5, 420);
    }
    // His first two tapes, where he left them in B2.
    {
        AActor* A = Hero::NewActor(W, {-14200, -5400, -460});
        StorySet.Add(A);
        Hero::FMeshData Case, Face, Reel;
        for (int32 I = 0; I < 2; ++I)
        {
            const FVector T = I ? FVector(-300, 220, 109) : FVector(250, 712, 71);
            if (!I) { Case.Box({250, 712, 68}, {24, 20, 2}); for (int J : {-1, 1}) for (int K : {-1, 1}) Case.Box({250 + J * 20., 712 + K * 16., 33}, {2, 2, 33}); }      // a stool to put it on
            Case.Box(T + FVector(0, 0, 3), {9, 13, 3});
            Face.Box(T + FVector(I ? 2 : -2, 0, 6.2), {4, 9, .2});
            for (int J : {-1, 1}) Reel.Tube(T + FVector(I ? 2 : -2, J * 4., 6.3), T + FVector(I ? 2 : -2, J * 4., 6.6), 1.6f, 1.6f, 16, true);
            Hero::Sign(A, T + FVector(I ? 9.4 : -9.4, 0, 3), I ? 0 : 180, I ? TEXT("DAY 20") : TEXT("DAY 1"), 4.4f, FColor(230, 220, 190));
            Glow(A, T + FVector(0, 0, 26), {1, .5f, .18f}, 1.6f, 130);
        }
        Hero::Emit(A, Case, Hero::Paint(A, {.03f, .031f, .033f}, .2f, .5f), false);
        Hero::Emit(A, Face, Hero::Paint(A, {.4f, .36f, .25f}, 0, .6f), false);
        Hero::Emit(A, Reel, Hero::Paint(A, {.02f, .02f, .02f}, 0, .5f), false);
    }
    BuildFloods();
}

// The floods round the Dome, dark until the generator turns over, or until the court is won.
void ACampusGameMode::BuildFloods()
{
    UWorld* W = GetWorld();
    auto Flood = [&](const FVector& From, const FVector& Target, float Power, float Radius, float Cone)
    {
        auto* Spot = W->SpawnActor<ASpotLight>(From, (Target - From).Rotation());
        auto* L = CastChecked<USpotLightComponent>(Spot->GetLightComponent());
        L->SetMobility(EComponentMobility::Movable);
        // A spawned ASpotLight adds its own -90 pitch to the spawn rotation; aim it after the fact.
        Spot->SetActorRotation((Target - From).Rotation());
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetLightColor({1, .93f, .82f});
        L->SetIntensity(0);
        L->SetAttenuationRadius(Radius);
        L->SetOuterConeAngle(Cone);
        L->SetInnerConeAngle(Cone * .55f);
        L->SetCastShadows(false);
        L->SetSpecularScale(0);
        L->SetVolumetricScatteringIntensity(.03f);
        StorySet.Add(Spot);
        Floods.Add(L);
        FloodPower.Add(Power);
    };
    const FVector Drum(6500, 0, 0);
    // Uplights only: a ring on the roof washes the drum, a second on its cornice the steps and the saucer. What
    // misses the stone goes into the sky, where a helicopter can see it.
    for (int K = 0; K < 12; ++K)
    {
        const FVector Dir(FMath::Cos(PI / 12 + K * PI / 6), FMath::Sin(PI / 12 + K * PI / 6), 0);
        Flood(Drum + Dir * 3300 + FVector(0, 0, 2640), Drum + Dir * 1750 + FVector(0, 0, 3450), 190, 5200, 44);
        if (K % 2) Flood(Drum + Dir * 2050 + FVector(0, 0, 3850), Drum - Dir * 200 + FVector(0, 0, 4560), 170, 4200, 50);
    }
    // And the face it shows the court: the columns from the forecourt, the attic from the lawn.
    for (int S : {-1, 1})
    {
        Flood({-300, S * 900., 40}, {2700, S * 700., 1200}, 200, 6500, 34);
        Flood({-1400, S * 2300., 60}, {3400, S * 300., 2300}, 620, 9500, 20);
    }
}

void ACampusGameMode::PowerDome(float P)
{
    Grid = P;
    // Each lamp catches in turn with a generator's stutter.
    for (int32 I = 0; I < Floods.Num(); ++I)
        if (Floods[I])
        {
            const float On = FMath::Clamp((P * 1.35f - I * 1.15f / Floods.Num()) * 5.f, 0.f, 1.f);
            const float Stutter = On > 0 && On < 1 && FMath::PerlinNoise1D(Elapsed * 9.f + I * 3.1f) > .1f ? .15f : 1.f;
            Floods[I]->SetIntensity(FloodPower[I] * On * Stutter * FloodGain);
        }
    const bool bThrow = Mem == EMem::LastNight || Mem == EMem::First;
    if (bThrow && !Wash)
    {
        // The stone is brighter than anything else for a mile. It lights the faces that look at it, and lays the trees' shadows down the lawn.
        AActor* A = Hero::NewActor(GetWorld(), {2050, 0, 2500});
        Wash = NewObject<USpotLightComponent>(A);
        Wash->SetupAttachment(A->GetRootComponent());
        Wash->SetWorldLocationAndRotation({2050, 0, 2500}, FRotator(-21, 180, 0));
        Wash->SetIntensityUnits(ELightUnits::Candelas);
        Wash->SetOuterConeAngle(62);
        Wash->SetInnerConeAngle(18);
        Wash->SetAttenuationRadius(14000);
        Wash->SetSourceRadius(90);
        Wash->SetLightColor({1, .93f, .8f});
        Wash->SetVolumetricScatteringIntensity(.35f);
        Wash->SetSpecularScale(.45f);
        Wash->SetCastShadows(true);
        Wash->RegisterComponent();
    }
    if (Wash) { Wash->SetIntensity(14000 * P * P); Wash->SetVisibility(bThrow && P > .01f); }
    if (bCapture && Floods.Num()) UE_LOG(LogTemp, Display, TEXT("Dome P %.2f, last flood %.0f"), P, Floods.Last()->Intensity);
}

// ------------------------------------------------------------------ chapters
void ACampusGameMode::StoryBeats(const FVector& P)
{
    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(StoryScript)); ++I)
    {
        const FBeat& B = StoryScript[I];
        if (B.Stage != Stage || (BeatMask & (1 << I)) || FVector::Dist2D(P, B.At) > B.Radius) continue;
        BeatMask |= 1 << I;
        Say(B.Clip);
        if (FCString::Strcmp(B.Clip, TEXT("eli01")) == 0)
            for (int K = 0; K < 2; ++K) Sound(TEXT("Impact"), {-14625, 12890, 90}, .35f, .55f + .06f * K);
    }
}

// The dock is a trap: something falls over in the dark of the open boat bay, and they come out along its gangplank.
void ACampusGameMode::SpringDock()
{
    CutVoice();
    Score(TEXT("CueScare"), .8f);
    const FVector Door(-20960, 27683, -60), Float(-21235, 27683, -60);
    Sound(TEXT("Impact"), Door, 1.f, .5f);
    for (auto* D : Dogs) if (IsValid(D)) Sound(TEXT("DogGrowl"), D->GetActorLocation(), .8f, D->IsHusky() ? 1.1f : .92f);
    const double Depth[] = {-20850, -20720, -20590};
    for (int32 K = 0; K < 3; ++K)
    {
        FHitResult Floor;
        const FVector At(Depth[K], 27672 + 22 * (K - 1), -20);
        if (!GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0, 0, 260), ECC_Pawn)) continue;
        const int32 Before = Zombies.Num();
        SpawnZombie(Floor.ImpactPoint + FVector(0, 0, 100), K ? EZombieKind::Crawler : EZombieKind::Walker, EStrain::Drifter);
        if (Zombies.Num() == Before) continue;
        Zombies.Last()->Way = {Door, Float};
        Zombies.Last()->SetActorRotation(FRotator(0, 180, 0));
        Zombies.Last()->Alert(K == 0);
    }
}

// Nine beds, and the ones who had them. They were lying at the dark end the whole time.
void ACampusGameMode::SpringNine()
{
    Score(TEXT("CueScare"), .9f);
    for (int32 I = 0; I < 4; ++I)
    {
        const FVector At(-15010 - 90 * (I % 2), -19950 - 150 * I, 60);
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0, 0, 200), ECC_Pawn)) continue;
        const int32 Before = Zombies.Num();
        SpawnZombie(Floor.ImpactPoint + FVector(0, 0, 100), I == 1 ? EZombieKind::Runner : I == 3 ? EZombieKind::Crawler : EZombieKind::Walker, EStrain::Drifter);
        if (Zombies.Num() > Before) Zombies.Last()->Alert(I == 0);
    }
    Sound(TEXT("Rasp"), {-15050, -19950, 90}, 1.f, .8f);
}

// The recorder ends on one word, and the lab goes dark.
void ACampusGameMode::SpringLab()
{
    CutVoice();
    Say(TEXT("k13"), .5f);
    Say(TEXT("k14"));
    LabTrap = 6.4f;
}

void ACampusGameMode::TickLabTrap(float Dt)
{
    if (LabTrap <= 0) return;
    const float Was = LabTrap;
    LabTrap -= Dt;
    auto Lights = [this](float Power)
    {
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            TInlineComponentArray<UPointLightComponent*> L(*It);
            for (auto* C : L)
                if (C->ComponentHasTag("GridLight") && C->GetComponentLocation().Z < -50) C->SetIntensity(Power);
        }
    };
    if (LabTrap > 1.2f && LabTrap < 3.4f) Lights(FMath::PerlinNoise1D(Elapsed * 14) > 0 ? 265.f : 20.f);
    if (Was > 1.2f && LabTrap <= 1.2f)
    {
        Lights(0);
        Score(TEXT("CueScare"), 1);
        for (int I = 0; I < 4; ++I)
            SpawnZombie({-14330.f + 88 * I, -4150.f + 60 * (I % 2), -355}, EZombieKind::Runner, I % 2 ? EStrain::Hunter : EStrain::Stalker);
    }
}

void ACampusGameMode::BeginDome(AStudentCharacter* Player)
{
    SaveChapter(Player);
    Spool = SpoolTime;
    Player->Ammo += 60;
    Player->Flares = FMath::Max(Player->Flares, 3);
    Say(TEXT("k15"), 1.5f);
    Say(TEXT("k16"), .8f);
    Announce(TEXT("KEEP THE GENERATOR RUNNING"), 5);
    if (USoundWave* W = LoadClip(TEXT("Generator"))) EngineLoop = UGameplayStatics::SpawnSoundAtLocation(this, W, {300, 0, 80}, FRotator::ZeroRotator, .7f, .82f, 0, Falloff);
}

void ACampusGameMode::TickDome(float Dt, AStudentCharacter* Player)
{
    if (Spool <= 0) return;
    const float Was = Spool;
    // It only runs while somebody stays with it.
    const bool bNear = FVector::Dist2D(Player->GetActorLocation(), {300, 0, 0}) < 2600;
    if (Stall >= 0)
    {
        // Dead engine, dark Dome. Someone has to turn their back on the court and hold the starter.
        StallAge += Dt;
        const bool bHeld = Player->bInteracting && Player->CanAct() && FVector::Dist2D(Player->GetActorLocation(), {300, 0, 0}) < 330;
        const float Before = Stall;
        Stall = bHeld ? Stall + Dt : FMath::Max(0.f, Stall - Dt * .5f);
        if (bHeld && FMath::Fmod(Before, .6f) > FMath::Fmod(Stall, .6f)) Sound(TEXT("Impact"), {300, 0, 80}, .5f, .5f);
        const float Cough = bHeld ? .35f + .25f * FMath::PerlinNoise1D(Elapsed * 11) : FMath::Max(.01f, .6f - StallAge * .5f);
        if (EngineLoop) { EngineLoop->SetPitchMultiplier(FMath::Max(.2f, Cough + .15f)); EngineLoop->SetVolumeMultiplier(FMath::Clamp(Cough, .02f, 1.f)); }
        PowerDome(bHeld && FMath::PerlinNoise1D(Elapsed * 13) > .25f ? .3f : FMath::Max(0.f, .5f - StallAge * .7f));
        if (Stall < StallTime) return;
        Stall = -1;
        if (EngineLoop) EngineLoop->SetVolumeMultiplier(1);
        Score(TEXT("CueOpen"), .8f);
        Announce(TEXT("IT'S RUNNING"), 3);
    }
    if (bNear) Spool -= Dt;
    if (Was > StallAt && Spool <= StallAt)
    {
        Stall = StallAge = 0;
        CutVoice();
        Score(TEXT("CueScare"), 1);
        Announce(TEXT("THE ENGINE HAS DIED"), 3);
        SpawnTimer = 0;
        // Most people reach this moment with an empty gun, and the crowd is already on the steps.
        Player->Ammo += 48;
        Notify(TEXT("THE LAST MAGAZINES    +48 ROUNDS"));
    }
    if (EngineLoop) EngineLoop->SetPitchMultiplier(FMath::Lerp(1.12f, .8f, Spool / SpoolTime));
    PowerDome(1 - Spool / SpoolTime);
    if (Was > 21 && Spool <= 21 && bSaved) Say(TEXT("jo06"));
    if (Spool > 0) return;
    // Every one of them stops, and turns to look at it.
    Spool = 0;
    PowerDome(1);
    static const bool bVerify = FParse::Param(FCommandLine::Get(), TEXT("VerifyExpedition"));
    if (bVerify) { bWon = true; Phase = EPhase::Won; }      // the check ends here; the story has a morning still to come
    Flyout = 15;
    BannerTime = ToastTime = 0;
    for (auto* Z : Zombies)
        if (IsValid(Z) && Z->IsAlive()) Z->SetActorRotation(FRotator(0, (FVector(6500, 0, 0) - Z->GetActorLocation()).Rotation().Yaw, 0));
    // Nothing left over from the fight talks across the finale; the answer from the air comes last.
    Voices.Reset();
    if (VoiceOut) { VoiceOut->FadeOut(.6f, 0); VoiceOut = nullptr; }
    VoiceNow = NAME_None;
    SubSpeaker.Reset();
    SubText.Reset();
    Score(TEXT("CueLight"), .95f);
    Say(TEXT("r01"), 5.5f);
    PlayCinematic(ECine::Light);
}

// ------------------------------------------------------------------ dread
// The infected come in packs with quiet between them. Pressure builds with wounds and close bodies; once it
// peaks they are held back long enough to breathe, and the quiet is where the player is worked on.
void ACampusGameMode::TickPressure(float Dt, AStudentCharacter* Player)
{
    int32 Close = 0;
    for (auto* Z : Zombies)
        if (IsValid(Z) && Z->IsAlive() && Z->bAware && FVector::Dist(Z->GetActorLocation(), Player->GetActorLocation()) < 1100) ++Close;
    Pressure += FMath::Max(0.f, LastHealth - Player->Health) * .022f + Close * .035f * Dt;
    if (!Close) Pressure -= .05f * Dt;
    Pressure = FMath::Clamp(Pressure, 0.f, 1.2f);
    LastHealth = Player->Health;
    Calm = Close ? 0 : Calm + Dt;
    if (Pressure >= 1 && Relief <= 0) { Relief = 20; Pressure = .2f; }
    Relief -= Dt;
}

void ACampusGameMode::TickDread(float Dt, AStudentCharacter* Player)
{
    const FVector Eye = Player->Camera->GetComponentLocation(), Look = Player->GetControlRotation().Vector();
    // The torch dies for a second or two. It always comes back.
    if (TorchFail > 0)
    {
        TorchFail -= Dt;
        Player->TorchPower = TorchFail <= 0 ? 1.f : TorchFail < .35f ? (FMath::Fmod(TorchFail, .12f) < .06f ? .7f : 0.f) : 0.f;
        if (TorchFail <= 0 && bTorchFace)
        {
            bTorchFace = false;
            FHitResult Floor;
            const FVector At = Player->GetActorLocation() + Look.GetSafeNormal2D() * 640;
            FCollisionQueryParams Q;
            Q.AddIgnoredActor(Player);
            if (!GetWorld()->LineTraceTestByChannel(Eye, At + FVector(0, 0, 40), ECC_Visibility, Q)
                && GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 80), At - FVector(0, 0, 260), ECC_Pawn, Q))
            {
                SpawnZombie(Floor.ImpactPoint + FVector(0, 0, 102), EZombieKind::Runner, EStrain::Stalker);
                Score(TEXT("CueScare"), .95f);
            }
        }
    }
    // A figure that is only there until you look away.
    if (Watcher.IsValid())
    {
        const FVector To = Watcher->GetActorLocation() - Eye;
        const bool bSeen = FVector::DotProduct(Look, To.GetSafeNormal()) > .8f;
        WatcherSeen += bSeen ? Dt : 0;
        if (To.Size() < 900) { Watcher->bWatcher = false; Watcher->Alert(true); Watcher.Reset(); }
        else if ((WatcherSeen > .7f && !bSeen && FVector::DotProduct(Look, To.GetSafeNormal()) < .45f) || To.Size() > 6000)
        {
            Zombies.Remove(Watcher.Get());
            Watcher->Destroy();
            Watcher.Reset();
        }
        return;
    }
    if (Calm < 9 || Stage == ChDock || Spool > 0 || LabTrap > 0 || !VoiceNow.IsNone() || (DreadTimer -= Dt) > 0) return;
    DreadTimer = Rand.FRandRange(17, 31);
    const FVector Back = Player->GetActorLocation() - Look.GetSafeNormal2D() * 420;
    switch (DreadStep++ % 4)
    {
    case 0:   // footsteps that stop when you do
        for (int I = 0; I < 3; ++I)
        {
            FTimerHandle H;
            GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Back, Look, I]
                { Sound(I < 2 ? TEXT("Step") : TEXT("Rasp"), Back + Look.GetSafeNormal2D() * (90 * I), I < 2 ? .9f : .5f, .8f); }), .42f * (I + 1), false);
        }
        break;
    case 1:
    {
        const FRotator Side(0, Player->GetControlRotation().Yaw + (Rand.FRand() < .5f ? -17 : 17), 0);
        for (float D : {2700.f, 2200.f, 1700.f})
        {
            FHitResult Floor;
            FCollisionQueryParams Q;
            Q.AddIgnoredActor(Player);
            const FVector At = Player->GetActorLocation() + Side.Vector() * D;
            if (!GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 250), At - FVector(0, 0, 400), ECC_Pawn, Q) || Floor.ImpactNormal.Z < .85f
                || GetWorld()->LineTraceTestByChannel(Eye, Floor.ImpactPoint + FVector(0, 0, 150), ECC_Visibility, Q)) continue;
            const int32 Before = Zombies.Num();
            SpawnZombie(Floor.ImpactPoint + FVector(0, 0, 102), EZombieKind::Walker, EStrain::Drifter);
            if (Zombies.Num() == Before) break;
            Watcher = Zombies.Last();
            Watcher->MakeLurker();
            Watcher->bWatcher = true;
            WatcherSeen = 0;
            break;
        }
        break;
    }
    case 2:   // the dogs know first
    {
        const FVector Far = Player->GetActorLocation() + FRotator(0, Rand.FRandRange(0, 360), 0).Vector() * 1900;
        for (auto* D : Dogs) if (IsValid(D)) Sound(TEXT("DogGrowl"), D->GetActorLocation(), .75f, D->IsHusky() ? 1.1f : .92f);
        Sound(TEXT("Cry"), Far, .8f, .62f);
        break;
    }
    default:
        if (Player->Flashlight->IsVisible())
        {
            TorchFail = 1.9f;
            bTorchFace = Stage >= ChLab && Player->Health > 45 && Rand.FRand() < .5f;
            Sound(TEXT("Rasp"), Back, .4f, .7f);
        }
    }
}
