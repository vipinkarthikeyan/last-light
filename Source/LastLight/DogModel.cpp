#include "FieldDog.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    // Middle joint of a two-segment limb from A to C with lengths La and Lb, bending toward Pole.
    // C is pulled in if the limb cannot reach, so bones never stretch.
    FVector SolveJoint(const FVector& A, FVector& C, double La, double Lb, const FVector& Pole)
    {
        FVector D = C - A;
        double Len = D.Size();
        const FVector Dir = Len > 1e-3 ? D / Len : FVector(0, 0, -1);
        Len = FMath::Clamp(Len, FMath::Abs(La - Lb) + .5, La + Lb - .05);
        C = A + Dir * Len;
        const double X = (La * La - Lb * Lb + Len * Len) / (2 * Len);
        const double H = FMath::Sqrt(FMath::Max(0., La * La - X * X));
        FVector Perp = Pole - Dir * FVector::DotProduct(Pole, Dir);
        if (!Perp.Normalize()) Perp = FVector::CrossProduct(Dir, FVector::RightVector).GetSafeNormal();
        return A + Dir * X + Perp * H;
    }
}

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
    // Six weeks on the street: a duller, dustier coat than the clean scan (Tools/dog_coat.py).
    Coat=Body->CreateDynamicMaterialInstance(0);
    if (Coat)
    {
        Coat->SetScalarParameterValue(TEXT("Saturation"),bHusky ? .88f : .7f);
        Coat->SetScalarParameterValue(TEXT("Dirt"),bHusky ? .55f : .4f);
        Coat->SetScalarParameterValue(TEXT("Wet"),0.f);
    }
    Stride=bHusky ? .2f : 0.f;
    LastYaw=GetActorRotation().Yaw;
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
    const double Span=(bHusky ? 15.0 : 17.0)+4*Trot;
    const double WalkRate=FMath::Min(Speed/(2*Span*FMath::Max(.2f,Gait))*(.61-.11*Trot),4.15);
    // Gallop: strides lengthen with speed (about 3.3 m at full run) while the rate rises to ~3.2 Hz.
    const double GallopRate=FMath::Clamp(1.7+Speed/560.,1.7,3.25)*(bHusky ? 1.06 : 1.);
    Stride=FMath::Fmod(Stride+Dt*(bPaddling ? 1.5 : FMath::Lerp(WalkRate,GallopRate,Gallop)),1.);
    // Leg reach available while a paw is planted, and the stance share that keeps it planted
    // (the body travels Speed*Duty/Rate over a planted paw: never more than the leg can sweep).
    const double LegReach=(bHusky ? 26. : 29.);
    const double GallopDuty=FMath::Clamp(2*LegReach*GallopRate/FMath::Max(1.f,Speed),.17,.45);

    // Turning and braking: the body banks into a turn and dips its chest when it checks its speed.
    if (Dt>0)
    {
        const float Yaw=GetActorRotation().Yaw;
        YawRate=FMath::FInterpTo(YawRate,FMath::FindDeltaAngleDegrees(LastYaw,Yaw)/Dt,Dt,6.f);
        LastYaw=Yaw;
        Brake=FMath::FInterpTo(Brake,(Speed-LastSpeed)/Dt,Dt,5.f);
        LastSpeed=Speed;
    }
    const float S=Sit*(1-Lie), L=Lie;
    const float ShakeEnv=Shake>0 ? FMath::Sin(PI*FMath::Clamp(Shake/1.4f,0.f,1.f)) : 0.f;
    const float ShakeWave=FMath::Sin(2*PI*7.5f*Shake);

    // Breathing deepens and quickens with exertion; a hard run leaves the dog heaving.
    const double Breath=FMath::Sin(Time*(2.8+6.5*Exertion));
    const double Bounce=FMath::Lerp(1.5*FMath::Cos(4*PI*Stride),4.6*FMath::Cos(2*PI*(Stride-.32))+1.2*FMath::Cos(4*PI*(Stride-.1)),Gallop);
    const FVector Shift(6*Spring,.85*Gait*FMath::Sin(2*PI*Stride),(.34+1.1*Exertion)*Breath+Gait*Bounce-2*Spring);

    // Torso: rocks fore and aft in the gallop, rolls with the diagonal trot, banks and brakes, sits and lies.
    const double GaitPitch=-7*Crouch+7.5*Gallop*FMath::Cos(2*PI*(Stride-.08))+1.2*Trot*(1-Gallop)*FMath::Sin(4*PI*Stride)-2.5*Gallop
        +FMath::Clamp(Brake*.004f,-6.f,3.f)*Gait;
    const double GaitRoll=2.2*Trot*(1-Gallop)*FMath::Sin(2*PI*Stride)
        +FMath::Clamp(YawRate*.03f,-11.f,11.f)*FMath::Min(1.f,Speed/250.f)+24*ShakeEnv*ShakeWave;
    const FQuat SitTurn=FRotator(24*S+2*L,0,(bHusky ? 7 : -6)*L).Quaternion();
    const FQuat GaitTurn=FRotator(GaitPitch,0,GaitRoll).Quaternion();
    const FQuat Q=GaitTurn*SitTurn;
    const FVector Shoulders=(Rest[Legs[0].Upper].GetLocation()+Rest[Legs[1].Upper].GetLocation())*.5;
    const FVector Center=Rest[Torso].GetLocation();
    const double HipHeight=Rest[Legs[2].Upper].GetLocation().Z-Rest[Legs[2].Paw].GetLocation().Z;
    const FVector Drop(0,0,-.52*HipHeight*L-.12*HipHeight*Crouch);
    auto BodyPoint=[&](const FVector& P)
    {
        const FVector Seated=Shoulders+SitTurn.RotateVector(P-Shoulders);
        return Center+GaitTurn.RotateVector(Seated-Center)+Shift+Drop;
    };

    Pose=Rest;
    auto At=[&](int I){return Rest[I].GetLocation();};
    auto Set=[&](int I,const FVector& Position,const FQuat& Delta)
    {
        Pose[I].SetLocation(Position);
        Pose[I].SetRotation(Delta*Rest[I].GetRotation());
    };
    Set(Torso,BodyPoint(At(Torso)),Q);

    // Head and neck: nods with each step in the walk, drops to the ground to sniff, carries low and
    // forward when it has a threat, and stays level while the body sits or lies.
    const float Aim=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,(Look-GetActorLocation()).Rotation().Yaw);
    LookYaw=FMath::FInterpTo(LookYaw,FMath::Clamp(Aim,-45.f,45.f),Dt,7.f);
    const double Nod=2.5*Gait*(1-Trot)*FMath::Sin(4*PI*Stride)-6*Gallop*FMath::Cos(2*PI*(Stride-.08))-8*Gallop;
    const double Pitch=2+1.7*Breath+3*Attention-6*Gait-25*Spring-(bReturning ? 7 : 0)+Nod
        -38*Sniff-6*Alert-20*S-4*L-9*Crouch;
    const double Twitch=Sniff*3*FMath::Sin(Time*31.f);
    const double HeadRoll=2.5*FMath::Sin(Time*1.3)+34*ShakeEnv*FMath::Sin(2*PI*7.5f*Shake+.9f);
    const FQuat NeckTurn=Q*FRotator(Pitch*.48,LookYaw*.44,HeadRoll*.4).Quaternion();
    const FQuat Gaze=Q*FRotator(Pitch,LookYaw+1.6*FMath::Sin(Time*1.83)+Twitch,HeadRoll).Quaternion();
    const FVector NeckBase=BodyPoint(At(Neck));
    const FVector Head=NeckBase+NeckTurn.RotateVector(At(Skull)-At(Neck));
    const FVector Bite=Head+Gaze.RotateVector(At(Mouth)-At(Skull));
    Set(Neck,NeckBase,NeckTurn);
    Set(Skull,Head,Gaze);
    Set(Mouth,Bite,Gaze);
    MouthAnchor->SetRelativeLocationAndRotation(Bite+Body->GetRelativeLocation(),Gaze);
    // Ears flick on their own, prick forward at a command or a threat, and fold back at a gallop.
    for (int I=0; I<2; ++I)
    {
        const double Flick=FMath::Pow(FMath::Max(0.,FMath::Sin(Time*2.3+I*2.8)),18.)*(1-Alert);
        const FQuat Swivel=FRotator(9*Flick-10*Attention-12*Alert+14*Gallop,0,(I ? -1 : 1)*(7*Flick-4*Attention-5*Alert)).Quaternion();
        Set(Ears[I],Head+Gaze.RotateVector(At(Ears[I])-At(Skull)),Gaze*Swivel);
    }
    if (Jaw!=INDEX_NONE)
    {
        // Mouth closed when carrying; otherwise a relaxed pant that opens wide after a hard run.
        const double Pant=bReturning ? 0. : (1.5+2*Gait)*FMath::Sin(Time*11.2)+Exertion*(6+5*FMath::Sin(Time*9.5))+3*Growl;
        Set(Jaw,Head+Gaze.RotateVector(At(Jaw)-At(Skull)),Gaze*FRotator(Pant+8*Spring,0,0).Quaternion());
    }

    // Tail: a loose happy wag at rest near the handler, held up and still on alert, down when seated.
    const double Happy=(1-Alert)*FMath::Clamp(1.-Gait,0.,1.);
    const double WagAmp=((bHusky ? 6 : 9)+9*Happy)*(1-.8*Alert)+30*ShakeEnv;
    const double WagRate=4.7+2.8*Happy-2*Alert+10*ShakeEnv;
    FVector Base=BodyPoint(At(Tail[0]));
    for (int I=0; I<3; ++I)
    {
        const double Wag=WagAmp*(1+.38*I)*FMath::Sin(Time*WagRate-I*.52);
        const double Carry=(bHusky ? 4 : -21)*Gait+Alert*(bHusky ? 8 : 16)-38*S-28*L;
        const FQuat Bend=Q*FRotator(Carry,Wag,bHusky ? Wag*.6 : 0).Quaternion();
        Set(Tail[I],Base,Bend);
        if (I<2) Base+=Bend.RotateVector(At(Tail[I+1])-At(Tail[I]));
    }

    // Legs. Four-beat walk, diagonal trot and staggered gallop: the planted part of the cycle moves
    // backward at travel speed, then the toes roll into swing. Each limb keeps its bone lengths (IK),
    // and folds under the body to sit or lie.
    for (int I=0; I<4; ++I)
    {
        const FLeg& Leg=Legs[I];
        const bool Front=I<2;
        const double L1=(At(Leg.Knee)-At(Leg.Upper)).Size(), L2=(At(Leg.Hock)-At(Leg.Knee)).Size(), L3=(At(Leg.Paw)-At(Leg.Hock)).Size();
        // Gallop footfalls (transverse, right lead): hind left, hind right, fore left, fore right.
        const double GallopOffset=-((Front ? .44 : 0.)+(I%2)*.11);
        const double Offset=FMath::Lerp(Front ? .5*(I%2) : .5*(1-I%2)-.25*(1-Trot),GallopOffset,Gallop);
        const double Cycle=FMath::Fmod(Stride+Offset+2.,1.);
        const double Stance=FMath::Lerp(.61-.11*Trot,GallopDuty,Gallop);
        const double Swing=FMath::Max(0.,(Cycle-Stance)/(1-Stance));
        const double R=FMath::Lerp(Span*Gait,LegReach,Gallop);
        // Swing: the paw comes forward past the hip (overreach in the gallop) on an eased arc.
        const double Ease=Swing*Swing*(3-2*Swing);
        const double Reach=Swing>0 ? FMath::Lerp(-R,R*(1+.25*Gallop),Ease) : R*(1-2*Cycle/Stance);
        // Forelegs tuck high under the chest; hind legs fold and sweep forward under the belly.
        const double Arc=FMath::Sin(PI*FMath::Pow(Swing,Front ? .8 : 1.1));
        const double Lift=Gait*((9+6*Trot)*(1-Gallop)+(Front ? 21. : 15.)*Gallop)*Arc*Arc;
        FVector Paw=At(Leg.Paw)+FVector(Reach,0,0);
        double Ground=At(Leg.Paw).Z;
        if (!bPaddling)
        {
            const FVector World=Body->GetComponentTransform().TransformPosition({Paw.X,Paw.Y,0});
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit,World+FVector(0,0,18),World-FVector(0,0,25),
                ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DogFeet),false,this)) && Hit.ImpactNormal.Z>.6)
                Ground+=FMath::Clamp(Hit.ImpactPoint.Z-World.Z,-11.,11.);
        }
        Paw.Z=Ground+Lift;
        FVector Hock=Paw+(At(Leg.Hock)-At(Leg.Paw))+FVector(-Reach*(Front ? .1 : .27)+Lift*(Front ? .3+.45*Gallop : -.3-.2*Gallop),0,0);
        const FVector Hip=BodyPoint(At(Leg.Upper));
        // Seated: hind paws tuck forward under the hips with the hocks flat on the ground.
        // Lying: forelegs stretch out in front with the forearms down; hind legs folded as when seated.
        const double Fold=Front ? 0. : FMath::Max<double>(S,L);
        if (Fold>0)
        {
            const FVector Tuck(Hip.X+.35*L1,At(Leg.Paw).Y,Ground);
            Paw=FMath::Lerp(Paw,Tuck,Fold);
            Hock=FMath::Lerp(Hock,Tuck-FVector(L3*.95,0,-3),Fold);
        }
        if (Front && L>0)
        {
            const FVector Out(At(Leg.Paw).X+.6*(L1+L2),At(Leg.Paw).Y,Ground);
            Paw=FMath::Lerp(Paw,Out,L);
            Hock=FMath::Lerp(Hock,Out-FVector(L3*.95,0,-2),L);
        }
        Hock=Paw+(Hock-Paw).GetSafeNormal()*L3;
        // Elbows point back, stifles forward.
        const FVector Knee=SolveJoint(Hip,Hock,L1,L2,FVector(Front ? -1 : 1,0,0));
        auto Segment=[&](int A,int B,const FVector& Start,const FVector& End)
        {
            Set(A,Start,FQuat::FindBetweenVectors(At(B)-At(A),End-Start));
        };
        Segment(Leg.Upper,Leg.Knee,Hip,Knee);
        Segment(Leg.Knee,Leg.Hock,Knee,Hock);
        Segment(Leg.Hock,Leg.Paw,Hock,Hock+(Paw-Hock).GetSafeNormal()*L3);
        Set(Leg.Paw,Hock+(Paw-Hock).GetSafeNormal()*L3,FRotator(-Lift*1.65,0,0).Quaternion());
    }

    const auto& Bones=Body->GetSkinnedAsset()->GetRefSkeleton();
    for (int32 I=0; I<Pose.Num(); ++I)
        Body->BoneSpaceTransforms[I]=I ? Pose[I].GetRelativeTransform(Pose[Bones.GetParentIndex(I)]) : Pose[I];
    Body->MarkRefreshTransformDirty();
}
