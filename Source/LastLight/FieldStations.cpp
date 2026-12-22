#include "HeroScene.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace Hero
{
static void WorkLight(AActor* A,FVector At,FLinearColor Color,float Power)
{
    auto* L=NewObject<UPointLightComponent>(A);
    L->SetupAttachment(A->GetRootComponent());
    L->SetRelativeLocation(At);
    L->SetLightColor(Color);
    L->SetIntensityUnits(ELightUnits::Candelas);
    L->SetIntensity(Power);
    if (Color.B>Color.R) L->ComponentTags.Add("GridLight");
    L->SetAttenuationRadius(890);
    L->SetCastShadows(true);
    L->RegisterComponent();
}

void Stations(UWorld* W)
{
    // Fictional field sites. Keep a continuous centre aisle for pursuit and retreat.
    auto* A=NewActor(W);
    FMeshData Lab, Shell, Deck, Cabinet, Trim, Benches, Fixtures, PaintLines, Pipe, Glass;
    const FLinearColor Blue(.53f,.81f,1), Amber(1,.44f,.16f);
    auto* Iron=Paint(A,{.045f,.059f,.067f},.47f,.38f);
    auto* Glow=UMaterialInstanceDynamic::Create(Mat(TEXT("M_Light")),A);
    Glow->SetVectorParameterValue("Color",Blue);
    Glow->SetScalarParameterValue("Intensity",12);
    auto Strip=[&](FVector P)
    {
        Trim.Box(P,{103,23,5});
        Fixtures.Box(P-FVector(0,0,6),{91,13,2});
        WorkLight(A,P-FVector(0,0,36),Blue,265);
    };

    for (int S : {-1,1})
    {
        // Teaching annex. Entry at both ends, window bays along each side.
        Shell.Box({-14200.+S*815,12000,49},{15,1040,56});
        Shell.Box({-14200.+S*815,12000,328},{15,1040,49});
        for (int I=-5;I<=5;++I)
            Shell.Box({-14200.+S*815,12000.+202*I,192},{15,12,90});
        if (S < 0) Glass.Box({-14200.+S*815,12000,191},{2,1010,88});
        else Shell.Box({-14200.+S*815,12000,191},{14,1010,88});
        for (int J : {-1,1})
        {
            Shell.Box({-14200.+J*494,12000.+S*1030,182},{329,13,189});
            Trim.Box({-14200.+J*164,12000.+S*1030,128},{6,18,133});
        }
        Shell.Box({-14200,12000.+S*1030,312},{196,16,60});
        Trim.Box({-14200,12000.+S*1048,319},{288,5,38});
        Sign(A,{-14200,12000.+S*1056,319},90*S,TEXT("FIELD SCHOOL    /    04"),38);
    }
    Shell.Box({-14200,12000,388},{872,1090,18});
    Classroom(W);
    Hero::Lab(W);
    // Underground utility laboratory below the verge. Both end ramps are accessible.
    for (int S : {-1,1})
    {
        const double Y=-5400+S*1500;
        const FVector N=FVector(0,-S*.35,1).GetSafeNormal();
        Lab.Quad(Lab.Vert({-14640,Y,-460},N),Lab.Vert({-13760,Y,-460},N),
                   Lab.Vert({-13760,Y+S*1300,-6},N),Lab.Vert({-14640,Y+S*1300,-6},N));
        Lab.Box({-14200.+S*447,-5400,-236},{12,2800,230});
        for (int I=0;I<4;++I)
            Pipe.Tube({-14200.+S*386,-6870,-91.-I*24},{-14200.+S*386,-3930,-91.-I*24},10,10,10,true);
        for (int I=-3;I<=3;++I)
        {
            Lab.Box({-14200.+S*409,-5400.+440*I,-235},{30,28,228});
            Trim.Box({-14200.+S*366,-5400.+440*I,-235},{11,16,215});
        }
        Benches.Box({-14200.+S*307,-5400,-410},{67,683,49});
        Trim.Box({-14200.+S*307,-5400,-357},{72,688,5});
        Trim.Box({-14200,-5400.+S*1500,-52},{328,12,47});
        Sign(A,{-14200,-5400.+S*1515,-53},90*S,TEXT("B 2    /    RESEARCH"),40);
        for (int J : {-1,1})
        {
            Trim.Box({-14200.+J*438,-5400.+S*2150,92},{5,650,4});
            for (int I=0;I<=5;++I)
                Trim.Box({-14200.+J*438,-5400.+S*(1500+260*I),43},{5,5,52});
        }
    }
    Lab.Box({-14200,-5400,-475},{440,1500,15});
    Lab.Box({-14200,-5400,-30},{440,1500,24});
    for (int I=-1;I<=1;++I) Strip({-14200,-5400.+1050*I,-83});
    WorkLight(A,{-14200,-6020,-230},Amber,180);

    // Emergency landing site with a flight of 26 concrete steps at the bridge end.
    Deck.Box({-14200,-13700,224},{949,1250,230});
    for (int I=0;I<26;++I)
    {
        double Top=-6+(I+1)*460./26;
        Deck.Box({-14200,-15970.+40*I,(Top-8)*.5},{244,20,(Top+8)*.5});
        PaintLines.Box({-14200,-15988.+40*I,Top+.6},{240,2,.5});
    }
    for (int S : {-1,1})
    {
        Pipe.Tube({-14200.+S*240,-15990,96},{-14200.+S*240,-14950,555},5,5,8,true);
        for (int I=0;I<6;++I)
            Pipe.Box({-14200.+S*240,-15990.+208*I,46.+92*I},{4,4,51});
        PaintLines.Box({-14200.+S*142,-13700,456},{28,239,1});
        for (int J : {-1,1})
        {
            const FVector L(-14200.+S*820,-13700.+J*1100,492);
            Trim.Box(L,{14,14,41});
            Fixtures.Box(L+FVector(0,0,50),{16,16,10});
            WorkLight(A,L+FVector(0,0,74),Amber,245);
        }
    }
    PaintLines.Box({-14200,-13700,456},{126,30,1});
    for (int I=0; I<72; ++I)
    {
        auto P=[](int J){return FVector(-14200+510*FMath::Cos(J*PI/36),-13700+510*FMath::Sin(J*PI/36),455);};
        const FVector O(-14200,-13700,0), P0=P(I)-O, P1=P(I+1)-O, Up(0,0,1);
        auto Rim=[&](const FVector& Q,double K){return PaintLines.Vert(O+FVector(Q.X*K,Q.Y*K,455.6),Up);};
        PaintLines.Quad(Rim(P0,.965),Rim(P0,1),Rim(P1,1),Rim(P1,.965));
    }
    Trim.Box({-15155,-13700,246},{8,490,103});
    Sign(A,{-15166,-13700,246},180,TEXT("EVACUATION   /   ROOF\nSTAIRS AT WEST END"),66);
    // Emergency switchgear and radio repeater.
    for (const FVector P : {FVector(-18100,16700,-8),FVector(-23300,-19060,456)})
    {
        // A utility cabinet on a poured plinth: two doors a side, louvres, hinges, a sloped rain cap.
        Benches.Box(P+FVector(0,0,4),{64,128,9});
        Cabinet.Box(P+FVector(0,0,93),{50,114,80});
        Cabinet.Box(P+FVector(0,0,176),{57,121,4});
        for (int E : {-1,1})
        {
            for (int I : {-1,1}) Cabinet.Box(P+FVector(E*51,I*57,92),{2,54,74});
            for (int K=0;K<9;++K) Cabinet.Box(P+FVector(0,E*115,118+K*5.),{30,1.4,1.4});
            Cabinet.Box(P+FVector(0,E*115,60),{38,1.2,36});
            for (int I : {-1,1}) for (int K : {-1,1}) Pipe.Box(P+FVector(E*53.4,I*110,92+K*52),{1.6,3,7});
            Pipe.Box(P+FVector(E*54.,7,92),{3,2,13});
            PaintLines.Box(P+FVector(E*53.2,-57,142),{.4,17,12});
        }
        for (int I : {-1,1})
        {
            Fixtures.Box(P+FVector(54,I*64,135),{3,28,8});
            for (int K=0;K<7;++K) Pipe.Box(P+FVector(54,I*64,44+K*8),{3,42,2});
        }
        Pipe.Tube(P,P+FVector(0,0,582),6,4,8,true);
        for (int I=0;I<5;++I) Pipe.Box(P+FVector(0,0,400+I*36),{2,112.-12*I,3});
        WorkLight(A,P+FVector(109,0,179),Amber,380);
    }
    Emit(A,Shell,Mat(TEXT("MI_DressedStone")),true);
    Emit(A,Deck,Surfaced(A,TEXT("concrete_wall_008"),{.8f,.93f,1.12f},420,1.1f),true);
    // Bare cast concrete below ground, stained and a little wet: nothing grows down here.
    auto* Cast=UMaterialInstanceDynamic::Create(Mat(TEXT("M_Interior")),A);
    const TCHAR* Maps[][2]={{TEXT("BaseColorTex"),TEXT("Diffuse")},{TEXT("NormalTex"),TEXT("nor_dx")},{TEXT("RoughnessTex"),TEXT("Rough")}};
    if (Cast)
    {
        for (auto& M : Maps)
            if (auto* T=LoadObject<UTexture>(nullptr,*FString::Printf(TEXT("/Game/Environment/Hero/Textures/T_concrete_wall_008_%s_2k.T_concrete_wall_008_%s_2k"),M[1],M[1])))
                Cast->SetTextureParameterValue(M[0],T);
        Cast->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.62f,.62f,.66f));
        Cast->SetScalarParameterValue(TEXT("TileSize"),420);
        Cast->SetScalarParameterValue(TEXT("RoughnessScale"),.62f);
        Cast->SetScalarParameterValue(TEXT("GrimeStrength"),.75f);
        Cast->SetScalarParameterValue(TEXT("GrimeTile"),1100);
        Cast->SetScalarParameterValue(TEXT("FloorZ"),-460);
        Cast->SetScalarParameterValue(TEXT("KickHeight"),130);
        Cast->SetScalarParameterValue(TEXT("KickStrength"),.6f);
    }
    Emit(A,Lab,Cast,true);
    Emit(A,Cabinet,Surfaced(A,TEXT("beige_wall_002"),{.2f,.33f,.25f},150,.62f),true);
    Emit(A,Trim,Iron,true);
    Emit(A,Glass,Mat(TEXT("M_Glass")),true);
    Emit(A,Pipe,Mat(TEXT("MI_RustyMetal")),true);
    Emit(A,Benches,Mat(TEXT("MI_Granite")),true);
    Emit(A,PaintLines,Paint(A,{.83f,.69f,.35f},0,.46f),false);
    Emit(A,Fixtures,Glow,false);
    for (auto P : {FVector(-21460,26085,-135),FVector(-14680,12790,-6),FVector(-13800,11260,-6),FVector(-18120,16520,-8),
                  FVector(-14408,-6240,-460),FVector(-13920,-4150,-460),FVector(-14550,-15400,-6)})
        Place(W,Prop(TEXT("vintage_suitcase")),P,FRotator(0,34,0),false);
}
}
