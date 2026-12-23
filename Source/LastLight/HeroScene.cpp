#include "HeroScene.h"
#include "Engine/Texture2D.h"
#include "UObject/UObjectIterator.h"
#include "Bake.h"
#include "MaterialDomain.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Fire.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/SpotLight.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Hero
{
// ------------------------------------------------------------------ assets
UMaterialInterface* Mat(const TCHAR* Name)
{
    return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Environment/Hero/%s.%s"), Name, Name));
}

UStaticMesh* Prop(const TCHAR* Name)
{
    return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Props/%s/SM_%s.SM_%s"), Name, Name, Name));
}

UMaterialInstanceDynamic* Paint(UObject* Outer, FLinearColor Color, float Metallic, float Roughness)
{
    auto* M = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Paint")), Outer);
    if (M)
    {
        M->SetVectorParameterValue(TEXT("Color"), Color);
        M->SetScalarParameterValue(TEXT("Metallic"), Metallic);
        M->SetScalarParameterValue(TEXT("Roughness"), Roughness);
    }
    return M;
}

// ------------------------------------------------------------------ mesh building
int32 FMeshData::Vert(const FVector& P, const FVector& Normal, const FLinearColor& Color)
{
    N.Add(Normal);
    C.Add(Color);
    return V.Add(P);
}

void FMeshData::Quad(int32 A, int32 B, int32 Cc, int32 D)
{
    I.Append({A, B, Cc, A, Cc, D});
}

void FMeshData::Box(const FVector& Ctr, const FVector& H, const FLinearColor& Col)
{
    const FVector Axes[3] = {FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector};
    for (int32 A = 0; A < 3; ++A)
        for (int32 S : {-1, 1})
        {
            const FVector Nn = Axes[A] * S, U = Axes[(A + 1) % 3], W = Axes[(A + 2) % 3];
            const FVector F = Ctr + Nn * H[A];
            const double Hu = H[(A + 1) % 3], Hw = H[(A + 2) % 3];
            Quad(Vert(F - U * Hu - W * Hw, Nn, Col), Vert(F + U * Hu - W * Hw, Nn, Col),
                 Vert(F + U * Hu + W * Hw, Nn, Col), Vert(F - U * Hu + W * Hw, Nn, Col));
        }
}

namespace
{
// Per-edge outward normals of a 2D outline with soft shading across shallow angles (< ~35 degrees).
void EdgeNormals(TArrayView<const FVector2D> P, bool bClosed, TArray<FVector2D>& Out0, TArray<FVector2D>& Out1,
                 TArray<int32>& Edges)
{
    const int32 Num = P.Num(), Count = bClosed ? Num : Num - 1;
    TArray<FVector2D> E;
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector2D D = P[(I + 1) % Num] - P[I];
        if (D.Size() < 1e-3) continue;
        const FVector2D Dn = D.GetSafeNormal();
        E.Add(FVector2D(-Dn.Y, Dn.X));
        Edges.Add(I);
    }
    for (int32 K = 0; K < Edges.Num(); ++K)
    {
        const bool bHasPrev = bClosed || K > 0, bHasNext = bClosed || K < Edges.Num() - 1;
        const FVector2D& Prev = E[(K + E.Num() - 1) % E.Num()];
        const FVector2D& Next = E[(K + 1) % E.Num()];
        Out0.Add(bHasPrev && FVector2D::DotProduct(Prev, E[K]) > .82 ? (Prev + E[K]).GetSafeNormal() : E[K]);
        Out1.Add(bHasNext && FVector2D::DotProduct(Next, E[K]) > .82 ? (Next + E[K]).GetSafeNormal() : E[K]);
    }
}
}

void FMeshData::Lathe(const FVector& O, TArrayView<const FVector2D> P, int32 Sides)
{
    // Profile (r, z) bottom->top: outward normal of an upward edge (dr, dz) is (dz, -dr).
    TArray<FVector2D> Flip;
    for (const FVector2D& Q : P) Flip.Add(FVector2D(Q.X, -Q.Y));   // reuse (-dy, dx) rule with z mirrored
    TArray<FVector2D> N0, N1;
    TArray<int32> Edges;
    EdgeNormals(Flip, false, N0, N1, Edges);
    for (int32 K = 0; K < Edges.Num(); ++K)
    {
        const int32 S = Edges[K];
        const FVector2D A = P[S], B = P[S + 1];
        const FVector2D Na(N0[K].X, -N0[K].Y), Nb(N1[K].X, -N1[K].Y);
        const int32 Base = V.Num();
        for (int32 J = 0; J <= Sides; ++J)
        {
            const double Ang = 2 * PI * J / Sides;
            const FVector R(FMath::Cos(Ang), FMath::Sin(Ang), 0);
            Vert(O + R * A.X + FVector(0, 0, A.Y), (R * Na.X + FVector::UpVector * Na.Y).GetSafeNormal());
            Vert(O + R * B.X + FVector(0, 0, B.Y), (R * Nb.X + FVector::UpVector * Nb.Y).GetSafeNormal());
        }
        for (int32 J = 0; J < Sides; ++J)
            Quad(Base + 2 * J, Base + 2 * J + 1, Base + 2 * J + 3, Base + 2 * J + 2);
    }
}

void FMeshData::Tube(const FVector& A, const FVector& B, float RA, float RB, int32 Sides, bool bCaps)
{
    const FVector Axis = (B - A).GetSafeNormal();
    FVector U, W;
    Axis.FindBestAxisVectors(U, W);
    const int32 Base = V.Num();
    for (int32 J = 0; J < Sides; ++J)
    {
        const double Ang = 2 * PI * J / Sides;
        const FVector R = U * FMath::Cos(Ang) + W * FMath::Sin(Ang);
        Vert(A + R * RA, R);
        Vert(B + R * RB, R);
    }
    for (int32 J = 0; J < Sides; ++J)
    {
        const int32 K = (J + 1) % Sides;
        Quad(Base + 2 * J, Base + 2 * J + 1, Base + 2 * K + 1, Base + 2 * K);
    }
    if (!bCaps) return;
    for (int32 End = 0; End < 2; ++End)
    {
        const FVector Ctr = End ? B : A, Nn = End ? Axis : -Axis;
        const float Rad = End ? RB : RA;
        const int32 Hub = Vert(Ctr, Nn), First = V.Num();
        for (int32 J = 0; J < Sides; ++J)
        {
            const double Ang = 2 * PI * J / Sides;
            Vert(Ctr + (U * FMath::Cos(Ang) + W * FMath::Sin(Ang)) * Rad, Nn);
        }
        for (int32 J = 0; J < Sides; ++J)
            I.Append({Hub, First + J, First + (J + 1) % Sides});
    }
}

void FMeshData::ExtrudeFront(TArrayView<const FVector2D> F, double BackX, double Y0, double Y1)
{
    TArray<FVector2D> L(F.GetData(), F.Num());
    L.Add(FVector2D(BackX, F.Last().Y));
    L.Add(FVector2D(BackX, F[0].Y));
    // Front is traversed bottom->top facing -X, then across the top, down the back and along the bottom:
    // for that loop the outward normal of edge (dx, dz) is (-dz, dx), which EdgeNormals computes directly.
    TArray<FVector2D> N0, N1;
    TArray<int32> Edges;
    EdgeNormals(L, true, N0, N1, Edges);
    for (int32 K = 0; K < Edges.Num(); ++K)
    {
        const FVector2D A = L[Edges[K]], B = L[(Edges[K] + 1) % L.Num()];
        const FVector Na(N0[K].X, 0, N0[K].Y), Nb(N1[K].X, 0, N1[K].Y);
        Quad(Vert(FVector(A.X, Y0, A.Y), Na), Vert(FVector(A.X, Y1, A.Y), Na),
             Vert(FVector(B.X, Y1, B.Y), Nb), Vert(FVector(B.X, Y0, B.Y), Nb));
    }
    for (int32 End = 0; End < 2; ++End)
    {
        const double Y = End ? Y1 : Y0;
        const FVector Nn(0, End ? 1 : -1, 0);
        for (int32 K = 0; K + 1 < F.Num(); ++K)
            Quad(Vert(FVector(F[K].X, Y, F[K].Y), Nn), Vert(FVector(F[K + 1].X, Y, F[K + 1].Y), Nn),
                 Vert(FVector(BackX, Y, F[K + 1].Y), Nn), Vert(FVector(BackX, Y, F[K].Y), Nn));
    }
}

AActor* NewActor(UWorld* W, const FVector& At)
{
    AActor* A = W->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(A, TEXT("Root"));
    Root->SetMobility(EComponentMobility::Movable);
    A->SetRootComponent(Root);
    Root->RegisterComponent();
    Root->SetWorldLocation(At);
    return A;
}

UMeshComponent* Emit(AActor* Owner, FMeshData& D, UMaterialInterface* M, bool bCollision)
{
    // Unreal treats Cross(C - A, B - A) as the visible side; orient every triangle to its vertex normals.
    for (int32 T = 0; T + 2 < D.I.Num(); T += 3)
    {
        const FVector &A = D.V[D.I[T]], &B = D.V[D.I[T + 1]], &Cc = D.V[D.I[T + 2]];
        const FVector Ref = D.N[D.I[T]] + D.N[D.I[T + 1]] + D.N[D.I[T + 2]];
        if (FVector::DotProduct(FVector::CrossProduct(Cc - A, B - A), Ref) < 0)
            Swap(D.I[T + 1], D.I[T + 2]);
    }
    // The scenery is drawn from its Nanite bake when there is one (Bake.cpp). Water moves its vertices, and
    // what characters wear is made up as they spawn, so both stay procedural.
    const bool bBakes = D.I.Num() >= 36 && M && !M->GetPathName().Contains(TEXT("M_Charles")) && !Owner->IsA<APawn>() && !IsTranslucentBlendMode(M->GetBlendMode());
    if (bBakes)
    {
        const FString Key = Bake::Key(D, bCollision);
        if (Bake::Dumping()) Bake::Dump(Key, D, bCollision);
        else if (UStaticMesh* Baked = Bake::Find(Key, D, bCollision))
        {
            auto* S = NewObject<UStaticMeshComponent>(Owner);
            S->SetMobility(EComponentMobility::Movable);
            if (Owner->GetRootComponent()) S->SetupAttachment(Owner->GetRootComponent());
            else Owner->SetRootComponent(S);
            S->SetStaticMesh(Baked);
            S->SetMaterial(0, M);
            if (bCollision) S->SetCollisionProfileName(TEXT("BlockAll"));
            else S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            S->RegisterComponent();
            return S;
        }
    }
    auto* P = NewObject<UProceduralMeshComponent>(Owner);
    P->SetMobility(EComponentMobility::Movable);
    if (Owner->GetRootComponent()) P->SetupAttachment(Owner->GetRootComponent());
    else Owner->SetRootComponent(P);
    P->bUseComplexAsSimpleCollision = true;
    P->RegisterComponent();
    TArray<FVector2D> UV;
    UV.SetNumZeroed(D.V.Num());
    P->CreateMeshSection_LinearColor(0, D.V, D.I, D.N, UV, D.C, {}, bCollision);
    P->SetMaterial(0, M);
    P->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    return P;
}

UBoxComponent* SpawnProp(UWorld* W, UStaticMesh* Mesh, const FTransform& T, bool bPhysics)
{
    if (!Mesh) return nullptr;
    const FBoxSphereBounds B = Mesh->GetBounds();
    AActor* A = W->SpawnActor<AActor>();
    auto* Box = NewObject<UBoxComponent>(A, TEXT("Body"));
    Box->SetMobility(EComponentMobility::Movable);
    Box->SetBoxExtent(B.BoxExtent);
    A->SetRootComponent(Box);
    Box->RegisterComponent();
    Box->SetWorldTransform(FTransform(T.GetRotation(), T.TransformPosition(B.Origin), T.GetScale3D()));
    auto* SM = NewObject<UStaticMeshComponent>(A, TEXT("Visual"));
    SM->SetMobility(EComponentMobility::Movable);
    SM->SetStaticMesh(Mesh);
    SM->SetupAttachment(Box);
    SM->SetRelativeLocation(-B.Origin);
    SM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SM->RegisterComponent();
    Box->SetCollisionProfileName(bPhysics ? TEXT("PhysicsActor") : TEXT("BlockAll"));
    if (bPhysics) Box->SetSimulatePhysics(true);
    return Box;
}

