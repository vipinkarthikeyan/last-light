// Day 41 traffic: the evacuation jam on Memorial Drive and the Harvard Bridge. Cars abandoned in
// their lanes with doors open, rear-ended into each other, nosed into the median, one on its roof,
// a few burnt out to the shell. Procedural bodies with the scanned weathered tyre for wheels.
#include "CampusGame.h"
#include "Fire.h"
#include "HeroScene.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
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

    void Car(UWorld* W, FRandomStream& R, const FVector& At, float Yaw, EWreck Kind, int32 Style)
    {
        AActor* A = Hero::NewActor(W, At);
        A->GetRootComponent()->SetWorldRotation(FRotator(Kind == EWreck::Flipped ? 0 : R.FRandRange(-1.5f, 1.5f), Yaw,
                                                         Kind == EWreck::Flipped ? 180 : R.FRandRange(-2.f, 2.f)));
        const bool bVan = Style == 1, bTaxi = Style == 2, bPolice = Style == 3;
        const double L = bVan ? 250 : 232, Wd = bVan ? 98 : 90, Sink = Kind == EWreck::Burnt ? 14 : 0;
        const double Roof = bVan ? 205 : 140, Belt = bVan ? 112 : 96;
        // Lower body silhouette, crumpled at the front if it hit something.
        const double Crush = Kind == EWreck::Crashed ? R.FRandRange(25.f, 55.f) : 0;
        TArray<FVector2D> Body = {{-L + 2, 22 - Sink}, {L - Crush, 22 - Sink}, {L + 4 - Crush, 62 - Sink - Crush * .25}, {L - 10 - Crush, 82 - Sink - Crush * .4},
                                  {L - 85, Belt - 4 - Sink}, {-L + 30, Belt - Sink}, {-L, 72 - Sink}};
        TArray<FVector2D> Cabin = bVan ? TArray<FVector2D>{{L - 85, Belt - 6 - Sink}, {L - 150, Roof - Sink}, {-L + 8, Roof - Sink}, {-L + 2, Belt - 4 - Sink}}
                                       : TArray<FVector2D>{{L - 90, Belt - 6 - Sink}, {L - 158, Roof - Sink}, {-L + 145, Roof - 2 - Sink}, {-L + 72, Belt - 2 - Sink}};
        FMeshData Paint, Glass, Trim, Lamps, Red, Light;
        Extrude(Paint, Body, {0, 60 - Sink}, Wd);
        // The glasshouse: dark glass, painted pillars and roof.
        Extrude(Glass, Cabin, {(Cabin[0].X + Cabin[3].X) * .5, (Belt + Roof) * .5 - Sink}, Wd - 13);
        Paint.Box({(Cabin[1].X + Cabin[2].X) * .5, 0, Roof + 1.5 - Sink}, {(Cabin[1].X - Cabin[2].X) * .5 + 2, Wd - 11, 2.5});
        for (int32 S : {-1, 1})
        {
            for (double X : {double(Cabin[1].X) + 4, (Cabin[1].X + Cabin[2].X) * .5, double(Cabin[2].X) - 4})
                Paint.Box({X, S * (Wd - 12.5), (Belt + Roof) * .5 - Sink}, {4, 1.5, (Roof - Belt) * .5});
            // Bumpers, sills and mirrors.
            Trim.Box({0, S * (Wd + .5), 36 - Sink}, {L - 40, 1.5, 6});
            Trim.Box({double(Cabin[0].X) - 6, S * (Wd + 9), Belt + 4 - Sink}, {5, 8, 4});
            Lamps.Box({L - 3 - Crush, S * (Wd - 24), 70 - Sink - Crush * .3}, {3, 13, 4.5});
            Red.Box({-L, S * (Wd - 20), 76 - Sink}, {2, 12, 5});
        }
        // Wheel wells: dark liners behind each tyre so the arches read.
        for (double X : {L - 70, -L + 62})
            Trim.Tube(FVector(X, -Wd + 1, 33 - Sink), FVector(X, Wd - 1, 33 - Sink), 40, 40, 16, true);
        Trim.Box({L - Crush + 2, 0, 42 - Sink}, {6, Wd + 2, 9});
        Trim.Box({-L - 2, 0, 42 - Sink}, {6, Wd + 2, 9});
        // A door hanging open where somebody ran.
        if (Kind == EWreck::Abandoned && R.FRand() < .7f)
        {
            const double Hinge = Cabin[0].X - 8;
            const float Open = R.FRandRange(35.f, 70.f);
            const int32 S = R.FRand() < .5f ? -1 : 1;
            const FVector H(Hinge, S * Wd, 0);
            const FVector Out = FRotator(0, S * (180 - Open), 0).Vector();
            Panel(Paint, H + Out * 55 + FVector(0, 0, 66 - Sink), {55, 2.5, 32}, FRotator(0, S * (180 - Open), 0));
            Panel(Glass, H + Out * 52 + FVector(0, 0, 112 - Sink), {46, 1.5, 15}, FRotator(0, S * (180 - Open), 0));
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
        UMaterialInterface* Body_ = Kind == EWreck::Burnt ? Hero::Mat(TEXT("MI_RustyMetal")) : Hero::Paint(A, Color * R.FRandRange(.55f, .8f) + FLinearColor(.03f, .028f, .022f), .35f, R.FRandRange(.55f, .8f));
        Hero::Emit(A, Paint, Body_, true);
        Hero::Emit(A, Glass, Kind == EWreck::Burnt ? Hero::Paint(A, FLinearColor(.01f, .01f, .01f), 0, .9f) : Hero::Mat(TEXT("M_Glass")), false);
        Hero::Emit(A, Trim, Hero::Paint(A, FLinearColor(.025f, .025f, .028f), 0, .7f), false);
        Hero::Emit(A, Lamps, Hero::Paint(A, FLinearColor(.22f, .22f, .21f), 0, .45f), false);
        Hero::Emit(A, Red, Hero::Paint(A, FLinearColor(.35f, .01f, .01f), 0, .2f), false);
        if (Light.V.Num()) Hero::Emit(A, Light, Hero::Paint(A, bPolice ? FLinearColor(.02f, .05f, .5f) : FLinearColor(.8f, .7f, .2f), 0, .3f), false);

        // Wheels: the scanned tyre, axle across the car; burnt-out wrecks sit on their rims.
        if (UStaticMesh* Tyre = Hero::Mega(TEXT("industrial_sawmill_vehicle_tire_rubber_weathered_01_yc2kdcsqx")))
        {
            const FVector E = Tyre->GetBounds().BoxExtent;
            const int32 Axle = E.X < E.Y ? (E.X < E.Z ? 0 : 2) : (E.Y < E.Z ? 1 : 2);
            const float Radius = (E.X + E.Y + E.Z - E[Axle]) * .5f;
            const float K = (Kind == EWreck::Burnt ? 28.f : 33.f) / Radius;
            const FRotator Turn = Axle == 0 ? FRotator(0, 90, 0) : Axle == 2 ? FRotator(0, 0, 90) : FRotator::ZeroRotator;
            for (double X : {L - 70, -L + 62})
                for (int32 S : {-1, 1})
                {
                    if (Kind == EWreck::Crashed && X > 0 && S > 0 && R.FRand() < .5f) continue;   // torn off
                    auto* C = NewObject<UStaticMeshComponent>(A);
                    C->SetupAttachment(A->GetRootComponent());
                    C->SetStaticMesh(Tyre);
                    C->SetRelativeScale3D(FVector(K));
                    C->SetRelativeRotation(Turn);
                    const FVector Off = C->GetRelativeRotation().RotateVector(Tyre->GetBounds().Origin * K);
                    C->SetRelativeLocation(FVector(X, S * (Wd - 17), 33 - Sink * 1.4) - Off);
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
                Car(W, R, FVector(Road + Lane + R.FRandRange(-40.f, 40.f), Y, K == EWreck::Flipped ? Z + 146 : Z), Yaw, K, Style);
            }
            Y += FMath::Lerp(1900.0, 560.0, Near) * R.FRandRange(.8f, 1.25f);
        }
    }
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
