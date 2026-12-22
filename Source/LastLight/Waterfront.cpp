#include "HeroScene.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Texture.h"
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

struct FBoat { FMeshData Hull, Trim, Rig, Cockpit; };

static void Append(FMeshData& To, const FMeshData& From, const FTransform& T)
{
    const int32 Base = To.V.Num();
    for (const FVector& V : From.V) To.V.Add(T.TransformPosition(V));
    for (const FVector& N : From.N) To.N.Add(T.TransformVectorNoScale(N));
    for (int32 I : From.I) To.I.Add(Base + I);
    To.C.Append(From.C);
}

static FBoat MakeBoat(bool bRigged)
{
    FBoat Out;
    FMeshData &Hull = Out.Hull, &Trim = Out.Trim, &Rig = Out.Rig, &Cockpit = Out.Cockpit;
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
    if (!bRigged) return Out;
    Rig.Tube({74,0,34},{74,0,660},4.1f,2.5f,8,true);
    Rig.Tube({74,0,119},{-192,0,117},4,4,8,true);
    for (int S : {-1,1}) Rig.Tube({34,S*77.,39},{74,0,520},.69f,.69f,5,false);
    Rig.Tube({204,0,49},{74,0,527},.8f,.8f,5,false);
    Trim.Tube({70,0,127},{-183,0,126},9,5,9,true);
    return Out;
}

static void Dinghy(UWorld* W, FVector Mooring, int I, UMaterialInterface* Metal)
{
    AActor* A = NewActor(W,Mooring);
    A->Tags.Add(TEXT("Moored"));
    FBoat B = MakeBoat(true);
    const FLinearColor Paints[]={{.55f,.08f,.035f},{.034f,.155f,.29f},{.68f,.54f,.18f},{.74f,.77f,.78f},{.057f,.32f,.28f}};
    Emit(A,B.Hull,Paint(A,Paints[I%5],.05f,.28f),false);
    Emit(A,B.Trim,Paint(A,{.72f,.72f,.63f},0,.41f),false);
    Emit(A,B.Rig,Metal,false);
    Emit(A,B.Cockpit,Paint(A,{.045f,.064f,.078f},0,.47f),false);
}

// Weathered timber: the scanned door wood when it is here, flat paint when it is not.
static UMaterialInterface* Wood(AActor* A, FLinearColor Tint, float Tile, float Desat, float Rough, FLinearColor Flat)
{
    UMaterialInterface* Base = Mat(TEXT("M_Interior"));
    auto* M = Base ? UMaterialInstanceDynamic::Create(Base, A) : nullptr;
    if (!M) return Paint(A, Flat, 0, .7f);
    const TCHAR* Maps[][2] = {{TEXT("BaseColorTex"), TEXT("Color")}, {TEXT("NormalTex"), TEXT("Normal")}, {TEXT("RoughnessTex"), TEXT("Rough")}};
    for (auto& T : Maps)
    {
        auto* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Derived/DoorWood/T_DoorWood_%s.T_DoorWood_%s"), T[1], T[1]));
        if (!Tex) return Paint(A, Flat, 0, .7f);
        M->SetTextureParameterValue(T[0], Tex);
    }
    M->SetVectorParameterValue(TEXT("Tint"), Tint);
    M->SetScalarParameterValue(TEXT("TileSize"), Tile);
    M->SetScalarParameterValue(TEXT("Desaturate"), Desat);
    M->SetScalarParameterValue(TEXT("RoughnessScale"), Rough);
    M->SetScalarParameterValue(TEXT("GrimeStrength"), .5f);
    M->SetScalarParameterValue(TEXT("GrimeTile"), 900);
    M->SetScalarParameterValue(TEXT("KickStrength"), 0);
    return M;
}

