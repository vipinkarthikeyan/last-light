#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "FurImport.generated.h"

class UGroomAsset;

/** Editor half of Tools/dog_fur.py: a file of hairs becomes a groom asset. Does nothing in a packaged game. */
UCLASS()
class UFurImport : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Width is a hair's thickness in centimetres. Decimation, Thickness and Screen hold one entry per distance version. */
    UFUNCTION(BlueprintCallable, Category="Fur")
    static UGroomAsset* Grow(const FString& File, const FString& AssetPath, UMaterialInterface* Material, float Width,
        const TArray<float>& Decimation, const TArray<float>& Thickness, const TArray<float>& Screen);
};
