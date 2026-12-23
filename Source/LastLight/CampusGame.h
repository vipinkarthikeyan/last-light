#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "CampusGame.generated.h"

class UAnimSequence;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UPrimitiveComponent;

enum class EWeapon : uint8 { Crowbar, Bat, Machete, Axe, Pistol, Rifle, Count };
enum class EPickup : uint8 { Health, Ammo, Weapon };
enum class ERun : uint8 { Story, Waves, Explore };
enum class EStrain : uint8 { Drifter, Stalker, Screamer, Brute, Sleeper, Hunter };
enum class EZombieKind : uint8 { Walker, Runner, Crawler };

class USkeletalMeshComponent;

struct FWeaponSpec
{
    const TCHAR* Name;
    const TCHAR* Prop;      // world pickup mesh: /Game/Props/<Prop>/SM_<Prop>, or a full object path
    float Damage;
    float Cooldown;
    float Reach;
    bool bRanged;
    bool bFlipGrip;         // melee: handle sits at the +end of the mesh's long axis
    int32 ClipSize;         // firearms only
    bool bAuto;             // hold to fire
};
const FWeaponSpec& WeaponSpec(EWeapon Weapon);

DECLARE_DELEGATE_OneParam(FWeaponSlotDelegate, int32);

// The campaign in playing order. Chapters are compared by position, so keep them in sequence.
enum EChapter : int32 { ChDock, ChPower, ChRoomFour, ChLab, ChNine, ChBridge, ChPad, ChDome, ChCount };
struct FChapterInfo
{
    FVector At;
    float Reach, Day, Storm, Windows;      // task radius; daylight, storm and lit windows, 0 to 1
    const TCHAR* Order;
    const TCHAR* Prompt;
};

UCLASS()
class LASTLIGHT_API AStudentCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    AStudentCharacter();
    virtual void BeginPlay() override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void Tick(float DeltaSeconds) override;
    void Hurt(float Amount);
    bool CanAct() const;
    void Give(EWeapon Weapon);
    void Equip(EWeapon Weapon);
    void ResetLoadout();
    void StartReload();
    void Attack();
    bool HandsFree() const;                     // Day One: nothing to fight with, and nothing to carry
    void Shove();
    void ThrowFlare();
    void WeatherChange();
    void Campaign();
    void Survival();
    void Roam();
    void Travel();
    void ToggleHUD();
    // Weight: footfall, breath, landing, lean and a torch that trails the eye (PlayerFeel.cpp).
    void TickFeel(float Dt);
    float TorchPower = 1.f, Fallen = 0.f, Dip = 0.f, Roll = 0.f, HeartTimer = 0.f;
    FRotator TorchAim = FRotator::ZeroRotator;
    UPROPERTY() UPointLightComponent* Fill = nullptr;
    UPROPERTY() UPointLightComponent* Bounce = nullptr;
    void CallDogs();
    void FetchKit();
    void FetchAmmo();
    void Fetch(EPickup Kind);
    void Inventory();
    void Treat();
    void Craft();
    void BuildCover();
    void Leave();
    bool bPack=false, bCleanView=false, bSprint=false, bWinded=false;
    float Energy=100, Infection=0, Held=0;
    // Swimming in the Charles (Swimming.cpp): float on the shared waves, climb out at a ledge.
    void TickWater(float Dt);
    bool TryClimbOut(bool bForce);
    bool bSwimming = false;
    float StrokeTimer = 0, Climb = 0;
    FVector ClimbFrom = FVector::ZeroVector, ClimbTo = FVector::ZeroVector;
    int32 Kits=0, Scrap=0;
    float ShoveCooldown = 0;
    float ShoveTime = 0;
    float DeathAge = 0;                         // seconds since the last breath; drives the fall to the ground
    bool bTorchOffered = false;
    float KickSide = 0, DeathTurn = 0;
    float TorchReach = 900;                     // smoothed distance to what the torch is on
    float TorchBody = 0;     // how far the lamp has been eased for a body standing in it
    FRotator DeathView = FRotator::ZeroRotator;
    int32 Flares = 2;

    float Health = 100.f;
    float AttackCooldown = 0.f;
    float DamageFeedback = 0.f;
    float HitFeedback = 0.f;
    float Recoil = 0.f;
    bool bInteracting = false;
    bool bGodMode = false;
    bool bTrigger = false;
    bool bAiming = false;
    int32 Ammo = 0;            // shared reserve rounds
    int32 Clip = 0;            // rounds in the current firearm (mirrors Clips[Current])
    int32 Clips[int32(EWeapon::Count)] = {};
    float Reloading = 0.f;
    float TracerTime = 0.f;
    static constexpr float TracerLife = .08f;
    FVector TracerFrom = FVector::ZeroVector, TracerTo = FVector::ZeroVector;
    int32 Kills = 0;
    EWeapon Current = EWeapon::Crowbar;
    bool Owned[int32(EWeapon::Count)] = {};

    UPROPERTY() UCameraComponent* Camera;
    UPROPERTY() USpotLightComponent* Flashlight;
    UPROPERTY() class UPoseableMeshComponent* Posed;   // the same arms, posed by hand for melee
    UPROPERTY() USkeletalMeshComponent* Arms;     // first-person mannequin arms (UE5 template)
    UPROPERTY() USkeletalMeshComponent* Gun;      // template pistol / rifle
    FVector ArmsNudge = FVector::ZeroVector;     // extra camera-space offset for the arms (trailer framing)
    UPROPERTY() UStaticMeshComponent* Weapon;     // melee weapon held in the hand
    UPROPERTY() UPointLightComponent* Muzzle;
    UPROPERTY() UStaticMeshComponent* Tracer;
    UPROPERTY() UStaticMeshComponent* Flash;
