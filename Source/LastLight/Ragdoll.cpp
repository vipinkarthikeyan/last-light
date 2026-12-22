// Runtime ragdoll for the infected rig.
//
// The imported SK_Zombie_PhysicsAsset was generated with the editor's default minimum bone
// size (20 units) on a mesh authored in metres, so every bone was merged into two bodies and
// a killed infected stayed upright, hanging in its last animation pose. This builds a proper
// 13-body ragdoll from the reference skeleton instead: capsules sized to the body, hinge-like
// knees and elbows, and cone limits elsewhere. One asset serves every variant (shared rig).

#include "CampusGame.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

namespace
{
    struct FPart
    {
        const TCHAR* Bone;
        const TCHAR* Parent;     // nearest parent body
        const TCHAR* Tip;        // segment end (child bone); nullptr = special shape
        float Radius;            // fraction of body height
        float Swing1, Swing2, Twist;
        bool bArm;
    };

    const FPart Parts[] = {
        { TEXT("Hips"),         nullptr,           nullptr,              .075f,  0,  0,  0, false },
        { TEXT("Spine1"),       TEXT("Hips"),      nullptr,              .085f, 28, 28, 18, false },
        { TEXT("Head"),         TEXT("Spine1"),    nullptr,              .062f, 40, 40, 35, false },
        { TEXT("LeftArm"),      TEXT("Spine1"),    TEXT("LeftForeArm"),  .031f, 80, 80, 40, true  },
        { TEXT("RightArm"),     TEXT("Spine1"),    TEXT("RightForeArm"), .031f, 80, 80, 40, true  },
        { TEXT("LeftForeArm"),  TEXT("LeftArm"),   TEXT("LeftHand"),     .027f, 75,  6, 20, true  },
        { TEXT("RightForeArm"), TEXT("RightArm"),  TEXT("RightHand"),    .027f, 75,  6, 20, true  },
        { TEXT("LeftUpLeg"),    TEXT("Hips"),      TEXT("LeftLeg"),      .048f, 55, 35, 15, false },
        { TEXT("RightUpLeg"),   TEXT("Hips"),      TEXT("RightLeg"),     .048f, 55, 35, 15, false },
        { TEXT("LeftLeg"),      TEXT("LeftUpLeg"), TEXT("LeftFoot"),     .037f, 70,  5,  8, false },
        { TEXT("RightLeg"),     TEXT("RightUpLeg"),TEXT("RightFoot"),    .037f, 70,  5,  8, false },
        { TEXT("LeftFoot"),     TEXT("LeftLeg"),   TEXT("LeftToeBase"),  .026f, 25, 15,  8, false },
        { TEXT("RightFoot"),    TEXT("RightLeg"),  TEXT("RightToeBase"), .026f, 25, 15,  8, false },
    };
}

