// How it feels to be in this body: footfall, breath, landings, a lean into the turn, a torch that trails the
// eye, and a heartbeat when there is not much left.
#include "CampusGame.h"
#include "CharlesWeather.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

void AStudentCharacter::TickFeel(float Dt)
{
    auto* GM = GetWorld()->GetAuthGameMode<ACampusGameMode>();
    auto* PC = Cast<APlayerController>(GetController());
    if (!GM || !PC) return;
    const float Now = GetWorld()->GetTimeSeconds();
    const float Pace = bSwimming ? 0.f : FMath::Clamp(float(GetVelocity().Size2D()) / 470.f, 0.f, 1.5f);
    const float Steady = 1 - .8f * AimAlpha;
    // Landing: the harder the fall, the deeper the knees go.
    if (GetCharacterMovement()->IsFalling()) Fallen = FMath::Max(Fallen, float(-GetVelocity().Z));
    else if (Fallen > 0)
    {
        if (Fallen > 260) { Dip = FMath::Min(20.f, Fallen * .021f); GM->Sound(TEXT("Step"), GetActorLocation(), .7f, .74f); }
        Fallen = 0;
    }
    Dip = FMath::FInterpTo(Dip, 0.f, Dt, 7.f);
    // The eye drops as each foot takes weight; breathing takes over at rest and grows with exhaustion.
    const float Tired = 1 - Energy / 100.f;
    const float Fall = (FMath::Abs(FMath::Sin(BobTime)) - 1) * 2.1f * Pace * Steady;
    const float Breath = FMath::Sin(Now * (1.3f + 1.9f * Tired)) * (.35f + 1.5f * Tired) * Steady;
    if (!bSwimming && Climb <= 0)
        Camera->SetRelativeLocation(FVector(0, FMath::Sin(BobTime) * .9f * Pace * Steady, 64 + Fall + Breath * .5f - Dip));
    // Lean into a strafe, and get knocked sideways by a hit.
    const float Side = float(FVector::DotProduct(GetVelocity(), GetActorRightVector())) / 470.f;
    const float Hit = DamageFeedback > 0 ? FMath::Sin(DamageFeedback * 24) * DamageFeedback * 9 : 0;
    const float Reel = Held > 0 ? FMath::Sin(Now * 21) * 2.6f : 0;
    Roll = FMath::FInterpTo(Roll, Side * 1.1f * Steady + FMath::Sin(BobTime) * .28f * Pace * Steady, Dt, 8.f);
    if (Health > 0)
    {
        FRotator View = PC->GetControlRotation();
        View.Roll = Roll + Hit + Reel;
        PC->SetControlRotation(View);
    }
    // The torch follows the eye a moment late, in a hand that is not quite steady.
    const FRotator Eye = Camera->GetComponentRotation();
    TorchAim = FMath::RInterpTo(TorchAim, Eye, Dt, 10.f);
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(TorchAim.Yaw, Eye.Yaw)) > 40) TorchAim = Eye;
    const float Shake = .35f + 1.1f * Pace + .8f * Tired;
    Flashlight->SetWorldRotation(TorchAim + FRotator(FMath::PerlinNoise1D(Now * 1.7f) * Shake, FMath::PerlinNoise1D(Now * 1.3f + 40) * Shake, 0));
    const float Day = GM->Weather ? GM->Weather->Daylight : 1.f;
    const float Torch = []{ float V = 950; FParse::Value(FCommandLine::Get(), TEXT("Torch="), V); return V; }();
    Flashlight->SetIntensity(Torch * TorchPower);
    // The fill lights stand in for the sky on the infected, so they leave with it.
    const float Sky = FMath::SmoothStep(.05f, .6f, Day);
    Fill->SetIntensity(105.f * FMath::Lerp(.03f, 1.f, Sky));
    Bounce->SetIntensity(1680.f * FMath::Lerp(.012f, 1.f, Sky));
    // Your own heart, when it is nearly over.
    if (Health > 0 && Health < 40 && (HeartTimer -= Dt) <= 0)
    {
        HeartTimer = FMath::Lerp(.52f, .95f, Health / 40.f);
        GM->Score(TEXT("Heart"), FMath::Lerp(1.f, .35f, Health / 40.f));
    }
}

