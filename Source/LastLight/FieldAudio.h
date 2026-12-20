#pragma once
#include "CoreMinimal.h"
#include "Misc/PackageName.h"
#include "Sound/SoundWave.h"

namespace FieldAudio
{
    // The Sonniss mix is built locally, so a fresh checkout may only have the original bank.
    inline USoundWave* Load(const FString& Name, bool bUseOriginal = false)
    {
        FString Package = TEXT("/Game/Audio/Field/") + Name;
        if (!FPackageName::DoesPackageExist(Package))
        {
            if (!bUseOriginal) return nullptr;
            Package = TEXT("/Game/Audio/Court/") + Name;
        }
        return LoadObject<USoundWave>(nullptr, *(Package + TEXT(".") + Name));
    }
}
