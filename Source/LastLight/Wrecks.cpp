// Day 41 traffic: the evacuation jam on Memorial Drive and the Harvard Bridge. Cars abandoned in
// their lanes with doors open, rear-ended into each other, nosed into the median, crushed,
// a few burnt out to the shell. Photoscanned wrecks (procedural bodies only if the scans are missing).
#include "CampusGame.h"
#include "Fire.h"
#include "HeroScene.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/CollisionProfile.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"

namespace
{
    using Hero::FMeshData;

    // Extrude a side silhouette (x along the car, z up), star-shaped about Center, across y in [-W, W].
    void Extrude(FMeshData& D, TArrayView<const FVector2D> S, FVector2D Center, double W)
    {
        const int32 N = S.Num();
        // Smooth shading around the silhouette: each corner's normal averages its two edges,
        // unless the corner is sharp (bumpers, roof edges stay crisp).
        auto EdgeN = [&](int32 I) { const FVector2D E = (S[(I + 1) % N] - S[I]).GetSafeNormal(); return FVector(E.Y, 0, -E.X); };
        auto CornerN = [&](int32 I, int32 Edge)
        {
            const FVector A = EdgeN((I + N - 1) % N), B = EdgeN(I);
            return FVector::DotProduct(A, B) > .55 ? (A + B).GetSafeNormal() : EdgeN(Edge);
        };
        for (int32 I = 0; I < N; ++I)
        {
            const FVector2D A = S[I], B = S[(I + 1) % N];
            const FVector NA = CornerN(I, I), NB = CornerN((I + 1) % N, I);
            D.Quad(D.Vert({A.X, -W, A.Y}, NA), D.Vert({B.X, -W, B.Y}, NB), D.Vert({B.X, W, B.Y}, NB), D.Vert({A.X, W, A.Y}, NA));
        }
        for (int32 Side : {-1, 1})
        {
            const FVector Normal(0, Side, 0);
            const int32 C = D.Vert({Center.X, Side * W, Center.Y}, Normal);
            for (int32 I = 0; I < N; ++I)
            {
                const FVector2D A = S[I], B = S[(I + 1) % N];
                const int32 IA = D.Vert({A.X, Side * W, A.Y}, Normal), IB = D.Vert({B.X, Side * W, B.Y}, Normal);
                if (Side > 0) { D.I.Add(C); D.I.Add(IB); D.I.Add(IA); }
                else { D.I.Add(C); D.I.Add(IA); D.I.Add(IB); }
            }
        }
    }

    // A box with an arbitrary rotation about its own centre.
    void Panel(FMeshData& D, const FVector& Center, const FVector& Half, const FRotator& Rot)
    {
        const FQuat Q = Rot.Quaternion();
        const FVector Axis[3] = {Q.GetAxisX(), Q.GetAxisY(), Q.GetAxisZ()};
        for (int32 A = 0; A < 3; ++A)
            for (int32 S : {-1, 1})
            {
                const FVector N = Axis[A] * S;
                const FVector U = Axis[(A + 1) % 3] * Half[(A + 1) % 3], V = Axis[(A + 2) % 3] * Half[(A + 2) % 3];
                const FVector C = Center + N * Half[A];
                if (S > 0) D.Quad(D.Vert(C - U - V, N), D.Vert(C + U - V, N), D.Vert(C + U + V, N), D.Vert(C - U + V, N));
                else D.Quad(D.Vert(C - U - V, N), D.Vert(C - U + V, N), D.Vert(C + U + V, N), D.Vert(C + U - V, N));
            }
    }

    enum class EWreck : uint8 { Abandoned, Crashed, Burnt, Flipped };

