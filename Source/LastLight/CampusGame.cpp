#include "CampusGame.h"
#include "FieldDog.h"
#include "FieldAudio.h"
#include "InfectedAnim.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "HeroScene.h"
#include "People.h"
#include "CharlesWeather.h"
#include "CharlesWaves.h"
#include "AIController.h"
#include "ProceduralMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "ContentStreaming.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ShaderCompiler.h"
#include "RenderTimer.h"
#include "Bake.h"
#include "DynamicRHI.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FWeaponSpec GWeapons[] = {
        {TEXT("CROWBAR"),        TEXT("crowbar_01"),     1.0f, .55f, 215.f,  false, false, 0, false},
        {TEXT("BASEBALL BAT"),   TEXT("baseball_bat"),   1.6f, .72f, 235.f,  false, false, 0, false},
        {TEXT("MACHETE"),        TEXT("machete"),        1.5f, .42f, 205.f,  false, false, 0, false},
        {TEXT("FIRE AXE"),       TEXT("wooden_axe"),     3.2f, 1.0f, 225.f,  false, false, 0, false},
        {TEXT("SERVICE PISTOL"), TEXT("service_pistol"), 2.0f, .22f, 6000.f, true,  false, 12, false},
        {TEXT("CARBINE"),        TEXT("/Game/Weapons/Rifle/Meshes/SM_Rifle.SM_Rifle"), 1.6f, .095f, 8000.f, true, false, 30, true},
    };

    void Tint(UStaticMeshComponent* Mesh, FLinearColor Color)
    {
        if (UMaterialInstanceDynamic* Mat = Mesh->CreateAndSetMaterialInstanceDynamic(0))
            Mat->SetVectorParameterValue(TEXT("Color"), Color);
    }

    AStaticMeshActor* Shape(UWorld* World, const TCHAR* MeshName, FVector Position,
        FVector Scale, FLinearColor Color, bool bCollision = true, FRotator Rotation = FRotator::ZeroRotator)
    {
        auto* Actor = World->SpawnActor<AStaticMeshActor>(Position, Rotation);
        auto* Mesh = Actor->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), MeshName, MeshName);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *Path));
        Mesh->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
        Actor->SetActorScale3D(Scale);
        if (Color == FLinearColor(.55f, .52f, .44f))
            Mesh->SetMaterial(0, Hero::Mat(TEXT("MI_DressedStone")));
        else if (Color == FLinearColor(.72f, .81f, .92f))
            Mesh->SetMaterial(0, Hero::Mat(TEXT("MI_Snow")));
        else
            Tint(Mesh, Color);
        return Actor;
    }

    ACampusGameMode* Mode(const UWorld* World)
    {
        return Cast<ACampusGameMode>(UGameplayStatics::GetGameMode(World));
    }

    UAnimSequence* Clip(const TCHAR* Name)
    {
        return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Zombie/%s.%s"), Name, Name));
    }

    int32 LongAxis(const FVector& E) { return (E.X >= E.Y && E.X >= E.Z) ? 0 : (E.Y >= E.Z ? 1 : 2); }
    int32 ShortAxis(const FVector& E) { return (E.X <= E.Y && E.X <= E.Z) ? 0 : (E.Y <= E.Z ? 1 : 2); }
}

const FWeaponSpec& WeaponSpec(EWeapon Weapon) { return GWeapons[FMath::Clamp(int32(Weapon), 0, int32(EWeapon::Count) - 1)]; }

// ================================================================== player
namespace
{
    UAnimSequence* Manny(const TCHAR* Path)
    {
        return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s"), Path));
    }

    void FirstPerson(UPrimitiveComponent* C)
    {
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->CastShadow = false;
        C->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
    }
}

AStudentCharacter::AStudentCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
    GetCharacterMovement()->MaxWalkSpeed = 470.f;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Camera->SetupAttachment(GetRootComponent());
    Camera->SetRelativeLocation(FVector(0, 0, 64));
    Camera->bUsePawnControlRotation = true;
    Camera->FieldOfView = 88.f;
    // First-person rendering: arms and weapons get their own FOV and scale, so they never clip into walls.
    Camera->SetEnableFirstPersonFieldOfView(true);
    Camera->SetFirstPersonFieldOfView(68.f);
    Camera->SetEnableFirstPersonScale(true);
    Camera->SetFirstPersonScale(.6f);
    Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
    Flashlight->SetupAttachment(Camera);
    Flashlight->SetRelativeLocation(FVector(62, 16, -12));   // ahead of the hands, so it never burns them out
    Flashlight->SetIntensityUnits(ELightUnits::Candelas);
    Flashlight->SetIntensity(380.f);
    Flashlight->SetAttenuationRadius(5200.f);
    Flashlight->SetInnerConeAngle(5.f);
    Flashlight->SetOuterConeAngle(25.f);
    Flashlight->SetVolumetricScatteringIntensity(.55f);
    Flashlight->SetLightColor(FLinearColor(1.f, .93f, .82f));
    Flashlight->SetSourceRadius(3.f);

    static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyMesh(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    Arms = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Arms"));
    Arms->SetupAttachment(Camera);
    if (MannyMesh.Succeeded()) Arms->SetSkeletalMesh(MannyMesh.Object);
    Arms->SetRelativeRotation(FRotator(0, -90, 0));
    Arms->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    Arms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    FirstPerson(Arms);
    Posed = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("PosedArms"));
    Posed->SetupAttachment(Arms);
    if (MannyMesh.Succeeded()) Posed->SetSkinnedAssetAndUpdate(MannyMesh.Object);
    FirstPerson(Posed);
    Gun = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Gun"));
    Gun->SetupAttachment(Arms);
    FirstPerson(Gun);
    Weapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeleeWeapon"));
    Weapon->SetupAttachment(Arms);
    FirstPerson(Weapon);

    Muzzle = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlash"));
    Muzzle->SetupAttachment(Camera);
    Muzzle->SetRelativeLocation(FVector(70, 14, -8));
    Muzzle->SetLightColor(FLinearColor(1.f, .7f, .35f));
    Muzzle->SetAttenuationRadius(900.f);
    Muzzle->SetIntensity(0.f);
    Muzzle->SetCastShadows(false);
    Fill = CreateDefaultSubobject<UPointLightComponent>(TEXT("CharacterFill"));
    Fill->SetupAttachment(Camera);
    Fill->SetRelativeLocation(FVector(-60, 40, 80));
    Fill->SetIntensityUnits(ELightUnits::Candelas);
    Fill->SetIntensity(105.f);
    Fill->SetAttenuationRadius(3500.f);
    Fill->SetLightColor(FLinearColor(.93f, .95f, 1.f));
    Fill->SetCastShadows(false);
    Fill->SetLightingChannels(false, true, false);
    // A broad, cool bounce only on characters. Keep the backlit silhouettes
    // legible across the court without bleaching faces at arm's length.
    Bounce = CreateDefaultSubobject<UPointLightComponent>(TEXT("SkyBounce"));
    Bounce->SetupAttachment(Camera);
    Bounce->SetRelativeLocation(FVector(-620, -210, 250));
    Bounce->SetIntensityUnits(ELightUnits::Candelas);
    Bounce->SetIntensity(1680.f);
    Bounce->SetAttenuationRadius(5200);
    Bounce->SetLightColor(FLinearColor(.75f,.84f,1.f));
    Bounce->SetCastShadows(false);
    Bounce->SetLightingChannels(false, true, false);
    // Spill from the torch and the sky onto the hands.
    auto* Hands = CreateDefaultSubobject<UPointLightComponent>(TEXT("HandFill"));
    Hands->SetupAttachment(Camera);
    Hands->SetRelativeLocation(FVector(6, -14, 16));
    Hands->SetIntensityUnits(ELightUnits::Candelas);
    Hands->SetIntensity(.55f);
    Hands->SetAttenuationRadius(110);
    Hands->SetSourceRadius(9);
    Hands->SetLightColor(FLinearColor(.82f, .88f, 1.f));
    Hands->SetCastShadows(false);
    Hands->SetVolumetricScatteringIntensity(0);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Tracer = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tracer"));
    Tracer->SetupAttachment(GetRootComponent());
    Tracer->SetUsingAbsoluteLocation(true);
    Tracer->SetUsingAbsoluteRotation(true);
    Tracer->SetUsingAbsoluteScale(true);
    Tracer->SetStaticMesh(Cylinder.Object);
    Tracer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Tracer->CastShadow = false;
    Tracer->SetVisibility(false);
    Flash = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flash"));
    Flash->SetupAttachment(Gun);
    Flash->SetStaticMesh(Sphere.Object);
    Flash->SetRelativeScale3D(FVector(.09f, .05f, .05f));
    FirstPerson(Flash);
    Flash->SetVisibility(false);
}

void AStudentCharacter::BeginPlay()
{
    Super::BeginPlay();
    PistolIdle = Manny(TEXT("Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"));
    PistolFire = Manny(TEXT("Pistol/MM_Pistol_Fire.MM_Pistol_Fire"));
    PistolReload = Manny(TEXT("Pistol/MM_Pistol_Reload.MM_Pistol_Reload"));
    PistolEquip = Manny(TEXT("Pistol/MM_Pistol_Equip.MM_Pistol_Equip"));
    RifleIdle = Manny(TEXT("Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS"));
    RifleFire = Manny(TEXT("Rifle/MM_Rifle_Fire.MM_Rifle_Fire"));
    RifleReload = Manny(TEXT("Rifle/MM_Rifle_Reload.MM_Rifle_Reload"));
    RifleEquip = Manny(TEXT("Rifle/MM_Rifle_Equip.MM_Rifle_Equip"));
    Swings[0] = Manny(TEXT("Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
    Swings[1] = Manny(TEXT("Unarmed/Attack/MM_Attack_02.MM_Attack_02"));
    Swings[2] = Manny(TEXT("Unarmed/Attack/MM_Attack_03.MM_Attack_03"));
    // Only the arms belong in a first-person view.
    for (const TCHAR* Bone : {TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")})
        Arms->HideBoneByName(Bone, PBO_None);
    // The template attaches weapons to a grip socket on the right hand; find whichever this mesh carries.
    FString Sockets;
    for (const FName& S : Arms->GetAllSocketNames())
    {
        Sockets += S.ToString() + TEXT(" ");
        const FString N = S.ToString();
        if (N.Equals(TEXT("HandGrip_R"), ESearchCase::IgnoreCase)) HandSocket = S;
    }
    if (auto* Worn = Hero::Mat(TEXT("M_Survivor")))
        for (int32 I = 0; I < Arms->GetNumMaterials(); ++I) { Arms->SetMaterial(I, Worn); Posed->SetMaterial(I, Worn); }
    UE_LOG(LogTemp, Display, TEXT("FP wrist %s"), *Arms->GetBoneLocation(TEXT("hand_r"), EBoneSpaces::ComponentSpace).ToString());
    if (HandSocket == NAME_None) HandSocket = TEXT("hand_r");
    UE_LOG(LogTemp, Display, TEXT("FP arms: hand socket %s (sockets: %s)"), *HandSocket.ToString(), *Sockets);
    Gun->AttachToComponent(Arms, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocket);
    Weapon->AttachToComponent(Posed, FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocket);
    PlayArms(IdleClip(), true);
}

void AStudentCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis("Forward", this, &AStudentCharacter::Forward);
    Input->BindAxis("Right", this, &AStudentCharacter::Right);
    Input->BindAxis("Turn", this, &AStudentCharacter::Turn);
    Input->BindAxis("Look", this, &AStudentCharacter::Look);
    Input->BindAction("Attack", IE_Pressed, this, &AStudentCharacter::TriggerOn);
    Input->BindAction("Attack", IE_Released, this, &AStudentCharacter::TriggerOff);
    Input->BindAction("Aim", IE_Pressed, this, &AStudentCharacter::AimOn);
    Input->BindAction("Aim", IE_Released, this, &AStudentCharacter::AimOff);
    Input->BindKey(EKeys::F1, IE_Pressed, this, &AStudentCharacter::Campaign);
    Input->BindKey(EKeys::F2, IE_Pressed, this, &AStudentCharacter::Survival);
    Input->BindKey(EKeys::F3, IE_Pressed, this, &AStudentCharacter::Roam);
    Input->BindKey(EKeys::F4, IE_Pressed, this, &AStudentCharacter::ToggleHUD);
    Input->BindKey(EKeys::M, IE_Pressed, this, &AStudentCharacter::Travel);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &AStudentCharacter::Inventory);
    Input->BindKey(EKeys::H, IE_Pressed, this, &AStudentCharacter::Treat);
    Input->BindKey(EKeys::C, IE_Pressed, this, &AStudentCharacter::Craft);
    Input->BindKey(EKeys::B, IE_Pressed, this, &AStudentCharacter::BuildCover);
    Input->BindKey(EKeys::G, IE_Pressed, this, &AStudentCharacter::Leave);
    Input->BindKey(EKeys::K, IE_Pressed, this, &AStudentCharacter::CallDogs);
    Input->BindKey(EKeys::J, IE_Pressed, this, &AStudentCharacter::FetchKit);
    Input->BindKey(EKeys::L, IE_Pressed, this, &AStudentCharacter::FetchAmmo);
    Input->BindAction("Weather", IE_Pressed, this, &AStudentCharacter::WeatherChange);
    Input->BindAction("Shove", IE_Pressed, this, &AStudentCharacter::Shove);
    Input->BindAction("Flare", IE_Pressed, this, &AStudentCharacter::ThrowFlare);
    Input->BindAction("Flashlight", IE_Pressed, this, &AStudentCharacter::ToggleLight);
    Input->BindAction("Sprint", IE_Pressed, this, &AStudentCharacter::SprintOn);
    Input->BindAction("Sprint", IE_Released, this, &AStudentCharacter::SprintOff);
    Input->BindAction("Interact", IE_Pressed, this, &AStudentCharacter::InteractOn);
    Input->BindAction("Interact", IE_Released, this, &AStudentCharacter::InteractOff);
    Input->BindAction("Restart", IE_Pressed, this, &AStudentCharacter::Restart);
    Input->BindAction("Jump", IE_Pressed, this, &AStudentCharacter::JumpOn);
    Input->BindAction("Jump", IE_Released, this, &AStudentCharacter::JumpOff);
    Input->BindAction("Skip", IE_Pressed, this, &AStudentCharacter::SkipCine);
    Input->BindAction("NextWeapon", IE_Pressed, this, &AStudentCharacter::NextWeapon);
    Input->BindAction("PrevWeapon", IE_Pressed, this, &AStudentCharacter::PrevWeapon);
    for (int32 I = 0; I < int32(EWeapon::Count); ++I)
        Input->BindAction<FWeaponSlotDelegate>(*FString::Printf(TEXT("Weapon%d"), I + 1), IE_Pressed, this, &AStudentCharacter::Slot, I);
}

bool AStudentCharacter::CanAct() const
{
    const auto* GM = Mode(GetWorld());
    return GM && Health > 0 && !GM->bWon && !GM->InCinematic();
}
bool AStudentCharacter::HandsFree() const { const auto* GM = Mode(GetWorld()); return GM && (GM->Day != ACampusGameMode::EDay::Off || GM->Mem == ACampusGameMode::EMem::LastNight); }
void AStudentCharacter::Forward(float V) { if (CanAct() && !Mode(GetWorld())->MemStill()) AddMovementInput(GetActorForwardVector(), V); }
void AStudentCharacter::Right(float V) { if (CanAct() && !Mode(GetWorld())->MemStill()) AddMovementInput(GetActorRightVector(), V); }
void AStudentCharacter::Turn(float V) { if (Health > 0) { AddControllerYawInput(V); Sway.X = FMath::Clamp(Sway.X + V * .6f, -3.f, 3.f); } }
void AStudentCharacter::Look(float V) { if (Health > 0) { AddControllerPitchInput(V); Sway.Y = FMath::Clamp(Sway.Y + V * .6f, -3.f, 3.f); } }
void AStudentCharacter::ToggleLight() { if (CanAct() && !HandsFree()) Flashlight->ToggleVisibility(); }
void AStudentCharacter::SprintOn() { bSprint = true; bAiming = false; }
void AStudentCharacter::SprintOff() { bSprint = false; }
void AStudentCharacter::InteractOn() { if (CanAct()) bInteracting = true; }
void AStudentCharacter::InteractOff() { bInteracting = false; }
void AStudentCharacter::JumpOn()
{
    if (auto* GM = Mode(GetWorld()); GM && GM->InCinematic()) { GM->SkipCinematic(); return; }
    if (bSwimming) { if (CanAct()) TryClimbOut(true); return; }
    if (CanAct()) Jump();
}
void AStudentCharacter::SkipCine() { if (auto* GM = Mode(GetWorld())) GM->SkipCinematic(); }
void AStudentCharacter::JumpOff() { StopJumping(); }
void AStudentCharacter::TriggerOn() { if (CanAct()) { bTrigger = true; Attack(); } }
void AStudentCharacter::TriggerOff() { bTrigger = false; }
void AStudentCharacter::AimOn() { bAiming = CanAct() && WeaponSpec(Current).bRanged; }
void AStudentCharacter::AimOff() { bAiming = false; }
void AStudentCharacter::Restart()
{
    // R restarts only once the round is over; otherwise it reloads.
    auto* GM = Mode(GetWorld());
    if (GM && (Health <= 0 || GM->bWon))
    {
        if (Hero::bDayOne) { GM->BeginRun(this, true); return; }
        if (GM->Mem == ACampusGameMode::EMem::First && !GM->bWon) { GM->BeginFirst(this); return; }
        if (GM->bWon && GM->Run == ERun::Story && !FApp::IsUnattended()) { GM->Travel(true, ERun::Story); return; }
        GM->bResume = GM->Run == ERun::Story && !GM->bWon && GM->Saved.Stage > ChDock;
        if (!GM->bResume) GM->Saved = ACampusGameMode::FChapter();
        GM->ResetRound();
    }
    else StartReload();
}

void AStudentCharacter::StartReload()
{
    const FWeaponSpec& S = WeaponSpec(Current);
    if (!S.bRanged || Reloading > 0 || Clips[int32(Current)] >= S.ClipSize || Ammo <= 0 || !CanAct()) return;
    UAnimSequence* Anim = Current == EWeapon::Rifle ? RifleReload : PistolReload;
    PlayArms(Anim, false);
    Reloading = Anim ? Anim->GetPlayLength() : 1.5f;
    bAiming = false;
}

void AStudentCharacter::Slot(int32 Index) { if (CanAct() && !HandsFree()) Equip(EWeapon(Index)); }
void AStudentCharacter::NextWeapon() { Cycle(1); }
void AStudentCharacter::PrevWeapon() { Cycle(-1); }
void AStudentCharacter::Cycle(int32 Step)
{
    if (HandsFree()) return;
    const int32 Count = int32(EWeapon::Count);
    for (int32 I = 1; I < Count; ++I)
    {
        const int32 Next = (int32(Current) + Step * I + Count * 4) % Count;
        if (Owned[Next]) { Equip(EWeapon(Next)); return; }
    }
}

void AStudentCharacter::ResetLoadout()
{
    for (bool& B : Owned) B = false;
    for (int32& C : Clips) C = 0;
    Ammo = 0;
    Clip = 0;
    Reloading = 0;
    Kills = 0;
    DeathAge = 0;
    bTorchOffered = false;
    ShoveTime = ShoveCooldown = 0;
    Flares = 2;
    bTrigger = bAiming = false;
    if (auto* Glow = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), this))
    {
        Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, .62f, .25f));
        Glow->SetScalarParameterValue(TEXT("Intensity"), 160.f);
        Tracer->SetMaterial(0, Glow);
        Flash->SetMaterial(0, Glow);
    }
    Owned[int32(EWeapon::Crowbar)] = true;
    Equip(EWeapon::Crowbar);
}

void AStudentCharacter::Give(EWeapon W)
{
    const FWeaponSpec& S = WeaponSpec(W);
    if (S.bRanged)
    {
        if (!Owned[int32(W)]) Clips[int32(W)] = S.ClipSize;
        Ammo += S.ClipSize * 2;
    }
    Owned[int32(W)] = true;
    Equip(W);
}

UAnimSequence* AStudentCharacter::IdleClip() const
{
    return Current == EWeapon::Rifle ? RifleIdle : PistolIdle;   // melee weapons are held in the pistol-ready pose
}

void AStudentCharacter::PlayArms(UAnimSequence* Anim, bool bLoop, float Rate)
{
    if (!Anim || !Arms) return;
    Arms->PlayAnimation(Anim, bLoop);
    if (auto* Node = Arms->GetSingleNodeInstance()) Node->SetPlayRate(Rate);
    ArmsTimeLeft = bLoop ? 0.f : Anim->GetPlayLength() / Rate;
}

// Where the barrel points in the ready pose, so Tick can lay it along the view and bring the sights to the eye.
void AStudentCharacter::MeasureSights()
{
    if (!Gun->GetSkeletalMeshAsset() || !IdleClip()) return;
    PlayArms(IdleClip(), true);
    Arms->TickAnimation(0.f, false);
    Arms->RefreshBoneTransforms();
    // Both guns are modelled pointing down +Y: the sight line runs along the top of the mesh.
    const FBoxSphereBounds Box = Gun->GetSkeletalMeshAsset()->GetBounds();
    const FTransform ToArms = Gun->GetRelativeTransform() * Arms->GetSocketTransform(Gun->GetAttachSocketName(), RTS_Component);
    SightRear = ToArms.TransformPosition(FVector(0, Box.Origin.Y - Box.BoxExtent.Y, Box.Origin.Z + Box.BoxExtent.Z));
    SightTurn = FRotationMatrix::MakeFromXZ(ToArms.TransformVectorNoScale(FVector::YAxisVector),
                                            ToArms.TransformVectorNoScale(FVector::ZAxisVector)).ToQuat().Inverse();
    UE_LOG(LogTemp, Display, TEXT("Sights: rear=%s turn=%s"), *SightRear.ToString(), *SightTurn.Rotator().ToString());
}

void AStudentCharacter::Equip(EWeapon W)
{
    if (!Owned[int32(W)]) return;
    const bool bChanged = W != Current;
    Current = W;
    Reloading = 0;
    AttackCooldown = FMath::Max(AttackCooldown, .3f);
    const FWeaponSpec& S = WeaponSpec(W);
    Clip = Clips[int32(W)];
    if (S.bRanged)
    {
        Gun->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, W == EWeapon::Rifle
            ? TEXT("/Game/Weapons/Rifle/Meshes/SKM_Rifle.SKM_Rifle") : TEXT("/Game/Weapons/Pistol/Meshes/SKM_Pistol.SKM_Pistol")));
        Gun->SetVisibility(true);
        Weapon->SetVisibility(false);
        const FName MuzzleSocket = Gun->DoesSocketExist(TEXT("Muzzle")) ? FName(TEXT("Muzzle")) : NAME_None;
        Flash->AttachToComponent(Gun, FAttachmentTransformRules::SnapToTargetNotIncludingScale, MuzzleSocket);
        if (MuzzleSocket == NAME_None && Gun->GetSkeletalMeshAsset())
            Flash->SetRelativeLocation(FVector(0, Gun->GetSkeletalMeshAsset()->GetBounds().BoxExtent.Y * 1.8f, 8));
        Muzzle->AttachToComponent(Flash, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        Gun->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, W == EWeapon::Rifle
            ? TEXT("/Game/Environment/Hero/MI_Gun_Rifle.MI_Gun_Rifle") : TEXT("/Game/Environment/Hero/MI_Gun_Pistol.MI_Gun_Pistol")));
        MeasureSights();
        if (bChanged) PlayArms(W == EWeapon::Rifle ? RifleEquip : PistolEquip, false, 1.4f);
        else PlayArms(IdleClip(), true);
    }
    else
    {
        Gun->SetVisibility(false);
        Weapon->SetVisibility(true);
        UStaticMesh* M = Hero::Prop(S.Prop);
        Weapon->SetStaticMesh(M);
        if (M)
        {
            // Seated in the fist by GripWeapon once the hand is posed.
        }
        PlayArms(IdleClip(), true);
    }
}

void AStudentCharacter::Tick(float Dt)
{
    Super::Tick(Dt);
    if (auto* Rules=Mode(GetWorld()); Rules && CanAct())
    {
        const bool Touring=Rules->Run==ERun::Explore;
        const bool Running=bSprint && !bWinded && !bAiming && Held<=0;
        const float Speed = GetVelocity().Size2D();
        const float Phase = FMath::Fmod(BobTime, float(PI));
        if (!bSwimming && GetCharacterMovement()->IsMovingOnGround() && Speed > 90 &&
            Phase + Dt * (2.f + FMath::Min(Speed / 470.f, 1.5f) * 7.f) >= PI)
            Rules->Sound(TEXT("Step"), GetActorLocation(), Running ? .24f : .16f, Running ? 1.08f : .92f);
        Energy=Touring ? 100.f : FMath::Clamp(Energy+Dt*(Running && GetVelocity().Size2D()>200 ? -9.f : 16.f),0.f,100.f);
        if (Energy<=0) bWinded=true;
        if (Energy>=32) bWinded=false;
        Held=FMath::Max(0.f,Held-Dt);
        GetCharacterMovement()->MaxWalkSpeed=Held>0 ? 40 : (Running ? (Touring ? 980 : 730) : 470)
            * (Health<35 ? .78f : 1.f) * (1.f-Infection*.002f);
        if (Infection>=75) Health=FMath::Max(Rules->MemSafe() ? 1.f : 0.f,Health-Dt*1.2f);
    }
    ShoveTime = FMath::Max(0.f, ShoveTime - Dt);
    ShoveCooldown = FMath::Max(0.f, ShoveCooldown - Dt);
    AttackCooldown = FMath::Max(0.f, AttackCooldown - Dt);
    DamageFeedback = FMath::Max(0.f, DamageFeedback - Dt);
    HitFeedback = FMath::Max(0.f, HitFeedback - Dt);
    Recoil = FMath::Max(0.f, Recoil - Dt * 7.f);
    TracerTime = FMath::Max(0.f, TracerTime - Dt);
    const auto* GM = Mode(GetWorld());
    const bool HideHands=bCleanView || HandsFree() || (GM && (GM->InCinematic() || GM->bWon)) || DeathAge > .25f || FParse::Param(FCommandLine::Get(),TEXT("Scenic"));
    if (Arms->bHiddenInGame!=HideHands)
    {
        Arms->SetHiddenInGame(HideHands);
        Posed->SetHiddenInGame(HideHands);
        Gun->SetHiddenInGame(HideHands);
        Weapon->SetHiddenInGame(HideHands);
    }
    Tracer->SetVisibility(TracerTime > 0);
    if (TracerTime > 0)
    {
        // A streak that travels, not a line that hangs: a few metres long, gone in two or three frames.
        const FVector Span = TracerTo - TracerFrom;
        const double Length = Span.Size(), Head = FMath::Min(Length, 420 + (1 - TracerTime / TracerLife) * Length), Tail = FMath::Max(120., Head - 380);
        if (Head - Tail > 10)
        {
            const FVector Way = Span / Length;
            Tracer->SetWorldLocationAndRotation(TracerFrom + Way * (Head + Tail) * .5, FRotationMatrix::MakeFromZ(Way).Rotator());
            Tracer->SetWorldScale3D(FVector(.007f, .007f, (Head - Tail) / 100));
        }
        else Tracer->SetVisibility(false);
    }
    Muzzle->SetIntensity(Recoil > .75f ? 9000.f * Recoil : 0.f);
    Flash->SetVisibility(Recoil > .8f);
    Flash->SetRelativeRotation(FRotator(0, 0, FMath::FRandRange(0.f, 360.f)));
    const FWeaponSpec& S = WeaponSpec(Current);
    if (bTrigger && S.bAuto && AttackCooldown <= 0) Attack();
    if (ArmsTimeLeft > 0)
    {
        ArmsTimeLeft -= Dt;
        if (ArmsTimeLeft <= 0) PlayArms(IdleClip(), true);
    }
    if (Reloading > 0)
    {
        Reloading -= Dt;
        if (Reloading <= 0)
        {
            const int32 Take = FMath::Min(S.ClipSize - Clips[int32(Current)], Ammo);
            Clips[int32(Current)] += Take;
            Ammo -= Take;
        }
    }
    Clip = Clips[int32(Current)];

    // Seat the arms so the mannequin's eyes are the camera (once the idle pose has evaluated).
    if (ArmsTimeLeft > 0) ArmsWarm = 0;      // measured from the ready pose, never part-way through a draw or a shot
    if (!bArmsPlaced && ++ArmsWarm > 2)
    {
        const FVector Head = Camera->GetComponentTransform().InverseTransformPosition(Arms->GetBoneLocation(TEXT("head")));
        ArmsBase = Arms->GetRelativeLocation() - Head + FVector(-4.f, 0.f, -9.f);
        bArmsPlaced = true;
        UAnimSingleNodeInstance* Node = Arms->GetSingleNodeInstance();
        UE_LOG(LogTemp, Display, TEXT("FP arms placed: head(cam space)=%s base=%s anim=%s playing=%d mesh=%s"), *Head.ToString(), *ArmsBase.ToString(),
            Node && Node->GetCurrentAsset() ? *Node->GetCurrentAsset()->GetName() : TEXT("none"), Node ? int32(Node->IsPlaying()) : -1,
            Arms->GetSkeletalMeshAsset() ? *Arms->GetSkeletalMeshAsset()->GetName() : TEXT("none"));
    }
    // Hip vs aim-down-sights, walk bob, look sway and recoil kick.
    AimAlpha = FMath::FInterpTo(AimAlpha, bAiming && S.bRanged && Reloading <= 0 ? 1.f : 0.f, Dt, 12.f);
    static const float ShotFov = [] { float F = 0; FParse::Value(FCommandLine::Get(), TEXT("ShotFov="), F); return F; }();
    Camera->SetFieldOfView(ShotFov > 0 ? ShotFov : FMath::Lerp(88.f, 62.f, AimAlpha));
    const float SpeedFactor = FMath::Clamp(GetVelocity().Size2D() / 470.f, 0.f, 1.5f);
    BobTime += Dt * (2.f + SpeedFactor * 7.f);
    Sway = FMath::Vector2DInterpTo(Sway, FVector2D::ZeroVector, Dt, 6.f);
    const float Calm = 1.f - .85f * AimAlpha + Infection*.005f;
    const bool Long = Current == EWeapon::Rifle;
    FVector Hip = !S.bRanged ? FVector(14, 0, 1) : Long ? FVector(20, 8, -9) : FVector(38, 9, -5.5f);
    FVector Eye = Long ? FVector(20, 0, -.4f) : FVector(38, 0, -.4f);
    if (GM && GM->bCapture)      // -HoldX= -HoldY= -HoldZ= and -ShotAim: find a pose for review stills
    {
        FParse::Value(FCommandLine::Get(), TEXT("HoldX="), Hip.X);
        FParse::Value(FCommandLine::Get(), TEXT("HoldY="), Hip.Y);
        FParse::Value(FCommandLine::Get(), TEXT("HoldZ="), Hip.Z);
        FParse::Value(FCommandLine::Get(), TEXT("EyeX="), Eye.X);
        FParse::Value(FCommandLine::Get(), TEXT("EyeZ="), Eye.Z);
        if (FParse::Param(FCommandLine::Get(), TEXT("ShotAim"))) bAiming = true;
    }
    const float Thrust = FMath::Sin(PI * ShoveTime / .34f);
    const FVector Bob(Thrust * 27.f - Recoil * (S.bAuto ? 3.f : 6.f),
                      FMath::Sin(BobTime) * 1.2f * (.25f + SpeedFactor) * Calm - Sway.X * Calm,
                      FMath::Abs(FMath::Cos(BobTime)) * -1.4f * (.25f + SpeedFactor) * Calm + Sway.Y * Calm);
    if (S.bRanged)
    {
        // The back of the sights goes where it is wanted; the arms follow, turned about it.
        const FVector At = FMath::Lerp(Hip, Eye, FMath::SmoothStep(0.f, 1.f, AimAlpha)) + Bob + ArmsNudge;
        const FQuat Turn = FQuat(FRotator(Recoil * Recoil * (Long ? 1.6f : 5.5f) + Thrust * 8, Sway.X * .8f * Calm - 2.f * (1.f - AimAlpha) + KickSide * Recoil * (Long ? .5f : 1.1f),
                                          -Thrust * 14 - 3.f * (1.f - AimAlpha))) * SightTurn;
        Arms->SetRelativeLocationAndRotation(At - Turn.RotateVector(SightRear), Turn);
    }
    else
    {
        Arms->SetRelativeLocation(ArmsBase + Hip + Bob + ArmsNudge);
        Arms->SetRelativeRotation(FRotator(Recoil * 2.5f + Thrust * 8, -90.f + Sway.X * .8f * Calm, -Thrust * 14));
    }
    Arms->SetVisibility(false);      // only drives the pose; Posed is what is seen
    Posed->SetVisibility(S.bRanged || bArmsPlaced);
    if (S.bRanged) PoseGunArms();
    else if (bArmsPlaced) { GripWeapon(); TickSwing(Dt); }
    TickReel(Dt);
    TickFeel(Dt);
    TickWater(Dt);
    if (GetActorLocation().Z < -900 && Health>0 && !bGodMode)
    {
        const bool Boston=GetActorLocation().X < -46750;
        SetActorLocation(FVector(Boston?-74100:-19500,GetActorLocation().Y,140),false,nullptr,ETeleportType::TeleportPhysics);
        GetCharacterMovement()->StopMovementImmediately();
        Hurt(14);
    }
}