// ------------------------------------------------------------------ melee
void AStudentCharacter::GripWeapon()
{
    UStaticMesh* M = Weapon->GetStaticMesh();
    if (!M) return;
    // Where a bar would lie in this fist: inside the curl of the fingers, running from little finger to index.
    FVector Row[3] = {FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector};
    const TCHAR* Fingers[] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
    for (const TCHAR* F : Fingers)
        for (int32 J = 0; J < 3; ++J)
            Row[J] += Arms->GetBoneLocation(FName(*FString::Printf(TEXT("%s_0%d_r"), F, J + 1))) / 4;
    const FVector Up = (Arms->GetBoneLocation(TEXT("index_02_r")) - Arms->GetBoneLocation(TEXT("pinky_02_r"))).GetSafeNormal();
    FVector Hollow = (Row[0] + Row[1] + Row[2]) / 3;
    // The thumb closes the ring at the top: lean the bar to its middle.
    const FVector Index = (Arms->GetBoneLocation(TEXT("index_01_r")) + Arms->GetBoneLocation(TEXT("index_02_r")) + Arms->GetBoneLocation(TEXT("index_03_r"))) / 3;
    Hollow += ((Arms->GetBoneLocation(TEXT("thumb_03_r")) + Index) * .5f - Index) * .45f;
    FVector Out = Row[1] - Arms->GetBoneLocation(TEXT("hand_r"));
    Out = (Out - Up * (Out | Up)).GetSafeNormal();
    if (Up.IsNearlyZero() || Out.IsNearlyZero()) return;

    const FWeaponSpec& S = WeaponSpec(Current);
    const FBox B = M->GetBoundingBox();
    const FVector E = B.GetExtent();
    const int32 Long = E.X >= E.Y && E.X >= E.Z ? 0 : E.Y >= E.Z ? 1 : 2;
    const int32 A = (Long + 1) % 3, C = (Long + 2) % 3, Wide = E[A] >= E[C] ? A : C;
    FVector LongV = FVector::ZeroVector, WideV = FVector::ZeroVector, Grip = B.GetCenter();
    LongV[Long] = S.bFlipGrip ? -1 : 1;
    WideV[Wide] = 1;
    Grip[Long] = S.bFlipGrip ? B.Max[Long] - 13.f : B.Min[Long] + 13.f;
    const FQuat From = FRotationMatrix::MakeFromXY(LongV, WideV).ToQuat(), To = FRotationMatrix::MakeFromXY(Up, Out).ToQuat();
    const FQuat Q = To * From.Inverse();
    // Held rigidly by the hand: the pose read here is last frame's, so attach relative to that same pose.
    const FTransform Hand = Arms->GetSocketTransform(HandSocket);
    Weapon->SetRelativeTransform(FTransform(Q, Hollow - Q.RotateVector(Grip)).GetRelativeTransform(Hand));
}

void AStudentCharacter::TickSwing(float Dt)
{
    const FWeaponSpec& S = WeaponSpec(Current);
    const float Length = FMath::Clamp(S.Cooldown * .95f, .42f, .72f);
    // -ShotWeapon=N -SwingHold=.32 -SwingKind=0: freeze a weapon (mid-swing) for review stills.
    static int32 Show = -1, Kind = -1;
    static float Hold = -1;
    static bool bRead = false;
    if (!bRead)
    {
        bRead = true;
        FParse::Value(FCommandLine::Get(), TEXT("ShotWeapon="), Show);
        FParse::Value(FCommandLine::Get(), TEXT("SwingHold="), Hold);
        FParse::Value(FCommandLine::Get(), TEXT("SwingKind="), Kind);
    }
    if (Show >= 0 && Show < int32(EWeapon::Count) && int32(Current) != Show) { Owned[Show] = true; Equip(EWeapon(Show)); return; }
    if (Hold >= 0) { SwingAge = Hold * Length - Dt; SwingIndex = FMath::Max(0, Kind); bSwingLanded = true; }
    SwingAge += Dt;
    const float T = FMath::Min(1.f, SwingAge / Length);
    // Keys in camera space: where the fist goes from its rest, and how the weapon turns in it (rest is upright;
    // pitch lays it forward, yaw then swings it). Drawn back, through the target, followed through, home.
    static const float Times[] = {0, .19f, .33f, .5f, 1};
    struct FKey { float X, Y, Z, Yaw, Pitch, Roll; };
    static const FKey Keys[3][5] = {
        {{}, {-6, 8, 13, 45, -20, 25}, {12, -2, 11, 8, -50, -5}, {4, -24, 3, -55, -62, -25}, {}},     // forehand
        {{}, {-4, -16, 13, -50, -25, -25}, {12, -4, 10, -8, -50, 5}, {4, 14, 4, 48, -62, 20}, {}},    // backhand
        {{}, {-10, 3, 17, 8, 38, 6}, {14, -1, 11, 0, -42, 0}, {9, -4, -6, -6, -85, 0}, {}}};                // overhead
    const auto& K = Keys[SwingIndex % 3];
    int32 I = 0;
    while (I < 3 && T > Times[I + 1]) ++I;
    float U = (T - Times[I]) / (Times[I + 1] - Times[I]);
    U = I == 1 ? U * U : I == 2 ? 1 - FMath::Square(1 - U) : FMath::SmoothStep(0.f, 1.f, U);   // accelerate into the blow
    const FKey &P = K[I], &N = K[I + 1];
    auto Mix = [&](float FKey::* F) { return FMath::Lerp(P.*F, N.*F, U); };
    PoseArms(FVector(Mix(&FKey::X), Mix(&FKey::Y), Mix(&FKey::Z)), FRotator(Mix(&FKey::Pitch), Mix(&FKey::Yaw), Mix(&FKey::Roll)).Quaternion());
    if (!bSwingLanded && T >= Times[2]) { bSwingLanded = true; MeleeHit(); }
}

