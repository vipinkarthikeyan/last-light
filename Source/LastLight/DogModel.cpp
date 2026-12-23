#include "FieldDog.h"
#include "Camera/CameraComponent.h"
#include "People.h"
#include "GroomComponent.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/SkeletalMeshComponent.h"
#include "CampusGame.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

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

    // Strides of a real dog, from standing to a full gallop (Tools/dog_motion.py). Recording by Lei Han et al., CC BY 4.0.
    enum { Turns = 22, FrameFloats = Turns * 4 + 3 + 12 + 12 };
    struct FMoment
    {
        FQuat Turn[Turns];                      // hips, spine x3, chest, neck x2, head, blades, tail x4, cannons x4, paws x4
        FVector Hips, Paw[4], Pole[4];          // in lengths of the hind leg
    };
    struct FStride { float Length, Time; TArray<float> Data; };

    const TArray<FStride>& Strides()
    {
        static const TArray<FStride> All = []
        {
            TArray<FStride> Out;
            TArray<uint8> Raw;
            const bool bRead = FFileHelper::LoadFileToArray(Raw, *(FPaths::ProjectContentDir() / TEXT("Data/DogStrides.bin")));
            const int32* Head = reinterpret_cast<const int32*>(Raw.GetData());
            if (!ensureMsgf(bRead && Raw.Num() > 16 && Head[0] == 0x474F4431 && Head[3] == Turns, TEXT("DogStrides.bin is missing or old"))) return Out;
            const int32 Clips = Head[1], Phases = Head[2], Size = 8 + Phases * FrameFloats * 4;
            if (!ensure(Raw.Num() == 16 + Clips * Size)) return Out;
            for (int32 K = 0; K < Clips; ++K)
            {
                const float* F = reinterpret_cast<const float*>(Raw.GetData() + 16 + K * Size);
                FStride& S = Out.AddDefaulted_GetRef();
                S.Length = F[0];
                S.Time = F[1];
                S.Data.Append(F + 2, Phases * FrameFloats);
            }
            return Out;
        }();
        return All;
    }

    FMoment Moment(const FStride& S, double Phase)
    {
        const int32 N = S.Data.Num() / FrameFloats;
        const double X = FMath::Frac(Phase) * N;
        const float* A = &S.Data[(int32(X) % N) * FrameFloats];
        const float* B = &S.Data[((int32(X) + 1) % N) * FrameFloats];
        const double W = FMath::Frac(X);
        auto Vec = [&](int32 I) { return FMath::Lerp(FVector(A[I], A[I + 1], A[I + 2]), FVector(B[I], B[I + 1], B[I + 2]), W); };
        FMoment M;
        for (int32 I = 0; I < Turns; ++I)
            M.Turn[I] = FQuat::FastLerp(FQuat(A[I * 4], A[I * 4 + 1], A[I * 4 + 2], A[I * 4 + 3]), FQuat(B[I * 4], B[I * 4 + 1], B[I * 4 + 2], B[I * 4 + 3]), W).GetNormalized();
        M.Hips = Vec(Turns * 4);
        for (int32 I = 0; I < 4; ++I) { M.Paw[I] = Vec(Turns * 4 + 3 + I * 3); M.Pole[I] = Vec(Turns * 4 + 15 + I * 3); }
        return M;
    }

    FMoment Mix(const FMoment& A, const FMoment& B, double W)
    {
        FMoment M;
        for (int32 I = 0; I < Turns; ++I) M.Turn[I] = FQuat::FastLerp(A.Turn[I], B.Turn[I], W).GetNormalized();
        M.Hips = FMath::Lerp(A.Hips, B.Hips, W);
        for (int32 I = 0; I < 4; ++I) { M.Paw[I] = FMath::Lerp(A.Paw[I], B.Paw[I], W); M.Pole[I] = FMath::Lerp(A.Pole[I], B.Pole[I], W); }
        return M;
    }

    struct FDogProxy final : FAnimInstanceProxy
    {
        explicit FDogProxy(UAnimInstance* Owner) : FAnimInstanceProxy(Owner) {}
        TArray<FTransform> Local;
        virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            Local = CastChecked<UDogAnim>(Instance)->Local;
        }
        virtual bool Evaluate(FPoseContext& Out) override
        {
            Out.ResetToRefPose();
            const FBoneContainer& Bones = Out.Pose.GetBoneContainer();
            for (const FCompactPoseBoneIndex I : Out.Pose.ForEachBoneIndex())
                if (const int32 M = Bones.MakeMeshPoseIndex(I).GetInt(); Local.IsValidIndex(M)) Out.Pose[I] = Local[M];
            return true;
        }
    };
}

