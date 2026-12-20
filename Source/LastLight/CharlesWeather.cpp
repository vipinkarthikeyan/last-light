#include "CharlesWeather.h"
#include "HeroScene.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"

#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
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
    for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) Sky=It->GetLightComponent();
    for (TActorIterator<AVolumetricCloud> It(GetWorld()); It; ++It) Cloud=It->FindComponentByClass<UVolumetricCloudComponent>();
    TArray<AActor*> Owners;
    UGameplayStatics::GetAllActorsWithTag(this,"WeatherSurface",Owners);
    for (auto* A : Owners)
    {
        TInlineComponentArray<UMeshComponent*> Meshes(A);
        for (auto* M : Meshes)
            if (M->ComponentHasTag("Basin") || M->ComponentHasTag("WetRoad"))
                if (auto* D=M->CreateDynamicMaterialInstance(0)) Surfaces.Add(D);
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
        auto* Wave=LoadObject<USoundWave>(nullptr,*FString::Printf(TEXT("/Game/Audio/Court/%s.%s"),Name,Name));
        Beds.Add(UGameplayStatics::SpawnSound2D(this,Wave,.001f,1,0,nullptr,false,false));
    }
    Thunder=LoadObject<USoundWave>(nullptr,TEXT("/Game/Audio/Court/Thunder.Thunder"));
    FParse::Value(FCommandLine::Get(),TEXT("Weather="),Preset);
    FParse::Value(FCommandLine::Get(),TEXT("HourOffset="),Clock);
    FParse::Value(FCommandLine::Get(),TEXT("SkyBoost="),SkyBoost);
    if (Preset==2) Storm=1;
    if (Preset==1) Storm=0;
}

void ACharlesWeather::CycleWeather() { Preset=(Preset+1)%4; }

void ACharlesWeather::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* Player=UGameplayStatics::GetPlayerPawn(this,0);
    if (!Player) return;
    Clock+=Dt;
    const FVector Eye=Player->GetPawnViewLocation();
    const float Front=FMath::SmoothStep(-.36f,.84f,FMath::Sin(Clock*.026f-.15f)+.17f*FMath::Sin(Clock*.103f));
    Storm=FMath::FInterpConstantTo(Storm,Preset==0?Front:Preset==2?1.f:0.f,Dt,.24f);
    const float Gust=FMath::PerlinNoise1D(Clock*.48f)*.85f+.44f*FMath::Sin(Clock*.65f);
    const float Day=Preset==3 ? 0.f : FMath::SmoothStep(-.22f,.43f,FMath::Sin(.32f+Clock*(2*PI/900.f)));
    Daylight=Day*(1-.45f*Storm);
    const float WaterDistance=FMath::Max(0.,FMath::Max(Eye.X+20000.,-73500.-Eye.X));
    const float Shore=1-FMath::SmoothStep(300.f,3600.f,WaterDistance);
    for (int I=0; I<Boats.Num(); ++I)
    {
        const auto P=Boats[I]->GetActorLocation();
        const float T=Clock*1.54f-P.X*.0021f-P.Y*.0012f;
        Boats[I]->SetActorLocationAndRotation({P.X,P.Y,-195.-(2.7+Storm*2.7)*FMath::Sin(T)},
            FRotator(1.1*FMath::Cos(T), -90+4*FMath::Sin(.21*T+I), (1.6+2.5*Storm)*FMath::Sin(T*1.3)));
    }
    if ((NextFlash-=Dt)<=0 && Storm>.68f)
    {
        NextFlash=Random.FRandRange(13,32);
        FlashTime=.32f;
        ThunderDelay=Random.FRandRange(.68,2.8);
    }
    if (ThunderDelay>0 && (ThunderDelay-=Dt)<=0)
        UGameplayStatics::PlaySound2D(this,Thunder,.66f,Random.FRandRange(.85,1.14));
    FlashTime=FMath::Max(0.f,FlashTime-Dt);
    if (Moon) Moon->SetIntensity((1-Day)*.67f + 21*FlashTime*FMath::Square(FMath::Sin(FlashTime*19.f)));
    if ((LightTimer-=Dt)<=0)
    {
        LightTimer=.12f;
        const float Haze=FMath::Clamp(.48f+.43f*FMath::PerlinNoise1D(Clock*.056f)+.18f*Gust,0.f,1.f);
        if (Sun)
        {
            Sun->SetWorldRotation(FRotator(-4-26*Day, -54+Clock*.4,0));
            Sun->SetIntensity(Day*(31-26*Storm));
            Sun->SetLightColor(FMath::Lerp(FLinearColor(1,.81f,.62f),FLinearColor(.68f,.78f,.96f),Storm));
        }
        if (Sky) Sky->SetIntensity((.65f+1.55f*Day)*SkyBoost);
        if (Cloud) Cloud->SetLayerBottomAltitude(2.35f-Storm*1.65f);
        if (Fog)
        {
            Fog->SetFogDensity(.007f+.006f*Haze+Storm*(.018f+.012f*Haze)+.004f*Shore);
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
    if (!Rain->IsVisible()) return;
    const FVector V(122+170*Storm+97*Gust, 68*Gust, -1040);
    const FQuat Rotation=FRotationMatrix::MakeFromZ(V).ToQuat();
    // Keep drops fixed in world space as the player runs, wrapping at the rain volume edges.
    FVector Travel=Eye-GetActorLocation();
    if (Travel.SizeSquared()>FMath::Square(800.)) Travel=FVector::ZeroVector;
    SetActorLocation(Eye);
    for (auto& D : Drops)
    {
        FVector P=D.GetLocation()+V*Dt-Travel;
        if (P.Z<-360) { P.Z+=1300; P.X=Random.FRandRange(-1200,1200); P.Y=Random.FRandRange(-1200,1200); }
        if (P.Z>940) P.Z-=1300;
        if (P.X>1200) P.X-=2400;
        if (P.X<-1200) P.X+=2400;
        if (P.Y>1200) P.Y-=2400;
        if (P.Y<-1200) P.Y+=2400;
        D.SetLocation(P);
        D.SetRotation(Rotation);
    }
    Rain->BatchUpdateInstancesTransforms(0,Drops,false,true,true);
}
