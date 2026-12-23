#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Components/ActorComponent.h"
#include "People.generated.h"

// The living. MetaHumans assembled by Tools/metahuman_infected.py (MHI_DEST=People) carry their own faces, hair and
// clothes; this poses their bodies. Poses are written as directions the limbs point, so one pose fits every height.
enum class EPose : uint8 { Stand, Walk, Lounge, CrossLegged, Bench };

struct FPersonMotion
{
    EPose Pose = EPose::Stand;
    float Time = 0, Phase = 0;
    FRotator Look = FRotator::ZeroRotator;      // where the head turns, relative to the chest
    float Talk = 0;                             // how much the right hand joins in
    float Rate = 1;                             // stride against the walk loop
    UAnimSequence* Loop = nullptr;              // idle or walk, under the pose
};

UCLASS(Transient)
class UPersonAnim : public UAnimInstance
{
    GENERATED_BODY()
public:
    FPersonMotion Motion;
    UPROPERTY() TObjectPtr<UAnimSequence> Loop;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};

// The face rides on the body's neck and head and takes its expression from curves: a mood loop, blinks and a gaze.
struct FFaceMotion
{
    UAnimSequence* Mood = nullptr;
    float Weight = .5f, Time = 0, Phase = 0;
    FVector2f Gaze = FVector2f::ZeroVector;     // -1..1: the person's own left, and up
    float Snarl = 0, Jaw = 0;                   // the infected: a drawn lip and a mouth that never quite shuts. They do not blink.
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

// Walks its owner round a loop of corners at a steady pace, on the ground.
UCLASS()
class UStroll : public UActorComponent
{
    GENERATED_BODY()
public:
    UStroll() { PrimaryComponentTick.bCanEverTick = true; PrimaryComponentTick.TickGroup = TG_PrePhysics; }
    TArray<FVector> Corners;
    float Speed = 140;
    int32 Next = 0;
    virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function) override;
};

// Gives a person their full face and real hair when the player is near enough to see it.
enum class ECloseUp : uint8 { Living, Infected, Fur };

UCLASS()
class UCloseUp : public UActorComponent
{
    GENERATED_BODY()
public:
    UCloseUp() { PrimaryComponentTick.bCanEverTick = true; PrimaryComponentTick.TickInterval = .15f; }
    int32 Level = -1;
    ECloseUp Part = ECloseUp::Living;
    void Trim(float Far);                       // Smooth.cpp
    virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function) override;
};

// What somebody has on. The cut comes from Tools/people_wear.py; this is the colour and the pattern.
struct FWear
{
    FLinearColor Top = FLinearColor::White, Legs = FLinearColor::Black, Shoes = FLinearColor::Black;
    int32 Pattern = -1, Print = -1;             // -1: whatever suits the cut
};

struct FPersonSpec
{
    const TCHAR* Name;                          // a MetaHuman under /Game/MetaHumans/People/Build
    FVector Ground;
    float Yaw = 0;
    EPose Pose = EPose::Stand;
    FRotator Look = FRotator::ZeroRotator;
    FVector2f Gaze = FVector2f::ZeroVector;
    float Smile = .4f, Height = 1, Talk = 0;
    FWear Wear;
    TArray<FVector> Way;                        // corners of a walk; empty for those who stay put
};

namespace Hero
{
    // Returns null when that MetaHuman is not installed.
    AActor* Person(UWorld* World, const FPersonSpec& Who);
    void Students(UWorld* World);
    // -Portrait=<name> -Dist=<cm> -Side=<degrees>: the review camera stays on that person's face.
    void Portrait(UWorld* World);
    // Smooth.cpp: how far behind the graphics card is (0 to 2), and the governor that works it out.
    int32 Strain();
    void TickSmooth(float RealDt);
    // Cloth, pattern, print, buttons and pockets for one piece of a garment; the seed decides what is left open.
    bool IsTop(const FString& Cut);
    void Dress(class UMaterialInstanceDynamic* Cloth, const FString& Cut, const FLinearColor& Dye, int32 Seed, int32 Pattern = -1, int32 Print = -1);
}
