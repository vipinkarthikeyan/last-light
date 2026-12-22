// Props rest on what is under them. The world is generated piece by piece (terrain, then props, then the
// roads, stations and city), so a prop placed at an assumed height can float over a dip in the lawn or a
// kerb, or sit in the air beside a road that was laid after it. SettleProps() runs once after the world is
// built: every Megascans, Poly Haven and wreck mesh (and every scattered instance of one) is traced against
// the surfaces beneath its footprint and dropped onto the highest of them. Procedural geometry, wall
// climbers (ivy), pickups, pawns, fires and physics bodies are left alone; nothing is moved more than 1.6 m
// or lifted. Run with -AuditGrounding to log what was found before and after (Saved/Logs/Grounding.txt).
#include "CampusGame.h"
#include "Fire.h"
#include "People.h"
#include "HeroScene.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
    constexpr float Tolerance = 1.5f;    // cm of air under a prop before it counts as floating
    constexpr float MaxDrop = 160.f;     // anything further above a surface is deliberate (or over water)
    // Higher than this above the surface below is deliberate, not a placement error: boards nailed across
    // windows (scattered instances), a prop on a ledge. Reported as HIGH, never moved.
    constexpr float MaxScatterGap = 30.f, MaxPropGap = 60.f;

    bool Settleable(const UStaticMeshComponent* C)
    {
        const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
        if (!M || !C->IsVisible() || C->IsSimulatingPhysics()) return false;
        const FString Path = M->GetPathName();
        if (!Path.StartsWith(TEXT("/Game/Megascans/")) && !Path.StartsWith(TEXT("/Game/Props/")) && !Path.StartsWith(TEXT("/Game/Vehicles/")))
            return false;
        if (Path.Contains(TEXT("ivy"))) return false;                       // climbs the walls
        const AActor* Owner = C->GetOwner();
        if (!Owner || Owner->IsA<APawn>() || Owner->IsA<AFireFX>() || Owner->IsA<ACampusPickup>()) return false;
        if (const auto* Parent = Cast<UPrimitiveComponent>(C->GetAttachParent()))
            if (Parent->IsSimulatingPhysics()) return false;
        return true;
    }

    // The highest surface under a footprint, searched from just above the prop's base downward.
    // Returns false when nothing is within reach (over water, off an edge).
    bool Support(UWorld* W, const FBox& Box, const AActor* Ignore, int32 Samples, float& OutZ, float& OutCentre)
    {
        const FVector C = Box.GetCenter(), E = Box.GetExtent();
        const float Start = Box.Min.Z + FMath::Clamp(E.Z * .6f, 4.f, 30.f);
        FCollisionQueryParams Q(SCENE_QUERY_STAT(SettleProps), true, Ignore);
        const FVector2D Points[] = {{0, 0}, {.42f, .42f}, {-.42f, .42f}, {.42f, -.42f}, {-.42f, -.42f}};
        bool bAny = false;
        OutZ = -1e9f;
        OutCentre = -1e9f;
        for (int32 I = 0; I < Samples; ++I)
        {
            const FVector P(C.X + Points[I].X * E.X * 2, C.Y + Points[I].Y * E.Y * 2, Start);
            FHitResult Hit;
            if (W->LineTraceSingleByChannel(Hit, P, P - FVector(0, 0, Start - Box.Min.Z + MaxDrop), ECC_Visibility, Q))
            {
                bAny = true;
                OutZ = FMath::Max(OutZ, float(Hit.ImpactPoint.Z));
                if (I == 0) OutCentre = float(Hit.ImpactPoint.Z);
            }
        }
        return bAny;
    }
}

