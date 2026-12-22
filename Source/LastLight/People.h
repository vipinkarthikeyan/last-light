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

// The face rides on the body's neck and head and takes its expression from curves: a mood loop, blinks and a gaze.
struct FFaceMotion
{
    UAnimSequence* Mood = nullptr;
    float Weight = .5f, Time = 0, Phase = 0;
    FVector2f Gaze = FVector2f::ZeroVector;     // -1..1: the person's own left, and up
};

UCLASS(Transient)
class UFaceAnim : public UAnimInstance
{
    GENERATED_BODY()
public:
    FFaceMotion Motion;
    UPROPERTY() TObjectPtr<UAnimSequence> Mood;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};

namespace Hero
{
    // Name is a MetaHuman under /Game/MetaHumans/People/Build. Returns null when it is not installed.
    AActor* Person(UWorld* World, const TCHAR* Name, const FVector& Ground, float Yaw, EPose Pose, const FRotator& Look, FVector2f Gaze, float Smile, float Height, FLinearColor Shirt, FLinearColor Legs, FLinearColor Shoes);
    void Students(UWorld* World);
}
