#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CharlesWeather.generated.h"

UCLASS()
class ACharlesWeather : public AActor
{
    GENERATED_BODY()
public:
    ACharlesWeather();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    void CycleWeather();
    // A disturbance on the basin: an expanding ring packet drawn by the water material (12 slots).
    void Ripple(const FVector& At, float Strength);
    float Danger = 0, Evacuation = 0;
    float Storm = .18f;
    float Clock = 0;
    float Daylight = 1;   // 0 night .. 1 full day, for lights that should read against the sky
    float SkyBoost = 2.2f;   // skylight multiplier (open shade at sunrise is lit by the blue sky)
    float FogExtra = 0;      // trailer: extra fog density so beams, flares and floods carry
    float MoonScale = 1;     // trailer: dims the moon so a practical (the Dome's floods) carries the night
    int32 Preset = 0;
    float DayTarget = -1, StormTarget = -1;   // the story and waves set the hour; below zero the sky runs itself
    float DayNow = -1;
    UPROPERTY() class APostProcessVolume* Post = nullptr;
private:
    float Music=0;
    float FlashTime = 0, ThunderDelay = 0, NextFlash = 8, LightTimer = 0;
    bool bCovered = false;
    UPROPERTY() class UDirectionalLightComponent* Sun;
    UPROPERTY() class UDirectionalLightComponent* Moon;
    UPROPERTY() class UExponentialHeightFogComponent* Fog;
    UPROPERTY() class USkyLightComponent* Sky;
    UPROPERTY() class UVolumetricCloudComponent* Cloud;
    UPROPERTY() class UInstancedStaticMeshComponent* Rain;
    UPROPERTY() TArray<UMaterialInstanceDynamic*> Surfaces;
    UPROPERTY() TArray<AActor*> Boats;
    struct FBoatPose
    {
        FVector Mooring; FRotator Anchor; FVector Velocity;
        double Z = 0; float Pitch = 0, Roll = 0;
        FBoatPose() = default;
        FBoatPose(const FVector& M, const FRotator& R, const FVector& V) : Mooring(M), Anchor(R), Velocity(V), Z(M.Z) {}
    };
    TArray<FBoatPose> BoatPose;
    UPROPERTY() UMaterialInstanceDynamic* Basin = nullptr;
    int32 NextRipple = 0;
    UPROPERTY() TArray<UAudioComponent*> Beds;
    UPROPERTY() class USoundWave* Thunder;
    TArray<FTransform> Drops;
    FRandomStream Random{913};
};