private:
    void Forward(float Value);
    void Right(float Value);
    void Turn(float Value);
    void Look(float Value);
    void ToggleLight();
    void SprintOn();
    void SprintOff();
    void InteractOn();
    void InteractOff();
    void Restart();
    void JumpOn();
    void JumpOff();
    void SkipCine();
    void TriggerOn();
    void TriggerOff();
    void AimOn();
    void AimOff();
    void Slot(int32 Index);
    void NextWeapon();
    void PrevWeapon();
    void Cycle(int32 Step);
    void PlayArms(UAnimSequence* Anim, bool bLoop, float Rate = 1.f);
    UAnimSequence* IdleClip() const;
    void MeasureSights();
    UPROPERTY() UAnimSequence* PistolIdle;
    UPROPERTY() UAnimSequence* PistolFire;
    UPROPERTY() UAnimSequence* PistolReload;
    UPROPERTY() UAnimSequence* PistolEquip;
    UPROPERTY() UAnimSequence* RifleIdle;
    UPROPERTY() UAnimSequence* RifleFire;
    UPROPERTY() UAnimSequence* RifleReload;
    UPROPERTY() UAnimSequence* RifleEquip;
    UPROPERTY() UAnimSequence* Swings[3];
    FName HandSocket = NAME_None;
    float ArmsTimeLeft = 0.f;
    int32 ArmsWarm = 0;
    bool bArmsPlaced = false;
    FVector ArmsBase = FVector::ZeroVector;
    FQuat SightTurn = FQuat::Identity;       // turns the ready pose so the barrel looks straight down the view
    FVector SightRear = FVector::ZeroVector; // back end of the sight line, in arms space
    float AimAlpha = 0.f;
    float BobTime = 0.f;
    FVector2D Sway = FVector2D::ZeroVector;
    int32 SwingIndex = 0;
    float SwingAge = 9.f;                       // seconds into the current melee swing
    bool bSwingLanded = true;
    void GripWeapon();                          // seats the melee weapon in the closed fist
    void TickSwing(float Dt);
    void MeleeHit();
    void PoseArms(const FVector& Move, const FQuat& Turn);
    void ReachArm(const TCHAR* Side, const FTransform& Goal, const FVector* Shoulder);
    void PoseGunArms();
    void WalkStory(class ACampusGameMode* Rules, class APlayerController* Pad, float Dt);   // -StoryReel
    void TickReel(float Dt);                    // -FightReel (PlayReel.cpp)
};

