// Keeping the frame rate up. Most of what a crowd costs is hair, so hair is what gives way: by distance always, and a step
// further when the graphics card falls behind. Resolution follows the load as well, between narrow limits.
#include "People.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "DynamicRHI.h"
#include "GroomComponent.h"

namespace
{
    int32 Behind = 0;           // 0 keeping up, 1 at the limit, 2 over it
    float Card = 0, Held = 0;   // smoothed milliseconds on the card, and seconds since the last change
}

namespace Hero
{
int32 Strain()
{
    static const int32 Forced = [] { int32 V = -1; FParse::Value(FCommandLine::Get(), TEXT("Strain="), V); return V; }();     // for stills
    return Forced >= 0 ? Forced : Behind;
}

void TickSmooth(float RealDt)
{
    // Stills, films and the fixed-step checks are not played live and must come out the same every time.
    static const bool bLive = !FApp::IsBenchmarking() && !FApp::UseFixedTimeStep() && FApp::CanEverRender()
        && !FParse::Param(FCommandLine::Get(), TEXT("FixedQuality"));
    static bool bSet = false;
    if (!bSet)
    {
        bSet = true;
        auto Set = [](const TCHAR* Name, float V) { if (auto* C = IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V, ECVF_SetByCode); };
        Set(TEXT("r.HairStrands.Voxelization.Virtual.VoxelWorldSize"), .7f);
        Set(TEXT("r.HairStrands.Simulation"), 0);        // a millisecond a frame, and no difference to be seen on hair this short
        if (bLive)
        {
            Set(TEXT("r.DynamicRes.MinScreenPercentage"), 50);
            Set(TEXT("r.DynamicRes.MaxScreenPercentage"), 61);
            Set(TEXT("r.DynamicRes.FrameTimeBudget"), 16.2f);
            Set(TEXT("r.DynamicRes.OperationMode"), 2);
        }
    }
    if (!bLive) return;
    const float Now = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
    if (Now <= 0 || Now > 200) return;
    Card = Card ? FMath::Lerp(Card, Now, FMath::Clamp(RealDt * 3, 0.f, 1.f)) : Now;
    Held += RealDt;
    // Quick to give way, slow to take back.
    if (Behind < 2 && Held > 1 && Card > (Behind ? 16.5f : 14.8f)) { ++Behind; Held = 0; }
    else if (Behind > 0 && Held > 5 && Card < (Behind == 2 ? 13.5f : 11.5f)) { --Behind; Held = 0; }
}
}

void UCloseUp::Trim(float Far)
{
    const int32 Tight = Hero::Strain();
    if (Part == ECloseUp::Fur)
    {
        // Half the hairs, each a little thicker, cannot be told from all of them a few steps away.
        const float Steps[] = {240.f, 650.f, 1400.f};
        int32 Now = 0;
        while (Now < 3 && Far > Steps[Now] * (Level > Now ? .9f : 1.f) * (Tight == 2 ? .6f : Tight ? .8f : 1.f)) ++Now;
        if (Now == Level) return;
        Level = Now;
        for (auto* G : TInlineComponentArray<UGroomComponent*>(GetOwner())) G->SetForcedLOD(Now);
        return;
    }
    // The infected: brows, lashes and stubble only where a face can be read.
    const float Reads = (Tight == 2 ? 450.f : Tight ? 600.f : 850.f) * (Level == 0 ? 1.1f : 1.f);
    const int32 Now = Far < Reads ? 0 : 1;
    if (Now == Level) return;
    Level = Now;
    for (auto* G : TInlineComponentArray<UGroomComponent*>(GetOwner()))
        if (!G->GetName().StartsWith(TEXT("Hair"))) G->SetVisibility(Now == 0);
}
