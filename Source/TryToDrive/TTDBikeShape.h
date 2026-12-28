#pragma once

#include "CoreMinimal.h"
#include "TTDBikeShape.generated.h"

// Value snapshot shared by both peers. No asset, component, or settings access on the physics thread.
USTRUCT()
struct FTTDBikeShape
{
    GENERATED_BODY()

    UPROPERTY()
    uint8 Code = 0;
    UPROPERTY()
    float Grip = 1.f;

    // Derived once on each peer from the two reference poses, never serialized.
    FVector AxleDelta[2] = {};
    FTransform SeatDelta[2] = {FTransform::Identity, FTransform::Identity};

    static constexpr float OvalX = 30.77f;
    static constexpr float OvalZ = 38.67f;

    float Radius(int32 Wheel, float Base, float Angle = 0.f) const
    {
        switch (Code)
        {
        case 1: return Wheel ? 22.40f : 73.68f;
        case 2: return Wheel ? 71.35f : 28.53f;
        case 3: return 28.56f;
        case 4: return 15.f;
        case 6:
            return FMath::Sqrt(FMath::Square(OvalX * FMath::Sin(Angle)) +
                               FMath::Square(OvalZ * FMath::Cos(Angle)));
        case 7: return 53.f;
        default: return Base;
        }
    }

    FString AssetPath(bool bPhysics = false) const
    {
        const FString Id = FString::Printf(TEXT("Z%02d"),Code);
        const FString Name = (bPhysics ? TEXT("PA_Bike_") : TEXT("SK_Bike_")) + Id;
        return TEXT("/Game/content0/workspots/bike_dev/Variants/") + Id + TEXT("/") + Name + TEXT(".") + Name;
    }
};