    // Photoscanned wrecks, cleaned by Tools/wreck_prep.py and imported by Tools/import_wrecks.py
    // (pivot on the road under the car, nose along +X):
    //   Coupe, Crushed, Shell: Renafox, "Destroyed Car 1", "Destroyed Car 03", "Gutted Car" (CC BY 4.0)
    //   Saloon: Sircher, "Wrecked 2003 BMW M5" (CC BY 4.0)
    enum EScan : int32 { Coupe, Crushed, Shell, Saloon, NumScans };
    const TCHAR* const ScanNames[NumScans] = {TEXT("Coupe"), TEXT("Crushed"), TEXT("Shell"), TEXT("Saloon")};

    UStaticMesh* ScanMesh(int32 I)
    {
        return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Vehicles/Wrecks/%s/SM_Wreck_%s.SM_Wreck_%s"),
                                                                  ScanNames[I], ScanNames[I], ScanNames[I]));
    }

    // Returns false when the scans are missing (the procedural body is used instead).
    bool ScanCar(UWorld* W, const FVector& At, float Yaw, EWreck Kind, int32& Last)
    {
        // Each car's own stream, so the jam layout does not depend on how many draws a body takes.
        FRandomStream R(HashCombine(GetTypeHash(FMath::RoundToInt(At.X)), GetTypeHash(FMath::RoundToInt(At.Y))));
        static const int32 Pools[][3] = {{Saloon, Coupe, Crushed}, {Crushed, Coupe, Saloon}, {Shell, Shell, Crushed}, {Crushed, Crushed, Coupe}};
        const int32* Pool = Pools[int32(Kind)];
        int32 Pick = Pool[R.RandRange(0, 2)];
        // Never the same body twice in a row.
        for (int32 Try = 0; Try < 4 && Pick == Last; ++Try) Pick = R.RandRange(0, NumScans - 1);
        UStaticMesh* Mesh = ScanMesh(Pick);
        if (!Mesh) return false;
        Last = Pick;
        AActor* A = Hero::NewActor(W, At);
        // Abandoned cars sit level; crashed ones are nosed down or up a kerb a little.
        const float Tilt = Kind == EWreck::Crashed || Kind == EWreck::Flipped ? 2.2f : .7f;
        A->GetRootComponent()->SetWorldRotation(FRotator(R.FRandRange(-Tilt, Tilt), Yaw, R.FRandRange(-Tilt, Tilt)));
        auto* C = NewObject<UStaticMeshComponent>(A);
        C->SetupAttachment(A->GetRootComponent());
        C->SetStaticMesh(Mesh);
        // Mirrored half the time (the scans are not badged), within a few percent of true size.
        const float S = R.FRandRange(.97f, 1.03f);
        C->SetRelativeScale3D(FVector(S, R.FRand() < .5f ? -S : S, S));
        C->SetRelativeLocation(FVector(0, 0, -2.5f));     // flat tyres settle into the asphalt
        C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
        C->bCastDynamicShadow = true;
        C->RegisterComponent();
        // Fire-blackened variants of the intact bodies; a little paint variation on the rest.
        const bool bChar = Kind == EWreck::Burnt && Pick != Shell;
        for (int32 M = 0; M < C->GetNumMaterials(); ++M)
            if (UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(M))
            {
                const float V = R.FRandRange(.82f, 1.08f);
                D->SetVectorParameterValue(TEXT("Tint"), FLinearColor(V * R.FRandRange(.96f, 1.04f), V, V * R.FRandRange(.95f, 1.05f)));
                D->SetScalarParameterValue(TEXT("Char"), bChar ? R.FRandRange(.55f, .8f) : 0.f);
            }
        if (Kind == EWreck::Burnt && R.FRand() < .5f)
            if (auto* Fire = W->SpawnActor<AFireFX>(A->GetActorTransform().TransformPosition(FVector(150, 0, 80)), FRotator::ZeroRotator))
                Fire->InitFire(.7f, true);
        return true;
    }

    void Car(UWorld* W, FRandomStream& R, const FVector& At, float Yaw, EWreck Kind, int32 Style)
    {
        static int32 LastScan = -1;
        if (ScanCar(W, At, Yaw, Kind, LastScan)) return;
        AActor* A = Hero::NewActor(W, At);
        A->GetRootComponent()->SetWorldRotation(FRotator(Kind == EWreck::Flipped ? 0 : R.FRandRange(-.27f, .27f), Yaw,
                                                         Kind == EWreck::Flipped ? 180 : R.FRandRange(-.42f, .42f)));
        const bool bVan = Style == 1, bTaxi = Style == 2, bPolice = Style == 3;
        const double L = bVan ? 250 : 232, Wd = bVan ? 98 : 90, Sink = Kind == EWreck::Burnt ? 14 : 0;
        const double Roof = bVan ? 205 : 140, Belt = bVan ? 112 : 96;
        if (Kind == EWreck::Flipped) A->SetActorLocation(At + FVector(0, 0, Roof + 4));
        const double Crush = Kind == EWreck::Crashed ? R.FRandRange(25.f, 55.f) : 0;
        const double Nose = L - Crush, Front = L - 76 - Crush * .55, Rear = -L + 67;
        const double Hub = 33 - Sink, Base = 22 - Sink;
        TArray<FVector2D> Cabin = bVan ? TArray<FVector2D>{{L - 85, Belt - 6 - Sink}, {L - 150, Roof - Sink}, {-L + 8, Roof - Sink}, {-L + 2, Belt - 4 - Sink}}
                                       : TArray<FVector2D>{{L - 90, Belt - 6 - Sink}, {L - 158, Roof - Sink}, {-L + 145, Roof - 2 - Sink}, {-L + 72, Belt - 2 - Sink}};
        FMeshData Paint, Glass, Trim, Lamps, Red, Light;
        // Loft the rocker, flared shoulders and crowned hood along the wheel openings.
        // Separate black liners close each arch behind the tyre.
        TArray<FVector2D> Sections{{-L, Base}, {-L+10, Base}};
        for (double X : {Rear, Front})
        {
            Sections.Add({X-39, Base});
            for (int I=0; I<=14; ++I)
            {
                const double T = PI * I / 14;
                Sections.Add({X - 38 * FMath::Cos(T), Hub + 38 * FMath::Sin(T)});
            }
            Sections.Add({X+39, Base});
        }
        Sections.Add({Nose-9, Base});
        Sections.Add({Nose, Base});
        auto Face = [](FMeshData& D, FVector P, FVector Q, FVector U, FVector V, FVector Normal)
        {
            const FVector N = Normal.GetSafeNormal();
            D.Quad(D.Vert(P,N), D.Vert(Q,N), D.Vert(U,N), D.Vert(V,N));
        };
        const bool Torn = Kind == EWreck::Crashed && R.FRand() < .5f;
        for (int Side : {-1,1})
        {
            FVector Last[6] = {};
            for (int I=0; I<Sections.Num(); ++I)
            {
                const double X = Sections[I].X, Low = Sections[I].Y;
                const double F = FMath::Clamp((X-Nose+68)/68,0.,1.);
                const double B = FMath::Clamp((-X-L+46)/46,0.,1.);
                const double Width = Wd - 9*F*F*F - 7*B*B*B;
                const double Top = FMath::Max(Low+5, Belt-Sink-3-(14+Crush*.22)*F*F - B*B*8);
                const double Arch = Low>Base ? 1.8 : 0.;
                const FVector Row[] = {{X,Side*(Wd-29),Low}, {X,Side*(Width+Arch-1),Low},
                    {X,Side*(Width+Arch),FMath::Lerp(Low,Top,.60)}, {X,Side*(Width-1),Top-4},
                    {X,Side*(Width-7),Top}, {X,0,Top+2}};
                const FVector Norms[] = {{0,0,-1},{0,double(Side),-.08},{0,double(Side),.08},
                                         {F*.4-B*.18,Side*.65,1},{F*.31-B*.15,Side*.024,1}};
                if (I)
                    for (int J=0; J<5; ++J)
                        Face(J==0 ? Trim : Paint, Last[J],Last[J+1],Row[J+1],Row[J],Norms[J]);
                if (!I || I==Sections.Num()-1)
                {
                    const FVector N(I ? 1 : -1,0,0);
                    const FVector Mid(X,0,Low);
                    Face(Paint,Mid,Row[1],Row[2],Row[3],N);
                    Face(Paint,Mid,Row[3],Row[4],Row[5],N);
                }
                for (int J=0; J<6; ++J) Last[J]=Row[J];
            }
        }
        Trim.Box({-Crush*.5,0,(Hub+Base)*.5+19},{L-Crush*.5-.5,Wd-29,24.5});
        // The glasshouse: dark glass, painted pillars and roof.
        Extrude(Glass, Cabin, {(Cabin[0].X + Cabin[3].X) * .5, (Belt + Roof) * .5 - Sink}, Wd - 13);
        Paint.Box({(Cabin[1].X + Cabin[2].X) * .5, 0, Roof + 1.5 - Sink}, {(Cabin[1].X - Cabin[2].X) * .5 + 2, Wd - 11, 2.5});
        if (bVan)
        {
            // Pressed cargo sides and a split pair of rear doors.
            Paint.Box({-L+4,0,(Roof+Belt)*.5-Sink-3},{4,Wd-11,(Roof-Belt)*.5+4});
            Trim.Box({-L-.35,0,(Roof+Belt)*.5-Sink},{.6,.65,(Roof-Belt)*.5});
            for (int S : {-1,1})
            {
                Glass.Box({-L-.6,S*42.,Roof-35-Sink},{.85,34,24});
                Trim.Box({-L-1,S*9.,Belt+12-Sink},{1.5,5,2});
                Paint.Box({-104,S*(Wd-13),.5*(Roof+Belt)-Sink-2},{139,3,.5*(Roof-Belt)+3});
                Trim.Box({-97,S*(Wd-9.6),.5*(Roof+Belt)-Sink},{.6,.45,.5*(Roof-Belt)});
                Trim.Box({-101,S*(Wd-9.6),Belt+9-Sink},{128,.65,1.4});
                Paint.Box({-105,S*(Wd-9.6),Roof-9-Sink},{129,1.25,1.5});
            }
        }
        for (int32 S : {-1, 1})
        {
            const double Y = S * (Wd - 12.5);
            for (int I : {0,2})
            {
                const FVector2D P=Cabin[I], Q=Cabin[I+1];
                Paint.Tube({P.X,Y,P.Y},{Q.X,Y,Q.Y},3.6f,3.6f,8,true);
            }
            Trim.Box({0,Y,(Belt+Roof)*.5-Sink},{4,1.4,(Roof-Belt)*.5});
            Trim.Box({-8,Y,Belt-Sink},{Cabin[0].X+7,1.6,2});
            Trim.Box({(Front+Rear)*.5,S*(Wd-.5),Base+5},{(Front-Rear)*.5-40,1.8,4});
            for(double X : {Rear+46,0.,Front-46})
                Trim.Box({X,S*Wd,Base+34},{.52,.22,27});
            for(double X : {Rear+66,20.})
                Lamps.Box({X,S*(Wd+.4),Belt-Sink-16},{7.5,1.3,1.2});
            Trim.Tube({105,S*(Wd-10),Belt-Sink},{102,S*(Wd+8),Belt+5-Sink},2.5,3,6,true);
            Paint.Box({102,S*(Wd+9),Belt+7-Sink},{5,9,4});
            Lamps.Box({96.8,S*(Wd+9),Belt+7-Sink},{.3,8,3});
            const double Head = 65-Sink-Crush*.21;
            Trim.Box({Nose-.8,S*(Wd-31),Head},{2.2,20,7.8});
            Lamps.Box({Nose+1,S*(Wd-31),Head},{1.2,18,5.6});
            for(double J : {-9.,6.})
                Trim.Tube({Nose+2,S*(Wd-31+J),Head},{Nose+2.5,S*(Wd-31+J),Head},4.6f,4.6f,12,true);
            Lamps.Box({Nose+2,S*(Wd-31),Head-4},{1,18,.75});
            Trim.Box({-L,S*(Wd-29),74-Sink},{2.2,20,8});
            Red.Box({-L-2,S*(Wd-29),74-Sink},{1.5,19,6.5});
            Lamps.Box({-L-3.5,S*(Wd-40),72-Sink},{.4,6,1.6});
            for(double X : {Front, Rear})
            {
                const FVector Center(X,S*(Wd-28),Hub);
                const FVector Axis(0,S,0);
                Trim.Tube(Center-Axis*2,Center,38,38,20,true);
                if (Torn && X>0 && S>0) continue;
                const FVector Rim=Center+Axis*28;
                Lamps.Tube(Rim-Axis*6,Rim,19,19,20,true);
                Trim.Tube(Rim,Rim+Axis*.4,16.8f,16.8f,20,true);
                for (int I=0; I<5; ++I)
                {
                    const double T=2*PI*I/5;
                    Lamps.Tube(Rim+Axis*.6,Rim+Axis*.6+FVector(FMath::Cos(T),0,FMath::Sin(T))*17,3,2,5,false);
                }
                Lamps.Tube(Rim,Rim+Axis*2,6,5,10,true);
            }
        }
        // Recessed grille, lower intake, bumper strips and plates.
        Trim.Box({Nose,0,63-Sink-Crush*.21},{2,39,10});
        for(int I=-1; I<=1; ++I)
            Lamps.Box({Nose+2,0,63-Sink-Crush*.21+I*5},{.65,38,.52});
        Trim.Box({Nose+1,0,34-Sink},{2,52,8});
        for(int S : {-1,1})
        {
            Trim.Box({Nose+1,S*(Wd-23),34-Sink},{2,11,7});
            Lamps.Box({Nose+3,S*(Wd-23),34-Sink},{1,7,2});
        }
        Trim.Box({-L-2,0,33-Sink},{4,Wd-6,6});
        for (double X : {-L-2,Nose+2})
        {
            const double Z = (X<0 ? 57 : 46)-Sink;
            Trim.Box({X,0,Z},{2,17,9});
            Lamps.Box({X+(X<0?-2:2),0,Z},{.8,15,7});
        }
        // A door hanging open where somebody ran.
        if (Kind == EWreck::Abandoned && R.FRand() < .7f)
        {
            const double Hinge = Cabin[0].X - 8;
            const float Open = R.FRandRange(35.f, 70.f);
            const int32 S = R.FRand() < .5f ? -1 : 1;
            const FVector H(Hinge, S * Wd, 0);
            const FVector Out = FRotator(0, S * (180 - Open), 0).Vector();
            const FRotator Angle(0, S * (180 - Open), 0);
            const double Height = Roof-Belt-3;
            Panel(Paint,H+Out*55+FVector(0,0,(Belt+Base)*.5),{55,2.5,(Belt-Base)*.5},Angle);
            Panel(Glass,H+Out*57+FVector(0,0,Belt+Height*.5),{48,1.3,Height*.5},Angle);
            for(double D : {9.,105.})
                Panel(Trim,H+Out*D+FVector(0,0,Belt+Height*.5),{2,1.7,Height*.5},Angle);
            Panel(Trim,H+Out*57+FVector(0,0,Roof-3),{49,1.7,2},Angle);
            Panel(Trim,H+Out*55+FVector(0,0,Belt),{55,2.8,1.4},Angle);
            Panel(Lamps,H+Out*88+FVector(0,0,Belt-14),{8,3,1.8},Angle);
        }
        if (bTaxi) Light.Box({-20, 0, Roof + 10 - Sink}, {14, 30, 7});
        if (bPolice)
        {
            Light.Box({-20, -22, Roof + 8 - Sink}, {12, 20, 6});
            Lamps.Box({-20, 22, Roof + 8 - Sink}, {12, 20, 6});
        }

        const FLinearColor Paints[] = {{.42f, .43f, .44f}, {.65f, .65f, .63f}, {.02f, .02f, .025f}, {.18f, .02f, .02f}, {.03f, .07f, .16f},
                                      {.25f, .24f, .2f}, {.06f, .12f, .09f}};
        FLinearColor Color = bTaxi ? FLinearColor(.62f, .42f, .03f) : bPolice ? FLinearColor(.75f, .75f, .74f) : Paints[R.RandRange(0, 6)];
        UMaterialInterface* Body_ = Kind == EWreck::Burnt ? Hero::Mat(TEXT("MI_RustyMetal")) : Hero::Paint(A, Color * R.FRandRange(.55f, .8f) + FLinearColor(.03f, .028f, .022f), .55f, R.FRandRange(.24f, .39f));
        Hero::Emit(A, Paint, Body_, true);
        Hero::Emit(A, Glass, Kind == EWreck::Burnt ? Hero::Paint(A, FLinearColor(.01f, .01f, .01f), 0, .9f) : Hero::Mat(TEXT("M_Glass")), false);
        Hero::Emit(A, Trim, Hero::Paint(A, FLinearColor(.025f, .025f, .028f), 0, .7f), false);
        Hero::Emit(A, Lamps, Hero::Paint(A, FLinearColor(.22f, .22f, .21f), 0, .45f), false);
        Hero::Emit(A, Red, Hero::Paint(A, FLinearColor(.35f, .01f, .01f), 0, .2f), false);
        if (Light.V.Num()) Hero::Emit(A, Light, Hero::Paint(A, bPolice ? FLinearColor(.02f, .05f, .5f) : FLinearColor(.8f, .7f, .2f), 0, .3f), false);

        // Keep the scanned tyre centred on the rim even when the source pivot is offset.
        if (UStaticMesh* Tyre = Hero::Mega(TEXT("industrial_sawmill_vehicle_tire_rubber_weathered_01_yc2kdcsqx")))
        {
            const FVector E = Tyre->GetBounds().BoxExtent;
            const int32 Axle = E.X < E.Y ? (E.X < E.Z ? 0 : 2) : (E.Y < E.Z ? 1 : 2);
            const float Radius = (E.X + E.Y + E.Z - E[Axle]) * .5f;
            FVector Scale(33.f / Radius);
            Scale[Axle] = 11.5 / E[Axle];
            const FRotator Turn = Axle == 0 ? FRotator(0, 90, 0) : Axle == 2 ? FRotator(0, 0, 90) : FRotator::ZeroRotator;
            for (double X : {Front, Rear})
                for (int32 S : {-1, 1})
                {
                    if (Torn && X > 0 && S > 0) continue;   // torn off
                    auto* C = NewObject<UStaticMeshComponent>(A);
                    C->SetupAttachment(A->GetRootComponent());
                    C->SetStaticMesh(Tyre);
                    C->SetRelativeScale3D(Scale);
                    C->SetRelativeRotation(Turn);
                    const FVector Off = C->GetRelativeRotation().RotateVector(Tyre->GetBounds().Origin * Scale);
                    C->SetRelativeLocation(FVector(X, S * (Wd - 11), Hub) - Off);
                    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    C->RegisterComponent();
                }
        }
        if (Kind == EWreck::Burnt && R.FRand() < .5f)
            if (auto* Fire = W->SpawnActor<AFireFX>(A->GetActorTransform().TransformPosition(FVector(L - 95, 0, 92)), FRotator::ZeroRotator))
                Fire->InitFire(.7f, true);
    }
}