// ------------------------------------------------------------------ lighting
void Atmosphere(UWorld* W)
{
    // Late-fall sunrise, raking gold light
    // across the court through the trees and morning mist.
    auto* SunActor = W->SpawnActor<ADirectionalLight>(FVector(0, 0, 3000), FRotator(-14.f, -38.f, 0));
    auto* Sun = CastChecked<UDirectionalLightComponent>(SunActor->GetLightComponent());
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetAtmosphereSunLight(true);
    Sun->SetForwardShadingPriority(1);     // the weather hands this to the moon after dark
    Sun->SetIntensity(11.f);
    Sun->SetLightColor(FLinearColor(1.f, .97f, .93f));
    Sun->SetLightSourceAngle(1.15f);
    Sun->SetVolumetricScatteringIntensity(1.4f);


    if (auto* MoonActor = W->SpawnActor<ADirectionalLight>(FVector(0, 0, 3000), FRotator(-34.f, 140.f, 0)))
    {
        auto* Moon = CastChecked<UDirectionalLightComponent>(MoonActor->GetLightComponent());
        Moon->SetMobility(EComponentMobility::Movable);
        Moon->SetAtmosphereSunLight(false);
        Moon->SetIntensity(0.f);   // daylight: kept for a night variant
        Moon->SetLightColor(FLinearColor(.62f, .72f, 1.f));
        Moon->SetLightSourceAngle(.3f);
        Moon->SetVolumetricScatteringIntensity(.6f);
    }
    W->SpawnActor<ASkyAtmosphere>();

    if (auto* CloudActor = W->SpawnActor<AVolumetricCloud>())
        if (auto* Cloud = CloudActor->FindComponentByClass<UVolumetricCloudComponent>())
        {
            Cloud->SetMaterial(LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")));
            Cloud->SetLayerBottomAltitude(2.2f);
            Cloud->SetLayerHeight(4.5f);
        }

    auto* SkyActor = W->SpawnActor<ASkyLight>();
    auto* Sky = SkyActor->GetLightComponent();
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SetRealTimeCapture(true);
    Sky->SetIntensity(1.1f);
    Sky->RecaptureSky();

    auto* FogActor = W->SpawnActor<AExponentialHeightFog>();
    auto* Fog = FogActor->GetComponent();
    Fog->SetFogDensity(.012f);   // morning mist over the court and river
    Fog->SetFogHeightFalloff(.2f);
    Fog->SetFogInscatteringColor(FLinearColor(.06f, .075f, .1f));
    Fog->SetVolumetricFog(true);
    Fog->SetVolumetricFogScatteringDistribution(.72f);   // strong forward scatter: sun shafts
    Fog->SetVolumetricFogExtinctionScale(.55f);

    auto* PostActor = W->SpawnActor<APostProcessVolume>();
    PostActor->bUnbound = true;
    FPostProcessSettings& S = PostActor->Settings;
    S.bOverride_AutoExposureMethod = true;      S.AutoExposureMethod = AEM_Histogram;
    // Exposure is held in a narrow dusk band so the camera never "brightens twilight into day";
    // the sky stays cobalt and artificial light reads as light.
    S.bOverride_AutoExposureBias = true;        S.AutoExposureBias = .5f;
    S.bOverride_AutoExposureMinBrightness = true; S.AutoExposureMinBrightness = 4.f;
    S.bOverride_AutoExposureMaxBrightness = true; S.AutoExposureMaxBrightness = 13.f;
    S.bOverride_AutoExposureSpeedUp = true;     S.AutoExposureSpeedUp = 6.f;
    S.bOverride_AutoExposureSpeedDown = true;   S.AutoExposureSpeedDown = 4.f;
    S.bOverride_BloomIntensity = true;          S.BloomIntensity = .45f;
    S.bOverride_VignetteIntensity = true;       S.VignetteIntensity = .22f;
    S.bOverride_FilmGrainIntensity = true;      S.FilmGrainIntensity = .06f;
    S.bOverride_ColorSaturation = true;         S.ColorSaturation = FVector4(.97f, .97f, 1.f, .96f);
    S.bOverride_ColorContrast = true;           S.ColorContrast = FVector4(1.f, 1.f, 1.f, .98f);
    S.bOverride_LocalExposureShadowContrastScale = true; S.LocalExposureShadowContrastScale = .72f;
    S.bOverride_LocalExposureHighlightContrastScale = true; S.LocalExposureHighlightContrastScale = .81f;
    // Film quality for the trailer renders; the standard tier keeps play smooth.
    const float Lumen = FParse::Param(FCommandLine::Get(), TEXT("Trailer")) || FParse::Param(FCommandLine::Get(), TEXT("FilmLumen")) ? 2.f : 1.f;
    S.bOverride_LumenFinalGatherQuality = true; S.LumenFinalGatherQuality = Lumen;
    S.bOverride_LumenReflectionQuality = true;  S.LumenReflectionQuality = Lumen;
    S.bOverride_LumenSceneDetail = true;        S.LumenSceneDetail = Lumen;
    S.bOverride_LumenSceneLightingQuality = true; S.LumenSceneLightingQuality = Lumen;
}

bool bDayOne = false;

// ------------------------------------------------------------------ court terrain
void Ground(UWorld* W)
{
    const double X0 = -13150, X1 = 2960, Y0 = -5600, Y1 = 5600, Step = 50;
    const int32 NX = int32((X1 - X0) / Step) + 1, NY = int32((Y1 - Y0) / Step) + 1;
    auto Noise = [](double X, double Y) { return (double)FMath::PerlinNoise2D(FVector2D(X, Y)); };
    TArray<double> H;
    TArray<FLinearColor> Cover;
    H.SetNumUninitialized(NX * NY);
    Cover.SetNumUninitialized(NX * NY);
    for (int32 IX = 0; IX < NX; ++IX)
        for (int32 IY = 0; IY < NY; ++IY)
        {
            const double X = X0 + IX * Step, Y = Y0 + IY * Step;
            double Lawn = -9 + 3.5 * Noise(X / 1100, Y / 1100) + 1.6 * Noise(X / 330 + 7.3, Y / 330 - 2.1)
                + .5 * Noise(X / 90, Y / 90);
            double Path = 0, Bank = 0;
            for (int32 Side : {-1, 1})
            {
                // Edges of the worn walks between the trees.
                const double Edge = 160 + 22 * Noise(X / 260, Side * 3.1);
                const double D = FMath::Abs(Y - Side * 1680.0);
                Path = FMath::Max(Path, 1 - FMath::SmoothStep(Edge - 10, Edge + 14, D));
                Bank += 3 * FMath::Exp(-FMath::Square((D - Edge - 50) / 42)) * (.7 + .3 * Noise(X / 400, Side));
            }
            Path = FMath::Max(Path, FMath::SmoothStep(1380.0, 1460.0, X + 30 * Noise(Y / 300, 1.7)));   // forecourt
            Path = FMath::Max(Path, 1 - FMath::SmoothStep(-12720.0, -12640.0, X));                     // south walk
            // A trodden line of footprints across the lawn toward the Dome.
            double Trail = 0;
            if (X > -4700 && X < 1400)
            {
                const double TY = 130 * FMath::Sin(X / 1650) + 45 * FMath::Sin(X / 530);
                Trail = (1 - FMath::SmoothStep(53.0, 157.0, FMath::Abs(Y - TY))) * FMath::SmoothStep(-4700.0, -4350.0, X)
                    * (.75 + .25 * Noise(X / 45, Y / 45));
            }
            const double Paved = -11.5 + .4 * Noise(X / 120, Y / 120);
            double Z = FMath::Lerp(Lawn + Bank, Paved, Path) - 6 * Trail * (1 - Path);
            H[IX * NY + IY] = Z;
            const double Drift = .28 + .5*Noise(X/715,Y/640) + .22*Noise(X/183,Y/158)
                + .31*FMath::Exp(-FMath::Square((FMath::Abs(Y)-1730)/610));
            Cover[IX * NY + IY] = bDayOne ? FLinearColor(1-Path, .1, .12, 1) : FLinearColor(1-Path, FMath::Max(Trail,.2+.33*Noise(X/413,Y/344)),
                                                FMath::Clamp(Drift,0.,1.),1);
        }
    FMeshData M;
    M.V.Reserve(NX * NY);
    for (int32 IX = 0; IX < NX; ++IX)
        for (int32 IY = 0; IY < NY; ++IY)
        {
            const auto At = [&](int32 A, int32 B) { return H[FMath::Clamp(A, 0, NX - 1) * NY + FMath::Clamp(B, 0, NY - 1)]; };
            const FVector Nn = FVector((At(IX - 1, IY) - At(IX + 1, IY)) / (2 * Step),
                                       (At(IX, IY - 1) - At(IX, IY + 1)) / (2 * Step), 1).GetSafeNormal();
            M.Vert(FVector(X0 + IX * Step, Y0 + IY * Step, H[IX * NY + IY]), Nn,
                   Cover[IX * NY + IY]);
        }
    for (int32 IX = 0; IX + 1 < NX; ++IX)
        for (int32 IY = 0; IY + 1 < NY; ++IY)
        {
            const int32 A = IX * NY + IY;
            M.Quad(A, A + NY, A + NY + 1, A + 1);
        }
    AActor* Court=NewActor(W);
    Court->Tags.Add("WeatherSurface");
    auto* Surface=Emit(Court, M, Mat(TEXT("M_CourtGround")), true);
    Surface->ComponentTags.Add("WetRoad");
    Surface->SetTextureForceResidentFlag(true);
    if (bDayOne)
        if (auto* Lawn = Surface->CreateDynamicMaterialInstance(0)) Lawn->SetScalarParameterValue(TEXT("Lush"), 1);
}

// ------------------------------------------------------------------ trees
namespace
{
struct FTreeBuilder
{
    FMeshData& M;
    FRandomStream& R;
    TArray<FVector>* Twigs = nullptr;      // where a spray of leaves hangs, if the tree is in leaf

    void Branch(const FVector& Start, const FVector& Dir, float Len, float Rad, int32 Depth, bool bTrunk)
    {
        const int32 Sides = Depth >= 6 ? 12 : Depth >= 5 ? 9 : Depth >= 4 ? 7 : Depth >= 2 ? 5 : 3;
        const int32 Segs = Depth >= 5 ? 6 : Depth >= 3 ? 4 : 2;
        const float TipRad = Rad * (Depth == 0 ? .35f : .62f);
        TArray<FVector> Pts{Start};
        FVector D = Dir.GetSafeNormal(), P = Start;
        for (int32 S = 1; S <= Segs; ++S)
        {
            D = (D + R.GetUnitVector() * (bTrunk ? .06f : .2f) + FVector(0, 0, Depth > 2 ? .04f : -.05f)).GetSafeNormal();
            P += D * Len / Segs;
            Pts.Add(P);
        }
        FVector Ref = FVector::CrossProduct(Pts[1] - Pts[0], FVector(.37, .21, .9)).GetSafeNormal();
        if (Ref.IsNearlyZero()) Ref = FVector::XAxisVector;
        int32 Prev = INDEX_NONE;
        for (int32 K = 0; K < Pts.Num(); ++K)
        {
            const FVector T = (Pts[FMath::Min(K + 1, Segs)] - Pts[FMath::Max(K - 1, 0)]).GetSafeNormal();
            Ref = (Ref - T * FVector::DotProduct(Ref, T)).GetSafeNormal();
            const FVector Bi = FVector::CrossProduct(T, Ref);
            float Radius = FMath::Lerp(Rad, TipRad, float(K) / Segs);
            if (bTrunk && K == 0) Radius *= 1.45f;   // root flare
            const int32 First = M.V.Num();
            for (int32 J = 0; J < Sides; ++J)
            {
                const double A = 2 * PI * J / Sides;
                const FVector Nn = Ref * FMath::Cos(A) + Bi * FMath::Sin(A);
                M.Vert(Pts[K] + Nn * Radius, Nn);
            }
            if (Prev != INDEX_NONE)
                for (int32 J = 0; J < Sides; ++J)
                    M.Quad(Prev + J, Prev + (J + 1) % Sides, First + (J + 1) % Sides, First + J);
            Prev = First;
        }
        if (Twigs && Depth <= 2)
            for (int32 K = 1; K < Pts.Num(); ++K) Twigs->Add(Pts[K]);
        if (Depth == 0) return;
        const int32 Kids = Depth >= 5 ? R.RandRange(3, 4) : R.RandRange(2, 3);
        for (int32 Kid = 0; Kid < Kids; ++Kid)
        {
            const float T = Kid == 0 ? 1.f : R.FRandRange(bTrunk ? .78f : .42f, .93f);
            const float F = T * Segs;
            const int32 Seg = FMath::Min(int32(F), Segs - 1);
            const FVector At = FMath::Lerp(Pts[Seg], Pts[Seg + 1], F - Seg);
            const FVector Axis = (Pts[Seg + 1] - Pts[Seg]).GetSafeNormal();
            FVector Side = R.GetUnitVector();
            Side = (Side - Axis * FVector::DotProduct(Side, Axis)).GetSafeNormal();
            const float Angle = FMath::DegreesToRadians(Kid == 0 ? R.FRandRange(4.f, 16.f) : R.FRandRange(26.f, 52.f));
            FVector NewDir = Axis * FMath::Cos(Angle) + Side * FMath::Sin(Angle);
            NewDir.Z += Depth >= 4 ? .14f : .04f;
            const float RadAt = FMath::Lerp(Rad, TipRad, T);
            const float NewRad = Kid == 0 ? RadAt * .82f : RadAt * R.FRandRange(.5f, .7f);
            const float NewLen = Len * (Kid == 0 ? .8f : R.FRandRange(.62f, .8f));
            Branch(At - Axis * NewRad * .5f, NewDir.GetSafeNormal(), NewLen, FMath::Max(NewRad, .45f), Depth - 1, false);
        }
    }
};
}

namespace
{
// October: every twig carries sprays of scanned maple leaves, each tree turning in its own colour.
void Leaf(UWorld* W, AActor* Tree, const TArray<FVector>& Twigs, const FVector& Site)
{
    FRandomStream R(int32(Site.X * 7 + Site.Y * 13));
    const TCHAR* Dir = TEXT("/Game/Megascans/Derived/Maple");
    auto* Base = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/M_MapleLeaf.M_MapleLeaf"), Dir), nullptr, LOAD_Quiet | LOAD_NoWarn);
    if (!Base) return;
    // gold, orange, scarlet, and one still half green
    const FLinearColor Turn[][2] = {{{1.75f, 1.35f, .6f}, {1.7f, 1.05f, .4f}}, {{1.8f, .95f, .4f}, {1.7f, .62f, .3f}},
                                    {{1.65f, .5f, .32f}, {1.45f, .3f, .25f}}, {{1.6f, 1.3f, .55f}, {1.f, 1.25f, .5f}}};
    const auto& T = Turn[R.RandRange(0, 3)];
    auto* M = UMaterialInstanceDynamic::Create(Base, Tree);
    M->SetVectorParameterValue(TEXT("TintA"), T[0]);
    M->SetVectorParameterValue(TEXT("TintB"), T[1]);
    M->SetScalarParameterValue(TEXT("Translucency"), 1.7f);
    TArray<FTransform> Sprays[3];
    for (const FVector& P : Twigs)
        if (P.Z > 330) Sprays[R.RandRange(0, 2)].Emplace(FRotator(R.FRandRange(-18, 18), R.FRandRange(0, 360), R.FRandRange(-18, 18)),
            P + R.GetUnitVector() * R.FRandRange(0, 18), FVector(R.FRandRange(.85f, 1.35f)));
    const TCHAR* Kind[] = {TEXT("A"), TEXT("B"), TEXT("C")};
    for (int32 K = 0; K < 3; ++K)
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s/SM_MapleSprig_%s.SM_MapleSprig_%s"), Dir, Kind[K], Kind[K]), nullptr, LOAD_Quiet | LOAD_NoWarn);
        if (!Mesh || Sprays[K].IsEmpty()) continue;
        auto* I = NewObject<UInstancedStaticMeshComponent>(Tree);
        I->SetMobility(EComponentMobility::Movable);
        I->SetupAttachment(Tree->GetRootComponent());
        I->SetStaticMesh(Mesh);
        I->SetMaterial(0, M);
        I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        I->RegisterComponent();
        I->AddInstances(Sprays[K], false, false);
    }
    UE_LOG(LogTemp, Verbose, TEXT("Tree in leaf: %d sprays"), Twigs.Num());
}

void GrowTree(UWorld* W, const FVector& Site, FRandomStream& Rand, int32 Depth, float Scale, UMaterialInterface* Bark)
{
    AActor* Tree = NewActor(W, Site);
    FMeshData M;
    TArray<FVector> Twigs;
    FTreeBuilder Builder{M, Rand, bDayOne ? &Twigs : nullptr};
    const float Girth = Rand.FRandRange(22.f, 31.f) * Scale;
    Builder.Branch(FVector(0, 0, -15), FVector(Rand.FRandRange(-.05f, .05f), Rand.FRandRange(-.05f, .05f), 1),
                   Rand.FRandRange(430.f, 520.f) * Scale, Girth, Depth, true);
    Emit(Tree, M, Bark, false);
    if (Twigs.Num()) Leaf(W, Tree, Twigs, Site);
    auto* Trunk = NewObject<UCapsuleComponent>(Tree);
    Trunk->SetMobility(EComponentMobility::Movable);
    Trunk->SetupAttachment(Tree->GetRootComponent());
    Trunk->InitCapsuleSize(Girth, 260);
    Trunk->SetRelativeLocation(FVector(0, 0, 250));
    Trunk->SetCollisionProfileName(TEXT("BlockAll"));
    Trunk->RegisterComponent();
}
}

void Trees(UWorld* W)
{
    UMaterialInterface* Bark = Mat(TEXT("MI_Bark"));
    FRandomStream Rand(1142);
    TArray<FVector> Planted;
    for (int32 Side : {-1, 1})
        for (int32 Row = 0; Row < 9; ++Row)
        {
            const double X = -10800 + Row * 1450;
            Planted.Add(FVector(X + Rand.FRandRange(-90, 90), Side * (2050 + Rand.FRandRange(-90, 90)), -10));
            if (X + 725 < 1100)
                Planted.Add(FVector(X + 725 + Rand.FRandRange(-90, 90), Side * (1250 + Rand.FRandRange(-60, 60)), -10));
        }
    for (const FVector& Site : Planted)
        GrowTree(W, Site, Rand, 7, 1.3f, Bark);   // ~20 m canopies, taller than the wings, as in the references
}

// ------------------------------------------------------------------ architectural floodlighting
void Floodlights(UWorld* W)
{
    auto Flood = [&](const FVector& From, const FVector& Target, float Intensity, float Radius, float Cone)
    {
        auto* Spot = W->SpawnActor<ASpotLight>(From, (Target - From).Rotation());
        auto* L = CastChecked<USpotLightComponent>(Spot->GetLightComponent());
        L->SetMobility(EComponentMobility::Movable);
        L->SetLightColor(FLinearColor(1.f, .72f, .42f));      // ~2900 K sodium-gold
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(Intensity);
        L->SetAttenuationRadius(Radius);
        L->SetOuterConeAngle(Cone);
        L->SetInnerConeAngle(Cone * .55f);
        L->SetCastShadows(false);
        L->SetVolumetricScatteringIntensity(.25f);
    };
    // The Great Dome, lit from the attic roof on four sides.
    for (int32 K = 0; K < 4; ++K)
    {
        const double A = PI / 4 + K * PI / 2;
        Flood(FVector(6500 + FMath::Cos(A) * 2600, FMath::Sin(A) * 2600, 2500), FVector(6500, 0, 4100), 40000.f, 6000.f, 34.f);
    }
    Flood(FVector(1200, 0, 60), FVector(6500, 0, 4200), 90000.f, 12000.f, 12.f);
    // Building 10 facade and portico from ground fixtures in the forecourt.
    for (int32 K = -2; K <= 2; ++K)
        Flood(FVector(1750, K * 800.0, 10), FVector(2900, K * 820.0, 1500), 6000.f, 3500.f, 30.f);
    // The long court wings, washed from the lawn edge.
    for (int32 Side : {-1, 1})
        for (double X = -9500; X <= 1000; X += 1500)
            Flood(FVector(X, Side * 1150.0, 10), FVector(X, Side * 2600.0, 1100), 9000.f, 3400.f, 40.f);
    // Lobby 10 spill: warm light under the portico, falling on column backs and the steps.
    for (int32 K = -1; K <= 1; ++K)
    {
        auto* Light = W->SpawnActor<APointLight>(FVector(2780, K * 1100.0, 420), FRotator::ZeroRotator);
        auto* L = Cast<UPointLightComponent>(Light->GetLightComponent());
        L->SetMobility(EComponentMobility::Movable);
        L->SetLightColor(FLinearColor(1.f, .7f, .4f));
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(2500.f);
        L->SetAttenuationRadius(1700.f);
        L->SetSourceRadius(120.f);
        L->SetCastShadows(false);
    }
}

// ------------------------------------------------------------------ Building 10 portico
void Portico(UWorld* W)
{
    AActor* Owner = NewActor(W);
    FMeshData Stone, Granite;
    const double Wall = 2965, Half = 1950;

    // Stylobate and three granite steps up from the forecourt.
    Granite.Box(FVector((2150 + Wall) / 2, 0, 13), FVector((Wall - 2150) / 2, Half, 27));
    for (int32 K = 0; K < 3; ++K)
    {
        const double Front = 2150 - (3 - K) * 55, Top = -10 + (K + 1) * 12.5;
        Granite.Box(FVector((Front + 2150) / 2, 0, (Top - 14) / 2), FVector((2150 - Front) / 2, Half + 30 - K * 10, (Top + 14) / 2));
    }

    // Ten Ionic columns: attic base, tapered shaft (entasis), astragal, echinus, volutes and abacus.
    TArray<FVector2D> Column = {{82, 58}, {84, 63}, {82, 70}, {73, 74}, {68, 82}, {73, 90}, {77, 95}, {78, 101},
                                {74, 107}, {66, 110}, {66, 125}};
    for (int32 K = 1; K <= 10; ++K)
    {
        const double T = K / 10.0;
        Column.Add(FVector2D(66 - 9 * FMath::Pow(T, 1.6), 125 + T * 1475));
    }
    Column.Append({{61, 1602}, {61, 1614}, {57, 1618}, {57, 1622}, {66, 1638}, {70, 1650}, {70, 1660}, {0, 1662}});
    for (int32 Col = 0; Col < 10; ++Col)
    {
        const double Y = (Col - 4.5) * 360;
        const FVector Base(2350, Y, 40);
        Stone.Box(Base + FVector(0, 0, 9), FVector(86, 86, 9));                       // plinth
        Stone.Lathe(FVector(2350, Y, 0), Column, 48);
        Stone.Box(FVector(2350, Y, 1668), FVector(56, 74, 13));                         // volute cushion
        for (int32 S : {-1, 1})
        {
            Stone.Tube(FVector(2292, Y + S * 70, 1655), FVector(2408, Y + S * 70, 1655), 21, 21, 20, true);
            Stone.Tube(FVector(2290, Y + S * 70, 1655), FVector(2294, Y + S * 70, 1655), 24, 24, 20, true);
            Stone.Tube(FVector(2406, Y + S * 70, 1655), FVector(2410, Y + S * 70, 1655), 24, 24, 20, true);
        }
        Stone.Box(FVector(2350, Y, 1700), FVector(78, 78, 14));                         // abacus
    }

    // Entablature: three-fascia architrave, plain frieze, dentils and a projecting cornice.
    const FVector2D Profile[] = {
        {2296, 1714}, {2296, 1754}, {2290, 1754}, {2290, 1794}, {2284, 1794}, {2284, 1830}, {2276, 1838},
        {2276, 1848}, {2290, 1848}, {2290, 1986}, {2281, 1991}, {2273, 2000}, {2268, 2000}, {2268, 2036},
        {2208, 2036}, {2208, 2086}, {2202, 2091}, {2195, 2101}, {2191, 2114}, {2189, 2128}, {2189, 2134}};
    Stone.ExtrudeFront(Profile, Wall, -Half, Half);
    for (double Y = -Half + 20; Y < Half - 10; Y += 32)
        Stone.Box(FVector(2261, Y, 2018), FVector(7, 8, 14));
    // The attic: a plain block over the portico, set just behind the cornice, with a base course and
    // a coping. From the court it hides the lower drum; the dome rises from behind it.
    Stone.Box(FVector((2236 + Wall) / 2, 0, (2134 + 2560) / 2), FVector((Wall - 2236) / 2, Half + 10, (2560 - 2134) / 2));
    Stone.Box(FVector((2226 + Wall) / 2, 0, 2160), FVector((Wall - 2226) / 2, Half + 18, 26));
    Stone.Box(FVector((2218 + Wall) / 2, 0, 2576), FVector((Wall - 2218) / 2, Half + 26, 16));
    Stone.Box(FVector((2228 + Wall) / 2, 0, 2598), FVector((Wall - 2228) / 2, Half + 16, 8));

    Emit(Owner, Stone, Mat(TEXT("MI_DressedStone")), true);
    // No leaf-litter layer on the steps: its top-down projection smears down the risers.
    UMaterialInstanceDynamic* Steps = UMaterialInstanceDynamic::Create(Mat(TEXT("MI_Granite")), Owner);
    Steps->SetScalarParameterValue(TEXT("SnowAmount"), 0.f);
    // Nor projected leaf decals: projected straight down, they stretch into smears on the risers.
    if (UMeshComponent* Treads = Emit(Owner, Granite, Steps, true)) Treads->SetReceivesDecals(false);
}

