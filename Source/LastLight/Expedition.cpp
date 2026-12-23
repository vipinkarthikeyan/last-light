#include "CampusGame.h"
#include "HeroScene.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SpotLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"

namespace
{
ACampusGameMode* RulesFor(AActor* A) { return A->GetWorld()->GetAuthGameMode<ACampusGameMode>(); }
// One row per chapter, in the order of EChapter. A new chapter is a name there and a row here.
const FChapterInfo Chapters[]={
    // where, reach, daylight, storm, lit windows, objective, prompt
    {{-21370,26000,-45},238,.26f,.05f,.5f,TEXT("Follow the voice to the dock"),TEXT("HOLD E")},
    {{-17990,16700,85},238,.15f,.12f,.3f,TEXT("Restart the power on Memorial Drive"),TEXT("HOLD E")},
    {{-14625,12760,86},238,.05f,.2f,.16f,TEXT("Find Jo and Eli in Room Four"),TEXT("HOLD E")},
    {{-14200,-5400,-369},238,0,.5f,.08f,TEXT("Search his lab under Memorial Drive"),TEXT("HOLD E    PLAY HIS LAST TAPE")},
    {{-15110,-18900,85},190,0,.85f,.07f,TEXT("Look for survivors under the bridge"),TEXT("HOLD E    PLAY THE TAPE")},
    {{-23180,-19060,549},238,0,1,.06f,TEXT("Call for help from Harvard Bridge"),TEXT("HOLD E")},
    {{-14200,-13700,546},480,0,.62f,.05f,TEXT("Hold the rooftop pad"),TEXT("HOLD E")},
    {{300,-190,90},238,0,.12f,.03f,TEXT("Turn the Dome back on"),TEXT("HOLD E    START THE GENERATOR")},
};
static_assert(UE_ARRAY_COUNT(Chapters)==ChCount);
struct FVisit { const TCHAR* Name; FVector Position; float Yaw; };
const FVisit Visits[]={
    {TEXT("MIT SAILING"),{-19550,25050,100},143},
    {TEXT("KILLIAN COURT"),{-4300,0,105},0},
    {TEXT("FIELD SCHOOL"),{-14200,13500,105},-90},
    {TEXT("MEMORIAL DRIVE"),{-19440,-12800,105},-149},
    {TEXT("HARVARD BRIDGE"),{-45200,-19100,566},-158},
    {TEXT("ESPLANADE"),{-74350,-20400,115},28},
    {TEXT("B2   /   RESEARCH"),{-14200,-4030,-355},-90},
    {TEXT("HELICOPTER PAD"),{-14200,-13700,565},170}
};
}

