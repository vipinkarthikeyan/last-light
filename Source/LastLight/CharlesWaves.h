// The Charles Basin's waves, shared by the water material (Tools/river_weather.py, M_Charles)
// and gameplay: boats, swimmers and floating bodies sample the same surface the player sees.
// KEEP IN SYNC with WAVES in Tools/river_weather.py (direction, wavelength cm, amplitude cm, steepness, phase).
#pragma once
#include "CoreMinimal.h"

namespace Charles
{
    constexpr double WaterZ = -195, CambridgeBank = -20000, BostonBank = -73500;

    // Eight wind waves spread around the wind (34 deg), wavelengths 9-46 m, a calm morning sea
    // (significant height ~10 cm) that a storm builds to ~45 cm.
    struct FWave { float DX, DY, Length, Amp, Steep, Phase; };
    constexpr FWave Waves[] = {
        { 0.9877f, 0.1564f, 4600.0f, 3.0f, 0.35f, 0.0f },
        { 0.6157f, 0.788f, 3500.0f, 2.4f, 0.4f, 2.1f },
        { 0.8988f, 0.4384f, 2700.0f, 1.9f, 0.45f, 4.4f },
        { 0.2756f, 0.9613f, 2100.0f, 1.55f, 0.45f, 1.3f },
        { 0.7771f, 0.6293f, 1650.0f, 1.2f, 0.5f, 5.2f },
        { 0.9976f, -0.0698f, 1300.0f, 0.95f, 0.5f, 3.3f },
        { 0.4848f, 0.8746f, 1050.0f, 0.8f, 0.55f, 0.7f },
        { 0.9455f, 0.3256f, 900.0f, 0.65f, 0.55f, 2.8f },
    };

    inline bool InBasin(double X) { return X < CambridgeBank && X > BostonBank; }

    // Storm 0..1 builds the sea: amplitudes grow up to 4.2x (about 45 cm crest to trough).
    inline float AmpScale(float Storm) { return 1.f + 3.2f * Storm; }

    // Gerstner displacement of the surface point that rests at (X, Y). Time in seconds, cm units.
    inline FVector Displacement(double X, double Y, float Time, float Storm)
    {
        FVector D = FVector::ZeroVector;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Waves); ++I)
        {
            const FWave& W = Waves[I];
            const float K = 2.f * PI / W.Length;
            const float Omega = FMath::Sqrt(981.f * K);
            const float A = W.Amp * AmpScale(Storm);
            const float Theta = K * float(W.DX * X + W.DY * Y) - Omega * Time + W.Phase;
            const float Horizontal = FMath::Min(W.Steep * A, .9f / (K * float(UE_ARRAY_COUNT(Waves))));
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
        for (int32 I = 0; I < UE_ARRAY_COUNT(Waves); ++I)
        {
            const FWave& W = Waves[I];
            const float K = 2.f * PI / W.Length;
            const float Omega = FMath::Sqrt(981.f * K);
            const float A = W.Amp * AmpScale(Storm);
            const float C = A * K * FMath::Cos(K * float(W.DX * X + W.DY * Y) - Omega * Time + W.Phase);
            SX += W.DX * C;
            SY += W.DY * C;
        }
        return FVector(-SX, -SY, 1).GetSafeNormal();
    }
}
