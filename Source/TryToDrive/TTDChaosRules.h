#pragma once
#include "CoreMinimal.h"

// Solo T01 exchanges the two axes without changing key bindings or player roles.
struct FTTDChaosInput
{
    float Turn, Throttle, Brake;

    static FTTDChaosInput SwapAxes(float Steering, float Gas, float Braking)
    {
        return {FMath::Clamp(Gas - Braking, -1.f, 1.f),
            FMath::Clamp(Steering, 0.f, 1.f), FMath::Clamp(-Steering, 0.f, 1.f)};
    }
};

inline bool TTDWaitForForward(bool Waiting, float Forward)
{
    return Waiting && Forward < .1f;
}

inline float TTDTopHeading(float Previous, const FVector& Nose, double UpZ, float Dt)
{
    if (UpZ<=.28 || Nose.SizeSquared2D()<=.32) return Previous;
    return FMath::FixedTurn(Previous,float(Nose.Rotation().Yaw),Dt*175.f);
}

inline float TTDSharpAxis(float Value)
{
    const float X = FMath::Abs(Value);
    if (X <= .045f) return 0.f;
    return FMath::Sign(Value) * FMath::Min(1.f,1.2f * FMath::Sqrt((X-.045f)/.36f));
}

// Brake wins even at the beginning of analog travel. Speed is in cm/s.
inline float TTDCruiseThrottle(float Speed, float Brake)
{
    return Brake > 0.f ? 0.f : FMath::Clamp((1250.f - Speed) / 300.f, 0.f, 1.f);
}

struct FTTDRecentEffects
{
public:
    TArray<FName> Recent; // newest last, up to 3 entries (duplicates allowed)

    FName Draw(const TArray<FName>& Allowed, FRandomStream& Random)
    {
        TArray<FName> Candidates;
        Candidates.Reserve(Allowed.Num());
        for (const FName& Name : Allowed)
        {
            if (Name.IsNone() || Candidates.Contains(Name))
            {
                continue;
            }
            Candidates.Add(Name);
        }

        if (Candidates.Num() == 0)
        {
            return NAME_None;
        }

        TArray<FName> Filtered;
        Filtered.Reserve(Candidates.Num());
        for (const FName& Name : Candidates)
        {
            if (!Recent.Contains(Name))
            {
                Filtered.Add(Name);
            }
        }

        FName Chosen = NAME_None;
        if (Filtered.Num() > 0)
        {
            const int32 Index = Random.RandRange(0, Filtered.Num() - 1);
            Chosen = Filtered[Index];
        }
        else
        {
            int32 BestIndex = INDEX_NONE;
            int32 BestOccurrence = INDEX_NONE; // least recent = smallest index
            for (int32 i = 0; i < Candidates.Num(); ++i)
            {
                const int32 Occurrence = Recent.FindLast(Candidates[i]);
                const int32 Effective = (Occurrence == INDEX_NONE) ? -1 : Occurrence;
                if (BestIndex == INDEX_NONE || Effective < BestOccurrence)
                {
                    BestIndex = i;
                    BestOccurrence = Effective;
                }
            }
            if (BestIndex != INDEX_NONE)
            {
                Chosen = Candidates[BestIndex];
            }
        }

        if (!Chosen.IsNone())
        {
            Recent.Add(Chosen);
            if (Recent.Num() > 3)
            {
                Recent.RemoveAt(0, Recent.Num() - 3, EAllowShrinking::No);
            }
        }

        return Chosen;
    }
};

enum class ETTDPhase : uint8
{
    Temporary,
    ZoneDelay,
    Zone,
    Free,
    Manual
};

struct FTTDChaosRun
{
    ETTDPhase Phase = ETTDPhase::Free;
    FName ZoneId;
    double EndTime = 0.0;
    bool bRespawning = false;
    bool bWarning = false;
    double ZoneSeconds = 600.0;

    bool Set(ETTDPhase InPhase, FName InZone, double InDeadline)
    {
        Phase = InPhase;
        ZoneId = InZone;
        EndTime = InDeadline;
        bWarning = false;
        return true;
    }

    bool Start(FName Z, double T)
    {
        bRespawning = false;
        if (Z.IsNone())
        {
            return Set(ETTDPhase::Temporary, NAME_None, T + 240.0);
        }
        return Set(ETTDPhase::ZoneDelay, Z, T + 5.0);
    }

    bool Enter(FName Z, double T)
    {
        if (bRespawning || Z == ZoneId)
        {
            return false;
        }
        if (Z.IsNone())
        {
            return Set(ETTDPhase::Free, NAME_None, 0.0);
        }
        return Set(ETTDPhase::ZoneDelay, Z, T + 5.0);
    }

    bool Advance(double T)
    {
        if (bRespawning || T < EndTime)
        {
            return false;
        }
        if (Phase == ETTDPhase::ZoneDelay)
        {
            return Set(ETTDPhase::Zone, ZoneId, T + ZoneSeconds);
        }
        if (Phase == ETTDPhase::Temporary)
        {
            return Set(ETTDPhase::Temporary, NAME_None, T + 240.0);
        }
        return false;
    }

    bool BeginRespawn(double T)
    {
        if (bRespawning)
        {
            return false;
        }
        bRespawning = true;
        bWarning = Phase == ETTDPhase::Temporary && EndTime <= T + 10.0;
        return true;
    }

    bool FinishRespawn(FName Z, double T)
    {
        if (!bRespawning)
        {
            return false;
        }
        bRespawning = false;
        if (!Z.IsNone())
        {
            if (Z != ZoneId || Phase == ETTDPhase::ZoneDelay || T >= EndTime)
            {
                return Set(ETTDPhase::Zone, Z, T + ZoneSeconds);
            }
            return false;
        }
        if (Phase != ETTDPhase::Temporary || bWarning || T >= EndTime)
        {
            return Set(ETTDPhase::Temporary, NAME_None, T + 240.0);
        }
        return false;
    }
};