void AStudentCharacter::Campaign() { RulesFor(this)->ChangeMode(ERun::Story); }
void AStudentCharacter::Survival() { RulesFor(this)->ChangeMode(ERun::Waves); }
void AStudentCharacter::Roam() { RulesFor(this)->ChangeMode(ERun::Explore); }
void AStudentCharacter::ToggleHUD() { bCleanView=!bCleanView; }
void AStudentCharacter::Inventory() { bPack=!bPack; }
void AStudentCharacter::Travel()
{
    auto* GM=RulesFor(this);
    if (GM->Run!=ERun::Explore) { GM->Notify(TEXT("Landmark travel is available in F3 free roam.")); return; }
    GM->Stop=(GM->Stop+1)%UE_ARRAY_COUNT(Visits);
    const auto& Visit=Visits[GM->Stop];
    GetCharacterMovement()->StopMovementImmediately();
    SetActorLocationAndRotation(Visit.Position,FRotator(0,Visit.Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    GetController()->SetControlRotation(FRotator(-4,Visit.Yaw,0));
    GM->Announce(Visit.Name,2);
}
void AStudentCharacter::Treat()
{
    if (HandsFree()) return;
    if (!CanAct()) return;
    if (Kits<=0) { RulesFor(this)->Notify(TEXT("Craft a field kit with C and 2 scrap.")); return; }
    if (Health>=100 && Infection<=0) return;
    --Kits;
    Health=FMath::Min(100.f,Health+52);
    Infection=FMath::Max(0.f,Infection-65);
    RulesFor(this)->Sound(TEXT("Supply"),GetActorLocation());
}
void AStudentCharacter::Craft()
{
    if (HandsFree()) return;
    if (!CanAct()) return;
    if (Scrap<2) { RulesFor(this)->Notify(TEXT("Collect scrap at objectives or from every second kill.")); return; }
    Scrap-=2;
    ++Kits;
    RulesFor(this)->Notify(TEXT("Field kit ready. Press H to treat wounds and infection."));
}
void AStudentCharacter::BuildCover()
{
    if (HandsFree()) return;
    if (!CanAct()) return;
    auto* GM=RulesFor(this);
    if (Scrap<3) { GM->Notify(TEXT("A barricade needs 3 scrap.")); return; }
    FHitResult Hit;
    const FVector P=GetActorLocation()+GetActorForwardVector()*176;
    FCollisionQueryParams Q;
    Q.AddIgnoredActor(this);
    if (GetWorld()->LineTraceTestByChannel(GetActorLocation(),P,ECC_Pawn,Q)
        || !GetWorld()->LineTraceSingleByChannel(Hit,P,P-FVector(0,0,145),ECC_Pawn,Q)
        || Hit.ImpactNormal.Z<.94 || GetWorld()->OverlapBlockingTestByChannel(Hit.ImpactPoint+FVector(0,0,65),
            GetActorQuat(),ECC_Pawn,FCollisionShape::MakeBox(FVector(32,149,61)),Q))
    {
        GM->Notify(TEXT("Find clear level ground in front of you.")); return;
    }
    Scrap-=3;
    auto* A=Hero::NewActor(GetWorld(),Hit.ImpactPoint);
    A->SetActorRotation(GetActorRotation());
    Hero::FMeshData Fence;
    for (int J : {-1,1})
    {
        Fence.Box({0,J*118.,62},{9,9,62});
        Fence.Box({0,J*118.,6},{31,16,6});
    }
    for (int I=0;I<4;++I) Fence.Box({-11,0,22.+29*I},{7,149,13});
    Hero::Emit(A,Fence,Hero::Mat(TEXT("MI_RustyMetal")),true);
    GM->Cover.Add(A);
    GM->Sound(TEXT("Impact"),P);
}
void AStudentCharacter::Leave()
{
    auto* GM=RulesFor(this);
    if (CanAct() && GM->Run==ERun::Story && GM->Stage==ChRoomFour && GM->AtTask(GetActorLocation()))
        GM->Advance(this,true);
}
void ACampusGameMode::SwitchGrid(bool Powered)
{
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        TInlineComponentArray<UPointLightComponent*> Lights(*It);
        for (auto* L : Lights)
            if (L->ComponentHasTag("GridLight"))
            {
                L->SetLightColor(Powered ? FLinearColor(.53f,.81f,1) : FLinearColor(1,.16f,.035f));
                L->SetIntensity(Powered ? 265 : 42);
            }
        // Memorial Drive, the bridge and the sailing pavilion share one circuit: dark on Day 41 until the
        // story restarts it (waves and free roam keep the city dark).
        const bool bDrive = Powered && Run==ERun::Story;
        auto OnValue = [](const UActorComponent* C)
        {
            for (const FName& Tag : C->ComponentTags)
            {
                const FString T = Tag.ToString();
                if (T.StartsWith(TEXT("On="))) return FCString::Atof(*T.RightChop(3));
            }
            return 0.f;
        };
        for (auto* L : Lights)
            if (L->ComponentHasTag("DriveLight")) L->SetIntensity(bDrive ? OnValue(L) : 0.f);
        TInlineComponentArray<UMeshComponent*> Meshes(*It);
        for (auto* M : Meshes)
            if (M->ComponentHasTag("DriveGlow"))
                if (auto* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0)))
                    D->SetScalarParameterValue(TEXT("Intensity"), bDrive ? OnValue(M) : 0.f);
    }
}
// Dying costs the chapter, not the campaign.
void ACampusGameMode::SaveChapter(const AStudentCharacter* Player)
{
    Saved.Stage=Stage;
    Saved.bSaved=bSaved;
    Saved.bRemembered=bRemembered;
    Saved.At=Player->GetActorLocation();
    Saved.Yaw=Player->GetControlRotation().Yaw;
    Saved.Ammo=Player->Ammo; Saved.Kits=Player->Kits; Saved.Scrap=Player->Scrap; Saved.Flares=Player->Flares; Saved.Kills=Player->Kills;
    Saved.Weapon=Player->Current;
    for (int32 I=0;I<int32(EWeapon::Count);++I)
    {
        Saved.Owned[I]=Player->Owned[I];
        Saved.Clips[I]=I==int32(Player->Current) ? Player->Clip : Player->Clips[I];
    }
}
void ACampusGameMode::ResumeChapter(AStudentCharacter* Player)
{
    bResume=false;
    Stage=Saved.Stage;
    bSaved=Saved.bSaved;
    bRemembered=Saved.bRemembered;
    Wave=Stage+1;
    // Never handed back a hopeless position: enough to fight with, and one kit.
    Player->Ammo=FMath::Max(Saved.Ammo,36); Player->Kits=FMath::Max(Saved.Kits,1);
    Player->Scrap=Saved.Scrap; Player->Flares=FMath::Max(Saved.Flares,1); Player->Kills=Saved.Kills;
    for (int32 I=0;I<int32(EWeapon::Count);++I) { Player->Owned[I]=Saved.Owned[I]; Player->Clips[I]=Saved.Clips[I]; }
    Player->Equip(Saved.Weapon);
    Player->Flashlight->SetVisibility(true);
    SetMood();
    SwitchGrid(Stage>=ChRoomFour);
    SpawnTimer=9;
    Recall(Stage-1);
    if (Stage==ChPad)
    {
        Rescue=38;
        SpawnHelicopter();
        PoseAircraft(Rescue);
    }
    if (Stage==ChDome) Flyout=15;      // she has already turned away
}
void ACampusGameMode::ChangeMode(ERun Next)
{
    if (bCapture) return;
    // The story is told from its first day; everything else happens in the night's world.
    if (Hero::bDayOne || (Next==ERun::Story && !FApp::IsUnattended())) { Travel(Next==ERun::Story,Next); return; }
    Saved=FChapter();
    bResume=false;
    Run=Next;
    ResetRound();
}
void ACampusGameMode::BeginStory(AStudentCharacter* Player)
{
    if (Hero::bDayOne && Run==ERun::Story) { BeginDay(Player); return; }
    if (Run==ERun::Explore)
    {
        Announce(TEXT("CHARLES RIVER   /   FREE ROAM"));
        Notify(TEXT("M   Next landmark      F4   Hide interface and weapon      F6   Weather"));
        return;
    }
    if (UGameplayStatics::HasOption(OptionsString,TEXT("First")) && !bCapture) { BeginFirst(Player); return; }
    if (bResume) { ResumeChapter(Player); return; }
    Say(TEXT("k01"),1.2f);
    Say(TEXT("k03"),9.f);
    Score(TEXT("CueOpen"),.75f);
    if (Player) Player->Flashlight->SetVisibility(true);
    int32 Skip=0;
    if (FParse::Value(FCommandLine::Get(),TEXT("StoryStage="),Skip))
    {
        Stage=FMath::Clamp(Skip,0,ChCount-1);
        SetMood();
        SwitchGrid(Stage>=ChRoomFour);
        float Lit=0;
        if (FParse::Value(FCommandLine::Get(),TEXT("DomeLit="),Lit)) PowerDome(Lit);
    }
    Wave=1;
    // Use the actual pickup meshes. The dock objective awards both together.
    auto Supply = [&](const TCHAR* Name, FVector At, float Yaw)
    {
        auto* M = Hero::Prop(Name);
        if (!M) return;
        const FVector Size = M->GetBounds().BoxExtent;
        FVector Thin = FVector::ZeroVector;
        Thin[Size.X < Size.Y ? (Size.X < Size.Z ? 0 : 2) : (Size.Y < Size.Z ? 1 : 2)] = 1;
        const FQuat Flat = FQuat::FindBetweenNormals(Thin, FVector::UpVector);
        const FRotator R = (FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)) * Flat).Rotator();
        if (auto* A = Hero::Place(GetWorld(), M, At, R, false)) DockSupplies.Add(A);
    };
    Supply(TEXT("medical_box"), {-21380,26000,-134.8}, -16);
    Supply(TEXT("service_pistol"), {-21342,26013,-134.8}, 29);

    if (!bCapture) PlayCinematic(ECine::Prologue);
}

