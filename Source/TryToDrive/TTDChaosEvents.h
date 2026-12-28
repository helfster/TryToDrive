#pragma once

#include "CoreMinimal.h"

namespace TTDChaosEvents
{
inline bool Captured(FVector P, FVector Aim)
{
    return FVector::DistSquared2D(P, Aim) <= 208.f * 208.f && FMath::Abs(P.Z - Aim.Z) <= 180.f;
}

inline float Pull(float Height, float Vz)
{
    return FMath::Clamp(980.f + (300.f - Vz) * 7.f, 0.f, 3080.f) *
        FMath::Clamp((360.f - Height) / 140.f, 0.f, 1.f);
}

inline float Tank(float Fill, float Dt, float Stress, float Speed)
{
    if (Fill <= 0.f) return 0.f;
    const float Rate = Stress > .65f ? (.65f - Stress) * .45f :
        ((Stress < .30f && Speed > 140.f) ? .0405f : 0.f);
    return FMath::Clamp(Fill + FMath::Clamp(Dt,0.f,.1f) * Rate,0.f,1.f);
}

inline float Rebound(float Impact)
{
    if (Impact < 95.f) return 0.f;
    if (Impact >= 970.f) return -1.f;
    return FMath::Clamp(.78f * Impact + 150.f,215.f,660.f);
}

inline float Land(float Speed, float Impact, float Horizontal, float Brake)
{
    if (Speed <= 0.f) return Speed;
    const float Low = FMath::Min(Speed, .66f * Impact);
    const float T = FMath::Clamp(Horizontal / 270.f, 0.f, 1.f);
    return FMath::Lerp(Low, Speed, T) * (1.f - FMath::Clamp(Brake * 2.f, 0.f, 1.f));
}

inline FVector Kick(FVector Normal, FVector Now, float Target)
{
    if (Target <= 0.f) return FVector::ZeroVector;
    return Normal * FMath::Clamp(double(Target)-FVector::DotProduct(Normal,Now),0.,1250.);
}

inline bool Burned(float Gap, float Dt, float& Exposure)
{
    Exposure = Gap > 0.f ? 0.f : Exposure + FMath::Clamp(Dt,0.f,.1f);
    return Gap <= -38.f || Exposure >= .65f;
}

inline float LavaZ(float Base, float Time, float Rate)
{
    return Base + FMath::Max(0.f,Time-3.f)*FMath::Clamp(Rate,5.f,60.f);
}

inline FRotator Slosh(FVector A)
{
    constexpr float MaxDeg = 13.f;
    constexpr float DegPerAcc = MaxDeg / 900.f;
    return FRotator(FMath::Clamp(-float(A.X)*DegPerAcc,-MaxDeg,MaxDeg),0.f,
        FMath::Clamp(float(A.Y)*DegPerAcc,-MaxDeg,MaxDeg));
}
}
