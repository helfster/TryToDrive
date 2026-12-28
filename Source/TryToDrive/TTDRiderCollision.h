#pragma once

#include "CoreMinimal.h"
#include "TTDBikeShape.h"

class UHybridBikeMovementComponent;
class USkeletalMeshComponent;

// One velocity change for the tandem, even if both riders hit the same obstacle.
struct FTTDRiderImpact
{
    static double Rebound(double ClosingSpeed)
    {
        if (ClosingSpeed <= 0.0)
            return 0.0;
        // cm/s. A soft return at low speeds, approaching 240 cm/s at high speed.
        return (0.4 * ClosingSpeed) / (1.0 + ClosingSpeed / 600.0);
    }

    FVector DeltaVelocity = FVector::ZeroVector;
    double Strength = 0.0;
    bool bRebounded = false;

    void Consider(const FVector& Normal, const FVector& RelativeVelocity, bool bFresh)
    {
        const double Closing = -FVector::DotProduct(RelativeVelocity, Normal);
        if (Closing <= 0.0)
            return;
        const double ReturnSpeed = bFresh ? Rebound(Closing) : 0.0;
        const double Change = Closing + ReturnSpeed;
        if (Change > Strength)
        {
            Strength = Change;
            DeltaVelocity = Normal * Change;
            bRebounded = ReturnSpeed > 0.0;
        }
    }
};

struct FTTDRiderCollision
{
    void Reset();
    void Step(UHybridBikeMovementComponent& Movement, USkeletalMeshComponent& Body,
              const FTTDBikeShape& Shape, float DeltaTime);

private:
    struct FRider
    {
        TWeakObjectPtr<USkeletalMeshComponent> Mesh;
        int32 Spine = INDEX_NONE;
        int32 Head = INDEX_NONE;
        int32 Crown = INDEX_NONE;
        bool bTouching = false;
    };

    FRider Riders[2];
    struct FFrameBox
    {
        FTransform Local;
        FVector Extent;
    };
    TArray<FFrameBox> FrameBoxes;
    bool bBound = false;
    double NextRebound = 0.0;
    void Bind(UHybridBikeMovementComponent& Movement, USkeletalMeshComponent& Body, const FTTDBikeShape& Shape);
};