const FChapterInfo& ACampusGameMode::Chapter(int32 Index)
{
    return Chapters[FMath::Clamp(Index,0,ChCount-1)];
}
bool ACampusGameMode::AtTask(const FVector& P) const
{
    if (Mem!=EMem::Off) return AtMemory(P);
    if (Day!=EDay::Off) return false;
    // The last tape waits its turn: the one before it says why the light matters.
    static const bool bVerify=FParse::Param(FCommandLine::Get(),TEXT("VerifyExpedition"));
    if (Stage==ChLab && Tape==2 && !bVerify)
    {
        auto Old=[](FName C) { return C==TEXT("w03") || C==TEXT("w04") || C==TEXT("w05"); };
        if (Old(VoiceNow) || Voices.ContainsByPredicate([&](const FVoiceCue& V) { return Old(V.Clip); })) return false;
    }
    return FVector::Dist2D(P,TaskAt())<(Stage==ChLab ? 150 : Chapter(Stage).Reach) && FMath::Abs(P.Z-TaskAt().Z)<128;
}
FVector ACampusGameMode::TaskAt() const
{
    // By his cot, by the wall he wrote on, and at the desk where he sat.
    if (Stage==ChLab && Tape<2) return Tape ? FVector(-14385,-5180,-369) : FVector(-13990,-4640,-369);
    return Chapter(Stage).At;
}
const TCHAR* ACampusGameMode::TaskPrompt() const
{
    if (Mem!=EMem::Off) return MemPrompt();
    if (Stage==ChLab && Tape<2) return Tape ? TEXT("HOLD E    PLAY THE TAPE MARKED DAY 20") : TEXT("HOLD E    PLAY THE TAPE MARKED DAY 1");
    return Chapter(Stage).Prompt;
}
void ACampusGameMode::Recall(int32 Finished)
{
    const TCHAR* Told=nullptr;
    switch (Finished)
    {
    case ChDock: Told=TEXT("You came back across the river.|A man on the radio has stopped answering, and his dogs have found you."); break;
    case ChPower: Told=TEXT("You turned the power back on.|Two students, Jo and Eli, are alive in Room Four."); break;
    case ChRoomFour: Told=bSaved ? TEXT("Jo says the man on the radio was called Walter.|He worked in a lab called B2.") : TEXT("You left them behind the door. The channel is still open.|The man on the radio worked in a lab called B2."); break;
    case ChLab: Told=TEXT("It began here. Nina, Jo's friend, pricked herself with an infected needle.|Walter saw, and kept quiet. He found out that a steady light stops them."); break;
    case ChNine: Told=TEXT("Nine people hid under the bridge. One was bitten, and didn't say.|Only Jo and Eli got out."); break;
    case ChBridge: Told=TEXT("You were the voice on the loudspeaker.|You told everyone to wait for the buses."); break;
    case ChPad: Told=TEXT("The helicopter can't land in the dark.|The pilot will come back if you light the Dome."); break;
    default: return;
    }
    Recap=Told;
    RecapTime=12;
}
const TCHAR* ACampusGameMode::Task() const
{
    if (Mem!=EMem::Off) return MemOrder();
    if (Day!=EDay::Off) return DayTask();
    if (Stage==ChLab && Tape<2) return Tape ? TEXT("Find the tape marked DAY 20") : Chapter(Stage).Order;
    return Spool>0 && Stall>=0 ? TEXT("Restart the generator") : Spool>0 ? TEXT("Stay with the generator") : Chapter(Stage).Order;
}
FVector ACampusGameMode::Guide(const FVector& P) const
{
    if (Mem!=EMem::Off) return MemGuide(P);
    if (Day!=EDay::Off) return DayGuide(P);
    if (Stage==ChDock && P.X>-20000 && FMath::Abs(P.Y-26000)>150) return {-19830,26000,85};      // the gap in the railing
    if (Stage<=ChPower && ((Stage==ChDock && P.X>-19720) || (Stage==ChPower && P.X<-19950))) return {-19830,26000,85};
    if (Stage==ChRoomFour && P.Y>13200) return {-14200,13060,85};
    if (Stage==ChRoomFour && P.Y>12840 && P.X<-14300 && P.X>-15100) return {-14200,13060,85};   // round the closet, not through it
    if (Stage==ChRoomFour && P.Y>12840) return {-14200,12740,85};
    if (Stage==ChLab && P.Y>11050) return {-14200,10800,82};
    if (Stage==ChLab && P.Y>-2540) return {-14200,-2680,55};
    if (Stage==ChLab && P.Y>-3950) return {-14200,-4100,-369};
    if (Stage==ChNine)
    {
        if (P.Y>-8100 && P.Z<30) return {-14200,-8230,90};
        if (P.Y>-11900 && P.X>-16300) return {-16420,-11360,90};
        if (P.Y>-16700) return {-16400,-16900,85};
        if (P.Y>-17200 && P.X<-15450) return {-15300,-17300,85};
    }
    if (Stage==ChBridge && P.Y<-17150 && P.Z<300) return {-15300,-17000,85};
    if (Stage==ChBridge)
    {
        if (P.Y>-8100 && P.Z<30) return {-14200,-8230,90};
        // Through the gap in the parked lane and into the clear one, before turning for the bridge.
        if (P.Y>-11900 && P.X>-16300) return {-16420,-11360,90};
        // Between the last of the jam and the bridge, round to the foot of the stair, and up to the deck.
        if (FMath::Abs(P.X+14200)<235 && P.Y<-16080 && P.Y>-17250) return {-14200,-17340,530};
        if (P.Z<300)
        {
            if (P.X<-15100 || P.Y>-16000) return P.Y>-16700 ? FVector(-16400,-16900,85) : FVector(-14980,-16900,85);
            if (P.X<-14600 && P.Y<-16250) return {-14800,-16150,85};
            return {-14200,-16170,85};
        }
    }
    if (Stage==ChDome)
    {
        if (P.Z>300 && P.Y<-12000) return {-14200,P.Y>-15000 ? -15100. : -16200.,P.Y>-15000 ? 500. : 90.};
        // On the bridge stair: down to its foot before turning, not sideways through the railing.
        if (FMath::Abs(P.X+14200)<235 && P.Y<-16215 && P.Y>-17250 && P.Z>110) return {-14200,-16170,90};
        // Off the pad, round the bridge stair, and across where the jam leaves a gap.
        if (P.Y<-15200 && P.X>-14780 && P.Y>-16500) return {-14850,-16180,85};
        if (P.Y<-15200 && P.X>-16330) return P.X>-15100 && P.Y>-16700 ? FVector(-14980,-16900,85) : FVector(-16400,-16900,85);
        if (FMath::Abs(P.Y)>900 && P.X<-13200) return {-16400,0,85};
        if (P.X<-12800) return {-12300,0,85};
    }
    if (Stage==ChPad)
    {
        if (P.Y<-17150 && P.Z>300) return FMath::Abs(P.X+14200)>200 ? FVector(-14200,-17340,530) : FVector(-14200,-16120,90);
        if (P.Z<300 && P.Y<-16250 && P.X<-14480) return {-14800,-16150,85};
        if (P.Z<478 && P.Y<-16040) return {-14200,-15965,100};
    }
    return TaskAt();
}