FAnimInstanceProxy* UDogAnim::CreateAnimInstanceProxy() { return new FDogProxy(this); }
void UDogAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FDogProxy*>(Proxy); }


void AFieldDog::BuildModel()
{
    MouthAnchor=NewObject<USceneComponent>(this);
    MouthAnchor->SetupAttachment(GetRootComponent());
    MouthAnchor->RegisterComponent();

    auto* DogAsset=LoadObject<USkeletalMesh>(nullptr,bHusky ?
        TEXT("/Game/Characters/Dogs/SK_HuskyDog.SK_HuskyDog") : TEXT("/Game/Characters/Dogs/SK_ShepherdDog.SK_ShepherdDog"));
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
    const TCHAR* Back[]={TEXT("Hips"),TEXT("Spine0"),TEXT("Spine1"),TEXT("Spine2"),TEXT("Chest")};
    for (int I=0; I<5; ++I) Spine[I]=Index(Back[I]);
    Neck=Index("Neck");
    Neck1=Index("Neck1");
    Blade[0]=Index("Blade0");
    Blade[1]=Index("Blade1");
    Skull=Index("Skull");
    Mouth=Index("Mouth");
    Ears[0]=Index("Ear0");
    Ears[1]=Index("Ear1");
    if (!bHusky) Jaw=Index("Jaw");
    for (int I=0; I<4; ++I)
    {
        auto Joint=[&](const TCHAR* Base){ return Index(*FString::Printf(TEXT("%s%d"),Base,I)); };
        Legs[I]={Joint(TEXT("Upper")),Joint(TEXT("Knee")),Joint(TEXT("Hock")),Joint(TEXT("Paw")),Joint(TEXT("Toe"))};
        if (I<3) Tail[I]=Joint(TEXT("Tail"));
    }
    if (!Valid) return;
    Body=GetMesh();
    Body->SetSkeletalMeshAsset(DogAsset);
    Body->SetRelativeLocation({0,0,-44});
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetBoundsScale(1.45f);
    Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->SetAnimInstanceClass(UDogAnim::StaticClass());
    Body->AddTickPrerequisiteActor(this);
    // Six weeks on the street: a duller, dustier coat than the clean scan (Tools/dog_coat.py).
    Coat=Body->CreateDynamicMaterialInstance(0);
    if (Coat)
    {
        Coat->SetScalarParameterValue(TEXT("Saturation"),bHusky ? .88f : .7f);
        Coat->SetScalarParameterValue(TEXT("Dirt"),bHusky ? .25f : .12f);
        Coat->SetScalarParameterValue(TEXT("Wet"),0.f);
    }
    // The coat itself: hair by hair, grown on this skin by Tools/dog_fur.py.
    const FString Hair=bHusky ? TEXT("GR_HuskyFur") : TEXT("GR_ShepherdFur");
    static const bool bBald=FParse::Param(FCommandLine::Get(),TEXT("NoFur"));
    const FString Kennel=TEXT("/Game/Characters/Dogs/");
    auto* Groom=bBald ? nullptr : LoadObject<UGroomAsset>(nullptr,*(Kennel+Hair+TEXT(".")+Hair),nullptr,LOAD_Quiet|LOAD_NoWarn);
    auto* Bound=Groom ? LoadObject<UGroomBindingAsset>(nullptr,*(Kennel+Hair+TEXT("_Binding.")+Hair+TEXT("_Binding")),nullptr,LOAD_Quiet|LOAD_NoWarn) : nullptr;
    if (Groom && Bound)
    {
        Fur=NewObject<UGroomComponent>(this);
        Fur->SetupAttachment(Body);
        Fur->SetGroomAsset(Groom,Bound);
        Fur->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Fur->SetBoundsScale(1.45f);
        Fur->RegisterComponent();
        auto* Care=NewObject<UCloseUp>(this);
        Care->Part=ECloseUp::Fur;
        Care->RegisterComponent();
        FurLook=Fur->CreateDynamicMaterialInstance(0,Groom->GetHairGroupsMaterials()[0].Material);
        float Dust=bHusky ? .55f : .4f;
        FParse::Value(FCommandLine::Get(),TEXT("FurDirt="),Dust);
        if (FurLook)
        {
            FurLook->SetScalarParameterValue(TEXT("Dirt"),Dust);
            FurLook->SetScalarParameterValue(TEXT("Curve"),bHusky ? 3.f : 1.9f);
        }
        for (const TCHAR* Knob : {TEXT("Ink"),TEXT("Curve")})
        {
            float V=0;
            if (FurLook && FParse::Value(FCommandLine::Get(),*FString::Printf(TEXT("Fur%s="),Knob),V)) FurLook->SetScalarParameterValue(Knob,V);
        }
    }
    Stride=bHusky ? .2f : 0.f;
    LastYaw=GetActorRotation().Yaw;
}

