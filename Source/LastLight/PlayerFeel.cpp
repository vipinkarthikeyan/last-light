// How it feels to be in this body: footfall, breath, landings, a lean into the turn, a torch that trails the
// eye, and a heartbeat when there is not much left.
#include "CampusGame.h"
#include "CharlesWeather.h"
#include "FieldDog.h"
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
    if (Health <= 0)
    {
        // Knees, then shoulder, then the side of the head. The view stays there, looking at what comes next.
        const float Was = DeathAge;
        DeathAge += Dt;
        const float T = FMath::Clamp(DeathAge / .95f, 0.f, 1.f);
        const float Drop = T < .4f ? .42f * FMath::SmoothStep(0.f, .4f, T) : .42f + .58f * FMath::Square((T - .4f) / .6f);
        const float Knock = DeathAge > .95f ? FMath::Exp(-(DeathAge - .95f) * 7) * FMath::Abs(FMath::Sin((DeathAge - .95f) * 13)) * 7 : 0;
        Camera->SetRelativeLocation(FVector(0, 18 * Drop, FMath::Lerp(64.f, -74.f, Drop) + Knock));
        FRotator View = PC->GetControlRotation();
        if (Was <= 0)
        {
            DeathView = View;
            DeathTurn = 0;
            float Best = 700;       // the last thing seen is whoever did it
            for (const auto* Z : GM->Zombies)
                if (IsValid(Z) && Z->IsAlive() && Z->bAware)
                    if (const float D = FVector::Dist2D(Z->GetActorLocation(), GetActorLocation()); D < Best)
                    {
                        Best = D;
                        DeathTurn = FMath::FindDeltaAngleDegrees(float(View.Yaw), float((Z->GetActorLocation() - GetActorLocation()).Rotation().Yaw));
                    }
        }
        View.Yaw = DeathView.Yaw + DeathTurn * FMath::SmoothStep(0.f, 1.3f, DeathAge);
        View.Pitch = FMath::Lerp(FRotator::NormalizeAxis(DeathView.Pitch), 7.f, Drop);
        View.Roll = 76 * Drop + Knock * .6f;
        // The lamp rolls back beside the head, so what leans over you is lit.
        Flashlight->SetRelativeLocation(FMath::Lerp(FVector(62, 16, -12), FVector(-46, 24, 10), Drop));
        PC->SetControlRotation(View);
        if (Was < .95f && DeathAge >= .95f) GM->Sound(TEXT("Impact"), GetActorLocation() - FVector(0, 0, 80), .9f, .6f);
    }
    else if (Flashlight->GetRelativeLocation().X < 60) Flashlight->SetRelativeLocation(FVector(62, 16, -12));
    if (Health > 0 && !bSwimming && Climb <= 0)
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
    // Held at the shoulder, turned in to meet the eye line where the eye is looking; the pupil closes on
    // whatever is near, so an arm's-length face is lit, not bleached.
    {
        FHitResult Lit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(TorchReach), false, this);
        const FVector From = Camera->GetComponentLocation(), Way = TorchAim.Vector();
        float D = GetWorld()->LineTraceSingleByChannel(Lit, From, From + Way * 2600, ECC_Visibility, Q) ? Lit.Distance : 2600;
        float Someone = 0;
        auto Near = [&](const AActor* Body, float Inside)
        {
            const FVector To = Body->GetActorLocation() - From;
            const float Range = To.Size();
            if (Range >= 1000 || FVector::DotProduct(To / FMath::Max(Range, 1.f), Way) <= Inside) return;
            Someone = FMath::Max(Someone, FMath::GetMappedRangeValueClamped(FVector2f(450.f, 1000.f), FVector2f(1.f, 0.f), Range));
            if (Range < D) D = FMath::Max(Range - 30, 60.f);
        };
        for (const auto* Z : GM->Zombies) if (IsValid(Z) && !Z->bSinking) Near(Z, .82f);
        for (const auto* Dog : GM->Dogs) if (IsValid(Dog)) Near(Dog, .9f);
        TorchReach = FMath::FInterpTo(TorchReach, D, Dt, D < TorchReach ? 18.f : 4.f);
        TorchBody = FMath::FInterpTo(TorchBody, Someone, Dt, Someone > TorchBody ? 14.f : 3.f);
    }
    Flashlight->SetOuterConeAngle(FMath::GetMappedRangeValueClamped(FVector2f(120.f, 900.f), FVector2f(38.f, 26.f), TorchReach));
    const FVector Lamp = Flashlight->GetComponentLocation();
    const FRotator Beam = (Camera->GetComponentLocation() + TorchAim.Vector() * FMath::Max(TorchReach, 150.f) - Lamp).Rotation();
    Flashlight->SetWorldRotation(Beam + FRotator(FMath::PerlinNoise1D(Now * 1.7f) * Shake, FMath::PerlinNoise1D(Now * 1.3f + 40) * Shake, 0));
    const float Day = GM->Weather ? GM->Weather->Daylight : 1.f;
    const float Torch = []{ float V = 1500; FParse::Value(FCommandLine::Get(), TEXT("Torch="), V); return V; }();
    Flashlight->SetIntensity(Torch * TorchPower * FMath::Lerp(1.f, .62f, TorchBody) * (Health > 0 ? 1.f : .11f) * FMath::Clamp(FMath::Pow(TorchReach / 900.f, TorchReach < 900.f ? 1.55f : 1.25f), .06f, 2.2f));
    // Dark falls mid-fight: a hand goes to the torch without being told, once.
    if (GM->Run == ERun::Waves && Day < .3f && !bTorchOffered && !GM->bCapture && CanAct())
    {
        bTorchOffered = true;
        if (!Flashlight->IsVisible()) { Flashlight->SetVisibility(true); GM->Notify(TEXT("F   TORCH")); }
    }
    // The fill lights stand in for the sky on the infected, so they leave with it.
    const float Sky = FMath::Square(FMath::Clamp(Day, 0.f, 1.f));
    Fill->SetIntensity(FMath::Lerp(26.f, 34.f, Sky));
    Bounce->SetIntensity(FMath::Lerp(170.f, 1100.f, Sky));
    // Your own heart, when it is nearly over.
    if (Health > 0 && Health < 40 && (HeartTimer -= Dt) <= 0)
    {
        HeartTimer = FMath::Lerp(.52f, .95f, Health / 40.f);
        GM->Score(TEXT("Heart"), FMath::Lerp(1.f, .35f, Health / 40.f));
    }
}

