#include "HeroScene.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"

namespace Hero
{
// A flat-floor teaching room inspired by MIT OCW's 18.S096 photograph. Local Y runs up
// the aisle toward the rear exit. Side tables leave the rescue trigger and both exits clear.
void Classroom(UWorld* W)
{
    const FVector Origin(-14200,12000,-6);
    AActor* A=NewActor(W,Origin);
    FMeshData Enamel, Metal, Black, Laminate, Seats, Boards, Green, Paper, Lights, Red, Wood, Carpet;
    FRandomStream R(1820);
    auto Glow = [&](FLinearColor Color, float Power)
    {
        auto* M=UMaterialInstanceDynamic::Create(Mat(TEXT("M_Light")),A);
        M->SetVectorParameterValue("Color",Color);
        M->SetScalarParameterValue("Intensity",Power);
        return M;
    };
    auto Lamp = [&](FVector P, FLinearColor Color, float Power, float Radius, float Source, bool Shadow=true)
    {
        auto* L=NewObject<UPointLightComponent>(A);
        L->SetupAttachment(A->GetRootComponent());
        L->SetRelativeLocation(P);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Power);
        L->SetLightColor(Color);
        L->SetAttenuationRadius(Radius);
        L->SetSourceRadius(Source);
        L->SetCastShadows(Shadow);
        L->RegisterComponent();
    };
    Green.Box({797,0,187},{4,1015,186});
    Carpet.Box({0,0,.25},{799,1016,.25});
    for (int S : {-1,1})
    {
        Enamel.Box({S*492.,-1014,186},{326,3,185});
        Enamel.Box({S*492.,1014,186},{326,3,185});
        Black.Box({S*791.,0,7},{3,1013,7});
        Wood.Box({S*790.,0,93},{3,1013,6});
        // Paired sliding boards, with two tracks, chalk ledges and counterweight channels.
        const double X=S*472.;
        for (int K : {0,1})
        {
            const double Z=137.+K*123;
            Metal.Box({X,-1004,Z},{251,5,62});
            Boards.Box({X,-998,Z},{246,2,58});
            Metal.Box({X,-991,Z-59},{250,8,2});
            for (int I=0;I<5;++I)
            {
                FVector P(X+R.FRandRange(-210,210),-989,Z-56);
                Paper.Tube(P,P+FVector(7,0,0),.9f,.9f,7,true);
            }
        }
        for (int K : {-1,1}) Metal.Box({X+K*254,-1000,195},{5,10,128});
        // A/V pull-down screens, rolled up.
        Enamel.Tube({X-271,-980,345},{X+271,-980,345},10,10,16,true);
        Black.Tube({X,-978,335},{X,-978,313},.6f,.6f,6,false);
        for (int K : {-1,1})
        {
            Metal.Box({787,S*405.,198.+K*58},{6,360,58});
            Boards.Box({780,S*405.,198.+K*58},{2,356,55});
        }
    }
    // Both leaves stand open against the outside jambs. Keep 2.4 m clear.
    for(int S : {-1,1})
    {
        const double Y=1014.*S;
        Enamel.Box({0,Y,298},{179,5,70});
        Black.Box({0,Y-S*7,229},{126,9,4});
        Red.Box({0,Y-S*11,252},{26,5,11});
        Sign(A,{0,Y-S*17,252},-S*90,TEXT("EXIT"),13);
        for(int K : {-1,1})
        {
            Metal.Box({K*142.,Y,114},{22,7,114});
            Black.Box({K*120.,Y,114},{4,12,114});
            Wood.Box({K*124.,Y+S*76,113},{3,59,112});
            Metal.Box({K*120.,Y+S*76,17},{1.2,59,16});
            Black.Box({K*120.,Y+S*76,98},{3,49,3});
            Black.Box({K*120.,Y+S*76,165},{1.5,16,36});
        }
    }
    // Wall clock above the door. The hands stopped just before the bus left.
    const FVector Clock(0,-1002,303);
    Black.Tube(Clock,Clock+FVector(0,6,0),23,23,48,true);
    Enamel.Tube(Clock+FVector(0,6,0),Clock+FVector(0,7,0),21,21,48,true);
    for(int I=0;I<12;++I)
    {
        const FVector V(FMath::Sin(I*PI/6),0,FMath::Cos(I*PI/6));
        Black.Tube(Clock+FVector(0,8,0)+V*16,Clock+FVector(0,8,0)+V*19,.78f,.78f,5,false);
    }
    Black.Tube(Clock+FVector(0,8,0),Clock+FVector(-1,8,-11),1.2f,1.2f,6,false);
    Black.Tube(Clock+FVector(0,8,0),Clock+FVector(11,8,12),.85f,.85f,6,false);
    // The right-hand board still carries the previous lecture.

