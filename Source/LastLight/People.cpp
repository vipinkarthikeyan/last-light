#include "People.h"
#include "HeroScene.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "AnimNodes/AnimNode_CopyPoseFromMesh.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Components/LODSyncComponent.h"
#include "GroomComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    // MetaHuman bodies face +Y in mesh space with +X on their left.
    struct FPersonProxy final : FAnimInstanceProxy
    {
        explicit FPersonProxy(UAnimInstance* Owner) : FAnimInstanceProxy(Owner) {}
        FPersonMotion Motion;

        virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            auto& M = CastChecked<UPersonAnim>(Instance)->Motion;
            M.Time += Dt;
            M.Loop = CastChecked<UPersonAnim>(Instance)->Loop;
            Motion = M;
        }

        static FCompactPoseBoneIndex Find(const FCompactPose& Pose, FName Name)
        {
            const FBoneContainer& Bones = Pose.GetBoneContainer();
            const int32 I = Bones.GetPoseBoneIndexForBoneName(Name);
            return I == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
        }
        static FTransform InMesh(const FCompactPose& Pose, FCompactPoseBoneIndex I)
        {
            FTransform T = Pose[I];
            for (auto P = Pose.GetParentBoneIndex(I); P.IsValid(); P = Pose.GetParentBoneIndex(P)) T = T * Pose[P];
            return T;
        }
        // Turn a bone by a rotation given in mesh space; everything below it follows.
        static void Turn(FCompactPose& Pose, FName Name, const FQuat& Delta)
        {
            const auto I = Find(Pose, Name);
            if (!I.IsValid()) return;
            const auto P = Pose.GetParentBoneIndex(I);
            const FQuat Parent = P.IsValid() ? InMesh(Pose, P).GetRotation() : FQuat::Identity;
            Pose[I].SetRotation((Parent.Inverse() * Delta * Parent * Pose[I].GetRotation()).GetNormalized());
        }
        // Point the bone at its child along a direction in mesh space.
        static void Aim(FCompactPose& Pose, FName Name, FName Child, const FVector& Dir)
        {
            const auto I = Find(Pose, Name), C = Find(Pose, Child);
            if (!I.IsValid() || !C.IsValid()) return;
            const FVector Now = (InMesh(Pose, C).GetLocation() - InMesh(Pose, I).GetLocation()).GetSafeNormal();
            Turn(Pose, Name, FQuat::FindBetweenNormals(Now, Dir.GetSafeNormal()));
        }
        static FQuat About(const FVector& Axis, float Degrees) { return FQuat(Axis, FMath::DegreesToRadians(Degrees)); }

        // Roll the forearm and hand until the palm lies down, then let the fingers close a little.
        static void Rest(FCompactPose& Pose, bool bLeft, float Curl)
        {
            const FString S = bLeft ? TEXT("_l") : TEXT("_r");
            auto At = [&](const TCHAR* Bone) { return InMesh(Pose, Find(Pose, FName(*(Bone + S)))).GetLocation(); };
            if (!Find(Pose, FName(*(TEXT("pinky_01") + S))).IsValid()) return;
            for (const TCHAR* Bone : {TEXT("lowerarm"), TEXT("hand")})
            {
                const FVector Along = (At(TEXT("middle_01")) - At(TEXT("hand"))).GetSafeNormal();
                const FVector Now = FVector::VectorPlaneProject(At(TEXT("index_01")) - At(TEXT("pinky_01")), Along).GetSafeNormal();
                const FVector Want = (FVector::CrossProduct(Along, FVector::ZAxisVector) * (bLeft ? -1 : 1)).GetSafeNormal();
                const float Roll = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Now, Want), Along), FVector::DotProduct(Now, Want));
                const FVector Axis = FCString::Strcmp(Bone, TEXT("hand")) ? (At(TEXT("hand")) - At(TEXT("lowerarm"))).GetSafeNormal() : Along;
                Turn(Pose, FName(*(Bone + S)), FQuat(Axis, FCString::Strcmp(Bone, TEXT("hand")) ? Roll * .6f : Roll));
            }
            const FVector Along = (At(TEXT("middle_01")) - At(TEXT("hand"))).GetSafeNormal();
            const FVector Hinge = FVector::CrossProduct(Along, FVector::ZAxisVector).GetSafeNormal();
            for (const TCHAR* Finger : {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")})
                for (int32 J = 1; J <= 3; ++J) Turn(Pose, FName(*FString::Printf(TEXT("%s_0%d%s"), Finger, J, *S)), About(Hinge, -Curl));
        }

        virtual bool Evaluate(FPoseContext& Out) override
        {
            Out.ResetToRefPose();
            auto& Pose = Out.Pose;
            const float T = Motion.Time + Motion.Phase * 7;
            const float Breath = FMath::Sin(T * 1.5f), Drift = FMath::PerlinNoise1D(T * .23f);
            const FVector X = FVector::XAxisVector, Z = FVector::ZAxisVector;
            struct FLimb { const TCHAR* Bone; const TCHAR* Child; FVector Dir; };
            auto Limbs = [&](std::initializer_list<FLimb> L) { for (const FLimb& B : L) Aim(Pose, B.Bone, B.Child, B.Dir); };
            const auto Pelvis = Find(Pose, TEXT("pelvis"));
            auto Seat = [&](float Height, float Lean)
            {
                if (!Pelvis.IsValid()) return;
                FVector At = Pose[Pelvis].GetTranslation();
                // The pelvis hangs off a root at the feet whose axes match the mesh.
                At.Z = Height;
                Pose[Pelvis].SetTranslation(At);
                Turn(Pose, TEXT("pelvis"), About(X, Lean));
            };
            switch (Motion.Pose)
            {
            case EPose::Lounge:         // one knee up, weight back on the left hand
                Seat(13.5, 16);
                Turn(Pose, TEXT("spine_02"), About(X, -7));
                Turn(Pose, TEXT("spine_04"), About(X, -9));
                Limbs({{TEXT("thigh_l"), TEXT("calf_l"), {.16, .80, .58}}, {TEXT("calf_l"), TEXT("foot_l"), {-.04, .66, -.7}}, {TEXT("foot_l"), TEXT("ball_l"), {.08, .9, -.42}},
                       {TEXT("thigh_r"), TEXT("calf_r"), {-.42, .9, .06}}, {TEXT("calf_r"), TEXT("foot_r"), {.2, .96, -.12}}, {TEXT("foot_r"), TEXT("ball_r"), {-.4, .45, .72}},
                       {TEXT("upperarm_l"), TEXT("lowerarm_l"), {.42, -.42, -.8}}, {TEXT("lowerarm_l"), TEXT("hand_l"), {.12, -.3, -.95}}, {TEXT("hand_l"), TEXT("middle_01_l"), {.5, -.75, -.3}},
                       {TEXT("upperarm_r"), TEXT("lowerarm_r"), {-.25, .3, -.9}}, {TEXT("lowerarm_r"), TEXT("hand_r"), {-.05, .85, -.5}}, {TEXT("hand_r"), TEXT("middle_01_r"), {.05, .95, -.2}}});
                Rest(Pose, false, 9);
                break;
            case EPose::CrossLegged:    // over a book
                Seat(12, -2);
                Turn(Pose, TEXT("spine_02"), About(X, -11));
                Turn(Pose, TEXT("spine_04"), About(X, -13));
                Limbs({{TEXT("thigh_l"), TEXT("calf_l"), {.72, .68, .1}}, {TEXT("calf_l"), TEXT("foot_l"), {-.93, .1, -.2}}, {TEXT("foot_l"), TEXT("ball_l"), {-.75, .6, -.2}},
                       {TEXT("thigh_r"), TEXT("calf_r"), {-.72, .68, .1}}, {TEXT("calf_r"), TEXT("foot_r"), {.9, .4, -.16}}, {TEXT("foot_r"), TEXT("ball_r"), {.75, .6, -.2}},
                       {TEXT("upperarm_l"), TEXT("lowerarm_l"), {.3, .25, -.92}}, {TEXT("lowerarm_l"), TEXT("hand_l"), {-.05, .8, -.58}}, {TEXT("hand_l"), TEXT("middle_01_l"), {-.15, .95, -.2}},
                       {TEXT("upperarm_r"), TEXT("lowerarm_r"), {-.3, .25, -.92}}, {TEXT("lowerarm_r"), TEXT("hand_r"), {.05, .8, -.58}}, {TEXT("hand_r"), TEXT("middle_01_r"), {.15, .95, -.2}}});
                Rest(Pose, true, 9);
                Rest(Pose, false, 12);
                break;
            case EPose::Bench:          // on a seat, hands on the knees
                Seat(56, 6);
                Turn(Pose, TEXT("spine_02"), About(X, -5));
                Limbs({{TEXT("thigh_l"), TEXT("calf_l"), {.2, .97, -.04}}, {TEXT("calf_l"), TEXT("foot_l"), {.02, .16, -.98}}, {TEXT("foot_l"), TEXT("ball_l"), {.15, .9, -.42}},
                       {TEXT("thigh_r"), TEXT("calf_r"), {-.2, .97, -.04}}, {TEXT("calf_r"), TEXT("foot_r"), {-.02, -.06, -.99}}, {TEXT("foot_r"), TEXT("ball_r"), {-.15, .9, -.42}},
                       {TEXT("upperarm_l"), TEXT("lowerarm_l"), {.22, .22, -.95}}, {TEXT("lowerarm_l"), TEXT("hand_l"), {-.1, .9, -.42}}, {TEXT("hand_l"), TEXT("middle_01_l"), {-.1, .95, -.25}},
                       {TEXT("upperarm_r"), TEXT("lowerarm_r"), {-.22, .22, -.95}}, {TEXT("lowerarm_r"), TEXT("hand_r"), {.1, .9, -.42}}, {TEXT("hand_r"), TEXT("middle_01_r"), {.1, .95, -.25}}});
                Rest(Pose, true, 14);
                Rest(Pose, false, 14);
                break;
            default:                    // the loop if it is installed; weight on both feet and arms loose if not
                if (Motion.Loop && Pelvis.IsValid())
                {
                    FBlendedCurve Curve;
                    Curve.InitFrom(Out.Curve);
                    UE::Anim::FStackAttributeContainer Attributes;
                    const float Tall = Pose[Pelvis].GetTranslation().Z;
                    TArray<FVector, TInlineAllocator<128>> Bones;
                    for (const auto I : Pose.ForEachBoneIndex()) Bones.Add(Pose[I].GetTranslation());
                    FAnimationPoseData Data(Pose, Curve, Attributes);
                    Motion.Loop->GetAnimationPose(Data, FAnimExtractContext(double(FMath::Fmod(T * Motion.Rate, Motion.Loop->GetPlayLength()))));
                    // The loop was made on somebody else: keep this person's own bones, and their own height at the hip.
                    int32 K = 0;
                    const float Dip = Pose[Pelvis].GetTranslation().Z / 87.f;
                    for (const auto I : Pose.ForEachBoneIndex())
                    {
                        if (I != Pelvis) Pose[I].SetTranslation(Bones[K]);
                        ++K;
                    }
                    FVector Hip = Pose[Pelvis].GetTranslation();
                    Hip.Z = Tall * FMath::Clamp(Dip, .85f, 1.f);
                    Pose[Pelvis].SetTranslation(Hip);
                }
                else Limbs({{TEXT("upperarm_l"), TEXT("lowerarm_l"), {.2, -.05, -.98}}, {TEXT("lowerarm_l"), TEXT("hand_l"), {.06, .25, -.97}},
                       {TEXT("upperarm_r"), TEXT("lowerarm_r"), {-.2, -.05, -.98}}, {TEXT("lowerarm_r"), TEXT("hand_r"), {-.06, .25, -.97}}});
            }
            if (Motion.Talk > 0)        // the hand comes up on some phrases and not on others
            {
                const float Up = Motion.Talk * FMath::SmoothStep(-.15f, .35f, FMath::PerlinNoise1D(T * .5f + 3));
                const float Beat = .12f * FMath::PerlinNoise1D(T * 2.3f);
                const FVector Down = (InMesh(Pose, Find(Pose, TEXT("hand_r"))).GetLocation() - InMesh(Pose, Find(Pose, TEXT("lowerarm_r"))).GetLocation()).GetSafeNormal();
                Aim(Pose, TEXT("lowerarm_r"), TEXT("hand_r"), FMath::Lerp(Down, FVector(.25 + Beat, .82, .35 + 2 * Beat), Up));
            }
            // Breath and small shifts of weight: nobody alive holds still.
            Turn(Pose, TEXT("spine_03"), About(X, .7f * Breath) * About(FVector::YAxisVector, 1.6f * Drift));
            const FQuat Look = About(Z, Motion.Look.Yaw + 5 * Drift) * About(X, Motion.Look.Pitch + 2 * FMath::PerlinNoise1D(T * .31f + 9));
            Turn(Pose, TEXT("neck_01"), FQuat::Slerp(FQuat::Identity, Look, .4f));
            Turn(Pose, TEXT("head"), FQuat::Slerp(FQuat::Identity, Look, .6f) * About(FVector::YAxisVector, Motion.Look.Roll));
            return true;
        }
    };

    struct FFaceProxy final : FAnimInstanceProxy
    {
        explicit FFaceProxy(UAnimInstance* Owner) : FAnimInstanceProxy(Owner) { Body.bUseAttachedParent = true; }
        FFaceMotion Motion;
        FAnimNode_CopyPoseFromMesh Body;

        virtual void Initialize(UAnimInstance* Owner) override
        {
            FAnimInstanceProxy::Initialize(Owner);
            Body.Initialize_AnyThread(FAnimationInitializeContext(this));
        }
        virtual void CacheBones() override
        {
            FAnimInstanceProxy::CacheBones();
            Body.CacheBones_AnyThread(FAnimationCacheBonesContext(this));
        }
        virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            auto* Face = CastChecked<UFaceAnim>(Instance);
            Face->Motion.Time += Dt;
            Face->Motion.Mood = Face->Mood;
            Motion = Face->Motion;
            Body.PreUpdate(Instance);
        }
        virtual void UpdateAnimationNode(const FAnimationUpdateContext& Context) override
        {
            FAnimInstanceProxy::UpdateAnimationNode(Context);
            Body.Update_AnyThread(Context);
        }
        virtual bool Evaluate(FPoseContext& Out) override
        {
            Out.ResetToRefPose();
            Body.Evaluate_AnyThread(Out);
            const float T = Motion.Time + Motion.Phase * 9;
            if (Motion.Mood)
            {
                FBlendedCurve Mood;
                Mood.InitFrom(Out.Curve);
                Motion.Mood->EvaluateCurveData(Mood, FAnimExtractContext(double(FMath::Fmod(T, FMath::Max(.1f, Motion.Mood->GetPlayLength())))));
                Mood.ForEachElement([&](const UE::Anim::FCurveElement& E) { Out.Curve.Set(E.Name, E.Value * Motion.Weight); });
            }
            // Eyes move in jumps, not glides, and come back to whatever they were on.
            const int32 Beat = FMath::FloorToInt(T * .9f);
            const FVector2f Dart(FMath::Frac(FMath::Sin(Beat * 12.9898f) * 43758.5f) - .5f, FMath::Frac(FMath::Sin(Beat * 78.233f) * 12543.1f) - .5f);
            const FVector2f G = Motion.Gaze + Dart * FVector2f(.14f, .08f) * (Motion.Snarl > 0 ? .35f : 1.f);
            if (Motion.Snarl > 0)
            {
                const float Tic = .16f * FMath::PerlinNoise1D(T * 2.1f), S = FMath::Clamp(Motion.Snarl + Tic, 0.f, 1.f);
                Out.Curve.Set(TEXT("ctrl_expressions_jawopen"), FMath::Clamp(Motion.Jaw + .3f * Tic, 0.f, 1.f));
                struct FPull { const TCHAR* Name; float L, R; };
                for (const FPull& P : {FPull{TEXT("mouthupperlipraise"), .8f, .55f}, {TEXT("mouthlowerlipdepress"), .5f, .7f}, {TEXT("nosewrinkle"), .75f, .6f}, {TEXT("browdown"), .9f, .75f},
                                       {TEXT("mouthstretch"), .3f, .45f}, {TEXT("eyewiden"), .3f, .15f}, {TEXT("mouthcornerdepress"), .3f, .5f}})
                {
                    Out.Curve.Set(FName(*FString::Printf(TEXT("ctrl_expressions_%sl"), P.Name)), S * P.L);
                    Out.Curve.Set(FName(*FString::Printf(TEXT("ctrl_expressions_%sr"), P.Name)), S * P.R);
                }
            }
            const float Cycle = FMath::Fmod(T, 3.7f + FMath::Frac(FMath::Sin(FMath::FloorToFloat(T / 3.7f) * 4.1f) * 91.7f) * .01f);
            const float Blink = Motion.Snarl > 0 ? 0.f : FMath::Max(0.f, 1 - FMath::Abs(Cycle - .1f) / .09f);
            for (const TCHAR* S : {TEXT("l"), TEXT("r")})
            {
                auto Set = [&](const TCHAR* Name, float V) { Out.Curve.Set(FName(*FString::Printf(TEXT("ctrl_expressions_%s%s"), Name, S)), FMath::Clamp(V, 0.f, 1.f)); };
                Set(TEXT("eyelookleft"), G.X);
                Set(TEXT("eyelookright"), -G.X);
                Set(TEXT("eyelookup"), G.Y);
                Set(TEXT("eyelookdown"), -G.Y);
                Set(TEXT("eyeblink"), FMath::Max(Blink, FMath::Max(0.f, -G.Y) * .45f));     // the lid follows the eye down
            }
            return true;
        }
    };
}

