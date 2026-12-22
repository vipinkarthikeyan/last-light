#include "People.h"
#include "HeroScene.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "AnimNodes/AnimNode_CopyPoseFromMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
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
            default:                    // weight on one leg, arms loose
                Limbs({{TEXT("upperarm_l"), TEXT("lowerarm_l"), {.2, -.05, -.98}}, {TEXT("lowerarm_l"), TEXT("hand_l"), {.06, .25, -.97}},
                       {TEXT("upperarm_r"), TEXT("lowerarm_r"), {-.2, -.05, -.98}}, {TEXT("lowerarm_r"), TEXT("hand_r"), {-.06, .25, -.97}}});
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
            const FVector2f G = Motion.Gaze + Dart * FVector2f(.14f, .08f);
            const float Cycle = FMath::Fmod(T, 3.7f + FMath::Frac(FMath::Sin(FMath::FloorToFloat(T / 3.7f) * 4.1f) * 91.7f) * .01f);
            const float Blink = FMath::Max(0.f, 1 - FMath::Abs(Cycle - .1f) / .09f);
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

namespace Hero
{
AActor* Person(UWorld* W, const TCHAR* Name, const FVector& Ground, float Yaw, EPose Pose, const FRotator& Look, FVector2f Gaze, float Smile, float Height, FLinearColor Shirt, FLinearColor Legs, FLinearColor Shoes)
{
    UClass* Class = LoadClass<AActor>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Build/%s/%s/BP_%s.BP_%s_C"), Name, Name, Name, Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
    if (!Class) return nullptr;
    FHitResult Hit;
    const FVector At = W->LineTraceSingleByChannel(Hit, Ground + FVector(0, 0, 200), Ground - FVector(0, 0, 200), ECC_Pawn) ? Hit.ImpactPoint : Ground;
    FActorSpawnParameters P;
    P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* A = W->SpawnActor<AActor>(Class, FTransform(FRotator(0, Yaw - 90, 0), At, FVector(Height)), P);
    if (!A) return nullptr;
    // Clothes cut for this body by Tools/people_wear.py: trousers, trainers and, for some, a knitted top.
    auto* Wear = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Wear/SKM_%s_Wear.SKM_%s_Wear"), Name, Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
    auto* Mood = LoadObject<UAnimSequence>(nullptr, TEXT("/MetaHumanCharacter/Optional/Animation/TemplateAnimations/Expression_Loops/HappyA/mhc_mh002_fmn_f_facialloop_happy_f_s001.mhc_mh002_fmn_f_facialloop_happy_f_s001"), nullptr, LOAD_Quiet | LOAD_NoWarn);
    const float Phase = FMath::Frac(FMath::Abs(At.X * .013f + At.Y * .029f));
    TInlineComponentArray<USkeletalMeshComponent*> Parts(A);
    USkeletalMeshComponent* Body = nullptr;
    bool bKnit = false;
    for (auto* C : Parts) if (C->GetName() == TEXT("Body")) Body = C;
    if (Wear && Body)
    {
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
                    const FLinearColor Dye = Cut == TEXT("Knit") ? Shirt : Cut == TEXT("Denim") ? Legs : Shoes;
                    Cloth->SetVectorParameterValue(TEXT("Tint"), Dye);
                    Cloth->SetVectorParameterValue(TEXT("Pale"), FMath::Lerp(Dye, FLinearColor(.24f, .28f, .34f), .22f));
                }
        }
    }
    for (auto* C : Parts)
    {
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetForcedLOD(1);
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
                for (const TCHAR* Dye : {TEXT("diffuse_color_1"), TEXT("diffuse_color_2")}) Cloth->SetVectorParameterValue(Dye, bShirt ? Shirt : Legs);
        }
        if (C->GetName() == TEXT("Face"))
        {
            C->SetAnimInstanceClass(UFaceAnim::StaticClass());
            if (auto* Anim = Cast<UFaceAnim>(C->GetAnimInstance()))
            {
                Anim->Mood = Mood;
                Anim->Motion.Weight = Smile;
                Anim->Motion.Gaze = Gaze;
                Anim->Motion.Phase = Phase;
            }
        }
        if (C != Body) continue;
        C->SetAnimInstanceClass(UPersonAnim::StaticClass());
        if (auto* Anim = Cast<UPersonAnim>(C->GetAnimInstance()))
        {
            Anim->Motion.Pose = Pose;
            Anim->Motion.Look = Look;
            Anim->Motion.Phase = Phase;
        }
    }
    return A;
}

// Two friends on the lawn, the Dome behind them.
void Students(UWorld* W)
{
    if (!bDayOne) return;
    Person(W, TEXT("Celeste"), {-4590, 330, 0}, 178, EPose::Lounge, FRotator(-3, -52, 3), {.35f, -.03f}, .55f, .96f, {.42f, .2f, .035f}, {.014f, .019f, .032f}, {.45f, .43f, .38f});
    Person(W, TEXT("Mateo"), {-4560, 470, 0}, 214, EPose::CrossLegged, FRotator(-9, 22, 0), {.2f, -.3f}, .35f, 1.03f, {.05f, .11f, .085f}, {.026f, .036f, .058f}, {.03f, .035f, .045f});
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