// The cabin has flat door rails, a rounded belly and compound curves around the windscreen.
static void Airframe(Hero::FMeshData& Hull,Hero::FMeshData& Glass,Hero::FMeshData& Frame,Hero::FMeshData& Trim)
{
    struct FSection { double X, Width, Floor, Roof; };
    const FSection Form[] = {
        {-324,32,9,80},{-272,65,-22,93},{-215,93,-63,99},{-174,109,-93,103},
        {-128,111,-109,105},{0,111,-112,105},{124,109,-108,102},{161,102,-103,96},
        {204,93,-96,76},{250,78,-85,39},{279,57,-71,9},{296,32,-56,-16},{301,1,-39,-36}
    };
    constexpr int Segments=40;
    auto Point=[&](int I,int J)
    {
        const FSection& S=Form[I];
        const double A=2*PI*J/Segments;
        auto Profile=[](double V){return FMath::Sign(V)*FMath::Pow(FMath::Abs(V),.68);};
        return FVector(S.X,S.Width*Profile(FMath::Cos(A)),.5*(S.Roof+S.Floor+(S.Roof-S.Floor)*Profile(FMath::Sin(A))));
    };
    auto Normal=[&](int I,int J)
    {
        const FVector Along=Point(FMath::Min(I+1,int(UE_ARRAY_COUNT(Form))-1),J)-Point(FMath::Max(I-1,0),J);
        return FVector::CrossProduct(Point(I,J+1)-Point(I,J-1),Along).GetSafeNormal();
    };
    for (int I=0; I+1<int(UE_ARRAY_COUNT(Form)); ++I)
    {
        for (int J=0; J<Segments; ++J)
        {
            const int K=J>30 ? J-Segments : J;
            const bool Canopy = I>=7 && I<10 && K>=-1 && K<21;
            const bool SideWindow = I>=5 && I<7 && ((K>=-1 && K<4) || (K>=16 && K<21));
            const bool Stripe = (K==-4 || K==23) && I>=1 && I<=9;
            auto& Surface = Canopy || SideWindow ? Glass : Stripe ? Trim : Hull;
            auto V=[&](int A,int B){return Surface.Vert(Point(A,B),Normal(A,B));};
            Surface.Quad(V(I,J),V(I+1,J),V(I+1,J+1),V(I,J+1));
            if (Canopy && (I==7 || I==9))
            {
                const int Edge=I==7 ? I : I+1;
                Frame.Tube(Point(Edge,J),Point(Edge,J+1),3,3,6,false);
            }
        }
        if (I>=7 && I<10)
            for (int J : {-1,3,10,17,21}) Frame.Tube(Point(I,J),Point(I+1,J),3,3,7,false);
    }
}