void AStudentCharacter::Hurt(float Amount)
{
    if (!CanAct() || Amount <= 0 || bGodMode) return;
    Infection=FMath::Min(100.f,Infection+Amount*.85f);
    DamageFeedback = .45f;
    Health = FMath::Max(Mode(GetWorld())->MemSafe() ? 1.f : 0.f, Health - Amount);
    AddControllerPitchInput(FMath::FRandRange(-.6f, .6f));
    AddControllerYawInput(FMath::FRandRange(-.8f, .8f));
    if (Health <= 0) GetCharacterMovement()->StopMovementImmediately();
}

void AStudentCharacter::Shove()
{
    if (Held>0) { Held=0; AttackCooldown=0; ShoveCooldown=0; }
    else if (HandsFree()) return;
    if (!CanAct() || ShoveCooldown > 0 || AttackCooldown > 0) return;
    auto* GM = Mode(GetWorld());
    GM->Sound(TEXT("Swing"), GetActorLocation(), .46f, .8f);
    ShoveCooldown = 3.2f;
    ShoveTime = AttackCooldown = .34f;
    bAiming = false;
    Reloading = 0;
    PlayArms(IdleClip(), true);
    ArmsTimeLeft = 0;
    const FVector At = GetActorLocation();
    FCollisionQueryParams Query;
    Query.AddIgnoredActor(this);
    for (auto* Z : GM->Zombies)
    {
        if (!IsValid(Z) || !Z->IsAlive()) continue;
        const FVector Delta = Z->GetActorLocation() - At;
        if (Delta.Size() > 205 || FVector::DotProduct(Delta.GetSafeNormal2D(), GetActorForwardVector()) < .32f) continue;
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, At, At + Delta, ECC_Visibility, Query) && Hit.GetActor() != Z) continue;
        GM->Sound(TEXT("Impact"), Z->GetActorLocation(), .6f);
        Z->RecoilFrom(Delta.GetSafeNormal2D(), .94f, 780.f);
        HitFeedback = .12f;
    }
}

void AStudentCharacter::WeatherChange()
{
    if (HandsFree()) return;
    auto* GM=Mode(GetWorld());
    if (!GM || !GM->Weather) return;
    GM->Weather->CycleWeather();
    const TCHAR* Types[]={TEXT("Dynamic weather"),TEXT("Clear"),TEXT("Thunderstorm"),TEXT("Night")};
    GM->Notify(Types[GM->Weather->Preset]);
}

void AStudentCharacter::ThrowFlare()
{
    if (HandsFree()) return;
    if (!CanAct() || AttackCooldown > 0 || Reloading > 0) return;
    auto* GM = Mode(GetWorld());
    if (GM->FlareTime > 0) return;
    if (Flares == 0) { GM->Notify(TEXT("Out of flares. One arrives after each wave.")); return; }
    --Flares;
    AttackCooldown = ShoveTime = .34f;
    bAiming = false;
    GM->LaunchFlare(Camera->GetComponentLocation(), GetControlRotation().Vector());
}

void AStudentCharacter::Attack()
{
    if (HandsFree()) return;
    auto* GM = Mode(GetWorld());
    if (!GM || !CanAct() || AttackCooldown > 0 || Reloading > 0 || bSwimming || Climb > 0) return;
    const FWeaponSpec& S = WeaponSpec(Current);
    const FVector Start = Camera->GetComponentLocation();
    const FVector Aim = GetControlRotation().Vector();
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(this);
    if (S.bRanged)
    {
        int32& Rounds = Clips[int32(Current)];
        if (Rounds <= 0)
        {
            if (Ammo > 0) StartReload();
            else GM->Notify(TEXT("OUT OF AMMO"));
            AttackCooldown = .3f;
            return;
        }
        GM->Sound(Current == EWeapon::Rifle ? TEXT("Carbine") : TEXT("Pistol"), Start, .87f, FMath::FRandRange(.95f,1.05f));
        --Rounds;
        GM->AlertNear(Start, Current == EWeapon::Rifle ? 4600.f : 3400.f);
        Clip = Rounds;
        AttackCooldown = S.Cooldown;
        Recoil = 1.f;
        KickSide = FMath::FRandRange(-1.f, 1.f);     // the arms kick by hand in Tick; the template clip fires from another stance
        AddControllerPitchInput(Current == EWeapon::Rifle ? -.22f : -.5f);
        AddControllerYawInput(FMath::FRandRange(-.12f, .12f));
        const float Spread = FMath::Lerp(Current == EWeapon::Rifle ? .022f : .016f, .003f, AimAlpha);
        const FVector Dir = (Aim + FMath::VRand() * Spread).GetSafeNormal();
        FVector End = Start + Dir * S.Reach;
        // A round that reaches the river before anything solid stops in a spout of water.
        bool bWater = false;
        if (Start.Z > Charles::WaterZ && End.Z < Charles::WaterZ)
        {
            const FVector Cross = Start + (End - Start) * float((Start.Z - Charles::WaterZ) / (Start.Z - End.Z));
            if (Charles::InBasin(Cross.X)) { End = Cross; bWater = true; }
        }
        FHitResult Hit;
        if (bWater && !GetWorld()->LineTraceTestByChannel(Start, End, ECC_Visibility, Params)) GM->Splash(End, .22f);
        else if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
        {
            End = Hit.ImpactPoint;
            if (Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("Explosive")))
                GM->DetonateDrum(Hit.GetComponent());
            else if (auto* Z = Cast<ACampusZombie>(Hit.GetActor()))
            {
                if (Z->IsAlive())
                {
                    const FVector ToHead = Z->HeadLocation() - Start;
                    const bool bHead = (ToHead - Dir * FVector::DotProduct(ToHead, Dir)).Size() < 17.f;
                    Z->TakeHit(S.Damage * (bHead ? 3.f : 1.f), Start, Hit.ImpactPoint, false, bHead, false);
                    GM->Spray(Hit.ImpactPoint + Dir * 25, Dir, bHead ? 40 : 18, 700.f);   // exit wound
                    HitFeedback = bHead ? .3f : .18f;
                    GM->HitStop(.02f);
                }
            }
            else GM->Spray(Hit.ImpactPoint, Hit.ImpactNormal, 14, 260.f, true);   // dirt / stone puff
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("VerifyInfected")))
            UE_LOG(LogTemp, Display, TEXT("Shot from %s to %s hit %s on %s"),
                   *Start.ToString(), *End.ToString(), *GetNameSafe(Hit.GetComponent()), *GetNameSafe(Hit.GetActor()));
        TracerFrom = Flash->GetComponentLocation();
        TracerTo = End;
        TracerTime = TracerLife;
        return;
    }
    // Melee: the blow lands when the weapon gets there (TickSwing).
    AttackCooldown = S.Cooldown;
    GM->Sound(TEXT("Swing"), Start, .47f, FMath::FRandRange(.86f,1.16f));
    ++SwingIndex;
    SwingAge = 0;
    bSwingLanded = false;
}

void AStudentCharacter::MeleeHit()
{
    auto* GM = Mode(GetWorld());
    if (!GM || !CanAct()) return;
    const FWeaponSpec& S = WeaponSpec(Current);
    const FVector Start = Camera->GetComponentLocation(), Aim = Camera->GetForwardVector();
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(this);
    ACampusZombie* Target = nullptr;
    float Nearest = S.Reach;
    for (auto* Zombie : GM->Zombies)
    {
        if (!IsValid(Zombie) || !Zombie->IsAlive()) continue;
        const float Height = Zombie->Kind == EZombieKind::Crawler ? 0.f : 40.f;
        const FVector Delta = Zombie->GetActorLocation() + FVector(0, 0, Height) - Start;
        const float Distance = Delta.Size();
        if (Distance > Nearest || FVector::DotProduct(Aim, Delta.GetSafeNormal()) < .5f) continue;
        FHitResult Hit;
        GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Delta, ECC_Visibility, Params);
        if (!Hit.bBlockingHit || Hit.GetActor() == Zombie) { Target = Zombie; Nearest = Distance; }
    }
    if (Target)
    {
        const bool bHeavy = Current == EWeapon::Axe || Current == EWeapon::Bat;
        const bool bBlade = Current == EWeapon::Axe || Current == EWeapon::Machete;
        const float Height = Target->Kind == EZombieKind::Crawler ? 0.f : 45.f;
        const FVector Point = Target->GetActorLocation() + FVector(0, 0, Height)
            - (Target->GetActorLocation() - Start).GetSafeNormal2D() * 25.f;
        Target->TakeHit(S.Damage, Start, Point, bHeavy, false, bBlade);
        HitFeedback = .18f;
        GM->HitStop(bHeavy ? .085f : .05f);
        AddControllerPitchInput(bHeavy ? .5f : .3f);
        AddControllerYawInput(FMath::FRandRange(-.4f, .4f));
    }
}

// ================================================================== zombies
ACampusZombie::ACampusZombie()
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    AIControllerClass = AAIController::StaticClass();
    GetCapsuleComponent()->InitCapsuleSize(35, 88);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    GetMesh()->LightingChannels.bChannel1 = true;   // character fill light
    GetMesh()->bReceivesDecals = false;             // splatter meant for the ground must not paint the body
    GetCharacterMovement()->MaxWalkSpeed = 180.f;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate = FRotator(0, 240, 0);
    bUseControllerRotationYaw = false;
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Model(TEXT("/Game/Characters/Zombie/SK_Zombie.SK_Zombie"));
    if (Model.Succeeded())
    {
        const auto Bounds = Model.Object->GetImportedBounds();
        const float Scale = 180.f / FMath::Max(1.f, float(Bounds.BoxExtent.Z * 2));
        GetMesh()->SetSkeletalMesh(Model.Object);
        GetMesh()->SetRelativeScale3D(FVector(Scale));
        GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
        GetMesh()->SetRelativeLocation(FVector(0, 0, -88 - Scale * (Bounds.Origin.Z - Bounds.BoxExtent.Z)));
    }
    // Crawlers and lunging heads extend past the movement capsule.
    Skull = CreateDefaultSubobject<USphereComponent>(TEXT("HeadTarget"));
    Skull->SetupAttachment(GetMesh(), TEXT("Head"));
    Skull->SetAbsolute(false, false, true);
    const int32 Tip = GetMesh()->GetBoneIndex(TEXT("HeadTop_End"));
    if (Tip != INDEX_NONE)
        Skull->SetRelativeLocation(GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton().GetRefBonePose()[Tip].GetTranslation() * .38f);
    Skull->InitSphereRadius(15.f);
    Skull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Skull->SetGenerateOverlapEvents(false);
    Skull->SetCollisionResponseToAllChannels(ECR_Ignore);
    Skull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Physical = CreateDefaultSubobject<UPhysicalAnimationComponent>(TEXT("PhysicalAnimation"));
}

void ACampusZombie::BeginPlay()
{
    Super::BeginPlay();
    Idle = Clip(TEXT("A_Zombie_Idle"));
    Walk = Clip(TEXT("A_Zombie_Walk"));
    Run = Clip(TEXT("A_Zombie_Run"));
    Crawl = Clip(TEXT("A_Zombie_Crawl"));
    CrawlRun = Clip(TEXT("A_Zombie_CrawlRun"));
    Swipe = Clip(TEXT("A_Zombie_Attack"));
    Chomp = Clip(TEXT("A_Zombie_Bite"));
    Scream = Clip(TEXT("A_Zombie_Scream"));
    Death = Clip(TEXT("A_Zombie_Death"));
    Death2 = Clip(TEXT("A_Zombie_Death2"));
    NeckBite = Clip(TEXT("A_Zombie_NeckBite"));
    GetMesh()->SetAnimInstanceClass(UInfectedAnim::StaticClass());
    auto* SkinMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/Zombie/M_Infected.M_Infected"));
    Skin = GetMesh()->CreateDynamicMaterialInstance(0, SkinMaterial);
    if (Skin) Skin->SetScalarParameterValue(TEXT("ScaleCM"), GetMesh()->GetRelativeScale3D().Z);
    Moving = Walk;
    Play(Idle, true);
    static bool bLogged = false;
    if (!bLogged)
    {
        bLogged = true;
        FString Bones;
        for (int32 I = 0; I < GetMesh()->GetNumBones(); ++I) Bones += GetMesh()->GetBoneName(I).ToString() + TEXT(" ");
        UE_LOG(LogTemp, Display, TEXT("Zombie bones: %s | ragdoll=%s"), *Bones, GetMesh()->GetPhysicsAsset() ? TEXT("yes") : TEXT("no"));
    }
}

FName ACampusZombie::FindBone(const TCHAR* Token, const TCHAR* Avoid) const
{
    for (int32 I = 0; I < GetMesh()->GetNumBones(); ++I)
    {
        const FString Name = GetMesh()->GetBoneName(I).ToString();
        if (Name.Contains(Token, ESearchCase::IgnoreCase) && (!Avoid || !Name.Contains(Avoid, ESearchCase::IgnoreCase)))
            return GetMesh()->GetBoneName(I);
    }
    return NAME_None;
}

FVector ACampusZombie::HeadLocation() const
{
    if (HostBody) return HostBody->GetBoneTransform(FName(TEXT("head"))).TransformPosition(FVector(6, 1, 0));
    return FMath::Lerp(GetMesh()->GetBoneLocation(TEXT("Head")), GetMesh()->GetBoneLocation(TEXT("HeadTop_End")), .38f);
}

void ACampusZombie::Play(UAnimSequence* Anim, bool bLoop, float Rate)
{
    if (!Anim) return;
    Playing = Anim;
    if (auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance()))
    {
        Node->Sequence = Anim;
        auto& Motion = Node->Motion;
        Motion.Loop = bLoop;
        Motion.Feeding = bFeeder;
        Motion.Travel = Anim == Walk ? .71f : Anim == Run ? 1.28f : Anim == Crawl ? 1.16f : Anim == CrawlRun ? .75f : 0;
        Motion.Time = bLoop ? FMath::FRandRange(0.f, Anim->GetPlayLength()) : 0.f;
        if (bFeeder) Motion.Time = FMath::FRandRange(1.3f, 4.45f);
        Motion.Rate = Rate * Cadence;
        Motion.BlendSeconds = bFeeder || State == EState::Emerging ? .34f : bLoop ? .21f : .14f;
        ++Motion.Revision;
    }
}

void ACampusZombie::SetRate(float Rate)
{
    if (auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance())) Node->Motion.Rate = Rate * Cadence;
}

void ACampusZombie::Setup(EZombieKind InKind, int32 Wave, FRandomStream& R)
{
    Kind = InKind;
    BreathTimer = FMath::FRandRange(.3f,2.4f);
    const float Ramp = 1.f + .035f * (Wave - 1);
    switch (Kind)
    {
    case EZombieKind::Runner:
        Speed = R.FRandRange(340.f, 396.f) * Ramp;  Health = 2.f + .35f * Wave;  Moving = Run;  MoveRate = Speed / 288.f;
        break;
    case EZombieKind::Crawler:
    {
        const bool bFast = Wave >= 4 && R.FRand() < .5f;
        Speed = bFast ? 232.f : 57.f;  Health = 2.f + .3f * Wave;  Moving = bFast ? CrawlRun : Crawl;  MoveRate = 1.f;
        break;
    }
    default:
        Speed = R.FRandRange(175.f, 223.f) * Ramp;  Health = 2.5f + .5f * Wave;  Moving = Walk;  MoveRate = 1.3f;
    }
    MoveRate = FMath::Clamp(MoveRate, .75f, 1.35f);
    Bite = (9.f + 1.5f * Wave) * (Kind == EZombieKind::Crawler ? .7f : 1.f);
    if (Strain==EStrain::Brute) { Speed*=.82f; Bite*=1.6f; Health*=2.25f; }
    if (Strain==EStrain::Hunter) Speed*=1.12f;
    GetCharacterMovement()->MaxWalkSpeed = Speed;
    SetActorScale3D(FVector(Strain==EStrain::Brute ? 1.14f : R.FRandRange(.93f, 1.07f)));
    PhaseOffset = R.FRandRange(0.f, 2 * PI);
    TurnSide = R.FRand() < .5f ? -1.f : 1.f;
    if (Kind == EZombieKind::Crawler)
    {
        GetCapsuleComponent()->SetCapsuleHalfHeight(38);
        GetMesh()->AddLocalOffset(FVector(0,0,50));
    }
    JerkTimer = R.FRandRange(.5f, 3.f);
    UseRagdollBodies();
    if (Skin)
    {
        const FLinearColor Tones[] = {{1.f, 1.f, 1.f}, {.86f, .92f, .84f}, {.95f, .86f, .82f}, {.78f, .8f, .86f}};
        const FLinearColor Jackets[] = {{.53f,.71f,1.f}, {1.35f,.61f,.44f}, {.63f,.87f,.48f}, {1.15f,1.f,.86f}};
        Skin->SetVectorParameterValue(TEXT("Jacket"), Strain==EStrain::Screamer ? FLinearColor(.36f,.055f,.04f) :
            Strain==EStrain::Brute ? FLinearColor(.11f,.125f,.16f) : Jackets[R.RandRange(0,3)]);
        Skin->SetScalarParameterValue(TEXT("Seed"), PhaseOffset);
        Skin->SetVectorParameterValue(TEXT("Tint"), Tones[R.RandRange(0, 3)]);
        Skin->SetScalarParameterValue(TEXT("Pallor"), R.FRandRange(.2f, .55f));
        Skin->SetScalarParameterValue(TEXT("Grime"), R.FRandRange(.1f, .5f));
        Blood = R.FRandRange(.1f, .45f);
        Skin->SetScalarParameterValue(TEXT("Blood"), Blood);
    }
    if (Strain==EStrain::Sleeper && Death)
    {
        MakeLurker();
        AwareTimer=24;
        Play(Death,false);
        if (auto* Node=Cast<UInfectedAnim>(GetMesh()->GetAnimInstance()))
        {
            Node->Motion.Time=Death->GetPlayLength()-.03f;
            Node->Motion.Rate=0;
        }
        return;
    }
    if (Strain==EStrain::Screamer) { StartChasing(); return; }
    if (Kind != EZombieKind::Crawler && Scream && R.FRand() < .6f)
    {
        State = EState::Emerging;
        StateTime = 0.f;
        StateLength = Scream->GetPlayLength() * .9f;
        Play(Scream, false);
    }
    else StartChasing();
}

void ACampusZombie::MakeLurker()
{
    bAware = false;
    State = EState::Chasing;
    AwareTimer = FMath::FRandRange(8.f, 16.f);
    Play(Idle, true, FMath::FRandRange(.35f, .6f));
}

void ACampusZombie::MakeFeeder(const FVector& Victim)
{
    bAware = false;
    bFeeder = true;
    State = EState::Chasing;
    FeedAt = Victim;
    AwareTimer = 1e6f;
    SetActorRotation((Victim - GetActorLocation()).GetSafeNormal2D().Rotation() + FRotator(0, -36, 0));
    Play(Chomp ? Chomp : Idle, true, FMath::FRandRange(.6f, .85f));
}

// Records a hit where it landed on the rest-pose body, so the wound rides the skin (M_Infected Hit0..3).
void ACampusZombie::MarkWound(const FVector& Point, float Size)
{
    USkeletalMeshComponent* M = GetMesh();
    const USkeletalMesh* Asset = M ? M->GetSkeletalMeshAsset() : nullptr;
    if (!Skin || !Asset) return;
    const FName Bone = M->FindClosestBone(Point);
    const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
    int32 Index = Ref.FindBoneIndex(Bone);
    if (Index == INDEX_NONE) return;
    const FVector Local = M->GetBoneTransform(Index).InverseTransformPosition(Point);
    FTransform Rest = Ref.GetRefBonePose()[Index];
    while ((Index = Ref.GetParentIndex(Index)) != INDEX_NONE) Rest *= Ref.GetRefBonePose()[Index];
    const FVector At = Rest.TransformPosition(Local) * M->GetRelativeScale3D().Z;
    Skin->SetVectorParameterValue(FName(*FString::Printf(TEXT("Hit%d"), Wounds++ % 4)), FLinearColor(At.X, At.Y, At.Z, Size));
    WoundTurned(Point, Size, (Wounds - 1) % 4);
}

void ACampusZombie::MakeCorpse(FRandomStream& R)
{
    bCorpse = true;
    State = EState::Dying;
    Skull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCharacterMovement()->DisableMovement();
    GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
    UAnimSequence* Pose = R.FRand() < .5f || !Death2 ? Death : Death2;
    Play(Pose, false);
    if (auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance()))
        if (Pose) { Node->Motion.Time = Pose->GetPlayLength() - .02f; Node->Motion.Rate = 0; }
    if (Skin)
    {
        // A victim: living skin tone, soaked in blood.
        Skin->SetScalarParameterValue(TEXT("Pallor"), .05f);
        Skin->SetScalarParameterValue(TEXT("Grime"), .1f);
        Skin->SetScalarParameterValue(TEXT("Blood"), 1.f);
        Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.1f, 1.f, .95f));
    }
    Turn(R.RandHelper(1 << 20));
}

void ACampusZombie::StartChasing()
{
    State = EState::Chasing;
    StateTime = 0.f;
    Play(Moving ? Moving : Walk, true, MoveRate);
}

void ACampusZombie::Alert(bool bShriek)
{
    if (bAware || !IsAlive()) return;
    bAware = true;
    bFaithful = false;
    bFeeder = false;
    if (bShriek && Scream && Kind != EZombieKind::Crawler)
    {
        State = EState::Emerging;
        StateTime = 0.f;
        StateLength = Scream->GetPlayLength() * .8f;
        Play(Scream, false, 1.15f);
        AlertDelay = .45f; // a quick hit can silence the call
    }
    else StartChasing();
}

void ACampusZombie::TakeHit(float Damage, const FVector& From, const FVector& Point, bool bHeavy, bool bHead, bool bBlade)
{
    if (!IsAlive()) return;
    auto* GM = Mode(GetWorld());
    const FVector Dir = (Point - From).GetSafeNormal();
    if (GM)
    {
        GM->Sound(TEXT("Impact"), Point, .72f, FMath::FRandRange(.82f,1.13f));
        GM->Spray(Point, Dir + FVector(0, 0, .35f), 14 + int32(Damage * 9), bHeavy ? 620.f : 430.f);
        GM->Splat(GetActorLocation() + Dir * 60 + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 0.f),
                  FVector::UpVector, FMath::FRandRange(45.f, 85.f));
    }
    const bool bLegHit = Kind!=EZombieKind::Crawler && Point.Z<GetActorLocation().Z-24;
    const bool bSecondLeg = bLegHit && bLimp;
    if (bLegHit && !bLimp)
    {
        Speed*=.56f;
        bLimp=true;
    }
    Health -= Damage;
    Blood = FMath::Min(1.f, Blood + .1f + Damage * .05f);
    if (Skin) Skin->SetScalarParameterValue(TEXT("Blood"), Blood);
    MarkWound(Point, bBlade ? 11.f : bHeavy ? 9.f : Damage < 1.f ? 6.f : 7.5f);
    if (!bAware) Alert(false);
    if (Health <= 0)
    {
        const bool bSever = !(GM && GM->bLowGore) && (bHead || (bBlade && FMath::FRand() < .65f) || (bHeavy && Damage >= 3.f && FMath::FRand() < .5f));
        Die(Dir * (bHeavy ? 520.f : 330.f) + FVector(0, 0, bHeavy ? 220.f : 120.f), bSever);
        return;
    }
    RecoilFrom(Dir.GetSafeNormal2D(), bHeavy ? .65f : .32f, bHeavy ? 490.f : 265.f);
    if (bSecondLeg && Strain != EStrain::Brute) GoDown(Dir);
    else PhysicalHit(Point, Dir, (bHeavy ? 950.f : 570.f) * (bHead ? 1.3f : 1.f) * (Strain == EStrain::Brute ? .45f : 1.f),
                     bHeavy ? .75f : .5f);
}

void ACampusZombie::RecoilFrom(const FVector& Direction, float Duration, float Force)
{
    if (!bAware) Alert(false);
    DistractImmunity = 3;
    Lunge = AlertDelay = 0;
    LungeCooldown = 2;
    GetCharacterMovement()->MaxWalkSpeed = Speed;
    if (State != EState::Chasing || Playing != Moving) StartChasing();
    if (Strain==EStrain::Brute) { Duration*=.65f; Force*=.38f; }
    Stagger = StaggerLength = Duration;
    StaggerSide = FVector::DotProduct(Direction, GetActorRightVector());
    if (FMath::Abs(StaggerSide) < .22f) StaggerSide = FMath::RandBool() ? .4f : -.4f;
    SetRate(.18f);
    LaunchCharacter(Direction * Force + FVector(0,0,60), true, true);
}