void AFieldDog::Animate(float Dt,const FVector& Look,float Staged)
{
    const TArray<FStride>& Clips=Strides();
    if (!Body || !Rest.Num() || Clips.Num()<3) return;
    const float Speed=Staged>=0 ? Staged : GetVelocity().Size2D();
    MotionTime+=Dt;
    if (Staged<0) Attention=0;
    const float Time=MotionTime+(bHusky ? 1.65f : 0);
    auto At=[&](int I){return Rest[I].GetLocation();};
    const double Leg=At(Legs[2].Upper).Z;
    const double Spring=FMath::Sin(PI*Lunge/.38f);
    Pace=Dt>0 && Staged<0 ? FMath::FInterpTo(Pace,bPaddling ? 235.f : Speed,Dt,9.f) : bPaddling ? 235.f : Speed;

    // The two recorded strides either side of this speed. Below the slowest walk, steps shorten into standing.
    int32 Fast=1;
    auto Natural=[&](int32 I){return Clips[I].Length*Leg/Clips[I].Time;};
    while (Fast<Clips.Num()-1 && Natural(Fast)<Pace) ++Fast;
    const double Slowest=Fast==1 ? 0 : Natural(Fast-1);
    const double Between=FMath::Clamp((Pace-Slowest)/(Natural(Fast)-Slowest),0.,1.);
    const double Length=FMath::Lerp(Fast==1 ? 0. : double(Clips[Fast-1].Length),double(Clips[Fast].Length),Between)*Leg;
    // Paws on the ground move back exactly as fast as the dog goes forward. Beyond the fastest gallop it reaches further too.
    double Rate=Length>1 ? (bPaddling ? 235. : Speed)/Length : 0;
    const double Reach=FMath::Clamp(Rate/3.6,1.,1.3);
    Rate/=Reach;
    Stride=FMath::Fmod(Stride+Dt*FMath::Min(Rate,4.6),1.);
    Gait=FMath::Clamp(Pace/60.f,0.f,1.f);
    const double Gallop=FMath::SmoothStep(300.f,430.f,Pace);
    const FMoment Still=Moment(Clips[0],Time/Clips[0].Time);
    const FMoment Now=Mix(Fast==1 ? Still : Moment(Clips[Fast-1],Stride),Moment(Clips[Fast],Stride),Between);

    // Turning and braking: the back curves into a turn, the body banks, and the chest dips when it checks its speed.
    if (Dt>0)
    {
        const float Yaw=GetActorRotation().Yaw;
        YawRate=FMath::FInterpTo(YawRate,FMath::FindDeltaAngleDegrees(LastYaw,Yaw)/Dt,Dt,6.f);
        LastYaw=Yaw;
        Brake=FMath::FInterpTo(Brake,(Speed-LastSpeed)/Dt,Dt,5.f);
        LastSpeed=Speed;
    }
    const float S=Sit*(1-Lie), L=Lie, Low=FMath::Max(S,L);
    const float ShakeEnv=Shake>0 ? FMath::Sin(PI*FMath::Clamp(Shake/1.4f,0.f,1.f)) : 0.f;
    // The shake runs down the body from head to tail.
    auto ShakeRoll=[&](double Behind){return ShakeEnv*FMath::Sin(2*PI*(6.f*Shake+Behind));};
    const double Breath=FMath::Sin(Time*(2.8+6.5*Exertion));
    const double Curve=FMath::Clamp(YawRate*.085,-26.,26.)*(1-Low);

    Pose=Rest;
    auto Set=[&](int I,const FVector& Position,const FQuat& Delta)
    {
        Pose[I].SetLocation(Position);
        Pose[I].SetRotation(Delta*Rest[I].GetRotation());
    };
    const FQuat SitTurn=FRotator(26*S+2*L,0,(bHusky ? 7 : -6)*L).Quaternion();
    const FQuat Lean=FRotator(-6*Crouch+9*Spring+FMath::Clamp(Brake*.004f,-6.f,3.f)*Gait,0,
        FMath::Clamp(YawRate*.03f,-11.f,11.f)*FMath::Min(1.f,Speed/250.f)).Quaternion();
    const FVector Shoulders=(At(Legs[0].Upper)+At(Legs[1].Upper))*.5;
    const FVector Middle=At(Spine[2]);
    const double HipHeight=Leg-At(Legs[2].Paw).Z;
    const FVector Shift=Now.Hips*Leg*(1-Low)+FVector(7*Spring,0,(.25+.5*Exertion)*Breath-3*Spring)
        +FVector(0,0,-.52*HipHeight*L-.12*HipHeight*Crouch);
    FVector Along=Shoulders+SitTurn.RotateVector(At(Spine[0])-Shoulders);
    Along=Middle+Lean.RotateVector(Along-Middle)+Shift;
    // The back, hip to shoulder, each joint with its own share of the recorded flex, the turn and the shake.
    FQuat Back[5];
    for (int I=0; I<5; ++I)
    {
        const double Up=I/4.;
        const FQuat Flex=FQuat::Slerp(Now.Turn[I],FQuat::Identity,.7*Low);
        Back[I]=Lean*FRotator((8*S+3*L)*(.5-Up),Curve*(Up-.45),15*ShakeRoll(.12*(1-Up))).Quaternion()*Flex*SitTurn;
        if (I) Along+=Back[I-1].RotateVector(At(Spine[I])-At(Spine[I-1]));
        Set(Spine[I],Along,Back[I]);
    }
    const FQuat& Hips=Back[0];
    const FQuat& Chest=Back[4];
    auto OnHips=[&](const FVector& P){return Pose[Spine[0]].GetLocation()+Hips.RotateVector(P-At(Spine[0]));};
    auto OnChest=[&](const FVector& P){return Pose[Spine[4]].GetLocation()+Chest.RotateVector(P-At(Spine[4]));};

    // Head and neck: the recorded carriage, turned toward whatever has its attention. It drops to sniff, goes low and
    // forward at a threat, and stays level while the body sits or lies.
    const float Aim=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,(Look-GetActorLocation()).Rotation().Yaw);
    LookYaw=FMath::FInterpTo(LookYaw,FMath::Clamp(Aim,-62.f,62.f),Dt,5.f);
    const double Pitch=2+1.2*Breath+3*Attention-24*Spring-(bReturning ? 5 : 0)-46*Sniff-7*Alert-6*S-2*L-9*Crouch;
    const double Twitch=Sniff*3*FMath::Sin(Time*31.f);
    const double Glance=(1-Alert)*(1-Gait)*(3*FMath::Sin(Time*.71)+2*FMath::Sin(Time*1.83));
    const FQuat Steady=Lean*FRotator(0,Curve*.6,0).Quaternion();
    auto Turned=[&](int Part,double Share,double Roll)
    {
        return Steady*FRotator(Pitch*Share,LookYaw*Share+Glance*Share+Twitch*Share,Roll).Quaternion()*FQuat::Slerp(Now.Turn[Part],FQuat::Identity,.5*FMath::Max<double>(Low,Alert));
    };
    const FQuat NeckTurn=Turned(5,.34,18*ShakeRoll(-.05)), NapeTurn=Turned(6,.68,24*ShakeRoll(-.1));
    const FQuat Gaze=Turned(7,1.,2.5*FMath::Sin(Time*1.3)*(1-Gait)+34*ShakeRoll(-.15));
    const FVector NeckBase=OnChest(At(Neck));
    const FVector Nape=NeckBase+NeckTurn.RotateVector(At(Neck1)-At(Neck));
    const FVector Head=Nape+NapeTurn.RotateVector(At(Skull)-At(Neck1));
    const FVector Bite=Head+Gaze.RotateVector(At(Mouth)-At(Skull));
    Set(Neck,NeckBase,NeckTurn);
    Set(Neck1,Nape,NapeTurn);
    Set(Skull,Head,Gaze);
    Set(Mouth,Bite,Gaze);
    MouthAnchor->SetRelativeLocationAndRotation(Bite+Body->GetRelativeLocation(),Gaze);
    // Ears flick on their own, prick forward at a command or a threat, and fold back at a gallop.
    for (int I=0; I<2; ++I)
    {
        const double Flick=FMath::Pow(FMath::Max(0.,FMath::Sin(Time*2.3+I*2.8)),18.)*(1-Alert);
        const double Flop=Gait*3*FMath::Sin(2*PI*(Stride*(Gallop>.5 ? 1 : 2)-.1));
        const FQuat Swivel=FRotator(9*Flick-10*Attention-12*Alert+14*Gallop+Flop,0,(I ? 1 : -1)*(7*Flick-4*Attention-5*Alert+10*ShakeEnv)).Quaternion();
        Set(Ears[I],Head+Gaze.RotateVector(At(Ears[I])-At(Skull)),Gaze*Swivel);
    }
    if (Jaw!=INDEX_NONE)
    {
        // Mouth closed when carrying; otherwise a relaxed pant that opens wide after a hard run.
        const double Pant=bReturning ? 0. : (1.5+2*Gait)*FMath::Sin(Time*11.2)+Exertion*(6+5*FMath::Sin(Time*9.5))+3*Growl;
        Set(Jaw,Head+Gaze.RotateVector(At(Jaw)-At(Skull)),Gaze*FRotator(-(Pant+8*Spring),0,0).Quaternion());
    }

    // Tail: the recorded swing, a loose happy wag at rest near the handler, held up and still on alert, down when seated.
    const double Happy=(1-Alert)*FMath::Clamp(1.-Gait,0.,1.);
    const double WagAmp=((bHusky ? 2 : 3)+(bHusky ? 10 : 15)*Happy)*(1-.8*Alert);
    const double WagRate=4.7+2.8*Happy-2*Alert;
    FVector Base=OnHips(At(Tail[0]));
    // The recorded dog holds its tail level and Tesla's hangs, so only the swing away from standing carries over.
    static const TArray<FQuat> Level=[&]
    {
        TArray<FQuat> Mean;
        for (int32 I=0; I<3; ++I)
        {
            FQuat Sum(0,0,0,0);
            const FQuat First=Moment(Clips[0],0.).Turn[10+I];
            for (int32 K=0; K<16; ++K)
            {
                FQuat One=Moment(Clips[0],K/16.).Turn[10+I];
                One.EnforceShortestArcWith(First);
                Sum+=One;
            }
            Mean.Add(Sum.GetNormalized());
        }
        return Mean;
    }();
    // Side to side is about the line across the tail: upright for a level tail, nearly fore and aft for a hanging one.
    const FVector Hang=((At(Tail[2])-At(Tail[0]))*FVector(1,0,1)).GetSafeNormal();
    const FVector Across=bHusky ? FVector::UpVector : FVector::CrossProduct(FVector::RightVector,Hang);
    for (int I=0; I<3; ++I)
    {
        const double Wag=WagAmp*(1+.38*I)*FMath::Sin(Time*WagRate-I*.62)+26*ShakeRoll(.2+.06*I);
        const double Carry=Alert*(bHusky ? 8 : 16)-(bHusky ? 10 : 34)*S-(bHusky ? 8 : 26)*L+(bHusky ? 0 : 5*Gait);
        const FQuat Swing=FQuat::Slerp(FQuat::Identity,Now.Turn[10+I]*Level[I].Inverse(),(bHusky ? .3 : .6)*(1-Low));
        const FQuat Bend=Lean*FRotator(Carry,0,bHusky ? Wag*.6 : 0).Quaternion()
            *FQuat(Across,FMath::DegreesToRadians(Wag-Curve*(.5+.4*I)))*Swing;
        Set(Tail[I],Base,Bend);
        if (I<2) Base+=Bend.RotateVector(At(Tail[I+1])-At(Tail[I]));
    }

    // Legs. Every paw follows its recorded path, scaled to this dog, and the joints above are solved to meet it with the
    // bones at their own lengths. Paws find the real ground, and fold under the body to sit or lie.
    for (int I=0; I<4; ++I)
    {
        const FLeg& G=Legs[I];
        const bool Front=I<2;
        FVector Hip;
        if (Front)
        {
            const FQuat Slide=Lean*FQuat::Slerp(Now.Turn[8+I],FQuat::Identity,.8*Low)*FRotator(6*Spring,0,0).Quaternion();
            const FVector Root=OnChest(At(Blade[I]));
            Set(Blade[I],Root,Slide);
            Hip=Root+Slide.RotateVector(At(G.Upper)-At(Blade[I]));
        }
        else Hip=OnHips(At(G.Upper));
        const double L1=(At(G.Knee)-At(G.Upper)).Size(), L2=(At(G.Hock)-At(G.Knee)).Size(), L3=(At(G.Paw)-At(G.Hock)).Size();
        FVector Step=Now.Paw[I]*Leg;
        Step.X*=Reach;
        const double Lift=FMath::Max(0.,Step.Z)+(Front ? 11*Spring : 0);
        FVector Paw=At(G.Paw)+FVector(Step.X+(Front ? 12*Spring : 0),Step.Y,0);
        double Ground=At(G.Paw).Z;
        if (!bPaddling)
        {
            const FVector World=Body->GetComponentTransform().TransformPosition({Paw.X,Paw.Y,0});
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit,World+FVector(0,0,18),World-FVector(0,0,25),
                ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DogFeet),false,this)) && Hit.ImpactNormal.Z>.6)
                Ground+=FMath::Clamp(Hit.ImpactPoint.Z-World.Z,-11.,11.);
        }
        Paw.Z=Ground+Lift;
        const FQuat Cannon=Now.Turn[14+I];
        FVector Hock=Paw+Cannon.RotateVector(At(G.Hock)-At(G.Paw));
        // Seated: hind paws tuck forward under the hips with the hocks flat on the ground.
        // Lying: forelegs stretch out in front with the forearms down; hind legs folded as when seated.
        const double Fold=Front ? 0. : Low;
        if (Fold>0)
        {
            const FVector Tuck(Hip.X+.35*L1,At(G.Paw).Y,Ground);
            Paw=FMath::Lerp(Paw,Tuck,Fold);
            Hock=FMath::Lerp(Hock,Tuck-FVector(L3*.95,0,-3),Fold);
        }
        if (Front && L>0)
        {
            const FVector Out(At(G.Paw).X+.6*(L1+L2),At(G.Paw).Y,Ground);
            Paw=FMath::Lerp(Paw,Out,L);
            Hock=FMath::Lerp(Hock,Out-FVector(L3*.95,0,-2),L);
        }
        Hock=Paw+(Hock-Paw).GetSafeNormal()*L3;
        // Elbows point back, stifles forward, swinging out as the recorded ones do.
        const FVector Knee=SolveJoint(Hip,Hock,L1,L2,FMath::Lerp(Now.Pole[I],FVector(Front ? -1 : 1,0,0),FMath::Max(.35,double(Low))));
        auto Segment=[&](int A,int B,const FVector& Start,const FVector& End)
        {
            Set(A,Start,FQuat::FindBetweenVectors(At(B)-At(A),End-Start));
        };
        Segment(G.Upper,G.Knee,Hip,Knee);
        Segment(G.Knee,G.Hock,Knee,Hock);
        Segment(G.Hock,G.Paw,Hock,Hock+(Paw-Hock).GetSafeNormal()*L3);
        const FVector Foot=Hock+(Paw-Hock).GetSafeNormal()*L3;
        // The heel peels off first and the toes stay down a moment longer.
        const FQuat Roll=FQuat::Slerp(Now.Turn[18+I],FQuat::Identity,Low);
        const FQuat Toes=FQuat::Slerp(Roll,FQuat::Identity,.75*(1-FMath::Clamp(Lift/5.,0.,1.)));
        Set(G.Paw,Foot,FQuat::Slerp(FQuat::Identity,Roll,.8));
        Set(G.Toe,Foot+Pose[G.Paw].GetRotation().RotateVector(Rest[G.Paw].GetRotation().UnrotateVector(At(G.Toe)-At(G.Paw))),Toes);
    }

    auto* Shown=Cast<UDogAnim>(Body->GetAnimInstance());
    if (!Shown) return;
    const auto& Bones=Body->GetSkeletalMeshAsset()->GetRefSkeleton();
    static const bool bRest=FParse::Param(FCommandLine::Get(),TEXT("DogRest"));   // the shape the coat was grown on
    if (bRest) Pose=Rest;
    Shown->Local.SetNum(Pose.Num());
    for (int32 I=0; I<Pose.Num(); ++I)
        Shown->Local[I]=I ? Pose[I].GetRelativeTransform(Pose[Bones.GetParentIndex(I)]) : Pose[I];
}