static void RescueAircraft(UWorld* W,AActor*& Body,AActor*& Rotor,UMeshComponent*& Tail,UMaterialInstanceDynamic*& Pulse)
{
    Body=Hero::NewActor(W);
    Rotor=Hero::NewActor(W);
    Hero::FMeshData Hull,Glass,Frame,Fan,Trim,Tips,FinRotor,Strobe;
    Airframe(Hull,Glass,Frame,Trim);
    Hull.Tube({-268,0,39},{-813,0,96},56,18,18,true);
    Frame.Tube({-800,0,87},{-875,0,252},32,23,7,true);
    Frame.Box({-748,0,86},{38,151,7});
    Frame.Tube({0,0,90},{0,0,198},11,10,12,true);
    for (int S : {-1,1})
    {
        Frame.Tube({-222,S*94.,-148},{240,S*94.,-148},7,7,10,true);
        Frame.Tube({240,S*94.,-148},{277,S*94.,-115},7,7,10,true);
        for (int J : {-1,1}) Frame.Tube({J*117.,S*60.,-54},{J*117.,S*94.,-148},6,6,8,true);
        Hull.Tube({-234,S*52.,100},{92,S*52.,100},32,42,12,true);
        Frame.Box({-91,S*104.,-4},{81,8,68});
        Hull.Box({-91,S*113.,-4},{78,2,65});
        Frame.Box({-91,S*116.,26},{67,2,29});
        Glass.Box({-91,S*119.,26},{64,2,26});
        Frame.Box({-91,S*122.,26},{3,2,26});
        Frame.Box({-30,S*118.,-18},{10,2,2});
        Trim.Box({-91,S*116.,-45},{78,2,8});
        Frame.Tube({-173,S*111.,-75},{37,S*111.,-75},3,3,8,true);
        Frame.Tube({-170,S*119.,-115},{129,S*119.,-115},3,3,8,true);
        for (int J : {-1,1})
            Frame.Tube({J*124.,S*85.,-89},{J*124.,S*119.,-115},3,3,8,true);
        // Turbine intakes and exhausts, access panel louvres and high visibility blade tips.
        Frame.Tube({92,S*52.,100},{98,S*52.,100},35,35,18,true);
        for (int K=0;K<6;++K)
            Frame.Box({-205.+K*10,S*83.,100},{2,3,15});
        Frame.Tube({-168,S*60.,105},{-260,S*65.,113},24,19,12,true);
        Fan.Box({S*327.,0,0},{317,14,3});
        Fan.Box({0,S*327.,0},{14,317,3});
        Tips.Box({S*664.,0,0},{20,14,3});
        Tips.Box({0,S*664.,0},{14,20,3});
        FinRotor.Box({S*56.,0,0},{55,3,7});
        FinRotor.Box({0,0,S*56.},{7,3,55});
    }
    for (int K=0; K<2; ++K)
        Trim.Tube({-574.-K*62,0,71.+6.5*K},{-600.-K*62,0,74.+6.5*K},36-4*K,35-4*K,18,false);
    Frame.Tube({-835,0,163},{-835,47,163},12,10,10,true);
    Frame.Tube({0,0,130},{0,0,172},42,25,14,true);
    Frame.Tube({0,0,172},{0,0,204},16,18,14,true);
    Frame.Tube({183,0,-91},{188,0,-121},18,14,14,true);
    Frame.Tube({258,0,-69},{245,0,-116},2,1,6,true);
    Strobe.Tube({-875,0,258},{-875,0,273},10,8,10,true);
    auto* Ivory=Hero::Paint(Body,{.87f,.79f,.62f},.15f,.38f);
    Hero::Emit(Body,Trim,Ivory,false);
    Hero::Emit(Rotor,Tips,Ivory,false);
    Pulse=UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")),Body);
    Pulse->SetVectorParameterValue("Color",FLinearColor(1,.012f,.003f));
    Hero::Emit(Body,Strobe,Pulse,false);
    auto* Search=NewObject<USpotLightComponent>(Body);
    Search->SetupAttachment(Body->GetRootComponent());
    Search->SetRelativeLocationAndRotation({188,0,-128},FRotator(-67,0,0));
    Search->SetIntensityUnits(ELightUnits::Candelas);
    Search->SetIntensity(42000);
    Search->SetAttenuationRadius(5600);
    Search->SetInnerConeAngle(9);
    Search->SetOuterConeAngle(19);
    Search->SetLightColor({.86f,.94f,1});
    Search->SetCastShadows(true);
    Search->RegisterComponent();
    Hero::Emit(Body,Hull,Hero::Paint(Body,{.78f,.21f,.035f},.27f,.34f),false);
    Hero::Emit(Body,Glass,Hero::Paint(Body,{.023f,.049f,.065f},.71f,.1f),false);
    auto* Steel=Hero::Paint(Body,{.033f,.039f,.045f},.57f,.32f);
    Hero::Emit(Body,Frame,Steel,false);
    Hero::Emit(Rotor,Fan,Steel,false);
    Tail=Hero::Emit(Body,FinRotor,Steel,false);
    Tail->SetRelativeLocation({-835,48,163});
}

void ACampusGameMode::SpawnHelicopter()
{
    if (!IsValid(Aircraft)) RescueAircraft(GetWorld(),Aircraft,Blades,TailRotor,Beacon);
}

void ACampusGameMode::FlyHelicopter(const FVector& At, const FRotator& Attitude)
{
    if (!IsValid(Aircraft) || !IsValid(Blades)) return;
    Aircraft->SetActorLocationAndRotation(At,Attitude);
    const auto Pose=Aircraft->GetActorTransform();
    Blades->SetActorLocationAndRotation(Pose.TransformPosition({0,0,194}),
        Pose.GetRotation()*FQuat(FVector::UpVector,Elapsed*31.7));
    TailRotor->SetRelativeRotation(FRotator(Elapsed*7140,0,0));
    Beacon->SetScalarParameterValue("Intensity",FMath::Fmod(Elapsed,1.15f)<.125f ? 2400.f : .6f);
}

