#include "FieldDog.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

void AFieldDog::BuildModel()
{
    MouthAnchor=NewObject<USceneComponent>(this);
    MouthAnchor->SetupAttachment(GetRootComponent());
    MouthAnchor->RegisterComponent();

    auto* DogAsset=LoadObject<USkeletalMesh>(nullptr,bHusky ?
        TEXT("/Game/Characters/Dogs/SK_Husky.SK_Husky") : TEXT("/Game/Characters/Dogs/SK_Shepherd.SK_Shepherd"));
    if (!ensure(DogAsset)) return;
    const auto& Bones=DogAsset->GetRefSkeleton();
    Rest=Bones.GetRefBonePose();
    for (int32 I=1; I<Rest.Num(); ++I)
        Rest[I]*=Rest[Bones.GetParentIndex(I)];

    bool Valid=true;
    auto Index=[&](FName Name)
    {
        const int32 Id=Bones.FindBoneIndex(Name);
        Valid &= ensureMsgf(Id!=INDEX_NONE,TEXT("Dog rig missing %s"),*Name.ToString());
        return Id;
    };
    Torso=Index("Torso");
    Neck=Index("Neck");
    Skull=Index("Skull");
    Mouth=Index("Mouth");
    Ears[0]=Index("Ear0");
    Ears[1]=Index("Ear1");
    if (!bHusky) Jaw=Index("Jaw");
    for (int I=0; I<4; ++I)
    {
        auto Joint=[&](const TCHAR* Base){ return Index(*FString::Printf(TEXT("%s%d"),Base,I)); };
        Legs[I]={Joint(TEXT("Upper")),Joint(TEXT("Knee")),Joint(TEXT("Hock")),Joint(TEXT("Paw"))};
        if (I<3) Tail[I]=Joint(TEXT("Tail"));
    }
    if (!Valid) return;
    Body=NewObject<UPoseableMeshComponent>(this);
    Body->SetupAttachment(GetRootComponent());
    Body->SetSkinnedAssetAndUpdate(DogAsset);
    Body->SetRelativeLocation({0,0,-44});
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetBoundsScale(1.45f);
    Body->RegisterComponent();
    Body->AddTickPrerequisiteActor(this);
    Stride=bHusky ? .2f : 0.f;
}