    auto Mark=[&](double X,double Z,double U,double V)
    {
        Paper.Tube({X,-995,Z},{U,-995,V},.65f,.58f,5,false);
    };
    Mark(288,208,288,310); Mark(270,255,666,255);
    auto Graph=[](double U){return 255+42*FMath::Exp(-U/155)*FMath::Cos(U*.06);};
    for (int I=0;I<80;++I) Mark(288+4*I,Graph(4*I),292+4*I,Graph(4*I+4));
    auto Chalk=[&](FVector Pos,const TCHAR* Words,float Height,float Tilt)
    {
        auto* Text=NewObject<UTextRenderComponent>(A);
        Text->SetupAttachment(A->GetRootComponent());
        Text->SetRelativeLocationAndRotation(Pos,{0,90,Tilt});
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetTextMaterial(LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/EngineMaterials/DefaultTextMaterialOpaque.DefaultTextMaterialOpaque")));
        Text->SetTextRenderColor(FColor(180,183,165));
        Text->SetWorldSize(Height);
        Text->SetText(FText::FromString(Words));
        Text->RegisterComponent();
    };
    Chalk({475,-995,150},TEXT("18.03      Damped oscillation\n\nx'' + 2 b x' + w^2 x = 0"),19,-1);
    // Chalk paths on a 6 x 9 grid. The writer lifts the chalk at each space.
    const TMap<TCHAR,FString> Strokes = {
        {'A',"003960 1363"}, {'B',"00094968554505 455463614000"}, {'D',"00093968523100"},
        {'E',"69090060 0555"}, {'G',"583919070210506333"}, {'H',"0900 0565 6960"},
        {'I',"1959 3930 1050"}, {'J',"0969 49422001"}, {'L',"090060"}, {'M',"0009346960"},
        {'O',"195967625010020619"}, {'R',"00094968554404 3460"}, {'S',"681907154563421001"},
        {'T',"0969 3930"}, {'U',"090210405269"}, {'0',"195967625010020619"}, {'1',"173930 1050"},
        {'4',"490363 4940"}, {'6',"59290702105062541403"}, {':',"3637 3233"}, {'+',"0565 3832"},
        {'/',"0069"}
    };
    FRandomStream ChalkRand(610);
    auto Note = [&](const FString& Message,double CX,double Z,double Height,double Slope)
    {
        double X=CX-(Message.Len()-.3)*Height*.51;
        for (TCHAR C : Message)
        {
            const double Scale=Height*ChalkRand.FRandRange(.101f,.119f);
            const double Rise=Z+Slope*(X-CX)+ChalkRand.FRandRange(-1.8f,1.8f);
            const double Slant=ChalkRand.FRandRange(-.06f,.21f);
            const FString* Path=Strokes.Find(C);
            if (Path)
            {
                FVector Last=FVector::ZeroVector;
                bool Pen=false;
                for(int I=0;I<Path->Len();)
                {
                    if((*Path)[I]==' ') {Pen=false; ++I; continue;}
                    const int U=(*Path)[I++]-'0';
                    const int V=(*Path)[I++]-'0';
                    const FVector Q(X+(U+V*Slant)*Scale+ChalkRand.FRandRange(-.5f,.5f),-994.5,
                                    Rise+V*Scale+ChalkRand.FRandRange(-.5f,.5f));
                    if(Pen)
                    {
                        const float Width=Height*ChalkRand.FRandRange(.046f,.072f);
                        Paper.Tube(Last,Q,Width,Width*.84f,6,true);
                    }
                    Last=Q;
                    Pen=true;
                }
            }
            X+=Height*ChalkRand.FRandRange(.95f,1.08f);
        }
    };
    Note(TEXT("LAST BUS  06:10"),-470,266,25,.032);
    Note(TEXT("MEET AT THE BRIDGE"),-470,220,22,.012);
    Mark(-359,263,-291,265); Mark(-291,265,-255,263);
    Note(TEXT("JO + ELI"),-538,147,20,-.03);
    Note(TEXT("ROOM 4"),-405,104,27,.028);
    Mark(-533,108,-663,115); Mark(-663,115,-634,123); Mark(-663,115,-637,100);
    // Deep steel window frames, roller shades caught at different heights and a radiator run.
    for (int I=-5;I<5;++I)
    {
        const double Y=202.*I+101, Drop=R.FRandRange(12,154);
        Enamel.Box({-795,Y,284},{6,99,6});
        Laminate.Box({-790,Y,281-Drop*.5},{1,97,Drop*.5});
        Metal.Box({-790,Y,281-Drop},{2,98,1.6});
        Enamel.Box({-784,Y,49},{13,99,42});
        for (int J=-6;J<=6;++J) Black.Box({-770,Y+J*14,78},{.5,5,1.4});
    }
    // Suspended acoustic grid, fluorescent battens, a ceiling projector and conduit.
    Enamel.Box({0,0,372},{799,1016,3});
    for (int I=-12;I<=12;++I) Metal.Box({I*61.,0,369},{.7,1014,.6});
    for (int I=-8;I<=8;++I) Metal.Box({0,I*122.,369},{798,.7,.6});
    for (int I=-2;I<=2;++I)
    {
        const double Y=I*388.;
        for (int S : {-1,1})
        {
            const double X=S*395.;
            for(int K : {-1,1}) Metal.Tube({X+K*200,Y,370},{X+K*200,Y,328},.85f,.85f,6,false);
            Enamel.Box({X,Y,326},{261,14,5});
            const bool On=(I==-2 || (I==0 && S==-1) || (I==2 && S==1));
            (On ? Lights : Metal).Box({X,Y,320},{257,11,1.5});
            if (On) Lamp({X,Y,277},{.66f,.82f,1},115,830,58);
            Lamp({X,Y,235},{.74f,.84f,1},On ? 29 : 14,760,80,false);
        }
    }
    for(int S : {-1,1})
        for(int K : {-1,1})
        {
            const FVector Vent(S*244.,K*549.,367);
            Enamel.Box(Vent,{30,30,1});
            for(int J=-7;J<=7;++J) Black.Box(Vent+FVector(J*3.5,0,-1.2),{.74,26,.25});
        }
    Metal.Tube({0,-320,370},{0,-320,296},4,4,12,true);
    Enamel.Box({0,-320,285},{32,23,11});
    Black.Tube({-15,-343,284},{-15,-349,284},7,7,18,true);
    for (int I=-4;I<=4;++I) Black.Box({10+I*3.,-343,285},{.9,.5,6});

    for (int S : {-1,1})
        for (int Row=0;Row<5;++Row)
        {
            const double Y=Row*260.-520, X=S*420.;
            Laminate.Box({X,Y,74},{246,33,1.65});
            Black.Box({X,Y,72},{246,33,.7});
            Metal.Box({X,Y-17,67},{226,3,4});
            for(int K : {-1,0,1})
            {
                Metal.Tube({X+K*220,Y,3},{X+K*220,Y,72},2.6f,2.6f,10,true);
                Black.Box({X+K*220,Y,2.6},{3,31,2});
            }
            for(int K=-2;K<=2;++K)
            {
                const bool Tipped=Row==3 && K==1 && S>0;
                const FRotator Rot(0,R.FRandRange(-12,12)+(Tipped?29:0),Tipped?90:0);
                const FVector P(X+K*93,Y+(Tipped?145:R.FRandRange(59,96)),Tipped?24.:1.);
                auto At=[&](double U,double V,double Z){return P+Rot.RotateVector({U,V,Z});};
                for(int D : {-1,1})
                {
                    for (int B : {-1,1}) Black.Tube(At(D*22,B*22,0),At(D*19,B*18,44),1.45f,1.45f,9,true);
                    Black.Tube(At(D*19,18,43),At(D*20,27,84),1.3f,1.3f,9,true);
                }
                // Curved polypropylene shells with a hand hold below the top rail.
                for (int J=0;J<10;++J)
                {
                    const double U=J*4.6-23, V=U+4.6;
                    auto Edge=[&](double T,double Z){return At(T,19+.2*(Z-45)-.009*T*T,Z);};
                    auto Strip=[&](double Lo,double Hi)
                    {
                        const FVector N=Rot.RotateVector({0,-.98,.2});
                        for(int D : {-1,1})
                            Seats.Quad(Seats.Vert(Edge(U,Lo),N*D),Seats.Vert(Edge(V,Lo),N*D),
                                Seats.Vert(Edge(V,Hi),N*D),Seats.Vert(Edge(U,Hi),N*D));
                    };
                    Strip(49,73); Strip(79,86);
                    if(J<3 || J>=7) Strip(73,79);
                    const FVector Up=Rot.RotateVector(FVector::UpVector);
                    Seats.Quad(Seats.Vert(At(U,-22,44+.005*U*U),Up),Seats.Vert(At(V,-22,44+.005*V*V),Up),
                        Seats.Vert(At(V,20,43+.005*V*V),Up),Seats.Vert(At(U,20,43+.005*U*U),Up));
                }
                if(R.FRand()<.53f && !(Row==0 && S>0 && K==-2))
                {
                    const FVector Pad(X+K*93,Y+R.FRandRange(-7,7),76);
                    Paper.Box(Pad,{11,14,.23});
                    Black.Tube(Pad+FVector(5,7,.8),Pad+FVector(-9,3,.8),.48f,.48f,7,true);
                }
            }
        }

    // Instructor's cart with a document camera, controls and a cable to the floor box.
    const FVector Cart(-550,-755,0);
    Wood.Box(Cart+FVector(0,0,52),{58,32,45});
    Metal.Box(Cart+FVector(0,0,97),{64,36,2});
    Black.Box(Cart+FVector(0,33,51),{48,1,39});
    for(int S : {-1,1})
    {
        for(int K : {-1,1})
            Black.Tube(Cart+FVector(S*51.,K*25.,5),Cart+FVector(S*51.+4,K*25.,5),4,4,9,true);
        for(int K=0;K<8;++K)
            Metal.Box(Cart+FVector(S*23.,34,73.-K*6),{19,1,1.35});
    }
    Enamel.Box(Cart+FVector(-20,0,101),{19,13,2});
    Enamel.Tube(Cart+FVector(-36,0,101),Cart+FVector(-36,0,144),2,2,8,true);
    Enamel.Tube(Cart+FVector(-36,0,144),Cart+FVector(-16,0,144),2,2,8,true);
    Black.Box(Cart+FVector(-16,0,142),{4,5,3});
    Black.Box(Cart+FVector(31,-8,118),{23,2,15});
    Metal.Box(Cart+FVector(31,-8,103),{4,4,5});
    Black.Tube(Cart+FVector(58,0,34),Cart+FVector(69,0,2),1,1,6,false);
    Black.Tube(Cart+FVector(69,0,2),Cart+FVector(115,-45,2),1,1,6,false);
    Metal.Box(Cart+FVector(115,-45,1),{9,8,.5});
    // Portable receiver left on the first desk. The active channel is visible down the aisle.
    const FVector P(245,-520,75.7);
    FMeshData Casing;
    Casing.Box(P+FVector(0,0,10),{14,7,10});
    Metal.Box(P+FVector(0,7,10),{13.5,.35,9.5});
    Casing.Box(P+FVector(0,7.5,10),{13,.3,9});
    auto* Steel=UMaterialInstanceDynamic::Create(Mat(TEXT("MI_RustyMetal")),A);
    Steel->SetVectorParameterValue("Tint",FLinearColor(.28f,.35f,.39f));
    Steel->SetScalarParameterValue("TileSize",43);
    Emit(A,Casing,Steel,false);
    // Recess, speaker cone and stamped wire guard.
    Black.Tube(P+FVector(5.5,7.8,10),P+FVector(5.5,8,10),6.4f,6.4f,48,true);
    for(int I=-21;I<=21;++I)
    {
        const double Offset=I*.29, Half=FMath::Sqrt(39.5-Offset*Offset);
        Metal.Box(P+FVector(5.5,8.14,10+Offset),{Half,.055,.045});
        Metal.Box(P+FVector(5.5+Offset,8.05,10),{.045,.06,Half});
    }
    for(double X : {-12.45,12.45}) for(double Z : {1.55,18.45})
    {
        Metal.Tube(P+FVector(X,7.78,Z),P+FVector(X,8.01,Z),.29f,.29f,12,true);
        Black.Box(P+FVector(X,8.02,Z),{.21,.03,.052});
        Black.Box(P+FVector(X,8.02,Z),{.052,.03,.21});
    }
    Black.Box(P+FVector(-7,8,14),{5.35,.34,2.66});
    Red.Box(P+FVector(-7,8.4,14),{4.93,.08,2.17});
    Sign(A,P+FVector(-7,8.52,14.35),90,TEXT("CH 04"),1.85f);
    for(int I=0;I<12;++I) Black.Box(P+FVector(-11+I*.41,8.51,12.55),{.14,.04,.24});
    Sign(A,P+FVector(-10,7.95,2.35),90,TEXT("VOLUME"),.58f);
    Sign(A,P+FVector(-4,7.95,2.35),90,TEXT("TUNING"),.58f);
    Sign(A,P+FVector(5,7.95,2.35),90,TEXT("VHF    /    RX-16"),.68f);
    for(double X : {-10.,-4.})
    {
        Black.Tube(P+FVector(X,7.9,6),P+FVector(X,10,6),2.1f,2.1f,24,true);
        Metal.Tube(P+FVector(X,10,6),P+FVector(X,10.2,6),1.7f,1.7f,24,true);
        Paper.Box(P+FVector(X,10.32,7.1),{.12,.1,.45});
        for(int I=-7;I<=7;++I)
        {
            const FVector V(FMath::Sin(I*.32),0,FMath::Cos(I*.32));
            Metal.Tube(P+FVector(X,7.92,6)+V*2.39,P+FVector(X,7.92,6)+V*2.77,.045f,.045f,5,false);
        }
    }
    for(double X : {-10.,10.}) Black.Box(P+FVector(X,0,22),{.8,1.1,3});
    Black.Box(P+FVector(0,0,25),{10.8,1.1,.75});
    Metal.Tube(P+FVector(11,-5,20),P+FVector(19,-9,75),.48f,.18f,10,true);
    Lamp(P+FVector(-7,13,15),{1,.16f,.026f},.045f,52,2);
    Lamp(P+FVector(28,43,43),{1,.57f,.28f},2,215,7);
    for(int I=0;I<26;++I)
    {
        const FVector Page(R.FRandRange(-640,640),R.FRandRange(-910,910),.75+I*.015);
        const FRotator Turn(0,R.FRandRange(0,180),0);
        const FVector U=Turn.RotateVector({11,0,0}), V=Turn.RotateVector({0,14,0});
        Paper.Quad(Paper.Vert(Page-U-V,FVector::UpVector),Paper.Vert(Page+U-V,FVector::UpVector),
            Paper.Vert(Page+U+V,FVector::UpVector),Paper.Vert(Page-U+V,FVector::UpVector));
    }
    auto* Floor=UMaterialInstanceDynamic::Create(Mat(TEXT("MI_DressedStone")),A);
    Floor->SetVectorParameterValue("Tint",FLinearColor(.19f,.24f,.27f));
    Floor->SetScalarParameterValue("SnowAmount",0);
    Floor->SetScalarParameterValue("TileSize",85);
    Emit(A,Carpet,Floor,true);
    // Real surfaces (M_Interior, world-triplanar since the meshes carry no UVs): scanned paint, wood and
    // worn steel with grime and a scuffed band above the floor. Without the Megascans sets, flat paint.
    struct FSurface { FLinearColor Tint; float Tile, Desat, Metal, RoughScale, Grime, Kick; const TCHAR* Set; };
    auto Surface=[&](const FSurface& S,FLinearColor Flat,float FlatMetal,float FlatRough) -> UMaterialInterface*
    {
        UMaterialInterface* Base=Mat(TEXT("M_Interior"));
        if(!Base) return Paint(A,Flat,FlatMetal,FlatRough);
        auto* M=UMaterialInstanceDynamic::Create(Base,A);
        if(S.Set)
        {
            const FString Set(S.Set);
            const bool bMetal=Set==TEXT("Metal");
            const FString Dir=bMetal ? TEXT("/Game/Megascans/rusty_metal_vmghfhro/T_T_vmghfhro_4K_") : TEXT("/Game/Megascans/Derived/DoorWood/T_DoorWood_");
            const TCHAR* Names[3]={bMetal ? TEXT("B") : TEXT("Color"),bMetal ? TEXT("N") : TEXT("Normal"),bMetal ? TEXT("ORM") : TEXT("Rough")};
            const TCHAR* Params[3]={TEXT("BaseColorTex"),TEXT("NormalTex"),TEXT("RoughnessTex")};
            for(int K=0;K<3;++K)
            {
                const FString Path=Dir+Names[K];
                UTexture* T=LoadObject<UTexture>(nullptr,*(Path+TEXT(".")+FPaths::GetBaseFilename(Path)));
                if(!T) return Paint(A,Flat,FlatMetal,FlatRough);
                M->SetTextureParameterValue(Params[K],T);
            }
            M->SetScalarParameterValue("PackedORM",bMetal ? 1.f : 0.f);
        }
        M->SetVectorParameterValue("Tint",S.Tint);
        M->SetScalarParameterValue("TileSize",S.Tile);
        M->SetScalarParameterValue("Desaturate",S.Desat);
        M->SetScalarParameterValue("Metallic",S.Metal);
        M->SetScalarParameterValue("RoughnessScale",S.RoughScale);
        M->SetScalarParameterValue("GrimeStrength",S.Grime);
        M->SetScalarParameterValue("KickStrength",S.Kick);
        M->SetScalarParameterValue("FloorZ",Origin.Z);
        return M;
    };
    // Aged institutional cream over plaster; the side wall in the old green; slate boards; painted steel
    // frames worn to a dirty sheen; dark hardware in scanned rusty steel; oak-stained doors.
    Emit(A,Enamel,Surface({{2.75f,2.7f,2.45f},180,1,0,1.3f,.45f,.45f,nullptr},{.65f,.66f,.63f},0,.56f),false);
    Emit(A,Green,Surface({{.6f,1.55f,.47f},180,1,0,1.5f,.3f,.35f,nullptr},{.11f,.28f,.085f},0,.74f),false);
    Emit(A,Metal,Surface({{2.3f,2.35f,2.45f},160,1,.9f,.75f,.35f,.2f,nullptr},{.32f,.335f,.34f},.56f,.39f),false);
    Emit(A,Black,Surface({{.45f,.45f,.48f},120,1,.5f,.7f,.1f,0,TEXT("Metal")},{.018f,.02f,.024f},.08f,.49f),false);
    Emit(A,Seats,Paint(A,{.027f,.032f,.038f},0,.38f),false);
    Emit(A,Laminate,Surface({{3.1f,2.9f,2.45f},140,.6f,0,1.1f,.15f,0,nullptr},{.54f,.50f,.42f},0,.45f),true);
    Emit(A,Boards,Surface({{.15f,.21f,.19f},150,1,0,2.2f,.5f,0,nullptr},{.026f,.036f,.032f},0,.84f),false);
    Emit(A,Paper,Paint(A,{.72f,.70f,.62f},0,.8f),false);
    Emit(A,Wood,Surface({{.54f,.44f,.36f},600,0,0,.55f,.15f,.3f,TEXT("Wood")},{.35f,.18f,.075f},0,.6f),false);
    Emit(A,Lights,Glow({.72f,.86f,1},8),false);
    Emit(A,Red,Glow({1,.058f,.008f},.98f),false);
    // A staggered drip trail stops by the receiver. Keep the wet spots at floor height.
    FMeshData Drops;
    for(int I=0;I<46;++I)
    {
        const double T=R.FRand();
        const FVector Puddle(75+130*T+R.FRandRange(-25,25),-105-375*T+R.FRandRange(-12,12),.58+I*.002);
        for(int K=0;K<5;++K)
        {
            const FVector Center=Puddle+FVector(R.FRandRange(-7,7),R.FRandRange(-12,12),0);
            const double Radius=K==0 ? R.FRandRange(1,6) : R.FRandRange(.15f,1.6f);
            const int Hub=Drops.Vert(Center,FVector::UpVector);
            for(int J=0;J<14;++J)
            {
                const double Angle=J*PI/7;
                Drops.Vert(Center+FVector(FMath::Cos(Angle),FMath::Sin(Angle)*1.5,0)*Radius*R.FRandRange(.7f,1.23f),FVector::UpVector);
                Drops.I.Append({Hub,Hub+1+J,Hub+1+(J+1)%14});
            }
        }
    }
    Emit(A,Drops,Paint(A,{.16f,.005f,.003f},0,.65f),false);
    if (auto* Stain=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Megascans/Decals/blood_stain_sg3bdgoc/MI_blood_stain_sg3bdgoc.MI_blood_stain_sg3bdgoc")))
        for(int I=0;I<5;++I)
            UGameplayStatics::SpawnDecalAtLocation(W,Stain,{4,27.+9*I,23.+6*I},
                Origin+FVector(94+I*26.,-125-I*72.,1),FRotator(-90,0,I*83),0);
    // The rear exit: a hand dragged down the wall beside the jamb, a print on the frame and the open leaf,
    // a drag across the floor and muddy prints coming in; a crack and old leaks above.
    auto Stamp=[&](const TCHAR* Name,FVector Local,FRotator Rot,FVector Size)
    {
        if(auto* M=LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Megascans/Decals/%s/MI_%s.MI_%s"),Name,Name,Name)))
            if(UDecalComponent* D=UGameplayStatics::SpawnDecalAtLocation(W,M,Size,Origin+Local,Rot,0)) D->SetFadeScreenSize(0);
    };
    const FRotator Wall(0,-90,0);
    Stamp(TEXT("blood_stain_shdvfihc"),{-212,-1011,118},Wall+FRotator(0,0,28),{8,46,62});
    Stamp(TEXT("blood_stain_sheadaac"),{226,-1011,152},Wall,{8,34,34});
    Stamp(TEXT("blood_stain_sg3bdgoc"),{-142,-1007,128},Wall+FRotator(0,0,-12),{6,18,28});
    Stamp(TEXT("blood_stain_shdvfihc"),{-121,-1092,104},FRotator(0,180,70),{5,38,46});
    Stamp(TEXT("wall_crack_selgtvn"),{-112,-1009,335},Wall+FRotator(0,0,15),{8,55,55});
    Stamp(TEXT("leakage_tcumebvc"),{335,-1011,262},Wall,{8,70,130});
    Stamp(TEXT("subtle_leakage_tdiledyc"),{-430,-1011,250},Wall,{8,95,150});
    Stamp(TEXT("blood_stain_shdvfihc"),{-25,-955,1},FRotator(-90,0,8),{10,48,115});
    for(int I=0;I<4;++I)
        Stamp(TEXT("mud_footprint_sfdlqwk"),{55.+(I%2)*34,-985.+I*62,1},FRotator(-90,0,4+I*7),{10,24,24});
}
}