int32 ACampusGameMode::SettleProps(bool bApply, TArray<FString>& Report, const TCHAR* Label)
{
    UWorld* W = GetWorld();
    TMap<FString, FIntPoint> PerMesh;       // mesh -> (floating, total)
    TMap<FString, float> Worst;
    int32 Floating = 0, Sunk = 0, Checked = 0, High = 0;
    auto Note = [&](const FString& Mesh, bool bFloat, float Gap)
    {
        FIntPoint& N = PerMesh.FindOrAdd(Mesh);
        ++N.Y;
        if (bFloat) { ++N.X; Worst.FindOrAdd(Mesh) = FMath::Max(Worst.FindOrAdd(Mesh), Gap); }
    };
    for (TActorIterator<AActor> It(W); It; ++It)
    {
        AActor* A = *It;
        TInlineComponentArray<UStaticMeshComponent*> Meshes(A);
        TArray<UStaticMeshComponent*> Mine;
        for (auto* C : Meshes) if (Settleable(C)) Mine.Add(C);
        for (UStaticMeshComponent* C : Mine)
        {
            const FString Mesh = C->GetStaticMesh()->GetName();
            if (auto* ISM = Cast<UInstancedStaticMeshComponent>(C))
            {
                const FBox Local = C->GetStaticMesh()->GetBoundingBox();
                const int32 Count = ISM->GetInstanceCount();
                bool bMoved = false;
                for (int32 I = 0; I < Count; ++I)
                {
                    FTransform T;
                    ISM->GetInstanceTransform(I, T, true);
                    const FBox Box = Local.TransformBy(T);
                    float Z, Centre;
                    ++Checked;
                    if (!Support(W, Box, A, 1, Z, Centre)) { Note(Mesh, false, 0); continue; }
                    const float Gap = float(Box.Min.Z) - Z;
                    if (Gap > MaxScatterGap) { Note(Mesh, false, 0); ++High; continue; }
                    const bool bFloat = Gap > Tolerance;
                    Note(Mesh, bFloat, Gap);
                    if (!bFloat) continue;
                    ++Floating;
                    if (bApply)
                    {
                        T.AddToTranslation(FVector(0, 0, -(Gap + .5f)));
                        ISM->UpdateInstanceTransform(I, T, true, false, true);
                        bMoved = true;
                    }
                }
                if (bMoved) ISM->MarkRenderStateDirty();
                continue;
            }
            const FBox Box = C->Bounds.GetBox();
            float Z, Centre;
            ++Checked;
            if (!Support(W, Box, A, 5, Z, Centre)) { Note(Mesh, false, 0); continue; }
            const float Gap = float(Box.Min.Z) - Z;
            if (Gap > MaxPropGap)
            {
                ++High;
                Report.Add(FString::Printf(TEXT("%s HIGH  %5.1f cm  %s  %s  at %s (left as placed)"), Label, Gap, *Mesh, *A->GetName(), *Box.GetCenter().ToCompactString()));
                continue;
            }
            const float Height = float(Box.Max.Z - Box.Min.Z);
            const bool bFloat = Gap > Tolerance;
            const bool bSunk = Centre > Box.Min.Z + FMath::Max(15.f, Height * .35f);
            Note(Mesh, bFloat, Gap);
            if (bSunk)
            {
                ++Sunk;
                Report.Add(FString::Printf(TEXT("%s SUNK %5.1f cm  %s  %s  at %s"), Label, Centre - Box.Min.Z, *Mesh, *A->GetName(), *Box.GetCenter().ToCompactString()));
            }
            if (!bFloat) continue;
            ++Floating;
            Report.Add(FString::Printf(TEXT("%s FLOAT %5.1f cm  %s  %s  at %s"), Label, Gap, *Mesh, *A->GetName(), *Box.GetCenter().ToCompactString()));
            if (bApply)
            {
                const FVector Down(0, 0, -(Gap + .5f));
                // Move the whole prop (and its collider) when this mesh is all it is; otherwise just the mesh.
                if (Mine.Num() == 1 && Meshes.Num() == 1) A->AddActorWorldOffset(Down, false, nullptr, ETeleportType::TeleportPhysics);
                else C->AddWorldOffset(Down, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
    }
    Report.Add(FString::Printf(TEXT("%s: checked %d props and instances, %d floating (> %.1f cm), %d sunk, %d deliberately high"), Label, Checked, Floating, Tolerance, Sunk, High));
    for (auto& P : PerMesh)
        if (P.Value.X)
            Report.Add(FString::Printf(TEXT("%s   %-70s floating %5d of %5d, worst %.1f cm"), Label, *P.Key, P.Value.X, P.Value.Y, Worst[P.Key]));
    UE_LOG(LogTemp, Display, TEXT("Grounding %s: %d checked, %d floating, %d sunk, %d high"), Label, Checked, Floating, Sunk, High);
    return Floating;
}

void ACampusGameMode::TickGrounding()
{
    if (bPropsSettled || Elapsed < .4f) return;
    bPropsSettled = true;
    const bool bAudit = FParse::Param(FCommandLine::Get(), TEXT("AuditGrounding"));
    TArray<FString> Report;
    if (bAudit) SettleProps(false, Report, TEXT("before"));
    SettleProps(true, Report, TEXT("settle"));
    Hero::LayStamps(GetWorld());
    Hero::Students(GetWorld());
    if (bAudit)
    {
        const int32 Left = SettleProps(false, Report, TEXT("after"));
        FFileHelper::SaveStringArrayToFile(Report, *(FPaths::ProjectSavedDir() / TEXT("Logs/Grounding.txt")));
        UE_LOG(LogTemp, Display, TEXT("Grounding audit %s: %d still floating"), Left ? TEXT("FAIL") : TEXT("PASS"), Left);
        FPlatformMisc::RequestExit(false);
    }
}
