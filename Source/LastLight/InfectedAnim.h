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