UCLASS()
class LASTLIGHT_API ACampusZombie : public ACharacter
{
    GENERATED_BODY()
public:
    ACampusZombie();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    void Setup(EZombieKind InKind, int32 Wave, FRandomStream& Rand);
    // Hit at a world point. bHeavy: axe/bat-class blow. bHead: head shot. bBlade: can sever.
    void TakeHit(float Damage, const FVector& From, const FVector& Point, bool bHeavy, bool bHead, bool bBlade);
    bool IsAlive() const { return State != EState::Dying; }
    void RecoilFrom(const FVector& Direction, float Duration, float Force);
    void Alert(bool bShriek = true);
    void MakeFeeder(const FVector& Victim);       // crouched over a body, unaware until disturbed
    void MakeLurker();                            // stands swaying, unaware until it sees the player
    void MarkWound(const FVector& Point, float Size);   // torn skin where a blow landed
    int32 Wounds = 0;
    void MakeCorpse(FRandomStream& Rand);         // a victim lying in the snow
    FVector HeadLocation() const;
    void BeginSink();
    bool TickFeast(float Dt, AStudentCharacter* Player);     // the player is down
    void StopMoving();
    bool IsEmerging() const { return State == EState::Emerging; }                             // corpse sinks out of sight, then is removed
    // Physics-driven hit reactions (HitReact.cpp): the upper body takes the impulse at the
    // impact point while motors pull it back to the animated pose.
    void PhysicalHit(const FVector& Point, const FVector& Dir, float Kick, float Length);
    void GoDown(const FVector& Dir);              // legs shot out: collapses and keeps crawling
    void Blast(const FVector& Fling);             // caught in an explosion: thrown, scorched, dead (Blast.cpp)
    // Individual looks (Variety.cpp): build, skin tone, hair, clothing colours and accessories.
    void Dress(FRandomStream& Rand);
    bool bFemale = false;
    float Cadence = 1.f;           // per-infected cadence, so a crowd never walks in step
    void TickReact(float Dt);
    void UseRagdollBodies();
    UPROPERTY() class UPhysicalAnimationComponent* Physical = nullptr;
    float React = 0.f, ReactLength = .5f;
    // Day One: somebody in particular, in what they had on, newly turned (Turned.cpp).
    FName Likeness;
    FLinearColor OwnTop = FLinearColor::White, OwnLegs = FLinearColor::Black, OwnShoes = FLinearColor::Black;
    int32 OwnPattern = -1, OwnPrint = -1;
    bool bDowned = false;
    float DeadTime = 0.f;
    bool bSinking = false;
    bool bInWater = false;
    void TickFloat(float Dt);                     // buoyancy and drag on a ragdoll in the river

    EStrain Strain=EStrain::Drifter;
    float CallCooldown=0, VaultCooldown=0;
    bool bLimp=false;
    EZombieKind Kind = EZombieKind::Walker;
    float Health = 3.f;
    float Speed = 180.f;
    float Bite = 12.f;
    float Blood = 0.f;
    bool bAware = true;
    TArray<FVector> Way;            // corners to walk round before going straight for the player
    bool bFeeder = false;
    bool bFaithful = false;       // turned to the light, deaf to everything but noise (Memories.cpp)
    bool bWatcher = false;        // stands and stares; never attacks unless approached (Story.cpp)
    bool bCorpse = false;

    UPROPERTY() UAnimSequence* Idle;
    UPROPERTY() UAnimSequence* Walk;
    UPROPERTY() UAnimSequence* Run;
    UPROPERTY() UAnimSequence* Crawl;
    UPROPERTY() UAnimSequence* CrawlRun;
    UPROPERTY() UAnimSequence* Swipe;
    UPROPERTY() UAnimSequence* Chomp;
    UPROPERTY() UAnimSequence* Scream;
    UPROPERTY() UAnimSequence* Death;
    UPROPERTY() UAnimSequence* Death2;
    UPROPERTY() UMaterialInstanceDynamic* Skin;
    // Who this was (Turned.cpp): a MetaHuman worn over the driver mesh above, which keeps the animation, hits and ragdoll.
    void Turn(int32 Seed);
    void TickTurned();
    virtual void Destroyed() override;
    bool HasFace() const { return Host != nullptr; }
    bool Seen(float Seconds) const;               // on screen lately, whichever body is drawn
private:
    UPROPERTY() AActor* Host = nullptr;
    UPROPERTY() USkeletalMeshComponent* HostBody = nullptr;
    UPROPERTY() USkeletalMeshComponent* HostFace = nullptr;
    UPROPERTY() TArray<UMaterialInstanceDynamic*> HostLooks;
    void WoundTurned(const FVector& Point, float Size, int32 Slot);
    bool bTurnTried = false;
    enum class EState : uint8 { Emerging, Chasing, Attacking, Dying };
    void Play(UAnimSequence* Anim, bool bLoop, float Rate = 1.f);
    void SetRate(float Rate);
    void UpdatePose(float Dt, const FVector& Direction);
    float BreathTimer = 0;
    float StepDistance = 0;
    float DistractImmunity = 0;
    UPROPERTY() class USphereComponent* Skull;
    UPROPERTY() UAnimSequence* NeckBite;
    float StaggerLength = 0;
    float StaggerSide = 0;
    float PhaseOffset = 0;
    float StrikeTime = 0;
    float Pace = 1;
    float Jaw = 0;
    float AlertDelay = 0;
    float StuckTime = 0;
    float TurnSide = 1;
    void StartChasing();
    void Die(const FVector& Fling, bool bSever);
    FName FindBone(const TCHAR* Token, const TCHAR* Avoid = nullptr) const;
    UPROPERTY() UAnimSequence* Moving;
    float MoveRate = 1.f;
    EState State = EState::Emerging;
    float StateTime = 0.f;
    float StateLength = 0.f;
    bool bStruck = false;
    float Stagger = 0.f;          // reeling from a blow
    float JerkTimer = 2.f;
    float JerkTime = 0.f;         // spasm in progress
    float Lunge = 0.f;            // lunge burst in progress
    float LungeCooldown = 0.f;
    float AwareTimer = 0.f;       // lurkers give up waiting eventually