FAnimInstanceProxy* UPersonAnim::CreateAnimInstanceProxy() { return new FPersonProxy(this); }
void UPersonAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FPersonProxy*>(Proxy); }
FAnimInstanceProxy* UFaceAnim::CreateAnimInstanceProxy() { return new FFaceProxy(this); }
void UFaceAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FFaceProxy*>(Proxy); }

void UStroll::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function)
{
    Super::TickComponent(Dt, Type, Function);
    AActor* A = GetOwner();
    if (!Corners.Num() || !A) return;
    FVector P = A->GetActorLocation();
    if (FVector::Dist2D(P, Corners[Next]) < 90) Next = (Next + 1) % Corners.Num();
    // Turn as people do, over a few steps, and walk where the body points.
    const float Want = (Corners[Next] - P).Rotation().Yaw - 90;
    FRotator R = A->GetActorRotation();
    R.Yaw = FMath::RInterpTo(FRotator(0, R.Yaw, 0), FRotator(0, Want, 0), Dt, 2.2f).Yaw;
    P += FRotator(0, R.Yaw + 90, 0).Vector() * Speed * Dt;
    FHitResult Hit;
    FCollisionQueryParams Query(NAME_None, false, A);
    if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 70), P - FVector(0, 0, 120), ECC_Visibility, Query) && !Cast<APawn>(Hit.GetActor()))
        P.Z = FMath::FInterpTo(P.Z, Hit.ImpactPoint.Z, Dt, 12);
    A->SetActorLocationAndRotation(P, R);
}

