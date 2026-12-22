#pragma once
#include "CoreMinimal.h"

class AActor;
class UWorld;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UMeshComponent;
class UBoxComponent;
class UPointLightComponent;

// Killian Court hero-view construction: lighting, terrain, trees, portico detail and props.
// Art dimensions are estimates matched to Saved/WinterReference.jpg, not survey measurements.
namespace Hero
{
    UMaterialInterface* Mat(const TCHAR* Name);              // /Game/Environment/Hero/<Name>
    UStaticMesh* Prop(const TCHAR* Name);                    // /Game/Props/<Name>/SM_<Name>
    UMaterialInstanceDynamic* Paint(UObject* Outer, FLinearColor Color, float Metallic, float Roughness);

    struct FMeshData
    {
        TArray<FVector> V, N;
        TArray<int32> I;
        TArray<FLinearColor> C;
        int32 Vert(const FVector& P, const FVector& Normal, const FLinearColor& Color = FLinearColor::White);
        void Quad(int32 A, int32 B, int32 Cc, int32 D);
        void Box(const FVector& Center, const FVector& Half, const FLinearColor& Color = FLinearColor::White);
        // Surface of revolution about the vertical axis; Profile is (radius, height) from bottom to top.
        void Lathe(const FVector& Origin, TArrayView<const FVector2D> Profile, int32 Sides);
        // Tube between two points with an optional end cap.
        void Tube(const FVector& A, const FVector& B, float RadiusA, float RadiusB, int32 Sides, bool bCaps);
        // Moulding: Front is (x, z) from bottom to top, closed against a flat back plane at BackX; extruded along Y.
        void ExtrudeFront(TArrayView<const FVector2D> Front, double BackX, double Y0, double Y1);
    };

    UMeshComponent* Emit(AActor* Owner, FMeshData& Data, UMaterialInterface* Material, bool bCollision);
    AActor* NewActor(UWorld* World, const FVector& At = FVector::ZeroVector);
    // Static-mesh prop with a box collider sized from the mesh bounds; returns the collider (physics body).
    UBoxComponent* SpawnProp(UWorld* World, UStaticMesh* Mesh, const FTransform& Transform, bool bPhysics);

    // Before: the campus on the last good day. Set once, before the world is built.
    extern bool bDayOne;
    void DayOne(UWorld* World);     // mown lawn, fallen leaves, books and coffee cups; no barricades

    void Atmosphere(UWorld* World);
    void Floodlights(UWorld* World);  // warm architectural uplighting: Dome, Building 10 facade, wings, Lobby 10
    void Ground(UWorld* World);
    void Trees(UWorld* World);
    void Portico(UWorld* World);
    void Props(UWorld* World, TArray<UPointLightComponent*>& Flicker);
    // Megascans mesh: /Game/Megascans/<Asset>/SM_<Asset>[_<Variant>]
    UStaticMesh* Mega(const TCHAR* Asset, const TCHAR* Variant = nullptr);
    // Post-apocalyptic dressing: checkpoint, barricades, fires, rubble, litter, overgrowth.
    // Fires and failing lamps are returned so the game can flicker them.
    void Apocalypse(UWorld* World, TArray<UPointLightComponent*>& Flicker);
    // Rest a mesh on the ground at Base (its lowest point touches Base.Z), optionally with a box collider.
    AActor* Place(UWorld* World, UStaticMesh* Mesh, const FVector& Base, const FRotator& Rotation, bool bCollide, float Scale = 1.f);
    void Sign(AActor* Owner, FVector At, float Yaw, const FString& Text, float Size, FColor Paint = FColor(249, 235, 191));
    void Stations(UWorld* W);
    void Classroom(UWorld* W);
    void Lab(UWorld* W);            // B2: the voice's recorder, his cot and what he wrote on the wall (Lab.cpp)
    void Waterfront(UWorld* World);
    void River(UWorld* World);      // Memorial Drive, the Charles and the Harvard Bridge
    void Grounds(UWorld* World);    // lawns, walks, trees and planting along Memorial Drive
    void Sharpen();                 // full resolution for every scan mapped in world space
    void Annexes(UWorld* World);    // brick, steel, ivy and weather on the Field School and the evacuation deck
    float RunWidth(const TCHAR* Leak);
    UMaterialInterface* RunMat(UObject* Outer, const TCHAR* Leak);
    void ClearStamps();
    void LayStamps(UWorld* World);  // the decals queued while building, once walls can be traced
    void Drive(UWorld* World);      // castings, gutters, roadblocks and what the evacuation dropped
    void Skyline(UWorld* World);
    // Lit windows on the city and skyline facades: scaled from a faint glimpse by day (Dark=0) to full at night.
    void SetCityLights(float Dark);
    // Registers a facade material for SetCityLights and applies the grid-down window fraction.
    UMaterialInstanceDynamic* Blackout(UMaterialInstanceDynamic* Facade);
    // The wider campus and city: Cambridge GIS buildings (SourceAssets/CampusWorld/world.bin, made by
    // Tools/build_campus_world.py) with limestone, brick or modern facades. Returns building count.
    // Every building the player can walk up to, with real openings (Facades.cpp). Glass is returned for its glow.
    int32 NearBuildings(UWorld* World, TArray<UMaterialInstanceDynamic*>& Glazing);
    // A scanned Poly Haven set on the shared triplanar surface.
    UMaterialInstanceDynamic* Surfaced(UObject* Outer, const TCHAR* Set, FLinearColor Tint, float Tile, float Rough);
    int32 CityBuildings(UWorld* World);    // Back Bay across the river: row houses, mid-rise, Prudential, Hancock
}