void ACampusZombie::UpdatePose(float Dt, const FVector& Direction)
{
    auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance());
    if (!Node) return;
    auto& Pose = Node->Motion;
    const float T = GetWorld()->GetTimeSeconds() + PhaseOffset;
    const float Flinch = Stagger > 0 ? FMath::Sin(PI * FMath::Sqrt(1.f - Stagger / StaggerLength)) : 0;
    const float Turn = bAware ? FMath::Clamp(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, Direction.Rotation().Yaw), -48., 48.) : 0;
    const float Twitch = JerkTime > 0 ? FMath::Sin(PI * JerkTime / .34f) * TurnSide : 0;
    const bool bLow = Kind == EZombieKind::Crawler;
    const bool bStrike = State == EState::Attacking;
    const bool Vaulting=VaultCooldown>1 && GetCharacterMovement()->IsFalling();
    Pose.Climb=FMath::FInterpTo(Pose.Climb,Vaulting ? 1.f : 0.f,Dt,10);
    const bool Trace=!bLow && bAware && !bFeeder && GetCharacterMovement()->IsMovingOnGround()
        && Seen(.2f);
    for (int I=0;I<2;++I)
    {
        float Lift=0;
        if (Trace)
        {
            const FVector Foot=GetMesh()->GetBoneLocation(I ? TEXT("RightFoot") : TEXT("LeftFoot"));
            const float Floor=GetActorLocation().Z-GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            const FVector Origin(Foot.X,Foot.Y,Floor+28);
            FHitResult Result;
            FCollisionQueryParams Q;
            Q.AddIgnoredActor(this);
            if (GetWorld()->LineTraceSingleByChannel(Result,Origin,Origin-FVector(0,0,57),ECC_Visibility,Q)
                && Result.ImpactNormal.Z>.62)
            {
                const float Scale=FMath::Max(1.f,float(GetMesh()->GetComponentScale().Z));
                Lift=FMath::Clamp(float(Result.ImpactPoint.Z-Floor+2),-11.f,19.f)/Scale;
            }
        }
        Pose.FootLift[I]=FMath::FInterpTo(Pose.FootLift[I],Lift,Dt,18);
    }
    const float Snap = bStrike ? FMath::Max(0.f, 1.f - FMath::Abs(StateTime-StrikeTime)/.27f) : 0;
    const float Sway = FMath::Sin(T*2.2f);
    const float Lean = bLow ? 0.f : (bLimp ? -10.f : -3.f) - 3.f * FMath::Sin(PhaseOffset);
    const FRotator Torso(Lean + Flinch*21 - Snap*(bLow ? 0 : 7), Turn*.18f + Flinch*StaggerSide*31,
                         2*Sway - Flinch*StaggerSide*16 + (bLimp ? FMath::Sin(T*6)*7 : 0));
    const FRotator Gaze(2*Sway + Flinch*15 + (bLow ? 10*Snap : -5*Snap),
                        .62f*Turn + 6*FMath::Sin(T*1.3f) + Twitch*16, Twitch*12 + FMath::Sin(PhaseOffset)*5);
    Pose.Spine = FMath::RInterpTo(Pose.Spine, Torso, Dt, 19);
    Pose.Head = FMath::RInterpTo(Pose.Head, Gaze, Dt, 15);
    if (Skin)
    {
        const float Open = State == EState::Emerging ? 1.f : bFeeder ? .5f+.48f*FMath::Sin(T*8)
            : bStrike ? FMath::Clamp((StrikeTime-StateTime)*6,0.f,1.f) : .32f+.17f*Sway+.25f*Flinch;
        Jaw = FMath::FInterpTo(Jaw, Open, Dt, bStrike ? 19.f : 8.f);
        const FVector Up = (GetMesh()->GetBoneLocation(TEXT("HeadTop_End")) - GetMesh()->GetBoneLocation(TEXT("Head"))).GetSafeNormal();
        const FVector Shift = (Up + GetActorForwardVector()*.19f) * (1.55f - Jaw*2.85f) * GetActorScale3D().Z;
        Skin->SetVectorParameterValue(TEXT("JawOffset"), FLinearColor(Shift.X,Shift.Y,Shift.Z));
    }
}

void ACampusZombie::Die(const FVector& Fling, bool bSever)
{
    State = EState::Dying;
    if (Skin) Skin->SetVectorParameterValue(TEXT("JawOffset"), FLinearColor::Black);
    auto* GM = Mode(GetWorld());
    Skull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();
    const FVector Head = HeadLocation();
    if (bSever)
    {
        const FName HeadBone = FindBone(TEXT("head"), TEXT("end"));
        const FName Neck = FindBone(TEXT("neck"));
        if (HeadBone != NAME_None)
        {
            GetMesh()->HideBoneByName(HeadBone, PBO_None);
            if (GM)
            {
                if (HostFace) HostFace->HideBoneByName(TEXT("head"), PBO_None);
                GM->Spray(Head, Fling.GetSafeNormal() + FVector(0, 0, .9f), 70, 650.f);
                GM->Fountain(GetMesh(), Neck != NAME_None ? Neck : HeadBone, 2.4f);
            }
        }
    }
    React = 0.f;
    if (UPhysicsAsset* Body = GM ? GM->RagdollFor(GetMesh()) : nullptr)
        if (GetMesh()->GetPhysicsAsset() != Body) GetMesh()->SetPhysicsAsset(Body, true);
    if (Physical) Physical->ApplyPhysicalAnimationSettingsBelow(TEXT("Hips"), FPhysicalAnimationData(), true);
    if (GetMesh()->GetPhysicsAsset())
    {
        // Ragdoll: the body is thrown along the line of the blow. Freeze the clip so the
        // bones without bodies (hands, neck) keep their last pose instead of walking on.
        SetRate(0);
        GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
        GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
        GetMesh()->SetSimulatePhysics(true);
        GetMesh()->SetAllBodiesPhysicsBlendWeight(1.f);
        GetMesh()->SetEnableGravity(true);
        GetMesh()->WakeAllRigidBodies();
        GetMesh()->SetAllPhysicsLinearVelocity(Fling);
    }
    else Play(FMath::RandBool() || !Death2 ? Death : Death2, false);
    DeadTime = 0.f;
    if (GM)
    {
        GM->Pool(GetActorLocation() + Fling.GetSafeNormal2D() * 90, FMath::FRandRange(110.f, 170.f));
        GM->ZombieKilled(this);
        GM->TrimCorpses();
    }
    SetLifeSpan(90.f);   // safety net; corpses normally leave through BeginSink
}

// Bodies stay for half a minute, then sink into the ground (or vanish at once when out of view).
// The player is down: the nearest walk in and kneel. Returns true while this one is taking part.
bool ACampusZombie::TickFeast(float Dt, AStudentCharacter* Player)
{
    if (bFeeder) return true;
    if (!bAware || bWatcher || Kind == EZombieKind::Crawler || React > 0) return false;
    FVector Delta = Player->GetActorLocation() - GetActorLocation();
    if (FMath::Abs(Delta.Z) > 160) return false;
    Delta.Z = 0;
    if (Delta.Size() > 1500) return false;
    if (Delta.Size() < 146) { StopMoving(); MakeFeeder(Player->GetActorLocation()); return true; }
    if (Playing != Walk) Play(Walk, true, 1.f);
    State = EState::Chasing;
    GetCharacterMovement()->MaxWalkSpeed = 62.f;
    SetRate(FMath::Clamp(float(GetVelocity().Size2D()) / 32.f, .3f, 1.55f));
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Delta.Rotation(), Dt, 120.f));
    AddMovementInput(Delta.GetSafeNormal());
    return true;
}

void ACampusZombie::StopMoving()
{
    ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
}

void ACampusZombie::BeginSink()
{
    if (bSinking || bCorpse) return;
    bSinking = true;
    DeadTime = FMath::Max(DeadTime, 30.f);
    if (!Seen(1.f)) { Destroy(); return; }
    GetMesh()->SetCollisionResponseToAllChannels(ECR_Ignore);       // stop resting on the ground
    GetMesh()->SetEnableGravity(false);
    GetMesh()->WakeAllRigidBodies();
    SetLifeSpan(4.f);
}

void ACampusGameMode::TrimCorpses()
{
    // Keep the newest 16 ragdolls; older ones sink away.
    TArray<ACampusZombie*> Dead;
    for (auto* Z : Zombies) if (IsValid(Z) && !Z->IsAlive() && !Z->bCorpse && !Z->bSinking) Dead.Add(Z);
    Dead.Sort([](const ACampusZombie& A, const ACampusZombie& B) { return A.DeadTime > B.DeadTime; });
    for (int32 I = 0; I + 16 < Dead.Num(); ++I) Dead[I]->BeginSink();
}

void ACampusZombie::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!bTurnTried) Turn(GetUniqueID());
    TickTurned();
    if (State == EState::Dying)
    {
        if (bCorpse) return;
        DeadTime += Dt;
        if (bSinking)
        {
            GetMesh()->SetAllPhysicsLinearVelocity(FVector(0, 0, -22.f));
            GetMesh()->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
            return;
        }
        TickFloat(Dt);
        if (DeadTime > (bInWater ? 60.f : 30.f)) BeginSink();
        else if (!bInWater && DeadTime > 6.f && DeadTime - Dt <= 6.f && GetMesh()->IsSimulatingPhysics())
            GetMesh()->PutAllRigidBodiesToSleep();   // settled: stop twitching on the ground
        return;
    }
    TickReact(Dt);
    if (Charles::InBasin(GetActorLocation().X) && GetActorLocation().Z < Charles::WaterZ - 30)
    {
        if (auto* G = Mode(GetWorld())) G->Splash(GetActorLocation(), 1.f);
        Die(GetVelocity() * .3f, false);
        return;
    }
    StateTime += Dt;
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* GM = Mode(GetWorld());
    if (!Player || !GM || GM->Frozen() || GM->HoldsForCinematic(this) || Player->Health <= 0 || GM->bWon)
    {
        if (Player && GM && Player->Health <= 0 && !GM->Frozen() && TickFeast(Dt, Player)) return;
        ConsumeMovementInputVector();
        GetCharacterMovement()->StopMovementImmediately();
        if (bAware && State != EState::Emerging && Playing != Idle && Kind != EZombieKind::Crawler) Play(Idle, true);
        if (State == EState::Chasing) StateTime = 0.f;
        return;
    }
    FVector Delta = Player->GetActorLocation() - GetActorLocation();
    Delta.Z = 0;
    const float Distance = Delta.Size();
    const bool bLow = Kind == EZombieKind::Crawler;
    BreathTimer -= Dt;
    DistractImmunity -= Dt;
    if (Distance < 1900 && BreathTimer <= 0)
    {
        BreathTimer = FMath::FRandRange(3.8f,7.f);
        GM->Sound(TEXT("Rasp"), HeadLocation(), bAware ? .34f : .18f, .88f + .16f*FMath::Sin(PhaseOffset));
    }
    const bool bLured = DistractImmunity <= 0 && GM->FlareTime > 0 && GM->bLanded && Distance > 220 && State == EState::Chasing
        && FVector::Dist2D(GetActorLocation(), GM->FlareAt) < 2500;
    if (bLured) Delta = GM->FlareAt - GetActorLocation();
    else if (Way.Num())
    {
        if (Distance < 260) Way.Reset();
        else if (FVector::Dist2D(GetActorLocation(), Way[0]) < 80) Way.RemoveAt(0);
        if (Way.Num()) Delta = Way[0] - GetActorLocation();
    }
    const FVector Direction = Delta.GetSafeNormal2D();
    if (Strain==EStrain::Sleeper && !bAware)
    {
        if (Distance<485 || (AwareTimer-=Dt)<=0) Alert(false);
        return;
    }
    if (bFaithful) { UpdatePose(Dt, GetActorForwardVector()); return; }
    UpdatePose(Dt, Direction);
    CallCooldown-=Dt;
    VaultCooldown-=Dt;

    if (bWatcher)
    {
        SetActorRotation(FRotator(0, Direction.Rotation().Yaw, 0));
        return;
    }
    if (!bAware)
    {
        // Lurking or feeding: notices the player by proximity, by sight, or eventually by scent.
        AwareTimer -= Dt;
        FHitResult Sight;
        FCollisionQueryParams Q;
        Q.AddIgnoredActor(this);
        Q.AddIgnoredActor(Player);
        const bool bSees = Distance < 2600.f && FVector::DotProduct(GetActorForwardVector(), Direction) > .2f
            && !GetWorld()->LineTraceSingleByChannel(Sight, GetActorLocation() + FVector(0, 0, 60), Player->GetActorLocation(), ECC_Visibility, Q);
        if (Distance < (bFeeder ? 850.f : 1500.f) || bSees || AwareTimer <= 0 || GM->Phase == ACampusGameMode::EPhase::Barricade)
        {
            Alert(true);
            return;
        }
        return;
    }
    if (Stagger > 0)
    {
        Stagger -= Dt;
        ConsumeMovementInputVector();
        if (Stagger <= 0) SetRate(MoveRate);
        return;
    }
    const float Facing = FVector::DotProduct(GetActorForwardVector(), Direction);
    if (Strain==EStrain::Screamer && Scream && State==EState::Chasing &&
        !bLured && CallCooldown<=0 && Distance<1700 && Distance>220)
    {
        CallCooldown=17;
        AlertDelay=.94f;
        State=EState::Emerging;
        StateTime=0;
        StateLength=1.65f;
        Play(Scream,false,1.08f);
        GM->Notify(TEXT("SCREAMER    Interrupt the call with a hit!"));
    }
    if (State == EState::Emerging)
    {
        SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Direction.Rotation(), Dt, 148.f));
        if (AlertDelay > 0 && (AlertDelay -= Dt) <= 0)
        {
            GM->Sound(TEXT("Cry"), HeadLocation(), .57f, FMath::FRandRange(.82f,1.06f));
            GM->AlertNear(GetActorLocation(), 2200.f);
            if (Strain==EStrain::Screamer) GM->CallPack(GetActorLocation());
        }
        if (StateTime >= StateLength) StartChasing();
        return;
    }
    if (State == EState::Attacking)
    {
        // Commit to the strike. A late sidestep or a jump over a crawler can dodge it.
        if (StateTime < StrikeTime*.6f)
            SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Direction.Rotation(), Dt, 155.f));
        if (!bStruck && StateTime >= StrikeTime)
        {
            bStruck = true;
            FHitResult Hit;
            FCollisionQueryParams Params;
            Params.AddIgnoredActor(this);
            const float Height = Player->GetActorLocation().Z - GetActorLocation().Z;
            if (Distance < (bLow ? 138.f : 165.f) && Facing > .48f && FMath::Abs(Height) < (bLow ? 93 : 125)
                && (!GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), Player->GetActorLocation(),
                ECC_Visibility, Params) || Hit.GetActor() == Player))
            {
                GM->Sound(TEXT("Impact"), Player->GetActorLocation(), .69f, .8f);
                Player->Hurt(Bite);
                if (Playing==NeckBite && !Player->bGodMode) Player->Held=1.16f;
                GM->Spray(Player->GetActorLocation() + FVector(0, 0, bLow ? -62 : 45) - Direction * 20,
                          -Direction + FVector(0, 0, .4f), 16, 300.f);
            }
        }
        if (StateTime >= StateLength) StartChasing();
        return;
    }
    if (bLured && Delta.Size2D() < 155)
    {
        Lunge = 0;
        GetCharacterMovement()->MaxWalkSpeed = Speed;
        SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Direction.Rotation(), Dt, 145.f));
        if (!bLow && Playing != Idle) Play(Idle, true, .87f);
        if (bLow) SetRate(.21f);
        return;
    }
    if (!GM->AttacksAllowed() && Distance < 420.f)
    {
        // On camera (or just after the cut) the infected close in but hold short of the player.
        ConsumeMovementInputVector();
        GetCharacterMovement()->StopMovementImmediately();
        SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Direction.Rotation(), Dt, 120.f));
        if (!bLow && Playing != Idle) Play(Idle, true, 1.f);
        return;
    }
    if (!bLured && Distance < (bLow ? 113.f : 129.f) && Facing > .63f)
    {
        const bool bGrab = !bLow && NeckBite && Distance < 118 && (Strain==EStrain::Brute || FMath::FRand() < .35f);
        State = EState::Attacking;
        StateTime = 0;
        bStruck = false;
        Lunge = 0;
        LungeCooldown = 2;
        GetCharacterMovement()->MaxWalkSpeed = Speed;
        GetCharacterMovement()->StopMovementImmediately();
        StateLength = bLow ? 1.38f : bGrab ? 2.f : FMath::FRandRange(1.55f,1.84f);
        StrikeTime = bLow ? .47f : bGrab ? .92f : .84f;
        GM->Sound(TEXT("Snap"), HeadLocation(), .54f, FMath::FRandRange(.78f,1.14f));
        if (bLow) Play(CrawlRun, false, .95f);
        else Play(bGrab ? NeckBite : Swipe, false, bGrab ? 1.36f : 1.25f);
        return;
    }
    JerkTime = FMath::Max(0.f, JerkTime-Dt);
    if ((JerkTimer -= Dt) <= 0)
    {
        JerkTimer = FMath::FRandRange(1.7f,4.6f);
        JerkTime = .34f;
    }
    LungeCooldown -= Dt;
    Lunge = FMath::Max(0.f, Lunge-Dt);
    if (!bLured && Kind == EZombieKind::Walker && LungeCooldown <= 0 && Distance > 290 && Distance < 520 &&
        Facing > .9f && FMath::FRand() < Dt * 1.65f)
    {
        Lunge = .7f;
        LungeCooldown = FMath::FRandRange(3.f,6.f);
    }
    // Root displacements measured at 180 cm: walk 128 cm / 4.03 s,
    // run 230 / .8, prone crawl 209 / 5.13, scramble 135 / .67.
    const bool bRush = Lunge > 0 || (Kind == EZombieKind::Walker && (Delta.Size2D() > 520 || bLured));
    const bool bScramble = bLow && (Moving == CrawlRun || Delta.Size2D() > 730);
    UAnimSequence* Gait = bScramble ? CrawlRun : bRush ? Run : Moving;
    const bool Watched=Strain==EStrain::Stalker && Distance>390 && !bLured
        && FVector::DotProduct(Player->GetActorForwardVector(),Direction)<-.72;
    const float Target = Watched ? 74.f : Lunge > 0 ? (bLimp ? 212.f : 430.f) : Gait == Walk ? Speed * .215f :
        bScramble && Moving == Crawl ? 159.f : Speed;
    GetCharacterMovement()->MaxWalkSpeed = Target * FMath::Clamp(.5f + Facing, .15f, 1.f);
    const float Stride = (Gait == Run ? 288.f : Gait == Walk ? 32.f : Gait == Crawl ? 41.f : 202.f) * GetActorScale3D().Z;
    StepDistance += float(GetVelocity().Size2D()) * Dt;
    if (StepDistance >= (Gait == Run ? 115 : bLow ? 65 : 38))
    {
        StepDistance = 0;
        if (Distance < 1300) GM->Sound(TEXT("Step"), GetActorLocation(), bLow ? .18f : .28f, FMath::FRandRange(.8f,1.12f));
    }
    Pace = FMath::FInterpTo(Pace, FMath::Clamp(float(GetVelocity().Size2D()) / Stride, .14f, 1.55f), Dt, 12.f);
    if (Playing != Gait) Play(Gait, true, Pace);
    else SetRate(Pace);
    // Steering: short obstacle feelers plus separation so the horde fans out instead of stacking.
    FVector Move = Direction;
    if (!bLured && Distance>310 && Distance<1350 && (Strain==EStrain::Hunter || Strain==EStrain::Stalker))
    {
        if (Strain==EStrain::Hunter && CallCooldown<=0)
        {
            GM->AlertNear(GetActorLocation(),1200);
            CallCooldown=5;
        }
        Move+=FVector(-Direction.Y,Direction.X,0)*TurnSide*(Watched ? 1.45f : .58f);
    }
    FHitResult Obstacle;
    FCollisionQueryParams Params;
    Params.AddIgnoredActor(this);
    Params.AddIgnoredActor(Player);
    for (auto* Z : GM->Zombies) if (IsValid(Z)) Params.AddIgnoredActor(Z);
    StuckTime = GetVelocity().Size2D() < 10 ? StuckTime + Dt : 0;
    if (StuckTime > 1.25f) { TurnSide *= -1; StuckTime = 0; }
    if (GetWorld()->SweepSingleByChannel(Obstacle, GetActorLocation(), GetActorLocation() + Direction * 120,
        FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(25), Params))
    {
        if (Strain==EStrain::Brute && GM->Cover.RemoveSingleSwap(Obstacle.GetActor()))
        {
            GM->Sound(TEXT("Impact"),Obstacle.ImpactPoint,1,.65f);
            Obstacle.GetActor()->Destroy();
            return;
        }
        if (!bLow && Strain!=EStrain::Brute && VaultCooldown<=0 && GetCharacterMovement()->IsMovingOnGround()
            && !GM->Cover.Contains(Obstacle.GetActor()))
        {
            const FVector High=GetActorLocation()+FVector(0,0,70);
            if (!GetWorld()->SweepTestByChannel(High,High+Direction*170,FQuat::Identity,ECC_Pawn,
                FCollisionShape::MakeSphere(22),Params))
            {
                VaultCooldown=2;
                LaunchCharacter(Direction*265+FVector(0,0,545),true,true);
                return;
            }
        }
        FVector Tangent(-Obstacle.ImpactNormal.Y, Obstacle.ImpactNormal.X, 0);
        const float Along = FVector::DotProduct(Tangent, Direction);
        if (FMath::Abs(Along) > .3f) TurnSide = FMath::Sign(Along);
        Move = Tangent * TurnSide + Obstacle.ImpactNormal.GetSafeNormal2D() * .14f;
    }
    for (auto* Other : GM->Zombies)
    {
        if (Other == this || !IsValid(Other) || !Other->IsAlive()) continue;
        const FVector Away = GetActorLocation() - Other->GetActorLocation();
        const float D = Away.Size2D();
        if (D < 120.f && D > 1.f) Move += Away.GetSafeNormal2D() * (1.f - D / 120.f) * 1.2f;
    }
    AddMovementInput(Move.GetSafeNormal2D());
}

// ================================================================== pickups
ACampusPickup::ACampusPickup()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RootComponent = Mesh;
    Glint = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glint"));
    Glint->SetupAttachment(Mesh);
    Glint->SetMobility(EComponentMobility::Movable);
    Glint->SetLightColor(FLinearColor(.8f, .88f, 1.f));
    Glint->SetIntensity(140.f);
    Glint->SetAttenuationRadius(180.f);
    Glint->SetCastShadows(false);
}

void ACampusPickup::Setup(EPickup InKind, EWeapon InWeapon, float RespawnSeconds)
{
    Kind = InKind;
    WeaponKind = InWeapon;
    Respawn = RespawnSeconds;
    const TCHAR* PropName = Kind == EPickup::Health ? TEXT("medical_box") : Kind == EPickup::Ammo ? TEXT("ammo_box") : WeaponSpec(WeaponKind).Prop;
    UStaticMesh* M = FCString::Strchr(PropName, TEXT('/')) ? LoadObject<UStaticMesh>(nullptr, PropName) : Hero::Prop(PropName);
    Mesh->SetStaticMesh(M);
    if (!M) return;
    // Lay the item flat on the snow: its thinnest axis points up.
    const FBox B = M->GetBoundingBox();
    FVector Thin = FVector::ZeroVector;
    Thin[ShortAxis(B.GetExtent())] = 1;
    const FQuat Q = FQuat(FVector::UpVector, FMath::FRandRange(0.f, 2 * PI)) * FQuat::FindBetweenNormals(Thin, FVector::UpVector);
    const FBox Rotated = B.TransformBy(FTransform(Q));
    FVector P = GetActorLocation();
    P.Z += -9.f - Rotated.Min.Z;
    SetActorLocationAndRotation(P, Q);
    Glint->SetWorldLocation(GetActorLocation() + FVector(0, 0, 60));
}

void ACampusPickup::Tick(float Dt)
{
    Super::Tick(Dt);
    if (bReserved) return;
    if (Hidden > 0)
    {
        Hidden -= Dt;
        if (Hidden <= 0) { SetActorHiddenInGame(false); Glint->SetVisibility(true); }
        return;
    }
    Glint->SetIntensity(110.f + 50.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 3.f));
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* GM = Mode(GetWorld());
    if (!Player || !GM || !Player->CanAct()) return;
    const FVector D = Player->GetActorLocation() - GetActorLocation();
    if (D.Size2D() > 115.f || FMath::Abs(D.Z) > 180.f) return;
    switch (Kind)
    {
    case EPickup::Health:
        if (Player->Health >= 100) return;
        Player->Health = FMath::Min(100.f, Player->Health + 40.f);
        GM->Notify(TEXT("+40 HEALTH"));
        break;
    case EPickup::Ammo:
        Player->Ammo += 12;
        GM->Notify(TEXT("+12 ROUNDS"));
        break;
    case EPickup::Weapon:
        if (Player->Owned[int32(WeaponKind)] && !WeaponSpec(WeaponKind).bRanged) return;
        Player->Give(WeaponKind);
        GM->Notify(FString(WeaponSpec(WeaponKind).Name));
        break;
    }
    GM->Sound(TEXT("Supply"), GetActorLocation(), .32f);
    Consume();
}

void ACampusPickup::Consume()
{
    bReserved = false;
    if (Respawn > 0) { Hidden = Respawn; SetActorHiddenInGame(true); Glint->SetVisibility(false); }
    else Destroy();
}

// ================================================================== game mode
ACampusGameMode::ACampusGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = AStudentCharacter::StaticClass();
    HUDClass = ACampusHUD::StaticClass();
}

void ACampusGameMode::StartPlay()
{
    for (const TCHAR* Name : {TEXT("Step"), TEXT("Supply"), TEXT("Flare"), TEXT("Splash"), TEXT("DogPant")})
        Effects.Add(Name, FieldAudio::Load(Name, true));
    for (const TCHAR* Name : {TEXT("Cry"), TEXT("Rasp"), TEXT("Impact"), TEXT("Snap"), TEXT("Pistol"),
                              TEXT("Carbine"), TEXT("Swing"), TEXT("Stroke"), TEXT("DogBark"), TEXT("DogGrowl")})
    {
        const int32 Start = Takes.Num();
        for (int32 I = 0; I < 4; ++I)
            if (auto* Clip = FieldAudio::Load(FString::Printf(TEXT("%s%d"), Name, I))) Takes.Add(Clip);
        Effects.Add(Name, Takes.Num() > Start ? Takes[Start] : FieldAudio::Load(Name, true));
        if (Takes.Num() > Start) TakeRanges.Add(Name, FTakeRange{Start, Takes.Num() - Start, 0});
    }
    Effects.Add(TEXT("Explosion"), FieldAudio::Load(TEXT("Explosion")));
    UE_LOG(LogTemp, Display, TEXT("Gameplay audio loaded %d alternate takes across %d events, dedicated blast %d"),
        Takes.Num(), TakeRanges.Num(), Effects.FindRef(TEXT("Explosion")) != nullptr);
    Falloff = NewObject<USoundAttenuation>(this);
    Falloff->Attenuation.bSpatialize = true;
    Falloff->Attenuation.AttenuationShapeExtents = FVector(140);
    Falloff->Attenuation.FalloffDistance = 2350;
    BlastFalloff = NewObject<USoundAttenuation>(this);
    BlastFalloff->Attenuation = Falloff->Attenuation;
    BlastFalloff->Attenuation.FalloffDistance = 8500;
    Rand.Initialize(1225);
    bCapture = FParse::Value(FCommandLine::Get(), TEXT("HeroShot="), ShotPath);
    if ((bCapture && !FParse::Param(FCommandLine::Get(),TEXT("StoryHUD"))) || FParse::Param(FCommandLine::Get(),TEXT("Waves")) || FParse::Param(FCommandLine::Get(),TEXT("VerifyInfected"))
        || FParse::Param(FCommandLine::Get(),TEXT("VerifyCourtPhysics")) || FParse::Param(FCommandLine::Get(),TEXT("VerifyCinematics")) || FParse::Param(FCommandLine::Get(),TEXT("VerifyRagdoll")) || FParse::Param(FCommandLine::Get(),TEXT("VerifyWater")) || FParse::Param(FCommandLine::Get(),TEXT("Trailer"))) Run=ERun::Waves;
    if (FParse::Param(FCommandLine::Get(),TEXT("Explore"))) Run=ERun::Explore;
    if (UGameplayStatics::HasOption(OptionsString,TEXT("Run"))) Run=ERun(FMath::Clamp(FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString,TEXT("Run"))),0,2));
    for (const TCHAR* Name : {TEXT("Heavy"),TEXT("Hollow"),TEXT("Caller")})
        Variants.Add(LoadObject<USkeletalMesh>(nullptr,*FString::Printf(TEXT("/Game/Characters/Zombie/SK_%s.SK_%s"),Name,Name)));
    BuildCampus();
    Super::StartPlay();
    ResetRound();
}

