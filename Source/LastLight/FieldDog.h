#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "FieldDog.generated.h"

class AStudentCharacter;
class ACampusZombie;
class ACampusGameMode;
class ACampusPickup;
enum class EPickup : uint8;

UCLASS()
class LASTLIGHT_API AFieldDog : public ACharacter
{
    GENERATED_BODY()
public:
    AFieldDog();
    void Join(AStudentCharacter* Player, bool IsHusky);
    void TakePosition(float Seconds,float Dt);
    virtual void Tick(float Dt) override;
    bool IsHusky() const { return bHusky; }
    FString Report(ACampusGameMode* Rules, AStudentCharacter* Player) const;     // for -FightReel
    bool Fetch(ACampusGameMode* Rules, EPickup Kind);
    void CancelFetch();
    bool Fetching() const { return Supply.IsValid(); }
    FString Duty() const;
    float Recovery = 0;
    // Hold ground facing a threat in a fighting stance, growling (used by the trailer).
    void Confront(const FVector& At) { bConfront = true; ConfrontAt = At; }
    void StandDown() { bConfront = false; }
private:
    void BuildModel();
    void Animate(float Dt, const FVector& Look, float StageSpeed = -1.f);
    void Regroup(AStudentCharacter* Player);
    bool Clear(const FVector& From, const FVector& To, const AActor* Ignore) const;
    ACampusZombie* ChooseTarget(ACampusGameMode* Rules, AStudentCharacter* Player) const;
    bool bHusky = false, bPaddling = false;
    float Stride = 0, Lunge = 0, Blocked = 0, LookYaw = 0;
    TWeakObjectPtr<ACampusPickup> Supply;
    UPROPERTY() class UStaticMeshComponent* Cargo;
    float FetchTime = 0;
    bool bReturning = false;
    UPROPERTY() class UPoseableMeshComponent* Body;
    UPROPERTY() USceneComponent* MouthAnchor;
    TArray<FTransform> Rest, Pose;
    struct FLeg { int32 Upper, Knee, Hock, Paw; };
    FLeg Legs[4]{};
    int32 Torso, Neck, Skull, Mouth, Tail[3], Ears[2], Jaw = INDEX_NONE;
    float Gait = 0, MotionTime = 0, Attention = 0;
    // Behaviour that drives the posture (Mood, FieldDog.cpp): sit then lie at rest, sniff, alert at
    // infected, growl on the attack, pant after running, shake off after a swim.
    void Mood(float Dt, ACampusGameMode* Rules, AStudentCharacter* Player, ACampusZombie* Target, bool bResting);
    float LastYaw = 0, YawRate = 0, LastSpeed = 0, Brake = 0;
    float RestTime = 0, Sit = 0, Lie = 0, Sniff = 0, SniffTime = 0, SniffTimer = 6, Alert = 0, Growl = 0;
    float Shake = 0, Exertion = 0, Wetness = 0;
    float BarkCooldown = 0, GrowlCooldown = 0, PantCooldown = 0;
    bool bWasPaddling = false, bAlerted = false, bConfront = false;
    FVector ConfrontAt = FVector::ZeroVector;
    float Crouch = 0;
    UPROPERTY() class UMaterialInstanceDynamic* Coat = nullptr;
};