// MIT's Wood Sailing Pavilion (Building 51), from its OpenStreetMap outline and photographs: a small stuccoed
// block with a pediment and oak doors to the street, long low boat bays at the water either side whose flat
// roofs are the sailing deck, and a timber float 160 m long. The gangway goes down in the gap south of the block.
void Waterfront(UWorld* W)
{
    AActor* Pier = NewActor(W,{-20000,26000,0});
    FMeshData Deck, Timber, Rails, Caps, Stucco, Stone, Slate, Doors, Oak, Panes, Dark, Room, Piles, Rescue, Tape, Cable, White;
    FRandomStream R(1935);
    auto* Metal=Paint(Pier,{.15f,.176f,.18f},.65f,.38f);
    // A box between two corners, in the pavilion's own frame.
    auto Span=[](FMeshData& M,const FVector& A,const FVector& B){ M.Box((A+B)*.5,(B-A).GetAbs()*.5); };

    // A beam with any heading: from P to Q, with half its width and half its height given as vectors.
    auto Beam=[](FMeshData& M,const FVector& P,const FVector& Q,const FVector& Side,const FVector& Up)
    {
        auto Panel=[&](const FVector& A,const FVector& B,const FVector& C,const FVector& D,const FVector& Out)
        {
            const FVector Nm=Out.GetSafeNormal();
            const int32 a=M.Vert(A,Nm),b=M.Vert(B,Nm),c=M.Vert(C,Nm),d=M.Vert(D,Nm);
            if ((FVector::CrossProduct(C-A,B-A)|Nm)>0) M.Quad(a,b,c,d); else M.Quad(a,d,c,b);
        };
        for (int K : {-1,1})
        {
            Panel(P+Up*K-Side,Q+Up*K-Side,Q+Up*K+Side,P+Up*K+Side,Up*K);
            Panel(P+Side*K-Up,Q+Side*K-Up,Q+Side*K+Up,P+Side*K+Up,Side*K);
        }
        Panel(P-Side-Up,P+Side-Up,P+Side+Up,P-Side+Up,P-Q);
        Panel(Q-Side-Up,Q+Side-Up,Q+Side+Up,Q-Side+Up,Q-P);
    };

    // ---- the gangway
    const FVector N=FVector(-.118,0,1).GetSafeNormal();
    Deck.Quad(Deck.Vert({15,-202,-1.2},N),Deck.Vert({15,202,-1.2},N),Deck.Vert({-1150,202,-138.7},N),Deck.Vert({-1150,-202,-138.7},N));
    for (int S : {-1,1})
    {
        for (int H : {52,106}) Rails.Tube({0,200.*S,double(H)},{-1150,200.*S,H-136.},4,4,8,true);
        for (int I=0; I<8; ++I) Rails.Box({-156.*I,200.*S,49.-I*18.4},{3,3,53});
        Rails.Tube({0,204.*S,-9},{-1150,204.*S,-146},9,9,8,true);
    }
    for (int I=1; I<38; ++I) Timber.Box({-I*30.,0,-I*30.*.118-1.6},{1.6,196,1.6});       // cleats for wet shoes

    // ---- the float: 160 m by 11 m, planked across
    constexpr double In=-1140, OutX=-2240, South=-7300, North=8640;
    for (int I=0; I<8; ++I)
    {
        const double A=FMath::Lerp(South,North,I/8.), B=FMath::Lerp(South,North,(I+1)/8.);
        Span(Deck,{OutX,A,-182},{In,B,-137});
        Span(Piles,{OutX+30,A+40,-215},{In-30,B-40,-182});                              // foam billets under the frame
        for (double X : {OutX-7,In+7}) Span(Dark,{X-7,A+2,-168},{X+7,B-2,-141});       // rubber fender
    }
    auto Boards=[&](double X0,double X1,double A,double B,double Z)
    {
        for (double X=X0+7; X<X1-5; X+=14.6)
            for (double Y=A; Y<B;)
            {
                const double L=FMath::Min(B-Y,R.FRandRange(270,430)), Lift=R.FRandRange(-.35f,.35f);
                Timber.Box({X,Y+L*.5,Z-1.4+Lift},{6.7,L*.5-.5,1.4});
                Y+=L;
            }
    };
    Boards(OutX,In,South,North,-135);
    for (int I=-7; I<=8; ++I)
        for (double X : {OutX-26,In+26})
        {
            if (X>In && I>-5 && I<8) continue;                                          // the wings hold it there
            Rails.Tube({X,I*1000.,-460},{X,I*1000.,96},15,15,12,true);
            White.Tube({X,I*1000.,96},{X,I*1000.,118},16,2,12,true);
        }

    // ---- low wings: boat bays at the water, sailing deck on top
    constexpr double Top=104, Foot=-138, Face=-980;
    auto Wing=[&](double A,double B,double StairY,int OpenBay)
    {
        Span(Room,{Face,A,-160},{0,B,Foot});
        Span(Stucco,{Face+4,A,74},{0,B,Top-6});
        Span(Stone,{Face-16,A-14,Top-14},{0,B+14,Top-5});                               // coping and drip
        Span(Stucco,{-24,A,Foot},{0,B,74});
        for (double Y : {A+12,B-12}) Span(Stucco,{Face,Y-12,Foot},{-24,Y+12,74});
        Boards(Face-12,-16,A,B,Top-1.6);
        for (double Y=A+60; Y<B; Y+=300)
            for (double X : {Face+40.,Face*.5}) Piles.Tube({X,Y,-520},{X,Y,-160},17,15,10,false);
        const int Bays=FMath::RoundToInt32((B-A)/540);
        const double Bay=(B-A)/Bays;
        for (int K=0; K<Bays; ++K)
        {
            const double Y0=A+K*Bay, Y1=Y0+Bay, Mid=(Y0+Y1)*.5, Half=Bay*.5-44;
            for (double Y : {Y0,Y1}) Span(Stucco,{Face-6,Y-44,Foot},{Face+26,Y+44,74});    // piers
            Span(Stone,{Face-9,Mid-Half,58},{Face+26,Mid+Half,74});                      // lintel
            for (int S : {-1,1})
            {
                Rails.Box({Face-10,Mid+S*(Half-12),52},{2,10,3});
                if (K==OpenBay) continue;
                // A pair of ledged and braced doors in faded green.
                for (int P=0; P<int(Half/15); ++P)
                    Doors.Box({Face+13+R.FRandRange(-.4f,.4f),Mid+S*(P*15+8.),-41},{2,7.1,96});
                for (double Z : {-116.,-40.,38.}) Doors.Box({Face+9,Mid+S*Half*.5,Z},{3,Half*.5-6,8});
                Rails.Box({Face+5,Mid+S*14,-38},{3,2,14});
                for (double Z : {-116.,38.}) Rails.Box({Face+5,Mid+S*(Half-26),Z},{1.5,25,3});
            }
            if (K!=OpenBay) continue;
            // One pair stands open on the dark: hulls on racks, a workbench, sails left where they fell.
            for (int S : {-1,1})
            {
                for (int P=0; P<int(Half/15); ++P)
                    Doors.Box({Face-10-P*15.,Mid+S*(Half+4),-41},{7.1,2,96});
                Span(Room,{Face+26,Mid+S*(Bay*.5-6)-5,Foot},{-24,Mid+S*(Bay*.5-6)+5,74});
            }
            Span(Room,{-34,Y0,Foot},{-25,Y1,74});
            for (double X : {-760.,-560.,-330.})
            {
                Oak.Box({X,Mid+Half-14,-32},{6,6,106});
                for (double Z : {-60.,16.}) Oak.Box({X,Mid+Half-86,Z},{5,78,5});
            }
            for (double Z : {-20.,56.})
            {
                const FBoat Bare=MakeBoat(false);
                const FTransform T(FRotator(0,2,0),FVector(-545,Mid+Half-90,Z),FVector(1,.86,.72));
                Append(White,Bare.Hull,T); Append(Oak,Bare.Trim,T); Append(Dark,Bare.Cockpit,T);
            }
            Oak.Box({-290,Mid-Half+48,-52},{190,38,4});                                 // workbench
            for (double X : {-460.,-120.}) for (int S : {-1,1}) Oak.Box({X,Mid-Half+48+S*28.,-97},{5,5,41});
            for (int S=0; S<9; ++S)
            {
                const FVector At(-R.FRandRange(180,620),Mid-Half+16,R.FRandRange(6,56));
                Cable.Tube(At,At-FVector(0,0,R.FRandRange(25,80)),1.4f,1.4f,6,false);   // coils and halyards on pegs
            }
            for (int S=0; S<5; ++S)                                                       // sails, rolled and stacked
                White.Tube({-120.-S*26,Mid-150,Foot+15+12*(S%2)},{-126.-S*26,Mid+90,Foot+15+12*(S%2)},14,12,12,true);
            // A gangplank over the gap to the float.
            Span(Oak,{In-30,Mid-62,-137},{Face-4,Mid+62,-132.6});
        }
        // Rails round the deck: steel posts, three wires and a timber cap; open at the stair.
        auto Rail=[&](FVector P,FVector Q)
        {
            const int Posts=FMath::Max(1,FMath::RoundToInt32((Q-P).Size()/180));
            for (int I=0; I<=Posts; ++I) Rails.Box(FMath::Lerp(P,Q,double(I)/Posts)+FVector(0,0,50),{2.6,2.6,50});
            for (double Z : {24.,48.,72.}) Cable.Tube(P+FVector(0,0,Z),Q+FVector(0,0,Z),.6f,.6f,5,false);
            const FVector H=((Q-P)*.5).GetAbs()+FVector(6,6,2.5);
            Oak.Box((P+Q)*.5+FVector(0,0,102),H);
        };
        Rail({Face,A,Top},{Face,B,Top});
        Rail({Face,A,Top},{-14,A,Top});
        Rail({Face,B,Top},{-14,B,Top});
        Rail({-14,A,Top},{-14,StairY-130,Top});
        Rail({-14,StairY+130,Top},{-14,B,Top});
        // Six granite steps up from the promenade.
        for (int I=0; I<6; ++I)
            Span(Stone,{0,StairY-124,-8},{180.-I*30,StairY+124,-4+(I+1)*18.});
        for (int S : {-1,1})
        {
            Span(Stucco,{-14,StairY+S*138.-14,-8},{186,StairY+S*138.+14,18});
            Rails.Tube({176,StairY+S*138.,104},{0,StairY+S*138.,206},3,3,8,true);
            Rails.Tube({176,StairY+S*138.,10},{176,StairY+S*138.,104},3,3,8,true);
        }
        Span(Stone,{-16,StairY-124,Top-8},{2,StairY+124,Top-.5});
    };
    Wing(-1900,-214,-1270,-1);
    Wing(862,3600,2160,1);

    // ---- the centre block
    constexpr double Y0=230, Y1=850, Mid=540, Front=-20, Back=-1040, Eaves=424, Ridge=566;
    Span(Deck,{Back,Y0,-160},{0,Y1,-7});
    Span(Stucco,{Back,Y0,-138},{Front,Y1,Eaves});
    for (double X : {Front,Back})                                                       // gable ends
    {
        const int S=X>Back ? 1 : -1;
        const FVector G(S,0,0);
        const int32 A=Stucco.Vert({X,Y0,Eaves},G),B=Stucco.Vert({X,Mid,Ridge},G),C=Stucco.Vert({X,Y1,Eaves},G),D=Stucco.Vert({X,Mid,Eaves},G);
        if (S>0) Stucco.Quad(A,D,C,B); else Stucco.Quad(A,B,C,D);
        // Raking cornice, horizontal cornice and the blind roundel between them.
        for (int K : {-1,1})
            for (const FVector2D L : {FVector2D(13,12),FVector2D(22,5)})
            {
                const FVector P(X+S*L.X*.5,Mid+K*(Mid-Y0+18),Eaves-4+(L.Y<8 ? 14 : 0)),Q(X+S*L.X*.5,Mid,Ridge+6+(L.Y<8 ? 14 : 0));
                Beam(Stone,P,Q,FVector(L.X*.5+8,0,0),FVector::CrossProduct((Q-P).GetSafeNormal(),FVector(1,0,0)).GetAbs()*FVector(0,K,1)*L.Y);
            }
        Stone.Box({X+S*9.,Mid,Eaves-6},{17,Mid-Y0+22,9});
        Stone.Box({X+S*5.,Mid,Eaves-22},{9,Mid-Y0+12,7});
        Stone.Tube({X-S*3.,Mid,Eaves+58},{X+S*5.,Mid,Eaves+58},36,34,32,true);
        Stucco.Tube({X-S*3.,Mid,Eaves+58},{X+S*6.5,Mid,Eaves+58},25,25,32,true);
    }
    for (int K : {-1,1})                                                                // slate roof with a real edge
    {
        const FVector A(Front+34,Mid+K*(Mid-Y0+26),Eaves-2),B(Back-34,Mid+K*(Mid-Y0+26),Eaves-2),C(Back-34,Mid,Ridge+20),D(Front+34,Mid,Ridge+20);
        FVector Up=FVector::CrossProduct(B-A,D-A).GetSafeNormal(); if (Up.Z<0) Up=-Up;
        for (int I=0; I<11; ++I)
        {
            const double U=I/11., V=(I+1)/11.;
            const FVector P=FMath::Lerp(A,D,U)+Up*3.,Q=FMath::Lerp(B,C,U)+Up*3.,T=FMath::Lerp(B,C,V),S=FMath::Lerp(A,D,V);
            const int32 a=Slate.Vert(P,Up),b=Slate.Vert(Q,Up),c=Slate.Vert(T,Up),d=Slate.Vert(S,Up);
            if (((FVector::CrossProduct(T-P,Q-P))|Up)>0) Slate.Quad(a,b,c,d); else Slate.Quad(a,d,c,b);
            Slate.Box((P+Q)*.5-Up*1.6,{(Front-Back+68)*.5,1,1.6});
        }
        Slate.Box({(Front+Back)*.5,Mid+K*(Mid-Y0+22),Eaves-8},{(Front-Back)*.5+34,9,6});   // gutter board
        Rails.Tube({Back+22,Mid+K*(Mid-Y0+8),-136},{Back+22,Mid+K*(Mid-Y0+8),Eaves-14},5,5,8,true);
    }
    Slate.Tube({Front+34,Mid,Ridge+21},{Back-34,Mid,Ridge+21},7,7,8,true);
    // Street door: stone frame and entablature, a pair of oak doors with five lights each, bronze pulls.
    Span(Stone,{Front,Mid-168,-6},{Front+16,Mid-112,292});
    Span(Stone,{Front,Mid+112,-6},{Front+16,Mid+168,292});
    Span(Stone,{Front,Mid-184,292},{Front+18,Mid+184,362});
    Span(Stone,{Front,Mid-196,362},{Front+32,Mid+196,376});
    Span(Stone,{Front,Mid-190,284},{Front+23,Mid+190,293});
    Span(Dark,{Front,Mid-112,-4},{Front+2,Mid+112,292});
    Span(Oak,{Front+1,Mid-112,246},{Front+9,Mid+112,254});
    for (int I=0; I<5; ++I) Rails.Box({Front+5.,Mid-88.+I*44,272},{2,1.2,18});           // grille over the doors
    for (int S : {-1,1})
    {
        const double C=Mid+S*55.;
        for (int E : {-1,1}) Span(Oak,{Front+2,C+E*45-8,2},{Front+8,C+E*45+8,246});
        for (double Z : {2.,58.,232.}) Span(Oak,{Front+2,C-46,Z},{Front+8,C+46,Z+(Z<50 ? 24 : 14)});
        Span(Oak,{Front+2,C-38,26},{Front+4,C+38,58});
        for (int I=0; I<4; ++I) Span(Oak,{Front+2,C-38,102+I*32.},{Front+6,C+38,105+I*32.});
        Span(Panes,{Front+3,C-38,72},{Front+4.5,C+38,232});
        Rails.Tube({Front+14,Mid+S*13.,96},{Front+14,Mid+S*13.,140},1.6f,1.6f,8,true);
        for (double Z : {97.,139.}) Rails.Box({Front+11,Mid+S*13.,Z},{4,1.4,1.4});
    }
    Span(Stone,{-24,Mid-190,-8},{52,Mid+190,8});                                         // threshold
    Sign(Pier,{Front+19.5,Mid,329},0,TEXT("MIT SAILING PAVILION"),36);
    // Windows: two over the gangway, two over the north deck, three to the river.
    auto Window=[&](FVector C,FVector U,FVector O,double HW,double HH)
    {
        auto Bar=[&](FMeshData& M,double A,double B,double Z0,double Z1,double D0,double D1)
        {
            const FVector P=C+U*A+O*D0+FVector(0,0,Z0),Q=C+U*B+O*D1+FVector(0,0,Z1);
            Span(M,P,Q);
        };
        Bar(Panes,-HW,HW,-HH,HH,0,1.5);
        for (int S : {-1,1})
        {
            Bar(Stone,S*HW,S*(HW+14),-HH-8,HH+16,0,7);
            Bar(White,S*HW,S*(HW-6),-HH,HH,1,4);
            Bar(White,S*HW*.34-1.2,S*HW*.34+1.2,-HH,HH,1,3);
        }
        Bar(Stone,-HW-20,HW+20,HH,HH+16,0,10);
        Bar(Stone,-HW-20,HW+20,-HH-13,-HH,0,13);
        for (double K : {-1.,-.5,0.,.5,1.}) Bar(White,-HW,HW,K*(HH-3)-(K==0 ? 3 : 1.2),K*(HH-3)+(K==0 ? 3 : 1.2),1,K==0 ? 5 : 3);
    };
    for (double X : {-250.,-800.}) Window({X,Y0,300},{1,0,0},{0,-1,0},52,76);
    for (double X : {-250.,-800.}) Window({X,Y1,268},{1,0,0},{0,1,0},52,84);
    for (double Y : {Mid-190,Mid,Mid+190}) Window({Back,Y,280},{0,1,0},{-1,0,0},50,80);
    // The river door, a lamp over it, and what the place is called for anyone on the water.
    Span(Stone,{Back-10,Mid-134,Foot},{Back,Mid-110,112});
    Span(Stone,{Back-10,Mid+110,Foot},{Back,Mid+134,112});
    Span(Stone,{Back-16,Mid-140,96},{Back,Mid+140,116});
    for (int P=-7; P<7; ++P) Doors.Box({Back-3,Mid+P*15+7.5,-21},{2,7.1,116});
    for (double Z : {-110.,-20.,72.}) Doors.Box({Back-7,Mid,Z},{2.5,104,8});
    Span(Oak,{In-20,Mid-90,-137},{Back+4,Mid+90,-132.6});
    Sign(Pier,{Back-12,Mid,158},180,TEXT("M I T   S A I L I N G"),42);
    Sign(Pier,{-525,Y0-4,268},-90,TEXT("M I T    S A I L I N G"),49);
    // Bulkhead lamps on the Memorial Drive circuit.
    for (const FVector& L : {FVector(-228,Y0-14,196),FVector(-822,Y0-14,196),FVector(Back-22,Mid,136)})
    {
        Rails.Box(L+FVector(0,0,9),{17,13,4});
        Caps.Box(L,{12,8,4});
        auto* Fixture=NewObject<UPointLightComponent>(Pier);
        Fixture->SetupAttachment(Pier->GetRootComponent());
        Fixture->SetRelativeLocation(L+(L.X<Back ? FVector(-40,0,-10) : FVector(0,-40,-10)));
        Fixture->SetLightColor({1,.66f,.39f});
        Fixture->SetIntensity(0);
        Fixture->ComponentTags.Add(TEXT("DriveLight"));
        Fixture->ComponentTags.Add(TEXT("On=1850"));
        Fixture->SetAttenuationRadius(520);
        Fixture->SetCastShadows(false);
        Fixture->RegisterComponent();
    }
    // Flagpole on the north deck, yard and stays.
    Rails.Tube({-490,1150,Top-4},{-490,1150,1040},6,3,12,true);
    Caps.Tube({-490,1150,1040},{-490,1150,1053},6,6,8,true);
    Rails.Tube({-490,1002,790},{-490,1298,790},3,3,8,true);
    for (int S : {-1,1}) Cable.Tube({-490,1150.+148*S,790},{-490,1150.+170*S,Top},1,1,5,true);

    // ---- life rings
    for (const FVector O : {FVector(-121,-188,47),FVector(-787,187,-41),FVector(-520,218,72)})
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

    // ---- the fleet: hauled out in a row along the outer half, bows to the river, as they are put to bed
    FBoat Fleet;
    const FBoat Rigged=MakeBoat(true), Bare=MakeBoat(false);
    for (int I=0; I<58; ++I)
    {
        const double Y=South+230+I*268.;
        if (FMath::Abs(Y)<430 || R.FRand()<.16f || Y>North-200) continue;                 // a clear head to the gangway; some got away
        const float Fate=R.FRand();
        const bool bRig=Fate<.55f, bOver=Fate>.86f;
        const FBoat& B=bRig ? Rigged : Bare;
        const FTransform T(FRotator(bOver ? 0 : -2,180+R.FRandRange(-5,5),bOver ? 180 : R.FRandRange(-7,7)),
            FVector(OutX+286+R.FRandRange(-34,24),Y,bOver ? -135+54 : -135+36),FVector(1,.92,1));
        Append(Fleet.Hull,B.Hull,T);
        Append(Fleet.Trim,B.Trim,T);
        Append(Fleet.Rig,B.Rig,T);
        Append(Fleet.Cockpit,B.Cockpit,T);
        if (!bOver)                                                                        // trolley
            for (int S : {-1,1}) Dark.Box(FVector(OutX+300,Y+S*46,-126),{58,6,9});
    }
    for (int I=-7; I<=8; ++I)
    {
        const FVector Cleat(OutX+22,I*980.+72,-130);
        Rails.Box(Cleat,{5,5,5});
        Rails.Box(Cleat+FVector(0,0,6),{4,18,3});
        if (I%2) { Dinghy(W,{-20000+OutX-300,26000+I*980.,-195},I+8,Metal); Cable.Tube(Cleat,{OutX-90,I*980.+20,-140},1,1,6,false); }
    }
    Emit(Pier,Fleet.Hull,Paint(Pier,{.66f,.67f,.65f},.02f,.34f),true);
    Emit(Pier,Fleet.Trim,Paint(Pier,{.4f,.41f,.39f},0,.45f),false);
    Emit(Pier,Fleet.Rig,Metal,false);
    Emit(Pier,Fleet.Cockpit,Paint(Pier,{.05f,.2f,.2f},0,.55f),false);

    Emit(Pier,Cable,Paint(Pier,{.52f,.45f,.29f},0,.77f),false);
    Emit(Pier,Rescue,Paint(Pier,{.91f,.09f,.009f},0,.39f),false);
    Emit(Pier,Tape,Paint(Pier,{.88f,.82f,.68f},0,.32f),false);
    Emit(Pier,Panes,Paint(Pier,{.012f,.016f,.018f},.2f,.12f),false);
    Emit(Pier,White,Paint(Pier,{.6f,.6f,.57f},0,.5f),false);
    Emit(Pier,Dark,Paint(Pier,{.018f,.018f,.019f},0,.72f),false);
    Emit(Pier,Piles,Wood(Pier,{.3f,.29f,.27f},260,.7f,1.f,{.05f,.042f,.034f}),false);
    Emit(Pier,Deck,Mat(TEXT("MI_Granite")),true);
    Emit(Pier,Timber,Wood(Pier,{.62f,.62f,.6f},190,.82f,1.05f,{.2f,.18f,.155f}),false);
    Emit(Pier,Oak,Wood(Pier,{.74f,.5f,.34f},210,.1f,.8f,{.17f,.075f,.034f}),true);
    Emit(Pier,Doors,Wood(Pier,{.2f,.34f,.28f},230,.8f,.95f,{.045f,.1f,.078f}),true);
    Emit(Pier,Rails,Metal,true);
    Emit(Pier,Stucco,Surfaced(Pier,TEXT("beige_wall_002"),{1.05f,1.12f,1.17f},340,1.f),true);
    Emit(Pier,Room,Surfaced(Pier,TEXT("concrete_wall_008"),{.4f,.4f,.4f},420,1.f),true);
    Emit(Pier,Stone,Mat(TEXT("MI_DressedStone")),true);
    Emit(Pier,Slate,Surfaced(Pier,TEXT("concrete_wall_008"),{.17f,.19f,.21f},300,.9f),true);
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
    FRandomStream City(5137);
    for (int I=0; I<42; ++I)
    {
        const FVector Site(City.FRandRange(-136000,-95000),City.FRandRange(12000,148000),0);
        const double Height=City.FRandRange(4500,14800), Width=City.FRandRange(1000,2700);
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