    FVector FeedAt = FVector::ZeroVector;
    UPROPERTY() UAnimSequence* Playing;
};

// A blood droplet in flight (or a snow puff): simple ballistic particle, drawn as an instanced sphere.
struct FDroplet
{
    FVector P, V;
    float Size;
    bool bSnow;
    bool bEmber = false;
};

UCLASS()
class LASTLIGHT_API ACampusPickup : public AActor
{
    GENERATED_BODY()
public:
    ACampusPickup();
    virtual void Tick(float DeltaSeconds) override;
    void Setup(EPickup InKind, EWeapon InWeapon, float RespawnSeconds);
    void Consume();
    bool bReserved = false;
    EPickup Kind = EPickup::Health;
    EWeapon WeaponKind = EWeapon::Crowbar;
    float Respawn = 0.f;     // 0 = single use
    float Hidden = 0.f;
    UPROPERTY() UStaticMeshComponent* Mesh;
    UPROPERTY() UPointLightComponent* Glint;
};

UCLASS()
class LASTLIGHT_API ACampusGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACampusGameMode();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    void ResetRound();
    ERun Run=ERun::Story;
    int32 Stage=0, Stop=0;
    bool bSaved=false;
    float Hold=0, Rescue=0, EscapeTime=0, Flyout=0;
    FVector Guide(const FVector& P) const;
    const TCHAR* Task() const;
    static const FChapterInfo& Chapter(int32 Index);
    bool AtTask(const FVector& P) const;
    FVector TaskAt() const;                     // the lab has three tapes; everywhere else has one thing to do
    const TCHAR* TaskPrompt() const;
    void Recall(int32 Finished);                // "the story so far", after a chapter and after a death
    void SpringNine();
    int32 Tape = 0;
    float RecapTime = 0, NineTrap = 0;
    FString Recap;
    void Advance(AStudentCharacter* Player, bool Skip=false);
    void ChangeMode(ERun Next);
    void BeginStory(AStudentCharacter* Player);
    void SwitchGrid(bool Powered);
    void StoryTick(float Dt,AStudentCharacter* Player);
    void VerifyStory(AStudentCharacter* Player);
    void PoseAircraft(float Approach, float Departure = 0);
    void SpawnHelicopter();
    void FlyHelicopter(const FVector& At, const FRotator& Attitude);
    void CallPack(const FVector& At);
    // Story.cpp: voices, chapter lighting, sets, dread and the last stand at the Dome.
    void Say(FName Clip, float Delay = 0) { SayBy(Clip, NAME_None, Delay); }
    void SayBy(FName Clip, FName Who, float Delay = 0);      // spoken by somebody who is there, or over the radio by nobody
    // DayOne.cpp: the last good day, and how it ended.
    enum class EDay : uint8 { Off, Waiting, Walk, Run, Shut };
    EDay Day = EDay::Off;
    float Black = 0;                     // the screen, 0 clear .. 1 black
    void Travel(bool bDay, ERun Next);   // the day and the night are two different worlds
    void BeginDay(AStudentCharacter* Player);
    void BeginRun(AStudentCharacter* Player, bool bAgain);
    void TickDay(float Dt, AStudentCharacter* Player);
    void DayEvent(uint8 Event);
    void PlaceDayPeople();
    void OpenLab();          // seven minutes past two, the night before
    void DayMorning();       // and everybody back in the sun
    bool bLab = false;
    void OpenDay();
    void BuildOffice();
    void Flee(FName Who, float Wait);
    FVector DayGuide(const FVector& P) const;
    const TCHAR* DayTask() const;
    AActor* Somebody(FName Name) const;
    TMap<FName, TWeakObjectPtr<AActor>> DayPeople;
    TMap<FName, FTransform> DayHomes;
    UPROPERTY() TArray<AActor*> DayProps;
    UPROPERTY() AActor* Office = nullptr;
    UPROPERTY() class UAnimSequence* Fear = nullptr;
    FVector OfficeDoor = FVector::ZeroVector;
    UPROPERTY() class UAudioComponent* ParkBed = nullptr;
    UPROPERTY() class UAudioComponent* ChatterBed = nullptr;
    UPROPERTY() class UAudioComponent* PanicBed = nullptr;
    float DayAge = 0, BiteAt = 0;
    int32 DayMask = 0, HuntMask = 0;
    static constexpr uint8 DayBusEvent = 107;
    // Memories.cpp: Walter's last night, the bus that was never coming, first light, and four ways to end.
    enum class EMem : uint8 { Off, LastNight, Bus, First };
    EMem Mem = EMem::Off;
    bool bRemembered = false, bDogsSent = false, bOneTurned = false, bWarned = false;
    int32 MemStep = 0;
    float MemAge = 0, MemAir = 0, MemFlight = 0, WakeTimer = 0, EndClock = 0, MemHealth = 100, MemSick = 0;
    FTransform MemBack;
    FVector BusStop = FVector::ZeroVector, DeskAt = FVector::ZeroVector, MicAt = FVector::ZeroVector;
    UPROPERTY() AActor* Desk = nullptr;
    UPROPERTY() TArray<AActor*> Lanterns;
    UPROPERTY() TArray<AActor*> Crossing;
    FString Ending;
    void TravelOn(const TCHAR* Where);
    void TakeCarried(AStudentCharacter* Player);
    const TCHAR* DayName() const;
    void GatherFaithful(int32 Count, float FromX, float ToX);
    ACampusZombie* Vigil(const FVector& Ground, float Askew, FName Likeness);
    void WakeFaithful(ACampusZombie* Z, bool bShriek);
    ACampusZombie* NearestFaithful(const FVector& P, float Within) const;
    void BeginLastNight(AStudentCharacter* Player);
    void OpenBus();
    void BeginFirst(AStudentCharacter* Player);
    void BuildDesk();
    void CrossLight();
    FVector MemGuide(const FVector& P) const;
    bool AtMemory(const FVector& P) const;
    bool AtMicrophone(const FVector& P) const;
    bool MemStill() const { return Mem == EMem::Bus && MemStep < 2; }       // he is in the queue, and does not leave it
    bool MemSafe() const { return Mem == EMem::LastNight || Mem == EMem::Bus; }   // it has already happened; nobody dies of it now
    const TCHAR* MemOrder() const;
    const TCHAR* MemPrompt() const;
    void TickMemory(float Dt, AStudentCharacter* Player);
    void MemEvent(uint8 Event);
    void TickEnding(float Dt, float U);
    bool bTravelling = false;
    void Score(FName Clip, float Gain = 1);
    void StopVoices();
    void TickVoices(float RealDt);
    void SetMood();
    void BuildStorySet();
    void BuildFloods();
    void StoryBeats(const FVector& P);
    void SpringDock();
    void SpringLab();
    void TickLabTrap(float Dt);
    void BeginDome(AStudentCharacter* Player);
    void TickDome(float Dt, AStudentCharacter* Player);
    void PowerDome(float P);
    float Grid = 0;                 // how much of the campus the Dome's generator has brought back
    void TickPressure(float Dt, AStudentCharacter* Player);
    void TickDread(float Dt, AStudentCharacter* Player);
    static constexpr float SpoolTime = 75.f;
    float FloodGain = 45.f;
    FString SubSpeaker, SubText;
    // Where the campaign picks up after a death: the start of the chapter, with what was carried into it.
    struct FChapter
    {
        int32 Stage = 0, Ammo = 0, Kits = 0, Scrap = 0, Flares = 0, Kills = 0;
        bool bSaved = false, bRemembered = false, Owned[int32(EWeapon::Count)] = {};
        int32 Clips[int32(EWeapon::Count)] = {};
        FVector At = FVector::ZeroVector;
        float Yaw = 0;
        EWeapon Weapon = EWeapon::Crowbar;
    } Saved;
    bool bResume = false;
    void SaveChapter(const AStudentCharacter* Player);
    void ResumeChapter(AStudentCharacter* Player);
    static constexpr float StallTime = 1.8f;
    static constexpr float StallAt = 36.f;
    float StallAge = 0, Stall = -1;                    // engine dead mid-stand: seconds E has been held to restart it, or -1
    void CutVoice();                     // whatever is being said stops; a scare never waits its turn
    float Spool = 0, StageAge = 0;       // seconds until the Dome is lit; seconds in this chapter
    struct FVoiceCue { FName Clip; float Wait; FName Who; };
    TArray<FVoiceCue> Voices;
    FName VoiceNow, VoiceWho;
    float VoiceTime = 0, VoiceLength = 0, LabTrap = 0, Pressure = 0, Relief = 0, Calm = 0, LastHealth = 100;
    float DreadTimer = 14, TorchFail = 0, WatcherSeen = 0;
    int32 BeatMask = 0, DreadStep = 0, PackLeft = 0;
    bool bTorchFace = false;
    TWeakObjectPtr<ACampusZombie> Watcher;
    UPROPERTY() class UAudioComponent* VoiceOut = nullptr;
    UPROPERTY() UAudioComponent* EngineLoop = nullptr;
    UPROPERTY() TArray<AActor*> StorySet;
    UPROPERTY() TArray<USpotLightComponent*> Floods;
    UPROPERTY() USpotLightComponent* Wash = nullptr;        // what the lit Dome throws back over the lawn, for the last chapters
    TArray<float> FloodPower;
    UPROPERTY() TArray<AActor*> Crew;
    UPROPERTY() AActor* Aircraft;
    UPROPERTY() AActor* Blades;
    UPROPERTY() TArray<AActor*> DockSupplies;
    UPROPERTY() class UMeshComponent* TailRotor;
    UPROPERTY() UMaterialInstanceDynamic* Beacon;
    UPROPERTY() TArray<AActor*> Cover;
    UPROPERTY() TArray<class USkeletalMesh*> Variants;
    UPROPERTY() class UPhysicsAsset* RagdollAsset = nullptr;
    UPROPERTY() class ACharlesWeather* Weather;
    int32 Alive(bool bIncludeFeeders = false) const;
    int32 Remaining() const { return Alive() + ToSpawn; }
    void Announce(const FString& Text, float Seconds = 3.f);
    void Notify(const FString& Text);
    void ZombieKilled(ACampusZombie* Zombie);
    bool Frozen() const;
    // Gore and impact feedback.
    void Spray(const FVector& At, const FVector& Dir, int32 Count, float Speed, bool bSnow = false);
    void Splat(const FVector& At, const FVector& Normal, float Size, float Wet = 1.f);
    void Splash(const FVector& At, float Strength);
    void Pool(const FVector& At, float Size);
    void Fountain(USkeletalMeshComponent* Mesh, FName Bone, float Seconds);
    void HitStop(float Seconds);
    // Explosions (Blast.cpp): a fireball that throws and kills the infected in Radius.
    void Explode(const FVector& At, float Radius = 720.f, float Scale = 1.f);
    AActor* SpawnFuelDrum(const FVector& At, float Yaw = 0.f);
    void DetonateDrum(UPrimitiveComponent* Drum);
    void PlaceFuelDrums();
    void PlaceFlares();
    void PlaceWrecks();   // abandoned and burnt-out traffic (Wrecks.cpp)
    // Grounding.cpp: drop floating Megascans/Poly Haven/wreck props onto the surface beneath (once, after the
    // world is built); -AuditGrounding logs before/after to Saved/Logs/Grounding.txt and exits.
    int32 SettleProps(bool bApply, TArray<FString>& Report, const TCHAR* Label);
    void TickGrounding();
    bool bPropsSettled = false;
    // One photoscanned wreck (0 Coupe, 1 Crushed, 2 Shell, 3 Saloon), Char 0..1 blackens it; for staged shots.
    AActor* SpawnWreck(const FVector& At, float Yaw, int32 Model, float Char = 0.f);
    UPROPERTY() TArray<AActor*> FuelDrums;
    void Sound(FName Name, const FVector& At, float Gain = 1, float Pitch = 1);
    // Trailer renders log every sound with its engine frame, so the mix can place real recordings on the exact frame.
    void TrailerEvent(FName Name, const FVector& At, float Gain = 1, float Pitch = 1);
    void AlertNear(const FVector& At, float Radius);
    void LaunchFlare(const FVector& Origin, const FVector& Aim);
    float FlareTime = 0;
    FVector FlareAt = FVector::ZeroVector;
    bool bLanded = false;

    enum class EPhase : uint8 { Intermission, Fighting, Barricade, Won };
    static constexpr int32 FinalWave = 6;
    EPhase Phase = EPhase::Intermission;
    int32 Wave = 0;
    int32 ToSpawn = 0;
    float PhaseTimer = 0.f;
    float SpawnTimer = 0.f;
    FVector Entrance = FVector(2600, 0, 100);
    float Barricade = 0.f;
    float Elapsed = 0.f;
    float PlayTime = 0.f;
    bool bWon = false;
    bool bCapture = false;   // -HeroShot: deterministic beauty capture
    bool bCaptureLive = false;
    FString Banner;
    float BannerTime = 0.f;
    FString Toast;
    float ToastTime = 0.f;
    UPROPERTY() TArray<ACampusZombie*> Zombies;
    UPROPERTY() TArray<class AFieldDog*> Dogs;
    bool bHeel = false;
    UPROPERTY() TArray<ACampusPickup*> Pickups;
    UPROPERTY() UInstancedStaticMeshComponent* Snow;     // drifting leaves
    UPROPERTY() TArray<UPointLightComponent*> FlickerLights;
    TArray<float> FlickerBase;
    UPROPERTY() UMaterialInstanceDynamic* LobbyGlow;
    UPROPERTY() UMaterialInstanceDynamic* WindowGlow;
    UPROPERTY() TArray<UMaterialInstanceDynamic*> Glazing;
    UPROPERTY() TArray<class UPointLightComponent*> LobbyLights;
    float CityDark = -1.f;

    enum class ECine : uint8 { None, WaveStart, WaveClear, Victory, Prologue, Power, Inbound, Departure, Light, DayOpen, DayTalk, DayCards, MemOpen, MemClose, EndStay, EndGo };
    bool InCinematic() const { return Cine != ECine::None; }
    // Cinematics pause the fight: everyone but the staged cast holds still, nobody may start an
    // attack, and a short grace follows the cut back to gameplay.
    bool HoldsForCinematic(const class ACampusZombie* Z) const { return InCinematic() && !CineCast.Contains(const_cast<class ACampusZombie*>(Z)); }
    bool AttacksAllowed() const { return !InCinematic() && CineGrace <= 0.f; }
    float CineGrace = 0.f;
    bool bLowGore = false;   // -LowGore / trailer: no severing, a fraction of the blood
    TWeakObjectPtr<class ACampusZombie> CineWatcher;
    FVector CineWatchFrom = FVector::ZeroVector;
    static int32 WaveSize(int32 W) { return 6 + 3 * W; }                       // 9 .. 24 infected
    static int32 WaveLimit(int32 W) { return FMath::Min(4 + 2 * W, 14); }      // 6 .. 14 alive at once
    bool ShowingDogs() const { return CineShots.IsValidIndex(CineShot) && CineShots[CineShot].bDogs; }
    void SkipCinematic();
    float CineBars = 0.f;          // letterbox amount, 0..1 (eases in and out)
    FString CineTitle, CineSubtitle;
    float CineTitleAlpha = 0.f;
    UPROPERTY() ACampusZombie* LastKilled = nullptr;
