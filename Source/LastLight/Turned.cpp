// The infected were people. Each one wears a MetaHuman from the Day One cast (women and men, twenty to seventy) over the
// old infected mesh, which stays as an unseen driver: it keeps the clips, the hit reactions, the ragdoll and the traces,
// and this body follows it bone for bone. Skin, eyes and clothes come from Tools/turned_materials.py. Without the
// MetaHumans installed (they cannot go in the repository) the old mesh is drawn as before. -OldInfected forces that.
#include "Turned.h"
#include "CampusGame.h"
#include "InfectedAnim.h"
#include "People.h"
#include "AnimationRuntime.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/LODSyncComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GroomComponent.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    enum class EFit : uint8 { Turn, Aim, Palm };       // copy the turn; also swing the rest pose onto the driver's; also match the palm
    struct FPair { const TCHAR* Bone; const TCHAR* From; const TCHAR* Child; const TCHAR* FromChild; EFit Fit; };
    const FPair Trunk[] = {
        {TEXT("pelvis"), TEXT("Hips"), nullptr, nullptr, EFit::Turn}, {TEXT("spine_01"), TEXT("Spine"), nullptr, nullptr, EFit::Turn},
        {TEXT("spine_03"), TEXT("Spine1"), nullptr, nullptr, EFit::Turn}, {TEXT("spine_05"), TEXT("Spine2"), nullptr, nullptr, EFit::Turn},
        {TEXT("neck_01"), TEXT("Neck"), nullptr, nullptr, EFit::Turn}, {TEXT("head"), TEXT("Head"), nullptr, nullptr, EFit::Turn}};
    const FPair Limb[] = {
        {TEXT("clavicle"), TEXT("Shoulder"), nullptr, nullptr, EFit::Turn},
        {TEXT("upperarm"), TEXT("Arm"), TEXT("lowerarm"), TEXT("ForeArm"), EFit::Aim}, {TEXT("lowerarm"), TEXT("ForeArm"), TEXT("hand"), TEXT("Hand"), EFit::Aim},
        {TEXT("hand"), TEXT("Hand"), TEXT("middle_01"), TEXT("HandMiddle1"), EFit::Palm},
        {TEXT("thumb_01"), TEXT("HandThumb1"), TEXT("thumb_02"), TEXT("HandThumb2"), EFit::Aim}, {TEXT("thumb_02"), TEXT("HandThumb2"), TEXT("thumb_03"), TEXT("HandThumb3"), EFit::Aim},
        {TEXT("index_01"), TEXT("HandIndex1"), TEXT("index_02"), TEXT("HandIndex2"), EFit::Palm}, {TEXT("index_02"), TEXT("HandIndex2"), TEXT("index_03"), TEXT("HandIndex3"), EFit::Palm}, {TEXT("index_03"), TEXT("HandIndex3"), nullptr, nullptr, EFit::Palm},
        {TEXT("middle_01"), TEXT("HandMiddle1"), TEXT("middle_02"), TEXT("HandMiddle2"), EFit::Palm}, {TEXT("middle_02"), TEXT("HandMiddle2"), TEXT("middle_03"), TEXT("HandMiddle3"), EFit::Palm}, {TEXT("middle_03"), TEXT("HandMiddle3"), nullptr, nullptr, EFit::Palm},
        {TEXT("ring_01"), TEXT("HandRing1"), TEXT("ring_02"), TEXT("HandRing2"), EFit::Palm}, {TEXT("ring_02"), TEXT("HandRing2"), TEXT("ring_03"), TEXT("HandRing3"), EFit::Palm}, {TEXT("ring_03"), TEXT("HandRing3"), nullptr, nullptr, EFit::Palm},
        {TEXT("pinky_01"), TEXT("HandPinky1"), TEXT("pinky_02"), TEXT("HandPinky2"), EFit::Palm}, {TEXT("pinky_02"), TEXT("HandPinky2"), TEXT("pinky_03"), TEXT("HandPinky3"), EFit::Palm}, {TEXT("pinky_03"), TEXT("HandPinky3"), nullptr, nullptr, EFit::Palm},
        {TEXT("thigh"), TEXT("UpLeg"), TEXT("calf"), TEXT("Leg"), EFit::Aim}, {TEXT("calf"), TEXT("Leg"), TEXT("foot"), TEXT("Foot"), EFit::Aim},
        {TEXT("foot"), TEXT("Foot"), nullptr, nullptr, EFit::Turn}, {TEXT("ball"), TEXT("ToeBase"), nullptr, nullptr, EFit::Turn}};

    FTransform RestOf(const USkeletalMesh* Mesh, FName Bone)
    {
        const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
        const int32 I = Ref.FindBoneIndex(Bone);
        return I == INDEX_NONE ? FTransform::Identity : FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I);
    }

    struct FMatch
    {
        FName Bone;
        int32 From = INDEX_NONE;
        FQuat Rest = FQuat::Identity;       // the driver's own rest turn, undone
        FQuat Fit = FQuat::Identity;        // this body's rest pose, swung onto the driver's
    };
    // One table per pair of meshes; every infected with that face shares it.
    struct FTable { TArray<FMatch> Bones; float HipZ = 0; int32 Hip[2] = {INDEX_NONE, INDEX_NONE}; };

    TSharedPtr<const FTable> TableFor(const USkeletalMesh* To, const USkeletalMesh* From)
    {
        static TMap<TPair<FName, FName>, TSharedPtr<const FTable>> Made;
        auto& Slot = Made.FindOrAdd({To->GetFName(), From->GetFName()});
        if (Slot) return Slot;
        auto T = MakeShared<FTable>();
        auto Add = [&](const FString& Bone, const FString& Src, const FString& Child, const FString& SrcChild, EFit Fit, const TCHAR* S, const TCHAR* Side)
        {
            FMatch M;
            M.Bone = FName(*Bone);
            M.From = From->GetRefSkeleton().FindBoneIndex(FName(*Src));
            if (M.From == INDEX_NONE || To->GetRefSkeleton().FindBoneIndex(M.Bone) == INDEX_NONE) return;
            M.Rest = RestOf(From, FName(*Src)).GetRotation().Inverse();
            const FQuat Mine = RestOf(To, M.Bone).GetRotation();
            FQuat Swing = FQuat::Identity;
            auto Along = [](const USkeletalMesh* Mesh, const FString& A, const FString& B) { return (RestOf(Mesh, FName(*B)).GetLocation() - RestOf(Mesh, FName(*A)).GetLocation()).GetSafeNormal(); };
            if (Fit == EFit::Aim) Swing = FQuat::FindBetweenNormals(Along(To, Bone, Child), Along(From, Src, SrcChild));
            if (Fit == EFit::Palm)
            {
                // Line up the finger and the row of knuckles together, so the palm faces the way the driver's does.
                const FString Hand = FString(TEXT("hand")) + S, Knuckle = FString(TEXT("middle_01")) + S, DHand = FString(Side) + TEXT("Hand"), DKnuckle = FString(Side) + TEXT("HandMiddle1");
                const bool bTip = Child.IsEmpty();
                const FString A0 = bTip ? FString(M.Bone.ToString()).Replace(TEXT("_03"), TEXT("_02")) : Bone, A1 = bTip ? Bone : Child;
                const FString B0 = bTip ? Src.LeftChop(1) + TEXT("2") : Src, B1 = bTip ? Src : SrcChild;
                const FVector RowA = Along(To, FString(TEXT("index_01")) + S, FString(TEXT("pinky_01")) + S), RowB = Along(From, FString(Side) + TEXT("HandIndex1"), FString(Side) + TEXT("HandPinky1"));
                Swing = FRotationMatrix::MakeFromXY(Along(From, B0, B1), RowB).ToQuat() * FRotationMatrix::MakeFromXY(Along(To, A0, A1), RowA).ToQuat().Inverse();
            }
            M.Fit = Swing * Mine;
            // The old scan rests with its face tipped up; a person rests looking level.
            const float Lift = M.Bone == TEXT("head") ? 11.f : M.Bone == TEXT("neck_01") ? 4.f : 0.f;
            if (Lift > 0) M.Fit = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Lift)) * M.Fit;
            T->Bones.Add(M);
        };
        auto Str = [](const TCHAR* A, const TCHAR* Pre, const TCHAR* Post) { return A ? FString(Pre) + A + Post : FString(); };
        for (const FPair& P : Trunk) Add(P.Bone, P.From, TEXT(""), TEXT(""), P.Fit, TEXT(""), TEXT(""));
        for (int32 I = 0; I < 2; ++I)
        {
            const TCHAR* S = I ? TEXT("_r") : TEXT("_l");
            const TCHAR* Side = I ? TEXT("Right") : TEXT("Left");
            for (const FPair& P : Limb) Add(Str(P.Bone, TEXT(""), S), Str(P.From, Side, TEXT("")), Str(P.Child, TEXT(""), S), Str(P.FromChild, Side, TEXT("")), P.Fit, S, Side);
            T->Hip[I] = From->GetRefSkeleton().FindBoneIndex(I ? TEXT("RightUpLeg") : TEXT("LeftUpLeg"));
        }
        T->HipZ = RestOf(To, TEXT("thigh_l")).GetLocation().Z;
        return Slot = T;
    }

    struct FTurnedProxy final : FAnimInstanceProxy
    {
        explicit FTurnedProxy(UAnimInstance* Owner) : FAnimInstanceProxy(Owner) {}
        TSharedPtr<const FTable> Table;
        TArray<FQuat> Now;                  // the driver's bones, in this body's own space
        FVector Hips = FVector::ZeroVector;
        bool bReady = false;

        virtual void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            const USkeletalMeshComponent* D = CastChecked<UTurnedAnim>(Instance)->Driver.Get();
            const USkeletalMeshComponent* B = Instance->GetSkelMeshComponent();
            bReady = D && B && D->GetSkeletalMeshAsset() && B->GetSkeletalMeshAsset() && D->GetComponentSpaceTransforms().Num();
            if (!bReady) return;
            Table = TableFor(B->GetSkeletalMeshAsset(), D->GetSkeletalMeshAsset());
            const auto& Pose = D->GetComponentSpaceTransforms();
            const FTransform Mine = B->GetComponentTransform();
            const FQuat Turn = Mine.GetRotation().Inverse() * D->GetComponentQuat();
            Now.SetNumUninitialized(Table->Bones.Num());
            for (int32 K = 0; K < Now.Num(); ++K) Now[K] = Turn * Pose[Table->Bones[K].From].GetRotation();
            const FTransform Drive = D->GetComponentTransform();
            Hips = Mine.InverseTransformPosition(Drive.TransformPosition((Pose[Table->Hip[0]].GetLocation() + Pose[Table->Hip[1]].GetLocation()) * .5));
        }

        virtual bool Evaluate(FPoseContext& Out) override
        {
            Out.ResetToRefPose();
            if (!bReady) return true;
            auto& Pose = Out.Pose;
            const FBoneContainer& Bones = Pose.GetBoneContainer();
            auto Find = [&](FName Name)
            {
                const int32 I = Bones.GetPoseBoneIndexForBoneName(Name);
                return I == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
            };
            // Parents come before children, so each bone can be set against a parent that is already final.
            TArray<FQuat, TInlineAllocator<360>> Want;
            Want.Init(FQuat::Identity, Pose.GetNumBones());
            TArray<int8, TInlineAllocator<360>> Set;
            Set.Init(0, Pose.GetNumBones());
            for (int32 K = 0; K < Table->Bones.Num(); ++K)
                if (const auto I = Find(Table->Bones[K].Bone); I.IsValid())
                {
                    Want[I.GetInt()] = (Now[K] * Table->Bones[K].Rest * Table->Bones[K].Fit).GetNormalized();
                    Set[I.GetInt()] = 1;
                }
            // The spine and neck have twice the driver's joints: those between share the bend.
            const TCHAR* Between[][3] = {{TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03")}, {TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05")}, {TEXT("neck_01"), TEXT("neck_02"), TEXT("head")}};
            for (const auto& B : Between)
            {
                const auto A = Find(B[0]), M = Find(B[1]), C = Find(B[2]);
                if (!A.IsValid() || !M.IsValid() || !C.IsValid()) continue;
                const FQuat RestA = Rest(Bones, A), RestM = Rest(Bones, M), RestC = Rest(Bones, C);
                Want[M.GetInt()] = (FQuat::Slerp(Want[A.GetInt()] * RestA.Inverse(), Want[C.GetInt()] * RestC.Inverse(), .5f) * RestM).GetNormalized();
                Set[M.GetInt()] = 1;
            }
            TArray<FTransform, TInlineAllocator<360>> World;
            World.SetNum(Pose.GetNumBones());
            for (const auto I : Pose.ForEachBoneIndex())
            {
                const auto P = Pose.GetParentBoneIndex(I);
                const FTransform Up = P.IsValid() ? World[P.GetInt()] : FTransform::Identity;
                if (Set[I.GetInt()]) Pose[I].SetRotation((Up.GetRotation().Inverse() * Want[I.GetInt()]).GetNormalized());
                World[I.GetInt()] = Pose[I] * Up;
            }
            // Hang the body from the driver's hip joints.
            const auto Pelvis = Find(TEXT("pelvis")), L = Find(TEXT("thigh_l")), R = Find(TEXT("thigh_r"));
            if (Pelvis.IsValid() && L.IsValid() && R.IsValid())
                Pose[Pelvis].AddToTranslation(Hips - (World[L.GetInt()].GetLocation() + World[R.GetInt()].GetLocation()) * .5);
            // A turned wrist wrings the forearm along its length, not at the cuff.
            for (const TCHAR* S : {TEXT("l"), TEXT("r")})
            {
                const auto Arm = Find(FName(*FString::Printf(TEXT("lowerarm_%s"), S))), Hand = Find(FName(*FString::Printf(TEXT("hand_%s"), S)));
                if (!Arm.IsValid() || !Hand.IsValid()) continue;
                const FVector Axis = Bones.GetRefPoseTransform(Hand).GetTranslation().GetSafeNormal();
                const FQuat Twist = (Pose[Hand].GetRotation() * Bones.GetRefPoseTransform(Hand).GetRotation().Inverse()).GetNormalized();
                float Angle = 2 * FMath::Atan2(FVector::DotProduct(FVector(Twist.X, Twist.Y, Twist.Z), Axis), Twist.W);
                Angle = FMath::UnwindRadians(Angle);
                for (int32 K = 1; K <= 2; ++K)
                    if (const auto T = Find(FName(*FString::Printf(TEXT("lowerarm_twist_0%d_%s"), K, S))); T.IsValid())
                        Pose[T].SetRotation(FQuat(Axis, Angle * (K == 1 ? .66f : .33f)) * Pose[T].GetRotation());
            }
            return true;
        }

        static FQuat Rest(const FBoneContainer& Bones, FCompactPoseBoneIndex I)
        {
            FQuat Q = FQuat::Identity;
            for (; I.IsValid(); I = Bones.GetParentBoneIndex(I)) Q = Bones.GetRefPoseTransform(I).GetRotation() * Q;
            return Q;
        }
    };

    struct FSomebody { const TCHAR* Name; bool bWoman; bool bOld; };
    // Nobody the story still needs: Nina, Jo, Eli and Walter are not among them.
    const FSomebody Crowd[] = {{TEXT("Celeste"), true, false}, {TEXT("Mateo"), false, false}, {TEXT("Grace"), true, true}, {TEXT("Bruce"), false, true}, {TEXT("Kelvin"), false, false},
                               {TEXT("Mikel"), false, false}, {TEXT("Vivian"), true, true}, {TEXT("Sunita"), true, false}, {TEXT("Sook-ja"), true, true}, {TEXT("Tuya"), true, false}};

    UMaterialInterface* TurnedMat(const TCHAR* Name)
    {
        return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Turned/%s.%s"), Name, Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
    }
}