void ACampusGameMode::Sound(FName Name, const FVector& At, float Gain, float Pitch)
{
    TrailerEvent(Name, At, Gain, Pitch);
    USoundWave* Sample = Effects.FindRef(Name);
    if (FTakeRange* Range = TakeRanges.Find(Name))
    {
        Sample = Takes[Range->Start + Range->Next];
        Range->Next = (Range->Next + 1) % Range->Count;
    }
    const bool bBlast = Name == TEXT("Explosion");
    if (bBlast && !Sample) { Sample = Effects.FindRef(TEXT("Impact")); Pitch = .32f; }
    if (Sample)
        UGameplayStatics::PlaySoundAtLocation(this, Sample, At, Gain, Pitch, 0, bBlast ? BlastFalloff : Falloff);
}

void ACampusGameMode::TrailerEvent(FName Name, const FVector& At, float Gain, float Pitch)
{
    static const bool bTrailer = FParse::Param(FCommandLine::Get(), TEXT("Trailer"));
    if (!bTrailer) return;
    // Engine frame, name, gain, pitch, distance from the lens and left/right pan (-1..1).
    FVector Eye = At, Right = FVector::RightVector;
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
    {
        Eye = PC->PlayerCameraManager->GetCameraLocation();
        Right = PC->PlayerCameraManager->GetCameraRotation().Quaternion().GetRightVector();
    }
    const FVector To = At - Eye;
    TrailerEvents += FString::Printf(TEXT("%llu %s %.3f %.3f %.0f %.2f\n"), (unsigned long long)GFrameCounter, *Name.ToString(),
        Gain, Pitch, To.Size(), To.Size() > 1 ? FVector::DotProduct(To.GetSafeNormal(), Right) : 0.f);
}

bool ACampusGameMode::Frozen() const { return (bCapture && !bCaptureLive) || (Run == ERun::Story && InCinematic()); }

void ACampusGameMode::BuildCampus()
{
    UWorld* W = GetWorld();
    // The campaign opens on the last good day, which is this campus built differently. Automated runs go straight to the night.
    const bool bAsked = UGameplayStatics::HasOption(OptionsString, TEXT("DayOne")), bNight = UGameplayStatics::HasOption(OptionsString, TEXT("Night"));
    Hero::bDayOne = !bNight && (bAsked || FParse::Param(FCommandLine::Get(), TEXT("DayOne"))
        || (Run == ERun::Story && !bCapture && !FApp::IsUnattended() && !FApp::IsBenchmarking() && !FParse::Param(FCommandLine::Get(), TEXT("NightOnly"))));
    Fear = LoadObject<UAnimSequence>(nullptr, TEXT("/MetaHumanCharacter/Optional/Animation/TemplateAnimations/Expression_Loops/FearA/mhc_mh002_fmn_f_facialloop_fear_f_s001.mhc_mh002_fmn_f_facialloop_fear_f_s001"), nullptr, LOAD_Quiet | LOAD_NoWarn);
    const FLinearColor SnowColor(.72f, .81f, .92f), Stone(.55f, .52f, .44f);
    // Base plate beneath the sculpted snow; the terrain mesh sits just above it.
    // City ground (streets, lots) under the whole campus; the court's sculpted ground sits on top.
    if (auto* Base = Shape(W, TEXT("Cube"), FVector(58425, 0, -80), FVector(1431.5, 2600, 1), SnowColor))   // stops at Memorial Drive
        Base->GetStaticMeshComponent()->SetMaterial(0, Hero::Mat(TEXT("MI_Asphalt")));
    // City survey model roofs and facades share one coordinate frame.
    #include "CampusSurvey.inl"
    auto* Architecture = W->SpawnActor<AActor>();
    auto* Shell = NewObject<UProceduralMeshComponent>(Architecture);
    Architecture->SetRootComponent(Shell);
    Shell->RegisterComponent();
    Shell->bUseComplexAsSimpleCollision = true;
    struct FWall { FVector A, B, C, Normal; };
    TArray<FWall> Walls;
    // Split the survey into its buildings (connected pieces of the GIS mesh) so each gets its own
    // facade and roof: the limestone Maclaurin group around the court, then brick, concrete and
    // buff blocks; tar, dark and light membrane roofs.
    constexpr int32 NumPos = UE_ARRAY_COUNT(Positions);
    TArray<int32> Parent;
    Parent.SetNum(NumPos);
    for (int32 I = 0; I < NumPos; ++I) Parent[I] = I;
    auto Root = [&](int32 X) { while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; } return X; };
    {
        TMap<FIntVector, int32> Seen;
        for (int32 I = 0; I < NumPos; ++I)
        {
            const FIntVector Key(FMath::RoundToInt(Positions[I].X), FMath::RoundToInt(Positions[I].Y), FMath::RoundToInt(Positions[I].Z));
            if (const int32* J = Seen.Find(Key)) Parent[Root(I)] = Root(*J); else Seen.Add(Key, I);
        }
        for (int32 I = 0; I < UE_ARRAY_COUNT(Triangles); I += 3)
        {
            Parent[Root(Triangles[I + 1])] = Root(Triangles[I]);
            Parent[Root(Triangles[I + 2])] = Root(Triangles[I]);
        }
    }
    struct FBuilding { FBox Box = FBox(ForceInit); int32 Facade = 0, Roof = 0; };
    TMap<int32, FBuilding> Buildings;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Triangles); I += 3)
        for (int32 J = 0; J < 3; ++J) Buildings.FindOrAdd(Root(Triangles[I])).Box += Positions[Triangles[I + J]];
    for (auto& Pair : Buildings)
    {
        FBuilding& B = Pair.Value;
        const FVector C = B.Box.GetCenter();
        const uint32 H = HashCombine(GetTypeHash(Pair.Key), 0x9e3779b9u);
        const bool bMaclaurin = C.X > -11000 && C.X < 9500 && FMath::Abs(C.Y) < 7500;
        B.Facade = bMaclaurin ? 0 : (H % 100 < 45 ? 1 : H % 100 < 80 ? 2 : 3);
        B.Roof = (H / 100) % 10 < 4 ? 0 : (H / 100) % 10 < 7 ? 1 : 2;
    }
    // Sections: walls 0 limestone (court), 1 brick, 2 concrete, 3 buff; roofs 4 tar, 5 dark, 6 light.
    TArray<FVector> SV[7], SN[7];
    TArray<int32> SF[7];
    TArray<FVector2D> SUV[7];
    struct FRoofTri { FVector A, B, C; double Area; };
    TMap<int32, TArray<FRoofTri>> Roofs;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Triangles); I += 3)
    {
        const FVector A = Positions[Triangles[I]], B = Positions[Triangles[I+1]], C = Positions[Triangles[I+2]];
        const FVector Mid = (A + B + C) / 3;
        // Only Building 10 is assembled here; its neighbours come from Hero::NearBuildings.
        if (Mid.X < 2950 || Mid.X > 8460 || FMath::Abs(Mid.Y) > 2580) continue;
        // The survey's faceted drum is replaced by the hand-built round one below.
        if (FVector2D(Mid.X - 6500, Mid.Y).Size() < 2000 && Mid.Z > 2475) continue;
        const FVector Normal = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
        const int32 Id = Root(Triangles[I]);
        const FBuilding& Bld = Buildings[Id];
        const bool bRoof = FMath::Abs(Normal.Z) > .7f;
        if (!bRoof && FMath::Abs(Normal.Z) < .15f && FVector::CrossProduct(B - A, C - A).Size() * .5 > 160000.0 && Bld.Facade == 0)
            Walls.Add({A, B, C, Normal});
        if (bRoof && Mid.Z > 600)
            Roofs.FindOrAdd(Id).Add({A, B, C, FVector::CrossProduct(B - A, C - A).Size() * .5});
        const int32 Sec = bRoof ? 4 + Bld.Roof : Bld.Facade;
        for (const FVector& P : {A, B, C})
        {
            SF[Sec].Add(SV[Sec].Add(P)); SN[Sec].Add(Normal);
            SUV[Sec].Add(FVector2D(0, 0));
        }
    }
    const TCHAR* SectionMats[] = {TEXT("MI_Ashlar"), TEXT("MI_FacadeBrick"), TEXT("MI_FacadeModern"), TEXT("MI_FacadeLimestone"), TEXT("MI_Asphalt")};
    for (int32 K = 0; K < 7; ++K)
    {
        if (!SV[K].Num()) continue;
        Shell->CreateMeshSection_LinearColor(K, SV[K], SF[K], SN[K], SUV[K], {}, {}, true);
        Shell->SetMaterial(K, K < 5 ? Hero::Mat(SectionMats[K])
            : Hero::Paint(Architecture, K == 5 ? FLinearColor(.045f, .045f, .048f) : FLinearColor(.36f, .36f, .35f), 0.f, K == 5 ? .7f : .9f));
    }
    // Rooftop plant: the AC units, penthouses, vent stacks, skylights and masts every flat roof carries.
    // The Dome and the story's rooftop helipad stay clear.
    {
        Hero::FMeshData Plant, Grille, Pent, Sky, Mast;
        FRandomStream Rr(1861);
        const FVector2D Keep[] = {{6500, 0}, {-14200, -13700}, {-23180, -19060}};
        for (auto& Pair : Roofs)
        {
            const TArray<FRoofTri>& List = Pair.Value;
            double Total = 0;
            for (const FRoofTri& T : List) Total += T.Area;
            if (Total < 150000.0) continue;
            const int32 Count = FMath::Clamp(int32(Total / 350000.0), 1, 90);
            for (int32 Unit = 0; Unit < Count; ++Unit)
            {
                double Pick = Rr.FRand() * Total;
                const FRoofTri* T = &List[0];
                for (const FRoofTri& Cand : List) { T = &Cand; if ((Pick -= Cand.Area) <= 0) break; }
                float U = Rr.FRand(), Vv = Rr.FRand();
                if (U + Vv > 1) { U = 1 - U; Vv = 1 - Vv; }
                const FVector Centre = (T->A + T->B + T->C) / 3;
                const FVector P = FMath::Lerp(Centre, T->A + (T->B - T->A) * U + (T->C - T->A) * Vv, .8);
                bool bClear = false;
                for (const FVector2D& K : Keep) bClear |= FVector2D::Distance(FVector2D(P), K) < (K.X == 6500 ? 2300 : 1600);
                if (bClear) continue;
                const float Roll = Rr.FRand();
                if (Roll < .5f)
                {
                    const FVector Half(Rr.FRandRange(55.f, 110.f), Rr.FRandRange(40.f, 70.f), Rr.FRandRange(45.f, 70.f));
                    Plant.Box(P + FVector(0, 0, Half.Z + 8), Half);
                    Plant.Box(P + FVector(0, 0, 4), FVector(Half.X + 6, Half.Y + 6, 4));
                    if (Half.X > 80)
                        for (int32 F : {-1, 1})
                            Grille.Tube(P + FVector(F * Half.X * .5f, 0, Half.Z * 2 + 8), P + FVector(F * Half.X * .5f, 0, Half.Z * 2 + 12), 32, 32, 14, true);
                    else
                        Grille.Tube(P + FVector(0, 0, Half.Z * 2 + 8), P + FVector(0, 0, Half.Z * 2 + 12), 34, 34, 14, true);
                }
                else if (Roll < .65f && Total > 2500000.0)
                {
                    const FVector Half(Rr.FRandRange(220.f, 380.f), Rr.FRandRange(160.f, 260.f), Rr.FRandRange(130.f, 190.f));
                    Pent.Box(P + FVector(0, 0, Half.Z), Half);
                    Pent.Box(P + FVector(0, 0, Half.Z * 2 + 6), FVector(Half.X + 12, Half.Y + 12, 6));
                    Grille.Box(P + FVector(Half.X + 2, 0, Half.Z * 1.2f), FVector(2, Half.Y * .6f, Half.Z * .45f));
                }
                else if (Roll < .82f)
                {
                    for (int32 K = 0; K < 3; ++K)
                    {
                        const FVector B = P + FVector(Rr.FRandRange(-90.f, 90.f), Rr.FRandRange(-90.f, 90.f), 0);
                        const float Hgt = Rr.FRandRange(80.f, 190.f), R = Rr.FRandRange(9.f, 20.f);
                        Plant.Tube(B, B + FVector(0, 0, Hgt), R, R, 10, true);
                        Grille.Tube(B + FVector(0, 0, Hgt), B + FVector(0, 0, Hgt + 14), R * 1.6f, R * 1.2f, 10, true);
                    }
                }
                else if (Roll < .95f)
                {
                    // A row of sawtooth skylights.
                    for (int32 K = 0; K < 4; ++K)
                    {
                        const FVector B = P + FVector(K * 150.f - 225.f, 0, 0);
                        Sky.Box(B + FVector(0, 0, 32), FVector(62, 170, 30));
                        Plant.Box(B + FVector(64, 0, 34), FVector(5, 174, 34));
                    }
                }
                else
                {
                    Mast.Tube(P, P + FVector(0, 0, Rr.FRandRange(450.f, 900.f)), 7, 4, 8, true);
                    Mast.Box(P + FVector(0, 0, 300), FVector(55, 3, 3));
                    Mast.Box(P + FVector(0, 0, 420), FVector(3, 40, 3));
                }
            }
        }
        AActor* Roofline = Hero::NewActor(W);
        Hero::Emit(Roofline, Plant, Hero::Paint(Roofline, FLinearColor(.2f, .205f, .21f), .45f, .55f), false);
        Hero::Emit(Roofline, Grille, Hero::Paint(Roofline, FLinearColor(.03f, .03f, .032f), .3f, .6f), false);
        Hero::Emit(Roofline, Pent, Hero::Paint(Roofline, FLinearColor(.22f, .21f, .2f), 0.f, .9f), false);
        Hero::Emit(Roofline, Sky, Hero::Mat(TEXT("M_Glass")), false);
        Hero::Emit(Roofline, Mast, Hero::Paint(Roofline, FLinearColor(.08f, .08f, .085f), .7f, .4f), false);
    }
    // The Great Dome, proportioned from photographs of Building 10 (drum radius R = 17.8 m; the
    // dome rises 0.8 R above the drum's base). From the bottom: a plain ashlar drum with the MCMXVI
    // tablet, a frieze of upright panels, a projecting cornice, a set-back upper drum, a lead and
    // copper lip, five stepped rings, the shallow stone saucer and the green-rimmed oculus.
    {
        // Seated 5.6 m above Building 10's roof (2459 cm): from roof to oculus the dome rises 0.56 of its
        // diameter, as measured from photographs taken at roof level.
        const FVector DomeO(6500, 0, 3019);
        Hero::FMeshData Ashlar, Lead, Copper, Openings;
        const FVector2D Drum[] = {{1795,0},{1795,30},{1780,30},{1780,410},{1790,415},{1790,425},{1782,425},
            {1782,585},{1795,590},{1800,605},{1830,625},{1848,650},{1852,690},{1840,700},{1600,700},{1570,705},
            {1565,710},{1565,915}};
        Ashlar.Lathe(DomeO, Drum, 160);
        // Below it, down to the roof: a plinth band pierced by a ring of small square windows, a ledge,
        // and the lower part of the plain drum. (The city survey's faceted 12-sided drum is skipped above.)
        const FVector2D Lower[] = {{1840, -560}, {1840, -235}, {1852, -230}, {1852, -214}, {1806, -210}, {1800, -200}, {1800, -20}, {1795, 0}};
        Ashlar.Lathe(DomeO, Lower, 160);
        for (int32 K = 0; K < 40; ++K)
        {
            const double A = 2 * PI * (K + .5) / 40;
            const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
            Openings.Box(DomeO + Out * 1838 + FVector(0, 0, -400), FVector(FMath::Abs(Out.Y) * 36 + FMath::Abs(Out.X) * 5, FMath::Abs(Out.X) * 36 + FMath::Abs(Out.Y) * 5, 42));
        }
        TArray<FVector2D> Steps = {{1565,915},{1600,915},{1612,935},{1612,952},{1545,962}};
        for (int32 K = 0; K < 5; ++K)
        {
            const double R = 1545 - 50 * K, Z = 962 + 40 * K;
            Steps.Add({R, Z + 40});
            Steps.Add({R - (K == 4 ? 45 : 50), Z + 40});
        }
        Lead.Lathe(DomeO, Steps, 160);
        // Spherical saucer through the top step (r 1300, z 1162) toward an apex near z 1450.
        TArray<FVector2D> Saucer;
        const double Zc = -1628, Rs = 3078;
        for (double R : {1300., 1200., 1100., 1000., 900., 800., 700., 600., 500., 395.})
            Saucer.Add({R, Zc + FMath::Sqrt(Rs * Rs - R * R)});
        Ashlar.Lathe(DomeO, Saucer, 160);
        const FVector2D Oculus[] = {{395,1424.6},{402,1430},{402,1462},{380,1468},{330,1468},{325,1455},{1,1458}};
        Copper.Lathe(DomeO, Oculus, 96);
        // Frieze: upright panels between fillets, 64 around the drum.
        auto OBox = [](Hero::FMeshData& M, const FVector& C, const FVector& X, const FVector& Y, const FVector& Z, const FVector& H)
        {
            const FVector Ax[3] = {X * H.X, Y * H.Y, Z * H.Z};
            const FVector Nx[3] = {X, Y, Z};
            for (int32 A = 0; A < 3; ++A)
                for (int32 Sgn : {-1, 1})
                {
                    const FVector& U = Ax[(A + 1) % 3]; const FVector& V = Ax[(A + 2) % 3];
                    const FVector F = C + Ax[A] * Sgn, N = Nx[A] * Sgn;
                    const int32 I0 = M.Vert(F - U - V, N), I1 = M.Vert(F + U - V, N), I2 = M.Vert(F + U + V, N), I3 = M.Vert(F - U + V, N);
                    if (Sgn > 0) M.Quad(I0, I1, I2, I3); else M.Quad(I0, I3, I2, I1);
                }
        };
        for (int32 K = 0; K < 64; ++K)
        {
            const double A = 2 * PI * (K + .5) / 64;
            const FVector Out(FMath::Cos(A), FMath::Sin(A), 0), Along(-Out.Y, Out.X, 0);
            OBox(Ashlar, DomeO + Out * 1786 + FVector(0, 0, 505), Out, Along, FVector::UpVector, FVector(6, 9, 80));
        }
        // MCMXVI tablet facing the court, a raised border around a plain field.
        const double Face = DomeO.X - 1780, Mid = DomeO.Z + 238;
        Ashlar.Box(FVector(Face - 4, 0, Mid), FVector(5, 270, 92));
        for (int32 Sgn : {-1, 1})
        {
            Ashlar.Box(FVector(Face - 12, Sgn * 280.0, Mid), FVector(6, 12, 104));
            Ashlar.Box(FVector(Face - 12, 0, Mid + Sgn * 98.0), FVector(6, 292, 10));
        }
        Hero::Emit(Architecture, Ashlar, Hero::Mat(TEXT("MI_DressedStone")), true);
        Hero::Emit(Architecture, Lead, Hero::Paint(Architecture, FLinearColor(.095f, .108f, .1f), .35f, .58f), true);
        Hero::Emit(Architecture, Copper, Hero::Paint(Architecture, FLinearColor(.17f, .3f, .25f), .25f, .62f), true);
        Hero::Emit(Architecture, Openings, Hero::Paint(Architecture, FLinearColor(.012f, .013f, .014f), .2f, .3f), false);
        auto Carve = [&](const FVector& At, const FString& Text, float Size, float Spacing)
        {
            auto* Type = NewObject<UTextRenderComponent>(Architecture);
            Type->SetupAttachment(Architecture->GetRootComponent());
            Type->SetWorldLocationAndRotation(At, FRotator(0, 180, 0));
            Type->SetHorizontalAlignment(EHTA_Center);
            Type->SetVerticalAlignment(EVRTA_TextCenter);
            Type->SetWorldSize(Size);
            Type->SetHorizSpacingAdjust(Spacing);
            // Carved letters read as shadowed recesses: dark, lit stone rather than a glowing sign.
            if (auto* Lit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultTextMaterialOpaque.DefaultTextMaterialOpaque")))
                Type->SetTextMaterial(Lit);
            Type->SetTextRenderColor(FColor(28, 25, 21));
            Type->SetText(FText::FromString(Text));
            Type->RegisterComponent();
        };
        Carve(FVector(Face - 18.5, 0, Mid), TEXT("MCMXVI"), 125.f, 8.f);
        // The portico frieze (front face x = 2290, z 1848-1986).
        Carve(FVector(2288.5, 0, 1917), TEXT("MASSACHVSETTS  INSTITVTE  OF  TECHNOLOGY"), 70.f, 9.f);
        // Weeks of neglect show hardest on the court side: long dark run-off streaks down the drum.
        if (auto* Runoff = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Megascans/Decals/industrial_decal_leak_02_tdlodebc/MI_industrial_decal_leak_02_tdlodebc.MI_industrial_decal_leak_02_tdlodebc")))
            for (int32 K = 0; K < 12; ++K)
            {
                const double A = PI + (K - 5.5) * .085;
                const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
                FRotator Rot = (-Out).Rotation();
                Rot.Roll = 90.f;
                if (auto* D = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), Runoff, FVector(50.f, 300.f + 50 * (K % 3), 90.f + 25 * (K % 2)),
                        DomeO + Out * 1780 + FVector(0, 0, 420 - 150 - 25 * (K % 3)), Rot, 0.f))
                    D->SetFadeScreenSize(.0008f);
            }
        // Weathering: rain off the lip and the cornice leaves streaks down both drums.
        const TCHAR* Streaks[] = {TEXT("leakage_tcumebvc"), TEXT("subtle_leakage_tdiledyc"), TEXT("industrial_decal_leak_02_tdlodebc")};
        FRandomStream DomeRand(1916);
        for (int32 K = 0; K < 56; ++K)
        {
            const bool bUpper = K % 2 == 0;
            const double A = 2 * PI * (K + DomeRand.FRandRange(-.3f, .3f)) / 56;
            const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
            const TCHAR* Name = Streaks[DomeRand.RandRange(0, 2)];
            if (Hero::bDayOne && K % 4) continue;      // a century of weather, but somebody cleans it
            auto* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Decals/%s/MI_%s.MI_%s"), Name, Name, Name));
            if (!M) continue;
            const double R = bUpper ? 1565 : 1780, Top = bUpper ? 905 : 400;
            const float Len = DomeRand.FRandRange(bUpper ? 120.f : 180.f, bUpper ? 200.f : 330.f);
            FRotator Rot = (-Out).Rotation();
            Rot.Roll = 90.f;
            if (auto* D = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), M, FVector(40.f, Len, DomeRand.FRandRange(70.f, 140.f)),
                    DomeO + Out * R + FVector(0, 0, Top - Len * .5f), Rot, 0.f))
                D->SetFadeScreenSize(.0008f);
        }
    }

    // Recessed windows on every large survey wall: stone surround, sill, dark sash bars and glass
    // set back into the reveal. A world-aligned grid keeps adjacent triangles of one wall in step.
    Hero::FMeshData Trim, Glass, Lobby, Sash;
    UStaticMesh* PlankMesh = Hero::Mega(TEXT("wooden_planks_vkbhceaqx"));
    TArray<FTransform> Boards;
    FRandomStream WinRand(77);
    int32 WindowCount = 0;
    struct FSill { FVector At, Out; };
    TArray<FSill> Sills;
    Hero::FMeshData Bands, Shades, Drains;
    FRandomStream ShadeRand(511);
    TSet<FIntVector> Trimmed;
    for (const FWall& Wall : Walls)
    {
        const FVector Out = FVector(Wall.Normal.X, Wall.Normal.Y, 0).GetSafeNormal();
        const FVector Along(-Out.Y, Out.X, 0);
        const FVector Mid = (Wall.A + Wall.B + Wall.C) / 3;
        if (FVector2D(Mid.X + 2000, Mid.Y).Size() > 16000 || WindowCount > 1400) continue;
        if (FVector2D(Mid.X - 6500, Mid.Y).Size() < 2700 && Mid.Z > 2300) continue;   // no windows on the Dome's base
        // Building 10's front wall behind the portico: the five centre bays are glazed (built below),
        // the outer bays keep ordinary windows.
        const bool bFront = Out.X < -.9f && Mid.X > 2700 && Mid.X < 3200 && FMath::Abs(Mid.Y) < 2300;
        const bool bLobby = false;
        double UMin = 1e9, UMax = -1e9, ZMin = 1e9, ZMax = -1e9;
        for (const FVector& P : {Wall.A, Wall.B, Wall.C})
        {
            UMin = FMath::Min(UMin, FVector::DotProduct(P, Along)); UMax = FMath::Max(UMax, FVector::DotProduct(P, Along));
            ZMin = FMath::Min(ZMin, P.Z); ZMax = FMath::Max(ZMax, P.Z);
        }
        const double Plane = FVector::DotProduct(Wall.A, Out);
        // Survey rectangles are split diagonally. Allow a reveal to cross the diagonal only
        // when the second triangle covers the missing corners of this same wall.
        const bool Wing = !bFront && ZMin<90 && ZMax>1800 && UMax-UMin>760 && FMath::Abs(Mid.Y)<7200 &&
            Mid.X<4100 && FMath::Abs(Wall.Normal.Z)<.005;
        auto Oriented = [&](Hero::FMeshData& Mesh, const FVector& Center, FVector Half)
        {
            const int32 First=Mesh.V.Num();
            Mesh.Box({},Half);
            const FQuat Q=Out.Rotation().Quaternion();
            for(int32 J=First;J<Mesh.V.Num();++J)
            {
                Mesh.V[J]=Center+Q.RotateVector(Mesh.V[J]);
                Mesh.N[J]=Q.RotateVector(Mesh.N[J]);
            }
        };
        const FVector Base = Along*((UMin+UMax)*.5)+Out*Plane;
        const FIntVector Key(FMath::RoundToInt(Base.X/5),FMath::RoundToInt(Base.Y/5),FMath::RoundToInt((UMax-UMin)/5));
        if (Wing && !Trimmed.Contains(Key))
        {
            Trimmed.Add(Key);
            const double Span=(UMax-UMin)*.5;
            auto Band = [&](double Z,double Depth,double Height)
            {
                Oriented(Bands,Base+Out*(Depth-2)+FVector(0,0,Z),{Depth,Span,Height});
            };
            Band(28,13,42); Band(78,18,8); Band(416,10,9); Band(436,15,5);
            Band(ZMax-93,12,19); Band(ZMax-67,21,8); Band(ZMax-49,28,11); Band(ZMax-19,18,19);
            for(double U=FMath::CeilToDouble((UMin+50)/340)*340;U<UMax-40;U+=2040)
            {
                const FVector Pipe=Along*U+Out*(Plane+38);
                Drains.Tube(Pipe,Pipe+FVector(0,0,ZMax-105),6,6,10,true);
                for(double Z=115;Z<ZMax-112;Z+=405)
                    Oriented(Drains,Pipe-Out*13+FVector(0,0,Z),{21,8,3});
            }
        }
        for (double U = FMath::CeilToDouble(UMin / 340) * 340 + 170; U < UMax - 120; U += 340)
            for (double Z = 230; Z < ZMax - 180; Z += 430)
            {
                if (Z < ZMin + 120) continue;
                // Point on the wall plane at (U, Z); test that the whole opening lies inside this triangle.
                const FVector Ctr = Along * U + Out * Plane + FVector(0, 0, Z);
                auto Inside = [&](const FVector& P)
                {
                    const FVector E0 = Wall.B - Wall.A, E1 = Wall.C - Wall.A, E2 = P - Wall.A;
                    const double D00 = E0 | E0, D01 = E0 | E1, D11 = E1 | E1, D20 = E2 | E0, D21 = E2 | E1;
                    const double Den = D00 * D11 - D01 * D01;
                    if (FMath::Abs(Den) < 1e-6) return false;
                    const double Bv = (D11 * D20 - D01 * D21) / Den, Cv = (D00 * D21 - D01 * D20) / Den;
                    return Bv >= 0 && Cv >= 0 && Bv + Cv <= 1;
                };
                const FVector Wd = Along * 95, Ht = FVector(0, 0, 140);
                auto Covered = [&](const FVector& P)
                {
                    if(Inside(P)) return true;
                    if(!Wing) return false;
                    for (const auto& Neighbor:Walls)
                    {
                        if ((Neighbor.Normal | Out)<.99999 || FMath::Abs((Neighbor.A-P)|Out)>1.5) continue;
                        const FVector Bary=FMath::ComputeBaryCentric2D(P,Neighbor.A,Neighbor.B,Neighbor.C);
                        if(Bary.GetMin()>=-.0001) return true;
                    }
                    return false;
                };
                if (!Inside(Ctr) || !Covered(Ctr - Wd - Ht) || !Covered(Ctr + Wd + Ht) || !Covered(Ctr - Wd + Ht) || !Covered(Ctr + Wd - Ht))
                    continue;
                if (bFront && FMath::Abs(Ctr.Y) < 920 && Ctr.Z < 1750) continue;   // Lobby 10 glazing goes here
                ++WindowCount;
                auto Box = [&](Hero::FMeshData& M, const FVector& C, double W, double D, double H)
                {
                    M.Box(C, FVector(FMath::Abs(Along.X) * W + FMath::Abs(Out.X) * D, FMath::Abs(Along.Y) * W + FMath::Abs(Out.Y) * D, H));
                };
                const bool bBoarded = !bLobby && Z < 300 && WinRand.FRand() < .4f && !Hero::bDayOne;
                const bool bLit = bLobby || (!bBoarded && WinRand.FRand() < .15f);
                if (bBoarded && PlankMesh)
                {
                    const FVector E = PlankMesh->GetBoundingBox().GetExtent();
                    FVector Long = FVector::ZeroVector;
                    const int32 Axis = E.X >= E.Y && E.X >= E.Z ? 0 : (E.Y >= E.Z ? 1 : 2);
                    Long[Axis] = 1;
                    const float S = 215.f / (2.f * E[Axis]);
                    for (int32 K = -1; K <= 1; ++K)
                    {
                        const FQuat Q = FQuat(Out, FMath::DegreesToRadians(WinRand.FRandRange(-28.f, 28.f))) * FQuat::FindBetweenNormals(Long, Along);
                        Boards.Add(FTransform(Q, Ctr + Out * (24 + K * 2) + FVector(0, 0, K * 62 + WinRand.FRandRange(-8.f, 8.f)), FVector(S)));
                    }
                }
                const FLinearColor Light(bLobby ? 1.f : bLit ? WinRand.FRandRange(.45f, 1.f) : WinRand.FRandRange(0.f, .04f),
                                         !bLobby && WinRand.FRand() < .25f ? .6f : 0.f, 0, 1);
                Hero::FMeshData& Pane = bLobby ? Lobby : Glass;
                if(Wing && !bLit && !bBoarded && ShadeRand.FRand()<.42f)
                {
                    const double Drop=ShadeRand.FRandRange(25,182);
                    Oriented(Shades,Ctr+Out*5.55+FVector(0,0,114-Drop*.5),{.45,67,Drop*.5});
                    Oriented(Sash,Ctr+Out*6+FVector(0,0,114-Drop),{1,68,1.4});
                }
                Box(Pane, Ctr + Out * 4, 72, 1, 117);
                for (int32 K = Pane.C.Num() - 24; K < Pane.C.Num(); ++K) Pane.C[K] = Light;
                for (int32 S : {-1, 1})
                {
                    Box(Trim, Ctr + Along * (S * 81) + Out * 13, 9, 13, 126);                    // jambs
                    Box(Sash, Ctr + Along * (S * 69) + Out * 7, 3, 3, 117);                     // sash stiles
                    Box(Sash, Ctr + Along * (S * 24) + Out * 8, 1.5, 2, 117);                   // muntins
                    Box(Sash, Ctr + FVector(0, 0, S * 39) + Out * 8, 72, 2, 1.5);
                    Box(Sash, Ctr + FVector(0, 0, S * 114) + Out * 7, 72, 3, 3);
                }
                Box(Trim, Ctr + FVector(0, 0, 136) + Out * 15, 98, 17, 10);                     // head
                Box(Trim, Ctr + FVector(0, 0, 150) + Out * 19, 104, 21, 4);                     // drip cap
                Box(Trim, Ctr - FVector(0, 0, 125) + Out * 17, 95, 19, 7);                      // sill
                if (!bLobby && Z > 300 && FVector2D(Ctr.X + 4800, Ctr.Y * 1.6f).Size() < 9500)
                    Sills.Add({Ctr - FVector(0, 0, 132) + Out * 2, Out});
            }
    }
    // Lobby 10 from the court: between the middle columns, five steel-framed glass walls rise almost to
    // the entablature, amber with the lobby's light below a heavy transom and dark above; the three
    // central bays hold bronze double doors under small pedimented hoods.
    Hero::FMeshData Bronze, Void;
    {
        const double WallX = 2965, Gx = WallX - 3;
        // Day 41: pane by pane, some glass is smashed out to the dark lobby and low panes are boarded.
        FRandomStream Damage(41);
        auto AddPlank = [&](const FVector& C, float Length, float Tilt)
        {
            if (!PlankMesh) return;
            const FVector E = PlankMesh->GetBoundingBox().GetExtent();
            FVector Long = FVector::ZeroVector;
            const int32 Axis = E.X >= E.Y && E.X >= E.Z ? 0 : (E.Y >= E.Z ? 1 : 2);
            Long[Axis] = 1;
            const FQuat Q = FQuat(FVector(-1, 0, 0), FMath::DegreesToRadians(Tilt)) * FQuat::FindBetweenNormals(Long, FVector(0, 1, 0));
            Boards.Add(FTransform(Q, C, FVector(Length / (2.f * E[Axis]))));
        };
        auto Glass2 = [&](double Y, double Z0, double Z1, float Lit)
        {
            for (double Z = Z0; Z < Z1 - 1; Z += 75)
                for (int32 I = 0; I < 5; ++I)
                {
                    const FVector C(Gx, Y - 120 + 60 * I, FMath::Min(Z + 37.5, Z1 - 1));
                    // Damage gathers where something was thrown; lamps die by the bank, not by the pane.
                    const float Hit = FMath::PerlinNoise2D(FVector2D(C.Y * .0062 + 3.1, C.Z * .0071 + 8.4));
                    const float Bank = FMath::SmoothStep(-.25f, .3f, FMath::PerlinNoise2D(FVector2D(C.Y * .0021 + 5.7, C.Z * .0017 + 1.3)));
                    const float Roll = Damage.FRand();
                    if (!Hero::bDayOne && (Hit > .3f ? Roll < .7f : Roll < .012f)) { Void.Box(C + FVector(1, 0, 0), FVector(1, 29, 36)); continue; }   // smashed out
                    Lobby.Box(C, FVector(1, 29, 36));
                    for (int32 K = Lobby.C.Num() - 24; K < Lobby.C.Num(); ++K)
                        Lobby.C[K] = FLinearColor(Lit * FMath::Lerp(.4f, 1.f, Bank) * (.93f + .07f * Roll), 0, 0, 1);
                }
            if (Z0 < 100)
                for (int32 K = 0; K < 3; ++K)
                    if (Damage.FRand() < .45f)
                        AddPlank(FVector(Gx - 16 - K * 2, Y + Damage.FRandRange(-60.f, 60.f), 470 + K * 70), 290.f, Damage.FRandRange(-24.f, 24.f));
        };
        for (int32 Bay = -2; Bay <= 2; ++Bay)
        {
            const double Y = Bay * 360.0;
            Glass2(Y, 30, 1080, 1.f);
            Glass2(Y, 1080, 1690, .1f);
            // Stone piers between the glazed bays, behind the column shafts.
            Trim.Box(FVector(WallX - 6, Y + 165, 860), FVector(8, 15, 830));
            Trim.Box(FVector(WallX - 6, Y - 165, 860), FVector(8, 15, 830));
            for (int32 I = 0; I <= 5; ++I)
                Bronze.Box(FVector(Gx - 5, Y - 150 + 60 * I, 860), FVector(4, I % 5 == 0 ? 6 : 2.5, 830));
            for (double Z = 30; Z <= 1690; Z += 75)
                Bronze.Box(FVector(Gx - 5, Y, Z), FVector(4, 150, 2));
            Bronze.Box(FVector(Gx - 8, Y, 1080), FVector(7, 150, 8));      // transom
            Bronze.Box(FVector(Gx - 8, Y, 1690), FVector(7, 150, 8));      // head
            if (FMath::Abs(Bay) <= 1)
            {
                const double Dx = Gx - 12;
                for (int32 S : {-1, 1})
                {
                    Bronze.Box(FVector(Dx, Y + S * 118, 200), FVector(12, 9, 172));                 // jambs
                    Bronze.Box(FVector(Dx + 4, Y + S * 55, 190), FVector(4, 53, 160));               // leaves
                    Lobby.Box(FVector(Dx - 1, Y + S * 55, 255), FVector(1, 38, 88));                 // leaf glazing
                    for (int32 K = Lobby.C.Num() - 24; K < Lobby.C.Num(); ++K) Lobby.C[K] = FLinearColor(1, 0, 0, 1);
                    Bronze.Box(FVector(Dx - 2, Y + S * 55, 70), FVector(3, 48, 34));                // kick plates
                }
                Bronze.Box(FVector(Dx, Y, 380), FVector(14, 132, 9));                                 // lintel
                Bronze.Box(FVector(Dx - 6, Y, 398), FVector(20, 140, 8));                             // hood cornice
                Bronze.Box(FVector(Dx - 4, Y, 412), FVector(16, 104, 6));                             // pediment steps
                Bronze.Box(FVector(Dx - 2, Y, 423), FVector(12, 58, 5));
                Bronze.Box(FVector(Dx - 1, Y, 432), FVector(9, 18, 4));
            }
        }
        // Warm light spilling from the lobby onto the portico floor and column backs after dark.
        for (int32 K = -1; K <= 1; ++K)
        {
            auto* L = NewObject<UPointLightComponent>(Architecture);
            L->SetMobility(EComponentMobility::Movable);
            L->SetupAttachment(Architecture->GetRootComponent());
            L->SetWorldLocation(FVector(WallX - 160, K * 520.0, 380));
            L->SetLightColor(FLinearColor(1.f, .66f, .36f));
            L->SetIntensityUnits(ELightUnits::Candelas);
            L->SetIntensity(0.f);
            L->SetAttenuationRadius(1500.f);
            L->SetSourceRadius(15.f);
            L->SetCastShadows(false);
            L->RegisterComponent();
            LobbyLights.Add(L);
        }
    }
    Hero::Emit(Architecture, Bronze, Hero::Paint(Architecture, FLinearColor(.075f, .055f, .038f), .85f, .42f), true);
    Hero::Emit(Architecture, Void, Hero::Paint(Architecture, FLinearColor(.004f, .004f, .004f), 0.f, 1.f), false);
    // Spray paint on the piers (road flares burn at the checkpoint lane below: Blast.cpp).
    if (!Hero::bDayOne)
    {
        auto Daub = [&](const FVector& At, const FString& Text, float Size, float Roll, FColor Color)
        {
            auto* Type = NewObject<UTextRenderComponent>(Architecture);
            Type->SetupAttachment(Architecture->GetRootComponent());
            Type->SetWorldLocationAndRotation(At, FRotator(0, 180, Roll));
            Type->SetHorizontalAlignment(EHTA_Center);
            Type->SetVerticalAlignment(EVRTA_TextCenter);
            Type->SetWorldSize(Size);
            if (auto* Lit = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultTextMaterialOpaque.DefaultTextMaterialOpaque")))
                Type->SetTextMaterial(Lit);
            Type->SetTextRenderColor(Color);
            Type->SetText(FText::FromString(Text));
            Type->RegisterComponent();
        };
        Daub(FVector(2955, -1440, 190), TEXT("THEY'RE IN\nTHE TUNNELS"), 36.f, -3.f, FColor(125, 16, 11));
        Daub(FVector(2955, 1440, 230), TEXT("NO ENTRY\n>> BRIDGE"), 32.f, 2.f, FColor(205, 200, 188));
        // Blood smeared down the door glass where people tried to get in.
        const TCHAR* Stains[] = {TEXT("/Game/Megascans/Decals/blood_stain_sg3bdgoc/MI_blood_stain_sg3bdgoc.MI_blood_stain_sg3bdgoc"),
                                 TEXT("/Game/Megascans/Decals/blood_stain_shdvfihc/MI_blood_stain_shdvfihc.MI_blood_stain_shdvfihc")};
        for (int32 K = 0; K < 4; ++K)
            if (auto* Blood = LoadObject<UMaterialInterface>(nullptr, Stains[K % 2]))
                UGameplayStatics::SpawnDecalAtLocation(GetWorld(), Blood, FVector(30, 70 + 25 * K, 70 + 25 * K),
                    FVector(2945, (K - 1.5) * 260.0, 140 + 40 * (K % 2)), FRotator(0, 0, K * 70.f), 0.f);
    }
    // Weeds rooted in the cornices: nobody has cleared the ledges since the outbreak.
    if (UStaticMesh* Tuft = Hero::bDayOne ? nullptr : Hero::Mega(TEXT("grass_clumps_qmbr2"), TEXT("VarA")))
    {
        auto* Weeds = NewObject<UInstancedStaticMeshComponent>(Architecture);
        Weeds->SetMobility(EComponentMobility::Movable);
        Weeds->SetupAttachment(Architecture->GetRootComponent());
        Weeds->SetStaticMesh(Tuft);
        Weeds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Weeds->RegisterComponent();
        FRandomStream Grow(1104);
        for (int32 K = 0; K < 26; ++K)
            Weeds->AddInstance(FTransform(FRotator(0, Grow.FRandRange(0.f, 360.f), 0),
                FVector(Grow.FRandRange(2195.f, 2260.f), Grow.FRandRange(-1900.f, 1900.f), 2134), FVector(Grow.FRandRange(.5f, .9f))), true);
        for (int32 K = 0; K < 34; ++K)
        {
            const double A = Grow.FRandRange(0.f, 2 * PI);
            const double R = Grow.FRandRange(1610.f, 1820.f);
            Weeds->AddInstance(FTransform(FRotator(0, Grow.FRandRange(0.f, 360.f), 0),
                FVector(6500 + FMath::Cos(A) * R, FMath::Sin(A) * R, 3019 + 700), FVector(Grow.FRandRange(.6f, 1.1f))), true);
        }
    }
    Hero::Emit(Architecture, Trim, Hero::Mat(TEXT("MI_DressedStone")), false);
    Hero::Emit(Architecture, Bands, Hero::Mat(TEXT("MI_DressedStone")), false);
    Hero::Emit(Architecture, Drains, Hero::Paint(Architecture,{.085f,.094f,.083f},.52f,.55f),false);
    Hero::Emit(Architecture, Shades, Hero::Paint(Architecture,{.135f,.13f,.112f},0,.7f),false);
    // Six weeks without cleaning: hazy, dusty panes that still catch the sky.
    auto Dusty = [](UMaterialInstanceDynamic* M)
    {
        M->SetScalarParameterValue(TEXT("Roughness"), .16f);
        M->SetScalarParameterValue(TEXT("Specular"), .7f);
        M->SetVectorParameterValue(TEXT("Color"), FLinearColor(.03f, .031f, .032f));
    };
    if (auto* GlassMesh = Hero::Emit(Architecture, Glass, Hero::Mat(TEXT("M_Glass")), false))
        if (auto* Lit = GlassMesh->CreateDynamicMaterialInstance(0))
        {
            Dusty(Lit);
            Lit->SetScalarParameterValue(TEXT("Interior"), .35f);
            WindowGlow = Lit;
        }
    if (Lobby.V.Num())
        if (auto* LobbyMesh = Hero::Emit(Architecture, Lobby, Hero::Mat(TEXT("M_Glass")), false))
            if (auto* Lit = LobbyMesh->CreateDynamicMaterialInstance(0))
            {
                Dusty(Lit);
                Lit->SetScalarParameterValue(TEXT("Interior"), 1.8f);
                LobbyGlow = Lit;
            }
    // Dirt washed down from the sills: a streak under most upper windows facing the court.
    {
        const TCHAR* Streaks[] = { TEXT("leakage_tcumebvc"), TEXT("subtle_leakage_tdiledyc"), TEXT("industrial_decal_leak_02_tdlodebc") };
        UMaterialInterface* StreakMats[3];
        for (int32 K = 0; K < 3; ++K)
            StreakMats[K] = Hero::RunMat(GetWorld(), Streaks[K]);
        int32 Count = 0;
        for (const FSill& S : Sills)
        {
            if (WinRand.FRand() > .6f || Hero::bDayOne) continue;
            const int32 Which = WinRand.RandRange(0, 2);
            UMaterialInterface* M = StreakMats[Which];
            if (!M) continue;
            const float Size = WinRand.FRandRange(120.f, 190.f);
            FRotator Rot = (-S.Out).Rotation();
            Rot.Roll = 90.f;
            if (auto* D = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), M, FVector(24.f, Size, Size * .55f * Hero::RunWidth(Streaks[Which])),
                    S.At - FVector(0, 0, Size * .5f + 4.f), Rot, 0.f))
            {
                D->SetFadeScreenSize(.0012f);
                ++Count;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Facade weathering: %d sill streaks (%d candidate sills, %d windows)"), Count, Sills.Num(), WindowCount);
    }
    Hero::Emit(Architecture, Sash, Hero::Paint(Architecture, FLinearColor(.02f, .022f, .025f), .4f, .45f), false);
    if (PlankMesh && Boards.Num() && !Hero::bDayOne)
    {
        auto* Planks = NewObject<UInstancedStaticMeshComponent>(Architecture);
        Planks->SetMobility(EComponentMobility::Movable);
        Planks->SetupAttachment(Architecture->GetRootComponent());
        Planks->SetStaticMesh(PlankMesh);
        Planks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Planks->RegisterComponent();
        Planks->AddInstances(Boards, false, true);
    }

    Hero::ClearStamps();
    Hero::Atmosphere(W);
    Hero::Ground(W);
    Hero::Portico(W);
    Hero::Trees(W);
    Hero::Props(W, FlickerLights);
    if (Hero::bDayOne) Hero::DayOne(W);
    else
    {
        Hero::Apocalypse(W, FlickerLights);
        PlaceFuelDrums();
        PlaceFlares();
        PlaceWrecks();
    }
    for (UPointLightComponent* L : FlickerLights) FlickerBase.Add(L ? L->Intensity : 0.f);
    Hero::River(W);
    Hero::Grounds(W);
    Hero::Drive(W);
    Hero::Stations(W);
    Hero::Annexes(W);
    Hero::Sharpen();
    Glazing.Reset();
    Hero::NearBuildings(W, Glazing);
    Hero::Skyline(W);
    Weather=W->SpawnActor<ACharlesWeather>();

    // The waterfront and bridge now provide continuous walkable routes.
    // The student's abandoned suitcase: a Chaos rigid body (11 kg).
    if (auto* Body = Hero::bDayOne ? nullptr : Hero::SpawnProp(W, Hero::Prop(TEXT("vintage_suitcase")),
        FTransform(FRotator(0, 18, 0), FVector(-2700, 300, 60)), true))   // dropped in the queue beside its owner
    {
        Body->SetMassOverrideInKg(NAME_None, 11.f);
        Body->SetLinearDamping(.15f);
        Body->SetAngularDamping(.55f);
        Luggage = Body;
    }

    DecalMaterial = Hero::Mat(TEXT("M_BloodDecal"));
    for (const TCHAR* Name : {TEXT("blood_stain_sg3bdgoc"), TEXT("blood_stain_sheadaac"), TEXT("blood_stain_shdvfihc")})
        if (auto* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Decals/%s/MI_%s.MI_%s"), Name, Name, Name)))
            MegaBlood.Add(M);
    auto Particles = [&](const TCHAR* Name, UMaterialInterface* Material)
    {
        auto* C = NewObject<UInstancedStaticMeshComponent>(this, Name);
        C->SetMobility(EComponentMobility::Movable);
        C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCastShadow(false);
        C->RegisterComponent();
        C->SetMaterial(0, Material);
        return C;
    };
    BloodDrops = Particles(TEXT("BloodDrops"), Hero::Mat(TEXT("M_Blood")));
    SnowPuffs = Particles(TEXT("SnowPuffs"), Hero::Paint(this, FLinearColor(.35f, .3f, .24f), 0.f, .9f));   // dirt and leaf puffs
    UMaterialInstanceDynamic* EmberGlow = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), this);
    if (EmberGlow)
    {
        EmberGlow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, .4f, .08f));
        EmberGlow->SetScalarParameterValue(TEXT("Intensity"), 120.f);
    }
    Embers = Particles(TEXT("Embers"), EmberGlow);
    Snow = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Snowfall"));
    Snow->SetMobility(EComponentMobility::Movable);
    Snow->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Snow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Snow->SetCastShadow(false);
    Snow->RegisterComponent();
    Snow->SetMaterial(0, Hero::Paint(this, FLinearColor(.32f, .12f, .03f), 0.f, .7f));
    for (int32 I = 0; I < 260; ++I)
        Snow->AddInstance(FTransform(FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0),
            FVector(FMath::FRandRange(-2800.f, 3300.f), FMath::FRandRange(-2100.f, 2100.f), FMath::FRandRange(0.f, 1300.f)),
            FVector(.045f, .03f, .003f)), true);
}