void ACampusGameMode::PlaceWrecks()
{
    UWorld* W = GetWorld();
    FRandomStream R(4141);
    // Memorial Drive (centre X -16300, lanes at +/-255 and +/-740, top at Z -12): the outbound jam
    // toward the bridge, thick near the intersection, thinning upriver.
    const double Road = -16300, Z = -12;
    auto Kind = [&](float P) { return P < .62f ? EWreck::Abandoned : P < .82f ? EWreck::Crashed : P < .95f ? EWreck::Burnt : EWreck::Flipped; };
    // One lane is left clear: the path survivors walked out through the jam (and the route the
    // story and the dogs still use).
    for (int32 Lane : {-760, 255, 740})
    {
        const float Dir = Lane < 0 ? -90.f : 90.f;          // traffic heading for the bridge on both sides
        double Y = -16500 + R.FRandRange(0.f, 600.f);
        while (Y < 21000)
        {
            const double Near = FMath::Clamp(1 - FMath::Abs(Y + 17000) / 14000, 0.0, 1.0);
            if (R.FRand() < .45f + .45f * Near)
            {
                const EWreck K = Kind(R.FRand());
                const float Yaw = Dir + (K == EWreck::Crashed ? R.FRandRange(-30.f, 30.f) * (Lane > 0 ? 1.f : -1.f) * (R.FRand() < .5f ? 1.f : .4f) : R.FRandRange(-9.f, 9.f));
                const int32 Style = R.FRand() < .12f ? 1 : R.FRand() < .08f ? 2 : R.FRand() < .05f ? 3 : 0;
                const FVector At(Road + Lane + R.FRandRange(-40.f, 40.f), Y, Z);
                // A gap where the way from the tunnel to the bridge crosses the jam.
                if (Lane != 255 || FMath::Abs(Y + 11360) > 420) Car(W, R, At, Yaw, K, Style);
            }
            Y += FMath::Lerp(1900.0, 560.0, Near) * R.FRandRange(.8f, 1.25f);
        }
    }
    // Beyond the underpass the queue goes on, thinner, out of sight of anyone who might have helped.
    FRandomStream Past(1892);
    for (int32 Lane : {-760, 255, 740})
        for (double Y = -19900 - Past.FRandRange(0.f, 700.f); Y > -29000; Y -= Past.FRandRange(620.f, 1700.f))
            Car(W, Past, FVector(Road + Lane + Past.FRandRange(-40.f, 40.f), Y, Z), 90.f + Past.FRandRange(-12.f, 12.f), Kind(Past.FRand() * .95f), 0);
    // The Harvard Bridge: the jam reaches halfway across, then the cars just stop.
    for (double X = -21500; X > -46000; X -= R.FRandRange(650.f, 1300.f))
        for (int32 Lane : {-560, -300, 300, 560})       // the centre stays walkable
            if (R.FRand() < (X > -33000 ? .55f : .25f))
            {
                const EWreck K = Kind(R.FRand() * .97f);
                Car(W, R, FVector(X + R.FRandRange(-80.f, 80.f), -18200 + Lane, 437), (Lane < 0 ? 180.f : 0.f) + R.FRandRange(-10.f, 10.f), K,
                    R.FRand() < .1f ? 1 : 0);
            }
}

AActor* ACampusGameMode::SpawnWreck(const FVector& At, float Yaw, int32 Model, float Char)
{
    UStaticMesh* Mesh = ScanMesh(FMath::Clamp(Model, 0, NumScans - 1));
    if (!Mesh) return nullptr;
    AActor* A = Hero::NewActor(GetWorld(), At);
    A->GetRootComponent()->SetWorldRotation(FRotator(0, Yaw, 0));
    auto* C = NewObject<UStaticMeshComponent>(A);
    C->SetupAttachment(A->GetRootComponent());
    C->SetStaticMesh(Mesh);
    C->SetRelativeLocation(FVector(0, 0, -2.5f));
    C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    C->RegisterComponent();
    for (int32 M = 0; M < C->GetNumMaterials(); ++M)
        if (UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(M))
            D->SetScalarParameterValue(TEXT("Char"), Char);
    return A;
}