// ------------------------------------------------------------------ street furniture
void Props(UWorld* W, TArray<UPointLightComponent*>& Flicker)
{
    UStaticMesh* Lamp = Prop(TEXT("street_lamp_01"));
    UStaticMesh* Bench = Prop(TEXT("modular_street_seating"));
    FRandomStream Power(2026);
    for (int32 Side : {-1, 1})
    {
        for (double X = -11700; X <= 1100; X += 1800)
        {
            SpawnProp(W, Lamp, FTransform(FRotator::ZeroRotator, FVector(X, Side * 1480, -10)), false);
            // The grid is down: the court's lamps are dead (light comes from fires, flares and torches).
            (void)Power.FRand();
        }
        for (double X = -9400; X <= -400; X += 3000)
        {
            // Some benches were dragged into barricades and left on their sides.
            const bool bTipped = Power.FRand() < .4f && !bDayOne;
            SpawnProp(W, Bench, FTransform(FRotator(0, (Side > 0 ? 180.f : 0.f) + Power.FRandRange(-25.f, 25.f), bTipped ? 88.f : 0.f),
                                           FVector(X, Side * 1890, bTipped ? 20.f : -10.f)), false);
        }
    }
}

// ------------------------------------------------------------------ post-apocalyptic dressing
UStaticMesh* Mega(const TCHAR* Asset, const TCHAR* Variant)
{
    const FString Name = Variant ? FString::Printf(TEXT("SM_%s_%s"), Asset, Variant) : FString::Printf(TEXT("SM_%s"), Asset);
    return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Megascans/%s/%s.%s"), Asset, *Name, *Name));
}

AActor* Place(UWorld* W, UStaticMesh* Mesh, const FVector& Base, const FRotator& Rotation, bool bCollide, float Scale)
{
    if (!Mesh) return nullptr;
    const FBox Rotated = Mesh->GetBoundingBox().TransformBy(FTransform(Rotation, FVector::ZeroVector, FVector(Scale)));
    const FVector Pivot(Base.X, Base.Y, Base.Z - Rotated.Min.Z);
    if (bCollide)
        if (UBoxComponent* Box = SpawnProp(W, Mesh, FTransform(Rotation, Pivot, FVector(Scale)), false))
            return Box->GetOwner();
    AActor* A = W->SpawnActor<AActor>();
    auto* SM = NewObject<UStaticMeshComponent>(A);
    SM->SetMobility(EComponentMobility::Movable);
    SM->SetStaticMesh(Mesh);
    A->SetRootComponent(SM);
    SM->RegisterComponent();
    SM->SetWorldTransform(FTransform(Rotation, Pivot, FVector(Scale)));
    SM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    return A;
}

namespace
{
// Instanced scatter for small, non-colliding dressing (leaves, grass, weeds, litter).
UInstancedStaticMeshComponent* Scatter(UWorld* W, UStaticMesh* Mesh, const TArray<FTransform>& Instances, float CullFar, bool bShadows)
{
    if (!Mesh || !Instances.Num()) return nullptr;
    AActor* A = NewActor(W);
    auto* I = NewObject<UInstancedStaticMeshComponent>(A);
    I->SetMobility(EComponentMobility::Movable);
    I->SetupAttachment(A->GetRootComponent());
    I->SetStaticMesh(Mesh);
    I->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    I->SetCastShadow(bShadows);
    if (!bShadows) I->SetVisibleInRayTracing(false);
    I->SetCullDistances(int32(CullFar * .8f), int32(CullFar));
    I->RegisterComponent();
    I->AddInstances(Instances, false, true);
    return I;
}

// A row of identical props along a line, each oriented with its long side along the row.
void Row(UWorld* W, UStaticMesh* Mesh, const FVector& From, const FVector& To, FRandomStream& R, float Gap = 4.f)
{
    if (!Mesh) return;
    const FVector E = Mesh->GetBoundingBox().GetExtent();
    const bool bAlongX = E.X >= E.Y;
    const float Len = 2.f * (bAlongX ? E.X : E.Y) + Gap;
    const FVector Dir = (To - From).GetSafeNormal();
    const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + (bAlongX ? 0.f : 90.f);
    const int32 Count = FMath::Max(1, int32(FVector::Dist(From, To) / Len));
    for (int32 K = 0; K < Count; ++K)
        Place(W, Mesh, From + Dir * (Len * (K + .5f)) + FVector(R.FRandRange(-6.f, 6.f), R.FRandRange(-6.f, 6.f), 0),
              FRotator(0, Yaw + R.FRandRange(-4.f, 4.f), 0), true);
}

UMaterialInterface* DecalMat(const TCHAR* Name)
{
    return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Decals/%s/MI_%s.MI_%s"), Name, Name, Name));
}

// Stains wait for the walls: nothing emitted this frame can be traced against yet, so every decal is queued while the
// world is built and laid by LayStamps() once the physics scene has caught up.
struct FStamp { FString Name; FVector Start, Dir; float Size, Spin, Depth; };
TArray<FStamp> Stamps;

// Project a Megascans decal onto the surface found by tracing from Start along Dir.
void Stamp(UWorld*, const TCHAR* Name, const FVector& Start, const FVector& Dir, float Size, float Spin, float Depth = 40.f)
{
    Stamps.Add({Name, Start, Dir, Size, Spin, Depth});
}

bool OnPath(const FVector& P)
{
    return FMath::Abs(FMath::Abs(P.Y) - 1680.0) < 190.0 || P.X > 1380.0 || P.X < -12650.0;
}
}

// The leak scans are tall strips: drawn square they smear sideways. Fresh rust orange is knocked back to six weeks old.
float RunWidth(const TCHAR* Name)
{
    return FCString::Strstr(Name, TEXT("tcumebvc")) ? .2f : FCString::Strstr(Name, TEXT("tdlodebc")) ? .5f : 1.f;
}

UMaterialInterface* RunMat(UObject* Outer, const TCHAR* Name)
{
    UMaterialInterface* M = DecalMat(Name);
    if (!M || !FCString::Strstr(Name, TEXT("tcumebvc"))) return M;
    static TWeakObjectPtr<UMaterialInstanceDynamic> Old;
    if (!Old.IsValid() || Old->GetOuter() != Outer)
    {
        Old = UMaterialInstanceDynamic::Create(M, Outer);
        Old->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.3f, .26f, .3f));
        Old->SetScalarParameterValue(TEXT("Fade"), .8f);
    }
    return Old.Get();
}

void ClearStamps() { Stamps.Reset(); }

void LayStamps(UWorld* W)
{
    int32 Laid = 0;
    for (const FStamp& S : Stamps)
    {
        const bool bRun = S.Name.Contains(TEXT("leak"));
        UMaterialInterface* M = bRun ? RunMat(W, *S.Name) : DecalMat(*S.Name);
        if (!M) continue;
        FHitResult Hit;
        FCollisionQueryParams Q;
        Q.bTraceComplex = true;
        bool bHit = false;
        for (int32 Try = 0; Try < 6; ++Try)
        {
            bHit = W->LineTraceSingleByChannel(Hit, S.Start, S.Start + S.Dir * 5000.f, ECC_WorldStatic, Q);
            // Nobody wears a stain meant for the wall behind them, and nothing loose carries one away.
            if (!bHit || !Hit.GetActor() || !(Hit.GetActor()->IsA<APawn>() || (Hit.GetComponent() && Hit.GetComponent()->IsSimulatingPhysics()))) break;
            Q.AddIgnoredActor(Hit.GetActor());
            bHit = false;
        }
        if (!bHit) continue;
        FRotator Rot = (-Hit.ImpactNormal).Rotation();
        Rot.Roll = S.Spin + (bRun ? 90 : 0);      // runs run down
        Laid += UGameplayStatics::SpawnDecalAtLocation(W, M, FVector(S.Depth, S.Size, S.Size * (bRun ? RunWidth(*S.Name) : 1)), Hit.ImpactPoint, Rot, 0.f) != nullptr;
    }
    if (Stamps.Num()) UE_LOG(LogTemp, Display, TEXT("Stains: %d of %d laid"), Laid, Stamps.Num());
    Stamps.Reset();
}

void Apocalypse(UWorld* W, TArray<UPointLightComponent*>& Flicker)
{
    FRandomStream R(41);   // "41 days after"
    UStaticMesh* Barrier = Mega(TEXT("concrete_barrier_tlirffpfa"));
    UStaticMesh* Sandbag = Mega(TEXT("sandbag_barrier_udtvegsfa"));
    UStaticMesh* Drum = Mega(TEXT("rusty_metal_barrel_ui1maewga"));
    UStaticMesh* Firewood = Mega(TEXT("burnt_firewood_ti2laacqx"));
    UStaticMesh* Pallet = Mega(TEXT("industrial_junkyard_storage_pallet_wood_tarp_xiwcfassc"));
    UStaticMesh* Tire = Mega(TEXT("industrial_sawmill_vehicle_tire_rubber_weathered_01_yc2kdcsqx"));
    UStaticMesh* Cone = Mega(TEXT("traffic_cone_uhrhabqfa"));
    UStaticMesh* Bag = Mega(TEXT("trash_bag_vdkiejjga"));
    UStaticMesh* Box = Mega(TEXT("cardboard_box_tihmcgqva"));
    UStaticMesh* Rubble = Mega(TEXT("concrete_rubble_pile_ujriaadga"));
    UStaticMesh* Cement = Mega(TEXT("cement_rubble_rinet"));
    UStaticMesh* Bricks = Mega(TEXT("brick_debris_tfcnacapa"));
    UStaticMesh* Planks = Mega(TEXT("wooden_planks_vkbhceaqx"));
    UStaticMesh* Keg = Mega(TEXT("wooden_barrel_tmgpcg2fa"));
    UStaticMesh* DeadTree = Mega(TEXT("dead_tree_qletl"));
    UStaticMesh* Trunk = Mega(TEXT("alder_tree_trunk_tkkobfdfa"));

    // Day 41, one story: survivors still hold Building 10 (the HELP sheet, the lobby generator). The
    // National Guard checkpoint in front of it failed in the first week; the evacuation queue that
    // stretched back down the court toward it was overrun, and people dropped what they carried.

    // --- The checkpoint: a barrier line across the forecourt with an entry lane, sandbagged guard
    // posts either side of the steps, and the supply drop squared up behind the line.
    Row(W, Barrier, FVector(1560, -1950, -10), FVector(1560, -300, -10), R);
    Row(W, Barrier, FVector(1560, 380, -10), FVector(1560, 1950, -10), R);
    Row(W, Sandbag, FVector(1880, -1500, -10), FVector(1880, -420, -10), R, 0.f);
    Row(W, Sandbag, FVector(1880, 420, -10), FVector(1880, 1500, -10), R, 0.f);
    Place(W, Pallet, FVector(1990, -1790, -10), FRotator(0, 0, 0), true);
    Place(W, Pallet, FVector(2010, -1480, -10), FRotator(0, 4, 0), true);
    Place(W, Pallet, FVector(1990, 1790, -10), FRotator(0, 90, 0), true);
    // Cones marked the lane up to the gap in the barriers; the crowd knocked two flat.
    for (int32 K = 0; K < 5; ++K)
        for (int32 Side : {-1, 1})
        {
            const bool bDown = (K == 2 && Side > 0) || (K == 4 && Side < 0);
            const FVector At(620 + K * 180, Side * 430 + R.FRandRange(-12.f, 12.f) + (Side > 0 ? 40 : 0), -10);
            Place(W, Cone, At + (bDown ? FVector(R.FRandRange(-40.f, 40.f), Side * 60.f, 0) : FVector::ZeroVector),
                  bDown ? FRotator(R.FRandRange(-5.f, 5.f), R.FRandRange(0.f, 360.f), 88.f) : FRotator(0, R.FRandRange(0.f, 360.f), 0), false);
        }

    // --- Burn barrels the survivors still feed: fire only where someone is keeping watch, on the
    // forecourt in front of the Dome.
    const FVector Fires[] = {{1700, -560, -10}, {1700, 640, -10}, {1160, -1380, -10}, {1160, 1380, -10}};
    for (const FVector& P : Fires)
    {
        Place(W, Drum, P, FRotator(0, R.FRandRange(0.f, 360.f), 0), true);
        const float Top = Drum ? Drum->GetBoundingBox().GetExtent().Z * 2.f : 90.f;
        Place(W, Firewood, P + FVector(0, 0, Top - 12), FRotator(0, R.FRandRange(0.f, 360.f), 0), false, 2.2f);
        auto* Light = W->SpawnActor<APointLight>(P + FVector(0, 0, Top + 40), FRotator::ZeroRotator);
        auto* L = Cast<UPointLightComponent>(Light->GetLightComponent());
        L->SetMobility(EComponentMobility::Movable);
        L->SetLightColor(FLinearColor(1.f, .6f, .3f));
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(230.f);
        L->SetAttenuationRadius(1800.f);
        L->SetSourceRadius(25.f);
        L->SetCastShadows(true);
        Flicker.Add(L);
        // Flame body: an emissive core above the coals.
        AActor* Flame = Place(W, LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")),
                              P + FVector(0, 0, Top - 5), FRotator::ZeroRotator, false, .32f);
        if (Flame)
            if (auto* SM = Flame->FindComponentByClass<UStaticMeshComponent>())
            {
                SM->SetWorldScale3D(FVector(.22f, .22f, .07f));
                SM->SetCastShadow(false);
                if (auto* Glow = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Light")), Flame))
                {
                    Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, .26f, .04f));
                    Glow->SetScalarParameterValue(TEXT("Intensity"), 5.f);
                    SM->SetMaterial(0, Glow);
                }
            }
        // Flame, embers and smoke: camera-facing cards with the procedural M_Fire / M_Smoke
        // (Tools/fx_materials.py, Fire.cpp); the barrel's own light above flickers with it.
        if (auto* FX = W->SpawnActor<AFireFX>(P + FVector(0, 0, Top - 6), FRotator::ZeroRotator)) FX->InitFire(1.f, false);
    }

    // Cold drums from the queue's first nights, kicked over where people waited.
    Place(W, Drum, FVector(-1450, 230, -10), FRotator(0, 30, 90), true);
    Place(W, Drum, FVector(-3900, -180, -10), FRotator(0, 140, 90), true);

    // Most abandoned packs have been blown up against benches and the checkpoint.
    const FVector Caches[] = {{1240,-830,-10},{920,571,-10},{-2730,1800,-10},{-6240,-2010,-10},{-3600,-1220,-10}};
    for (const FVector& P : Caches)
    {
        Place(W,Box,P,FRotator(0,R.FRandRange(0,360),0),false,.85f);
        Place(W,Bag,P+FVector(45,-34,0),FRotator(0,R.FRandRange(0,360),R.FRandRange(10,60)),false,.76f);
    }
    Place(W,Prop(TEXT("vintage_suitcase")),{-2420,273,-11},FRotator(0,-33,90),false);
    Place(W,Planks,{1260,-950,-11},FRotator(0,23,0),false);
    Place(W,Rubble,{1170,1108,-11},FRotator(0,-42,0),false);
    Place(W,Bricks,{1003,1074,-11},FRotator(0,35,0),false);

    // --- Overgrowth and leaf fall: instanced, culled with distance.
    TArray<FTransform> Grass, Weeds, Leaves;
    for (int32 K = 0; K < 14200; ++K)
    {
        const FVector P(R.FRandRange(-12600.f, 1350.f), R.FRandRange(-5300.f, 5300.f), -10);
        const float Density = FMath::PerlinNoise2D(FVector2D(P.X,P.Y)/530.)+.49f;
        const bool Worn = P.X>-4700 && FMath::Abs(P.Y-130*FMath::Sin(P.X/1650)-45*FMath::Sin(P.X/530))<131;
        if (!OnPath(P) && !Worn && R.FRand()<Density)
        {
            const float Scale=R.FRandRange(.58f,1.37f);
            for(int J=0; J<3; ++J)
                Grass.Emplace(FRotator(0,R.FRandRange(0,360),0),P+FVector(R.FRandRange(-62,62),R.FRandRange(-62,62),0),
                              FVector(Scale,Scale,Scale*R.FRandRange(.55f,1.25f)));
        }
        if(K<2400 || (K<5400 && OnPath(P)))
            Leaves.Emplace(FRotator(0,R.FRandRange(0,360),0),P,FVector(R.FRandRange(.65f,1.1f)));
    }
    for (int32 K = 0; K < 900; ++K)
    {
        // Weeds push up along path edges and at the foot of every wall.
        const int32 Side = R.RandBool() ? 1 : -1;
        const bool bWall = K % 3 == 0;
        const FVector P(R.FRandRange(-12600.f, 1350.f), Side * (bWall ? R.FRandRange(2120.f, 2190.f) : 1680.f + (R.RandBool() ? 1 : -1) * R.FRandRange(150.f, 200.f)), -10);
        Weeds.Add(FTransform(FRotator(0, R.FRandRange(0.f, 360.f), 0), P, FVector(R.FRandRange(.8f, 1.5f))));
    }
    const TCHAR* Vars[] = {TEXT("VarA"), TEXT("VarB"), TEXT("VarC"), TEXT("VarD"), TEXT("VarE"), TEXT("VarF")};
    auto Split = [&](const TCHAR* Asset, const TArray<FTransform>& All, int32 NVar, float Cull, bool bShadow)
    {
        for (int32 V = 0; V < NVar; ++V)
        {
            TArray<FTransform> Part;
            for (int32 K = V; K < All.Num(); K += NVar) Part.Add(All[K]);
            if (UStaticMesh* M = Mega(Asset, Vars[V])) Scatter(W, M, Part, Cull, bShadow);
        }
    };
    Split(TEXT("grass_clumps_qmbr2"), Grass, 3, 6000.f, false);
    Split(TEXT("curbside_weeds_uldlfcwja"), Weeds, 4, 5000.f, false);
    Split(TEXT("dead_leaves_rbtpo"), Leaves, 3, 4500.f, false);

    // --- Surface storytelling with Megascans decals, each traced onto the real surface.
    const FVector Down(0, 0, -1);
    const TCHAR* LeafDecals[] = {TEXT("fallen_leaves_sksrbch"), TEXT("autumn_leaves_se1iobh"), TEXT("maple_leaves_slxobeo"), TEXT("scattered_leaves_tbzmqvl")};
    for (int32 K = 0; K < 160; ++K)
        Stamp(W, LeafDecals[K % 4], FVector(R.FRandRange(-12600.f, 2900.f), R.FRandRange(-2150.f, 2150.f), 400), Down,
              R.FRandRange(110.f, 290.f), R.FRandRange(0.f, 360.f));
    const TCHAR* MudDecals[] = {TEXT("mud_splash_vlpgefpv"), TEXT("mud_stain_wbhtbcev")};
    for (int32 K = 0; K < 44; ++K)
    {
        const int32 Side = R.RandBool() ? 1 : -1;
        Stamp(W, MudDecals[K % 2], FVector(R.FRandRange(-12000.f, 1800.f), Side * (1680.f + R.FRandRange(-420.f, 420.f)), 400), Down,
              R.FRandRange(70.f, 210.f), R.FRandRange(0.f, 360.f));
    }
    const TCHAR* Cracks[] = {TEXT("concrete_crack_sfelnxg"), TEXT("asphalt_crack_rmopu2p2")};
    for (int32 K = 0; K < 56; ++K)
    {
        const bool bForecourt = K % 4 == 0;
        const FVector P = bForecourt ? FVector(R.FRandRange(1400.f, 2100.f), R.FRandRange(-1900.f, 1900.f), 400)
                                     : FVector(R.FRandRange(-12500.f, 1300.f), (R.RandBool() ? 1 : -1) * (1680.f + R.FRandRange(-120.f, 120.f)), 400);
        Stamp(W, Cracks[K % 2], P, Down, R.FRandRange(60.f, 190.f), R.FRandRange(0.f, 360.f));
    }
    for (int32 K = 0; K < 8; ++K)
        Stamp(W, TEXT("oil_stain_sdfplbi"), FVector(R.FRandRange(1150.f, 1750.f), R.FRandRange(-1900.f, 1900.f), 400), Down,
              R.FRandRange(70.f, 160.f), R.FRandRange(0.f, 360.f));
    for (int32 K = 0; K < 4; ++K)
        Stamp(W, TEXT("tire_tracks_on_mud_seymxkg"), FVector(R.FRandRange(1250.f, 1500.f), R.FRandRange(-1500.f, 1500.f), 400), Down,
              R.FRandRange(220.f, 320.f), R.FRandRange(-20.f, 20.f));
    FVector Walk(-4200, 300, 400);   // a muddy trail of prints heading for the checkpoint
    for (int32 K = 0; K < 34; ++K)
    {
        Walk += FVector(170.f, R.FRandRange(-40.f, 40.f), 0);
        Stamp(W, TEXT("mud_footprint_sfdlqwk"), Walk + FVector(0, K % 2 ? 14.f : -14.f, 0), Down, 26.f, R.FRandRange(-8.f, 8.f));
    }
    // Walls: water streaks down the wings, cracks, and moss creeping up from the ground.
    const TCHAR* Leaks[] = {TEXT("leakage_tcumebvc"), TEXT("subtle_leakage_tdiledyc"), TEXT("industrial_decal_leak_02_tdlodebc")};
    for (int32 K = 0; K < 60; ++K)
    {
        const int32 Side = K % 2 ? 1 : -1;
        Stamp(W, Leaks[K % 3], FVector(R.FRandRange(-11500.f, 1900.f), 0, R.FRandRange(300.f, 1700.f)), FVector(0, Side, 0),
              R.FRandRange(140.f, 340.f), 90.f, 30.f);
    }
    for (int32 K = 0; K < 22; ++K)
        Stamp(W, TEXT("wall_crack_selgtvn"), FVector(R.FRandRange(-11500.f, 1900.f), 0, R.FRandRange(100.f, 1500.f)),
              FVector(0, K % 2 ? 1 : -1, 0), R.FRandRange(80.f, 200.f), R.FRandRange(0.f, 360.f), 30.f);
    for (int32 K = 0; K < 30; ++K)
        Stamp(W, TEXT("moss_patch_tjxpndh"), FVector(R.FRandRange(-11500.f, 1900.f), 0, R.FRandRange(10.f, 90.f)),
              FVector(0, K % 2 ? 1 : -1, 0), R.FRandRange(80.f, 170.f), R.FRandRange(0.f, 360.f), 30.f);
}