namespace Hero
{
AActor* Person(UWorld* W, const FPersonSpec& Who)
{
    const TCHAR* Name = Who.Name;
    UClass* Class = LoadClass<AActor>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Build/%s/%s/BP_%s.BP_%s_C"), Name, Name, Name, Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
    if (!Class) return nullptr;
    FHitResult Hit;
    // Feet go on the ground, not on the bench or on whoever came first.
    FCollisionQueryParams Query;
    FVector At = Who.Ground;
    for (int32 Try = 0; Try < 6 && W->LineTraceSingleByObjectType(Hit, Who.Ground + FVector(0, 0, 60), Who.Ground - FVector(0, 0, 200), FCollisionObjectQueryParams(ECC_WorldStatic), Query); ++Try)
    {
        At = Hit.ImpactPoint;
        const AActor* On = Hit.GetActor();
        const auto* Prop = On ? On->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        if (Who.Pose != EPose::Bench || !Prop || !Prop->GetStaticMesh() || !Prop->GetStaticMesh()->GetName().Contains(TEXT("street_seating"))) break;
        Query.AddIgnoredActor(On);
    }
    FActorSpawnParameters P;
    P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* A = W->SpawnActor<AActor>(Class, FTransform(FRotator(0, Who.Yaw - 90, 0), At, FVector(Who.Height)), P);
    if (!A) return nullptr;
    // Clothes cut for this body by Tools/people_wear.py: trousers, trainers and, for some, a knitted top.
    auto* Wear = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Wear/SKM_%s_Wear.SKM_%s_Wear"), Name, Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
    auto* Mood = LoadObject<UAnimSequence>(nullptr, TEXT("/MetaHumanCharacter/Optional/Animation/TemplateAnimations/Expression_Loops/HappyA/mhc_mh002_fmn_f_facialloop_happy_f_s001.mhc_mh002_fmn_f_facialloop_happy_f_s001"), nullptr, LOAD_Quiet | LOAD_NoWarn);
    const float Phase = FMath::Frac(FMath::Abs(At.X * .013f + At.Y * .029f));
    const float Pace = 118 + 34 * Phase;
    TInlineComponentArray<USkeletalMeshComponent*> Parts(A);
    USkeletalMeshComponent* Body = nullptr;
    bool bKnit = false;
    for (auto* C : Parts) if (C->GetName() == TEXT("Body")) Body = C;
    if (Wear && Body)
    {
        const float Near[] = {1.f, .42f, .19f, .085f};
        for (int32 K = 0; K < Wear->GetLODNum() && K < 4; ++K) Wear->GetLODInfo(K)->ScreenSize = Near[K];
        auto* Worn = NewObject<USkeletalMeshComponent>(A);
        Worn->SetupAttachment(Body);
        Worn->SetSkeletalMeshAsset(Wear);
        Worn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Worn->RegisterComponent();
        Worn->SetLeaderPoseComponent(Body);
        const TArray<FName> Cuts = Worn->GetMaterialSlotNames();
        for (int32 K = 0; K < Cuts.Num(); ++K)
        {
            const FString Cut = Cuts[K].ToString();
            bKnit |= Cut == TEXT("Knit");
            if (Cut == TEXT("Knit") || Cut == TEXT("Denim") || Cut == TEXT("Canvas"))
                if (auto* Cloth = Worn->CreateDynamicMaterialInstance(K))
                {
                    const FLinearColor Dye = Cut == TEXT("Knit") ? Who.Wear.Top : Cut == TEXT("Denim") ? Who.Wear.Legs : Who.Wear.Shoes;
                    Cloth->SetVectorParameterValue(TEXT("Tint"), Dye);
                    if (Cut != TEXT("Canvas")) Cloth->SetScalarParameterValue(TEXT("Kind"), float(Cut == TEXT("Knit") ? Who.Wear.TopCloth : Who.Wear.LegCloth));
                    Cloth->SetVectorParameterValue(TEXT("Pale"), FMath::Lerp(Dye, FLinearColor(.24f, .28f, .34f), .22f));
                }
        }
    }
    for (auto* C : Parts)
    {
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (Who.Way.IsEmpty() && Who.Pose != EPose::Stand) C->SetForcedLOD(1);
        const TArray<FName> Slots = C->GetMaterialSlotNames();
        for (int32 K = 0; K < Slots.Num(); ++K)
        {
            const FString Slot = Slots[K].ToString();
            const bool bShirt = Slot.EndsWith(TEXT("Shirt"));
            if (!bShirt && !Slot.EndsWith(TEXT("Short"))) continue;
            if (Wear && Body && (bKnit || !bShirt))
            {
                for (int32 Lod = 0; Lod < C->GetNumLODs(); ++Lod) C->ShowMaterialSection(K, 0, false, Lod);
                continue;
            }
            if (auto* Cloth = C->CreateDynamicMaterialInstance(K))
                for (const TCHAR* Dye : {TEXT("diffuse_color_1"), TEXT("diffuse_color_2")}) Cloth->SetVectorParameterValue(Dye, bShirt ? Who.Wear.Top : Who.Wear.Legs);
        }
        if (C->GetName() == TEXT("Face"))
        {
            C->SetAnimInstanceClass(UFaceAnim::StaticClass());
            if (auto* Anim = Cast<UFaceAnim>(C->GetAnimInstance()))
            {
                Anim->Mood = Mood;
                Anim->Motion.Weight = Who.Smile;
                Anim->Motion.Gaze = Who.Gaze;
                Anim->Motion.Phase = Phase;
            }
        }
        if (C != Body) continue;
        C->SetAnimInstanceClass(UPersonAnim::StaticClass());
        if (auto* Anim = Cast<UPersonAnim>(C->GetAnimInstance()))
        {
            Anim->Motion.Pose = Who.Pose;
            Anim->Motion.Look = Who.Look;
            Anim->Motion.Talk = Who.Talk;
            Anim->Motion.Rate = Who.Pose == EPose::Walk ? Pace / (190 * Who.Height) : 1;
            Anim->Loop = LoadObject<UAnimSequence>(nullptr, Who.Pose == EPose::Walk
                ? TEXT("/MetaHumanCharacter/Optional/Animation/UEFNAnimPreset/Locomotion/AS_MH_Neutral_Walk_Loop_F.AS_MH_Neutral_Walk_Loop_F")
                : TEXT("/MetaHumanCharacter/Optional/Animation/UEFNAnimPreset/Locomotion/AS_MH_Neutral_Stand_Idle_Loop.AS_MH_Neutral_Stand_Idle_Loop"), nullptr, LOAD_Quiet | LOAD_NoWarn);
            Anim->Motion.Phase = Phase;
        }
    }
    // Hair. The nearest people keep real strands. Further off the engine draws cards, which catch far too much
    // sky and go grey, so their colour is deepened to match the strands they stand in for.
    const bool bNear = Who.Way.IsEmpty() && Who.Pose != EPose::Stand && Who.Pose != EPose::Bench;
    if (bNear)
        if (auto* Sync = A->FindComponentByClass<ULODSyncComponent>()) Sync->ForcedLOD = 0;
    TInlineComponentArray<UGroomComponent*> Grooms(A);
    for (auto* G : Grooms)
    {
        if (!G->GetName().StartsWith(TEXT("Hair"))) continue;
        if (bNear) { G->SetForcedLOD(0); continue; }
        const TArray<FName> Slots = G->GetMaterialSlotNames();
        for (int32 K = 0; K < Slots.Num(); ++K)
            if (UMaterialInterface* M = G->GetMaterial(K); M && (M->GetName().EndsWith(TEXT("Cards")) || M->GetName().EndsWith(TEXT("Helmet"))))
                if (auto* D = G->CreateDynamicMaterialInstance(K, M))
                {
                    float Dark = 0;
                    D->GetScalarParameterValue(FName(TEXT("hairMelanin")), Dark);
                    D->SetScalarParameterValue(TEXT("hairMelanin"), FMath::Min(1.f, Dark + .3f));
                    D->SetScalarParameterValue(TEXT("WhiteAmount"), 0);
                }
    }
    // Something to walk into, so nobody passes through anybody.
    auto* Solid = NewObject<UCapsuleComponent>(A);
    const bool bUp = Who.Pose == EPose::Stand || Who.Pose == EPose::Walk;
    Solid->SetMobility(EComponentMobility::Movable);
    Solid->SetupAttachment(A->GetRootComponent());
    Solid->InitCapsuleSize(bUp ? 24 : 38, bUp ? 84 : 50);
    Solid->SetRelativeLocation({0, bUp ? 0.f : 18.f, bUp ? 86.f : 50.f});
    Solid->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Solid->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    Solid->RegisterComponent();
    if (Who.Way.Num())
    {
        auto* Stroll = NewObject<UStroll>(A);
        Stroll->Corners = Who.Way;
        Stroll->Speed = Pace;
        Stroll->RegisterComponent();
    }
    return A;
}

// The court at lunchtime. Everybody here is somebody: no face, outfit or height twice (Docs/Story.md, Casting).
void Students(UWorld* W)
{
    if (!bDayOne) return;
    const FLinearColor Indigo(.014f, .019f, .032f), Blue1(.026f, .036f, .058f), Faded(.075f, .095f, .13f), Black(.012f, .012f, .014f), Khaki(.2f, .14f, .075f), Slate(.04f, .045f, .05f);
    const FLinearColor White(.45f, .43f, .38f), Navy(.03f, .035f, .045f), Brown(.07f, .035f, .018f), Scarlet(.28f, .02f, .015f);
    using enum ECloth;
    const FPersonSpec Cast[] = {
        {TEXT("Celeste"), {-4590, 330, 0}, 178, EPose::Lounge, {-3, -52, 3}, {.35f, -.03f}, .55f, .96f, 0, {{.42f, .2f, .035f}, Indigo, White}},
        {TEXT("Mateo"), {-4560, 470, 0}, 214, EPose::CrossLegged, {-9, 22, 0}, {.2f, -.3f}, .35f, 1.03f, 0, {{.05f, .11f, .085f}, Blue1, Navy, Woven}},
        // Nina, Jo and Eli, under the biggest tree.
        {TEXT("Aera"), {-4500, 1010, 0}, 200, EPose::Lounge, {-6, -20, 5}, {.3f, -.15f}, .2f, .95f, 0, {{.55f, .33f, .02f}, Black, White, Woven}},
        {TEXT("Zuri"), {-4610, 1130, 0}, 262, EPose::CrossLegged, {-2, 14, 0}, {-.2f, 0}, .5f, .99f, .3f, {{.17f, .018f, .025f}, Faded, White}},
        {TEXT("Orlando"), {-4720, 1000, 0}, 20, EPose::CrossLegged, {-1, -6, 0}, {0, 0}, .6f, 1.05f, .8f, {{.12f, .125f, .13f}, Slate, Scarlet, Woven, Woven}},
        // Walter, off shift, on the bench.
        {TEXT("Walter"), {-3400, 1890, 0}, 180, EPose::Bench, {0, 24, 0}, {-.2f, 0}, .2f, 1.02f, 0, {{.02f, .035f, .075f}, Khaki, Brown, Knit, Woven}},
        {TEXT("Grace"), {-6400, 1890, 0}, 180, EPose::Bench, {0, 22, 0}, {-.3f, 0}, .5f, .92f, 0, {{.2f, .13f, .24f}, Slate, Brown, Knit, Woven}},
        {TEXT("Bruce"), {-6400, 1890, 0}, 180, EPose::Bench, {-2, -18, 0}, {.3f, 0}, .4f, 1.0f, 0, {{.03f, .05f, .032f}, Khaki, Brown, Woven, Woven}},
        // On their way somewhere.
        {TEXT("Kelvin"), {-6900, 1660, 0}, 0, EPose::Walk, {0, 0, 0}, {0, 0}, .25f, 1.06f, 0, {{.24f, .02f, .018f}, Black, White, Woven}, {{800, 1650, 0}, {800, 1720, 0}, {-9800, 1720, 0}, {-9800, 1650, 0}}},
        {TEXT("Mikel"), {-1500, 1735, 0}, 180, EPose::Walk, {-14, 6, 0}, {0, -.3f}, .3f, 1.09f, 0, {{.5f, .47f, .4f}, Blue1, Black, Woven}, {{-10400, 1735, 0}, {-10400, 1640, 0}, {300, 1640, 0}, {300, 1735, 0}}},
        {TEXT("Vivian"), {-2900, 40, 0}, 180, EPose::Walk, {0, 16, 0}, {-.3f, 0}, .5f, 1.0f, 0, {{.26f, .15f, .065f}, Indigo, Brown, Woven}, {{-9000, 40, 0}, {-9000, 260, 0}, {900, 260, 0}, {900, 40, 0}}},
        {TEXT("Sunita"), {-2890, -45, 0}, 180, EPose::Walk, {0, -16, 0}, {.3f, 0}, .5f, .93f, 0, {{.015f, .12f, .13f}, Slate, White, Knit, Woven}, {{-9080, -45, 0}, {-9080, 345, 0}, {980, 345, 0}, {980, -45, 0}}},
        // A lecturer and a student who caught her on the way out.
        {TEXT("Sook-ja"), {-3650, -230, 0}, 62, EPose::Stand, {-2, 0, 0}, {0, .05f}, .35f, .91f, .3f, {{.025f, .03f, .06f}, Slate, Black, Woven, Woven}},
        {TEXT("Tuya"), {-3600, -130, 0}, 242, EPose::Stand, {-6, 0, 0}, {0, -.1f}, .5f, 1.01f, 1, {{.3f, .085f, .025f}, Faded, Navy}},
    };
    TArray<const AActor*> Seats;
    for (TActorIterator<AActor> It(W); It; ++It)
        if (auto* Mesh = It->FindComponentByClass<UStaticMeshComponent>(); Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName().Contains(TEXT("street_seating"))) Seats.Add(*It);
    int32 Placed = 0;
    TMap<const AActor*, int32> Taken;
    for (FPersonSpec Who : Cast)
    {
        if (Who.Pose == EPose::Bench)               // sit on the bench that is there, side by side
        {
            const AActor* Best = nullptr;
            for (const AActor* S : Seats) if (!Best || FVector::Dist2D(S->GetActorLocation(), Who.Ground) < FVector::Dist2D(Best->GetActorLocation(), Who.Ground)) Best = S;
            if (!Best) continue;
            const FTransform T = Best->FindComponentByClass<UStaticMeshComponent>()->GetComponentTransform();
            const int32 Seat = Taken.FindOrAdd(Best)++;
            Who.Yaw = T.Rotator().Yaw + 90;
            Who.Ground = T.TransformPosition(FVector(-116 + (Seat ? 36 : -36), 0, 0));   // the seat runs from -218 to -14
        }
        Placed += Person(W, Who) != nullptr;
    }
    UE_LOG(LogTemp, Display, TEXT("Day One: %d of %d people are here"), Placed, int32(UE_ARRAY_COUNT(Cast)));
    // What they brought with them: books open and shut, coffee going cold.
    AActor* A = NewActor(W, {-4600, 412, -8});
    FMeshData Paper, Red, Blue, Cup, Lid, Ink, Card;
    auto Open = [&](const FVector& C, float Yaw, FMeshData& Cover)
    {
        const FTransform T(FRotator(0, Yaw, 0), C);
        auto Leaf = [&](FMeshData& M, double Lift, double Thin, double Half)
        {
            for (int S : {-1, 1})
                for (int K = 0; K < 8; ++K)        // each side swells from the gutter and falls to the edge
                {
                    auto Z = [&](double U) { return Lift + Thin * FMath::Sin(PI * FMath::Pow(U, .55)); };
                    const double U0 = K / 8., U1 = (K + 1) / 8.;
                    const FVector N = FVector(0, S * (Z(U0) - Z(U1)) * 8 / Half, 1).GetSafeNormal();
                    int32 I[4];
                    const FVector P[4] = {{-12, S * U0 * Half, Z(U0)}, {12, S * U0 * Half, Z(U0)}, {12, S * U1 * Half, Z(U1)}, {-12, S * U1 * Half, Z(U1)}};
                    for (int J = 0; J < 4; ++J) I[J] = M.Vert(T.TransformPosition(P[J]), T.TransformVectorNoScale(N));
                    if (S > 0) M.Quad(I[0], I[3], I[2], I[1]); else M.Quad(I[0], I[1], I[2], I[3]);
                }
        };
        Leaf(Cover, .6, .3, 18.5);
        Leaf(Paper, 1.4, 1.9, 17.6);
        FRandomStream Line(int32(Yaw) + 90);
        for (int S : {-1, 1})                      // print: a heading, paragraphs, and a figure with a caption
            for (int K = 0; K < 21; ++K)
            {
                const double X = 10 - K * .95;
                const bool bFigure = S > 0 && K > 5 && K < 12;
                if (K == 1 || (K == 13 && S < 0) || (bFigure && K % 5 != 1)) continue;
                const double To = bFigure ? 15 : K == 0 ? 9 : Line.FRand() < .2f ? Line.FRandRange(6, 13) : 15.6;
                const double Thick = K == 0 ? .3 : bFigure ? .06 : .17;
                for (double U = 2; U < To; )
                {
                    const double Word = bFigure || K == 0 ? To - U : FMath::Min<double>(Line.FRandRange(.7f, 2.4f), To - U);
                    for (double A = U; A < U + Word; A += .8)
                    {
                        const double B = FMath::Min(A + .8, U + Word);
                        auto Z = [&](double V) { return 1.4 + 1.9 * FMath::Sin(PI * FMath::Pow(V / 17.6, .55)) + .05; };
                        int32 I[4];
                        const FVector P[4] = {{X, S * A, Z(A)}, {X + Thick, S * A, Z(A)}, {X + Thick, S * B, Z(B)}, {X, S * B, Z(B)}};
                        for (int J = 0; J < 4; ++J) I[J] = Ink.Vert(T.TransformPosition(P[J]), FVector::ZAxisVector);
                        if (S > 0) Ink.Quad(I[0], I[3], I[2], I[1]); else Ink.Quad(I[0], I[1], I[2], I[3]);
                    }
                    U += Word + .35;
                }
            }
    };
    Open({-52, 28, 3}, 20, Blue);
    Open({-52, -28, 3}, -25, Red);
    for (int K = 0; K < 3; ++K)                    // a stack nobody has got to yet
    {
        const FVector C(18 + K, 2 - K * 1.5, 4.5 + K * 4.2);
        (K % 2 ? Red : Blue).Box(C, {12.5 - K * .6, 9.3, 1.9});
        Paper.Box(C + FVector(.5, .4, 0), {12.4 - K * .6, 9.2, 1.5});
    }
    for (const FVector2D& C : {FVector2D(-84, 2), FVector2D(-20, 62)})
    {
        Cup.Tube({C.X, C.Y, 1}, {C.X, C.Y, 12}, 2.9f, 4.f, 24, true);
        Card.Tube({C.X, C.Y, 4.5}, {C.X, C.Y, 9.6}, 3.42f, 3.9f, 24, false);
        Lid.Tube({C.X, C.Y, 12}, {C.X, C.Y, 13.2}, 4.3f, 4.f, 24, true);
    }
    Emit(A, Paper, Paint(A, {.72f, .69f, .6f}, 0, .85f), false);
    Emit(A, Red, Paint(A, {.3f, .03f, .025f}, 0, .5f), false);
    Emit(A, Blue, Paint(A, {.025f, .07f, .17f}, 0, .5f), false);
    Emit(A, Cup, Paint(A, {.7f, .66f, .58f}, 0, .7f), false);
    Emit(A, Ink, Paint(A, {.03f, .03f, .035f}, 0, .9f), false);
    Emit(A, Card, Paint(A, {.27f, .15f, .07f}, 0, .9f), false);
    Emit(A, Lid, Paint(A, {.02f, .02f, .02f}, 0, .4f), false);
}
}
