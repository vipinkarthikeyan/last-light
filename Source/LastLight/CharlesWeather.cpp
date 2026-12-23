#include "CharlesWeather.h"
#include "FieldAudio.h"
#include "CampusGame.h"
#include "HeroScene.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "CharlesWaves.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"

#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWave.h"

ACharlesWeather::ACharlesWeather()
{
    PrimaryActorTick.bCanEverTick=true;
    Rain=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WindblownRain"));
    SetRootComponent(Rain);
    Rain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Rain->SetCastShadow(false);
    Rain->SetVisibleInRayTracing(false);
}

void ACharlesWeather::BeginPlay()
{
    Super::BeginPlay();
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
    {
        auto* L=It->FindComponentByClass<UDirectionalLightComponent>();
        if (L->Intensity>0) Sun=L; else Moon=L;
    }
    for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It) Fog=It->GetComponent();
    for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It) Post=*It;
    for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) Sky=It->GetLightComponent();
    for (TActorIterator<AVolumetricCloud> It(GetWorld()); It; ++It) Cloud=It->FindComponentByClass<UVolumetricCloudComponent>();
    TArray<AActor*> Owners;
    UGameplayStatics::GetAllActorsWithTag(this,"WeatherSurface",Owners);
    for (auto* A : Owners)
    {
        TInlineComponentArray<UMeshComponent*> Meshes(A);
        for (auto* M : Meshes)
            if (M->ComponentHasTag("Basin") || M->ComponentHasTag("WetRoad"))
                if (auto* D=M->CreateDynamicMaterialInstance(0))
                {
                    Surfaces.Add(D);
                    if (M->ComponentHasTag("Basin")) Basin.Add(D);
                }
    }
    UGameplayStatics::GetAllActorsWithTag(this,"Moored",Boats);
    Rain->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    if (auto* D=Rain->CreateDynamicMaterialInstance(0,Hero::Mat(TEXT("M_Rain")))) Surfaces.Add(D);
    for (int I=0; I<2700; ++I)
        Drops.Emplace(FQuat::Identity,FVector(Random.FRandRange(-1200,1200),Random.FRandRange(-1200,1200),Random.FRandRange(-360,940)),
                      FVector(.0019,.0019,Random.FRandRange(.13,.35)));
    Rain->AddInstances(Drops,false,false,false);
    for (const TCHAR* Name : {TEXT("Wind"),TEXT("Downpour"),TEXT("Waves"),TEXT("Pressure"),TEXT("Rotor")})
    {
        auto* Wave=FieldAudio::Load(Name,true);
        Beds.Add(UGameplayStatics::SpawnSound2D(this,Wave,.001f,1,0,nullptr,false,false));
    }
    Thunder=FieldAudio::Load(TEXT("Thunder"),true);
    UE_LOG(LogTemp, Display, TEXT("Weather audio %s"), *GetPathNameSafe(Thunder));
    FParse::Value(FCommandLine::Get(),TEXT("Weather="),Preset);
    FParse::Value(FCommandLine::Get(),TEXT("HourOffset="),Clock);
    FParse::Value(FCommandLine::Get(),TEXT("SkyBoost="),SkyBoost);
    if (Preset==2) Storm=1;
    if (Preset==1) Storm=0;
}

void ACharlesWeather::CycleWeather() { Preset=(Preset+1)%4; }

void ACharlesWeather::Ripple(const FVector& At, float Strength)
{
    if (Basin.IsEmpty() || !Charles::InBasin(At.X)) return;
    const FName Slot(*FString::Printf(TEXT("Ripple%d"), NextRipple));
    NextRipple = (NextRipple + 1) % 12;
    for (auto* D : Basin) if (D) D->SetVectorParameterValue(Slot, FLinearColor(At.X, At.Y, GetWorld()->GetTimeSeconds(), FMath::Clamp(Strength, 0.f, 2.f)));
}