// ------------------------------------------------------------------ the last good day
void DayOne(UWorld* W)
{
    FRandomStream R(1);
    const TCHAR* Vars[] = {TEXT("VarA"), TEXT("VarB"), TEXT("VarC")};
    // A lawn somebody mows: short, even, and thickest where the light is best.
    TArray<FTransform> Grass[3], Leaves[3];
    for (int32 K = 0; K < 270000; ++K)
    {
        const FVector P(R.FRandRange(-12600.f, 1350.f), (K < 150000 ? R.FRandRange(-2100.f, 2100.f) : (K & 1 ? 1 : -1) * R.FRandRange(2100.f, 5250.f)), -10);
        if (OnPath(P)) continue;
        const float S = R.FRandRange(.5f, .8f);
        Grass[K % 3].Emplace(FRotator(0, R.FRandRange(0, 360), 0), P, FVector(S * 1.15f, S * 1.15f, S * R.FRandRange(.34f, .52f)));
    }
    for (int32 V = 0; V < 3; ++V)
        if (auto* Turf = Scatter(W, Mega(TEXT("grass_clumps_qmbr2"), Vars[V]), Grass[V], 7000.f, false))
            if (auto* Green = Turf->CreateDynamicMaterialInstance(0))
            {
                Green->SetVectorParameterValue(TEXT("Dry"), FLinearColor(0, 0, 0));
                Green->SetVectorParameterValue(TEXT("Tint"), FLinearColor(3.9f, 3.3f, .8f));
            }
    // Leaves lie deepest under the trees and thin out over the lawn; the walks have been swept this morning.
    auto* Litter = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Megascans/Derived/Maple/SM_MapleSprig_Litter.SM_MapleSprig_Litter"), nullptr, LOAD_Quiet | LOAD_NoWarn);
    TArray<FTransform> Drift;
    for (int32 K = 0; K < 2600; ++K)
    {
        const bool bUnder = K % 5 != 0;
        const float Side = R.RandBool() ? 1.f : -1.f;
        const FVector P(R.FRandRange(-12400.f, 1300.f), Side * (bUnder ? R.FRandRange(820.f, 2100.f) : R.FRandRange(0.f, 900.f)), -9.5);
        if (OnPath(P) && K % 11) continue;
        const float S = R.FRandRange(.8f, 1.5f);
        Drift.Emplace(FRotator(0, R.FRandRange(0, 360), 0), P, FVector(S, S, 1));
    }
    Scatter(W, Litter, Drift, 9000.f, false);
}

// ------------------------------------------------------------------ Memorial Drive, the Charles, Harvard Bridge
namespace
{
constexpr double CambridgeBank = -20000, BostonBank = -73500, WaterZ = -195, Reach = 130000;
const FVector BridgeStart(CambridgeBank, -18200, 0);
const FVector2D BridgeDir(-1, 0);

UPointLightComponent* Lantern(UWorld* W, const FVector& At, float Intensity, float Radius)
{
    auto* Light = W->SpawnActor<APointLight>(At, FRotator::ZeroRotator);
    auto* L = Cast<UPointLightComponent>(Light->GetLightComponent());
    L->SetMobility(EComponentMobility::Movable);
    L->SetLightColor(FLinearColor(1.f, .74f, .45f));
    L->SetIntensityUnits(ELightUnits::Candelas);
    L->SetIntensity(0.f);   // dark until the Memorial Drive circuit is restarted (story)
    L->ComponentTags.Add(TEXT("DriveLight"));
    L->ComponentTags.Add(*FString::Printf(TEXT("On=%.0f"), Intensity));
    L->SetAttenuationRadius(Radius);
    L->SetSourceRadius(10.f);
    L->SetCastShadows(false);
    return L;
}

UInstancedStaticMeshComponent* Globes(AActor* Owner, float Intensity)
{
    auto* G = NewObject<UInstancedStaticMeshComponent>(Owner);
    G->SetMobility(EComponentMobility::Movable);
    G->SetupAttachment(Owner->GetRootComponent());
    G->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    G->SetCastShadow(false);
    G->RegisterComponent();
    if (auto* Glow = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Light")), Owner))
    {
        Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, .7f, .4f));
        Glow->SetScalarParameterValue(TEXT("Intensity"), 0.f);
        G->SetMaterial(0, Glow);
        G->ComponentTags.Add(TEXT("DriveGlow"));
        G->ComponentTags.Add(*FString::Printf(TEXT("On=%.0f"), Intensity));
    }
    return G;
}
}

static void Underpass(UWorld* W);

void River(UWorld* W)
{
    AActor* Owner = NewActor(W);
    FMeshData Paving, Granite, Road, Stripe, Median, Fence, Green, Joint;
    const FLinearColor Slush(0,0,0,1), Snowy(0,0,0,1);
    // Long runs are laid in 40 m lengths: huge triangles are poor collision and can never be culled.
    auto LayRun = [](FMeshData& M, const FVector& C, const FVector& H, const FLinearColor& Col = FLinearColor::White)
    {
        const int32 N = FMath::Max(1, FMath::CeilToInt32(H.Y / 2000));
        for (int32 I = 0; I < N; ++I)
            M.Box({C.X, C.Y - H.Y + H.Y * (2 * I + 1) / N, C.Z}, {H.X, H.Y / N, H.Z}, Col);
    };
    // Leave an unobstructed promenade between the granite coping and the trees.
    // The utility tunnel has open approaches at each end.
    for (const auto& Interval : {FVector2D(-Reach,-8200),FVector2D(-2600,Reach)})
        LayRun(Paving,{-15045,(Interval.X+Interval.Y)*.5,-18},{205,(Interval.Y-Interval.X)*.5,12},Slush);
    for (int S : {-1,1}) Paving.Box({-14200.+S*745,-5400,-18},{305,2800,12},Slush);
    LayRun(Road,{-16300,0,-24},{1050,Reach,12});
    for (int S : {-1,1}) LayRun(Green,{-18150,S*(Reach+36000)*.5,-20},{800,(Reach-36000)*.5,12},FLinearColor(1,0,0));
    // Saw-cut joints: the walks were poured in slabs.
    for (double Y=-33000; Y<33000; Y+=152)
        if (Y<-8200 || Y>-2600) Joint.Box({-15045,Y,-5.9},{205,.7,.12});
    for (double Y=-33000; Y<33000; Y+=300) Joint.Box({-19450,Y,-3.9},{500,.8,.12});
    for (int S : {-1,1}) Joint.Box({-19450.+S*167,0,-3.9},{.8,33000,.12});
    LayRun(Paving,{-19450,0,-16},{500,Reach,12},Slush);
    for (double X : {-15250.,-17350.,-18950.})
        LayRun(Granite,{X,0,-11},{10,Reach,9});
    for (double Y=-Reach; Y<Reach; Y+=720)
        for (int S : {-1,1})
            Stripe.Box({-16300.+S*505,Y,-11},{6,170,.5});
    for (int S : {-1,1})
    {
        LayRun(Median,{-16300.+S*13,0,-11},{6,Reach,.5});
        LayRun(Stripe,{-16300.+S*970,0,-11},{7,Reach,.5});
    }
    for (double Y : {-22000., -1200., 1200., 6600., 14600., 25800.})
        for (int I=-9; I<=9; ++I)
            Stripe.Box({-16300.+I*110,Y,-9.5},{31,185,.5});
    LayRun(Granite,{CambridgeBank+50,0,-151},{50,Reach,147});
    LayRun(Granite,{BostonBank-50,0,-151},{50,Reach,147});
    LayRun(Paving,{BostonBank-1250,0,-16},{1150,Reach,12},Slush);
    LayRun(Road,{BostonBank-3250,0,-22},{850,Reach,10});
    // Two horizontal rails with occasional stone posts. Gaps at both approaches and gangways.
    for (int Side : {-1,1})
    {
        double X = Side>0 ? CambridgeBank+30 : BostonBank-30;
        for (int I=-520; I<520; ++I)
        {
            double Y=250.*I;
            if ((Side<0 && FMath::Abs(Y+18200)<1300) || (Side>0 && Y>24050 && Y<29650)) continue;
            Fence.Box({X,Y,47},{4,4,51});
            for (int Z : {43,97}) Fence.Box({X,Y+125.,double(Z)},{4,126,3});
            if (I%5==0) Granite.Box({X,Y,50},{14,14,54});
        }
    }
    // The basin in tiles: a fine mesh where waves are seen from the bank and the bridge, a coarse one beyond,
    // lapped under it so no gap opens between the two.
    auto Sheet = [&](double XA, double XB, double YA, double YB, double Step, double Z)
    {
        FMeshData M;
        const int32 NX = FMath::Max(1, FMath::RoundToInt32((XB - XA) / Step)), NY = FMath::Max(1, FMath::RoundToInt32((YB - YA) / Step));
        for (int32 I = 0; I <= NX; ++I)
            for (int32 J = 0; J <= NY; ++J)
            {
                const int32 A = M.Vert({FMath::Lerp(XA, XB, double(I) / NX), FMath::Lerp(YA, YB, double(J) / NY), Z}, FVector::UpVector);
                if (I && J) M.Quad(A - NY - 2, A - NY - 1, A, A - 1);
            }
        Emit(Owner, M, Mat(TEXT("M_Charles")), false)->ComponentTags.Add("Basin");
    };
    for (double Y = -36000; Y < 36000; Y += 8000) Sheet(-27000, CambridgeBank, Y, Y + 8000, 200, WaterZ);
    for (double Y = -Reach; Y < Reach; Y += 26000)
    {
        Sheet(BostonBank, -50000, Y, Y + 26000, 1000, WaterZ - 4);
        Sheet(-50000, -26500, Y, Y + 26000, 1000, WaterZ - 4);
    }
    for (int S : {-1, 1}) Sheet(-26500, CambridgeBank, S > 0 ? 35800 : -Reach, S > 0 ? Reach : -35800, 1000, WaterZ - 4);
    Emit(Owner,Green,Mat(TEXT("MI_Ground")),true);
    Emit(Owner,Joint,Paint(Owner,{.018f,.017f,.016f},0,.95f),false);
    Emit(Owner,Paving,Mat(TEXT("MI_Ground")),true);
    Emit(Owner,Granite,Mat(TEXT("MI_Granite")),true);
    Emit(Owner,Fence,Paint(Owner,{.042f,.062f,.065f},.65f,.33f),true);
    auto RoadPaint = [&](const FLinearColor& C) { auto* M = UMaterialInstanceDynamic::Create(Mat(TEXT("M_RoadPaint")), Owner); M->SetVectorParameterValue(TEXT("Color"), C); return M; };
    Emit(Owner,Stripe,RoadPaint({.62f,.6f,.52f}),false);
    Emit(Owner,Median,RoadPaint({.66f,.37f,.045f}),false);
    Emit(Owner,Road,Mat(TEXT("M_WetRoad")),true)->ComponentTags.Add("WetRoad");
    Owner->Tags.Add("WeatherSurface");

    FRandomStream Rand(404);
    UMaterialInterface* Bark = Mat(TEXT("MI_Bark"));
    UStaticMesh* Lamp = Prop(TEXT("street_lamp_01"));
    for (int I=-40; I<=40; ++I)
    {
        double Y=I*1800.;
        if (FMath::Abs(Y+18200)<1850) continue;
        for (int S : {-1,1})
        {
            const double X = S>0 ? -18700. : -74400.;
            const bool bClose = S>0 && FMath::Abs(Y)<30000;
            GrowTree(W,{X+Rand.FRandRange(-95,95),Y+Rand.FRandRange(-320,320),-12},Rand,bClose?6:5,bClose?Rand.FRandRange(.95,1.3):Rand.FRandRange(.8,1.33),Bark);
            if (I%2==0 && Lamp)
            {
                const FVector At(X-S*325,Y+500,-6);
                Place(W,Lamp,At,FRotator(0,S*90,0),true);
                if (FMath::Abs(Y)<36000) Lantern(W,At+FVector(0,0,358),810,1850);
            }
        }
        if (I%3==0) Place(W,Prop(TEXT("modular_street_seating")),{-19020.,Y+740,-5},FRotator(0,90,0),true);
    }
    Waterfront(W);
    Underpass(W);
    // Harvard Bridge: arched steel spans on granite piers, sidewalks, railings and a long line of lamps.
    const double Length = (CambridgeBank - BostonBank) / -BridgeDir.X;
    const int32 Spans = 20;
    const double SpanLen = Length / Spans;
    AActor* Bridge = NewActor(W, BridgeStart + FVector(0, 0, 0));
    Bridge->GetRootComponent()->SetWorldRotation(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(BridgeDir.Y, BridgeDir.X)), 0));
    FMeshData Deck, Walks, Steel, Piers, Rail;
    Deck.Box(FVector(Length / 2, 0, 415), FVector(Length / 2, 760, 22), Slush);
    for (int32 S : {-1, 1})
        Walks.Box(FVector(Length / 2, S * 920, 430), FVector(Length / 2, 160, 26), Snowy);
    auto Arch = [&](FMeshData& M, double X0, double X1, double Y, double Thick, double Top, double Low, double High)
    {
        constexpr int32 Seg = 10;
        for (int32 K = 0; K < Seg; ++K)
        {
            const double T0 = double(K) / Seg, T1 = double(K + 1) / Seg;
            const double XA = FMath::Lerp(X0, X1, T0), XB = FMath::Lerp(X0, X1, T1);
            const double ZA = Low + (High - Low) * FMath::Sin(PI * T0), ZB = Low + (High - Low) * FMath::Sin(PI * T1);
            for (int32 S : {-1, 1})
            {
                const FVector Nn(0, S, 0);
                const double YY = Y + S * Thick / 2;
                M.Quad(M.Vert(FVector(XA, YY, ZA), Nn), M.Vert(FVector(XB, YY, ZB), Nn),
                       M.Vert(FVector(XB, YY, Top), Nn), M.Vert(FVector(XA, YY, Top), Nn));
            }
            FVector Under = FVector(-(ZB - ZA), 0, XB - XA).GetSafeNormal();
            if (Under.Z > 0) Under = -Under;
            M.Quad(M.Vert(FVector(XA, Y - Thick / 2, ZA), Under), M.Vert(FVector(XB, Y - Thick / 2, ZB), Under),
                   M.Vert(FVector(XB, Y + Thick / 2, ZB), Under), M.Vert(FVector(XA, Y + Thick / 2, ZA), Under));
        }
    };
    auto* LampGlobes = Globes(Bridge, 400.f);
    for (int32 K = 0; K < Spans; ++K)
    {
        const double X0 = K * SpanLen, X1 = X0 + SpanLen;
        for (int32 S : {-1, 1}) Arch(Steel, X0 + 120, X1 - 120, S * 1090, 34, 450, 150, 330);
        for (const double Y : {-560.0, 0.0, 560.0}) Arch(Steel, X0 + 120, X1 - 120, Y, 26, 395, 170, 335);
        Piers.Box(FVector(X1, 0, -330), FVector(170, 1220, 470));
        Piers.Box({X1,0,153},{189,1240,24});
        Steel.Box({X1,0,282},{96,1090,112});
        for (int S : {-1,1})
        {
            Steel.Box({X0+SpanLen*.5,S*1090.,424},{SpanLen*.5,32,16});
            for (int J=1; J<10; ++J)
            {
                const double H=154+178*FMath::Sin(PI*J/10.);
                Steel.Box({X0+SpanLen*J/10,S*1107.,(420+H)*.5},{7,6,(420-H)*.5});
            }
        }
        for (int32 S : {-1, 1})
        {
            Piers.Box(FVector(X1, S * 1340, -330), FVector(110, 130, 450));        // cutwaters
            Piers.Box(FVector(X1, S * 1440, -330), FVector(55, 60, 430));
        }
        for (int32 S : {-1, 1})
        {
            // Lamp standard at every span joint, both sidewalks.
            Rail.Tube({X0+40,S*1050.,456},{X0+40,S*1050.,511},19,13,16,true);
            Rail.Tube({X0+40,S*1050.,511},{X0+40,S*1050.,529},13,7,16,true);
            Rail.Tube({X0+40,S*1050.,931},{X0+40,S*1050.,957},8,23,16,true);
            Rail.Tube({X0+40,S*1050.,1013},{X0+40,S*1050.,1026},23,6,16,true);
            for (double Offset : {3.,14.,51.,74.,482.})
                Rail.Tube({X0+40,S*1050.,456+Offset},{X0+40,S*1050.,459+Offset},Offset>60?10:19,Offset>60?10:19,16,true);
            for(int J=0;J<12;++J)
                Rail.Box({X0+SpanLen*J/12,S*920.,456.15},{.9,160,.25});
            if(K>0) Steel.Box({X0,S*380.,437.25},{6,380,.4});
            Rail.Tube(FVector(X0 + 40, S * 1050, 455), FVector(X0 + 40, S * 1050, 960), 7, 5, 8, false);
            LampGlobes->AddInstance(FTransform(FRotator::ZeroRotator, FVector(X0 + 40, S * 1050, 985), FVector(.7f)));
        }
    }
    for (int32 S : {-1, 1})
    {
        Rail.Box(FVector(Length / 2, S * 1085, 560), FVector(Length / 2, 5, 4));
        Rail.Box(FVector(Length / 2, S * 1085, 500), FVector(Length / 2, 3, 3));
        for (double X = 0; X < Length; X += 260)
            Rail.Box(FVector(X, S * 1085, 505), FVector(3, 3, 55));
    }
    // On the Boston bank a sloping abutment meets the deck at walking height.
    {
        constexpr int End = 1;
        const double X = Length, Run = 2990;
        for (int Lane=-1; Lane<=1; ++Lane)
        {
            const double Y=Lane*920., Width=Lane?160:760, Top=Lane?456:437;
            FVector Nn(End*Top,0,Run);
            Nn.Normalize();
            auto& Surface=Lane ? Walks : Deck;
            Surface.Quad(Surface.Vert({X,Y-Width,Top},Nn,Slush),Surface.Vert({X,Y+Width,Top},Nn,Slush),
                Surface.Vert({X+Run*End,Y+Width,-4},Nn,Slush),Surface.Vert({X+Run*End,Y-Width,-4},Nn,Slush));
            if (Lane)
            {
                const double Edge=Lane*1078.;
                const FVector Normal(0,Lane,0);
                Piers.Quad(Piers.Vert({X,Edge,-50},Normal),Piers.Vert({X,Edge,456},Normal),
                    Piers.Vert({X+Run*End,Edge,-4},Normal),Piers.Vert({X+Run*End,Edge,-50},Normal));
                for (int H : {46,104}) Rail.Tube({X,Edge,456.+H},{X+Run*End,Edge,H-4.},5,5,8,true);
                for (double T=0;T<=1;T+=.05)
                    Rail.Box({X+Run*End*T,Edge,506.-460*T},{4,4,55});
            }
        }
    }
    FMeshData Lines;
    for (double X=200;X<Length;X+=660)
        for (int S : {-1,1}) Lines.Box({X,S*380.,438},{148,6,.5});
    for (int S : {-1,1}) Lines.Box({Length*.5,S*12.,438},{Length*.5,5,.5});
    auto* Worn = UMaterialInstanceDynamic::Create(Mat(TEXT("M_RoadPaint")), Bridge);
    Worn->SetVectorParameterValue(TEXT("Color"), FLinearColor(.5f, .47f, .4f));
    Emit(Bridge,Lines,Worn,false);
    Emit(Bridge,Walks,Mat(TEXT("MI_Ground")),true);
    Emit(Bridge,Deck,Mat(TEXT("M_WetRoad")),true)->ComponentTags.Add("WetRoad");
    Bridge->Tags.Add("WeatherSurface");
    Emit(Bridge, Steel, Paint(Bridge, FLinearColor(.07f, .085f, .1f), .55f, .48f), false);
    Emit(Bridge, Piers, Mat(TEXT("MI_Granite")), true);
    Emit(Bridge, Rail, Paint(Bridge, FLinearColor(.03f, .032f, .035f), .6f, .4f), true);
    // A handful of real lights at the Cambridge end so the nearest standards light the snow and water.
    for (int32 K = 0; K < Spans; ++K)
        for (int32 S : {-1, 1})
        {
            const FVector Local(K * SpanLen + 40, S * 1050, 960);
            Lantern(W, Bridge->GetActorTransform().TransformPosition(Local), 900.f, 2400.f);
        }
}

