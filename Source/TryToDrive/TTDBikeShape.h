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
    float Scale = 1.f;
    UPROPERTY()
    float Grip = 1.f;

    float Radius(int32 Wheel, float Base, float Angle = 0.f) const
    {
        if (Code == 6)
        {
            // Support of the rotating ellipse along the suspension axis.
            const float X = (1.f + Scale) * FMath::Sin(Angle);
            const float Z = (1.f - Scale) * FMath::Cos(Angle);
            return Base * FMath::Sqrt(X * X + Z * Z);
        }
        return Code == 7 || Code == Wheel + 1 ? Base * Scale : Base;
    }
};

// The current tandem has two level axles in front/rear order. Scale the frame along
// its length, pitch it between the new axle heights and leave rider sizes unchanged.
struct FTTDBikeGeometry
{
    FVector Center;
    FVector Shift;
    FVector AxleDelta[2];
    FQuat Pitch;
    double Stretch;

    FTTDBikeGeometry(const FTTDBikeShape& Shape, const FVector& Front, const FVector& Rear, float R0, float R1)
    {
        Center = (Front + Rear) * 0.5;
        const double Length = FMath::Max(1., Front.X - Rear.X);
        const double FrontRise = Shape.Code == 6 ? 0. : Shape.Radius(0, R0) - R0;
        const double RearRise = Shape.Code == 6 ? 0. : Shape.Radius(1, R1) - R1;
        const double Extra = (Shape.Code == 3 || Shape.Code == 4) ? Length * (Shape.Scale - 1.) * 0.5 : 0.;
        AxleDelta[0] = FVector(Extra + FrontRise * 1.6, 0., FrontRise);
        AxleDelta[1] = FVector(-Extra - RearRise * 1.6, 0., RearRise);
        Shift = (AxleDelta[0] + AxleDelta[1]) * 0.5;
        const FVector NewAxis = FVector(Length, 0., 0.) + AxleDelta[0] - AxleDelta[1];
        Pitch = NewAxis.Rotation().Quaternion();
        Stretch = NewAxis.Size() / Length;
    }

    FVector Place(FVector Point) const
    {
        Point -= Center;
        Point.X *= Stretch;
        return Center + Shift + Pitch.RotateVector(Point);
    }
};
