// The Charles Basin's waves, shared by the water material (Tools/river_weather.py, M_Charles)
// and gameplay: boats, swimmers and floating bodies sample the same surface the player sees.
// KEEP IN SYNC with WAVES in Tools/river_weather.py (direction, wavelength cm, amplitude cm, steepness).
#pragma once
#include "CoreMinimal.h"

namespace Charles
{
    constexpr double WaterZ = -195, CambridgeBank = -20000, BostonBank = -73500;

    struct FWave { float DX, DY, Length, Amp, Steep; };
    constexpr FWave Waves[4] = {
        { .83f,  .56f, 2200.f, 4.0f, .55f },
        { .30f,  .95f, 1450.f, 2.6f, .50f },
        { .97f, -.24f,  930.f, 1.8f, .45f },
        { .62f,  .78f, 3400.f, 5.5f, .40f },
    };

    inline bool InBasin(double X) { return X < CambridgeBank && X > BostonBank; }

    // Storm 0..1 builds the sea: amplitudes grow up to 4.2x (about 45 cm crest to trough).
    inline float AmpScale(float Storm) { return 1.f + 3.2f * Storm; }

    // Gerstner displacement of the surface point that rests at (X, Y). Time in seconds, cm units.
    inline FVector Displacement(double X, double Y, float Time, float Storm)
    {
        FVector D = FVector::ZeroVector;
        for (int32 I = 0; I < 4; ++I)
        {
            const FWave& W = Waves[I];
            const float K = 2.f * PI / W.Length;
            const float Omega = FMath::Sqrt(981.f * K);
            const float A = W.Amp * AmpScale(Storm);
            const float Theta = K * float(W.DX * X + W.DY * Y) - Omega * Time + 1.7f * I;
            const float Horizontal = FMath::Min(W.Steep * A, .9f / (K * 4.f));
            D.X += Horizontal * W.DX * FMath::Cos(Theta);
            D.Y += Horizontal * W.DY * FMath::Cos(Theta);
            D.Z += A * FMath::Sin(Theta);
        }
        return D;
    }

    // Water height at a world point (the small horizontal shift of Gerstner crests is ignored).
    inline double Height(double X, double Y, float Time, float Storm)
    {
        return WaterZ + Displacement(X, Y, Time, Storm).Z;
    }

    // Surface normal from the analytic slope of the same waves.
    inline FVector Normal(double X, double Y, float Time, float Storm)
    {
        float SX = 0, SY = 0;
        for (int32 I = 0; I < 4; ++I)
        {
            const FWave& W = Waves[I];
            const float K = 2.f * PI / W.Length;
            const float Omega = FMath::Sqrt(981.f * K);
            const float A = W.Amp * AmpScale(Storm);
            const float C = A * K * FMath::Cos(K * float(W.DX * X + W.DY * Y) - Omega * Time + 1.7f * I);
            SX += W.DX * C;
            SY += W.DY * C;
        }
        return FVector(-SX, -SY, 1).GetSafeNormal();
    }
}
