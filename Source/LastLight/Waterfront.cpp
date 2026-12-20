#include "HeroScene.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace Hero
{
void Sign(AActor* Owner, FVector At, float Yaw, const FString& Text, float Size)
{
    auto* Type = NewObject<UTextRenderComponent>(Owner);
    Type->SetupAttachment(Owner->GetRootComponent());
    Type->SetRelativeLocationAndRotation(At, FRotator(0,Yaw,0));
    Type->SetHorizontalAlignment(EHTA_Center);
    Type->SetVerticalAlignment(EVRTA_TextCenter);
    Type->SetWorldSize(Size);
    Type->SetTextRenderColor(FColor(249,235,191));
    Type->SetText(FText::FromString(Text));
    Type->RegisterComponent();
}

static void Dinghy(UWorld* W, FVector Mooring, int I, UMaterialInterface* Metal)
{
    AActor* A = NewActor(W,Mooring);
    A->Tags.Add(TEXT("Moored"));
    FMeshData Hull, Trim, Rig, Cockpit;
    // Cross sections from square stern to stem, with a flared gunwale and rolled lip.
    auto Point = [](double T,double S,double H)
    {
        const double Beam = 83*FMath::Pow(1.-T*T*T,.77)*(.7+.4*FMath::Sin(PI*T));
        return FVector(T*435-218,S*(1+Beam*(.38+.62*H)), -34+H*(69+16*T*T*T));
    };
    for (int S : {-1,1})
        for (int K=0; K<18; ++K)
        {
            double U=K/18.,V=(K+1)/18.;
            for (int J=0; J<4; ++J)
            {
                auto P=Point(U,S,J*.25),Q=Point(V,S,J*.25),R=Point(V,S,(J+1)*.25),B=Point(U,S,(J+1)*.25);
                FVector N=FVector::CrossProduct(B-P,Q-P).GetSafeNormal()*S;
                Hull.Quad(Hull.Vert(P,N),Hull.Vert(Q,N),Hull.Vert(R,N),Hull.Vert(B,N));
            }
            FVector P=Point(U,S,1),Q=Point(V,S,1);
            Trim.Tube(P,Q,3,3,6,false);
            Cockpit.Quad(Cockpit.Vert(P,FVector::UpVector),Cockpit.Vert(Q,FVector::UpVector),
                Cockpit.Vert(Point(V,0,1),FVector::UpVector),Cockpit.Vert(Point(U,0,1),FVector::UpVector));
        }
    Trim.Box({-216,0,9},{3,54,25});
    Trim.Box({-95,0,42},{16,68,4});
    Trim.Box({55,0,42},{14,78,4});
    Rig.Tube({74,0,34},{74,0,660},4.1f,2.5f,8,true);
    Rig.Tube({74,0,119},{-192,0,117},4,4,8,true);
    for (int S : {-1,1}) Rig.Tube({34,S*77.,39},{74,0,520},.69f,.69f,5,false);
    Rig.Tube({204,0,49},{74,0,527},.8f,.8f,5,false);
    Trim.Tube({70,0,127},{-183,0,126},9,5,9,true);
    const FLinearColor Paints[]={{.55f,.08f,.035f},{.034f,.155f,.29f},{.68f,.54f,.18f},{.74f,.77f,.78f},{.057f,.32f,.28f}};
    Emit(A,Hull,Paint(A,Paints[I%5],.05f,.28f),false);
    Emit(A,Trim,Paint(A,{.72f,.72f,.63f},0,.41f),false);
    Emit(A,Rig,Metal,false);
    Emit(A,Cockpit,Paint(A,{.045f,.064f,.078f},0,.47f),false);
}

void Waterfront(UWorld* W)
{
    AActor* Pier = NewActor(W,{-20000,26000,0});
    FMeshData Deck, Timber, Rails, Caps, Building, Roof;
    auto* Metal=Paint(Pier,{.15f,.176f,.18f},.65f,.38f);
    // Accessible gangway, then a timber float parallel to the river wall.
    const FVector N=FVector(-.118,0,1).GetSafeNormal();
    auto Ramp = [&](double A,double B)
    {
        Deck.Quad(Deck.Vert({A,-202,A*.118-3},N),Deck.Vert({A,202,A*.118-3},N),
                  Deck.Vert({B,202,B*.118-3},N),Deck.Vert({B,-202,B*.118-3},N));
    };
    Ramp(15,-1150);
    for (int S : {-1,1})
    {
        for (int H : {52,106}) Rails.Tube({0,200.*S,double(H)},{-1150,200.*S,H-136.},4,4,8,true);
        for (int I=0; I<8; ++I) Rails.Box({-156.*I,200.*S,49.-I*18.4},{3,3,53});
    }
    Deck.Box({-1370,0,-160},{230,2550,22});
    for (int I=-84; I<=84; ++I)
        Timber.Box({-1370,I*30.,-137},{231,14.4,2});
    for (int I=-5; I<=5; ++I)
    {
        for (int S : {-1,1})
        {
            if (I==0 && S>0) continue;
            FVector Base(-1370+S*220,I*490,-250);
            Rails.Tube(Base,Base+FVector(0,0,206),13,12,12,true);
            Caps.Tube(Base+FVector(0,0,205),Base+FVector(0,0,220),13,11,12,true);
        }
        if (I!=0) Dinghy(W,{-21705.,26000.+I*490,-195},I+5,Metal);
    }
    // Boat shed on pilings with high windows and a deep eave.
    Deck.Box({-530,1160,-149},{475,796,45});
    Building.Box({-520,1200,43},{420,710,148});
    for (int I=0;I<7;++I)
    {
        Rails.Box({-944,610.+I*193,92},{6,82,52});
        Caps.Box({-951,610.+I*193,92},{2,78,45});
    }
    Roof.Box({-520,1200,206},{500,790,18});
    Roof.Box({-500,485,93},{345,10,47});
    Sign(Pier,{-500,472,94},-90,TEXT("M I T    S A I L I N G"),49);
    // Cedar battens, divided window lights, roof flashing and the riverside rescue stations.
    FMeshData Cedar, Rescue, Tape, Windows, Cable;
    for (int I=0;I<48;++I) Cedar.Box({-105.-I*17.6,488,43},{1.6,3,145});
    for (int I=0;I<79;++I) Cedar.Box({-98,496.+I*18,43},{3,1.8,145});
    for (int I=0;I<4;++I)
    {
        FVector P(-239.-I*179,475,-22);
        Roof.Box(P,{87,7,58});
        Windows.Box(P-FVector(0,9,0),{78,4,51});
        Rails.Box(P-FVector(0,14,0),{3,2,53});
    }
    for (int I=0;I<8;++I)
    {
        FVector P(-92,587.+I*173,71);
        Roof.Box(P,{7,85,68});
        Windows.Box(P+FVector(8,0,0),{4,77,62});
        Rails.Box(P+FVector(13,0,0),{2,3,62});
    }
    for (int I : {-1,1})
    {
        Rails.Box({-520.+486*I,1200,226},{14,791,4});
        Rails.Box({-520,1200.+784*I,228},{500,7,6});
        Rails.Tube({-520.+406*I,455,-116},{-520.+406*I,455,193},7,7,10,true);
        Roof.Box({-520.+292*I,440,174},{49,17,8});
        Caps.Box({-520.+292*I,440,164},{42,11,3});
        auto* Fixture=NewObject<UPointLightComponent>(Pier);
        Fixture->SetupAttachment(Pier->GetRootComponent());
        Fixture->SetRelativeLocation({-520.+292*I,393,151});
        Fixture->SetLightColor({1,.66f,.39f});
        Fixture->SetIntensity(0);
        Fixture->ComponentTags.Add(TEXT("DriveLight"));
        Fixture->ComponentTags.Add(TEXT("On=1850"));
        Fixture->SetAttenuationRadius(380);
        Fixture->SetCastShadows(false);
        Fixture->RegisterComponent();
    }
    for (int J=0;J<24;++J) Rails.Box({-520,430.+J*66,225},{480,2,2});
    Rails.Tube({-390,930,216},{-390,930,844},6,3,12,true);
    Caps.Tube({-390,930,844},{-390,930,857},6,6,8,true);
    Rails.Tube({-390,782,659},{-390,1078,659},3,3,8,true);
    for (int S : {-1,1}) Cable.Tube({-390,930.+148*S,659},{-390,930.+149*S,226},1,1,5,true);
    for (const FVector O : {FVector(-121,-188,47),FVector(-787,187,-41),FVector(-111,428,68)})
    {
        // Shared cross sections prevent cracks on the outer edge of the ring in close-ups.
        auto Ring=[&](FMeshData& Mesh,int K,double Radius,double Thickness)
        {
            auto Vertex=[&](int I,int J)
            {
                const double Angle=I*PI/24, Roll=J*PI/8;
                const FVector Radial(FMath::Cos(Angle),0,FMath::Sin(Angle));
                const FVector Normal=Radial*FMath::Cos(Roll)+FVector::YAxisVector*FMath::Sin(Roll);
                return Mesh.Vert(O+Radial*Radius+Normal*Thickness,Normal);
            };
            for (int J=0; J<16; ++J)
                Mesh.Quad(Vertex(K,J),Vertex(K+1,J),Vertex(K+1,J+1),Vertex(K,J+1));
        };
        for (int K=0;K<48;++K)
        {
            Ring(K%12<3 ? Tape : Rescue,K,34,8);
            Ring(Cable,K,44,1);
        }
    }
    for (int I=-5;I<=5;++I)
    {
        if (I==0) continue;
        const FVector Cleat(-1575,I*490.+72,-132);
        Rails.Box(Cleat,{5,5,7});
        Rails.Box(Cleat+FVector(0,0,7),{4,18,3});
        Cable.Tube(Cleat,{-1685.,I*490.+157,-136},1,1,6,false);
        Rescue.Tube({-1604,I*490.+118,-179},{-1604,I*490.+118,-131},12,10,14,true);
    }
    Emit(Pier,Cable,Paint(Pier,{.52f,.45f,.29f},0,.77f),false);
    Emit(Pier,Rescue,Paint(Pier,{.91f,.09f,.009f},0,.39f),false);
    Emit(Pier,Tape,Paint(Pier,{.88f,.82f,.68f},0,.32f),false);
    Emit(Pier,Windows,Paint(Pier,{.038f,.082f,.095f},.63f,.18f),false);
    Emit(Pier,Cedar,Paint(Pier,{.14f,.079f,.046f},0,.68f),false);
    Emit(Pier,Deck,Mat(TEXT("MI_Granite")),true);
    Emit(Pier,Timber,Paint(Pier,{.16f,.092f,.052f},0,.47f),false);
    Emit(Pier,Rails,Metal,true);
    Emit(Pier,Building,Mat(TEXT("MI_DressedStone")),true);
    Emit(Pier,Roof,Paint(Pier,{.03f,.065f,.078f},.35f,.41f),true);
    auto* Light=UMaterialInstanceDynamic::Create(Mat(TEXT("M_Light")),Pier);
    Light->SetVectorParameterValue(TEXT("Color"),FLinearColor(1,.55f,.24f));
    Light->SetScalarParameterValue(TEXT("Intensity"),0);
    if (auto* CapMesh=Emit(Pier,Caps,Light,false))
    {
        CapMesh->ComponentTags.Add(TEXT("DriveGlow"));
        CapMesh->ComponentTags.Add(TEXT("On=6"));
    }

    // Vary roof lines with penthouses, services, mullions and a lit antenna.
    AActor* Skyline=NewActor(W);
    FMeshData Crown, Lights, Ribs;
    FRandomStream R(5137);
    for (int I=0; I<42; ++I)
    {
        const FVector Site(R.FRandRange(-136000,-95000),R.FRandRange(12000,148000),0);
        const double Height=R.FRandRange(4500,14800), Width=R.FRandRange(1000,2700);
        Crown.Box(Site+FVector(0,0,Height*.5),{Width,Width,Height*.5});
        Crown.Box(Site+FVector(0,0,Height+310),{Width*.61,Width*.67,310});
        if (I%3==0) Lights.Box(Site+FVector(0,0,Height-160),{Width+10,Width+10,18});
        for (int J=-3; J<=3; ++J)
            Ribs.Box(Site+FVector(Width+8,J*Width*.31,Height*.5),{15,16,Height*.5});
    }
    for (int I=-8;I<=8;++I)
    {
        Ribs.Box({-135382.,78000.+I*310,11000},{23,31,10600});
        Ribs.Box({-138000.+I*310,75382,11000},{31,23,10600});
    }
    for (int J=0;J<3;++J) Lights.Box({-138000,78000,21100.+J*180},{2630,2630,26});
    Ribs.Tube({-138000,78000,23800},{-138000,78000,27100},90,21,8,true);
    Lights.Box({-138000,78000,27100},{50,50,60});
    Emit(Skyline,Crown,Blackout(UMaterialInstanceDynamic::Create(Mat(TEXT("M_Facade")),Skyline)),false);
    Emit(Skyline,Ribs,Metal,false);
    Emit(Skyline,Lights,Paint(Skyline,{.06f,.06f,.06f},.3f,.5f),false);   // crown and beacon lamps: dead
}
}