FAnimInstanceProxy* UTurnedAnim::CreateAnimInstanceProxy() { return new FTurnedProxy(this); }
void UTurnedAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FTurnedProxy*>(Proxy); }

bool ACampusZombie::Seen(float Seconds) const
{
    return HostBody ? HostBody->WasRecentlyRendered(Seconds) || (HostFace && HostFace->WasRecentlyRendered(Seconds)) : GetMesh()->WasRecentlyRendered(Seconds);
}

void ACampusZombie::Destroyed()
{
    if (IsValid(Host)) Host->Destroy();
    Host = nullptr;
    Super::Destroyed();
}

void ACampusZombie::Turn(int32 Seed)
{
    if (bTurnTried) return;
    bTurnTried = true;
    static const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("OldInfected"));
    auto* SkinMat = bOld ? nullptr : TurnedMat(TEXT("M_TurnedSkin"));
    auto* EyeMat = bOld ? nullptr : TurnedMat(TEXT("M_TurnedEye"));
    auto* WearMat = bOld ? nullptr : TurnedMat(TEXT("M_TurnedWear"));
    auto* TornMat = bOld ? nullptr : TurnedMat(TEXT("M_TurnedTorn"));
    auto* ShirtMat = bOld ? nullptr : TurnedMat(TEXT("M_TurnedShirt"));
    if (!SkinMat || !EyeMat || !WearMat || !ShirtMat || !GetMesh()->GetSkeletalMeshAsset()) return;

    // Deal the faces out like cards, so a group standing together is a group of different people.
    static TArray<int32> Deck;
    static int32 LastFace = -1;
    FRandomStream R(Seed);
    if (!Deck.Num())
    {
        for (int32 I = 0; I < UE_ARRAY_COUNT(Crowd); ++I) Deck.Insert(I, R.RandRange(0, Deck.Num()));
        if (Deck.Last() == LastFace) Deck.Swap(0, Deck.Num() - 1);
    }
    int32 Pick = Deck.Pop();
    // On the first day they are people we have already met, in the clothes we saw them in.
    static const FSomebody Nina{TEXT("Aera"), true, false};
    const bool bFresh = !Likeness.IsNone();
    if (bFresh) for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Crowd)); ++I) if (Likeness == Crowd[I].Name) Pick = I;
    if (Strain == EStrain::Brute) Pick = R.RandRange(0, 1) ? 5 : 4;          // the two biggest men
    int32 Forced = -1;
    if (FParse::Value(FCommandLine::Get(), TEXT("Face="), Forced)) Pick = FMath::Clamp(Forced, 0, int32(UE_ARRAY_COUNT(Crowd)) - 1);
    LastFace = Pick;
    const FSomebody& Who = Likeness == Nina.Name ? Nina : Crowd[Pick];
    const FString N = Who.Name;
    UClass* Class = LoadClass<AActor>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Build/%s/%s/BP_%s.BP_%s_C"), *N, *N, *N, *N), nullptr, LOAD_Quiet | LOAD_NoWarn);
    if (!Class) return;
    FActorSpawnParameters P;
    P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    P.Owner = this;
    AActor* A = GetWorld()->SpawnActor<AActor>(Class, GetMesh()->GetComponentTransform(), P);
    if (!A) return;
    TInlineComponentArray<USkeletalMeshComponent*> Parts(A);
    for (auto* C : Parts)
    {
        if (C->GetName() == TEXT("Body")) HostBody = C;
        if (C->GetName() == TEXT("Face")) HostFace = C;
    }
    if (!HostBody || !HostBody->GetSkeletalMeshAsset()) { A->Destroy(); HostBody = HostFace = nullptr; return; }
    Host = A;
    bFemale = Who.bWoman;

    // The driver is scaled until its hip joints are as high as this person's; then the feet meet the ground by themselves.
    const float Size = (Strain == EStrain::Brute ? 1.12f : R.FRandRange(.96f, 1.05f));
    const float DriverHip = RestOf(GetMesh()->GetSkeletalMeshAsset(), TEXT("LeftUpLeg")).GetLocation().Z * GetMesh()->GetRelativeScale3D().Z;
    const float Was = GetActorScale3D().Z;
    SetActorScale3D(FVector(Size * TableFor(HostBody->GetSkeletalMeshAsset(), GetMesh()->GetSkeletalMeshAsset())->HipZ / FMath::Max(1.f, DriverHip)));
    AddActorWorldOffset(FVector(0, 0, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() * (GetActorScale3D().Z - Was)));
    if (auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance()))
    {
        auto& M = Node->Motion;                 // the build now comes from the person
        M.Shoulders = M.Hips = M.Arms = M.Legs = M.Torso = M.HeadScale = 1;
        M.Stoop = Who.bOld ? R.FRandRange(6.f, 13.f) : R.FRandRange(0.f, 5.f);
    }
    USceneComponent* Root = A->GetRootComponent();
    Root->SetMobility(EComponentMobility::Movable);
    A->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    Root->SetAbsolute(false, false, true);
    Root->SetRelativeScale3D(FVector(Size));

    // The driver goes on ticking but is never drawn.
    GetMesh()->SetVisibility(false);
    GetMesh()->SetCastShadow(false);
    Skull->AttachToComponent(HostBody, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("head"));
    Skull->SetRelativeLocation(FVector(6, 1, 0));

    // ---- What they have on, what happened to it, and what happened to them.
    const USkeletalMesh* FaceMesh = HostFace ? HostFace->GetSkeletalMeshAsset() : nullptr;
    auto Mark = [&](const TCHAR* Bone, const FVector& Else) { const FVector V = FaceMesh && FaceMesh->GetRefSkeleton().FindBoneIndex(Bone) != INDEX_NONE ? RestOf(FaceMesh, Bone).GetLocation() : Else; return FLinearColor(V.X, V.Y, V.Z, 0); };
    const FLinearColor EyeL = Mark(TEXT("FACIAL_L_Eye"), {3.1, 9.4, 166.7}), EyeR = Mark(TEXT("FACIAL_R_Eye"), {-3.1, 9.4, 166.7});
    FLinearColor Mouth = Mark(TEXT("FACIAL_C_LipUpperSkin"), {0, 12.5, 161.2});
    Mouth.B -= 1.6f;
    const FVector Neck = RestOf(HostBody->GetSkeletalMeshAsset(), TEXT("neck_01")).GetLocation(), ArmL = RestOf(HostBody->GetSkeletalMeshAsset(), TEXT("lowerarm_l")).GetLocation(),
        ArmR = RestOf(HostBody->GetSkeletalMeshAsset(), TEXT("lowerarm_r")).GetLocation(), HandR = RestOf(HostBody->GetSkeletalMeshAsset(), TEXT("hand_r")).GetLocation(),
        HandL = RestOf(HostBody->GetSkeletalMeshAsset(), TEXT("hand_l")).GetLocation(), Thigh = RestOf(HostBody->GetSkeletalMeshAsset(), TEXT("calf_l")).GetLocation();
    const FVector Bites[] = {Neck + FVector(5.5, 3, 1), Neck + FVector(-5.5, 4, 0), FMath::Lerp(ArmL, HandL, .45f) + FVector(1, -2, 2), FMath::Lerp(ArmR, HandR, .5f) + FVector(-1, -2, 2),
                             FVector(15, 5, Neck.Z - 7), FVector(Mouth.R + 5, Mouth.G - 4.5, Mouth.B + 1.5), Thigh + FVector(3, 5, 14)};
    const FVector Torn = Bites[R.RandRange(0, UE_ARRAY_COUNT(Bites) - 1)];
    const float Feed = bCorpse ? 0.f : R.FRand() < .72f ? R.FRandRange(.25f, .95f) : R.FRandRange(0.f, .15f);
    const float Seeded = R.FRandRange(0.f, 40.f), Pallor = bCorpse ? .3f : bFresh ? .4f : R.FRandRange(.62f, 1.f), Veins = bCorpse ? 0.f : R.FRandRange(.45f, 1.f);
    const float Grime = bFresh ? 0.f : R.FRandRange(.3f, .85f), Tear = bFresh ? 0.f : bCorpse ? .15f : FMath::Square(R.FRand()) * .85f;
    // Some have been through worse than the rest: a sleeve gone, a trouser leg in ribbons, holes to the skin.
    static const bool bAllRags = FParse::Param(FCommandLine::Get(), TEXT("Rags"));
    const bool bRags = TornMat && !bCorpse && !bFresh && (R.FRand() < .45f || bAllRags);
    auto Left = [&](float Odds, float Low, float High) { return R.FRand() < Odds ? R.FRandRange(Low, High) : 999.f; };
    const FLinearColor Off(Left(.5f, 24, 52), Left(.45f, 24, 52), Left(.5f, 58, 84), Left(.45f, 58, 84));
    const bool bDark = N == TEXT("Kelvin") || N == TEXT("Mikel"), bBrown = N == TEXT("Sunita") || N == TEXT("Mateo");
    const FLinearColor Bare = bDark ? FLinearColor(.04f, .026f, .018f) : bBrown ? FLinearColor(.095f, .062f, .042f) : FLinearColor(.15f, .115f, .088f);
    if (!bCorpse) Blood = R.FRandRange(.08f, .4f);
    auto Common = [&](UMaterialInstanceDynamic* D)
    {
        D->SetVectorParameterValue(TEXT("Mouth"), Mouth);
        D->SetVectorParameterValue(TEXT("EyeL"), EyeL);
        D->SetVectorParameterValue(TEXT("EyeR"), EyeR);
        D->SetVectorParameterValue(TEXT("Bite"), FLinearColor(Torn.X, Torn.Y, Torn.Z, R.FRandRange(5.f, 8.5f)));
        D->SetScalarParameterValue(TEXT("Seed"), Seeded);
        D->SetScalarParameterValue(TEXT("Feed"), Feed);
        D->SetScalarParameterValue(TEXT("Pallor"), Pallor);
        D->SetScalarParameterValue(TEXT("Veins"), Veins);
        D->SetScalarParameterValue(TEXT("Grime"), Grime);
        D->SetScalarParameterValue(TEXT("Tear"), Tear);
        D->SetScalarParameterValue(TEXT("Hollow"), bCorpse ? .4f : R.FRandRange(.6f, 1.f));
        D->SetScalarParameterValue(TEXT("Blood"), bCorpse ? 1.f : Blood);
        HostLooks.Add(D);
    };
    // People left in what they stood up in: muted, mixed, some of it still bright.
    const FLinearColor Tops[] = {{.035f, .04f, .048f}, {.1f, .095f, .085f}, {.014f, .024f, .05f}, {.085f, .014f, .013f}, {.035f, .048f, .03f}, {.14f, .12f, .09f}, {.17f, .16f, .14f}, {.02f, .048f, .054f}, {.13f, .075f, .026f}, {.055f, .036f, .055f}};
    const FLinearColor Legs[] = {{.014f, .019f, .032f}, {.03f, .042f, .07f}, {.07f, .09f, .125f}, {.013f, .013f, .015f}, {.14f, .105f, .06f}, {.045f, .05f, .055f}};
    const FLinearColor Feet[] = {{.16f, .15f, .13f}, {.02f, .02f, .022f}, {.06f, .035f, .02f}, {.05f, .06f, .09f}};
    const FLinearColor Top = bFresh ? OwnTop : Strain == EStrain::Screamer ? FLinearColor(.3f, .03f, .02f) : Strain == EStrain::Brute ? FLinearColor(.05f, .055f, .065f) : Tops[R.RandRange(0, UE_ARRAY_COUNT(Tops) - 1)];
    const FLinearColor Leg = bFresh ? OwnLegs : Legs[R.RandRange(0, UE_ARRAY_COUNT(Legs) - 1)], Foot = bFresh ? OwnShoes : Feet[R.RandRange(0, UE_ARRAY_COUNT(Feet) - 1)];

    bool bKnit = false;
    USkeletalMeshComponent* Worn = nullptr;
    // Two outfits each: what they wore that first day, and something else from the wardrobe.
    auto Outfit = [&](const TCHAR* Which) { return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/MetaHumans/People/Wear/SKM_%s_Wear%s.SKM_%s_Wear%s"), *N, Which, *N, Which), nullptr, LOAD_Quiet | LOAD_NoWarn); };
    USkeletalMesh* Wear = !bFresh && R.FRand() < .5f ? Outfit(TEXT("B")) : nullptr;
    if (!Wear) Wear = Outfit(TEXT(""));
    const int32 Wardrobe = bFresh ? int32(GetTypeHash(N)) : R.RandRange(0, 1 << 20);
    if (Wear)
    {
        const float Near[] = {1.f, .5f, .22f, .09f};
        for (int32 K = 0; K < Wear->GetLODNum() && K < 4; ++K) Wear->GetLODInfo(K)->ScreenSize = Near[K];
        Worn = NewObject<USkeletalMeshComponent>(A);
        Worn->SetupAttachment(HostBody);
        Worn->SetSkeletalMeshAsset(Wear);
        Worn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Worn->RegisterComponent();
        Worn->SetLeaderPoseComponent(HostBody);
        const TArray<FName> Cuts = Worn->GetMaterialSlotNames();
        for (int32 K = 0; K < Cuts.Num(); ++K)
        {
            const FString Cut = Cuts[K].ToString();
            const bool bTop = Hero::IsTop(Cut), bLegs = Cut == TEXT("Denim") || Cut == TEXT("Chino") || Cut == TEXT("Cargo"), bShoe = !bTop && !bLegs;
            bKnit |= bTop;
            auto* D = Worn->CreateDynamicMaterialInstance(K, bRags && !bShoe ? TornMat : WearMat);
            Common(D);
            const FLinearColor Dye = bTop ? Top : bLegs ? Leg : Cut == TEXT("Canvas") ? Foot : Cut == TEXT("Rubber") ? FLinearColor(.13f, .125f, .11f) : FLinearColor(.1f, .095f, .085f);
            if (!bShoe) Hero::Dress(D, Cut, Dye, Wardrobe, bFresh ? OwnPattern : -1, bFresh ? OwnPrint : -1);
            else
            {
                D->SetScalarParameterValue(TEXT("Kind"), Cut == TEXT("Canvas") ? 2 : Cut == TEXT("Rubber") ? 3 : 4);
                D->SetVectorParameterValue(TEXT("Tint"), Dye);
            }
            D->SetVectorParameterValue(TEXT("Bare"), Bare);
            D->SetVectorParameterValue(TEXT("Off"), Off);
            if (bRags) D->SetScalarParameterValue(TEXT("Tear"), FMath::Max(Tear, .55f));
            if (bShoe || Cut == TEXT("Rubber")) D->SetScalarParameterValue(TEXT("Crease"), 0);
            if (bShoe) { D->SetScalarParameterValue(TEXT("Tear"), 0); D->SetScalarParameterValue(TEXT("Grime"), 1); }
            if (Cut == TEXT("Rubber")) D->SetScalarParameterValue(TEXT("Rough"), .55f);
        }
    }
    auto Take = [](UMaterialInstanceDynamic* D, UMaterialInterface* From)
    {
        const TCHAR* Maps[][2] = {{TEXT("Color"), TEXT("Basecolor Baked VT")}, {TEXT("Normal"), TEXT("Normal Baked VT")}, {TEXT("Masks"), TEXT("SRMF Baked VT")}};
        for (const auto& Map : Maps)
        {
            UTexture* T = nullptr;
            if (From && From->GetTextureParameterValue(FName(Map[1]), T) && T) D->SetTextureParameterValue(FName(Map[0]), T);
        }
    };
    for (auto* C : Parts)
    {
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetBoundsScale(1.5f);
        C->bReceivesDecals = false;
        C->LightingChannels.bChannel1 = true;
        C->MarkRenderStateDirty();
        const TArray<FName> Slots = C->GetMaterialSlotNames();
        for (int32 K = 0; K < Slots.Num(); ++K)
        {
            const FString Slot = Slots[K].ToString();
            if (Slot.StartsWith(TEXT("head_LOD")) || Slot.StartsWith(TEXT("body_")))
            {
                UMaterialInterface* Mine = C->GetMaterial(K);
                auto* D = C->CreateDynamicMaterialInstance(K, SkinMat);
                Take(D, Mine);
                Common(D);
            }
            else if (Slot.StartsWith(TEXT("eyeLeft")) || Slot.StartsWith(TEXT("eyeRight"))) Common(C->CreateDynamicMaterialInstance(K, EyeMat));
            else if (Slot.StartsWith(TEXT("teeth")))
            {
                // Weeks without water: their own teeth, gone brown at the gum.
                auto* D = C->CreateDynamicMaterialInstance(K);
                D->SetScalarParameterValue(TEXT("Plaque Amount"), 1);
                D->SetScalarParameterValue(TEXT("Teeth Basecolor Value"), .36f);
                D->SetScalarParameterValue(TEXT("Gums Basecolor Value"), .3f);
                D->SetVectorParameterValue(TEXT("Teeth Basecolor Multiply"), FLinearColor(.95f, .72f, .48f));
            }
            else if (Slot.EndsWith(TEXT("Shirt")) || Slot.EndsWith(TEXT("Short")))
            {
                const bool bShirt = Slot.EndsWith(TEXT("Shirt"));
                if (Worn && (bKnit || !bShirt)) { for (int32 Lod = 0; Lod < C->GetNumLODs(); ++Lod) C->ShowMaterialSection(K, 0, false, Lod); continue; }
                auto* D = C->CreateDynamicMaterialInstance(K, ShirtMat);
                Common(D);
                D->SetVectorParameterValue(TEXT("Tint"), bShirt ? Top : Leg);
            }
        }
    }
    if (Worn) { Worn->SetBoundsScale(1.5f); Worn->bReceivesDecals = false; Worn->LightingChannels.bChannel1 = true; Worn->MarkRenderStateDirty(); }

    // ---- Motion: after the driver's ragdoll has been worked out, so nothing trails a frame behind.
    HostBody->SetAnimInstanceClass(UTurnedAnim::StaticClass());
    if (auto* Follow = Cast<UTurnedAnim>(HostBody->GetAnimInstance())) Follow->Driver = GetMesh();
    HostBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;   // the head target rides on it, seen or not
    HostBody->SetTickGroup(TG_PostPhysics);
    HostBody->AddTickPrerequisiteComponent(GetMesh());
    if (HostFace)
    {
        HostFace->SetAnimInstanceClass(UFaceAnim::StaticClass());
        if (auto* F = Cast<UFaceAnim>(HostFace->GetAnimInstance()))
        {
            F->Motion.Snarl = bCorpse ? .01f : R.FRandRange(.45f, 1.f);
            F->Motion.Phase = R.FRand();
            F->Motion.Gaze = FVector2f(R.FRandRange(-.15f, .15f), R.FRandRange(-.1f, .25f));
        }
        HostFace->SetTickGroup(TG_PostPhysics);
        HostFace->AddTickPrerequisiteComponent(HostBody);
    }
    // Hair: cards, matted and dull. Strands for a crowd would cost more than the rest of the scene.
    auto* Care = NewObject<UCloseUp>(A);
    Care->Part = ECloseUp::Infected;
    Care->RegisterComponent();
    TInlineComponentArray<UGroomComponent*> Grooms(A);
    for (auto* G : Grooms)
    {
        const TArray<FName> Slots = G->GetMaterialSlotNames();
        for (int32 K = 0; K < Slots.Num(); ++K)
            if (UMaterialInterface* M = G->GetMaterial(K))
                if (auto* D = G->CreateDynamicMaterialInstance(K, M))
                {
                    float Dark = 0;
                    D->GetScalarParameterValue(FName(TEXT("hairMelanin")), Dark);
                    D->SetScalarParameterValue(TEXT("hairMelanin"), FMath::Min(1.f, Dark + .3f));
                    D->SetScalarParameterValue(TEXT("hairRedness"), .06f);
                    D->SetScalarParameterValue(TEXT("OmbreIntensity"), 0);
                    if (!Who.bOld) D->SetScalarParameterValue(TEXT("WhiteAmount"), 0);
                }
    }
}