// Memorial Drive passes under the bridge approach. The deck runs level over the river walk and the road to a landing
// on the campus side; a granite stair comes down toward the roof pad and a slip ramp turns south along the lawn.
static void Underpass(UWorld* W)
{
    constexpr double Y0 = -19280, Y1 = -17120, Mid = (Y0 + Y1) / 2, East = -13680, West = -14820, Foot = -24380, Top = 437;
    AActor* A = NewActor(W);
    A->Tags.Add("WeatherSurface");
    FMeshData Road, Walk, Stone, Joint, Steel, Rust, Rail, Lines;
    const FLinearColor Slush(0, 0, 0, 1);
    Road.Box({(CambridgeBank + West) / 2, Mid, 415}, {(West - CambridgeBank) / 2, 760, 22}, Slush);
    Road.Box({(West + East) / 2, Mid, 415}, {(East - West) / 2, (Y1 - Y0) / 2, 22}, Slush);
    for (int S : {-1, 1}) Walk.Box({(CambridgeBank + West) / 2, Mid + S * 920., 430}, {(West - CambridgeBank) / 2, 160, 26}, Slush);

    // Ashlar: courses 58 cm high with staggered uprights, drawn as raked joints on the face.
    auto Face = [&](const FVector2D& P, const FVector2D& Q, const FVector2D& Out, double Z0, TFunctionRef<double(double)> Cap)
    {
        const double Len = FVector2D::Distance(P, Q);
        const FVector2D D = (Q - P) / Len;
        auto Mark = [&](double T, double Z, double HalfT, double HalfZ)
        {
            const FVector2D C = P + D * T + Out * .1;
            Joint.Box(FVector(C, Z), {FMath::Abs(D.X) * HalfT + FMath::Abs(Out.X) * .15, FMath::Abs(D.Y) * HalfT + FMath::Abs(Out.Y) * .15, HalfZ});
        };
        int32 Row = 0;
        for (double Z = Z0; Z < Top; Z += 58, ++Row)
            for (double T = 0; T < Len; T += 116)
            {
                const double End = FMath::Min(T + 116, Len);
                if (Z > Z0 && FMath::Min(Cap(T), Cap(End)) > Z) Mark((T + End) / 2, Z, (End - T) / 2, .55);
                const double Up = T + (Row % 2 ? 58 : 8);
                if (Up < Len && Cap(Up) > Z + 58) Mark(Up, Z + 29, .55, 29);
            }
    };
    auto Flat = [](double H) { return [H](double) { return H; }; };
    // The two abutments that carry the spans: battered plinth, pilasters at the corners, a string course under the steel.
    auto Block = [&](double XA, double XB, double YA, double YB, double H)
    {
        const FVector C((XA + XB) / 2, (YA + YB) / 2, 0), R((XB - XA) / 2, (YB - YA) / 2, 0);
        Stone.Box({C.X, C.Y, (H - 30) / 2}, {R.X, R.Y, (H + 30) / 2});
        Stone.Box({C.X, C.Y, 12}, {R.X + 9, R.Y + 9, 34});
        Stone.Box({C.X, C.Y, H - 14}, {R.X + 11, R.Y + 11, 14});
        for (int I : {-1, 1})
            for (int J : {-1, 1}) Stone.Box({C.X + I * (R.X - 42), C.Y + J * (R.Y - 42), (H - 30) / 2}, {48, 48, (H + 30) / 2});
        for (int S : {-1, 1})
        {
            Face({XA, S > 0 ? YB : YA}, {XB, S > 0 ? YB : YA}, {0, double(S)}, 46, Flat(H - 30));
            Face({S > 0 ? XB : XA, YA}, {S > 0 ? XB : XA, YB}, {double(S), 0}, 46, Flat(H - 30));
        }
    };
    Block(-18860, -17480, Mid - 1040, Mid + 1040, 336);
    Block(West, East, Y0, Y1, 393);

    // Riveted girders over the walk and the road, braced across, with a deeper fascia beam on each side.
    const FVector2D Spans[] = {{-19985, -18850}, {-17490, West + 10}};
    for (const FVector2D& Sp : Spans)
    {
        const double C = (Sp.X + Sp.Y) / 2, H = (Sp.Y - Sp.X) / 2;
        for (int I = -4; I <= 4; ++I)
        {
            const double Y = Mid + I * 258., Deep = 27;
            Steel.Box({C, Y, 393 - Deep}, {H, 1.2, Deep});
            Steel.Box({C, Y, 391}, {H, 15, 2});
            Steel.Box({C, Y, 393 - 2 * Deep}, {H, 15, 2});
            for (double X = Sp.X + 110; X < Sp.Y - 40; X += 150) Steel.Box({X, Y, 393 - Deep}, {1.2, 13, Deep - 2});
            for (double X = Sp.X + 20; X < Sp.Y; X += 24)
                for (int S : {-1, 1}) Steel.Box({X, Y + S * 9., 393 - 2 * Deep - 2.6}, {1.6, 1.6, .9});
        }
        for (double X = Sp.X + 260; X < Sp.Y - 100; X += 450) Steel.Box({X, Mid, 368}, {1.2, 1032, 17});
        // A drain and a conduit slung between the beams.
        Rust.Tube({Sp.X, Mid + 390, 358}, {Sp.Y, Mid + 390, 354}, 9, 9, 14, true);
        Rust.Tube({Sp.X, Mid - 130, 372}, {Sp.Y, Mid - 130, 372}, 3, 3, 8, true);
    }
    for (int S : {-1, 1})
    {
        const double C = (CambridgeBank + West) / 2, H = (West - CambridgeBank) / 2, Y = Mid + S * 1078.;
        Steel.Box({C, Y, 388}, {H, 3, 58});
        for (double Z : {332., 444.}) Steel.Box({C, Y + S * 5., Z}, {H, 10, 3});
        for (double X = CambridgeBank + 130; X < West; X += 130) Steel.Box({X, Y + S * 5., 388}, {1.6, 7, 54});
        Stone.Box({C, Y + S * 2., 452}, {H, 20, 6});
    }

    // The landing's own edge: a dressed string course that hides the slab.
    for (int S : {-1, 1}) Stone.Box({(West + East) / 2, S > 0 ? Y1 : Y0, 414}, {(East - West) / 2 + 9, 9, 26});
    Stone.Box({East, Mid, 414}, {9, (Y1 - Y0) / 2, 26});

    // The slip ramp: a wedge of the same stone, coped and railed.
    const double Run = Y0 - Foot;
    auto Height = [&](double Y) { return FMath::Lerp(-4., Top, (Y - Foot) / Run); };
    {
        const FVector Nn = FVector(0, -(Top + 4), Run).GetSafeNormal();
        auto V = [&](double X, double Y) { return Road.Vert({X, Y, Height(Y)}, Nn, Slush); };
        constexpr int32 N = 12;
        for (int32 I = 0; I < N; ++I)
        {
            const double YA = Y0 - Run * I / N, YB = Y0 - Run * (I + 1) / N;
            Road.Quad(V(East, YA), V(West, YA), V(West, YB), V(East, YB));
            Road.Quad(V(East, YB), V(West, YB), V(West, YA), V(East, YA));
        }
        for (int S : {-1, 1})
        {
            const double X = S > 0 ? East : West;
            const FVector Side(S, 0, 0);
            auto P = [&](double Y, double Z) { return Stone.Vert({X, Y, Z}, Side); };
            Stone.Quad(P(Y0, -30), P(Y0, Top), P(Foot, -4), P(Foot, -30));
            Stone.Quad(P(Foot, -30), P(Foot, -4), P(Y0, Top), P(Y0, -30));
            Face({X, Y0}, {X, Foot}, FVector2D(S, 0), 46, [&](double T) { return Height(Y0 - T) - 16; });
            for (int32 I = 0; I < 34; ++I)      // coping, stone by stone down the slope
            {
                const double YA = Y0 - Run * I / 34;
                Stone.Tube({X - S * 8., YA - 1, Height(YA) + 4}, {X - S * 8., YA - 149, Height(YA - 149) + 4}, 17, 17, 4, true);
            }
        }
        Road.Box({(-15235 + East) / 2, Foot - 430, -14}, {(East + 15235) / 2, 440, 12.5}, Slush);
    }

    // Twenty-six granite steps between cheek walls, facing the flight that climbs to the roof pad.
    constexpr double SX = -14200, Lowest = -16340;
    for (int32 I = 0; I < 26; ++I)
    {
        const double Z = -6 + (I + 1) * 443. / 26, Y = Lowest - 30 * I - 15;
        Stone.Box({SX, Y, (Z - 24) / 2}, {240, 15, (Z + 24) / 2});
        Stone.Box({SX, Y + 1.5, Z - 2.5}, {240, 16.5, 2.4});
        for (int S : {-1, 1}) Stone.Box({SX + S * 258., Y, (Z - 8) / 2}, {18, 15, (Z + 40) / 2});
    }

    // Rails: deck edges, landing, ramp and stair.
    auto Guard = [&](const FVector& P, const FVector& Q)
    {
        const FVector Up(0, 0, 1);
        const double Len = FVector::Dist(P, Q);
        const int32 N = FMath::Max(1, FMath::RoundToInt32(Len / 250));
        for (double H : {30., 66., 104.}) Rail.Tube(P + Up * H, Q + Up * H, H > 100 ? 5 : 2.6, H > 100 ? 5 : 2.6, 10, true);
        for (int32 I = 0; I <= N; ++I) Rail.Box(FMath::Lerp(P, Q, double(I) / N) + Up * 50, {4, 4, 55});
    };
    for (int S : {-1, 1}) Guard({CambridgeBank, Mid + S * 1078., 456}, {West, Mid + S * 1078., 456});
    Guard({East - 12, Y1 - 10, Top}, {East - 12, Y0, Top});
    Guard({West, Y1 - 12, Top}, {SX - 262, Y1 - 12, Top});
    Guard({SX + 262, Y1 - 12, Top}, {East - 12, Y1 - 12, Top});
    for (double X : {West + 8, East - 8}) Guard({X, Y0, Top + 6}, {X, Foot, 2});
    for (int S : {-1, 1}) Guard({SX + S * 258., Y1 - 5, Top + 12}, {SX + S * 258., Lowest - 10, 20});

    // Lane paint carried over from the bridge, and the edge lines of the ramp.
    for (int S : {-1, 1})
    {
        for (double X = CambridgeBank + 200; X < West - 100; X += 660) Lines.Box({X, Mid + S * 380., 437.6}, {148, 6, .5});
        Lines.Box({(CambridgeBank + West) / 2, Mid + S * 12., 437.6}, {(West - CambridgeBank) / 2, 5, .5});
    }
    auto* Worn = UMaterialInstanceDynamic::Create(Mat(TEXT("M_RoadPaint")), A);
    Worn->SetVectorParameterValue(TEXT("Color"), FLinearColor(.5f, .47f, .4f));
    Emit(A, Road, Mat(TEXT("M_WetRoad")), true)->ComponentTags.Add("WetRoad");
    Emit(A, Walk, Mat(TEXT("MI_Ground")), true);
    Emit(A, Stone, Mat(TEXT("MI_Granite")), true);
    Emit(A, Joint, Paint(A, {.03f, .028f, .025f}, 0, 1), false);
    // Bridge green, long overdue for the painters: chalked, streaked and coming off in scabs.
    auto* Chalk = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Interior")), A);
    if (Chalk)
    {
        Chalk->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.075f, .1f, .088f));
        for (const auto& P : {TPair<const TCHAR*, float>(TEXT("Desaturate"), 1), {TEXT("Metallic"), .1f}, {TEXT("RoughnessScale"), 1.1f}, {TEXT("TileSize"), 120},
                {TEXT("NormalStrength"), .8f}, {TEXT("GrimeStrength"), 1}, {TEXT("GrimeTile"), 170}, {TEXT("GrimeBlur"), 1}, {TEXT("KickStrength"), 0}})
            Chalk->SetScalarParameterValue(P.Key, P.Value);
    }
    Emit(A, Steel, Chalk, false);
    Emit(A, Rust, Mat(TEXT("MI_RustyMetal")), false);
    Emit(A, Rail, Paint(A, {.03f, .032f, .035f}, .6f, .4f), true);
    Emit(A, Lines, Worn, false);
    for (int S : {-1, 1}) Sign(A, {(-17490. + West) / 2, Mid + S * 1096., 388}, S > 0 ? 90 : -90, TEXT("CLEARANCE   11'-0\""), 34);
}