void ACampusGameMode::PoseAircraft(float Approach, float Departure)
{
    if (!IsValid(Aircraft) || !IsValid(Blades)) return;
    // Ease into a low hover over the H. Climb clear of the roof before banking toward the river.
    const float T = Departure;
    const float Turn = FMath::SmoothStep(.6f, 4.5f, T);
    const float Out = FMath::Max(0.f, T-2.6f);
    const float Travel = 186*Out*Out;
    const float Sink = Approach*FMath::SmoothStep(0.f, 4.f, Approach);
    const FVector Flight=Chapter(ChPad).At+FVector(260-550*Sink-Travel,-35*Sink+Travel*.21f,
        104+85*Sink+8*FMath::Sin(Elapsed*3)+1130*FMath::SmoothStep(0.f,4.4f,T)+Out*108);
    const FRotator Attitude(-7*Turn+4*FMath::Sin(PI*FMath::SmoothStep(0.f,6.f,Approach)),
        10+158*Turn,FMath::Min(Approach,5.f)-12*FMath::Sin(PI*Turn));
    Aircraft->SetActorLocationAndRotation(Flight,Attitude);
    const auto Pose=Aircraft->GetActorTransform();
    Blades->SetActorLocationAndRotation(Pose.TransformPosition({0,0,194}),
        Pose.GetRotation()*FQuat(FVector::UpVector,Elapsed*31.7));
    TailRotor->SetRelativeRotation(FRotator(Elapsed*7140,0,0));
    Beacon->SetScalarParameterValue("Intensity",FMath::Fmod(Elapsed,1.15f)<.125f ? 2400.f : .6f);
}
void ACampusGameMode::Advance(AStudentCharacter* Player,bool Skip)
{
    Hold=0;
    if (Stage==ChLab && Tape<2)     // two old tapes before the last one
    {
        if (!Tape) CutVoice();       // the second waits for the first to finish
        Player->bInteracting=false;
        Sound(TEXT("Supply"),Player->GetActorLocation(),.6f,1.3f);
        SpawnTimer=FMath::Max(SpawnTimer,14.f);
        StageAge=0;
        if (Tape++) Say(TEXT("w05"),.5f);
        else { Say(TEXT("w03"),.5f); Say(TEXT("w04"),.5f); }
        return;
    }
    if (Stage) Voices.Reset();      // lines still waiting belong to the chapter just finished
    Player->bInteracting=false;
    Sound(TEXT("Supply"),Player->GetActorLocation());
    Player->Scrap+=2;
    SpawnTimer=5.f;
    switch (Stage)
    {
    case ChDock:
        for (auto* A : DockSupplies) if (IsValid(A)) A->Destroy();
        DockSupplies.Reset();
        ++Player->Kits;
        Player->Give(EWeapon::Pistol);
        Notify(TEXT("Service pistol and a field kit"));
        SpringDock();
        break;
    case ChPower:
        PlayCinematic(ECine::Power);
        if (!InCinematic()) SwitchGrid(true);
        Player->Ammo+=24;
        AlertNear(Chapter(ChPower).At,4800);
        // The loudspeakers on the drive were on the same circuit.
        Say(TEXT("a01"),1.f);
        Say(TEXT("jo01"),.6f);
        break;
    case ChRoomFour:
        bSaved=!Skip;
        EscapeTime=5;
        if (bSaved)
        {
            if (Player->Kits) --Player->Kits;
            else Player->Health=FMath::Max(1.f,Player->Health-15);
        }
        if (bSaved) { Say(TEXT("jo02")); Say(TEXT("jo03"),.8f); Say(TEXT("jo04"),1.f); Say(TEXT("jo23"),1.f); }
        else { Say(TEXT("jo_left"),1.f); Score(TEXT("CueLoss"),.8f); }
        break;
    case ChLab:
        Player->Give(EWeapon::Rifle);
        SpringLab();
        break;
    case ChNine:
        CutVoice();
        Say(TEXT("m01"),.4f);
        NineTrap=5.6f;
        if (bSaved) Say(TEXT("eli04"),3.5f);
        break;
    case ChBridge:
        Rescue=38;
        Player->Ammo+=42;
        Player->Flares+=2;
        RescueAircraft(GetWorld(),Aircraft,Blades,TailRotor,Beacon);
        PoseAircraft(Rescue);
        PlayCinematic(ECine::Inbound);
        Say(TEXT("pi01"));
        Say(TEXT("pi04"),.6f);
        // Somebody else was listening to the channel.
        if (bSaved) { Say(TEXT("jo10"),1.2f); Say(TEXT("jo11"),.5f); Say(TEXT("jo12"),.4f); Say(TEXT("jo13"),.8f); }
        else Say(TEXT("eli05"),1.6f);
        break;
    case ChPad:
        // She never sees the pad. The helicopter turns away, and the last chapter begins.
        Rescue=0;
        Flyout=0;
        Relief=14;
        Say(TEXT("pi02"));
        Say(TEXT("pi03"),2.5f);
        if (bSaved) { Say(TEXT("jo14"),1.2f); Say(TEXT("jo15"),.5f); }
        Score(TEXT("CueLoss"),.9f);
        break;
    default:
        BeginDome(Player);
        return;
    }
    Recall(Stage);
    ++Stage;
    StageAge=0;
    SetMood();
    Wave=Stage+1;
    SaveChapter(Player);
}

