#include "TTDDiagnostics.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HUD.h"
#include "Engine/Canvas.h"
#include "GameFramework/GameStateBase.h"

void UTTDDiagnostics::ComparePose(FVector Location, FRotator Rotation, float ServerTime)
{

    if (!Bike.IsValid() || !W())
        return;
    const double Now = FPlatformTime::Seconds() * 1000.0;
    const FVector Delta = Location - Bike->GetActorLocation();
    const float RawDistCm = Delta.Size();
    const FQuat A = Rotation.Quaternion();
    const FQuat B = Bike->GetActorRotation().Quaternion();
    const float Dot = FMath::Clamp(FMath::Abs(A.GetNormalized() | B.GetNormalized()), 0.0f, 1.0f);
    const float AngDeg = FMath::RadiansToDegrees(2.0f * FMath::Acos(Dot));
    const double ServerNow = W()->GetGameState() ? W()->GetGameState()->GetServerWorldTimeSeconds() : 0.0;
    const float AgeMs = (float)((ServerNow - (double)ServerTime) * 1000.0);
    const float IntervalMs = LastSnapshot > 0.0 ? (float)(Now - LastSnapshot) : 0.0f;
    BikeError = RawDistCm;
    Row(TEXT("pose"), TEXT("host"), {RawDistCm, AngDeg, AgeMs, IntervalMs, BikeError});
    LastSnapshot = Now;
}

void UTTDDiagnostics::TrackPose(float Dt)
{
    if (!bEnabled)
        return;
    AActor *B = Bike.Get();
    if (!B)
    {
        PrevPos = FVector::ZeroVector;
        bHasPrev = false;
        return;
    }
    const FVector P = B->GetActorLocation();
    if (!bHasPrev)
    {
        PrevPos = P;
        PrevVel = FVector::ZeroVector;
        bHasPrev = true;
        return;
    }
    const FVector Vel = Dt > KINDA_SMALL_NUMBER ? (P - PrevPos) / Dt : FVector::ZeroVector;
    const FVector Pred = PrevPos + PrevVel * Dt;
    const float Err = FVector::Dist(P, Pred);
    const double N = Now();
    // Samples are appended in monotonic clock order. Only the prefix can expire.
    int32 Expired = 0;
    while (Expired < JumpTimes.Num() && N - JumpTimes[Expired] > 60.0)
        ++Expired;
    if (Expired > 0)
        JumpTimes.RemoveAt(0, Expired, EAllowShrinking::No);
    Corrections = JumpTimes.Num();
    if (Dt < 0.1f && Err > 10.f && N > NextCorr)
    {
        NextCorr = N + 0.25;
        if (Err < 500)
            JumpTimes.Add(N);
        Row(TEXT("discontinuity"), Err >= 500 ? TEXT("large_jump") : TEXT("proxy"),
            {Err, Dt, N - StartTime, double(JumpTimes.Num()), 0, 0, 0, 0, 0, 0, 0, 0});
    }
    PrevVel = Vel;
    PrevPos = P;
}
