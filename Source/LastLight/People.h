#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "People.generated.h"

// The living. MetaHumans assembled by Tools/metahuman_infected.py (MHI_DEST=People) carry their own faces, hair and
// clothes; this poses their bodies. Poses are written as directions the limbs point, so one pose fits every height.
enum class EPose : uint8 { Stand, Lounge, CrossLegged };

struct FPersonMotion
{
    EPose Pose = EPose::Stand;
    float Time = 0, Phase = 0;
    FRotator Look = FRotator::ZeroRotator;      // where the head turns, relative to the chest
};

UCLASS(Transient)
class UPersonAnim : public UAnimInstance
{
    GENERATED_BODY()
public:
    FPersonMotion Motion;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};

namespace Hero
{
    // Name is a MetaHuman under /Game/MetaHumans/People/Build. Returns null when it is not installed.
    AActor* Person(UWorld* World, const TCHAR* Name, const FVector& Ground, float Yaw, EPose Pose, const FRotator& Look, float Height, FLinearColor Shirt, FLinearColor Legs);
    void Students(UWorld* World);
}
