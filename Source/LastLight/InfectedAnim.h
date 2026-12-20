#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "InfectedAnim.generated.h"

// Game thread controls. The proxy snapshots these before parallel pose evaluation.
struct FInfectedMotion
{
    float FootLift[2]={};
    float Climb=0;
    float Time = 0;
    float Rate = 1;
    bool Loop = true;
    bool Feeding = false;
    float Travel = 0;
    uint32 Revision = 0;
    float BlendSeconds = .2f;
    FRotator Spine = FRotator::ZeroRotator;
    FRotator Head = FRotator::ZeroRotator;
    // Build (Variety.cpp): shoulder and hip width, limb and torso girth, head size.
    float Shoulders = 1, Hips = 1, Arms = 1, Legs = 1, Torso = 1, HeadScale = 1, Stoop = 0;
};

UCLASS(Transient)
class UInfectedAnim : public UAnimInstance
{
    GENERATED_BODY()
public:
    UPROPERTY() UAnimSequence* Sequence;
    FInfectedMotion Motion;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
