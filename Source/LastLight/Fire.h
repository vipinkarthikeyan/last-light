#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Fire.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class UPointLightComponent;

// Fire, flares and explosions drawn with the procedural M_Fire / M_Smoke / M_Blast / M_Puff
// materials on cards that turn to face the lens every frame (Tools/fx_materials.py), plus embers,
// a flickering light and, for blasts, Chaos-simulated debris.
UCLASS()
class AFireFX : public AActor
{
    GENERATED_BODY()
public:
    AFireFX();
    // A steady fire of the given scale (1 = a burn barrel). Light is optional (barrels have their own).
    void InitFire(float Scale, bool bLight, float LifeSeconds = 0.f);
    // A burning red road flare lying on the ground.
    void InitFlare();
    // An explosion; Scale 1 is a fuel drum (a fireball about 4 m across).
    void InitBlast(float Scale);
    virtual void Tick(float Dt) override;

private:
    enum class ECard : uint8 { Flame, Smoke, Ball, Puff, Dust };
    struct FCard
    {
        UStaticMeshComponent* Mesh = nullptr;
        UMaterialInstanceDynamic* Mat = nullptr;
        ECard Kind = ECard::Flame;
        FVector Offset = FVector::ZeroVector, Velocity = FVector::ZeroVector;
        FVector2D Size0 = FVector2D(1, 1), Size1 = FVector2D(1, 1);
        float Delay = 0, Life = 1, GrowTime = 1, Density = 1;
    };
    FCard& AddCard(ECard Kind, UMaterialInterface* Material, const FVector& Offset, FVector2D Size);
    void SpawnEmbers(int32 Count, float Speed, float Spread, float Life);
    void SpawnDebris(int32 Count, float Speed);

    TArray<FCard> Cards;
    UPROPERTY() TArray<UStaticMeshComponent*> CardMeshes;
    UPROPERTY() UInstancedStaticMeshComponent* Embers = nullptr;
    UPROPERTY() UPointLightComponent* Light = nullptr;
    TArray<FVector> EmberPos, EmberVel;
    TArray<float> EmberAge, EmberLife;
    float Age = 0, Life = 0, Scale = 1, LightBase = 0, EmberRate = 0, EmberSpawn = 0;
    bool bBlast = false, bFlare = false;
    FRandomStream R;
};
