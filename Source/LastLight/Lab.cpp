// B2, under Memorial Drive: a teaching lab until the evacuation, and after it the place the voice on channel four
// lived and broadcast from. The recorder sits where the story asks for it; the rest is who he was.
#include "HeroScene.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace Hero
{
void Lab(UWorld* W)
{
    const FVector O(-14200, -5400, -460);      // floor, middle of the aisle
    AActor* A = NewActor(W);
    FRandomStream R(41);
    FMeshData Case, Cream, Dark, Metal, Rust, Glass, Paper, White, Green, Amber, Red, Cloth, Wool, Oak, Tape, Books[4];
    // Build a part about the origin, then set it down turned.
    auto Put = [](FMeshData& To, const FMeshData& From, const FTransform& T)
    {
        const int32 Base = To.V.Num();
        for (int32 K = 0; K < From.V.Num(); ++K) To.Vert(T.TransformPosition(From.V[K]), T.TransformVectorNoScale(From.N[K]), From.C[K]);
        for (int32 K : From.I) To.I.Add(Base + K);
    };
    auto Slab = [&](FMeshData& To, const FVector& At, const FVector& Half, const FRotator& Turn) { FMeshData M; M.Box(FVector::ZeroVector, Half); Put(To, M, FTransform(Turn, At)); };
    auto Sheet = [&](const FVector& At, float Yaw) { Slab(Paper, At, {10.5, 14.8, .06}, FRotator(0, Yaw, 0)); };
    auto Cable = [&](const FVector& P, const FVector& Q, float Sag, float Thick)
    {
        FVector Last = P;
        for (int32 K = 1; K <= 14; ++K)
        {
            const double T = K / 14.;
            const FVector N = FMath::Lerp(P, Q, T) - FVector(0, 0, Sag * 4 * T * (1 - T));
            Dark.Tube(Last, N, Thick, Thick, 7, false);
            Last = N;
        }
    };
    auto Lamp = [&](const FVector& At, float Power, float Radius)
    {
        auto* L = NewObject<UPointLightComponent>(A);
        L->SetupAttachment(A->GetRootComponent());
        L->SetRelativeLocation(At);
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Power);
        L->SetLightColor({1, .56f, .24f});
        L->SetAttenuationRadius(Radius);
        L->SetSourceRadius(4);
        L->RegisterComponent();
    };
    const double Top = 109;                    // bench surface above the floor

    // --- Steel drawers and doors along both bench fronts. Somebody has been through them.
    for (int S : {-1, 1})
        for (int32 I = -7; I < 7; ++I)
        {
            const double Y = 95. * I + 47, X = S * 238;
            const bool bOpen = R.FRand() < .16f;
            if (I % 3 == 0)
                for (int32 K = 0; K < 3; ++K)
                {
                    const double Pull = bOpen && K == 1 ? 24 : 0;
                    Case.Box(O + FVector(X - S * Pull, Y, 24 + 28 * K), {2.2, 44, 12.6});
                    Metal.Box(O + FVector(X - S * (Pull + 4.4), Y, 27 + 28 * K), {1, 13, .9});
                    if (Pull > 0) for (int J : {-1, 1}) Case.Box(O + FVector(X - S * Pull * .5, Y + J * 42, 22 + 28 * K), {Pull * .5, .8, 9});
                }
            else
            {
                const double Hinge = Y - 44;
                Slab(Case, O + FVector(X, Hinge, 52) + FRotator(0, bOpen ? S * 62 : 0, 0).RotateVector({0, 44, 0}), {1.6, 43, 41}, FRotator(0, bOpen ? S * 62 : 0, 0));
                if (!bOpen) Metal.Box(O + FVector(X - S * 3.6, Y + 34, 66), {1, .9, 9});
            }
        }

    // --- Instruments: each a different thing with a different job. S faces them into the aisle.
    auto Scope = [&](double Y, int S, float Turn, bool bLive)
    {
        const FTransform T(FRotator(0, (S > 0 ? 180 : 0) + Turn, 0), O + FVector(S * 318, Y, Top));
        FMeshData B, Dk, Kn, Tr;
        B.Box({0, 0, 17}, {24, 17, 15});
        B.Box({24.6, 0, 17}, {1.2, 17.6, 15.6});
        Dk.Tube({25, -7, 20}, {26.4, -7, 20}, 7.4f, 7.4f, 32, true);
        for (int32 K = -3; K <= 3; ++K) { Kn.Box({26.6, -7. + K * 1.9, 20}, {.05, .05, 6.4}); Kn.Box({26.6, -7, 20. + K * 1.9}, {.05, 6.4, .05}); }
        for (int32 I = 0; I < 2; ++I) for (int32 J = 0; J < 4; ++J) Kn.Tube({25.6, 5. + 7 * I, 7. + 6.6 * J}, {28, 5. + 7 * I, 7. + 6.6 * J}, 1.7f, 1.4f, 14, true);
        for (int J : {-1, 1}) Kn.Tube({6, J * 18., 22}, {6, J * 18., 36}, .8f, .8f, 8, true);
        Kn.Tube({6, -18, 36}, {6, 18, 36}, 1.1f, 1.1f, 10, true);
        if (bLive)
            for (int32 K = 0; K < 26; ++K)
            {
                auto Wave = [](int32 J) { const double U = J * .46 - 6; return FVector(26.8, -7 + U, 20 + 3.4 * FMath::Exp(-FMath::Square(U / 3)) * FMath::Sin(U * 3)); };
                Tr.Tube(Wave(K), Wave(K + 1), .18f, .18f, 5, false);
            }
        Put(Cream, B, T); Put(Dark, Dk, T); Put(Metal, Kn, T); Put(Green, Tr, T);
    };
    auto Rack = [&](double Y, int S)
    {
        const FTransform T(FRotator(0, S > 0 ? 180 : 0, 0), O + FVector(S * 330, Y, Top));
        FMeshData B, P, Kn, Lt;
        B.Box({-4, 0, 44}, {24, 27, 44});
        double Z = 5;
        for (int32 I = 0; Z < 80; ++I)
        {
            const double H = I % 3 == 1 ? 9 : 5.5;
            P.Box({20.6, 0, Z + H}, {.7, 25, H - .5});
            for (int J : {-1, 1}) Kn.Tube({21, J * 23., Z + H}, {24, J * 23., Z + H}, .9f, .9f, 8, true);
            const int32 N = 3 + (I * 5) % 5;
            for (int32 J = 0; J < N; ++J) Kn.Tube({21, -16. + 32. * J / N, Z + H}, {23.2, -16. + 32. * J / N, Z + H}, 1.5f, 1.2f, 12, true);
            if (I == 2) Lt.Box({21.5, 18, Z + H}, {.3, .7, .7});
            Z += 2 * H;
        }
        Put(Dark, B, T); Put(Case, P, T); Put(Metal, Kn, T); Put(Red, Lt, T);
    };
    auto Monitor = [&](double Y, int S, float Turn, bool bBroken)
    {
        const FTransform T(FRotator(bBroken ? -14 : 0, (S > 0 ? 180 : 0) + Turn, 0), O + FVector(S * 312, Y, Top));
        FMeshData B, Dk;
        B.Box({0, 0, 3}, {13, 13, 3});
        B.Box({14, 0, 24}, {4, 22, 18});
        B.Box({2, 0, 24}, {9, 18, 15});
        B.Box({-12, 0, 24}, {8, 12, 11});
        Dk.Box({18.2, 0, 25}, {.4, 18, 13.5});
        B.Box({38, 0, 1.6}, {8, 23, 1.6});
        for (int32 I = 0; I < 4; ++I) for (int32 J = 0; J < 14; ++J) Dk.Box({32.5 + I * 3.6, -19.5 + J * 3, 3.6}, {1.4, 1.2, .5});
        Put(Cream, B, T); Put(Dark, Dk, T);
    };
    auto Flask = [&](const FVector& At, float Size)
    {
        const FVector2D P[] = {{0, 0}, {5.2 * Size, 0}, {5.6 * Size, .6}, {1.8 * Size, 9 * Size}, {1.7 * Size, 12.5 * Size}, {2.1 * Size, 13 * Size}};
        Glass.Lathe(At, P, 28);
    };
    Scope(-560, -1, 8, false); Rack(-430, -1); Monitor(-250, -1, -6, false); Scope(-60, -1, -14, false); Monitor(300, -1, 10, true); Rack(470, -1);
    Monitor(-540, 1, 4, true); Rack(-380, 1); Scope(-105, 1, 12, true); Rack(560, 1); Scope(400, 1, -20, false);
    for (int32 K = 0; K < 11; ++K) Flask(O + FVector((K % 2 ? 1 : -1) * R.FRandRange(286, 352), 130 + 34. * (K % 4) + (K % 2 ? 60 : 0), Top), R.FRandRange(.7f, 1.35f));
    // Tripod stools, two on their sides.
    for (int32 K = 0; K < 5; ++K)
    {
        FMeshData Seat, Legs;
        const FVector2D P[] = {{0, 60}, {16, 60}, {17, 61}, {17, 63}, {16, 64}, {0, 64.4}};
        Seat.Lathe({0, 0, 0}, P, 30);
        for (int32 J = 0; J < 4; ++J)
        {
            const FVector D(FMath::Cos(PI / 4 + J * PI / 2), FMath::Sin(PI / 4 + J * PI / 2), 0);
            Legs.Tube(D * 13 + FVector(0, 0, 60), D * 20, 1.1f, 1.1f, 9, true);
            const FVector E(FMath::Cos(3 * PI / 4 + J * PI / 2), FMath::Sin(3 * PI / 4 + J * PI / 2), 0);
            Legs.Tube(D * 17.6 + FVector(0, 0, 20), E * 17.6 + FVector(0, 0, 20), .8f, .8f, 7, false);
        }
        const bool bDown = K == 1 || K == 4;
        const FTransform T(FRotator(bDown ? 90 : 0, K * 71, 0), O + FVector((K % 2 ? 1 : -1) * 205, -590 + K * 265, bDown ? 17 : 0));
        Put(Oak, Seat, T); Put(Metal, Legs, T);
    }

    // --- Shelves under the pipe run: binders, some fallen.
    for (int S : {-1, 1})
        for (int32 B = -1; B <= 0; ++B)
        {
            if (S < 0 && B == 0) continue;                 // that wall is written on
            if (S > 0 && B == -1) { }
            const double Y0 = 440. * B + 40, Y1 = 440. * B + 400;
            Metal.Box(O + FVector(S * 418, (Y0 + Y1) / 2, 214), {17, (Y1 - Y0) / 2, 1.4});
            for (double Y : {Y0 + 30, Y1 - 30}) Metal.Tube(O + FVector(S * 434, Y, 190), O + FVector(S * 404, Y, 213), 1.2f, 1.2f, 7, true);
            for (double Y = Y0 + 8; Y < Y1 - 12;)
            {
                const double Thick = R.FRandRange(2.2, 4.4), Tall = R.FRandRange(14, 16.5);
                if (R.FRand() < .16f) { Y += R.FRandRange(14, 46); continue; }
                Slab(Books[R.RandRange(0, 3)], O + FVector(S * 418, Y + Thick, 215.6 + Tall), {12, Thick, Tall}, FRotator(0, 0, R.FRand() < .12f ? 9 : 0));
                Y += 2 * Thick + .5;
            }
        }

    // --- Where he sat. The recorder he left running, the transmitter, the microphone.
    {
        const FVector D = O + FVector(300, 0, Top);
        Oak.Box(D + FVector(0, 0, 9), {20, 27, 9});
        Metal.Box(D + FVector(0, 0, 18.4), {19, 26, .6});
        for (int J : {-1, 1})
        {
            const FVector C = D + FVector(4, J * 13., 19);
            Tape.Tube(C, C + FVector(0, 0, 1.4), J > 0 ? 8.6f : 5.2f, J > 0 ? 8.6f : 5.2f, 40, true);
            Metal.Tube(C + FVector(0, 0, 1.5), C + FVector(0, 0, 1.8), 3.2f, 3.2f, 24, true);
            for (int32 K = 0; K < 3; ++K)
            {
                const FVector E(FMath::Cos(K * 2 * PI / 3 + J), FMath::Sin(K * 2 * PI / 3 + J), 0);
                Slab(Metal, C + E * 6 + FVector(0, 0, 1.9), {5, 1.7, .15}, E.Rotation());
            }
            Metal.Tube(C + FVector(0, 0, 1.6), C + FVector(0, 0, 4), .8f, .5f, 10, true);
        }
        Dark.Box(D + FVector(-12, 0, 20), {4, 9, 2});
        Tape.Tube(D + FVector(-4, -14, 19.8), D + FVector(-9.5, 0, 19.8), .3f, .3f, 5, false);
        Tape.Tube(D + FVector(-9.5, 0, 19.8), D + FVector(-4.4, 17, 19.8), .3f, .3f, 5, false);
        for (int32 K = 0; K < 5; ++K) Cream.Box(D + FVector(-20.6, -16 + K * 5.2, 9), {1.4, 2, 1.5});
        for (int J : {0, 1}) Amber.Box(D + FVector(-20.3, 13 + J * 8, 11), {.3, 3.2, 2.2});
        // Transmitter.
        const FVector X = O + FVector(330, 92, Top);
        Case.Box(X + FVector(0, 0, 21), {22, 34, 21});
        Dark.Box(X + FVector(-22.4, -8, 28), {.6, 17, 8});
        Amber.Box(X + FVector(-23.2, -8, 31), {.2, 15, 1.3});
        for (int32 K = 0; K < 5; ++K) Metal.Tube(X + FVector(-22, -24 + K * 11.5, 10), X + FVector(-26, -24 + K * 11.5, 10), 3.1f, 2.7f, 22, true);
        Metal.Tube(X + FVector(-22, 21, 28), X + FVector(-27, 21, 28), 6.2f, 5.6f, 30, true);
        Red.Box(X + FVector(-22.8, 29, 36), {.4, 1.2, 1.2});
        // Microphone on a felt foot, and headphones set down beside it.
        const FVector Mc = O + FVector(262, 46, Top);
        Metal.Tube(Mc, Mc + FVector(0, 0, 1.6), 6.4f, 6, 28, true);
        Metal.Tube(Mc + FVector(0, 0, 1), Mc + FVector(0, 0, 21), .8f, .8f, 9, true);
        Dark.Tube(Mc + FVector(1, 0, 22), Mc + FVector(-9, 0, 26), 2.9f, 3.3f, 20, true);
        for (int32 K = 0; K < 12; ++K)
        {
            auto Arc = [&](int32 J) { const double G = PI * J / 12; return O + FVector(258 + 2 * FMath::Sin(G), -42 - 9 * FMath::Cos(G), Top + 4 + 8 * FMath::Sin(G)); };
            Dark.Tube(Arc(K), Arc(K + 1), .8f, .8f, 7, false);
        }
        for (int J : {-1, 1}) Dark.Tube(O + FVector(258, -42 + J * 9., Top + 4), O + FVector(258, -42 + J * 5.6, Top + 4), 4.2f, 3.6f, 20, true);
        Cable(Mc + FVector(6, 0, 1), X + FVector(-20, -10, 2), -.4f, .35f);
        Cable(D + FVector(16, 20, 4), X + FVector(6, -34, 3), .5f, .4f);
        Cable(X + FVector(14, 20, 40), O + FVector(398, 160, 372), 34, .7f);
        // His lamp: a goose neck over the reels, on a car battery.
        const FVector L = O + FVector(352, -20, Top);
        Metal.Tube(L, L + FVector(0, 0, 2), 7, 6.4f, 26, true);
        FVector Last = L;
        for (int32 K = 1; K <= 12; ++K) { const double G = K * .21; const FVector N = L + FVector(-22 * (1 - FMath::Cos(G)), 5 * FMath::Sin(G * .5), 46 * FMath::Sin(FMath::Min(G, 1.7))); Metal.Tube(Last, N, .7f, .7f, 8, false); Last = N; }
        Case.Tube(Last + FVector(4, 0, 3), Last + FVector(-9, 0, -4), 3, 8, 26, false);
        Amber.Tube(Last + FVector(-3, 0, -1), Last + FVector(-5, 0, -2.4), 2.6f, 2.6f, 14, true);
        Lamp(Last + FVector(-12, 0, -9), 9, 620);
        Dark.Box(O + FVector(262, 128, Top + 9), {8, 12, 9});
        for (int J : {-1, 1}) Metal.Tube(O + FVector(262, 128 + J * 7., Top + 18), O + FVector(262, 128 + J * 7., Top + 20), 1.3f, 1.2f, 10, true);
        for (int32 K = 0; K < 9; ++K) Sheet(O + FVector(R.FRandRange(252, 280), R.FRandRange(-190, -60), Top + .15 + K * .13), R.FRandRange(-30, 30));
        const FVector2D Mug[] = {{0, 0}, {3.8, 0}, {4, .5}, {4, 9}, {3.6, 9}, {3.5, 1}, {0, 1}};
        Cream.Lathe(O + FVector(256, -12, Top), Mug, 26);
    }

    // --- Where he slept, past the end of the bench: a cot, a lantern, and room for two dogs.
    {
        const FVector C = O + FVector(362, 868, 0);
        for (int J : {-1, 1})
        {
            Metal.Tube(C + FVector(J * 36., -98, 34), C + FVector(J * 36., 98, 34), 1.6f, 1.6f, 10, true);
            for (double Y : {-84., 0., 84.}) Metal.Tube(C + FVector(J * 36., Y, 34), C + FVector(-J * 30., Y, 0), 1.3f, 1.3f, 9, true);
        }
        Cloth.Box(C + FVector(0, 0, 35), {35, 96, 1.4});
        // The blanket as he threw it off.
        const int32 Nx = 22, Ny = 40;
        const int32 Base = Wool.V.Num();
        auto Fold = [](double U, double V) { return 41 + 4.4 * FMath::PerlinNoise2D(FVector2D(U * 4.1, V * 6.3)) * 2 + 7 * FMath::Exp(-FMath::Square((V - .62 - .16 * U) / .06)) - 26 * FMath::Square(FMath::Max(0., U - .84) / .16); };
        for (int32 I = 0; I <= Nx; ++I)
            for (int32 J = 0; J <= Ny; ++J)
            {
                const double U = double(I) / Nx, V = double(J) / Ny, E = .01;
                const FVector N = FVector(-(Fold(U + E, V) - Fold(U - E, V)) / (2 * E * 84), -(Fold(U, V + E) - Fold(U, V - E)) / (2 * E * 128), 1).GetSafeNormal();
                Wool.Vert(C + FVector(-(U - .42) * 84, -92 + V * 128, Fold(U, V)), N);
            }
        for (int32 I = 0; I < Nx; ++I) for (int32 J = 0; J < Ny; ++J) { const int32 Q = Base + I * (Ny + 1) + J; Wool.Quad(Q, Q + Ny + 1, Q + Ny + 2, Q + 1); Wool.Quad(Q + 1, Q + Ny + 2, Q + Ny + 1, Q); }
        const FVector2D Pillow[] = {{0, 0}, {15, 0}, {21, 3}, {22, 6}, {19, 10}, {10, 13}, {0, 13.6}};
        FMeshData Pl; Pl.Lathe({0, 0, 0}, Pillow, 30);
        Put(Cloth, Pl, FTransform(FQuat::Identity, C + FVector(2, 74, 37), FVector(1.25, .8, .8)));
        // Two bowls on the floor, one for each of them, and the mat they shared.
        const FVector2D Bowl[] = {{0, 0}, {12, 0}, {10.4, 6.4}, {10, 6.6}, {8.8, 1.4}, {0, 1.2}};
        for (int J : {0, 1}) Metal.Lathe(O + FVector(268, 812 + J * 31., 0), Bowl, 36);
        Wool.Box(O + FVector(286, 930, 1.4), {38, 62, 1.4});
        // Lantern on a crate.
        const FVector N = O + FVector(408, 748, 0);
        Oak.Box(N + FVector(0, 0, 20), {20, 24, 20});
        for (int32 K = 0; K < 3; ++K) Dark.Box(N + FVector(-20.4, 0, 9 + K * 11.), {.2, 23, .6});
        Metal.Tube(N + FVector(0, 0, 40), N + FVector(0, 0, 45), 7, 6, 24, true);
        Amber.Tube(N + FVector(0, 0, 47), N + FVector(0, 0, 57), 2.6f, 1.4f, 14, true);
        const FVector2D Chimney[] = {{5, 45}, {6.6, 51}, {5.2, 60}, {4.6, 62}};
        Glass.Lathe(N, Chimney, 24);
        Metal.Tube(N + FVector(0, 0, 62), N + FVector(0, 0, 66), 5.4f, 2.4f, 24, true);
        Lamp(N + FVector(-14, 0, 66), 5, 480);
        // Tins, opened and stacked. He was careful until he was not.
        const FVector2D Tin[] = {{0, 0}, {4, 0}, {4, 11}, {3.8, 11}, {3.7, .6}, {0, .5}};
        for (int32 K = 0; K < 15; ++K) Metal.Lathe(O + FVector(R.FRandRange(392, 424), 1000 + R.FRandRange(0, 78), K < 5 ? 11.2 : 0), Tin, 20);
    }

    // --- Over the aisle: a cable tray with a torn end, and one fitting hanging by its flex.
    for (int J : {-1, 1}) Metal.Box(O + FVector(150 + J * 14., 0, 376), {1, 1450, 4});
    for (int32 K = 0; K < 74; ++K) Metal.Box(O + FVector(150, -1440 + K * 39.5, 373), {14, 1.2, .8});
    for (int32 K = 0; K < 5; ++K) Cable(O + FVector(141 + K * 4.5, -1430, 376 + K % 2), O + FVector(141 + K * 4.5, 1430, 376 + K % 2), .5f, 1.1f);
    Cable(O + FVector(146, -720, 374), O + FVector(196, -560, 250), 60, .9f);
    Cable(O + FVector(152, 600, 374), O + FVector(268, 700, 298), 46, .9f);
    Slab(Metal, O + FVector(-150, 640, 300), {74, 13, 4}, FRotator(24, 12, 0));
    Slab(White, O + FVector(-150, 640, 295), {66, 9, .8}, FRotator(24, 12, 0));
    Cable(O + FVector(-90, 652, 330), O + FVector(-92, 650, 400), -2, .5f);
    Cable(O + FVector(-214, 628, 276), O + FVector(-206, 630, 400), 6, .5f);

    // --- On the walls. Forty-one days cut into the concrete by the cot, and what he worked out about them.
    auto Stroke = [&](const FVector& P, const FVector& Q, float Width) { White.Tube(P, Q, Width, Width * .8f, 6, true); };
    for (int32 D = 0; D < 41; ++D)
    {
        const int32 Set = D / 5, N = D % 5;
        const double Y = 692 + (Set % 3) * 48., Z = 236 - (Set / 3) * 44.;
        const double Wob = R.FRandRange(-1.6, 1.6);
        if (N < 4) Stroke(O + FVector(434.4, Y + N * 7 + Wob, Z), O + FVector(434.4, Y + N * 7 - Wob, Z + 26 + Wob), .75f);
        else Stroke(O + FVector(434.4, Y - 5, Z + 4), O + FVector(434.4, Y + 27, Z + 23), .8f);
    }
    const TMap<TCHAR, FString> Pen = {
        {'A', "003960 1363"}, {'D', "00093968523100"}, {'E', "69090060 0555"}, {'G', "583919070210506333"}, {'H', "0900 0565 6960"},
        {'I', "1959 3930 1050"}, {'K', "0900 6904 2660"}, {'L', "090060"}, {'M', "0009346960"}, {'N', "00096069"}, {'O', "195967625010020619"},
        {'P', "0009495867564505"}, {'S', "681907154563421001"}, {'T', "0969 3930"}, {'Y', "0935 693530"}};
    auto Write = [&](const FString& Words, double Y, double Z, double Size)
    {
        // The west wall, read facing it: the line runs toward -Y.
        for (TCHAR Ch : Words)
        {
            const double Scale = Size * R.FRandRange(.1f, .118f), Rise = Z + R.FRandRange(-2, 2);
            if (const FString* Path = Pen.Find(Ch))
            {
                FVector Last = FVector::ZeroVector;
                bool bDown = false;
                for (int32 I = 0; I < Path->Len();)
                {
                    if ((*Path)[I] == ' ') { bDown = false; ++I; continue; }
                    const int32 U = (*Path)[I++] - '0', V = (*Path)[I++] - '0';
                    const FVector Q = O + FVector(-434.4, Y - U * Scale + R.FRandRange(-.6, .6), Rise + V * Scale + R.FRandRange(-.6, .6));
                    if (bDown) Stroke(Last, Q, Size * R.FRandRange(.045f, .07f));
                    Last = Q;
                    bDown = true;
                }
            }
            Y -= Size * R.FRandRange(.8f, .9f);
        }
    };
    Write(TEXT("THE LIGHT HOLDS THEM"), 396, 236, 21);
    Write(TEXT("THEY STOP AND LOOK"), 386, 200, 21);
    Write(TEXT("KEEP IT LIT"), 330, 150, 31);

    // --- Paper everywhere it could fall.
    for (int32 K = 0; K < 46; ++K)
    {
        const bool bBench = K % 3 == 0;
        const double S = R.FRand() < .5f ? -1 : 1;
        Sheet(O + (bBench ? FVector(S * R.FRandRange(256, 350), R.FRandRange(-640, 640), Top + .1) : FVector(S * R.FRandRange(40, 225), R.FRandRange(-1250, 1250), .15 + K * .01)), R.FRandRange(0, 360));
    }

    // --- Skins.
    auto Shine = [&](const FLinearColor& Color, float Power)
    {
        auto* M = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Light")), A);
        M->SetVectorParameterValue(TEXT("Color"), Color);
        M->SetScalarParameterValue(TEXT("Intensity"), Power);
        return M;
    };
    // Institutional enamel, forty years of hands on it.
    auto Worn = [&](const FLinearColor& Color, float Metallic, float Rough, float Grime) -> UMaterialInterface*
    {
        auto* M = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Interior")), A);
        if (!M) return Paint(A, Color, Metallic, .5f);
        M->SetVectorParameterValue(TEXT("Tint"), Color * 3.4f);
        for (const auto& P : {TPair<const TCHAR*, float>(TEXT("Desaturate"), 1), {TEXT("Metallic"), Metallic}, {TEXT("RoughnessScale"), Rough}, {TEXT("TileSize"), 85},
                {TEXT("NormalStrength"), .45f}, {TEXT("GrimeStrength"), Grime}, {TEXT("GrimeTile"), 210}, {TEXT("GrimeBlur"), 1}, {TEXT("FloorZ"), -460}, {TEXT("KickHeight"), 34}, {TEXT("KickStrength"), .7f}})
            M->SetScalarParameterValue(P.Key, P.Value);
        return M;
    };
    Emit(A, Case, Worn({.1f, .12f, .108f}, .1f, .62f, .85f), true);
    Emit(A, Cream, Worn({.36f, .31f, .22f}, 0, .7f, .7f), false);
    Emit(A, Dark, Paint(A, {.012f, .013f, .014f}, .1f, .42f), false);
    Emit(A, Metal, Paint(A, {.34f, .34f, .33f}, .9f, .36f), false);
    Emit(A, Glass, Mat(TEXT("M_Glass")), false);
    Emit(A, Paper, Worn({.5f, .46f, .37f}, 0, 1.1f, .6f), false);
    Emit(A, White, Paint(A, {.6f, .58f, .52f}, 0, .9f), false);
    Emit(A, Green, Shine({.1f, 1, .3f}, 5), false);
    Emit(A, Amber, Shine({1, .5f, .16f}, 5), false);
    Emit(A, Red, Shine({1, .06f, .02f}, 7), false);
    Emit(A, Cloth, Worn({.17f, .17f, .125f}, 0, 1.2f, .8f), false);
    Emit(A, Wool, Worn({.085f, .03f, .025f}, 0, 1.4f, .7f), false);
    Emit(A, Oak, Paint(A, {.17f, .095f, .048f}, 0, .56f), false);
    Emit(A, Tape, Paint(A, {.05f, .03f, .022f}, .1f, .34f), false);
    const FLinearColor Spine[] = {{.03f, .05f, .1f}, {.12f, .02f, .02f}, {.02f, .06f, .04f}, {.2f, .19f, .16f}};
    for (int32 K = 0; K < 4; ++K) Emit(A, Books[K], Worn(Spine[K] * .8f, 0, .9f, .7f), false);

    auto Decal = [&](const TCHAR* Name, const FVector& At, const FVector& Size, const FRotator& Turn)
    {
        if (auto* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Decals/%s/MI_%s.MI_%s"), Name, Name, Name), nullptr, LOAD_Quiet | LOAD_NoWarn))
            UGameplayStatics::SpawnDecalAtLocation(W, M, Size, O + At, Turn, 0);
    };
    Decal(TEXT("mud_footprint_sfdlqwk"), {60, -900, 0}, {20, 90, 90}, FRotator(-90, 20, 0));
    Decal(TEXT("mud_footprint_sfdlqwk"), {-40, 420, 0}, {20, 90, 90}, FRotator(-90, 200, 0));
    Decal(TEXT("oil_stain_sdfplbi"), {-120, 160, 0}, {20, 150, 150}, FRotator(-90, 0, 0));
    Decal(TEXT("blood_stain_sg3bdgoc"), {180, 560, 0}, {20, 80, 80}, FRotator(-90, 60, 0));
    Decal(TEXT("blood_stain_sheadaac"), {60, 900, 0}, {20, 110, 110}, FRotator(-90, 120, 0));
    for (int32 K = 0; K < 8; ++K)
        Decal(K % 2 ? TEXT("leakage_tcumebvc") : TEXT("industrial_decal_leak_02_tdlodebc"),
            {(K % 4 < 2 ? 434. : -434.), -1180 + K * 330., 300}, {24, 90, 90}, FRotator(0, K % 4 < 2 ? 0 : 180, 0));
}
}