private:
    struct FCineShot
    {
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector;   // camera path (eased)
        FVector LookFrom = FVector::ZeroVector, LookTo = FVector::ZeroVector;   // aim point when no actor is tracked
        TWeakObjectPtr<AActor> Track;          // aim at (and focus on) this actor
        FVector TrackOffset = FVector::ZeroVector;
        FVector Arc = FVector::ZeroVector;    // midpoint displacement from a straight dolly
        FVector NearFocus = FVector::ZeroVector;
        bool bPullFocus = false;
        bool bDogs = false;
        float Fill = 0;                        // candelas of soft light carried beside the lens
        int32 TrackCast = -1;                  // >= 0: track the Nth zombie staged in this sequence
        bool bOrbit = false;                   // circle Track / LookFrom instead of following From -> To
        float Radius = 0, Height = 0, AngleFrom = 0, AngleTo = 0;
        float FovFrom = 60, FovTo = 60, Duration = 3, Dilation = 1, FStop = 4, Shake = .35f;
        FString Title, Subtitle;
        FName Clip, Speaker;                   // a line that starts with the shot
        float FadeIn = 0, FadeOut = 0;
        bool bBlack = false;
        float Stops = 0;                       // darker or lighter than the world would have it
        uint8 Event = 0;                       // staging performed when the shot begins
    };
    ECine Cine = ECine::None;
    TArray<FCineShot> CineShots;
    int32 CineShot = -1;
    float CineTime = 0.f;
    bool bGridPending = false;
    bool bCineFrozen = false;      // review captures hold a shot at its midpoint
    UPROPERTY() class ACameraActor* CineCamera;
    UPROPERTY() UPointLightComponent* DogFill;
    UPROPERTY() TArray<ACampusZombie*> CineCast;   // zombies staged for the current sequence
    int32 WaveKillBase = 0;
    float WaveClock = 0.f;
    int32 CineCheck = 0;
    float CineCheckTime = 0.f;
    void PlayCinematic(ECine Type);
    void BuildStoryShots(ECine Type);
    void BuildDayShots(ECine Type);
    void DayCineOver(ECine Was);
    void BuildMemShots(ECine Type);
    void MemCineOver(ECine Was);
    void BuildWaveStart(TArray<FCineShot>& Shots, const FVector& P);
    void BuildWaveClear(TArray<FCineShot>& Shots, const FVector& P, int32 Kills, float Seconds);
    void BeginShot(int32 Index);
    void TickCinematic(float RealDt);
    void EndCinematic(bool bRestoreView);
    void StageEvent(uint8 Event, const FVector& P);
    void VerifyCinematics(float RealDt);
    UPROPERTY() TMap<FName, class USoundWave*> Effects;
    UPROPERTY() TArray<USoundWave*> Takes;
    struct FTakeRange { int32 Start, Count, Next; };
    TMap<FName, FTakeRange> TakeRanges;
    UPROPERTY() class USoundAttenuation* Falloff;
    UPROPERTY() USoundAttenuation* BlastFalloff;
    void BuildCampus();
    void StartWave();
    bool CanSpawnInfected() const;
    void SpawnZombie(const FVector& At, EZombieKind Kind, EStrain Strain=EStrain::Drifter);
    bool FindSpawnPoint(FVector& Out);
    void PlacePickups();
    void PlaceVictims();
    void TickCapture(float Dt);
    void VerifyInfected(AStudentCharacter* Player);
    void VerifyDogs(AStudentCharacter* Player);
    void VerifyRagdoll(AStudentCharacter* Player);
    void VerifyWater(AStudentCharacter* Player);
    TWeakObjectPtr<ACampusZombie> Reactor;
    FVector ReactBase = FVector::ZeroVector;
    float ReactSpan = 0, ReactPeak = 0, ReactAt = 0;
    bool bShotStruck = false;
    int32 SplashShots = 0;
    UPROPERTY() class ACameraActor* DogShotCamera = nullptr;
    // -Trailer (Trailer.cpp): renders the trailer's game footage as a PNG sequence.
    void TickTrailer(float RealDt);
    UPROPERTY() class ACameraActor* TrailerCamera = nullptr;
    TArray<TWeakObjectPtr<class ACampusZombie>> TrailerCast;
    int32 TrailerShot = 0, TrailerFrame = 0, TrailerShotFirst = 0;
    float TrailerClock = 0.f;
    bool bTrailerStruck = false;
    FString TrailerEvents;
    UPROPERTY() AActor* TrailerBlastDrum = nullptr;
    TArray<TWeakObjectPtr<AActor>> TrailerProps;     // staged for one shot of the -Film cut
    bool bTrailerRoomDark = false;
    bool bTrailerBlackout = false;                   // film night shots: every window in campus and city dark
    float TrailerWindowScale = 1.f;                  // film: windows and the lobby, 1 normal .. 0 dark
    TArray<float> TrailerLampScale;                  // film: per failing-lamp scale (FlickerLights order)
    bool bTrailerDomeLit = false;
    float TrailerDockZ = -120.f;
    int32 TrailerBeat = 0;                           // film: next scripted beat in the current shot
    int32 TrailerBody = -2;                          // film: force the next spawn's body (-1 default .. Variants), -2 random
    FString TrailerCue;