void ACampusGameMode::PlacePickups()
{
    struct FSpot { FVector At; EPickup Kind; EWeapon Weapon; float Respawn; };
    // Single-use caches along the story route. The dock objective still requires interaction.
    if (Run==ERun::Story)
    {
        for (const FVector& Site : {FVector(-19450,24150,0), FVector(-17150,17600,0),
             FVector(-14500,13450,0), FVector(-14200,-4810,-451), FVector(-21800,-18200,446),
             FVector(-14200,-14450,463)})
            for (int Sign : {-1,1})
                if (auto* Box=GetWorld()->SpawnActor<ACampusPickup>(Site+FVector(Sign*145,0,0),FRotator::ZeroRotator))
                {
                    Box->Setup(Sign<0 ? EPickup::Health : EPickup::Ammo, EWeapon::Crowbar,0);
                    Pickups.Add(Box);
                }
    }
    const FSpot Spots[] = {
        {{-6300, -1760, 0}, EPickup::Weapon, EWeapon::Bat, 0},
        {{-1500, 1720, 0},  EPickup::Weapon, EWeapon::Machete, 0},
        {{1650, -640, 0},   EPickup::Weapon, EWeapon::Axe, 0},
        {{2420, 820, 0},    EPickup::Weapon, EWeapon::Pistol, 0},
        {{1950, -1150, 0},  EPickup::Weapon, EWeapon::Rifle, 0},
        {{-9000, 1680, 0},  EPickup::Health, EWeapon::Crowbar, 45},
        {{-2600, -1680, 0}, EPickup::Health, EWeapon::Crowbar, 45},
        {{900, 1680, 0},    EPickup::Health, EWeapon::Crowbar, 45},
        {{-7600, -1680, 0}, EPickup::Ammo, EWeapon::Crowbar, 40},
        {{300, -1560, 0},   EPickup::Ammo, EWeapon::Crowbar, 40},
    };
    for (const FSpot& S : Spots)
        if (auto* P = GetWorld()->SpawnActor<ACampusPickup>(S.At, FRotator::ZeroRotator))
        {
            P->Setup(S.Kind, S.Weapon, S.Respawn);
            Pickups.Add(P);
        }
}

void ACampusGameMode::LaunchFlare(const FVector& Origin, const FVector& Aim)
{
    Sound(TEXT("Flare"), Origin, .52f);
    FlareTime = 8;
    FlareAt = Origin;
    FlareVelocity = Aim * 1450 + FVector(0,0,330);
    bLanded = false;
    auto* Core = Shape(GetWorld(), TEXT("Sphere"), Origin, FVector(.085f), FLinearColor::Red, false);
    Flare = Core;
    if (auto* Glow = UMaterialInstanceDynamic::Create(Hero::Mat(TEXT("M_Light")), Core))
    {
        Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f,.045f,.009f));
        Glow->SetScalarParameterValue(TEXT("Intensity"), 1500);
        Core->GetStaticMeshComponent()->SetMaterial(0, Glow);
    }
    FlareLight = NewObject<UPointLightComponent>(Core);
    FlareLight->SetupAttachment(Core->GetRootComponent());
    FlareLight->SetCastShadows(false);
    FlareLight->SetIntensityUnits(ELightUnits::Candelas);
    FlareLight->SetLightColor(FLinearColor(1.f,.065f,.02f));
    FlareLight->SetAttenuationRadius(1300);
    FlareLight->RegisterComponent();
    FlareLight->SetWorldLocation(Origin + FVector(0,0,30));
}

void ACampusGameMode::TickFlare(float Dt)
{
    if (FlareTime <= 0) return;
    FlareTime = FMath::Max(0.f, FlareTime - Dt);
    if (FlareTime == 0)
    {
        Flare->Destroy();
        FlareLight = nullptr;
        Flare = nullptr;
        return;
    }
    if (!bLanded)
    {
        FlareVelocity.Z -= 980 * Dt;
        const FVector Next = FlareAt + FlareVelocity * Dt;
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByObjectType(Hit, FlareAt, Next, FCollisionObjectQueryParams::AllStaticObjects))
        {
            FlareAt = Hit.ImpactPoint + Hit.ImpactNormal * 6;
            if (Hit.ImpactNormal.Z > .55f) bLanded = true;
            else FlareVelocity = FlareVelocity.MirrorByVector(Hit.ImpactNormal) * .32f;
        }
        else FlareAt = Next;
        if (FlareAt.Z < 6) { FlareAt.Z = 6; bLanded = true; }
        Flare->SetActorLocation(FlareAt);
        if (bLanded) AlertNear(FlareAt, 2500);
    }
    FlareLight->SetIntensity(FMath::Min(1.f, FlareTime) * FMath::FRandRange(630.f,900.f));
    if (Droplets.Num() < 700 && FMath::FRand() < Dt * 50)
        Droplets.Add({FlareAt, FMath::VRand()*65 + FVector(0,0,145), .85f, false, true});
}