void AFieldDog::Settle(const FVector& At, float Yaw, float Down)
{
    SetActorEnableCollision(false);
    SetActorHiddenInGame(false);
    GetCharacterMovement()->DisableMovement();
    StageSpeed=0;
    Sit=Lie=Down;
    FHitResult Hit;
    FVector Spot=At;
    if (GetWorld()->LineTraceSingleByObjectType(Hit,At+FVector(0,0,150),At-FVector(0,0,300),FCollisionObjectQueryParams(ECC_WorldStatic))) Spot=Hit.ImpactPoint;
    SetActorLocationAndRotation(Spot+FVector(0,0,44),FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
}

void AFieldDog::Lineup(AStudentCharacter* Player)
{
    // Rows of dogs side on to the camera of a still: standing, walking, trotting, cantering, galloping, sitting, lying.
    float Fov=0;
    if (FParse::Value(FCommandLine::Get(),TEXT("DogFov="),Fov)) Player->Camera->SetFieldOfView(Fov);
    const float Speeds[]={0,95,150,235,340,520,650,0,0};
    // -DogNear=<speed> instead stands one of each a few steps from the camera.
    float Near=-1, Face=0;
    FParse::Value(FCommandLine::Get(),TEXT("DogTurn="),Face);
    FParse::Value(FCommandLine::Get(),TEXT("DogNear="),Near);
    for (int32 I=0; I<18; ++I)
    {
        if (Near>=0 && I%9!=0) continue;
        auto* Dog=Player->GetWorld()->SpawnActor<AFieldDog>(Player->GetActorLocation(),FRotator(0,90,0));
        if (!Dog) continue;
        const int32 K=I%9;
        Dog->Join(Player,I>=9);
        if (auto* Rules=Player->GetWorld()->GetAuthGameMode<ACampusGameMode>()) Rules->Dogs.Add(Dog);   // the torch eases off them as in play
        Dog->SetActorEnableCollision(false);
        Dog->GetCharacterMovement()->DisableMovement();
        Dog->StageSpeed=Near>=0 ? Near : Speeds[K];
        Dog->Sit=K>=7 ? 1.f : 0.f;
        Dog->Lie=K==8 ? 1.f : 0.f;
        Dog->Stride=.13f+.31f*(I%5);
        Dog->MotionTime=I*1.7f;
        if (FParse::Param(FCommandLine::Get(),TEXT("DogWet")))
            for (UMaterialInstanceDynamic* Look : {Dog->Coat,Dog->FurLook}) if (Look) Look->SetScalarParameterValue(TEXT("Wet"),1.f);
        FVector Spot=Player->GetActorLocation()+FVector(I>=9 ? 640.f : 900.f,(K-4)*(I>=9 ? 140.f : 195.f),0);
        if (Near>=0) Spot=Player->GetActorLocation()+FVector(260,I>=9 ? 85.f : -85.f,0);
        FHitResult Hit;
        if (Player->GetWorld()->LineTraceSingleByChannel(Hit,Spot+FVector(0,0,150),Spot-FVector(0,0,400),ECC_WorldStatic)) Spot=Hit.ImpactPoint;
        Dog->SetActorLocationAndRotation(Spot+FVector(0,0,44),FRotator(0,90+Face,0),false,nullptr,ETeleportType::TeleportPhysics);
    }
}
