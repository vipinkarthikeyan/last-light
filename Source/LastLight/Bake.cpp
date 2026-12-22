// The world is generated in code, but drawn as Nanite. Each generated mesh is named by a hash of its geometry;
// Hero::Emit uses /Game/Baked/SM_<hash> when it exists and a runtime procedural mesh when it does not.
//   1. game run with -DumpWorld: writes every mesh that has no asset yet to Saved/Bake/<hash>.bin and exits
//   2. -run=BakeWorld: turns those files into Nanite static meshes and deletes assets nothing uses any more
// Tools/bake.ps1 does both. Content/Baked is generated output and is not in git.
#include "Bake.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "ObjectTools.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"
#endif

namespace Bake
{
static TSet<FString> Used;
static TArray<FString> List;
int32 Hits = 0, Misses = 0;

FString Key(const Hero::FMeshData& D, bool bCollision)
{
    FMD5 Md5;
    // Rounded to a twentieth of a millimetre so the last bits of a float never cause a rebake.
    TArray<int32> Q;
    Q.Reserve(D.V.Num() * 6);
    for (int32 I = 0; I < D.V.Num(); ++I)
    {
        for (int32 A = 0; A < 3; ++A) Q.Add(FMath::RoundToInt32(D.V[I][A] * 200));
        for (int32 A = 0; A < 3; ++A) Q.Add(FMath::RoundToInt32(D.N[I][A] * 100));
    }
    Md5.Update(reinterpret_cast<const uint8*>(Q.GetData()), Q.Num() * sizeof(int32));
    Md5.Update(reinterpret_cast<const uint8*>(D.I.GetData()), D.I.Num() * sizeof(int32));
    TArray<FColor> C;
    for (const FLinearColor& K : D.C) C.Add(K.ToFColor(false));
    Md5.Update(reinterpret_cast<const uint8*>(C.GetData()), C.Num() * sizeof(FColor));
    const uint8 Flag = bCollision ? 3 : 2;   // bump when the bake itself changes
    Md5.Update(&Flag, 1);
    uint8 Digest[16];
    Md5.Final(Digest);
    return BytesToHex(Digest, 10);
}

// The key hashes positions, and another build of the game (packaged, not editor) rounds a few of them the other
// way. So the bake also leaves a list of what each mesh looks like, to be matched by triangles and place.
struct FSeen { FString Key; FVector Mid, Size; double Shade = 0; };

static FString Topology(const Hero::FMeshData& D, bool bCollision)
{
    return FString::Printf(TEXT("%d_%d_%08x_%d"), D.V.Num(), D.I.Num(), FCrc::MemCrc32(D.I.GetData(), D.I.Num() * sizeof(int32)), int(bCollision));
}

static FSeen Look(const Hero::FMeshData& D)
{
    FSeen S;
    const FBox B(D.V);
    for (const FVector& V : D.V) S.Mid += V / D.V.Num();
    for (const FLinearColor& C : D.C) S.Shade += (C.R + 2 * C.G + 4 * C.B + 8 * C.A) / D.C.Num();
    S.Size = B.GetSize();
    return S;
}

static FString ListPath() { return FPaths::ProjectDir() / TEXT("SourceAssets/CampusWorld/baked.txt"); }

static FString Lookalike(const Hero::FMeshData& D, bool bCollision)
{
    static const TMap<FString, TArray<FSeen>> Known = []
    {
        TMap<FString, TArray<FSeen>> Out;
        TArray<FString> Lines;
        FFileHelper::LoadFileToStringArray(Lines, *ListPath());
        for (const FString& L : Lines)
        {
            TArray<FString> F;
            if (L.ParseIntoArrayWS(F) != 9) continue;
            FSeen S;
            S.Key = F[1];
            for (int32 A = 0; A < 3; ++A) { S.Mid[A] = FCString::Atod(*F[2 + A]); S.Size[A] = FCString::Atod(*F[5 + A]); }
            S.Shade = FCString::Atod(*F[8]);
            Out.FindOrAdd(F[0]).Add(S);
        }
        return Out;
    }();
    const auto* Same = Known.Find(Topology(D, bCollision));
    static const bool bTell = FParse::Param(FCommandLine::Get(), TEXT("BakeMisses"));
    const FSeen Mine = Look(D);
    if (bTell) UE_LOG(LogTemp, Display, TEXT("BakeMiss %s %s mid %.4f %.4f %.4f size %.4f %.4f %.4f shade %.5f"), *Topology(D, bCollision),
        Same ? TEXT("known") : TEXT("new"), Mine.Mid.X, Mine.Mid.Y, Mine.Mid.Z, Mine.Size.X, Mine.Size.Y, Mine.Size.Z, Mine.Shade);
    if (!Same) return {};
    for (const FSeen& S : *Same)
        if (S.Mid.Equals(Mine.Mid, 3) && S.Size.Equals(Mine.Size, .1) && FMath::Abs(S.Shade - Mine.Shade) < .02) return S.Key;
    return {};
}

UStaticMesh* Find(const FString& Exact, const Hero::FMeshData& D, bool bCollision)
{
    FString K = Exact;
#if !WITH_EDITOR
    if (!FPackageName::DoesPackageExist(TEXT("/Game/Baked/SM_") + K)) K = Lookalike(D, bCollision);
    if (K.IsEmpty()) { ++Misses; return nullptr; }
#endif
    const FString Package = TEXT("/Game/Baked/SM_") + K;
    UStaticMesh* M = FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".SM_") + K)) : nullptr;
    ++(M ? Hits : Misses);
    return M;
}