void ACampusGameMode::ResetRound()
{
    if (InCinematic()) EndCinematic(false);
    StopVoices();
    Mem = EMem::Off;
    MemStep = 0;
    MemAge = MemAir = MemFlight = 0;
    bRemembered = bDogsSent = bOneTurned = bWarned = false;
    Ending.Reset();
    Black = 0;
    Desk = nullptr;
    for (auto* A : Lanterns) if (IsValid(A)) A->Destroy();
    Lanterns.Reset();
    for (auto* A : Crossing) if (IsValid(A)) A->Destroy();
    Crossing.Reset();
    Grid = Spool = StageAge = LabTrap = Pressure = Relief = Calm = TorchFail = 0;
    Stall = -1;
    LastHealth = 100;
    DreadTimer = 14;
    BeatMask = DreadStep = Tape = 0;
    RecapTime = NineTrap = 0;
    bTorchFace = false;
    Watcher.Reset();
    if (Weather) Weather->DayNow = -1;
    for (auto* Dog : Dogs) if (IsValid(Dog)) Dog->Destroy();
    Dogs.Reset();
    bHeel = false;
    for (auto* A : DockSupplies) if (IsValid(A)) A->Destroy();
    DockSupplies.Reset();
    TailRotor = nullptr;
    Beacon = nullptr;
    if (IsValid(Flare)) Flare->Destroy();
    Flare = nullptr;
    FlareLight = nullptr;
    FlareTime = 0;
    for (auto* Z : Zombies) if (IsValid(Z)) Z->Destroy();
    Zombies.Empty();
    for (auto* P : Pickups) if (IsValid(P)) P->Destroy();
    Pickups.Empty();
    for (auto* A : BarricadeActors) if (IsValid(A)) A->Destroy();
    BarricadeActors.Empty();
    for (auto* A : Cover) if (IsValid(A)) A->Destroy();
    Cover.Empty();
    for (auto* A : Crew) if (IsValid(A)) A->Destroy();
    Crew.Empty();
    if (IsValid(Aircraft)) Aircraft->Destroy();
    if (IsValid(Blades)) Blades->Destroy();
    Aircraft=Blades=nullptr;
    SwitchGrid(Run!=ERun::Story);
    Stop=Stage=0;
    Hold=Rescue=EscapeTime=Flyout=0;
    bSaved=false;
    for (auto& D : Decals) if (D.IsValid()) D->DestroyComponent();
    Decals.Empty();
    Pools.Empty();
    Jets.Empty();
    Droplets.Empty();
    CineBars = 0;
    LastKilled = nullptr;
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
    HitStopUntil = 0;
    if (IsValid(Luggage) && Luggage->IsSimulatingPhysics())
    {
        Luggage->SetWorldLocationAndRotation(FVector(-2700, 300, 80), FRotator(0, 18, 8), false, nullptr, ETeleportType::TeleportPhysics);
        Luggage->SetPhysicsLinearVelocity(FVector::ZeroVector);
        Luggage->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        Luggage->WakeAllRigidBodies();
    }
    bWon = false; Barricade = 0; Elapsed = PlayTime = 0;
    Wave = 0; ToSpawn = 0; SpawnTimer = 0;
    Phase = EPhase::Intermission;
    PhaseTimer = 8.f;
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Player)
    {
        Player->Health = 100; Player->AttackCooldown = 0; Player->bInteracting = false;
        Player->DamageFeedback = 0; Player->HitFeedback = 0;
        Player->StopJumping();
        Player->ConsumeMovementInputVector();
        Player->GetCharacterMovement()->StopMovementImmediately();
        if (!FParse::Param(FCommandLine::Get(), TEXT("ShotZ"))) Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Player->GetCharacterMovement()->MaxWalkSpeed = 470;
        float Yaw = 0, Pitch = 0;
        if (auto* PC=Cast<APlayerController>(Player->GetController())) PC->SetViewTarget(Player);
        Player->Held=Player->Infection=0;
        Player->Energy=100;
        Player->bPack=Player->bSprint=Player->bWinded=Player->bCleanView=Player->bGodMode=false;
        Player->Kits=1; Player->Scrap=2;
        FVector Start(-4300, 0, 100);
        if (Run!=ERun::Waves) { Start={-19550,25050,100}; Yaw=143; Pitch=-4; }
        if (Hero::bDayOne && Run==ERun::Story) { Start={-11250,1680,100}; Yaw=Pitch=0; }
        if (bResume) { Start=Saved.At+FVector(0,0,6); Yaw=Saved.Yaw; }
        FParse::Value(FCommandLine::Get(), TEXT("ShotYaw="), Yaw);
        FParse::Value(FCommandLine::Get(), TEXT("ShotPitch="), Pitch);
        FParse::Value(FCommandLine::Get(), TEXT("ShotX="), Start.X);
        FParse::Value(FCommandLine::Get(), TEXT("ShotY="), Start.Y);
        float ShotZ = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("ShotZ="), ShotZ) && bCapture)
        {
            Start.Z = ShotZ;   // aerial review camera: hover instead of falling
            Player->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            Player->GetCharacterMovement()->GravityScale = 0.f;
        }
        Player->SetActorLocationAndRotation(Start, FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
        if (Player->GetController()) Player->GetController()->SetControlRotation(FRotator(Pitch, Yaw, 0));
        Player->Flashlight->SetVisibility(FParse::Param(FCommandLine::Get(), TEXT("ShotTorch")));
        Player->ResetLoadout();
        const bool Review = FParse::Param(FCommandLine::Get(), TEXT("ShotDogs"));
        if ((!bCapture || Review) && !FParse::Param(FCommandLine::Get(), TEXT("NoDogs"))
            && !FParse::Param(FCommandLine::Get(), TEXT("VerifyInfected")) && !FParse::Param(FCommandLine::Get(), TEXT("VerifyRagdoll")))
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            for (bool Husky : {false, true})
                if (auto* Dog = GetWorld()->SpawnActor<AFieldDog>(Start, FRotator::ZeroRotator, Params))
                {
                    Dog->Join(Player, Husky);
                    Dogs.Add(Dog);
                }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("DogStage"))) AFieldDog::Lineup(Player);
    }
    if (Hero::bDayOne && Run==ERun::Story) { BeginStory(Player); return; }
    PlacePickups();
    BuildStorySet();
    SetMood();
    if (Run!=ERun::Waves)
    {
        BeginStory(Player);
        if (bCapture) BannerTime=ToastTime=0;
        return;
    }
    PlaceVictims();
    Announce(TEXT("KILLIAN COURT  -  41 DAYS AFTER"), 5.f);
    Notify(TEXT("Survive six waves and seal the Dome. Find firearms on the paths near the steps."));
    if (bCapture && Player)
    {
        // Beauty capture: a mid-game moment with a mixed group approaching through the court.
        Player->bGodMode = true;
        int32 ShotWeapon = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("ShotWeapon="), ShotWeapon))
            Player->Give(EWeapon(FMath::Clamp(ShotWeapon, 0, int32(EWeapon::Count) - 1)));
        Player->bAiming = FParse::Param(FCommandLine::Get(), TEXT("ShotAim"));
        Phase = EPhase::Fighting;
        Wave = 3;
        BannerTime = 0; ToastTime = 0;
        if (FParse::Param(FCommandLine::Get(),TEXT("ShotDogs"))) return;
        FString CineSpec;
        if (FParse::Value(FCommandLine::Get(), TEXT("ShotCine="), CineSpec))
        {
            FString Kind, ShotText;
            if (!CineSpec.Split(TEXT(":"), &Kind, &ShotText)) Kind = CineSpec;
            const ECine Type = Kind.StartsWith(TEXT("start")) ? ECine::WaveStart : Kind.StartsWith(TEXT("clear")) ? ECine::WaveClear : ECine::Victory;
            Wave = FMath::Clamp(FCString::Atoi(*Kind.RightChop(5)), 1, FinalWave);
            ToSpawn = 20;
            if (Type == ECine::WaveClear)
            {
                SpawnZombie(Player->GetActorLocation() + FVector(420, 60, 40), EZombieKind::Walker);
                if (Zombies.Num() && IsValid(Zombies.Last()))
                    Zombies.Last()->TakeHit(500, Player->GetActorLocation(), Zombies.Last()->HeadLocation(), true, false, false);
            }
            PlayCinematic(Type);
            const int32 Target = FMath::Clamp(FCString::Atoi(*ShotText), 0, FMath::Max(0, CineShots.Num() - 1));
            for (int32 I = 1; I <= Target; ++I) BeginShot(I);
            bCineFrozen = true;
            CineBars = 1;
            return;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ShotDuel")))
        {
            const FVector At = Player->GetActorLocation() + FVector(158, -18, 0);
            int32 Variant=0;
            FParse::Value(FCommandLine::Get(),TEXT("Strain="),Variant);
            SpawnZombie(At, EZombieKind::Walker,EStrain(FMath::Clamp(Variant,0,5)));
            Zombies.Last()->MakeLurker();
            Zombies.Last()->SetActorRotation(FRotator(0,180,0));
            return;
        }
        // -Lineup=<n>: that many infected standing across the view, everybody different.
        int32 Row = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("Lineup="), Row))
        {
            float Away = 330, Apart = 92, Face = 0;
            FParse::Value(FCommandLine::Get(), TEXT("Away="), Away);
            FParse::Value(FCommandLine::Get(), TEXT("Apart="), Apart);
            FParse::Value(FCommandLine::Get(), TEXT("Turned="), Face);
            const FVector Fwd = Player->GetActorForwardVector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0);
            for (int32 I = 0; I < Row; ++I)
            {
                FVector At = Player->GetActorLocation() + Fwd * (Away + 60 * (I % 2)) + Right * Apart * (I - (Row - 1) * .5f);
                FHitResult Floor;
                if (GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0, 0, 100), At - FVector(0, 0, 400), ECC_WorldStatic)) At.Z = Floor.ImpactPoint.Z + 94;
                SpawnZombie(At, EZombieKind::Walker);
                Zombies.Last()->MakeLurker();
                Zombies.Last()->SetActorRotation(FRotator(0, Fwd.Rotation().Yaw + 180 + Face, 0));
                Zombies.Last()->SetActorTickEnabled(false);
            }
            return;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ShotCorpses")))
        {
            // Four kills just ahead of the camera: shows where ragdolls come to rest.
            const FVector Fwd = Player->GetActorForwardVector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0);
            const float Lateral[] = { -170.f, -40.f, 90.f, 220.f };
            for (int32 I = 0; I < 4; ++I)
            {
                SpawnZombie(Player->GetActorLocation() + Fwd * (360 + 90 * (I % 2)) + Right * Lateral[I] + FVector(0, 0, 10),
                            I == 3 ? EZombieKind::Crawler : EZombieKind::Walker, EStrain(I % 4));
                if (IsValid(Zombies.Last()))
                    Zombies.Last()->TakeHit(500, Player->GetActorLocation(), Zombies.Last()->HeadLocation(), I % 2 == 0, I == 1, false);
            }
            if (Player->GetController()) Player->GetController()->SetControlRotation(FRotator(-17, Fwd.Rotation().Yaw, 0));
            return;
        }
        const FVector2D Group[] = {{-1900, -520}, {-1250, 420}, {-600, -980}, {-150, 760}, {450, -260}, {-2500, 1000}, {900, 1150}};
        for (int32 I = 0; I < UE_ARRAY_COUNT(Group); ++I)
            SpawnZombie(FVector(Group[I].X, Group[I].Y, 100), I == 2 ? EZombieKind::Crawler : I == 4 ? EZombieKind::Runner : EZombieKind::Walker);
    }
}

void ACampusGameMode::Announce(const FString& Text, float Seconds) { Banner = Text; BannerTime = Seconds; }
void ACampusGameMode::Notify(const FString& Text) { Toast = Text; ToastTime = 3.f; }

int32 ACampusGameMode::Alive(bool bIncludeFeeders) const
{
    int32 Count = 0;
    for (auto* Z : Zombies)
        if (IsValid(Z) && Z->IsAlive() && (bIncludeFeeders || !Z->bFeeder)) ++Count;
    return Count;
}

bool ACampusGameMode::CanSpawnInfected() const
{
    if (bWon || InCinematic()) return false;
    if (Run == ERun::Story) return Stage > ChDock && Alive() < (Spool > 0 ? 11 : Stage == ChPad ? 9 : 6);
    if (Run != ERun::Waves) return false;
    // Reserve room for the feeder to wake without making it a required kill.
    if (Phase == EPhase::Barricade) return Alive(true) < 5;
    return Phase == EPhase::Fighting && ToSpawn > 0 && Alive(true) < WaveLimit(Wave);
}

void ACampusGameMode::StartWave()
{
    Zombies.RemoveAll([](const ACampusZombie* Z) { return !IsValid(Z); });   // removed corpses
    ++Wave;
    SetMood();
    ToSpawn = WaveSize(Wave);
    SpawnTimer = 0.f;
    Phase = EPhase::Fighting;
    Announce(Wave == FinalWave ? FString::Printf(TEXT("WAVE %d  -  FINAL WAVE"), Wave) : FString::Printf(TEXT("WAVE %d"), Wave), 3.5f);
    if (auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) WaveKillBase = Player->Kills;
    WaveClock = 0;
    if (Run == ERun::Waves && !bCapture) PlayCinematic(ECine::WaveStart);
    if (InCinematic()) SpawnTimer = 4.f;  // let the player deal with the staged group first
}

bool ACampusGameMode::FindSpawnPoint(FVector& Out)
{
    auto* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Player) return false;
    const FVector Eye = Player->GetActorLocation();
    const FVector View = Player->GetControlRotation().Vector().GetSafeNormal2D();
    for (int32 Try = 0; Try < 40; ++Try)
    {
        const FVector P(Rand.FRandRange(-12300.f, 1700.f), Rand.FRandRange(-2050.f, 2050.f), 100.f);
        const FVector To = P - Eye;
        const float Dist = To.Size2D();
        if (Dist < 1650.f || (Try < 32 && Dist > 5300.f)) continue;
        if (Try < 28 && FVector::DotProduct(View, To.GetSafeNormal2D()) > .35f) continue;   // prefer out of sight
        Out = P;
        return true;
    }
    return false;
}

void ACampusGameMode::SpawnZombie(const FVector& At, EZombieKind Kind, EStrain Strain)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    const FRotator Facing(0, Rand.FRandRange(0.f, 360.f), 0);
    if (auto* Z = GetWorld()->SpawnActor<ACampusZombie>(At, Facing, Params))
    {
        Z->Strain=Strain;
        // Strains keep their tell-tale bodies; the rest of the crowd draws from every body.
        const int32 Body=Strain==EStrain::Brute ? 0 : Strain==EStrain::Screamer ? 2 :
            Strain==EStrain::Stalker || Strain==EStrain::Sleeper ? 1 : TrailerBody >= -1 ? TrailerBody : Rand.RandRange(-1, Variants.Num()-1);
        if (Variants.IsValidIndex(Body) && Variants[Body])
        {
            Z->GetMesh()->SetSkeletalMesh(Variants[Body]);
            if (Z->Skin) Z->GetMesh()->SetMaterial(0,Z->Skin);
        }
        Z->Setup(Kind, FMath::Max(1, Wave), Rand);
        Z->Dress(Rand);
        Zombies.Add(Z);
    }
}

void ACampusGameMode::ZombieKilled(ACampusZombie* Zombie)
{
    LastKilled = Zombie;
    // A full encounter may have an overdue spawn. Don't replace a kill immediately.
    // In the campaign a kill only earns quiet once its pack is spent, and nothing does during the last stand.
    SpawnTimer = FMath::Max(SpawnTimer, Run != ERun::Story ? FMath::Max(.5f, 2.2f - .3f * Wave) : Spool > 0 ? .5f : Stage == ChPad ? 2.f : PackLeft > 0 ? 1.f : 6.f);
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Player) { ++Player->Kills; if (Player->Kills%2==0) ++Player->Scrap; }
    const float Roll = Rand.FRand();
    EPickup Drop;
    if (Roll < .08f) Drop = EPickup::Health;
    else if (Player && (Player->Owned[int32(EWeapon::Pistol)] || Player->Owned[int32(EWeapon::Rifle)]) && Roll < .26f) Drop = EPickup::Ammo;
    else return;
    FVector At = Zombie->GetActorLocation() + FVector(Rand.FRandRange(-60.f, 60.f), Rand.FRandRange(-60.f, 60.f), 0);
    FHitResult Floor;
    FCollisionQueryParams Ignore;
    Ignore.AddIgnoredActor(Zombie);
    if (!GetWorld()->LineTraceSingleByChannel(Floor,At,At-FVector(0,0,450),ECC_WorldStatic,Ignore)) return;
    At.Z=Floor.ImpactPoint.Z+9;
    if (auto* P = GetWorld()->SpawnActor<ACampusPickup>(At, FRotator::ZeroRotator))
    {
        P->Setup(Drop, EWeapon::Crowbar, 0);
        Pickups.Add(P);
    }
}

