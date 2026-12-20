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
    float Danger = 0, Evacuation = 0;
    float Storm = .18f;
    float Clock = 0;
    int32 Preset = 0;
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
    UPROPERTY() TArray<UAudioComponent*> Beds;
    UPROPERTY() class USoundWave* Thunder;
    TArray<FTransform> Drops;
    FRandomStream Random{913};
};