UPhysicsAsset* ACampusGameMode::RagdollFor(USkeletalMeshComponent* Mesh)
{
    if (RagdollAsset) return RagdollAsset;
    USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
    if (!Asset) return nullptr;
    const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
    auto CS = [&](const TCHAR* Name, FTransform& Out)
    {
        const int32 I = Ref.FindBoneIndex(Name);
        if (I == INDEX_NONE) return false;
        Out = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I);
        return true;
    };
    FTransform Hips, Spine1, Neck, Head, HeadTop, LUp, RUp, LArm, RArm;
    if (!CS(TEXT("Hips"), Hips) || !CS(TEXT("Spine1"), Spine1) || !CS(TEXT("Neck"), Neck) || !CS(TEXT("Head"), Head)
        || !CS(TEXT("HeadTop_End"), HeadTop) || !CS(TEXT("LeftUpLeg"), LUp) || !CS(TEXT("RightUpLeg"), RUp)
        || !CS(TEXT("LeftArm"), LArm) || !CS(TEXT("RightArm"), RArm))
    {
        UE_LOG(LogTemp, Warning, TEXT("Ragdoll: infected rig is missing a key bone; keeping the imported asset"));
        return nullptr;
    }
    const float H = FMath::Max(.01f, float(Asset->GetImportedBounds().BoxExtent.Z * 2));
    const FVector Up = (Neck.GetLocation() - Hips.GetLocation()).GetSafeNormal();
    const FVector Side = FVector::VectorPlaneProject(RUp.GetLocation() - LUp.GetLocation(), Up).GetSafeNormal();

    auto* PA = NewObject<UPhysicsAsset>(this, TEXT("PA_InfectedRagdoll"));
    TMap<FName, FTransform> Frames;   // component-space reference transform of each body bone
    for (const FPart& P : Parts)
    {
        FTransform Bone;
        if (!CS(P.Bone, Bone)) continue;
        Frames.Add(P.Bone, Bone);
        const float R = P.Radius * H;
        FVector A, B;   // segment in component space
        if (FCString::Strcmp(P.Bone, TEXT("Hips")) == 0)
        {   // pelvis: across the hip joints
            const FVector Mid = (LUp.GetLocation() + RUp.GetLocation()) * .5f;
            A = Mid - Side * (FVector::Dist(LUp.GetLocation(), RUp.GetLocation()) * .5f);
            B = Mid + Side * (FVector::Dist(LUp.GetLocation(), RUp.GetLocation()) * .5f);
        }
        else if (FCString::Strcmp(P.Bone, TEXT("Spine1")) == 0)
        {   // chest: a broad capsule between the shoulders, from the waist to the neck
            const FVector Mid = (Spine1.GetLocation() + Neck.GetLocation()) * .5f - Up * R * .15f;
            const float Half = FVector::Dist(LArm.GetLocation(), RArm.GetLocation()) * .32f;
            A = Mid - Side * Half;
            B = Mid + Side * Half;
        }
        else if (FCString::Strcmp(P.Bone, TEXT("Head")) == 0)
        {
            const FVector Mid = FMath::Lerp(Head.GetLocation(), HeadTop.GetLocation(), .45f);
            A = B = Mid;
        }
        else
        {
            FTransform Tip;
            if (!CS(P.Tip, Tip)) Tip = Bone * FTransform(FVector(0, 0, -R * 2));
            A = Bone.GetLocation();
            B = Tip.GetLocation();
        }
        auto* Body = NewObject<USkeletalBodySetup>(PA);
        Body->BoneName = P.Bone;
        Body->PhysicsType = PhysType_Default;
        Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
        Body->DefaultInstance.LinearDamping = .15f;
        Body->DefaultInstance.AngularDamping = 1.6f;
        const FVector Dir = B - A;
        const float Len = Dir.Size();
        if (Len < R * .25f)
        {
            FKSphereElem S(R);
            S.Center = Bone.InverseTransformPosition(A);
            Body->AggGeom.SphereElems.Add(S);
        }
        else
        {
            FKSphylElem C(R, FMath::Max(0.f, Len - 2 * R * .6f));
            C.Center = Bone.InverseTransformPosition((A + B) * .5f);
            C.Rotation = (Bone.GetRotation().Inverse() * FRotationMatrix::MakeFromZ(Dir / Len).ToQuat()).Rotator();
            Body->AggGeom.SphylElems.Add(C);
        }
        Body->CreatePhysicsMeshes();
        PA->SkeletalBodySetups.Add(Body);
    }
    PA->UpdateBodySetupIndexMap();
    PA->UpdateBoundsBodiesArray();

    for (const FPart& P : Parts)
    {
        if (!P.Parent || !Frames.Contains(P.Bone) || !Frames.Contains(P.Parent)) continue;
        const FTransform& Child = Frames[P.Bone];
        const FTransform& Parent = Frames[P.Parent];
        FTransform TipT;
        FVector Along = P.Tip && CS(P.Tip, TipT) ? TipT.GetLocation() - Child.GetLocation() : Child.GetLocation() - Parent.GetLocation();
        Along = Along.GetSafeNormal();
        // Swing1 turns about the frame's Z: the knee and elbow hinge axis.
        FVector Hinge = FVector::VectorPlaneProject(P.bArm ? Up : Side, Along).GetSafeNormal();
        if (Hinge.IsNearlyZero()) Hinge = FVector::VectorPlaneProject(FVector::UpVector, Along).GetSafeNormal();
        const FQuat Joint = FRotationMatrix::MakeFromXZ(Along, Hinge).ToQuat();

        auto* T = NewObject<UPhysicsConstraintTemplate>(PA);
        FConstraintInstance& C = T->DefaultInstance;
        C.JointName = P.Bone;
        C.ConstraintBone1 = P.Bone;
        C.ConstraintBone2 = P.Parent;
        C.SetRefFrame(EConstraintFrame::Frame1, FTransform(Child.GetRotation().Inverse() * Joint, FVector::ZeroVector));
        C.SetRefFrame(EConstraintFrame::Frame2, FTransform(Parent.GetRotation().Inverse() * Joint, Parent.InverseTransformPosition(Child.GetLocation())));
        C.SetLinearXLimit(LCM_Locked, 0);
        C.SetLinearYLimit(LCM_Locked, 0);
        C.SetLinearZLimit(LCM_Locked, 0);
        C.SetAngularSwing1Limit(ACM_Limited, P.Swing1);
        C.SetAngularSwing2Limit(ACM_Limited, P.Swing2);
        C.SetAngularTwistLimit(ACM_Limited, P.Twist);
        C.SetDisableCollision(true);
        // What SetDefaultProfile does, which a packaged game does not have.
        static const FStructProperty* Profile = FindFProperty<FStructProperty>(UPhysicsConstraintTemplate::StaticClass(), TEXT("DefaultProfile"));
        if (Profile) *Profile->ContainerPtrToValuePtr<FConstraintProfileProperties>(T) = C.ProfileInstance;
        PA->ConstraintSetup.Add(T);
    }
    // The torso, head and the upper limbs overlap near the joints: keep them from fighting.
    const TCHAR* Core[] = { TEXT("Hips"), TEXT("Spine1"), TEXT("Head"), TEXT("LeftArm"), TEXT("RightArm"), TEXT("LeftUpLeg"), TEXT("RightUpLeg") };
    for (int32 I = 0; I < UE_ARRAY_COUNT(Core); ++I)
        for (int32 J = I + 1; J < UE_ARRAY_COUNT(Core); ++J)
        {
            const int32 A = PA->FindBodyIndex(Core[I]), B = PA->FindBodyIndex(Core[J]);
            if (A != INDEX_NONE && B != INDEX_NONE) PA->DisableCollision(A, B);
        }
    UE_LOG(LogTemp, Display, TEXT("Ragdoll: built %d bodies, %d joints (body height %.2f)"), PA->SkeletalBodySetups.Num(), PA->ConstraintSetup.Num(), H);
    RagdollAsset = PA;
    return PA;
}