bool Dumping()
{
    static const bool b = FParse::Param(FCommandLine::Get(), TEXT("DumpWorld"));
    return b;
}

void Dump(const FString& K, Hero::FMeshData& D, bool bCollision)
{
    if (!Used.Contains(K))
    {
        const FSeen S = Look(D);
        List.Add(FString::Printf(TEXT("%s %s %.4f %.4f %.4f %.4f %.4f %.4f %.5f"), *Topology(D, bCollision), *K,
            S.Mid.X, S.Mid.Y, S.Mid.Z, S.Size.X, S.Size.Y, S.Size.Z, S.Shade));
    }
    Used.Add(K);
    if (FPackageName::DoesPackageExist(TEXT("/Game/Baked/SM_") + K)) return;
    FBufferArchive Ar;
    Ar << bCollision << D.V << D.N << D.C << D.I;
    FFileHelper::SaveArrayToFile(Ar, *(FPaths::ProjectSavedDir() / TEXT("Bake") / K + TEXT(".bin")));
}

void Finish()
{
    FFileHelper::SaveStringArrayToFile(Used.Array(), *(FPaths::ProjectSavedDir() / TEXT("Bake/used.txt")));
    FFileHelper::SaveStringArrayToFile(List, *ListPath());
    UE_LOG(LogTemp, Display, TEXT("World dumped: %d meshes in use"), Used.Num());
}
}

