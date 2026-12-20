#include "InfectedAnim.h"
#include "TwoBoneIK.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"

namespace
{
    // The source rig uses Hips as the root. Locking the whole root also removes
    // pelvis rotation, vertical weight transfer and the drop to all fours.
    struct FInfectedProxy final : FAnimInstanceProxy
    {
        explicit FInfectedProxy(UAnimInstance* Owner) : FAnimInstanceProxy(Owner) {}
        UAnimSequence* Sequence = nullptr;
        FInfectedMotion Motion;
        TArray<FTransform> LastPose, FromPose;
        float BlendTime = 0;
        uint32 AppliedRevision = 0;

        virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            UInfectedAnim* Anim = CastChecked<UInfectedAnim>(Instance);
            Sequence = Anim->Sequence;
            if (!Sequence) return;
            auto& Control = Anim->Motion;
            const float Length = Sequence->GetPlayLength();
            Control.Time += Dt * Control.Rate;
            Control.Time = Control.Loop && Length > 0 ? FMath::Fmod(Control.Time, Length) : FMath::Min(Control.Time, Length);
            if (Control.Feeding && Control.Time > 4.48f) Control.Time = 1.33f;
            Motion = Control;
            BlendTime += Dt;
        }

        // Apply in mesh space, independent of how far the spine is bent in the clip.
        static void Rotate(FCompactPose& Pose, FName Name, FRotator Delta)
        {
            const FBoneContainer& Bones = Pose.GetBoneContainer();
            const FCompactPoseBoneIndex Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(Name)));
            if (!Index.IsValid()) return;
            FQuat Parent = FQuat::Identity;
            for (auto P = Pose.GetParentBoneIndex(Index); P.IsValid(); P = Pose.GetParentBoneIndex(P))
                Parent = Pose[P].GetRotation() * Parent;
            const FQuat MeshToActor(FVector::UpVector, -HALF_PI);
            const FQuat Basis = MeshToActor * Parent;
            Pose[Index].SetRotation((Basis.Inverse() * Delta.Quaternion() * Basis * Pose[Index].GetRotation()).GetNormalized());
        }

        // Solve on the worker using only the floor offsets sampled by the character.
        static void Plant(FCompactPose& Pose,FName Name,float Lift)
        {
            if (FMath::Abs(Lift)<.0005f) return;
            const FBoneContainer& Bones=Pose.GetBoneContainer();
            auto Foot=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(Name)));
            if (!Foot.IsValid()) return;
            auto Calf=Pose.GetParentBoneIndex(Foot);
            if (!Calf.IsValid()) return;
            auto Thigh=Pose.GetParentBoneIndex(Calf);
            if (!Thigh.IsValid()) return;
            FTransform Base=FTransform::Identity;
            for (auto P=Pose.GetParentBoneIndex(Thigh);P.IsValid();P=Pose.GetParentBoneIndex(P))
                Base=Base*Pose[P];
            FTransform Hip=Pose[Thigh]*Base, Knee=Pose[Calf]*Hip, Ankle=Pose[Foot]*Knee;
            const FVector Goal=Ankle.GetLocation()+FVector(0,0,Lift);
            const FVector Pole=Knee.GetLocation()+FVector(0,.65,0);
            AnimationCore::SolveTwoBoneIK(Hip,Knee,Ankle,Pole,Goal,false,1,1);
            Pose[Thigh]=Hip.GetRelativeTransform(Base);
            Pose[Calf]=Knee.GetRelativeTransform(Hip);
            Pose[Foot]=Ankle.GetRelativeTransform(Knee);
        }

        virtual bool Evaluate(FPoseContext& Out) override
        {
            Out.ResetToRefPose();
            if (!Sequence) return true;
            FAnimationPoseData Data(Out);
            FAnimExtractContext Sample(double(Motion.Time), false, {}, Motion.Loop);
            Sequence->GetAnimationPose(Data, Sample);
            auto& Pose = Out.Pose;
            auto& Hips = Pose[FCompactPoseBoneIndex(0)];
            const FTransform Root = Sequence->ExtractRootTrackTransform(Sample, &Pose.GetBoneContainer());
            Hips.SetRotation(Root.GetRotation());
            FVector Offset = Root.GetTranslation();
            // Subtract the steady travel already performed by CharacterMovement,
            // retaining the uneven shifts within a stride. Constrain reach on bites.
            Offset.Y -= Motion.Travel * Motion.Time / FMath::Max(.001f, Sequence->GetPlayLength());
            Offset.Y = FMath::Clamp(Offset.Y, -.10, Motion.Feeding ? .19 : .095);
            Offset.X = FMath::Clamp(Offset.X, -.075, .075);
            Hips.SetTranslation(Offset);

            // Capture the actual blended pose so that interrupts never pop back to a previous clip.
            if (AppliedRevision != Motion.Revision)
            {
                FromPose = LastPose;
                BlendTime = 0;
                AppliedRevision = Motion.Revision;
            }
            LastPose.SetNumUninitialized(Pose.GetNumBones());
            const float Weight = FMath::SmoothStep(0.f, Motion.BlendSeconds, BlendTime);
            for (auto Index : Pose.ForEachBoneIndex())
            {
                if (Weight < 1 && FromPose.Num() == Pose.GetNumBones())
                {
                    FTransform Target = Pose[Index];
                    Pose[Index].Blend(FromPose[Index.GetInt()], Target, Weight);
                }
                LastPose[Index.GetInt()] = Pose[Index];
            }
            // Body build: widths by moving the clavicles and hip joints, girth by scaling across the bone.
            {
                const FBoneContainer& Bones = Pose.GetBoneContainer();
                auto Find = [&](const TCHAR* Name)
                {
                    const int32 I = Bones.GetPoseBoneIndexForBoneName(FName(Name));
                    return I == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
                };
                auto Move = [&](const TCHAR* Name, float K)
                {
                    const FCompactPoseBoneIndex I = Find(Name);
                    if (I.IsValid() && K != 1) Pose[I].ScaleTranslation(K);
                };
                auto Girth = [&](const TCHAR* Name, float K)
                {
                    const FCompactPoseBoneIndex I = Find(Name);
                    if (I.IsValid() && K != 1) Pose[I].SetScale3D(Pose[I].GetScale3D() * FVector(K, 1, K));
                };
                for (const TCHAR* Side : {TEXT("Left"), TEXT("Right")})
                {
                    Move(*FString::Printf(TEXT("%sShoulder"), Side), Motion.Shoulders);
                    Move(*FString::Printf(TEXT("%sArm"), Side), Motion.Shoulders);
                    Move(*FString::Printf(TEXT("%sUpLeg"), Side), Motion.Hips);
                    Girth(*FString::Printf(TEXT("%sArm"), Side), Motion.Arms / Motion.Torso);
                    Girth(*FString::Printf(TEXT("%sUpLeg"), Side), Motion.Legs);
                }
                Girth(TEXT("Spine1"), Motion.Torso);
                Girth(TEXT("Neck"), 1 / Motion.Torso);
                const FCompactPoseBoneIndex Head = Find(TEXT("Head"));
                if (Head.IsValid() && Motion.HeadScale != 1) Pose[Head].SetScale3D(Pose[Head].GetScale3D() * Motion.HeadScale);
            }
            Plant(Pose,TEXT("LeftFoot"),Motion.FootLift[0]);
            Plant(Pose,TEXT("RightFoot"),Motion.FootLift[1]);
            Rotate(Pose, TEXT("Spine1"), Motion.Spine+FRotator(-16*Motion.Climb-Motion.Stoop,0,0));
            if (Motion.Climb>.01f)
            {
                Rotate(Pose,TEXT("LeftUpLeg"),FRotator(38*Motion.Climb,0,0));
                Rotate(Pose,TEXT("LeftLeg"),FRotator(-47*Motion.Climb,0,0));
                Rotate(Pose,TEXT("RightArm"),FRotator(41*Motion.Climb,0,0));
            }
            Rotate(Pose, TEXT("Neck"), Motion.Head * .4f);
            Rotate(Pose, TEXT("Head"), Motion.Head * .6f);
            return true;
        }
    };
}

FAnimInstanceProxy* UInfectedAnim::CreateAnimInstanceProxy() { return new FInfectedProxy(this); }
void UInfectedAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FInfectedProxy*>(Proxy); }