// ------------------------------------------------------------------ melee
// Where a bar would lie in a fist: inside the curl of the fingers, running from little finger to index.
static void Fist(const USkeletalMeshComponent* Arms, const TCHAR* Side, FVector& Up, FVector& Hollow, FVector& Out)
{
    auto At = [&](const TCHAR* Bone) { return Arms->GetBoneLocation(FName(*(FString(Bone) + Side))); };
    FVector Row[3] = {FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector};
    const TCHAR* Fingers[] = {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")};
    for (const TCHAR* F : Fingers)
        for (int32 J = 0; J < 3; ++J)
            Row[J] += At(*FString::Printf(TEXT("%s_0%d_"), F, J + 1)) / 4;
    Up = (At(TEXT("index_02_")) - At(TEXT("pinky_02_"))).GetSafeNormal();
    Hollow = (Row[0] + Row[1] + Row[2]) / 3;
    // The thumb closes the ring at the top: lean the bar to its middle.
    const FVector Index = (At(TEXT("index_01_")) + At(TEXT("index_02_")) + At(TEXT("index_03_"))) / 3;
    Hollow += ((At(TEXT("thumb_03_")) + Index) * .5f - Index) * .45f;
    Out = Row[1] - At(TEXT("hand_"));
    Out = (Out - Up * (Out | Up)).GetSafeNormal();
}

void AStudentCharacter::GripWeapon()
{
    UStaticMesh* M = Weapon->GetStaticMesh();
    if (!M) return;
    FVector Up, Hollow, Out;
    Fist(Arms, TEXT("r"), Up, Hollow, Out);
    if (Up.IsNearlyZero() || Out.IsNearlyZero()) return;

    const FWeaponSpec& S = WeaponSpec(Current);
    const FBox B = M->GetBoundingBox();
    const FVector E = B.GetExtent();
    const int32 Long = E.X >= E.Y && E.X >= E.Z ? 0 : E.Y >= E.Z ? 1 : 2;
    const int32 A = (Long + 1) % 3, C = (Long + 2) % 3, Wide = E[A] >= E[C] ? A : C;
    FVector LongV = FVector::ZeroVector, WideV = FVector::ZeroVector, Grip = B.GetCenter();
    LongV[Long] = S.bFlipGrip ? -1 : 1;
    WideV[Wide] = 1;
    const float Hold = Current == EWeapon::Machete ? 9.f : 21.f;     // room below the fist for the other hand
    Grip[Long] = S.bFlipGrip ? B.Max[Long] - Hold : B.Min[Long] + Hold;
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
    // Carried low and tipped away between blows, so the bar never stands in front of what is coming.
    static const FKey Carry{4, 3, -2.6f, 14, -22, 10};
    static const FKey Keys[3][5] = {
        {Carry, {-6, 8, 13, 45, -20, 25}, {12, -2, 11, 8, -50, -5}, {4, -24, 3, -55, -62, -25}, Carry},     // forehand
        {Carry, {-4, -16, 13, -50, -25, -25}, {12, -4, 10, -8, -50, 5}, {4, 14, 4, 48, -62, 20}, Carry},    // backhand
        {Carry, {-10, 3, 17, 8, 38, 6}, {14, -1, 11, 0, -42, 0}, {9, -4, -6, -6, -85, 0}, Carry}};                // overhead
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

// Two-bone IK for one arm, in camera space. Shoulder pins the arm to the viewer; without it the pose's own is used.
void AStudentCharacter::ReachArm(const TCHAR* Side, const FTransform& Goal, const FVector* Shoulder)
{
    const FTransform View = Camera->GetComponentTransform(), Body = Arms->GetComponentTransform();
    auto Rest = [&](const FString& Bone) { return Arms->GetSocketTransform(FName(*Bone)).GetRelativeTransform(View); };
    auto Put = [&](const FString& Bone, const FTransform& X) { Posed->SetBoneTransformByName(FName(*Bone), (X * View).GetRelativeTransform(Body), EBoneSpaces::ComponentSpace); };
    const FString Upper = FString(TEXT("upperarm_")) + Side, Lower = FString(TEXT("lowerarm_")) + Side, Hand = FString(TEXT("hand_")) + Side;
    FTransform S = Rest(Upper), E = Rest(Lower);
    const FVector H = Rest(Hand).GetLocation();
    const double A = FVector::Dist(S.GetLocation(), E.GetLocation()), B = FVector::Dist(E.GetLocation(), H);
    // A torso turns into a swing: let the shoulder give a little toward the goal, then more if the arm runs out.
    FVector From = Shoulder ? *Shoulder : S.GetLocation() + (Goal.GetLocation() - H) * .22;
    FVector To = Goal.GetLocation() - From;
    const double Max = (A + B) * .985;
    if (To.Size() > Max) { From += To.GetSafeNormal() * (To.Size() - Max); To = Goal.GetLocation() - From; }
    const FVector Dir = To.GetSafeNormal();
    const double D = To.Size(), Along = (A * A - B * B + D * D) / (2 * FMath::Max(D, 1.)), Off = FMath::Sqrt(FMath::Max(0., A * A - Along * Along));
    const double Outward = *Side == TEXT('r') ? 10 : -10;
    FVector Pole = Shoulder ? FVector(-4, Outward, -20) : E.GetLocation() - S.GetLocation() - FVector(0, 0, 8);     // elbows hang
    Pole = (Pole - Dir * (Pole | Dir)).GetSafeNormal();
    const FVector Elbow = From + Dir * Along + Pole * Off;
    S.SetRotation(FQuat::FindBetweenVectors(E.GetLocation() - S.GetLocation(), Elbow - From) * S.GetRotation());
    E.SetRotation(FQuat::FindBetweenVectors(H - E.GetLocation(), Goal.GetLocation() - Elbow) * E.GetRotation());
    S.SetLocation(From);
    E.SetLocation(Elbow);
    if (Shoulder)       // no torso behind a pinned arm: fold the collarbone into the joint
        Put(FString(TEXT("clavicle_")) + Side, FTransform(S.GetRotation(), From, FVector(.001f)));
    Put(Upper, S);
    Put(Lower, E);
    Put(Hand, Goal);
}

// Hands stay where the clip has them on the gun; the shoulders hang from the view, so no sleeve crosses the sights.
void AStudentCharacter::PoseGunArms()
{
    Posed->CopyPoseFromSkeletalComponent(Arms);
    for (const TCHAR* Bone : {TEXT("spine_01"), TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")}) Posed->SetBoneScaleByName(Bone, FVector(.001f), EBoneSpaces::ComponentSpace);
    const FTransform View = Camera->GetComponentTransform();
    const FVector Right(-10, 20, -27), Left(-8, -20, -27);
    ReachArm(TEXT("r"), Arms->GetSocketTransform(TEXT("hand_r")).GetRelativeTransform(View), &Right);
    // The clips were made for a fatter handguard: close the palm onto this one.
    FTransform Support = Arms->GetSocketTransform(TEXT("hand_l")).GetRelativeTransform(View);
    Support.AddToTranslation(Current == EWeapon::Rifle ? FVector(0, 6.9f, 1.f) : FVector(0, 1.4f, 0));
    ReachArm(TEXT("l"), Support, &Left);
    Posed->RefreshBoneTransforms();
}

// The idle pose with both hands moved as one round the weapon: shoulders stay, elbows follow (two-bone IK).
void AStudentCharacter::PoseArms(const FVector& Move, const FQuat& Turn)
{
    Posed->CopyPoseFromSkeletalComponent(Arms);
    for (const TCHAR* Bone : {TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r")}) Posed->SetBoneScaleByName(Bone, FVector(.001f), EBoneSpaces::ComponentSpace);
    const FTransform View = Camera->GetComponentTransform();
    auto Rest = [&](const TCHAR* Bone) { return Arms->GetSocketTransform(Bone).GetRelativeTransform(View); };
    const FTransform Right = Rest(TEXT("hand_r")), Left = Rest(TEXT("hand_l"));
    const FTransform Swung(Turn * Right.GetRotation(), Right.GetLocation() + Move);
    ReachArm(TEXT("r"), Swung, nullptr);
    // The other hand comes off the pistol stance and closes on the same bar, a palm's width lower.
    FTransform Second = Left;
    if (Current != EWeapon::Machete)
    {
        FVector UpR, HollowR, UpL, HollowL, Out;
        Fist(Arms, TEXT("r"), UpR, HollowR, Out);
        Fist(Arms, TEXT("l"), UpL, HollowL, Out);
        const FQuat Q = FQuat::FindBetweenNormals(View.InverseTransformVectorNoScale(UpL), View.InverseTransformVectorNoScale(UpR));
        const FVector From = View.InverseTransformPosition(HollowL), To = View.InverseTransformPosition(HollowR - UpR * 9.6f);
        Second = FTransform(Q * Left.GetRotation(), To + Q.RotateVector(Left.GetLocation() - From));
    }
    else
    {
        // One hand is enough for a machete; the other hangs loose, off to the side.
        ReachArm(TEXT("l"), FTransform(Left.GetRotation(), Left.GetLocation() + FVector(-20, -20, -40) + Move * .2f), nullptr);
        Posed->RefreshBoneTransforms();
        return;
    }
    ReachArm(TEXT("l"), Second.GetRelativeTransform(Right) * Swung, nullptr);
    Posed->RefreshBoneTransforms();
}
