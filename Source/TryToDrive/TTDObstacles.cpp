#include "TTDDiagnostics.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "UObject/SoftObjectPtr.h"
#include <algorithm>

void UTTDDiagnostics::RefreshObstacles()
{
    UWorld *World = W();
    if (!World || !Bike.IsValid())
    {
        Nearby.Reset();
        return;
    }

    const FVector BikeLoc = Bike->GetActorLocation();
    constexpr float MaxDistSq = 15000.f * 15000.f;

    static const TSoftClassPtr<AActor> Classes[] = {
        TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Game/content0/scripts/level/level_spinner.level_spinner_C"))),
        TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Game/content0/scripts/level/level_trampoline.level_trampoline_C"))),
        TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Game/content0/scripts/level/canon/canon_shell.canon_shell_C")))};

    using FCandidate = TPair<float, TWeakObjectPtr<AActor>>;
    TArray<FCandidate, TInlineAllocator<64>> Candidates;

    for (const auto &ObstacleClass : Classes)
    {
        UClass *Cls = ObstacleClass.Get();
        if (!Cls)
            continue;

        for (TActorIterator<AActor> It(World, Cls); It; ++It)
        {
            AActor *A = *It;
            if (!A || A == Bike.Get())
                continue;

            const float DistSq = FVector::DistSquared(BikeLoc, A->GetActorLocation());
            if (DistSq <= MaxDistSq)
                Candidates.Emplace(DistSq, A);
        }
    }

    Nearby.Reset();
    const int32 MaxNearby = FMath::Min(12, Candidates.Num());
    if (MaxNearby == 0)
        return;
    // The rest of the array is never read. Keep just the nearest prefix ordered.
    FCandidate *First = Candidates.GetData();
    std::partial_sort(First, First + MaxNearby, First + Candidates.Num(),
                      [](const FCandidate &A, const FCandidate &B) { return A.Key < B.Key; });
    Nearby.Reserve(MaxNearby);
    for (int32 i = 0; i < MaxNearby; ++i)
        Nearby.Add(Candidates[i].Value);
}
void UTTDDiagnostics::SampleObstacles()
{
    if (!Bike.IsValid())
        return;
    RefreshObstacles();
    const double Now = FPlatformTime::Seconds();
    const bool bStaticDue = Now >= NextStatic;
    if (bStaticDue)
    {
        NextStatic = Now + 1.0;
    }

    for (const TWeakObjectPtr<AActor> &Weak : Nearby)
    {
        AActor *A = Weak.Get();
        if (!A)
            continue;

        if (A->GetWorld() != GetWorld())
            continue;

        if (!bStaticDue && !A->GetClass()->GetName().Contains(TEXT("canon_shell")))
            continue;
        FString Key = A->GetName();
        Key.ReplaceInline(TEXT(":"), TEXT("_"));
        Key.ReplaceInline(TEXT(" "), TEXT("_"));
        Key.ReplaceInline(TEXT("."), TEXT("_"));
        FRotator R = A->GetActorRotation();
        TInlineComponentArray<USceneComponent *> Comps;
        A->GetComponents(Comps);
        for (USceneComponent *C : Comps)
        {
            if (!C)
                continue;
            const FString N = C->GetName();
            if (N.Contains(TEXT("Spin Mesh")) || N.Contains(TEXT("SpinMesh")))
            {
                R = C->GetComponentRotation();
                break;
            }
        }
        const FVector V = A->GetVelocity();
        const FVector L = A->GetActorLocation();
        Row(TEXT("Obstacle"), Key, {L.X, L.Y, L.Z, R.Pitch, R.Yaw, R.Roll, V.X, V.Y, V.Z});
        if (Key.Contains(TEXT("level_trampoline")))
        {
            const bool bOverlapBike = Bike.IsValid() && A->IsOverlappingActor(Bike.Get());
            const float VelZ = Bike->GetVelocity().Z;
            Row(TEXT("trampoline"), Key, {bOverlapBike ? 1.0 : 0.0, VelZ});
        }
    }
}
