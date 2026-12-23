#include "FurImport.h"
#include "GroomAsset.h"
#if WITH_EDITOR
#include "HairDescription.h"
#include "HairAttributes.h"
#include "HairStrandsImporter.h"
#include "GroomImportOptions.h"
#include "Misc/FileHelper.h"
#include "Materials/MaterialInterface.h"
#endif

UGroomAsset* UFurImport::Grow(const FString& File, const FString& AssetPath, UMaterialInterface* Material, float Width,
    const TArray<float>& Decimation, const TArray<float>& Thickness, const TArray<float>& Screen)
{
#if WITH_EDITOR
    TArray64<uint8> Raw;
    if (!FFileHelper::LoadFileToArray(Raw,*File) || Raw.Num()<8) return nullptr;
    const int32 Hairs=reinterpret_cast<const int32*>(Raw.GetData())[0], Points=reinterpret_cast<const int32*>(Raw.GetData())[1];
    if (Hairs<=0 || Points<2 || Raw.Num()!=8+int64(Hairs)*(int64(Points)*24+16)) return nullptr;
    const float* Place=reinterpret_cast<const float*>(Raw.GetData()+8);
    const float* Tint=Place+int64(Hairs)*Points*3;
    const float* Uv=Tint+int64(Hairs)*Points*3;
    const float* Thick=Uv+int64(Hairs)*2;

    FHairDescription D;
    D.InitializeVertices(Hairs*Points);
    D.InitializeStrands(Hairs);
    auto& V=D.VertexAttributes();
    auto& S=D.StrandAttributes();
    V.RegisterAttribute<FVector3f>(HairAttribute::Vertex::Position);
    V.RegisterAttribute<FVector3f>(HairAttribute::Vertex::Color);
    V.RegisterAttribute<float>(HairAttribute::Vertex::Width);
    S.RegisterAttribute<int>(HairAttribute::Strand::VertexCount);
    S.RegisterAttribute<FVector2f>(HairAttribute::Strand::RootUV);
    S.RegisterAttribute<int>(HairAttribute::Strand::GroupID);
    auto Position=V.GetAttributesRef<FVector3f>(HairAttribute::Vertex::Position);
    auto Color=V.GetAttributesRef<FVector3f>(HairAttribute::Vertex::Color);
    auto Wide=V.GetAttributesRef<float>(HairAttribute::Vertex::Width);
    auto Count=S.GetAttributesRef<int>(HairAttribute::Strand::VertexCount);
    auto Root=S.GetAttributesRef<FVector2f>(HairAttribute::Strand::RootUV);
    auto Group=S.GetAttributesRef<int>(HairAttribute::Strand::GroupID);
    for (int32 H=0; H<Hairs; ++H)
    {
        const FStrandID Id(H);
        Count[Id]=Points;
        Group[Id]=0;
        Root[Id]=FVector2f(Uv[H*2],Uv[H*2+1]);
        for (int32 P=0; P<Points; ++P)
        {
            const FVertexID At(H*Points+P);
            const int64 K=(int64(H)*Points+P)*3;
            Position[At]=FVector3f(Place[K],Place[K+1],Place[K+2]);
            Color[At]=FVector3f(Tint[K],Tint[K+1],Tint[K+2]);
            const float T=float(P)/(Points-1);
            Wide[At]=Width*Thick[H]*(1.f-.8f*T*T);
        }
    }

    UPackage* Package=CreatePackage(*AssetPath);
    Package->FullyLoad();
    auto* Options=NewObject<UGroomImportOptions>();
    Options->InterpolationSettings.SetNum(1);
    // The body carries the coat, so a few guides are enough.
    Options->InterpolationSettings[0].InterpolationSettings.HairToGuideDensity=.01f;
    FHairImportContext Context(Options,Package,UGroomAsset::StaticClass(),*FPackageName::GetShortName(AssetPath),RF_Public|RF_Standalone);
    auto* Old=FindObject<UGroomAsset>(Package,*FPackageName::GetShortName(AssetPath));
    UGroomAsset* Groom=FHairStrandsImporter::ImportHair(Context,D,Old);
    if (!Groom) return nullptr;

    TArray<FHairGroupsLOD> Lods=Groom->GetHairGroupsLOD();
    Lods.SetNum(1);
    Lods[0].LODs.Reset();
    for (int32 L=0; L<Decimation.Num(); ++L)
    {
        FHairLODSettings One;
        One.CurveDecimation=Decimation[L];
        One.VertexDecimation=L ? .7f : 1.f;
        One.ThicknessScale=Thickness[L];
        One.ScreenSize=Screen[L];
        One.GeometryType=EGroomGeometryType::Strands;
        One.BindingType=EGroomBindingType::Skinning;
        Lods[0].LODs.Add(One);
    }
    Groom->SetHairGroupsLOD(Lods);
    TArray<FHairGroupsRendering> Look=Groom->GetHairGroupsRendering();
    Look.SetNum(1);
    Look[0].MaterialSlotName=Material->GetFName();       // the engine renames this one after the material
    Look[0].Material=Material;
    Groom->SetHairGroupsRendering(Look);
    TArray<FHairGroupsMaterial> Slots;
    Slots.SetNum(1);
    Slots[0].SlotName=Material->GetFName();
    Slots[0].Material=Material;
    Groom->SetHairGroupsMaterials(Slots);
    Groom->CacheDerivedDatas();
    Groom->MarkPackageDirty();
    return Groom;
#else
    return nullptr;
#endif
}