void ACampusGameMode::CallPack(const FVector& At)
{
    if (!CanSpawnInfected() || (Run==ERun::Waves && Phase!=EPhase::Fighting)) return;
    // Try both sides for a single hunter. It uses one of the remaining wave slots.
    for (int S : {-1,1})
    {
        const FVector P=At+FVector(S*240,410,0);
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit,P,P-FVector(0,0,195),ECC_Pawn) || Hit.ImpactNormal.Z<=.8) continue;
        const int32 Before=Zombies.Num();
        SpawnZombie(Hit.ImpactPoint+FVector(0,0,102),EZombieKind::Runner,EStrain::Hunter);
        if (Zombies.Num()==Before) continue;
        if (Run==ERun::Waves) --ToSpawn;
        SpawnTimer=FMath::Max(SpawnTimer,5.f);
        return;
    }
}
void ACampusGameMode::StoryTick(float Dt,AStudentCharacter* Player)
{
    const FVector P=Player->GetActorLocation();
    StageAge+=Dt;
    StoryBeats(P);
    TickLabTrap(Dt);
    RecapTime-=Dt;
    if (NineTrap>0 && (NineTrap-=Dt)<=0) SpringNine();
    TickPressure(Dt,Player);
    TickDread(Dt,Player);
    if (Stage==ChPad)
    {
        Rescue=FMath::Max(0.f,Rescue-Dt);
        PoseAircraft(Rescue);
        if (Rescue<=5) { Advance(Player); return; }
    }
    if (Stage==ChDome && Flyout<14 && IsValid(Aircraft))
    {
        Flyout+=Dt;
        PoseAircraft(5,Flyout);
        if (Flyout>=14 && Blades) { Aircraft->SetActorHiddenInGame(true); Blades->SetActorHiddenInGame(true); }
    }
    // In sight of the Dome, before anybody touches the generator: the last man who did.
    static const bool bVerify=FParse::Param(FCommandLine::Get(),TEXT("VerifyExpedition"));
    if (Stage==ChDome && !bRemembered && Spool<=0 && !bVerify && P.X>-9500 && P.X<0 && FMath::Abs(P.Y)<2600 && P.Z<300
        && ((VoiceNow.IsNone() && !Voices.Num()) || P.X>-7000))
    {
        BeginLastNight(Player);
        return;
    }
    TickDome(Dt,Player);
    if (bWon || InCinematic() || bTravelling) return;
    const bool Ready=AtTask(P) && Player->bInteracting && Rescue<=0 && Spool<=0;
    Hold=Ready ? Hold+Dt : 0;
    if (Hold>=1.35f) { Advance(Player); return; }

    Zombies.RemoveAllSwap([P](ACampusZombie* Z)
    {
        if (!IsValid(Z)) return true;
        if (FVector::Dist2D(P,Z->GetActorLocation())<7200 && Z->GetActorLocation().Z>-650) return false;
        Z->Destroy();
        return true;
    });
    const bool Stand=Stage==ChPad || Spool>0;
    if (Stage==ChDock || LabTrap>0 || NineTrap>0 || (!Stand && Relief>0) || (SpawnTimer-=Dt)>0 || !CanSpawnInfected()) return;
    // Packs, then quiet: two to four arrive within seconds, and nothing follows for a while.
    if (PackLeft<=0) PackLeft=Rand.RandRange(1,FMath::Min(2+Stage/2,4));
    // The last stand tightens as the light grows; while the engine is dead they simply keep coming.
    const float Late=1-Spool/SpoolTime;
    SpawnTimer=Spool>0 ? (Stall>=0 ? 1.6f : FMath::Lerp(2.7f,1.4f,Late)) : Stage==ChPad ? 3.f : --PackLeft>0 ? 1.3f : Rand.FRandRange(13,21);
    const bool Roof=Stage==ChPad && P.Y>-16200 && P.Z>170;
    const bool Lab=P.Z<-80 && P.X>-15000;
    for (int I=0;I<8;++I)
    {
        const FVector Way=FRotator(0,Rand.FRandRange(0,360),0).Vector();
        if (I<5 && FVector::DotProduct(Way,Player->GetControlRotation().Vector())>.3f) continue;   // out of sight first
        FVector Origin=P+Way*Rand.FRandRange(1180,2100);
        if (Roof) Origin=FVector(-14200+Rand.FRandRange(-145,145),-15890,245);
        if (Lab) Origin=FVector(-14200+Rand.FRandRange(-130,130),-6630,-250);
        FHitResult Ground;
        if (FVector::Dist2D(P,Origin)<740 || !GetWorld()->LineTraceSingleByChannel(Ground,Origin,Origin-FVector(0,0,320),ECC_Pawn)
            || Ground.ImpactNormal.Z<.84 || Ground.GetActor()->IsA<ACharacter>()) continue;
        FVector At=Ground.ImpactPoint+FVector(0,0,106);
        if (GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(38,94))) continue;
        auto Archetype=Roof ? EStrain::Hunter : EStrain(Rand.RandRange(0,5));
        if (Spool>0 && Archetype==EStrain::Sleeper) Archetype=EStrain::Hunter;
        const int32 Before=Zombies.Num();
        if (Spool>0)
        {
            const bool Fast=Archetype==EStrain::Hunter || Archetype==EStrain::Stalker || Rand.FRand()<.25f+.35f*Late;
            SpawnZombie(At,Fast ? EZombieKind::Runner : EZombieKind::Walker,Archetype);
            if (Zombies.Num()>Before) Zombies.Last()->Alert(Rand.FRand()<.4f);      // the noise has already told them where
            break;
        }
        SpawnZombie(At,Archetype==EStrain::Hunter || Archetype==EStrain::Stalker ? EZombieKind::Runner :
            Archetype==EStrain::Drifter && Rand.FRand()<.45f ? EZombieKind::Crawler : EZombieKind::Walker,Archetype);
        break;
    }
}

