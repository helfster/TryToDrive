#include "TTDDiagnostics.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"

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

    static const TCHAR *const ClassPaths[3] = {TEXT("/Game/content0/scripts/level/level_spinner.level_spinner_C"),
                                               TEXT("/Game/content0/scripts/level/level_trampoline.level_trampoline_C"),
                                               TEXT("/Game/content0/scripts/level/canon/canon_shell.canon_shell_C")};

    TArray<TPair<float, TWeakObjectPtr<AActor>>> Candidates;
    Candidates.Reserve(64);

    for (const TCHAR *Path : ClassPaths)
    {
        UClass *Cls = FindObject<UClass>(nullptr, Path);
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

    Candidates.Sort([](const TPair<float, TWeakObjectPtr<AActor>> &A, const TPair<float, TWeakObjectPtr<AActor>> &B) {
        return A.Key < B.Key;
    });

    Nearby.Reset();
    const int32 MaxNearby = FMath::Min(12, Candidates.Num());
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
        TArray<USceneComponent *> Comps;
        A->GetComponents<USceneComponent>(Comps);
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
        const FString Values = FString::Printf(TEXT("%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f"), L.X, L.Y, L.Z,
                                               R.Pitch, R.Yaw, R.Roll, V.X, V.Y, V.Z);
        Row(TEXT("Obstacle"), Key, Values);
        if (Key.Contains(TEXT("level_trampoline")))
        {
            const bool bOverlapBike = Bike.IsValid() && A->IsOverlappingActor(Bike.Get());
            const float VelZ = Bike->GetVelocity().Z;
            Row(TEXT("trampoline"), Key, FString::Printf(TEXT("%d,%.2f"), bOverlapBike ? 1 : 0, VelZ));
        }
    }
}