int32 UBakeWorldCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("Bake");
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.bin")), true, false);
    int32 Made = 0;
    int64 Tris = 0;
    for (const FString& File : Files)
    {
        TArray<uint8> Bytes;
        if (!FFileHelper::LoadFileToArray(Bytes, *(Dir / File))) continue;
        bool bCollision = false;
        TArray<FVector> V, N;
        TArray<FLinearColor> C;
        TArray<int32> I;
        FMemoryReader Ar(Bytes);
        Ar << bCollision << V << N << C << I;
        const FString Name = TEXT("SM_") + FPaths::GetBaseFilename(File), PackageName = TEXT("/Game/Baked/") + Name;
        UPackage* Package = CreatePackage(*PackageName);
        auto* Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone);
        Mesh->InitResources();
        Mesh->SetLightingGuid();
        Mesh->GetStaticMaterials().Add(FStaticMaterial(UMaterial::GetDefaultMaterial(MD_Surface), TEXT("Surface"), TEXT("Surface")));
        FStaticMeshSourceModel& Source = Mesh->AddSourceModel();
        Source.BuildSettings.bRecomputeNormals = false;
        Source.BuildSettings.bRecomputeTangents = false;
        Source.BuildSettings.bGenerateLightmapUVs = false;
        Source.BuildSettings.bRemoveDegenerates = true;
        Source.BuildSettings.DistanceFieldResolutionScale = 1;
        FMeshDescription* Desc = Mesh->CreateMeshDescription(0);
        FStaticMeshAttributes Attr(*Desc);
        Attr.Register();
        auto Pos = Attr.GetVertexPositions();
        auto Nrm = Attr.GetVertexInstanceNormals();
        auto Tan = Attr.GetVertexInstanceTangents();
        auto Sgn = Attr.GetVertexInstanceBinormalSigns();
        auto Col = Attr.GetVertexInstanceColors();
        auto UV = Attr.GetVertexInstanceUVs();
        UV.SetNumChannels(1);
        const FPolygonGroupID Group = Desc->CreatePolygonGroup();
        Attr.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Surface");
        Desc->ReserveNewVertices(V.Num());
        Desc->ReserveNewVertexInstances(I.Num());
        Desc->ReserveNewTriangles(I.Num() / 3);
        TArray<FVertexID> Ids;
        Ids.Reserve(V.Num());
        for (const FVector& P : V) { Ids.Add(Desc->CreateVertex()); Pos[Ids.Last()] = FVector3f(P); }
        for (int32 T = 0; T + 2 < I.Num(); T += 3)
        {
            if (V[I[T]].Equals(V[I[T + 1]], .001) || V[I[T]].Equals(V[I[T + 2]], .001) || V[I[T + 1]].Equals(V[I[T + 2]], .001)) continue;
            TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
            for (int32 J = 0; J < 3; ++J)
            {
                const int32 K = I[T + J];
                const FVertexInstanceID Id = Desc->CreateVertexInstance(Ids[K]);
                const FVector Nn = N[K].GetSafeNormal();
                Nrm[Id] = FVector3f(Nn);
                Tan[Id] = FVector3f(FVector::CrossProduct(FMath::Abs(Nn.Z) < .9 ? FVector::UpVector : FVector::XAxisVector, Nn).GetSafeNormal());
                Sgn[Id] = 1;
                // Stored colours are gamma-encoded on build; undo it so the material reads back the weights it was given.
                Col[Id] = FVector4f(FLinearColor::FromSRGBColor((C.IsValidIndex(K) ? C[K] : FLinearColor::White).ToFColor(false)));
                UV.Set(Id, 0, FVector2f::ZeroVector);
                Corners.Add(Id);
            }
            Desc->CreateTriangle(Group, Corners);
        }
        Mesh->CommitMeshDescription(0);
        FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
        Nanite.bEnabled = true;
        // Collision and ray tracing read the fallback: exact where bodies touch it, coarse on what is only seen.
        Nanite.FallbackTarget = bCollision ? ENaniteFallbackTarget::PercentTriangles : ENaniteFallbackTarget::RelativeError;
        Nanite.FallbackPercentTriangles = 1;
        Nanite.FallbackRelativeError = 1;
        Mesh->SetNaniteSettings(Nanite);
        Mesh->CreateBodySetup();
        Mesh->GetBodySetup()->CollisionTraceFlag = bCollision ? CTF_UseComplexAsSimple : CTF_UseDefault;
        Mesh->ImportVersion = EImportStaticMeshVersion::LastVersion;
        Mesh->Build(true);
        Mesh->PostEditChange();
        FAssetRegistryModule::AssetCreated(Mesh);
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        if (UPackage::SavePackage(Package, Mesh, *FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), Args))
        {
            ++Made;
            Tris += I.Num() / 3;
            IFileManager::Get().Delete(*(Dir / File));
        }
        if (Made % 40 == 0) CollectGarbage(RF_NoFlags);
    }
    // Forget meshes the world no longer builds.
    TArray<FString> Keep, Baked;
    int32 Dropped = 0;
    if (FFileHelper::LoadFileToStringArray(Keep, *(Dir / TEXT("used.txt"))) && Keep.Num() > 50)
    {
        const TSet<FString> Live(Keep);
        const FString Folder = FPaths::ProjectContentDir() / TEXT("Baked");
        IFileManager::Get().FindFiles(Baked, *(Folder / TEXT("SM_*.uasset")), true, false);
        for (const FString& B : Baked)
            if (!Live.Contains(FPaths::GetBaseFilename(B).RightChop(3)) && IFileManager::Get().Delete(*(Folder / B))) ++Dropped;
    }
    UE_LOG(LogTemp, Display, TEXT("Baked %d of %d meshes, %lld triangles; %d stale removed"), Made, Files.Num(), Tris, Dropped);
    return Made == Files.Num() ? 0 : 1;
#else
    return 1;
#endif
}