// ------------------------------------------------------------------ the grounds between the buildings and the river
// Lawns with worn edges, walks to every door the story uses, clipped evergreens along the walls and a double
// row of planes on the verge, laid out from the survey and photographs of the Memorial Drive front.
void Grounds(UWorld* W)
{
    struct FWalk { FVector2D A, B; double Half; };
    const FWalk Walks[] = {
        {{-15300, 0}, {-12600, 0}, 330},                                   // the great walk up from the drive
        {{-13500, -31000}, {-13500, -9100}, 105}, {{-13500, 13900}, {-13500, 33000}, 105},
        {{-14200, 13000}, {-14200, 14050}, 260}, {{-15300, 14050}, {-13500, 14050}, 170},
        {{-14200, 11000}, {-14200, 9950}, 260}, {{-15300, 9950}, {-13900, 9950}, 170},
        {{-14200, -8150}, {-14200, -9200}, 450}, {{-15300, -9200}, {-13500, -9200}, 200},
        {{-14200, -2650}, {-14200, -1700}, 450}, {{-15300, -1700}, {-13900, -1700}, 200},
        {{-14200, -15950}, {-14200, -17100}, 300}, {{-15300, -17100}, {-13500, -17100}, 220},
        {{-15300, 21500}, {-11500, 21500}, 160}, {{-15300, 26400}, {-13100, 26400}, 220},
        {{-15300, -20800}, {-13500, -20800}, 170}};
    auto Paved = [&](double X, double Y)
    {
        double Best = 1e9;
        for (const FWalk& K : Walks)
        {
            const FVector2D P(X, Y), D = K.B - K.A;
            const double T = FMath::Clamp(((P - K.A) | D) / D.SizeSquared(), 0., 1.);
            Best = FMath::Min(Best, FVector2D::Distance(P, K.A + D * T) - K.Half);
        }
        return Best;
    };
    // Poured walks with sawn joints, a hair above the turf.
    {
        AActor* A = NewActor(W);
        FMeshData Slab, Joint;
        for (const FWalk& K : Walks)
        {
            const FVector2D Lo(FMath::Min(K.A.X, K.B.X), FMath::Min(K.A.Y, K.B.Y)), Hi(FMath::Max(K.A.X, K.B.X), FMath::Max(K.A.Y, K.B.Y));
            const bool bX = Hi.X - Lo.X > Hi.Y - Lo.Y;
            const FVector2D C = (Lo + Hi) / 2, H = (Hi - Lo) / 2 + (bX ? FVector2D(0, K.Half) : FVector2D(K.Half, 0));
            Slab.Box(FVector(C, -13), FVector(H, 7), FLinearColor(0, 0, 0, 1));
            const double Len = bX ? H.X : H.Y, Wide = bX ? H.Y : H.X, Pitch = Wide > 240 ? 300 : 152;
            for (double T = -Len + Pitch; T < Len; T += Pitch)
                Joint.Box(FVector(C + (bX ? FVector2D(T, 0) : FVector2D(0, T)), -5.9), bX ? FVector(.7, Wide, .1) : FVector(Wide, .7, .1));
            if (Wide > 240) for (int S : {-1, 1}) Joint.Box(FVector(C + (bX ? FVector2D(0, S * Wide / 3) : FVector2D(S * Wide / 3, 0)), -5.9), bX ? FVector(Len, .7, .1) : FVector(.7, Len, .1));
        }
        Emit(A, Slab, Mat(TEXT("MI_Ground")), true);
        Emit(A, Joint, Paint(A, {.018f, .017f, .016f}, 0, .95f), false);
    }
    // Where something else already owns the ground.
    const FBox2D Holes[] = {FBox2D({-14700, -8230}, {-13700, -2570}), FBox2D({-15020, 10950}, {-13380, 13050}), FBox2D({-15160, -14960}, {-13240, -12440})};
    auto Lay = [&](double X0, double X1, double Y0, double Y1, double Step, bool bWalks)
    {
        const int32 NX = FMath::CeilToInt32((X1 - X0) / Step), NY = FMath::CeilToInt32((Y1 - Y0) / Step);
        auto Noise = [](double X, double Y) { return double(FMath::PerlinNoise2D(FVector2D(X, Y))); };
        FMeshData M;
        TArray<double> H;
        H.SetNumUninitialized((NX + 1) * (NY + 1));
        auto Pt = [&](int32 I, int32 J) { return FVector2D(FMath::Min(X0 + I * Step, X1), FMath::Min(Y0 + J * Step, Y1)); };
        for (int32 I = 0; I <= NX; ++I)
            for (int32 J = 0; J <= NY; ++J)
            {
                const FVector2D P = Pt(I, J);
                const double D = bWalks ? Paved(P.X, P.Y) : 1e4;
                const double Rim = FMath::Min(FMath::Min(P.X - X0, X1 - P.X) / 160, 1.);
                const double Turf = -6 + Rim * (3.5 + 5 * Noise(P.X / 900, P.Y / 900) + 2 * Noise(P.X / 260, P.Y / 260));
                H[I * (NY + 1) + J] = FMath::Lerp(-9., Turf, FMath::SmoothStep(-20., 60., D));
            }
        for (int32 I = 0; I <= NX; ++I)
            for (int32 J = 0; J <= NY; ++J)
            {
                const FVector2D P = Pt(I, J);
                auto At = [&](int32 A, int32 B) { return H[FMath::Clamp(A, 0, NX) * (NY + 1) + FMath::Clamp(B, 0, NY)]; };
                const double D = bWalks ? Paved(P.X, P.Y) + 14 * Noise(P.X / 70, P.Y / 70) : 1e4;
                M.Vert(FVector(P.X, P.Y, At(I, J)), FVector((At(I - 1, J) - At(I + 1, J)) / (2 * Step), (At(I, J - 1) - At(I, J + 1)) / (2 * Step), 1).GetSafeNormal(),
                       FLinearColor(1, (bDayOne ? .3 : 1) * FMath::Clamp(.22 + .4 * Noise(P.X / 410, P.Y / 350) + .5 * (1 - FMath::SmoothStep(0., 130., D)), 0., 1.),
                                    (bDayOne ? .3 : 1) * FMath::Clamp(.3 + .5 * Noise(P.X / 700, P.Y / 640) + .25 * Noise(P.X / 180, P.Y / 150), 0., 1.), 1));
            }
        for (int32 I = 0; I < NX; ++I)
            for (int32 J = 0; J < NY; ++J)
            {
                const FVector2D C = (Pt(I, J) + Pt(I + 1, J + 1)) / 2;
                bool bSkip = false;
                for (const FBox2D& B : Holes) bSkip |= B.IsInside(C);
                if (bSkip) continue;
                const int32 A = I * (NY + 1) + J;
                M.Quad(A, A + NY + 1, A + NY + 2, A + 1);
            }
        AActor* Owner = NewActor(W);
        Owner->Tags.Add("WeatherSurface");
        auto* Turf = Emit(Owner, M, Mat(TEXT("M_CourtGround")), true);
        Turf->ComponentTags.Add("WetRoad");
        if (bDayOne) if (auto* Mown = Turf->CreateDynamicMaterialInstance(0)) Mown->SetScalarParameterValue(TEXT("Lush"), 1);
    };
    // The verge in lengths, so distant ones can be culled; the river lawn; the yards behind the street front.
    for (double Y = -30000; Y < 33000; Y += 9000) Lay(-14840, -13150, Y, Y + 9000, 60, true);
    for (double Y = -36000; Y < 36000; Y += 12000) Lay(-18950, -17350, Y, Y + 12000, 100, false);
    for (int S : {-1, 1})
        for (int I = 0; I < 3; ++I)
            Lay(-13150, 3000, S > 0 ? 5560 + I * 9000 : -14600 - I * 9000, S > 0 ? 14600 + I * 9000 : -5560 - I * 9000, 300, false);

    FRandomStream R(1865);
    UMaterialInterface* Bark = Mat(TEXT("MI_Bark"));
    auto Clear = [&](double X, double Y, double Room)
    {
        if (Paved(X, Y) < Room) return false;
        for (const FBox2D& B : Holes) if (B.ExpandBy(Room).IsInside(FVector2D(X, Y))) return false;
        // The bridge landing, its stair and the slip ramp.
        if (FBox2D({-14860, -25300}, {-13640, -16300}).ExpandBy(Room).IsInside(FVector2D(X, Y))) return false;
        return FMath::Abs(Y + 18200) > 1500 || X > -14600;
    };
    for (double Y = -28000; Y < 31000; Y += 1150)
    {
        const double X = -14520 + R.FRandRange(-60, 60), At = Y + R.FRandRange(-120, 120);
        if (Clear(X, At, 150)) GrowTree(W, {X, At, -10}, R, 6, R.FRandRange(1.05f, 1.35f), Bark);
    }
    // Evergreens clipped for a hundred years and left alone for six weeks: sprigs of scanned ivy packed on a mound.
    TArray<FTransform> Sprigs[4], Tufts[3], Litter[3], Weeds[4];
    for (double Y = -26000; Y < 30000; Y += R.FRandRange(150, 235))
    {
        const double X = -13235 + R.FRandRange(-12, 12);
        if (FMath::Abs(Y) < 5650 || !Clear(X, Y, 70)) continue;
        const double Rad = R.FRandRange(62, 96), Tall = Rad * R.FRandRange(1.05, 1.5);
        for (int32 K = 0; K < 26; ++K)
        {
            const double A = R.FRandRange(0, 2 * PI), E = FMath::Acos(R.FRandRange(-.05, 1));
            const FVector Out(FMath::Cos(A) * FMath::Sin(E), FMath::Sin(A) * FMath::Sin(E), FMath::Cos(E));
            FRotator Turn = FRotationMatrix::MakeFromZX(Out, FVector(R.GetUnitVector())).Rotator();
            Sprigs[K % 4].Emplace(Turn, FVector(X, Y, -8 + Tall * .1) + FVector(Out.X * Rad, Out.Y * Rad, Out.Z * Tall), FVector(R.FRandRange(1.1f, 1.9f)));
        }
    }
    for (int32 K = 0; K < 190000; ++K)
    {
        const bool bRiver = K % 5 < 2;
        const double X = bRiver ? R.FRandRange(-18900, -17400) : R.FRandRange(-14800, -13200), Y = R.FRandRange(-27000, 30000);
        if (!bRiver && !Clear(X, Y, 8)) continue;
        const double Patch = FMath::PerlinNoise2D(FVector2D(X, Y) / 520.) + .5;
        if (R.FRand() < Patch) Tufts[K % 3].Emplace(FRotator(0, R.FRandRange(0, 360), 0), FVector(X, Y, -8), FVector(R.FRandRange(.35f, .7f) * (R.FRand() < .12f ? 1.7f : 1.f)));
        if (K % 48 == 0) Litter[(K / 48) % 3].Emplace(FRotator(0, R.FRandRange(0, 360), 0), FVector(X + R.FRandRange(-60, 60), Y, -6), FVector(R.FRandRange(.6f, 1.1f)));
    }
    for (int32 K = 0; K < 1500; ++K)      // weeds in the kerb line and along the walls
    {
        const double X = K % 3 ? (K % 2 ? -15262 : -17338) : -13175, Y = R.FRandRange(-27000, 30000);
        if (X > -14000 && FMath::Abs(Y) < 5600) continue;
        Weeds[K % 4].Emplace(FRotator(0, R.FRandRange(0, 360), 0), FVector(X, Y, X > -14000 ? -7 : -11), FVector(R.FRandRange(.5f, 1.1f)));
    }
    const TCHAR* V[] = {TEXT("VarA"), TEXT("VarB"), TEXT("VarC"), TEXT("VarD")};
    for (int32 K = 0; K < 4; ++K)
    {
        if (auto* M = Mega(TEXT("english_ivy_rkeit"), V[K])) Scatter(W, M, Sprigs[K], 9000, true);
        if (auto* M = Mega(TEXT("curbside_weeds_uldlfcwja"), V[K])) Scatter(W, M, Weeds[K], 5000, false);
        if (K == 3) break;
        if (auto* M = Mega(TEXT("grass_clumps_qmbr2"), V[K])) Scatter(W, M, Tufts[K], 6000, false);
        if (auto* M = Mega(TEXT("dead_leaves_rbtpo"), V[K])) Scatter(W, M, Litter[K], 4500, false);
    }
}

