// The buildings within reach of the player: City of Cambridge survey walls (SourceAssets/CampusWorld/near.bin,
// from Tools/build_near.py) rebuilt with real openings. Glass sits deep in the wall behind stone reveals, with
// sashes, spandrels, sills, base courses and cornices in the manner of each building.
#include "HeroScene.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

namespace Hero
{
namespace
{
enum EStyle : uint8 { Bosworth, Brick, Concrete, Stone, Curtain };

struct FWallFrame
{
    FVector O, U, N;                       // foot of the wall, along it, out of it
    FVector At(double A, double Z, double D = 0) const { return O + U * A + N * D + FVector(0, 0, Z); }
};

void Face(FMeshData& M, const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& N, const FLinearColor& Col = FLinearColor(0, 0, 0, 1))
{
    const int32 I0 = M.Vert(A, N, Col), I1 = M.Vert(B, N, Col), I2 = M.Vert(C, N, Col), I3 = M.Vert(D, N, Col);
    if ((FVector::CrossProduct(C - A, B - A) | N) > 0) M.I.Append({I0, I1, I2, I0, I2, I3});
    else M.I.Append({I0, I2, I1, I0, I3, I2});
}

// A box in wall coordinates: from (a0, z0) to (a1, z1), standing from depth d0 to d1. Its back is never seen.
void Block(FMeshData& M, const FWallFrame& W, double A0, double A1, double Z0, double Z1, double D0, double D1)
{
    auto P = [&](double A, double Z, double D) { return W.At(A, Z, D); };
    Face(M, P(A0, Z0, D1), P(A1, Z0, D1), P(A1, Z1, D1), P(A0, Z1, D1), W.N);
    Face(M, P(A0, Z0, D0), P(A0, Z0, D1), P(A0, Z1, D1), P(A0, Z1, D0), -W.U);
    Face(M, P(A1, Z0, D0), P(A1, Z0, D1), P(A1, Z1, D1), P(A1, Z1, D0), W.U);
    Face(M, P(A0, Z1, D0), P(A1, Z1, D0), P(A1, Z1, D1), P(A0, Z1, D1), FVector::UpVector);
    Face(M, P(A0, Z0, D0), P(A1, Z0, D0), P(A1, Z0, D1), P(A0, Z0, D1), -FVector::UpVector);
}

struct FRow { double Z, H, W; bool bTall = false; };
}

UMaterialInstanceDynamic* Surfaced(UObject* Outer, const TCHAR* Set, FLinearColor Tint, float Tile, float Rough)
{
    auto* M = UMaterialInstanceDynamic::Create(Mat(TEXT("MI_Granite")), Outer);
    if (!M) return nullptr;
    const TCHAR* Maps[][2] = {{TEXT("BaseColorTex"), TEXT("Diffuse")}, {TEXT("NormalTex"), TEXT("nor_dx")}, {TEXT("RoughnessTex"), TEXT("Rough")}, {TEXT("AOTex"), TEXT("AO")}};
    for (auto& T : Maps)
    {
        // The beige wall only came with an OpenGL normal map; the plain concrete's grain stands in for it.
        const TCHAR* From = !FCString::Strcmp(T[1], TEXT("nor_dx")) && !FCString::Strcmp(Set, TEXT("beige_wall_002")) ? TEXT("concrete_wall_008") : Set;
        if (auto* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Environment/Hero/Textures/T_%s_%s_2k.T_%s_%s_2k"), From, T[1], From, T[1])))
            M->SetTextureParameterValue(T[0], Tex);
    }
    M->SetScalarParameterValue(TEXT("PackedORM"), 0);
    M->SetScalarParameterValue(TEXT("SnowAmount"), 0);
    M->SetScalarParameterValue(TEXT("UseVertexColorSnow"), 0);
    M->SetScalarParameterValue(TEXT("TileSize"), Tile);
    M->SetScalarParameterValue(TEXT("RoughnessScale"), Rough);
    M->SetScalarParameterValue(TEXT("MacroStrength"), .55f);
    M->SetVectorParameterValue(TEXT("Tint"), Tint);
    return M;
}

int32 NearBuildings(UWorld* World, TArray<UMaterialInstanceDynamic*>& Glazing)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectDir() / TEXT("SourceAssets/CampusWorld/near.bin"))) || Bytes.Num() < 4) return 0;
    int64 At = 0;
    auto Read = [&]<typename T>(T& V) { FMemory::Memcpy(&V, Bytes.GetData() + At, sizeof(T)); At += sizeof(T); };
    uint32 Count = 0;
    Read(Count);
    FRandomStream R(1916);
    int32 Openings = 0;
    for (uint32 B = 0; B < Count && At < Bytes.Num(); ++B)
    {
        uint8 Style = 0;
        uint32 Rects = 0, Tris = 0;
        Read(Style);
        Read(Rects);
        AActor* A = NewActor(World);
        FMeshData Wall, Dress, Steel, Panel, Glass, Roof, Flat, Wood, Shade;
        for (uint32 I = 0; I < Rects; ++I)
        {
            float F[7];
            uint8 bDetail = 0;
            for (float& V : F) Read(V);
            Read(bDetail);
            FWallFrame W;
            W.O = FVector(F[0], F[1], F[2]);
            W.U = FVector(F[3], F[4], 0);
            W.N = FVector(F[4], -F[3], 0);
            const double L = F[5], H = F[6];
            const bool bGround = F[2] < 0;
            const double Foot = bGround ? 70 : 0;        // walls start below grade
            if (!bDetail)
            {
                Face(L > 260 && H > 300 ? Flat : Wall, W.At(0, 0), W.At(L, 0), W.At(L, H), W.At(0, H), W.N, FLinearColor::White);
                continue;
            }
            // ---- composition
            TArray<FRow> Rows;
            double Bay = 330, Deep = 24, Crown = 60;
            const double Net = H - Foot;
            if (Style == Bosworth || Style == Stone)
            {
                Bay = Style == Bosworth ? 445 : 400;
                Deep = 46;
                if (bGround && Net > 1150)
                {
                    Crown = Net > 1700 ? 330 : 230;
                    Rows.Add({Foot + 55, 95, 190});                                   // basement lights in the base course
                    Rows.Add({Foot + 262, Net - 262 - Crown - 70, Style == Bosworth ? 262. : 225., true});
                }
                else
                {
                    Crown = 85;
                    for (double Z = Foot + 110; Z + 190 < H - Crown; Z += 400) Rows.Add({Z, 170, 190});
                }
            }
            else if (Style == Brick)
            {
                Bay = 300; Deep = 17; Crown = 75;
                for (double Z = Foot + 105; Z + 200 < H - Crown; Z += 335) Rows.Add({Z, 188, 112});
            }
            else if (Style == Concrete)
            {
                Bay = 360; Deep = 38; Crown = 70;
                for (double Z = Foot + 100; Z + 225 < H - Crown; Z += 385) Rows.Add({Z, 222, 286});
            }
            else
            {
                Bay = 305; Deep = 7; Crown = 50;
                for (double Z = Foot + 45; Z + 300 < H - Crown; Z += 400) Rows.Add({Z, 335, 291});
            }
            const int32 N = FMath::Max(0, FMath::FloorToInt32((L - 90) / Bay));
            const double Edge = (L - N * Bay) / 2;
            // ---- the wall itself, with holes
            double Z = 0;
            for (const FRow& Row : Rows)
            {
                if (N == 0) break;
                Face(Wall, W.At(0, Z), W.At(L, Z), W.At(L, Row.Z), W.At(0, Row.Z), W.N);
                const double Z1 = Row.Z + Row.H, Pier = (Bay - Row.W) / 2;
                double From = 0;
                for (int32 K = 0; K < N; ++K)
                {
                    const double A0 = Edge + K * Bay + Pier, A1 = A0 + Row.W;
                    Face(Wall, W.At(From, Row.Z), W.At(A0, Row.Z), W.At(A0, Z1), W.At(From, Z1), W.N);
                    From = A1;
                    ++Openings;
                    // Reveals.
                    Face(Dress, W.At(A0, Row.Z), W.At(A0, Row.Z, -Deep), W.At(A0, Z1, -Deep), W.At(A0, Z1), W.U);
                    Face(Dress, W.At(A1, Row.Z), W.At(A1, Row.Z, -Deep), W.At(A1, Z1, -Deep), W.At(A1, Z1), -W.U);
                    Face(Dress, W.At(A0, Z1), W.At(A1, Z1), W.At(A1, Z1, -Deep), W.At(A0, Z1, -Deep), -FVector::UpVector);
                    Face(Dress, W.At(A0, Row.Z), W.At(A1, Row.Z), W.At(A1, Row.Z, -Deep), W.At(A0, Row.Z, -Deep), FVector::UpVector);
                    // Lights, storey by storey, with a pressed-metal spandrel at each floor of a tall bay.
                    const double Storey = Row.bTall ? 425 : Row.H, Span = Row.bTall ? 118 : 0;
                    for (double S = Row.Z; S < Z1 - 60; S += Storey)
                    {
                        const double Top = FMath::Min(S + Storey - Span, Z1);
                        const bool bLow = S < Foot + 420 && bGround;
                        const bool bLit = R.FRand() < .07f;
                        const FLinearColor Glow(bLit ? R.FRandRange(.4f, 1.f) : R.FRandRange(0.f, .02f), R.FRand() < .3f ? .6f : 0.f, 0, 1);
                        Face(Glass, W.At(A0, S, -Deep + 1), W.At(A1, S, -Deep + 1), W.At(A1, Top, -Deep + 1), W.At(A0, Top, -Deep + 1), W.N, Glow);
                        if (!bLit && Style != Curtain && R.FRand() < .35f)
                        {
                            const double Drop = R.FRandRange(.15f, .85f) * (Top - S);
                            Face(Shade, W.At(A0 + 4, Top - Drop, -Deep + 2), W.At(A1 - 4, Top - Drop, -Deep + 2), W.At(A1 - 4, Top, -Deep + 2), W.At(A0 + 4, Top, -Deep + 2), W.N);
                        }
                        const int32 Mull = Style == Curtain ? 2 : Row.W > 200 ? 4 : 2, Rail = FMath::Max(1, FMath::RoundToInt32((Top - S) / (Style == Curtain ? 170 : Style == Concrete ? 120 : 74)));
                        for (int32 J = 0; J <= Mull; ++J)
                        {
                            const double X = FMath::Lerp(A0 + 3, A1 - 3, double(J) / Mull), Half = J == 0 || J == Mull ? 3.5 : 1.7;
                            Block(Steel, W, X - Half, X + Half, S, Top, -Deep, -Deep + (J == 0 || J == Mull ? 7 : 4.5));
                        }
                        for (int32 J = 0; J <= Rail; ++J)
                        {
                            const double Y = FMath::Lerp(S + 3, Top - 3, double(J) / Rail), Half = J == 0 || J == Rail ? 3.5 : 1.5;
                            Block(Steel, W, A0, A1, Y - Half, Y + Half, -Deep, -Deep + (J == 0 || J == Rail ? 7 : 4));
                        }
                        if (Span > 0 && Top + Span < Z1 - 40)
                        {
                            Block(Panel, W, A0, A1, Top, Top + Span, -Deep, -Deep + 9);
                            for (int32 J = 0; J < 3; ++J)
                                Block(Panel, W, FMath::Lerp(A0, A1, (J + .12) / 3), FMath::Lerp(A0, A1, (J + .88) / 3), Top + 16, Top + Span - 16, -Deep + 9, -Deep + 12);
                        }
                        // Boarded from the ground, by hand, in a hurry.
                        if (bLow && R.FRand() < .3f)
                            for (int32 J = 0; J < 3; ++J)
                            {
                                const double Y = FMath::Lerp(S + 25, FMath::Min(Top, S + 230) - 25, J / 2.) + R.FRandRange(-9.f, 9.f);
                                const double Past = R.FRandRange(4.f, 16.f), Short = R.FRandRange(4.f, 16.f);
                                if (!bDayOne) Block(Wood, W, A0 - Short, A1 + Past, Y - 10, Y + 10, -1, 2.4 + J * .5);
                            }
                    }
                    if (Style != Curtain)
                    {
                        Block(Dress, W, A0 - 9, A1 + 9, Row.Z - 13, Row.Z, -4, Style == Brick ? 6 : 11);          // sill
                        if (Style == Brick) Block(Dress, W, A0 - 12, A1 + 12, Z1, Z1 + 21, -1, 2.5);             // lintel
                    }
                }
                Face(Wall, W.At(From, Row.Z), W.At(L, Row.Z), W.At(L, Z1), W.At(From, Z1), W.N);
                Z = Z1;
            }
            Face(Wall, W.At(0, Z), W.At(L, Z), W.At(L, H), W.At(0, H), W.N);
            // ---- relief
            const bool bOrder = (Style == Bosworth || Style == Stone) && Rows.Num() == 2 && Rows[1].bTall;
            if (bGround)
            {
                Block(Dress, W, -6, L + 6, 0, Foot + 34, 0, Style == Brick ? 5 : 14);                            // plinth
                if (bOrder) Block(Dress, W, -6, L + 6, Foot + 176, Foot + 206, 0, 13);                           // water table
            }
            if (bOrder)
            {
                // Pilasters stand between the bays, each with its base and cap, under a full entablature.
                const double Zb = Foot + 206, Zc = Rows[1].Z + Rows[1].H + 22;
                for (int32 K = 0; K <= N; ++K)
                {
                    const double X = Edge + K * Bay, Half = (Bay - Rows[1].W) / 2 - 24;
                    if (X - Half < 0 || X + Half > L) continue;
                    Block(Dress, W, X - Half, X + Half, Zb, Zc, 0, 19);
                    Block(Dress, W, X - Half - 7, X + Half + 7, Zb, Zb + 30, 0, 26);
                    Block(Dress, W, X - Half - 4, X + Half + 4, Zc - 44, Zc - 32, 0, 23);
                    Block(Dress, W, X - Half - 9, X + Half + 9, Zc - 20, Zc, 0, 29);
                }
                Block(Dress, W, -4, L + 4, Zc, Zc + 26, 0, 21);
                Block(Dress, W, -4, L + 4, Zc + 26, Zc + 52, 0, 25);
                const double Cap = H - 118;
                for (double X = 14; X < L - 20; X += 34) Block(Dress, W, X, X + 18, Cap - 22, Cap - 4, 0, 32);    // dentils
                Block(Dress, W, -18, L + 18, Cap - 4, Cap + 14, 0, 46);
                Block(Dress, W, -26, L + 26, Cap + 14, Cap + 32, 0, 60);
                Block(Dress, W, -8, L + 8, H - 22, H, 0, 9);
            }
            else if (Style != Curtain)
            {
                Block(Dress, W, -5, L + 5, H - 20, H, 0, 10);
                if (Style == Brick) Block(Dress, W, -3, L + 3, H - 62, H - 50, 0, 7);
                if (Style == Concrete)
                    for (int32 K = 0; K <= N; ++K) Block(Wall, W, FMath::Max(0., Edge + K * Bay - 17), FMath::Min(L, Edge + K * Bay + 17), Foot, H - 20, 0, 22);
            }
            // Downpipes stain and rust like everything else.
            if (Style != Curtain && L > 1500)
                for (double X = Edge + Bay * 3; X < L - 200; X += Bay * 6)
                {
                    const double D = bOrder ? 26 : 14;
                    Steel.Tube(W.At(X, Foot + 10, D), W.At(X, H - 130, D), 6, 6, 9, false);
                    for (double Y = Foot + 120; Y < H - 140; Y += 390) Block(Steel, W, X - 9, X + 9, Y, Y + 5, 0, D + 8);
                }
        }
        Read(Tris);
        for (uint32 I = 0; I < Tris; ++I)
        {
            FVector P[3];
            for (FVector& V : P) { float X, Y, Zz; Read(X); Read(Y); Read(Zz); V = FVector(X, Y, Zz); }
            const FVector Nn = FVector::CrossProduct(P[2] - P[0], P[1] - P[0]).GetSafeNormal();
            FMeshData& M = Nn.Z > .3f ? Roof : Wall;
            M.I.Append({M.Vert(P[0], Nn, {0, 0, 0, 1}), M.Vert(P[1], Nn, {0, 0, 0, 1}), M.Vert(P[2], Nn, {0, 0, 0, 1})});
        }
        // ---- what it is made of
        UMaterialInterface* Skin = nullptr;
        UMaterialInterface* Carved = Mat(TEXT("MI_DressedStone"));
        switch (Style)
        {
        case Bosworth: Skin = Mat(TEXT("MI_Ashlar")); break;
        case Stone: Skin = Mat(TEXT("MI_Ashlar")); break;
        case Brick: Skin = Surfaced(A, TEXT("red_brick_03"), {.86f, .74f, .7f}, 165, 1.05f); break;
        case Concrete: Skin = Surfaced(A, TEXT("concrete_wall_008"), {.78f, .76f, .72f}, 420, 1.1f); Carved = Skin; break;
        default: Skin = Paint(A, {.055f, .06f, .066f}, .7f, .38f); Carved = Skin;
        }
        if (Wall.I.Num()) Emit(A, Wall, Skin, true);
        if (Dress.I.Num()) Emit(A, Dress, Carved, false);
        if (Steel.I.Num()) Emit(A, Steel, Paint(A, {.035f, .042f, .038f}, .6f, .5f), false);
        if (Panel.I.Num()) Emit(A, Panel, Paint(A, {.05f, .062f, .054f}, .55f, .55f), false);
        if (Wood.I.Num()) Emit(A, Wood, Paint(A, {.16f, .105f, .06f}, 0, .85f), false);
        if (Shade.I.Num()) Emit(A, Shade, Paint(A, {.2f, .19f, .16f}, 0, .8f), false);
        if (Roof.I.Num()) Emit(A, Roof, Paint(A, {.06f, .06f, .062f}, 0, .9f), true);
        if (Flat.I.Num())
            Emit(A, Flat, Blackout(UMaterialInstanceDynamic::Create(Mat(Style == Brick ? TEXT("MI_FacadeBrick") : Style <= Stone && Style != Concrete ? TEXT("MI_FacadeLimestone") : TEXT("MI_FacadeModern")), A)), true);
        if (Glass.I.Num())
            if (auto* G = Emit(A, Glass, Mat(TEXT("M_Glass")), true)->CreateDynamicMaterialInstance(0))
            {
                G->SetScalarParameterValue(TEXT("Roughness"), Style == Curtain ? .08f : .15f);
                G->SetScalarParameterValue(TEXT("Specular"), .75f);
                G->SetVectorParameterValue(TEXT("Color"), FLinearColor(.02f, .022f, .023f));
                Glazing.Add(G);
            }
    }
    UE_LOG(LogTemp, Display, TEXT("Near buildings: %u, %d openings"), Count, Openings);
    return Count;
}
}