public:
    class UPhysicsAsset* RagdollFor(class USkeletalMeshComponent* Mesh);
    void TrimCorpses();
private:
    int32 CheckStep = 0;
    bool bCheckPassed = true;
    void TickBlood(float Dt);
    void TickFlare(float Dt);
    FVector FlareVelocity = FVector::ZeroVector;
    UPROPERTY() AActor* Flare;
    UPROPERTY() UPointLightComponent* FlareLight;
    FRandomStream Rand;
    TArray<FDroplet> Droplets;
    struct FFountainJet { TWeakObjectPtr<USkeletalMeshComponent> Mesh; FName Bone; float Time; };
    TArray<FFountainJet> Jets;
    struct FPoolGrowth { TWeakObjectPtr<class UDecalComponent> Decal; float T; FVector Full; };
    TArray<FPoolGrowth> Pools;
    TArray<TWeakObjectPtr<class UDecalComponent>> Decals;
    double HitStopUntil = 0;
    UPROPERTY() UInstancedStaticMeshComponent* BloodDrops;
    UPROPERTY() UInstancedStaticMeshComponent* SnowPuffs;
    UPROPERTY() UInstancedStaticMeshComponent* Embers;
    UPROPERTY() UMaterialInterface* DecalMaterial;
    UPROPERTY() TArray<UMaterialInterface*> MegaBlood;   // scanned blood stains for pools
    UPROPERTY() UPrimitiveComponent* Luggage;
    int32 PhysicsCheckPhase = 0;
    FVector RestPosition;
    float ShotSettle = 0.f;
    int32 ShotPhase = 0;
    float CombatTimer = 0.f;
    FString ShotPath;
    UPROPERTY() TArray<AActor*> BarricadeActors;
};

UCLASS()
class LASTLIGHT_API ACampusHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    // Condensed titling face for labels and titles; Roboto for speech and running text.
    void Label(const FString& Text, float X, float Y, FLinearColor Color, float Scale, bool bCenter = false, bool bSpeech = false);
    FVector2D Measure(const FString& Text, float Scale, bool bSpeech = false) const;
};