void ACampusGameMode::TickCapture(float Dt)
{
    if (!bCapture) return;
    const bool bBusy = GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
    ShotSettle = bBusy ? 0.f : ShotSettle + Dt;
    bCaptureLive = bCaptureLive || ShotSettle > 1.f;
    if (bCaptureLive && ShotPhase == 0 && FParse::Param(FCommandLine::Get(), TEXT("ShotLure")))
        if (auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
            if (Player->Flares == 2) Player->ThrowFlare();
    // -ShotCombat: the player fights for a few seconds before the frame is taken, exercising hits,
    // spray, splats, ragdolls and severing in the real game rather than in a staged pose.
    if (bCaptureLive && ShotPhase == 0 && FParse::Param(FCommandLine::Get(), TEXT("ShotCombat")))
        if (auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
        {
            CombatTimer -= Dt;
            ACampusZombie* Target = nullptr;
            float Best = 3500.f;
            for (auto* Z : Zombies)
                if (IsValid(Z) && Z->IsAlive() && FVector::Dist(Z->GetActorLocation(), Player->GetActorLocation()) < Best)
                {
                    Best = FVector::Dist(Z->GetActorLocation(), Player->GetActorLocation());
                    Target = Z;
                }
            if (Target && CombatTimer <= 0)
            {
                CombatTimer = .32f;
                const FVector Aim = FMath::RandBool() ? Target->HeadLocation() : Target->GetActorLocation() + FVector(0, 0, 30);
                if (Player->GetController())
                    Player->GetController()->SetControlRotation((Aim - Player->Camera->GetComponentLocation()).Rotation());
                Player->Attack();
            }
        }
    float ShotTime = 4.5f;
    FParse::Value(FCommandLine::Get(), TEXT("ShotTime="), ShotTime);
    // -ShotDogs: frame the pair just before the shot (they settle wherever they came to rest).
    if (FParse::Param(FCommandLine::Get(), TEXT("ShotDogs")) && ShotPhase == 0 && Dogs.Num() && ShotSettle > ShotTime - .4f)
        if (auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
        {
            FVector Mid = FVector::ZeroVector;
            int32 N = 0;
            for (auto* D : Dogs) if (IsValid(D)) { Mid += D->GetActorLocation(); ++N; }
            auto* PC = Cast<APlayerController>(Player->GetController());
            if (N && PC && !DogShotCamera)
            {
                // A low side-on camera at dog height, as a photographer would kneel for it.
                Mid /= N;
                const FVector From = Mid - Player->GetActorRightVector() * 340 + Player->GetActorForwardVector() * 120 + FVector(0, 0, 25);
                DogShotCamera = GetWorld()->SpawnActor<ACameraActor>(From, (Mid + FVector(0, 0, 5) - From).Rotation());
                if (DogShotCamera)
                {
                    DogShotCamera->GetCameraComponent()->SetFieldOfView(50.f);
                    PC->SetViewTarget(DogShotCamera);
                }
            }
        }
    // -ShotSplash: two things hit the water ahead of the camera 1.6 s and 0.7 s before the frame.
    if (FParse::Param(FCommandLine::Get(), TEXT("ShotSplash")) && ShotPhase == 0)
        if (auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
        {
            const FVector Ahead = Player->Camera->GetComponentLocation() + Player->Camera->GetForwardVector().GetSafeNormal2D() * 900;
            if (SplashShots == 0 && ShotSettle > ShotTime - 1.6f) { ++SplashShots; Splash(Ahead + Player->GetActorRightVector() * -220, 1.3f); }
            if (SplashShots == 1 && ShotSettle > ShotTime - .7f) { ++SplashShots; Splash(Ahead + Player->GetActorRightVector() * 260 + Player->Camera->GetForwardVector().GetSafeNormal2D() * 300, .7f); }
        }
    // -ShotReact: strike the nearest infected 0.12 s before the frame (a physical hit reaction).
    // -ShotDowned: shoot its legs out 2 s before the frame.
    {
        const bool bReact = FParse::Param(FCommandLine::Get(), TEXT("ShotReact"));
        const bool bDowned = FParse::Param(FCommandLine::Get(), TEXT("ShotDowned"));
        const float Lead = bDowned ? 2.f : .12f;
        if ((bReact || bDowned) && ShotPhase == 0 && !bShotStruck && ShotSettle > ShotTime - Lead && Zombies.Num() && IsValid(Zombies.Last()))
            if (auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
            {
                bShotStruck = true;
                ACampusZombie* Z = Zombies.Last();
                Z->Health = 100;
                const FVector From = Player->GetActorLocation();
                if (bDowned)
                {
                    const FVector Shin = Z->GetActorLocation() - FVector(0, 0, 60);
                    Z->TakeHit(1, From, Shin, false, false, false);
                    Z->TakeHit(1, From, Shin, false, false, false);
                }
                else Z->TakeHit(1, From, Z->GetMesh()->GetBoneLocation(TEXT("Spine1")) + FVector(0, 0, 10), true, false, false);
            }
    }
    Hero::Portrait(GetWorld());
    if (ShotPhase == 0 && ShotSettle > ShotTime)
    {
        IStreamingManager::Get().StreamAllResources(8.f);
        if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
            PC->ConsoleCommand(FString::Printf(TEXT("HighResShot 1920x1080 filename=%s"), *ShotPath));
        ShotPhase = 1;
        ShotSettle = 0;
    }
    else if (ShotPhase == 1 && ShotSettle > 2.f)
    {
        ShotPhase = 2;
        UE_LOG(LogTemp, Display, TEXT("HeroShot captured %s"), *ShotPath);
        FPlatformMisc::RequestExit(false);
    }
}

// Opt-in smoke test exercises the same inputs and collision queries as play.
void ACampusGameMode::VerifyInfected(AStudentCharacter* Player)
{
    auto Check = [this](bool bOK, const TCHAR* Label)
    {
        bCheckPassed &= bOK;
        UE_LOG(LogTemp, Display, TEXT("Infected check %s | %s"), bOK ? TEXT("PASS") : TEXT("FAIL"), Label);
    };
    if (CheckStep == 0 && Elapsed > .5f)
    {
        Player->Give(EWeapon::Pistol);
        SpawnZombie(Player->GetActorLocation()+FVector(135,0,10), EZombieKind::Walker);
        Zombies.Last()->MakeLurker();
        ++CheckStep;
    }
    else if (CheckStep == 1 && Elapsed > 1)
    {
        auto* Z = Zombies.Last();
        Check(Z->Skin && Cast<UInfectedAnim>(Z->GetMesh()->GetAnimInstance()), TEXT("skin and pose driver"));
        Player->Shove();
        Check(Player->HitFeedback > 0 && Player->ShoveCooldown > 3, TEXT("shove interrupts attack"));
        ++CheckStep;
    }
    else if (CheckStep == 2 && Elapsed > 1.5f)
    {
        Check(FVector::Dist2D(Zombies.Last()->GetActorLocation(), Player->GetActorLocation()) > 155, TEXT("knockback"));
        Player->ThrowFlare();
        SpawnZombie(Player->GetActorLocation()+FVector(310,-160,10), EZombieKind::Crawler);
        ++CheckStep;
    }
    else if (CheckStep == 3 && Elapsed > 3.1f)
    {
        Check(FlareTime > 0 && bLanded && Player->Flares == 1, TEXT("flare landed"));
        auto* Z = Zombies.Last();
        const FVector Head = Z->HeadLocation();
        UE_LOG(LogTemp, Display, TEXT("Crawler head %s, velocity %s, flare %s"), *Head.ToString(), *Z->GetVelocity().ToString(), *FlareAt.ToString());
        Check(Head.Z > 10 && Head.Z < 92, TEXT("crawler pose near ground"));
        Check(FVector::DotProduct(Z->GetVelocity(), FlareAt - Z->GetActorLocation()) > 0, TEXT("crawler follows flare"));
        Player->GetController()->SetControlRotation((Head - Player->Camera->GetComponentLocation()).Rotation());
        ++CheckStep;
    }
    else if (CheckStep == 4)
    {
        auto* Target = Zombies.Last();
        Player->GetController()->SetControlRotation((Target->HeadLocation() - Player->Camera->GetComponentLocation()).Rotation());
        Player->Attack();
        Check(!Zombies.Last()->IsAlive() && Player->Kills == 1, TEXT("crawler headshot"));
        ++CheckStep;
    }
    else if (CheckStep == 5 && Elapsed > 4)
    {
        ResetRound();
        Check(!Flare && FlareTime == 0 && Player->Flares == 2 && Player->ShoveCooldown == 0 && Alive() == 0, TEXT("restart and dormant feeders"));
        Check(Alive(true) == 1, TEXT("one dormant feeder"));
        // Skip the openers, then try to overfill each wave with screamer calls.
        for (int32 I = 1; I <= FinalWave; ++I)
        {
            StartWave();
            SkipCinematic();
            const int32 Limit = WaveLimit(I);
            Check(Remaining() == WaveSize(I) && Alive(true) <= Limit, TEXT("opening group and wave total"));
            for (int32 J = 0; J < 16; ++J)
                CallPack({-4400., -1200. + J * 420., 100.});
            Check(Alive(true) <= Limit && Remaining() == WaveSize(I), TEXT("screamer respects wave limits"));
            for (auto* Z : Zombies)
                if (IsValid(Z) && Z->IsAlive() && !Z->bFeeder) Z->Destroy();
        }
        ToSpawn = 0;
        CallPack({-4400, 0, 100});
        Check(Alive() == 0, TEXT("no extra hunter after final spawn"));
        Run = ERun::Story;
        Stage = ChPower;
        for (int32 J = 0; J < 10; ++J) CallPack({-4400., -1500. + J * 330., 100.});
        Check(Alive() == 6, TEXT("story limit"));
        Stage = ChPad;
        for (int32 J = 0; J < 6; ++J) CallPack({-4000., -1500. + J * 600., 100.});
        Check(Alive() == 9, TEXT("extraction limit"));
        Run = ERun::Waves;
        Stage = ChDock;
        UE_LOG(LogTemp, Display, TEXT("Infected checks %s"), bCheckPassed ? TEXT("PASSED") : TEXT("FAILED"));
        ++CheckStep;
        FPlatformMisc::RequestExit(false);
    }
}

// -VerifyRagdoll: kills one infected of each body, then checks that every corpse lies on the ground.
void ACampusGameMode::VerifyRagdoll(AStudentCharacter* Player)
{
    static TArray<TWeakObjectPtr<ACampusZombie>> Dead;
    PhaseTimer = FMath::Max(PhaseTimer, 60.f);   // no wave (or its opening cinematic) during this test
    bHeel = true;   // the dogs stay at heel: this test measures the infected alone
    if (CheckStep == 0 && Elapsed > .5f)
    {
        const EStrain Kinds[] = { EStrain::Drifter, EStrain::Brute, EStrain::Screamer, EStrain::Stalker };
        for (int32 I = 0; I < 4; ++I)
        {
            const FVector Dir = FRotator(0, I * 90.f + 45.f, 0).Vector();
            SpawnZombie(Player->GetActorLocation() + Dir * 380 + FVector(0, 0, 10), I == 3 ? EZombieKind::Crawler : EZombieKind::Walker, Kinds[I]);
            Dead.Add(Zombies.Last());
        }
        ++CheckStep;
    }
    else if (CheckStep == 1 && Elapsed > 1.5f)
    {
        for (int32 I = 0; I < Dead.Num(); ++I)
            if (Dead[I].IsValid())
            {
                Dead[I]->TakeHit(99, Player->GetActorLocation(), Dead[I]->HeadLocation(), I % 2 == 0, I == 2, I == 1);
            }
        ++CheckStep;
    }
    else if (CheckStep == 2 && Elapsed > 7.5f)
    {
        bool bOK = true;
        for (auto& W : Dead)
        {
            ACampusZombie* Z = W.Get();
            if (!Z) { bOK = false; UE_LOG(LogTemp, Display, TEXT("Ragdoll: corpse destroyed early")); continue; }
            auto* M = Z->GetMesh();
            const FVector Hips = M->GetBoneLocation(TEXT("Hips"));
            FHitResult Hit;
            FCollisionQueryParams Q;
            Q.AddIgnoredActor(Z);
            const bool bGround = GetWorld()->LineTraceSingleByChannel(Hit, Hips + FVector(0, 0, 150), Hips - FVector(0, 0, 3000), ECC_WorldStatic, Q);
            const float Height = bGround ? float(Hips.Z - Hit.ImpactPoint.Z) : 9999.f;
            const int32 Simulated = (M->IsSimulatingPhysics(TEXT("Hips")) ? 10 : 0) + (M->IsAnySimulatingPhysics() ? 1 : 0);
            UE_LOG(LogTemp, Display, TEXT("Ragdoll %s mesh=%s pa=%s sim=%d/%d hips=%s ground=%s(%s) height=%.1f actorZ=%.1f life=%.1f"),
                   *Z->GetName(), *GetNameSafe((UObject*)M->GetSkeletalMeshAsset()), *GetNameSafe((UObject*)M->GetPhysicsAsset()), Simulated, M->Bodies.Num(),
                   *Hips.ToString(), *Hit.ImpactPoint.ToString(), *GetNameSafe((UObject*)Hit.GetComponent()), Height, Z->GetActorLocation().Z, Z->GetLifeSpan());
            bOK &= Height < 45.f;
        }
        bCheckPassed &= bOK;
        for (auto& W : Dead) if (W.IsValid()) W->BeginSink();
        ++CheckStep;
    }
    else if (CheckStep == 3 && Elapsed > 13.f)
    {
        int32 Left = 0;
        for (auto& W : Dead) Left += W.IsValid() ? 1 : 0;
        UE_LOG(LogTemp, Display, TEXT("Ragdoll: %d of %d corpses remain after sinking"), Left, Dead.Num());
        bCheckPassed &= Left == 0;
        // Hit reactions: a tough lurker takes a torso blow, then two leg shots.
        SpawnZombie(Player->GetActorLocation() + Player->GetActorForwardVector() * 420 + FVector(0, 0, 10), EZombieKind::Walker);
        Reactor = Zombies.Last();
        Reactor->MakeLurker();
        Reactor->Health = 100;
        ++CheckStep;
    }
    else if (CheckStep == 4 && Elapsed > 14.f && Reactor.IsValid() && (!Reactor->IsEmerging() || Elapsed > 20.f))   // after its scream
    {
        auto* M = Reactor->GetMesh();
        ReactSpan = FVector::Dist(M->GetBoneLocation(TEXT("Head")), M->GetBoneLocation(TEXT("Hips")));
        {
            const float Stand = float(M->GetBoneLocation(TEXT("Head")).Z - (Reactor->GetActorLocation().Z - Reactor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
            const bool bUp = Stand > 125;
            UE_LOG(LogTemp, Display, TEXT("Ragdoll check %s | living infected stands upright (head %.1f cm above feet, sim=%d)"),
                   bUp ? TEXT("PASS") : TEXT("FAIL"), Stand, M->IsAnySimulatingPhysics() ? 1 : 0);
            bCheckPassed &= bUp;
        }
        ReactBase = Reactor->GetActorTransform().InverseTransformPosition(M->GetBoneLocation(TEXT("Head")));
        Reactor->TakeHit(1, Player->GetActorLocation(), M->GetBoneLocation(TEXT("Spine1")), true, false, false);
        const bool bSim = M->IsSimulatingPhysics(TEXT("Spine1")) && !M->IsSimulatingPhysics(TEXT("Hips"));
        UE_LOG(LogTemp, Display, TEXT("Ragdoll check %s | chest simulates, hips stay animated"), bSim ? TEXT("PASS") : TEXT("FAIL"));
        bCheckPassed &= bSim;
        ReactPeak = 0;
        ReactAt = Elapsed;
        ++CheckStep;
    }
    else if (CheckStep == 5 && Reactor.IsValid())
    {
        auto* M = Reactor->GetMesh();
        const FVector Head = Reactor->GetActorTransform().InverseTransformPosition(M->GetBoneLocation(TEXT("Head")));
        ReactPeak = FMath::Max(ReactPeak, float(FVector::Dist(Head, ReactBase)));
        const float Span = FVector::Dist(M->GetBoneLocation(TEXT("Head")), M->GetBoneLocation(TEXT("Hips")));
        if (Span > ReactSpan * 1.35f || Span < ReactSpan * .5f)
        {
            UE_LOG(LogTemp, Display, TEXT("Ragdoll check FAIL | body stretched during reaction (%.1f vs %.1f)"), Span, ReactSpan);
            bCheckPassed = false;
        }
        if (Elapsed > ReactAt + 1.5f)
        {
            const bool bBack = !M->IsSimulatingPhysics(TEXT("Spine1")) && Reactor->React <= 0;
            UE_LOG(LogTemp, Display, TEXT("Ragdoll check %s | reaction peak %.1f cm, back to animation %s"),
                   bBack && ReactPeak > 4 && ReactPeak < 90 ? TEXT("PASS") : TEXT("FAIL"), ReactPeak, bBack ? TEXT("yes") : TEXT("no"));
            bCheckPassed &= bBack && ReactPeak > 4 && ReactPeak < 90;
            const FVector Shin = Reactor->GetActorLocation() - FVector(0, 0, 60);
            Reactor->TakeHit(1, Shin - Reactor->GetActorForwardVector() * 200, Shin, false, false, false);
            Reactor->TakeHit(1, Shin - Reactor->GetActorForwardVector() * 200, Shin, false, false, false);
            ++CheckStep;
        }
    }
    else if (CheckStep == 6 && Elapsed > ReactAt + 3.5f && Reactor.IsValid())
    {
        const float HeadZ = float(Reactor->HeadLocation().Z);
        FHitResult Hit;
        FCollisionQueryParams Q;
        Q.AddIgnoredActor(Reactor.Get());
        GetWorld()->LineTraceSingleByChannel(Hit, Reactor->GetActorLocation(), Reactor->GetActorLocation() - FVector(0, 0, 400), ECC_WorldStatic, Q);
        const float Above = HeadZ - float(Hit.ImpactPoint.Z);
        const bool bDown = Reactor->bDowned && Reactor->Kind == EZombieKind::Crawler && Reactor->IsAlive() && Above < 95;
        UE_LOG(LogTemp, Display, TEXT("Ragdoll check %s | two leg shots: crawling, head %.1f cm above ground"), bDown ? TEXT("PASS") : TEXT("FAIL"), Above);
        bCheckPassed &= bDown;
        UE_LOG(LogTemp, Display, TEXT("Ragdoll checks %s"), bCheckPassed ? TEXT("PASSED") : TEXT("FAILED"));
        ++CheckStep;
        FPlatformMisc::RequestExit(false);
    }
}

void ACampusGameMode::Tick(float Dt)
{
    Super::Tick(Dt);
    Elapsed += Dt;
    if (Bake::Dumping() && Elapsed > .2f) { Bake::Finish(); FPlatformMisc::RequestExit(false); return; }
    // -PerfLog: real frame times over ten seconds once shaders have settled, then exit.
    static const bool bPerf = FParse::Param(FCommandLine::Get(), TEXT("PerfLog"));
    if (bPerf)
    {
        static TArray<double> Times;
        static double Last = 0, Began = 0;
        const double Now = FPlatformTime::Seconds();
        if (!Began) Began = Now;
        if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) Began = Now;
        if (Now - Began > 12 && Last > 0) Times.Add((Now - Last) * 1000);
        Last = Now;
        // -PerfCrowd=<n>: a whole wave standing in view, moving on the spot.
        static int32 Crowd = [] { int32 V = 0; FParse::Value(FCommandLine::Get(), TEXT("PerfCrowd="), V); return V; }();
        if (auto* Me = UGameplayStatics::GetPlayerPawn(this, 0); Me && Crowd > 0 && Now - Began > 3)
        {
            const FVector Fwd = Me->GetControlRotation().Vector().GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0);
            for (int32 I = 0; I < Crowd; ++I)
            {
                SpawnZombie(Me->GetActorLocation() + Fwd * (350 + 90 * I) + Right * (((I * 5) % 7 - 3) * (55.f + 12 * I)) + FVector(0, 0, 20), EZombieKind::Walker);
                Zombies.Last()->SetActorTickEnabled(false);
            }
            Crowd = 0;
        }
        SpawnTimer = 5;
        static bool bProfiled = false;
        if (Now - Began > 10 && !bProfiled && FParse::Param(FCommandLine::Get(), TEXT("GPUProfile")))
        {
            bProfiled = true;
            GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
        }
        if (Now - Began > 22)
        {
            Times.Sort();
            double Sum = 0;
            for (double T : Times) Sum += T;
            UE_LOG(LogTemp, Display, TEXT("Perf: mean %.1f ms (%.0f fps), median %.1f, 99th %.1f, frames %d; game %.1f render %.1f rhi %.1f gpu %.1f"), Sum / Times.Num(), 1000 * Times.Num() / Sum,
                Times[Times.Num() / 2], Times[Times.Num() * 99 / 100], Times.Num(),
                FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(GRHIThreadTime),
                FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
            FPlatformMisc::RequestExit(false);
        }
    }
    TickGrounding();
    if (!InCinematic())
    {
        PlayTime += Dt;
        BannerTime = FMath::Max(0.f, BannerTime - Dt);
        ToastTime = FMath::Max(0.f, ToastTime - Dt);
    }
    TickCapture(Dt);
    TickFlare(Dt);
    TickBlood(Dt);
    const float RealDt = Dt / FMath::Max(UGameplayStatics::GetGlobalTimeDilation(GetWorld()), .001f);
    Hero::TickSmooth(RealDt);
    TickCinematic(RealDt);
    TickVoices(RealDt);
    if (!InCinematic()) CineGrace = FMath::Max(0.f, CineGrace - RealDt);
    if (FParse::Param(FCommandLine::Get(), TEXT("Trailer"))) TickTrailer(RealDt);
    if (FParse::Param(FCommandLine::Get(), TEXT("VerifyCinematics")))
    {
        VerifyCinematics(RealDt);
        return;
    }
    for (UPointLightComponent* L : FlickerLights)
        if (L && L->CastShadows && FMath::FRand() < Dt * 9.f && Droplets.Num() < 700)
            Droplets.Add({L->GetComponentLocation() - FVector(0, 0, 45) + FMath::VRand() * 12.f,
                          FVector(FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(60.f, 160.f)),
                          FMath::FRandRange(.25f, .6f), false, true});
    // Fires breathe; failing lamps stutter and drop out.
    for (int32 I = 0; I < FlickerLights.Num(); ++I)
        if (UPointLightComponent* L = FlickerLights[I])
        {
            const float T = GetWorld()->GetTimeSeconds() * (L->CastShadows ? 7.f : 13.f) + I * 3.7f;
            float K = L->CastShadows
                ? .75f + .25f * FMath::PerlinNoise1D(T) + .12f * FMath::Sin(T * 2.3f)
                : (FMath::PerlinNoise1D(T * .4f) > .25f ? .05f : 1.f);
            L->SetIntensity((FlickerBase.IsValidIndex(I) ? FlickerBase[I] * K : L->Intensity) * (TrailerLampScale.IsValidIndex(I) ? TrailerLampScale[I] : 1.f));
        }
    // Interior light only reads as a glow once the sky dims; by day it is a faint warm glimpse.
    const float Dark = 1.f - (Weather ? Weather->Daylight : 1.f);
    if (LobbyGlow)
    {
        // A failing generator: the lobby glows amber at night and stutters; restored power holds steady.
        const float Night = Stage>=ChRoomFour ? .8f : FMath::PerlinNoise1D(GetWorld()->GetTimeSeconds() * 1.7f) > .35f ? .12f : .55f;
        LobbyGlow->SetScalarParameterValue(TEXT("Interior"), Night * FMath::SmoothStep(.35f, .9f, Dark) * TrailerWindowScale);
        for (auto* L : LobbyLights) if (L) L->SetIntensity(420.f * Night / .55f * FMath::SmoothStep(.5f, .95f, Dark) * TrailerWindowScale);
    }
    // The film's night shots black out every window (the grid is down); the Dome is the only light.
    // Otherwise the grid has been down for six weeks: a candle here and there, until the Dome's power reaches the campus.
    static const bool bFilm = FParse::Param(FCommandLine::Get(), TEXT("Trailer"));
    const float Lit = bTrailerBlackout ? 0.f : TrailerWindowScale * (bFilm ? 1.f : FMath::Lerp(.16f, 1.f, Grid));
    const float Windows = Dark * Lit;
    if (WindowGlow) WindowGlow->SetScalarParameterValue(TEXT("Interior"), FMath::Lerp(.35f, 2.5f, Dark) * Lit);
    for (auto* G : Glazing) if (G) G->SetScalarParameterValue(TEXT("Interior"), FMath::Lerp(.25f, 2.5f, Dark) * Lit);
    if (FMath::Abs(Windows - CityDark) > .02f) { CityDark = Windows; Hero::SetCityLights(Windows); }
    if (FParse::Param(FCommandLine::Get(), TEXT("VerifyCourtPhysics")) && IsValid(Luggage))
    {
        if (PhysicsCheckPhase == 0 && Elapsed > 2)
        {
            RestPosition = Luggage->GetComponentLocation();
            UE_LOG(LogTemp, Display, TEXT("Luggage settled Z=%.2f speed=%.2f mass=%.2f"), RestPosition.Z,
                Luggage->GetPhysicsLinearVelocity().Size(), Luggage->GetMass());
            Luggage->AddImpulse(FVector(2500, 0, 1800));
            ++PhysicsCheckPhase;
        }
        else if (PhysicsCheckPhase == 1 && Elapsed > 2.4)
        {
            UE_LOG(LogTemp, Display, TEXT("Luggage impulse displacement=%.2f"), FVector::Dist(RestPosition, Luggage->GetComponentLocation()));
            ++PhysicsCheckPhase;
            ResetRound();
            UE_LOG(LogTemp, Display, TEXT("Luggage reset Z=%.2f speed=%.2f"), Luggage->GetComponentLocation().Z,
                Luggage->GetPhysicsLinearVelocity().Size());
            const bool bOK = RestPosition.Z > 0 && RestPosition.Z < 60 && FVector::Dist(RestPosition, Luggage->GetComponentLocation()) < 200;
            UE_LOG(LogTemp, Display, TEXT("Court physics checks %s"), bOK ? TEXT("PASSED") : TEXT("FAILED"));
            FPlatformMisc::RequestExit(false);
        }
    }
    if (Snow)
    {
        for (int32 I = 0; I < Snow->GetInstanceCount(); ++I)
        {
            FTransform T;
            Snow->GetInstanceTransform(I, T, true);
            const float Sway = FMath::Sin(Elapsed * (1.3f + (I % 7) * .2f) + I) * 60.f;
            FVector P = T.GetLocation() + FVector(-40 + Sway, 25 + Sway * .5f, -45 - I % 25) * Dt;
            T.SetRotation(FQuat(FVector(1, .3f, .2f).GetSafeNormal(), Dt * (2.f + I % 5)) * T.GetRotation());
            if (P.Z < 0) P.Z = 1300;
            if (P.X < -2800) P.X = 3300;
            if (P.Y > 2100) P.Y = -2100;
            T.SetLocation(P);
            Snow->UpdateInstanceTransform(I, T, true, I == Snow->GetInstanceCount() - 1, true);
        }
    }
    auto* Player = Cast<AStudentCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Player && FParse::Param(FCommandLine::Get(), TEXT("VerifyDogs")))
    {
        VerifyDogs(Player);
        return;
    }
    if (Player && FParse::Param(FCommandLine::Get(), TEXT("VerifyInfected")))
    {
        VerifyInfected(Player);
        return;
    }
    if (Player && FParse::Param(FCommandLine::Get(), TEXT("VerifyRagdoll")))
    {
        VerifyRagdoll(Player);
        return;
    }
    if (Player && FParse::Param(FCommandLine::Get(), TEXT("VerifyWater")))
    {
        VerifyWater(Player);
        return;
    }
    if (Weather && Player)
    {
        float Tension=0;
        for (auto* Z : Zombies)
            if (IsValid(Z) && Z->IsAlive() && Z->bAware)
                Tension=FMath::Max(Tension,1.f-float(FVector::Distance(Z->GetActorLocation(),Player->GetActorLocation()))/2250.f);
        Weather->Danger=bWon ? 0 : FMath::Clamp(Tension+(Player->Health<35 ? .4f : 0.f),0.f,1.f);
        Weather->Evacuation=Mem==EMem::First ? MemAir : Cine==ECine::DayCards ? (CineShot==2 ? 1.f : 0.f) : Stage==ChDome ? 0.f : Cine==ECine::Inbound ? .82f : bWon && Run==ERun::Story ? 1.f-FMath::SmoothStep(4.f,11.f,Flyout)
            : Stage==ChPad ? FMath::Clamp(1.f-Rescue/16.f,0.f,1.f) : 0.f;
    }
    if (Mem != EMem::Off) { TickMemory(Dt, Player); return; }
    if (Day != EDay::Off) { TickDay(Dt, Player); return; }
    if (InCinematic()) return;
    if (bWon && Run==ERun::Story)
    {
        if (Flyout<15.f)
        {
            Flyout+=Dt;
            PoseAircraft(0,Flyout);
            if (Flyout>=15.f && Aircraft && Blades)
            {
                Aircraft->SetActorHiddenInGame(true);
                Blades->SetActorHiddenInGame(true);
            }
        }
        if (Player && FParse::Param(FCommandLine::Get(),TEXT("VerifyExpedition"))) VerifyStory(Player);
        return;
    }
    if (!Player || Player->Health <= 0 || bWon || bCapture) return;
    if (Run==ERun::Explore) return;
    if (Run==ERun::Story)
    {
        if (FParse::Param(FCommandLine::Get(),TEXT("VerifyExpedition"))) VerifyStory(Player);
        StoryTick(Dt,Player);
        return;
    }

    switch (Phase)
    {
    case EPhase::Intermission:
        PhaseTimer -= Dt;
        if (PhaseTimer <= 0) StartWave();
        return;
    case EPhase::Fighting:
    {
        WaveClock += Dt;
        SpawnTimer -= Dt;
        if (SpawnTimer <= 0 && CanSpawnInfected())
        {
            FVector P;
            if (FindSpawnPoint(P))
            {
                const float Roll = Rand.FRand();
                const float Runner = FMath::Clamp(.12f * (Wave - 2), 0.f, .45f);
                const float Crawler = Wave >= 2 ? .15f : 0.f;
                const auto Kind=Roll<Runner ? EZombieKind::Runner : Roll<Runner+Crawler ? EZombieKind::Crawler : EZombieKind::Walker;
                const auto Archetype=Kind==EZombieKind::Runner ? (Rand.FRand()<.5f ? EStrain::Stalker : EStrain::Hunter) :
                    Kind==EZombieKind::Crawler || Rand.FRand()<.54f ? EStrain::Drifter :
                    Wave>=3 && Rand.FRand()<.36f ? EStrain::Brute : Wave>=2 && Rand.FRand()<.45f ? EStrain::Screamer : EStrain::Sleeper;
                SpawnZombie(P,Kind,Archetype);
                if (Zombies.Num() && Archetype==EStrain::Drifter && Kind==EZombieKind::Walker && Rand.FRand() < .35f)
                    Zombies.Last()->MakeLurker();
                --ToSpawn;
            }
            SpawnTimer = FMath::Max(.7f, 3.f - .42f * Wave);
        }
        if (ToSpawn == 0 && Alive() <= 2)        // a wave never ends in a hunt for one that is looking the other way
            for (auto* Z : Zombies) if (IsValid(Z) && Z->IsAlive() && !Z->bAware && !Z->bWatcher) Z->Alert(false);
        if (ToSpawn == 0 && Alive() == 0)
        {
            if (Wave >= FinalWave)
            {
                Phase = EPhase::Barricade;
                SpawnTimer = 10.f;
                Announce(TEXT("SEAL THE DOME"), 4.f);
                Notify(TEXT("Reach the entrance beneath the Dome and hold E to barricade it."));
                PlayCinematic(ECine::WaveClear);
            }
            else
            {
                Phase = EPhase::Intermission;
                PhaseTimer = 12.f;
                Player->Flares = FMath::Min(3, Player->Flares + 1);
                Notify(TEXT("Flare resupplied   /   Q to lure the infected"));
                Announce(FString::Printf(TEXT("WAVE %d SURVIVED"), Wave), 3.f);
                PlayCinematic(ECine::WaveClear);
            }
        }
        return;
    }
    case EPhase::Barricade:
    {
        // Stragglers keep coming while the player works on the door.
        SpawnTimer -= Dt;
        FVector P;
        if (SpawnTimer <= 0 && CanSpawnInfected() && FindSpawnPoint(P))
        {
            SpawnZombie(P, Rand.FRand() < .6f ? EZombieKind::Runner : EZombieKind::Walker);
            SpawnTimer = 4.f;
        }
        const FVector PlayerLocation = Player->GetActorLocation();
        FHitResult DoorObstruction;
        FCollisionQueryParams DoorQuery;
        DoorQuery.AddIgnoredActor(Player);
        const bool bDoorBlocked = GetWorld()->LineTraceSingleByChannel(DoorObstruction, PlayerLocation, Entrance, ECC_Visibility, DoorQuery);
        const bool bAtDoor = FVector::Dist2D(PlayerLocation, Entrance) < 260
            && FMath::Abs(PlayerLocation.Z - Entrance.Z) < 120 && !bDoorBlocked;
        if (bAtDoor && Player->bInteracting)
        {
            Barricade = FMath::Min(3.f, Barricade + Dt);
            if (Barricade >= 3)
            {
                bWon = true;
                Phase = EPhase::Won;
                Player->GetCharacterMovement()->StopMovementImmediately();
                // Whoever is inside turns the Dome on: it is seen for miles.
                if (!Floods.Num()) BuildFloods();
                PowerDome(1);
                for (auto* L : Floods) if (L) L->SetIntensity(L->Intensity * .22f);      // the waves' wider exposure
                PlayCinematic(ECine::Victory);
                // Boards nailed across the middle doors, wherever their face is: scanned planks if they are here.
                FHitResult Face;
                FCollisionQueryParams Skip;
                Skip.AddIgnoredActor(Player);
                Skip.bTraceComplex = true;
                const bool bFace = GetWorld()->LineTraceSingleByChannel(Face, FVector(2300, 30, 150), FVector(3200, 30, 150), ECC_Visibility, Skip);
                const double X = (bFace ? Face.ImpactPoint.X : 2600) - 26;      // proud of the door frame
                UStaticMesh* Plank = Hero::Mega(TEXT("wooden_planks_vkbhceaqx"));
                const float Tilt[] = {-9, 6, -4, 11, -7};
                for (int32 I = 0; I < 5; ++I)
                {
                    const FVector At(X - (I % 2) * 5, 0, 66 + I * 55);
                    if (!Plank)
                    {
                        BarricadeActors.Add(Shape(GetWorld(), TEXT("Cube"), At, FVector(.04f, 2.7f, .2f), FLinearColor(.09f, .06f, .04f), false, FRotator(0, 0, Tilt[I])));
                        continue;
                    }
                    // Long side across the doorway, thin side to the door.
                    const FBox B = Plank->GetBoundingBox();
                    const FVector E = B.GetExtent();
                    const int32 Long = E.X >= E.Y && E.X >= E.Z ? 0 : E.Y >= E.Z ? 1 : 2, Thin = E.X <= E.Y && E.X <= E.Z ? 0 : E.Y <= E.Z ? 1 : 2;
                    FVector LongV = FVector::ZeroVector, ThinV = FVector::ZeroVector;
                    LongV[Long] = 1;
                    ThinV[Thin] = 1;
                    const FQuat Q = FRotationMatrix::MakeFromYX(FRotator(0, 0, Tilt[I]).RotateVector(FVector(0, I % 2 ? 1 : -1, 0)), FVector(-1, 0, 0)).ToQuat()
                        * FRotationMatrix::MakeFromYX(LongV, ThinV).ToQuat().Inverse();
                    const float Size = 135.f / E[Long];
                    // The scan is a wide panel: narrow it to a board, then centre it where it is nailed.
                    FVector Scale(Size);
                    Scale[3 - Long - Thin] = 13.f / E[3 - Long - Thin];
                    if (auto* A = Hero::Place(GetWorld(), Plank, At, Q.Rotator(), false, Size))
                    {
                        A->SetActorScale3D(Scale);
                        A->SetActorLocation(At - Q.RotateVector(B.GetCenter() * Scale));
                        BarricadeActors.Add(A);
                    }
                }
            }
        }
        else Barricade = FMath::Max(0.f, Barricade - Dt);
        return;
    }
    default:
        return;
    }
}

// ================================================================== gore and impact feedback
void ACampusGameMode::Spray(const FVector& At, const FVector& Dir, int32 Count, float Speed, bool bSnow)
{
    if (bLowGore && !bSnow) Count = Count / 4;
    const FVector Base = Dir.GetSafeNormal();
    for (int32 I = 0; I < Count && Droplets.Num() < 700; ++I)
    {
        const FVector V = (Base + FMath::VRand() * .55f).GetSafeNormal() * Speed * FMath::FRandRange(.35f, 1.15f);
        Droplets.Add({At + FMath::VRand() * 4.f, V, bSnow ? FMath::FRandRange(1.5f, 3.5f) : FMath::FRandRange(.6f, 2.2f), bSnow});
    }
}

// Water thrown up where something breaks the Charles: a crown of white spray, rings of droplets
// falling back, and the sound scaled with the impact.
void ACampusGameMode::Splash(const FVector& At, float Strength)
{
    const float S = FMath::Clamp(Strength, .1f, 2.f);
    const FVector P(At.X, At.Y, Charles::Height(At.X, At.Y, GetWorld()->GetTimeSeconds(), Weather ? Weather->Storm : 0.f));
    for (int32 I = 0; I < int32(46 * S) && Droplets.Num() < 700; ++I)
    {
        const float A = FMath::FRandRange(0.f, 2 * PI);
        const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
        const FVector V = Out * FMath::FRandRange(60.f, 220.f) * S + FVector(0, 0, FMath::FRandRange(260.f, 620.f) * S);
        Droplets.Add({P + Out * FMath::FRandRange(5.f, 30.f) * S, V, FMath::FRandRange(1.f, 2.6f), true});
    }
    Sound(TEXT("Splash"), P, FMath::Clamp(.35f + .45f * S, .2f, 1.f), FMath::FRandRange(.88f, 1.12f) / FMath::Sqrt(S));
    if (Weather) Weather->Ripple(P, .25f + S);
}

void ACampusGameMode::Splat(const FVector& At, const FVector& Normal, float Size, float Wet)
{
    if (bLowGore && FMath::FRand() < .7f) return;
    if (!DecalMaterial) return;
    // Project onto whatever is below / behind the point.
    FHitResult Hit;
    FCollisionQueryParams Q;
    Q.bTraceComplex = true;
    FVector Point = At, N = Normal;
    if (GetWorld()->LineTraceSingleByChannel(Hit, At + Normal * 30, At - Normal * 400, ECC_WorldStatic, Q))
    {
        Point = Hit.ImpactPoint;
        N = Hit.ImpactNormal;
    }
    FRotator Rot = (-N).Rotation();
    Rot.Roll = FMath::FRandRange(0.f, 360.f);
    UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), DecalMaterial, FVector(24, Size, Size), Point, Rot, 0.f);
    if (!Decal) return;
    if (auto* M = Decal->CreateDynamicMaterialInstance())
    {
        M->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));
        M->SetScalarParameterValue(TEXT("Wet"), Wet);
    }
    Decal->SetSortOrder(Decals.Num() % 16);
    Decals.Add(Decal);
    while (Decals.Num() > 320)
    {
        if (Decals[0].IsValid()) Decals[0]->DestroyComponent();
        Decals.RemoveAt(0);
    }
}

void ACampusGameMode::Pool(const FVector& At, float Size)
{
    if (bLowGore) Size *= .45f;
    const int32 Before = Decals.Num();
    UMaterialInterface* Procedural = DecalMaterial;
    if (MegaBlood.Num()) DecalMaterial = MegaBlood[FMath::RandRange(0, MegaBlood.Num() - 1)];
    Splat(At + FVector(0, 0, 40), FVector::UpVector, Size, 1.f);
    DecalMaterial = Procedural;
    if (Decals.Num() > Before && Decals.Last().IsValid())
    {
        UDecalComponent* D = Decals.Last().Get();
        Pools.Add({D, 0.f, D->DecalSize});
        D->DecalSize = FVector(24, Size * .15f, Size * .15f);
        D->MarkRenderStateDirty();
    }
}

void ACampusGameMode::Fountain(USkeletalMeshComponent* Mesh, FName Bone, float Seconds)
{
    if (bLowGore) return;
    Jets.Add({Mesh, Bone, Seconds});
}

void ACampusGameMode::HitStop(float Seconds)
{
    if (bCapture) return;
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), .05f);
    HitStopUntil = FPlatformTime::Seconds() + Seconds;
}

void ACampusGameMode::AlertNear(const FVector& At, float Radius)
{
    for (auto* Z : Zombies)
        if (IsValid(Z) && Z->IsAlive() && !Z->bAware && !Z->bFaithful && FVector::Dist(Z->GetActorLocation(), At) < Radius)
            Z->Alert(false);
}

void ACampusGameMode::TickBlood(float Dt)
{
    if (HitStopUntil > 0 && FPlatformTime::Seconds() >= HitStopUntil)
    {
        UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
        HitStopUntil = 0;
    }
    // Arterial jets from severed necks.
    for (int32 I = Jets.Num() - 1; I >= 0; --I)
    {
        FFountainJet& J = Jets[I];
        J.Time -= Dt;
        if (!J.Mesh.IsValid() || J.Time <= 0) { Jets.RemoveAt(I); continue; }
        const FTransform Neck = J.Mesh->GetBoneTransform(J.Mesh->GetBoneIndex(J.Bone));
        const float Pulse = .55f + .45f * FMath::Sin(GetWorld()->GetTimeSeconds() * 11.f);
        Spray(Neck.GetLocation(), Neck.GetRotation().GetUpVector() + FVector(0, 0, .8f), int32(6 * Pulse * FMath::Min(1.f, J.Time)), 420.f * Pulse);
    }
    // Pools spread out over a few seconds.
    for (int32 I = Pools.Num() - 1; I >= 0; --I)
    {
        FPoolGrowth& P = Pools[I];
        if (!P.Decal.IsValid()) { Pools.RemoveAt(I); continue; }
        P.T = FMath::Min(1.f, P.T + Dt / 7.f);
        const float S = FMath::InterpEaseOut(.15f, 1.f, P.T, 2.f);
        P.Decal->DecalSize = FVector(P.Full.X, P.Full.Y * S, P.Full.Z * S);
        P.Decal->MarkRenderStateDirty();
        if (P.T >= 1.f) Pools.RemoveAt(I);
    }
    // Droplets: ballistic flight, then a splat where they land.
    TArray<FTransform> Red, White, Glow;
    FCollisionQueryParams Q;
    Q.bTraceComplex = true;
    for (int32 I = Droplets.Num() - 1; I >= 0; --I)
    {
        FDroplet& D = Droplets[I];
        if (D.bEmber)
        {
            // Hot sparks: carried up on the fire's draught, drifting, burning out.
            D.V += FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 40.f) * Dt;
            D.P += D.V * Dt;
            D.Size -= Dt * .22f;
            if (D.Size <= 0) { Droplets.RemoveAtSwap(I); continue; }
            Glow.Add(FTransform(FRotator::ZeroRotator, D.P, FVector(D.Size * .012f)));
            continue;
        }
        D.V.Z -= 980.f * Dt;
        D.V *= 1.f - (D.bSnow ? 2.5f : .6f) * Dt;
        const FVector Next = D.P + D.V * Dt;
        FHitResult Hit;
        if (D.V.Z < 0 && Charles::InBasin(Next.X) && Next.Z < Charles::WaterZ + 4) { Droplets.RemoveAtSwap(I); continue; }
        if (GetWorld()->LineTraceSingleByChannel(Hit, D.P, Next, ECC_WorldStatic, Q) || Next.Z < -400.f)
        {
            if (!D.bSnow && FMath::FRand() < .28f)
                Splat(Hit.bBlockingHit ? Hit.ImpactPoint : Next, Hit.bBlockingHit ? Hit.ImpactNormal : FVector::UpVector,
                      FMath::FRandRange(8.f, 22.f) * D.Size);
            Droplets.RemoveAtSwap(I);
            continue;
        }
        D.P = Next;
        const FVector Stretch(1.f, 1.f, 1.f + FMath::Min(D.V.Size() / 300.f, 2.5f));
        const FTransform T(FRotationMatrix::MakeFromZ(D.V.GetSafeNormal()).Rotator(), D.P, Stretch * D.Size * .012f);
        (D.bSnow ? White : Red).Add(T);
    }
    if (BloodDrops) { BloodDrops->ClearInstances(); if (Red.Num()) BloodDrops->AddInstances(Red, false, true); }
    if (SnowPuffs) { SnowPuffs->ClearInstances(); if (White.Num()) SnowPuffs->AddInstances(White, false, true); }
    if (Embers) { Embers->ClearInstances(); if (Glow.Num()) Embers->AddInstances(Glow, false, true); }
}