void ACampusZombie::TickTurned()
{
    if (!Host) return;
    if (HostFace)
        if (auto* F = Cast<UFaceAnim>(HostFace->GetAnimInstance()))
        {
            const bool bDead = !IsAlive();
            F->Motion.Jaw = FMath::FInterpTo(F->Motion.Jaw, bDead ? .35f : .12f + .75f * FMath::Clamp(Jaw, 0.f, 1.f), GetWorld()->GetDeltaSeconds(), bDead ? 3.f : 14.f);
            if (bDead) F->Motion.Snarl = FMath::FInterpTo(F->Motion.Snarl, .02f, GetWorld()->GetDeltaSeconds(), 1.5f);
        }
}

// Where on the resting body did the blow land?
void ACampusZombie::WoundTurned(const FVector& Point, float Size, int32 Slot)
{
    if (!HostBody || !HostBody->GetSkeletalMeshAsset()) return;
    const FName Bone = HostBody->FindClosestBone(Point);
    const FVector Local = HostBody->GetBoneTransform(Bone).InverseTransformPosition(Point);
    // The hit lands on the capsule or the old skin; bring it in to the bone's own surface.
    const FVector At = RestOf(HostBody->GetSkeletalMeshAsset(), Bone).TransformPosition(Local.GetClampedToMaxSize(Bone == TEXT("head") ? 12.f : 15.f));
    const FName Hit(*FString::Printf(TEXT("Hit%d"), Slot));
    for (auto* D : HostLooks)
    {
        D->SetVectorParameterValue(Hit, FLinearColor(At.X, At.Y, At.Z, Size));
        D->SetScalarParameterValue(TEXT("Blood"), Blood);
    }
}
