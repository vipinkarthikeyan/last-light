// Every infected was somebody: men and women of every build and skin tone, students with backpacks,
// commuters in masks and glasses. One scanned body is varied by its pose proxy (build), its material
// (skin, hair, clothes, stubble, veins, wounds) and procedural accessories riding the skeleton.
#include "CampusGame.h"
#include "HeroScene.h"
#include "InfectedAnim.h"
#include "Animation/AnimSequence.h"
#include "ProceduralMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    // Accessories are modelled in the material's rest-pose centimetres (180 cm body, x across,
    // y through the face, z up) and mapped onto the bind pose before being attached to a bone.
    float FrontSign()
    {
        static const float Front = [] { int32 F = -1; FParse::Value(FCommandLine::Get(), TEXT("ZFront="), F); return F < 0 ? -1.f : 1.f; }();
        return Front;
    }
}

void ACampusZombie::Dress(FRandomStream& R)
{
    const float F = FrontSign();
    const float Seed0 = R.FRandRange(0.f, 100.f);
    bFemale = R.FRand() < .48f;
    // Age group: students and young adults, the middle-aged, the elderly.
    const float AgeRoll = R.FRand();
    const int32 AgeGroup = AgeRoll < .4f ? 0 : AgeRoll < .78f ? 1 : 2;
    const bool bGaunt = R.FRand() < .25f;

    // ---- Cadence: nobody walks in step. A crowd spawned together also doesn't rise in unison.
    Cadence = R.FRandRange(.84f, 1.16f);
    Speed *= Cadence;
    GetCharacterMovement()->MaxWalkSpeed = Speed;
    if (auto* Node = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance()))
    {
        Node->Motion.Rate *= Cadence;
        Node->Motion.BlendSeconds = 0;      // appears already in its first pose: a crawler never stands for a frame
        if (!Node->Motion.Loop && Node->Sequence) Node->Motion.Time = R.FRandRange(0.f, Node->Sequence->GetPlayLength() * .45f);
    }

    // ---- Build
    if (auto* Anim = Cast<UInfectedAnim>(GetMesh()->GetAnimInstance()))
    {
        FInfectedMotion& M = Anim->Motion;
        if (bFemale)
        {
            M.Shoulders = R.FRandRange(.82f, .88f);
            M.Hips = R.FRandRange(1.08f, 1.16f);
            M.Arms = R.FRandRange(.78f, .86f);
            M.Legs = R.FRandRange(.88f, .96f);
            M.Torso = R.FRandRange(.84f, .91f);
            M.HeadScale = R.FRandRange(.92f, .96f);
        }
        else
        {
            M.Shoulders = R.FRandRange(.97f, 1.08f);
            M.Hips = R.FRandRange(.97f, 1.02f);
            M.Arms = R.FRandRange(.94f, 1.12f);
            M.Legs = R.FRandRange(.96f, 1.08f);
            M.Torso = R.FRandRange(.94f, 1.16f);
            M.HeadScale = R.FRandRange(.97f, 1.03f);
        }
        if (bGaunt) { M.Torso *= .9f; M.Arms *= .88f; M.Legs *= .92f; }
        if (AgeGroup == 2) { M.Stoop = R.FRandRange(9.f, 18.f); M.Torso *= 1.04f; }
    }
    if (AgeGroup == 2) { Speed *= .82f; GetCharacterMovement()->MaxWalkSpeed = Speed; }
    if (Strain != EStrain::Brute)
        SetActorScale3D(FVector((bFemale ? R.FRandRange(.9f, .96f) : R.FRandRange(.95f, 1.07f)) * (AgeGroup == 2 ? .97f : 1.f)));

    // ---- Material: skin, hair, clothing and the marks of the last six weeks
    const FLinearColor Skins[] = {{1, 1, 1}, {.95f, .88f, .8f}, {.86f, .74f, .64f}, {.72f, .56f, .44f}, {.56f, .41f, .31f}, {.43f, .31f, .23f}, {.92f, .82f, .7f}};
    const FLinearColor Young[] = {{.18f, .14f, .11f}, {.32f, .22f, .14f}, {.06f, .05f, .045f}, {.62f, .5f, .3f}, {.45f, .2f, .09f}, {.25f, .2f, .16f}};
    const FLinearColor Grey[] = {{.42f, .4f, .38f}, {.6f, .58f, .55f}, {.78f, .77f, .74f}};
    // Real dye colours (recoloured by luminance in M_Infected, so whites read white).
    const FLinearColor Jackets[] = {{1, 1, 1}, {1, 1, 1}, {.07f, .08f, .1f}, {.12f, .13f, .16f}, {.05f, .05f, .055f}, {.16f, .17f, .12f}, {.2f, .17f, .13f},
                                   {.17f, .07f, .07f}, {.26f, .25f, .24f}, {.38f, .37f, .35f}, {.09f, .12f, .14f}, {.22f, .2f, .16f}};
    const FLinearColor Trousers[] = {{1, 1, 1}, {1, 1, 1}, {.05f, .05f, .055f}, {.25f, .22f, .17f}, {.18f, .18f, .19f}, {.08f, .09f, .13f}, {.14f, .15f, .1f}};
    const FLinearColor Hair = AgeGroup == 2 ? Grey[R.RandRange(0, 2)]
                            : AgeGroup == 1 && R.FRand() < .35f ? Grey[0] : Young[R.RandRange(0, UE_ARRAY_COUNT(Young) - 1)];
    if (Skin)
    {
        Skin->SetVectorParameterValue(TEXT("Tint"), Skins[R.RandRange(0, UE_ARRAY_COUNT(Skins) - 1)]);
        Skin->SetVectorParameterValue(TEXT("Hair"), Hair);
        if (Strain != EStrain::Screamer && Strain != EStrain::Brute)
            Skin->SetVectorParameterValue(TEXT("Jacket"), Jackets[R.RandRange(0, UE_ARRAY_COUNT(Jackets) - 1)]);
        Skin->SetVectorParameterValue(TEXT("Pants"), Trousers[R.RandRange(0, UE_ARRAY_COUNT(Trousers) - 1)]);
        Skin->SetScalarParameterValue(TEXT("Stubble"), !bFemale && AgeGroup > 0 && R.FRand() < .7f ? R.FRandRange(.35f, .95f)
                                                       : !bFemale && R.FRand() < .3f ? R.FRandRange(.2f, .5f) : 0.f);
        Skin->SetScalarParameterValue(TEXT("Age"), AgeGroup == 2 ? R.FRandRange(.75f, 1.f) : AgeGroup == 1 ? R.FRandRange(.25f, .5f) : 0.f);
        Skin->SetScalarParameterValue(TEXT("Veins"), R.FRandRange(.1f, .8f));
        Skin->SetScalarParameterValue(TEXT("Wound"), R.FRand() < .4f ? R.FRandRange(.7f, 1.f) : 0.f);
        Skin->SetScalarParameterValue(TEXT("Pallor"), R.FRandRange(.35f, .7f));
        Skin->SetScalarParameterValue(TEXT("Grime"), R.FRandRange(.25f, .55f));
    }

    Turn(R.RandHelper(1 << 20));
    if (!FParse::Param(FCommandLine::Get(), TEXT("ZombieAccessories"))) return;
    // ---- Accessories: modelled in rest-pose centimetres, stored in the bone's reference-pose
    // space and snapped to the bone, so they ride the animation exactly.
    auto Wear = [&](Hero::FMeshData& D, FLinearColor Color, float Rough, FName Bone)
    {
        const USkeletalMesh* Asset = GetMesh()->GetSkeletalMeshAsset();
        if (!Asset) return;
        const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
        int32 I = Ref.FindBoneIndex(Bone);
        if (I == INDEX_NONE) return;
        FTransform BoneCS = FTransform::Identity;
        for (; I != INDEX_NONE; I = Ref.GetParentIndex(I)) BoneCS = BoneCS * Ref.GetRefBonePose()[I];
        // The skeleton's reference pose is authored in metres (1/100 of the mesh's units).
        const double Unit = BoneCS.GetLocation().Size() < 10 ? 100.0 : 1.0;
        for (FVector& V : D.V) V = BoneCS.InverseTransformPosition(V / 1.8 / Unit);
        for (FVector& N : D.N) N = BoneCS.InverseTransformVector(N).GetSafeNormal();
        if (auto* C = Hero::Emit(this, D, Hero::Paint(this, Color, 0.f, Rough), false))
        {
            C->SetCastShadow(true);
            C->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale, Bone);
            C->SetLightingChannels(true, true, false);
            if (FParse::Param(FCommandLine::Get(), TEXT("DressLog")))
                UE_LOG(LogTemp, Display, TEXT("Wear %s on %s: boneCS %s, v0 %s -> world %s, socket %s, visible %d bounds %s"), *GetName(), *Bone.ToString(),
                    *BoneCS.GetLocation().ToString(), *D.V[0].ToString(), *C->GetComponentTransform().TransformPosition(D.V[0]).ToString(),
                    *GetMesh()->GetSocketLocation(Bone).ToString(), C->IsVisible() ? 1 : 0, *C->Bounds.BoxExtent.ToString());
        }
    };
    auto Dome = [](Hero::FMeshData& D, FVector O, float Radius, float From, int32 Rings)
    {
        // Upper part of a sphere, from polar angle 0 down to From (radians), both faces.
        const int32 Sides = 20;
        for (int32 K = 0; K < Rings; ++K)
            for (int32 J = 0; J < Sides; ++J)
            {
                auto P = [&](int32 Ring, int32 Seg)
                {
                    const float Th = From * Ring / Rings, Ph = 2 * PI * Seg / Sides;
                    return FVector(FMath::Sin(Th) * FMath::Cos(Ph), FMath::Sin(Th) * FMath::Sin(Ph), FMath::Cos(Th));
                };
                const FVector A = P(K, J), B = P(K + 1, J), C = P(K + 1, J + 1), E = P(K, J + 1);
                D.Quad(D.Vert(O + A * Radius, A), D.Vert(O + B * Radius, B), D.Vert(O + C * Radius, C), D.Vert(O + E * Radius, E));
                D.Quad(D.Vert(O + E * Radius, -E), D.Vert(O + C * Radius, -C), D.Vert(O + B * Radius, -B), D.Vert(O + A * Radius, -A));
            }
    };

    // Long hair: one matted mass hugging the skull and falling behind the shoulders, its surface
    // broken up by noise so it reads as hair, not a helmet. Never across the face.
    if (bFemale && R.FRand() < .9f)
    {
        Hero::FMeshData D;
        const float Length = AgeGroup == 2 ? R.FRandRange(10.f, 16.f) : R.FRandRange(20.f, 36.f);
        const int32 NA = 28, NV = 16;
        const FVector C(0, .8f * -F, 165.5f);          // centre of the skull, a little behind the face
        auto Point = [&](int32 I, int32 J, FVector& N)
        {
            const float A = FMath::DegreesToRadians(-140.f + 280.f * I / NA);   // 0 = straight back
            const float V = float(J) / NV;                                       // 0 crown -> 1 tips
            const FVector Out(FMath::Sin(A), -F * FMath::Cos(A), 0);
            const float Noise = FMath::PerlinNoise2D(FVector2D(I * .45f + Seed0, J * .5f)) * 1.6f;
            FVector P;
            if (V < .35f)
            {
                // Over the skull: from the crown down to ear level.
                const float Th = FMath::Lerp(.15f, 1.75f, V / .35f);
                P = C + (Out * FMath::Sin(Th) + FVector(0, 0, FMath::Cos(Th))) * (12.f + Noise);
                N = (P - C).GetSafeNormal();
            }
            else
            {
                const float T = (V - .35f) / .65f;
                const float R0 = 12.f + Noise + 2.5f * T + (FMath::Abs(A) > 1.4f ? 1.5f : 0.f);
                P = C + Out * R0 + FVector(0, 0, -3.f - Length * T) - FVector(0, 0, 0) + (-F) * FVector(0, 4.f * T * T, 0);
                N = Out;
            }
            return P;
        };
        for (int32 I = 0; I < NA; ++I)
            for (int32 J = 0; J < NV; ++J)
            {
                FVector N0, N1, N2, N3;
                const FVector P0 = Point(I, J, N0), P1 = Point(I + 1, J, N1), P2 = Point(I + 1, J + 1, N2), P3 = Point(I, J + 1, N3);
                D.Quad(D.Vert(P0, N0), D.Vert(P1, N1), D.Vert(P2, N2), D.Vert(P3, N3));
                D.Quad(D.Vert(P3, -N3), D.Vert(P2, -N2), D.Vert(P1, -N1), D.Vert(P0, -N0));
            }
        Wear(D, Hair * .3f, .62f, TEXT("Head"));
    }
    else if (R.FRand() < .22f)
    {
        // Knit beanie.
        Hero::FMeshData D;
        Dome(D, FVector(0, -.4f * F, 165.f), 11.9f, 1.62f, 6);
        D.Tube(FVector(0, -.4f * F, 164.6f), FVector(0, -.4f * F, 168.2f), 12.3f, 12.2f, 20, false);
        const FLinearColor Knit[] = {{.03f, .03f, .035f}, {.12f, .03f, .03f}, {.04f, .05f, .08f}, {.12f, .11f, .1f}, {.08f, .08f, .06f}};
        Wear(D, Knit[R.RandRange(0, 4)], .9f, TEXT("Head"));
    }
    // A face mask from the first weeks, when people still thought it was airborne.
    if (R.FRand() < .2f)
    {
        Hero::FMeshData D;
        const int32 NX = 8, NZ = 5;
        for (int32 Z = 0; Z <= NZ; ++Z)
            for (int32 X = 0; X <= NX; ++X)
            {
                const float Px = -7.2f + 14.4f * X / NX, Pz = 148.6f + 11.f * Z / NZ;
                const float Py = F * (12.6f - .06f * Px * Px - .015f * FMath::Square(Pz - 154.f));
                D.Vert(FVector(Px, Py, Pz), FVector(Px * .1f, F, 0).GetSafeNormal());
                if (X && Z)
                {
                    const int32 I = D.V.Num() - 1;
                    D.Quad(I - NX - 2, I - 1, I, I - NX - 1);
                    D.Quad(I - NX - 1, I, I - 1, I - NX - 2);
                }
            }
        for (int32 S : {-1, 1})
            D.Tube(FVector(S * 7.1f, F * 9.f, 157.f), FVector(S * 8.f, F * 1.f, 162.f), .25f, .25f, 4, false);
        Wear(D, R.FRand() < .6f ? FLinearColor(.16f, .22f, .27f) : FLinearColor(.3f, .3f, .29f), .9f, TEXT("Head"));
    }
    if (R.FRand() < .16f)
    {
        // Glasses.
        Hero::FMeshData D;
        for (int32 S : {-1, 1})
        {
            const FVector C(S * 4.17f, F * 12.9f, 165.4f);
            for (int32 K = 0; K < 12; ++K)
            {
                const float A = 2 * PI * K / 12, B = 2 * PI * (K + 1) / 12;
                D.Tube(C + FVector(FMath::Cos(A) * 2.5f, 0, FMath::Sin(A) * 2.f), C + FVector(FMath::Cos(B) * 2.5f, 0, FMath::Sin(B) * 2.f), .22f, .22f, 4, false);
            }
            D.Tube(FVector(S * 6.7f, F * 12.6f, 165.8f), FVector(S * 7.9f, F * 2.f, 166.3f), .2f, .2f, 4, false);
        }
        D.Tube(FVector(-1.7f, F * 13.1f, 165.8f), FVector(1.7f, F * 13.1f, 165.8f), .2f, .2f, 4, false);
        Wear(D, FLinearColor(.02f, .02f, .02f), .3f, TEXT("Head"));
    }
    // Students: a backpack still on.
    if (R.FRand() < (AgeGroup == 0 ? .55f : .12f) && Kind != EZombieKind::Crawler)
    {
        Hero::FMeshData D;
        const float Back = -F;
        D.Box(FVector(0, Back * 16.f, 127.f), FVector(14.f, 6.5f, 18.f));
        D.Box(FVector(0, Back * 16.5f, 146.f), FVector(12.5f, 5.5f, 2.5f));
        D.Box(FVector(0, Back * 22.8f, 121.f), FVector(10.f, 2.2f, 9.f));          // front pocket
        for (int32 S : {-1, 1})
        {
            D.Tube(FVector(S * 8.f, Back * 10.f, 145.f), FVector(S * 9.5f, 0, 151.f), 1.1f, 1.1f, 5, false);
            D.Tube(FVector(S * 9.5f, 0, 151.f), FVector(S * 10.f, -Back * 9.5f, 143.f), 1.1f, 1.1f, 5, false);
            D.Tube(FVector(S * 10.f, -Back * 9.5f, 143.f), FVector(S * 10.5f, -Back * 8.f, 122.f), 1.1f, 1.1f, 5, false);
        }
        const FLinearColor Packs[] = {{.025f, .025f, .03f}, {.07f, .02f, .02f}, {.02f, .03f, .06f}, {.1f, .09f, .07f}, {.04f, .05f, .035f}};
        Wear(D, Packs[R.RandRange(0, 4)], .8f, TEXT("Spine2"));
    }
}