// The idle pose with both hands moved as one round the weapon: shoulders stay, elbows follow (two-bone IK).
void AStudentCharacter::PoseArms(const FVector& Move, const FQuat& Turn)
{
    Posed->CopyPoseFromSkeletalComponent(Arms);
    for (const TCHAR* Bone : {TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")}) Posed->SetBoneScaleByName(Bone, FVector(.001f), EBoneSpaces::ComponentSpace);
    const FTransform View = Camera->GetComponentTransform(), Body = Arms->GetComponentTransform();
    auto Rest = [&](const TCHAR* Bone) { return Arms->GetSocketTransform(Bone).GetRelativeTransform(View); };
    const FTransform Right = Rest(TEXT("hand_r")), Left = Rest(TEXT("hand_l"));
    const FTransform Swung(Turn * Right.GetRotation(), Right.GetLocation() + Move);
    auto Reach = [&](const TCHAR* Side, const FTransform& Goal)
    {
        const FString Upper = FString(TEXT("upperarm_")) + Side, Lower = FString(TEXT("lowerarm_")) + Side, Hand = FString(TEXT("hand_")) + Side;
        FTransform S = Rest(*Upper), E = Rest(*Lower);
        const FVector H = Rest(*Hand).GetLocation();
        const double A = FVector::Dist(S.GetLocation(), E.GetLocation()), B = FVector::Dist(E.GetLocation(), H);
        // A torso turns into a swing: let the shoulder give a little toward the goal, then more if the arm runs out.
        FVector Give = (Goal.GetLocation() - H) * .22;
        FVector To = Goal.GetLocation() - (S.GetLocation() + Give);
        const double Max = (A + B) * .985;
        if (To.Size() > Max) { Give += To.GetSafeNormal() * (To.Size() - Max); To = Goal.GetLocation() - (S.GetLocation() + Give); }
        const FVector From = S.GetLocation() + Give, Dir = To.GetSafeNormal();
        const double D = To.Size(), Along = (A * A - B * B + D * D) / (2 * FMath::Max(D, 1.)), Off = FMath::Sqrt(FMath::Max(0., A * A - Along * Along));
        FVector Pole = E.GetLocation() - S.GetLocation() - FVector(0, 0, 8);     // elbows hang
        Pole = (Pole - Dir * (Pole | Dir)).GetSafeNormal();
        const FVector Elbow = From + Dir * Along + Pole * Off;
        S.SetRotation(FQuat::FindBetweenVectors(E.GetLocation() - S.GetLocation(), Elbow - From) * S.GetRotation());
        E.SetRotation(FQuat::FindBetweenVectors(H - E.GetLocation(), Goal.GetLocation() - Elbow) * E.GetRotation());
        S.SetLocation(From);
        E.SetLocation(Elbow);
        auto Put = [&](const FString& Bone, const FTransform& X) { Posed->SetBoneTransformByName(FName(*Bone), (X * View).GetRelativeTransform(Body), EBoneSpaces::ComponentSpace); };
        Put(Upper, S);
        Put(Lower, E);
        Put(Hand, Goal);
    };
    Reach(TEXT("r"), Swung);
    Reach(TEXT("l"), Left.GetRelativeTransform(Right) * Swung);
    Posed->RefreshBoneTransforms();
}
