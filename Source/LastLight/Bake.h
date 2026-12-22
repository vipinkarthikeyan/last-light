#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "HeroScene.h"
#include "Bake.generated.h"

class UStaticMesh;

namespace Bake
{
    FString Key(const Hero::FMeshData& Data, bool bCollision);
    UStaticMesh* Find(const FString& Key);
    bool Dumping();
    void Dump(const FString& Key, Hero::FMeshData& Data, bool bCollision);
    void Finish();
}

UCLASS()
class UBakeWorldCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