// Memorial Drive on the forty-fourth day: iron in the road, leaves in the gutters, and what the evacuation left.
void Drive(UWorld* W)
{
    FRandomStream R(1927);
    AActor* A = NewActor(W);
    // --- Castings: manhole covers in the lanes, grated basins in the gutter with a broken-out collar.
    FMeshData Iron, Dark;
    for (double Y = -30000; Y < 31000; Y += R.FRandRange(2300, 4200))
    {
        const FVector C(-16300 + (R.FRand() < .5f ? -1 : 1) * R.FRandRange(180, 760), Y, -12);
        const FVector2D Ring[] = {{41, -.5}, {41, .5}, {34, .7}, {33.4, .1}, {32.8, .1}, {32.2, .55}, {.5, .55}};
        Iron.Lathe(C, Ring, 40);
        for (int32 I = -4; I <= 4; ++I)
            for (int32 J = -4; J <= 4; ++J)
                if (I * I + J * J < 17) Iron.Box(C + FVector(I * 6.6, J * 6.6, .7), {2.1, 2.1, .32});
    }
    for (double Y = -29500; Y < 31000; Y += 2900)
        for (double X : {-15292., -17308.})
        {
            Dark.Box({X, Y, -11.9}, {25, 36, .25});
            for (int32 I = -6; I <= 6; ++I) Iron.Box({X, Y + I * 5.3, -11.4}, {22, 1.3, .5});
            for (int S : {-1, 1}) { Iron.Box({X + S * 23., Y, -11.3}, {2.4, 37, .6}); Iron.Box({X, Y + S * 36., -11.3}, {25, 2.4, .6}); }
        }
    Emit(A, Dark, Paint(A, {.004f, .004f, .004f}, 0, 1), false);
    Emit(A, Iron, Paint(A, {.055f, .048f, .042f}, .75f, .58f), false);

    // --- Leaves blown into both gutters and left there, deepest where something stopped them.
    TArray<FTransform> Leaves[3];
    for (int32 K = 0; K < 5200; ++K)
    {
        const double Y = R.FRandRange(-28000, 30000);
        const double Drift = FMath::Clamp(FMath::PerlinNoise1D(Y / 640.) * 1.5 + .55, .05, 1.);
        if (R.FRand() > Drift) continue;
        const int32 S = K & 1 ? 1 : -1;
        const double X = -16300 + S * (1036 - 130 * Drift * FMath::Square(R.FRand()));
        Leaves[K % 3].Emplace(FRotator(R.FRandRange(-4, 4), R.FRandRange(0, 360), R.FRandRange(-4, 4)), FVector(X, Y, -11.5 + 2.5 * R.FRand() * Drift), FVector(R.FRandRange(.6f, 1.25f)));
    }
    const TCHAR* V[] = {TEXT("VarA"), TEXT("VarB"), TEXT("VarC")};
    for (int32 K = 0; K < 3; ++K)
        if (auto* M = Mega(TEXT("dead_leaves_rbtpo"), V[K])) Scatter(W, M, Leaves[K], 5000, false);

    // --- The evacuation. The middle of each roadway stays walkable: that is how the column went.
    UStaticMesh* Barrier = Mega(TEXT("concrete_barrier_tlirffpfa"));
    UStaticMesh* Sandbag = Mega(TEXT("sandbag_barrier_udtvegsfa"));
    UStaticMesh* Drum = Mega(TEXT("rusty_metal_barrel_ui1maewga"));
    UStaticMesh* Tire = Mega(TEXT("industrial_sawmill_vehicle_tire_rubber_weathered_01_yc2kdcsqx"));
    UStaticMesh* Cone = Mega(TEXT("traffic_cone_uhrhabqfa"));
    UStaticMesh* Bag = Mega(TEXT("trash_bag_vdkiejjga"));
    UStaticMesh* Carton = Mega(TEXT("cardboard_box_tihmcgqva"));
    UStaticMesh* DeadTree = Mega(TEXT("dead_tree_qletl"));
    UStaticMesh* Case = Prop(TEXT("vintage_suitcase"));
    const double Lane = -16440;       // clear by a metre and a half either side
    // Two roadblocks, staggered so that a car had to crawl through.
    for (double Y : {-9900., 16900.})
    {
        Row(W, Barrier, {-17290, Y, -12}, {-16680, Y, -12}, R);
        Row(W, Barrier, {-16160, Y + 60, -12}, {-15300, Y + 60, -12}, R);
        Row(W, Sandbag, {-17150, Y + 300, -12}, {-16760, Y + 300, -12}, R, 0);
        Place(W, Drum, {-16060, Y + 190, -12}, FRotator(0, 40, 0), true);
        Place(W, Drum, {-15985, Y + 150, -12}, FRotator(0, 140, 0), true);
        for (int32 K = 0; K < 7; ++K)
        {
            const bool bDown = R.FRand() < .45f;
            Place(W, Cone, {Lane + (K % 2 ? 230 : -230) + R.FRandRange(-25, 25), Y - 260 - K * 170, -12}, bDown ? FRotator(0, R.FRandRange(0, 360), 88) : FRotator(0, R.FRandRange(0, 360), 0), false);
        }
    }
    // Luggage dropped in a thinning trail from each block back toward the court.
    for (int32 K = 0; K < 54; ++K)
    {
        const double T = FMath::Square(R.FRand());
        const double Y = K % 2 ? -9500 + T * 8800 : 16500 - T * 13500;
        double X = R.FRandRange(-17250, -15340);
        if (FMath::Abs(X - Lane) < 170) X += X < Lane ? -170 : 170;
        UStaticMesh* M = K % 7 < 2 ? Case : K % 7 < 5 ? Bag : Carton;
        Place(W, M, {X, Y, -12}, FRotator(0, R.FRandRange(0, 360), M == Case && R.FRand() < .75f ? 90 : 0), false, M == Case ? R.FRandRange(.7f, 1.05f) : R.FRandRange(.85f, 1.1f));
    }
    for (int32 K = 0; K < 9; ++K)
        Place(W, Tire, {K % 2 ? -15390. : -17200., -26000 + K * 6100 + R.FRandRange(-900, 900), -12}, FRotator(0, R.FRandRange(0, 360), 0), true);
    // --- Under the bridge: the only dry ground on the drive, and somebody's address until it was not.
    {
        FRandomStream U(1890);
        UStaticMesh* Pallet = Mega(TEXT("industrial_junkyard_storage_pallet_wood_tarp_xiwcfassc"));
        UStaticMesh* Ash = Mega(TEXT("burnt_firewood_ti2laacqx"));
        Place(W, Pallet, {-14960, -17430, -6}, FRotator(0, 92, 0), true);
        Place(W, Pallet, {-14970, -17770, -6}, FRotator(0, 86, 0), true);
        for (int32 K = 0; K < 13; ++K)
        {
            UStaticMesh* M = K % 5 == 0 ? Case : K % 2 ? Carton : Bag;
            const double X = U.FRandRange(-15130, -14880), Y = -18170 + K * 72. + U.FRandRange(-25, 25), Turn = U.FRandRange(0, 360);
            const float Size = U.FRandRange(.8f, 1.05f);
            if (FMath::Abs(Y + 17430) > 125 && FMath::Abs(Y + 17770) > 125) Place(W, M, {X, Y, -6}, FRotator(0, Turn, 0), false, Size);
        }
        Place(W, Drum, {-15560, -18060, -12}, FRotator(0, 75, 0), true);
        Place(W, Drum, {-15590, -18900, -12}, FRotator(0, 20, 88), true);
        for (int32 K = 0; K < 3; ++K) Place(W, Ash, {-15470 + K * 34., -18480 + K * 21., -12}, FRotator(0, K * 77., 0), false, 1.5f);
        Place(W, Tire, {-15540, -18560, -12}, FRotator(0, 10, 0), true);
        Place(W, Tire, {-15400, -18380, -12}, FRotator(0, 60, 0), true);
        Sign(A, {-14834, -18300, 205}, 180, TEXT("9 OF US\nKNOCK TWICE"), 44, FColor(92, 88, 78));
        Sign(A, {-14834, -18960, 170}, 180, TEXT("DONT KNOCK"), 58, FColor(88, 12, 8));
        Stamp(W, TEXT("blood_stain_shdvfihc"), {-15000, -18640, 90}, {1, 0, 0}, 62, 15);
        Stamp(W, TEXT("blood_stain_sg3bdgoc"), {-15080, -18600, 60}, FVector::DownVector, 95, 60);
        const TCHAR* Wet[] = {TEXT("leakage_tcumebvc"), TEXT("industrial_decal_leak_02_tdlodebc"), TEXT("subtle_leakage_tdiledyc")};
        for (int32 K = 0; K < 11; ++K)
        {
            const double Y = -19200 + K * 200. + U.FRandRange(-40, 40);
            Stamp(W, Wet[K % 3], {-15300, Y, 285}, {1, 0, 0}, U.FRandRange(55, 100), 0);
            Stamp(W, Wet[(K + 1) % 3], {-17000, Y, 250}, {-1, 0, 0}, U.FRandRange(55, 100), 0);
            Stamp(W, Wet[(K + 2) % 3], {-19300, Y, 250}, {1, 0, 0}, U.FRandRange(55, 100), 0);
        }
        for (int32 K = 0; K < 24; ++K)
            Stamp(W, Wet[K % 3], {-15600, -19500 - K * 170., FMath::Max(60., 330 - K * 14.)}, {1, 0, 0}, U.FRandRange(45, 80), 0);
        for (int32 K = 0; K < 4; ++K)
            Stamp(W, TEXT("moss_patch_tjxpndh"), {K % 2 ? -17000. : -19300., -19000 + K * 480., 30}, {K % 2 ? -1. : 1., 0, 0}, 70, 0);
    }
    // A plane came down across the river lanes in the storms.
    Place(W, DeadTree, {-17180, 8700, -12}, FRotator(0, 68, 0), true, 1.3f);

    // --- Wear that only shows close up.
    const TCHAR* Marks[] = {TEXT("oil_stain_sdfplbi"), TEXT("asphalt_crack_rmopu2p2"), TEXT("tire_tracks_on_mud_seymxkg"), TEXT("asphalt_crack_rmopu2p2"),
                            TEXT("fallen_leaves_sksrbch"), TEXT("oil_stain_sdfplbi"), TEXT("maple_leaves_slxobeo"), TEXT("mud_splash_vlpgefpv")};
    for (int32 K = 0; K < 110; ++K)
        Stamp(W, Marks[K % 8], {R.FRandRange(-17250, -15350), R.FRandRange(-17000, 27000), 300}, FVector::DownVector, R.FRandRange(70, 190), R.FRandRange(0, 360));
    const TCHAR* Blood[] = {TEXT("blood_stain_sg3bdgoc"), TEXT("blood_stain_shdvfihc"), TEXT("blood_stain_sheadaac")};
    for (int32 K = 0; K < 16; ++K)
        Stamp(W, Blood[K % 3], {R.FRandRange(-17000, -15600), (K % 2 ? -9900 : 16900) + R.FRandRange(-1500, 1500), 300}, FVector::DownVector, R.FRandRange(50, 130), R.FRandRange(0, 360));

    // --- The two walks. Nobody has swept since the evacuation: leaves bank up against the railing and the lawn edge,
    // weeds have the slab joints, and the concrete carries six weeks of rain and feet. Joints as poured in the riverbank.
    TArray<FTransform> Bank[3], Sprout[4];
    for (int32 K = 0; K < 15000; ++K)
    {
        const double Y = R.FRandRange(-17000, 30000);
        const double Drift = FMath::Clamp(FMath::PerlinNoise1D(Y / 420. + 31) * 1.7 + .42, .04, 1.);
        if (R.FRand() > Drift || FMath::Abs(Y - 26000) < 420) continue;
        const double In = FMath::Square(R.FRand());
        const double X = K % 9 == 0 ? R.FRandRange(-19900, -18970) : K % 3 == 0 ? -18962 - 150 * Drift * In : K % 3 == 1 ? -19952 + 230 * Drift * In
            : Y < -8300 || Y > -2500 ? (K & 1 ? -14850 - 90 * In : -15236 + 90 * In) : -18962 - 200 * In;
        const double Floor = X > -16000 ? -6 : -4;
        Bank[K % 3].Emplace(FRotator(R.FRandRange(-6, 6), R.FRandRange(0, 360), R.FRandRange(-6, 6)), FVector(X, Y, Floor + .4 + 2.2 * R.FRand() * Drift), FVector(R.FRandRange(.55f, 1.15f)));
    }
    for (int32 K = 0; K < 1500; ++K)
    {
        const double Joint = -33000 + 300. * R.RandRange(54, 209);
        const bool bAcross = K % 3 == 0;
        const double X = K % 4 == 3 ? -19956 : bAcross ? R.FRandRange(-19930, -18970) : -19450 + 167 * (K & 1 ? 1 : -1);
        const double Y = bAcross ? Joint : R.FRandRange(-16800, 29700);
        if (FMath::PerlinNoise2D(FVector2D(X, Y) / 700.) < -.05 || FMath::Abs(Y - 26000) < 260) continue;
        Sprout[K % 4].Emplace(FRotator(0, R.FRandRange(0, 360), 0), FVector(X, Y, -4), FVector(R.FRandRange(.22f, .55f)));
    }
    for (int32 K = 0; K < 4; ++K)
    {
        if (auto* M = Mega(TEXT("curbside_weeds_uldlfcwja"), K == 3 ? TEXT("VarD") : V[K])) Scatter(W, M, Sprout[K], 4500, false);
        if (K < 3) if (auto* M = Mega(TEXT("dead_leaves_rbtpo"), V[K])) Scatter(W, M, Bank[K], 4500, false);
    }
    const TCHAR* Walked[] = {TEXT("asphalt_crack_rmopu2p2"), TEXT("scattered_leaves_tbzmqvl"), TEXT("mud_splash_vlpgefpv"), TEXT("maple_leaves_slxobeo"), TEXT("oil_stain_sdfplbi")};
    for (int32 K = 0; K < 90; ++K)
        Stamp(W, Walked[K % 5], {K % 4 ? R.FRandRange(-19880, -19020) : R.FRandRange(-15200, -14890), R.FRandRange(-15000, 29000), 200}, FVector::DownVector, R.FRandRange(60, 150), R.FRandRange(0, 360));
    // What people put down when they were told one bag each, at the end of the pavilion's queue.
    for (int32 K = 0; K < 13; ++K)
    {
        UStaticMesh* M = K % 3 == 0 ? Case : K % 3 == 1 ? Bag : Carton;
        Place(W, M, {-19040 - 60. * (K % 2) - R.FRandRange(0, 40), 24100 - K * 260 + R.FRandRange(-90, 90), -4}, FRotator(0, R.FRandRange(0, 360), M == Case && K % 2 ? 90 : 0), false, R.FRandRange(.8f, 1.05f));
    }
}

// The streamer sizes textures from mesh UVs. Scans projected in world space have none it can see, so it left them a few
// mips short and the ground went soft underfoot. Those, and the thin foliage cards, are kept whole.
void Sharpen()
{
    int32 Kept = 0;
    for (TObjectIterator<UTexture2D> It; It; ++It)
    {
        const FString Path = It->GetPathName();
        if (!Path.Contains(TEXT("/Hero/Textures/")) && !Path.Contains(TEXT("/T_T_")) && !Path.Contains(TEXT("grass_clumps"))
            && !Path.Contains(TEXT("curbside_weeds")) && !Path.Contains(TEXT("DoorWood"))) continue;
        It->bForceMiplevelsToBeResident = true;
        It->bIgnoreStreamingMipBias = true;
        ++Kept;
    }
    UE_LOG(LogTemp, Display, TEXT("Sharpen: %d world-space scans held at full resolution"), Kept);
    UE_LOG(LogTemp, Display, TEXT("Bake: %d scenery meshes from Nanite, %d built on the spot"), Bake::Hits, Bake::Misses);
}

// The two buildings of the campaign that are not MIT's: the Field School annex and the evacuation deck. Built plain by
// Stations(); this is the skin that makes them somebody's work. Nothing here narrows a door or a stair.
void Annexes(UWorld* W)
{
    FRandomStream R(404);
    AActor* A = NewActor(W);
    FMeshData Brick, Stone, Steel, Dark, Boards, Rust, Form, Yellow;
    auto Out = [](int S) { return FRotationMatrix::MakeFromZX(FVector(S, 0, 0), FVector(0, 0, 1)).Rotator(); };

    // --- Field School. Outer faces: X -14200 +- 830, Y 12000 +- 1043.
    const FVector C(-14200, 12000, 0);
    for (int S : {-1, 1})
    {
        const double X = C.X + S * 833;
        Brick.Box({X, C.Y, 49}, {3, 1046, 56});
        Brick.Box({X, C.Y, 324.5}, {3, 1046, 45.5});
        if (S > 0) Brick.Box({X, C.Y, 192}, {3, 1046, 88});
        Stone.Box({X + S * 2, C.Y, 10}, {7, 1052, 18});
        Stone.Box({X + S * 3, C.Y, 103}, {8, 1050, 4.5});
        Stone.Box({X + S * 2, C.Y, 284}, {6, 1050, 7});
        for (int32 I = -5; I <= 5; ++I)
        {
            if (S < 0) Brick.Box({X, C.Y + 202 * I, 192}, {3, 12, 88});
            else Brick.Box({X + 5, C.Y + 202 * I, 192}, {5, 20, 82});
        }
        // Ends, either side of the doors.
        const double Y = C.Y + S * 1046;
        for (int J : {-1, 1})
        {
            Brick.Box({C.X + J * 500, Y, 182}, {330, 3, 189});
            Stone.Box({C.X + J * 504, Y + S * 2, 10}, {334, 7, 18});
            Stone.Box({C.X + J * 176, Y + S * 3, 130}, {9, 6, 138});
            Rust.Tube({C.X + J * 818, Y + S * 11, -6}, {C.X + J * 818, Y + S * 11, 372}, 5, 5, 12, true);
            for (double Z : {60., 190., 320.}) Rust.Box({C.X + J * 818, Y + S * 8, Z}, {8, 5, 2});
            // Tie rods holding the canopy.
            Steel.Tube({C.X + J * 190, Y + S * 128, 266}, {C.X + J * 190, Y + S * 4, 364}, 1.6, 1.6, 8, false);
        }
        Brick.Box({C.X, Y, 322}, {172, 3, 50});
        Steel.Box({C.X, Y + S * 68, 263}, {212, 68, 3});
        Steel.Box({C.X, Y + S * 135, 260}, {214, 3, 8});
        for (int J : {-1, 1}) Steel.Box({C.X + J * 213, Y + S * 68, 260}, {3, 68, 8});
        // Parapet and coping.
        Brick.Box({C.X, C.Y + S * 1068, 428}, {850, 12, 22});
        Brick.Box({C.X + S * 850, C.Y, 428}, {12, 1080, 22});
        Stone.Box({C.X, C.Y + S * 1068, 453}, {872, 19, 4});
        Stone.Box({C.X + S * 850, C.Y, 453}, {19, 1087, 4});
    }
    // Steel windows on the road side; some panes boarded from outside in the first week, in a hurry.
    for (int32 I = 0; I < 10; ++I)
    {
        const double Y = C.Y + 202 * (I - 4.5), X = C.X - 824;
        for (int J : {-1, 1})
        {
            Steel.Box({X, Y + J * 86., 192}, {4, 4, 84});
            Steel.Box({X, Y + J * 29., 192}, {3, 1.8, 84});
            Steel.Box({X, Y, 192 + J * 81.}, {4, 88, 4});
        }
        Steel.Box({X, Y, 222}, {3, 88, 1.8});
        if (I != 1 && I != 2 && I != 6 && I != 9) continue;
        for (double Z = 116; Z < 262; Z += R.FRandRange(27, 41))
            Boards.Box({C.X - 838, Y + R.FRandRange(-9, 9), Z}, {1.6, R.FRandRange(92, 104), R.FRandRange(8, 12)});
    }
    // Plant on the roof, and the wire Jo strung up to reach channel four.
    for (const FVector& U : {FVector(-14520, 11500, 406), FVector(-13900, 12650, 406)})
    {
        Steel.Box(U + FVector(0, 0, 52), {95, 70, 44});
        for (int32 I = 0; I < 9; ++I) Dark.Box(U + FVector(-96, 0, 20 + I * 8), {2, 60, 2.2});
        Steel.Tube(U + FVector(0, 0, 96), U + FVector(0, 0, 106), 38, 38, 24, true);
        Steel.Box(U + FVector(160, 0, 34), {70, 26, 20});
    }
    for (double Y : {11150., 12880.})
    {
        Rust.Tube({-14760, Y, 406}, {-14760, Y, 720}, 3, 2, 10, true);
        for (int J : {-1, 1}) Dark.Tube({-14760, Y, 700}, {-14760 + J * 150., Y + (Y > 12000 ? 120 : -90), 452}, .5, .5, 5, false);
    }
    for (int32 I = 0; I < 12; ++I)
    {
        auto Sag = [](int32 K) { const double T = K / 12.; return FVector(-14760, 11150 + 1730 * T, 712 - 190 * T * (1 - T)); };
        Dark.Tube(Sag(I), Sag(I + 1), .7, .7, 5, false);
    }

    // --- Evacuation deck: board-marked concrete cast in panels, tie holes, shutters, and the safety net round the pad.
    const FVector D(-14200, -13700, 0);
    auto Panels = [&](int Axis, int S)
    {
        const double Half = Axis ? 949 : 1250, Face = Axis ? 1250 : 949;
        const int32 N = Axis ? 8 : 10;
        const double Wide = 2 * Half / N;
        for (int32 I = 0; I < N; ++I)
            for (int32 K = 0; K < 3; ++K)
            {
                const double U = -Half + Wide * (I + .5), Z = 70 + K * 152.;
                if (Axis && S < 0 && FMath::Abs(U) < Wide) continue;                 // the stair lands here
                const double Lip = 3 + R.FRandRange(-.5, .5);
                Form.Box(Axis ? FVector(D.X + U, D.Y + S * (Face + Lip), Z) : FVector(D.X + S * (Face + Lip), D.Y + U, Z),
                    Axis ? FVector(Wide / 2 - .9, Lip, 75) : FVector(Lip, Wide / 2 - .9, 75));
                for (int J : {-1, 1}) for (int L : {-1, 1})
                {
                    const double T = U + J * Wide * .3, H = Z + L * 40;
                    Dark.Box(Axis ? FVector(D.X + T, D.Y + S * (Face + 2 * Lip), H) : FVector(D.X + S * (Face + 2 * Lip), D.Y + T, H),
                        Axis ? FVector(1.7, .25, 1.7) : FVector(.25, 1.7, 1.7));
                }
            }
    };
    for (int S : {-1, 1}) { Panels(0, S); Panels(1, S); }
    for (double Y : {-14620., -12790.})
    {
        const double X = D.X - 957;
        Steel.Box({X - 3, Y, 288}, {12, 192, 14});
        for (int J : {-1, 1})
        {
            Steel.Box({X - 3, Y + J * 184., 136}, {9, 8, 142});
            Yellow.Tube({X - 62, Y + J * 205., -8}, {X - 62, Y + J * 205., 92}, 8.5, 8.5, 18, true);
        }
        for (int32 I = 0; I < 21; ++I) Rust.Tube({X + 1, Y - 176, 1. + I * 13.2}, {X + 1, Y + 176, 1. + I * 13.2}, 6.9, 6.9, 10, false);
    }
    for (int S : {-1, 1})
    {
        // Net frames lean out past the edge, so nobody standing on the pad can trip on them.
        for (int32 I = 0; I <= 16; ++I)
        {
            const double Y = D.Y - 1250 + I * 156.25;
            Steel.Tube({D.X + S * 949., Y, 436}, {D.X + S * 1075., Y, 452}, 2.4, 2.4, 8, true);
        }
        for (int32 I = 0; I <= 5; ++I)
            Steel.Tube({D.X + S * (960 + 23. * I), D.Y - 1250, 437.5 + 2.9 * I}, {D.X + S * (960 + 23. * I), D.Y + 1250, 437.5 + 2.9 * I}, I == 5 ? 2.4 : .6, I == 5 ? 2.4 : .6, 6, false);
        for (int32 I = 0; I < 100; ++I)
            Steel.Tube({D.X + S * 955., D.Y - 1250 + I * 25., 437}, {D.X + S * 1075., D.Y - 1250 + I * 25., 452}, .5, .5, 4, false);
    }

    Emit(A, Brick, Surfaced(A, TEXT("red_brick_03"), {.72f, .62f, .58f}, 165, 1.05f), false);
    Emit(A, Form, Surfaced(A, TEXT("concrete_wall_008"), {.8f, .93f, 1.12f}, 420, 1.1f), false);
    Emit(A, Stone, Mat(TEXT("MI_DressedStone")), false);
    Emit(A, Steel, Paint(A, {.05f, .062f, .066f}, .55f, .46f), false);
    Emit(A, Dark, Paint(A, {.008f, .008f, .009f}, 0, .9f), false);
    Emit(A, Rust, Mat(TEXT("MI_RustyMetal")), false);
    Emit(A, Yellow, Paint(A, {.62f, .36f, .03f}, 0, .5f), true);
    auto* Wood = UMaterialInstanceDynamic::Create(Mat(TEXT("M_Interior")), A);
    if (Wood)
    {
        const TCHAR* Maps[][2] = {{TEXT("BaseColorTex"), TEXT("Color")}, {TEXT("NormalTex"), TEXT("Normal")}, {TEXT("RoughnessTex"), TEXT("Rough")}};
        for (auto& M : Maps)
            if (auto* T = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Megascans/Derived/DoorWood/T_DoorWood_%s.T_DoorWood_%s"), M[1], M[1]), nullptr, LOAD_Quiet | LOAD_NoWarn))
                Wood->SetTextureParameterValue(M[0], T);
        Wood->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.62f, .54f, .44f));
        Wood->SetScalarParameterValue(TEXT("TileSize"), 260);
    }
    Emit(A, Boards, Wood, false);
    Sign(A, {-14700, 13056, 176}, 90, TEXT("RM 4\n2 ALIVE"), 52);

    // --- What the weather and forty-four days did to them.
    const TCHAR* Runs[] = {TEXT("leakage_tcumebvc"), TEXT("industrial_decal_leak_02_tdlodebc"), TEXT("subtle_leakage_tdiledyc")};
    for (int32 K = 0; K < 10; ++K)
        Stamp(W, Runs[K % 3], {-15600, 11060 + K * 208. + R.FRandRange(-30, 30), 330}, {1, 0, 0}, R.FRandRange(48, 90), 0);
    for (int32 K = 0; K < 14; ++K)
        Stamp(W, Runs[K % 3], {-15600, -14850 + K * 178., 360}, {1, 0, 0}, R.FRandRange(70, 130), 0);
    for (int S : {-1, 1})
    {
        for (int J : {-1, 1}) Stamp(W, Runs[(S + J + 2) % 3], {C.X + J * 620, C.Y + S * 1500, 310}, {0, -double(S), 0}, 80, 0);
        Stamp(W, TEXT("wall_crack_selgtvn"), {C.X - S * 420, C.Y + S * 1500, 190}, {0, -double(S), 0}, 95, R.FRandRange(-20, 20));
        Stamp(W, TEXT("moss_patch_tjxpndh"), {C.X + 700, C.Y + S * 1500, 40}, {0, -double(S), 0}, 60, 0);
    }
    Stamp(W, TEXT("blood_stain_shdvfihc"), {-14470, 13500, 118}, {0, -1, 0}, 42, 25);
    Stamp(W, TEXT("concrete_crack_sfelnxg"), {-15600, -13030, 150}, {1, 0, 0}, 80, 0);
    // Ivy up the blind wall and round its corner; weeds and leaves where wall meets ground.
    TArray<FTransform> Vines[4], Weeds[4], Leaves[3];
    for (int32 K = 0; K < 620; ++K)
    {
        const double Y = R.FRandRange(-1000, 1000), Climb = 90 + 330 * FMath::Clamp(FMath::PerlinNoise1D(Y / 330.) + .45, 0., 1.);
        const double Z = Climb * FMath::Sqrt(R.FRand());
        FRotator Turn = Out(1);
        const FQuat Q = Turn.Quaternion() * FQuat(FVector::UpVector, R.FRandRange(0, 2 * PI));
        Vines[K % 4].Emplace(Q, FVector(C.X + 842, C.Y + Y, Z - 5), FVector(R.FRandRange(.9f, 1.6f)));
    }
    for (int32 K = 0; K < 260; ++K)
    {
        const double Y = R.FRandRange(-1040, 1040);
        const int32 Side = K % 4;
        const FVector P = Side == 0 ? FVector(C.X - 846, C.Y + Y, -7) : Side == 1 ? FVector(C.X + 850, C.Y + Y, -7) :
            FVector(C.X + (Y > 0 ? 1 : -1) * (250 + FMath::Abs(Y) * .52), C.Y + (Side == 2 ? 1062 : -1062), -7);
        Weeds[K % 4].Emplace(FRotator(0, R.FRandRange(0, 360), 0), P, FVector(R.FRandRange(.45f, 1.f)));
        Leaves[K % 3].Emplace(FRotator(0, R.FRandRange(0, 360), 0), P + FVector(R.FRandRange(-26, 26), R.FRandRange(-26, 26), 2), FVector(R.FRandRange(.7f, 1.2f)));
        if (K % 3 == 0) Weeds[K % 4].Emplace(FRotator(0, R.FRandRange(0, 360), 0), FVector(D.X - 962, D.Y + Y * 1.18, -8), FVector(R.FRandRange(.45f, 1.f)));
    }
    const TCHAR* V[] = {TEXT("VarA"), TEXT("VarB"), TEXT("VarC"), TEXT("VarD")};
    for (int32 K = 0; K < 4; ++K)
    {
        if (auto* M = Mega(TEXT("english_ivy_rkeit"), V[K])) Scatter(W, M, Vines[K], 9000, true);
        if (auto* M = Mega(TEXT("curbside_weeds_uldlfcwja"), V[K])) Scatter(W, M, Weeds[K], 5000, false);
        if (K < 3) if (auto* M = Mega(TEXT("dead_leaves_rbtpo"), V[K])) Scatter(W, M, Leaves[K], 4500, false);
    }
}