void ACampusGameMode::PlaceVictims()
{
    // People who did not make it: bodies in the snow, some with something still feeding on them.
    struct FScene { FVector At; int32 Feeders; float Yaw; };
    const FScene Scenes[] = {
        {{-2950, 520, 0}, 0, 30.f},       // beside the student's suitcase trail
        {{-7900, -1450, 0}, 1, 160.f},    // on the west walk
        {{-500, 1620, 0}, 0, 250.f},      // under the lamps by the east wing
        {{1250, -980, 0}, 0, 90.f},       // fell on the forecourt
    };
    for (const FScene& S : Scenes)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if (auto* Body = GetWorld()->SpawnActor<ACampusZombie>(S.At + FVector(0, 0, 90), FRotator(0, S.Yaw, 0), Params))
        {
            Body->MakeCorpse(Rand);
            Zombies.Add(Body);
        }
        Pool(S.At, Rand.FRandRange(150.f, 220.f));
        for (int32 K = 0; K < 6; ++K)
            Splat(S.At + FVector(Rand.FRandRange(-260.f, 260.f), Rand.FRandRange(-260.f, 260.f), 0), FVector::UpVector,
                  Rand.FRandRange(18.f, 60.f), .6f);
        for (int32 F = 0; F < S.Feeders; ++F)
        {
            const FVector Off = FRotator(0, S.Yaw + 90.f + F * 150.f, 0).Vector() * 95.f;
            FActorSpawnParameters ZP;
            ZP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
            if (auto* Z = GetWorld()->SpawnActor<ACampusZombie>(S.At + Off + FVector(0, 0, 100), FRotator::ZeroRotator, ZP))
            {
                Z->Setup(EZombieKind::Walker, 1, Rand);
                Z->MakeFeeder(S.At);
                Zombies.Add(Z);
            }
        }
    }
}

// ================================================================== HUD
static FSlateFontInfo Face(float Scale, bool bSpeech)
{
    static const FString Titling = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Fonts/BebasNeue-Regular.ttf"));
    static const FString Speech = FPaths::ConvertRelativePathToFull(FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Medium.ttf"));
    return FSlateFontInfo(bSpeech ? Speech : Titling, (bSpeech ? 13.f : 14.5f) * Scale);
}

FVector2D ACampusHUD::Measure(const FString& Text, float Scale, bool bSpeech) const
{
    return FSlateApplication::IsInitialized()
        ? FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Face(Scale, bSpeech))) : FVector2D::ZeroVector;
}

void ACampusHUD::Label(const FString& Text, float X, float Y, FLinearColor Color, float Scale, bool bCenter, bool bSpeech)
{
    if (!Canvas || Text.IsEmpty() || Color.A <= .004f) return;
    if (bCenter) X -= Measure(Text, Scale, bSpeech).X / 2;
    FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Text), Face(Scale, bSpeech), Color);
    // The item draws nothing without a UFont, even when the font info names a file: give it one that selects the runtime cache.
    static const UFont* Runtime = []
    {
        UFont* Font = NewObject<UFont>(GetTransientPackage());
        Font->FontCacheType = EFontCacheType::Runtime;
        Font->AddToRoot();
        return Font;
    }();
    Item.Font = Runtime;
    Item.EnableShadow(FLinearColor(0, 0, 0, Color.A * .8f), FVector2D(1.5f, 1.5f));
    Item.BlendMode = SE_BLEND_Translucent;
    Canvas->DrawItem(Item);
}

void ACampusHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* GM = Mode(GetWorld());
    auto* Player = Cast<AStudentCharacter>(GetOwningPawn());
    if (!Canvas || !GM || !Player) return;
    const float W = Canvas->SizeX, H = Canvas->SizeY;
    const float S = FMath::Clamp(H / 1080.f, .6f, 2.f);
    const FLinearColor Soft(.88f, .9f, .95f, .92f), Dim(.7f, .74f, .8f, .75f), Warm(1.f, .78f, .45f, 1.f);
    const float M = 36 * S;
    if (GM->Black > 0) DrawRect(FLinearColor(0, 0, 0, GM->Black), 0, 0, W, H);

    // A 2.39:1 matte, including on ultrawide displays.
    const float Matte = FMath::Max(0.f, (H - W / 2.39f) * .5f);
    if (GM->CineBars > 0.f)
    {
        const float Bar = Matte * FMath::InterpEaseInOut(0.f, 1.f, GM->CineBars, 2.f);
        DrawRect(FLinearColor::Black, 0, 0, W, Bar);
        DrawRect(FLinearColor::Black, 0, H - Bar, W, Bar);
    }
    // Speech, wherever the camera is: in the lower bar of a scene, or low in the frame during play.
    auto Speech = [&]
    {
        if (GM->SubText.IsEmpty() || Player->bCleanView) return;
        const float Y = !GM->InCinematic() ? H * .8f : Matte > 84 * S ? H - Matte * .5f - 34 * S : H - Matte - 76 * S;
        Label(GM->SubSpeaker, W / 2, Y, Warm, 1.02f * S, true);
        Label(GM->SubText, W / 2, Y + 25 * S, FLinearColor(.97f, .97f, .95f, 1), 1.35f * S, true, true);
    };
    if (GM->InCinematic())
    {
        const float A = GM->CineTitleAlpha;
        if (A > 0.f && GM->Run==ERun::Story)
        {
            // Feather the water reflections under the titles without obscuring the skyline.
            const float X = W * .075f, Y = H - Matte - 161*S;
            for (int I=0; I<64; ++I)
                DrawRect(FLinearColor(0,.006f,.012f,A*.63f*FMath::Square((I+1)/64.f)),0,H-Matte-(64-I)*6*S,W,6*S);
            DrawRect(FLinearColor(Warm.R,Warm.G,Warm.B,A),X,Y+9*S,48*S,3*S);
            Label(GM->CineSubtitle, X+64*S, Y, FLinearColor(1,.84f,.61f,A), 1.45f*S);
            Label(GM->CineTitle, X, Y+30*S, FLinearColor(1,.97f,.91f,A), 4.15f*S);
        }
        else if (A > 0.f && !GM->CineTitle.IsEmpty())
        {
            const float Y = H * .69f;
            DrawRect(FLinearColor(Warm.R, Warm.G, Warm.B, .85f * A), W / 2 - 34 * S, Y - 14 * S, 68 * S, 2 * S);
            Label(GM->CineTitle, W / 2, Y, FLinearColor(1.f, .93f, .82f, A), 2.3f * S, true);
            if (!GM->CineSubtitle.IsEmpty())
                Label(GM->CineSubtitle.ToUpper(), W / 2, Y + 50 * S, FLinearColor(Soft.R, Soft.G, Soft.B, .9f * A), .95f * S, true);
        }
        if (!GM->bCapture && !FParse::Param(FCommandLine::Get(),TEXT("DogReel")) && !FParse::Param(FCommandLine::Get(),TEXT("StoryFrames")) && !FParse::Param(FCommandLine::Get(),TEXT("StoryReel")))
            Label(TEXT("SPACE   SKIP"), W - M - 120 * S, H - FMath::Max(36*S, Matte*.55f), FLinearColor(Dim.R, Dim.G, Dim.B, .7f * GM->CineBars), .9f * S);
        Speech();
        return;
    }
    Speech();

    if (Player->Health <= 0 || GM->bWon)
    {
        // Dying is seen before it is read: the words wait for the head to settle on the ground.
        const float Fade = GM->bWon ? 1.f : FMath::SmoothStep(2.6f, 4.6f, Player->DeathAge);
        DrawRect(FLinearColor(0, 0, 0, .65f * Fade), 0, 0, W, H);
        if (Fade <= .02f) return;
        const FLinearColor Big(Warm.R, Warm.G, Warm.B, Fade), Small(Soft.R, Soft.G, Soft.B, Fade);
        Label(GM->bWon ? (GM->Run==ERun::Story ? *(GM->Ending.IsEmpty() ? FString(TEXT("FOR WHOEVER COMES NEXT")) : GM->Ending) : TEXT("THE DOME IS SEALED")) : GM->Run==ERun::Story ? (Hero::bDayOne ? TEXT("CAUGHT") : TEXT("THE CHANNEL GOES QUIET")) : TEXT("YOU DID NOT MAKE IT HOME"), W / 2, H * .4f, Big, 3.6f * S, true);
        if (Hero::bDayOne && GM->Run==ERun::Story) Label(TEXT("R   TRY AGAIN"), W / 2, H * .5f, Small, 1.3f * S, true);
        else Label(FString::Printf(TEXT("%s     %d KILLS     R  %s"),
            GM->Run==ERun::Story ? (GM->bWon ? (GM->bSaved ? TEXT("JO AND ELI CAME HOME") : TEXT("JO AND ELI DID NOT")) : GM->DayName()) :
                GM->bWon ? TEXT("KILLIAN COURT SECURED") : *FString::Printf(TEXT("FELL ON WAVE %d"), GM->Wave), Player->Kills,
            GM->Run==ERun::Story && !GM->bWon && (Hero::bDayOne || GM->Mem!=ACampusGameMode::EMem::Off || GM->Saved.Stage>ChDock) ? TEXT("TRY AGAIN FROM THIS CHAPTER") : TEXT("PLAY AGAIN")),
            W / 2, H * .5f, Small, 1.3f * S, true);
        return;
    }
    if (GM->bCapture && FParse::Param(FCommandLine::Get(),TEXT("Scenic"))) return;
    if (Player->bCleanView && !GM->bWon && Player->Health>0) return;
    if (GM->Run==ERun::Explore)
    {
        Label(TEXT("FREE ROAM     /     M   Next landmark     F4   Photo view     F6   Weather"),M,M,Soft,S);
    }
    else if (GM->Run==ERun::Story && !GM->bWon)
    {
        const FVector P=Player->GetActorLocation();
        const FVector To=GM->Guide(P)-P;
        const float Angle=FMath::FindDeltaAngleDegrees(Player->GetControlRotation().Yaw,To.Rotation().Yaw);
        const TCHAR* Direction=FMath::Abs(Angle)>145 ? TEXT("BEHIND") : Angle<-15 ? TEXT("< LEFT") :
            Angle>15 ? TEXT("RIGHT >") : TEXT("AHEAD");
        // The objective speaks when it changes, on Tab, and when the player is lost; then it gets out of the way.
        const float Show=FMath::Max(Player->bPack ? 1.f : 0.f,FMath::Clamp(FMath::Min(GM->StageAge*2,11.f-GM->StageAge),0.f,1.f));
        DrawRect(FLinearColor(Warm.R,Warm.G,Warm.B,Show),M-13*S,M+2*S,3*S,58*S);
        Label(FString::Printf(TEXT("%s     %dm   %s"),GM->DayName(),FMath::RoundToInt(float(To.Size()/100)),Direction),M,M,FLinearColor(Warm.R,Warm.G,Warm.B,Show),1.05f*S);
        Label(GM->Task(),M,M+25*S,FLinearColor(Soft.R,Soft.G,Soft.B,Show),1.75f*S);
        if (GM->Spool>0)
        {
            const float Done=1-GM->Spool/ACampusGameMode::SpoolTime;
            Label(TEXT("THE LAST LIGHT"),W/2,M,Warm,1.3f*S,true);
            DrawRect({0,0,0,.55f},W/2-190*S,M+32*S,380*S,4*S);
            DrawRect(Warm,W/2-190*S,M+32*S,380*S*Done,4*S);
            if (GM->Stall>=0)
            {
                const bool bAt=FVector::Dist2D(P,FVector(300,0,0))<330;
                Label(bAt ? TEXT("HOLD E    RESTART IT") : TEXT("THE ENGINE HAS DIED"),W/2,bAt ? H*.61f : M+46*S,FLinearColor(1,.25f,.12f),1.3f*S,true);
                if (bAt)
                {
                    DrawRect({0,0,0,.55f},W/2-120*S,H*.66f,240*S,4*S);
                    DrawRect(Warm,W/2-120*S,H*.66f,240*S*FMath::Clamp(GM->Stall/ACampusGameMode::StallTime,0.f,1.f),4*S);
                }
            }
            else if (FVector::Dist2D(P,FVector(300,0,0))>2600) Label(TEXT("RETURN TO THE GENERATOR"),W/2,M+46*S,FLinearColor(1,.25f,.12f),1.2f*S,true);
        }
        if (GM->RecapTime>0 && !GM->Recap.IsEmpty())
        {
            const float A=FMath::Clamp(FMath::Min(GM->RecapTime,(12-GM->RecapTime)*1.5f),0.f,1.f);
            TArray<FString> Rows;
            GM->Recap.ParseIntoArray(Rows,TEXT("|"));
            const float Y=H*.15f;
            DrawRect({0,0,0,.34f*A},W/2-430*S,Y-14*S,860*S,(50+30*Rows.Num())*S);
            Label(TEXT("THE STORY SO FAR"),W/2,Y,FLinearColor(Warm.R,Warm.G,Warm.B,A),.95f*S,true);
            for (int32 I=0;I<Rows.Num();++I) Label(Rows[I],W/2,Y+(26+30*I)*S,FLinearColor(Soft.R,Soft.G,Soft.B,A),1.3f*S,true,true);
        }
        if (GM->Rescue>0)
            Label(FString::Printf(TEXT("HELICOPTER INBOUND    %02d"),FMath::CeilToInt(GM->Rescue)),W/2,M,Warm,1.4f*S,true);
        else if (GM->Spool<=0 && GM->AtTask(P))
        {
            const TCHAR* Prompt=GM->Stage!=ChRoomFour ? GM->TaskPrompt() : Player->Kits>0 ? TEXT("HOLD E    PASS THEM YOUR KIT        G    WALK AWAY") :
                TEXT("HOLD E    TEAR UP YOUR OWN BANDAGES  (15 HEALTH)        G    WALK AWAY");
            Label(Prompt,W/2,H*.61f,Warm,1.14f*S,true);
            DrawRect({0,0,0,.55f},W/2-120*S,H*.66f,240*S,4*S);
            DrawRect(Warm,W/2-120*S,H*.66f,240*S*GM->Hold/1.35f,4*S);
        }
        else if (FMath::Abs(Angle)<39)
        {
            const FVector Screen=Project(P+To+FVector(0,0,78));
            if (Screen.Y>110*S && Screen.Y<H-140*S)
            {
                for (int I : {-1,1}) for (int J : {-1,1})
                    DrawLine(Screen.X+I*7*S,Screen.Y,Screen.X,Screen.Y+J*7*S,FLinearColor(Warm.R,Warm.G,Warm.B,.75f),1.5f*S);
                Label(FString::Printf(TEXT("%dm"),FMath::RoundToInt(float(To.Size()/100))),Screen.X,Screen.Y+11*S,FLinearColor(Warm.R,Warm.G,Warm.B,.7f),.8f*S,true);
            }
        }
    }
    else if (GM->Run==ERun::Waves)
    {
    // Wave status, top left.
    FString Status;
    if (GM->Phase == ACampusGameMode::EPhase::Intermission)
        Status = GM->Wave == 0 ? TEXT("FIRST LIGHT") : FString::Printf(TEXT("NEXT WAVE IN %d"), FMath::CeilToInt(GM->PhaseTimer));
    else if (GM->Phase == ACampusGameMode::EPhase::Barricade) Status = TEXT("SEAL THE DOME  -  HOLD E AT THE ENTRANCE");
    else if (GM->Phase == ACampusGameMode::EPhase::Fighting) Status = FString::Printf(TEXT("WAVE %d / %d"), GM->Wave, ACampusGameMode::FinalWave);
    Label(Status, M, M, Soft, 1.15f * S);
    if (GM->Phase == ACampusGameMode::EPhase::Fighting)
        Label(FString::Printf(TEXT("INFECTED  %d"), GM->Remaining()), M, M + 30 * S, Dim, .85f * S);
    Label(FString::Printf(TEXT("KILLS  %d"), Player->Kills), M, M + 52 * S, Dim, .85f * S);

    // Point toward the last threats, so a distant lurker cannot stall the round.
    const bool bDoor = GM->Phase == ACampusGameMode::EPhase::Barricade;
    if (bDoor || (GM->Phase == ACampusGameMode::EPhase::Fighting && GM->ToSpawn == 0 && GM->Alive() <= 3))
    {
        FVector Target = GM->Entrance;
        double Nearest = TNumericLimits<double>::Max();
        if (!bDoor)
            for (auto* Z : GM->Zombies)
                if (IsValid(Z) && Z->IsAlive() && !Z->bFeeder)
                {
                    const double D = FVector::DistSquared2D(Player->GetActorLocation(), Z->GetActorLocation());
                    if (D < Nearest) { Nearest = D; Target = Z->GetActorLocation(); }
                }
        const FVector To = Target - Player->GetActorLocation();
        if (bDoor || Nearest < TNumericLimits<double>::Max())
        {
            const float Angle = FMath::FindDeltaAngleDegrees(Player->GetControlRotation().Yaw, To.Rotation().Yaw);
            const TCHAR* Bearing = FMath::Abs(Angle) > 145 ? TEXT("BEHIND") : Angle < -18 ? TEXT("< LEFT") :
                Angle > 18 ? TEXT("RIGHT >") : TEXT("AHEAD");
            Label(FString::Printf(TEXT("%s   /   %dm   %s"), bDoor ? TEXT("DOME") : TEXT("INFECTED"),
                FMath::RoundToInt(float(To.Size2D()/100)), Bearing), W/2, M, Warm, .95f*S, true);
        }
    }

    }
    if (GM->PlayTime<16 || Player->bPack || GM->Run==ERun::Explore)
    {
        const FString Modes=TEXT("F1   Story      F2   Waves      F3   Free roam      TAB   Pack");
        Label(Modes,W-M-Measure(Modes,.95f*S).X,M,Soft,.95f*S);
    }
    if (GM->Dogs.Num() && GM->PlayTime<16 && !Player->bPack && !Player->HandsFree())
    {
        const FString Orders=TEXT("J   Fetch kit      L   Fetch ammo      K   Heel / Assist");
        Label(Orders,W-M-Measure(Orders,.95f*S).X,M+28*S,Warm,.95f*S);
    }
    if (Player->Held>0) Label(TEXT("V    BREAK FREE"),W/2,H*.41f,Warm,1.4f*S,true);
    static const bool bShowPack=FParse::Param(FCommandLine::Get(),TEXT("ShowPack"));
    if (Player->bPack || bShowPack)
    {
        const bool bDogs=GM->Dogs.Num()>0;
        const float Wide=430*S,X=W-M-Wide,Top=M+62*S,Tall=(bDogs ? 452 : 268)*S,In=22*S;
        // Smoked glass: a little darker to the edge of the screen, one warm rule along the top.
        for (int I=0; I<16; ++I) 
        {
            const float A=FMath::RoundToFloat(X+Wide*I/16),B=FMath::RoundToFloat(X+Wide*(I+1)/16);
            DrawRect({.008f,.0085f,.01f,.62f+.018f*I},A,Top,B-A,Tall);
        }
        DrawRect({Warm.R,Warm.G,Warm.B,.9f},X,Top,Wide,2*S);
        float Y=Top+18*S;
        auto Value=[&](const FString& Text,FLinearColor Color,float Size){ Label(Text,X+Wide-In-Measure(Text,Size).X,Y,Color,Size); };
        auto Rule=[&]{ DrawRect({1,1,1,.09f},X+In,Y,Wide-2*In,FMath::Max(1.f,S)); Y+=14*S; };
        auto Row=[&](const TCHAR* Key,const FString& Name,const FString& Right,bool bReady)
        {
            DrawRect({1,1,1,bReady ? .13f : .05f},X+In,Y-3*S,28*S,28*S);
            Label(Key,X+In+14*S,Y,bReady ? Warm : Dim,1.02f*S,true);
            Label(Name,X+In+44*S,Y,bReady ? Soft : Dim,1.05f*S);
            Value(Right,bReady ? Soft : Dim,1.05f*S);
            Y+=39*S;
        };
        Label(TEXT("FIELD PACK"),X+In,Y,Warm,1.35f*S);
        Value(FString::Printf(TEXT("%d SCRAP"),Player->Scrap),Soft,1.1f*S);
        Y+=42*S; Rule();
        Row(TEXT("H"),TEXT("Use a field kit"),FString::Printf(TEXT("x%d"),Player->Kits),Player->Kits>0);
        Row(TEXT("C"),TEXT("Make a field kit"),TEXT("2 scrap"),Player->Scrap>=2);
        Row(TEXT("B"),TEXT("Build a barricade"),TEXT("3 scrap"),Player->Scrap>=3);
        Rule();
        Label(FString::Printf(TEXT("%d rounds      %d flares"),Player->Ammo,Player->Flares),X+In,Y,Dim,S);
        Value(FString::Printf(TEXT("%d put down"),Player->Kills),Dim,S);
        if (bDogs)
        {
            Y+=38*S; Rule();
            Row(TEXT("K"),TEXT("Dogs"),GM->bHeel ? TEXT("At heel") : TEXT("Working"),true);
            for (const auto* Dog : GM->Dogs)
            {
                if (!IsValid(Dog)) continue;
                const FString State=Dog->Fetching() ? Dog->Duty() : GM->bHeel ? TEXT("Heel") : Dog->Recovery>0 ?
                    FString::Printf(TEXT("Hurt, %ds"),FMath::CeilToInt(Dog->Recovery)) : TEXT("Ready");
                Label(Dog->IsHusky() ? TEXT("Husky, on guard") : TEXT("Shepherd, cutting them off"),X+In+44*S,Y,Dim,.98f*S);
                Value(State,Dim,.98f*S);
                Y+=30*S;
            }
            Y+=6*S;
            Row(TEXT("J"),TEXT("Send for a kit"),TEXT(""),true);
            Y-=39*S;
            DrawRect({1,1,1,.13f},X+In+212*S,Y-3*S,28*S,28*S);
            Label(TEXT("L"),X+In+226*S,Y,Warm,1.02f*S,true);
            Label(TEXT("For ammunition"),X+In+250*S,Y,Soft,1.05f*S);
        }
    }
    // Body and tools, bottom left: shown when they matter.
    const float BarW = 230 * S, BarY = H - M - 6 * S;
    const float Frac = Player->Health / 100.f;
    const bool bTools = !Player->HandsFree() && (GM->PlayTime < 45 || Player->bPack || GM->FlareTime > 0);
    if (Player->Health < 99.5f || Player->bPack || Player->Energy < 99)
    {
        DrawRect(FLinearColor(0, 0, 0, .45f), M, BarY, BarW, 5 * S);
        DrawRect(FMath::Lerp(FLinearColor(.75f, .06f, .03f), FLinearColor(.85f, .88f, .9f), Frac), M, BarY, BarW * Frac, 5 * S);
        DrawRect(Player->bWinded ? Warm : FLinearColor(.5f,.62f,.66f,.8f),M,BarY-6*S,BarW*Player->Energy/100.f,2*S);
    }
    if (Player->Infection>0)
        Label(FString::Printf(TEXT("INFECTION %d%%    H  TREAT"),FMath::CeilToInt(Player->Infection)),M,BarY-34*S,Warm,1.05f*S);
    if (bTools)
    {
        Label(GM->FlareTime > 0 ? FString::Printf(TEXT("LURE %.0f"), GM->FlareTime) : FString::Printf(TEXT("Q  FLARE x%d"), Player->Flares),
            M, BarY - 60*S, GM->FlareTime > 0 ? Warm : Dim, 1.05f*S);
        Label(Player->ShoveCooldown > 0 ? TEXT("V  ...") : TEXT("V  SHOVE"), M + 118*S, BarY - 60*S, Dim, 1.05f*S);
    }

    if (!Player->HandsFree())     // an ordinary day has nothing in its hands
    {
    // Weapon, bottom right.
    const FWeaponSpec& Spec = WeaponSpec(Player->Current);
    FString Weapon = Spec.Name;
    float TW = Measure(Weapon, 1.25f * S).X;
    Label(Weapon, W - M - TW, H - M - 34 * S, Soft, 1.25f * S);
    FString Slots;
    for (int32 I = 0; I < int32(EWeapon::Count); ++I)
        if (Player->Owned[I]) Slots += FString::Printf(TEXT("%d  "), I + 1);
    const FString Sub = Spec.bRanged
        ? (Player->Reloading > 0 ? FString::Printf(TEXT("%s RELOADING"), *Slots) : FString::Printf(TEXT("%s %d / %d"), *Slots, Player->Clip, Player->Ammo))
        : (Player->Ammo > 0 ? FString::Printf(TEXT("%s ROUNDS %d"), *Slots, Player->Ammo) : Slots);
    TW = Measure(Sub, S).X;
    Label(Sub, W - M - TW, H - M - 8 * S, Dim, S);

    // Crosshair and hit marker.
    const FLinearColor Cross(1, 1, 1, .8f);
    DrawRect(Cross, W / 2 - 1.5f, H / 2 - 1.5f, 3, 3);
    if (Spec.bRanged)
        for (int32 Q = 0; Q < 4; ++Q)
        {
            const FVector2D D = FVector2D(FMath::Cos(Q * PI / 2), FMath::Sin(Q * PI / 2)) * (9 + Player->Recoil * 10);
            DrawLine(W / 2 + D.X, H / 2 + D.Y, W / 2 + D.X * 1.8f, H / 2 + D.Y * 1.8f, Cross, 1.5f);
        }
    if (Player->HitFeedback > 0)
        for (int32 Q = 0; Q < 4; ++Q)
        {
            const FVector2D D(Q % 2 ? 1 : -1, Q / 2 ? 1 : -1);
            DrawLine(W / 2 + D.X * 6, H / 2 + D.Y * 6, W / 2 + D.X * 13, H / 2 + D.Y * 13, FLinearColor(1, .3f, .2f), 2);
        }
    }

    // Banner and toast, centre.
    if (GM->BannerTime > 0)
    {
        const float A = FMath::Clamp(GM->BannerTime, 0.f, 1.f);
        Label(GM->Banner, W / 2, H * .27f, FLinearColor(Warm.R, Warm.G, Warm.B, A), 3.f * S, true);
    }
    if (GM->ToastTime > 0)
        Label(GM->Toast, W / 2, H * .7f, FLinearColor(Soft.R, Soft.G, Soft.B, FMath::Clamp(GM->ToastTime, 0.f, 1.f)), 1.05f * S, true, true);
    if (GM->PlayTime < 14 && !GM->bCapture)
        Label(TEXT("LMB attack   RMB aim   R reload   1-6 weapons   SHIFT sprint   F torch   E interact"),
            W / 2, H - M - 4 * S, Dim, .75f * S, true);

    const float Wound = Player->Health <= 0 ? FMath::Max(0.f, .7f - Player->DeathAge) : FMath::Clamp(Player->DamageFeedback * 1.5f + FMath::Max(0.f, .45f - Frac) * (1.1f + .35f * FMath::Sin(GM->Elapsed * 5.f)), 0.f, .8f);
    if (Wound > .01f)
        for (int32 I = 0; I < 22; ++I)
        {
            const float D = H * .011f * I, T = H * .011f, A = Wound * FMath::Square(1 - I / 22.f);
            const FLinearColor Red(.32f, .004f, 0, A);
            DrawRect(Red, D, D, W - 2 * D, T); DrawRect(Red, D, H - D - T, W - 2 * D, T);
            DrawRect(Red, D, D + T, T, H - 2 * D - 2 * T); DrawRect(Red, W - D - T, D + T, T, H - 2 * D - 2 * T);
        }
    if (GM->Barricade > 0 && !GM->bWon)
    {
        DrawRect(FLinearColor(0, 0, 0, .5f), W / 2 - 151 * S, H * .66f, 302 * S, 6 * S);
        DrawRect(Warm, W / 2 - 150 * S, H * .66f + S, 300 * S * GM->Barricade / 3, 4 * S);
    }
}