void ACharlesWeather::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* Player=UGameplayStatics::GetPlayerPawn(this,0);
    if (!Player) return;
    Clock+=Dt;
    // The weather volume and audio listener travel with the camera on cutaways.
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* View=PC ? PC->GetViewTarget() : nullptr;
    const FVector Eye=View && View!=Player ? View->GetActorLocation() : Player->GetPawnViewLocation();
    if (FVector::DistSquared(Eye,GetActorLocation())>FMath::Square(800.)) LightTimer=0;
    const float Front=FMath::SmoothStep(-.36f,.84f,FMath::Sin(Clock*.026f-.15f)+.17f*FMath::Sin(Clock*.103f));
    Storm=FMath::FInterpConstantTo(Storm,Preset==0?(StormTarget>=0?StormTarget:Front):Preset==2?1.f:0.f,Dt,.24f);
    const float Gust=FMath::PerlinNoise1D(Clock*.48f)*.85f+.44f*FMath::Sin(Clock*.65f);
    float Day=Preset==3 ? 0.f : FMath::SmoothStep(-.22f,.43f,FMath::Sin(.32f+Clock*(2*PI/900.f)));
    if (Preset==0 && DayTarget>=0)
    {
        // The first call lands on the hour; after that the light goes out of the sky over a minute or so.
        DayNow=DayNow<0 ? DayTarget : FMath::FInterpConstantTo(DayNow,DayTarget,Dt,.004f);
        Day=DayNow;
    }
    else DayNow=-1;
    if (Post)
    {
        // Night is exposed for the torch, not lifted into day.
        static float NightEV=[]{ float V=1.5f; FParse::Value(FCommandLine::Get(),TEXT("GameEV="),V); return V; }();
        static const bool Reel=FParse::Param(FCommandLine::Get(),TEXT("Trailer"));    // its takes carry their own exposure
        const bool Told=Preset==0 && DayTarget>=0;
        const float Night=(1-FMath::SmoothStep(.02f,.3f,Day))*(Reel && !Told ? 0.f : 1.f);
        const float Floor=Told ? NightEV : NightEV+.5f;       // open waves fight wider than the story's torch-lit rooms
        Post->Settings.AutoExposureMinBrightness=FMath::Lerp(4.f,Floor,Night);
        Post->Settings.AutoExposureMaxBrightness=FMath::Lerp(13.f,Floor+.9f,Night);
        Post->Settings.FilmGrainIntensity=FMath::Lerp(.06f,.16f,Night);
        Post->Settings.VignetteIntensity=FMath::Lerp(.22f,.42f,Night);
        Post->Settings.LocalExposureShadowContrastScale=FMath::Lerp(.72f,1.f,Night);
    }
    const bool bNoon=Hero::bDayOne && Day>.5f;        // its later scenes keep the ordinary sky
    if (Post && Hero::bDayOne && !bNoon) { Post->Settings.AutoExposureBias=.8f; Post->Settings.ColorSaturation=FVector4(.9f,.92f,.96f,1); }
    if (Post && bNoon)
    {
        Post->Settings.AutoExposureBias=.55f;
        Post->Settings.LocalExposureShadowContrastScale=.55f;
        Post->Settings.VignetteIntensity=.12f;
        Post->Settings.FilmGrainIntensity=.03f;
        Post->Settings.ColorSaturation=FVector4(1.06f,1.05f,1.03f,1);
    }
    Daylight=Day*(1-.45f*Storm);
    const float WaterDistance=FMath::Max(0.,FMath::Max(Eye.X+20000.,-73500.-Eye.X));
    const float Shore=1-FMath::SmoothStep(300.f,3600.f,WaterDistance);
    // Moored boats ride the same waves the water shows: sample the surface under bow, stern and
    // both gunwales, then follow with the lag of a hull's mass, swinging a little on the mooring.
    const float Now=GetWorld()->GetTimeSeconds();
    if (BoatPose.Num()!=Boats.Num())
    {
        BoatPose.SetNum(Boats.Num());
        for (int I=0; I<Boats.Num(); ++I) BoatPose[I]={Boats[I]->GetActorLocation(),Boats[I]->GetActorRotation(),FVector::ZeroVector};
    }
    for (int I=0; I<Boats.Num(); ++I)
    {
        FBoatPose& B=BoatPose[I];
        const float Yaw=B.Anchor.Yaw+5.f*FMath::Sin(Now*.09f+I*1.7f)*(1+Storm);
        const FVector Fwd=FRotator(0,Yaw,0).Vector(), Side(-Fwd.Y,Fwd.X,0);
        const FVector C=B.Mooring;
        auto H=[&](const FVector& P){ return float(Charles::Height(P.X,P.Y,Now,Storm)); };
        const float Bow=H(C+Fwd*190), Stern=H(C-Fwd*190), Port=H(C-Side*75), Star=H(C+Side*75);
        const float Target=(Bow+Stern+Port+Star)*.25f+2.f;
        // Heave as a damped spring: the hull lags and overshoots the surface slightly.
        B.Velocity.Z+=((Target-float(B.Z))*14.f-B.Velocity.Z*3.6f)*Dt;
        B.Z+=B.Velocity.Z*Dt;
        B.Pitch=FMath::FInterpTo(B.Pitch,FMath::RadiansToDegrees(FMath::Atan2(Bow-Stern,380.f)),Dt,3.2f);
        B.Roll=FMath::FInterpTo(B.Roll,FMath::RadiansToDegrees(FMath::Atan2(Star-Port,150.f))*1.35f,Dt,2.6f);
        Boats[I]->SetActorLocationAndRotation({C.X,C.Y,B.Z},FRotator(-B.Pitch,Yaw,B.Roll));
        // Hulls slap the water as they heave: small rings off the near boats.
        if (FMath::Fmod(Now+I*.83f,2.6f)<Dt && FVector::DistSquared2D(C,Eye)<FMath::Square(4000.f))
            Ripple(C+Side*(I%2 ? 70.f : -70.f),.12f+.25f*Storm+FMath::Abs(B.Velocity.Z)*.004f);
    }
    if ((NextFlash-=Dt)<=0 && Storm>.68f)
    {
        NextFlash=Random.FRandRange(13,32);
        FlashTime=.32f;
        if (auto* GM=Cast<ACampusGameMode>(UGameplayStatics::GetGameMode(this))) GM->TrailerEvent(TEXT("Lightning"),GetActorLocation(),1,1);
        ThunderDelay=Random.FRandRange(.68,2.8);
    }
    if (ThunderDelay>0 && (ThunderDelay-=Dt)<=0)
    {
        UGameplayStatics::PlaySound2D(this,Thunder,.66f,Random.FRandRange(.85,1.14));
        if (auto* GM=Cast<ACampusGameMode>(UGameplayStatics::GetGameMode(this))) GM->TrailerEvent(TEXT("Thunder"),GetActorLocation(),1,1);
    }
    FlashTime=FMath::Max(0.f,FlashTime-Dt);
    if (Moon) Moon->SetIntensity((1-Day)*.67f*MoonScale + 21*FlashTime*FMath::Square(FMath::Sin(FlashTime*19.f)));
    if ((LightTimer-=Dt)<=0)
    {
        LightTimer=.12f;
        const float Haze=FMath::Clamp(.48f+.43f*FMath::PerlinNoise1D(Clock*.056f)+.18f*Gust,0.f,1.f);
        if (Sun)
        {
            // Day One is held a little after noon in October: high enough to be warm, low enough for long leaf shadows.
            Sun->SetWorldRotation(bNoon ? FRotator(-37,52,0) : FRotator(-4-26*Day, -54+Clock*.4,0));
            Sun->SetIntensity(Day*(26-21*Storm));
            // Fog, glass and water take one directional light: whichever is up.
            Sun->SetForwardShadingPriority(Day>.03f ? 1 : 0);
            if (Moon) Moon->SetForwardShadingPriority(Day>.03f ? 0 : 1);
            Sun->SetLightColor(FMath::Lerp(FMath::Lerp(FLinearColor(1,.47f,.2f),FLinearColor(1,.88f,.74f),FMath::SmoothStep(.1f,.6f,Day)),FLinearColor(.68f,.78f,.96f),Storm));
        }
        if (Sky) Sky->SetIntensity((.65f+2.3f*Day)*SkyBoost*(bNoon ? 1.9f : 1.f));
        if (Sky && Hero::bDayOne) Sky->SetLightColor(bNoon ? FLinearColor(1,.9f,.74f) : FLinearColor(1,1,1));   // light bounced back off the stone and the leaves
        if (Cloud) Cloud->SetLayerBottomAltitude(2.35f-Storm*1.65f);
        if (Fog)
        {
            Fog->SetFogDensity(.011f+.008f*Haze+Storm*(.021f+.012f*Haze)+.006f*Shore+FogExtra);
            Fog->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.022f,.035f,.067f),FLinearColor(.26f,.34f,.46f),Day));
            Fog->SetVolumetricFogExtinctionScale(.43f+Storm*.53f);
        }
        for (auto* D : Surfaces) D->SetScalarParameterValue("Storm",Storm);
        FCollisionQueryParams Query;
        Query.AddIgnoredActor(Player);
        bCovered=GetWorld()->LineTraceTestByChannel(Eye,Eye+FVector(0,0,2100),ECC_Visibility,Query);
        Music=FMath::FInterpTo(Music,Danger,.12f,Danger>Music ? 2.4f : .48f);
        const float Volumes[]={.105f+.09f*Storm,.42f*Storm,Shore*.26f,.23f*Music,.54f*Evacuation};
        for (int I=0; I<Beds.Num(); ++I)
            if (Beds[I]) Beds[I]->SetVolumeMultiplier(FMath::Max(.001f,Volumes[I]*(bCovered && I<3?.28f:1.f)));
    }
    Rain->SetVisibility(!bCovered && Storm>.035f);
    // Even with no visible drops, retain the last listener position for detecting cuts.
    FVector Travel=Eye-GetActorLocation();
    SetActorLocation(Eye);
    if (!Rain->IsVisible()) return;
    const FVector V(122+170*Storm+97*Gust, 68*Gust, -1040);
    const FQuat Rotation=FRotationMatrix::MakeFromZ(V).ToQuat();
    // Keep drops fixed in world space as the player runs, wrapping at the rain volume edges.
    if (Travel.SizeSquared()>FMath::Square(800.)) Travel=FVector::ZeroVector;
    for (auto& D : Drops)
    {
        FVector P=D.GetLocation()+V*Dt-Travel;
        if (P.Z<-360) { P.Z+=1300; P.X=Random.FRandRange(-1200,1200); P.Y=Random.FRandRange(-1200,1200); }
        if (P.Z>940) P.Z-=1300;
        if (P.X>1200) P.X-=2400;
        if (P.X<-1200) P.X+=2400;
        if (P.Y>1200) P.Y-=2400;
        if (P.Y<-1200) P.Y+=2400;
        // Nothing falls through the lens.
        if (P.SizeSquared2D()<FMath::Square(150.)) { const FVector Out=P.GetSafeNormal2D()*150; P.X=Out.X; P.Y=Out.Y; }
        D.SetLocation(P);
        D.SetRotation(Rotation);
    }
    Rain->BatchUpdateInstancesTransforms(0,Drops,false,true,true);
}