void ACampusGameMode::VerifyStory(AStudentCharacter* Player)
{
    if (bWon)
    {
        auto* PC = Cast<APlayerController>(Player->GetController());
        bCheckPassed &= bSaved && !bGridPending && DockSupplies.IsEmpty() && PC
            && !PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored() && Stage==ChDome && Floods.Num()>0 && Floods.Last()->Intensity>0;
        UE_LOG(LogTemp,Display,TEXT("Expedition check %s"),bCheckPassed ? TEXT("PASS") : TEXT("FAIL"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    Player->bGodMode=true;
    if (CheckStep++<18) return;
    if (CheckStep==19)
    {
        FCollisionQueryParams Ignore;
        Ignore.AddIgnoredActor(Player);
        auto Path=[&](const TCHAR* Name,FVector A,FVector B)
        {
            const int Count=FMath::CeilToInt(float(FVector::Distance(A,B)/29));
            int Miss=0;
            for (int I=0;I<=Count;++I)
            {
                const FVector P=FMath::Lerp(A,B,double(I)/Count);
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,42),P-FVector(0,0,41),ECC_Pawn,Ignore)
                    || GetWorld()->OverlapBlockingTestByChannel(P+FVector(0,0,114),FQuat::Identity,ECC_Pawn,
                        FCollisionShape::MakeCapsule(36,88),Ignore))
                {
                    if (Miss++<2) UE_LOG(LogTemp,Warning,TEXT("Route %s blocked %s"),Name,*P.ToString());
                }
            }
            bCheckPassed&=Miss==0;
            UE_LOG(LogTemp,Display,TEXT("Route %s samples %d failures %d"),Name,Count+1,Miss);
        };
        Path(TEXT("Dock approach"),{-19650,26000,-4},{-20000,26000,-4});
        Path(TEXT("Gangway"),{-20000,26000,-3},{-21150,26000,-138});
        Path(TEXT("Float"),{-21150,26000,-138},{-21370,26000,-138});
        Path(TEXT("Memorial"),{-16500,24500,-12},{-16500,-17000,-12});
        Path(TEXT("West ramp"),{-14200,-8200,-6},{-14200,-6900,-460});
        Path(TEXT("Lab"),{-14200,-6900,-460},{-14200,-3900,-460});
        Path(TEXT("East ramp"),{-14200,-3900,-460},{-14200,-2600,-6});
        Path(TEXT("Classroom"),{-14200,13250,-6},{-14200,10850,-6});
        Path(TEXT("Stairs"),{-14200,-15990,-6},{-14200,-14950,454});
        Path(TEXT("Under the bridge"),{-16500,-17000,-12},{-16500,-25000,-12});
        Path(TEXT("Into the camp"),{-16400,-16900,-12},{-15300,-17300,-6});
        Path(TEXT("Along the camp"),{-15300,-17300,-6},{-15110,-18900,-6});
        Path(TEXT("Out of the camp"),{-15110,-18900,-6},{-15300,-17000,-6});
        Path(TEXT("First tape"),{-14200,-4100,-460},{-13990,-4640,-460});
        Path(TEXT("Second tape"),{-13990,-4640,-460},{-14385,-5180,-460});
        Path(TEXT("River walk"),{-19450,-16500,-4},{-19450,-20500,-4});
        Path(TEXT("Bridge stair"),{-14200,-16326,-6},{-14200,-17106,437});
        Path(TEXT("Bridge landing"),{-14200,-17200,437},{-20000,-18200,437});
        Path(TEXT("Slip ramp"),{-14300,-24600,-1},{-14300,-19280,437});
        Path(TEXT("Court approach"),{-16400,0,-12},{-12300,0,-6});
        Path(TEXT("Dome generator"),{-12300,0,-6},{-5200,0,-6});
        Path(TEXT("Court walk"),{-5200,0,-6},{-3600,-420,-6});
        Path(TEXT("To the steps"),{-3600,-420,-6},{60,-250,-6});
        Path(TEXT("Bridge"),{-20000,-18200,437},{-73500,-18200,437});
        Path(TEXT("Boston approach"),{-73500,-18200,437},{-76490,-18200,-4});
        for (const auto& V : Visits)
        {
            FHitResult Hit;
            const bool Floor=GetWorld()->LineTraceSingleByChannel(Hit,V.Position,V.Position-FVector(0,0,160),ECC_Pawn,Ignore);
            bCheckPassed&=Floor;
            UE_LOG(LogTemp,Display,TEXT("Visit %s floor %d Z=%.1f"),V.Name,int(Floor),Hit.ImpactPoint.Z);
        }
        for (int I=0;I<6;++I) SpawnZombie({-18500,22700.+I*290,110},EZombieKind::Walker,EStrain(I));
    }
    if (CheckStep==23)
    {
        Player->bGodMode=false;
        Player->Hurt(20);
        bCheckPassed&=Player->Health==80 && Player->Infection>0;
        Player->Craft();
        Player->Treat();
        bCheckPassed&=Player->Kits==1 && Player->Scrap==0 && Player->Health==100 && Player->Infection==0;
        Player->bGodMode=true;
        Player->Scrap=3;
        Player->SetActorLocationAndRotation({-16500,19200,85},FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        Player->BuildCover();
        bCheckPassed&=Player->Scrap==0 && Cover.Num()==1;
        UE_LOG(LogTemp,Display,TEXT("Inventory and barricade %s"),bCheckPassed ? TEXT("PASS") : TEXT("FAIL"));
    }
    if (Spool>0) { Spool=FMath::Min(Spool,.6f); return; }
    if (CheckStep%14!=0) return;
    const auto* Controller=Cast<APlayerController>(Player->GetController());
    bCheckPassed &= Controller && Controller->GetViewTarget()==Player && Player->CanAct();
    if (Stage==ChDock) bCheckPassed &= DockSupplies.Num()==2;
    if (Stage==ChRoomFour)
    {
        int32 Powered=0;
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            TInlineComponentArray<UPointLightComponent*> Lights(*It);
            for (auto* L : Lights)
                if (L->ComponentHasTag("DriveLight") && L->Intensity>0) ++Powered;
        }
        bCheckPassed &= Powered>0 && !bGridPending;
        UE_LOG(LogTemp,Display,TEXT("Memorial Drive circuit: %d live lights"),Powered);
    }
    Player->SetActorLocation(TaskAt(),false,nullptr,ETeleportType::TeleportPhysics);
    FHitResult Hit;
    FCollisionQueryParams Q;
    Q.AddIgnoredActor(Player);
    const bool Floor=GetWorld()->LineTraceSingleByChannel(Hit,TaskAt(),TaskAt()-FVector(0,0,130),ECC_Pawn,Q);
    bCheckPassed&=Floor && AtTask(Player->GetActorLocation()) && Variants.Num()==3 && !Variants.Contains(nullptr);
    UE_LOG(LogTemp,Display,TEXT("Mission %d floor %d Z=%.1f"),Stage,int(Floor),Hit.ImpactPoint.Z);
    Rescue=0;
    Player->bInteracting=true;
    Hold=1.35f;
}