// Facade materials whose lit windows follow the daylight, with their night intensity.
static TArray<TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, float>> CityLights;

static UMaterialInstanceDynamic* NightLit(UMaterialInstanceDynamic* M)
{
    // Day 41: the grid is down. Only one window in a few hundred still burns (generators, lamps, fires).
    float Fraction = .05f;
    M->GetScalarParameterValue(FName(TEXT("LitFraction")), Fraction);
    M->SetScalarParameterValue(TEXT("LitFraction"), FMath::Min(Fraction, .05f) * .08f);
    float Night = 3.f;
    M->GetScalarParameterValue(FName(TEXT("LitIntensity")), Night);
    CityLights.Emplace(M, Night);
    M->SetScalarParameterValue(TEXT("LitIntensity"), 0.f);
    return M;
}

UMaterialInstanceDynamic* Blackout(UMaterialInstanceDynamic* Facade) { return Facade ? NightLit(Facade) : nullptr; }

void SetCityLights(float Dark)
{
    const float K = FMath::Lerp(0.f, 1.f, FMath::Clamp(Dark, 0.f, 1.f));   // invisible by day
    for (auto& L : CityLights)
        if (L.Key.IsValid()) L.Key->SetScalarParameterValue(TEXT("LitIntensity"), L.Value * K);
}

// ------------------------------------------------------------------ the wider campus and city
int32 CityBuildings(UWorld* W)
{
    TArray<uint8> Bytes;
    const FString Path = FPaths::ProjectDir() / TEXT("SourceAssets/CampusWorld/world.bin");
    if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() < 4) return 0;
    int64 At = 0;
    auto U32 = [&]() { uint32 V = 0; FMemory::Memcpy(&V, Bytes.GetData() + At, 4); At += 4; return V; };
    auto F32 = [&]() { float V = 0; FMemory::Memcpy(&V, Bytes.GetData() + At, 4); At += 4; return V; };
    AActor* Owner = NewActor(W);
    UMaterialInterface* Styles[3] = {Mat(TEXT("MI_FacadeLimestone")), Mat(TEXT("MI_FacadeBrick")), Mat(TEXT("MI_FacadeModern"))};
    for (auto*& S : Styles)
        if (S) S = NightLit(UMaterialInstanceDynamic::Create(S, Owner));
    const uint32 Chunks = U32();
    int32 Tris = 0;
    for (uint32 C = 0; C < Chunks && At < Bytes.Num(); ++C)
    {
        const uint8 Style = Bytes[At++];
        const uint32 NV = U32();
        TArray<FVector> P;
        P.SetNumUninitialized(NV);
        for (uint32 I = 0; I < NV; ++I) { const float X = F32(), Y = F32(), Z = F32(); P[I] = FVector(X, Y, Z); }
        const uint32 NT = U32();
        FMeshData M;
        M.V.Reserve(NT * 3);
        // Join the triangles into buildings. Whatever reaches past Memorial Drive goes as a whole, and so does
        // any roof or upper floor left with nothing under it: cutting single triangles left them in mid-air.
        TArray<int32> Up;
        Up.SetNumUninitialized(NV);
        for (uint32 I = 0; I < NV; ++I) Up[I] = I;
        auto Root = [&Up](int32 I) { while (Up[I] != I) { Up[I] = Up[Up[I]]; I = Up[I]; } return I; };
        TMap<FIntVector, int32> Weld;
        for (uint32 I = 0; I < NV; ++I)
        {
            const FIntVector Key(FMath::RoundToInt(P[I].X / 2), FMath::RoundToInt(P[I].Y / 2), FMath::RoundToInt(P[I].Z / 2));
            if (const int32* Same = Weld.Find(Key)) Up[Root(I)] = Root(*Same); else Weld.Add(Key, I);
        }
        const int64 Faces = At;
        for (uint32 T = 0; T < NT; ++T)
        {
            const uint32 A = U32(), B = U32(), Cc = U32();
            if (A < NV && B < NV && Cc < NV) { Up[Root(B)] = Root(A); Up[Root(Cc)] = Root(A); }
        }
        TMap<int32, FBox> Bounds;
        for (uint32 I = 0; I < NV; ++I) Bounds.FindOrAdd(Root(I), FBox(ForceInit)) += P[I];
        TSet<int32> Gone;
        for (const auto& Pair : Bounds) if (Pair.Value.Min.X < -13150) Gone.Add(Pair.Key);
        for (int32 Pass = 0; Pass < 4; ++Pass)
        {
            const int32 Before = Gone.Num();
            for (const auto& Pair : Bounds)
            {
                if (Gone.Contains(Pair.Key) || Pair.Value.Min.Z < 160 || Pair.Value.Min.X > -4000) continue;
                bool bHeld = false;
                for (const auto& Under : Bounds)
                    if (Under.Key != Pair.Key && !Gone.Contains(Under.Key) && Under.Value.Min.Z < Pair.Value.Min.Z - 5
                        && Under.Value.Max.Z > Pair.Value.Min.Z - 120 && Under.Value.ExpandBy(30).IsInsideXY(Pair.Value.GetCenter())) { bHeld = true; break; }
                if (!bHeld) Gone.Add(Pair.Key);
            }
            if (Gone.Num() == Before) break;
        }
        At = Faces;
        for (uint32 T = 0; T < NT; ++T)
        {
            const uint32 A = U32(), B = U32(), Cc = U32();
            if (A >= NV || B >= NV || Cc >= NV) continue;
            if (Gone.Contains(Root(A))) continue;
            // Same convention as the court survey: the visible side is Cross(C - A, B - A).
            const FVector Nn = FVector::CrossProduct(P[Cc] - P[A], P[B] - P[A]).GetSafeNormal();
            M.I.Append({M.Vert(P[A], Nn), M.Vert(P[B], Nn), M.Vert(P[Cc], Nn)});
        }
        Tris += M.I.Num() / 3;
        if (!M.I.IsEmpty()) Emit(Owner, M, Styles[FMath::Min<uint8>(Style, 2)], true);
    }
    UE_LOG(LogTemp, Display, TEXT("City: %u chunks, %d triangles"), Chunks, Tris);

    // Streets from OpenStreetMap (Tools/build_roads.py): asphalt carriageways, then concrete sidewalks.
    TArray<uint8> RoadBytes;
    if (FFileHelper::LoadFileToArray(RoadBytes, *(FPaths::ProjectDir() / TEXT("SourceAssets/CampusWorld/roads.bin"))))
    {
        Bytes = MoveTemp(RoadBytes);
        At = 0;
        UMaterialInterface* Surfaces[2] = {Mat(TEXT("MI_Asphalt")), Mat(TEXT("MI_Ground"))};
        for (int32 Layer = 0; Layer < 2 && At + 4 <= Bytes.Num(); ++Layer)
        {
            const uint32 NV = U32();
            FMeshData M;
            for (uint32 I = 0; I < NV; ++I)
            {
                const float X = F32(), Y = F32(), Z = F32();
                M.Vert(FVector(X, Y, Z), FVector::UpVector, FLinearColor(0, 0, 0, 1));   // R = 0: bare pavement, no leaf layer
            }
            const uint32 NT = U32();
            for (uint32 T = 0; T < NT; ++T)
            {
                const uint32 A = U32(), B = U32(), Cc = U32();
                if (A < NV && B < NV && Cc < NV && FMath::Min3(M.V[A].X,M.V[B].X,M.V[Cc].X)>-13150) M.I.Append({int32(A), int32(B), int32(Cc)});
            }
            Emit(Owner, M, Surfaces[Layer], false);
            UE_LOG(LogTemp, Display, TEXT("Streets layer %d: %u triangles"), Layer, NT);
        }
    }
    return int32(Chunks);
}

// ------------------------------------------------------------------ Back Bay skyline
void Skyline(UWorld* W)
{
    UMaterialInterface* Facade = Mat(TEXT("M_Facade"));
    auto Variant = [&](AActor* Owner, FLinearColor Wall, float Lit, float Intensity)
    {
        auto* M = UMaterialInstanceDynamic::Create(Facade, Owner);
        M->SetVectorParameterValue(TEXT("WallColor"), Wall);
        M->SetScalarParameterValue(TEXT("LitFraction"), Lit);
        M->SetScalarParameterValue(TEXT("LitIntensity"), Intensity);
        return NightLit(M);
    };
    FRandomStream Rand(1873);
    AActor* Owner = NewActor(W);
    // Beacon Street row houses facing the river, then mid-rise blocks receding into the haze.
    FMeshData Brown, Brick, Stone, Modern, Ground;
    Ground.Box(FVector(-125000, 0, -30), FVector(48000, 170000, 20), FLinearColor(1, 0, 0, 1));
    for (double Y = -126000; Y < 143000; )
    {
        const double Width = Rand.FRandRange(550, 1100), Height = Rand.FRandRange(1280, 2170);
        FMeshData& Target = Rand.FRand() < .55f ? Brown : (Rand.FRand() < .6f ? Brick : Stone);
        Target.Box(FVector(-79300, Y + Width / 2, Height / 2 - 20), FVector(1300, Width / 2 - 8, Height / 2));
        Target.Box({-77960,Y+Width*.5,Height*.42},{85,Width*.27,Height*.42});
        Target.Box({-78340,Y+Width*.7,Height+92},{50,65,128});
        Target.Box({-77990,Y+Width*.5,Height-55},{60,Width*.5,38});
        Y += Width;
    }
    for (int32 I = 0; I < 260; ++I)
    {
        const double X = Rand.FRandRange(-84000, -170000), Y = Rand.FRandRange(-90000, 160000);
        const double Height = Rand.FRand() < .05f ? Rand.FRandRange(5000, 11000) : Rand.FRandRange(1500, 3600);
        const double Sx = Rand.FRandRange(1500, 4200), Sy = Rand.FRandRange(1500, 4200);
        (Height > 6000 ? Modern : (Rand.FRand() < .5f ? Brick : Stone)).Box(FVector(X, Y, Height / 2), FVector(Sx, Sy, Height / 2));
    }
    // The far bank needs a continuous tree line against the Beacon Street facades.
    TArray<FTransform> Trees;
    for (int I=0; I<310; ++I)
    {
        const double Y=Rand.FRandRange(-125000,126000);
        if (FMath::Abs(Y+18200)>1550)
            Trees.Emplace(FRotator(0,Rand.FRand()*360,0),FVector(-75500+Rand.FRandRange(-240,240),Y,-25),FVector(Rand.FRandRange(.65,1.3)));
    }
    Scatter(W,Mega(TEXT("dead_tree_qletl")),Trees,220000,true);
    // Prudential Tower (~229 m) and its crown, about 1.4 km south and 0.8 km east of Killian Court.
    const FVector Pru(-138000, 78000, 0);
    Modern.Box(Pru + FVector(0, 0, 10800), FVector(2600, 2600, 10800));
    Modern.Box(Pru + FVector(0, 0, 22100), FVector(2100, 2100, 500));
    Modern.Box(Pru + FVector(0, 0, 23300), FVector(900, 900, 700));
    Modern.Box(Pru - FVector(0, 0, 0) + FVector(0, 0, 900), FVector(9000, 6000, 900));
    // Day 41: the grid is down across the river; a few windows on generators or candles.
    Emit(Owner, Brown, Variant(Owner, FLinearColor(.16f, .085f, .06f), .045f, 3.f), true);
    Emit(Owner, Brick, Variant(Owner, FLinearColor(.2f, .09f, .065f), .035f, 3.f), true);
    Emit(Owner, Stone, Variant(Owner, FLinearColor(.36f, .33f, .3f), .03f, 3.f), true);
    Emit(Owner, Modern, Variant(Owner, FLinearColor(.24f, .25f, .27f), .02f, 3.5f), true);
    Emit(Owner, Ground, Mat(TEXT("MI_Asphalt")), true);
    // John Hancock Tower (~241 m): a thin rhomboid glass slab set at an angle to the street grid.
    AActor* Hancock = NewActor(W, FVector(-111000, 140000, 0));
    Hancock->GetRootComponent()->SetWorldRotation(FRotator(0, 31, 0));
    FMeshData Slab;
    Slab.Box(FVector(0, 0, 12050), FVector(4400, 1600, 12050));
    Emit(Hancock, Slab, Variant(Hancock, FLinearColor(.035f, .05f, .07f), .25f, 5.f), false);
}
}