void AFieldDog::Animate(float Dt,const FVector& Look,float StageSpeed)
{
    if (!Body) return;
    const float Speed=StageSpeed>=0 ? StageSpeed : GetVelocity().Size2D();
    MotionTime+=Dt;
    if (StageSpeed<0) Attention=0;
    const float Time=MotionTime+(bHusky ? 1.65f : 0);
    const double Spring=FMath::Sin(PI*Lunge/.38f);
    const double Gallop=FMath::SmoothStep(420.f,650.f,Speed);
    const double Trot=FMath::SmoothStep(170.f,310.f,Speed);
    Gait=FMath::FInterpTo(Gait,bPaddling ? .72f : FMath::Min(1.f,Speed/160.f),Dt,15);
    const double Span=(bHusky ? 15.0 : 17.0)+4*Trot+6*Gallop;
    const double Rate=Speed/(2*Span*FMath::Max(.2f,Gait))*(.61-.11*Trot-.12*Gallop);
    Stride=FMath::Fmod(Stride+Dt*(bPaddling ? 1.5 : FMath::Min(Rate,4.15)),1.);
    const double Breath=FMath::Sin(Time*2.8);
    const double Bounce=FMath::Lerp(1.5*FMath::Cos(4*PI*Stride),3.2*FMath::Cos(2*PI*Stride),Gallop);
    const FVector Shift(6*Spring,.85*Gait*FMath::Sin(2*PI*Stride),.34*Breath+Gait*Bounce-2*Spring);
    Pose=Rest;
    auto At=[&](int I){return Rest[I].GetLocation();};
    auto Set=[&](int I,const FVector& Position,const FQuat& Delta)
    {
        Pose[I].SetLocation(Position);
        Pose[I].SetRotation(Delta*Rest[I].GetRotation());
    };
    Set(Torso,At(Torso)+Shift,FQuat::Identity);

    // Spread a glance over the neck and skull. The mouth travels rigidly with the head.
    const float Aim=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,(Look-GetActorLocation()).Rotation().Yaw);
    LookYaw=FMath::FInterpTo(LookYaw,FMath::Clamp(Aim,-45.f,45.f),Dt,7.f);
    const double Pitch=2+1.7*Breath+3*Attention-6*Gait-25*Spring-(bReturning ? 7 : 0);
    const FQuat NeckTurn=FRotator(Pitch*.48,LookYaw*.44,0).Quaternion();
    const FQuat Gaze=FRotator(Pitch,LookYaw+1.6*FMath::Sin(Time*1.83),2.5*FMath::Sin(Time*1.3)).Quaternion();
    const FVector Head=At(Neck)+Shift+NeckTurn.RotateVector(At(Skull)-At(Neck));
    const FVector Bite=Head+Gaze.RotateVector(At(Mouth)-At(Skull));
    Set(Neck,At(Neck)+Shift,NeckTurn);
    Set(Skull,Head,Gaze);
    Set(Mouth,Bite,Gaze);
    MouthAnchor->SetRelativeLocationAndRotation(Bite+Body->GetRelativeLocation(),Gaze);
    // Both ears prick up at the command, then swivel independently.
    for (int I=0; I<2; ++I)
    {
        const double Flick=FMath::Pow(FMath::Max(0.,FMath::Sin(Time*2.3+I*2.8)),18.);
        const FQuat Swivel=FRotator(9*Flick-10*Attention,0,(I ? -1 : 1)*(7*Flick-4*Attention)).Quaternion();
        Set(Ears[I],Head+Gaze.RotateVector(At(Ears[I])-At(Skull)),Gaze*Swivel);
    }
    if (Jaw!=INDEX_NONE)
    {
        const double Pant=bReturning ? 0. : (2.2+.8*Gait)*FMath::Sin(Time*11.2);
        Set(Jaw,Head+Gaze.RotateVector(At(Jaw)-At(Skull)),Gaze*FRotator(Pant+8*Spring,0,0).Quaternion());
    }

    FVector Base=At(Tail[0])+Shift;
    for (int I=0; I<3; ++I)
    {
        const double Wag=(bHusky ? 8 : 12)*(1+.38*I)*FMath::Sin(Time*4.7-I*.52);
        const FQuat Bend=FRotator((bHusky ? 4 : -21)*Gait,Wag,bHusky ? Wag*.6 : 0).Quaternion();
        Set(Tail[I],Base,Bend);
        if (I<2) Base+=Bend.RotateVector(At(Tail[I+1])-At(Tail[I]));
    }

    // Four-beat walk, diagonal trot and staggered gallop. The planted part of
    // the cycle moves backward at travel speed, then the toes roll into swing.
    for (int I=0; I<4; ++I)
    {
        const FLeg& Leg=Legs[I];
        const bool Front=I<2;
        const double Offset=FMath::Lerp(Front ? .5*(I%2) : .5*(1-I%2)-.25*(1-Trot),
            (Front ? 0. : .5)+(I%2)*.12-(I==3 ? 1. : 0.),Gallop);
        const double Cycle=FMath::Fmod(Stride+Offset+2.,1.);
        const double Stance=.61-.11*Trot-.12*Gallop;
        const double Swing=FMath::Max(0.,(Cycle-Stance)/(1-Stance));
        const double Reach=Span*Gait*(Swing>0 ? -FMath::Cos(PI*Swing) : 1-2*Cycle/Stance);
        const double Lift=Gait*(9+6*Gallop)*FMath::Square(FMath::Sin(PI*Swing));
        FVector Paw=At(Leg.Paw)+FVector(Reach,0,0);
        if (!bPaddling)
        {
            const FVector Ground=Body->GetComponentTransform().TransformPosition({Paw.X,Paw.Y,0});
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit,Ground+FVector(0,0,18),Ground-FVector(0,0,25),
                ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DogFeet),false,this)) && Hit.ImpactNormal.Z>.6)
                Paw.Z+=FMath::Clamp(Hit.ImpactPoint.Z-Ground.Z,-11.,11.);
        }
        Paw.Z+=Lift;
        const FVector Hip=At(Leg.Upper)+Shift+FVector(Reach*.23,0,0);
        const FVector Hock=At(Leg.Hock)+Paw-At(Leg.Paw)+FVector(-Reach*(Front ? .1 : .27)+Lift*(Front ? .3 : -.3),0,0);
        const FVector Knee=At(Leg.Knee)+FMath::Lerp(Hip-At(Leg.Upper),Hock-At(Leg.Hock),.45)
            +FVector((Front ? -.44 : .48)*Lift,0,0);
        auto Segment=[&](int A,int B,const FVector& Start,const FVector& End)
        {
            Set(A,Start,FQuat::FindBetweenVectors(At(B)-At(A),End-Start));
        };
        Segment(Leg.Upper,Leg.Knee,Hip,Knee);
        Segment(Leg.Knee,Leg.Hock,Knee,Hock);
        Segment(Leg.Hock,Leg.Paw,Hock,Paw);
        Set(Leg.Paw,Paw,FRotator(-Lift*1.65,0,0).Quaternion());
    }

    const auto& Bones=Body->GetSkinnedAsset()->GetRefSkeleton();
    for (int32 I=0; I<Pose.Num(); ++I)
        Body->BoneSpaceTransforms[I]=I ? Pose[I].GetRelativeTransform(Pose[Bones.GetParentIndex(I)]) : Pose[I];
    Body->MarkRefreshTransformDirty();
}
