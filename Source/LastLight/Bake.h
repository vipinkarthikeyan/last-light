#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "HeroScene.h"
#include "Bake.generated.h"

class UStaticMesh;

namespace Bake
{
    FString Key(const Hero::FMeshData& Data, bool bCollision);
    UStaticMesh* Find(const FString& Key, const Hero::FMeshData& Data, bool bCollision);
    bool Dumping();
    void Dump(const FString& Key, Hero::FMeshData& Data, bool bCollision);
    void Finish();
    extern int32 Hits, Misses;      // scenery meshes found in the bake, and built on the spot instead
}

UCLASS()
class UBakeWorldCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
