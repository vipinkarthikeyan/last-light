#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Turned.generated.h"

// Puts the infected driver's pose on a MetaHuman body: each bone turns from its own rest pose exactly as far as the
// driver's matching bone has turned from its rest pose, so walks, bites, hit reactions and ragdolls carry over.
UCLASS(Transient)
class UTurnedAnim : public UAnimInstance
{
    GENERATED_BODY()
public:
    TWeakObjectPtr<USkeletalMeshComponent> Driver;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
